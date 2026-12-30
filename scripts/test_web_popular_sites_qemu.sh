#!/usr/bin/env python3
"""
Wave 4 Live QEMU verification for AmigaWeb default homepage (https://www.google.com/)
and a matrix of popular real-world websites, plus internet speed metrics.
Fast sites run first; if any site times out or fails to return to 1.SYS:>,
QEMU is cleanly closed and rebooted before the next site so failures never cascade.
"""
import argparse
import os
import re
import select
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)

SITES = [
    ("google_default", None, "web4_google_default", 90),
    ("example", "https://example.com/", "web4_example", 90),
    ("hackernews", "https://news.ycombinator.com/", "web4_hackernews", 90),
    ("aminet", "https://aminet.net/", "web4_aminet", 90),
    ("cnn_lite", "https://lite.cnn.com/", "web4_cnn_lite", 90),
    ("duckduckgo_html", "https://html.duckduckgo.com/html/", "web4_ddg", 90),
    ("wikipedia_amiga", "https://en.wikipedia.org/wiki/Amiga", "web4_wikipedia", 140),
    ("github_explore", "https://github.com/explore", "web4_github", 140),
]


def wait_for_ready(q, timeout_s=90):
    acc = ""
    start = time.time()
    while time.time() - start < timeout_s:
        if "[AMIGAWEB-READY]" in acc:
            return acc, True, time.time() - start
        r, _, _ = select.select([q.p.stdout], [], [], 0.25)
        if r:
            ch = os.read(q.p.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            q.log.append(txt)
            if q.echo:
                sys.stdout.write(txt)
                sys.stdout.flush()
    return acc, False, time.time() - start


def start_vm(echo=True):
    q = QemuSession(mem="2048M", tag="web4", smp=4, echo=echo)
    _, ok = q.boot(timeout_s=180)
    if not ok:
        q.close()
        return None
    return q


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    ap.add_argument("--only", default="", help="Comma-separated list of site names to run")
    ap.add_argument("--echo", action="store_true", default=True)
    args = ap.parse_args()

    only_set = {s.strip() for s in args.only.split(",") if s.strip()} if args.only else None
    sites = [s for s in SITES if only_set is None or s[0] in only_set]
    if not sites:
        print("No matching sites for --only")
        return 1

    q = None
    total_mmu = 0
    all_logs = []
    results = []
    try:
        for name, url, png_name, site_timeout in sites:
            if q is None:
                q = start_vm(echo=args.echo)
                if q is None:
                    print("FAIL: boot failed")
                    return 1
            print(f"\n================ SITE: {name} ================", flush=True)
            if url is None:
                cmd = "AmigaWeb --perf-stats --mem-stats --hold-ms 2500"
            else:
                cmd = f"AmigaWeb --perf-stats --mem-stats --hold-ms 2500 --url \"{url}\""
            q.send(cmd)
            out, got_ready, wall = wait_for_ready(q, timeout_s=site_timeout)
            if got_ready:
                time.sleep(0.5)
                q.screenshot(args.png_dir, png_name)
            tail, got_prompt = q.read_until("1.SYS:>", 25)
            combined = out + tail
            m_ready = re.search(r"\[AMIGAWEB-READY\]\s*([^\r\n]+)", combined)
            m_perf = re.search(r"\[AMIGAWEB-PERF\]\s*([^\r\n]+)", combined)
            ready_line = m_ready.group(1) if m_ready else "NO_READY"
            perf_line = m_perf.group(1) if m_perf else ""
            results.append((name, got_ready, wall, ready_line, perf_line))
            print(f"[SITE-RESULT] {name}: ok={got_ready} wall={wall:.1f}s prompt={got_prompt} {ready_line}", flush=True)
            if perf_line:
                print(f"[SITE-PERF]   {perf_line}", flush=True)
            if (not got_ready) or (not got_prompt):
                total_mmu += q.mmu_faults()
                all_logs.extend(q.log)
                q.close()
                q = None
                print(f"[SITE-REBOOT] Clean reboot after '{name}' to prevent cascade.", flush=True)

        if q is not None:
            total_mmu += q.mmu_faults()
            all_logs.extend(q.log)

        print(f"\n================ WAVE 4 POPULAR SITES SUMMARY (MMU={total_mmu}) ================", flush=True)
        for name, ok_s, wall, ready_line, perf_line in results:
            print(f"  {name:18s} {'OK' if ok_s else 'FAIL':4s} {wall:5.1f}s  {ready_line}", flush=True)
        with open("/tmp/web4_serial.log", "w") as lf:
            lf.write("".join(all_logs))
    finally:
        if q is not None:
            q.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
