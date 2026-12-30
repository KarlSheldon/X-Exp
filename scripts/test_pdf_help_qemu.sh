#!/usr/bin/env python3
"""
Live MC68060 QEMU verification for AmigaPDF 2.0 (GUI + CLI + ARexx)
and AmI x64 Help 1.0 PDF Documentation Center (GUI + CLI + cross-manual search + ARexx).
Properly waits for 1.SYS:> after every command so serial output never drifts.
Captures amigapdf2_gui.png, amigapdf2_spread.png, and aixhelp_gui.png with MMU_FAULTS=0.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)


_SYNC_N = 0


def run_sync(q, label, cmd, expects, tmo=60):
    global _SYNC_N
    _SYNC_N += 1
    mark = f"__PDFSYNC_{_SYNC_N}__"
    q.send(cmd)
    q.send(f"Echo {mark}")
    out, got_mark = q.read_until(mark, tmo)
    # Wait briefly for prompt after sentinel
    tail, _ = q.read_until("1.SYS:>", 10)
    full = out + tail
    missing = [tok for tok in expects if tok not in full]
    ok = got_mark and not missing
    print(f"[PDFHELP] {label:38s}: {'PASS' if ok else 'FAIL'} sync={got_mark} missing={missing}")
    return ok, full


def main():
    q = QemuSession(mem="2048M", tag="pdfhelp", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        # 1. AmigaPDF 2.0 & AmI x64 Help 1.0 CLI checks (strict prompt sync)
        checks = [
            ("AmigaPDF sample --info",
             "AmigaPDF --info SYS:Samples/Web/sample.pdf",
             ("PDF version=1.4", "pages=1"), 45),
            ("AmigaPDF Manual 01 --info",
             "AmigaPDF --info /sys/Documentation/PDF/01_AiX_ROM_and_Shell_Guide.pdf",
             ("PDF version=1.4", "pages=4"), 45),
            ("AmigaPDF Manual 01 --toc",
             "AmigaPDF --toc /sys/Documentation/PDF/01_AiX_ROM_and_Shell_Guide.pdf",
             ("SetCPU", "ARexx"), 45),
            ("AmigaPDF Manual 01 --search",
             "AmigaPDF --search SetCPU /sys/Documentation/PDF/01_AiX_ROM_and_Shell_Guide.pdf",
             ("SEARCH 'SetCPU': 9 hit(s)",), 45),
            ("AiXHelp --list",
             "AiXHelp --list",
             ("10 manuals", "rom-shell", "custom-libs"), 45),
            ("AiXHelp --cli-search toolbar.library",
             "AiXHelp --cli-search toolbar.library",
             ("AIXHELP SEARCH 'toolbar.library': 9 hit(s)",), 90),
            ("AiXHelp --cli-search amigaconv",
             "AiXHelp --cli-search amigaconv",
             ("AIXHELP SEARCH 'amigaconv': 11 hit(s)",), 90),
        ]
        for label, cmd, expects, tmo in checks:
            ok_c, _ = run_sync(q, label, cmd, expects, tmo)
            if not ok_c:
                failures += 1

        # 2. AmigaPDF 2.0 GUI + Search + Outline sidebar
        q.send("AmigaPDF --page 2 --find toolbar.library --sidebar outline --hold-ms 3500 /sys/Documentation/PDF/10_Custom_Libraries_Handlers_and_Extensions_Reference.pdf")
        out_p1, ok_p1 = q.read_until("[AMIGAPDF-READY]", 60)
        time.sleep(1.0)
        q.screenshot(DEFAULT_PNG_DIR, "amigapdf2_gui")
        q.read_until("1.SYS:>", 30)
        ok_p1_all = ok_p1 and "[AMIGAPDF-AREXX] port='AMIGAPDF.1'" in out_p1
        print(f"[PDFHELP] {'AmigaPDF 2.0 GUI + ARexx':38s}: {'PASS' if ok_p1_all else 'FAIL'}")
        if not ok_p1_all:
            failures += 1

        # 3. AmigaPDF 2.0 Two-Page Spread + Thumbnails + Night Theme
        q.send("AmigaPDF --page 1 --two-up --night --sidebar thumbs --hold-ms 3500 /sys/Documentation/PDF/01_AiX_ROM_and_Shell_Guide.pdf")
        out_p2, ok_p2 = q.read_until("[AMIGAPDF-READY]", 60)
        time.sleep(1.0)
        q.screenshot(DEFAULT_PNG_DIR, "amigapdf2_spread")
        q.read_until("1.SYS:>", 30)
        print(f"[PDFHELP] {'AmigaPDF 2.0 2-Up Night + Thumbs':38s}: {'PASS' if ok_p2 else 'FAIL'}")
        if not ok_p2:
            failures += 1

        # 4. AmI x64 Help 1.0 GUI + Cross-manual search highlight
        q.send("AiXHelp --search toolbar.library --hold-ms 3500")
        out_h, ok_h = q.read_until("[AIXHELP-READY]", 120)
        time.sleep(1.0)
        q.screenshot(DEFAULT_PNG_DIR, "aixhelp_gui")
        q.read_until("1.SYS:>", 30)
        ok_h_all = ok_h and "[AIXHELP-AREXX] port='AIXHELP.1'" in out_h
        print(f"[PDFHELP] {'AmI x64 Help 1.0 GUI + Search + ARexx':38s}: {'PASS' if ok_h_all else 'FAIL'}")
        if not ok_h_all:
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[pdfhelp] MMU_FAULTS={mmu} failures={failures}")
        return 1 if (mmu > 0 or failures > 0) else 0
    finally:
        q.close()


if __name__ == "__main__":
    sys.exit(main())
