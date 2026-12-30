#!/usr/bin/env python3
"""Live QEMU verification for AmI x64 Rust 2021 toolchain & RustIDE 1.0."""
import os
import socket
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qemu_cmd_runner as qcr

def send_mon(mon_sock: str, cmd: str) -> None:
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        s.settimeout(5.0)
        s.connect(mon_sock)
        s.recv(4096)
        s.sendall((cmd + "\n").encode())
        time.sleep(0.2)
    finally:
        s.close()

def main() -> int:
    img = sys.argv[1] if len(sys.argv) > 1 else qcr.USB_IMG
    art_dir = sys.argv[2] if len(sys.argv) > 2 else "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
    prefix = sys.argv[3] if len(sys.argv) > 3 else "rustide"
    Path(art_dir).mkdir(parents=True, exist_ok=True)
    qcr.USB_IMG = img

    q = qcr.QemuSession(mem="2048M", tag=prefix, smp=4, echo=True)
    try:
        _, booted = q.boot(timeout_s=120)
        if not booted:
            print("ERROR: failed to boot to prompt", flush=True)
            return 1
        # Wait for splash screen to finish and consume its prompt cleanly
        q.read_until("[SPLASH] DONE", 20)
        q.read_until(qcr.PROMPT, 10)
        time.sleep(0.5)

        def step(cmd: str, expects=(), timeout_s=90):
            print(f"\n=== RUN: {cmd} ===", flush=True)
            ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
            if not ok:
                print(f"STEP FAIL: {msg}", flush=True)
            return ok, out

        ok1, _ = step("rustc --version", ("rustc 1.78",), 30)
        ok2, _ = step("cargo --version", ("cargo 1.78",), 30)
        ok3, _ = step("cargo tree", ("serde_json", "amiga_sys", "amiga_gfx", "amiga_sound"), 30)
        ok4, _ = step("rustc --emit=check /sys/Examples/Rust/hello_amix64.rs", ("Finished check",), 45)
        ok4b, _ = step('sh -c "RUSTC_CC=echo rustc -o /tmp/rs_hello /sys/Examples/Rust/hello_amix64.rs"',
                       ("librust_std.a", "libamiga_elf.a", "-m68060"), 45)
        ok5, _ = step("rustc --emit=check /sys/Examples/Rust/amiga_68060_demo.rs", ("Finished check",), 45)
        ok5b, _ = step("rustc --emit=c -o /tmp/amiga_68060_demo.c /sys/Examples/Rust/amiga_68060_demo.rs", (), 45)
        ok6, _ = step('sh -c "rm -rf /tmp/rtest && cargo new /tmp/rtest && cd /tmp/rtest && cargo check && cargo fmt --check && cargo doc"',
                      ("Finished",), 90)
        ok7, _ = step('airustide --rexx-cmd "STATUS"', ("OK file=",), 30)
        ok8, _ = step('airustide --rexx-cmd "CHECK"', ("OK 0 errors",), 45)
        ok9, _ = step('airustide --rexx-cmd "HELP ownership"', ("Ownership",), 30)
        ok10, _ = step('airustide --rexx-cmd "CRATES"', ("14 crates",), 30)
        ok11, _ = step('airustide --rexx-cmd "COPY"', ("OK copied",), 30)
        ok12, _ = step('airustide --rexx-cmd "PASTE"', ("OK pasted",), 30)

        # Launch RustIDE GUI tabs and screenshot
        q.send("airustide --hold-ms 4000")
        q.read_until("[RUSTIDE-READY]", 25)
        time.sleep(1.0)
        p1 = q.screenshot(art_dir, f"{prefix}_editor")
        print(f"[SCREENSHOT] {p1}", flush=True)
        q.read_until(qcr.PROMPT, 25)

        if prefix == "rustide":
            q.send("airustide --tab crates --hold-ms 3500")
            q.read_until("[RUSTIDE-READY]", 25)
            time.sleep(1.0)
            p2 = q.screenshot(art_dir, f"{prefix}_crates")
            print(f"[SCREENSHOT] {p2}", flush=True)
            q.read_until(qcr.PROMPT, 25)

        full_log = "".join(q.log)
        mmu_faults = full_log.count("MMU fault") + full_log.count("PAGE FAULT")
        xexp_on = "Native x86_64 bridge online" in full_log
        checks = [ok1, ok2, ok3, ok4 and ok4b, ok5 and ok5b, ok6, ok7, ok8, ok9, ok10, ok11, ok12]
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
