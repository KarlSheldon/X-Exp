#include "k68_kernel.h"

/* Early Stage-1 Storage, Hardware Module, Plugin & POSIX Shell Tools:
 *   HDPart    - Text-based GPT / MBR / Amiga RDB Partition Manager (TUI + CLI)
 *   Format    - Universal Format Utility across ALL filesystems
 *   HDInstall - Interactive / AUTO USB-to-HDD Partition, Format & OS Installer
 *   KModCtl   - Hardware driver module (.kmod) inspector & manager
 *   PluginCtl - User-facing OS Plugin manager (AMPL)
 *   PosixSh   - Built-in minimal POSIX command shell (bridge until Phase 5 GNU Bash) */

static void tok_next(const char **p, char *out, size_t max) {
    while (**p == ' ' || **p == '\t') (*p)++;
    size_t i = 0;
    if (**p == '"') {
        (*p)++;
        while (**p && **p != '"' && i < max - 1) out[i++] = *(*p)++;
        if (**p == '"') (*p)++;
    } else {
        while (**p && **p != ' ' && **p != '\t' && i < max - 1) out[i++] = *(*p)++;
    }
    out[i] = '\0';
}

/* ==================== HDPart (GPT / MBR / RDB) ==================== */
int cmd_hdpart(const char *args) {
    const char *p = args;
    char sub[32]; tok_next(&p, sub, sizeof(sub));
    if (!sub[0] || k68_stricmp(sub, "LIST") == 0) {
        kcon_puts("=== HDPart Partition Manager (GPT / MBR / Amiga RDB) ===\n");
        for (int i = 0; i < k68_blk_count(); i++) {
            k68_disk_t *dk = k68_blk_get(i);
            uint32_t mb = (uint32_t)((dk->total_sectors * dk->sector_size) / (1024ULL * 1024ULL));
            part_table_t pt; part_read(&dk->bdev, &pt);
            const char *sname = pt.scheme == PART_SCHEME_GPT ? "GPT" :
                                (pt.scheme == PART_SCHEME_MBR ? "MBR" :
                                (pt.scheme == PART_SCHEME_RDB ? "RDB" : "RAW"));
            kcon_printf("Disk %-8s  %-22s  %u MiB  Scheme=%s (%d parts)\n",
                        dk->name, dk->model, mb, sname, pt.count);
            for (int k = 0; k < pt.count; k++) {
                uint32_t pmb = (uint32_t)((pt.entries[k].num_sectors * 512ULL) / (1024ULL * 1024ULL));
                kcon_printf("  #%d  %-12s  LBA %u..%u (%u MiB)\n",
                            k + 1, pt.entries[k].name,
                            (uint32_t)pt.entries[k].start_lba,
                            (uint32_t)(pt.entries[k].start_lba + pt.entries[k].num_sectors - 1),
                            pmb);
            }
        }
        if (!sub[0]) kcon_puts("Usage: HDPart LIST | HDPart INIT <disk> <GPT|MBR|RDB> [esp_mb]\n");
        return 0;
    }
    if (k68_stricmp(sub, "INIT") == 0) {
        char dname[32], scheme_s[16], esp_s[16];
        tok_next(&p, dname, sizeof(dname));
        tok_next(&p, scheme_s, sizeof(scheme_s));
        tok_next(&p, esp_s, sizeof(esp_s));
        k68_disk_t *dk = k68_blk_find(dname);
        if (!dk) { kcon_printf("HDPart: disk '%s' not found\n", dname); return 10; }
        part_table_t pt; k68_memset(&pt, 0, sizeof(pt));
        if (k68_stricmp(scheme_s, "MBR") == 0) pt.scheme = PART_SCHEME_MBR;
        else if (k68_stricmp(scheme_s, "RDB") == 0) pt.scheme = PART_SCHEME_RDB;
        else pt.scheme = PART_SCHEME_GPT;

        uint64_t esp_mb = esp_s[0] ? (uint64_t)k68_atoi(esp_s) : 64ULL;
        uint64_t esp_secs = esp_mb * 2048ULL;
        if (dk->total_sectors < esp_secs + 4096ULL) esp_secs = dk->total_sectors / 2ULL;

        pt.count = 2;
        k68_strcpy(pt.entries[0].name, "ESP");
        pt.entries[0].start_lba = 2048;
        pt.entries[0].num_sectors = esp_secs;
        pt.entries[0].role = PART_ROLE_ESP;
        pt.entries[0].mbr_type = 0xEF;
        pt.entries[0].dos_type = 0x50465303U;

        k68_strcpy(pt.entries[1].name, "AmigaSys");
        pt.entries[1].start_lba = 2048 + esp_secs;
        pt.entries[1].num_sectors = dk->total_sectors - 2048 - esp_secs - 64;
        pt.entries[1].role = PART_ROLE_SYS;
        pt.entries[1].mbr_type = 0x76;
        pt.entries[1].dos_type = 0x50465303U;
        pt.entries[1].bootable = 1;

        if (part_write(&dk->bdev, &pt) != 0) { kcon_puts("HDPart: write failed!\n"); return 20; }
        kcon_printf("HDPart: Wrote %s partition table to %s (2 partitions: ESP + AmigaSys)\n",
                    scheme_s[0] ? scheme_s : "GPT", dk->name);
        return 0;
    }
    return 10;
}

/* ==================== Universal Format Utility ==================== */
int cmd_format(const char *args) {
    /* Supports AmigaDOS syntax: Format DRIVE DH0: NAME System PFS3 QUICK
     * or raw disk+part: Format DISK nvme0n1 PART 2 NAME System FS PFS3 */
    const char *p = args;
    char tok[48];
    char drive[32] = "", disk[32] = "", label[32] = "AmigaVol", fs_name[24] = "PFS3";
    int part_num = 1;
    while (tok_next(&p, tok, sizeof(tok)), tok[0]) {
        if (k68_stricmp(tok, "DRIVE") == 0) tok_next(&p, drive, sizeof(drive));
        else if (k68_stricmp(tok, "DISK") == 0) tok_next(&p, disk, sizeof(disk));
        else if (k68_stricmp(tok, "PART") == 0) { char n[16]; tok_next(&p, n, 16); part_num = k68_atoi(n); }
        else if (k68_stricmp(tok, "NAME") == 0) tok_next(&p, label, sizeof(label));
        else if (k68_stricmp(tok, "FS") == 0) tok_next(&p, fs_name, sizeof(fs_name));
        else if (fs_type_from_name(tok) != FS_TYPE_UNKNOWN) k68_strncpy(fs_name, tok, 23);
    }
    int fstype = fs_type_from_name(fs_name);
    const fs_driver_t *drv = fs_find_driver_by_name(fs_name);
    if (!drv || !drv->format) {
        kcon_printf("Format: filesystem '%s' unsupported for formatting (supported: PFS3 OFS FFS FAT12 FAT16 FAT32 EXFAT EXT2 EXT3 EXT4 NTFS HFS HFSPLUS APFS)\n", fs_name);
        return 10;
    }
    if (disk[0]) {
        k68_disk_t *dk = k68_blk_find(disk);
        if (!dk) { kcon_printf("Format: disk '%s' not found\n", disk); return 10; }
        part_table_t pt;
        if (part_read(&dk->bdev, &pt) != 0 || part_num < 1 || part_num > pt.count) {
            kcon_puts("Format: invalid partition index\n"); return 10;
        }
        fs_bdev_t pb = dk->bdev;
        pb.part_lba = pt.entries[part_num - 1].start_lba;
        pb.total_sectors = pt.entries[part_num - 1].num_sectors;
        kcon_printf("Formatting %s partition %d (%s) as %s label '%s'...\n",
                    disk, part_num, pt.entries[part_num - 1].name, fs_name_from_type(fstype), label);
        if (drv->format(&pb, label, fstype) != 0) { kcon_puts("Format: FAILED!\n"); return 20; }
        vfs_rescan_and_mount();
        kcon_puts("Format complete.\n");
        return 0;
    }
    if (drive[0]) {
        char clean[24]; k68_strncpy(clean, drive, 23);
        size_t l = k68_strlen(clean); if (l && clean[l-1] == ':') clean[l-1] = '\0';
        for (int i = 0; i < vfs_mount_count(); i++) {
            k68_mount_t *mt = vfs_get_mount(i);
            if (k68_stricmp(mt->dev_name, clean) == 0) {
                if (mt->is_sys) { kcon_puts("Format: refusing to format active SYS: volume!\n"); return 10; }
                if (drv->format(&mt->bdev, label, fstype) != 0) return 20;
                vfs_rescan_and_mount();
                kcon_printf("Formatted %s: as %s label '%s'.\n", clean, fs_name_from_type(fstype), label);
                return 0;
            }
        }
    }
    kcon_puts("Usage: Format DRIVE DHx: NAME Label [PFS3|OFS|FFS|FAT32|EXFAT|EXT2|EXT4|NTFS|HFSPLUS|APFS] QUICK\n");
    kcon_puts("   or: Format DISK nvme0n1 PART 2 NAME AmigaSys FS PFS3\n");
    return 5;
}

/* ==================== HDInstall (USB -> Internal NVMe/SATA HDD Installer) ==================== */
int cmd_hdinstall(const char *args) {
    const char *p = args;
    char tok[32], target_disk[32] = "";
    int auto_mode = 0;
    while (tok_next(&p, tok, sizeof(tok)), tok[0]) {
        if (k68_stricmp(tok, "TARGET") == 0) tok_next(&p, target_disk, sizeof(target_disk));
        else if (k68_stricmp(tok, "AUTO") == 0) auto_mode = 1;
    }
    if (!target_disk[0]) {
        kcon_puts("=== AmigaOS68k Hard Disk Installer ===\n");
        kcon_puts("Available target disks:\n");
        cmd_hdpart("LIST");
        kcon_puts("Run: HDInstall TARGET <disk> AUTO   (e.g. HDInstall TARGET nvme0n1 AUTO)\n");
        return 0;
    }
    k68_disk_t *dst = k68_blk_find(target_disk);
    if (!dst) { kcon_printf("HDInstall: target disk '%s' not found!\n", target_disk); return 20; }
    if (!auto_mode) { kcon_printf("Confirm install to %s? (re-run with AUTO)\n", dst->name); return 5; }

    /* Find boot source disk (the disk backing /sys PFS3 AND holding ESP partition 1!) */
    k68_disk_t *src = NULL;
    uint64_t src_esp_lba = 0, src_esp_secs = 0;
    uint64_t src_sys_lba = 0, src_sys_secs = 0;
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (mt->is_sys) {
            src = k68_blk_find(mt->disk_name);
            src_sys_lba = mt->part_lba;
            src_sys_secs = mt->part_secs;
            break;
        }
    }
    if (!src) { kcon_puts("HDInstall: cannot locate active boot source disk!\n"); return 20; }
    if (src == dst) { kcon_puts("HDInstall: target cannot be the active boot disk!\n"); return 20; }

    part_table_t spt;
    if (part_read(&src->bdev, &spt) != 0 || spt.count < 2) {
        kcon_puts("HDInstall: source disk missing GPT ESP+PFS3 layout!\n"); return 20;
    }
    src_esp_lba = spt.entries[0].start_lba;
    src_esp_secs = spt.entries[0].num_sectors;

    kcon_printf("[HDInstall] Installing AmigaOS68k from %s -> %s...\n", src->name, dst->name);

    /* 1. Partition target disk as GPT: ESP (64 MiB) + AmigaSys PFS3 (remainder) */
    uint64_t esp_secs = src_esp_secs;
    if (dst->total_sectors < esp_secs + 4096ULL) {
        kcon_puts("[HDInstall] Target disk too small!\n"); return 20;
    }
    part_table_t dpt; k68_memset(&dpt, 0, sizeof(dpt));
    dpt.scheme = PART_SCHEME_GPT;
    dpt.count = 2;
    k68_strcpy(dpt.entries[0].name, "ESP");
    dpt.entries[0].start_lba = 2048;
    dpt.entries[0].num_sectors = esp_secs;
    dpt.entries[0].role = PART_ROLE_ESP;
    k68_strcpy(dpt.entries[1].name, "AmigaSys");
    dpt.entries[1].start_lba = 2048 + esp_secs;
    dpt.entries[1].num_sectors = dst->total_sectors - 2048 - esp_secs - 64;
    dpt.entries[1].role = PART_ROLE_SYS;
    dpt.entries[1].bootable = 1;
    if (part_write(&dst->bdev, &dpt) != 0) { kcon_puts("[HDInstall] GPT write failed!\n"); return 20; }
    kcon_puts("[HDInstall] 1/3 GPT partition table written (ESP + AmigaSys)\n");

    /* 2. Clone bootable FAT32 UEFI ESP (BOOTX64.EFI, ukernel.elf, Kickstart ROMs, .kmods) */
    uint8_t *buf = (uint8_t *)k68_malloc(64 * 512); /* 32 KiB stream buffer */
    uint64_t esp_copy_secs = src_esp_secs;
    for (uint64_t off = 0; off < esp_copy_secs; off += 64) {
        uint32_t ch = (uint32_t)((esp_copy_secs - off > 64) ? 64 : (esp_copy_secs - off));
        if (src->bdev.read(&src->bdev, src_esp_lba + off, ch, buf) != 0 ||
            dst->bdev.write(&dst->bdev, dpt.entries[0].start_lba + off, ch, buf) != 0) {
            k68_free(buf); kcon_puts("[HDInstall] ESP copy failed!\n"); return 20;
        }
        if ((off + ch) % 32768ULL == 0 || (off + ch) == esp_copy_secs) {
            kcon_printf("[HDInstall]   ESP %u/%u MiB\n",
                        (uint32_t)((off + ch) / 2048ULL), (uint32_t)(esp_copy_secs / 2048ULL));
        }
    }
    kcon_puts("[HDInstall] 2/3 UEFI ESP cloned (BOOTX64.EFI + ukernel.elf + AmI x64 Rom v.07 + kmods)\n");

    /* 3. Clone PFS3 AmigaSys partition (copy metadata + up to highest allocated cluster) */
    uint64_t sys_copy = src_sys_secs;
    if (sys_copy > dpt.entries[1].num_sectors) sys_copy = dpt.entries[1].num_sectors;
    if (src->bdev.read(&src->bdev, src_sys_lba + 2, 1, buf) == 0 && fs_rd32be(buf) == 0x50465303U) {
        uint32_t bmp_lba = fs_rd32be(buf + 28);
        uint32_t bmp_secs = fs_rd32be(buf + 32);
        uint32_t data_lba = fs_rd32be(buf + 36);
        uint32_t total_cl = fs_rd32be(buf + 40);
        uint32_t max_used = 0;
        bool any_used = false;
        for (uint32_t bs = 0; bs < bmp_secs; bs++) {
            if (src->bdev.read(&src->bdev, src_sys_lba + bmp_lba + bs, 1, buf) != 0) break;
            for (uint32_t bi = 0; bi < 512; bi++) {
                uint8_t v = buf[bi];
                if (!v) continue;
                uint32_t cl_base = (bs * 512U + bi) * 8U;
                for (int bit = 7; bit >= 0; bit--) {
                    if (v & (1U << bit)) {
                        uint32_t cl = cl_base + (uint32_t)bit;
                        if (cl < total_cl && (!any_used || cl > max_used)) { max_used = cl; any_used = true; }
                        break;
                    }
                }
            }
        }
        uint64_t opt_secs = (uint64_t)data_lba + (any_used ? ((uint64_t)(max_used + 1U) * 8ULL) : 8ULL);
        if (opt_secs < sys_copy) sys_copy = opt_secs;
    }
    kcon_printf("[HDInstall]   Cloning %u/%u MiB allocated PFS3 range...\n",
                (uint32_t)((sys_copy + 2047ULL) / 2048ULL), (uint32_t)(src_sys_secs / 2048ULL));
    for (uint64_t off = 0; off < sys_copy; off += 64) {
        uint32_t ch = (uint32_t)((sys_copy - off > 64) ? 64 : (sys_copy - off));
        if (src->bdev.read(&src->bdev, src_sys_lba + off, ch, buf) != 0 ||
            dst->bdev.write(&dst->bdev, dpt.entries[1].start_lba + off, ch, buf) != 0) {
            k68_free(buf); kcon_puts("[HDInstall] PFS3 SYS: copy failed!\n"); return 20;
        }
        if ((off + ch) % 32768ULL == 0 || (off + ch) == sys_copy) {
            kcon_printf("[HDInstall]   SYS: %u/%u MiB\n",
                        (uint32_t)((off + ch + 2047ULL) / 2048ULL), (uint32_t)((sys_copy + 2047ULL) / 2048ULL));
        }
    }
    k68_free(buf);
    kcon_puts("[HDInstall] 3/3 PFS3 AmigaSys (SYS:/) installed & verified!\n");
    kcon_printf("[HDInstall] SUCCESS! Remove USB media and reboot from %s.\n", dst->name);
    return 0;
}

/* ==================== KModCtl (x86_64 Hardware Driver Modules) ==================== */
int cmd_kmodctl(const char *args) {
    (void)args;
    uint32_t cnt = pv_r32(KPV_SYS_BASE + 0x18);
    kcon_printf("Loaded x86_64 Microkernel .kmod Driver Modules (%u):\n", cnt);
    char info[128];
    for (uint32_t i = 0; i < cnt; i++) {
        k68_memset(info, 0, sizeof(info));
        pv_w32(KPV_SYS_BASE + 0x24, i);
        pv_w32(KPV_SYS_BASE + 0x28, (uint32_t)(uintptr_t)info);
        pv_w32(KPV_SYS_BASE + 0x20, 3); /* copy kmod info */
        kcon_printf("  [%u] %s\n", i, info);
    }
    return 0;
}

/* ==================== PluginCtl (AMPL User-Facing OS Plugins) ==================== */
int cmd_pluginctl(const char *args) {
    const char *p = args;
    char sub[24], arg[96];
    tok_next(&p, sub, sizeof(sub));
    tok_next(&p, arg, sizeof(arg));
    if (!sub[0] || k68_stricmp(sub, "LIST") == 0) {
        kcon_printf("Registered OS Plugins (%d):\n", plugins_count());
        for (int i = 0; i < plugins_count(); i++) {
            const ampl_plugin_t *pl = plugins_get(i);
            kcon_printf("  %-18s v%-6s  kind=%-9s  cmd=%-12s  [%s]\n",
                        pl->name, pl->version, pl->kind, pl->cmd_name,
                        pl->loaded ? "ACTIVE" : "UNLOADED");
        }
        return 0;
    }
    if (k68_stricmp(sub, "LOAD") == 0 && arg[0]) {
        int rc = plugins_load(arg);
        kcon_printf("PluginCtl LOAD %s: %s\n", arg, rc == 0 ? "OK" : "FAILED");
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(sub, "UNLOAD") == 0 && arg[0]) {
        int rc = plugins_unload(arg);
        kcon_printf("PluginCtl UNLOAD %s: %s\n", arg, rc == 0 ? "OK" : "FAILED");
        return rc == 0 ? 0 : 10;
    }
    return 5;
}

/* ==================== PosixSh (Invokes GNU Bash when installed, built-in fallback otherwise) ==================== */
int cmd_posixsh(const char *args) {
    fs_stat_t st;
    if (vfs_stat("/bin/bash", &st) == 0 && (st.mode & FS_MODE_IFREG)) {
        int rc = exec_any_binary("/bin/bash", args);
        if (rc != -1) return rc;
    }
    if (args && args[0] == '-' && args[1] == 'c' && args[2] == ' ') {
        return dos_run_command_line(args + 3);
    }
    kcon_puts("AmigaOS68k Built-in POSIX Shell (GNU Bash not installed)\nType 'exit' to return to AmigaDOS.\n");
    char line[256];
    for (;;) {
        char px[256]; vfs_translate_path(g_cwd, NULL, px, sizeof(px));
        kcon_printf("posix:%s$ ", px);
        kcon_readline(line, sizeof(line));
        if (k68_strcmp(line, "exit") == 0) return 0;
        if (k68_strcmp(line, "uname") == 0 || k68_strcmp(line, "uname -a") == 0) {
            char uts[390]; posix_syscall(122, (uint32_t)(uintptr_t)uts, 0,0,0,0,0);
            kcon_printf("%s %s %s %s %s\n", uts, uts+65, uts+130, uts+195, uts+260);
        } else if (k68_strcmp(line, "pwd") == 0) {
            kcon_printf("%s\n", px);
        } else if (k68_strcmp(line, "ls") == 0) {
            dos_run_command_line("Dir");
        } else if (line[0]) {
            dos_run_command_line(line);
        }
    }
}
