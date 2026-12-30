#!/usr/bin/env python3
"""
Strict 4-part verification suite for the VirtualBox machine deliverables:
  1. Static OVA/OVF/MF/VDI/VBox integrity + qemu-img check/info
  2. Live AHCI SATA + PS/2 Keyboard/Mouse boot (NO USB, NO NVMe) + sendkey + menu capture
  3. Live VirtualBox default no-serial (-serial none) AHCI + PS/2 boot + menu capture
  4. Extracted OVA streamOptimized VMDK conversion + live AHCI SATA boot check
"""
import hashlib, os, select, shutil, socket, struct, subprocess, sys, tarfile, tempfile, time, uuid, zipfile
import xml.etree.ElementTree as ET
from PIL import Image

BUILD_DIR = "/home/antigravity/AmigaDev/build/linux-full"
NAME      = "AmigaOS68k-Workbench32"
OVA_PATH  = os.path.join(BUILD_DIR, f"{NAME}.ova")
VDI_PATH  = os.path.join(BUILD_DIR, f"{NAME}.vdi")
ZIP_PATH  = os.path.join(BUILD_DIR, f"{NAME}-VBoxVM.zip")
MON_SOCK  = "/tmp/qemu_vbox_mon.sock"
ART_DIR   = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"

def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for ch in iter(lambda: f.read(1024 * 1024), b""):
            h.update(ch)
    return h.hexdigest()

class QemuMonitor:
    def __init__(self, sock_path):
        self.sock_path = sock_path
        self.s = None

    def __enter__(self):
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        for _ in range(50):
            try:
                self.s.connect(self.sock_path)
                break
            except Exception:
                time.sleep(0.1)
        self.s.settimeout(2.0)
        self._read_until_prompt()
        return self

    def __exit__(self, exc_type, exc, tb):
        if self.s:
            try:
                self.s.close()
            except Exception:
                pass
            self.s = None

    def _read_until_prompt(self, timeout_s=3.0):
        buf = b""
        deadline = time.time() + timeout_s
        while time.time() < deadline:
            try:
                ch = self.s.recv(4096)
                if not ch:
                    break
                buf += ch
                if b"(qemu) " in buf:
                    break
            except socket.timeout:
                break
            except Exception:
                break
        return buf.decode(errors="replace")

    def cmd(self, cmd, wait_s=0.0):
        self.s.sendall((cmd + "\n").encode())
        out = self._read_until_prompt()
        if wait_s > 0:
            time.sleep(wait_s)
        return out

def mon_cmd(cmd, wait_s=0.12):
    with QemuMonitor(MON_SOCK) as m:
        return m.cmd(cmd, wait_s=wait_s)

def read_until(proc, needle, timeout_s=45):
    acc = ""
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

def launch_ahci_qemu(disk_path, fmt, vars_path, serial_stdio=True):
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", vars_path])
    if os.path.exists(MON_SOCK):
        os.remove(MON_SOCK)
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "2048M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={vars_path}",
        "-drive", f"id=sata0,if=none,format={fmt},file={disk_path}",
        "-device", "ide-hd,bus=ide.0,drive=sata0",
        "-audiodev", "none,id=snd0", "-device", "ich9-intel-hda", "-device", "hda-duplex,audiodev=snd0",
        "-monitor", f"unix:{MON_SOCK},server,nowait",
        "-display", "none", "-no-reboot",
    ]
    if serial_stdio:
        cmd += ["-serial", "stdio"]
        return subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    else:
        cmd += ["-serial", "none"]
        return subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

def _snap(mon, ppm_path):
    mon.cmd(f"screendump {ppm_path}", wait_s=0.3)
    return Image.open(ppm_path)

def _find_ptr(im):
    w, h = im.size
    mx = min(w, 850)
    my = min(h, 700)
    for y in range(0, my):
        for x in range(0, mx):
            r, g, b = im.getpixel((x, y))[:3]
            if r > 200 and g < 120 and b < 80:
                return (x, y)
    return None

def open_ps2_menu_and_snap(ppm_path, png_path, wait_for_wb=False):
    with QemuMonitor(MON_SOCK) as mon:
        if wait_for_wb:
            wb_ready = False
            deadline = time.time() + 45.0
            while time.time() < deadline:
                time.sleep(1.0)
                im = _snap(mon, ppm_path)
                if im.size == (1024, 768) and im.getpixel((900, 700)) == (170, 170, 170):
                    wb_ready = True
                    break
            assert wb_ready, "Timed out waiting for 1024x768 Workbench 3.2 desktop!"
            time.sleep(1.0)

        # Step A: Idle/polling handshake (3 bytes) — confirm intuition_redraw_all finished & queue is empty
        p0 = _find_ptr(_snap(mon, ppm_path))
        mon.cmd("mouse_move -10 -10", wait_s=0.0)
        p_a = None
        deadline = time.time() + 15.0
        while time.time() < deadline:
            time.sleep(0.5)
            p_cur = _find_ptr(_snap(mon, ppm_path))
            if p_cur is not None and p_cur != p0:
                p_a = p_cur
                break
        assert p_a is not None, f"PS/2 idle handshake failed (p0={p0})!"

        # Step B: Walk to (0, 0) one 3-byte step at a time (never exceeding QEMU's 12-byte ps2_mouse_sync cap)
        p_corner = None
        for _ in range(8):
            mon.cmd("mouse_move -127 -127", wait_s=0.35)
            p = _find_ptr(_snap(mon, ppm_path))
            if p is not None and p[0] <= 5 and p[1] <= 8:
                p_corner = p
                break
        assert p_corner is not None, f"PS/2 pointer did not reach (0, 0) (last={p})!"

        # Step C: Move to "Workbench" menu title at (40, 10) (3 bytes into empty queue)
        mon.cmd("mouse_move 40 10", wait_s=0.0)
        ptr_pt = None
        p_last = None
        deadline = time.time() + 10.0
        while time.time() < deadline:
            time.sleep(0.4)
            p_last = _find_ptr(_snap(mon, ppm_path))
            if p_last is not None and 38 <= p_last[0] <= 46 and 10 <= p_last[1] <= 18:
                ptr_pt = p_last
                break
        assert ptr_pt is not None, f"PS/2 pointer did not reach (40, 10) (last={p_last})!"

        # Step D: Sticky right-click tap (6 bytes into empty queue; QEMU 8.2.2 HMP: 1=L, 2=R, 4=M)
        mon.cmd("mouse_button 2", wait_s=0.20)
        mon.cmd("mouse_button 0", wait_s=0.0)

        # Poll screendump until Workbench pull-down menu renders in QEMU TCG
        wht_drop = 0
        deadline = time.time() + 18.0
        while time.time() < deadline:
            time.sleep(0.6)
            im = _snap(mon, ppm_path)
            wht_drop = sum(
                1 for x in range(10, 160) for y in range(22, 100)
                if im.getpixel((x, y)) == (255, 255, 255)
            )
            if wht_drop > 4000:
                break
        assert wht_drop > 4000, f"PS/2 right-click did not open Workbench menu (wht_drop={wht_drop})!"

        # Move pointer from (40, 10) down 38 px to (40, 48), centered on "Execute Command..." (y=40..57)
        mon.cmd("mouse_move 0 38", wait_s=0.0)
        item1_blk = 0
        im = None
        deadline = time.time() + 15.0
        while time.time() < deadline:
            time.sleep(0.6)
            im = _snap(mon, ppm_path)
            item1_blk = sum(
                1 for x in range(15, 150) for y in range(41, 56)
                if im.getpixel((x, y)) == (0, 0, 0)
            )
            if item1_blk > 1000:
                break
        assert item1_blk > 1000, f"PS/2 hover did not highlight 'Execute Command...' (item1_blk={item1_blk})!"

        im.save(png_path)
        print(f"[SCREENSHOT] Saved {png_path} ({im.size}, menu open: wht={wht_drop}, item1_blk={item1_blk})")

def send_ps2_text(proc, text):
    kmap = {
        " ": "spc", "_": "shift-minus", "-": "minus", "\n": "ret",
        ".": "dot", "/": "slash", ":": "shift-semicolon",
    }
    for ch in text:
        if ch in kmap:
            key = kmap[ch]
        elif "A" <= ch <= "Z":
            key = f"shift-{ch.lower()}"
        else:
            key = ch
        mon_cmd(f"sendkey {key} 30", wait_s=0.18)
        if ch == "\n":
            read_until(proc, "\n", 10)
        else:
            read_until(proc, ch, 10)
    time.sleep(0.3)

def check_1_static(td):
    print("\n================ CHECK 1: STATIC OVA / OVF / MF / VDI / VBOX ================")
    assert os.path.isfile(OVA_PATH), f"Missing {OVA_PATH}"
    assert os.path.isfile(VDI_PATH), f"Missing {VDI_PATH}"
    assert os.path.isfile(ZIP_PATH), f"Missing {ZIP_PATH}"

    expected_order = [f"{NAME}.ovf", f"{NAME}.mf", f"{NAME}-disk001.vmdk"]
    with tarfile.open(OVA_PATH, "r:") as tf:
        names = tf.getnames()
        print(f"OVA entries: {names}")
        assert names == expected_order, f"Bad OVA tar order: {names} != {expected_order}"
        tf.extractall(td, filter="data")

    ovf_p  = os.path.join(td, expected_order[0])
    mf_p   = os.path.join(td, expected_order[1])
    vmdk_p = os.path.join(td, expected_order[2])

    ovf_txt = open(ovf_p, "r", encoding="utf-8").read()
    ET.fromstring(ovf_txt)
    for needle in ['type="EFI"', 'type="AHCI"', 'Pointing="PS2Mouse"', 'Keyboard="PS2Keyboard"',
                   'controller="VMSVGA"', 'IOAPIC enabled="true"', 'Other_64']:
        assert needle in ovf_txt, f"Missing {needle} in OVF!"

    mf_lines = [l.strip() for l in open(mf_p, "r", encoding="utf-8") if l.strip()]
    mf_map = {}
    for line in mf_lines:
        lhs, rhs = line.split("=", 1)
        fn = lhs.strip().split("(", 1)[1].rstrip(")")
        mf_map[fn] = rhs.strip()
    for fn, p in [(expected_order[0], ovf_p), (expected_order[2], vmdk_p)]:
        actual = sha256_file(p)
        assert mf_map.get(fn) == actual, f"MF SHA-256 mismatch for {fn}: {mf_map.get(fn)} != {actual}"
    print("[CHECK 1] OVF XML and MF SHA-256 verified OK!")

    with open(VDI_PATH, "rb") as f:
        hdr = f.read(512)
    sig = struct.unpack_from("<I", hdr, 0x40)[0]
    assert sig == 0xBEDA107F, f"Bad VDI sig: 0x{sig:08X}"
    vdi_uuid = str(uuid.UUID(bytes_le=hdr[0x188:0x198]))

    with zipfile.ZipFile(ZIP_PATH, "r") as zf:
        znames = zf.namelist()
        print(f"ZIP entries: {znames}")
        assert f"{NAME}/{NAME}.vbox" in znames and f"{NAME}/{NAME}.vdi" in znames
        vbox_txt = zf.read(f"{NAME}/{NAME}.vbox").decode("utf-8")
    ET.fromstring(vbox_txt)
    for needle in [f'uuid="{{{vdi_uuid}}}"', 'type="EFI"', 'type="AHCI"', 'Pointing="PS2Mouse"',
                   'Keyboard="PS2Keyboard"', 'controller="VMSVGA"', 'IOAPIC enabled="true"', 'Other_64']:
        assert needle in vbox_txt, f"Missing {needle} in .vbox!"
    print(f"[CHECK 1] VDI uuidCreate ({vdi_uuid}) matches .vbox OK!")

    for label, path in [("VDI", VDI_PATH), ("VMDK", vmdk_p)]:
        print(f"--- qemu-img info {label} ---")
        subprocess.check_call(["qemu-img", "info", path])
        if label == "VDI":
            subprocess.check_call(["qemu-img", "check", path])
    return vmdk_p

def check_2_ahci_ps2():
    print("\n================ CHECK 2: LIVE VDI BOOT (AHCI SATA + PS/2 KB/MOUSE, NO USB/NVME) ================")
    vdi_tmp = "/tmp/vbox_test.vdi"
    shutil.copy2(VDI_PATH, vdi_tmp)
    p = launch_ahci_qemu(vdi_tmp, "vdi", "/tmp/OVMF_VARS_VBOX2.fd", serial_stdio=True)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120)
        assert ok, "Did not reach Workbench 3.2 on AHCI VDI!"
        for needle in ["[BLK] Registered sda", "[PS2-HID] i8042 Keyboard & Aux Mouse online", "on sda"]:
            assert needle in log, f"Missing expected boot line: {needle}"
        _, ok = read_until(p, "1.SYS:>", 45)
        assert ok, "Did not reach 1.SYS:>!"

        for cmd, exp in [
            ("Version", "Kickstart version 40.68"),
            ("Info", "AmigaSys (PFS3)"),
            ("SYS:Tests/wb_lvo_test", "[WB-LVO] PASS"),
        ]:
            send_line(p, cmd)
            _, ok = read_until(p, exp, 30)
            assert ok, f"Command '{cmd}' failed (expected '{exp}')"
            read_until(p, "1.SYS:>", 20)

        # Exercise REAL PS/2 keyboard via HMP sendkey!
        print("\n[CHECK 2] Testing live PS/2 keyboard (sendkey: echo PS2_KB_OK)...")
        send_ps2_text(p, "echo PS2_KB_OK\n")
        _, ok = read_until(p, "PS2_KB_OK", 20)
        assert ok, "PS/2 keyboard input did not execute 'echo PS2_KB_OK'!"
        read_until(p, "1.SYS:>", 15)

        # Exercise REAL PS/2 mouse via HMP mouse_move/mouse_button to open sticky Workbench menu!
        print("\n[CHECK 2] Testing live PS/2 mouse (opening Workbench menu)...")
        open_ps2_menu_and_snap("/tmp/vbox_ahci_ps2_boot.ppm", os.path.join(ART_DIR, "vbox_ahci_ps2_boot.png"), wait_for_wb=False)

        # Dismiss menu safely outside dropdown and shut down cleanly
        with QemuMonitor(MON_SOCK) as mon:
            mon.cmd("mouse_move 260 140", wait_s=0.4)
            mon.cmd("mouse_button 1", wait_s=0.1)
            mon.cmd("mouse_button 0", wait_s=0.6)
        send_line(p, "Shutdown")
        p.wait(timeout=20)
    finally:
        if p.poll() is None: p.kill()
    print("[CHECK 2] PASSED!")

def check_3_no_serial():
    print("\n================ CHECK 3: LIVE VDI DEFAULT NO-SERIAL BOOT (-serial none) ================")
    vdi_tmp = "/tmp/vbox_test.vdi"
    shutil.copy2(VDI_PATH, vdi_tmp)
    p = launch_ahci_qemu(vdi_tmp, "vdi", "/tmp/OVMF_VARS_VBOX3.fd", serial_stdio=False)
    try:
        open_ps2_menu_and_snap("/tmp/vbox_no_serial_boot.ppm", os.path.join(ART_DIR, "vbox_no_serial_boot.png"), wait_for_wb=True)
        mon_cmd("quit", wait_s=0.3)
        p.wait(timeout=15)
    finally:
        if p.poll() is None: p.kill()
    print("[CHECK 3] PASSED (screenshot ready for visual inspection)!")

def check_4_ova_vmdk(vmdk_p):
    print("\n================ CHECK 4: EXTRACTED OVA VMDK -> AHCI SATA BOOT ================")
    raw_tmp = "/tmp/vbox_ova_test.raw"
    if os.path.exists(raw_tmp):
        os.unlink(raw_tmp)
    subprocess.check_call(["qemu-img", "convert", "-f", "vmdk", "-O", "raw", vmdk_p, raw_tmp])
    p = launch_ahci_qemu(raw_tmp, "raw", "/tmp/OVMF_VARS_VBOX4.fd", serial_stdio=True)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120)
        assert ok, "OVA VMDK did not boot to Workbench 3.2!"
        assert "[BLK] Registered sda" in log and "on sda" in log, "OVA VMDK did not mount sda!"
        _, ok = read_until(p, "1.SYS:>", 45)
        assert ok, "OVA VMDK did not reach 1.SYS:>!"
        send_line(p, "Info")
        _, ok = read_until(p, "AmigaSys (PFS3)", 20)
        assert ok, "OVA VMDK Info failed!"
        read_until(p, "1.SYS:>", 15)
        send_line(p, "Shutdown")
        p.wait(timeout=20)
    finally:
        if p.poll() is None: p.kill()
        if os.path.exists(raw_tmp): os.unlink(raw_tmp)
    print("[CHECK 4] PASSED!")

def main():
    with tempfile.TemporaryDirectory() as td:
        vmdk_p = check_1_static(td)
        check_2_ahci_ps2()
        check_3_no_serial()
        check_4_ova_vmdk(vmdk_p)
    print("\n=====================================================================")
    print("  ALL 4 VIRTUALBOX VERIFICATION CHECKS PASSED!")
    print("=====================================================================")

if __name__ == "__main__":
    main()
