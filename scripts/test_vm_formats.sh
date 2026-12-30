#!/usr/bin/env python3
"""
Live QEMU Q35 + OVMF verification for AmigaOS68k multi-format media:
  CHECK 1: Hybrid UEFI Live ISO via AHCI SATAPI (-device ide-cd,drive=cd0)
  CHECK 2: Compressed QCOW2 via AHCI SATA (-device ide-hd,drive=disk0)
  CHECK 3: VMware ZIP extract -> .vmx check -> VMDK boot via AHCI SATA
"""
import os, select, subprocess, sys, tempfile, time, zipfile

BUILD_DIR  = "/home/antigravity/AmigaDev/build/linux-full"
ISO_PATH   = os.path.join(BUILD_DIR, "AmigaOS68k-Workbench32.iso")
QCOW2_PATH = os.path.join(BUILD_DIR, "AmigaOS68k-Workbench32.qcow2")
VMWARE_ZIP = os.path.join(BUILD_DIR, "AmigaOS68k-Workbench32-VMware.zip")

def read_until(proc, needle, timeout_s=90, acc=""):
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

def launch(extra_drive_args, vars_path):
    subprocess.check_call(["cp", "/usr/share/OVMF/OVMF_VARS_4M.fd", vars_path])
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "1024M", "-smp", "2",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={vars_path}",
    ] + extra_drive_args + [
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    return subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)

def run_boot_check(label, drive_args, must_contain=(), cmds=()):
    print(f"\n================ {label} ================")
    vars_path = os.path.join(BUILD_DIR, f"OVMF_VARS_FMT_{label.split()[0]}.fd")
    p = launch(drive_args, vars_path)
    try:
        log, ok = read_until(p, "AmI x64 v0.7 active!", 120)
        if not ok:
            print(f"FAIL [{label}]: Workbench 3.2 did not boot")
            return False
        for token in must_contain:
            if token not in log:
                print(f"FAIL [{label}]: missing expected boot token '{token}'")
                return False
        _, ok = read_until(p, "1.SYS:>", 45, acc=log)
        if not ok:
            print(f"FAIL [{label}]: no 1.SYS:> prompt")
            return False
        for cmd, expect in cmds:
            send_line(p, cmd)
            out, hit = read_until(p, expect, 30)
            if not hit:
                print(f"FAIL [{label}]: '{cmd}' missing '{expect}'")
                return False
            if "1.SYS:>" not in out:
                read_until(p, "1.SYS:>", 20)
        send_line(p, "Shutdown")
        p.wait(timeout=20)
        print(f"PASS [{label}]!")
        return True
    finally:
        if p.poll() is None:
            p.kill()

def main():
    ok1 = run_boot_check(
        "LIVE-ISO Hybrid UEFI SATAPI",
        ["-drive", f"id=cd0,if=none,format=raw,readonly=on,file={ISO_PATH}",
         "-device", "ide-cd,drive=cd0"],
        must_contain=("[BLK] Registered cd0",),
        cmds=[
            ("Version", "Kickstart"),
            ("Info", "AmigaSys"),
            ("SYS:Tests/wb_lvo_test", "[WB-LVO] PASS"),
        ],
    )
    if not ok1:
        sys.exit(1)

    ok2 = run_boot_check(
        "QCOW2 Proxmox/KVM AHCI",
        ["-drive", f"id=disk0,if=none,format=qcow2,snapshot=on,file={QCOW2_PATH}",
         "-device", "ide-hd,drive=disk0"],
        must_contain=("[BLK] Registered sda",),
        cmds=[("Version", "Kickstart")],
    )
    if not ok2:
        sys.exit(1)

    with tempfile.TemporaryDirectory() as td:
        with zipfile.ZipFile(VMWARE_ZIP, "r") as zf:
            zf.extractall(td)
        vmx_path = None
        vmdk_path = None
        for root, _, files in os.walk(td):
            for fn in files:
                if fn.endswith(".vmx"):
                    vmx_path = os.path.join(root, fn)
                elif fn.endswith(".vmdk"):
                    vmdk_path = os.path.join(root, fn)
        if not vmx_path or not vmdk_path:
            print("FAIL [VMWARE-ZIP]: missing .vmx or .vmdk")
            sys.exit(1)
        vmx = open(vmx_path).read()
        for key in ('firmware = "efi"', 'ethernet0.virtualDev = "e1000e"', 'sata0:0.fileName ='):
            if key not in vmx:
                print(f"FAIL [VMWARE-ZIP]: .vmx missing {key}")
                sys.exit(1)
        print(f"[VMWARE-ZIP] Verified .vmx keys in {os.path.basename(vmx_path)}")
        ok3 = run_boot_check(
            "VMWARE-ZIP VMDK AHCI",
            ["-drive", f"id=disk0,if=none,format=vmdk,snapshot=on,file={vmdk_path}",
             "-device", "ide-hd,drive=disk0"],
            must_contain=("[BLK] Registered sda",),
            cmds=[("Version", "Kickstart")],
        )
        if not ok3:
            sys.exit(1)

    print("\n=====================================================================")
    print("  ALL VM FORMAT CHECKS PASSED! (Live ISO + QCOW2 + VMware ZIP)")
    print("=====================================================================")

if __name__ == "__main__":
    main()
