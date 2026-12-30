#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "wayland-client.h"

#ifndef SYS_memfd_create
#define SYS_memfd_create 354
#endif

static struct wl_compositor *g_comp = NULL;
static struct wl_shm        *g_shm  = NULL;
static struct xdg_wm_base   *g_xdg  = NULL;
static int g_run = 1;

static void on_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
    (void)d;
    if (strcmp(iface, "wl_compositor") == 0) g_comp = wl_registry_bind(r, name, iface, ver < 4 ? ver : 4);
    else if (strcmp(iface, "wl_shm") == 0)  g_shm  = wl_registry_bind(r, name, iface, 1);
    else if (strcmp(iface, "xdg_wm_base") == 0) g_xdg = wl_registry_bind(r, name, iface, ver < 2 ? ver : 2);
}
static const struct wl_registry_listener g_reg_l = { on_global, NULL };
static void on_top_close(void *d, struct xdg_toplevel *t) { (void)d; (void)t; g_run = 0; }
static const struct xdg_toplevel_listener g_top_l = { NULL, on_top_close };

static void put_px(uint32_t *fb, int W, int H, int x, int y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < W && y < H) fb[y * W + x] = c;
}
static void draw_line(uint32_t *fb, int W, int H, int x0, int y0, int x1, int y1, uint32_t c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (int g = 0; g < 512; g++) {
        put_px(fb, W, H, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err; if (e2 >= dy) { err += dy; x0 += sx; } if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int main(int argc, char **argv) {
    const char *sock = NULL; int hold_ms = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) sock = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
    }
    struct wl_display *dpy = wl_display_connect(sock);
    if (!dpy) { fprintf(stderr, "wl-clock: cannot connect\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &g_reg_l, NULL);
    wl_display_roundtrip(dpy);
    if (!g_comp || !g_shm || !g_xdg) { wl_display_disconnect(dpy); return 1; }

    struct wl_surface *surf = wl_compositor_create_surface(g_comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(g_xdg, surf);
    struct xdg_toplevel *xt = xdg_surface_get_toplevel(xs);
    xdg_toplevel_add_listener(xt, &g_top_l, NULL);
    xdg_toplevel_set_title(xt, "wl-clock");
    wl_display_roundtrip(dpy);

    int W = 180, H = 180; size_t sz = (size_t)W * (size_t)H * 4U;
    int fd = (int)syscall(SYS_memfd_create, "wl-clock", 0);
    ftruncate(fd, (off_t)sz);
    uint32_t *pix = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    struct wl_shm_pool *pool = wl_shm_create_pool(g_shm, fd, (int32_t)sz);
    struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, W, H, W * 4, WL_SHM_FORMAT_ARGB8888);

    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    while (g_run) {
        struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
        int elapsed = (int)((tn.tv_sec - t0.tv_sec) * 1000 + (tn.tv_nsec - t0.tv_nsec) / 1000000);
        if (hold_ms > 0 && elapsed >= hold_ms) break;
        time_t now = time(NULL); struct tm *tm = localtime(&now);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) pix[y * W + x] = 0xE60F172AU; /* translucent dark card */
        int cx = W / 2, cy = H / 2, r = 72;
        for (int a = 0; a < 360; a++) {
            double rad = a * 3.14159265 / 180.0;
            put_px(pix, W, H, cx + (int)(cos(rad) * r), cy + (int)(sin(rad) * r), 0xFF38BDF8U);
            put_px(pix, W, H, cx + (int)(cos(rad) * (r - 1)), cy + (int)(sin(rad) * (r - 1)), 0xFF0EA5E9U);
        }
        if (tm) {
            double ha = (((tm->tm_hour % 12) * 30.0 + tm->tm_min * 0.5) - 90.0) * 3.14159265 / 180.0;
            double ma = ((tm->tm_min * 6.0) - 90.0) * 3.14159265 / 180.0;
            double sa = ((tm->tm_sec * 6.0) - 90.0) * 3.14159265 / 180.0;
            draw_line(pix, W, H, cx, cy, cx + (int)(cos(ha) * 38), cy + (int)(sin(ha) * 38), 0xFFF8FAFDU);
            draw_line(pix, W, H, cx, cy, cx + (int)(cos(ma) * 54), cy + (int)(sin(ma) * 54), 0xFF38BDF8U);
            draw_line(pix, W, H, cx, cy, cx + (int)(cos(sa) * 62), cy + (int)(sin(sa) * 62), 0xFFF43F5EU);
        }
        wl_surface_attach(surf, buf, 0, 0);
        wl_surface_damage(surf, 0, 0, W, H);
        wl_surface_commit(surf);
        wl_display_dispatch_pending(dpy);
        usleep(120000);
    }
    wl_buffer_destroy(buf); wl_shm_pool_destroy(pool); munmap(pix, sz); close(fd);
    xdg_toplevel_destroy(xt); xdg_surface_destroy(xs); wl_surface_destroy(surf);
    wl_display_disconnect(dpy);
    return 0;
}
