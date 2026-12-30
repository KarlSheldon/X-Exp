#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF verification for Wave 3 clean-room Canon, HP & Epson
USB and WiFi (eSCL AirScan + BJNP-Scan) scanners, all 10 GID_PICTURE encoders,
crop + exact pixel scale, direct Scan-to-PDF, Copy-to-Printer (+ requester deferral),
ScannerPrefs & Scanner Workbench GUI apps, and NDK Example 09 (scanner.device LVOs).
"""
import argparse
import http.server
import io
import os
import select
import socket
import socketserver
import struct
import subprocess
import sys
import threading
import time

from PIL import Image, ImageDraw

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
USB_IMG = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
MON_SOCK = "/tmp/qemu_scan_mon.sock"


class ReusableTCPServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def make_test_png(w=160, h=120, label="ESCL"):
    img = Image.new("RGB", (w, h), (245, 245, 242))
    dr = ImageDraw.Draw(img)
    dr.rectangle([2, 2, w - 3, h - 3], outline=(24, 42, 72), width=3)
    dr.rectangle([10, 10, w - 11, 30], fill=(32, 74, 135))
    dr.text((16, 15), f"{label} AirScan Chart", fill=(255, 255, 255))
    cols = [(220, 40, 40), (235, 185, 30), (45, 175, 75), (40, 170, 205), (55, 90, 200), (175, 65, 170)]
    bw = (w - 24) // 6
    for i, c in enumerate(cols):
        dr.rectangle([12 + i * bw, 42, 12 + (i + 1) * bw - 2, 70], fill=c)
    for x in range(12, w - 12):
        g = int((x - 12) * 255 / max(1, w - 24))
        dr.line([(x, 78), (x, 92)], fill=(g, g, g))
    for gx in range(12, w - 12, 12):
        dr.line([(gx, 98), (gx, h - 10)], fill=(90, 100, 115))
    buf = io.BytesIO()
    img.save(buf, format="PNG")
    return buf.getvalue()


def start_escl_server(model, tag, jobs_list):
    png_bytes = make_test_png(160, 120, tag)
    caps_xml = (
        '<?xml version="1.0" encoding="UTF-8"?>'
        '<scan:ScannerCapabilities xmlns:pwg="http://www.pwg.org/schemas/2010/12/sm" '
        'xmlns:scan="http://schemas.hp.com/imaging/escl/2011/05/03">'
        f'<pwg:Version>2.6</pwg:Version><pwg:MakeAndModel>{model}</pwg:MakeAndModel>'
        '</scan:ScannerCapabilities>'
    ).encode("utf-8")

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path.startswith("/eSCL/ScannerCapabilities"):
                self.send_response(200)
                self.send_header("Content-Type", "text/xml")
                self.send_header("Content-Length", str(len(caps_xml)))
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(caps_xml)
            elif "NextDocument" in self.path:
                self.send_response(200)
                self.send_header("Content-Type", "image/png")
                self.send_header("Content-Length", str(len(png_bytes)))
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(png_bytes)
                print(f"\n[MOCK-ESCL:{tag}] Served NextDocument ({len(png_bytes)} B PNG)")
            else:
                self.send_response(404)
                self.end_headers()

        def do_POST(self):
            clen = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(clen).decode("utf-8", errors="replace")
            jobs_list.append(body)
            print(f"\n[MOCK-ESCL:{tag}] POST {self.path} ({len(body)} B XML)")
            self.send_response(201)
            self.send_header("Location", "/eSCL/ScanJobs/1")
            self.send_header("Content-Length", "0")
            self.send_header("Connection", "close")
            self.end_headers()

        def do_DELETE(self):
            self.send_response(200)
            self.send_header("Content-Length", "0")
            self.send_header("Connection", "close")
            self.end_headers()

        def log_message(self, fmt, *args):
            pass

    srv = ReusableTCPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def start_bjnp_scan_server(jobs_list, stop_evt):
    udp_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp_sock.bind(("127.0.0.1", 0))
    udp_sock.settimeout(0.3)
    port = udp_sock.getsockname()[1]

    def udp_loop():
        id_str = b"MFG:Canon;MDL:PIXMA LiDE 400;CMD:BJNP;"
        while not stop_evt.is_set():
            try:
                data, addr = udp_sock.recvfrom(512)
            except socket.timeout:
                continue
            except OSError:
                break
            if len(data) >= 16 and data[:4] == b"BJNP" and data[4] == 0x02:
                sess, seq = struct.unpack(">HH", data[8:12])
                rep = b"BJNP" + bytes([0x82, data[5], 0, 0]) + struct.pack(">HHI", sess, seq, len(id_str)) + id_str
                udp_sock.sendto(rep, addr)
                print(f"\n[MOCK-BJNP-SCAN] UDP Discover replied to {addr}")

    def make_raw_payload(w=120, h=90):
        hdr = f"PIXMA {w} {h} 0 150\n".encode("ascii")
        buf = bytearray(hdr)
        for y in range(h):
            for x in range(w):
                if x < 2 or x >= w - 2 or y < 2 or y >= h - 2:
                    buf += bytes([24, 42, 72])
                elif y < h // 3:
                    buf += bytes([200, 50, 50])
                elif y < (2 * h) // 3:
                    buf += bytes([45, 175, 80])
                else:
                    buf += bytes([50, 95, 200])
        return bytes(buf)

    class TCPHandler(socketserver.BaseRequestHandler):
        def handle(self):
            self.request.settimeout(3.0)
            hdr = self.request.recv(16)
            if len(hdr) < 16 or hdr[:4] != b"BJNP":
                return
            _typ, cmd = hdr[4], hdr[5]
            sess, seq, plen = struct.unpack(">HHI", hdr[8:16])
            body = self.request.recv(plen) if plen > 0 else b""
            jobs_list.append(body.decode("ascii", errors="replace"))
            payload = make_raw_payload(120, 90)
            rep = b"BJNP" + bytes([0x82, cmd, 0, 0]) + struct.pack(">HHI", sess, seq, len(payload)) + payload
            self.request.sendall(rep)
            print(f"\n[MOCK-BJNP-SCAN] TCP job cmd=0x{cmd:02x} req={body!r} -> {len(payload)} B")

    tcp_srv = ReusableTCPServer(("127.0.0.1", port), TCPHandler)
    threading.Thread(target=udp_loop, daemon=True).start()
    threading.Thread(target=tcp_srv.serve_forever, daemon=True).start()
    return udp_sock, tcp_srv, port


def ipp_attr(tag, name, val_bytes):
    nb = name.encode("ascii") if name else b""
    return bytes([tag]) + struct.pack(">H", len(nb)) + nb + struct.pack(">H", len(val_bytes)) + val_bytes


def start_ipp_printer_server(jobs_list):
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_POST(self):
            clen = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(clen)
            op_id, req_id = struct.unpack(">HI", body[2:8]) if len(body) >= 8 else (0, 1)
            if op_id == 0x0002:
                jobs_list.append(body)
                print(f"\n[MOCK-IPP-PRN] Copy Print-Job #{len(jobs_list)} ({len(body)} B)")
            resp = bytearray(struct.pack(">BBHI", 2, 0, 0x0000, req_id))
            resp += bytes([0x01])
            resp += ipp_attr(0x47, "attributes-charset", b"utf-8")
            resp += ipp_attr(0x48, "attributes-natural-language", b"en")
            resp += bytes([0x04])
            resp += ipp_attr(0x23, "printer-state", struct.pack(">I", 3))
            resp += ipp_attr(0x42, "printer-name", b"CopyTarget")
            resp += ipp_attr(0x41, "printer-make-and-model", b"Epson EcoTank ET-2850")
            resp += bytes([0x02])
            resp += ipp_attr(0x21, "job-id", struct.pack(">I", max(1, len(jobs_list))))
            resp += ipp_attr(0x23, "job-state", struct.pack(">I", 9))
            resp += bytes([0x03])
            self.send_response(200)
            self.send_header("Content-Type", "application/ipp")
            self.send_header("Content-Length", str(len(resp)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(bytes(resp))

        def log_message(self, fmt, *args):
            pass

    srv = ReusableTCPServer(("127.0.0.1", 0), Handler)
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
    os.makedirs(png_dir, exist_ok=True)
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

    escl_epson_jobs, escl_hp_jobs, escl_canon_jobs = [], [], []
    bjnp_jobs, ipp_jobs = [], []
    stop_evt = threading.Event()

    srv_e, port_e = start_escl_server("Epson ET-2850", "EPSON", escl_epson_jobs)
    srv_h, port_h = start_escl_server("HP ScanJet Pro 2500", "HP", escl_hp_jobs)
    srv_c, port_c = start_escl_server("Canon PIXMA TS8350", "CANON", escl_canon_jobs)
    bjnp_u, bjnp_t, port_b = start_bjnp_scan_server(bjnp_jobs, stop_evt)
    srv_ipp, port_ipp = start_ipp_printer_server(ipp_jobs)

    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    vars_path = "/tmp/OVMF_VARS_SCAN.fd"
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

        cmds = [
            ("Dir SYS:Devs/Scanners", ["Epson_ESCI", "Epson_eSCL", "HP_SCL", "HP_eSCL", "Canon_PIXMA", "Canon_eSCL"], 25),
            ("ScannerPrefs DRIVERS", ["Epson ESC/I", "HP eSCL", "Canon PIXMA"], 20),
            (f"ScannerPrefs DISCOVER 10.0.2.2:{port_e}", ["Epson", "eSCL"], 25),
            (f"ScannerPrefs DISCOVER 10.0.2.2:{port_b}", ["Canon", "BJNP-Scan"], 25),
            ("Scan DRIVER EPSON_ESCI TRANSPORT USB MODE COLOR FILE RAM:usb_scan.png", ["USB scan OK", "saved PNG"], 25),
            (f"Scan DRIVER EPSON_ESCL TRANSPORT ESCL HOST 10.0.2.2 PORT {port_e} MODE COLOR FILE RAM:escl_e.png", ["WiFi eSCL OK", "saved PNG"], 25),
            (f"Scan DRIVER HP_ESCL TRANSPORT ESCL HOST 10.0.2.2 PORT {port_h} MODE GRAY FILE RAM:escl_h.png", ["WiFi eSCL OK", "saved PNG"], 25),
            (f"Scan DRIVER CANON_ESCL TRANSPORT ESCL HOST 10.0.2.2 PORT {port_c} MODE COLOR FILE RAM:escl_c.png", ["WiFi eSCL OK", "saved PNG"], 25),
            (f"Scan DRIVER CANON_PIXMA TRANSPORT BJNP HOST 10.0.2.2 PORT {port_b} MODE COLOR FILE RAM:bjnp_c.png", ["WiFi BJNP-Scan OK", "saved PNG"], 25),
            ("Scan MODE COLOR PDF RAM:direct_scan.pdf", ["saved PDF"], 25),
            ("DTInfo RAM:direct_scan.pdf", ["pdf"], 20),
            ("SYS:NDK/Examples/AmigaOS68k/09_scanner_demo", ["[NDK-09] SCANNER DEVICE + LVO PASS!"], 30),
        ]

        # All 10 picture formats with crop + exact 80x60 pixel scale
        for fmt in ["png", "jpg", "bmp", "ilbm", "gif", "webp", "tga", "pnm", "qoi", "ico"]:
            path = f"RAM:cs.{fmt}"
            cmds.append((
                f"Scan DRIVER EPSON_ESCI TRANSPORT USB MODE COLOR CROP 16,12,120,90 SCALE 80,60 ASPECT OFF FORMAT {fmt} FILE {path}",
                ["80x60", f"'{path}'"], 25
            ))
            cmds.append((f"DTInfo {path}", ["80x60"], 20))

        # Direct Copy -> WiFi IPP printer
        cmds.append((
            f"Scan DRIVER EPSON_ESCI TRANSPORT USB MODE COLOR COPY PRINTER EPSON_ESCPR PRNTRANS IPP PRNHOST 10.0.2.2 PRNPORT {port_ipp}",
            ["Copy->IPP OK"], 25
        ))

        for line, expects, tmo in cmds:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", tmo, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout after '{line}'")
                sys.exit(1)
            for exp in expects:
                if exp not in out:
                    print(f"FAIL: '{line}' missing '{exp}' (got: {out!r})")
                    sys.exit(1)

        if not (escl_epson_jobs and escl_hp_jobs and escl_canon_jobs and bjnp_jobs and len(ipp_jobs) == 1):
            print(f"FAIL: mock counts e={len(escl_epson_jobs)} h={len(escl_hp_jobs)} c={len(escl_canon_jobs)} bjnp={len(bjnp_jobs)} ipp={len(ipp_jobs)}")
            sys.exit(1)

        # Verify deferred Copy Request does NOT send a job before confirmation
        ipp_before = len(ipp_jobs)
        send_line(p, f"Scan DRIVER EPSON_ESCI TRANSPORT USB MODE COLOR REQUEST PRINTER EPSON_ESCPR PRNTRANS IPP PRNHOST 10.0.2.2 PRNPORT {port_ipp}")
        out, hit = read_until(p, "1.SYS:>", 25, log_buf=full_log)
        if not hit or "PrintRequester" not in out:
            print(f"FAIL: Scan REQUEST did not open PrintRequester (out={out!r})")
            sys.exit(1)
        time.sleep(0.8)
        if len(ipp_jobs) != ipp_before:
            print("FAIL: Scan REQUEST dispatched IPP print job before confirmation!")
            sys.exit(1)
        print("\n[CHECK] Scan REQUEST deferred IPP print job (0 new jobs sent before confirm).")
        capture_png(args.png_dir, "scanner_copy_requester")

        # Open ScannerPrefs GUI & capture
        send_line(p, "ScannerPrefs")
        _, hit = read_until(p, "1.SYS:>", 25, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "scanner_prefs")

        # Open Scanner App Colour w/ crop & capture
        send_line(p, "Scanner COLOR CROP 20,16,100,72 SCALE 96,72")
        _, hit = read_until(p, "1.SYS:>", 25, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "scanner_app_colour_crop")

        # Open Scanner App B&W & capture
        send_line(p, "Scanner BW")
        _, hit = read_until(p, "1.SYS:>", 25, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "scanner_app_bw")

        joined = "".join(full_log)
        faults = joined.count("[68060 MMU FAULT]")
        print(f"\n[SUMMARY] QEMU Scanner test finished. MMU faults={faults} (eSCL E={len(escl_epson_jobs)} H={len(escl_hp_jobs)} C={len(escl_canon_jobs)} BJNP={len(bjnp_jobs)} IPP={len(ipp_jobs)})")
        if faults != 0:
            print("FAIL: unexpected MMU faults detected")
            sys.exit(1)
        print("[PASS] ALL WAVE 3 SCANNER QEMU CHECKS PASSED!")
    finally:
        stop_evt.set()
        for sv in (srv_e, srv_h, srv_c, bjnp_t, srv_ipp):
            try:
                sv.shutdown()
                sv.server_close()
            except Exception:
                pass
        try:
            bjnp_u.close()
        except Exception:
            pass
        try:
            p.terminate()
            p.wait(timeout=5)
        except Exception:
            p.kill()
        if os.path.exists(MON_SOCK):
            os.remove(MON_SOCK)


if __name__ == "__main__":
    main()
