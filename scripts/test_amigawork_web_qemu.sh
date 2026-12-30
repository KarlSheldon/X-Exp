#!/usr/bin/env python3
"""
End-to-end QEMU Q35 + OVMF verification for memory-optimized AmigaWeb,
extended protocols (FTP/IRC/Telnet/about:memory/local dir/Markdown/JSON/CSV),
all 8 AmigaWork companion apps, and Kickstart DataTypes v47.3 (MD/RTF/DOCX/SQLite/CSV/YAML).
"""
import argparse
import ctypes
import io
import os
import select
import signal
import socket
import subprocess
import sys
import threading
import time
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from PIL import Image

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
USB_IMG = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
MON_SOCK = "/tmp/qemu_aw_mon.sock"


def build_zip_bytes(entries):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for name, data in entries:
            zf.writestr(name, data)
    return buf.getvalue()


GOOD_ZIP = build_zip_bytes([("proj/hello.txt", b"AmiWork safe ZIP OK!\n")])
EVIL_ZIP = build_zip_bytes([("../evil.txt", b"should be rejected\n")])
FTP_FILES = {
    "readme.txt": b"AmigaFTP60 PASV download OK!\n",
    "sample.md": b"# FTP Markdown\n\nServed from mock FTP.\n",
    "good.zip": GOOD_ZIP,
    "evil.zip": EVIL_ZIP,
}


class MockHTTPHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        body = (
            b"<html><head><title>AW Mock</title></head>"
            b"<body><h1>AmigaWeb Mock HTTP</h1><p>OK</p></body></html>"
        )
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *args):
        pass


class MockFTPServer(threading.Thread):
    def __init__(self):
        super().__init__(daemon=True)
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(8)
        self.port = self.srv.getsockname()[1]
        self.stop_ev = threading.Event()

    def run(self):
        self.srv.settimeout(0.5)
        while not self.stop_ev.is_set():
            try:
                conn, _ = self.srv.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            threading.Thread(target=self.handle_client, args=(conn,), daemon=True).start()

    def handle_client(self, conn):
        data_srv = None
        try:
            conn.sendall(b"220 AmigaMockFTP ready\r\n")
            with conn.makefile("r", encoding="utf-8", errors="replace", newline="\r\n") as f:
                while True:
                    line = f.readline()
                    if not line:
                        break
                    line = line.strip()
                    if not line:
                        continue
                    print(f"[MOCK-FTP] {line}", flush=True)
                    parts = line.split(" ", 1)
                    cmd = parts[0].upper()
                    arg = parts[1].strip() if len(parts) > 1 else ""
                    if cmd == "USER":
                        conn.sendall(b"331 User OK\r\n")
                    elif cmd == "PASS":
                        conn.sendall(b"230 Login OK\r\n")
                    elif cmd == "SYST":
                        conn.sendall(b"215 UNIX Type: L8\r\n")
                    elif cmd == "PWD":
                        conn.sendall(b'257 "/" is current dir\r\n')
                    elif cmd == "CWD":
                        conn.sendall(b"250 CWD OK\r\n")
                    elif cmd == "TYPE":
                        conn.sendall(b"200 Type set\r\n")
                    elif cmd == "FEAT":
                        conn.sendall(b"211 End\r\n")
                    elif cmd == "EPSV":
                        conn.sendall(b"502 Use PASV\r\n")
                    elif cmd == "PASV":
                        if data_srv:
                            data_srv.close()
                        data_srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
                        data_srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                        data_srv.bind(("127.0.0.1", 0))
                        data_srv.listen(1)
                        data_srv.settimeout(15.0)
                        dp = data_srv.getsockname()[1]
                        p1, p2 = (dp >> 8) & 0xFF, dp & 0xFF
                        # Advertise SLIRP host alias 10.0.2.2
                        conn.sendall(f"227 Entering Passive Mode (10,0,2,2,{p1},{p2}).\r\n".encode())
                    elif cmd == "SIZE":
                        key = arg.lstrip("/")
                        if key in FTP_FILES:
                            conn.sendall(f"213 {len(FTP_FILES[key])}\r\n".encode())
                        else:
                            conn.sendall(b"550 Not found\r\n")
                    elif cmd in ("LIST", "NLST"):
                        if not data_srv:
                            conn.sendall(b"425 Use PASV\r\n")
                            continue
                        conn.sendall(b"150 Opening listing\r\n")
                        dc, _ = data_srv.accept()
                        listing = "".join(
                            f"-rw-r--r-- 1 amiga users {len(b)} Dec 25 10:00 {n}\r\n"
                            for n, b in FTP_FILES.items()
                        ).encode()
                        dc.sendall(listing)
                        dc.close()
                        data_srv.close()
                        data_srv = None
                        conn.sendall(b"226 Listing complete\r\n")
                    elif cmd == "RETR":
                        key = arg.lstrip("/")
                        if key not in FTP_FILES or not data_srv:
                            conn.sendall(b"550 File not found\r\n")
                            continue
                        conn.sendall(b"150 Opening binary data\r\n")
                        dc, _ = data_srv.accept()
                        dc.sendall(FTP_FILES[key])
                        dc.close()
                        data_srv.close()
                        data_srv = None
                        conn.sendall(b"226 Transfer complete\r\n")
                    elif cmd == "QUIT":
                        conn.sendall(b"221 Bye\r\n")
                        break
                    else:
                        conn.sendall(b"200 OK\r\n")
        except Exception as e:
            print(f"[MOCK-FTP-ERR] {e}", flush=True)
        finally:
            if data_srv:
                data_srv.close()
            conn.close()


class MockIRCServer(threading.Thread):
    def __init__(self):
        super().__init__(daemon=True)
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(4)
        self.port = self.srv.getsockname()[1]
        self.stop_ev = threading.Event()
        self.received_msgs = []

    def run(self):
        self.srv.settimeout(0.5)
        while not self.stop_ev.is_set():
            try:
                conn, _ = self.srv.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            threading.Thread(target=self.handle_client, args=(conn,), daemon=True).start()

    def handle_client(self, conn):
        nick = "amiga"
        try:
            with conn.makefile("r", encoding="utf-8", errors="replace", newline="\r\n") as f:
                while True:
                    line = f.readline()
                    if not line:
                        break
                    line = line.strip()
                    if line.startswith("NICK "):
                        nick = line[5:].strip()
                    elif line.startswith("USER "):
                        conn.sendall(f":mock.irc 001 {nick} :Welcome to AmigaMockIRC\r\n".encode())
                    elif line.startswith("JOIN "):
                        chan = line[5:].strip().split()[0]
                        conn.sendall(f":{nick}!u@h JOIN {chan}\r\n".encode())
                        conn.sendall(f":mock.irc 332 {nick} {chan} :AmigaOS68k IRC Mock Topic\r\n".encode())
                        conn.sendall(f":mock.irc 353 {nick} = {chan} :{nick} @mockbot\r\n".encode())
                        conn.sendall(f":mock.irc 366 {nick} {chan} :End of /NAMES\r\n".encode())
                        conn.sendall(f":mockbot!b@h PRIVMSG {chan} :Welcome to {chan}, {nick}!\r\n".encode())
                    elif line.startswith("PING "):
                        tok = line[5:].strip()
                        conn.sendall(f":mock.irc PONG mock.irc :{tok}\r\n".encode())
                    elif line.startswith("PRIVMSG "):
                        self.received_msgs.append(line)
                    elif line.startswith("QUIT"):
                        break
        except Exception:
            pass
        finally:
            conn.close()


class MockTelnetServer(threading.Thread):
    def __init__(self):
        super().__init__(daemon=True)
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(4)
        self.port = self.srv.getsockname()[1]
        self.stop_ev = threading.Event()

    def run(self):
        self.srv.settimeout(0.5)
        while not self.stop_ev.is_set():
            try:
                conn, _ = self.srv.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            threading.Thread(target=self.handle_client, args=(conn,), daemon=True).start()

    def handle_client(self, conn):
        try:
            # IAC DO NAWS (31) + banner
            conn.sendall(bytes([255, 253, 31]) + b"AMITELNET-MOCK-OK\r\n")
            conn.settimeout(2.0)
            for _ in range(5):
                try:
                    data = conn.recv(256)
                    if not data:
                        break
                    # Echo non-IAC printable bytes
                    txt = bytes(b for b in data if 32 <= b < 127 or b in (10, 13))
                    if txt:
                        conn.sendall(b"ECHO:" + txt + b"\r\n")
                except socket.timeout:
                    break
        except Exception:
            pass
        finally:
            conn.close()


def set_pdeathsig():
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGKILL)
    except Exception:
        pass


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
        time.sleep(0.005)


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


def run_cmd(proc, log_buf, cmd, expects, timeout_s=60):
    send_line(proc, cmd)
    out, hit = read_until(proc, "1.SYS:>", timeout_s, log_buf=log_buf)
    if not hit:
        raise RuntimeError(f"Timeout waiting for prompt after: {cmd}")
    for exp in expects:
        if exp not in out:
            raise RuntimeError(f"Command '{cmd}' missing '{exp}' (got: {out!r})")
    return out


def main():
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(128 + signal.SIGTERM))
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()
    os.makedirs(args.png_dir, exist_ok=True)

    http_srv = ThreadingHTTPServer(("127.0.0.1", 0), MockHTTPHandler)
    http_port = http_srv.server_address[1]
    threading.Thread(target=http_srv.serve_forever, daemon=True).start()
    ftp_srv = MockFTPServer(); ftp_srv.start()
    irc_srv = MockIRCServer(); irc_srv.start()
    tn_srv = MockTelnetServer(); tn_srv.start()

    print(f"[AW-QEMU] Mock servers: HTTP={http_port} FTP={ftp_srv.port} IRC={irc_srv.port} TELNET={tn_srv.port}")

    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    vars_path = "/tmp/OVMF_VARS_AW.fd"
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
    p = subprocess.Popen(
        cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        preexec_fn=set_pdeathsig, bufsize=0
    )
    try:
        _, ok = read_until(p, "1.SYS:>", 75, log_buf=full_log)
        if not ok:
            raise RuntimeError("Did not reach AmigaDOS prompt")

        # 1. AmigaWeb 1.2 Memory DevTools screenshot + [AMIGAWEB-MEM] + [AMIGAWEB-PERF] stats
        send_line(p, "AmigaWeb --mem-stats --perf-stats --open-devtools --devtools-memory --hold-ms 2500 --url SYS:Samples/Web/sample.md")
        out_aw, hit_ready = read_until(p, "[AMIGAWEB-READY]", 75, log_buf=full_log)
        if not hit_ready:
            raise RuntimeError("AmigaWeb sample.md did not print [AMIGAWEB-READY]")
        time.sleep(0.8)
        capture_png(args.png_dir, "amigaweb_mem_devtools")
        out_aw2, hit_prompt = read_until(p, "1.SYS:>", 45, log_buf=full_log)
        combined_aw = out_aw + out_aw2
        if not hit_prompt or "[AMIGAWEB-MEM]" not in combined_aw or "[AMIGAWEB-PERF]" not in combined_aw:
            raise RuntimeError("AmigaWeb missing [AMIGAWEB-MEM] or [AMIGAWEB-PERF] output")

        # 2. about:memory + about:plugins + --low-mem + DataTypes v47.3 native viewers + --js-engine mujs + FTP + JSON + CSV + dir
        run_cmd(p, full_log, "AmigaWeb --low-mem --mem-stats --hold-ms 150 --url about:memory", ["[AMIGAWEB-MEM]", "[AMIGAWEB-READY]"], 90)
        run_cmd(p, full_log, "AmigaWeb --no-spawn --dump-dom --hold-ms 150 --url about:plugins", ["WebAccel", "SYS_AMIGA_LVO op 25", "[AMIGAWEB-READY]"], 90)
        run_cmd(p, full_log, "AmigaWeb --no-spawn --dump-dom --hold-ms 150 --url SYS:Samples/Web/sample.sqlite", ["sqlite", "[AMIGAWEB-READY]"], 90)
        run_cmd(p, full_log, "AmigaWeb --no-spawn --dump-dom --hold-ms 150 --url SYS:Samples/Web/sample.docx", ["office", "[AMIGAWEB-READY]"], 90)
        run_cmd(p, full_log, f"AmigaWeb --no-spawn --js-engine mujs --mem-stats --hold-ms 150 --url http://10.0.2.2:{http_port}/sample.html", ["[AMIGAWEB-READY]"], 90)
        run_cmd(p, full_log, f"AmigaWeb --mem-stats --hold-ms 150 --url ftp://anonymous:pass@10.0.2.2:{ftp_srv.port}/", ["[AMIGAWEB-READY]", "http=FTP", "status=221"], 90)
        run_cmd(p, full_log, "AmigaWeb --hold-ms 150 --url SYS:Samples/Web/sample.json", ["[AMIGAWEB-READY]"], 90)
        run_cmd(p, full_log, "AmigaWeb --hold-ms 150 --url SYS:Samples/Web/sample.csv", ["[AMIGAWEB-READY]"], 90)
        run_cmd(p, full_log, "AmigaWeb --hold-ms 150 --url SYS:Samples/Web", ["[AMIGAWEB-READY]"], 90)

        # 3. AmigaWebIRC live mock IRC + GUI screenshot
        send_line(p, f'AmigaWebIRC --no-tls --server 10.0.2.2 --port {irc_srv.port} --nick amiga60 --channel #amiga --send "Hello from AmigaOS68k" --hold-ms 4500')
        _, hit_irc = read_until(p, "[AMIGAWEBIRC-READY]", 60, log_buf=full_log)
        if not hit_irc:
            raise RuntimeError("AmigaWebIRC did not print [AMIGAWEBIRC-READY]")
        time.sleep(1.0)
        capture_png(args.png_dir, "amigawebirc_workbench")
        read_until(p, "1.SYS:>", 45, log_buf=full_log)

        # 4. AmiTelnet live mock Telnet (IAC DO NAWS + banner)
        run_cmd(p, full_log, f'AmiTelnet 10.0.2.2 -p {tn_srv.port} --send "hello" --timeout 3000', ["AMITELNET-MOCK-OK"], 45)

        # 5. AmigaFTP60 passive download (readme.txt, good.zip, evil.zip)
        run_cmd(p, full_log, f"AmigaFTP60 get 10.0.2.2 anonymous pass readme.txt RAM:ftp_test.txt {ftp_srv.port} passive", ["Downloaded"], 60)
        run_cmd(p, full_log, "Type RAM:ftp_test.txt", ["AmigaFTP60 PASV download OK!"], 30)
        run_cmd(p, full_log, f"AmigaFTP60 get 10.0.2.2 anonymous pass good.zip RAM:good.zip {ftp_srv.port} passive", ["Downloaded"], 60)
        run_cmd(p, full_log, f"AmigaFTP60 get 10.0.2.2 anonymous pass evil.zip RAM:evil.zip {ftp_srv.port} passive", ["Downloaded"], 60)

        # 6. AmiJS (MuJS 1.3.12)
        run_cmd(p, full_log, 'AmiJS -e "print(21*2)"', ["42"], 45)

        # 7. AmiWork --version, safe ZIP extract, traversal ZIP reject
        run_cmd(p, full_log, "AmiWork --version", ["AmiWork 1.0"], 45)
        run_cmd(p, full_log, "AmiWork --extract RAM:good.zip RAM:ok_ext", ["Extracted 1 file"], 45)
        run_cmd(p, full_log, "AmiWork --extract RAM:evil.zip RAM:bad_ext", ["Unsafe ZIP entry"], 45)

        # 8. AmigaMarkdown, AmigaJSON, AmigaPDF
        run_cmd(p, full_log, "AmigaMarkdown --to-html SYS:Samples/Web/sample.md", ["<h1>AmigaWork Markdown Demo</h1>"], 45)
        run_cmd(p, full_log, "AmigaJSON --validate SYS:Samples/Web/sample.json", ["JSON: VALID"], 45)
        run_cmd(p, full_log, "AmigaPDF --info SYS:Samples/Web/sample.pdf", ["PDF version=1.4", "pages=1"], 45)

        # 9. DTInfo on all 6 new DataTypes v47.3 samples + MultiView sample.sqlite screenshot
        new_dts = [
            ("sample.md", "markdown"),
            ("sample.rtf", "office"),
            ("sample.docx", "office"),
            ("sample.sqlite", "sqlite"),
            ("sample.csv", "csv"),
            ("sample.yaml", "yaml"),
        ]
        for wf, expected_dt in new_dts:
            out = run_cmd(p, full_log, f"DTInfo SYS:Samples/Web/{wf}", [f"DataType: {expected_dt} "], 25)
            _ = out

        send_line(p, "MultiView SYS:Samples/Web/sample.sqlite")
        read_until(p, "1.SYS:>", 25, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "multiview_office_sqlite_dt")

        # 10. Clean Shutdown
        send_line(p, "Shutdown")
        p.wait(timeout=25)

        joined = "".join(full_log)
        if "[68060 MMU FAULT]" in joined:
            raise RuntimeError("Detected [68060 MMU FAULT] during QEMU run!")
        print("\n[AW-QEMU] Checking mock IRC received messages:", irc_srv.received_msgs)
        if not any("Hello from AmigaOS68k" in m for m in irc_srv.received_msgs):
            raise RuntimeError("MockIRCServer did not receive AmigaWebIRC PRIVMSG")
        print("[AW-QEMU] ALL CHECKS PASSED (0 MMU faults)!")
    finally:
        http_srv.shutdown()
        ftp_srv.stop_ev.set()
        irc_srv.stop_ev.set()
        tn_srv.stop_ev.set()
        if p.poll() is None:
            p.terminate()
            try:
                p.wait(timeout=5)
            except subprocess.TimeoutExpired:
                p.kill()
        if os.path.exists(MON_SOCK):
            os.remove(MON_SOCK)
        if os.path.exists(vars_path):
            os.remove(vars_path)


if __name__ == "__main__":
    main()
