#ifndef WAYLAND_CLIENT_H
#define WAYLAND_CLIENT_H

#include <stdint.h>
#include <stddef.h>
#include <wayland-util.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Wire format opcodes for AmI x64 Wayland core + xdg_shell */
#define WL_DISPLAY_ID 1U

/* wl_display requests */
#define WL_DISPLAY_SYNC         0U
#define WL_DISPLAY_GET_REGISTRY 1U
/* wl_display events */
#define WL_DISPLAY_ERROR        0U
#define WL_DISPLAY_DELETE_ID    1U

/* wl_registry requests/events */
#define WL_REGISTRY_BIND          0U
#define WL_REGISTRY_GLOBAL        0U
#define WL_REGISTRY_GLOBAL_REMOVE 1U

/* wl_callback events */
#define WL_CALLBACK_DONE          0U

/* wl_compositor requests */
#define WL_COMPOSITOR_CREATE_SURFACE 0U

/* wl_surface requests */
#define WL_SURFACE_DESTROY       0U
#define WL_SURFACE_ATTACH        1U
#define WL_SURFACE_DAMAGE        2U
#define WL_SURFACE_FRAME         3U
#define WL_SURFACE_COMMIT        6U

/* wl_shm requests/events & formats */
#define WL_SHM_CREATE_POOL       0U
#define WL_SHM_FORMAT            0U
#define WL_SHM_FORMAT_ARGB8888   0U
#define WL_SHM_FORMAT_XRGB8888   1U

/* wl_shm_pool requests */
#define WL_SHM_POOL_CREATE_BUFFER 0U
#define WL_SHM_POOL_DESTROY       1U
#define WL_SHM_POOL_RESIZE        2U

/* wl_buffer requests/events */
#define WL_BUFFER_DESTROY        0U
#define WL_BUFFER_RELEASE        0U

/* wl_seat requests/events */
#define WL_SEAT_GET_POINTER      0U
#define WL_SEAT_GET_KEYBOARD     1U
#define WL_SEAT_CAPABILITIES     0U
#define WL_SEAT_NAME             1U
#define WL_SEAT_CAPABILITY_POINTER  1U
#define WL_SEAT_CAPABILITY_KEYBOARD 2U

/* wl_pointer events */
#define WL_POINTER_ENTER         0U
#define WL_POINTER_LEAVE         1U
#define WL_POINTER_MOTION        2U
#define WL_POINTER_BUTTON        3U

/* wl_keyboard events */
#define WL_KEYBOARD_ENTER        1U
#define WL_KEYBOARD_LEAVE        2U
#define WL_KEYBOARD_KEY          3U
#define WL_KEYBOARD_MODIFIERS    4U

/* wl_output events */
#define WL_OUTPUT_GEOMETRY       0U
#define WL_OUTPUT_MODE           1U
#define WL_OUTPUT_DONE           2U

/* xdg_wm_base / xdg_surface / xdg_toplevel */
#define XDG_WM_BASE_DESTROY         0U
#define XDG_WM_BASE_GET_XDG_SURFACE 2U
#define XDG_WM_BASE_PONG            3U
#define XDG_WM_BASE_PING            0U

#define XDG_SURFACE_DESTROY      0U
#define XDG_SURFACE_GET_TOPLEVEL 1U
#define XDG_SURFACE_ACK_CONF     4U
#define XDG_SURFACE_CONFIGURE    0U

#define XDG_TOPLEVEL_DESTROY     0U
#define XDG_TOPLEVEL_SET_TITLE   2U
#define XDG_TOPLEVEL_SET_APP_ID  3U
#define XDG_TOPLEVEL_CONFIGURE   0U
#define XDG_TOPLEVEL_CLOSE       1U

struct wl_display;
struct wl_proxy;
struct wl_registry;
struct wl_callback;
struct wl_compositor;
struct wl_surface;
struct wl_shm;
struct wl_shm_pool;
struct wl_buffer;
struct wl_seat;
struct wl_pointer;
struct wl_keyboard;
struct wl_output;
struct xdg_wm_base;
struct xdg_surface;
struct xdg_toplevel;

struct wl_registry_listener {
    void (*global)(void *data, struct wl_registry *reg, uint32_t name, const char *iface, uint32_t version);
    void (*global_remove)(void *data, struct wl_registry *reg, uint32_t name);
};

struct wl_callback_listener {
    void (*done)(void *data, struct wl_callback *cb, uint32_t time);
};

struct wl_buffer_listener {
    void (*release)(void *data, struct wl_buffer *buf);
};

struct wl_shm_listener {
    void (*format)(void *data, struct wl_shm *shm, uint32_t format);
};

struct wl_seat_listener {
    void (*capabilities)(void *data, struct wl_seat *seat, uint32_t caps);
    void (*name)(void *data, struct wl_seat *seat, const char *name);
};

struct wl_pointer_listener {
    void (*enter)(void *data, struct wl_pointer *ptr, uint32_t serial, struct wl_surface *surf, wl_fixed_t sx, wl_fixed_t sy);
    void (*leave)(void *data, struct wl_pointer *ptr, uint32_t serial, struct wl_surface *surf);
    void (*motion)(void *data, struct wl_pointer *ptr, uint32_t time, wl_fixed_t sx, wl_fixed_t sy);
    void (*button)(void *data, struct wl_pointer *ptr, uint32_t serial, uint32_t time, uint32_t button, uint32_t state);
};

struct wl_keyboard_listener {
    void (*enter)(void *data, struct wl_keyboard *kbd, uint32_t serial, struct wl_surface *surf);
    void (*leave)(void *data, struct wl_keyboard *kbd, uint32_t serial, struct wl_surface *surf);
    void (*key)(void *data, struct wl_keyboard *kbd, uint32_t serial, uint32_t time, uint32_t key, uint32_t state);
    void (*modifiers)(void *data, struct wl_keyboard *kbd, uint32_t serial, uint32_t mods_depressed);
};

struct wl_output_listener {
    void (*geometry)(void *data, struct wl_output *out, int32_t x, int32_t y, int32_t pw, int32_t ph, const char *make, const char *model);
    void (*mode)(void *data, struct wl_output *out, uint32_t flags, int32_t w, int32_t h, int32_t refresh);
    void (*done)(void *data, struct wl_output *out);
};

struct xdg_wm_base_listener {
    void (*ping)(void *data, struct xdg_wm_base *wm, uint32_t serial);
};

struct xdg_surface_listener {
    void (*configure)(void *data, struct xdg_surface *xs, uint32_t serial);
};

struct xdg_toplevel_listener {
    void (*configure)(void *data, struct xdg_toplevel *xt, int32_t w, int32_t h);
    void (*close)(void *data, struct xdg_toplevel *xt);
};

/* Core client API */
struct wl_display  *wl_display_connect(const char *name);
void                wl_display_disconnect(struct wl_display *dpy);
int                 wl_display_get_fd(struct wl_display *dpy);
int                 wl_display_flush(struct wl_display *dpy);
int                 wl_display_roundtrip(struct wl_display *dpy);
int                 wl_display_dispatch(struct wl_display *dpy);
int                 wl_display_dispatch_pending(struct wl_display *dpy);
struct wl_registry *wl_display_get_registry(struct wl_display *dpy);
struct wl_callback *wl_display_sync(struct wl_display *dpy);

int      wl_registry_add_listener(struct wl_registry *reg, const struct wl_registry_listener *l, void *data);
uint32_t wl_registry_bind_id(struct wl_registry *reg, uint32_t name, const char *iface, uint32_t version);
void    *wl_registry_bind(struct wl_registry *reg, uint32_t name, const char *iface, uint32_t version);

int wl_callback_add_listener(struct wl_callback *cb, const struct wl_callback_listener *l, void *data);
struct wl_surface *wl_compositor_create_surface(struct wl_compositor *c);
void wl_surface_destroy(struct wl_surface *s);
void wl_surface_attach(struct wl_surface *s, struct wl_buffer *buf, int32_t x, int32_t y);
void wl_surface_damage(struct wl_surface *s, int32_t x, int32_t y, int32_t w, int32_t h);
struct wl_callback *wl_surface_frame(struct wl_surface *s);
void wl_surface_commit(struct wl_surface *s);

int wl_shm_add_listener(struct wl_shm *shm, const struct wl_shm_listener *l, void *data);
struct wl_shm_pool *wl_shm_create_pool(struct wl_shm *shm, int fd, int32_t size);
struct wl_buffer   *wl_shm_pool_create_buffer(struct wl_shm_pool *pool, int32_t offset, int32_t w, int32_t h, int32_t stride, uint32_t format);
void wl_shm_pool_resize(struct wl_shm_pool *pool, int32_t size);
void wl_shm_pool_destroy(struct wl_shm_pool *pool);
int  wl_buffer_add_listener(struct wl_buffer *buf, const struct wl_buffer_listener *l, void *data);
void wl_buffer_destroy(struct wl_buffer *buf);

int wl_seat_add_listener(struct wl_seat *seat, const struct wl_seat_listener *l, void *data);
struct wl_pointer  *wl_seat_get_pointer(struct wl_seat *seat);
struct wl_keyboard *wl_seat_get_keyboard(struct wl_seat *seat);
int wl_pointer_add_listener(struct wl_pointer *ptr, const struct wl_pointer_listener *l, void *data);
int wl_keyboard_add_listener(struct wl_keyboard *kbd, const struct wl_keyboard_listener *l, void *data);
int wl_output_add_listener(struct wl_output *out, const struct wl_output_listener *l, void *data);

int xdg_wm_base_add_listener(struct xdg_wm_base *wm, const struct xdg_wm_base_listener *l, void *data);
void xdg_wm_base_pong(struct xdg_wm_base *wm, uint32_t serial);
struct xdg_surface  *xdg_wm_base_get_xdg_surface(struct xdg_wm_base *wm, struct wl_surface *surf);
int xdg_surface_add_listener(struct xdg_surface *xs, const struct xdg_surface_listener *l, void *data);
struct xdg_toplevel *xdg_surface_get_toplevel(struct xdg_surface *xs);
void xdg_surface_ack_configure(struct xdg_surface *xs, uint32_t serial);
void xdg_surface_destroy(struct xdg_surface *xs);
int xdg_toplevel_add_listener(struct xdg_toplevel *xt, const struct xdg_toplevel_listener *l, void *data);
void xdg_toplevel_set_title(struct xdg_toplevel *xt, const char *title);
void xdg_toplevel_set_app_id(struct xdg_toplevel *xt, const char *app_id);
void xdg_toplevel_destroy(struct xdg_toplevel *xt);

/* Internal accessors for libwayland-egl */
struct wl_display *_aix_wl_surface_display(struct wl_surface *s);
struct wl_shm     *_aix_wl_display_get_shm(struct wl_display *dpy);
void               _aix_wl_display_set_shm(struct wl_display *dpy, struct wl_shm *shm);

/* Shared wire helpers */
int _aix_wl_send_msg(int fd, uint32_t obj_id, uint16_t opcode, const uint8_t *payload, uint16_t plen, int pass_fd);
int _aix_wl_recv_msg(int fd, uint32_t *obj_id, uint16_t *opcode, uint8_t *payload, uint16_t cap, uint16_t *plen, int *got_fd);

#ifdef __cplusplus
}
#endif

#endif /* WAYLAND_CLIENT_H */
