#ifndef __AMIGA__

#include "abasic.h"
#include "gfx.h"

#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static volatile sig_atomic_t ctrl_c_hit = 0;
static int host_audio_mask = 0;
static GfxEvent host_ev_queue[128];
static int host_ev_head = 0, host_ev_tail = 0;

static void handle_sigint(int sig)
{
    (void)sig;
    ctrl_c_hit = 1;
}

void ab_sys_init(void)
{
    signal(SIGINT, handle_sigint);
}

void ab_sys_shutdown(void)
{
}

int ab_sys_check_ctrl_c(void)
{
    if (ctrl_c_hit) {
        ctrl_c_hit = 0;
        return 1;
    }
    return 0;
}

void ab_sys_sleep_ms(uint32_t ms)
{
    usleep(ms * 1000U);
}

int ab_sys_shell(const char *cmd)
{
    if (!cmd) return -1;
    return system(cmd);
}

int ab_sys_getcwd(char *buf, size_t cap)
{
    if (!buf || cap == 0) return -1;
    if (getcwd(buf, cap)) return 0;
    buf[0] = '\0';
    return -1;
}

int ab_sys_chdir(const char *path)
{
    struct stat st;
    if (!path || !*path) return -1;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;
    return 0; /* Keep process cwd stable; ABasiC tracks current_dir */
}

int ab_sys_list_dir(const char *path,
                    void (*cb)(void *ctx, const char *name, int is_dir, uint32_t size),
                    void *ctx)
{
    const char *dir = (path && *path) ? path : ".";
    DIR *d = opendir(dir);
    struct dirent *ent;
    if (!d) return -1;
    while ((ent = readdir(d)) != NULL) {
        char full[1024];
        struct stat st;
        int is_dir = 0;
        uint32_t sz = 0;
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
        if (stat(full, &st) == 0) {
            is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
            sz = (uint32_t)st.st_size;
        }
        cb(ctx, ent->d_name, is_dir, sz);
    }
    closedir(d);
    return 0;
}

int ab_sys_file_exists(const char *path)
{
    struct stat st;
    return (path && *path && stat(path, &st) == 0) ? 1 : 0;
}

uint32_t ab_sys_free_mem(void)
{
    return 64U * 1024U * 1024U;
}

uintptr_t ab_sys_execbase(void)
{
    return 0;
}

#define HOST_PTR_BASE 0x40000000UL
#define HOST_PTR_STRIDE 64UL
#define HOST_PTR_SLOTS 256
static void *host_ptr_slots[HOST_PTR_SLOTS];
static int host_ptr_next = 0;

uintptr_t ab_sys_register_ptr(void *ptr)
{
    int i;
    if (!ptr) return 0;
    for (i = 0; i < host_ptr_next; ++i) {
        if (host_ptr_slots[i] == ptr) {
            return (uintptr_t)(HOST_PTR_BASE + (unsigned long)i * HOST_PTR_STRIDE);
        }
    }
    i = host_ptr_next % HOST_PTR_SLOTS;
    host_ptr_slots[i] = ptr;
    if (host_ptr_next < HOST_PTR_SLOTS) host_ptr_next++;
    return (uintptr_t)(HOST_PTR_BASE + (unsigned long)i * HOST_PTR_STRIDE);
}

static void *resolve_host_addr(uintptr_t addr)
{
    if (addr >= HOST_PTR_BASE &&
        addr < HOST_PTR_BASE + (unsigned long)HOST_PTR_SLOTS * HOST_PTR_STRIDE) {
        unsigned long rel = (unsigned long)(addr - HOST_PTR_BASE);
        unsigned long slot = rel / HOST_PTR_STRIDE;
        unsigned long off = rel % HOST_PTR_STRIDE;
        if (host_ptr_slots[slot]) {
            return (uint8_t *)host_ptr_slots[slot] + off;
        }
        return NULL;
    }
    return (void *)addr;
}

uint8_t ab_sys_peek8(uintptr_t addr)
{
    void *p = resolve_host_addr(addr);
    return p ? *(volatile uint8_t *)p : 0;
}

uint16_t ab_sys_peek16(uintptr_t addr)
{
    void *p = resolve_host_addr(addr);
    return p ? *(volatile uint16_t *)p : 0;
}

uint32_t ab_sys_peek32(uintptr_t addr)
{
    void *p = resolve_host_addr(addr);
    return p ? *(volatile uint32_t *)p : 0;
}

void ab_sys_poke8(uintptr_t addr, uint8_t val)
{
    void *p = resolve_host_addr(addr);
    if (p) *(volatile uint8_t *)p = val;
}

void ab_sys_poke16(uintptr_t addr, uint16_t val)
{
    void *p = resolve_host_addr(addr);
    if (p) *(volatile uint16_t *)p = val;
}

void ab_sys_poke32(uintptr_t addr, uint32_t val)
{
    void *p = resolve_host_addr(addr);
    if (p) *(volatile uint32_t *)p = val;
}

int ab_sys_libcall(uintptr_t base, int32_t offset, int32_t regs[16])
{
    (void)base; (void)offset; (void)regs;
    return -1; /* Amiga-only */
}

void ab_sys_sound_play(int ch_mask, int override, int32_t cycles,
                       int32_t vol, int32_t period,
                       const int16_t *wave, int wave_len, int *out_ch)
{
    int ch = 0, b;
    (void)override; (void)cycles; (void)vol; (void)period; (void)wave; (void)wave_len;
    for (b = 0; b < 4; ++b) {
        if (ch_mask & (1 << b)) { ch = b; break; }
    }
    host_audio_mask |= (1 << ch);
    if (out_ch) *out_ch = ch;
}

void ab_sys_sound_audio(int ch_mask, int action)
{
    if (action < 0) host_audio_mask &= ~ch_mask;
    else if (action > 0) host_audio_mask |= (ch_mask & 15);
}

int ab_sys_sound_inplay(void)
{
    return host_audio_mask;
}

int ab_sys_translate(const char *english, char *out, size_t cap, int *status)
{
    (void)english; (void)out; (void)cap;
    if (status) *status = 0;
    return -1; /* use built-in phoneme rules */
}

int ab_sys_narrate(const char *phonemes, const int32_t *params, int nparams,
                   int *status)
{
    (void)phonemes; (void)params; (void)nparams;
    if (status) *status = 0;
    return 0;
}

int ab_sys_parse_workbench(void *wbstartup, AbRunOptions *opts)
{
    (void)wbstartup; (void)opts;
    return 0;
}

void ab_sys_enable_raw_cli(int enable)
{
    (void)enable;
}

/* Host graphics backend (headless framebuffer) */
void host_gfx_push_event(const GfxEvent *ev)
{
    int next = (host_ev_tail + 1) % 128;
    if (next != host_ev_head && ev) {
        host_ev_queue[host_ev_tail] = *ev;
        host_ev_tail = next;
    }
}

int gfx_plat_open(GfxContext *g, int display_pref, int width, int height,
                  int depth, int is_ide, const char *title,
                  char *errbuf, size_t errcap)
{
    (void)title; (void)errbuf; (void)errcap;
    if (width <= 0) width = 640;
    if (height <= 0) height = 256;
    if (depth <= 0) depth = 4;
    if (g->width != width || g->height != height) {
        gfx_resize_buffer(g, width, height, depth);
    }
    g->backend_active = display_pref;
    g->is_ide = is_ide;
    g->open = 1;
    snprintf(g->mode_desc, sizeof(g->mode_desc), "%s %dx%dx%d",
             display_pref == GFX_DISPLAY_RTG ? "RTG(H)" :
             (display_pref == GFX_DISPLAY_AGA ? "AGA(H)" : "AUTO(H)"),
             width, height, depth);
    return 0;
}

void gfx_plat_close(GfxContext *g)
{
    if (g) g->open = 0;
}

void gfx_plat_sync_palette(GfxContext *g) { (void)g; }
void gfx_plat_present(GfxContext *g) { (void)g; }

int gfx_plat_poll_event(GfxContext *g, GfxEvent *ev)
{
    (void)g;
    if (!ev) return 0;
    if (host_ev_head == host_ev_tail) return 0;
    *ev = host_ev_queue[host_ev_head];
    host_ev_head = (host_ev_head + 1) % 128;
    return 1;
}

int gfx_plat_wait_event(GfxContext *g, GfxEvent *ev, int timeout_ms)
{
    (void)timeout_ms;
    return gfx_plat_poll_event(g, ev);
}

void gfx_plat_set_title(GfxContext *g, const char *title) { (void)g; (void)title; }

#endif /* !__AMIGA__ */
