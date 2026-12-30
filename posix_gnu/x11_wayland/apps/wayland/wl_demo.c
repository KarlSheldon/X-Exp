#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <GL/gl.h>
#include "wayland-client.h"
#include "wayland-egl.h"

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

int main(int argc, char **argv) {
    const char *sock = NULL;
    int hold_ms = 0, max_frames = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) sock = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = atoi(argv[++i]);
    }
    struct wl_display *dpy = wl_display_connect(sock);
    if (!dpy) { fprintf(stderr, "wl-demo: cannot connect to Wayland\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &g_reg_l, NULL);
    wl_display_roundtrip(dpy);
    if (!g_comp || !g_shm || !g_xdg) { fprintf(stderr, "wl-demo: missing globals\n"); wl_display_disconnect(dpy); return 1; }

    struct wl_surface *surf = wl_compositor_create_surface(g_comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(g_xdg, surf);
    struct xdg_toplevel *xt = xdg_surface_get_toplevel(xs);
    xdg_toplevel_add_listener(xt, &g_top_l, NULL);
    xdg_toplevel_set_title(xt, "wl-demo (Wayland + Mesa3D GLES)");
    wl_display_roundtrip(dpy);

    int W = 320, H = 220;
    struct wl_egl_window *ew = wl_egl_window_create(surf, W, H);
    if (!ew) { fprintf(stderr, "wl-demo: wl_egl_window_create failed\n"); wl_display_disconnect(dpy); return 1; }

    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int f = 0; g_run; f++) {
        struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
        int elapsed = (int)((tn.tv_sec - t0.tv_sec) * 1000 + (tn.tv_nsec - t0.tv_nsec) / 1000000);
        if ((hold_ms > 0 && elapsed >= hold_ms) || (max_frames > 0 && f >= max_frames)) break;
        glViewport(0, 0, W, H);
        glClearColor(0.06f, 0.14f, 0.22f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(-1.3, 1.3, -1.0, 1.0, -2.0, 2.0);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        float a = (float)f * 0.08f;
        glBegin(GL_TRIANGLES);
        glColor3f(0.14f, 0.78f, 0.96f); glVertex3f(cosf(a) * 0.8f, sinf(a) * 0.8f, 0.0f);
        glColor3f(0.20f, 0.95f, 0.55f); glVertex3f(cosf(a + 2.094f) * 0.8f, sinf(a + 2.094f) * 0.8f, 0.0f);
        glColor3f(0.98f, 0.45f, 0.32f); glVertex3f(cosf(a + 4.188f) * 0.8f, sinf(a + 4.188f) * 0.8f, 0.0f);
        glEnd();
        glFinish();
        wl_egl_swap_buffers(ew);
        wl_display_dispatch_pending(dpy);
        usleep(45000);
    }
    wl_egl_window_destroy(ew);
    xdg_toplevel_destroy(xt);
    xdg_surface_destroy(xs);
    wl_surface_destroy(surf);
    wl_display_disconnect(dpy);
    return 0;
}
