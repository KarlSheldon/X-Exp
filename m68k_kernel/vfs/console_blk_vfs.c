#include "k68_kernel.h"
#include <stdarg.h>

/* ==================== Console (GOP FB + ANSI/CSI + Serial + USB HID) ==================== */
static uint32_t g_con_fg = 0xFFFFFFFFU;
static uint32_t g_con_bg = 0xFF0055AAU; /* Classic Amiga Workbench Blue! */

static void (*g_gui_putc)(char) = NULL;
static void (*g_gui_clear)(void) = NULL;
static int  (*g_gui_try_getc)(void) = NULL;

void kcon_set_gui_sink(void (*putc_fn)(char), void (*clear_fn)(void), int (*try_getc_fn)(void)) {
    g_gui_putc = putc_fn;
    g_gui_clear = clear_fn;
    g_gui_try_getc = try_getc_fn;
}

int kcon_gui_active(void) {
    return g_gui_putc != NULL;
}

void kcon_serial_putc_raw(char c) {
    if (c == '\n') pv_w32(KPV_SER_BASE + 0x00, '\r');
    pv_w32(KPV_SER_BASE + 0x00, (uint8_t)c);
}

int kcon_serial_try_getc(void) {
    uint32_t s = pv_r32(KPV_SER_BASE + 0x04);
    if (s != 0xFFFFFFFFU) {
        if (s == '\r') return '\n';
        return (int)(s & 0xFF);
    }
    return -1;
}

void kcon_init(void) {
    kcon_set_colors(0xFFFFFFFFU, 0xFF0055AAU);
    kcon_clear();
}

void kcon_set_colors(uint32_t fg, uint32_t bg) {
    g_con_fg = fg; g_con_bg = bg;
    pv_w32(KPV_FB_BASE + 0x20, fg);
    pv_w32(KPV_FB_BASE + 0x24, bg);
}

void kcon_clear(void) {
    if (g_gui_clear) { g_gui_clear(); return; }
    pv_w32(KPV_FB_BASE + 0x24, g_con_bg);
    pv_w32(KPV_FB_BASE + 0x0C, 1); /* clear */
}

#define KCON_REDIR_DEPTH 4
typedef struct {
    char   *buf;
    size_t  cap;
    size_t *out_len;
    int     discard_only;
} kcon_cap_t;
typedef struct {
    const char *buf;
    size_t      len;
    size_t      pos;
} kcon_in_t;

static kcon_cap_t g_cap_stk[KCON_REDIR_DEPTH];
static int        g_cap_depth = 0;
static kcon_in_t  g_in_stk[KCON_REDIR_DEPTH];
static int        g_in_depth = 0;

void kcon_capture_push(char *buf, size_t cap, size_t *out_len, int discard_only) {
    if (g_cap_depth >= KCON_REDIR_DEPTH) return;
    if (out_len) *out_len = 0;
    g_cap_stk[g_cap_depth].buf = buf;
    g_cap_stk[g_cap_depth].cap = cap;
    g_cap_stk[g_cap_depth].out_len = out_len;
    g_cap_stk[g_cap_depth].discard_only = discard_only;
    g_cap_depth++;
}

void kcon_capture_pop(void) {
    if (g_cap_depth > 0) g_cap_depth--;
}

void kcon_input_push(const char *buf, size_t len) {
    if (g_in_depth >= KCON_REDIR_DEPTH) return;
    g_in_stk[g_in_depth].buf = buf;
    g_in_stk[g_in_depth].len = len;
    g_in_stk[g_in_depth].pos = 0;
    g_in_depth++;
}

void kcon_input_pop(void) {
    if (g_in_depth > 0) g_in_depth--;
}

int kcon_capture_active(void) {
    return g_cap_depth > 0;
}

int kcon_input_active(void) {
    return g_in_depth > 0;
}

int kcon_input_read_all(char *out, size_t cap, size_t *out_len) {
    if (out_len) *out_len = 0;
    if (g_in_depth <= 0 || !out || cap == 0) return -1;
    kcon_in_t *in = &g_in_stk[g_in_depth - 1];
    size_t rem = (in->pos < in->len) ? (in->len - in->pos) : 0;
    size_t n = rem < cap ? rem : cap;
    if (n > 0) k68_memcpy(out, in->buf + in->pos, n);
    in->pos += n;
    if (out_len) *out_len = n;
    return 0;
}

void kcon_putc_direct(char c) {
    kcon_serial_putc_raw(c);
    if (g_gui_putc) {
        g_gui_putc(c);
        return;
    }
    /* Mirror to GOP framebuffer console */
    pv_w32(KPV_FB_BASE + 0x20, g_con_fg);
    pv_w32(KPV_FB_BASE + 0x24, g_con_bg);
    pv_w32(KPV_FB_BASE + 0x28, (uint8_t)c);
    pv_w32(KPV_FB_BASE + 0x0C, 5); /* console_putc */
}

void kcon_putc(char c) {
    if (g_cap_depth > 0) {
        kcon_cap_t *cf = &g_cap_stk[g_cap_depth - 1];
        if (!cf->discard_only && cf->buf && cf->out_len && *cf->out_len < cf->cap) {
            cf->buf[(*cf->out_len)++] = c;
        }
        return;
    }
    kcon_putc_direct(c);
}

void kcon_puts(const char *s) {
    while (s && *s) kcon_putc(*s++);
}

void kcon_printf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    k68_vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    kcon_puts(buf);
}

static int g_peek_ch = -1;

static int64_t g_rtc_offset_sec = 0;

void k68_rtc_set_offset(int64_t delta_sec) { g_rtc_offset_sec = delta_sec; }
int64_t k68_rtc_get_offset(void) { return g_rtc_offset_sec; }

uint32_t k68_rtc_now_sec(void) {
    int64_t t = (int64_t)pv_r32(KPV_RTC_BASE + 0x00) + g_rtc_offset_sec;
    return (t < 0) ? 0U : (uint32_t)t;
}

static int kcon_try_getc_hw(void) {
    if (g_gui_try_getc) return g_gui_try_getc();
    /* 1. Poll serial RX (QEMU automated stdin / serial console) */
    int sc = kcon_serial_try_getc();
    if (sc >= 0) return sc;
    /* 2. Poll USB HID keyboard (xHCI usb_hid.kmod!) */
    if (pv_r32(KPV_HID_BASE + 0x00) != 0) {
        uint32_t type = pv_r32(KPV_HID_BASE + 0x04);
        uint32_t key  = pv_r32(KPV_HID_BASE + 0x08);
        if (type == 1) { /* KEY_DOWN */
            char ch = (char)((key >> 8) & 0xFF);
            if (ch) return (int)(uint8_t)ch;
        }
    }
    return -1;
}

int kcon_has_key(void) {
    if (g_in_depth > 0) {
        kcon_in_t *in = &g_in_stk[g_in_depth - 1];
        return in->pos < in->len;
    }
    if (g_peek_ch >= 0) return 1;
    int ch = kcon_try_getc_hw();
    if (ch >= 0) { g_peek_ch = ch; return 1; }
    return 0;
}

int kcon_try_getc(void) {
    if (g_in_depth > 0) {
        kcon_in_t *in = &g_in_stk[g_in_depth - 1];
        if (in->pos < in->len) return (int)(uint8_t)in->buf[in->pos++];
        return -1;
    }
    if (g_peek_ch >= 0) {
        int ch = g_peek_ch;
        g_peek_ch = -1;
        return ch;
    }
    return kcon_try_getc_hw();
}

int kcon_getc(void) {
    if (g_in_depth > 0) {
        kcon_in_t *in = &g_in_stk[g_in_depth - 1];
        if (in->pos < in->len) return (int)(uint8_t)in->buf[in->pos++];
        return '\n';
    }
    for (;;) {
        int ch = kcon_try_getc();
        if (ch >= 0) return ch;
        /* Light pause to keep QEMU responsive */
        for (volatile int i = 0; i < 200; i++) {}
    }
}

int kcon_readline(char *buf, int max_len) {
    int pos = 0;
    int redir = (g_in_depth > 0);
    for (;;) {
        int ch = kcon_getc();
        if (ch == '\r' || ch == '\n') {
            if (!redir) kcon_putc('\n');
            buf[pos] = '\0';
            return pos;
        } else if (ch == '\b' || ch == 127) {
            if (pos > 0) {
                pos--;
                if (!redir) kcon_putc('\b');
            }
        } else if (ch >= 32 && ch < 127 && pos < max_len - 1) {
            buf[pos++] = (char)ch;
            if (!redir) kcon_putc((char)ch);
        }
    }
}

/* ==================== Block Layer (PV_BLK: NVMe, AHCI, USB MSC) ==================== */
static k68_disk_t g_disks[K68_MAX_BLKDEVS];
static int g_disk_count = 0;

uint32_t k68_pv_buf_to_pa(const void *ptr) {
    uint32_t va = (uint32_t)(uintptr_t)ptr;
    if (va >= K68_SHARED_EXEC_VA && va < K68_SHARED_EXEC_VA + K68_SHARED_EXEC_SZ) {
        return K68_SHARED_EXEC_PA + (va - K68_SHARED_EXEC_VA);
    }
    if (va >= K68_PHYS_WIN_VA + K68_POSIX_POOL_PA && va < K68_PHYS_WIN_VA + K68_POSIX_POOL_PA + K68_POSIX_POOL_MAX) {
        return va - K68_PHYS_WIN_VA;
    }
    return va;
}

static inline uint32_t pv_buf_to_pa(const void *ptr) {
    return k68_pv_buf_to_pa(ptr);
}

static uint8_t g_pv_blk_bounce[32768];

static inline int pv_is_hmem_va(const void *ptr) {
    uint32_t va = (uint32_t)(uintptr_t)ptr;
    return (va >= 0x80000000U && va < 0xCF000000U);
}

static int pv_bdev_read(fs_bdev_t *bd, uint64_t lba, uint32_t count, void *buf) {
    k68_disk_t *dk = (k68_disk_t *)bd->ctx;
    uint32_t done = 0;
    uint8_t *dst = (uint8_t *)buf;
    uint32_t ssz = bd->sector_size ? bd->sector_size : 512U;
    uint32_t max_ch = (uint32_t)(sizeof(g_pv_blk_bounce) / ssz);
    if (max_ch > 64U) max_ch = 64U;
    if (max_ch == 0U) max_ch = 1U;
    int bounce = pv_is_hmem_va(buf);
    while (done < count) {
        uint32_t ch = count - done;
        if (ch > max_ch) ch = max_ch;
        pv_w32(KPV_BLK_BASE + 0x04, (uint32_t)dk->pv_index);
        pv_w32(KPV_BLK_BASE + 0x14, (uint32_t)(lba + done));
        pv_w32(KPV_BLK_BASE + 0x18, (uint32_t)((lba + done) >> 32));
        pv_w32(KPV_BLK_BASE + 0x1C, ch);
        pv_w32(KPV_BLK_BASE + 0x20, bounce ? pv_buf_to_pa(g_pv_blk_bounce) : pv_buf_to_pa(dst + done * ssz));
        pv_w32(KPV_BLK_BASE + 0x24, 1); /* READ */
        if (pv_r32(KPV_BLK_BASE + 0x28) != 0) return -1;
        if (bounce) k68_memcpy(dst + done * ssz, g_pv_blk_bounce, (size_t)ch * ssz);
        done += ch;
    }
    return 0;
}

static int pv_bdev_write(fs_bdev_t *bd, uint64_t lba, uint32_t count, const void *buf) {
    k68_disk_t *dk = (k68_disk_t *)bd->ctx;
    uint32_t done = 0;
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t ssz = bd->sector_size ? bd->sector_size : 512U;
    uint32_t max_ch = (uint32_t)(sizeof(g_pv_blk_bounce) / ssz);
    if (max_ch > 64U) max_ch = 64U;
    if (max_ch == 0U) max_ch = 1U;
    int bounce = pv_is_hmem_va(buf);
    while (done < count) {
        uint32_t ch = count - done;
        if (ch > max_ch) ch = max_ch;
        if (bounce) k68_memcpy(g_pv_blk_bounce, src + done * ssz, (size_t)ch * ssz);
        pv_w32(KPV_BLK_BASE + 0x04, (uint32_t)dk->pv_index);
        pv_w32(KPV_BLK_BASE + 0x14, (uint32_t)(lba + done));
        pv_w32(KPV_BLK_BASE + 0x18, (uint32_t)((lba + done) >> 32));
        pv_w32(KPV_BLK_BASE + 0x1C, ch);
        pv_w32(KPV_BLK_BASE + 0x20, bounce ? pv_buf_to_pa(g_pv_blk_bounce) : pv_buf_to_pa(src + done * ssz));
        pv_w32(KPV_BLK_BASE + 0x24, 2); /* WRITE */
        if (pv_r32(KPV_BLK_BASE + 0x28) != 0) return -1;
        done += ch;
    }
    return 0;
}

static int pv_bdev_flush(fs_bdev_t *bd) {
    k68_disk_t *dk = (k68_disk_t *)bd->ctx;
    pv_w32(KPV_BLK_BASE + 0x04, (uint32_t)dk->pv_index);
    pv_w32(KPV_BLK_BASE + 0x24, 3);
    return (int)pv_r32(KPV_BLK_BASE + 0x28);
}

static uint32_t g_last_blk_gen = 0U;

static void k68_blk_load_slot(int i) {
    if (i < 0 || i >= K68_MAX_BLKDEVS) return;
    k68_disk_t *dk = &g_disks[i];
    k68_memset(dk, 0, sizeof(*dk));
    dk->pv_index = i;
    pv_w32(KPV_BLK_BASE + 0x04, (uint32_t)i);
    dk->sector_size = pv_r32(KPV_BLK_BASE + 0x08);
    if (!dk->sector_size) dk->sector_size = 512;
    uint32_t lo = pv_r32(KPV_BLK_BASE + 0x0C), hi = pv_r32(KPV_BLK_BASE + 0x10);
    dk->total_sectors = ((uint64_t)hi << 32) | lo;
    uint32_t fl = pv_r32(KPV_BLK_BASE + 0x2C);
    dk->read_only = (fl & 1U) != 0U;
    dk->removable = (fl & 2U) != 0U;
    dk->present   = (fl & 4U) != 0U;
    dk->dev_type  = (uint8_t)((fl >> 8) & 0xFFU);

    pv_w32(KPV_BLK_BASE + 0x20, (uint32_t)(uintptr_t)dk->name);
    pv_w32(KPV_BLK_BASE + 0x24, 4); /* copy name */
    pv_w32(KPV_BLK_BASE + 0x20, (uint32_t)(uintptr_t)dk->model);
    pv_w32(KPV_BLK_BASE + 0x24, 5); /* copy model */

    dk->bdev.total_sectors = dk->total_sectors;
    dk->bdev.sector_size   = dk->sector_size;
    dk->bdev.part_lba      = 0;
    dk->bdev.ctx           = dk;
    dk->bdev.read          = pv_bdev_read;
    dk->bdev.write         = pv_bdev_write;
    dk->bdev.flush         = pv_bdev_flush;
}

void k68_blk_init(void) {
    g_disk_count = 0;
    uint32_t n = pv_r32(KPV_BLK_BASE + 0x00);
    if (n > K68_MAX_BLKDEVS) n = K68_MAX_BLKDEVS;
    for (uint32_t i = 0; i < n; i++) {
        k68_blk_load_slot((int)i);
        g_disk_count++;
    }
    g_last_blk_gen = pv_r32(KPV_BLK_BASE + 0x30);
}

int k68_blk_count(void) { return g_disk_count; }
k68_disk_t *k68_blk_get(int idx) { return (idx >= 0 && idx < g_disk_count) ? &g_disks[idx] : NULL; }
k68_disk_t *k68_blk_find(const char *name) {
    for (int i = 0; i < g_disk_count; i++) if (k68_stricmp(g_disks[i].name, name) == 0) return &g_disks[i];
    return NULL;
}
int k68_blk_flush(k68_disk_t *dk) {
    if (!dk || !dk->present) return -1;
    if (dk->read_only) return 0;
    pv_w32(KPV_BLK_BASE + 0x04, (uint32_t)dk->pv_index);
    pv_w32(KPV_BLK_BASE + 0x24, 3);
    return (int)pv_r32(KPV_BLK_BASE + 0x28);
}
int k68_blk_eject(k68_disk_t *dk) {
    if (!dk) return -1;
    pv_w32(KPV_BLK_BASE + 0x04, (uint32_t)dk->pv_index);
    pv_w32(KPV_BLK_BASE + 0x24, 6);
    int rc = (int)pv_r32(KPV_BLK_BASE + 0x28);
    dk->present = false;
    return rc;
}

/* ==================== RAM: In-Memory Filesystem ==================== */
#define RAM_MAX_FILES 256
typedef struct {
    bool     used;
    bool     is_dir;
    bool     is_symlink;
    char     path[128];
    char     link_target[128];
    char     comment[64];
    uint32_t mode;
    uint32_t uid, gid;
    uint32_t amiga_prot;
    uint64_t mtime;
    uint8_t *data;
    uint32_t size;
    uint32_t cap;
} ram_node_t;
static ram_node_t g_ram_nodes[RAM_MAX_FILES];

static ram_node_t *ram_find_exact(const char *rel) {
    for (int i = 0; i < RAM_MAX_FILES; i++) {
        if (g_ram_nodes[i].used && k68_strcmp(g_ram_nodes[i].path, rel) == 0) return &g_ram_nodes[i];
    }
    return NULL;
}
static ram_node_t *ram_find(const char *rel) {
    ram_node_t *ex = ram_find_exact(rel);
    if (ex) return ex;
    for (int i = 0; i < RAM_MAX_FILES; i++) {
        if (g_ram_nodes[i].used && k68_stricmp(g_ram_nodes[i].path, rel) == 0) return &g_ram_nodes[i];
    }
    return NULL;
}
static bool ram_has_children(const char *rel) {
    size_t rl = k68_strlen(rel);
    for (int i = 0; i < RAM_MAX_FILES; i++) {
        if (!g_ram_nodes[i].used || k68_stricmp(g_ram_nodes[i].path, rel) == 0) continue;
        const char *np = g_ram_nodes[i].path;
        if (rl == 1 && rel[0] == '/' && np[0] == '/' && np[1] != '\0') return true;
        if (rl > 1 && k68_strnicmp(np, rel, rl) == 0 && np[rl] == '/') return true;
    }
    return false;
}
static ram_node_t *ram_alloc(const char *rel, bool is_dir) {
    ram_node_t *r = ram_find_exact(rel);
    if (r) return r;
    for (int i = 0; i < RAM_MAX_FILES; i++) {
        if (!g_ram_nodes[i].used) {
            r = &g_ram_nodes[i]; k68_memset(r, 0, sizeof(*r));
            r->used = true; r->is_dir = is_dir;
            r->mode = is_dir ? (FS_MODE_IFDIR | 0755U) : (FS_MODE_IFREG | 0644U);
            r->mtime = (uint64_t)k68_rtc_now_sec();
            k68_strncpy(r->path, rel, sizeof(r->path) - 1);
            return r;
        }
    }
    return NULL;
}

/* ==================== Unified VFS + Mounts + AmigaDOS Assigns ==================== */
static k68_mount_t g_mounts[K68_MAX_MOUNTS];
static int g_mount_count = 0;
#define MAX_ASSIGNS 40
static k68_assign_t g_assigns[MAX_ASSIGNS];
static int g_assign_count = 0;

void vfs_init(void) {
    g_mount_count = 0;
    g_assign_count = 0;
    k68_memset(g_ram_nodes, 0, sizeof(g_ram_nodes));
    ram_alloc("/", true);
    ram_alloc("/T", true);
    ram_alloc("/ENV", true);
    ram_alloc("/ENV/Sys", true);
    ram_alloc("/Clipboards", true);
    ram_alloc("/.shm", true);
    vfs_rescan_and_mount();
    /* Default AmigaDOS 3.1/3.2 Canonical Assigns */
    vfs_assign_set("SYS",     "/sys", NULL);
    vfs_assign_set("C",       "/sys/C", NULL);
    vfs_assign_set("S",       "/sys/S", NULL);
    vfs_assign_set("L",       "/sys/L", NULL);
    vfs_assign_set("LIBS",    "/sys/Libs", NULL);
    vfs_assign_set("FONTS",   "/sys/Fonts", NULL);
    vfs_assign_set("DEVS",    "/sys/Devs", NULL);
    vfs_assign_set("KEYMAPS", "/sys/Devs/Keymaps", NULL);
    vfs_assign_set("PRINTERS","/sys/Devs/Printers", NULL);
    vfs_assign_set("LOCALE",  "/sys/Locale", NULL);
    vfs_assign_set("HELP",    "/sys/Locale/Help", NULL);
    vfs_assign_set("CLASSES", "/sys/Classes", NULL);
    vfs_assign_set("REXX",    "/sys/REXX", NULL);
    vfs_assign_set("REXXC",   "/sys/Rexxc", NULL);
    vfs_assign_set("PLUGINS", "/sys/Plugins", NULL);
    vfs_assign_set("TESTS",   "/sys/Tests", NULL);
    vfs_assign_set("T",       "/ram/T", NULL);
    vfs_assign_set("CLIPS",   "/ram/Clipboards", NULL);
    vfs_assign_set("ENV",     "/ram/ENV", NULL);
    vfs_assign_set("ENVARC",   "/sys/Prefs/Env-Archive", NULL);
    vfs_assign_set("NDK",      "/sys/NDK", NULL);
    vfs_assign_set("INCLUDE",  "/sys/NDK/Include_H", NULL);
    vfs_assign_set("AUTODOCS", "/sys/NDK/Autodocs", NULL);
    /* Ensure /tmp exists on PFS3 SYS: */
    fs_stat_t st;
    if (g_mount_count > 0 && vfs_stat("/tmp", &st) != 0) {
        vfs_mkdir("/tmp");
    }
}

k68_mount_t *vfs_alloc_mount_slot(void) {
    if (g_mount_count >= K68_MAX_MOUNTS) return NULL;
    k68_mount_t *mt = &g_mounts[g_mount_count];
    k68_memset(mt, 0, sizeof(*mt));
    mt->buffers = 30;
    return mt;
}

int vfs_commit_mount_slot(k68_mount_t *m) {
    if (!m || m != &g_mounts[g_mount_count] || g_mount_count >= K68_MAX_MOUNTS) return -1;
    g_mount_count++;
    return 0;
}

int vfs_remove_mount_slot(int idx) {
    if (idx < 0 || idx >= g_mount_count) return -1;
    if (g_mounts[idx].mnt && g_mounts[idx].mnt->drv && g_mounts[idx].mnt->drv->unmount) {
        g_mounts[idx].mnt->drv->unmount(g_mounts[idx].mnt);
        g_mounts[idx].mnt = NULL;
    }
    if (g_mounts[idx].virt_cleanup && g_mounts[idx].virt_ctx) {
        g_mounts[idx].virt_cleanup(g_mounts[idx].virt_ctx);
        g_mounts[idx].virt_ctx = NULL;
    }
    for (int i = idx; i < g_mount_count - 1; i++) g_mounts[i] = g_mounts[i + 1];
    g_mount_count--;
    return 0;
}

const char *vfs_dev_type_name(uint8_t dev_type) {
    switch (dev_type) {
        case K68_DEV_USB_STICK: return "USB Stick";
        case K68_DEV_SD:        return "SD Card";
        case K68_DEV_USB_HDD:   return "USB Drive";
        case K68_DEV_OPTICAL:   return "Optical Drive";
        default:                return "Disk";
    }
}

static bool vfs_dev_name_in_use(const char *nm) {
    for (int i = 0; i < g_mount_count; i++) {
        if (k68_stricmp(g_mounts[i].dev_name, nm) == 0) return true;
    }
    return false;
}

static void vfs_pick_dev_name(const k68_disk_t *dk, bool superfloppy, int *dh_idx,
                              char *dn, size_t dn_sz, char *mp, size_t mp_sz) {
    const char *pfx = "DH";
    const char *mp_pfx = "/mnt/dh";
    int start = 1;
    if (dk->dev_type == K68_DEV_OPTICAL) {
        pfx = "CD"; mp_pfx = "/mnt/cd"; start = 0;
    } else if (dk->dev_type == K68_DEV_SD) {
        pfx = "SD"; mp_pfx = "/mnt/sd"; start = 0;
    } else if (dk->dev_type == K68_DEV_USB_STICK || dk->dev_type == K68_DEV_USB_HDD || dk->removable) {
        pfx = "USB"; mp_pfx = "/mnt/usb"; start = 0;
    } else if (superfloppy) {
        pfx = "DF"; mp_pfx = "/mnt/df"; start = 0;
    } else {
        start = dh_idx ? *dh_idx : 1;
    }
    for (int idx = start; idx < 32; idx++) {
        k68_snprintf(dn, dn_sz, "%s%d", pfx, idx);
        if (!vfs_dev_name_in_use(dn)) {
            k68_snprintf(mp, mp_sz, "%s%d", mp_pfx, idx);
            if (k68_strcmp(pfx, "DH") == 0 && dh_idx) *dh_idx = idx + 1;
            return;
        }
    }
    k68_snprintf(dn, dn_sz, "DH%d", g_mount_count);
    k68_snprintf(mp, mp_sz, "/mnt/dh%d", g_mount_count);
}

int vfs_mount_partition(const char *dev_name, const char *mnt_path, k68_disk_t *dk, uint64_t lba, uint64_t secs) {
    if (g_mount_count >= K68_MAX_MOUNTS || !dk || !dk->present) return -1;
    k68_mount_t *mt = &g_mounts[g_mount_count];
    k68_memset(mt, 0, sizeof(*mt));
    mt->bdev = dk->bdev;
    mt->bdev.part_lba = lba;
    mt->bdev.total_sectors = secs;
    const fs_driver_t *drv = fs_probe_bdev(&mt->bdev);
    if (!drv) return -1;
    if (drv->mount(&mt->bdev, &mt->mnt) != 0) return -1;
    k68_strncpy(mt->dev_name, dev_name, 16);
    k68_strncpy(mt->mount_path, mnt_path, 32);
    k68_strncpy(mt->disk_name, dk->name, 24);
    mt->part_lba = lba;
    mt->part_secs = secs;
    mt->is_sys = (k68_strcmp(mnt_path, "/sys") == 0);
    mt->removable = dk->removable;
    mt->dev_type = dk->dev_type;
    mt->write_locked = dk->read_only || drv->read_only || (dk->dev_type == K68_DEV_OPTICAL);
    mt->buffers = 30;
    g_mount_count++;
    return 0;
}

static bool pfs3_has_startup_seq(k68_disk_t *dk, uint64_t lba, uint64_t secs) {
    fs_bdev_t t = dk->bdev;
    t.part_lba = lba;
    t.total_sectors = secs;
    fs_mount_t *m = NULL;
    if (g_pfs3_driver.mount(&t, &m) != 0 || !m) return false;
    fs_stat_t st;
    bool ok = (m->drv && m->drv->stat && m->drv->stat(m, "/S/Startup-Sequence", &st) == 0);
    if (g_pfs3_driver.unmount) g_pfs3_driver.unmount(m);
    return ok;
}

static bool vfs_disk_has_mount(const char *disk_name, uint64_t start_lba) {
    for (int i = 0; i < g_mount_count; i++) {
        if (k68_stricmp(g_mounts[i].disk_name, disk_name) == 0 && g_mounts[i].part_lba == start_lba) {
            return true;
        }
    }
    return false;
}

void vfs_rescan_and_mount(void) {
    char prev_sys_disk[24];
    uint64_t prev_sys_lba = 0;
    bool had_sys = false;
    k68_memset(prev_sys_disk, 0, sizeof(prev_sys_disk));
    for (int i = 0; i < g_mount_count; i++) {
        if (g_mounts[i].is_sys && g_mounts[i].disk_name[0]) {
            k68_strncpy(prev_sys_disk, g_mounts[i].disk_name, 23);
            prev_sys_lba = g_mounts[i].part_lba;
            had_sys = true;
            break;
        }
    }

    /* Unmount old */
    for (int i = 0; i < g_mount_count; i++) {
        if (g_mounts[i].mnt && g_mounts[i].mnt->drv->unmount) {
            g_mounts[i].mnt->drv->unmount(g_mounts[i].mnt);
        }
        if (g_mounts[i].virt_cleanup && g_mounts[i].virt_ctx) {
            g_mounts[i].virt_cleanup(g_mounts[i].virt_ctx);
        }
    }
    g_mount_count = 0;

    /* Pass 1: find which (disk_idx, part_lba) owns DH0: (/sys) */
    int sys_d = -1;
    uint64_t sys_lba = 0, sys_secs = 0;
    if (had_sys) {
        for (int d = 0; d < g_disk_count && sys_d < 0; d++) {
            if (!g_disks[d].present) continue;
            if (k68_stricmp(g_disks[d].name, prev_sys_disk) != 0) continue;
            part_table_t pt;
            if (part_read(&g_disks[d].bdev, &pt) != 0) continue;
            for (int p = 0; p < pt.count; p++) {
                if (pt.entries[p].start_lba == prev_sys_lba && pt.entries[p].num_sectors) {
                    sys_d = d; sys_lba = prev_sys_lba; sys_secs = pt.entries[p].num_sectors;
                    break;
                }
            }
        }
    }
    if (sys_d < 0) {
        /* Cold boot: prefer first PFS3 partition that contains /S/Startup-Sequence */
        int fb_d = -1; uint64_t fb_lba = 0, fb_secs = 0;
        for (int d = 0; d < g_disk_count && sys_d < 0; d++) {
            k68_disk_t *dk = &g_disks[d];
            if (!dk->present || dk->dev_type == K68_DEV_OPTICAL) continue;
            part_table_t pt;
            if (part_read(&dk->bdev, &pt) != 0 || pt.scheme == PART_SCHEME_NONE) continue;
            for (int p = 0; p < pt.count; p++) {
                const part_entry_t *e = &pt.entries[p];
                if (!e->num_sectors) continue;
                fs_bdev_t test = dk->bdev;
                test.part_lba = e->start_lba;
                test.total_sectors = e->num_sectors;
                const fs_driver_t *drv = fs_probe_bdev(&test);
                if (!drv || drv->fs_type != FS_TYPE_PFS3) continue;
                if (fb_d < 0) { fb_d = d; fb_lba = e->start_lba; fb_secs = e->num_sectors; }
                if (pfs3_has_startup_seq(dk, e->start_lba, e->num_sectors)) {
                    sys_d = d; sys_lba = e->start_lba; sys_secs = e->num_sectors;
                    break;
                }
            }
        }
        if (sys_d < 0 && fb_d >= 0) { sys_d = fb_d; sys_lba = fb_lba; sys_secs = fb_secs; }
    }

    int dh_idx = 1;
    if (sys_d >= 0) {
        vfs_mount_partition("DH0", "/sys", &g_disks[sys_d], sys_lba, sys_secs);
    }

    for (int d = 0; d < g_disk_count; d++) {
        k68_disk_t *dk = &g_disks[d];
        if (!dk->present) continue;
        part_table_t pt;
        if (part_read(&dk->bdev, &pt) != 0) continue;
        if (pt.scheme == PART_SCHEME_NONE || dk->dev_type == K68_DEV_OPTICAL) {
            char dn[16], mp[32];
            vfs_pick_dev_name(dk, true, &dh_idx, dn, sizeof(dn), mp, sizeof(mp));
            if (vfs_mount_partition(dn, mp, dk, 0, dk->total_sectors) != 0 && pt.scheme != PART_SCHEME_NONE) {
                for (int p = 0; p < pt.count; p++) {
                    const part_entry_t *e = &pt.entries[p];
                    if (!e->num_sectors) continue;
                    vfs_pick_dev_name(dk, false, &dh_idx, dn, sizeof(dn), mp, sizeof(mp));
                    (void)vfs_mount_partition(dn, mp, dk, e->start_lba, e->num_sectors);
                }
            }
            continue;
        }
        for (int p = 0; p < pt.count; p++) {
            const part_entry_t *e = &pt.entries[p];
            if (!e->num_sectors) continue;
            if (d == sys_d && e->start_lba == sys_lba) continue;
            fs_bdev_t test = dk->bdev;
            test.part_lba = e->start_lba;
            test.total_sectors = e->num_sectors;
            const fs_driver_t *drv = fs_probe_bdev(&test);
            if (!drv) continue;
            char dn[16], mp[32];
            if (d == sys_d) {
                k68_snprintf(dn, sizeof(dn), "DH%d", dh_idx);
                k68_snprintf(mp, sizeof(mp), "/mnt/dh%d", dh_idx);
                dh_idx++;
            } else {
                vfs_pick_dev_name(dk, false, &dh_idx, dn, sizeof(dn), mp, sizeof(mp));
            }
            vfs_mount_partition(dn, mp, dk, e->start_lba, e->num_sectors);
        }
    }
    extern void hmem_rad_remount_all(void);
    hmem_rad_remount_all();
    g_last_blk_gen = pv_r32(KPV_BLK_BASE + 0x30);
}

int vfs_poll_hotplug(bool force) {
    if (force) {
        pv_w32(KPV_BLK_BASE + 0x24, 7); /* trigger host xHCI hotplug scan */
    }
    uint32_t gen = pv_r32(KPV_BLK_BASE + 0x30);
    if (!force && gen == g_last_blk_gen) return 0;
    g_last_blk_gen = gen;

    uint32_t n = pv_r32(KPV_BLK_BASE + 0x00);
    if (n > K68_MAX_BLKDEVS) n = K68_MAX_BLKDEVS;
    for (uint32_t i = 0; i < n; i++) {
        k68_blk_load_slot((int)i);
    }
    g_disk_count = (int)n;

    int changes = 0;
    /* 1. Unmount non-SYS volumes whose backing physical disk disappeared */
    for (int i = g_mount_count - 1; i >= 0; i--) {
        k68_mount_t *mt = &g_mounts[i];
        if (mt->is_sys || mt->is_virtual || !mt->disk_name[0]) continue;
        k68_disk_t *dk = k68_blk_find(mt->disk_name);
        if (!dk || !dk->present) {
            kcon_printf("[VFS] Detached volume %s: (%s)\n", mt->dev_name, mt->disk_name);
            vfs_remove_mount_slot(i);
            changes++;
        }
    }

    /* 2. Auto-mount any newly present disk partitions / superfloppies / optical discs */
    int dh_idx = 1;
    for (int d = 0; d < g_disk_count; d++) {
        k68_disk_t *dk = &g_disks[d];
        if (!dk->present) continue;
        /* Skip if SYS: disk already has its mounts */
        bool is_sys_disk = false;
        for (int i = 0; i < g_mount_count; i++) {
            if (g_mounts[i].is_sys && k68_stricmp(g_mounts[i].disk_name, dk->name) == 0) {
                is_sys_disk = true; break;
            }
        }
        if (is_sys_disk) continue;
        part_table_t pt;
        if (part_read(&dk->bdev, &pt) != 0) continue;
        if (pt.scheme == PART_SCHEME_NONE || dk->dev_type == K68_DEV_OPTICAL) {
            if (vfs_disk_has_mount(dk->name, 0)) continue;
            char dn[16], mp[32];
            vfs_pick_dev_name(dk, true, &dh_idx, dn, sizeof(dn), mp, sizeof(mp));
            if (vfs_mount_partition(dn, mp, dk, 0, dk->total_sectors) == 0) {
                k68_mount_t *nm = &g_mounts[g_mount_count - 1];
                const char *fsn = (nm->mnt && nm->mnt->drv) ? nm->mnt->drv->name : "FS";
                kcon_printf("[VFS] Auto-mounted %s: (%s, %s, %s) on %s\n",
                            nm->dev_name, vfs_dev_type_name(dk->dev_type), fsn,
                            nm->write_locked ? "RO" : "RW", dk->name);
                changes++;
            }
            continue;
        }
        for (int p = 0; p < pt.count; p++) {
            const part_entry_t *e = &pt.entries[p];
            if (!e->num_sectors) continue;
            if (vfs_disk_has_mount(dk->name, e->start_lba)) continue;
            fs_bdev_t test = dk->bdev;
            test.part_lba = e->start_lba;
            test.total_sectors = e->num_sectors;
            const fs_driver_t *drv = fs_probe_bdev(&test);
            if (!drv) continue;
            char dn[16], mp[32];
            vfs_pick_dev_name(dk, false, &dh_idx, dn, sizeof(dn), mp, sizeof(mp));
            if (vfs_mount_partition(dn, mp, dk, e->start_lba, e->num_sectors) == 0) {
                k68_mount_t *nm = &g_mounts[g_mount_count - 1];
                const char *fsn = (nm->mnt && nm->mnt->drv) ? nm->mnt->drv->name : "FS";
                kcon_printf("[VFS] Auto-mounted %s: (%s, %s, %s) on %s\n",
                            nm->dev_name, vfs_dev_type_name(dk->dev_type), fsn,
                            nm->write_locked ? "RO" : "RW", dk->name);
                changes++;
            }
        }
    }

    if (changes > 0 && kcon_gui_active()) {
        extern void wb_desktop_refresh_volumes(void);
        wb_desktop_refresh_volumes();
    }
    return changes;
}

int vfs_flush_volume(const char *dev_or_path) {
    if (!dev_or_path || !dev_or_path[0]) return -22;
    char clean[64];
    k68_strncpy(clean, dev_or_path, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';
    size_t l = k68_strlen(clean);
    if (l > 0 && clean[l - 1] == ':') clean[l - 1] = '\0';
    if (k68_stricmp(clean, "RAM") == 0) return 0;
    for (int i = 0; i < g_mount_count; i++) {
        k68_mount_t *m = &g_mounts[i];
        if (k68_stricmp(m->dev_name, clean) == 0 ||
            k68_stricmp(m->mount_path, dev_or_path) == 0 ||
            (m->mnt && k68_stricmp(m->mnt->label, clean) == 0) ||
            (m->disk_name[0] && k68_stricmp(m->disk_name, clean) == 0)) {
            if (m->is_virtual || m->write_locked) return 0;
            k68_disk_t *dk = k68_blk_find(m->disk_name);
            return dk ? k68_blk_flush(dk) : 0;
        }
    }
    return -2;
}

int vfs_eject(const char *dev_or_path, char *msg_out, size_t msg_cap) {
    if (!dev_or_path || !dev_or_path[0]) {
        if (msg_out && msg_cap) k68_snprintf(msg_out, msg_cap, "No drive specified.");
        return -22;
    }
    char clean[64];
    k68_strncpy(clean, dev_or_path, sizeof(clean) - 1);
    clean[sizeof(clean) - 1] = '\0';
    size_t l = k68_strlen(clean);
    if (l > 0 && clean[l - 1] == ':') clean[l - 1] = '\0';
    if (k68_stricmp(clean, "SYS") == 0 || k68_stricmp(clean, "RAM") == 0) {
        if (msg_out && msg_cap) k68_snprintf(msg_out, msg_cap, "Cannot eject protected system volume %s:.", clean);
        return -16;
    }
    int hit = -1;
    for (int i = 0; i < g_mount_count; i++) {
        k68_mount_t *m = &g_mounts[i];
        if (k68_stricmp(m->dev_name, clean) == 0 ||
            k68_stricmp(m->mount_path, dev_or_path) == 0 ||
            (m->mnt && k68_stricmp(m->mnt->label, clean) == 0)) {
            hit = i; break;
        }
    }
    if (hit < 0) {
        for (int i = 0; i < g_mount_count; i++) {
            k68_mount_t *m = &g_mounts[i];
            if (m->disk_name[0] && k68_stricmp(m->disk_name, clean) == 0) {
                hit = i; break;
            }
        }
    }
    if (hit < 0) {
        if (msg_out && msg_cap) k68_snprintf(msg_out, msg_cap, "Volume '%s' not found.", clean);
        return -2;
    }
    k68_mount_t *hm = &g_mounts[hit];
    if (hm->is_sys) {
        if (msg_out && msg_cap) k68_snprintf(msg_out, msg_cap, "Cannot eject system volume %s:.", hm->dev_name);
        return -16;
    }
    if (hm->is_virtual) {
        char dcopy[16]; k68_strncpy(dcopy, hm->dev_name, sizeof(dcopy) - 1); dcopy[sizeof(dcopy) - 1] = '\0';
        int rc = vfs_unmount(dcopy);
        if (msg_out && msg_cap) {
            if (rc == 0) k68_snprintf(msg_out, msg_cap, "Unmounted virtual image %s:.", dcopy);
            else k68_snprintf(msg_out, msg_cap, "Failed to unmount %s:.", dcopy);
        }
        return rc;
    }

    char target_disk[24];
    char target_dev[16];
    char target_lbl[36];
    k68_strncpy(target_disk, hm->disk_name, sizeof(target_disk) - 1); target_disk[sizeof(target_disk) - 1] = '\0';
    k68_strncpy(target_dev, hm->dev_name, sizeof(target_dev) - 1); target_dev[sizeof(target_dev) - 1] = '\0';
    k68_strncpy(target_lbl, (hm->mnt && hm->mnt->label[0]) ? hm->mnt->label : hm->dev_name, sizeof(target_lbl) - 1);
    target_lbl[sizeof(target_lbl) - 1] = '\0';

    /* Refuse to eject any partition sharing the boot SYS: physical disk */
    for (int i = 0; i < g_mount_count; i++) {
        if (g_mounts[i].is_sys && k68_stricmp(g_mounts[i].disk_name, target_disk) == 0) {
            if (msg_out && msg_cap) k68_snprintf(msg_out, msg_cap, "Cannot eject boot disk volume %s:.", target_dev);
            return -16;
        }
    }

    /* 1. Flush cache before unmount */
    k68_disk_t *dk = k68_blk_find(target_disk);
    if (dk && !dk->read_only) {
        (void)k68_blk_flush(dk);
    }

    /* 2. Unmount all volumes on this physical drive */
    for (int i = g_mount_count - 1; i >= 0; i--) {
        if (!g_mounts[i].is_sys && !g_mounts[i].is_virtual &&
            k68_stricmp(g_mounts[i].disk_name, target_disk) == 0) {
            vfs_remove_mount_slot(i);
        }
    }

    /* 3. Purge host cache + send SCSI ALLOW MEDIUM REMOVAL + START STOP UNIT (LoEj=1) */
    if (dk) {
        (void)k68_blk_eject(dk);
    }
    g_last_blk_gen = pv_r32(KPV_BLK_BASE + 0x30);

    if (kcon_gui_active()) {
        extern void wb_desktop_refresh_volumes(void);
        wb_desktop_refresh_volumes();
    }
    if (msg_out && msg_cap) {
        k68_snprintf(msg_out, msg_cap, "Safe to remove %s: (%s) - cache flushed & ejected.",
                     target_dev, target_lbl);
    }
    kcon_printf("[VFS] Safe eject complete: %s: (%s on %s)\n", target_dev, target_lbl, target_disk);
    return 0;
}

int vfs_mount_count(void) { return g_mount_count; }
k68_mount_t *vfs_get_mount(int idx) { return (idx >= 0 && idx < g_mount_count) ? &g_mounts[idx] : NULL; }
int vfs_get_mount_info(int idx, char *dev_out, char *mnt_out, const char **fsname_out) {
    if (idx < 0 || idx >= g_mount_count) return -1;
    if (dev_out) k68_strncpy(dev_out, g_mounts[idx].dev_name, 16);
    if (mnt_out) k68_strncpy(mnt_out, g_mounts[idx].mount_path, 32);
    if (fsname_out) *fsname_out = (g_mounts[idx].mnt && g_mounts[idx].mnt->drv) ? g_mounts[idx].mnt->drv->name : "unknown";
    return 0;
}

static int route_raw(const char *px, k68_mount_t **out_m, char *rel_out, size_t rel_sz, int *out_is_ram);

static bool vfs_raw_exists(const char *px) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    if (route_raw(px, &m, rel, sizeof(rel), &is_ram) != 0) return false;
    if (is_ram) return ram_find(rel) != NULL;
    fs_stat_t st;
    return (m && m->mnt && m->mnt->drv && m->mnt->drv->stat && m->mnt->drv->stat(m->mnt, rel, &st) == 0);
}

int vfs_assign_set_flags(const char *name, const char *target, const char *cwd, bool is_defer, bool is_path) {
    char clean[24]; k68_strncpy(clean, name, 24);
    size_t l = k68_strlen(clean); if (l && clean[l - 1] == ':') clean[l - 1] = '\0';
    char resolved[128];
    if (target[0] == '/') k68_strncpy(resolved, target, sizeof(resolved));
    else vfs_translate_path(target, cwd ? cwd : "SYS:", resolved, sizeof(resolved));
    for (int i = 0; i < g_assign_count; i++) {
        if (k68_stricmp(g_assigns[i].name, clean) == 0) {
            k68_strncpy(g_assigns[i].target, resolved, sizeof(g_assigns[i].target));
            g_assigns[i].extra_cnt = 0;
            g_assigns[i].is_defer = is_defer;
            g_assigns[i].is_path = is_path;
            return 0;
        }
    }
    if (g_assign_count >= MAX_ASSIGNS) return -1;
    k68_memset(&g_assigns[g_assign_count], 0, sizeof(g_assigns[g_assign_count]));
    k68_strncpy(g_assigns[g_assign_count].name, clean, 24);
    k68_strncpy(g_assigns[g_assign_count].target, resolved, sizeof(g_assigns[g_assign_count].target));
    g_assigns[g_assign_count].is_defer = is_defer;
    g_assigns[g_assign_count].is_path = is_path;
    g_assign_count++;
    return 0;
}

int vfs_assign_set(const char *name, const char *target, const char *cwd) {
    return vfs_assign_set_flags(name, target, cwd, false, false);
}

int vfs_assign_add(const char *name, const char *target, const char *cwd) {
    char clean[24]; k68_strncpy(clean, name, 24);
    size_t l = k68_strlen(clean); if (l && clean[l - 1] == ':') clean[l - 1] = '\0';
    char resolved[128];
    if (target[0] == '/') k68_strncpy(resolved, target, sizeof(resolved));
    else vfs_translate_path(target, cwd ? cwd : "SYS:", resolved, sizeof(resolved));
    for (int i = 0; i < g_assign_count; i++) {
        if (k68_stricmp(g_assigns[i].name, clean) == 0) {
            if (k68_stricmp(g_assigns[i].target, resolved) == 0) return 0;
            for (int e = 0; e < g_assigns[i].extra_cnt; e++) {
                if (k68_stricmp(g_assigns[i].extra[e], resolved) == 0) return 0;
            }
            if (g_assigns[i].extra_cnt >= K68_ASSIGN_MAX_EXTRA) return -1;
            k68_strncpy(g_assigns[i].extra[g_assigns[i].extra_cnt], resolved, sizeof(g_assigns[i].extra[0]));
            g_assigns[i].extra_cnt++;
            return 0;
        }
    }
    return vfs_assign_set(name, target, cwd);
}

int vfs_assign_remove(const char *name) {
    char clean[24]; k68_strncpy(clean, name, 24);
    size_t l = k68_strlen(clean); if (l && clean[l - 1] == ':') clean[l - 1] = '\0';
    for (int i = 0; i < g_assign_count; i++) {
        if (k68_stricmp(g_assigns[i].name, clean) == 0) {
            for (int j = i; j < g_assign_count - 1; j++) g_assigns[j] = g_assigns[j + 1];
            g_assign_count--;
            return 0;
        }
    }
    return -1;
}

int vfs_assign_count(void) { return g_assign_count; }

int vfs_assign_get(int idx, k68_assign_t *out) {
    if (!out || idx < 0 || idx >= g_assign_count) return -1;
    *out = g_assigns[idx];
    return 0;
}

int vfs_assign_list(k68_assign_t *out, int max) {
    int n = g_assign_count < max ? g_assign_count : max;
    for (int i = 0; i < n; i++) out[i] = g_assigns[i];
    return n;
}

static k68_mount_t *vfs_find_mount_by_name(const char *drive) {
    char clean[32]; k68_strncpy(clean, drive ? drive : "", sizeof(clean));
    size_t l = k68_strlen(clean); if (l && clean[l - 1] == ':') clean[l - 1] = '\0';
    if (!clean[0]) return NULL;
    for (int i = 0; i < g_mount_count; i++) {
        if (k68_stricmp(g_mounts[i].dev_name, clean) == 0 ||
            (g_mounts[i].mnt && k68_stricmp(g_mounts[i].mnt->label, clean) == 0) ||
            (k68_stricmp(clean, "SYS") == 0 && g_mounts[i].is_sys)) {
            return &g_mounts[i];
        }
    }
    return NULL;
}

int vfs_relabel(const char *drive_or_path, const char *new_label) {
    if (!drive_or_path || !new_label || !new_label[0]) return -22;
    k68_mount_t *m = vfs_find_mount_by_name(drive_or_path);
    if (!m || !m->mnt) return -2;
    if (m->write_locked) return -30;
    if (m->mnt->drv && m->mnt->drv->fs_type == FS_TYPE_PFS3) {
        return pfs3_set_volume_label(m->mnt, new_label);
    }
    k68_strncpy(m->mnt->label, new_label, 31);
    m->mnt->label[31] = '\0';
    return 0;
}

static bool g_ram_write_locked = false;
static char g_ram_lock_passkey[32] = "";

int vfs_set_lock(const char *drive, bool lock_on, const char *passkey) {
    char clean[32]; k68_strncpy(clean, drive ? drive : "", sizeof(clean));
    size_t l = k68_strlen(clean); if (l && clean[l - 1] == ':') clean[l - 1] = '\0';
    if (k68_stricmp(clean, "RAM") == 0) {
        if (!lock_on && g_ram_write_locked && g_ram_lock_passkey[0]) {
            if (!passkey || k68_strcmp(passkey, g_ram_lock_passkey) != 0) return -13;
        }
        g_ram_write_locked = lock_on;
        if (lock_on) k68_strncpy(g_ram_lock_passkey, passkey ? passkey : "", sizeof(g_ram_lock_passkey) - 1);
        else g_ram_lock_passkey[0] = '\0';
        return 0;
    }
    k68_mount_t *m = vfs_find_mount_by_name(drive);
    if (!m) return -2;
    if (!lock_on && m->write_locked && m->lock_passkey[0]) {
        if (!passkey || k68_strcmp(passkey, m->lock_passkey) != 0) return -13;
    }
    m->write_locked = lock_on;
    if (lock_on) k68_strncpy(m->lock_passkey, passkey ? passkey : "", sizeof(m->lock_passkey) - 1);
    else m->lock_passkey[0] = '\0';
    return 0;
}

int vfs_set_buffers(const char *drive, int delta, uint32_t *out_bufs) {
    k68_mount_t *m = vfs_find_mount_by_name(drive);
    if (!m) return -2;
    if (delta != 0) {
        int nb = (int)m->buffers + delta;
        if (nb < 5) nb = 5;
        if (nb > 4096) nb = 4096;
        m->buffers = (uint32_t)nb;
    }
    if (out_bufs) *out_bufs = m->buffers;
    return 0;
}

static void vfs_normalize_path(const char *in, char *out, size_t out_sz) {
    const char *segs[64];
    size_t lens[64];
    int n = 0;
    const char *p = in;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *s = p;
        while (*p && *p != '/') p++;
        size_t l = (size_t)(p - s);
        if (l == 1 && s[0] == '.') continue;
        if (l == 2 && s[0] == '.' && s[1] == '.') { if (n > 0) n--; continue; }
        if (n < 64) { segs[n] = s; lens[n] = l; n++; }
    }
    size_t pos = 0;
    if (out_sz < 2) return;
    if (n == 0) { out[0] = '/'; out[1] = '\0'; return; }
    for (int i = 0; i < n; i++) {
        if (pos + 1 + lens[i] >= out_sz) break;
        out[pos++] = '/';
        k68_memcpy(out + pos, segs[i], lens[i]);
        pos += lens[i];
    }
    out[pos] = '\0';
}

/* Translate AmigaDOS path (SYS:C/Dir, DH0:S, RAM:foo, foo/bar) OR POSIX path (/sys/C/Dir) -> POSIX */
int vfs_translate_path(const char *in_path, const char *cwd, char *out, size_t out_sz) {
    char raw[512];
    if (!in_path || !in_path[0]) in_path = cwd ? cwd : "SYS:";
    if (in_path[0] == '/') {
        vfs_normalize_path(in_path, out, out_sz);
        return 0;
    }
    const char *colon = k68_strchr(in_path, ':');
    const char *first_slash = k68_strchr(in_path, '/');
    /* Only treat prefix: as an AmigaDOS volume/assign if ':' precedes any '/' and matches a known volume/assign */
    if (colon && (!first_slash || colon < first_slash)) {
        char vol[32]; size_t vl = (size_t)(colon - in_path);
        if (vl > 0 && vl <= 31) {
            k68_memcpy(vol, in_path, vl); vol[vl] = '\0';
            const char *rest = colon + 1;
            if (*rest == '/') rest++;
            if (k68_stricmp(vol, "PROGDIR") == 0) {
                extern int dos_progdir_path(char *out, size_t sz);
                char pd[256];
                if (dos_progdir_path(pd, sizeof(pd)) == 0 && pd[0]) {
                    size_t pl = k68_strlen(pd);
                    if (rest[0]) {
                        k68_snprintf(raw, sizeof(raw), "%s%s%s",
                                     pd, (pl > 0 && pd[pl - 1] == '/') ? "" : "/", rest);
                    } else {
                        k68_strncpy(raw, pd, sizeof(raw) - 1);
                        raw[sizeof(raw) - 1] = '\0';
                    }
                    vfs_normalize_path(raw, out, out_sz);
                    return 0;
                }
                /* Fallback to cwd when no program home dir is set */
                vfs_translate_path(rest, cwd ? cwd : g_cwd, out, out_sz);
                return 0;
            }
            if (k68_stricmp(vol, "RAM") == 0) {
                k68_snprintf(raw, sizeof(raw), rest[0] ? "/ram/%s" : "/ram", rest);
                vfs_normalize_path(raw, out, out_sz);
                return 0;
            }
            if (k68_stricmp(vol, "ROOT") == 0) {
                k68_snprintf(raw, sizeof(raw), rest[0] ? "/%s" : "/", rest);
                vfs_normalize_path(raw, out, out_sz);
                return 0;
            }
            for (int i = 0; i < g_assign_count; i++) {
                if (k68_stricmp(g_assigns[i].name, vol) == 0) {
                    if (rest[0]) k68_snprintf(raw, sizeof(raw), "%s/%s", g_assigns[i].target, rest);
                    else k68_strncpy(raw, g_assigns[i].target, sizeof(raw));
                    vfs_normalize_path(raw, out, out_sz);
                    if (rest[0] && g_assigns[i].extra_cnt > 0 && !vfs_raw_exists(out)) {
                        for (int e = 0; e < g_assigns[i].extra_cnt; e++) {
                            char eraw[512], enorm[512];
                            k68_snprintf(eraw, sizeof(eraw), "%s/%s", g_assigns[i].extra[e], rest);
                            vfs_normalize_path(eraw, enorm, sizeof(enorm));
                            if (vfs_raw_exists(enorm)) {
                                k68_strncpy(out, enorm, out_sz);
                                break;
                            }
                        }
                    }
                    return 0;
                }
            }
            for (int i = 0; i < g_mount_count; i++) {
                if (k68_stricmp(g_mounts[i].dev_name, vol) == 0 ||
                    k68_stricmp(g_mounts[i].mnt->label, vol) == 0) {
                    if (rest[0]) k68_snprintf(raw, sizeof(raw), "%s/%s", g_mounts[i].mount_path, rest);
                    else k68_strncpy(raw, g_mounts[i].mount_path, sizeof(raw));
                    vfs_normalize_path(raw, out, out_sz);
                    return 0;
                }
            }
            /* Well-known AmigaDOS assigns fallback (canonical mixed-case) */
            const char *fb = NULL;
            if (k68_stricmp(vol, "FONTS") == 0)         fb = "/sys/Fonts";
            else if (k68_stricmp(vol, "REXXC") == 0)    fb = "/sys/Rexxc";
            else if (k68_stricmp(vol, "KEYMAPS") == 0)  fb = "/sys/Devs/Keymaps";
            else if (k68_stricmp(vol, "PRINTERS") == 0) fb = "/sys/Devs/Printers";
            else if (k68_stricmp(vol, "LOCALE") == 0)   fb = "/sys/Locale";
            else if (k68_stricmp(vol, "HELP") == 0)     fb = "/sys/Locale/Help";
            else if (k68_stricmp(vol, "CLASSES") == 0)  fb = "/sys/Classes";
            else if (k68_stricmp(vol, "CLIPS") == 0)    fb = "/ram/Clipboards";
            else if (k68_stricmp(vol, "ENVARC") == 0)   fb = "/sys/Prefs/Env-Archive";
            else if (k68_stricmp(vol, "NDK") == 0)      fb = "/sys/NDK";
            else if (k68_stricmp(vol, "INCLUDE") == 0)  fb = "/sys/NDK/Include_H";
            else if (k68_stricmp(vol, "AUTODOCS") == 0) fb = "/sys/NDK/Autodocs";
            else if (k68_stricmp(vol, "SYS") == 0)      fb = "/sys";
            else if (k68_stricmp(vol, "ENV") == 0)      fb = "/ram/ENV";
            else if (k68_stricmp(vol, "MUI") == 0)      fb = "/sys/MUI";
            if (fb) {
                if (rest[0]) k68_snprintf(raw, sizeof(raw), "%s/%s", fb, rest);
                else k68_strncpy(raw, fb, sizeof(raw));
                vfs_normalize_path(raw, out, out_sz);
                return 0;
            }
        }
    }
    char base[384];
    if (cwd && cwd[0]) vfs_translate_path(cwd, NULL, base, sizeof(base));
    else k68_strncpy(base, "/sys", sizeof(base));
    if (k68_strcmp(in_path, "/") == 0) {
        char *sl = NULL; for (char *p = base; *p; p++) if (*p == '/') sl = p;
        if (sl && sl != base) *sl = '\0';
        k68_strncpy(out, base, out_sz);
        return 0;
    }
    if (k68_strcmp(base, "/") == 0) k68_snprintf(raw, sizeof(raw), "/%s", in_path);
    else k68_snprintf(raw, sizeof(raw), "%s/%s", base, in_path);
    vfs_normalize_path(raw, out, out_sz);
    return 0;
}

static int route_raw(const char *px, k68_mount_t **out_m, char *rel_out, size_t rel_sz, int *out_is_ram) {
    if (k68_strncmp(px, "/ram", 4) == 0 && (px[4] == '\0' || px[4] == '/')) {
        *out_is_ram = 1;
        *out_m = NULL;
        k68_strncpy(rel_out, px[4] ? (px + 4) : "/", rel_sz);
        return 0;
    }
    *out_is_ram = 0;
    int best = -1; size_t best_len = 0;
    for (int i = 0; i < g_mount_count; i++) {
        size_t ml = k68_strlen(g_mounts[i].mount_path);
        if (k68_strncmp(px, g_mounts[i].mount_path, ml) == 0 && (px[ml] == '\0' || px[ml] == '/')) {
            if (ml > best_len) { best = i; best_len = ml; }
        }
    }
    if (best >= 0) {
        *out_m = &g_mounts[best];
        const char *r = px + best_len;
        k68_strncpy(rel_out, (*r == '\0') ? "/" : r, rel_sz);
        return 0;
    }
    for (int i = 0; i < g_mount_count; i++) {
        if (g_mounts[i].is_sys) {
            *out_m = &g_mounts[i];
            k68_strncpy(rel_out, px, rel_sz);
            return 0;
        }
    }
    return -2; /* -ENOENT */
}

static int route_vfs_ex(const char *path, k68_mount_t **out_m, char *rel_out, size_t rel_sz, int *out_is_ram, int follow_last) {
    char cur[512];
    vfs_translate_path(path, g_cwd, cur, sizeof(cur));
    for (int depth = 0; depth < 40; depth++) {
        if (k68_strcmp(cur, "/") == 0) return route_raw(cur, out_m, rel_out, rel_sz, out_is_ram);
        char prefix[512];
        size_t cur_len = k68_strlen(cur);
        size_t pos = 1;
        bool restarted = false;
        while (pos <= cur_len) {
            const char *sl = k68_strchr(cur + pos, '/');
            size_t end = sl ? (size_t)(sl - cur) : cur_len;
            bool is_last = (end == cur_len);
            if (is_last && !follow_last) break;
            if (end >= sizeof(prefix)) break;
            k68_memcpy(prefix, cur, end);
            prefix[end] = '\0';
            k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
            if (route_raw(prefix, &m, rel, sizeof(rel), &is_ram) == 0) {
                if (is_ram) {
                    ram_node_t *rn = ram_find(rel);
                    if (rn && rn->is_symlink && rn->link_target[0]) {
                        char joined[512];
                        const char *rest = cur + end;
                        if (rn->link_target[0] == '/') k68_snprintf(joined, sizeof(joined), "%s%s", rn->link_target, rest);
                        else {
                            char parent[384]; k68_memcpy(parent, prefix, end); parent[end] = '\0';
                            char *ps = NULL; for (char *q = parent; *q; q++) if (*q == '/') ps = q;
                            if (ps && ps != parent) *ps = '\0'; else { parent[0] = '/'; parent[1] = '\0'; }
                            if (k68_strcmp(parent, "/") == 0) k68_snprintf(joined, sizeof(joined), "/%s%s", rn->link_target, rest);
                            else k68_snprintf(joined, sizeof(joined), "%s/%s%s", parent, rn->link_target, rest);
                        }
                        vfs_normalize_path(joined, cur, sizeof(cur));
                        restarted = true;
                        break;
                    }
                } else if (m->mnt->drv->lstat && m->mnt->drv->readlink) {
                    fs_stat_t st;
                    if (m->mnt->drv->lstat(m->mnt, rel, &st) == 0 &&
                        (st.mode & FS_MODE_IFMT) == FS_MODE_IFLNK) {
                        char target[256];
                        if (m->mnt->drv->readlink(m->mnt, rel, target, sizeof(target)) > 0) {
                            char joined[512];
                            const char *rest = cur + end;
                            if (target[0] == '/') {
                                k68_snprintf(joined, sizeof(joined), "%s%s", target, rest);
                            } else {
                                char parent[384];
                                k68_memcpy(parent, prefix, end);
                                parent[end] = '\0';
                                char *ps = NULL;
                                for (char *q = parent; *q; q++) if (*q == '/') ps = q;
                                if (ps && ps != parent) *ps = '\0';
                                else { parent[0] = '/'; parent[1] = '\0'; }
                                if (k68_strcmp(parent, "/") == 0)
                                    k68_snprintf(joined, sizeof(joined), "/%s%s", target, rest);
                                else
                                    k68_snprintf(joined, sizeof(joined), "%s/%s%s", parent, target, rest);
                            }
                            vfs_normalize_path(joined, cur, sizeof(cur));
                            restarted = true;
                            break;
                        }
                    }
                }
            }
            if (is_last) break;
            pos = end + 1;
        }
        if (!restarted) return route_raw(cur, out_m, rel_out, rel_sz, out_is_ram);
    }
    return -40; /* -ELOOP */
}

static void ram_fill_stat(const ram_node_t *r, fs_stat_t *st) {
    k68_memset(st, 0, sizeof(*st));
    st->ino = (uint32_t)(r - g_ram_nodes) + 100000U;
    st->mode = r->mode ? r->mode : (r->is_symlink ? (FS_MODE_IFLNK | 0777U) : (r->is_dir ? (FS_MODE_IFDIR | 0755U) : (FS_MODE_IFREG | 0644U)));
    st->uid = r->uid;
    st->gid = r->gid;
    st->amiga_prot = r->amiga_prot;
    st->mtime = r->mtime ? r->mtime : (uint64_t)k68_rtc_now_sec();
    st->size = r->is_symlink ? k68_strlen(r->link_target) : r->size;
    k68_strncpy(st->comment, r->comment, 79);
}

/* Unified VFS ops */
int vfs_stat_posix(const char *path, fs_stat_t *st, bool follow_links) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, follow_links ? 1 : 0);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find_exact(rel);
        if (!r) return -2; /* -ENOENT */
        ram_fill_stat(r, st);
        return 0;
    }
    if (m->mnt->drv->stat_exact) return m->mnt->drv->stat_exact(m->mnt, rel, st, follow_links);
    if (!follow_links && m->mnt->drv->lstat) return m->mnt->drv->lstat(m->mnt, rel, st);
    return m->mnt->drv->stat(m->mnt, rel, st);
}

int vfs_lstat(const char *path, fs_stat_t *st) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 0);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel); if (!r) return -2;
        ram_fill_stat(r, st);
        return 0;
    }
    if (m->mnt->drv->lstat) return m->mnt->drv->lstat(m->mnt, rel, st);
    return m->mnt->drv->stat(m->mnt, rel, st);
}

int vfs_stat(const char *path, fs_stat_t *st) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel); if (!r) return -2;
        ram_fill_stat(r, st);
        return 0;
    }
    return m->mnt->drv->stat(m->mnt, rel, st);
}

int vfs_symlink(const char *target, const char *linkpath) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(linkpath, &m, rel, sizeof(rel), &is_ram, 0);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (ram_find_exact(rel)) return -17; /* -EEXIST */
        ram_node_t *r = ram_alloc(rel, false);
        if (!r) return -28;
        r->is_symlink = true;
        r->mode = FS_MODE_IFLNK | 0777U;
        k68_strncpy(r->link_target, target, sizeof(r->link_target) - 1);
        return 0;
    }
    if (m->mnt->drv->read_only || !m->mnt->drv->symlink) return -30; /* -EROFS */
    return m->mnt->drv->symlink(m->mnt, target, rel);
}

int vfs_readlink(const char *path, char *buf, uint32_t bufsz) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 0);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel);
        if (!r) return -2;
        if (!r->is_symlink) return -22; /* -EINVAL */
        if (bufsz == 0) return 0;
        size_t tl = k68_strlen(r->link_target);
        if (tl >= bufsz) tl = bufsz - 1;
        k68_memcpy(buf, r->link_target, tl);
        buf[tl] = '\0';
        return (int)tl;
    }
    if (!m->mnt->drv->readlink) return -22;
    return m->mnt->drv->readlink(m->mnt, rel, buf, bufsz);
}

int vfs_chmod(const char *path, uint32_t mode) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel); if (!r) return -2;
        r->mode = (r->mode & FS_MODE_IFMT) | (mode & 07777U);
        return 0;
    }
    if (m->mnt->drv->read_only || !m->mnt->drv->chmod) return -30;
    return m->mnt->drv->chmod(m->mnt, rel, mode);
}

int vfs_set_mtime(const char *path, uint64_t mtime) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel); if (!r) return -2;
        r->mtime = mtime;
        return 0;
    }
    if (m->mnt->drv->read_only) return -30;
    if (m->mnt->drv->set_mtime) return m->mnt->drv->set_mtime(m->mnt, rel, mtime);
    fs_stat_t st;
    if (m->mnt->drv->stat(m->mnt, rel, &st) != 0) return -2;
    return 0;
}

int vfs_set_prot(const char *path, uint32_t amiga_prot) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel); if (!r) return -2;
        r->amiga_prot = amiga_prot;
        return 0;
    }
    if (m->mnt->drv->read_only || !m->mnt->drv->set_prot) return -30;
    return m->mnt->drv->set_prot(m->mnt, rel, amiga_prot);
}

int vfs_set_owner(const char *path, uint32_t uid, uint32_t gid) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel); if (!r) return -2;
        r->uid = uid; r->gid = gid;
        return 0;
    }
    if (m->mnt->drv->read_only) return -30;
    if (m->mnt->drv->set_owner) return m->mnt->drv->set_owner(m->mnt, rel, uid, gid);
    return 0;
}

int vfs_sync_all(void) {
    for (int i = 0; i < g_mount_count; i++) {
        if (g_mounts[i].bdev.flush) g_mounts[i].bdev.flush(&g_mounts[i].bdev);
    }
    return 0;
}

int vfs_truncate(const char *path, uint64_t size) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (g_ram_write_locked) return -30;
        ram_node_t *r = ram_find(rel);
        if (!r) return -2;
        if (r->is_dir) return -21; /* -EISDIR */
        if (size == 0) {
            if (r->data) k68_free(r->data);
            r->data = NULL; r->size = r->cap = 0;
            r->mtime = (uint64_t)k68_rtc_now_sec();
            return 0;
        }
        if (size < r->size) {
            r->size = (uint32_t)size;
            r->mtime = (uint64_t)k68_rtc_now_sec();
            return 0;
        }
        if (size > r->cap) {
            uint8_t *nd = (uint8_t *)k68_zalloc((size_t)size);
            if (!nd) return -12;
            if (r->data && r->size) k68_memcpy(nd, r->data, r->size);
            if (r->data) k68_free(r->data);
            r->data = nd; r->cap = (uint32_t)size;
        } else if (size > r->size && r->data) {
            k68_memset(r->data + r->size, 0, (size_t)(size - r->size));
        }
        r->size = (uint32_t)size;
        r->mtime = (uint64_t)k68_rtc_now_sec();
        return 0;
    }
    if (m->write_locked || m->mnt->drv->read_only || !m->mnt->drv->truncate) return -30;
    return m->mnt->drv->truncate(m->mnt, rel, size);
}

int vfs_readdir(const char *path, fs_dirent_t *ents, int max_e) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *dir = ram_find(rel);
        if (!dir) return -2;
        if (!dir->is_dir) return -20; /* -ENOTDIR */
        int cnt = 0;
        size_t rl = k68_strlen(rel);
        for (int i = 0; i < RAM_MAX_FILES && cnt < max_e; i++) {
            if (!g_ram_nodes[i].used || k68_stricmp(g_ram_nodes[i].path, rel) == 0) continue;
            const char *np = g_ram_nodes[i].path;
            const char *rest = NULL;
            if (rl == 1 && rel[0] == '/' && np[0] == '/') rest = np + 1;
            else if (k68_strnicmp(np, rel, rl) == 0 && np[rl] == '/') rest = np + rl + 1;
            if (!rest || !rest[0] || k68_strchr(rest, '/')) continue;
            k68_memset(&ents[cnt], 0, sizeof(fs_dirent_t));
            k68_strncpy(ents[cnt].name, rest, 127);
            ents[cnt].ino = (uint32_t)i + 100000U;
            ents[cnt].is_dir = g_ram_nodes[i].is_dir;
            ents[cnt].is_symlink = g_ram_nodes[i].is_symlink;
            ents[cnt].size = g_ram_nodes[i].size;
            cnt++;
        }
        return cnt;
    }
    return m->mnt->drv->readdir(m->mnt, rel, ents, max_e);
}

int vfs_read_at(const char *path, uint64_t off, void *buf, uint32_t len, uint32_t *out_len) {
    if (out_len) *out_len = 0;
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel);
        if (!r) return -2;
        if (r->is_dir) return -21;
        if (off >= r->size) return 0;
        uint32_t n = r->size - (uint32_t)off;
        if (n > len) n = len;
        if (n && r->data) k68_memcpy(buf, r->data + off, n);
        if (out_len) *out_len = n;
        return 0;
    }
    if (!m->mnt->drv->read_file) return -5;
    return m->mnt->drv->read_file(m->mnt, rel, off, buf, len, out_len);
}

int vfs_write_at(const char *path, uint64_t off, const void *buf, uint32_t len, uint32_t *out_wr) {
    if (out_wr) *out_wr = 0;
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (g_ram_write_locked) return -30;
        ram_node_t *r = ram_alloc(rel, false);
        if (!r) return -28;
        if (r->is_dir) return -21;
        uint32_t end = (uint32_t)off + len;
        if (end > r->cap) {
            uint32_t nc = end < 256 ? 256 : end;
            uint8_t *nd = (uint8_t *)k68_zalloc(nc);
            if (!nd) return -12;
            if (r->data && r->size) k68_memcpy(nd, r->data, r->size);
            if (r->data) k68_free(r->data);
            r->data = nd; r->cap = nc;
        }
        if (len) k68_memcpy(r->data + off, buf, len);
        if (end > r->size) r->size = end;
        r->mtime = (uint64_t)k68_rtc_now_sec();
        if (out_wr) *out_wr = len;
        return 0;
    }
    if (m->write_locked || m->mnt->drv->read_only || !m->mnt->drv->write_file) return -30;
    fs_stat_t st;
    if (m->mnt->drv->stat(m->mnt, rel, &st) != 0 && m->mnt->drv->create) {
        int crc = m->mnt->drv->create(m->mnt, rel, 0644);
        if (crc != 0) return crc;
    }
    return m->mnt->drv->write_file(m->mnt, rel, off, buf, len, out_wr);
}

int vfs_read_all(const char *path, void *buf, uint32_t max_len, uint32_t *out_len) {
    return vfs_read_at(path, 0, buf, max_len, out_len);
}

int vfs_write_all(const char *path, const void *buf, uint32_t len) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (g_ram_write_locked) return -30;
        ram_node_t *r = ram_alloc(rel, false);
        if (!r) return -28;
        if (r->is_dir) return -21;
        if (r->data) k68_free(r->data);
        r->data = len ? (uint8_t *)k68_malloc(len) : NULL;
        if (len && r->data) k68_memcpy(r->data, buf, len);
        r->size = len; r->cap = len;
        r->mtime = (uint64_t)k68_rtc_now_sec();
        return 0;
    }
    if (m->write_locked || m->mnt->drv->read_only || !m->mnt->drv->write_file) return -30;
    if (m->mnt->drv->truncate) m->mnt->drv->truncate(m->mnt, rel, 0);
    uint32_t wr = 0;
    return m->mnt->drv->write_file(m->mnt, rel, 0, buf, len, &wr);
}

int vfs_mkdir(const char *path) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 0);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (g_ram_write_locked) return -30;
        if (ram_find_exact(rel)) return -17; /* -EEXIST */
        return ram_alloc(rel, true) ? 0 : -28;
    }
    if (m->write_locked) return -30;
    return (m->mnt->drv->mkdir) ? m->mnt->drv->mkdir(m->mnt, rel, 0755) : -30;
}

int vfs_unlink(const char *path) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 0);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (g_ram_write_locked) return -30;
        ram_node_t *r = ram_find(rel);
        if (!r) return -2;
        if (r->is_dir) return -21; /* -EISDIR */
        if (r->data) k68_free(r->data);
        r->data = NULL;
        r->used = false;
        return 0;
    }
    if (m->write_locked) return -30;
    return (m->mnt->drv->unlink) ? m->mnt->drv->unlink(m->mnt, rel) : -30;
}

int vfs_rmdir(const char *path) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 0);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (g_ram_write_locked) return -30;
        ram_node_t *r = ram_find(rel);
        if (!r) return -2;
        if (!r->is_dir) return -20; /* -ENOTDIR */
        if (k68_strcmp(rel, "/") == 0) return -16; /* -EBUSY */
        if (ram_has_children(rel)) return -39; /* -ENOTEMPTY */
        r->used = false;
        return 0;
    }
    if (m->write_locked) return -30;
    return (m->mnt->drv->rmdir) ? m->mnt->drv->rmdir(m->mnt, rel) : -30;
}

int vfs_rename_posix(const char *oldp, const char *newp, uint32_t flags) {
    k68_mount_t *m1 = NULL, *m2 = NULL; char r1[384], r2[384]; int ram1 = 0, ram2 = 0;
    int rc1 = route_vfs_ex(oldp, &m1, r1, sizeof(r1), &ram1, 0);
    if (rc1 != 0) return rc1;
    int rc2 = route_vfs_ex(newp, &m2, r2, sizeof(r2), &ram2, 0);
    if (rc2 != 0) return rc2;
    if (ram1 != ram2 || (!ram1 && m1 != m2)) return -18; /* -EXDEV */
    if ((ram1 && g_ram_write_locked) || (!ram1 && m1->write_locked)) return -30;
    if (flags & 1U /* RENAME_NOREPLACE */) {
        fs_stat_t dst_st;
        if (vfs_stat_posix(newp, &dst_st, false) == 0) return -17; /* -EEXIST */
    }
    if (flags & 2U /* RENAME_EXCHANGE */) {
        if (ram1) {
            ram_node_t *a = ram_find_exact(r1), *b = ram_find_exact(r2);
            if (!a || !b) return -2;
            k68_strncpy(a->path, r2, sizeof(a->path) - 1);
            k68_strncpy(b->path, r1, sizeof(b->path) - 1);
            return 0;
        }
        char tmp_p[400];
        k68_snprintf(tmp_p, sizeof(tmp_p), "%s.__exch__", r1);
        if (m1->mnt->drv->rename(m1->mnt, r1, tmp_p) != 0) return -2;
        if (m1->mnt->drv->rename(m1->mnt, r2, r1) != 0) { m1->mnt->drv->rename(m1->mnt, tmp_p, r1); return -2; }
        return m1->mnt->drv->rename(m1->mnt, tmp_p, r2);
    }
    if (ram1) {
        ram_node_t *n = ram_find_exact(r1);
        if (!n) return -2;
        ram_node_t *dst = ram_find_exact(r2);
        if (dst && dst != n) {
            if (dst->is_dir && !n->is_dir) return -21;
            if (!dst->is_dir && n->is_dir) return -20;
            if (dst->is_dir && ram_has_children(r2)) return -39;
            if (dst->data) k68_free(dst->data);
            dst->used = false;
        }
        k68_strncpy(n->path, r2, sizeof(n->path) - 1);
        n->mtime = (uint64_t)k68_rtc_now_sec();
        return 0;
    }
    if (!m1->mnt->drv->rename) return -30;
    return m1->mnt->drv->rename(m1->mnt, r1, r2);
}

int vfs_rename(const char *oldp, const char *newp) {
    int rc = vfs_rename_posix(oldp, newp, 0);
    if (rc != -18) return rc;
    /* Cross-device copy+delete fallback for AmigaDOS Rename */
    uint8_t *tmp = (uint8_t *)k68_malloc(32768);
    if (!tmp) return -12;
    vfs_truncate(newp, 0);
    uint64_t off = 0;
    rc = 0;
    for (;;) {
        uint32_t rd = 0, wr = 0;
        if (vfs_read_at(oldp, off, tmp, 32768, &rd) != 0) { rc = -5; break; }
        if (rd == 0) break;
        if (vfs_write_at(newp, off, tmp, rd, &wr) != 0 || wr != rd) { rc = -28; break; }
        off += rd;
    }
    k68_free(tmp);
    if (rc == 0) vfs_unlink(oldp);
    return rc;
}

int vfs_set_comment(const char *path, const char *comment) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        ram_node_t *r = ram_find(rel); if (!r) return -2;
        k68_strncpy(r->comment, comment, 63); return 0;
    }
    return m->mnt->drv->set_comment ? m->mnt->drv->set_comment(m->mnt, rel, comment) : 0;
}

int vfs_statfs(const char *path, uint64_t *total_bytes, uint64_t *free_bytes) {
    k68_mount_t *m = NULL; char rel[384]; int is_ram = 0;
    int rrc = route_vfs_ex(path, &m, rel, sizeof(rel), &is_ram, 1);
    if (rrc != 0) return rrc;
    if (is_ram) {
        if (total_bytes) *total_bytes = 2ULL * 1024ULL * 1024ULL;
        if (free_bytes) *free_bytes = 1024ULL * 1024ULL;
        return 0;
    }
    if (m->mnt->drv->statfs) {
        char lbl[36];
        return m->mnt->drv->statfs(m->mnt, total_bytes, free_bytes, lbl);
    }
    if (total_bytes) *total_bytes = m->part_secs * 512ULL;
    if (free_bytes) *free_bytes = m->part_secs * 256ULL;
    return 0;
}

