#ifndef AMIGAOS68K_K68_HMEM_H
#define AMIGAOS68K_K68_HMEM_H
/*
 * Clean-room 68060 kernel driver for PV_HMEM ($FF00C000): extended PC memory.
 *
 * The 68060 can only address 4 GiB, so all PC RAM beyond the 256 MiB guest RAM
 * is reached three ways:
 *   1. Bank window  : 68k PA $80000000..$FEFFFFFF (2032 MiB). BANK_SEL chooses
 *                     which 2 GiB bank of the PC pool is visible there; the
 *                     kernel switches banks (k68_hmem_select_bank) and maps a
 *                     sliding 16 MiB supervisor aperture onto it.
 *   2. Exec Fast RAM: the window prefix [0, PIN) is pinned to bank 0 and handed
 *                     to Exec as Fast RAM (k68_hmem_fastram_attach).
 *   3. Extents      : committed byte arrays of any size (> 4 GiB) copied in/out
 *                     of guest RAM by the device; backs the RAD: RAM drives.
 */
#include <stdint.h>
#include <stdbool.h>

#define KPV_HMEM_BASE        0xFF00C000U
#define KHM_TOTAL_LO         0x00
#define KHM_TOTAL_HI         0x04
#define KHM_FREE_LO          0x08
#define KHM_FREE_HI          0x0C
#define KHM_WIN_BASE         0x10
#define KHM_WIN_SIZE         0x14
#define KHM_BANK_SEL         0x18
#define KHM_BANK_COUNT       0x1C
#define KHM_HANDLE           0x20
#define KHM_OFF_LO           0x24
#define KHM_OFF_HI           0x28
#define KHM_LEN              0x2C
#define KHM_BUF_PA           0x30
#define KHM_CMD              0x34
#define KHM_STATUS           0x38
#define KHM_RESULT           0x3C
#define KHM_PIN_BYTES        0x40

#define KHM_CMD_ALLOC        1U
#define KHM_CMD_FREE         2U
#define KHM_CMD_READ         3U
#define KHM_CMD_WRITE        4U
#define KHM_CMD_ZERO         5U
#define KHM_CMD_MAP_BANK     6U
#define KHM_CMD_INFO         7U
#define KHM_CMD_QUERY_SIZE   8U
#define KHM_CMD_BANK_RELEASE 9U

#define KHM_WIN_BASE_ADDR    0x80000000U
#define KHM_WIN_BYTES        0x7F000000U
#define KHM_CHUNK            0x00200000U
#define KHM_MAX_XFER         0x01000000U
#define KHM_MAX_HANDLES      16U

#define KHM_APERTURE_VA      0xF2000000U  /* sliding supervisor view of the banked window */
#define KHM_APERTURE_SZ      0x01000000U  /* 16 MiB */
#define KHM_FASTRAM_MAX_MIB  1024U        /* page-table budget cap for Exec Fast RAM */

typedef struct {
    bool     present;
    uint64_t total_bytes;     /* PC pool reachable by the 68060 */
    uint64_t free_bytes;
    uint32_t win_base, win_size;
    uint32_t bank_count, bank_sel;
    uint32_t handles;         /* live extents */
    uint32_t fast_bytes;      /* Exec Fast RAM (pinned window prefix) */
    uint32_t fast_free;
    uint32_t rad_count;
} k68_hmem_info_t;

bool     k68_hmem_init(void);
bool     k68_hmem_present(void);
void     k68_hmem_get_info(k68_hmem_info_t *out);
const char *k68_hmem_strerror(int err);

/* Extents (> 4 GiB capable, 64-bit offsets) */
int      k68_hmem_alloc(uint32_t mib, uint32_t *out_handle);
int      k68_hmem_free(uint32_t handle);
int      k68_hmem_size_mib(uint32_t handle, uint32_t *out_mib);
int      k68_hmem_read(uint32_t handle, uint64_t off, void *buf, uint32_t len);
int      k68_hmem_write(uint32_t handle, uint64_t off, const void *buf, uint32_t len);
int      k68_hmem_zero(uint32_t handle, uint64_t off, uint64_t len);

/* Bank switching (2032 MiB window) */
int      k68_hmem_select_bank(uint32_t bank);
uint32_t k68_hmem_current_bank(void);
uint32_t k68_hmem_bank_count(void);
int      k68_hmem_bank_release(uint32_t bank);
void    *k68_hmem_window_ptr(uint32_t win_off, uint32_t len); /* maps aperture; NULL if out of range */
uint32_t k68_hmem_switchable_base(void);                      /* first window offset that follows BANK_SEL */

/* Exec Fast RAM from the pinned window prefix */
int      k68_hmem_fastram_attach(uint32_t mib);
int      k68_hmem_fastram_detach(void);
uint32_t k68_hmem_fastram_mib(void);

/* Bank switch self-test (pattern write/verify across banks); returns 0 on pass */
int      k68_hmem_bank_selftest(uint32_t banks, char *report, uint32_t report_sz);

/* RAD: RAM drives backed by extents (m68k_kernel/vfs/hmem_rad.c) */
#define K68_RAD_MAX 4
typedef struct {
    bool     used;
    char     dev[8];          /* "RAD0".."RAD3" ("RAD" for unit 0) */
    char     label[32];
    char     fs[12];
    uint32_t handle;
    uint32_t mib;
    uint32_t reads, writes;
} k68_rad_info_t;
int      hmem_rad_create(uint32_t mib, const char *fs_name, const char *label, char *out_dev, uint32_t out_sz);
int      hmem_rad_remove(const char *dev_or_label);
int      hmem_rad_count(void);
int      hmem_rad_get(int idx, k68_rad_info_t *out);
void     hmem_rad_remount_all(void);  /* called after vfs_rescan_and_mount() */
int      hmem_rad_apply_prefs(void);  /* ENVARC:Sys/highmem.prefs at boot */

/* Prefs (ENVARC:Sys/highmem.prefs, plain "KEY=VALUE" lines) */
typedef struct {
    uint32_t fastram_mib;     /* 0 = off */
    uint32_t rad_mib;         /* 0 = no RAD at boot */
    char     rad_fs[12];      /* "PFS3" (default) / "FFS" / "FAT32" */
    char     rad_label[32];
} k68_hmem_prefs_t;
void     k68_hmem_prefs_defaults(k68_hmem_prefs_t *p);
int      k68_hmem_prefs_load(k68_hmem_prefs_t *p, const char *path);
int      k68_hmem_prefs_save(const k68_hmem_prefs_t *p, const char *path);
void     k68_hmem_boot_apply(void);

#endif /* AMIGAOS68K_K68_HMEM_H */
