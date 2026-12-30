#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF verification for clean-room Epson, HP, and Canon
USB & WiFi printer drivers over Intel e1000e + SLIRP networking:
  - Mock Epson EcoTank ET-2850 (HTTP/IPP 2.0 + Raw TCP 9100)
  - Mock HP LaserJet Pro M404dn (HTTP/IPP 2.0 + Raw TCP 9100)
  - Mock Canon PIXMA TS6420 (AirPrint HTTP/IPP 2.0 + Canon BJNP UDP/TCP)
  - Discovery via PrinterPrefs DISCOVER host:port and STATUS
  - 6 live WiFi print jobs (ESC/P-R, ESC/P2, PCL3GUI, PCL5c, BJC, PWG RaS2)
  - 3 USB/spooler jobs checking printer_spool.kmod v1.2 format detection
  - Workbench Printer Preferences GUI screenshot (printer_prefs_vendors.png)
  - Zero [68060 MMU FAULT] lines across the full serial log
"""
import argparse
import http.server
import os
import select
import socket
import socketserver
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
MON_SOCK = "/tmp/qemu_vprn_mon.sock"


def ipp_attr(tag, name, val_bytes):
    nb = name.encode("ascii") if name else b""
    return bytes([tag]) + struct.pack(">H", len(nb)) + nb + struct.pack(">H", len(val_bytes)) + val_bytes


def ipp_parse_req(body):
    if len(body) < 9:
        return None
    op_id = struct.unpack(">H", body[2:4])[0]
    req_id = struct.unpack(">I", body[4:8])[0]
    pos = 8
    last_name = ""
    attrs = {}
    while pos < len(body):
        tag = body[pos]
        pos += 1
        if tag == 0x03:
            return {"op_id": op_id, "req_id": req_id, "attrs": attrs, "doc": body[pos:]}
        if tag <= 0x0F:
            last_name = ""
            continue
        if pos + 2 > len(body):
            break
        nlen = struct.unpack(">H", body[pos:pos + 2])[0]
        pos += 2
        if nlen > 0:
            last_name = body[pos:pos + nlen].decode("latin1", errors="replace")
        pos += nlen
        if pos + 2 > len(body):
            break
        vlen = struct.unpack(">H", body[pos:pos + 2])[0]
        pos += 2
        val = body[pos:pos + vlen]
        pos += vlen
        attrs[last_name] = val.decode("latin1", errors="replace")
    return {"op_id": op_id, "req_id": req_id, "attrs": attrs, "doc": b""}


def ipp_build_resp(req_id, model, name, fmts, job_id=None):
    out = bytearray(struct.pack(">BBHI", 2, 0, 0x0000, req_id))
    out += bytes([0x01])  # operation-attributes
    out += ipp_attr(0x47, "attributes-charset", b"utf-8")
    out += ipp_attr(0x48, "attributes-natural-language", b"en")
    out += bytes([0x04])  # printer-attributes
    out += ipp_attr(0x23, "printer-state", struct.pack(">I", 3))
    out += ipp_attr(0x44, "printer-state-reasons", b"none")
    out += ipp_attr(0x42, "printer-name", name.encode("ascii"))
    out += ipp_attr(0x41, "printer-make-and-model", model.encode("ascii"))
    for i, f in enumerate(fmts):
        out += ipp_attr(0x49, "document-format-supported" if i == 0 else None, f.encode("ascii"))
    if job_id is not None:
        out += bytes([0x02])  # job-attributes
        out += ipp_attr(0x21, "job-id", struct.pack(">I", job_id))
        out += ipp_attr(0x23, "job-state", struct.pack(">I", 9))
    out += bytes([0x03])
    return bytes(out)


class ReusableTCPServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def start_ipp_server(name, model, fmts, jobs_list):
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_POST(self):
            clen = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(clen)
            parsed = ipp_parse_req(body)
            if not parsed:
                self.send_response(400)
                self.end_headers()
                return
            jid = None
            if parsed["op_id"] == 0x0002:
                jid = len(jobs_list) + 1
                jobs_list.append(parsed)
                print(f"\n[MOCK-IPP:{name}] Print-Job #{jid} fmt={parsed['attrs'].get('document-format')} len={len(parsed['doc'])} B")
            resp = ipp_build_resp(parsed["req_id"], model, name, fmts, job_id=jid)
            self.send_response(200)
            self.send_header("Content-Type", "application/ipp")
            self.send_header("Content-Length", str(len(resp)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(resp)

        def log_message(self, fmt, *args):
            pass

    srv = ReusableTCPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def start_raw9100_server(name, jobs_list):
    class Handler(socketserver.BaseRequestHandler):
        def handle(self):
            chunks = []
            self.request.settimeout(3.0)
            while True:
                try:
                    d = self.request.recv(4096)
                    if not d:
                        break
                    chunks.append(d)
                except socket.timeout:
                    break
            data = b"".join(chunks)
            if data:
                jobs_list.append(data)
                print(f"\n[MOCK-9100:{name}] Received job #{len(jobs_list)} ({len(data)} B)")

    srv = ReusableTCPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv, srv.server_address[1]


def recv_exact(sock, n):
    buf = bytearray()
    while len(buf) < n:
        ch = sock.recv(n - len(buf))
        if not ch:
            return None
        buf.extend(ch)
    return bytes(buf)


def start_bjnp_server(bjnp_state, stop_evt):
    udp_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp_sock.bind(("127.0.0.1", 0))
    udp_sock.settimeout(0.3)
    port = udp_sock.getsockname()[1]

    def udp_loop():
        id_str = b"MFG:Canon;MDL:PIXMA TS6420;CMD:BJL,URF;"
        while not stop_evt.is_set():
            try:
                data, addr = udp_sock.recvfrom(512)
            except socket.timeout:
                continue
            except OSError:
                break
            if len(data) >= 16 and data[:4] == b"BJNP" and data[5] == 0x01:
                seq = struct.unpack(">I", data[6:10])[0]
                rep = b"BJNP" + bytes([0x81, 0x01]) + struct.pack(">IHI", seq, 0, len(id_str)) + id_str
                udp_sock.sendto(rep, addr)
                print(f"\n[MOCK-BJNP] UDP Discover replied to {addr}")

    class TCPHandler(socketserver.BaseRequestHandler):
        def handle(self):
            self.request.settimeout(5.0)
            job_buf = bytearray()
            cmds = []
            while True:
                try:
                    hdr = recv_exact(self.request, 16)
                except socket.timeout:
                    break
                if not hdr or hdr[:4] != b"BJNP":
                    break
                _typ, cmd = hdr[4], hdr[5]
                seq, _sess, plen = struct.unpack(">IHI", hdr[6:16])
                payload = recv_exact(self.request, plen) if plen > 0 else b""
                if payload is None:
                    break
                cmds.append(cmd)
                if cmd == 0x21:
                    job_buf.extend(payload)
                ack = b"BJNP" + bytes([0x81, cmd]) + struct.pack(">IHI", seq, 0x0042, 0)
                self.request.sendall(ack)
                if cmd == 0x11:
                    break
            if cmds:
                bjnp_state.append({"cmds": cmds, "data": bytes(job_buf)})
                print(f"\n[MOCK-BJNP] TCP job cmds={[hex(c) for c in cmds]} data={len(job_buf)} B")

    tcp_srv = ReusableTCPServer(("127.0.0.1", port), TCPHandler)
    threading.Thread(target=udp_loop, daemon=True).start()
    threading.Thread(target=tcp_srv.serve_forever, daemon=True).start()
    return udp_sock, tcp_srv, port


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

    epson_ipp_jobs, epson_9100_jobs = [], []
    hp_ipp_jobs, hp_9100_jobs = [], []
    canon_ipp_jobs, canon_bjnp_jobs = [], []
    stop_evt = threading.Event()

    e_ipp_srv, e_ipp_port = start_ipp_server(
        "Epson_ET2850", "Epson EcoTank ET-2850",
        ["application/pdf", "image/pwg-raster", "application/octet-stream"],
        epson_ipp_jobs,
    )
    e_raw_srv, e_raw_port = start_raw9100_server("Epson_9100", epson_9100_jobs)
    h_ipp_srv, h_ipp_port = start_ipp_server(
        "HP_M404dn", "HP LaserJet Pro M404dn",
        ["application/pdf", "application/vnd.hp-pcl", "image/pwg-raster"],
        hp_ipp_jobs,
    )
    h_raw_srv, h_raw_port = start_raw9100_server("HP_9100", hp_9100_jobs)
    c_ipp_srv, c_ipp_port = start_ipp_server(
        "Canon_TS6420", "Canon PIXMA TS6420",
        ["application/pdf", "image/pwg-raster", "image/urf"],
        canon_ipp_jobs,
    )
    c_udp_sock, c_tcp_srv, c_bjnp_port = start_bjnp_server(canon_bjnp_jobs, stop_evt)

    print(
        f"[MOCKS] Epson IPP={e_ipp_port} 9100={e_raw_port} | "
        f"HP IPP={h_ipp_port} 9100={h_raw_port} | "
        f"Canon IPP={c_ipp_port} BJNP={c_bjnp_port}"
    )

    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    vars_path = "/tmp/OVMF_VARS_VENDOR_PRN.fd"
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
        if not ok or "[NET] Online:" not in log:
            print("FAIL: Workbench 3.2 or network did not come online")
            sys.exit(1)
        _, ok = read_until(p, "1.SYS:>", 45, acc=log, log_buf=full_log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt")
            sys.exit(1)

        cmds = [
            ("IfConfig", ["10.0.2.15"], 20),
            ("Dir SYS:Devs/Printers", [
                "Epson_ESCP2", "Epson_ESCPR", "HP_PCL3_DeskJet",
                "HP_PCL5_LaserJet", "Canon_BJC_PIXMA", "Canon_AirPrint_PWG",
            ], 20),
            ("PrinterPrefs DRIVERS", [
                "Graphics PDF 1.4", "Epson ESC/P2", "Epson ESC/P-R",
                "HP PCL 3 / GUI", "HP PCL 5c / PJL", "Canon BJ/BJC/PIXMA", "Canon AirPrint PWG",
            ], 20),
            (f"PrinterPrefs DISCOVER 10.0.2.2:{e_ipp_port}", ["Epson", "IPP"], 25),
            (f"PrinterPrefs DISCOVER 10.0.2.2:{h_ipp_port}", ["HP", "IPP"], 25),
            (f"PrinterPrefs DISCOVER 10.0.2.2:{c_bjnp_port}", ["Canon", "BJNP"], 25),
            (f"PrinterPrefs STATUS HOST 10.0.2.2 TRANSPORT IPP NETPORT {e_ipp_port}", ["state=3", "Epson"], 25),
        ]
        for line, expects, tmo in cmds:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", tmo, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout waiting for prompt after '{line}'")
                sys.exit(1)
            for exp in expects:
                if exp not in out:
                    print(f"FAIL: '{line}' missing expected token '{exp}'")
                    sys.exit(1)

        # Pre-print Print Preview & Output Settings Requester deferral checks (MUST transmit 0 bytes!)
        req_tests = [
            (
                f"PrintFiles SYS:Samples/boing.ilbm DRIVER EPSON_ESCPR TRANSPORT IPP HOST 10.0.2.2 NETPORT {e_ipp_port} REQUEST",
                "print_requester_epson",
                epson_ipp_jobs,
                "Epson colour IPP",
            ),
            (
                f"PrintFiles SYS:Samples/boing.ilbm DRIVER HP_PCL5 TRANSPORT RAW9100 HOST 10.0.2.2 NETPORT {h_raw_port} BW REQUEST",
                "print_requester_hp_mono",
                hp_9100_jobs,
                "HP PCL5 mono RAW9100",
            ),
            (
                f"PrintFiles SYS:Samples/boing.ilbm DRIVER CANON_PWG TRANSPORT IPP HOST 10.0.2.2 NETPORT {c_ipp_port} LANDSCAPE REQUEST",
                "print_requester_canon",
                canon_ipp_jobs,
                "Canon PWG landscape IPP",
            ),
        ]
        for line, shot_name, job_list, label in req_tests:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", 30, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout waiting for prompt after REQUEST '{line}'")
                sys.exit(1)
            if "PrintRequester:" not in out:
                print(f"FAIL: '{line}' missing 'PrintRequester:' token (got: {out!r})")
                sys.exit(1)
            time.sleep(0.8)
            assert len(job_list) == 0, f"FAIL: {label} transmitted {len(job_list)} job(s) BEFORE user confirmed Print!"
            capture_png(args.png_dir, shot_name)
            print(f"[REQ-CHECK] PASS: {label} deferred printing (0 bytes sent), captured {shot_name}.png")

        # 6 live WiFi print jobs + 3 USB/spooler jobs
        cmds = [
            (f"PrintFiles SYS:Samples/boing.ilbm DRIVER EPSON_ESCPR TRANSPORT IPP HOST 10.0.2.2 NETPORT {e_ipp_port}", ["via=IPP", "st=0x0000"], 45),
            (f"PrintFiles SYS:Samples/boing.ilbm DRIVER EPSON_ESCP2 TRANSPORT RAW9100 HOST 10.0.2.2 NETPORT {e_raw_port}", ["via=RAW9100", "OK"], 45),
            (f"PrintFiles SYS:Samples/boing.ilbm DRIVER HP_PCL3 TRANSPORT IPP HOST 10.0.2.2 NETPORT {h_ipp_port}", ["via=IPP", "st=0x0000"], 45),
            (f"PrintFiles SYS:Samples/boing.ilbm DRIVER HP_PCL5 TRANSPORT RAW9100 HOST 10.0.2.2 NETPORT {h_raw_port}", ["via=RAW9100", "OK"], 45),
            (f"PrintFiles SYS:Samples/boing.ilbm DRIVER CANON_BJC TRANSPORT BJNP HOST 10.0.2.2 NETPORT {c_bjnp_port}", ["via=BJNP", "OK"], 45),
            (f"PrintFiles SYS:Samples/boing.ilbm DRIVER CANON_PWG TRANSPORT IPP HOST 10.0.2.2 NETPORT {c_ipp_port}", ["via=IPP", "st=0x0000"], 45),
            # 3 USB/spooler jobs checking printer_spool.kmod v1.2 format detection
            ("PrintFiles SYS:Samples/boing.ilbm DRIVER EPSON_ESCPR TRANSPORT USB", ["Epson-ESCP", "via=USB"], 30),
            ("PrintFiles SYS:Samples/boing.ilbm DRIVER HP_PCL5 TRANSPORT USB", ["HP-PCL", "via=USB"], 30),
            ("PrintFiles SYS:Samples/boing.ilbm DRIVER CANON_BJC TRANSPORT USB", ["Canon-BJ", "via=USB"], 30),
        ]

        for line, expects, tmo in cmds:
            send_line(p, line)
            out, hit = read_until(p, "1.SYS:>", tmo, log_buf=full_log)
            if not hit:
                print(f"FAIL: timeout waiting for prompt after '{line}'")
                sys.exit(1)
            for exp in expects:
                if exp not in out:
                    print(f"FAIL: '{line}' missing expected token '{exp}'")
                    sys.exit(1)

        # Open PrinterPrefs GUI configured for Epson ESC/P-R WiFi IPP and screenshot it
        send_line(p, f"PrinterPrefs DRIVER EPSON_ESCPR TRANSPORT IPP HOST 10.0.2.2 NETPORT {e_ipp_port}")
        read_until(p, "1.SYS:>", 20, log_buf=full_log)
        send_line(p, "PrinterPrefs")
        read_until(p, "1.SYS:>", 20, log_buf=full_log)
        time.sleep(1.0)
        capture_png(args.png_dir, "printer_prefs_vendors")

        send_line(p, "Shutdown")
        p.wait(timeout=20)

        # Host-side exact protocol & PDL magic assertions
        assert len(epson_ipp_jobs) == 1, f"Expected 1 Epson IPP job, got {len(epson_ipp_jobs)}"
        ej = epson_ipp_jobs[0]
        assert ej["op_id"] == 0x0002
        assert ej["doc"].startswith(b"\x00\x00\x00\x1B\x01@EJL 1284.4"), f"Bad Epson ESC/P-R head: {ej['doc'][:32]!r}"
        assert b"REMOTE1" in ej["doc"], "Epson ESC/P-R missing REMOTE1"

        assert len(epson_9100_jobs) == 1, f"Expected 1 Epson 9100 job, got {len(epson_9100_jobs)}"
        assert epson_9100_jobs[0].startswith(b"\x1B@\x1B(G"), f"Bad Epson ESC/P2 head: {epson_9100_jobs[0][:16]!r}"

        assert len(hp_ipp_jobs) == 1, f"Expected 1 HP IPP job, got {len(hp_ipp_jobs)}"
        hj = hp_ipp_jobs[0]
        assert hj["op_id"] == 0x0002
        assert b"@PJL ENTER LANGUAGE=PCL3GUI" in hj["doc"], "HP PCL3 missing PJL header"
        assert b"\x1BE" in hj["doc"], "HP PCL3 missing ESC E (0x1B 0x45)"

        assert len(hp_9100_jobs) == 1, f"Expected 1 HP 9100 job, got {len(hp_9100_jobs)}"
        assert hp_9100_jobs[0].startswith(b"\x1B%-12345X@PJL"), "HP PCL5 missing UEL+@PJL"
        assert b"RENDERMODE=COLOR" in hp_9100_jobs[0], "HP PCL5 missing RENDERMODE=COLOR"
        assert b"\x1B*v6W" in hp_9100_jobs[0], "HP PCL5 missing CID ESC *v6W"

        assert len(canon_bjnp_jobs) == 1, f"Expected 1 Canon BJNP job, got {len(canon_bjnp_jobs)}"
        cb = canon_bjnp_jobs[0]
        assert cb["cmds"][0] == 0x10 and 0x21 in cb["cmds"] and cb["cmds"][-1] == 0x11, f"Bad BJNP cmds: {cb['cmds']}"
        assert cb["data"].startswith(b"\x1B[K"), f"Bad Canon BJC head: {cb['data'][:16]!r}"
        assert b"BJLSTART" in cb["data"], "Canon BJC missing BJLSTART"

        assert len(canon_ipp_jobs) == 1, f"Expected 1 Canon AirPrint IPP job, got {len(canon_ipp_jobs)}"
        cj = canon_ipp_jobs[0]
        assert cj["op_id"] == 0x0002
        assert cj["attrs"].get("document-format") == "image/pwg-raster", f"Bad Canon mime: {cj['attrs']}"
        assert cj["doc"].startswith(b"RaS2") and len(cj["doc"]) > 1800, f"Bad PWG RaS2 len={len(cj['doc'])}"

        joined = "".join(full_log)
        faults = joined.count("[68060 MMU FAULT]")
        assert faults == 0, f"FAIL: {faults} [68060 MMU FAULT] occurrences!"

        print("\n=====================================================================")
        print("  VENDOR PRINTERS (EPSON + HP + CANON USB & WIFI) QEMU TEST PASSED!")
        print("=====================================================================")
    finally:
        stop_evt.set()
        if p.poll() is None:
            p.kill()
        for srv in (e_ipp_srv, e_raw_srv, h_ipp_srv, h_raw_srv, c_ipp_srv, c_tcp_srv):
            try:
                srv.shutdown()
                srv.server_close()
            except Exception:
                pass
        try:
            c_udp_sock.close()
        except Exception:
            pass
        for f in (MON_SOCK, vars_path):
            if os.path.exists(f):
                os.remove(f)


if __name__ == "__main__":
    main()
