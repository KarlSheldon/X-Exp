#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "wayland-client.h"
#include "wayland-server.h"

#define WL_MAX_OBJS 128

enum wl_obj_kind {
    WOK_NONE = 0, WOK_DISPLAY, WOK_REGISTRY, WOK_CALLBACK, WOK_COMPOSITOR,
    WOK_SURFACE, WOK_SHM, WOK_SHM_POOL, WOK_BUFFER, WOK_SEAT, WOK_POINTER,
    WOK_KEYBOARD, WOK_OUTPUT, WOK_XDG_WM_BASE, WOK_XDG_SURFACE, WOK_XDG_TOPLEVEL
};

typedef struct wl_obj {
    uint32_t id;
    int      kind;
    const void *listener;
    void    *data;
    struct wl_display *dpy;
} wl_obj_t;

struct wl_display {
    int       fd;
    uint32_t  next_id;
    int       sync_done;
    struct wl_shm *shm;
    wl_obj_t  objs[WL_MAX_OBJS];
};

static wl_obj_t *wl_alloc_obj(struct wl_display *dpy, int kind) {
    for (int i = 0; i < WL_MAX_OBJS; i++) {
        if (dpy->objs[i].kind == WOK_NONE) {
            dpy->objs[i].id = dpy->next_id++;
            dpy->objs[i].kind = kind;
            dpy->objs[i].listener = NULL;
            dpy->objs[i].data = NULL;
            dpy->objs[i].dpy = dpy;
            return &dpy->objs[i];
        }
    }
    return NULL;
}

static wl_obj_t *wl_find_obj(struct wl_display *dpy, uint32_t id) {
    for (int i = 0; i < WL_MAX_OBJS; i++) {
        if (dpy->objs[i].kind != WOK_NONE && dpy->objs[i].id == id) return &dpy->objs[i];
    }
    return NULL;
}

struct wl_display *wl_display_connect(const char *name) {
    const char *dir = getenv("XDG_RUNTIME_DIR");
    if (!dir || !dir[0]) dir = "/tmp";
    const char *sock = (name && name[0]) ? name : getenv("WAYLAND_DISPLAY");
    if (!sock || !sock[0]) sock = "wayland-0";
    char path[108];
    if (sock[0] == '/') snprintf(path, sizeof(path), "%s", sock);
    else snprintf(path, sizeof(path), "%s/%s", dir, sock);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, path, sizeof(sa.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        close(fd);
        return NULL;
    }
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);

    struct wl_display *dpy = (struct wl_display *)calloc(1, sizeof(*dpy));
    if (!dpy) { close(fd); return NULL; }
    dpy->fd = fd;
    dpy->next_id = 2U;
    dpy->objs[0].id = WL_DISPLAY_ID;
    dpy->objs[0].kind = WOK_DISPLAY;
    dpy->objs[0].dpy = dpy;
    return dpy;
}

void wl_display_disconnect(struct wl_display *dpy) {
    if (!dpy) return;
    if (dpy->fd >= 0) close(dpy->fd);
    free(dpy);
}

int wl_display_get_fd(struct wl_display *dpy) { return dpy ? dpy->fd : -1; }
int wl_display_flush(struct wl_display *dpy) { return (dpy && dpy->fd >= 0) ? 0 : -1; }

static void wl_dispatch_one(struct wl_display *dpy, uint32_t oid, uint16_t op, const uint8_t *pl, uint16_t plen) {
    wl_obj_t *o = wl_find_obj(dpy, oid);
    if (!o) return;
    if (o->kind == WOK_DISPLAY) {
        if (op == WL_DISPLAY_DELETE_ID && plen >= 4U) {
            uint32_t did = wl_get_u32(pl);
            wl_obj_t *do_ = wl_find_obj(dpy, did);
            if (do_) do_->kind = WOK_NONE;
        }
    } else if (o->kind == WOK_REGISTRY && o->listener) {
        const struct wl_registry_listener *l = (const struct wl_registry_listener *)o->listener;
        if (op == WL_REGISTRY_GLOBAL && l->global && plen >= 12U) {
            uint32_t name = wl_get_u32(pl);
            char iface[64];
            uint16_t off = wl_get_str(pl + 4, (uint16_t)(plen - 4), iface, sizeof(iface));
            uint32_t ver = (4 + off + 4 <= plen) ? wl_get_u32(pl + 4 + off) : 1U;
            l->global(o->data, (struct wl_registry *)o, name, iface, ver);
        }
    } else if (o->kind == WOK_CALLBACK) {
        if (op == WL_CALLBACK_DONE) {
            uint32_t t = (plen >= 4U) ? wl_get_u32(pl) : 0U;
            if (o->listener) {
                const struct wl_callback_listener *l = (const struct wl_callback_listener *)o->listener;
                if (l->done) l->done(o->data, (struct wl_callback *)o, t);
            } else if (o->data == (void *)&dpy->sync_done) {
                dpy->sync_done = 1;
            }
            o->kind = WOK_NONE;
        }
    } else if (o->kind == WOK_SHM && o->listener) {
        const struct wl_shm_listener *l = (const struct wl_shm_listener *)o->listener;
        if (op == WL_SHM_FORMAT && l->format && plen >= 4U) l->format(o->data, (struct wl_shm *)o, wl_get_u32(pl));
    } else if (o->kind == WOK_BUFFER && o->listener) {
        const struct wl_buffer_listener *l = (const struct wl_buffer_listener *)o->listener;
        if (op == WL_BUFFER_RELEASE && l->release) l->release(o->data, (struct wl_buffer *)o);
    } else if (o->kind == WOK_SEAT && o->listener) {
        const struct wl_seat_listener *l = (const struct wl_seat_listener *)o->listener;
        if (op == WL_SEAT_CAPABILITIES && l->capabilities && plen >= 4U) l->capabilities(o->data, (struct wl_seat *)o, wl_get_u32(pl));
        else if (op == WL_SEAT_NAME && l->name) { char nm[32]; wl_get_str(pl, plen, nm, sizeof(nm)); l->name(o->data, (struct wl_seat *)o, nm); }
    } else if (o->kind == WOK_POINTER && o->listener) {
        const struct wl_pointer_listener *l = (const struct wl_pointer_listener *)o->listener;
        if (op == WL_POINTER_ENTER && l->enter && plen >= 16U) {
            l->enter(o->data, (struct wl_pointer *)o, wl_get_u32(pl), (struct wl_surface *)wl_find_obj(dpy, wl_get_u32(pl + 4)),
                     (wl_fixed_t)wl_get_u32(pl + 8), (wl_fixed_t)wl_get_u32(pl + 12));
        } else if (op == WL_POINTER_MOTION && l->motion && plen >= 12U) {
            l->motion(o->data, (struct wl_pointer *)o, wl_get_u32(pl), (wl_fixed_t)wl_get_u32(pl + 4), (wl_fixed_t)wl_get_u32(pl + 8));
        } else if (op == WL_POINTER_BUTTON && l->button && plen >= 16U) {
            l->button(o->data, (struct wl_pointer *)o, wl_get_u32(pl), wl_get_u32(pl + 4), wl_get_u32(pl + 8), wl_get_u32(pl + 12));
        } else if (op == WL_POINTER_LEAVE && l->leave && plen >= 8U) {
            l->leave(o->data, (struct wl_pointer *)o, wl_get_u32(pl), (struct wl_surface *)wl_find_obj(dpy, wl_get_u32(pl + 4)));
        }
    } else if (o->kind == WOK_KEYBOARD && o->listener) {
        const struct wl_keyboard_listener *l = (const struct wl_keyboard_listener *)o->listener;
        if (op == WL_KEYBOARD_KEY && l->key && plen >= 16U) {
            l->key(o->data, (struct wl_keyboard *)o, wl_get_u32(pl), wl_get_u32(pl + 4), wl_get_u32(pl + 8), wl_get_u32(pl + 12));
        } else if (op == WL_KEYBOARD_MODIFIERS && l->modifiers && plen >= 8U) {
            l->modifiers(o->data, (struct wl_keyboard *)o, wl_get_u32(pl), wl_get_u32(pl + 4));
        }
    } else if (o->kind == WOK_OUTPUT && o->listener) {
        const struct wl_output_listener *l = (const struct wl_output_listener *)o->listener;
        if (op == WL_OUTPUT_MODE && l->mode && plen >= 16U) {
            l->mode(o->data, (struct wl_output *)o, wl_get_u32(pl), (int32_t)wl_get_u32(pl + 4), (int32_t)wl_get_u32(pl + 8), (int32_t)wl_get_u32(pl + 12));
        } else if (op == WL_OUTPUT_DONE && l->done) {
            l->done(o->data, (struct wl_output *)o);
        }
    } else if (o->kind == WOK_XDG_WM_BASE && o->listener) {
        const struct xdg_wm_base_listener *l = (const struct xdg_wm_base_listener *)o->listener;
        if (op == XDG_WM_BASE_PING && l->ping && plen >= 4U) l->ping(o->data, (struct xdg_wm_base *)o, wl_get_u32(pl));
    } else if (o->kind == WOK_XDG_SURFACE && o->listener) {
        const struct xdg_surface_listener *l = (const struct xdg_surface_listener *)o->listener;
        if (op == XDG_SURFACE_CONFIGURE && l->configure && plen >= 4U) l->configure(o->data, (struct xdg_surface *)o, wl_get_u32(pl));
    } else if (o->kind == WOK_XDG_TOPLEVEL && o->listener) {
        const struct xdg_toplevel_listener *l = (const struct xdg_toplevel_listener *)o->listener;
        if (op == XDG_TOPLEVEL_CONFIGURE && l->configure && plen >= 8U) l->configure(o->data, (struct xdg_toplevel *)o, (int32_t)wl_get_u32(pl), (int32_t)wl_get_u32(pl + 4));
        else if (op == XDG_TOPLEVEL_CLOSE && l->close) l->close(o->data, (struct xdg_toplevel *)o);
    }
}

int wl_display_dispatch_pending(struct wl_display *dpy) {
    if (!dpy) return -1;
    int cnt = 0;
    for (;;) {
        uint32_t oid = 0; uint16_t op = 0, plen = 0; uint8_t pl[512];
        int r = _aix_wl_recv_msg(dpy->fd, &oid, &op, pl, sizeof(pl), &plen, NULL);
        if (r == 0) break;
        if (r < 0) return -1;
        wl_dispatch_one(dpy, oid, op, pl, plen);
        cnt++;
    }
    return cnt;
}

int wl_display_dispatch(struct wl_display *dpy) {
    if (!dpy) return -1;
    struct pollfd pfd = { dpy->fd, POLLIN, 0 };
    poll(&pfd, 1, 20);
    return wl_display_dispatch_pending(dpy);
}

struct wl_callback *wl_display_sync(struct wl_display *dpy) {
    if (!dpy) return NULL;
    wl_obj_t *cb = wl_alloc_obj(dpy, WOK_CALLBACK);
    if (!cb) return NULL;
    uint8_t pl[4]; wl_put_u32(pl, cb->id);
    _aix_wl_send_msg(dpy->fd, WL_DISPLAY_ID, WL_DISPLAY_SYNC, pl, 4, -1);
    return (struct wl_callback *)cb;
}

int wl_display_roundtrip(struct wl_display *dpy) {
    if (!dpy) return -1;
    wl_obj_t *cb = (wl_obj_t *)wl_display_sync(dpy);
    if (!cb) return -1;
    dpy->sync_done = 0;
    cb->data = (void *)&dpy->sync_done;
    for (int i = 0; i < 400 && !dpy->sync_done; i++) {
        if (wl_display_dispatch_pending(dpy) < 0) return -1;
        if (!dpy->sync_done) {
            struct pollfd pfd = { dpy->fd, POLLIN, 0 };
            poll(&pfd, 1, 10);
        }
    }
    return dpy->sync_done ? 0 : -1;
}

struct wl_registry *wl_display_get_registry(struct wl_display *dpy) {
    if (!dpy) return NULL;
    wl_obj_t *reg = wl_alloc_obj(dpy, WOK_REGISTRY);
    if (!reg) return NULL;
    uint8_t pl[4]; wl_put_u32(pl, reg->id);
    _aix_wl_send_msg(dpy->fd, WL_DISPLAY_ID, WL_DISPLAY_GET_REGISTRY, pl, 4, -1);
    return (struct wl_registry *)reg;
}

int wl_registry_add_listener(struct wl_registry *r, const struct wl_registry_listener *l, void *data) {
    wl_obj_t *o = (wl_obj_t *)r; o->listener = l; o->data = data; return 0;
}

void *wl_registry_bind(struct wl_registry *r, uint32_t name, const char *iface, uint32_t version) {
    wl_obj_t *ro = (wl_obj_t *)r;
    if (!ro || !iface) return NULL;
    int kind = WOK_COMPOSITOR;
    if (strcmp(iface, "wl_compositor") == 0) kind = WOK_COMPOSITOR;
    else if (strcmp(iface, "wl_shm") == 0) kind = WOK_SHM;
    else if (strcmp(iface, "wl_seat") == 0) kind = WOK_SEAT;
    else if (strcmp(iface, "wl_output") == 0) kind = WOK_OUTPUT;
    else if (strcmp(iface, "xdg_wm_base") == 0) kind = WOK_XDG_WM_BASE;
    wl_obj_t *no = wl_alloc_obj(ro->dpy, kind);
    if (!no) return NULL;
    uint8_t pl[128]; uint16_t off = 0;
    wl_put_u32(pl + off, name); off += 4;
    off += wl_put_str(pl + off, iface);
    wl_put_u32(pl + off, version); off += 4;
    wl_put_u32(pl + off, no->id); off += 4;
    _aix_wl_send_msg(ro->dpy->fd, ro->id, WL_REGISTRY_BIND, pl, off, -1);
    if (kind == WOK_SHM) ro->dpy->shm = (struct wl_shm *)no;
    return no;
}

int wl_callback_add_listener(struct wl_callback *c, const struct wl_callback_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)c; o->listener = l; o->data = d; return 0;
}

struct wl_surface *wl_compositor_create_surface(struct wl_compositor *c) {
    wl_obj_t *co = (wl_obj_t *)c;
    wl_obj_t *so = wl_alloc_obj(co->dpy, WOK_SURFACE);
    if (!so) return NULL;
    uint8_t pl[4]; wl_put_u32(pl, so->id);
    _aix_wl_send_msg(co->dpy->fd, co->id, WL_COMPOSITOR_CREATE_SURFACE, pl, 4, -1);
    return (struct wl_surface *)so;
}

void wl_surface_destroy(struct wl_surface *s) {
    wl_obj_t *o = (wl_obj_t *)s; if (!o) return;
    _aix_wl_send_msg(o->dpy->fd, o->id, WL_SURFACE_DESTROY, NULL, 0, -1);
    o->kind = WOK_NONE;
}
void wl_surface_attach(struct wl_surface *s, struct wl_buffer *b, int32_t x, int32_t y) {
    wl_obj_t *so = (wl_obj_t *)s, *bo = (wl_obj_t *)b;
    uint8_t pl[12]; wl_put_u32(pl, bo ? bo->id : 0U); wl_put_u32(pl + 4, (uint32_t)x); wl_put_u32(pl + 8, (uint32_t)y);
    _aix_wl_send_msg(so->dpy->fd, so->id, WL_SURFACE_ATTACH, pl, 12, -1);
}
void wl_surface_damage(struct wl_surface *s, int32_t x, int32_t y, int32_t w, int32_t h) {
    wl_obj_t *so = (wl_obj_t *)s;
    uint8_t pl[16]; wl_put_u32(pl, (uint32_t)x); wl_put_u32(pl + 4, (uint32_t)y); wl_put_u32(pl + 8, (uint32_t)w); wl_put_u32(pl + 12, (uint32_t)h);
    _aix_wl_send_msg(so->dpy->fd, so->id, WL_SURFACE_DAMAGE, pl, 16, -1);
}
struct wl_callback *wl_surface_frame(struct wl_surface *s) {
    wl_obj_t *so = (wl_obj_t *)s;
    wl_obj_t *cb = wl_alloc_obj(so->dpy, WOK_CALLBACK);
    if (!cb) return NULL;
    uint8_t pl[4]; wl_put_u32(pl, cb->id);
    _aix_wl_send_msg(so->dpy->fd, so->id, WL_SURFACE_FRAME, pl, 4, -1);
    return (struct wl_callback *)cb;
}
void wl_surface_commit(struct wl_surface *s) {
    wl_obj_t *so = (wl_obj_t *)s;
    _aix_wl_send_msg(so->dpy->fd, so->id, WL_SURFACE_COMMIT, NULL, 0, -1);
}

int wl_shm_add_listener(struct wl_shm *shm, const struct wl_shm_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)shm; o->listener = l; o->data = d; return 0;
}
struct wl_shm_pool *wl_shm_create_pool(struct wl_shm *shm, int fd, int32_t size) {
    wl_obj_t *so = (wl_obj_t *)shm;
    wl_obj_t *po = wl_alloc_obj(so->dpy, WOK_SHM_POOL);
    if (!po) return NULL;
    uint8_t pl[8]; wl_put_u32(pl, po->id); wl_put_u32(pl + 4, (uint32_t)size);
    _aix_wl_send_msg(so->dpy->fd, so->id, WL_SHM_CREATE_POOL, pl, 8, fd);
    return (struct wl_shm_pool *)po;
}
struct wl_buffer *wl_shm_pool_create_buffer(struct wl_shm_pool *pool, int32_t off, int32_t w, int32_t h, int32_t stride, uint32_t fmt) {
    wl_obj_t *po = (wl_obj_t *)pool;
    wl_obj_t *bo = wl_alloc_obj(po->dpy, WOK_BUFFER);
    if (!bo) return NULL;
    uint8_t pl[24];
    wl_put_u32(pl, bo->id); wl_put_u32(pl + 4, (uint32_t)off);
    wl_put_u32(pl + 8, (uint32_t)w); wl_put_u32(pl + 12, (uint32_t)h);
    wl_put_u32(pl + 16, (uint32_t)stride); wl_put_u32(pl + 20, fmt);
    _aix_wl_send_msg(po->dpy->fd, po->id, WL_SHM_POOL_CREATE_BUFFER, pl, 24, -1);
    return (struct wl_buffer *)bo;
}
void wl_shm_pool_resize(struct wl_shm_pool *pool, int32_t size) {
    wl_obj_t *po = (wl_obj_t *)pool;
    uint8_t pl[4]; wl_put_u32(pl, (uint32_t)size);
    _aix_wl_send_msg(po->dpy->fd, po->id, WL_SHM_POOL_RESIZE, pl, 4, -1);
}
void wl_shm_pool_destroy(struct wl_shm_pool *pool) {
    wl_obj_t *po = (wl_obj_t *)pool; if (!po) return;
    _aix_wl_send_msg(po->dpy->fd, po->id, WL_SHM_POOL_DESTROY, NULL, 0, -1);
    po->kind = WOK_NONE;
}
int wl_buffer_add_listener(struct wl_buffer *b, const struct wl_buffer_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)b; o->listener = l; o->data = d; return 0;
}
void wl_buffer_destroy(struct wl_buffer *b) {
    wl_obj_t *o = (wl_obj_t *)b; if (!o) return;
    _aix_wl_send_msg(o->dpy->fd, o->id, WL_BUFFER_DESTROY, NULL, 0, -1);
    o->kind = WOK_NONE;
}

int wl_seat_add_listener(struct wl_seat *seat, const struct wl_seat_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)seat; o->listener = l; o->data = d; return 0;
}
struct wl_pointer *wl_seat_get_pointer(struct wl_seat *seat) {
    wl_obj_t *so = (wl_obj_t *)seat;
    wl_obj_t *po = wl_alloc_obj(so->dpy, WOK_POINTER);
    if (!po) return NULL;
    uint8_t pl[4]; wl_put_u32(pl, po->id);
    _aix_wl_send_msg(so->dpy->fd, so->id, WL_SEAT_GET_POINTER, pl, 4, -1);
    return (struct wl_pointer *)po;
}
struct wl_keyboard *wl_seat_get_keyboard(struct wl_seat *seat) {
    wl_obj_t *so = (wl_obj_t *)seat;
    wl_obj_t *ko = wl_alloc_obj(so->dpy, WOK_KEYBOARD);
    if (!ko) return NULL;
    uint8_t pl[4]; wl_put_u32(pl, ko->id);
    _aix_wl_send_msg(so->dpy->fd, so->id, WL_SEAT_GET_KEYBOARD, pl, 4, -1);
    return (struct wl_keyboard *)ko;
}
int wl_pointer_add_listener(struct wl_pointer *p, const struct wl_pointer_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)p; o->listener = l; o->data = d; return 0;
}
int wl_keyboard_add_listener(struct wl_keyboard *k, const struct wl_keyboard_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)k; o->listener = l; o->data = d; return 0;
}
int wl_output_add_listener(struct wl_output *out, const struct wl_output_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)out; o->listener = l; o->data = d; return 0;
}

int xdg_wm_base_add_listener(struct xdg_wm_base *wm, const struct xdg_wm_base_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)wm; o->listener = l; o->data = d; return 0;
}
void xdg_wm_base_pong(struct xdg_wm_base *wm, uint32_t serial) {
    wl_obj_t *o = (wl_obj_t *)wm;
    uint8_t pl[4]; wl_put_u32(pl, serial);
    _aix_wl_send_msg(o->dpy->fd, o->id, XDG_WM_BASE_PONG, pl, 4, -1);
}
struct xdg_surface *xdg_wm_base_get_xdg_surface(struct xdg_wm_base *wm, struct wl_surface *s) {
    wl_obj_t *wo = (wl_obj_t *)wm, *so = (wl_obj_t *)s;
    wl_obj_t *xo = wl_alloc_obj(wo->dpy, WOK_XDG_SURFACE);
    if (!xo) return NULL;
    uint8_t pl[8]; wl_put_u32(pl, xo->id); wl_put_u32(pl + 4, so->id);
    _aix_wl_send_msg(wo->dpy->fd, wo->id, XDG_WM_BASE_GET_XDG_SURFACE, pl, 8, -1);
    return (struct xdg_surface *)xo;
}
int xdg_surface_add_listener(struct xdg_surface *xs, const struct xdg_surface_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)xs; o->listener = l; o->data = d; return 0;
}
struct xdg_toplevel *xdg_surface_get_toplevel(struct xdg_surface *xs) {
    wl_obj_t *xo = (wl_obj_t *)xs;
    wl_obj_t *to = wl_alloc_obj(xo->dpy, WOK_XDG_TOPLEVEL);
    if (!to) return NULL;
    uint8_t pl[4]; wl_put_u32(pl, to->id);
    _aix_wl_send_msg(xo->dpy->fd, xo->id, XDG_SURFACE_GET_TOPLEVEL, pl, 4, -1);
    return (struct xdg_toplevel *)to;
}
void xdg_surface_ack_configure(struct xdg_surface *xs, uint32_t serial) {
    wl_obj_t *xo = (wl_obj_t *)xs;
    uint8_t pl[4]; wl_put_u32(pl, serial);
    _aix_wl_send_msg(xo->dpy->fd, xo->id, XDG_SURFACE_ACK_CONF, pl, 4, -1);
}
void xdg_surface_destroy(struct xdg_surface *xs) {
    wl_obj_t *o = (wl_obj_t *)xs; if (!o) return;
    _aix_wl_send_msg(o->dpy->fd, o->id, XDG_SURFACE_DESTROY, NULL, 0, -1);
    o->kind = WOK_NONE;
}
int xdg_toplevel_add_listener(struct xdg_toplevel *xt, const struct xdg_toplevel_listener *l, void *d) {
    wl_obj_t *o = (wl_obj_t *)xt; o->listener = l; o->data = d; return 0;
}
void xdg_toplevel_set_title(struct xdg_toplevel *xt, const char *title) {
    wl_obj_t *to = (wl_obj_t *)xt;
    uint8_t pl[128]; uint16_t n = wl_put_str(pl, title ? title : "");
    _aix_wl_send_msg(to->dpy->fd, to->id, XDG_TOPLEVEL_SET_TITLE, pl, n, -1);
}
void xdg_toplevel_set_app_id(struct xdg_toplevel *xt, const char *app_id) {
    wl_obj_t *to = (wl_obj_t *)xt;
    uint8_t pl[128]; uint16_t n = wl_put_str(pl, app_id ? app_id : "");
    _aix_wl_send_msg(to->dpy->fd, to->id, XDG_TOPLEVEL_SET_APP_ID, pl, n, -1);
}
void xdg_toplevel_destroy(struct xdg_toplevel *xt) {
    wl_obj_t *o = (wl_obj_t *)xt; if (!o) return;
    _aix_wl_send_msg(o->dpy->fd, o->id, XDG_TOPLEVEL_DESTROY, NULL, 0, -1);
    o->kind = WOK_NONE;
}

struct wl_display *_aix_wl_surface_display(struct wl_surface *s) {
    return s ? ((wl_obj_t *)s)->dpy : NULL;
}
struct wl_shm *_aix_wl_display_get_shm(struct wl_display *dpy) { return dpy ? dpy->shm : NULL; }
void _aix_wl_display_set_shm(struct wl_display *dpy, struct wl_shm *shm) { if (dpy) dpy->shm = shm; }
