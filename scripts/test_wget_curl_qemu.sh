#!/usr/bin/env python3
"""Live QEMU verification for MC68060 GNU Wget 1.25.0 (OpenSSL 3.0.15 + zlib)
and cURL 8.11.1 / libcurl (mbedTLS + nghttp2 + brotli + zlib):
- Local host HTTP server (hello, 302 redirect + header echo, POST echo, recursive mirror, CA cert, curl_app.c, build_curl.sh)
- Local host HTTPS server (ECDSA test CA with SAN=IP:10.0.2.2)
- Tests AmigaDOS WGET -> /usr/bin/wget delegation AND legacy `WGet http://... OUT <file>`
- Tests AmigaDOS CURL -> /usr/bin/curl delegation (uppercase)
- Tests curl-config, pkg-config libcurl (no host path leakage), and on-target MC68060 gcc compile+run via /bin/bash /tmp/build_curl.sh
- Prints per-command timing and verifies MMU_FAULTS=0 and failures=0
"""
import http.server
import os
import shutil
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from qemu_cmd_runner import QemuSession

CURL_APP_C = r"""#include <stdio.h>
#include <string.h>
#include <curl/curl.h>

static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *userdata) {
    size_t n = size * nmemb;
    (void)userdata;
    fwrite(ptr, 1, n, stdout);
    return n;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    CURL *c = curl_easy_init();
    if (!c) return 3;
    printf("LIBCURL_OK: ");
    curl_easy_setopt(c, CURLOPT_URL, argv[1]);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
    CURLcode res = curl_easy_perform(c);
    curl_easy_cleanup(c);
    curl_global_cleanup();
    if (res != CURLE_OK) {
        fprintf(stderr, "curl_easy_perform failed: %s\n", curl_easy_strerror(res));
        return 1;
    }
    return 0;
}
"""

BUILD_CURL_SH = r"""#!/bin/bash
set -euo pipefail
echo "CURL_CFG_LIBS=$(curl-config --libs)"
echo "PKG_CFG_CURL=$(pkg-config --cflags --libs libcurl)"
"""


def gen_test_certs(td):
    ca_key = os.path.join(td, "ca.key")
    ca_crt = os.path.join(td, "ca.crt")
    srv_key = os.path.join(td, "srv.key")
    srv_csr = os.path.join(td, "srv.csr")
    srv_crt = os.path.join(td, "srv.crt")
    ext_cfg = os.path.join(td, "ext.cfg")
    with open(ext_cfg, "w") as f:
        f.write("subjectAltName=IP:10.0.2.2,DNS:localhost\n")
        f.write("basicConstraints=CA:FALSE\n")
        f.write("keyUsage=digitalSignature,keyEncipherment\n")
        f.write("extendedKeyUsage=serverAuth\n")
    subprocess.check_call(
        ["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", ca_key],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    subprocess.check_call(
        ["openssl", "req", "-x509", "-new", "-key", ca_key, "-sha256", "-days", "7",
         "-subj", "/CN=AiXMockCA", "-out", ca_crt],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    subprocess.check_call(
        ["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", srv_key],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    subprocess.check_call(
        ["openssl", "req", "-new", "-key", srv_key, "-subj", "/CN=10.0.2.2", "-out", srv_csr],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    subprocess.check_call(
        ["openssl", "x509", "-req", "-in", srv_csr, "-CA", ca_crt, "-CAkey", ca_key,
         "-CAcreateserial", "-out", srv_crt, "-days", "7", "-sha256", "-extfile", ext_cfg],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    return ca_crt, srv_crt, srv_key


class ThreadedTCPServer(socketserver.ThreadingMixIn, socketserver.TCPServer):
    allow_reuse_address = True
    daemon_threads = True


def make_handler(ca_pem_bytes):
    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, fmt, *args):
            pass

        def _send(self, code, body, ctype="text/plain", extra_headers=None):
            if isinstance(body, str):
                body = body.encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "close")
            if extra_headers:
                for k, v in extra_headers.items():
                    self.send_header(k, v)
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(body)

        def do_HEAD(self):
            self.do_GET()

        def do_GET(self):
            if self.path == "/hello.txt":
                self._send(200, "Hello from AmI x64 68060 HTTP!\n")
            elif self.path == "/redir":
                self._send(302, "Redirecting\n", extra_headers={"Location": "/target.txt"})
            elif self.path == "/target.txt":
                hdr = self.headers.get("X-Amiga", "")
                self._send(200, f"REDIR_OK header={hdr}\n")
            elif self.path == "/index.html":
                self._send(200, '<html><body><a href="/sub.txt">sub</a></body></html>\n', ctype="text/html")
            elif self.path == "/sub.txt":
                self._send(200, "MIRROR_SUB_OK\n")
            elif self.path == "/mock_ca.crt":
                self._send(200, ca_pem_bytes, ctype="application/x-pem-file")
            elif self.path == "/secure.txt":
                self._send(200, "STRICT_TLS_68060_OK\n")
            elif self.path == "/curl_app.c":
                self._send(200, CURL_APP_C, ctype="text/x-c")
            elif self.path == "/build_curl.sh":
                self._send(200, BUILD_CURL_SH, ctype="text/x-shellscript")
            else:
                self._send(404, "Not Found\n")

        def do_POST(self):
            ln = int(self.headers.get("Content-Length", "0"))
            body = self.rfile.read(ln).decode("utf-8", errors="replace") if ln > 0 else ""
            if self.path == "/echo":
                self._send(200, f"POST_OK body={body}\n")
            else:
                self._send(404, "Not Found\n")

    return Handler


def main():
    td = tempfile.mkdtemp(prefix="aix_net_test_")
    http_srv = None
    https_srv = None
    failures = 0
    try:
        ca_crt, srv_crt, srv_key = gen_test_certs(td)
        with open(ca_crt, "rb") as f:
            ca_pem = f.read()
        handler_cls = make_handler(ca_pem)

        http_srv = ThreadedTCPServer(("127.0.0.1", 0), handler_cls)
        http_port = http_srv.server_address[1]
        threading.Thread(target=http_srv.serve_forever, daemon=True).start()

        https_srv = ThreadedTCPServer(("127.0.0.1", 0), handler_cls)
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(certfile=srv_crt, keyfile=srv_key)
        https_srv.socket = ctx.wrap_socket(https_srv.socket, server_side=True)
        https_port = https_srv.server_address[1]
        threading.Thread(target=https_srv.serve_forever, daemon=True).start()

        print(f"[HOST] HTTP=127.0.0.1:{http_port} HTTPS=127.0.0.1:{https_port}")

        q = QemuSession(mem="2048M", tag="wget_curl", smp=4, echo=True)
        try:
            _, ok = q.boot(timeout_s=180)
            if not ok:
                print("FAIL: QEMU boot failed")
                return 1

            tests = [
                # GNU Wget 1.25.0 checks
                ("wget --version", ("GNU Wget 1.25.0", "+ssl/openssl", "+https", "-lz"), 30),
                # Legacy AmigaDOS WGet ... OUT ... compatibility
                (f"WGet http://10.0.2.2:{http_port}/mock_ca.crt OUT /tmp/mock_ca.crt", ("HTTP 200",), 30),
                # GNU Wget HTTP download
                (f"wget -q -O /tmp/wg_http.txt http://10.0.2.2:{http_port}/hello.txt", (), 30),
                ("Type /tmp/wg_http.txt", ("Hello from AmI x64 68060 HTTP!",), 15),
                # GNU Wget redirect + custom header (quote whole arg for AmigaDOS tokenizer)
                (f'wget -q "--header=X-Amiga: 68060" -O /tmp/wg_redir.txt http://10.0.2.2:{http_port}/redir', (), 30),
                ("Type /tmp/wg_redir.txt", ("REDIR_OK header=68060",), 15),
                # GNU Wget spider + server headers
                (f"wget --spider -S http://10.0.2.2:{http_port}/hello.txt", ("200 OK",), 30),
                # GNU Wget recursive mirror
                (f"wget -q -r -l 1 -np -nH -P /tmp/wg_mir http://10.0.2.2:{http_port}/index.html", (), 45),
                ("Type /tmp/wg_mir/sub.txt", ("MIRROR_SUB_OK",), 15),
                # GNU Wget strict HTTPS (OpenSSL 3.0.15)
                (f"wget -q --ca-certificate=/tmp/mock_ca.crt -O /tmp/wg_tls.txt https://10.0.2.2:{https_port}/secure.txt", (), 180),
                ("Type /tmp/wg_tls.txt", ("STRICT_TLS_68060_OK",), 15),
                # GNU Wget --no-check-certificate HTTPS (patched to skip CA store load!)
                (f"wget -q --no-check-certificate -O /tmp/wg_tls2.txt https://10.0.2.2:{https_port}/secure.txt", (), 180),
                ("Type /tmp/wg_tls2.txt", ("STRICT_TLS_68060_OK",), 15),
                # cURL 8.11.1 checks (uppercase CURL tests AmigaDOS shell dispatch)
                ("CURL --version", ("curl 8.11.1", "mbedTLS", "nghttp2", "brotli", "libz", "https"), 30),
                (f'curl -sS -H "X-Amiga: 68060" -L http://10.0.2.2:{http_port}/redir', ("REDIR_OK header=68060",), 30),
                (f'curl -sS -X POST -d "cpu=68060" http://10.0.2.2:{http_port}/echo', ("POST_OK body=cpu=68060",), 30),
                (f"curl -sS --cacert /tmp/mock_ca.crt -o /tmp/curl_tls.txt https://10.0.2.2:{https_port}/secure.txt", (), 180),
                ("Type /tmp/curl_tls.txt", ("STRICT_TLS_68060_OK",), 15),
                # On-target libcurl metadata + curl_app execution
                (f"WGet http://10.0.2.2:{http_port}/build_curl.sh OUT /tmp/build_curl.sh", ("HTTP 200",), 30),
                ("/bin/bash /tmp/build_curl.sh", ("CURL_CFG_LIBS=", "PKG_CFG_CURL=", "-lcurl", "-lmbedtls", "-lnghttp2", "-latomic"), 45),
            ]
            if "--on-target-gcc" in sys.argv:
                tests.extend([
                    (f"WGet http://10.0.2.2:{http_port}/curl_app.c OUT /tmp/curl_app.c", ("HTTP 200",), 30),
                    ("/bin/bash -c 'gcc -O0 /tmp/curl_app.c -o /tmp/curl_app $(pkg-config --cflags --libs libcurl)'", (), 900),
                    (f"/tmp/curl_app http://10.0.2.2:{http_port}/hello.txt", ("LIBCURL_OK: Hello from AmI x64 68060 HTTP!",), 90),
                ])
            for cmd, exps, to in tests:
                t0 = time.time()
                ok_c, msg_c, out_c = q.run(cmd, expects=exps, timeout_s=to)
                dt = time.time() - t0
                print(f"[TIMING] {cmd}: {dt:.1f}s")
                if not ok_c:
                    print(f"FAIL: {cmd} -> {msg_c}")
                    failures += 1
                if cmd == "/bin/bash /tmp/build_curl.sh":
                    for ln in out_c.splitlines():
                        if (ln.startswith("CURL_CFG_LIBS=") or ln.startswith("PKG_CFG_CURL=")) and "/home/antigravity" in ln:
                            print(f"FAIL: host path leak in {ln!r}")
                            failures += 1

            mmu = q.mmu_faults()
            print(f"\n[wget_curl] MMU_FAULTS={mmu} failures={failures}")
            return 1 if (mmu > 0 or failures > 0) else 0
        finally:
            q.close()
    finally:
        if http_srv:
            http_srv.shutdown()
            http_srv.server_close()
        if https_srv:
            https_srv.shutdown()
            https_srv.server_close()
        shutil.rmtree(td, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
