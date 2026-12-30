#!/usr/bin/env python3
r"""
Generates additional bootable media and VM distribution formats from the verified
AmigaOS68k-AmigaDOS-USB.img GPT UEFI image:
  1. <out_prefix>.iso (+ .sha256)          Hybrid ISO 9660 + El Torito UEFI (0xEF) + GPT Live CD/USB
  2. <out_prefix>-VMware.zip (+ .sha256)   VMware Workstation/Fusion/ESXi (.vmdk + .vmx + README-VMware.md)
  3. <out_prefix>.qcow2 (+ .sha256)        Proxmox VE / KVM / QEMU compressed QCOW2 (compat=1.1)
"""
import argparse, hashlib, os, shutil, struct, subprocess, sys, tempfile, uuid, zipfile, zlib

SECTOR = 512
ISO_BLK = 2048
ESP_MB = 16
ESP_LBA512 = 2048
ESP_SECS512 = ESP_MB * 2048  # 32768 (fits in 16-bit El Torito sector count <= 65535!)
SYS_LBA512 = ESP_LBA512 + ESP_SECS512  # 34816 (ISO LBA 8704)

GUID_ESP   = uuid.UUID("C12A7328-F81F-11D2-BA4B-00A0C93EC93B").bytes_le
GUID_BASIC = uuid.UUID("EBD0A0A2-B9E5-4433-87C0-68B6B72699C7").bytes_le

def both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)

def both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)

def sha256_sidecar(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for ch in iter(lambda: f.read(1024 * 1024), b""):
            h.update(ch)
    digest = h.hexdigest()
    with open(path + ".sha256", "w") as sf:
        sf.write(f"{digest}  {os.path.basename(path)}\n")
    return digest

def read_usb_gpt_part2(usb_img):
    with open(usb_img, "rb") as f:
        f.seek(SECTOR)
        hdr = f.read(SECTOR)
        if hdr[:8] != b"EFI PART":
            raise RuntimeError(f"{usb_img}: missing EFI PART header at LBA 1")
        ent_lba = struct.unpack_from("<Q", hdr, 72)[0]
        ent_sz = struct.unpack_from("<I", hdr, 84)[0]
        f.seek(ent_lba * SECTOR + ent_sz)  # partition 2 (index 1)
        ent = f.read(ent_sz)
        first_lba = struct.unpack_from("<Q", ent, 32)[0]
        last_lba = struct.unpack_from("<Q", ent, 40)[0]
        if first_lba == 0 or last_lba <= first_lba:
            raise RuntimeError(f"{usb_img}: invalid GPT partition 2 bounds ({first_lba}..{last_lba})")
        return first_lba, (last_lba - first_lba + 1)

def make_dir_rec(lba, data_len, flags, name_bytes):
    rec_len = 33 + len(name_bytes)
    if rec_len & 1:
        rec_len += 1
    b = bytearray(rec_len)
    b[0] = rec_len
    b[2:10] = both32(lba)
    b[10:18] = both32(data_len)
    b[18:25] = bytes([126, 12, 20, 0, 0, 0, 0])  # 2026-12-20 00:00:00 UTC
    b[25] = flags
    b[28:32] = both16(1)
    b[32] = len(name_bytes)
    b[33:33 + len(name_bytes)] = name_bytes
    return bytes(b)

def make_protective_mbr(total_lba512):
    mbr = bytearray(SECTOR)
    pe = 446
    mbr[pe + 4] = 0xEE
    mbr[pe + 1:pe + 4] = b"\x00\x02\x00"
    mbr[pe + 5:pe + 8] = b"\xFF\xFF\xFF"
    struct.pack_into("<I", mbr, pe + 8, 1)
    struct.pack_into("<I", mbr, pe + 12, min(total_lba512 - 1, 0xFFFFFFFF))
    mbr[510] = 0x55
    mbr[511] = 0xAA
    return bytes(mbr)

def make_gpt_header(my_lba, alt_lba, first_usable, last_usable, disk_guid, ent_lba, ent_crc, num_ents=128, ent_sz=128):
    hdr = bytearray(SECTOR)
    hdr[0:8] = b"EFI PART"
    struct.pack_into("<I", hdr, 8, 0x00010000)
    struct.pack_into("<I", hdr, 12, 92)
    struct.pack_into("<Q", hdr, 24, my_lba)
    struct.pack_into("<Q", hdr, 32, alt_lba)
    struct.pack_into("<Q", hdr, 40, first_usable)
    struct.pack_into("<Q", hdr, 48, last_usable)
    hdr[56:72] = disk_guid
    struct.pack_into("<Q", hdr, 72, ent_lba)
    struct.pack_into("<I", hdr, 80, num_ents)
    struct.pack_into("<I", hdr, 84, ent_sz)
    struct.pack_into("<I", hdr, 88, ent_crc)
    crc = zlib.crc32(hdr[:92]) & 0xFFFFFFFF
    struct.pack_into("<I", hdr, 16, crc)
    return bytes(hdr)

def build_hybrid_iso(build_dir, usb_img, out_iso):
    sys_src_lba, sys_secs_raw = read_usb_gpt_part2(usb_img)
    # Align total PFS3 partition span up to ISO 2048B boundary (4 sectors)
    sys_secs_aligned = (sys_secs_raw + 3) & ~3
    # Reserve 128 sectors (64 KiB) after PFS3 so backup GPT sits cleanly on a 2048B boundary
    total_lba512 = SYS_LBA512 + sys_secs_aligned + 128
    total_iso_blks = total_lba512 // 4

    with tempfile.TemporaryDirectory() as td:
        esp_img = os.path.join(td, "esp16.img")
        with open(esp_img, "wb") as f:
            f.truncate(ESP_SECS512 * SECTOR)
        # FAT16 (FAT32 requires >= ~33 MiB; 16 MiB fits El Torito 16-bit sector count!)
        subprocess.check_call(["mkfs.vfat", "-F", "16", "-n", "ESP", esp_img], stdout=subprocess.DEVNULL)
        for sub in ["::/EFI", "::/EFI/BOOT", "::/boot", "::/boot/kmods"]:
            subprocess.check_call(["mmd", "-i", esp_img, sub])
        for src, dst in [
            ("BOOTX64.EFI",         "::/EFI/BOOT/BOOTX64.EFI"),
            ("ukernel.elf",         "::/boot/ukernel.elf"),
            ("kickstart31.rom",     "::/boot/kickstart31.rom"),
            ("kickstart31_ext.rom", "::/boot/kickstart31_ext.rom"),
        ]:
            subprocess.check_call(["mcopy", "-i", esp_img, os.path.join(build_dir, src), dst])
        for km in ["sample_drv.kmod", "gfx_rtg.kmod", "audio_ac97.kmod", "printer_spool.kmod"]:
            kmp = os.path.join(build_dir, km)
            if os.path.isfile(kmp):
                subprocess.check_call(["mcopy", "-i", esp_img, kmp, f"::/boot/kmods/{km}"])
        nsh = os.path.join(td, "startup.nsh")
        with open(nsh, "wb") as nf:
            nf.write(b"\\EFI\\BOOT\\BOOTX64.EFI\r\n")
        subprocess.check_call(["mcopy", "-i", esp_img, nsh, "::/startup.nsh"])

        # Prepare GPT partition entries (128 * 128 = 16384 bytes = 32 sectors)
        ents = bytearray(128 * 128)
        def put_ent(idx, tguid, first_lba, last_lba, name):
            o = idx * 128
            ents[o:o + 16] = tguid
            ents[o + 16:o + 32] = uuid.uuid4().bytes_le
            struct.pack_into("<Q", ents, o + 32, first_lba)
            struct.pack_into("<Q", ents, o + 40, last_lba)
            enc = name.encode("utf-16le")[:72]
            ents[o + 56:o + 56 + len(enc)] = enc

        put_ent(0, GUID_ESP,   ESP_LBA512, ESP_LBA512 + ESP_SECS512 - 1, "ESP")
        put_ent(1, GUID_BASIC, SYS_LBA512, SYS_LBA512 + sys_secs_raw - 1, "AmigaSys")
        ent_crc = zlib.crc32(ents) & 0xFFFFFFFF
        disk_guid = uuid.uuid4().bytes_le
        first_usable = 34
        last_usable = total_lba512 - 34

        # ISO 9660 PVD (LBA 16), El Torito BRVD (17), VDST (18), Boot Catalog (19), Root Dir (20), README (21)
        readme = (
            b"AmI x64 v0.7 / AmI x64 Rom v.07 Hybrid UEFI Live ISO (Kickstart/Workbench 3.1/3.2 compatible)\r\n"
            b"Boot via UEFI optical drive (SATAPI/ATAPI) or write raw to USB stick.\r\n"
            b"Use HDInstall from AmigaDOS shell to install onto an internal NVMe/SATA disk.\r\n"
        )
        pvd = bytearray(ISO_BLK)
        pvd[0] = 0x01
        pvd[1:6] = b"CD001"
        pvd[6] = 0x01
        pvd[8:40] = b"AMIGAOS68K".ljust(32, b" ")
        pvd[40:72] = b"AMIGAOS68K".ljust(32, b" ")
        pvd[80:88] = both32(total_iso_blks)
        pvd[120:124] = both16(1)
        pvd[124:128] = both16(1)
        pvd[128:132] = both16(ISO_BLK)
        pvd[156:190] = make_dir_rec(20, ISO_BLK, 0x02, b"\x00")
        pvd[881] = 1

        brvd = bytearray(ISO_BLK)
        brvd[0] = 0x00
        brvd[1:6] = b"CD001"
        brvd[6] = 0x01
        brvd[7:39] = b"EL TORITO SPECIFICATION".ljust(32, b"\x00")
        struct.pack_into("<I", brvd, 71, 19)  # catalog at ISO LBA 19

        vdst = bytearray(ISO_BLK)
        vdst[0] = 0xFF
        vdst[1:6] = b"CD001"
        vdst[6] = 0x01

        cat = bytearray(ISO_BLK)
        # Validation Entry (UEFI platform ID 0xEF)
        cat[0] = 0x01
        cat[1] = 0xEF
        cat[4:28] = b"AmigaOS68k".ljust(24, b"\x00")
        cat[30] = 0x55
        cat[31] = 0xAA
        wsum = sum(struct.unpack_from("<16H", cat, 0)) & 0xFFFF
        struct.pack_into("<H", cat, 28, (-wsum) & 0xFFFF)
        # Default Bootable Entry (no emulation, 32768 * 512B sectors at ISO LBA 512)
        cat[32] = 0x88
        cat[33] = 0x00
        cat[36] = 0xEF
        struct.pack_into("<H", cat, 38, ESP_SECS512)
        struct.pack_into("<I", cat, 40, ESP_LBA512 // 4)

        root_dir = bytearray(ISO_BLK)
        d0 = make_dir_rec(20, ISO_BLK, 0x02, b"\x00")
        d1 = make_dir_rec(20, ISO_BLK, 0x02, b"\x01")
        d2 = make_dir_rec(21, len(readme), 0x00, b"README.TXT;1")
        root_dir[0:len(d0)] = d0
        pos = len(d0)
        root_dir[pos:pos + len(d1)] = d1
        pos += len(d1)
        root_dir[pos:pos + len(d2)] = d2

        with open(out_iso, "wb") as out:
            out.truncate(total_lba512 * SECTOR)
            # Protective MBR + Primary GPT (System Area LBAs 0..33)
            out.seek(0)
            out.write(make_protective_mbr(total_lba512))
            out.write(make_gpt_header(1, total_lba512 - 1, first_usable, last_usable, disk_guid, 2, ent_crc))
            out.write(ents)
            # ISO 9660 + El Torito descriptors
            out.seek(16 * ISO_BLK)
            out.write(pvd)
            out.write(brvd)
            out.write(vdst)
            out.write(cat)
            out.write(root_dir)
            out.write(readme)
            # 16 MiB FAT16 ESP at LBA 2048 (ISO LBA 512)
            out.seek(ESP_LBA512 * SECTOR)
            with open(esp_img, "rb") as ef:
                shutil.copyfileobj(ef, out, 1024 * 1024)
            # Verbatim PFS3 AmigaSys partition at LBA 34816 (ISO LBA 8704)
            out.seek(SYS_LBA512 * SECTOR)
            with open(usb_img, "rb") as uf:
                uf.seek(sys_src_lba * SECTOR)
                rem = sys_secs_raw * SECTOR
                while rem > 0:
                    ch = uf.read(min(rem, 1024 * 1024))
                    if not ch:
                        break
                    out.write(ch)
                    rem -= len(ch)
            # Backup GPT entries + header at end of image
            out.seek((total_lba512 - 33) * SECTOR)
            out.write(ents)
            out.write(make_gpt_header(total_lba512 - 1, 1, first_usable, last_usable, disk_guid, total_lba512 - 33, ent_crc))

    digest = sha256_sidecar(out_iso)
    print(f"[mkformats] Built Hybrid UEFI Live ISO: {out_iso} ({os.path.getsize(out_iso) // (1024*1024)} MiB, sha256={digest[:16]}...)")

def build_vmware_zip(usb_img, out_zip, vm_name, readme_path):
    with tempfile.TemporaryDirectory() as td:
        vmdk = os.path.join(td, f"{vm_name}.vmdk")
        vmx  = os.path.join(td, f"{vm_name}.vmx")
        subprocess.check_call([
            "qemu-img", "convert", "-f", "raw", "-O", "vmdk",
            "-o", "subformat=monolithicSparse", usb_img, vmdk
        ])
        vmx_txt = (
            '.encoding = "UTF-8"\n'
            'config.version = "8"\n'
            'virtualHW.version = "19"\n'
            f'displayName = "{vm_name}"\n'
            'guestOS = "other-64"\n'
            'firmware = "efi"\n'
            'numvcpus = "2"\n'
            'memsize = "2048"\n'
            'sata0.present = "TRUE"\n'
            'sata0:0.present = "TRUE"\n'
            f'sata0:0.fileName = "{vm_name}.vmdk"\n'
            'ethernet0.present = "TRUE"\n'
            'ethernet0.virtualDev = "e1000e"\n'
            'ethernet0.connectionType = "nat"\n'
            'ethernet0.addressType = "generated"\n'
            'sound.present = "TRUE"\n'
            'sound.virtualDev = "hdaudio"\n'
            'sound.autodetect = "TRUE"\n'
            'usb_xhci.present = "TRUE"\n'
            'svga.autodetect = "TRUE"\n'
            'svga.vramSize = "67108864"\n'
        )
        with open(vmx, "w") as f:
            f.write(vmx_txt)
        with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
            zf.write(vmdk, arcname=f"{vm_name}/{vm_name}.vmdk")
            zf.write(vmx,  arcname=f"{vm_name}/{vm_name}.vmx")
            if readme_path and os.path.isfile(readme_path):
                zf.write(readme_path, arcname=f"{vm_name}/README-VMware.md")
    digest = sha256_sidecar(out_zip)
    print(f"[mkformats] Built VMware ZIP: {out_zip} ({os.path.getsize(out_zip) // (1024*1024)} MiB, sha256={digest[:16]}...)")

def build_qcow2(usb_img, out_qcow2):
    subprocess.check_call([
        "qemu-img", "convert", "-f", "raw", "-O", "qcow2",
        "-c", "-o", "compat=1.1", usb_img, out_qcow2
    ])
    digest = sha256_sidecar(out_qcow2)
    print(f"[mkformats] Built QCOW2: {out_qcow2} ({os.path.getsize(out_qcow2) // (1024*1024)} MiB, sha256={digest[:16]}...)")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("build_dir")
    ap.add_argument("usb_img")
    ap.add_argument("out_prefix")
    ap.add_argument("--readme", default=None)
    args = ap.parse_args()

    vm_name = os.path.basename(args.out_prefix)
    build_hybrid_iso(args.build_dir, args.usb_img, args.out_prefix + ".iso")
    build_vmware_zip(args.usb_img, args.out_prefix + "-VMware.zip", vm_name, args.readme)
    build_qcow2(args.usb_img, args.out_prefix + ".qcow2")

if __name__ == "__main__":
    main()
