#ifndef AMIGAOS68K_VFS_FS_H
#define AMIGAOS68K_VFS_FS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Portable freestanding block device interface (used in both 68060 kernel & host tests) */
typedef struct fs_bdev {
    uint64_t total_sectors;
    uint32_t sector_size;
    uint64_t part_lba;       /* partition start offset on underlying disk */
    void    *ctx;
    int (*read)(struct fs_bdev *bd, uint64_t lba, uint32_t count, void *buf);
    int (*write)(struct fs_bdev *bd, uint64_t lba, uint32_t count, const void *buf);
    int (*flush)(struct fs_bdev *bd);
} fs_bdev_t;

/* Filesystem types */
#define FS_TYPE_UNKNOWN   0
#define FS_TYPE_PFS3      1
#define FS_TYPE_OFS       2
#define FS_TYPE_FFS       3
#define FS_TYPE_FAT12     4
#define FS_TYPE_FAT16     5
#define FS_TYPE_FAT32     6
#define FS_TYPE_EXFAT     7
#define FS_TYPE_EXT2      8
#define FS_TYPE_EXT3      9
#define FS_TYPE_EXT4      10
#define FS_TYPE_NTFS      11
#define FS_TYPE_HFS       12
#define FS_TYPE_HFSPLUS   13
#define FS_TYPE_APFS      14
#define FS_TYPE_ISO9660   15
#define FS_TYPE_ARCHIVE   16
#define FS_TYPE_GDRIVE    17

/* Unified file stat */
#define FS_MODE_IFMT      0170000U
#define FS_MODE_IFDIR     0040000U
#define FS_MODE_IFREG     0100000U
#define FS_MODE_IFLNK     0120000U

typedef struct {
    uint32_t ino;
    uint32_t mode;      /* POSIX mode (IFDIR/IFREG/IFLNK | rwxrwxrwx) */
    uint32_t uid;
    uint32_t gid;
    uint64_t size;
    uint64_t mtime;
    uint32_t amiga_prot;/* Amiga FIBF_* protection bits */
    char     comment[80];
} fs_stat_t;

typedef struct {
    char     name[128];
    uint32_t ino;
    uint8_t  is_dir;
    uint8_t  is_symlink;
    uint64_t size;
} fs_dirent_t;

typedef struct fs_mount fs_mount_t;

typedef struct {
    const char *name;
    int  fs_type;
    bool read_only;
    int  (*probe)(fs_bdev_t *bd);
    int  (*mount)(fs_bdev_t *bd, fs_mount_t **out);
    void (*unmount)(fs_mount_t *m);
    int  (*stat)(fs_mount_t *m, const char *path, fs_stat_t *st);
    int  (*readdir)(fs_mount_t *m, const char *path, fs_dirent_t *entries, int max_entries);
    int  (*read_file)(fs_mount_t *m, const char *path, uint64_t off, void *buf, uint32_t len, uint32_t *out_read);
    int  (*write_file)(fs_mount_t *m, const char *path, uint64_t off, const void *buf, uint32_t len, uint32_t *out_written);
    int  (*create)(fs_mount_t *m, const char *path, uint32_t mode);
    int  (*mkdir)(fs_mount_t *m, const char *path, uint32_t mode);
    int  (*unlink)(fs_mount_t *m, const char *path);
    int  (*rmdir)(fs_mount_t *m, const char *path);
    int  (*rename)(fs_mount_t *m, const char *oldp, const char *newp);
    int  (*truncate)(fs_mount_t *m, const char *path, uint64_t size);
    int  (*set_comment)(fs_mount_t *m, const char *path, const char *comment);
    int  (*symlink)(fs_mount_t *m, const char *target, const char *linkpath);
    int  (*readlink)(fs_mount_t *m, const char *path, char *buf, uint32_t bufsz);
    int  (*lstat)(fs_mount_t *m, const char *path, fs_stat_t *st);
    int  (*chmod)(fs_mount_t *m, const char *path, uint32_t mode);
    void (*set_defer_flush)(fs_mount_t *m, int defer);
    int  (*format)(fs_bdev_t *bd, const char *label, int fs_type);
    int  (*check)(fs_bdev_t *bd);
    int  (*statfs)(fs_mount_t *m, uint64_t *total_bytes, uint64_t *free_bytes, char *label_out);
    int  (*set_mtime)(fs_mount_t *m, const char *path, uint64_t mtime);
    int  (*set_prot)(fs_mount_t *m, const char *path, uint32_t amiga_prot);
    int  (*set_owner)(fs_mount_t *m, const char *path, uint32_t uid, uint32_t gid);
    int  (*stat_exact)(fs_mount_t *m, const char *path, fs_stat_t *st, bool follow_last);
} fs_driver_t;

struct fs_mount {
    const fs_driver_t *drv;
    fs_bdev_t         *bdev;
    char               label[36];
    int                fs_type;
    void              *priv;
};

/* Partition table engine (GPT, MBR, Amiga RDB) */
#define PART_SCHEME_NONE 0
#define PART_SCHEME_MBR  1
#define PART_SCHEME_GPT  2
#define PART_SCHEME_RDB  3

#define PART_ROLE_DATA   0
#define PART_ROLE_ESP    1
#define PART_ROLE_SYS    2
#define PART_ROLE_LINUX  3
#define PART_ROLE_WIN    4
#define PART_ROLE_APPLE  5

typedef struct {
    char     name[36];
    uint64_t start_lba;
    uint64_t num_sectors;
    uint32_t dos_type;     /* e.g. 'PFS\3', 'DOS\3' for RDB */
    uint8_t  mbr_type;     /* e.g. 0x0C FAT32, 0x83 Linux, 0x07 NTFS */
    uint8_t  role;         /* PART_ROLE_* */
    uint8_t  bootable;
    uint8_t  type_guid[16];
} part_entry_t;

#define PART_MAX_ENTRIES 32
typedef struct {
    int          scheme;
    int          count;
    uint64_t     disk_sectors;
    uint32_t     sector_size;
    part_entry_t entries[PART_MAX_ENTRIES];
} part_table_t;

int part_read(fs_bdev_t *bd, part_table_t *out);
int part_write(fs_bdev_t *bd, const part_table_t *pt);
void part_fill_entry_defaults(part_entry_t *e, int fs_type, int role_override);
uint32_t part_crc32(const void *data, size_t len);

/* Registered FS drivers */
extern const fs_driver_t g_pfs3_driver;
extern const fs_driver_t g_amigafs_driver;
extern const fs_driver_t g_fat_driver;
extern const fs_driver_t g_exfat_driver;
extern const fs_driver_t g_ext_driver;
extern const fs_driver_t g_ntfs_driver;
extern const fs_driver_t g_hfsplus_driver;
extern const fs_driver_t g_apfs_driver;
extern const fs_driver_t g_iso9660_driver;

const fs_driver_t *fs_find_driver_by_name(const char *name);
const fs_driver_t *fs_probe_bdev(fs_bdev_t *bd);
int fs_type_from_name(const char *name);
const char *fs_name_from_type(int fs_type);

/* Minimal freestanding helpers shared by FS modules */
static inline uint16_t fs_rd16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline uint32_t fs_rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t fs_rd64le(const uint8_t *p) {
    return (uint64_t)fs_rd32le(p) | ((uint64_t)fs_rd32le(p + 4) << 32);
}
static inline void fs_wr16le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void fs_wr32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline void fs_wr64le(uint8_t *p, uint64_t v) { fs_wr32le(p, (uint32_t)v); fs_wr32le(p + 4, (uint32_t)(v >> 32)); }

static inline uint16_t fs_rd16be(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static inline uint32_t fs_rd32be(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t fs_rd64be(const uint8_t *p) {
    return ((uint64_t)fs_rd32be(p) << 32) | fs_rd32be(p + 4);
}
static inline void fs_wr16be(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void fs_wr32be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static inline void fs_wr64be(uint8_t *p, uint64_t v) { fs_wr32be(p, (uint32_t)(v >> 32)); fs_wr32be(p + 4, (uint32_t)v); }

static inline int fs_bdev_read(fs_bdev_t *bd, uint64_t rel_lba, uint32_t count, void *buf) {
    return bd->read(bd, bd->part_lba + rel_lba, count, buf);
}
static inline int fs_bdev_write(fs_bdev_t *bd, uint64_t rel_lba, uint32_t count, const void *buf) {
    return bd->write(bd, bd->part_lba + rel_lba, count, buf);
}

#ifdef __cplusplus
}
#endif

#endif /* AMIGAOS68K_VFS_FS_H */
