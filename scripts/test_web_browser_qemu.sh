#!/usr/bin/env python3
"""
End-to-end live QEMU Q35 + OVMF test for AmigaWeb, 13 upstream C library ports,
13 Web Format DataTypes, DownloadsPrefs relocation & streaming downloads, and
NDK Example 10 (POSIX-hybrid Workbench surface bridge).

Captures 4 screenshots into --png-dir (default: artifact directory):
  - multiview_svg_web.png
  - downloads_prefs.png
  - desktop_downloads_folder.png
  - amigaweb_https_devtools.png
"""
import argparse
import base64
import hashlib
import http.server
import os
import select
import socket
import socketserver
import ssl
import struct
import subprocess
import sys
import threading
import time

from PIL import Image

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
USB_IMG = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
MON_SOCK = "/tmp/qemu_web_mon.sock"

WASM_ADD_BYTES = [
    0x00, 0x61, 0x73, 0x6D, 0x01, 0x00, 0x00, 0x00,
    0x01, 0x07, 0x01, 0x60, 0x02, 0x7F, 0x7F, 0x01, 0x7F,
    0x03, 0x02, 0x01, 0x00,
    0x07, 0x07, 0x01, 0x03, ord("a"), ord("d"), ord("d"), 0x00, 0x00,
    0x0A, 0x09, 0x01, 0x07, 0x00, 0x20, 0x00, 0x20, 0x01, 0x6A, 0x0B,
]


def brotli_uncompressed_frame(payload: bytes) -> bytes:
    """Valid RFC 7932 stream: WBITS=16, ISLAST=0, MNIBBLES=4, ISUNCOMPRESSED=1, then empty ISLAST=1."""
    if not payload:
        return b"\x06"
    m = len(payload) - 1
    hdr_bits = (0) | (0 << 1) | (0 << 2) | (m << 4) | (1 << 20)
    hdr = bytes([hdr_bits & 0xFF, (hdr_bits >> 8) & 0xFF, (hdr_bits >> 16) & 0xFF])
    return hdr + payload + b"\x03"


class ReusableTCPServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def make_self_signed_cert():
    key_p = "/tmp/aw_test_key.pem"
    crt_p = "/tmp/aw_test_cert.pem"
    subprocess.check_call(
        [
            "openssl", "req", "-x509", "-newkey", "ec",
            "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes",
            "-keyout", key_p, "-out", crt_p, "-days", "2",
            "-subj", "/CN=10.0.2.2",
            "-addext", "subjectAltName=IP:10.0.2.2,DNS:localhost",
        ],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    return crt_p, key_p


def start_https_server(crt_p, key_p, ws_port):
    wasm_js = ",".join(str(b) for b in WASM_ADD_BYTES)
    test_html = f"""<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<title>AmigaWeb HTTPS + Scripting Test</title>
<style>
  body {{ background: #101c2e; color: #e8eef6; margin: 12px; }}
  h1 {{ color: #66b3ff; border-bottom: 2px solid #2b6cb0; padding-bottom: 4px; }}
  .card {{ background: #1a2c47; border: 1px solid #3c6ea8; padding: 10px; margin: 8px 0; }}
  .ok {{ color: #7ef0a6; }}
</style>
</head>
<body>
  <h1>AmigaWeb 1.0 Live HTTPS (TLS 1.3 + mbedTLS)</h1>
  <div class="card">
    <p id="js-out">JS pending...</p>
    <p id="fetch-out">fetch() pending...</p>
    <p id="wasm-out">Wasm3 pending...</p>
    <p id="ws-out">WebSocket pending...</p>
    <p id="lua-out">Lua 5.4 pending...</p>
  </div>
  <svg width="320" height="72" viewBox="0 0 320 72" xmlns="http://www.w3.org/2000/svg">
    <rect x="2" y="2" width="316" height="68" fill="#0d2238" stroke="#66b3ff" stroke-width="2"/>
    <circle cx="48" cy="36" r="22" fill="#e53e3e" stroke="#ffffff" stroke-width="2"/>
    <polygon points="104,58 128,14 152,58" fill="#48bb78"/>
    <path d="M180 54 L206 18 L232 54 L258 26 L284 54" fill="none" stroke="#f6e05e" stroke-width="3"/>
  </svg>
  <script>
    var dl = amiga.downloadsDir();
    var jsMsg = "JS-OK 6x7=" + (6 * 7) + " DL=" + dl;
    console.log(jsMsg);
    document.getElementById("js-out").textContent = "QuickJS-NG ES2023: " + jsMsg;

    var r = fetch("/api.json");
    console.log("FETCH status=" + r.status + " body=" + r.body);
    document.getElementById("fetch-out").textContent = "fetch(/api.json): " + r.body;

    var sum = WebAssembly.runI32([{wasm_js}], "add", 20, 22);
    document.getElementById("wasm-out").textContent = "Wasm3 add(20,22) = " + sum;

    var ws = new WebSocket("ws://10.0.2.2:{ws_port}/echo");
    ws.onmessage = function(ev) {{
      console.log("WS=" + ev.data);
      document.getElementById("ws-out").textContent = "WebSocket: " + ev.data;
    }};
    ws.send("hello-68060");
  </script>
  <script type="text/lua">
    local v = 1 << 10
    print("Lua 5.4 active: 2^10 = " .. tostring(v))
    document.set_text("lua-out", "Lua 5.4: 2^10 = " .. tostring(v))
  </script>
</body>
</html>
""".encode("utf-8")

    api_json = b'{"engine":"AmigaWeb","status":"tls-ok","value":1337}\n'
    dl_payload = b"AmigaWeb downloaded payload OK!\n"
    root_payload = b"HTTPS TLS 1.3 OK from host\n"

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        def do_GET(self):
            if self.path == "/test.html":
                body, ctype = test_html, "text/html; charset=utf-8"
            elif self.path == "/api.json":
                body, ctype = api_json, "application/json"
            elif self.path == "/download.txt":
                body, ctype = dl_payload, "text/plain"
            else:
                body, ctype = root_payload, "text/plain"
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "keep-alive")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, fmt, *args):
            pass

    srv = ReusableTCPServer(("127.0.0.1", 0), Handler)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(certfile=crt_p, keyfile=key_p)
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def start_brotli_server():
    raw = b"Brotli HTTP Compression OK on MC68060!\n"
    br_bytes = brotli_uncompressed_frame(raw)

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Encoding", "br")
            self.send_header("Content-Length", str(len(br_bytes)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(br_bytes)

        def log_message(self, fmt, *args):
            pass

    srv = ReusableTCPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def start_ws_server():
    class WSHandler(socketserver.BaseRequestHandler):
        def handle(self):
            self.request.settimeout(5.0)
            req = b""
            while b"\r\n\r\n" not in req:
                chunk = self.request.recv(2048)
                if not chunk:
                    return
                req += chunk
            key = None
            for line in req.decode("latin1").split("\r\n"):
                if line.lower().startswith("sec-websocket-key:"):
                    key = line.split(":", 1)[1].strip()
                    break
            if not key:
                return
            magic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
            accept = base64.b64encode(hashlib.sha1((key + magic).encode()).digest()).decode()
            resp = (
                "HTTP/1.1 101 Switching Protocols\r\n"
                "Upgrade: websocket\r\n"
                "Connection: Upgrade\r\n"
                f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
            )
            self.request.sendall(resp.encode())
            hdr = self.request.recv(2)
            if len(hdr) < 2:
                return
            opcode = hdr[0] & 0x0F
            masked = (hdr[1] & 0x80) != 0
            length = hdr[1] & 0x7F
            if length == 126:
                length = struct.unpack(">H", self.request.recv(2))[0]
            mask = self.request.recv(4) if masked else b""
            data = bytearray()
            while len(data) < length:
                c = self.request.recv(length - len(data))
                if not c:
                    break
                data += c
            if masked:
                for i in range(len(data)):
                    data[i] ^= mask[i % 4]
            if opcode == 1:
                reply = b"ECHO:" + bytes(data)
                frame = bytes([0x81, len(reply)]) + reply
                self.request.sendall(frame)
                time.sleep(0.1)

    srv = ReusableTCPServer(("127.0.0.1", 0), WSHandler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def read_until(proc, needle, timeout_s=60, acc="", log_buf=None):
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc:
            return acc, True
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch:
                break
            txt = ch.decode(errors="replace")
            acc += txt
            if log_buf is not None:
                log_buf.append(txt)
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc, (needle in acc)


def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.01)


def capture_png(png_dir, name):
    ppm = f"/tmp/{name}.ppm"
    png = os.path.join(png_dir, f"{name}.png")
    if os.path.exists(ppm):
        os.remove(ppm)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        s.settimeout(5.0)
        s.connect(MON_SOCK)
        s.recv(4096)
        s.sendall(f"screendump {ppm}\n".encode())
        deadline = time.time() + 5.0
        while time.time() < deadline:
            if os.path.exists(ppm) and os.path.getsize(ppm) > 10000:
                break
            time.sleep(0.1)
    finally:
        s.close()
    time.sleep(0.25)
    img = Image.open(ppm)
    img.save(png)
    os.remove(ppm)
    print(f"\n[SCREENSHOT] Saved {png} ({img.size[0]}x{img.size[1]})")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()
    os.makedirs(args.png_dir, exist_ok=True)

    crt_p, key_p = make_self_signed_cert()
    ws_srv, ws_port = start_ws_server()
    tls_srv, tls_port = start_https_server(crt_p, key_p, ws_port)
    br_srv, br_port = start_brotli_server()
    print(f"[MOCK-WEB] HTTPS={tls_port}, BROTLI={br_port}, WS={ws_port}")

    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    vars_path = "/tmp/OVMF_VARS_WEB.fd"
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", vars_path])
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={vars_path}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    full_log = []
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120, log_buf=full_log)
        if not ok:
            print("FAIL: Workbench 3.2 did not come online")
            sys.exit(1)
        _, ok = read_until(p, "1.SYS:>", 45, acc=log, log_buf=full_log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt")
            sys.exit(1)

        # 1. Native MC68060 CLI tools + NDK 10 demo
        cli_checks = [
            (f"/usr/bin/curl -sk --cacert /dev/null --max-time 180 https://10.0.2.2:{tls_port}/", ["HTTPS TLS 1.3 OK"], 200),
            (f"/usr/bin/curl -s --compressed http://10.0.2.2:{br_port}/br.txt", ["Brotli HTTP Compression OK"], 60),
            ("/usr/bin/brotli -dc /sys/Samples/Web/sample.br", ["Hello Brotli on 68060!"], 45),
            ('/usr/bin/qjs -e "console.log(\'QJS=\' + (6*7))"', ["QJS=42"], 45),
            ("/usr/bin/wasm3 --func add /sys/Samples/Web/sample.wasm 20 22", ["42"], 45),
            ('/usr/bin/lua -e "print(\'LUA=\' .. tostring(1<<10))"', ["LUA=1024"], 45),
            ("/sys/NDK/Examples/AmigaOS68k/10_wb_surface_demo", ["[WB-SURFACE-DEMO]"], 45),
        ]
        for line, expects, tmo in cli_checks:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", tmo, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout after '{line}'")
                sys.exit(1)
            for exp in expects:
                if exp not in out:
                    print(f"FAIL: '{line}' missing '{exp}' (got: {out!r})")
                    sys.exit(1)

        # 2. All 13 Web Format DataTypes + MultiView SVG screenshot
        web_files = [
            ("sample.html", "html"), ("sample.css", "css"), ("sample.js", "js"), ("sample.json", "json"),
            ("sample.xml", "xml"), ("sample.svg", "svg"), ("sample.woff", "woff"), ("sample.woff2", "woff2"),
            ("sample.ogg", "ogg"), ("sample.webm", "webm"), ("sample.br", "brotli"), ("sample.wasm", "wasm"),
            ("sample.mht", "mhtml"),
        ]
        for wf, expected_dt in web_files:
            send_line(p, f"DTInfo SYS:Samples/Web/{wf}")
            out, hit = read_until(p, "1.SYS:>", 25, log_buf=full_log)
            if not hit or f"DataType: {expected_dt} " not in out:
                print(f"FAIL: DTInfo expected '{expected_dt}' for {wf}, got: {out!r}")
                sys.exit(1)

        send_line(p, "MultiView SYS:Samples/Web/sample.svg")
        read_until(p, "1.SYS:>", 25, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "multiview_svg_web")

        # 3. DownloadsPrefs default, download, GUI screenshot, relocate + MOVE, desktop drawer screenshot
        dl_checks = [
            ("DownloadsPrefs SHOW", ["SYS:Downloads"], 20),
            (f"AmigaWeb --insecure --download https://10.0.2.2:{tls_port}/download.txt", ["[AW-DL] rc=0"], 200),
            ("Type SYS:Downloads/download.txt", ["AmigaWeb downloaded payload OK!"], 20),
        ]
        for line, expects, tmo in dl_checks:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", tmo, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout after '{line}'")
                sys.exit(1)
            for exp in expects:
                if exp not in out:
                    print(f"FAIL: '{line}' missing '{exp}' (got: {out!r})")
                    sys.exit(1)

        send_line(p, "DownloadsPrefs")
        read_until(p, "1.SYS:>", 20, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "downloads_prefs")

        rel_checks = [
            ("DownloadsPrefs SET RAM:MyDownloads MOVE", ["RAM:MyDownloads"], 25),
            ("Type RAM:MyDownloads/download.txt", ["AmigaWeb downloaded payload OK!"], 20),
        ]
        for line, expects, tmo in rel_checks:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", tmo, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout after '{line}'")
                sys.exit(1)
            for exp in expects:
                if exp not in out:
                    print(f"FAIL: '{line}' missing '{exp}' (got: {out!r})")
                    sys.exit(1)

        send_line(p, "Downloads")
        read_until(p, "1.SYS:>", 20, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "desktop_downloads_folder")

        send_line(p, "DownloadsPrefs RESET")
        read_until(p, "1.SYS:>", 20, log_buf=full_log)

        # 4. Live AmigaWeb browser over HTTPS + DevTools + JS + fetch + Wasm3 + WS + Lua + Download shelf
        send_line(
            p,
            f"AmigaWeb --insecure --open-devtools "
            f"--download https://10.0.2.2:{tls_port}/download.txt "
            f"--url https://10.0.2.2:{tls_port}/test.html --hold-ms 6000",
        )
        out_aw, hit = read_until(p, "[AMIGAWEB-READY]", 240, log_buf=full_log)
        if not hit:
            print("FAIL: AmigaWeb did not print [AMIGAWEB-READY]")
            sys.exit(1)
        for must in ["JS-OK", "1337", "42", "ECHO:hello-68060", "Lua 5.4"]:
            if must not in out_aw:
                print(f"FAIL: AmigaWeb output missing '{must}' (got: {out_aw!r})")
                sys.exit(1)
        time.sleep(0.6)
        capture_png(args.png_dir, "amigaweb_https_devtools")
        read_until(p, "1.SYS:>", 30, log_buf=full_log)

        send_line(p, "Shutdown")
        p.wait(timeout=20)
    finally:
        if p.poll() is None:
            p.kill()
        tls_srv.shutdown()
        br_srv.shutdown()
        ws_srv.shutdown()
        for fp in [crt_p, key_p, vars_path]:
            try:
                if os.path.exists(fp):
                    os.remove(fp)
            except OSError:
                pass

    joined = "".join(full_log)
    faults = joined.count("[68060 MMU FAULT]")
    if faults != 0:
        print(f"FAIL: detected {faults} [68060 MMU FAULT] occurrences!")
        sys.exit(1)
    print("\n[WEB-BROWSER-QEMU] ALL CHECKS PASSED (0 MMU faults)!")


if __name__ == "__main__":
    main()
