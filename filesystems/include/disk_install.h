#ifndef AMIGAOS68K_DISK_INSTALL_H
#define AMIGAOS68K_DISK_INSTALL_H

#include "vfs_fs.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AMIX64_SYS_VERSION       "AmI x64 v0.7.4"
#define AMIX64_SYS_VERSION_FILE  "/S/AmIx64-Version"
#define AMIX64_SYS_VER_CFG_FILE  "/ENVARC/Sys/amix64_version.cfg"

#define DISK_FS_WRITABLE_COUNT   14

/* Ordered list of all 14 writable filesystem types */
extern const int g_disk_writable_fs_types[DISK_FS_WRITABLE_COUNT];
extern const char *const g_disk_writable_fs_names[DISK_FS_WRITABLE_COUNT + 1];

typedef void (*disk_progress_cb_t)(int pct, const char *msg, void *user);

typedef struct disk_part_info {
    part_entry_t entry;
    int          detected_fs;      /* FS_TYPE_* or FS_TYPE_UNKNOWN */
    char         vol_label[36];
    uint64_t     total_bytes;
    uint64_t     free_bytes;
    int          check_ok;         /* 0=untested, 1=ok, -1=error */
} disk_part_info_t;

typedef struct disk_op_result {
    int      rc;                   /* 0=success, negative=error */
    uint32_t files_copied;
    uint32_t files_skipped;
    uint32_t dirs_created;
    uint32_t symlinks_copied;
    uint32_t settings_removed;
    uint32_t esp_files_updated;
    char     old_version[48];
    char     new_version[48];
    char     removed_list[256];
    char     summary[192];
} disk_op_result_t;

/* Inspection & partition table helpers */
int disk_inspect(fs_bdev_t *disk, part_table_t *pt, disk_part_info_t *infos, int max_infos);
int disk_table_init(part_table_t *pt, uint64_t total_sectors, uint32_t sector_size, int scheme);
int disk_table_add_partition(part_table_t *pt, const char *name, uint64_t size_sectors,
                             int fs_type, int role_override, int bootable);
int disk_table_delete_partition(part_table_t *pt, int idx);
int disk_table_toggle_bootable(part_table_t *pt, int idx);

/* Format & check a single partition */
int disk_format_partition(fs_bdev_t *disk, const part_entry_t *pe, int fs_type, const char *label);
int disk_check_partition(fs_bdev_t *disk, const part_entry_t *pe, int *out_fs_type);

/* Partition & format drive ready for bootable AmI x64 install (ESP FAT32 + bootable PFS3) */
int disk_prep_for_install(fs_bdev_t *disk, int scheme, uint32_t esp_mb,
                          const char *sys_label, part_table_t *out_pt,
                          disk_progress_cb_t cb, void *user);

/* Install bootable AmI x64 system to whole drive (partitions & formats PFS3 + ESP) */
int disk_install_whole_drive(fs_bdev_t *src_esp_opt, fs_bdev_t *src_sys, fs_bdev_t *dst_disk,
                             int scheme, const char *sys_label,
                             disk_op_result_t *res, disk_progress_cb_t cb, void *user);

/* Install bootable AmI x64 system to a chosen partition on dst_disk */
int disk_install_to_partition(fs_bdev_t *src_esp_opt, fs_bdev_t *src_sys, fs_bdev_t *dst_disk,
                              int part_idx, int do_format_pfs3, int sync_esp,
                              const char *sys_label,
                              disk_op_result_t *res, disk_progress_cb_t cb, void *user);

/* Upgrade existing AmI x64 installation in place (copy newer files, clean incompatible settings, update ESP) */
int disk_upgrade_inplace(fs_bdev_t *src_esp_opt, fs_bdev_t *src_sys, fs_bdev_t *dst_disk,
                         int part_idx, int clean_settings, int update_esp,
                         disk_op_result_t *res, disk_progress_cb_t cb, void *user);

/* Clean only obsolete / no-longer-compatible settings on an already-mounted filesystem */
int disk_clean_incompatible_settings(fs_mount_t *dst, disk_op_result_t *res);

/* Helper: read installed version string from a partition (if formatted & readable) */
int disk_read_installed_version(fs_bdev_t *disk, const part_entry_t *pe, char *out, size_t out_sz);

/* Helper: locate ESP partition index on a disk (-1 if none) */
int disk_find_esp_partition(const part_table_t *pt, int exclude_idx);

/* Helper: scheme name */
const char *disk_scheme_name(int scheme);

#ifdef __cplusplus
}
#endif

#endif /* AMIGAOS68K_DISK_INSTALL_H */
