#include "k68_kernel.h"
#include "disk_install.h"
#include "workbench_apps.h"

/* Early Stage-1 Storage, Hardware Module, Plugin & POSIX Shell Tools:
 *   HDPart    - GPT / MBR / Amiga RDB Partition Manager (TUI + CLI)
 *   Format    - Universal Format Utility across ALL filesystems
 *   HDInstall - Interactive / AUTO Whole-Drive, Partition & In-Place Upgrade Installer
 *   HDToolBox - Launches GUI Disk Partition, Format, Install & Upgrade tool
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

static void cli_progress(int pct, const char *msg, void *user) {
    (void)user;
    static int last_step = -1;
    int step = pct / 20;
    if (step != last_step || pct == 100) {
        last_step = step;
        kcon_printf("[%3d%%] %s\n", pct, msg ? msg : "");
    }
}

static int parse_scheme_arg(const char *s) {
    if (k68_stricmp(s, "MBR") == 0) return PART_SCHEME_MBR;
    if (k68_stricmp(s, "RDB") == 0) return PART_SCHEME_RDB;
    return PART_SCHEME_GPT;
}

static int find_src_boot_bdevs(fs_bdev_t *out_esp, bool *has_esp, fs_bdev_t *out_sys, k68_disk_t **out_src) {
    if (has_esp) *has_esp = false;
    if (out_src) *out_src = NULL;
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (!mt || !mt->is_sys) continue;
        k68_disk_t *src = k68_blk_find(mt->disk_name);
        if (!src) continue;
        if (out_src) *out_src = src;
        if (out_sys) {
            *out_sys = src->bdev;
            out_sys->part_lba = mt->part_lba;
            out_sys->total_sectors = mt->part_secs;
        }
        part_table_t spt;
        if (part_read(&src->bdev, &spt) == 0) {
            int ei = disk_find_esp_partition(&spt, -1);
            if (ei >= 0 && out_esp) {
                *out_esp = src->bdev;
                out_esp->part_lba = spt.entries[ei].start_lba;
                out_esp->total_sectors = spt.entries[ei].num_sectors;
                if (has_esp) *has_esp = true;
            }
        }
        return 0;
    }
    return -1;
}

/* ==================== HDToolBox GUI Launcher CLI ==================== */
int cmd_hdtoolbox(const char *args) {
    const char *p = args ? args : "";
    char sub[24]; tok_next(&p, sub, sizeof(sub));
    if (k68_stricmp(sub, "INSTALL") == 0) wb_app_hdtoolbox_tab(HDTB_TAB_INSTALL);
    else if (k68_stricmp(sub, "UPGRADE") == 0) wb_app_hdtoolbox_tab(HDTB_TAB_UPGRADE);
    else wb_app_hdtoolbox_tab(HDTB_TAB_PARTITION);
    return 0;
}

/* ==================== HDPart (GPT / MBR / RDB) ==================== */
int cmd_hdpart(const char *args) {
    const char *p = args ? args : "";
    char sub[32]; tok_next(&p, sub, sizeof(sub));
    if (!sub[0] || k68_stricmp(sub, "LIST") == 0) {
        kcon_puts("=== HDPart Partition Manager (GPT / MBR / Amiga RDB) ===\n");
        for (int i = 0; i < k68_blk_count(); i++) {
            k68_disk_t *dk = k68_blk_get(i);
            uint32_t mb = (uint32_t)((dk->total_sectors * dk->sector_size) / (1024ULL * 1024ULL));
            part_table_t pt;
            disk_part_info_t infos[16];
            int cnt = disk_inspect(&dk->bdev, &pt, infos, 16);
            kcon_printf("Disk %-8s  %-22s  %u MiB  Scheme=%s (%d parts)\n",
                        dk->name, dk->model, mb, disk_scheme_name(pt.scheme), pt.count);
            for (int k = 0; k < pt.count; k++) {
                uint32_t pmb = (uint32_t)((pt.entries[k].num_sectors * 512ULL) / (1024ULL * 1024ULL));
                const char *fn = (k < cnt && infos[k].detected_fs != FS_TYPE_UNKNOWN)
                                 ? fs_name_from_type(infos[k].detected_fs) : "RAW";
                kcon_printf("  #%d  %-12s  LBA %u..%u (%u MiB)  FS=%-7s  Boot=%s\n",
                            k + 1, pt.entries[k].name,
                            (uint32_t)pt.entries[k].start_lba,
                            (uint32_t)(pt.entries[k].start_lba + pt.entries[k].num_sectors - 1),
                            pmb, fn, pt.entries[k].bootable ? "YES" : "NO");
            }
        }
        if (!sub[0]) {
            kcon_puts("Usage: HDPart LIST\n"
                      "       HDPart INIT <disk> <GPT|MBR|RDB> [esp_mb]\n"
                      "       HDPart ADD <disk> <name> <size_mb|0> <fs> [BOOT]\n"
                      "       HDPart DEL <disk> <part_idx>\n"
                      "       HDPart BOOT <disk> <part_idx>\n"
                      "       HDPart CHECK <disk> <part_idx>\n"
                      "       HDPart PREPINSTALL <disk> [GPT|MBR|RDB] [label]\n");
        }
        return 0;
    }
    if (k68_stricmp(sub, "INIT") == 0) {
        char dname[32], scheme_s[16], esp_s[16];
        tok_next(&p, dname, sizeof(dname));
        tok_next(&p, scheme_s, sizeof(scheme_s));
        tok_next(&p, esp_s, sizeof(esp_s));
        k68_disk_t *dk = k68_blk_find(dname);
        if (!dk) { kcon_printf("HDPart: disk '%s' not found\n", dname); return 10; }
        int scheme = parse_scheme_arg(scheme_s);
        part_table_t pt;
        disk_table_init(&pt, dk->total_sectors, dk->sector_size, scheme);
        if (scheme == PART_SCHEME_RDB) {
            disk_table_add_partition(&pt, "DH0", 0, FS_TYPE_PFS3, PART_ROLE_SYS, 1);
        } else {
            uint64_t esp_mb = esp_s[0] ? (uint64_t)k68_atoi(esp_s) : 64ULL;
            uint64_t esp_secs = esp_mb * 2048ULL;
            if (dk->total_sectors < esp_secs + 4096ULL) esp_secs = dk->total_sectors / 3ULL;
            disk_table_add_partition(&pt, "ESP", esp_secs, FS_TYPE_FAT32, PART_ROLE_ESP, 0);
            disk_table_add_partition(&pt, "AmigaSys", 0, FS_TYPE_PFS3, PART_ROLE_SYS, 1);
        }
        if (part_write(&dk->bdev, &pt) != 0) { kcon_puts("HDPart: write failed!\n"); return 20; }
        vfs_rescan_and_mount();
        kcon_printf("HDPart: Wrote %s partition table to %s (%d partition(s)).\n",
                    disk_scheme_name(scheme), dk->name, pt.count);
        return 0;
    }
    if (k68_stricmp(sub, "ADD") == 0) {
        char dname[32], pname[36], sz_s[16], fs_s[24], opt[16];
        tok_next(&p, dname, sizeof(dname));
        tok_next(&p, pname, sizeof(pname));
        tok_next(&p, sz_s, sizeof(sz_s));
        tok_next(&p, fs_s, sizeof(fs_s));
        tok_next(&p, opt, sizeof(opt));
        k68_disk_t *dk = k68_blk_find(dname);
        if (!dk) { kcon_printf("HDPart: disk '%s' not found\n", dname); return 10; }
        part_table_t pt;
        if (part_read(&dk->bdev, &pt) != 0 || pt.scheme == PART_SCHEME_NONE) {
            disk_table_init(&pt, dk->total_sectors, dk->sector_size, PART_SCHEME_GPT);
        }
        int fst = fs_type_from_name(fs_s[0] ? fs_s : "PFS3");
        if (fst == FS_TYPE_UNKNOWN) fst = FS_TYPE_PFS3;
        int boot = (k68_stricmp(opt, "BOOT") == 0) ? 1 : 0;
        int role = (fst == FS_TYPE_FAT32 && k68_stricmp(pname, "ESP") == 0) ? PART_ROLE_ESP : -1;
        uint64_t sz_secs = (uint64_t)k68_atoi(sz_s) * 2048ULL;
        int idx = disk_table_add_partition(&pt, pname[0] ? pname : "Part", sz_secs, fst, role, boot);
        if (idx < 0 || part_write(&dk->bdev, &pt) != 0) { kcon_puts("HDPart ADD: failed\n"); return 20; }
        vfs_rescan_and_mount();
        kcon_printf("HDPart ADD: created #%d '%s' (%s) on %s\n", idx + 1, pt.entries[idx].name, fs_name_from_type(fst), dk->name);
        return 0;
    }
    if (k68_stricmp(sub, "DEL") == 0) {
        char dname[32], idx_s[16];
        tok_next(&p, dname, sizeof(dname));
        tok_next(&p, idx_s, sizeof(idx_s));
        k68_disk_t *dk = k68_blk_find(dname);
        int idx = k68_atoi(idx_s) - 1;
        part_table_t pt;
        if (!dk || part_read(&dk->bdev, &pt) != 0 || disk_table_delete_partition(&pt, idx) != 0 || part_write(&dk->bdev, &pt) != 0) {
            kcon_puts("HDPart DEL: failed\n"); return 10;
        }
        vfs_rescan_and_mount();
        kcon_printf("HDPart DEL: deleted partition #%d on %s\n", idx + 1, dk->name);
        return 0;
    }
    if (k68_stricmp(sub, "BOOT") == 0) {
        char dname[32], idx_s[16];
        tok_next(&p, dname, sizeof(dname));
        tok_next(&p, idx_s, sizeof(idx_s));
        k68_disk_t *dk = k68_blk_find(dname);
        int idx = k68_atoi(idx_s) - 1;
        part_table_t pt;
        if (!dk || part_read(&dk->bdev, &pt) != 0 || idx < 0 || idx >= pt.count) {
            kcon_puts("HDPart BOOT: invalid disk/partition\n"); return 10;
        }
        int b = disk_table_toggle_bootable(&pt, idx);
        if (part_write(&dk->bdev, &pt) != 0) { kcon_puts("HDPart BOOT: write failed\n"); return 20; }
        kcon_printf("HDPart BOOT: %s #%d bootable=%s\n", dk->name, idx + 1, b ? "YES" : "NO");
        return 0;
    }
    if (k68_stricmp(sub, "CHECK") == 0) {
        char dname[32], idx_s[16];
        tok_next(&p, dname, sizeof(dname));
        tok_next(&p, idx_s, sizeof(idx_s));
        k68_disk_t *dk = k68_blk_find(dname);
        int idx = k68_atoi(idx_s) - 1;
        part_table_t pt;
        if (!dk || part_read(&dk->bdev, &pt) != 0 || idx < 0 || idx >= pt.count) {
            kcon_puts("HDPart CHECK: invalid disk/partition\n"); return 10;
        }
        int fst = FS_TYPE_UNKNOWN;
        int rc = disk_check_partition(&dk->bdev, &pt.entries[idx], &fst);
        kcon_printf("HDPart CHECK: %s #%d [%s] -> %s\n", dk->name, idx + 1, fs_name_from_type(fst), rc == 0 ? "OK" : "ERROR");
        return rc == 0 ? 0 : 10;
    }
    if (k68_stricmp(sub, "PREPINSTALL") == 0) {
        char dname[32], scheme_s[16], lbl[36];
        tok_next(&p, dname, sizeof(dname));
        tok_next(&p, scheme_s, sizeof(scheme_s));
        tok_next(&p, lbl, sizeof(lbl));
        k68_disk_t *dk = k68_blk_find(dname);
        if (!dk) { kcon_printf("HDPart PREPINSTALL: disk '%s' not found\n", dname); return 10; }
        k68_disk_t *src = NULL;
        (void)find_src_boot_bdevs(NULL, NULL, NULL, &src);
        if (src && src == dk) { kcon_puts("HDPart PREPINSTALL: refusing active boot disk!\n"); return 20; }
        int scheme = parse_scheme_arg(scheme_s);
        part_table_t pt;
        if (disk_prep_for_install(&dk->bdev, scheme, 64, lbl[0] ? lbl : "AmigaSys", &pt, cli_progress, NULL) != 0) {
            kcon_puts("HDPart PREPINSTALL: FAILED\n"); return 20;
        }
        vfs_rescan_and_mount();
        kcon_printf("HDPart PREPINSTALL OK: %s (%s, bootable PFS3 '%s')\n",
                    dk->name, disk_scheme_name(scheme), lbl[0] ? lbl : "AmigaSys");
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
        kcon_printf("Formatting %s partition %d (%s) as %s label '%s'...\n",
                    disk, part_num, pt.entries[part_num - 1].name, fs_name_from_type(fstype), label);
        if (disk_format_partition(&dk->bdev, &pt.entries[part_num - 1], fstype, label) != 0) {
            kcon_puts("Format: FAILED!\n"); return 20;
        }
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
    kcon_puts("Usage: Format DRIVE DHx: NAME Label [PFS3|OFS|FFS|FAT12|FAT16|FAT32|EXFAT|EXT2|EXT3|EXT4|NTFS|HFS|HFSPLUS|APFS] QUICK\n");
    kcon_puts("   or: Format DISK nvme0n1 PART 2 NAME AmigaSys FS PFS3\n");
    return 5;
}

/* ==================== HDInstall (Whole Drive / Partition / In-Place Upgrade) ==================== */
int cmd_hdinstall(const char *args) {
    const char *p = args ? args : "";
    char tok[36], mode[24] = "WHOLE", target_disk[32] = "", label[36] = "AmigaSys";
    char scheme_s[16] = "GPT";
    int part_num = 2;
    int auto_mode = 0, do_format = 1, clean_cfg = 1, update_esp = 1;

    while (tok_next(&p, tok, sizeof(tok)), tok[0]) {
        if (k68_stricmp(tok, "TARGET") == 0) { tok_next(&p, target_disk, sizeof(target_disk)); k68_strcpy(mode, "WHOLE"); }
        else if (k68_stricmp(tok, "WHOLE") == 0) { k68_strcpy(mode, "WHOLE"); tok_next(&p, target_disk, sizeof(target_disk)); }
        else if (k68_stricmp(tok, "PART") == 0) {
            k68_strcpy(mode, "PART");
            tok_next(&p, target_disk, sizeof(target_disk));
            char ps[16]; tok_next(&p, ps, sizeof(ps));
            if (ps[0]) part_num = k68_atoi(ps);
        } else if (k68_stricmp(tok, "UPGRADE") == 0) {
            k68_strcpy(mode, "UPGRADE");
            tok_next(&p, target_disk, sizeof(target_disk));
            char ps[16]; tok_next(&p, ps, sizeof(ps));
            if (ps[0] >= '0' && ps[0] <= '9') part_num = k68_atoi(ps);
            else if (k68_stricmp(ps, "AUTO") == 0) auto_mode = 1;
        } else if (k68_stricmp(tok, "LABEL") == 0) tok_next(&p, label, sizeof(label));
        else if (k68_stricmp(tok, "GPT") == 0 || k68_stricmp(tok, "MBR") == 0 || k68_stricmp(tok, "RDB") == 0) {
            k68_strncpy(scheme_s, tok, 15);
        } else if (k68_stricmp(tok, "NOFORMAT") == 0) do_format = 0;
        else if (k68_stricmp(tok, "NOCLEAN") == 0) clean_cfg = 0;
        else if (k68_stricmp(tok, "NOESP") == 0) update_esp = 0;
        else if (k68_stricmp(tok, "AUTO") == 0) auto_mode = 1;
    }

    if (!target_disk[0]) {
        kcon_puts("=== AmI x64 Hard Disk Installer & Upgrader ===\n");
        cmd_hdpart("LIST");
        kcon_puts("Usage:\n"
                  "  HDInstall WHOLE <disk> [GPT|MBR|RDB] [LABEL <lbl>] AUTO\n"
                  "  HDInstall PART <disk> <part_idx> [NOFORMAT] [LABEL <lbl>] AUTO\n"
                  "  HDInstall UPGRADE <disk> [part_idx] [NOCLEAN] [NOESP] AUTO\n");
        return 0;
    }

    k68_disk_t *dst = k68_blk_find(target_disk);
    if (!dst) { kcon_printf("HDInstall: target disk '%s' not found!\n", target_disk); return 20; }
    if (!auto_mode) { kcon_printf("Confirm %s on %s? (re-run with AUTO)\n", mode, dst->name); return 5; }

    fs_bdev_t src_esp, src_sys; bool has_esp = false; k68_disk_t *src = NULL;
    if (find_src_boot_bdevs(&src_esp, &has_esp, &src_sys, &src) != 0 || !src) {
        kcon_puts("HDInstall: cannot locate active boot source disk!\n");
        return 20;
    }
    if (src == dst) {
        kcon_puts("HDInstall: target cannot be the active boot disk!\n");
        return 20;
    }

    disk_op_result_t res; k68_memset(&res, 0, sizeof(res));
    int rc;
    if (k68_stricmp(mode, "UPGRADE") == 0) {
        kcon_printf("[HDInstall] Upgrading %s partition #%d in place...\n", dst->name, part_num);
        rc = disk_upgrade_inplace(has_esp ? &src_esp : NULL, &src_sys, &dst->bdev,
                                  part_num - 1, clean_cfg, update_esp, &res, cli_progress, NULL);
        kcon_printf("[HDInstall] %s\n", res.summary);
        if (res.settings_removed > 0) {
            kcon_printf("[HDInstall] Removed legacy settings: %s\n", res.removed_list);
        }
    } else if (k68_stricmp(mode, "PART") == 0) {
        kcon_printf("[HDInstall] Installing AmI x64 to %s partition #%d...\n", dst->name, part_num);
        rc = disk_install_to_partition(has_esp ? &src_esp : NULL, &src_sys, &dst->bdev,
                                       part_num - 1, do_format, update_esp, label, &res, cli_progress, NULL);
        kcon_printf("[HDInstall] %s\n", res.summary);
    } else {
        kcon_printf("[HDInstall] Whole-drive install %s -> %s (%s, PFS3 '%s')...\n",
                    src->name, dst->name, scheme_s, label);
        rc = disk_install_whole_drive(has_esp ? &src_esp : NULL, &src_sys, &dst->bdev,
                                      parse_scheme_arg(scheme_s), label, &res, cli_progress, NULL);
        kcon_printf("[HDInstall] %s\n", res.summary);
    }

    if (rc == 0) {
        vfs_rescan_and_mount();
        kcon_printf("[HDInstall] SUCCESS! (%s)\n", AMIX64_SYS_VERSION);
        return 0;
    }
    return 20;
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
