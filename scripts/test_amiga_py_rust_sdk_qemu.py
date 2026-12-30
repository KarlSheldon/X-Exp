#!/usr/bin/env python3
"""Live QEMU verification for Python 3.12 Amiga 68060 wheels & Rust 2021 Amiga 68060 crates."""
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qemu_cmd_runner as qcr


def main() -> int:
    img = sys.argv[1] if len(sys.argv) > 1 else qcr.USB_IMG
    art_dir = sys.argv[2] if len(sys.argv) > 2 else "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
    prefix = sys.argv[3] if len(sys.argv) > 3 else "py_amiga68k"
    Path(art_dir).mkdir(parents=True, exist_ok=True)
    qcr.USB_IMG = img

    q = qcr.QemuSession(mem="2048M", tag=prefix, smp=4, echo=True)
    try:
        # Match test_pyide_qemu.py splash dismissal sequence
        _, ok_splash = q.read_until("[SPLASH] READY", 200)
        if not ok_splash:
            print("ERROR: failed to reach [SPLASH] READY", flush=True)
            return 1
        time.sleep(0.5)
        q.p.stdin.write(b"\n")
        q.p.stdin.flush()
        q.read_until("[SPLASH] DONE", 20)
        time.sleep(0.6)
        q.p.stdin.write(b"\n")
        q.p.stdin.flush()
        q.read_until(qcr.PROMPT, 30)

        def step(cmd: str, expects=(), timeout_s=90):
            print(f"\n=== RUN: {cmd} ===", flush=True)
            ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
            if not ok:
                print(f"STEP FAIL: {msg}", flush=True)
            return ok, out

        ok1, _ = step("ls -la /usr/lib/libamiga_bridge.so", ("libamiga_bridge.so",), 30)
        ok2, _ = step("ls -la /usr/lib/python3.12/site-packages/amiga_sys /usr/lib/python3.12/site-packages/amiga_sys/__pycache__", ("_amiga_native.cpython-312-m68k-linux-gnu.so", "_bridge.cpython-312.pyc"), 30)

        # Single Python 3.12 process running full sys + gfx + sound + screenshot
        print("\n=== RUN: /usr/bin/python3 -S -u /sys/Examples/Python/amiga_68060_demo.py --verify ===", flush=True)
        q.send("/usr/bin/python3 -S -u /sys/Examples/Python/amiga_68060_demo.py --verify")
        ready_out, got_ready = q.read_until("[PY-AMIGA68K-READY]", 300)
        if got_ready:
            time.sleep(0.8)
            p1 = q.screenshot(art_dir, f"{prefix}_gfx_demo")
            print(f"[SCREENSHOT] {p1}", flush=True)
        tail_out, got_prompt = q.read_until(qcr.PROMPT, 120)
        py_all = ready_out + tail_out
        ok3 = got_ready and got_prompt and ("ALL_PY_68060_OK" in py_all)
        if not ok3:
            print(f"STEP FAIL: py demo ready={got_ready} prompt={got_prompt} ok={'ALL_PY_68060_OK' in py_all}", flush=True)

        ok4, _ = step("cargo tree", ("amiga_sys", "amiga_gfx", "amiga_sound"), 30)
        ok5, _ = step("rustc --emit=check /sys/Examples/Rust/amiga_68060_demo.rs", ("Finished check",), 45)
        ok6, _ = step('airustide --rexx-cmd "CRATES"', ("14 crates",), 30)
        ok7, _ = step('airustide --rexx-cmd "HELP amiga68k"', ("System, Graphics & Sound Crates",), 30)

        full_log = "".join(q.log)
        mmu_faults = full_log.count("MMU fault") + full_log.count("PAGE FAULT")
        xexp_on = "Native x86_64 bridge online" in full_log
        checks = [ok1, ok2, ok3, ok4, ok5, ok6, ok7]
        all_ok = all(checks) and (mmu_faults == 0)
        bits = "".join("1" if c else "0" for c in checks)
        print(f"\n=== RESULT: OK={all_ok} [{bits}] XEXP_ONLINE={xexp_on} MMU_FAULTS={mmu_faults} ===", flush=True)
        return 0 if all_ok else 1
    finally:
        try:
            q.p.terminate()
            q.p.wait(timeout=5)
        except Exception:
            q.p.kill()


if __name__ == "__main__":
    sys.exit(main())
