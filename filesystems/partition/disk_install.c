#include "disk_install.h"

/* Clean-room freestanding Disk Partition, Format, Bootable System Installer
 * & In-Place Upgrade engine for AmI x64.
 * Compiles identically inside kickstart31_ext.rom (PFS3_FREESTANDING) and
 * host CTest binaries (fs_host_tool, test_workbench_subsystems). */

extern int pfs3_set_volume_label(fs_mount_t *m, const char *label);

#ifdef PFS3_FREESTANDING
extern void *k68_malloc(size_t n);
extern void  k68_free(void *p);
#define DI_ALLOC(n) k68_malloc(n)
#define DI_FREE(p)  k68_free(p)
#else
#include <stdlib.h>
#define DI_ALLOC(n) calloc(1, (n))
#define DI_FREE(p)  free(p)
#endif

const int g_disk_writable_fs_types[DISK_FS_WRITABLE_COUNT] = {
    FS_TYPE_PFS3, FS_TYPE_OFS, FS_TYPE_FFS,
    FS_TYPE_FAT12, FS_TYPE_FAT16, FS_TYPE_FAT32, FS_TYPE_EXFAT,
    FS_TYPE_EXT2, FS_TYPE_EXT3, FS_TYPE_EXT4,
    FS_TYPE_NTFS, FS_TYPE_HFS, FS_TYPE_HFSPLUS, FS_TYPE_APFS
};

const char *const g_disk_writable_fs_names[DISK_FS_WRITABLE_COUNT + 1] = {
    "PFS3", "OFS", "FFS",
    "FAT12", "FAT16", "FAT32", "exFAT",
    "ext2", "ext3", "ext4",
    "NTFS", "HFS", "HFS+", "APFS",
    NULL
};

static const char *const g_sys_core_dirs[] = {
    "S", "C", "Libs", "Devs", "L", "Classes", "System", "Tools",
    "Development", "Apps",
    "Utilities", "Prefs", "Fonts", "ENVARC", "WBStartup", "MUI",
    "REXX", "Rexxc", "Plugins", "Storage", "Locale", "Expansion",
    "bin", "etc", "tmp", "root", NULL
};

static const char *const g_sys_extra_dirs[] = {
    "Demos", "NDK", "Tests", "usr", NULL
};

static const char *const g_upgrade_dirs[] = {
    "S", "C", "Libs", "Devs", "L", "Classes", "System", "Tools",
    "Development", "Apps",
    "Utilities", "Prefs", "Fonts", "ENVARC", "WBStartup", "MUI",
    "REXX", "Rexxc", "Plugins", "Storage", "Locale", "Expansion",
    "NDK", "Demos", "Tests", "bin", "etc", "usr", NULL
};

/* Obsolete / no-longer-compatible legacy setting files removed during upgrade */
static const char *const g_obsolete_settings[] = {
    "/ENVARC/Sys/aix_version.cfg",
    "/ENVARC/Sys/aix_splash.cfg",
    "/ENVARC/Sys/aix_branding.cfg",
    "/ENVARC/Sys/wbmenus_v1.cfg",
    "/ENVARC/Sys/screenmode_v1.prefs",
    "/ENVARC/Sys/printer_legacy.prefs",
    "/ENVARC/Sys/amigaweb_v1.cfg",
    "/ENVARC/Sys/mesa_legacy.cfg",
    "/ENVARC/Sys/x11_legacy.cfg",
    "/ENVARC/Sys/theme_v1.prefs",
    "/ENVARC/Sys/icon_legacy.prefs",
    "/ENVARC/Sys/clipboard_v1.cfg",
    "/ENVARC/Sys/network_legacy.cfg",
    "/ENVARC/GDrive/token_v1.cache",
    "/Prefs/Env-Archive/Sys/aix_version.cfg",
    "/Prefs/Env-Archive/Sys/aix_splash.cfg",
    "/Prefs/Env-Archive/Sys/aix_branding.cfg",
    "/Prefs/Env-Archive/Sys/wbmenus_v1.cfg",
    "/Prefs/Env-Archive/Sys/screenmode_v1.prefs",
    "/Prefs/Env-Archive/Sys/printer_legacy.prefs",
    "/Prefs/Env-Archive/Sys/amigaweb_v1.cfg",
    "/Prefs/Env-Archive/Sys/mesa_legacy.cfg",
    "/Prefs/Env-Archive/Sys/x11_legacy.cfg",
    "/Prefs/Env-Archive/Sys/theme_v1.prefs",
    "/Prefs/Env-Archive/Sys/icon_legacy.prefs",
    "/Prefs/Env-Archive/Sys/clipboard_v1.cfg",
    "/Prefs/Env-Archive/Sys/network_legacy.cfg",
    "/Prefs/Env-Archive/GDrive/token_v1.cache",
    "/S/AiX-Startup.old",
    "/S/Startup-Sequence.bak",
    "/Devs/Monitors/LegacyVGA",
    "/Devs/Monitors/LegacyVGA.info",
    "/Tools/AiXDev",
    "/Tools/AiXDev.info",
    "/Tools/AiXAsm",
    "/Tools/AiXAsm.info",
    "/Tools/BP7IDE",
    "/Tools/BP7IDE.info",
    "/Tools/PyIDE",
    "/Tools/PyIDE.info",
    "/Tools/RustIDE",
    "/Tools/RustIDE.info",
    NULL
};

/* Minimal freestanding helpers */
static void di_zero(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    while (n--) *b++ = 0;
}
static size_t di_slen(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}
static void di_scpy(char *d, const char *s, size_t cap) {
    if (!cap) return;
    size_t i = 0;
    while (s && s[i] && i + 1 < cap) { d[i] = s[i]; i++; }
    d[i] = '\0';
}
static void di_scat(char *d, const char *s, size_t cap) {
    size_t l = di_slen(d);
    if (l + 1 >= cap) return;
    di_scpy(d + l, s, cap - l);
}
static char di_lo(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static int di_scmp_ci(const char *a, const char *b) {
    while (*a && *b) {
        char ca = di_lo(*a++), cb = di_lo(*b++);
        if (ca != cb) return (uint8_t)ca - (uint8_t)cb;
    }
    return (uint8_t)di_lo(*a) - (uint8_t)di_lo(*b);
}
static int di_sncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return (uint8_t)a[i] - (uint8_t)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}
static void di_append_u32(char *d, size_t cap, uint32_t v) {
    char tmp[16];
    int n = 0;
    if (v == 0) tmp[n++] = '0';
    else {
        while (v > 0 && n < 15) { tmp[n++] = (char)('0' + (v % 10U)); v /= 10U; }
    }
    size_t l = di_slen(d);
    while (n > 0 && l + 1 < cap) d[l++] = tmp[--n];
    if (cap) d[l] = '\0';
}
static void di_join_path(char *out, size_t cap, const char *dir, const char *name) {
    size_t dl = di_slen(dir);
    di_scpy(out, dir, cap);
    if (dl == 0 || (dir[dl - 1] != '/')) di_scat(out, "/", cap);
    di_scat(out, name, cap);
}
static void di_progress(disk_progress_cb_t cb, void *user, int pct, const char *msg) {
    if (cb) {
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        cb(pct, msg ? msg : "", user);
    }
}
static const char *di_basename(const char *path) {
    const char *ls = path;
    for (const char *p = path; p && *p; p++) if (*p == '/') ls = p + 1;
    return ls;
}
static int di_is_protected_user_dir(const char *name) {
    return (di_scmp_ci(name, "Work") == 0 ||
            di_scmp_ci(name, "Documents") == 0 ||
            di_scmp_ci(name, "Downloads") == 0 ||
            di_scmp_ci(name, "Projects") == 0 ||
            di_scmp_ci(name, "Home") == 0 ||
            di_scmp_ci(name, ".deldir") == 0);
}

static void di_record_removed(disk_op_result_t *res, const char *path) {
    if (!res) return;
    res->settings_removed++;
    const char *bn = di_basename(path);
    if (res->removed_list[0]) {
        if (di_slen(res->removed_list) + di_slen(bn) + 3 < sizeof(res->removed_list)) {
            di_scat(res->removed_list, ", ", sizeof(res->removed_list));
            di_scat(res->removed_list, bn, sizeof(res->removed_list));
        }
    } else {
        di_scpy(res->removed_list, bn, sizeof(res->removed_list));
    }
}

const char *disk_scheme_name(int scheme) {
    switch (scheme) {
        case PART_SCHEME_GPT:  return "GPT";
        case PART_SCHEME_MBR:  return "MBR";
        case PART_SCHEME_RDB:  return "RDB";
        default:               return "RAW";
    }
}

int disk_find_esp_partition(const part_table_t *pt, int exclude_idx) {
    if (!pt) return -1;
    for (int i = 0; i < pt->count; i++) {
        if (i == exclude_idx) continue;
        if (pt->entries[i].role == PART_ROLE_ESP) return i;
    }
    for (int i = 0; i < pt->count; i++) {
        if (i == exclude_idx) continue;
        if (pt->entries[i].mbr_type == 0xEF || di_scmp_ci(pt->entries[i].name, "ESP") == 0) return i;
    }
    return -1;
}

static uint64_t di_rdb_cyl_blks(uint64_t total_secs) {
    return (total_secs >= 4096ULL) ? (16ULL * 63ULL) : 64ULL;
}

static uint64_t di_align_up(uint64_t v, uint64_t a) {
    if (a <= 1) return v;
    uint64_t r = v % a;
    return r ? (v + (a - r)) : v;
}

static uint64_t di_first_usable_lba(const part_table_t *pt) {
    if (pt->scheme == PART_SCHEME_RDB) {
        uint64_t cb = di_rdb_cyl_blks(pt->disk_sectors);
        return cb * 2ULL; /* Reserve cyl 0..1 for RDSK/PART blocks */
    }
    if (pt->disk_sectors >= 8192ULL) return 2048ULL;
    return (pt->scheme == PART_SCHEME_GPT) ? 64ULL : 64ULL;
}

static uint64_t di_last_usable_lba(const part_table_t *pt) {
    uint64_t reserve = (pt->scheme == PART_SCHEME_GPT) ? 64ULL : 1ULL;
    if (pt->disk_sectors <= reserve) return 0;
    return pt->disk_sectors - reserve;
}

/* ==================== Inspection & Partition Table Editing ==================== */

int disk_inspect(fs_bdev_t *disk, part_table_t *pt, disk_part_info_t *infos, int max_infos) {
    if (!disk || !pt) return -1;
    di_zero(pt, sizeof(*pt));
    if (part_read(disk, pt) != 0) return -1;
    if (!infos || max_infos <= 0) return 0;

    int lim = pt->count < max_infos ? pt->count : max_infos;
    for (int i = 0; i < lim; i++) {
        disk_part_info_t *inf = &infos[i];
        di_zero(inf, sizeof(*inf));
        inf->entry = pt->entries[i];
        inf->detected_fs = FS_TYPE_UNKNOWN;
        di_scpy(inf->vol_label, pt->entries[i].name, sizeof(inf->vol_label));
        uint32_t ss = disk->sector_size ? disk->sector_size : 512U;
        inf->total_bytes = pt->entries[i].num_sectors * (uint64_t)ss;
        if (pt->entries[i].num_sectors == 0) continue;

        fs_bdev_t pbd = *disk;
        pbd.part_lba = pt->entries[i].start_lba;
        pbd.total_sectors = pt->entries[i].num_sectors;
        const fs_driver_t *drv = fs_probe_bdev(&pbd);
        if (drv) {
            inf->detected_fs = drv->fs_type;
            fs_mount_t *m = NULL;
            if (drv->mount && drv->mount(&pbd, &m) == 0 && m) {
                if (m->fs_type != FS_TYPE_UNKNOWN) inf->detected_fs = m->fs_type;
                if (m->label[0]) di_scpy(inf->vol_label, m->label, sizeof(inf->vol_label));
                if (drv->statfs) {
                    uint64_t tb = 0, fb = 0;
                    char lbl[36]; di_zero(lbl, sizeof(lbl));
                    if (drv->statfs(m, &tb, &fb, lbl) == 0) {
                        if (tb) inf->total_bytes = tb;
                        inf->free_bytes = fb;
                        if (lbl[0]) di_scpy(inf->vol_label, lbl, sizeof(inf->vol_label));
                    }
                }
                if (drv->unmount) drv->unmount(m);
            }
        }
    }
    return lim;
}

int disk_table_init(part_table_t *pt, uint64_t total_sectors, uint32_t sector_size, int scheme) {
    if (!pt) return -1;
    if (scheme != PART_SCHEME_GPT && scheme != PART_SCHEME_MBR && scheme != PART_SCHEME_RDB) return -1;
    di_zero(pt, sizeof(*pt));
    pt->scheme = scheme;
    pt->count = 0;
    pt->disk_sectors = total_sectors;
    pt->sector_size = sector_size ? sector_size : 512U;
    return 0;
}

int disk_table_add_partition(part_table_t *pt, const char *name, uint64_t size_sectors,
                             int fs_type, int role_override, int bootable) {
    if (!pt || pt->count >= PART_MAX_ENTRIES) return -1;
    if (pt->scheme == PART_SCHEME_MBR && pt->count >= 4) return -1;
    if (pt->scheme == PART_SCHEME_RDB && pt->count >= 16) return -1;
    if (pt->scheme == PART_SCHEME_NONE) pt->scheme = PART_SCHEME_GPT;

    uint64_t align = (pt->scheme == PART_SCHEME_RDB) ? di_rdb_cyl_blks(pt->disk_sectors)
                     : (pt->disk_sectors >= 8192ULL ? 2048ULL : 64ULL);
    uint64_t lo = di_first_usable_lba(pt);
    uint64_t hi = di_last_usable_lba(pt);
    if (hi <= lo) return -1;

    /* Find first free gap >= min_sz after sorting occupied ranges */
    uint64_t s_start[PART_MAX_ENTRIES], s_end[PART_MAX_ENTRIES];
    int n = pt->count;
    for (int i = 0; i < n; i++) {
        s_start[i] = pt->entries[i].start_lba;
        s_end[i] = pt->entries[i].start_lba + pt->entries[i].num_sectors;
    }
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) {
            if (s_start[j] < s_start[i]) {
                uint64_t ts = s_start[i]; s_start[i] = s_start[j]; s_start[j] = ts;
                uint64_t te = s_end[i];   s_end[i] = s_end[j];     s_end[j] = te;
            }
        }
    }

    uint64_t best_s = 0, best_len = 0;
    uint64_t cursor = lo;
    uint64_t min_sz = (size_sectors > 0) ? size_sectors : align;
    for (int i = 0; i <= n; i++) {
        uint64_t gap_end = (i < n) ? s_start[i] : hi;
        uint64_t a_cur = di_align_up(cursor, align);
        if (gap_end > a_cur) {
            uint64_t avail = gap_end - a_cur;
            if (size_sectors > 0 && avail >= size_sectors) {
                best_s = a_cur;
                best_len = size_sectors;
                break;
            }
            if (avail > best_len) {
                best_s = a_cur;
                best_len = avail;
            }
        }
        if (i < n && s_end[i] > cursor) cursor = s_end[i];
    }
    if (best_len == 0 || (size_sectors > 0 && best_len < min_sz)) return -1;
    if (pt->scheme == PART_SCHEME_RDB) {
        uint64_t cb = di_rdb_cyl_blks(pt->disk_sectors);
        best_len = (best_len / cb) * cb;
        if (best_len == 0) return -1;
    }

    part_entry_t *e = &pt->entries[pt->count++];
    di_zero(e, sizeof(*e));
    di_scpy(e->name, (name && name[0]) ? name : "Part", sizeof(e->name));
    e->start_lba = best_s;
    e->num_sectors = best_len;
    part_fill_entry_defaults(e, fs_type, role_override);
    e->bootable = bootable ? 1 : 0;
    return pt->count - 1;
}

int disk_table_delete_partition(part_table_t *pt, int idx) {
    if (!pt || idx < 0 || idx >= pt->count) return -1;
    for (int i = idx; i < pt->count - 1; i++) {
        pt->entries[i] = pt->entries[i + 1];
    }
    di_zero(&pt->entries[pt->count - 1], sizeof(part_entry_t));
    pt->count--;
    return 0;
}

int disk_table_toggle_bootable(part_table_t *pt, int idx) {
    if (!pt || idx < 0 || idx >= pt->count) return -1;
    pt->entries[idx].bootable = pt->entries[idx].bootable ? 0 : 1;
    return pt->entries[idx].bootable;
}

/* ==================== Format & Check ==================== */

int disk_format_partition(fs_bdev_t *disk, const part_entry_t *pe, int fs_type, const char *label) {
    if (!disk || !pe || pe->num_sectors == 0) return -1;
    const char *fsname = fs_name_from_type(fs_type);
    const fs_driver_t *drv = fs_find_driver_by_name(fsname);
    if (!drv || !drv->format) return -1;

    fs_bdev_t pbd = *disk;
    pbd.part_lba = pe->start_lba;
    pbd.total_sectors = pe->num_sectors;
    const char *lbl = (label && label[0]) ? label : (pe->name[0] ? pe->name : "AmigaVol");
    if (drv->format(&pbd, lbl, fs_type) != 0) return -1;
    if (disk->flush) disk->flush(disk);
    if (!fs_probe_bdev(&pbd)) return -1;
    return 0;
}

int disk_check_partition(fs_bdev_t *disk, const part_entry_t *pe, int *out_fs_type) {
    if (out_fs_type) *out_fs_type = FS_TYPE_UNKNOWN;
    if (!disk || !pe || pe->num_sectors == 0) return -1;
    fs_bdev_t pbd = *disk;
    pbd.part_lba = pe->start_lba;
    pbd.total_sectors = pe->num_sectors;
    const fs_driver_t *drv = fs_probe_bdev(&pbd);
    if (!drv) return -1;
    if (out_fs_type) *out_fs_type = drv->fs_type;
    if (drv->check) return drv->check(&pbd);
    return 0;
}

/* ==================== Partition & Format for Install ==================== */

int disk_prep_for_install(fs_bdev_t *disk, int scheme, uint32_t esp_mb,
                          const char *sys_label, part_table_t *out_pt,
                          disk_progress_cb_t cb, void *user) {
    if (!disk || disk->total_sectors < 4096ULL) return -1;
    if (scheme != PART_SCHEME_GPT && scheme != PART_SCHEME_MBR && scheme != PART_SCHEME_RDB) {
        scheme = PART_SCHEME_GPT;
    }
    const char *slbl = (sys_label && sys_label[0]) ? sys_label : "AmigaSys";
    part_table_t pt;
    if (disk_table_init(&pt, disk->total_sectors, disk->sector_size, scheme) != 0) return -1;

    di_progress(cb, user, 10, "Creating partition table...");
    if (scheme == PART_SCHEME_RDB) {
        if (disk_table_add_partition(&pt, "DH0", 0, FS_TYPE_PFS3, PART_ROLE_SYS, 1) < 0) return -1;
        if (part_write(disk, &pt) != 0) return -1;
        di_progress(cb, user, 40, "Formatting bootable PFS3 partition...");
        if (disk_format_partition(disk, &pt.entries[0], FS_TYPE_PFS3, slbl) != 0) return -1;
    } else {
        uint64_t disk_mb = (disk->total_sectors * (uint64_t)(disk->sector_size ? disk->sector_size : 512U)) / (1024ULL * 1024ULL);
        uint32_t e_mb = esp_mb ? esp_mb : 64U;
        if (disk_mb < 96ULL) {
            e_mb = (uint32_t)(disk_mb / 4ULL);
            if (e_mb < 2U) e_mb = 2U;
        }
        uint64_t esp_secs = (uint64_t)e_mb * 2048ULL;
        if (esp_secs >= disk->total_sectors / 2ULL) esp_secs = disk->total_sectors / 3ULL;

        if (disk_table_add_partition(&pt, "ESP", esp_secs, FS_TYPE_FAT32, PART_ROLE_ESP, 0) < 0) return -1;
        if (disk_table_add_partition(&pt, slbl, 0, FS_TYPE_PFS3, PART_ROLE_SYS, 1) < 0) return -1;
        if (part_write(disk, &pt) != 0) return -1;

        di_progress(cb, user, 35, "Formatting EFI System Partition (FAT32)...");
        if (disk_format_partition(disk, &pt.entries[0], FS_TYPE_FAT32, "ESP") != 0) return -1;

        di_progress(cb, user, 70, "Formatting bootable PFS3 system partition...");
        if (disk_format_partition(disk, &pt.entries[1], FS_TYPE_PFS3, slbl) != 0) return -1;
    }
    if (disk->flush) disk->flush(disk);
    if (out_pt) *out_pt = pt;
    di_progress(cb, user, 100, "Partition & format for install complete.");
    return 0;
}

/* ==================== VFS File/Tree Copy Helpers ==================== */

static int di_ensure_dir(fs_mount_t *m, const char *path) {
    if (!m || !m->drv || !m->drv->mkdir) return -1;
    fs_stat_t st;
    if (m->drv->stat && m->drv->stat(m, path, &st) == 0) {
        return (st.mode & FS_MODE_IFDIR) ? 0 : -1;
    }
    /* Create parent components if missing */
    char tmp[256];
    di_scpy(tmp, path, sizeof(tmp));
    for (size_t i = 1; tmp[i]; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (!m->drv->stat || m->drv->stat(m, tmp, &st) != 0) {
                (void)m->drv->mkdir(m, tmp, 0755U);
            }
            tmp[i] = '/';
        }
    }
    return m->drv->mkdir(m, path, 0755U);
}

static int di_write_small_file(fs_mount_t *m, const char *path, const char *text) {
    if (!m || !m->drv || !m->drv->write_file) return -1;
    uint32_t len = (uint32_t)di_slen(text);
    if (m->drv->create) (void)m->drv->create(m, path, 0644U);
    if (m->drv->truncate) (void)m->drv->truncate(m, path, 0);
    uint32_t wr = 0;
    return m->drv->write_file(m, path, 0, text, len, &wr);
}

static int di_stamp_version(fs_mount_t *dst) {
    (void)di_ensure_dir(dst, "/S");
    (void)di_ensure_dir(dst, "/ENVARC");
    (void)di_ensure_dir(dst, "/ENVARC/Sys");
    int rc1 = di_write_small_file(dst, AMIX64_SYS_VERSION_FILE, AMIX64_SYS_VERSION "\n");
    int rc2 = di_write_small_file(dst, AMIX64_SYS_VER_CFG_FILE, "version=0.7.4\nname=AmI x64\n");
    return (rc1 == 0 && rc2 == 0) ? 0 : -1;
}

static int di_copy_file(fs_mount_t *src, const char *sp, const fs_stat_t *sst,
                        fs_mount_t *dst, const char *dp, int whole_file_write,
                        uint8_t *io_buf, uint32_t io_cap) {
    if (!src->drv->read_file || !dst->drv->write_file) return -1;
    uint64_t fsz = sst->size;

    if (whole_file_write) {
        /* Required for FAT32 where write_file replaces the entire file in one call */
        uint8_t *full = NULL;
        uint32_t alloc_sz = (uint32_t)(fsz ? fsz : 1ULL);
        if (fsz > 8ULL * 1024ULL * 1024ULL) return -1;
        full = (uint8_t *)DI_ALLOC(alloc_sz);
        if (!full) return -1;
        uint64_t off = 0;
        while (off < fsz) {
            uint32_t ch = (uint32_t)((fsz - off > io_cap) ? io_cap : (fsz - off));
            uint32_t rd = 0;
            if (src->drv->read_file(src, sp, off, full + off, ch, &rd) != 0 || rd == 0) break;
            off += rd;
        }
        if (dst->drv->create) (void)dst->drv->create(dst, dp, sst->mode ? sst->mode : 0644U);
        uint32_t wr = 0;
        int rc = dst->drv->write_file(dst, dp, 0, full, (uint32_t)off, &wr);
        DI_FREE(full);
        return (rc == 0 && wr == (uint32_t)off) ? 0 : -1;
    }

    if (dst->drv->create) {
        if (dst->drv->create(dst, dp, sst->mode ? sst->mode : 0644U) != 0) return -1;
    }
    if (dst->drv->truncate) (void)dst->drv->truncate(dst, dp, 0);

    uint64_t off = 0;
    while (off < fsz) {
        uint32_t ch = (uint32_t)((fsz - off > io_cap) ? io_cap : (fsz - off));
        uint32_t rd = 0, wr = 0;
        if (src->drv->read_file(src, sp, off, io_buf, ch, &rd) != 0 || rd == 0) return -1;
        if (dst->drv->write_file(dst, dp, off, io_buf, rd, &wr) != 0 || wr != rd) return -1;
        off += rd;
    }
    if (dst->drv->chmod && sst->mode) (void)dst->drv->chmod(dst, dp, sst->mode & 07777U);
    if (dst->drv->set_prot && sst->amiga_prot) (void)dst->drv->set_prot(dst, dp, sst->amiga_prot);
    if (dst->drv->set_mtime && sst->mtime) (void)dst->drv->set_mtime(dst, dp, sst->mtime);
    if (dst->drv->set_comment && sst->comment[0]) (void)dst->drv->set_comment(dst, dp, sst->comment);
    return 0;
}

typedef struct {
    fs_mount_t        *src;
    fs_mount_t        *dst;
    disk_op_result_t  *res;
    uint8_t           *io_buf;
    uint32_t           io_cap;
    int                upgrade_mode;   /* 1 = only copy missing/newer/different-size, protect User-Startup */
    int                whole_file_wr;  /* 1 = FAT32 ESP mode */
    int                stop_on_full;
    int                full_hit;
} di_copy_ctx_t;

static int di_copy_dir_rec(di_copy_ctx_t *cx, const char *sdir, const char *ddir, int depth) {
    if (depth > 16 || cx->full_hit) return 0;
    if (!cx->src->drv->readdir) return -1;

    const int MAX_E = 384;
    fs_dirent_t *ents = (fs_dirent_t *)DI_ALLOC((size_t)MAX_E * sizeof(fs_dirent_t));
    if (!ents) return -1;
    int n = cx->src->drv->readdir(cx->src, sdir, ents, MAX_E);
    if (n <= 0) { DI_FREE(ents); return 0; }

    if (di_ensure_dir(cx->dst, ddir) == 0 && cx->res) cx->res->dirs_created++;

    char *sp = (char *)DI_ALLOC(256);
    char *dp = (char *)DI_ALLOC(256);
    if (!sp || !dp) {
        if (sp) DI_FREE(sp);
        if (dp) DI_FREE(dp);
        DI_FREE(ents);
        return -1;
    }

    for (int i = 0; i < n && !cx->full_hit; i++) {
        const char *nm = ents[i].name;
        if (!nm[0] || (nm[0] == '.' && (nm[1] == '\0' || (nm[1] == '.' && nm[2] == '\0')))) continue;
        if (depth == 0 && di_is_protected_user_dir(nm) && cx->upgrade_mode) continue;
        if (di_scmp_ci(nm, ".deldir") == 0) continue;

        di_join_path(sp, 256, sdir, nm);
        di_join_path(dp, 256, ddir, nm);

        if (ents[i].is_symlink && cx->src->drv->readlink && cx->dst->drv->symlink) {
            char tgt[192]; di_zero(tgt, sizeof(tgt));
            if (cx->src->drv->readlink(cx->src, sp, tgt, sizeof(tgt)) == 0 && tgt[0]) {
                if (cx->upgrade_mode && cx->dst->drv->lstat) {
                    fs_stat_t dst_st;
                    if (cx->dst->drv->lstat(cx->dst, dp, &dst_st) == 0) {
                        if (cx->res) cx->res->files_skipped++;
                        continue;
                    }
                }
                if (cx->dst->drv->symlink(cx->dst, tgt, dp) == 0 && cx->res) cx->res->symlinks_copied++;
            }
            continue;
        }

        if (ents[i].is_dir) {
            (void)di_copy_dir_rec(cx, sp, dp, depth + 1);
            continue;
        }

        fs_stat_t sst; di_zero(&sst, sizeof(sst));
        if (cx->src->drv->stat && cx->src->drv->stat(cx->src, sp, &sst) != 0) continue;
        if (!sst.size && ents[i].size) sst.size = ents[i].size;

        if (cx->upgrade_mode) {
            /* Never clobber an existing S/User-Startup during in-place upgrade */
            if (di_scmp_ci(dp, "/S/User-Startup") == 0 && cx->dst->drv->stat) {
                fs_stat_t dst_st;
                if (cx->dst->drv->stat(cx->dst, dp, &dst_st) == 0) {
                    if (cx->res) cx->res->files_skipped++;
                    continue;
                }
            }
            if (cx->dst->drv->stat) {
                fs_stat_t dst_st;
                if (cx->dst->drv->stat(cx->dst, dp, &dst_st) == 0) {
                    int newer = (sst.mtime > dst_st.mtime);
                    int diff_sz = (sst.size != dst_st.size);
                    if (!newer && !diff_sz) {
                        if (cx->res) cx->res->files_skipped++;
                        continue;
                    }
                }
            }
        }

        if (di_copy_file(cx->src, sp, &sst, cx->dst, dp, cx->whole_file_wr, cx->io_buf, cx->io_cap) == 0) {
            if (cx->res) cx->res->files_copied++;
        } else if (cx->stop_on_full) {
            cx->full_hit = 1;
            break;
        }
    }

    DI_FREE(sp);
    DI_FREE(dp);
    DI_FREE(ents);
    return 0;
}

static int di_sync_esp(fs_bdev_t *src_esp, fs_bdev_t *dst_esp, int allow_raw_clone,
                       disk_op_result_t *res, disk_progress_cb_t cb, void *user) {
    if (!src_esp || !dst_esp) return 0;

    if (allow_raw_clone && src_esp->total_sectors == dst_esp->total_sectors && src_esp->total_sectors > 0) {
        const uint32_t CH = 64; /* 32 KiB */
        uint8_t *buf = (uint8_t *)DI_ALLOC(CH * 512U);
        if (!buf) return -1;
        uint64_t total = src_esp->total_sectors;
        for (uint64_t off = 0; off < total; off += CH) {
            uint32_t n = (uint32_t)((total - off > CH) ? CH : (total - off));
            if (src_esp->read(src_esp, src_esp->part_lba + off, n, buf) != 0 ||
                dst_esp->write(dst_esp, dst_esp->part_lba + off, n, buf) != 0) {
                DI_FREE(buf);
                return -1;
            }
            if ((off & 8191ULL) == 0 || off + n == total) {
                int p = 15 + (int)(((off + n) * 20ULL) / total);
                di_progress(cb, user, p, "Cloning UEFI ESP bootloader...");
            }
        }
        DI_FREE(buf);
        if (dst_esp->flush) dst_esp->flush(dst_esp);
        if (res) res->esp_files_updated += 4;
        return 0;
    }

    /* File-level sync (works across different ESP sizes & upgrades) */
    fs_mount_t *sm = NULL, *dm = NULL;
    if (g_fat_driver.mount(src_esp, &sm) != 0 || !sm) return -1;
    if (g_fat_driver.mount(dst_esp, &dm) != 0 || !dm) {
        g_fat_driver.unmount(sm);
        return -1;
    }
    uint8_t *io = (uint8_t *)DI_ALLOC(32768U);
    if (!io) {
        g_fat_driver.unmount(dm);
        g_fat_driver.unmount(sm);
        return -1;
    }

    static const char *const esp_dirs[] = { "/EFI", "/EFI/BOOT", "/boot", "/boot/kmods", NULL };
    for (int i = 0; esp_dirs[i]; i++) (void)di_ensure_dir(dm, esp_dirs[i]);

    disk_op_result_t tmp_res; di_zero(&tmp_res, sizeof(tmp_res));
    di_copy_ctx_t cx; di_zero(&cx, sizeof(cx));
    cx.src = sm; cx.dst = dm; cx.res = &tmp_res;
    cx.io_buf = io; cx.io_cap = 32768U;
    cx.upgrade_mode = 0; cx.whole_file_wr = 1;

    static const char *const esp_files[] = {
        "/EFI/BOOT/BOOTX64.EFI",
        "/boot/ukernel.elf",
        "/boot/kickstart31.rom",
        "/boot/kickstart31_ext.rom",
        "/startup.nsh",
        NULL
    };
    for (int i = 0; esp_files[i]; i++) {
        fs_stat_t st; di_zero(&st, sizeof(st));
        if (sm->drv->stat && sm->drv->stat(sm, esp_files[i], &st) == 0 && (st.mode & FS_MODE_IFREG)) {
            if (di_copy_file(sm, esp_files[i], &st, dm, esp_files[i], 1, io, 32768U) == 0) {
                tmp_res.files_copied++;
            }
        }
    }
    /* Copy any .kmod files inside /boot/kmods */
    (void)di_copy_dir_rec(&cx, "/boot/kmods", "/boot/kmods", 0);

    DI_FREE(io);
    g_fat_driver.unmount(dm);
    g_fat_driver.unmount(sm);
    if (dst_esp->flush) dst_esp->flush(dst_esp);
    if (res) res->esp_files_updated += tmp_res.files_copied;
    return 0;
}

static uint64_t di_pfs3_used_bytes_and_range(fs_bdev_t *bd, uint64_t *out_opt_secs) {
    uint8_t sec[512];
    if (out_opt_secs) *out_opt_secs = bd->total_sectors;
    if (bd->read(bd, bd->part_lba + 2, 1, sec) != 0) return 0;
    if (fs_rd32be(sec) != 0x50465303U) return 0;
    uint32_t bmp_lba  = fs_rd32be(sec + 28);
    uint32_t bmp_secs = fs_rd32be(sec + 32);
    uint32_t data_lba = fs_rd32be(sec + 36);
    uint32_t total_cl = fs_rd32be(sec + 40);
    uint32_t free_cl  = fs_rd32be(sec + 44);
    uint32_t used_cl  = (total_cl >= free_cl) ? (total_cl - free_cl) : 0;

    if (out_opt_secs) {
        uint32_t max_used = 0;
        int any_used = 0;
        for (uint32_t bs = 0; bs < bmp_secs; bs++) {
            if (bd->read(bd, bd->part_lba + bmp_lba + bs, 1, sec) != 0) break;
            for (uint32_t bi = 0; bi < 512; bi++) {
                uint8_t v = sec[bi];
                if (!v) continue;
                uint32_t cl_base = (bs * 512U + bi) * 8U;
                for (int bit = 7; bit >= 0; bit--) {
                    if (v & (1U << bit)) {
                        uint32_t cl = cl_base + (uint32_t)bit;
                        if (cl < total_cl && (!any_used || cl > max_used)) {
                            max_used = cl;
                            any_used = 1;
                        }
                        break;
                    }
                }
            }
        }
        uint64_t opt = (uint64_t)data_lba + (any_used ? ((uint64_t)(max_used + 1U) * 8ULL) : 8ULL);
        if (opt < bd->total_sectors) *out_opt_secs = opt;
    }
    return (uint64_t)used_cl * 4096ULL;
}

static int di_install_sys_payload(fs_bdev_t *src_sys, fs_bdev_t *dst_sys, const char *sys_label,
                                  disk_op_result_t *res, disk_progress_cb_t cb, void *user) {
    const char *slbl = (sys_label && sys_label[0]) ? sys_label : "AmigaSys";
    const fs_driver_t *sdrv = fs_probe_bdev(src_sys);
    if (!sdrv) return -1;

    uint64_t opt_secs = src_sys->total_sectors;
    uint64_t used_bytes = (sdrv->fs_type == FS_TYPE_PFS3)
                          ? di_pfs3_used_bytes_and_range(src_sys, &opt_secs) : 0;

    /* Fast PFS3 extent-range clone for large live images (>64 MiB used) when target fits */
    if (sdrv->fs_type == FS_TYPE_PFS3 && used_bytes > 64ULL * 1024ULL * 1024ULL &&
        dst_sys->total_sectors >= src_sys->total_sectors) {
        const uint32_t CH = 64; /* 32 KiB */
        uint8_t *buf = (uint8_t *)DI_ALLOC(CH * 512U);
        if (!buf) return -1;
        uint64_t to_copy = opt_secs;
        if (to_copy > dst_sys->total_sectors) to_copy = dst_sys->total_sectors;
        for (uint64_t off = 0; off < to_copy; off += CH) {
            uint32_t n = (uint32_t)((to_copy - off > CH) ? CH : (to_copy - off));
            if (src_sys->read(src_sys, src_sys->part_lba + off, n, buf) != 0 ||
                dst_sys->write(dst_sys, dst_sys->part_lba + off, n, buf) != 0) {
                DI_FREE(buf);
                return -1;
            }
            if ((off & 16383ULL) == 0 || off + n == to_copy) {
                int p = 38 + (int)(((off + n) * 52ULL) / (to_copy ? to_copy : 1ULL));
                di_progress(cb, user, p, "Installing AmI x64 system (PFS3)...");
            }
        }
        DI_FREE(buf);
        if (dst_sys->flush) dst_sys->flush(dst_sys);

        fs_mount_t *dm = NULL;
        if (g_pfs3_driver.mount(dst_sys, &dm) == 0 && dm) {
            (void)pfs3_set_volume_label(dm, slbl);
            (void)di_stamp_version(dm);
            g_pfs3_driver.unmount(dm);
        }
        if (res) {
            res->files_copied = (uint32_t)(used_bytes / 4096ULL);
            di_scpy(res->new_version, AMIX64_SYS_VERSION, sizeof(res->new_version));
        }
        di_progress(cb, user, 96, "Verifying PFS3 filesystem...");
        if (g_pfs3_driver.check && g_pfs3_driver.check(dst_sys) != 0) return -1;
        return 0;
    }

    /* File-level recursive install (handles compact targets & host tests cleanly) */
    if (!fs_probe_bdev(dst_sys)) {
        if (g_pfs3_driver.format(dst_sys, slbl, FS_TYPE_PFS3) != 0) return -1;
    }
    fs_mount_t *sm = NULL, *dm = NULL;
    if (sdrv->mount(src_sys, &sm) != 0 || !sm) return -1;
    if (g_pfs3_driver.mount(dst_sys, &dm) != 0 || !dm) {
        sdrv->unmount(sm);
        return -1;
    }
    if (dm->drv->set_defer_flush) dm->drv->set_defer_flush(dm, 1);

    uint8_t *io = (uint8_t *)DI_ALLOC(65536U);
    if (!io) {
        if (dm->drv->set_defer_flush) dm->drv->set_defer_flush(dm, 0);
        g_pfs3_driver.unmount(dm);
        sdrv->unmount(sm);
        return -1;
    }

    di_copy_ctx_t cx; di_zero(&cx, sizeof(cx));
    cx.src = sm; cx.dst = dm; cx.res = res;
    cx.io_buf = io; cx.io_cap = 65536U;
    cx.upgrade_mode = 0; cx.whole_file_wr = 0; cx.stop_on_full = 1;

    /* Copy core system directories first so even smaller disks remain bootable */
    int n_core = 0;
    while (g_sys_core_dirs[n_core]) n_core++;
    for (int i = 0; i < n_core && !cx.full_hit; i++) {
        char path[64];
        di_scpy(path, "/", sizeof(path));
        di_scat(path, g_sys_core_dirs[i], sizeof(path));
        fs_stat_t st;
        if (sm->drv->stat && sm->drv->stat(sm, path, &st) == 0 && (st.mode & FS_MODE_IFDIR)) {
            int p = 38 + (i * 42) / (n_core ? n_core : 1);
            di_progress(cb, user, p, "Copying AmI x64 system directories...");
            (void)di_copy_dir_rec(&cx, path, path, 0);
        }
    }
    /* Copy root-level files (e.g. Disk.info, README.md) */
    if (!cx.full_hit && sm->drv->readdir) {
        fs_dirent_t *roots = (fs_dirent_t *)DI_ALLOC(128U * sizeof(fs_dirent_t));
        if (roots) {
            int rn = sm->drv->readdir(sm, "/", roots, 128);
            for (int i = 0; i < rn && !cx.full_hit; i++) {
                if (roots[i].is_dir || roots[i].is_symlink || !roots[i].name[0]) continue;
                char p[160];
                di_join_path(p, sizeof(p), "/", roots[i].name);
                fs_stat_t st; di_zero(&st, sizeof(st));
                if (sm->drv->stat && sm->drv->stat(sm, p, &st) == 0) {
                    if (di_copy_file(sm, p, &st, dm, p, 0, io, 65536U) == 0 && res) res->files_copied++;
                }
            }
            DI_FREE(roots);
        }
    }
    /* Copy optional extra directories if space remains */
    for (int i = 0; g_sys_extra_dirs[i] && !cx.full_hit; i++) {
        char path[64];
        di_scpy(path, "/", sizeof(path));
        di_scat(path, g_sys_extra_dirs[i], sizeof(path));
        fs_stat_t st;
        if (sm->drv->stat && sm->drv->stat(sm, path, &st) == 0 && (st.mode & FS_MODE_IFDIR)) {
            di_progress(cb, user, 84 + i * 3, "Copying extras & documentation...");
            (void)di_copy_dir_rec(&cx, path, path, 0);
        }
    }

    (void)di_stamp_version(dm);
    if (res) di_scpy(res->new_version, AMIX64_SYS_VERSION, sizeof(res->new_version));

    DI_FREE(io);
    if (dm->drv->set_defer_flush) dm->drv->set_defer_flush(dm, 0);
    g_pfs3_driver.unmount(dm);
    sdrv->unmount(sm);
    if (dst_sys->flush) dst_sys->flush(dst_sys);
    return 0;
}

/* ==================== Whole Drive & Partition Install APIs ==================== */

int disk_install_whole_drive(fs_bdev_t *src_esp_opt, fs_bdev_t *src_sys, fs_bdev_t *dst_disk,
                             int scheme, const char *sys_label,
                             disk_op_result_t *res, disk_progress_cb_t cb, void *user) {
    if (res) di_zero(res, sizeof(*res));
    if (!src_sys || !dst_disk) { if (res) res->rc = -1; return -1; }
    if (scheme != PART_SCHEME_GPT && scheme != PART_SCHEME_MBR && scheme != PART_SCHEME_RDB) {
        scheme = PART_SCHEME_GPT;
    }
    const char *slbl = (sys_label && sys_label[0]) ? sys_label : "AmigaSys";
    part_table_t pt;
    uint32_t esp_mb = 64U;
    if (src_esp_opt && src_esp_opt->total_sectors >= 4096ULL) {
        esp_mb = (uint32_t)(src_esp_opt->total_sectors / 2048ULL);
    }
    if (disk_prep_for_install(dst_disk, scheme, esp_mb, slbl, &pt, cb, user) != 0) {
        if (res) { res->rc = -1; di_scpy(res->summary, "Failed to partition/format target drive.", sizeof(res->summary)); }
        return -1;
    }

    int sys_idx = (scheme == PART_SCHEME_RDB) ? 0 : 1;
    if (scheme != PART_SCHEME_RDB && src_esp_opt) {
        fs_bdev_t dst_esp = *dst_disk;
        dst_esp.part_lba = pt.entries[0].start_lba;
        dst_esp.total_sectors = pt.entries[0].num_sectors;
        if (di_sync_esp(src_esp_opt, &dst_esp, 1, res, cb, user) != 0) {
            if (res) { res->rc = -2; di_scpy(res->summary, "Failed to install UEFI ESP boot files.", sizeof(res->summary)); }
            return -2;
        }
    }

    fs_bdev_t dst_sys = *dst_disk;
    dst_sys.part_lba = pt.entries[sys_idx].start_lba;
    dst_sys.total_sectors = pt.entries[sys_idx].num_sectors;
    if (di_install_sys_payload(src_sys, &dst_sys, slbl, res, cb, user) != 0) {
        if (res) { res->rc = -3; di_scpy(res->summary, "Failed to install AmI x64 system to PFS3.", sizeof(res->summary)); }
        return -3;
    }

    if (res) {
        res->rc = 0;
        di_scpy(res->summary, "Whole-drive bootable AmI x64 install complete (PFS3).", sizeof(res->summary));
    }
    di_progress(cb, user, 100, "Install complete!");
    return 0;
}

int disk_install_to_partition(fs_bdev_t *src_esp_opt, fs_bdev_t *src_sys, fs_bdev_t *dst_disk,
                              int part_idx, int do_format_pfs3, int sync_esp,
                              const char *sys_label,
                              disk_op_result_t *res, disk_progress_cb_t cb, void *user) {
    if (res) di_zero(res, sizeof(*res));
    if (!src_sys || !dst_disk) { if (res) res->rc = -1; return -1; }
    part_table_t pt;
    if (part_read(dst_disk, &pt) != 0 || part_idx < 0 || part_idx >= pt.count) {
        if (res) { res->rc = -1; di_scpy(res->summary, "Invalid target partition index.", sizeof(res->summary)); }
        return -1;
    }

    const char *slbl = (sys_label && sys_label[0]) ? sys_label : (pt.entries[part_idx].name[0] ? pt.entries[part_idx].name : "AmigaSys");

    /* Mark target partition bootable & AmigaSys PFS3 */
    part_entry_t *pe = &pt.entries[part_idx];
    int changed = (!pe->bootable || pe->role != PART_ROLE_SYS || pe->dos_type != 0x50465303U);
    if (changed) {
        part_fill_entry_defaults(pe, FS_TYPE_PFS3, PART_ROLE_SYS);
        pe->bootable = 1;
        if (part_write(dst_disk, &pt) != 0) {
            if (res) { res->rc = -1; di_scpy(res->summary, "Failed to update partition bootable flag.", sizeof(res->summary)); }
            return -1;
        }
    }

    fs_bdev_t dst_sys = *dst_disk;
    dst_sys.part_lba = pe->start_lba;
    dst_sys.total_sectors = pe->num_sectors;
    const fs_driver_t *cur_drv = fs_probe_bdev(&dst_sys);
    if (do_format_pfs3 || !cur_drv || cur_drv->fs_type != FS_TYPE_PFS3) {
        di_progress(cb, user, 12, "Formatting target partition as PFS3...");
        if (disk_format_partition(dst_disk, pe, FS_TYPE_PFS3, slbl) != 0) {
            if (res) { res->rc = -2; di_scpy(res->summary, "Failed to format target partition as PFS3.", sizeof(res->summary)); }
            return -2;
        }
    }

    if (sync_esp && src_esp_opt) {
        int esp_idx = disk_find_esp_partition(&pt, part_idx);
        if (esp_idx >= 0) {
            fs_bdev_t dst_esp = *dst_disk;
            dst_esp.part_lba = pt.entries[esp_idx].start_lba;
            dst_esp.total_sectors = pt.entries[esp_idx].num_sectors;
            di_progress(cb, user, 22, "Syncing UEFI ESP boot files...");
            (void)di_sync_esp(src_esp_opt, &dst_esp, 0, res, cb, user);
        }
    }

    if (di_install_sys_payload(src_sys, &dst_sys, slbl, res, cb, user) != 0) {
        if (res) { res->rc = -3; di_scpy(res->summary, "Failed to copy AmI x64 system to partition.", sizeof(res->summary)); }
        return -3;
    }
    if (res) {
        res->rc = 0;
        di_scpy(res->summary, "Bootable AmI x64 installed to selected partition.", sizeof(res->summary));
    }
    di_progress(cb, user, 100, "Partition install complete!");
    return 0;
}

/* ==================== Incompatible Settings Cleanup & In-Place Upgrade ==================== */

int disk_clean_incompatible_settings(fs_mount_t *dst, disk_op_result_t *res) {
    if (!dst || !dst->drv || !dst->drv->unlink || !dst->drv->stat) return -1;

    for (int i = 0; g_obsolete_settings[i]; i++) {
        fs_stat_t st;
        if (dst->drv->stat(dst, g_obsolete_settings[i], &st) == 0 && !(st.mode & FS_MODE_IFDIR)) {
            if (dst->drv->unlink(dst, g_obsolete_settings[i]) == 0) {
                di_record_removed(res, g_obsolete_settings[i]);
            }
        }
    }

    /* Validate wbmenus.cfg header compatibility (both legacy /ENVARC and canonical /Prefs/Env-Archive) */
    {
        static const char *const wm_paths[3] = { "/ENVARC/Sys/wbmenus.cfg", "/Prefs/Env-Archive/Sys/wbmenus.cfg", NULL };
        for (int wi = 0; wm_paths[wi]; wi++) {
            fs_stat_t st;
            if (dst->drv->stat(dst, wm_paths[wi], &st) == 0 && dst->drv->read_file) {
                char hdr[32]; di_zero(hdr, sizeof(hdr));
                uint32_t rd = 0;
                if (dst->drv->read_file(dst, wm_paths[wi], 0, hdr, 24, &rd) == 0 && rd > 0) {
                    if (di_sncmp(hdr, "# AiX v0.5", 10) == 0 || di_sncmp(hdr, "# WBMENU_V1", 11) == 0) {
                        if (dst->drv->unlink(dst, wm_paths[wi]) == 0) {
                            di_record_removed(res, wm_paths[wi]);
                        }
                    }
                }
            }
        }
    }

    /* Validate printer.prefs isn't corrupt/truncated */
    {
        static const char *const pr_paths[3] = { "/ENVARC/Sys/printer.prefs", "/Prefs/Env-Archive/Sys/printer.prefs", NULL };
        for (int pi = 0; pr_paths[pi]; pi++) {
            fs_stat_t st;
            if (dst->drv->stat(dst, pr_paths[pi], &st) == 0 && (st.mode & FS_MODE_IFREG) && st.size < 16ULL) {
                if (dst->drv->unlink(dst, pr_paths[pi]) == 0) {
                    di_record_removed(res, pr_paths[pi]);
                }
            }
        }
    }
    return 0;
}

int disk_read_installed_version(fs_bdev_t *disk, const part_entry_t *pe, char *out, size_t out_sz) {
    if (out && out_sz) di_scpy(out, "None", out_sz);
    if (!disk || !pe || !out || !out_sz) return -1;
    fs_bdev_t pbd = *disk;
    pbd.part_lba = pe->start_lba;
    pbd.total_sectors = pe->num_sectors;
    const fs_driver_t *drv = fs_probe_bdev(&pbd);
    if (!drv || !drv->mount) return -1;
    fs_mount_t *m = NULL;
    if (drv->mount(&pbd, &m) != 0 || !m) return -1;

    static const char *const vpaths[] = {
        AMIX64_SYS_VERSION_FILE,
        "/ENVARC/Sys/aix_version.cfg",
        AMIX64_SYS_VER_CFG_FILE,
        NULL
    };
    int found = 0;
    for (int i = 0; vpaths[i] && !found; i++) {
        fs_stat_t st;
        if (m->drv->stat && m->drv->stat(m, vpaths[i], &st) == 0 && m->drv->read_file) {
            char buf[64]; di_zero(buf, sizeof(buf));
            uint32_t rd = 0;
            if (m->drv->read_file(m, vpaths[i], 0, buf, 47, &rd) == 0 && rd > 0) {
                for (uint32_t k = 0; k < rd; k++) {
                    if (buf[k] == '\r' || buf[k] == '\n') { buf[k] = '\0'; break; }
                }
                di_scpy(out, buf, out_sz);
                found = 1;
            }
        }
    }
    if (!found) {
        fs_stat_t st;
        if (m->drv->stat && m->drv->stat(m, "/S/Startup-Sequence", &st) == 0) {
            di_scpy(out, "Pre-v0.7 / Legacy", out_sz);
            found = 1;
        }
    }
    if (drv->unmount) drv->unmount(m);
    return found ? 0 : -1;
}

int disk_upgrade_inplace(fs_bdev_t *src_esp_opt, fs_bdev_t *src_sys, fs_bdev_t *dst_disk,
                         int part_idx, int clean_settings, int update_esp,
                         disk_op_result_t *res, disk_progress_cb_t cb, void *user) {
    if (res) di_zero(res, sizeof(*res));
    if (!src_sys || !dst_disk) { if (res) res->rc = -1; return -1; }
    part_table_t pt;
    if (part_read(dst_disk, &pt) != 0 || part_idx < 0 || part_idx >= pt.count) {
        if (res) { res->rc = -1; di_scpy(res->summary, "Invalid target partition for upgrade.", sizeof(res->summary)); }
        return -1;
    }

    fs_bdev_t dst_sys = *dst_disk;
    dst_sys.part_lba = pt.entries[part_idx].start_lba;
    dst_sys.total_sectors = pt.entries[part_idx].num_sectors;
    const fs_driver_t *sdrv = fs_probe_bdev(src_sys);
    const fs_driver_t *ddrv = fs_probe_bdev(&dst_sys);
    if (!sdrv || !ddrv || ddrv->read_only) {
        if (res) { res->rc = -1; di_scpy(res->summary, "Target partition is unformatted or read-only.", sizeof(res->summary)); }
        return -1;
    }

    if (res) {
        (void)disk_read_installed_version(dst_disk, &pt.entries[part_idx], res->old_version, sizeof(res->old_version));
    }

    fs_mount_t *sm = NULL, *dm = NULL;
    if (sdrv->mount(src_sys, &sm) != 0 || !sm) return -1;
    if (ddrv->mount(&dst_sys, &dm) != 0 || !dm) { sdrv->unmount(sm); return -1; }
    if (dm->drv->set_defer_flush) dm->drv->set_defer_flush(dm, 1);

    uint8_t *io = (uint8_t *)DI_ALLOC(65536U);
    if (!io) {
        if (dm->drv->set_defer_flush) dm->drv->set_defer_flush(dm, 0);
        ddrv->unmount(dm);
        sdrv->unmount(sm);
        return -1;
    }

    di_copy_ctx_t cx; di_zero(&cx, sizeof(cx));
    cx.src = sm; cx.dst = dm; cx.res = res;
    cx.io_buf = io; cx.io_cap = 65536U;
    cx.upgrade_mode = 1; cx.whole_file_wr = 0;

    int n_dirs = 0;
    while (g_upgrade_dirs[n_dirs]) n_dirs++;
    for (int i = 0; i < n_dirs; i++) {
        char path[64];
        di_scpy(path, "/", sizeof(path));
        di_scat(path, g_upgrade_dirs[i], sizeof(path));
        fs_stat_t st;
        if (sm->drv->stat && sm->drv->stat(sm, path, &st) == 0 && (st.mode & FS_MODE_IFDIR)) {
            int p = 10 + (i * 60) / (n_dirs ? n_dirs : 1);
            di_progress(cb, user, p, "Upgrading newer system files in place...");
            (void)di_copy_dir_rec(&cx, path, path, 0);
        }
    }

    if (clean_settings) {
        di_progress(cb, user, 78, "Removing incompatible legacy settings...");
        (void)disk_clean_incompatible_settings(dm, res);
    }

    (void)di_stamp_version(dm);
    if (res) di_scpy(res->new_version, AMIX64_SYS_VERSION, sizeof(res->new_version));

    DI_FREE(io);
    if (dm->drv->set_defer_flush) dm->drv->set_defer_flush(dm, 0);
    ddrv->unmount(dm);
    sdrv->unmount(sm);
    if (dst_sys.flush) dst_sys.flush(&dst_sys);

    if (update_esp && src_esp_opt) {
        int esp_idx = disk_find_esp_partition(&pt, part_idx);
        if (esp_idx >= 0) {
            di_progress(cb, user, 88, "Updating UEFI ESP bootloader & ROMs...");
            fs_bdev_t dst_esp = *dst_disk;
            dst_esp.part_lba = pt.entries[esp_idx].start_lba;
            dst_esp.total_sectors = pt.entries[esp_idx].num_sectors;
            (void)di_sync_esp(src_esp_opt, &dst_esp, 1, res, cb, user);
        }
    }

    if (res) {
        res->rc = 0;
        di_scpy(res->summary, "In-place upgrade OK: ", sizeof(res->summary));
        di_append_u32(res->summary, sizeof(res->summary), res->files_copied);
        di_scat(res->summary, " updated, ", sizeof(res->summary));
        di_append_u32(res->summary, sizeof(res->summary), res->files_skipped);
        di_scat(res->summary, " current, ", sizeof(res->summary));
        di_append_u32(res->summary, sizeof(res->summary), res->settings_removed);
        di_scat(res->summary, " legacy removed, ", sizeof(res->summary));
        di_append_u32(res->summary, sizeof(res->summary), res->esp_files_updated);
        di_scat(res->summary, " ESP.", sizeof(res->summary));
    }
    di_progress(cb, user, 100, "Upgrade complete!");
    return 0;
}
