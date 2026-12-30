#!/usr/bin/env python3
"""Live QEMU multi-disk verification for HDToolBox (partition, multi-FS format,
prep-for-install, whole-drive install, in-place upgrade + legacy settings cleanup,
and boot-from-installed-disk proof)."""
import os
import select
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import qemu_cmd_runner as qcr

try:
    from PIL import Image
except ImportError:
    Image = None


def dismiss_splash(q):
    _, ok_splash = q.read_until("[SPLASH] READY", 200)
    if not ok_splash:
        print("ERROR: failed to reach [SPLASH] READY", flush=True)
        return False
    time.sleep(0.5)
    q.p.stdin.write(b"\n")
    q.p.stdin.flush()
    q.read_until("[SPLASH] DONE", 20)
    time.sleep(0.6)
    q.p.stdin.write(b"\n")
    q.p.stdin.flush()
    _, ok_p = q.read_until(qcr.PROMPT, 30)
    return ok_p


def run_step(q, cmd, expects=(), timeout_s=90):
    print(f"\n=== RUN: {cmd} ===", flush=True)
    ok, msg, out = q.run(cmd, expects=expects, timeout_s=timeout_s)
    if not ok:
        print(f"STEP FAIL: {msg}", flush=True)
    return ok, out


def boot_only_installed_disk(dst_img, art_dir):
    """Boot QEMU #2 ONLY from the newly installed AHCI target disk (no USB image!)."""
    print("\n============================================================", flush=True)
    print(f"BOOT-FROM-INSTALLED-DISK PROOF: {dst_img}", flush=True)
    print("============================================================", flush=True)
    mon = "/tmp/qemu_hdtb_boot2_mon.sock"
    vars_fd = "/tmp/OVMF_VARS_hdtb_boot2.fd"
    if os.path.exists(mon):
        os.remove(mon)
    shutil.copyfile("/usr/share/OVMF/OVMF_VARS_4M.fd", vars_fd)
    cmd = [
        "qemu-system-x86_64",
        "-machine", "q35", "-m", "2048M", "-smp", "4",
        "-drive", "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd",
        "-drive", f"if=pflash,format=raw,file={vars_fd}",
        "-device", "ahci,id=ahci",
        "-drive", f"id=dst0,if=none,format=raw,snapshot=on,file={dst_img}",
        "-device", "ide-hd,drive=dst0,bus=ahci.0",
        "-netdev", "user,id=net0",
        "-device", "e1000e,netdev=net0",
        "-monitor", f"unix:{mon},server,nowait",
        "-serial", "stdio", "-display", "none", "-no-reboot",
    ]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    log = []

    def read_until(needle, timeout_s=180):
        acc = ""
        start = time.time()
        while time.time() - start < timeout_s:
            if needle in acc:
                return acc, True
            r, _, _ = select.select([p.stdout], [], [], 0.2)
            if r:
                ch = os.read(p.stdout.fileno(), 4096)
                if not ch:
                    break
                txt = ch.decode(errors="replace")
                acc += txt
                log.append(txt)
                sys.stdout.write(txt)
                sys.stdout.flush()
        return acc, (needle in acc)

    def send(line):
        for c in (line + "\n"):
            p.stdin.write(c.encode())
            p.stdin.flush()
            time.sleep(0.01)

    def screenshot(name):
        ppm = f"/tmp/{name}.ppm"
        png = os.path.join(art_dir, f"{name}.png")
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.connect(mon)
        s.sendall(f"screendump {ppm}\n".encode())
        time.sleep(0.8)
        s.close()
        if Image and os.path.exists(ppm):
            Image.open(ppm).save(png)
            os.remove(ppm)
        print(f"[SCREENSHOT] {png}", flush=True)
        return png

    try:
        _, ok_splash = read_until("[SPLASH] READY", 200)
        if not ok_splash:
            print("BOOT2 FAIL: did not reach [SPLASH] READY", flush=True)
            return False, 1
        time.sleep(0.5)
        p.stdin.write(b"\n")
        p.stdin.flush()
        read_until("[SPLASH] DONE", 20)
        time.sleep(0.6)
        p.stdin.write(b"\n")
        p.stdin.flush()
        _, ok_prompt = read_until(qcr.PROMPT, 30)
        if not ok_prompt:
            print("BOOT2 FAIL: did not reach prompt", flush=True)
            return False, 1

        send("Type DH0:Work/MyProject.txt")
        out1, ok1 = read_until(qcr.PROMPT, 30)
        send("Type S:AmIx64-Version")
        out2, ok2 = read_until(qcr.PROMPT, 30)
        send("HDTOOLBOX")
        read_until(qcr.PROMPT, 20)
        time.sleep(1.0)
        screenshot("hdtoolbox_booted_installed_disk")

        full = "".join(log)
        faults = full.count("MMU fault") + full.count("PAGE FAULT")
        ok = ok1 and ok2 and ("USER_DATA_SURVIVED_UPGRADE" in out1) and ("AmI x64 v0.7.4" in out2) and (faults == 0)
        print(f"\n=== BOOT2 RESULT: OK={ok} user_ok={'USER_DATA_SURVIVED_UPGRADE' in out1} ver_ok={'AmI x64 v0.7.4' in out2} MMU_FAULTS={faults} ===", flush=True)
        return ok, faults
    finally:
        try:
            p.terminate()
            p.wait(timeout=5)
        except Exception:
            p.kill()


def main():
    usb_img = sys.argv[1] if len(sys.argv) > 1 else qcr.USB_IMG
    art_dir = sys.argv[2] if len(sys.argv) > 2 else "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/d8bd53ff-e5ed-4be8-92d2-afbf225f6b5d"
    mode = sys.argv[3] if len(sys.argv) > 3 else "full"  # "full" or "gui_only" (for X-Exp)
    Path(art_dir).mkdir(parents=True, exist_ok=True)
    qcr.USB_IMG = usb_img

    if mode == "gui_only":
        prefix = sys.argv[4] if len(sys.argv) > 4 else "xexp_hdtoolbox"
        q = qcr.QemuSession(mem="2048M", tag=prefix, smp=4, echo=True)
        try:
            if not dismiss_splash(q):
                return 1
            ok1, _ = run_step(q, "HDPart LIST", ("Scheme=",), 30)
            ok2, _ = run_step(q, "HDTOOLBOX", (), 20)
            time.sleep(1.0)
            q.screenshot(art_dir, prefix)
            full_log = "".join(q.log)
            faults = full_log.count("MMU fault") + full_log.count("PAGE FAULT")
            xexp_on = "Native x86_64 bridge online" in full_log
            ok = ok1 and ok2 and (faults == 0)
            print(f"\n=== XEXP RESULT: OK={ok} XEXP_ONLINE={xexp_on} MMU_FAULTS={faults} ===", flush=True)
            return 0 if ok else 1
        finally:
            try:
                q.p.terminate()
                q.p.wait(timeout=5)
            except Exception:
                q.p.kill()

    dst_img = "/tmp/amix64_dst.img"
    if os.path.exists(dst_img):
        os.remove(dst_img)
    subprocess.check_call(["truncate", "-s", "1280M", dst_img])

    extra = [
        "-device", "ahci,id=ahci",
        "-drive", f"id=dst0,if=none,format=raw,file={dst_img}",
        "-device", "ide-hd,drive=dst0,bus=ahci.0",
    ]
    q = qcr.QemuSession(mem="2048M", tag="hdtb1", smp=4, extra=extra, echo=True)
    ok_list = []
    try:
        if not dismiss_splash(q):
            return 1

        # 1. Inspect drives & open HDToolBox GUI
        ok, out = run_step(q, "HDPart LIST", ("usb0", "sda"), 30)
        ok_list.append(("hdpart_list", ok))
        run_step(q, "HDTOOLBOX", (), 20)
        time.sleep(1.0)
        q.screenshot(art_dir, "hdtoolbox_main")

        # 2. Multi-FS partition & format test on sda
        run_step(q, "HDPart INIT sda GPT 64", ("Wrote GPT",), 30)
        ok_f1, _ = run_step(q, "Format DISK sda PART 1 NAME ESP FS FAT32", ("Format complete",), 45)
        ok_f2, _ = run_step(q, "Format DISK sda PART 2 NAME TestExt FS EXT4", ("Format complete",), 45)
        ok_f3, _ = run_step(q, "Format DISK sda PART 2 NAME TestNTFS FS NTFS", ("Format complete",), 45)
        ok_f4, _ = run_step(q, "Format DISK sda PART 2 NAME TestPFS FS PFS3", ("Format complete",), 45)
        ok_list.append(("multi_fs_format", ok_f1 and ok_f2 and ok_f3 and ok_f4))

        # 3. Partition & Format for Install (bootable ESP FAT32 + PFS3)
        ok_prep, _ = run_step(q, "HDPart PREPINSTALL sda GPT AmigaSys", ("PREPINSTALL OK",), 60)
        ok_list.append(("prep_install", ok_prep))
        run_step(q, "HDTOOLBOX", (), 20)
        time.sleep(1.0)
        q.screenshot(art_dir, "hdtoolbox_prep_install")

        # 4. Whole-Drive Install (bootable AmI x64 onto sda)
        ok_inst, _ = run_step(q, "HDInstall WHOLE sda AUTO", ("SUCCESS!",), 300)
        ok_list.append(("whole_drive_install", ok_inst))

        # Find mounted volume for sda partition 2
        ok_info, info_out = run_step(q, "Assign", ("DH",), 20)
        ok_hdp, hdp_out = run_step(q, "HDPart LIST", ("AmigaSys",), 30)
        # Note: sda is scanned before usb0 on Q35! Print mount table to find sda's PFS3 DHx:
        target_vol = "DH2:"
        for cand in ("DH2:", "DH3:", "DH1:"):
            ok_l, lo = run_step(q, f"List {cand}S/Startup-Sequence", (), 15)
            if "1 item(s)" in lo:
                target_vol = cand
                break
        print(f"[INFO] Detected target installed volume: {target_vol}", flush=True)
        # Seed user file + obsolete incompatible legacy settings on target
        run_step(q, f"MakeDir {target_vol}Work", (), 15)
        run_step(q, f'Echo "USER_DATA_SURVIVED_UPGRADE" > {target_vol}Work/MyProject.txt', (), 15)
        run_step(q, f'Echo "0.5" > {target_vol}Prefs/Env-Archive/Sys/aix_version.cfg', (), 15)
        run_step(q, f'Echo "old" > {target_vol}Prefs/Env-Archive/Sys/wbmenus_v1.cfg', (), 15)
        run_step(q, f'Echo "old" > {target_vol}Prefs/Env-Archive/Sys/printer_legacy.prefs', (), 15)

        # 5. In-Place Upgrade (copies newer files, cleans incompatible settings, preserves Work/MyProject.txt)
        ok_upg, upg_out = run_step(q, "HDInstall UPGRADE sda 2 AUTO", ("In-place upgrade OK", "Removed legacy settings"), 300)
        ok_list.append(("inplace_upgrade", ok_upg))
        run_step(q, "HDTOOLBOX UPGRADE", (), 20)
        time.sleep(1.0)
        q.screenshot(art_dir, "hdtoolbox_upgrade")

        # Verify user data survived and legacy settings were removed
        ok_keep, keep_out = run_step(q, f"Type {target_vol}Work/MyProject.txt", ("USER_DATA_SURVIVED_UPGRADE",), 20)
        ok_gone, gone_out = run_step(q, f"List {target_vol}Prefs/Env-Archive/Sys/aix_version.cfg", (), 20)
        legacy_removed = ("could not find" in gone_out.lower()) or ("not found" in gone_out.lower())
        ok_list.append(("user_preserved_legacy_removed", ok_keep and legacy_removed))

        full_log = "".join(q.log)
        faults1 = full_log.count("MMU fault") + full_log.count("PAGE FAULT")
        ok_list.append(("mmu_faults_zero_q1", faults1 == 0))
    finally:
        try:
            q.p.terminate()
            q.p.wait(timeout=5)
        except Exception:
            q.p.kill()

    time.sleep(1.0)
    # 6. Boot-from-Installed-Disk proof (ONLY /tmp/amix64_dst.img, NO USB image!)
    ok_boot2, faults2 = boot_only_installed_disk(dst_img, art_dir)
    ok_list.append(("boot_from_installed_disk", ok_boot2 and faults2 == 0))

    if os.path.exists(dst_img):
        os.remove(dst_img)

    print("\n================ HDTOOLBOX SUMMARY ================", flush=True)
    all_ok = True
    for name, val in ok_list:
        print(f"  [{'PASS' if val else 'FAIL'}] {name}", flush=True)
        if not val:
            all_ok = False
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
