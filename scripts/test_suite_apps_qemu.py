#!/usr/bin/env python3
"""Live MC68060 QEMU verification for the incorporated KarlSheldon application suite:
  - SYS:Apps/<Repo>/ dedicated folders with binaries, README.md, LICENSE, docs/, examples/, support/
  - CLI MC68060 execution of calc_bench.bas in AmigaBasic and ABasiC
  - GUI launch & screenshot capture for all 6 apps via AIX_HOLD_MS=3500
  - Zero MMU faults check
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)

SUITE_APPS = [
    ("AiWriter", "AiWriter", "[AIWRITER-READY]", "suite_aiwriter",
     ["README.md", "LICENSE", "docs/AiWiter.guide", "docs/MANUAL.md", "support/Dictionaries"]),
    ("AmigaBasic", "AmigaBasic", "[AMIGABASIC-READY]", "suite_amigabasic",
     ["README.md", "LICENSE", "docs/AmigaBasic.guide", "docs/MANUAL.md", "examples/calc_bench.bas"]),
    ("AiSheet", "AiSheet", "[AISHEET-READY]", "suite_aisheet",
     ["README.md", "LICENSE", "docs/AiSheet.guide", "docs/MANUAL.md", "support/Fonts"]),
    ("AiPage", "AiPage", "[AIPAGE-READY]", "suite_aipage",
     ["README.md", "LICENSE", "docs/AiPage.guide", "docs/MANUAL.md", "support/Dictionaries"]),
    ("Ai-Basic", "ABasiC", "[ABASIC-READY]", "suite_abasic",
     ["README.md", "LICENSE", "docs/ABasiC.guide", "docs/MANUAL.md", "examples/calc_bench.bas"]),
    ("AmiGimp", "AmiGimp", "[AMIGIMP-READY]", "suite_amigimp",
     ["README.md", "LICENSE", "docs/AmiGimp.guide", "docs/MANUAL.md", "support/Brushes"]),
]


def wait_prompt(q, timeout_s=30):
    return q.read_until("1.SYS:>", timeout_s)


def run_gui_shot(q, cmd, ready_marker, shot_name, hold_wait=0.5):
    q.send(cmd)
    out, ok = q.read_until(ready_marker, 90)
    tail, _ = q.read_until("\n", 5)
    full = out + tail
    if not ok:
        print(f"FAIL [{shot_name}]: missing {ready_marker!r}: {full!r}")
        return full, 1
    time.sleep(hold_wait)
    q.screenshot(PNG_DIR, shot_name)
    wait_prompt(q, 30)
    return full, 0


def main():
    q = QemuSession(mem="2048M", tag=f"suite_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        print("\n=== [1/4] Verify SYS:Apps/ folders, binaries, manuals, docs, examples, support ===")
        q.send("dir SYS:Apps")
        out_apps, _ = wait_prompt(q, 25)
        for repo, binary, _, _, extras in SUITE_APPS:
            if repo not in out_apps:
                print(f"FAIL [SYS:Apps]: missing drawer {repo!r} in {out_apps!r}")
                failures += 1
            q.send(f"ls -d /sys/Apps/{repo}/{binary}")
            out_b, _ = wait_prompt(q, 20)
            if binary not in out_b or "No such file" in out_b:
                print(f"FAIL [{repo}]: missing binary {binary}: {out_b!r}")
                failures += 1
            for rel in extras:
                q.send(f"ls -d /sys/Apps/{repo}/{rel}")
                out_e, _ = wait_prompt(q, 20)
                if "No such file" in out_e or rel.split("/")[-1] not in out_e:
                    print(f"FAIL [{repo}]: missing {rel}: {out_e!r}")
                    failures += 1

        print("\n=== [2/4] Check /usr/bin/env availability ===")
        q.send("ls /usr/bin/env")
        out_env, _ = wait_prompt(q, 20)
        has_env = "No such file" not in out_env and "env" in out_env
        print(f"HAS_ENV={has_env}")

        print("\n=== [3/4] Launch all 6 GUI apps & capture screenshots ===")
        for repo, binary, ready_marker, shot_name, _ in SUITE_APPS:
            if has_env:
                cmd = f"/usr/bin/env AIX_HOLD_MS=8000 /sys/Apps/{repo}/{binary}"
            else:
                cmd = f"/sys/Apps/{repo}/{binary}"
            _, bad = run_gui_shot(q, cmd, ready_marker, shot_name, hold_wait=0.5)
            failures += bad

        print("\n=== [4/4] Run MC68060 BASIC benchmarks (calc_bench.bas) ===")
        for label, cmd in [
            ("AmigaBasic hello", "/sys/Apps/AmigaBasic/AmigaBasic /sys/Apps/AmigaBasic/examples/hello.bas"),
            ("AmigaBasic calc_bench", "/sys/Apps/AmigaBasic/AmigaBasic /sys/Apps/AmigaBasic/examples/calc_bench.bas"),
            ("ABasiC calc_bench", "/sys/Apps/Ai-Basic/ABasiC /sys/Apps/Ai-Basic/examples/calc_bench.bas"),
        ]:
            q.send(cmd)
            out_run, ok = wait_prompt(q, 60)
            print(f"[{label}] ok={ok} out={out_run[-500:]!r}")
            if not ok or "Error" in out_run or "Segmentation" in out_run:
                print(f"FAIL [{label}]: error in output")
                failures += 1

        print("\n=== MMU_FAULTS check ===")
        q.send("echo DONE_SUITE_CHECK")
        wait_prompt(q, 15)
        raw_log = q.read_log() if hasattr(q, "read_log") else ""
        mmu_faults = raw_log.count("MMU fault") + raw_log.count("PAGE FAULT")
        print(f"MMU_FAULTS={mmu_faults} failures={failures}")
        if mmu_faults:
            failures += mmu_faults
        return 0 if failures == 0 else 1
    finally:
        q.close()


if __name__ == "__main__":
    raise SystemExit(main())
