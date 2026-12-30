/* Clean-room GUI Disk Partition, Format, Bootable System Installer
 * & In-Place Upgrade Tool (HDToolBox) for AmI x64.
 * Supports:
 *   - Partition schemes: GPT (UEFI), MBR (DOS), Amiga RDB (RDSK/PART)
 *   - All 14 writable filesystems: PFS3, OFS, FFS, FAT12, FAT16, FAT32,
 *     exFAT, ext2, ext3, ext4, NTFS, HFS, HFS+, APFS (+ ISO9660 read-only)
 *   - Visual proportional partition bar graph color-coded by filesystem
 *   - Partition & Format for Install (ESP FAT32 + bootable PFS3)
 *   - Install AmI x64 (Whole Drive OR Selected Partition, bootable PFS3)
 *   - Upgrade System In-Place (copy newer files, remove incompatible legacy
 *     settings, preserve user data, update UEFI ESP bootloader & ROMs)
 *   - toolbar.library top dock w/ hover tooltips + window-attached menus
 */
#include "wb_port.h"
#include "workbench/workbench.h"
#include "workbench_apps.h"
#include "intuition/intuition.h"
#include "graphics/rastport.h"
#include "libraries/toolbar.h"
#include "k68_kernel.h"
#include "disk_install.h"

#define HDTB_MAX_DISKS   16
#define HDTB_MAX_PARTS   16

#define HDTB_WIN_W       816
#define HDTB_WIN_H       566

/* Active inline text field IDs */
#define HDTB_EDIT_NONE   0
#define HDTB_EDIT_LABEL  1
#define HDTB_EDIT_SIZE   2
#define HDTB_EDIT_ILBL   3

static const int g_hdtb_schemes[3] = { PART_SCHEME_GPT, PART_SCHEME_MBR, PART_SCHEME_RDB };
static const char *const g_hdtb_scheme_lbl[3] = { "GPT (UEFI)", "MBR (DOS)", "Amiga RDB" };

typedef struct hdtb_state {
    struct Window   *win;
    APTR             tb_top;
    struct Menu     *menu;

    int              disk_count;
    int              sel_disk;
    int              boot_disk_idx;
    char             disk_names[HDTB_MAX_DISKS][24];
    char             disk_models[HDTB_MAX_DISKS][40];
    uint64_t         disk_secs[HDTB_MAX_DISKS];
    uint32_t         disk_sec_sz[HDTB_MAX_DISKS];
    int              disk_scheme[HDTB_MAX_DISKS];

    part_table_t     pt;
    disk_part_info_t pinfo[HDTB_MAX_PARTS];
    int              pinfo_count;
    int              sel_part;
    BOOL             dirty;

    int              active_tab;     /* HDTB_TAB_PARTITION / INSTALL / UPGRADE */
    int              scheme_idx;     /* 0=GPT, 1=MBR, 2=RDB */
    int              fs_idx;         /* 0..DISK_FS_WRITABLE_COUNT-1 */
    BOOL             new_bootable;
    char             part_label[32];
    char             part_size_mb[16];

    /* Install tab state */
    int              install_mode;   /* 0=Whole Drive, 1=Selected Partition */
    BOOL             inst_format_pfs;
    BOOL             inst_sync_esp;
    char             inst_label[32];

    /* Upgrade tab state */
    BOOL             upg_copy_newer;
    BOOL             upg_clean_cfg;
    BOOL             upg_update_esp;
    char             detected_ver[48];
    char             upg_report[160];
    char             upg_removed[160];

    /* Progress & status */
    int              edit_field;
    int              progress_pct;
    char             status[120];
} hdtb_state_t;

static struct Window *g_hdtb_win = NULL;

static ULONG hdtb_fs_color(int fstype, int role) {
    if (role == PART_ROLE_ESP) return 0xFFD69E2EU;
    switch (fstype) {
        case FS_TYPE_PFS3:    return 0xFF2B6CB0U;
        case FS_TYPE_OFS:
        case FS_TYPE_FFS:     return 0xFF4A5568U;
        case FS_TYPE_FAT12:
        case FS_TYPE_FAT16:
        case FS_TYPE_FAT32:   return 0xFFD69E2EU;
        case FS_TYPE_EXFAT:   return 0xFFDD6B20U;
        case FS_TYPE_EXT2:
        case FS_TYPE_EXT3:
        case FS_TYPE_EXT4:    return 0xFF2F855AU;
        case FS_TYPE_NTFS:    return 0xFF0B7285U;
        case FS_TYPE_HFS:
        case FS_TYPE_HFSPLUS:
        case FS_TYPE_APFS:    return 0xFF6B46C1U;
        case FS_TYPE_ISO9660: return 0xFF718096U;
        default:              return 0xFF6B7C8CU;
    }
}

static void hdtb_btn(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h,
                     const char *lbl, BOOL active, ULONG fill_opt) {
    ULONG bg = fill_opt ? fill_opt : (active ? 0xFF3B6EA5U : 0xFFD0D6DCU);
    ULONG fg = (fill_opt || active) ? 0xFFFFFFFFU : 0xFF000000U;
    gfx_fill_rect_argb(rp, x, y, w, h, bg);
    gfx_draw_bevel(rp, x, y, w, h, active, 0xFFFFFFFFU, 0xFF000000U);
    LONG tw = (LONG)wb_strlen(lbl) * 8;
    LONG tx = x + (w - tw) / 2;
    if (tx < x + 3) tx = x + 3;
    gfx_draw_text_argb(rp, tx, y + (h + 8) / 2, lbl, -1, fg, 0, FALSE);
}

static void hdtb_textbox(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h,
                         const char *val, BOOL focused) {
    gfx_fill_rect_argb(rp, x, y, w, h, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, x, y, w, h, TRUE, focused ? 0xFF2B6CB0U : 0xFFFFFFFFU,
                   focused ? 0xFF2B6CB0U : 0xFF000000U);
    gfx_draw_text_argb(rp, x + 5, y + (h + 8) / 2, val, -1, 0xFF000000U, 0, FALSE);
    if (focused) {
        LONG cx = x + 5 + (LONG)wb_strlen(val) * 8;
        if (cx < x + w - 4) gfx_fill_rect_argb(rp, cx, y + 4, 2, h - 8, 0xFF2B6CB0U);
    }
}

static void hdtb_checkbox(struct RastPort *rp, LONG x, LONG y, const char *lbl, BOOL checked) {
    gfx_fill_rect_argb(rp, x, y, 16, 16, checked ? 0xFF2B6CB0U : 0xFFFFFFFFU);
    gfx_draw_bevel(rp, x, y, 16, 16, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    if (checked) gfx_draw_text_argb(rp, x + 4, y + 12, "X", -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, x + 22, y + 12, lbl, -1, 0xFF000000U, 0, FALSE);
}

static BOOL hdtb_hit(LONG ix, LONG iy, LONG x, LONG y, LONG w, LONG h) {
    return (ix >= x && iy >= y && ix < x + w && iy < y + h);
}

static int hdtb_find_boot_disk(void) {
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (mt && mt->is_sys && mt->disk_name[0]) {
            for (int d = 0; d < k68_blk_count(); d++) {
                k68_disk_t *dk = k68_blk_get(d);
                if (dk && wb_stricmp(dk->name, mt->disk_name) == 0) return d;
            }
        }
    }
    return -1;
}

static BOOL hdtb_get_src_bdevs(fs_bdev_t *out_esp, BOOL *has_esp, fs_bdev_t *out_sys, k68_disk_t **out_src_dk) {
    if (has_esp) *has_esp = FALSE;
    if (out_src_dk) *out_src_dk = NULL;
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (!mt || !mt->is_sys) continue;
        k68_disk_t *src = k68_blk_find(mt->disk_name);
        if (!src) continue;
        if (out_src_dk) *out_src_dk = src;
        if (out_sys) {
            *out_sys = src->bdev;
            out_sys->part_lba = mt->part_lba;
            out_sys->total_sectors = mt->part_secs;
        }
        part_table_t spt;
        if (part_read(&src->bdev, &spt) == 0) {
            int eidx = disk_find_esp_partition(&spt, -1);
            if (eidx >= 0 && out_esp) {
                *out_esp = src->bdev;
                out_esp->part_lba = spt.entries[eidx].start_lba;
                out_esp->total_sectors = spt.entries[eidx].num_sectors;
                if (has_esp) *has_esp = TRUE;
            }
        }
        return TRUE;
    }
    return FALSE;
}

static const char *hdtb_find_mount_dev(const char *dname, uint64_t start_lba) {
    for (int i = 0; i < vfs_mount_count(); i++) {
        k68_mount_t *mt = vfs_get_mount(i);
        if (mt && wb_stricmp(mt->disk_name, dname) == 0 && mt->part_lba == start_lba) {
            return mt->dev_name;
        }
    }
    return NULL;
}

static void hdtb_load_disk(hdtb_state_t *st, int idx) {
    if (idx < 0 || idx >= st->disk_count) return;
    st->sel_disk = idx;
    st->dirty = FALSE;
    k68_disk_t *dk = k68_blk_get(idx);
    if (!dk) return;
    wb_memset(&st->pt, 0, sizeof(st->pt));
    wb_memset(st->pinfo, 0, sizeof(st->pinfo));
    st->pinfo_count = 0;
    int n = disk_inspect(&dk->bdev, &st->pt, st->pinfo, HDTB_MAX_PARTS);
    if (n > 0) st->pinfo_count = n;
    st->disk_scheme[idx] = st->pt.scheme;
    if (st->pt.scheme == PART_SCHEME_MBR) st->scheme_idx = 1;
    else if (st->pt.scheme == PART_SCHEME_RDB) st->scheme_idx = 2;
    else st->scheme_idx = 0;

    if (st->sel_part >= st->pt.count) st->sel_part = (st->pt.count > 0) ? (st->pt.count - 1) : 0;
    if (st->pt.count > 0 && st->sel_part >= 0) {
        (void)disk_read_installed_version(&dk->bdev, &st->pt.entries[st->sel_part],
                                          st->detected_ver, sizeof(st->detected_ver));
    } else {
        wb_strcpy(st->detected_ver, "None");
    }
}

static void hdtb_rescan(hdtb_state_t *st, BOOL remount_vfs) {
    if (remount_vfs) vfs_rescan_and_mount();
    st->boot_disk_idx = hdtb_find_boot_disk();
    int cnt = k68_blk_count();
    if (cnt > HDTB_MAX_DISKS) cnt = HDTB_MAX_DISKS;
    st->disk_count = cnt;
    for (int i = 0; i < cnt; i++) {
        k68_disk_t *dk = k68_blk_get(i);
        wb_strncpy(st->disk_names[i], dk->name, 23);
        wb_strncpy(st->disk_models[i], dk->model, 39);
        st->disk_secs[i] = dk->total_sectors;
        st->disk_sec_sz[i] = dk->sector_size ? dk->sector_size : 512U;
        part_table_t tmp;
        if (part_read(&dk->bdev, &tmp) == 0) st->disk_scheme[i] = tmp.scheme;
        else st->disk_scheme[i] = PART_SCHEME_NONE;
    }
    if (cnt == 0) {
        st->sel_disk = -1;
        wb_strcpy(st->status, "No block devices detected.");
        return;
    }
    /* Default to a non-boot target disk if available so safety is obvious */
    if (st->sel_disk < 0 || st->sel_disk >= cnt) {
        st->sel_disk = 0;
        for (int i = 0; i < cnt; i++) {
            if (i != st->boot_disk_idx) { st->sel_disk = i; break; }
        }
    }
    hdtb_load_disk(st, st->sel_disk);
    wb_snprintf(st->status, sizeof(st->status), "Found %d drive(s). Selected: %s (%s)",
                cnt, st->disk_names[st->sel_disk], disk_scheme_name(st->pt.scheme));
}

static void hdtb_progress_cb(int pct, const char *msg, void *user) {
    hdtb_state_t *st = (hdtb_state_t *)user;
    if (!st) return;
    st->progress_pct = pct;
    if (msg && msg[0]) wb_strncpy(st->status, msg, sizeof(st->status) - 1);
    if (st->win) {
        intuition_redraw_window(st->win);
        gfx_present();
    }
}

static BOOL hdtb_confirm(const char *title, const char *body, const char *gadgets) {
    struct EasyStruct es = { sizeof(es), 0, (STRPTR)title, (STRPTR)body, (STRPTR)gadgets };
    return (EasyRequestArgs(NULL, &es, NULL, NULL) == 1);
}

static BOOL hdtb_refuse_boot_disk(hdtb_state_t *st, const char *action) {
    if (st->sel_disk == st->boot_disk_idx && st->boot_disk_idx >= 0) {
        wb_snprintf(st->status, sizeof(st->status),
                    "BLOCKED: %s is the active boot disk (DH0:/SYS:)!", st->disk_names[st->sel_disk]);
        if (st->win) intuition_redraw_window(st->win);
        struct EasyStruct es = {
            sizeof(es), 0, (STRPTR)"Boot Disk Protected",
            (STRPTR)"Cannot perform destructive action on the active running boot disk (DH0:/SYS:).\nSelect a different target disk.",
            (STRPTR)"OK"
        };
        (void)action;
        EasyRequestArgs(NULL, &es, NULL, NULL);
        return TRUE;
    }
    return FALSE;
}

static void hdtb_do_new_table(hdtb_state_t *st, int scheme) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "New Table")) return;
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    char msg[160];
    wb_snprintf(msg, sizeof(msg),
                "Create new %s partition table on %s?\nAll existing partitions will be cleared when written.",
                disk_scheme_name(scheme), dk->name);
    if (!hdtb_confirm("New Partition Table", msg, "Create|Cancel")) return;
    if (disk_table_init(&st->pt, dk->total_sectors, dk->sector_size, scheme) == 0) {
        wb_memset(st->pinfo, 0, sizeof(st->pinfo));
        st->pinfo_count = 0;
        st->sel_part = 0;
        st->dirty = TRUE;
        if (scheme == PART_SCHEME_MBR) st->scheme_idx = 1;
        else if (scheme == PART_SCHEME_RDB) st->scheme_idx = 2;
        else st->scheme_idx = 0;
        wb_snprintf(st->status, sizeof(st->status), "Initialized %s table (click Write & Rescan to save).",
                    disk_scheme_name(scheme));
    }
}

static void hdtb_do_add_part(hdtb_state_t *st) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Add Partition")) return;
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    if (st->pt.scheme == PART_SCHEME_NONE) {
        (void)disk_table_init(&st->pt, dk->total_sectors, dk->sector_size, g_hdtb_schemes[st->scheme_idx]);
    }
    uint64_t sz_mb = (uint64_t)wb_atoi(st->part_size_mb);
    uint64_t sz_secs = sz_mb * 2048ULL;
    int fst = g_disk_writable_fs_types[st->fs_idx];
    int role = -1;
    if (fst == FS_TYPE_FAT32 && wb_stricmp(st->part_label, "ESP") == 0) role = PART_ROLE_ESP;
    int idx = disk_table_add_partition(&st->pt, st->part_label[0] ? st->part_label : "Part",
                                       sz_secs, fst, role, st->new_bootable ? 1 : 0);
    if (idx < 0) {
        wb_strcpy(st->status, "Cannot add partition (no free space or table full).");
        return;
    }
    if (idx < HDTB_MAX_PARTS) {
        wb_memset(&st->pinfo[idx], 0, sizeof(disk_part_info_t));
        st->pinfo[idx].entry = st->pt.entries[idx];
        st->pinfo[idx].detected_fs = FS_TYPE_UNKNOWN;
        wb_strncpy(st->pinfo[idx].vol_label, st->pt.entries[idx].name, 35);
        if (idx >= st->pinfo_count) st->pinfo_count = idx + 1;
    }
    st->sel_part = idx;
    st->dirty = TRUE;
    wb_snprintf(st->status, sizeof(st->status), "Added #%d '%s' (%s). Click Write & Rescan to apply.",
                idx + 1, st->pt.entries[idx].name, fs_name_from_type(fst));
}

static void hdtb_do_del_part(hdtb_state_t *st) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Delete Partition")) return;
    if (st->sel_part < 0 || st->sel_part >= st->pt.count) return;
    if (disk_table_delete_partition(&st->pt, st->sel_part) == 0) {
        for (int i = st->sel_part; i < st->pinfo_count - 1; i++) st->pinfo[i] = st->pinfo[i + 1];
        if (st->pinfo_count > 0) st->pinfo_count--;
        if (st->sel_part >= st->pt.count && st->pt.count > 0) st->sel_part = st->pt.count - 1;
        st->dirty = TRUE;
        wb_strcpy(st->status, "Partition deleted (click Write & Rescan to save).");
    }
}

static void hdtb_do_toggle_boot(hdtb_state_t *st) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Toggle Bootable")) return;
    if (st->sel_part < 0 || st->sel_part >= st->pt.count) return;
    int b = disk_table_toggle_bootable(&st->pt, st->sel_part);
    if (st->sel_part < st->pinfo_count) st->pinfo[st->sel_part].entry.bootable = (uint8_t)b;
    st->dirty = TRUE;
    wb_snprintf(st->status, sizeof(st->status), "Partition #%d bootable = %s (Write & Rescan to save).",
                st->sel_part + 1, b ? "YES" : "NO");
}

static void hdtb_do_write_table(hdtb_state_t *st) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Write Table")) return;
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    if (part_write(&dk->bdev, &st->pt) != 0) {
        wb_strcpy(st->status, "ERROR: Failed to write partition table!");
        return;
    }
    st->dirty = FALSE;
    hdtb_rescan(st, TRUE);
    wb_snprintf(st->status, sizeof(st->status), "Saved %s table (%d parts) to %s & remounted.",
                disk_scheme_name(st->pt.scheme), st->pt.count, dk->name);
}

static void hdtb_do_format_part(hdtb_state_t *st) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Format Partition")) return;
    if (st->sel_part < 0 || st->sel_part >= st->pt.count) {
        wb_strcpy(st->status, "Select a partition first.");
        return;
    }
    if (st->dirty) {
        wb_strcpy(st->status, "Write partition table first before formatting!");
        return;
    }
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    int fst = g_disk_writable_fs_types[st->fs_idx];
    const char *fsname = fs_name_from_type(fst);
    const char *lbl = st->part_label[0] ? st->part_label : st->pt.entries[st->sel_part].name;
    char msg[160];
    wb_snprintf(msg, sizeof(msg), "Format %s partition #%d (%s)\nas %s with label '%s'?\nData will be erased.",
                dk->name, st->sel_part + 1, st->pt.entries[st->sel_part].name, fsname, lbl);
    if (!hdtb_confirm("Confirm Format", msg, "Format|Cancel")) return;

    st->progress_pct = 25;
    wb_snprintf(st->status, sizeof(st->status), "Formatting #%d as %s...", st->sel_part + 1, fsname);
    if (st->win) { intuition_redraw_window(st->win); gfx_present(); }

    int rc = disk_format_partition(&dk->bdev, &st->pt.entries[st->sel_part], fst, lbl);
    st->progress_pct = (rc == 0) ? 100 : 0;
    if (rc == 0) {
        hdtb_rescan(st, TRUE);
        wb_snprintf(st->status, sizeof(st->status), "Formatted %s #%d as %s ('%s').",
                    dk->name, st->sel_part + 1, fsname, lbl);
    } else {
        wb_snprintf(st->status, sizeof(st->status), "ERROR: Format %s failed!", fsname);
    }
}

static void hdtb_do_check_part(hdtb_state_t *st) {
    if (st->sel_disk < 0 || st->sel_part < 0 || st->sel_part >= st->pt.count) return;
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    int fst = FS_TYPE_UNKNOWN;
    int rc = disk_check_partition(&dk->bdev, &st->pt.entries[st->sel_part], &fst);
    if (st->sel_part < st->pinfo_count) st->pinfo[st->sel_part].check_ok = (rc == 0) ? 1 : -1;
    wb_snprintf(st->status, sizeof(st->status), "Check #%d [%s]: %s",
                st->sel_part + 1, fs_name_from_type(fst), rc == 0 ? "OK (Healthy)" : "ERROR / Unformatted");
}

static void hdtb_do_prep_install(hdtb_state_t *st) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Prep for Install")) return;
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    int scheme = g_hdtb_schemes[st->scheme_idx];
    const char *lbl = st->inst_label[0] ? st->inst_label : "AmigaSys";
    char msg[192];
    wb_snprintf(msg, sizeof(msg),
                "Partition & format %s (%s) for bootable install?\nCreates ESP (FAT32) + bootable '%s' (PFS3).\nALL data on %s will be erased!",
                dk->name, disk_scheme_name(scheme), lbl, dk->name);
    if (!hdtb_confirm("Partition & Format for Install", msg, "Prep Drive|Cancel")) return;

    part_table_t out_pt;
    int rc = disk_prep_for_install(&dk->bdev, scheme, 64, lbl, &out_pt, hdtb_progress_cb, st);
    if (rc == 0) {
        st->dirty = FALSE;
        hdtb_rescan(st, TRUE);
        wb_snprintf(st->status, sizeof(st->status),
                    "Ready for install: %s (%s, bootable PFS3 '%s').",
                    dk->name, disk_scheme_name(scheme), lbl);
    } else {
        st->progress_pct = 0;
        wb_strcpy(st->status, "ERROR: Partition & format for install failed!");
    }
}

static void hdtb_do_install(hdtb_state_t *st) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Install AmI x64")) return;
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    fs_bdev_t src_esp, src_sys; BOOL has_esp = FALSE; k68_disk_t *src_dk = NULL;
    if (!hdtb_get_src_bdevs(&src_esp, &has_esp, &src_sys, &src_dk)) {
        wb_strcpy(st->status, "ERROR: Cannot locate active SYS: boot source!");
        return;
    }
    const char *lbl = st->inst_label[0] ? st->inst_label : "AmigaSys";
    char msg[220];
    if (st->install_mode == 0) {
        wb_snprintf(msg, sizeof(msg),
                    "WHOLE DRIVE INSTALL to %s (%s)?\nFormats drive as PFS3 + ESP FAT32 and installs bootable AmI x64.\nALL data on %s will be erased!",
                    dk->name, disk_scheme_name(g_hdtb_schemes[st->scheme_idx]), dk->name);
    } else {
        if (st->sel_part < 0 || st->sel_part >= st->pt.count) {
            wb_strcpy(st->status, "Select a target partition first!");
            return;
        }
        wb_snprintf(msg, sizeof(msg),
                    "INSTALL bootable AmI x64 to %s partition #%d (%s)?\nFormat PFS3: %s | Sync ESP: %s",
                    dk->name, st->sel_part + 1, st->pt.entries[st->sel_part].name,
                    st->inst_format_pfs ? "YES" : "NO", st->inst_sync_esp ? "YES" : "NO");
    }
    if (!hdtb_confirm("Install AmI x64", msg, "Install|Cancel")) return;

    disk_op_result_t res; wb_memset(&res, 0, sizeof(res));
    int rc;
    if (st->install_mode == 0) {
        rc = disk_install_whole_drive(has_esp ? &src_esp : NULL, &src_sys, &dk->bdev,
                                      g_hdtb_schemes[st->scheme_idx], lbl, &res, hdtb_progress_cb, st);
    } else {
        rc = disk_install_to_partition(has_esp ? &src_esp : NULL, &src_sys, &dk->bdev,
                                       st->sel_part, st->inst_format_pfs ? 1 : 0,
                                       st->inst_sync_esp ? 1 : 0, lbl, &res, hdtb_progress_cb, st);
    }
    if (rc == 0) {
        st->dirty = FALSE;
        hdtb_rescan(st, TRUE);
        wb_strncpy(st->status, res.summary, sizeof(st->status) - 1);
    } else {
        st->progress_pct = 0;
        wb_strncpy(st->status, res.summary[0] ? res.summary : "Install FAILED!", sizeof(st->status) - 1);
    }
}

static void hdtb_do_upgrade(hdtb_state_t *st, BOOL clean_only) {
    if (st->sel_disk < 0 || hdtb_refuse_boot_disk(st, "Upgrade System")) return;
    k68_disk_t *dk = k68_blk_get(st->sel_disk);
    if (!dk) return;
    if (st->sel_part < 0 || st->sel_part >= st->pt.count) {
        wb_strcpy(st->status, "Select an installed system partition first!");
        return;
    }

    if (clean_only) {
        fs_bdev_t pbd = dk->bdev;
        pbd.part_lba = st->pt.entries[st->sel_part].start_lba;
        pbd.total_sectors = st->pt.entries[st->sel_part].num_sectors;
        const fs_driver_t *drv = fs_probe_bdev(&pbd);
        fs_mount_t *dm = NULL;
        if (!drv || drv->read_only || drv->mount(&pbd, &dm) != 0 || !dm) {
            wb_strcpy(st->status, "Target partition is unformatted or read-only.");
            return;
        }
        disk_op_result_t res; wb_memset(&res, 0, sizeof(res));
        (void)disk_clean_incompatible_settings(dm, &res);
        if (drv->unmount) drv->unmount(dm);
        wb_snprintf(st->upg_report, sizeof(st->upg_report),
                    "Cleaned %u incompatible setting(s).", (unsigned)res.settings_removed);
        wb_strncpy(st->upg_removed, res.removed_list[0] ? res.removed_list : "(none found)", sizeof(st->upg_removed) - 1);
        wb_strncpy(st->status, st->upg_report, sizeof(st->status) - 1);
        return;
    }

    fs_bdev_t src_esp, src_sys; BOOL has_esp = FALSE;
    if (!hdtb_get_src_bdevs(&src_esp, &has_esp, &src_sys, NULL)) {
        wb_strcpy(st->status, "ERROR: Cannot locate active SYS: source!");
        return;
    }
    char msg[192];
    wb_snprintf(msg, sizeof(msg),
                "Upgrade %s partition #%d (%s) in place?\nCopies newer files, preserves user data, removes incompatible settings.",
                dk->name, st->sel_part + 1, st->pt.entries[st->sel_part].name);
    if (!hdtb_confirm("Upgrade AmI x64 In-Place", msg, "Upgrade|Cancel")) return;

    disk_op_result_t res; wb_memset(&res, 0, sizeof(res));
    int rc = disk_upgrade_inplace(has_esp ? &src_esp : NULL, &src_sys, &dk->bdev, st->sel_part,
                                  st->upg_clean_cfg ? 1 : 0, st->upg_update_esp ? 1 : 0,
                                  &res, hdtb_progress_cb, st);
    if (rc == 0) {
        hdtb_rescan(st, TRUE);
        wb_strncpy(st->upg_report, res.summary, sizeof(st->upg_report) - 1);
        wb_strncpy(st->upg_removed, res.removed_list[0] ? res.removed_list : "(none found)", sizeof(st->upg_removed) - 1);
        wb_strncpy(st->status, res.summary, sizeof(st->status) - 1);
    } else {
        st->progress_pct = 0;
        wb_strncpy(st->status, res.summary[0] ? res.summary : "Upgrade FAILED!", sizeof(st->status) - 1);
    }
}

/* ==================== Drawing ==================== */

static void hdtb_draw(struct Window *w, struct RastPort *rp) {
    hdtb_state_t *st = (hdtb_state_t *)w->UserData;
    if (!st) return;
    intuition_draw_window_bg(w, rp);

    LONG W = w->Width - w->BorderLeft - w->BorderRight;
    if (W < 620) W = 620;

    /* 1. Drive Selector Strip (y = 8..46) */
    gfx_draw_text_argb(rp, 10, 18, "Drives:", -1, 0xFF002255U, 0, FALSE);
    LONG dx = 70;
    for (int i = 0; i < st->disk_count && i < 5; i++) {
        LONG dw = 136;
        BOOL sel = (i == st->sel_disk);
        BOOL is_boot = (i == st->boot_disk_idx);
        ULONG bg = sel ? (is_boot ? 0xFF554422U : 0xFF2B6CB0U) : 0xFFE2E8F0U;
        ULONG fg = sel ? 0xFFFFFFFFU : 0xFF000000U;
        gfx_fill_rect_argb(rp, dx, 6, dw, 36, bg);
        gfx_draw_bevel(rp, dx, 6, dw, 36, sel, 0xFFFFFFFFU, 0xFF000000U);
        uint32_t mb = (uint32_t)((st->disk_secs[i] * (uint64_t)st->disk_sec_sz[i]) / (1024ULL * 1024ULL));
        char l1[36], l2[36];
        wb_snprintf(l1, sizeof(l1), "%s%s", st->disk_names[i], is_boot ? " [BOOT]" : "");
        wb_snprintf(l2, sizeof(l2), "%uM %s", mb, disk_scheme_name(st->disk_scheme[i]));
        gfx_draw_text_argb(rp, dx + 6, 20, l1, -1, fg, 0, FALSE);
        gfx_draw_text_argb(rp, dx + 6, 35, l2, -1, sel ? 0xFFEECC99U : 0xFF334455U, 0, FALSE);
        dx += dw + 6;
    }

    /* 2. Visual Proportional Partition Bar (y = 48..84) */
    LONG bx = 10, bw = W - 20, by = 48, bh = 36;
    gfx_fill_rect_argb(rp, bx, by, bw, bh, 0xFFCBD5E0U);
    if (st->sel_disk >= 0 && st->disk_secs[st->sel_disk] > 0) {
        uint64_t dsecs = st->disk_secs[st->sel_disk];
        for (int i = 0; i < st->pt.count; i++) {
            const part_entry_t *e = &st->pt.entries[i];
            int df = (i < st->pinfo_count) ? st->pinfo[i].detected_fs : FS_TYPE_UNKNOWN;
            LONG px = bx + (LONG)((e->start_lba * (uint64_t)bw) / dsecs);
            LONG pw = (LONG)((e->num_sectors * (uint64_t)bw) / dsecs);
            if (pw < 18) pw = 18;
            if (px + pw > bx + bw) pw = (bx + bw) - px;
            ULONG col = hdtb_fs_color(df, e->role);
            gfx_fill_rect_argb(rp, px, by, pw, bh, col);
            gfx_draw_bevel(rp, px, by, pw, bh, (i == st->sel_part),
                           (i == st->sel_part) ? 0xFFFFEE55U : 0xFFFFFFFFU, 0xFF000000U);
            if (pw >= 52) {
                uint32_t pmb = (uint32_t)((e->num_sectors * 512ULL) / (1024ULL * 1024ULL));
                char pl[28];
                wb_snprintf(pl, sizeof(pl), "%s %uM", e->name, pmb);
                gfx_draw_text_argb(rp, px + 4, by + 16, pl, -1, 0xFFFFFFFFU, 0, FALSE);
                const char *fn = (df != FS_TYPE_UNKNOWN) ? fs_name_from_type(df) : "RAW";
                gfx_draw_text_argb(rp, px + 4, by + 30, fn, -1, 0xFFE2E8F0U, 0, FALSE);
            }
        }
    }
    gfx_draw_bevel(rp, bx, by, bw, bh, TRUE, 0xFFFFFFFFU, 0xFF000000U);

    /* 3. Partition Table List (y = 90..202) */
    LONG ly = 90;
    gfx_fill_rect_argb(rp, 10, ly, W - 20, 18, 0xFF3A4A5AU);
    gfx_draw_text_argb(rp, 16,  ly + 13, "#",         -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 44,  ly + 13, "Name",      -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 174, ly + 13, "Start LBA", -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 274, ly + 13, "Size",      -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 360, ly + 13, "Format",    -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 446, ly + 13, "Label",     -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 574, ly + 13, "Boot",      -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 624, ly + 13, "Mount",     -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_fill_rect_argb(rp, 10, ly + 18, W - 20, 96, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 10, ly + 18, W - 20, 96, TRUE, 0xFFFFFFFFU, 0xFF000000U);

    if (st->pt.count == 0) {
        gfx_draw_text_argb(rp, 24, ly + 52, "(No partitions - choose scheme and Add Partition or Partition & Format for Install)", -1, 0xFF666666U, 0, FALSE);
    }
    for (int i = 0; i < st->pt.count && i < 6; i++) {
        LONG ry = ly + 20 + i * 15;
        BOOL sel = (i == st->sel_part);
        if (sel) gfx_fill_rect_argb(rp, 12, ry, W - 24, 15, 0xFF2B6CB0U);
        ULONG tc = sel ? 0xFFFFFFFFU : 0xFF000000U;
        const part_entry_t *e = &st->pt.entries[i];
        int df = (i < st->pinfo_count) ? st->pinfo[i].detected_fs : FS_TYPE_UNKNOWN;
        const char *vlbl = (i < st->pinfo_count && st->pinfo[i].vol_label[0]) ? st->pinfo[i].vol_label : e->name;
        uint32_t pmb = (uint32_t)((e->num_sectors * 512ULL) / (1024ULL * 1024ULL));
        const char *mnt = (st->sel_disk >= 0) ? hdtb_find_mount_dev(st->disk_names[st->sel_disk], e->start_lba) : NULL;
        char c_idx[8], c_lba[16], c_sz[16], c_mnt[16];
        wb_snprintf(c_idx, sizeof(c_idx), "%d", i + 1);
        wb_snprintf(c_lba, sizeof(c_lba), "%u", (unsigned)e->start_lba);
        wb_snprintf(c_sz, sizeof(c_sz), "%u MiB", pmb);
        if (mnt) wb_snprintf(c_mnt, sizeof(c_mnt), "%s:", mnt);
        else wb_strcpy(c_mnt, "-");
        gfx_draw_text_argb(rp, 16,  ry + 11, c_idx, -1, tc, 0, FALSE);
        gfx_draw_text_argb(rp, 44,  ry + 11, e->name, -1, tc, 0, FALSE);
        gfx_draw_text_argb(rp, 174, ry + 11, c_lba, -1, tc, 0, FALSE);
        gfx_draw_text_argb(rp, 274, ry + 11, c_sz, -1, tc, 0, FALSE);
        gfx_draw_text_argb(rp, 360, ry + 11, df != FS_TYPE_UNKNOWN ? fs_name_from_type(df) : "RAW", -1, tc, 0, FALSE);
        gfx_draw_text_argb(rp, 446, ry + 11, vlbl, -1, tc, 0, FALSE);
        gfx_draw_text_argb(rp, 574, ry + 11, e->bootable ? "YES" : "-", -1, sel ? 0xFFFFEE55U : (e->bootable ? 0xFF2F855AU : 0xFF777777U), 0, FALSE);
        gfx_draw_text_argb(rp, 624, ry + 11, c_mnt, -1, tc, 0, FALSE);
    }

    /* 4. Mode Tabs (y = 212..236) */
    LONG ty = 212;
    hdtb_btn(rp, 10,  ty, 190, 24, "1. Partition & Format", st->active_tab == HDTB_TAB_PARTITION, 0);
    hdtb_btn(rp, 206, ty, 170, 24, "2. Install AmI x64",    st->active_tab == HDTB_TAB_INSTALL, 0);
    hdtb_btn(rp, 382, ty, 190, 24, "3. Upgrade System",     st->active_tab == HDTB_TAB_UPGRADE, 0);
    if (st->dirty) {
        gfx_draw_text_argb(rp, 588, ty + 16, "[UNSAVED CHANGES]", -1, 0xFFBB3300U, 0, FALSE);
    }

    /* Tab Content Box (y = 238..398) */
    LONG cy = 238;
    gfx_fill_rect_argb(rp, 10, cy, W - 20, 158, 0xFFE6EBF0U);
    gfx_draw_bevel(rp, 10, cy, W - 20, 158, TRUE, 0xFFFFFFFFU, 0xFF000000U);

    if (st->active_tab == HDTB_TAB_PARTITION) {
        char sc_lbl[32], fs_lbl[32];
        wb_snprintf(sc_lbl, sizeof(sc_lbl), "Scheme: %s", g_hdtb_scheme_lbl[st->scheme_idx]);
        wb_snprintf(fs_lbl, sizeof(fs_lbl), "FS: %s", g_disk_writable_fs_names[st->fs_idx]);

        hdtb_btn(rp, 22,  cy + 12, 168, 24, sc_lbl, FALSE, 0);
        hdtb_btn(rp, 196, cy + 12, 112, 24, "New Table", FALSE, 0);
        hdtb_btn(rp, 322, cy + 12, 150, 24, fs_lbl, FALSE, 0);
        gfx_draw_text_argb(rp, 482, cy + 28, "Label:", -1, 0xFF000000U, 0, FALSE);
        hdtb_textbox(rp, 534, cy + 12, 120, 24, st->part_label, st->edit_field == HDTB_EDIT_LABEL);
        gfx_draw_text_argb(rp, 660, cy + 28, "M:", -1, 0xFF000000U, 0, FALSE);
        hdtb_textbox(rp, 680, cy + 12, 68, 24, st->part_size_mb, st->edit_field == HDTB_EDIT_SIZE);

        hdtb_checkbox(rp, 24, cy + 50, "Bootable (EFI/RDB/MBR flag)", st->new_bootable);
        gfx_draw_text_argb(rp, 300, cy + 62, "Size 0 = all free space | All 14 writable formats supported", -1, 0xFF445566U, 0, FALSE);

        hdtb_btn(rp, 22,  cy + 78, 118, 26, "Add Partition", FALSE, 0);
        hdtb_btn(rp, 146, cy + 78, 92,  26, "Delete", FALSE, 0);
        hdtb_btn(rp, 244, cy + 78, 108, 26, "Toggle Boot", FALSE, 0);
        hdtb_btn(rp, 358, cy + 78, 134, 26, "Format Selected", FALSE, 0);
        hdtb_btn(rp, 498, cy + 78, 92,  26, "Check FS", FALSE, 0);
        hdtb_btn(rp, 596, cy + 78, 152, 26, "Write & Rescan", FALSE, st->dirty ? 0xFFDD6B20U : 0);

        hdtb_btn(rp, 22, cy + 116, W - 44, 30,
                 "Partition & Format for Install (Bootable ESP FAT32 + PFS3)",
                 FALSE, 0xFF2B6CB0U);
    } else if (st->active_tab == HDTB_TAB_INSTALL) {
        BOOL is_boot = (st->sel_disk == st->boot_disk_idx && st->boot_disk_idx >= 0);
        char hdr[96];
        wb_snprintf(hdr, sizeof(hdr), "Target: %s (%s)%s",
                    st->sel_disk >= 0 ? st->disk_names[st->sel_disk] : "(none)",
                    disk_scheme_name(g_hdtb_schemes[st->scheme_idx]),
                    is_boot ? "  [PROTECTED BOOT DISK]" : "");
        gfx_draw_text_argb(rp, 24, cy + 24, hdr, -1, is_boot ? 0xFFBB2200U : 0xFF002255U, 0, FALSE);

        hdtb_btn(rp, 22,  cy + 36, 350, 26, "(o) Whole Drive (GPT + ESP FAT32 + PFS3)",
                 st->install_mode == 0, st->install_mode == 0 ? 0xFF2B6CB0U : 0);
        hdtb_btn(rp, 382, cy + 36, 366, 26, "(o) Selected Partition (Bootable PFS3)",
                 st->install_mode == 1, st->install_mode == 1 ? 0xFF2B6CB0U : 0);

        gfx_draw_text_argb(rp, 24, cy + 84, "System Label:", -1, 0xFF000000U, 0, FALSE);
        hdtb_textbox(rp, 134, cy + 68, 160, 24, st->inst_label, st->edit_field == HDTB_EDIT_ILBL);
        hdtb_checkbox(rp, 314, cy + 72, "Format as PFS3", st->inst_format_pfs);
        hdtb_checkbox(rp, 466, cy + 72, "Install/Update UEFI ESP", st->inst_sync_esp);

        gfx_draw_text_argb(rp, 24, cy + 106, "Installs bootable AmI x64 system (BOOTX64.EFI + ukernel.elf + ROMs + PFS3 SYS:).", -1, 0xFF334455U, 0, FALSE);
        hdtb_btn(rp, 22, cy + 116, W - 44, 30,
                 is_boot ? "Active Boot Disk Protected - Select Another Drive" : "Install Bootable AmI x64 Now",
                 FALSE, is_boot ? 0xFF777777U : 0xFF2F855AU);
    } else {
        /* Upgrade Tab */
        char vline[96];
        wb_snprintf(vline, sizeof(vline), "Detected Installed Version: %s  ->  Target: %s",
                    st->detected_ver[0] ? st->detected_ver : "None", AMIX64_SYS_VERSION);
        gfx_draw_text_argb(rp, 24, cy + 24, vline, -1, 0xFF002255U, 0, FALSE);
        hdtb_checkbox(rp, 24, cy + 38, "Copy newer/updated system files in place (keeps Work:, User-Startup)", st->upg_copy_newer);
        hdtb_checkbox(rp, 24, cy + 60, "Remove obsolete / no-longer-compatible legacy settings (ENVARC/Sys, S:, Devs)", st->upg_clean_cfg);
        hdtb_checkbox(rp, 24, cy + 82, "Update UEFI ESP bootloader, kernel & Kickstart ROMs", st->upg_update_esp);

        if (st->upg_report[0]) {
            gfx_draw_text_argb(rp, 24, cy + 106, st->upg_report, -1, 0xFF2F855AU, 0, FALSE);
        } else {
            gfx_draw_text_argb(rp, 24, cy + 106, "Select an installed system partition above and click Upgrade.", -1, 0xFF334455U, 0, FALSE);
        }
        hdtb_btn(rp, 22,  cy + 116, 480, 30, "Upgrade Selected System In-Place", FALSE, 0xFF2B6CB0U);
        hdtb_btn(rp, 512, cy + 116, 236, 30, "Clean Incompatible Only", FALSE, 0xFFDD6B20U);
    }

    /* 5. Progress Bar & Status Line (y = 404..444) */
    LONG py = 404;
    gfx_fill_rect_argb(rp, 10, py, W - 20, 16, 0xFFCCCCCCU);
    if (st->progress_pct > 0) {
        LONG fw = ((W - 20) * st->progress_pct) / 100;
        gfx_fill_rect_argb(rp, 10, py, fw, 16, 0xFF2B6CB0U);
    }
    gfx_draw_bevel(rp, 10, py, W - 20, 16, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    char pbtxt[16];
    wb_snprintf(pbtxt, sizeof(pbtxt), "%d%%", st->progress_pct);
    gfx_draw_text_argb(rp, W / 2 - 12, py + 12, pbtxt, -1,
                       st->progress_pct > 45 ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);

    gfx_fill_rect_argb(rp, 10, py + 20, W - 20, 20, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 10, py + 20, W - 20, 20, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    gfx_draw_text_argb(rp, 16, py + 34, st->status, -1, 0xFF002255U, 0, FALSE);
}

/* ==================== Menus & Toolbar ==================== */

static struct Menu *hdtb_build_menu(void) {
    static struct IntuiText it0[6], it1[6], it2[4], it3[2];
    static struct MenuItem mi0[6], mi1[6], mi2[4], mi3[2];
    static struct Menu menus[4];
    static const char *const l0[6] = { "Rescan Drives", "New GPT Table", "New MBR Table", "New Amiga RDB Table", "Write Table & Remount", "Close" };
    static const char *const l1[6] = { "Add Partition", "Delete Partition", "Toggle Bootable", "Format Partition", "Check Filesystem", "Prep for Install (PFS3)" };
    static const char *const l2[4] = { "Install Whole Drive", "Install to Partition", "Upgrade In-Place", "Clean Legacy Settings" };
    static const char *const l3[2] = { "Supported Formats...", "About HDToolBox" };

    wb_memset(menus, 0, sizeof(menus));
    struct { const char *name; struct MenuItem *mi; struct IntuiText *it; const char *const *lbl; int n; } spec[4] = {
        { "Disk",              mi0, it0, l0, 6 },
        { "Partition",         mi1, it1, l1, 6 },
        { "Install/Upgrade",   mi2, it2, l2, 4 },
        { "Help",              mi3, it3, l3, 2 },
    };
    WORD mx = 6;
    for (int m = 0; m < 4; m++) {
        menus[m].NextMenu = (m < 3) ? &menus[m + 1] : NULL;
        menus[m].LeftEdge = mx;
        menus[m].Width = (WORD)(wb_strlen(spec[m].name) * 8 + 14);
        menus[m].Height = 16;
        menus[m].Flags = 0x0001U;
        menus[m].MenuName = (STRPTR)spec[m].name;
        menus[m].FirstItem = &spec[m].mi[0];
        mx += menus[m].Width + 4;
        for (int i = 0; i < spec[m].n; i++) {
            wb_memset(&spec[m].mi[i], 0, sizeof(struct MenuItem));
            wb_memset(&spec[m].it[i], 0, sizeof(struct IntuiText));
            spec[m].it[i].FrontPen = 1;
            spec[m].it[i].IText = (STRPTR)spec[m].lbl[i];
            spec[m].mi[i].NextItem = (i + 1 < spec[m].n) ? &spec[m].mi[i + 1] : NULL;
            spec[m].mi[i].TopEdge = (WORD)(i * 15);
            spec[m].mi[i].Width = 176;
            spec[m].mi[i].Height = 14;
            spec[m].mi[i].Flags = 0x0052U;
            spec[m].mi[i].ItemFill = &spec[m].it[i];
            spec[m].mi[i].mi_Label = spec[m].lbl[i];
        }
    }
    return &menus[0];
}

static APTR hdtb_build_toolbar(void) {
    struct TagItem ct[] = {
        { TBA_DockEdge, TB_DOCK_TOP },
        { TBA_TileWidth, 28 },
        { TBA_TileHeight, 26 },
        { TBA_Padding, 2 },
        { TBA_Spacing, 2 },
        { TAG_DONE, 0 }
    };
    APTR tb = win_tb_create(ct);
    if (!tb) return NULL;
    static const struct ToolbarTile tiles[] = {
        { 1,  FULLMENUNUM(0,0,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_SEARCH, 20, 20, "Scan",  "Rescan NVMe/AHCI/USB drives and mounted volumes", 0xFF5588CCU },
        { 2,  FULLMENUNUM(0,1,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_NEW,    20, 20, "GPT",   "Initialize new GPT (UEFI) partition table", 0xFF5588CCU },
        { 3,  FULLMENUNUM(1,0,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_OPEN,   20, 20, "Add",   "Add new partition in free space", 0xFF44AA55U },
        { 4,  FULLMENUNUM(1,1,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_CLOSE,  20, 20, "Del",   "Delete selected partition from table", 0xFFCC5544U },
        { 5,  FULLMENUNUM(1,2,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_UP,     20, 20, "Boot",  "Toggle bootable flag on selected partition", 0xFFDD8822U },
        { 6,  FULLMENUNUM(1,3,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_PREFS,  20, 20, "Fmt",   "Format selected partition with chosen filesystem", 0xFF8855AAU },
        { 90, MENUNULL,           TBF_SEPARATOR, TBG_NONE,    NULL,                         0,  0, NULL,    NULL, 0 },
        { 7,  FULLMENUNUM(1,5,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_HOME,   20, 20, "Prep",  "Partition & Format for Install (Bootable ESP + PFS3)", 0xFF2B6CB0U },
        { 8,  FULLMENUNUM(2,0,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_RUN,    20, 20, "Inst",  "Install bootable AmI x64 (Whole Drive / Partition)", 0xFF2F855AU },
        { 9,  FULLMENUNUM(2,2,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_REDO,   20, 20, "Upg",   "Upgrade AmI x64 in-place & clean legacy settings", 0xFFDD6B20U },
        { 91, MENUNULL,           TBF_SEPARATOR, TBG_NONE,    NULL,                         0,  0, NULL,    NULL, 0 },
        { 10, FULLMENUNUM(0,4,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_SAVE,   20, 20, "Save",  "Write partition table to disk & remount", 0xFF44AA55U },
        { 11, FULLMENUNUM(3,0,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_HELP,   20, 20, "Help",  "Show supported disk schemes & filesystems", 0xFF666688U },
    };
    for (int i = 0; i < (int)(sizeof(tiles) / sizeof(tiles[0])); i++) {
        win_tb_add_tile_struct(tb, &tiles[i]);
    }
    return tb;
}

/* ==================== Events ==================== */

static void hdtb_ev(struct Window *w, struct IntuiMessage *m) {
    hdtb_state_t *st = (hdtb_state_t *)w->UserData;
    if (!st) return;

    if (m->Class == IDCMP_CLOSEWINDOW) {
        if (w->OnClose) w->OnClose(w);
        return;
    }

    if (m->Class == IDCMP_MENUPICK) {
        int mn = MENUNUM(m->Code), it = ITEMNUM(m->Code);
        if (mn == 0) {
            if (it == 0) hdtb_rescan(st, TRUE);
            else if (it == 1) hdtb_do_new_table(st, PART_SCHEME_GPT);
            else if (it == 2) hdtb_do_new_table(st, PART_SCHEME_MBR);
            else if (it == 3) hdtb_do_new_table(st, PART_SCHEME_RDB);
            else if (it == 4) hdtb_do_write_table(st);
            else if (it == 5 && w->OnClose) { w->OnClose(w); return; }
        } else if (mn == 1) {
            if (it == 0) hdtb_do_add_part(st);
            else if (it == 1) hdtb_do_del_part(st);
            else if (it == 2) hdtb_do_toggle_boot(st);
            else if (it == 3) hdtb_do_format_part(st);
            else if (it == 4) hdtb_do_check_part(st);
            else if (it == 5) hdtb_do_prep_install(st);
        } else if (mn == 2) {
            if (it == 0) { st->active_tab = HDTB_TAB_INSTALL; st->install_mode = 0; hdtb_do_install(st); }
            else if (it == 1) { st->active_tab = HDTB_TAB_INSTALL; st->install_mode = 1; hdtb_do_install(st); }
            else if (it == 2) { st->active_tab = HDTB_TAB_UPGRADE; hdtb_do_upgrade(st, FALSE); }
            else if (it == 3) { st->active_tab = HDTB_TAB_UPGRADE; hdtb_do_upgrade(st, TRUE); }
        } else if (mn == 3) {
            struct EasyStruct es = {
                sizeof(es), 0,
                (STRPTR)(it == 0 ? "Supported Disk Formats" : "About HDToolBox"),
                (STRPTR)(it == 0
                    ? "Partition Schemes:\n  GPT (UEFI), MBR (DOS), Amiga RDB (RDSK/PART)\n\n"
                      "Writable Filesystems (14):\n  PFS3, OFS, FFS, FAT12, FAT16, FAT32, exFAT,\n"
                      "  ext2, ext3, ext4, NTFS, HFS, HFS+, APFS\n\n"
                      "Read-Only Detection:\n  ISO9660"
                    : "HDToolBox - AmI x64 Disk, Partition, Install & Upgrade Tool\n"
                      "Target System: " AMIX64_SYS_VERSION),
                (STRPTR)"OK"
            };
            EasyRequestArgs(NULL, &es, NULL, NULL);
        }
        intuition_redraw_window(w);
        gfx_present();
        return;
    }

    if (m->Class == IDCMP_VANILLAKEY && st->edit_field != HDTB_EDIT_NONE) {
        char *buf = (st->edit_field == HDTB_EDIT_LABEL) ? st->part_label
                  : (st->edit_field == HDTB_EDIT_SIZE)  ? st->part_size_mb
                  : st->inst_label;
        size_t cap = (st->edit_field == HDTB_EDIT_SIZE) ? sizeof(st->part_size_mb) : sizeof(st->part_label);
        UBYTE ch = (UBYTE)m->Code;
        size_t l = wb_strlen(buf);
        if (ch == 8 || ch == 127) {
            if (l > 0) buf[l - 1] = '\0';
        } else if (ch == 13 || ch == 27) {
            st->edit_field = HDTB_EDIT_NONE;
        } else if (ch >= 32 && ch < 127 && l + 1 < cap) {
            if (st->edit_field != HDTB_EDIT_SIZE || (ch >= '0' && ch <= '9')) {
                buf[l] = (char)ch;
                buf[l + 1] = '\0';
            }
        }
        intuition_redraw_window(w);
        return;
    }

    if (m->Class == IDCMP_MOUSEBUTTONS && m->Code == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft;
        LONG iy = m->MouseY - w->BorderTop;
        LONG W = w->Width - w->BorderLeft - w->BorderRight;
        if (W < 620) W = 620;
        st->edit_field = HDTB_EDIT_NONE;

        /* Drive cards */
        LONG dx = 70;
        for (int i = 0; i < st->disk_count && i < 5; i++) {
            if (hdtb_hit(ix, iy, dx, 6, 136, 36)) {
                hdtb_load_disk(st, i);
                wb_snprintf(st->status, sizeof(st->status), "Selected drive %s (%s, %d parts)",
                            st->disk_names[i], disk_scheme_name(st->pt.scheme), st->pt.count);
                intuition_redraw_window(w);
                return;
            }
            dx += 142;
        }

        /* Partition map bar */
        if (st->sel_disk >= 0 && st->disk_secs[st->sel_disk] > 0 && hdtb_hit(ix, iy, 10, 48, W - 20, 36)) {
            uint64_t dsecs = st->disk_secs[st->sel_disk];
            for (int i = 0; i < st->pt.count; i++) {
                LONG px = 10 + (LONG)((st->pt.entries[i].start_lba * (uint64_t)(W - 20)) / dsecs);
                LONG pw = (LONG)((st->pt.entries[i].num_sectors * (uint64_t)(W - 20)) / dsecs);
                if (pw < 18) pw = 18;
                if (ix >= px && ix < px + pw) {
                    st->sel_part = i;
                    k68_disk_t *dk = k68_blk_get(st->sel_disk);
                    if (dk) (void)disk_read_installed_version(&dk->bdev, &st->pt.entries[i], st->detected_ver, sizeof(st->detected_ver));
                    intuition_redraw_window(w);
                    return;
                }
            }
        }

        /* Partition list rows */
        for (int i = 0; i < st->pt.count && i < 6; i++) {
            if (hdtb_hit(ix, iy, 10, 110 + i * 15, W - 20, 15)) {
                st->sel_part = i;
                k68_disk_t *dk = k68_blk_get(st->sel_disk);
                if (dk) (void)disk_read_installed_version(&dk->bdev, &st->pt.entries[i], st->detected_ver, sizeof(st->detected_ver));
                intuition_redraw_window(w);
                return;
            }
        }

        /* Tabs */
        if (hdtb_hit(ix, iy, 10,  212, 190, 24)) { st->active_tab = HDTB_TAB_PARTITION; intuition_redraw_window(w); return; }
        if (hdtb_hit(ix, iy, 206, 212, 170, 24)) { st->active_tab = HDTB_TAB_INSTALL;   intuition_redraw_window(w); return; }
        if (hdtb_hit(ix, iy, 382, 212, 190, 24)) { st->active_tab = HDTB_TAB_UPGRADE;   intuition_redraw_window(w); return; }

        LONG cy = 238;
        if (st->active_tab == HDTB_TAB_PARTITION) {
            if (hdtb_hit(ix, iy, 22,  cy + 12, 168, 24)) st->scheme_idx = (st->scheme_idx + 1) % 3;
            else if (hdtb_hit(ix, iy, 196, cy + 12, 112, 24)) hdtb_do_new_table(st, g_hdtb_schemes[st->scheme_idx]);
            else if (hdtb_hit(ix, iy, 322, cy + 12, 150, 24)) st->fs_idx = (st->fs_idx + 1) % DISK_FS_WRITABLE_COUNT;
            else if (hdtb_hit(ix, iy, 534, cy + 12, 120, 24)) st->edit_field = HDTB_EDIT_LABEL;
            else if (hdtb_hit(ix, iy, 680, cy + 12, 68,  24)) st->edit_field = HDTB_EDIT_SIZE;
            else if (hdtb_hit(ix, iy, 24,  cy + 46, 250, 20)) st->new_bootable = !st->new_bootable;
            else if (hdtb_hit(ix, iy, 22,  cy + 78, 118, 26)) hdtb_do_add_part(st);
            else if (hdtb_hit(ix, iy, 146, cy + 78, 92,  26)) hdtb_do_del_part(st);
            else if (hdtb_hit(ix, iy, 244, cy + 78, 108, 26)) hdtb_do_toggle_boot(st);
            else if (hdtb_hit(ix, iy, 358, cy + 78, 134, 26)) hdtb_do_format_part(st);
            else if (hdtb_hit(ix, iy, 498, cy + 78, 92,  26)) hdtb_do_check_part(st);
            else if (hdtb_hit(ix, iy, 596, cy + 78, 152, 26)) hdtb_do_write_table(st);
            else if (hdtb_hit(ix, iy, 22,  cy + 116, W - 44, 30)) hdtb_do_prep_install(st);
        } else if (st->active_tab == HDTB_TAB_INSTALL) {
            if (hdtb_hit(ix, iy, 22,  cy + 36, 350, 26)) st->install_mode = 0;
            else if (hdtb_hit(ix, iy, 382, cy + 36, 366, 26)) st->install_mode = 1;
            else if (hdtb_hit(ix, iy, 134, cy + 68, 160, 24)) st->edit_field = HDTB_EDIT_ILBL;
            else if (hdtb_hit(ix, iy, 314, cy + 68, 140, 20)) st->inst_format_pfs = !st->inst_format_pfs;
            else if (hdtb_hit(ix, iy, 466, cy + 68, 220, 20)) st->inst_sync_esp = !st->inst_sync_esp;
            else if (hdtb_hit(ix, iy, 22,  cy + 116, W - 44, 30)) hdtb_do_install(st);
        } else {
            if (hdtb_hit(ix, iy, 24, cy + 36, 520, 18)) st->upg_copy_newer = !st->upg_copy_newer;
            else if (hdtb_hit(ix, iy, 24, cy + 58, 560, 18)) st->upg_clean_cfg = !st->upg_clean_cfg;
            else if (hdtb_hit(ix, iy, 24, cy + 80, 460, 18)) st->upg_update_esp = !st->upg_update_esp;
            else if (hdtb_hit(ix, iy, 22,  cy + 116, 480, 30)) hdtb_do_upgrade(st, FALSE);
            else if (hdtb_hit(ix, iy, 512, cy + 116, 236, 30)) hdtb_do_upgrade(st, TRUE);
        }
        intuition_redraw_window(w);
        gfx_present();
    }
}

static void hdtb_close(struct Window *w) {
    hdtb_state_t *st = (hdtb_state_t *)w->UserData;
    w->UserData = NULL;
    if (g_hdtb_win == w) g_hdtb_win = NULL;
    if (st && st->tb_top) { win_tb_dispose(st->tb_top); st->tb_top = NULL; }
    CloseWindow(w);
    if (st) wb_free(st);
}

void wb_app_hdtoolbox_tab(int initial_tab) {
    if (initial_tab < HDTB_TAB_PARTITION || initial_tab > HDTB_TAB_UPGRADE) {
        initial_tab = HDTB_TAB_PARTITION;
    }
    if (g_hdtb_win) {
        if (g_hdtb_win->IsIconified) UniconifyWindow(g_hdtb_win);
        ActivateWindow(g_hdtb_win);
        hdtb_state_t *st = (hdtb_state_t *)g_hdtb_win->UserData;
        if (st) {
            st->active_tab = initial_tab;
            hdtb_rescan(st, FALSE);
        }
        intuition_redraw_all();
        gfx_present();
        return;
    }

    hdtb_state_t *st = (hdtb_state_t *)wb_zalloc(sizeof(hdtb_state_t));
    if (!st) return;
    st->sel_disk = -1;
    st->boot_disk_idx = -1;
    st->active_tab = initial_tab;
    st->new_bootable = TRUE;
    st->inst_format_pfs = TRUE;
    st->inst_sync_esp = TRUE;
    st->upg_copy_newer = TRUE;
    st->upg_clean_cfg = TRUE;
    st->upg_update_esp = TRUE;
    wb_strcpy(st->part_label, "Work");
    wb_strcpy(st->part_size_mb, "0");
    wb_strcpy(st->inst_label, "AmigaSys");
    wb_strcpy(st->detected_ver, "None");
    hdtb_rescan(st, FALSE);

    struct TagItem wt[] = {
        { WA_Left, 100 }, { WA_Top, 36 }, { WA_Width, HDTB_WIN_W }, { WA_Height, HDTB_WIN_H },
        { WA_Title, (IPTR)"HDToolBox - Disk Partition, Format, Install & Upgrade" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_ACTIVATE },
        { WA_UserData, (IPTR)st },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (!w) {
        wb_free(st);
        return;
    }
    st->win = w;
    st->menu = hdtb_build_menu();
    win_tb_set_window_menu(w, st->menu, TRUE);
    st->tb_top = hdtb_build_toolbar();
    if (st->tb_top) win_tb_attach(w, st->tb_top, TB_DOCK_TOP);
    w->OnRedraw = hdtb_draw;
    w->OnEvent = hdtb_ev;
    w->OnClose = hdtb_close;
    g_hdtb_win = w;
    intuition_redraw_all();
    gfx_present();
}

void wb_app_hdtoolbox(void) {
    wb_app_hdtoolbox_tab(HDTB_TAB_PARTITION);
}
