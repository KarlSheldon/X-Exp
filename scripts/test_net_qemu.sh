#!/usr/bin/env python3
"""
End-to-end live QEMU SLIRP networking test for AmigaOS68k:
  CHECK 1: Intel e1000e (0x8086:0x10d3) -> DHCP, ICMP Ping, HTTP WGet, NetStat,
           bsdsocket_lvo_test, and native GCC glibc socket client!
  CHECK 2: VirtIO-Net (0x1af4:0x1000, legacy I/O BAR) -> DHCP, ICMP Ping, HTTP WGet!
"""
import http.server, os, select, socketserver, subprocess, sys, threading, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
PAYLOAD   = b"Hello from host HTTP over AmigaOS68k TCP/IP!\n"

SOCK_TEST_C = ""

class TestHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        body = SOCK_TEST_C.encode() if self.path == "/sock_test.c" else PAYLOAD
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def log_message(self, fmt, *args):
        pass

def start_http():
    httpd = socketserver.TCPServer(("127.0.0.1", 0), TestHandler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    return httpd, port

def read_until(proc, needle, timeout_s=60, acc=""):
    start = time.time()
    while time.time() - start < timeout_s:
        if needle in acc:
            return acc, True
        r, _, _ = select.select([proc.stdout], [], [], 0.2)
        if r:
            ch = os.read(proc.stdout.fileno(), 4096)
            if not ch: break
            txt = ch.decode(errors="replace")
            acc += txt
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc, (needle in acc)

def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.01)

def launch(nic_args, vars_path):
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
    ] + nic_args + [
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    return subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)

def run_check(label, nic_args, port, test_posix_sock=False):
    global SOCK_TEST_C
    print(f"\n================ {label} ================")
    vars_path = os.path.join(BUILD_DIR, f"OVMF_VARS_NET_{label.split()[0]}.fd")
    p = launch(nic_args, vars_path)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120)
        if not ok or "[NET] Online:" not in log:
            print(f"FAIL [{label}]: missing [NET] Online or WB boot")
            return False
        _, ok = read_until(p, "1.SYS:>", 45, acc=log)
        if not ok:
            print(f"FAIL [{label}]: no 1.SYS:> prompt")
            return False

        cmds = [
            ("IfConfig", "10.0.2.15", 20),
            ("Ping 10.0.2.2 2", "0% packet loss", 20),
            (f"WGet http://10.0.2.2:{port}/amiga.txt OUT /tmp/amiga.txt", "HTTP 200", 30),
            ("Type /tmp/amiga.txt", "Hello from host HTTP over AmigaOS68k TCP/IP!", 20),
            ("NetStat", "10.0.2.2", 20),
            ("SYS:Tests/bsdsocket_lvo_test", "[BSDSOCKET-LVO] PASS", 20),
        ]
        for c, expect, tmo in cmds:
            send_line(p, c)
            _, hit = read_until(p, expect, tmo)
            if not hit:
                print(f"FAIL [{label}]: '{c}' did not match '{expect}'")
                return False
            read_until(p, "1.SYS:>", 20)

        if test_posix_sock:
            SOCK_TEST_C = f"""#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
int main(void) {{
  int s = socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) {{ puts("FAIL socket"); return 1; }}
  struct sockaddr_in sa; memset(&sa, 0, sizeof(sa));
  sa.sin_family = AF_INET; sa.sin_port = htons({port});
  sa.sin_addr.s_addr = inet_addr("10.0.2.2");
  if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {{ puts("FAIL connect"); return 2; }}
  const char *r = "GET /amiga.txt HTTP/1.0\\r\\nHost: 10.0.2.2\\r\\n\\r\\n";
  send(s, r, strlen(r), 0);
  char b[512]; int tot = 0, n;
  while (tot < 511 && (n = recv(s, b + tot, 511 - tot, 0)) > 0) tot += n;
  close(s);
  if (tot <= 0) {{ puts("FAIL recv"); return 3; }}
  b[tot] = 0;
  puts(strstr(b, "AmigaOS68k TCP/IP") ? "[POSIX-SOCK] PASS" : "FAIL body");
  return 0;
}}
"""
            send_line(p, f"WGet http://10.0.2.2:{port}/sock_test.c OUT /tmp/sock_test.c")
            _, hit = read_until(p, "HTTP 200", 30)
            if not hit:
                print(f"FAIL [{label}]: WGet /sock_test.c failed")
                return False
            read_until(p, "1.SYS:>", 20)
            send_line(p, "gcc -O0 /tmp/sock_test.c -o /tmp/sock_test")
            _, hit = read_until(p, "1.SYS:>", 600)
            if not hit:
                print(f"FAIL [{label}]: gcc sock_test.c timed out")
                return False
            send_line(p, "/tmp/sock_test")
            _, hit = read_until(p, "[POSIX-SOCK] PASS", 45)
            if not hit:
                print(f"FAIL [{label}]: /tmp/sock_test did not pass")
                return False
            read_until(p, "1.SYS:>", 20)

        send_line(p, "Shutdown")
        p.wait(timeout=20)
        print(f"PASS [{label}]!")
        return True
    finally:
        if p.poll() is None:
            p.kill()

def main():
    httpd, port = start_http()
    print(f"[HOST-HTTP] Serving /amiga.txt on 127.0.0.1:{port}")
    try:
        ok1 = run_check("E1000E Intel 82574L", ["-device", "e1000e,netdev=net0"], port, test_posix_sock=True)
        if not ok1: sys.exit(1)
        ok2 = run_check("VIRTIO VirtIO-Net Legacy", ["-device", "virtio-net-pci,netdev=net0,disable-modern=on"], port, test_posix_sock=False)
        if not ok2: sys.exit(1)
    finally:
        httpd.shutdown()
    print("\n=====================================================================")
    print("  ALL LIVE NETWORKING CHECKS PASSED! (e1000e + virtio-net + POSIX)")
    print("=====================================================================")

if __name__ == "__main__":
    main()
