#!/usr/bin/env python3
"""Live QEMU verification for AmigaWeb progress bar, non-freezing load,
Google search centering / border fixes, User-Agent profiles, and Internet Prefs GUI."""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


def main():
    q = QemuSession(mem="2048M", tag=f"awfix_{os.getpid()}", smp=4, echo=True)
    failures = 0

    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. Internet & AmigaWeb Prefs GUI screenshot
        print("\n=== [1/3] Internet & AmigaWeb Prefs GUI ===")
        ok_p, msg_p, out_p = q.run("Internet", expects=(), timeout_s=30)
        if not ok_p or "Unknown command" in out_p:
            print(f"FAIL [Internet prefs]: {msg_p} {out_p!r}")
            failures += 1
        time.sleep(2.5)
        q.screenshot(PNG_DIR, "internet_prefs_gui")

        # 2. Verify Google search page (centering, no double boxes, Chrome UA)
        print("\n=== [2/3] AmigaWeb Google Search Page (Chrome UA) ===")
        q.send("/usr/bin/amigaweb --ua chrome --perf-stats --hold-ms 4000 https://www.google.com/")
        # Wait until AmigaWeb opens its window and enters fetch so we capture the live progress bar
        q.read_until("[AMIGAWEB-PHASE] init_ms=", 30)
        time.sleep(6.0)
        q.screenshot(PNG_DIR, "amigaweb_loading_progress")
        out_r, ok_r = q.read_until("[AMIGAWEB-READY]", 90)
        if not ok_r:
            print(f"FAIL [AmigaWeb Google]: missing [AMIGAWEB-READY]: {out_r!r}")
            failures += 1
        time.sleep(1.5)
        q.screenshot(PNG_DIR, "amigaweb_google_fixed")
        out_q, ok_q = q.read_until("1.SYS:>", 45)
        if not ok_q:
            print("FAIL [AmigaWeb Google]: did not return to 1.SYS:>")
            failures += 1

        # 3. Verify Firefox & Edge UA flags parse cleanly
        print("\n=== [3/3] AmigaWeb --ua firefox / edge CLI ===")
        for ua in ("firefox", "edge"):
            ok_u, msg_u, _ = q.run(
                f"/usr/bin/amigaweb --ua {ua} --hold-ms 500 about:plugins",
                expects=("[AMIGAWEB-READY]",),
                timeout_s=45,
            )
            if not ok_u:
                print(f"FAIL [ua={ua}]: {msg_u}")
                failures += 1

        mmu = q.mmu_faults()
        print(f"\n[amigaweb_fixes] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
