/*
 * Extended RAM drives (RAD: / RAD1:..RAD3:) backed by PV_HMEM extents in the
 * >4 GiB PC memory pool. User defines the size (e.g. 3072 MiB on an 8 GiB PC).
 * Uses compact PFS3 (-FS_TYPE_PFS3) by default so multi-GiB RAM disks consume
 * minimal KHeap metadata and mount in milliseconds.
 */
#include "k68_kernel.h"
#include "k68_hmem.h"

extern int  kcon_gui_active(void);
extern void wb_desktop_refresh_volumes(void);

typedef struct rad_unit {
    bool     used;
    int      idx;
    char     dev[8];      /* "RAD" for unit 0, "RAD1".."RAD3" otherwise */
    char     mnt_path[20];
    char     label[32];
    char     fs_name[12];
    int      fs_type;
    uint32_t handle;
    uint32_t mib;
    uint64_t sectors;
    uint32_t reads, writes;
} rad_unit_t;

static rad_unit_t g_rads[K68_RAD_MAX];

static int rad_bdev_read(fs_bdev_t *bd, uint64_t lba, uint32_t count, void *buf) {
    rad_unit_t *u = (rad_unit_t *)bd->ctx;
    if (!u || !u->used || !buf || count == 0) return -22;
    uint64_t off = (bd->part_lba + lba) * 512ULL;
    uint32_t len = count * 512U;
    int rc = k68_hmem_read(u->handle, off, buf, len);
    if (rc == 0) u->reads++;
    return rc;
}

static int rad_bdev_write(fs_bdev_t *bd, uint64_t lba, uint32_t count, const void *buf) {
    rad_unit_t *u = (rad_unit_t *)bd->ctx;
    if (!u || !u->used || !buf || count == 0) return -22;
    uint64_t off = (bd->part_lba + lba) * 512ULL;
    uint32_t len = count * 512U;
    int rc = k68_hmem_write(u->handle, off, buf, len);
    if (rc == 0) u->writes++;
    return rc;
}

static int rad_bdev_flush(fs_bdev_t *bd) { (void)bd; return 0; }

/* Called by vfs_remove_mount_slot() when a virtual RAD mount is detached. */
static void rad_virt_cleanup(void *ctx) {
    (void)ctx; /* Extent lifetime is owned by g_rads[] so RAD survives rescans */
}

static const fs_driver_t *pick_rad_fs(const char *fs_name, int *out_type, int *out_fmt_arg) {
    const char *nm = (fs_name && fs_name[0]) ? fs_name : "PFS3";
    if (k68_stricmp(nm, "PFS3") == 0) {
        *out_type = FS_TYPE_PFS3;
        *out_fmt_arg = -FS_TYPE_PFS3; /* compact 2048-inode table for KHeap efficiency */
        return &g_pfs3_driver;
    }
    const fs_driver_t *d = fs_find_driver_by_name(nm);
    if (!d || !d->format || d->read_only) return NULL;
    int ft = fs_type_from_name(nm);
    *out_type = ft;
    *out_fmt_arg = ft;
    return d;
}

static int rad_mount_unit(rad_unit_t *u, bool do_format, int fmt_arg) {
    const fs_driver_t *drv = fs_find_driver_by_name(u->fs_name);
    if (!drv || !drv->mount) return -22;
    k68_mount_t *slot = vfs_alloc_mount_slot();
    if (!slot) return -28;
    slot->bdev.sector_size = 512U;
    slot->bdev.total_sectors = u->sectors;
    slot->bdev.part_lba = 0;
    slot->bdev.ctx = u;
    slot->bdev.read = rad_bdev_read;
    slot->bdev.write = rad_bdev_write;
    slot->bdev.flush = rad_bdev_flush;

    if (do_format) {
        if (!drv->format || drv->format(&slot->bdev, u->label, fmt_arg) != 0) return -5;
    }
    if (drv->mount(&slot->bdev, &slot->mnt) != 0 || !slot->mnt) return -5;

    k68_strncpy(slot->dev_name, u->dev, sizeof(slot->dev_name) - 1);
    k68_strncpy(slot->mount_path, u->mnt_path, sizeof(slot->mount_path) - 1);
    k68_strcpy(slot->disk_name, "hmem");
    k68_snprintf(slot->backing_path, sizeof(slot->backing_path), "hmem:%lu", (unsigned long)u->handle);
    slot->part_lba = 0;
    slot->part_secs = u->sectors;
    slot->is_virtual = true;
    slot->write_locked = false;
    slot->virt_ctx = u;
    slot->virt_cleanup = rad_virt_cleanup;
    vfs_commit_mount_slot(slot);
    return 0;
}

int hmem_rad_create(uint32_t mib, const char *fs_name, const char *label, char *out_dev, uint32_t out_sz) {
    if (!k68_hmem_present()) return -19;
    if (mib < 2U) return -22;
    mib = (mib + 1U) & ~1U; /* align to 2 MiB backing chunks */

    int slot = -1;
    for (int i = 0; i < K68_RAD_MAX; i++) {
        if (!g_rads[i].used) { slot = i; break; }
    }
    if (slot < 0) return -28;

    int ft = 0, fmt_arg = 0;
    const fs_driver_t *drv = pick_rad_fs(fs_name, &ft, &fmt_arg);
    if (!drv) return -22;

    uint32_t handle = 0;
    int rc = k68_hmem_alloc(mib, &handle);
    if (rc != 0) return rc;

    rad_unit_t *u = &g_rads[slot];
    k68_memset(u, 0, sizeof(*u));
    u->used = true;
    u->idx = slot;
    if (slot == 0) k68_strcpy(u->dev, "RAD");
    else k68_snprintf(u->dev, sizeof(u->dev), "RAD%d", slot);
    k68_snprintf(u->mnt_path, sizeof(u->mnt_path), "/mnt/rad%d", slot);
    k68_strncpy(u->label, (label && label[0]) ? label : u->dev, sizeof(u->label) - 1);
    k68_strncpy(u->fs_name, (fs_name && fs_name[0]) ? fs_name : "PFS3", sizeof(u->fs_name) - 1);
    u->fs_type = ft;
    u->handle = handle;
    u->mib = mib;
    u->sectors = ((uint64_t)mib << 20) / 512ULL;

    rc = rad_mount_unit(u, true, fmt_arg);
    if (rc != 0) {
        (void)k68_hmem_free(handle);
        k68_memset(u, 0, sizeof(*u));
        return rc;
    }
    if (out_dev && out_sz) k68_strncpy(out_dev, u->dev, out_sz - 1);
    if (kcon_gui_active()) wb_desktop_refresh_volumes();
    return 0;
}

int hmem_rad_remove(const char *dev_or_label) {
    char clean[40];
    if (!dev_or_label || !dev_or_label[0]) k68_strcpy(clean, "RAD");
    else k68_strncpy(clean, dev_or_label, sizeof(clean) - 1);
    size_t l = k68_strlen(clean);
    if (l > 0 && clean[l - 1] == ':') clean[l - 1] = '\0';

    int target = -1;
    for (int i = 0; i < K68_RAD_MAX; i++) {
        if (!g_rads[i].used) continue;
        if (k68_stricmp(g_rads[i].dev, clean) == 0 ||
            k68_stricmp(g_rads[i].label, clean) == 0 ||
            (i == 0 && k68_stricmp(clean, "RAD0") == 0)) {
            target = i; break;
        }
    }
    if (target < 0) return -2;
    rad_unit_t *u = &g_rads[target];
    int n = vfs_mount_count();
    for (int i = 0; i < n; i++) {
        k68_mount_t *m = vfs_get_mount(i);
        if (m && m->virt_ctx == u) { vfs_remove_mount_slot(i); break; }
    }
    (void)k68_hmem_free(u->handle);
    k68_memset(u, 0, sizeof(*u));
    if (kcon_gui_active()) wb_desktop_refresh_volumes();
    return 0;
}

int hmem_rad_count(void) {
    int c = 0;
    for (int i = 0; i < K68_RAD_MAX; i++) if (g_rads[i].used) c++;
    return c;
}

int hmem_rad_get(int idx, k68_rad_info_t *out) {
    if (idx < 0 || idx >= K68_RAD_MAX || !g_rads[idx].used) return -1;
    if (out) {
        rad_unit_t *u = &g_rads[idx];
        out->used = true;
        k68_strncpy(out->dev, u->dev, sizeof(out->dev) - 1);
        k68_strncpy(out->label, u->label, sizeof(out->label) - 1);
        k68_strncpy(out->fs, u->fs_name, sizeof(out->fs) - 1);
        out->handle = u->handle;
        out->mib = u->mib;
        out->reads = u->reads;
        out->writes = u->writes;
    }
    return 0;
}

void hmem_rad_remount_all(void) {
    for (int i = 0; i < K68_RAD_MAX; i++) {
        if (g_rads[i].used) (void)rad_mount_unit(&g_rads[i], false, 0);
    }
}

/* Optional raw block access hook for ramdrive.device when RAD: unit 0 is active */
int hmem_rad_unit0_rw(bool is_write, uint64_t byte_off, void *buf, uint32_t len, uint32_t *out_done) {
    if (!g_rads[0].used) return -19;
    uint64_t sz = (uint64_t)g_rads[0].mib << 20;
    if (byte_off >= sz) { if (out_done) *out_done = 0; return -34; }
    if (len > sz - byte_off) len = (uint32_t)(sz - byte_off);
    int rc = is_write ? k68_hmem_write(g_rads[0].handle, byte_off, buf, len)
                      : k68_hmem_read(g_rads[0].handle, byte_off, buf, len);
    if (rc == 0 && out_done) *out_done = len;
    return rc;
}

uint64_t hmem_rad_unit0_size(void) {
    if (!g_rads[0].used) return 0ULL;
    return (uint64_t)g_rads[0].mib << 20;
}

int hmem_rad_apply_prefs(void) {
    k68_hmem_prefs_t p;
    if (k68_hmem_prefs_load(&p, NULL) != 0 || p.rad_mib == 0) return 0;
    char dev[16];
    return hmem_rad_create(p.rad_mib, p.rad_fs, p.rad_label, dev, sizeof(dev));
}
