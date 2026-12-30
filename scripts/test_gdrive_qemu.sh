#!/usr/bin/env python3
"""
End-to-end Wave 4 verification of Google Drive System Disk Connector (GDRIVE: / GD0: / /mnt/gdrive)
in QEMU Q35 + OVMF against a local HTTPS mock Google Drive REST API v3 + OAuth2 server
using STRICT TLS verification (custom ECDSA P-256 Root CA, NO --insecure).
"""
import argparse
import ctypes
import http.server
import json
import os
import re
import select
import shutil
import signal
import socket
import ssl
import subprocess
import sys
import threading
import time
import urllib.parse

from PIL import Image

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BUILD_DIR = os.path.join(REPO_ROOT, "build", "linux-full")
USB_IMG = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
DEFAULT_PNG_DIR = (
    "/home/antigravity/.gemini/jetski/brain/"
    "v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
)
MON_SOCK = "/tmp/qemu_gd_mon.sock"
TLS_DIR = "/tmp/gd_tls"
TEST_IMG = "/tmp/gd_usb_test.img"
VARS_PATH = "/tmp/OVMF_VARS_GD.fd"

ACCESS_TOKEN = "mock-access-tok-xyz"
REFRESH_TOKEN = "mock-refresh-123"
FOLDER_MIME = "application/vnd.google-apps.folder"
GDOC_MIME = "application/vnd.google-apps.document"


def set_pdeathsig():
    try:
        ctypes.CDLL("libc.so.6").prctl(1, signal.SIGKILL)
    except Exception:
        pass


def gen_tls_certs():
    if os.path.exists(TLS_DIR):
        shutil.rmtree(TLS_DIR)
    os.makedirs(TLS_DIR, exist_ok=True)
    ca_key = os.path.join(TLS_DIR, "ca.key")
    ca_crt = os.path.join(TLS_DIR, "ca.pem")
    srv_key = os.path.join(TLS_DIR, "srv.key")
    srv_csr = os.path.join(TLS_DIR, "srv.csr")
    srv_crt = os.path.join(TLS_DIR, "srv.pem")
    ext_cfg = os.path.join(TLS_DIR, "ext.cnf")
    with open(ext_cfg, "w") as f:
        f.write("subjectAltName=IP:10.0.2.2,IP:127.0.0.1\nbasicConstraints=CA:FALSE\nkeyUsage=digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\n")
    subprocess.check_call(["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", ca_key], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.check_call(["openssl", "req", "-x509", "-new", "-key", ca_key, "-sha256", "-days", "7", "-subj", "/CN=AmigaMockCA", "-out", ca_crt], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.check_call(["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", srv_key], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.check_call(["openssl", "req", "-new", "-key", srv_key, "-subj", "/CN=10.0.2.2", "-out", srv_csr], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.check_call(["openssl", "x509", "-req", "-in", srv_csr, "-CA", ca_crt, "-CAkey", ca_key, "-CAcreateserial", "-out", srv_crt, "-days", "7", "-sha256", "-extfile", ext_cfg], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return ca_crt, srv_crt, srv_key


class MockDriveState:
    def __init__(self):
        self.lock = threading.Lock()
        self.next_id = 100
        self.req_log = []
        self.files = {
            "f_welcome": {
                "id": "f_welcome",
                "name": "welcome.txt",
                "mimeType": "text/plain",
                "parents": ["root"],
                "data": b"Welcome to Google Drive on AmigaOS68k!\n",
            },
            "d_docs": {
                "id": "d_docs",
                "name": "Docs",
                "mimeType": FOLDER_MIME,
                "parents": ["root"],
                "data": b"",
            },
            "f_manual": {
                "id": "f_manual",
                "name": "manual.txt",
                "mimeType": "text/plain",
                "parents": ["d_docs"],
                "data": b"AmigaOS68k GDRIVE: User Manual\n",
            },
            "f_gdoc": {
                "id": "f_gdoc",
                "name": "ProjectNotes",
                "mimeType": GDOC_MIME,
                "parents": ["root"],
                "data": b"Exported Google Doc: Wave 4 Cloud Disk OK!\n",
            },
        }

    def alloc_id(self, prefix="id_"):
        self.next_id += 1
        return f"{prefix}{self.next_id}"

    def meta_dict(self, it):
        return {
            "id": it["id"],
            "name": it["name"],
            "mimeType": it["mimeType"],
            "size": str(len(it["data"])),
            "modifiedTime": "2026-12-25T00:00:00Z",
            "parents": list(it["parents"]),
        }


def make_handler(state):
    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, fmt, *args):
            print(f"\n[MOCK-GDRIVE] {self.command} {self.path} -> {args}", flush=True)

        def send_json(self, code, obj):
            raw = json.dumps(obj).encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)

        def check_auth(self):
            ah = self.headers.get("Authorization", "")
            if ah != f"Bearer {ACCESS_TOKEN}":
                self.send_json(401, {"error": "unauthorized"})
                return False
            return True

        def read_body(self):
            cl = int(self.headers.get("Content-Length", "0"))
            return self.rfile.read(cl) if cl > 0 else b""

        def do_GET(self):
            parsed = urllib.parse.urlparse(self.path)
            qs = urllib.parse.parse_qs(parsed.query)
            with state.lock:
                state.req_log.append(f"GET {parsed.path}")
            if not self.check_auth():
                return
            if parsed.path == "/drive/v3/about":
                with state.lock:
                    usage = sum(len(v["data"]) for v in state.files.values())
                self.send_json(200, {
                    "user": {"emailAddress": "amiga@example.com"},
                    "storageQuota": {"limit": str(15 * 1024 * 1024 * 1024), "usage": str(usage)},
                })
                return
            if parsed.path == "/drive/v3/files":
                with state.lock:
                    fl = [state.meta_dict(v) for v in state.files.values()]
                self.send_json(200, {"files": fl})
                return
            m = re.match(r"^/drive/v3/files/([^/]+)/export$", parsed.path)
            if m:
                fid = m.group(1)
                with state.lock:
                    it = state.files.get(fid)
                    data = it["data"] if it else None
                if data is None:
                    self.send_json(404, {"error": "not found"})
                    return
                self.send_response(200)
                self.send_header("Content-Type", "text/plain")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return
            m = re.match(r"^/drive/v3/files/([^/]+)$", parsed.path)
            if m:
                fid = m.group(1)
                with state.lock:
                    it = state.files.get(fid)
                    if not it:
                        self.send_json(404, {"error": "not found"})
                        return
                    if qs.get("alt", [""])[0] == "media":
                        data = it["data"]
                        self.send_response(200)
                        self.send_header("Content-Type", "application/octet-stream")
                        self.send_header("Content-Length", str(len(data)))
                        self.end_headers()
                        self.wfile.write(data)
                    else:
                        self.send_json(200, state.meta_dict(it))
                return
            self.send_json(404, {"error": "unknown endpoint"})

        def do_POST(self):
            parsed = urllib.parse.urlparse(self.path)
            body = self.read_body()
            with state.lock:
                state.req_log.append(f"POST {parsed.path}")
            if parsed.path == "/oauth2/token":
                form = urllib.parse.parse_qs(body.decode("utf-8", errors="replace"))
                if form.get("grant_type", [""])[0] == "refresh_token" and form.get("refresh_token", [""])[0] == REFRESH_TOKEN:
                    self.send_json(200, {"access_token": ACCESS_TOKEN, "expires_in": 3600, "token_type": "Bearer"})
                else:
                    self.send_json(400, {"error": "invalid_grant"})
                return
            if not self.check_auth():
                return
            if parsed.path == "/drive/v3/files":
                meta = json.loads(body.decode("utf-8"))
                with state.lock:
                    fid = state.alloc_id("d_" if meta.get("mimeType") == FOLDER_MIME else "f_")
                    it = {
                        "id": fid,
                        "name": meta["name"],
                        "mimeType": meta.get("mimeType", "application/octet-stream"),
                        "parents": meta.get("parents", ["root"]),
                        "data": b"",
                    }
                    state.files[fid] = it
                    out = state.meta_dict(it)
                self.send_json(200, out)
                return
            if parsed.path == "/upload/drive/v3/files":
                ct = self.headers.get("Content-Type", "")
                bm = re.search(r"boundary=([^;\s]+)", ct)
                if not bm:
                    self.send_json(400, {"error": "missing boundary"})
                    return
                bnd = b"--" + bm.group(1).strip('"').encode("ascii")
                parts = body.split(bnd)
                meta_part = None
                data_part = b""
                for prt in parts:
                    if b"\r\n\r\n" not in prt:
                        continue
                    hdr, pay = prt.split(b"\r\n\r\n", 1)
                    if pay.endswith(b"\r\n"):
                        pay = pay[:-2]
                    if b"application/json" in hdr:
                        meta_part = json.loads(pay.decode("utf-8"))
                    elif b"application/octet-stream" in hdr:
                        data_part = pay
                if not meta_part:
                    self.send_json(400, {"error": "missing metadata"})
                    return
                with state.lock:
                    fid = state.alloc_id("f_")
                    it = {
                        "id": fid,
                        "name": meta_part["name"],
                        "mimeType": meta_part.get("mimeType", "application/octet-stream"),
                        "parents": meta_part.get("parents", ["root"]),
                        "data": data_part,
                    }
                    state.files[fid] = it
                    out = state.meta_dict(it)
                self.send_json(200, out)
                return
            self.send_json(404, {"error": "unknown post"})

        def do_PATCH(self):
            parsed = urllib.parse.urlparse(self.path)
            qs = urllib.parse.parse_qs(parsed.query)
            body = self.read_body()
            with state.lock:
                state.req_log.append(f"PATCH {parsed.path}")
            if not self.check_auth():
                return
            m = re.match(r"^/upload/drive/v3/files/([^/]+)$", parsed.path)
            if m:
                fid = m.group(1)
                with state.lock:
                    it = state.files.get(fid)
                    if not it:
                        self.send_json(404, {"error": "not found"})
                        return
                    it["data"] = body
                    out = state.meta_dict(it)
                self.send_json(200, out)
                return
            m = re.match(r"^/drive/v3/files/([^/]+)$", parsed.path)
            if m:
                fid = m.group(1)
                meta = json.loads(body.decode("utf-8")) if body else {}
                with state.lock:
                    it = state.files.get(fid)
                    if not it:
                        self.send_json(404, {"error": "not found"})
                        return
                    if "name" in meta:
                        it["name"] = meta["name"]
                    rem_p = qs.get("removeParents", [""])[0]
                    add_p = qs.get("addParents", [""])[0]
                    if rem_p and rem_p in it["parents"]:
                        it["parents"].remove(rem_p)
                    if add_p and add_p not in it["parents"]:
                        it["parents"].append(add_p)
                    out = state.meta_dict(it)
                self.send_json(200, out)
                return
            self.send_json(404, {"error": "unknown patch"})

        def do_DELETE(self):
            parsed = urllib.parse.urlparse(self.path)
            with state.lock:
                state.req_log.append(f"DELETE {parsed.path}")
            if not self.check_auth():
                return
            m = re.match(r"^/drive/v3/files/([^/]+)$", parsed.path)
            if m:
                fid = m.group(1)
                with state.lock:
                    state.files.pop(fid, None)
                self.send_response(204)
                self.end_headers()
                return
            self.send_json(404, {"error": "unknown delete"})

    return Handler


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
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(128 + signal.SIGTERM))
    ap = argparse.ArgumentParser()
    ap.add_argument("--png-dir", default=DEFAULT_PNG_DIR)
    args = ap.parse_args()
    os.makedirs(args.png_dir, exist_ok=True)

    ca_crt, srv_crt, srv_key = gen_tls_certs()
    shutil.copy2(USB_IMG, TEST_IMG)
    subprocess.check_call(["mcopy", "-i", f"{TEST_IMG}@@1048576", "-o", ca_crt, "::GDRIVE_CA.PEM"])
    shutil.copy2("/usr/share/OVMF/OVMF_VARS_4M.fd", VARS_PATH)

    state = MockDriveState()
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), make_handler(state))
    srv.daemon_threads = True
    port = srv.server_address[1]
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(certfile=srv_crt, keyfile=srv_key)
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    th = threading.Thread(target=srv.serve_forever, daemon=True)
    th.start()
    print(f"[MOCK-GDRIVE] HTTPS Drive v3 server listening on https://127.0.0.1:{port} (guest: 10.0.2.2:{port})")

    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    cmd = [
        "qemu-system-x86_64", "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS_PATH}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={TEST_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    full_log = []
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, preexec_fn=set_pdeathsig)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120, log_buf=full_log)
        if not ok:
            print("FAIL: Workbench did not come online"); return 1
        _, ok = read_until(p, "1.SYS:>", 45, acc=log, log_buf=full_log)
        if not ok:
            print("FAIL: no 1.SYS:> prompt"); return 1

        # 1. Strict-TLS MountGDrive against local HTTPS mock Drive v3 server
        mount_cmd = (
            f"MountGDrive --api-base https://10.0.2.2:{port}/drive/v3 "
            f"--upload-base https://10.0.2.2:{port}/upload/drive/v3 "
            f"--token-url https://10.0.2.2:{port}/oauth2/token "
            f"--client-id amiga-client --client-secret amiga-secret "
            f"--refresh-token {REFRESH_TOKEN} --cacert /mnt/dh1/GDRIVE_CA.PEM --save"
        )
        send_line(p, mount_cmd)
        out, ok = read_until(p, "1.SYS:>", 90, log_buf=full_log)
        if not ok or "GDRIVE: mounted as 'GoogleDrive'" not in out or "amiga@example.com" not in out:
            print(f"FAIL: MountGDrive failed: {out!r}"); return 1

        # 2. Info GDRIVE:
        send_line(p, "Info GDRIVE:")
        out, ok = read_until(p, "1.SYS:>", 20, log_buf=full_log)
        if not ok or "GoogleDrive" not in out:
            print(f"FAIL: Info GDRIVE: failed: {out!r}"); return 1

        # 3. AmigaDOS Dir/List/Type including folder & Google Doc export
        for c, must in [
            ("Dir GDRIVE:", "welcome.txt"),
            ("List GDRIVE:", "ProjectNotes"),
            ("Type GDRIVE:welcome.txt", "Welcome to Google Drive on AmigaOS68k!"),
            ("Type GDRIVE:Docs/manual.txt", "AmigaOS68k GDRIVE: User Manual"),
            ("Type GDRIVE:ProjectNotes", "Exported Google Doc: Wave 4 Cloud Disk OK!"),
        ]:
            send_line(p, c)
            out, ok = read_until(p, "1.SYS:>", 25, log_buf=full_log)
            if not ok or must not in out:
                print(f"FAIL: {c!r} missing {must!r}: {out!r}"); return 1

        # 4. POSIX ls, cat, write (+ auto-sync)
        for c, must in [
            ("/usr/bin/ls -la /mnt/gdrive", "welcome.txt"),
            ("/usr/bin/cat /mnt/gdrive/welcome.txt", "Welcome to Google Drive on AmigaOS68k!"),
        ]:
            send_line(p, c)
            out, ok = read_until(p, "1.SYS:>", 30, log_buf=full_log)
            if not ok or must not in out:
                print(f"FAIL: {c!r} missing {must!r}: {out!r}"); return 1
        send_line(p, "/bin/sh -c \"echo 'Hello from POSIX' > /mnt/gdrive/posix_note.txt\"")
        _, ok = read_until(p, "1.SYS:>", 45, log_buf=full_log)
        if not ok:
            print("FAIL: POSIX write timed out"); return 1

        # 5. AmigaDOS MakeDir, Copy, Rename, Delete (+ auto-sync)
        for c in [
            "MakeDir GDRIVE:AmigaWork",
            "Copy GDRIVE:welcome.txt GDRIVE:AmigaWork/copy.txt",
            "Rename GDRIVE:AmigaWork/copy.txt GDRIVE:AmigaWork/renamed.txt",
            "Delete GDRIVE:posix_note.txt",
        ]:
            send_line(p, c)
            out, ok = read_until(p, "1.SYS:>", 45, log_buf=full_log)
            if not ok:
                print(f"FAIL: {c!r} timed out"); return 1

        # 6. Open GDRIVE: drawer + GDrivePrefs GUI and capture screenshot
        send_line(p, "GDrivePrefs OPEN")
        _, ok = read_until(p, "1.SYS:>", 20, log_buf=full_log)
        send_line(p, "GDrivePrefs")
        _, ok = read_until(p, "1.SYS:>", 20, log_buf=full_log)
        time.sleep(0.9)
        capture_png(args.png_dir, "gdrive_workbench_mount")

        send_line(p, "MountGDrive STATUS")
        out, ok = read_until(p, "1.SYS:>", 30, log_buf=full_log)
        if not ok or "Pending Ops: 0" not in out:
            print(f"FAIL: Expected Pending Ops: 0 in status: {out!r}"); return 1

        # 7. Unmount cleanly
        send_line(p, "MountGDrive UNMOUNT")
        out, ok = read_until(p, "1.SYS:>", 30, log_buf=full_log)
        if not ok or "GDRIVE: unmounted" not in out:
            print(f"FAIL: Unmount failed: {out!r}"); return 1

        send_line(p, "Shutdown")
        p.wait(timeout=20)
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        srv.shutdown()
        srv.server_close()
        for fp in [TEST_IMG, VARS_PATH, MON_SOCK]:
            if os.path.exists(fp):
                os.remove(fp)
        if os.path.exists(TLS_DIR):
            shutil.rmtree(TLS_DIR, ignore_errors=True)

    joined = "".join(full_log)
    if "[68060 MMU FAULT]" in joined:
        print("FAIL: Detected [68060 MMU FAULT] in guest log!")
        return 1

    # Verify REST API logs and final server state
    log_str = "\n".join(state.req_log)
    print("\n[MOCK-GDRIVE] Request log:\n" + log_str)
    for must_req in [
        "POST /oauth2/token",
        "GET /drive/v3/about",
        "GET /drive/v3/files",
        "POST /drive/v3/files",
        "POST /upload/drive/v3/files",
        "PATCH /drive/v3/files/",
        "DELETE /drive/v3/files/",
    ]:
        if must_req not in log_str:
            print(f"FAIL: Mock server missing expected REST call {must_req!r}")
            return 1

    names = {v["name"]: v for v in state.files.values()}
    if "posix_note.txt" in names:
        print("FAIL: posix_note.txt was NOT deleted on server!")
        return 1
    if "AmigaWork" not in names or "renamed.txt" not in names:
        print(f"FAIL: Missing AmigaWork or renamed.txt on server! got={list(names.keys())}")
        return 1
    if names["renamed.txt"]["parents"] != [names["AmigaWork"]["id"]]:
        print(f"FAIL: renamed.txt parent mismatch: {names['renamed.txt']['parents']} vs {names['AmigaWork']['id']}")
        return 1
    if names["renamed.txt"]["data"] != b"Welcome to Google Drive on AmigaOS68k!\n":
        print(f"FAIL: renamed.txt payload mismatch: {names['renamed.txt']['data']!r}")
        return 1

    print("\n[GDRIVE-QEMU] ALL STRICT-TLS GOOGLE DRIVE V3 CHECKS PASSED (0 MMU faults)!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
