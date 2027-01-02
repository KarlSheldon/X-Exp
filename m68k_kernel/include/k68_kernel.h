#ifndef AMIGAOS68K_K68_KERNEL_H
#define AMIGAOS68K_K68_KERNEL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include "exec/types.h"
#include "vfs_fs.h"

/* Paravirtualized Host Bridge MMIO offsets (supervisor DTT0 at $FF000000) */
#define KPV_SYS_BASE    0xFF000000U
#define KPV_SER_BASE    0xFF001000U
#define KPV_FB_BASE     0xFF002000U
#define KPV_HID_BASE    0xFF003000U
#define KPV_BLK_BASE    0xFF004000U
#define KPV_AUD_BASE    0xFF005000U
#define KPV_PRN_BASE    0xFF006000U
#define KPV_RTC_BASE    0xFF007000U
#define KPV_TMR_BASE    0xFF008000U
#define KPV_NET_BASE    0xFF009000U
#define KPV_MIDI_BASE   0xFF00A000U
#define KPV_SCAN_BASE   0xFF00B000U
#define KPV_HMEM_BASE   0xFF00C000U
#define KPV_CPUCTL_BASE 0xFF00D000U
#define KPV_X64_BASE    0xFF00E000U
#define KPV_X64_MAGIC   0x00U
#define KPV_X64_COUNT   0x04U
#define KPV_X64_CMD     0x08U
#define KPV_X64_ARG0    0x0CU
#define KPV_X64_ARG1    0x10U
#define KPV_X64_BUF_PA  0x14U
#define KPV_X64_LEN     0x18U
#define KPV_X64_RES     0x1CU
#define KPV_X64_MAGIC_VAL 0x58363450U
#define K_X64_CAP_SYS   (1U << 0)
#define K_X64_CAP_NET   (1U << 1)
#define K_X64_CAP_SCR   (1U << 2)
#define K_X64_CAP_SND   (1U << 3)
#define K_X64_CAP_IPC   (1U << 4)
#define K_X64_CAP_ARX   (1U << 5)

#define KPV_CHIPSET_BASE   0xFF00F000U
#define KPV_CS_CMD         0x00U
#define KPV_CS_CTL         0x04U
#define KPV_CS_STATUS      0x08U
#define KPV_CS_VBEAM       0x0CU
#define KPV_CS_JOY0        0x10U
#define KPV_CS_JOY1        0x14U
#define KPV_CS_LASTKEY     0x18U
#define KPV_CS_KEYMAP0     0x1CU
#define KPV_CS_ARG0        0x2CU
#define KPV_CS_ARG1        0x30U
#define KPV_CS_ARG2        0x34U
#define KPV_CS_ARG3        0x38U
#define KPV_CS_RES         0x3CU

#define KPV_USBSER_BASE      0xFF010000U
#define KPV_USBSER_MAGIC     0x00U
#define KPV_USBSER_STATUS    0x04U
#define KPV_USBSER_BAUD      0x08U
#define KPV_USBSER_LINE      0x0CU
#define KPV_USBSER_BUF_PA    0x10U
#define KPV_USBSER_LEN       0x14U
#define KPV_USBSER_ARG0      0x18U
#define KPV_USBSER_CMD       0x1CU
#define KPV_USBSER_RES       0x20U
#define KPV_USBSER_TX_CNT    0x24U
#define KPV_USBSER_RX_CNT    0x28U
#define KPV_USBSER_RX_AVAIL  0x2CU
#define KPV_USBSER_UNIT      0x30U
#define KPV_USBSER_MAGIC_VAL 0x55534552U

#define KPV_WIFI_BASE        0xFF013000U
#define KPV_WIFI_MAGIC       0x00U
#define KPV_WIFI_CMD         0x04U
#define KPV_WIFI_ARG0        0x08U
#define KPV_WIFI_BUF_PA      0x0CU
#define KPV_WIFI_BUF_LEN     0x10U
#define KPV_WIFI_RES         0x14U
#define KPV_WIFI_DEV_CNT     0x18U
#define KPV_WIFI_AP_CNT      0x1CU
#define KPV_WIFI_STATE       0x20U
#define KPV_WIFI_MAGIC_VAL   0x57494649U

#define KPV_CPUCTL_MAGIC     0x00U
#define KPV_CPUCTL_PROFILE   0x04U
#define KPV_CPUCTL_COMPAT    0x08U
#define KPV_CPUCTL_FPU_MODE  0x0CU
#define KPV_CPUCTL_MMU_FLAGS 0x10U
#define KPV_CPUCTL_CACR      0x14U
#define KPV_CPUCTL_PCR       0x18U
#define KPV_CPUCTL_JIT       0x1CU
#define KPV_CPUCTL_TC        0x20U
#define KPV_CPUCTL_URP       0x24U
#define KPV_CPUCTL_SRP       0x28U
#define KPV_CPUCTL_DTT0      0x2CU
#define KPV_CPUCTL_FPCR      0x30U
#define KPV_CPUCTL_FPSR      0x34U
#define KPV_CPUCTL_ENF_HITS  0x38U
#define KPV_CPUCTL_ENF_PC    0x3CU
#define KPV_CPUCTL_ENF_VA    0x40U
#define KPV_CPUCTL_CYCLES_LO 0x44U
#define KPV_CPUCTL_CYCLES_HI 0x48U
#define KPV_CPUCTL_INSNS_LO  0x4CU
#define KPV_CPUCTL_INSNS_HI  0x50U
#define KPV_CPUCTL_FLUSH     0x54U
#define KPV_CPUCTL_INV_PAGE  0x58U

#define KCPUCTL_MAGIC_VAL    0x43505536U

#define KCPUCTL_COMPAT_MOVESR  (1U << 0)
#define KCPUCTL_COMPAT_ADDR24  (1U << 1)
#define KCPUCTL_COMPAT_SELFMOD (1U << 2)
#define KCPUCTL_COMPAT_ISP     (1U << 3)
#define KCPUCTL_COMPAT_FPSP    (1U << 4)

#define KCPUCTL_MMU_ENFORCER   (1U << 0)
#define KCPUCTL_MMU_FASTROM    (1U << 1)

/* MuManual-compatible page property flags */
#define KMMU_MAPP_WRITEPROTECTED 0x00000001U
#define KMMU_MAPP_COPYBACK       0x00000008U
#define KMMU_MAPP_CACHEINHIBIT   0x00000010U
#define KMMU_MAPP_NONSERIALIZED  0x00000020U
#define KMMU_MAPP_IMPRECISE      0x00000040U
#define KMMU_MAPP_SUPERVISORONLY 0x00000080U
#define KMMU_MAPP_INVALID        0x00000100U

static inline uint32_t pv_r32(uint32_t addr) { return *(volatile uint32_t *)addr; }
static inline void     pv_w32(uint32_t addr, uint32_t val) { *(volatile uint32_t *)addr = val; }

/* Dynamic 68060 Memory Map (up to 544 MiB guest RAM queried via PV_SYS_RAM_SIZE, plus PV_HMEM >4 GiB) */
#define K68_SHARED_EXEC_VA   0xD0000000U  /* 16 MiB mapped to PA $01000000..$01FFFFFF (frees $01000000..$BFFFFFFF for POSIX!) */
#define K68_SHARED_EXEC_PA   0x01000000U
#define K68_SHARED_EXEC_SZ   (16U * 1024U * 1024U)

#define K68_PHYS_WIN_VA      0xCF000000U  /* Supervisor-only linear window: +PA -> $D1000000..$F0FFFFFF (512 MiB max) */
#define K68_POSIX_POOL_PA    0x02000000U
#define K68_POSIX_POOL_MAX   (512U * 1024U * 1024U)
#define K68_POSIX_VA_BASE    0x01000000U
#define K68_POSIX_VA_END     0xC0000000U
#define K68_USER_STACK_TOP   0xBFF00000U
#define K68_USER_STACK_INIT  (256U * 1024U)
#define K68_USER_STACK_MAX   (8U * 1024U * 1024U)

#define K68_KHEAP_BASE       0x00300000U  /* 11 MiB - 4 KiB kernel heap ($00300000..$00DFEFFF) */
#define K68_KHEAP_SZ         (11U * 1024U * 1024U - 4096U)
#define K68_CUSTOM_CHIP_BASE 0x00DFF000U  /* 4 KiB OCS/ECS custom chip register page ($00DFF000..$00DFFFFF) */

static inline void *k68_phys_to_kva(uint32_t pa) {
    if (pa >= 0x80000000U) return (void *)(uintptr_t)pa;
    if (pa >= K68_POSIX_POOL_PA) return (void *)(K68_PHYS_WIN_VA + pa);
    if (pa >= K68_SHARED_EXEC_PA) return (void *)(K68_SHARED_EXEC_VA + (pa - K68_SHARED_EXEC_PA));
    return (void *)(uintptr_t)pa;
}

/* Freestanding string/mem helpers */
void  *k68_memset(void *d, int c, size_t n);
void  *k68_memcpy(void *d, const void *s, size_t n);
int    k68_memcmp(const void *a, const void *b, size_t n);
size_t k68_strlen(const char *s);
int    k68_strcmp(const char *a, const char *b);
int    k68_stricmp(const char *a, const char *b);
int    k68_strncmp(const char *a, const char *b, size_t n);
int    k68_strnicmp(const char *a, const char *b, size_t n);
char  *k68_strcpy(char *d, const char *s);
char  *k68_strncpy(char *d, const char *s, size_t n);
char  *k68_strcat(char *d, const char *s);
char  *k68_strchr(const char *s, int c);
char  *k68_strstr(const char *hay, const char *ndl);
int    k68_atoi(const char *s);
long   k68_strtol(const char *s, char **end, int base);
int    k68_vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap);
int    k68_snprintf(char *buf, size_t sz, const char *fmt, ...);

/* Kernel Heap & Shared Exec Pool */
void   k68_heap_init(void);
void  *k68_malloc(size_t n);
void  *k68_zalloc(size_t n);
void   k68_free(void *p);

void   exec_mem_init(void);
APTR   exec_alloc_mem(ULONG size, ULONG flags);
void   exec_free_mem(APTR ptr, ULONG size);
APTR   exec_alloc_vec(ULONG size, ULONG flags);
void   exec_free_vec(APTR ptr);
void   exec_add_library(struct Library *lib);
ULONG  exec_avail_mem(ULONG flags);

/* Console (GOP Framebuffer + ANSI/CSI + Serial Mirror + USB HID + Serial RX) */
void kcon_init(void);
void kcon_putc(char c);
void kcon_puts(const char *s);
void kcon_printf(const char *fmt, ...);
void kcon_set_colors(uint32_t fg, uint32_t bg);
void kcon_clear(void);
int  kcon_getc(void);          /* blocking: polls USB HID + Serial RX */
int  kcon_try_getc(void);      /* non-blocking */
int  kcon_readline(char *buf, int max_len);
void kcon_set_gui_sink(void (*putc_fn)(char), void (*clear_fn)(void), int (*try_getc_fn)(void));
int  kcon_gui_active(void);
uint32_t k68_pv_buf_to_pa(const void *ptr);
void kcon_serial_putc_raw(char c);
int  kcon_serial_try_getc(void);
void kcon_capture_push(char *buf, size_t cap, size_t *out_len, int discard_only);
void kcon_capture_pop(void);
void kcon_input_push(const char *buf, size_t len);
void kcon_input_pop(void);
int  kcon_capture_active(void);
int  kcon_input_active(void);
int  kcon_input_read_all(char *out, size_t cap, size_t *out_len);
void kcon_putc_direct(char c);

/* Exec Core Lists, Ports, Messages, Libraries, Devices */
void exec_init(void);
void exec_new_list(struct List *l, UBYTE type);
void exec_new_minlist(struct MinList *ml);
void exec_add_tail(struct List *l, struct Node *n);
void exec_add_head(struct List *l, struct Node *n);
void exec_remove(struct Node *n);
struct Node *exec_find_name(struct List *l, const char *name);
struct Task *exec_find_task(const char *name);
BYTE exec_set_task_pri(struct Task *t, LONG pri);
void exec_signal_task(struct Task *t, ULONG sigSet);
struct MsgPort *exec_create_port(const char *name, BYTE pri);
struct MsgPort *exec_create_sys_port(const char *name, BYTE pri);
void exec_delete_port(struct MsgPort *mp);
void exec_put_msg(struct MsgPort *mp, struct Message *msg);
struct Message *exec_get_msg(struct MsgPort *mp);
struct Message *exec_wait_port(struct MsgPort *mp);
struct MsgPort *exec_find_port(const char *name);
void exec_reply_msg(struct Message *msg);
struct Library *exec_open_library(const char *name, ULONG ver);
struct Library *exec_old_open_library(const char *name);
void exec_close_library(struct Library *lib);
void exec_register_library(const char *name, UWORD ver, UWORD rev, const char *id, APTR lvo_table, UWORD neg_sz);
void exec_register_device(const char *name, UWORD ver, UWORD rev, const char *id);
void exec_register_resource(const char *name, UWORD ver, UWORD rev, const char *id);
struct Resident *exec_find_resident(const char *name);
APTR exec_init_resident(struct Resident *res, ULONG segList);
void exec_register_resident(const char *name, const char *id, UBYTE ver, UBYTE type, BYTE pri);
APTR exec_create_pool(ULONG memFlags, ULONG puddleSize, ULONG threshSize);
void exec_delete_pool(APTR poolHeader);
APTR exec_alloc_pooled(APTR poolHeader, ULONG memSize);
void exec_free_pooled(APTR poolHeader, APTR mem, ULONG memSize);
LONG exec_open_device(const char *devName, ULONG unitNum, struct IORequest *ior, ULONG flags);
void exec_close_device(struct IORequest *ior);
LONG exec_do_io(struct IORequest *ior);
void exec_send_io(struct IORequest *ior);
struct IORequest *exec_check_io(struct IORequest *ior);
LONG exec_wait_io(struct IORequest *ior);
LONG exec_abort_io(struct IORequest *ior);
APTR exec_open_resource(const char *resName);
void exec_init_semaphore(struct SignalSemaphore *ss);
void exec_obtain_semaphore(struct SignalSemaphore *ss);
void exec_release_semaphore(struct SignalSemaphore *ss);
LONG exec_attempt_semaphore(struct SignalSemaphore *ss);
struct SignalSemaphore *exec_find_semaphore(const char *name);
void exec_add_semaphore(struct SignalSemaphore *ss);
void exec_rem_semaphore(struct SignalSemaphore *ss);
APTR exec_set_function(struct Library *lib, LONG lvo, APTR newFn);
ULONG exec_sum_library(struct Library *lib);
APTR exec_raw_do_fmt(const char *fmt, APTR dataStream, APTR putChProc, APTR putChData);
extern struct ExecBase *g_sysbase;
extern void k68_pflusha_asm(void);
extern void k68_pflush_page_asm(uint32_t va);

/* dos.library v47.3 reusable pattern & ReadArgs engines (reused by Phase 5 shell) */
void dos_lib_init(void);
LONG dos_parse_pattern(const char *pat, char *buf, LONG buflen, BOOL nocase);
BOOL dos_match_pattern(const char *parsed, const char *str, BOOL nocase);
APTR dos_read_args(const char *tmpl, LONG *array, const char *cmdline);
void dos_free_args(APTR rdargs);
void dos_set_ioerr(LONG err);
LONG dos_ioerr(void);
LONG dos_Fault(LONG code, const char *hdr, STRPTR buf, LONG len);

/* DOS mount-spec registry (Mount / DOSDrivers / MountList / DosList / DeviceProc) */
typedef struct dos_mount_spec {
    char     dev_name[24];    /* e.g. "PIPE", "RAD", "CD0", "DAC0" (no trailing ':') */
    char     handler[64];     /* e.g. "L:Queue-Handler" */
    char     filesystem[64];  /* e.g. "L:CrossDOSFileSystem" */
    char     device[64];      /* e.g. "trackfile.device", "ramdrive.device" */
    ULONG    unit;
    ULONG    flags;
    ULONG    stack_size;
    LONG     priority;
    LONG     globvec;
    ULONG    surfaces;
    ULONG    blocks_per_track;
    ULONG    block_size;
    ULONG    low_cyl;
    ULONG    high_cyl;
    ULONG    buffers;
    ULONG    buf_mem_type;
    ULONG    max_transfer;
    ULONG    mask;
    ULONG    reserved;
    ULONG    prealloc;
    ULONG    dos_type;
    ULONG    activate;
    LONG     boot_pri;
    char     startup[64];
    ULONG    control;
    ULONG    is_filesystem;
} dos_mount_spec_t;

int  dos_register_mount_entry(const dos_mount_spec_t *spec);
int  dos_unmount_dev_entry(const char *dev_name);
int  dos_mounted_dev_count(void);
int  dos_mounted_dev_get(int idx, dos_mount_spec_t *out);
int  dos_find_mounted_dev(const char *dev_name, dos_mount_spec_t *out);

/* Device/Resource dispatch hooks implemented in sys_libs_devices.c / os32_libs_ext.c */
void sys_dev_init_base(const char *devName, struct Device *dev);
LONG sys_dev_open_unit(const char *devName, struct Device *dev, ULONG unitNum, struct IORequest *ior, ULONG flags);
void sys_dev_close_unit(const char *devName, struct Device *dev, struct IORequest *ior);
ULONG sys_dev_unit_num(const struct Unit *u);
LONG sys_dev_dispatch(const char *devName, struct IORequest *ior);
ULONG timer_ReadEClock(struct EClockVal *dest);
void  timer_GetSysTime(struct k68_timeval *dest);
void audio_dev_close(struct IORequest *ior);
LONG audio_dev_abort_io(struct IORequest *ior);
void exec_begin_io(struct IORequest *ior);
void sys_libs_register_all(void);
int  tf_unit_rw(int unit, int is_write, uint64_t byte_off, void *buf, uint32_t len, uint32_t *out_done);
int  tf_unit_get_info(int unit, int *has_media, int *is_ro, uint32_t *media_size, uint32_t *chgnum);
void tf_unit_eject_notify(int unit);

/* 68060 MMU & Physical Frame Allocator (POSIX Isolation + COW fork!) */
void     mmu68_init(void);
uint32_t mmu68_total_frames(void);
uint32_t mmu68_free_frames(void);
uint32_t mmu68_alloc_frame(void);
void     mmu68_free_frame(uint32_t pa);
void     mmu68_ref_frame(uint32_t pa);
uint32_t mmu68_create_user_space(void);
void     mmu68_free_user_space(uint32_t urp);
int      mmu68_map_user_page(uint32_t urp, uint32_t va, uint32_t pa, bool writable);
int      mmu68_map_user_page_noflush(uint32_t urp, uint32_t va, uint32_t pa, bool writable);
int      mmu68_map_user_page_shared(uint32_t urp, uint32_t va, uint32_t pa, bool writable);
int      mmu68_map_user_page_shared_noflush(uint32_t urp, uint32_t va, uint32_t pa, bool writable);
void     mmu68_unmap_user_page_noflush(uint32_t urp, uint32_t va);
uint32_t mmu68_translate_pa(uint32_t urp, uint32_t va);
void     mmu68_unmap_user_page(uint32_t urp, uint32_t va);
int      mmu68_protect_user_page(uint32_t urp, uint32_t va, bool writable);
int      mmu68_protect_user_page_noflush(uint32_t urp, uint32_t va, bool writable);
int      mmu68_protect_user_page_prot(uint32_t urp, uint32_t va, bool readable, bool writable);
int      mmu68_protect_user_page_prot_noflush(uint32_t urp, uint32_t va, bool readable, bool writable);
uint32_t mmu68_clone_cow(uint32_t src_urp);
int      mmu68_resolve_cow(uint32_t urp, uint32_t fa);
int      mmu68_translate_user(uint32_t urp, uint32_t va, bool write, uint32_t *out_pa);
int      copy_from_user(uint32_t urp, void *dst, uint32_t uva, size_t n);
int      copy_to_user(uint32_t urp, uint32_t uva, const void *src, size_t n);
int      copy_str_from_user(uint32_t urp, char *dst, uint32_t uva, size_t max);
int      mmu68_handle_access_fault(uint32_t fa, uint32_t fslw, uint32_t pc, const uint32_t *regs);
void     mmu68_switch_urp(uint32_t urp);
uint32_t mmu68_current_urp(void);
int      mmu68_map_super_range(uint32_t va, uint32_t pa, uint32_t len);
void     mmu68_unmap_super_range(uint32_t va, uint32_t len);
uint32_t mmu68_get_page_props(uint32_t urp, uint32_t va);
int      mmu68_set_page_props(uint32_t urp, uint32_t va, uint32_t size, uint32_t flags, uint32_t mask);
void     mmu68_flush_all(void);
int      exec_mem_add_fast_region(void *base, uint32_t size);
int      exec_mem_remove_fast_region(void);
uint32_t exec_fast_total(void);
uint32_t exec_fast_free(void);
uint32_t exec_fast_base(void);
uint32_t exec_shared_total(void);
uint32_t exec_shared_free(void);

/* Block Device Layer (backed by PV_BLK: NVMe, AHCI, USB MSC) */
#define K68_MAX_BLKDEVS   16
#define K68_DEV_DISK      0U
#define K68_DEV_USB_STICK 1U
#define K68_DEV_SD        2U
#define K68_DEV_USB_HDD   3U
#define K68_DEV_OPTICAL   4U

typedef struct {
    char     name[24];
    char     model[40];
    uint64_t total_sectors;
    uint32_t sector_size;
    int      pv_index;
    bool     read_only;
    bool     removable;
    bool     present;
    uint8_t  dev_type;
    fs_bdev_t bdev;
} k68_disk_t;
void k68_blk_init(void);
int  k68_blk_count(void);
k68_disk_t *k68_blk_get(int idx);
k68_disk_t *k68_blk_find(const char *name);
int  k68_blk_flush(k68_disk_t *dk);
int  k68_blk_eject(k68_disk_t *dk);

/* Unified VFS + AmigaDOS Volumes & Assigns */
#define K68_MAX_MOUNTS 24
typedef struct {
    char       dev_name[16];  /* e.g. "DH0", "USB0", "SD0", "CD0", "DF0", "ARC0" */
    char       mount_path[32];/* e.g. "/sys", "/mnt/usb0", "/mnt/cd0" */
    char       disk_name[24]; /* e.g. "usb0", "nvme0n1", "cd0", "image" */
    uint64_t   part_lba;
    uint64_t   part_secs;
    fs_bdev_t  bdev;
    fs_mount_t *mnt;
    bool       is_sys;
    bool       is_virtual;
    bool       removable;
    uint8_t    dev_type;
    char       backing_path[192];
    void      *virt_ctx;
    void     (*virt_cleanup)(void *ctx);
    uint32_t   buffers;
    bool       write_locked;
    char       lock_passkey[32];
} k68_mount_t;

#define K68_ASSIGN_MAX_EXTRA 12

typedef struct {
    char name[24];      /* e.g. "C", "S", "LIBS", "SYS" */
    char target[96];    /* Primary POSIX path e.g. "/sys/C" */
    char extra[K68_ASSIGN_MAX_EXTRA][96];  /* Multi-assign targets (ASSIGN ADD) */
    int  extra_cnt;
    bool is_defer;
    bool is_path;
} k68_assign_t;

uint32_t k68_rtc_now_sec(void);
void     k68_rtc_set_offset(int64_t delta_sec);
int64_t  k68_rtc_get_offset(void);
void vfs_init(void);
void vfs_rescan_and_mount(void);
int  vfs_poll_hotplug(bool force);
int  vfs_flush_volume(const char *dev_or_path);
int  vfs_eject(const char *dev_or_path, char *msg_out, size_t msg_cap);
const char *vfs_dev_type_name(uint8_t dev_type);
int  vfs_mount_partition(const char *dev_name, const char *mnt_path, k68_disk_t *dk, uint64_t lba, uint64_t secs);
k68_mount_t *vfs_alloc_mount_slot(void);
int  vfs_commit_mount_slot(k68_mount_t *m);
int  vfs_remove_mount_slot(int idx);
int  vfs_mount_container(const char *image_path, const char *dev_name_opt,
                         int part_idx, bool read_only,
                         char *out_dev, size_t out_dev_sz,
                         char *out_mp, size_t out_mp_sz);
int  vfs_unmount(const char *dev_or_path);
int  vfs_list_virtual_mounts(char *buf, size_t bufsz);
extern const fs_driver_t g_archive_fs_driver;
extern const fs_driver_t g_gdrive_driver;
int  cmd_gdriveprefs(const char *args);
int  cmd_mountgdrive(const char *args);
int  cmd_bp7ide(const char *args);
int  cmd_bpc(const char *args);
int  cmd_tpc(const char *args);
int  cmd_fpc(const char *args);
void gdrive_vfs_auto_sync_if_dirty(void);
bool gdrive_vfs_is_mounted(void);
int  gdrive_vfs_pending_ops(void);
void gdrive_vfs_set_auto_sync(bool on);
bool posix_in_user_syscall(void);
int  vfs_translate_path(const char *in_path, const char *cwd, char *out_posix, size_t out_sz);
int  vfs_mount_count(void);
k68_mount_t *vfs_get_mount(int idx);
int  vfs_assign_set(const char *name, const char *target_amiga_or_posix, const char *cwd);
int  vfs_assign_set_flags(const char *name, const char *target_amiga_or_posix, const char *cwd, bool is_defer, bool is_path);
int  vfs_assign_add(const char *name, const char *target_amiga_or_posix, const char *cwd);
int  vfs_assign_remove(const char *name);
int  vfs_assign_count(void);
int  vfs_assign_get(int idx, k68_assign_t *out);
int  vfs_assign_list(k68_assign_t *out, int max);
int  vfs_relabel(const char *drive_or_path, const char *new_label);
int  vfs_set_lock(const char *drive, bool lock_on, const char *passkey);
int  vfs_set_buffers(const char *drive, int delta, uint32_t *out_bufs);
int  pfs3_set_volume_label(fs_mount_t *m, const char *label);

int  vfs_stat(const char *path, fs_stat_t *st);
int  vfs_lstat(const char *path, fs_stat_t *st);
int  vfs_stat_posix(const char *path, fs_stat_t *st, bool follow_links);
int  vfs_symlink(const char *target, const char *linkpath);
int  vfs_readlink(const char *path, char *buf, uint32_t bufsz);
int  vfs_chmod(const char *path, uint32_t mode);
int  vfs_set_mtime(const char *path, uint64_t mtime);
int  vfs_set_prot(const char *path, uint32_t amiga_prot);
int  vfs_set_owner(const char *path, uint32_t uid, uint32_t gid);
int  vfs_sync_all(void);
int  vfs_truncate(const char *path, uint64_t size);
int  vfs_readdir(const char *path, fs_dirent_t *ents, int max_e);
int  vfs_read_at(const char *path, uint64_t off, void *buf, uint32_t len, uint32_t *out_len);
int  vfs_write_at(const char *path, uint64_t off, const void *buf, uint32_t len, uint32_t *out_wr);
int  vfs_read_all(const char *path, void *buf, uint32_t max_len, uint32_t *out_len);
int  vfs_write_all(const char *path, const void *buf, uint32_t len);
int  vfs_mkdir(const char *path);
int  vfs_unlink(const char *path);
int  vfs_rmdir(const char *path);
int  vfs_rename(const char *oldp, const char *newp);
int  vfs_rename_posix(const char *oldp, const char *newp, uint32_t flags);
int  vfs_set_comment(const char *path, const char *comment);
int  vfs_statfs(const char *path, uint64_t *total_bytes, uint64_t *free_bytes);
int  vfs_get_mount_info(int idx, char *dev_out, char *mnt_out, const char **fsname_out);
int  kcon_has_key(void);

/* Unified Task / POSIX Process + TRAP #0 Syscall Dispatcher */
typedef struct __attribute__((packed)) {
    uint32_t d[8];       /* offset 0..31 */
    uint32_t a[7];       /* offset 32..59 */
    uint32_t usp;        /* offset 60 */
    uint16_t sr;         /* offset 64 */
    uint16_t fvo;        /* offset 66 (exception format/vector word) */
    uint32_t pc;         /* offset 68 */
    uint32_t fa;         /* offset 72 (access fault address if fmt 4) */
    uint32_t fslw;       /* offset 76 (access fault FSLW if fmt 4) */
} trapframe_t;

void sched68_init(void);
void     k68_timer_tick(void);
uint64_t k68_uptime_ms(void);
void k68_save_fpu(uint8_t *buf);
void k68_restore_fpu(const uint8_t *buf);
trapframe_t *posix_syscall_trap(trapframe_t *tf);
trapframe_t *posix_timer_preempt_trap(trapframe_t *tf);
trapframe_t *mmu68_handle_fault_trap(trapframe_t *tf);
trapframe_t *posix_cpu_exception_trap(trapframe_t *tf);
uint32_t posix_syscall(uint32_t nr, uint32_t d1, uint32_t d2, uint32_t d3, uint32_t d4, uint32_t d5, uint32_t a0);
int  elf32_m68k_exec(const char *posix_path, int argc, char **argv);
int  posix_spawn_async(const char *path, const char *args);
bool posix_has_runnable(void);
typedef struct k68_proc_info {
    uint32_t pid;
    uint32_t ppid;
    int      state;
    uint32_t mem_kb;
    char     comm[32];
    char     exe_path[128];
} k68_proc_info_t;
int  posix_list_procs(k68_proc_info_t *out, int max_cnt);
int  posix_kill_pid(uint32_t pid, int sig);
int  posix_proc_count(void);
bool posix_in_user_syscall(void);
int  posix_enter_scheduler(void);
int  hunk_amiga_exec(const char *path, const char *args);
int  exec_any_binary(const char *path, const char *args);

/* AmigaDOS 3.1 Shell, ENV, Aliases, Resident, Script Engine */
void dos_init(void);
int  dos_run_command_line(const char *line);
void dos_shell_loop(void);
int  dos_get_var(const char *name, char *out, size_t sz, int global);
int  dos_set_var(const char *name, const char *val, int global);
int  dos_unset_var(const char *name, int global);
extern char g_cwd[256];
extern char g_prompt[64];
extern int  g_last_rc;
extern int  g_failat;
extern int  g_ioerr;

/* Built-in Clean-Room ARexx / REXX Engine & RexxMast */
void arexx_init(void);
int  arexx_exec_string(const char *script, const char *argstr, char *result_out, size_t res_sz);
int  arexx_exec_file(const char *path, const char *argstr, char *result_out, size_t res_sz);
int  arexx_send_to_port(const char *port_name, const char *cmd, char *reply_out, size_t rsz);

/* OS Plugin Framework (AMPL ABI) */
typedef struct {
    char name[32];
    char version[16];
    char kind[16];     /* "DOS", "DATATYPE", "AREXX", "WORKBENCH" */
    char cmd_name[24]; /* command added when loaded */
    bool loaded;
    uint8_t *code_buf;
    uint32_t code_sz;
    int (*entry)(const char *args);
} ampl_plugin_t;
void plugins_init(void);
int  plugins_load(const char *path);
int  plugins_unload(const char *name);
int  plugins_count(void);
const ampl_plugin_t *plugins_get(int idx);
int  plugins_try_run_cmd(const char *cmd, const char *args);

/* Early Stage-1 Storage & System Tools */
int cmd_hdpart(const char *args);
int cmd_format(const char *args);
int cmd_hdinstall(const char *args);
int cmd_hdtoolbox(const char *args);
int cmd_kmodctl(const char *args);
int cmd_pluginctl(const char *args);
int cmd_posixsh(const char *args);

/* Clean-room printer.device spooler & Prefs/Printer API (default: Graphics PDF 1.4) */
#include "libraries/printer_vendors.h"

#define PRN_COLOR_AUTO_RGB   0U
#define PRN_COLOR_GRAY8      1U
#define PRN_COLOR_MONO1      2U
#define PRN_COLOR_FORCE_RGB  3U

typedef struct {
    uint8_t  driver_mode;      /* PRN_DRV_* (0=PDF default, 1..3 legacy, 4..9 Epson/HP/Canon) */
    uint8_t  paper_size;       /* 0=A4, 1=US Letter, 2=Fanfold */
    uint8_t  orientation;      /* 0=Portrait, 1=Landscape */
    uint8_t  quality;          /* 0=Draft (150 DPI), 1=Letter/High (300 DPI) */
    uint8_t  color_mode;       /* 0=Colour Auto, 1=Mono Gray8, 2=Mono 1-bit B&W, 3=Force RGB24 */
    uint8_t  dither_mode;      /* 0=Ordered Bayer, 1=Threshold, 2=Halftone */
    uint8_t  margin_pt;        /* 18, 36 (default), 54, 72 */
    uint8_t  copies;           /* 1..5 (default 1) */
    uint8_t  preview;          /* 0=Off, 1=Show Print Preview (default 1) */
    uint8_t  reserved[3];
    char     output_path[128]; /* Default "/tmp/PrintSpool/output.pdf" */
    /* Extended fields appended at offset 140 for backward compatibility with legacy printer.prefs */
    uint8_t  transport;        /* PRN_TRANS_* (0=File, 1=USB, 2=WiFi IPP, 3=Raw9100, 4=BJNP) */
    uint8_t  wifi_proto;       /* Reserved / mirror of IPP/Raw9100/BJNP protocol */
    uint16_t net_port;         /* 631 (IPP), 9100 (Raw), 8611 (BJNP) */
    char     net_host[64];     /* WiFi printer IPv4 or hostname */
    char     ipp_path[64];     /* Default "/ipp/print" */
    char     model_hint[48];   /* Detected IEEE-1284 / mDNS model name */
} k68_prn_prefs_t;

struct prn_pdf_result;

void prn_reset_default_prefs(k68_prn_prefs_t *out);
void prn_get_prefs(k68_prn_prefs_t *out);
void prn_set_prefs(const k68_prn_prefs_t *in);
int  prn_resolve_effective_target(k68_prn_prefs_t *pp, char *status_out, size_t status_sz);
int  prn_save_prefs_iff(const k68_prn_prefs_t *in);
void prn_get_last_job(char *path_out, size_t path_sz, struct prn_pdf_result *res_out);
void prn_get_last_source(char *src_out, size_t src_sz, k68_prn_prefs_t *prefs_out);
int  prn_reset(char *status_out, size_t status_sz);
int  prn_write_job_ex(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                      const char *out_override, const k68_prn_prefs_t *prefs_override,
                      char *out_path_used, size_t out_path_sz,
                      struct prn_pdf_result *res_out,
                      char *summary_out, size_t summary_sz);
int  prn_write_job(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                   char *summary_out, size_t summary_sz);
int  prn_graphic_dump_ex(const uint32_t *argb, uint32_t w, uint32_t h,
                         const char *out_override, const k68_prn_prefs_t *prefs_override,
                         char *out_path_used, size_t out_path_sz,
                         struct prn_pdf_result *res_out,
                         char *summary_out, size_t summary_sz);
int  prn_graphic_dump(const uint32_t *argb, uint32_t w, uint32_t h,
                      char *summary_out, size_t summary_sz);
int  prn_print_test_page(const char *out_override, const k68_prn_prefs_t *prefs_override,
                         char *out_path_used, size_t out_path_sz,
                         struct prn_pdf_result *res_out,
                         char *summary_out, size_t summary_sz);
bool prn_toggle_cmd_redirect(void);
void prn_get_stats(uint32_t *out_bytes, uint32_t *out_jobs, bool *out_redirect);
int  cmd_printfiles(const char *args);
int  cmd_graphicdump(const char *args);
int  cmd_initprinter(const char *args);
int  cmd_printpreview(const char *args);
int  cmd_printdialog(const char *args);
int  cmd_printerprefs(const char *args);
int  cmd_midictl(const char *args);
int  cmd_midiplay(const char *args);
int  cmd_midiprefs(const char *args);
int  cmd_scanner(const char *args);
int  cmd_scannerprefs(const char *args);
int  cmd_scan(const char *args);
int  cmd_downloadsprefs(const char *args);
int  cmd_downloads(const char *args);
int  cmd_amigaweb(const char *args);
int  cmd_mui(const char *args);
int  cmd_psi(const char *args);
struct Library *hunk_load_library(const char *path);
struct Device  *hunk_load_device(const char *path);
BPTR            hunk_load_seglist(const char *path);
BPTR            hunk_load_seglist_at(const char *path, uint32_t start_off, BPTR hunk_table_bptr);
void            hunk_free_seglist(BPTR seg);
int             hunk_amiga_exec_wb(const char *path, const char *arg_path_opt);
struct Process *exec_root_process(void);
void            exec_expunge_unused_libs(void);
void            exec_forbid(void);
void            exec_permit(void);
void            exec_disable(void);
void            exec_enable(void);
int             exec_yield(void);
int             exec_yield_any(void);
void            exec_coop_yield_if_due(uint32_t quantum_ms);
void            exec_delay_ms(uint32_t ms);
int             exec_has_other_tasks(void);
int             exec_is_root_task(void);
void            exec_task_finish(LONG rc);
struct Task    *exec_spawn_kernel_task(const char *name, BYTE pri, uint32_t stack_sz,
                                       void (*entry_fn)(void *arg), void *arg);
int             exec_sched_spawn_process(struct Process *child, void *entry_pc,
                                         uint8_t *stk, uint32_t ssz, uint32_t *segarr,
                                         const char *arg_ptr, uint32_t arg_len,
                                         BPTR unload_seg);
void            dos_task_ctx_save(char *cwd_out, size_t cap, LONG *ioerr_out);
void            dos_task_ctx_restore(const char *cwd_in, LONG ioerr_in);
BPTR            dos_Input(void);
BPTR            dos_Output(void);
BPTR            dos_Lock(const char *name, LONG type);
void            dos_UnLock(BPTR lock);
BOOL            dos_Examine(BPTR lock, APTR fib);
BOOL            dos_ExNext(BPTR lock, APTR fib);
LONG            dos_DeleteFile(const char *name);
ULONG           dos_CheckSignal(ULONG mask);
BPTR            dos_CurrentDir(BPTR lock);
BPTR            dos_LoadSeg(const char *name);
BOOL            dos_UnLoadSeg(BPTR seg);
LONG            dos_RunCommand(BPTR seg, LONG stack, const char *paramptr, LONG paramlen);
void            dos_SetProgramName(const char *name);
BOOL            dos_GetProgramName(STRPTR buf, LONG len);
STRPTR          dos_SetArgStr(const char *str);
STRPTR          dos_GetArgStr(void);
BPTR            dos_SetProgramDir(BPTR lock);
BPTR            dos_GetProgramDir(void);
ULONG           sys_clip_read(int unit, ULONG offset, void *data, ULONG len);
ULONG           sys_clip_write(int unit, ULONG offset, const void *data, ULONG len);
UWORD           inp_PeekQualifier(void);
BOOL            reaction_has_active_windows(void);
void mui_init(void);
int  mui_has_active_apps(void);
void mui_tick_all(void);

/* Kickstart 3.1 ROM Builder Table Initializer */
void kickstart_register_all_modules(void);

#endif /* AMIGAOS68K_K68_KERNEL_H */
