#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <GL/gl.h>
#include "wayland-egl.h"

#ifndef SYS_memfd_create
#define SYS_memfd_create 354
#endif

struct wl_egl_window {
    struct wl_surface  *surf;
    struct wl_shm_pool *pool;
    struct wl_buffer   *buf[2];
    uint32_t           *pixels[2];
    int                 fd;
    size_t              map_sz;
    int                 w, h;
    int                 cur;
    void               *gl_ctx;
};

static int mk_shm_buf(struct wl_egl_window *ew, int w, int h) {
    size_t frame_sz = (size_t)w * (size_t)h * 4U;
    size_t total = frame_sz * 2U;
    int fd = (int)syscall(SYS_memfd_create, "wl-egl", 0);
    if (fd < 0) return -1;
    if (ftruncate(fd, (off_t)total) != 0) { close(fd); return -1; }
    void *m = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) { close(fd); return -1; }
    struct wl_display *dpy = _aix_wl_surface_display(ew->surf);
    struct wl_shm *shm = _aix_wl_display_get_shm(dpy);
    if (!shm) { munmap(m, total); close(fd); return -1; }
    ew->fd = fd;
    ew->map_sz = total;
    ew->pixels[0] = (uint32_t *)m;
    ew->pixels[1] = (uint32_t *)((uint8_t *)m + frame_sz);
    ew->pool = wl_shm_create_pool(shm, fd, (int32_t)total);
    ew->buf[0] = wl_shm_pool_create_buffer(ew->pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
    ew->buf[1] = wl_shm_pool_create_buffer(ew->pool, (int32_t)frame_sz, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
    return 0;
}

static void free_shm_buf(struct wl_egl_window *ew) {
    if (ew->buf[0]) { wl_buffer_destroy(ew->buf[0]); ew->buf[0] = NULL; }
    if (ew->buf[1]) { wl_buffer_destroy(ew->buf[1]); ew->buf[1] = NULL; }
    if (ew->pool)   { wl_shm_pool_destroy(ew->pool); ew->pool = NULL; }
    if (ew->pixels[0] && ew->map_sz) { munmap(ew->pixels[0], ew->map_sz); }
    ew->pixels[0] = ew->pixels[1] = NULL;
    ew->map_sz = 0;
    if (ew->fd >= 0) { close(ew->fd); ew->fd = -1; }
}

struct wl_egl_window *wl_egl_window_create(struct wl_surface *surface, int width, int height) {
    if (!surface || width <= 0 || height <= 0) return NULL;
    struct wl_egl_window *ew = (struct wl_egl_window *)calloc(1, sizeof(*ew));
    if (!ew) return NULL;
    ew->surf = surface;
    ew->fd = -1;
    ew->w = width;
    ew->h = height;
    if (mk_shm_buf(ew, width, height) != 0) { free(ew); return NULL; }
    ew->gl_ctx = aiXGLCreateContext(width, height, ew->pixels[0]);
    if (ew->gl_ctx) aiXGLMakeCurrent(ew->gl_ctx);
    return ew;
}

void wl_egl_window_destroy(struct wl_egl_window *ew) {
    if (!ew) return;
    if (ew->gl_ctx) { aiXGLDestroyContext(ew->gl_ctx); ew->gl_ctx = NULL; }
    free_shm_buf(ew);
    free(ew);
}

void wl_egl_window_resize(struct wl_egl_window *ew, int width, int height, int dx, int dy) {
    (void)dx; (void)dy;
    if (!ew || width <= 0 || height <= 0) return;
    if (ew->w == width && ew->h == height) return;
    if (ew->gl_ctx) { aiXGLDestroyContext(ew->gl_ctx); ew->gl_ctx = NULL; }
    free_shm_buf(ew);
    ew->w = width; ew->h = height; ew->cur = 0;
    if (mk_shm_buf(ew, width, height) == 0) {
        ew->gl_ctx = aiXGLCreateContext(width, height, ew->pixels[0]);
        if (ew->gl_ctx) aiXGLMakeCurrent(ew->gl_ctx);
    }
}

void wl_egl_window_get_attached_size(struct wl_egl_window *ew, int *w, int *h) {
    if (!ew) return;
    if (w) *w = ew->w;
    if (h) *h = ew->h;
}

void *wl_egl_get_gl_ctx(struct wl_egl_window *ew) { return ew ? ew->gl_ctx : NULL; }
uint32_t *wl_egl_get_pixels(struct wl_egl_window *ew) { return ew ? ew->pixels[ew->cur] : NULL; }

int wl_egl_swap_buffers(struct wl_egl_window *ew) {
    if (!ew || !ew->surf || !ew->buf[ew->cur]) return -1;
    wl_surface_attach(ew->surf, ew->buf[ew->cur], 0, 0);
    wl_surface_damage(ew->surf, 0, 0, ew->w, ew->h);
    wl_surface_commit(ew->surf);
    /* Wait briefly for compositor read so single-context Mesa pointer stays safe */
    int next = ew->cur ^ 1;
    memcpy(ew->pixels[next], ew->pixels[ew->cur], (size_t)ew->w * (size_t)ew->h * 4U);
    ew->cur = next;
    if (ew->gl_ctx) {
        aiXGLDestroyContext(ew->gl_ctx);
        ew->gl_ctx = aiXGLCreateContext(ew->w, ew->h, ew->pixels[ew->cur]);
        if (ew->gl_ctx) aiXGLMakeCurrent(ew->gl_ctx);
    }
    return 0;
}
