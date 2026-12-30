#!/usr/bin/env python3
"""
End-to-end QEMU Q35 + OVMF (-m 8G) verification for AmigaWeb 1.3 HighMem / RAD:
cross-process persistent HTTP cache (.awc binary records) & fast rendering:
  1. Boot Workbench 3.2 with -m 8G (extended PC HighMem pool > 7 GiB)
  2. Mount RAD SIZE=256 NAME=WebRAD (PFS3 RAM drive on /mnt/rad0)
  3. Run 1 (cold): fetch http://10.0.2.2:<port>/rad_page.html -> rad=1, http_misses=1, rad_hits=0, host req_count==1
  4. Run 2 (warm, fresh process): fetch same URL -> http=RAD-CACHE, http_hits=1, rad_hits=1, http_misses=0, host req_count==1
     + save screenshot amigaweb_rad_cache.png
  5. Run 3: browse RAD:.aw_cache -> status=200 http=LOCAL
  6. REMRAD RAD + clean Shutdown, 0 [68060 MMU FAULT]
"""
import argparse
import http.server
import os
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)

REQ_LOCK = threading.Lock()
REQ_COUNT = {}

HTML_BODY = (
    b"<!DOCTYPE html><html><head><title>AmigaWeb RAD Cache Test</title>"
    b"<style>body{background:#101c2e;color:#e2e8f0;font-family:sans-serif;}"
    b"h1{color:#63b3ed;}</style></head>"
    b"<body><h1>AmigaWeb 1.3 HighMem RAD: Cache</h1>"
    b"<p>Cached on extended HighMem RAD0: volume</p>"
    b"<p>Persistent binary AWC1 records allow instant cross-process reloads.</p>"
    b"</body></html>"
)


class RadTestHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        with REQ_LOCK:
            REQ_COUNT[self.path] = REQ_COUNT.get(self.path, 0) + 1
        if self.path == "/rad_page.html":
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(HTML_BODY)))
            self.end_headers()
            self.wfile.write(HTML_BODY)
        else:
            self.send_response(404)
            self.end_headers()

    def log_message(self, fmt, *args):
        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()
    os.makedirs(args.png_dir, exist_ok=True)

    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), RadTestHandler)
    port = srv.server_address[1]
    t = threading.Thread(target=srv.serve_forever, daemon=True)
    t.start()

    q = QemuSession(mem="8G", tag="aw_rad", smp=2, echo=True)
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: Workbench 3.2 did not reach 1.SYS:> prompt with -m 8G")
            return 1

        # Mount 256 MiB RAD: RAM drive backed by extended PC HighMem
        ok, why, _ = q.run("RAD SIZE=256 NAME=WebRAD", ["mounted RAD:", "256 MiB"], 60)
        if not ok:
            print(f"FAIL: RAD mount failed: {why}")
            return 1

        url = f"http://10.0.2.2:{port}/rad_page.html"

        # Run 1: Cold HTTP fetch -> writes binary .awc entry to RAD:.aw_cache
        ok, why, out1 = q.run(
            f"AmigaWeb --no-spawn --mem-stats --perf-stats --open-devtools --devtools-memory --hold-ms 2000 --url {url}",
            ["[AMIGAWEB-PERF]", "rad=1", "http_misses=1", "rad_hits=0", "[AMIGAWEB-READY]", "status=200"],
            120,
        )
        if not ok:
            print(f"FAIL: Run 1 (cold fetch) failed: {why}")
            return 1
        with REQ_LOCK:
            c1 = REQ_COUNT.get("/rad_page.html", 0)
        if c1 != 1:
            print(f"FAIL: expected host req_count==1 after Run 1, got {c1}")
            return 1

        # Run 2: Warm cross-process fetch -> MUST hit RAD-CACHE with 0 extra HTTP requests
        q.send(f"AmigaWeb --no-spawn --mem-stats --perf-stats --open-devtools --devtools-network --hold-ms 2500 --url {url}")
        out2, hit = q.read_until("[AMIGAWEB-READY]", 120)
        if not hit:
            print("FAIL: Run 2 did not emit [AMIGAWEB-READY]")
            return 1
        time.sleep(0.9)
        q.screenshot(args.png_dir, "amigaweb_rad_cache")
        out2_tail, hit_p = q.read_until("1.SYS:>", 45)
        comb2 = out2 + out2_tail
        if not hit_p:
            print("FAIL: Run 2 did not return to 1.SYS:> prompt")
            return 1
        for must in ["[AMIGAWEB-PERF]", "http=RAD-CACHE", "http_hits=1", "rad_hits=1", "http_misses=0"]:
            if must not in comb2:
                print(f"FAIL: Run 2 missing {must!r} (got: {comb2!r})")
                return 1
        with REQ_LOCK:
            c2 = REQ_COUNT.get("/rad_page.html", 0)
        if c2 != 1:
            print(f"FAIL: expected host req_count==1 after Run 2 (RAD-CACHE hit), got {c2}")
            return 1

        # Run 3: Browse RAD:.aw_cache directory directly in AmigaWeb
        ok, why, _ = q.run(
            "AmigaWeb --no-spawn --hold-ms 150 --url RAD:.aw_cache",
            ["[AMIGAWEB-READY]", "status=200", "http=LOCAL"],
            90,
        )
        if not ok:
            print(f"FAIL: Run 3 (RAD:.aw_cache) failed: {why}")
            return 1

        # Cleanup
        ok, why, _ = q.run("REMRAD RAD", ["removed RAD"], 30)
        if not ok:
            print(f"FAIL: REMRAD failed: {why}")
            return 1

        faults = q.mmu_faults()
        if faults != 0:
            print(f"FAIL: detected {faults} [68060 MMU FAULT] occurrences")
            return 1
        print(f"\n[AW-HIGHMEM-RAD-QEMU] ALL CHECKS PASSED (req_count={c2}, 0 MMU faults)!")
        return 0
    finally:
        srv.shutdown()
        q.close()


if __name__ == "__main__":
    raise SystemExit(main())
