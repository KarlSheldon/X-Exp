#!/usr/bin/env python3
"""Live QEMU verification for native MC68060 X11 (XaiX) & Wayland (aixwayland)
servers, optional x86_64 bridge offload, clients, pkg-config, and unified
X11 / Wayland / Mesa3D / Graphics Prefs GUI."""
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
    q = QemuSession(mem="2048M", tag=f"x11wl_{os.getpid()}", smp=4, echo=True)
    failures = 0
    scene_idx = 0

    def check(cmd, expects=(), timeout_s=90, label=None):
        nonlocal failures
        ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
        if not ok:
            print(f"FAIL [{label or cmd}]: {msg}")
            failures += 1
        return ok, out

    def run_scene(label, lines, shot_name, expects=(), timeout_s=120):
        nonlocal failures, scene_idx
        scene_idx += 1
        w_tok = f"WRK{scene_idx}"
        r_tok = f"RDY{scene_idx}"
        d_tok = f"FIN{scene_idx}"
        print(f"\n--- Scene {scene_idx}: {label} ({shot_name}.png) ---")
        q.send("rm -f /tmp/sc.sh")
        for ln in lines:
            esc = ln.replace("'", "'\"'\"'")
            q.send(f"printf '%s\\n' '{esc}' >> /tmp/sc.sh")
        q.send(f"printf '%s\\n' 'echo {r_tok}' >> /tmp/sc.sh")
        q.send("printf '%s\\n' 'read -r _' >> /tmp/sc.sh")
        q.send("printf '%s\\n' 'kill $(jobs -p) 2>/dev/null || true' >> /tmp/sc.sh")
        q.send("printf '%s\\n' 'wait 2>/dev/null || true' >> /tmp/sc.sh")
        q.send(f"echo WRK$(({scene_idx}+0))")
        q.read_until(w_tok, 30)
        q.send(f"bash /tmp/sc.sh; echo FIN$(({scene_idx}+0))")
        out_r, ok_r = q.read_until(r_tok, timeout_s)
        if not ok_r:
            print(f"FAIL [{label}]: missing {r_tok}: {out_r!r}")
            failures += 1
        else:
            for exp in expects:
                if exp not in out_r:
                    print(f"FAIL [{label}]: missing {exp!r}")
                    failures += 1
        time.sleep(0.5)
        q.screenshot(PNG_DIR, shot_name)
        q.send("go")
        out_p, ok_p = q.read_until(d_tok, 60)
        if not ok_p:
            print(f"FAIL [{label}]: did not finish scene ({d_tok})")
            failures += 1

    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. Guest compliance test suite
        print("\n=== [1/4] X11 / Wayland / memfd / x64-bridge Compliance Suite ===")
        ok_t, out_t = check("/Tests/test_x11_wayland", expects=("SUMMARY",), timeout_s=180)
        if ok_t:
            m = SUM_RE.search(out_t)
            if not m:
                print("FAIL [test_x11_wayland]: missing SUMMARY")
                failures += 1
            else:
                p, f = int(m.group(1)), int(m.group(2))
                if f != 0 or p == 0:
                    print(f"FAIL [test_x11_wayland]: pass={p} fail={f}")
                    failures += 1
                else:
                    print(f"OK [test_x11_wayland]: pass={p} fail=0")

        # 2. pkg-config versions
        print("\n=== [2/4] pkg-config Verification ===")
        check(
            "pkg-config --modversion x11 xext xrandr xrender wayland-client wayland-server wayland-egl gl egl vulkan",
            expects=("1.8.7", "1.22.0", "24.3", "1.3.296"),
            timeout_s=60,
        )

        # 3. Five live X11 / Wayland server + client scenes inside POSIX bash
        print("\n=== [3/4] Live X11 & Wayland Server/Client Screenshots ===")
        q.send("/bin/bash")
        q.send("export PS1='SH# '; echo BUP$((1+1))")
        out_b, ok_b = q.read_until("BUP2", 30)
        if not ok_b:
            print(f"FAIL [bash enter]: {out_b!r}")
            failures += 1

        run_scene(
            "X11 scaled WB window",
            [
                "rm -f /tmp/x11_rdy",
                "/usr/bin/XaiX :0 --mode scaled --geometry 640x480 --ready-file /tmp/x11_rdy --hold-ms 90000 &",
                "for i in 1 2 3 4 5 6 7 8 9 10; do test -s /tmp/x11_rdy && break; sleep 1; done",
                "cat /tmp/x11_rdy",
                "/usr/bin/xdpyinfo -display :0",
                "/usr/bin/xclock -display :0 -x 16 -y 48 --hold-ms 60000 &",
                "/usr/bin/xeyes -display :0 -x 204 -y 48 --hold-ms 60000 &",
                "/usr/bin/glxgears -display :0 -x 384 -y 140 --hold-ms 60000 &",
                "sleep 10",
            ],
            "x11_wb_scaled",
            expects=("MIT-SHM", "GLX"),
        )

        run_scene(
            "X11 fixed WB window",
            [
                "rm -f /tmp/x11_rdy",
                "/usr/bin/XaiX :0 --mode fixed --geometry 640x440 --ready-file /tmp/x11_rdy --hold-ms 90000 &",
                "for i in 1 2 3 4 5 6 7 8 9 10; do test -s /tmp/x11_rdy && break; sleep 1; done",
                "/usr/bin/xterm -display :0 -x 16 -y 56 --hold-ms 60000 &",
                "/usr/bin/xclock -display :0 -x 418 -y 56 --hold-ms 60000 &",
                "sleep 8",
            ],
            "x11_wb_fixed",
        )

        run_scene(
            "X11 fullscreen Z-order",
            [
                "rm -f /tmp/x11_rdy",
                "/usr/bin/XaiX :0 --mode fullscreen --ready-file /tmp/x11_rdy --hold-ms 90000 &",
                "for i in 1 2 3 4 5 6 7 8 9 10; do test -s /tmp/x11_rdy && break; sleep 1; done",
                "/usr/bin/xclock -display :0 -x 40 -y 76 --hold-ms 60000 &",
                "/usr/bin/glxgears -display :0 -x 250 -y 120 --hold-ms 60000 &",
                "/usr/bin/xterm -display :0 -x 520 -y 96 --hold-ms 60000 &",
                "sleep 10",
            ],
            "x11_fullscreen_zorder",
        )

        run_scene(
            "Wayland scaled WB window",
            [
                "rm -f /tmp/wl_rdy",
                "/usr/bin/aixwayland --socket wayland-0 --mode scaled --geometry 640x480 --ready-file /tmp/wl_rdy --hold-ms 90000 &",
                "for i in 1 2 3 4 5 6 7 8 9 10; do test -s /tmp/wl_rdy && break; sleep 1; done",
                "cat /tmp/wl_rdy",
                "/usr/bin/wl-info --socket wayland-0",
                "/usr/bin/wl-demo --socket wayland-0 --hold-ms 60000 &",
                "/usr/bin/wl-clock --socket wayland-0 --hold-ms 60000 &",
                "sleep 10",
            ],
            "wayland_wb_scaled",
            expects=("wl_compositor", "xdg_wm_base"),
        )

        run_scene(
            "Wayland fullscreen Z-order",
            [
                "rm -f /tmp/wl_rdy",
                "/usr/bin/aixwayland --socket wayland-0 --mode fullscreen --ready-file /tmp/wl_rdy --hold-ms 90000 &",
                "for i in 1 2 3 4 5 6 7 8 9 10; do test -s /tmp/wl_rdy && break; sleep 1; done",
                "/usr/bin/wl-demo --socket wayland-0 --hold-ms 60000 &",
                "/usr/bin/wl-clock --socket wayland-0 --hold-ms 60000 &",
                "sleep 10",
            ],
            "wayland_fullscreen_zorder",
        )

        q.send("exit")
        q.read_until("1.SYS:>", 30)

        # 4. Unified X11 / Wayland / Mesa3D / Graphics Prefs screenshot
        print("\n=== [4/4] Unified X11 / Wayland / Mesa3D Prefs GUI ===")
        ok_pr, out_pr = check("X11Wayland", expects=(), timeout_s=30)
        if ok_pr and "Unknown command" in out_pr:
            print(f"FAIL [X11Wayland prefs]: {out_pr!r}")
            failures += 1
        time.sleep(2.5)
        q.screenshot(PNG_DIR, "x11_wayland_mesa_prefs")

        mmu = q.mmu_faults()
        print(f"\n[x11_wayland] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
