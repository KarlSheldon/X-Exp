#!/usr/bin/env python3
import os, subprocess, sys, tempfile

TOOL = sys.argv[1] if len(sys.argv) > 1 else "/home/antigravity/AmigaDev/build/linux-full/fs_host_tool"

def make_img(path, size_mb):
    with open(path, "wb") as f:
        f.truncate(size_mb * 1024 * 1024)

def main():
    subprocess.check_call([TOOL, "selftest"])
    with tempfile.TemporaryDirectory() as td:
        # 1. Clean-room Amiga PFS3, OFS, FFS
        for name in ["PFS3", "OFS", "FFS"]:
            p = os.path.join(td, f"{name}.img")
            make_img(p, 8)
            subprocess.check_call([TOOL, "test_rw", p, name, "fmt"])

        # 2. FAT32 formatted by our driver -> fsck.vfat -n
        fat32 = os.path.join(td, "fat32.img")
        make_img(fat32, 36)
        subprocess.check_call([TOOL, "test_rw", fat32, "FAT32", "fmt"])
        subprocess.check_call(["fsck.vfat", "-n", fat32])
        print("PASS host fsck.vfat on FAT32")

        # 3. FAT16 formatted by host mkfs.vfat -> R/W by our driver -> fsck.vfat -n
        fat16 = os.path.join(td, "fat16.img")
        make_img(fat16, 16)
        subprocess.check_call(["mkfs.vfat", "-F", "16", fat16], stdout=subprocess.DEVNULL)
        subprocess.check_call([TOOL, "test_rw", fat16, "FAT16"])
        subprocess.check_call(["fsck.vfat", "-n", fat16])
        print("PASS host fsck.vfat on FAT16")

        # 4. ext2 formatted by our driver -> e2fsck -fn
        ext2_own = os.path.join(td, "ext2_own.img")
        make_img(ext2_own, 8)
        subprocess.check_call([TOOL, "test_rw", ext2_own, "EXT2", "fmt"])
        subprocess.check_call(["e2fsck", "-fn", ext2_own])
        print("PASS host e2fsck -fn on our formatted ext2!")

        # 5. ext4 formatted by host mkfs.ext4 -> R/W by our driver -> e2fsck -fn
        ext4 = os.path.join(td, "ext4.img")
        make_img(ext4, 16)
        subprocess.check_call(["mkfs.ext4", "-q", "-F", "-O", "^metadata_csum", ext4])
        subprocess.check_call([TOOL, "test_rw", ext4, "EXT4"])
        subprocess.check_call(["e2fsck", "-fn", ext4])
        print("PASS host e2fsck -fn on ext4")

        # 6. exFAT formatted by our driver -> fsck.exfat -n
        exfat = os.path.join(td, "exfat.img")
        make_img(exfat, 16)
        subprocess.check_call([TOOL, "test_rw", exfat, "EXFAT", "fmt"])
        subprocess.check_call(["fsck.exfat", "-n", exfat])
        print("PASS host fsck.exfat -n on our formatted exFAT!")

        # 7. NTFS formatted by host mkfs.ntfs -> R/W by our driver + our format
        ntfs = os.path.join(td, "ntfs.img")
        make_img(ntfs, 16)
        subprocess.check_call(["mkfs.ntfs", "-Q", "-F", ntfs], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.check_call([TOOL, "test_rw", ntfs, "NTFS"])
        ntfs_own = os.path.join(td, "ntfs_own.img")
        make_img(ntfs_own, 16)
        subprocess.check_call([TOOL, "test_rw", ntfs_own, "NTFS", "fmt"])

        # 8. HFS+ formatted by our driver + host mkfs.hfsplus
        hfsp = os.path.join(td, "hfsplus.img")
        make_img(hfsp, 16)
        subprocess.check_call([TOOL, "test_rw", hfsp, "HFSPLUS", "fmt"])
        hfsp_host = os.path.join(td, "hfsplus_host.img")
        make_img(hfsp_host, 16)
        subprocess.check_call(["mkfs.hfsplus", hfsp_host], stdout=subprocess.DEVNULL)
        subprocess.check_call([TOOL, "test_rw", hfsp_host, "HFSPLUS"])

        # 9. APFS clean-room unencrypted R/W (Fletcher-64 checksummed)
        apfs_rw = os.path.join(td, "apfs_rw.img")
        make_img(apfs_rw, 8)
        subprocess.check_call([TOOL, "test_rw", apfs_rw, "APFS", "fmt"])

        # 10. APFS synthetic bare NXSB container header -> verified RO fallback
        apfs_ro = os.path.join(td, "apfs_ro.img")
        with open(apfs_ro, "wb") as f:
            blk = bytearray(4096)
            blk[32:36] = b"NXSB"
            f.write(blk)
            f.truncate(4 * 1024 * 1024)
        subprocess.check_call([TOOL, "test_rw", apfs_ro, "APFS", "ro"])

    print("ALL MULTI-FS & PARTITION TESTS PASSED!")

if __name__ == "__main__":
    main()
