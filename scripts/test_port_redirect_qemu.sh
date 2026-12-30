#!/usr/bin/env python3
"""
Live QEMU end-to-end verification of Printer & Serial Redirection:
  - Starts a real host TCP echo server reachable via QEMU SLIRP at 10.0.2.2:<port>
  - Runs SYS:Tests/port_redir_test 10.0.2.2:<port>
  - Verifies usbparallel.device, parallel.device, PAR:, USBPAR:RAW,
             usbserial.device (Units 0/1/2), USBSER:, USBSER:PRN, SER:USB, SER:USBPRN,
             netserial.device, SER:TCP/10.0.2.2/<port>, NETSER:10.0.2.2/<port>
  - Verifies MMU faults=0
"""
import os, select, shutil, socket, subprocess, sys, threading, time

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
USB_IMG   = os.path.join(BUILD_DIR, "AmigaOS68k-AmigaDOS-USB.img")
VARS_PATH = os.path.join(BUILD_DIR, "OVMF_VARS_PORT_REDIR.fd")

def start_echo_server():
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", 0))
    srv.listen(8)
    port = srv.getsockname()[1]
    stop = threading.Event()

    def handle_conn(conn):
        try:
            conn.settimeout(5.0)
            while not stop.is_set():
                data = conn.recv(4096)
                if not data:
                    break
                conn.sendall(data)
        except OSError:
            pass
        finally:
            conn.close()

    def loop():
        srv.settimeout(0.2)
        while not stop.is_set():
            try:
                conn, _ = srv.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            t = threading.Thread(target=handle_conn, args=(conn,), daemon=True)
            t.start()

    th = threading.Thread(target=loop, daemon=True)
    th.start()
    return srv, port, stop

def read_until(proc, needle, timeout_s=60, acc=""):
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
            sys.stdout.write(txt)
            sys.stdout.flush()
    return acc, (needle in acc)

def send_line(proc, line):
    for c in (line + "\n"):
        proc.stdin.write(c.encode())
        proc.stdin.flush()
        time.sleep(0.01)

def main():
    if not os.path.isfile(USB_IMG):
        print(f"FAIL: missing {USB_IMG}")
        sys.exit(1)
    srv, port, stop = start_echo_server()
    shutil.copyfile("/usr/share/OVMF/OVMF_VARS_4M.fd", VARS_PATH)
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={VARS_PATH}",
        "-device", "qemu-xhci,id=xhci",
        "-drive", f"id=usb0,if=none,format=raw,snapshot=on,file={USB_IMG}",
        "-device", "usb-storage,bus=xhci.0,drive=usb0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    print(f"[host] TCP echo server listening on 127.0.0.1:{port} (guest target 10.0.2.2:{port})")
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        boot_log, ok = read_until(proc, "1.SYS:>", 120)
        if not ok:
            print("\nFAIL: did not reach 1.SYS:> prompt")
            sys.exit(1)

        if "[USB-SER]" not in boot_log:
            print("\nFAIL: missing [USB-SER] host driver init line in boot log")
            sys.exit(1)

        test_cmd = f"Tests/port_redir_test 10.0.2.2:{port}"
        print(f"\n--- {test_cmd} ---")
        send_line(proc, test_cmd)
        out, ok = read_until(proc, "1.SYS:>", 60)
        if not ok:
            print(f"\nFAIL: '{test_cmd}' did not return to 1.SYS:>")
            sys.exit(1)
        if "fail=0" not in out or "FAIL:" in out or "pass=0" in out:
            print("\nFAIL: port_redir_test reported failures")
            sys.exit(1)

        # Verify Dir DEVS: lists the 3 custom 68k Hunk .device drivers
        print("\n--- Dir DEVS: ---")
        send_line(proc, "Dir DEVS:")
        dout, ok = read_until(proc, "1.SYS:>", 30)
        if not ok:
            print("\nFAIL: Dir DEVS: timed out")
            sys.exit(1)
        for d in ("usbparallel.device", "usbserial.device", "netserial.device"):
            if d not in dout:
                print(f"\nFAIL: missing {d} in DEVS:")
                sys.exit(1)

        full_log = boot_log + out + dout
        if "MMU faults=" in full_log and "MMU faults=0" not in full_log:
            print("\nFAIL: non-zero MMU faults detected")
            sys.exit(1)

        print("\nALL PORT REDIRECTION QEMU CHECKS PASSED!")
    finally:
        stop.set()
        try:
            srv.close()
        except OSError:
            pass
        try:
            proc.terminate()
            proc.wait(timeout=5)
        except Exception:
            proc.kill()

if __name__ == "__main__":
    main()
