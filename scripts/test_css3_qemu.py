#!/usr/bin/env python3
"""Live QEMU verification for AmigaWeb enhanced CSS3 parser, cascade, layout, and renderer."""
import functools
import http.server
import os
import shutil
import sys
import tempfile
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)

CSS3_HTML = r"""<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<title>AmigaWeb CSS3 Showcase</title>
<style>
  :root {
    --page-bg: #eef2f7;
    --ink: #1e293b;
    --muted: #475569;
    --card-bg: #ffffff;
    --hero-a: var(--accent-blue);
    --hero-b: #7c3aed;
    --accent-blue: #0284c7;
    --ok: #16a34a;
    --warn: #d97706;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0;
    padding: 12px;
    background: var(--page-bg);
    color: var(--ink);
    font-family: sans-serif;
    font-size: 13px;
  }
  .imp-win { color: #16a34a !important; font-weight: bold; }
  .hero {
    background: linear-gradient(135deg, var(--hero-a), var(--hero-b));
    color: #ffffff;
    padding: 14px 18px;
    border-radius: 14px;
    box-shadow: 0 4px 12px rgba(15, 23, 42, 0.35);
    margin-bottom: 12px;
  }
  .hero-row {
    display: flex;
    align-items: center;
    gap: 12px;
  }
  .avatar {
    width: 48px;
    height: 48px;
    border-radius: 50%;
    background: linear-gradient(to bottom, #38bdf8, #0369a1);
    color: #ffffff;
    font-weight: bold;
    font-size: 16px;
    text-align: center;
    line-height: 48px;
    border: 2px solid #ffffff;
    box-shadow: 0 2px 6px rgba(0, 0, 0, 0.3);
  }
  .hero h1 {
    margin: 0;
    font-size: clamp(18px, 2.4vw, 24px);
    text-shadow: 2px 2px rgba(0, 0, 0, 0.45);
    letter-spacing: 1px;
  }
  .hero-sub {
    margin: 2px 0 0 0;
    font-size: 12px;
    color: #e0f2fe;
  }
  .push-btn {
    margin-left: auto;
    align-self: center;
    background: linear-gradient(to right, #f59e0b, #ef4444);
    color: #ffffff;
    border: none;
    border-radius: 50%;
    padding: 8px 16px;
    font-weight: bold;
    letter-spacing: 1px;
    text-transform: uppercase;
    box-shadow: 0 2px 6px rgba(0, 0, 0, 0.3);
  }
  .grid-main {
    display: grid;
    grid-template-columns: 1fr 2fr 1fr;
    gap: 10px;
    row-gap: 10px;
    margin-bottom: 12px;
  }
  .card {
    background: var(--card-bg);
    padding: 10px;
    border-radius: 10px;
    box-shadow: 2px 3px 8px rgba(15, 23, 42, 0.22);
    border: 1px solid #cbd5e1;
  }
  .card-dashed {
    border: 2px dashed var(--accent-blue);
    background: #f0f9ff;
  }
  .card-dotted {
    border: 2px dotted var(--warn);
    background: #fffbeb;
  }
  .card-double {
    border: 4px double currentColor;
    color: #6d28d9;
    background: #f5f3ff;
  }
  .card-span {
    grid-column: span 2;
    background: linear-gradient(to right, #ecfeff, #f0fdf4);
    border: 1px solid #0891b2;
  }
  h3 { margin: 0 0 5px 0; font-size: 13px; color: #0f172a; }
  h3 + p { margin: 0; color: #0369a1; }
  .pill-bar {
    display: flex;
    justify-content: space-evenly;
    align-items: center;
    background: #1e293b;
    padding: 8px;
    border-radius: 8px;
    margin-bottom: 10px;
    width: calc(100% - 2px);
  }
  .tag {
    padding: 4px 10px;
    border-radius: 50%;
    background: #334155;
    color: #e2e8f0;
    font-size: 11px;
    font-weight: bold;
  }
  .tag ~ .tag { background: #0284c7; color: #ffffff; }
  .tag:nth-child(odd) { border: 1px solid #38bdf8; }
  .tag:not(.skip) { letter-spacing: 1px; }
  .tag[data-x^="ok"] { background: #16a34a; }
  .empty-dot:empty {
    display: inline-block;
    width: 10px;
    height: 10px;
    border-radius: 50%;
    background: #22c55e;
  }
  .only-box span:only-child {
    color: #b45309;
    font-weight: bold;
  }
  .txt-up { text-transform: uppercase; letter-spacing: 1px; }
  .txt-lo { text-transform: lowercase; }
  .txt-cap { text-transform: capitalize; }
  .dec-u { text-decoration: underline; }
  .dec-s { text-decoration: line-through; }
  .dec-o { text-decoration: overline; }
  .indent-p { text-indent: 18px; margin: 4px 0 0 0; }
  .clip-box {
    overflow: hidden;
    height: 36px;
    width: 240px;
    border: 2px solid #dc2626;
    border-radius: 6px;
    background: #fef2f2;
    padding: 4px 6px;
  }
  .clip-inner {
    width: 420px;
    height: 54px;
    background: linear-gradient(to right, #f87171, #3b82f6);
    color: #ffffff;
    font-weight: bold;
    padding: 4px;
  }
  .rel-badge {
    position: relative;
    top: -6px;
    left: 6px;
    display: inline-block;
    background: #dc2626;
    color: #ffffff;
    font-size: 10px;
    padding: 2px 7px;
    border-radius: 50%;
    font-weight: bold;
  }
  .lists-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(170px, 1fr));
    gap: 10px;
    margin-top: 8px;
  }
  ol.alpha { list-style-type: lower-alpha; margin: 4px 0; padding-left: 20px; }
  ol.num   { list-style-type: decimal; margin: 4px 0; padding-left: 20px; }
  ul.sq    { list-style-type: square; margin: 4px 0; padding-left: 20px; }
  ul.cir   { list-style-type: circle; margin: 4px 0; padding-left: 20px; }
  input[disabled] { background: #e2e8f0; color: #64748b; border: 1px dashed #94a3b8; }
</style>
</head>
<body>
  <div class="hero">
    <div class="hero-row">
      <div class="avatar">CSS3</div>
      <div>
        <h1>AmigaWeb CSS3 Engine</h1>
        <p class="hero-sub">Gradients, rounded corners, shadows, Grid, Flex, vars, !important &amp; clipping</p>
      </div>
      <button class="push-btn">Ready</button>
    </div>
  </div>

  <div class="grid-main">
    <div class="card card-dashed">
      <h3>Dashed + Adj Sibling</h3>
      <p>h3 + p matches blue!</p>
    </div>
    <div class="card card-double">
      <h3>Double currentColor + !important</h3>
      <span class="imp-win" style="color: #dc2626;">!important beats inline red (green)</span>
    </div>
    <div class="card card-dotted">
      <h3>Dotted + :only-child</h3>
      <div class="only-box"><span>Only child</span></div>
    </div>
    <div class="card card-span">
      <h3>Grid Span 2 + Text Decor &amp; Transform</h3>
      <span class="txt-up dec-o">overlined</span> &nbsp;
      <span class="txt-lo dec-u">UNDERLINED</span> &nbsp;
      <span class="txt-cap dec-s">strikethrough text</span>
      <p class="indent-p">Indented text-indent:18px paragraph inside a 2-column grid span.</p>
    </div>
    <div class="card">
      <h3>Overflow: hidden</h3>
      <div class="clip-box">
        <div class="clip-inner">CLIPPED AT BORDER! SHOULD NOT SPILL OUT</div>
      </div>
    </div>
  </div>

  <div class="pill-bar">
    <span class="tag skip">One</span>
    <span class="tag">Two</span>
    <span class="tag" data-x="ok-yes">Attr ^ok</span>
    <span class="tag">Four</span>
    <span class="empty-dot"></span>
    <span class="rel-badge">REL -6/+6</span>
  </div>

  <div class="lists-grid">
    <div class="card">
      <h3>Decimal &lt;ol&gt;</h3>
      <ol class="num"><li>First</li><li>Second</li></ol>
    </div>
    <div class="card">
      <h3>Lower-alpha &lt;ol&gt;</h3>
      <ol class="alpha"><li>Alpha</li><li>Beta</li></ol>
    </div>
    <div class="card">
      <h3>Square &amp; Circle &lt;ul&gt;</h3>
      <ul class="sq"><li>Square</li></ul>
      <ul class="cir"><li>Circle</li></ul>
    </div>
    <div class="card">
      <h3>[disabled] Input</h3>
      <input type="text" value="Disabled style" disabled>
    </div>
  </div>
</body>
</html>
"""


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        pass


def main():
    tmpdir = tempfile.mkdtemp(prefix="aw_css3_")
    with open(os.path.join(tmpdir, "css3.html"), "w", encoding="utf-8") as f:
        f.write(CSS3_HTML)

    handler = functools.partial(QuietHandler, directory=tmpdir)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()

    q = QemuSession(mem="2048M", tag=f"css3_{os.getpid()}", smp=4, echo=True)
    failures = 0
    try:
        _, ok = q.boot(timeout_s=180)
        if not ok:
            print("FAIL: boot failed")
            return 1

        url = f"http://10.0.2.2:{port}/css3.html"
        print(f"\n=== [1/2] Loading CSS3 Showcase: {url} ===")
        q.send(f"/usr/bin/amigaweb --perf-stats --hold-ms 4500 {url}")
        out_r, ok_r = q.read_until("[AMIGAWEB-READY]", 90)
        if not ok_r:
            print(f"FAIL [CSS3 showcase]: missing [AMIGAWEB-READY]: {out_r!r}")
            failures += 1
        time.sleep(1.2)
        q.screenshot(PNG_DIR, "amigaweb_css3_showcase")
        out_q, ok_q = q.read_until("1.SYS:>", 45)
        if not ok_q:
            print("FAIL [CSS3 showcase]: did not return to 1.SYS:>")
            failures += 1

        print("\n=== [2/2] Regression check: https://www.google.com/ ===")
        q.send("/usr/bin/amigaweb --ua chrome --perf-stats --hold-ms 2500 https://www.google.com/")
        out_g, ok_g = q.read_until("[AMIGAWEB-READY]", 90)
        if not ok_g:
            print(f"FAIL [Google regression]: missing [AMIGAWEB-READY]: {out_g!r}")
            failures += 1
        time.sleep(1.0)
        q.screenshot(PNG_DIR, "amigaweb_css3_google_reg")
        out_gq, ok_gq = q.read_until("1.SYS:>", 45)
        if not ok_gq:
            print("FAIL [Google regression]: did not return to 1.SYS:>")
            failures += 1

        mmu = q.mmu_faults()
        print(f"\n[css3_qemu] MMU_FAULTS={mmu} failures={failures}")
        return 0 if (mmu == 0 and failures == 0) else 1
    finally:
        q.close()
        httpd.shutdown()
        shutil.rmtree(tmpdir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
