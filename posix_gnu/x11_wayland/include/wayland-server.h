#ifndef WAYLAND_SERVER_H
#define WAYLAND_SERVER_H

#include <stdint.h>
#include <stddef.h>
#include <wayland-util.h>
#include <wayland-client.h>

#ifdef __cplusplus
extern "C" {
#endif

struct wl_server_display;
struct wl_event_loop;
struct wl_global;
struct wl_client;
struct wl_resource;

typedef void (*wl_server_msg_cb_t)(struct wl_client *client, uint32_t obj_id, uint16_t opcode,
                                   const uint8_t *payload, uint16_t plen, int got_fd, void *user_data);
typedef void (*wl_client_disc_cb_t)(struct wl_client *client, void *user_data);

struct wl_server_display *wl_display_create(void);
void                      wl_display_destroy(struct wl_server_display *dpy);
int                       wl_display_add_socket(struct wl_server_display *dpy, const char *name);
int                       wl_display_add_socket_auto(struct wl_server_display *dpy, char *out_name, size_t cap);
void                      wl_display_set_callbacks(struct wl_server_display *dpy,
                                                   wl_server_msg_cb_t on_msg,
                                                   wl_client_disc_cb_t on_disc,
                                                   void *user_data);
int                       wl_display_add_global_info(struct wl_server_display *dpy, const char *iface, uint32_t version);
int                       wl_display_pump(struct wl_server_display *dpy, int wait_ms);
int                       wl_display_client_count(struct wl_server_display *dpy);
struct wl_client         *wl_display_get_client(struct wl_server_display *dpy, int idx);
int                       wl_client_post_event(struct wl_client *c, uint32_t obj_id, uint16_t opcode,
                                               const uint8_t *payload, uint16_t plen);
int                       wl_client_id(struct wl_client *c);
int                       wl_client_fd(struct wl_client *c);
int                       wl_client_alive(struct wl_client *c);

/* Convenience wire encoders (host byte order = big-endian on m68k) */
static inline void wl_put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}
static inline uint32_t wl_get_u32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}
static inline uint16_t wl_put_str(uint8_t *p, const char *s) {
    uint32_t len = 0;
    while (s && s[len]) len++;
    len++; /* include NUL */
    wl_put_u32(p, len);
    for (uint32_t i = 0; i < len; i++) p[4 + i] = (uint8_t)(s ? s[i] : 0);
    uint32_t pad = (4U - (len & 3U)) & 3U;
    for (uint32_t i = 0; i < pad; i++) p[4 + len + i] = 0;
    return (uint16_t)(4U + len + pad);
}
static inline uint16_t wl_get_str(const uint8_t *p, uint16_t avail, char *out, size_t cap) {
    if (avail < 4U) { if (cap) out[0] = '\0'; return 0; }
    uint32_t len = wl_get_u32(p);
    uint32_t pad = (4U - (len & 3U)) & 3U;
    if (4U + len + pad > avail) { if (cap) out[0] = '\0'; return 0; }
    size_t cp = (len > 0 && len - 1 < cap) ? (len - 1) : (cap ? cap - 1 : 0);
    for (size_t i = 0; i < cp; i++) out[i] = (char)p[4 + i];
    if (cap) out[cp] = '\0';
    return (uint16_t)(4U + len + pad);
}

#ifdef __cplusplus
}
#endif

#endif /* WAYLAND_SERVER_H */
