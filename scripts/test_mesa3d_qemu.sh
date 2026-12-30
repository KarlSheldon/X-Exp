#!/usr/bin/env python3
"""Live QEMU verification for Mesa 3D / OpenGL 3.3 / EGL 1.5 / GLES 3.0 /
Vulkan 1.3 / Warp3D v4.3 / x64 Bridge / Mesa3D Prefs / Mesa3DDemo."""
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
SUM_RE = re.compile(r"SUMMARY\s+pass=(\d+)\s+fail=(\d+)")


def main():
    q = QemuSession(mem="2048M", tag=f"mesa3d_{os.getpid()}", smp=4, echo=True)
    failures = 0

    def check(cmd, expects=(), timeout_s=90, label=None):
        nonlocal failures
        ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
        if not ok:
            print(f"FAIL [{label or cmd}]: {msg}")
            failures += 1
        return ok, out

    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. Compliance suite (PV_MESA, auth fail-closed, GL, SW fallback, VBO, shaders, EGL, Vulkan, SPIR-V)
        print("\n=== [1/4] Mesa3D / OpenGL / EGL / GLES / Vulkan Compliance Suite ===")
        ok_t, out_t = check("/Tests/test_mesa3d", expects=("SUMMARY",), timeout_s=150)
        if ok_t:
            m = SUM_RE.search(out_t)
            if not m:
                print("FAIL [test_mesa3d]: missing SUMMARY")
                failures += 1
            else:
                p, f = int(m.group(1)), int(m.group(2))
                if f != 0 or p == 0:
                    print(f"FAIL [test_mesa3d]: pass={p} fail={f}")
                    failures += 1
                else:
                    print(f"OK [test_mesa3d]: pass={p} fail=0")

        # 2. CLI tools & pkg-config
        print("\n=== [2/4] mesa3dinfo / glxinfo / vulkaninfo / pkg-config ===")
        check("/usr/bin/mesa3dinfo --bench", expects=("Mesa 24.3", "x64_bench:", "Vulkan"), timeout_s=90)
        check("/usr/bin/glxinfo", expects=("OpenGL",), timeout_s=60)
        check("/usr/bin/vulkaninfo", expects=("Vulkan",), timeout_s=60)
        check("pkg-config --modversion gl glesv2 egl vulkan mesa3d",
              expects=("24.3", "3.0", "1.5", "1.3.296"), timeout_s=60)

        # 3. Workbench Mesa3D / Warp3D Prefs screenshot
        print("\n=== [3/4] Mesa3D / Warp3D Prefs GUI ===")
        ok_pr, out_pr = check("Mesa3D", expects=(), timeout_s=30)
        if ok_pr and "Unknown command" in out_pr:
            print(f"FAIL [Mesa3D prefs]: {out_pr!r}")
            failures += 1
        time.sleep(2.5)
        q.screenshot(PNG_DIR, "mesa3d_prefs")

        # 4. Interactive Mesa3DDemo screenshots (OpenGL 3.3 & Vulkan 1.3)
        print("\n=== [4/4] Mesa3D Showcase Demo (OpenGL & Vulkan) ===")
        for mode, name in (("gl", "mesa3d_demo_gl"), ("vk", "mesa3d_demo_vulkan")):
            q.send(f"/usr/bin/mesa3ddemo --mode {mode} --hold-ms 3000")
            out_r, ok_r = q.read_until("[MESA3DDEMO-READY]", 90)
            if not ok_r:
                print(f"FAIL [{name}]: missing [MESA3DDEMO-READY]: {out_r!r}")
                failures += 1
            time.sleep(1.2)
            q.screenshot(PNG_DIR, name)
            out_p, ok_p = q.read_until("1.SYS:>", 45)
            if not ok_p:
                print(f"FAIL [{name}]: did not return to 1.SYS:>")
                failures += 1

        mmu = q.mmu_faults()
        print(f"\n[mesa3d] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
