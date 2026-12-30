#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include "wayland-server.h"

#define WL_SRV_MAX_CLIENTS 32
#define WL_SRV_MAX_GLOBALS 16

struct wl_client {
    int alive;
    int id;
    int fd;
};

struct wl_global_info {
    char     iface[48];
    uint32_t version;
};

struct wl_server_display {
    int                   listen_fd;
    char                  sock_path[108];
    int                   next_cid;
    wl_server_msg_cb_t    on_msg;
    wl_client_disc_cb_t   on_disc;
    void                 *user_data;
    struct wl_global_info globals[WL_SRV_MAX_GLOBALS];
    int                   nglobals;
    struct wl_client      clients[WL_SRV_MAX_CLIENTS];
};

struct wl_server_display *wl_display_create(void) {
    struct wl_server_display *d = (struct wl_server_display *)calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->listen_fd = -1;
    d->next_cid = 1;
    return d;
}

void wl_display_destroy(struct wl_server_display *dpy) {
    if (!dpy) return;
    for (int i = 0; i < WL_SRV_MAX_CLIENTS; i++) {
        if (dpy->clients[i].alive && dpy->clients[i].fd >= 0) close(dpy->clients[i].fd);
    }
    if (dpy->listen_fd >= 0) close(dpy->listen_fd);
    if (dpy->sock_path[0]) unlink(dpy->sock_path);
    free(dpy);
}

int wl_display_add_socket(struct wl_server_display *dpy, const char *name) {
    if (!dpy) return -1;
    const char *dir = getenv("XDG_RUNTIME_DIR");
    if (!dir || !dir[0]) dir = "/tmp";
    mkdir(dir, 0777);
    const char *sock = (name && name[0]) ? name : "wayland-0";
    if (sock[0] == '/') snprintf(dpy->sock_path, sizeof(dpy->sock_path), "%s", sock);
    else snprintf(dpy->sock_path, sizeof(dpy->sock_path), "%s/%s", dir, sock);
    unlink(dpy->sock_path);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    strncpy(sa.sun_path, dpy->sock_path, sizeof(sa.sun_path) - 1);
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) { close(fd); return -1; }
    chmod(dpy->sock_path, 0666);
    if (listen(fd, 16) < 0) { close(fd); unlink(dpy->sock_path); return -1; }
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    dpy->listen_fd = fd;
    return 0;
}

int wl_display_add_socket_auto(struct wl_server_display *dpy, char *out_name, size_t cap) {
    for (int i = 0; i < 8; i++) {
        char nm[32];
        snprintf(nm, sizeof(nm), "wayland-%d", i);
        if (wl_display_add_socket(dpy, nm) == 0) {
            if (out_name && cap) snprintf(out_name, cap, "%s", nm);
            return 0;
        }
    }
    return -1;
}

void wl_display_set_callbacks(struct wl_server_display *dpy,
                              wl_server_msg_cb_t on_msg,
                              wl_client_disc_cb_t on_disc,
                              void *user_data) {
    if (!dpy) return;
    dpy->on_msg = on_msg;
    dpy->on_disc = on_disc;
    dpy->user_data = user_data;
}

int wl_display_add_global_info(struct wl_server_display *dpy, const char *iface, uint32_t version) {
    if (!dpy || !iface || dpy->nglobals >= WL_SRV_MAX_GLOBALS) return -1;
    snprintf(dpy->globals[dpy->nglobals].iface, sizeof(dpy->globals[0].iface), "%s", iface);
    dpy->globals[dpy->nglobals].version = version;
    dpy->nglobals++;
    return dpy->nglobals;
}

int wl_display_client_count(struct wl_server_display *dpy) {
    if (!dpy) return 0;
    int cnt = 0;
    for (int i = 0; i < WL_SRV_MAX_CLIENTS; i++) if (dpy->clients[i].alive) cnt++;
    return cnt;
}

struct wl_client *wl_display_get_client(struct wl_server_display *dpy, int idx) {
    if (!dpy || idx < 0 || idx >= WL_SRV_MAX_CLIENTS) return NULL;
    return dpy->clients[idx].alive ? &dpy->clients[idx] : NULL;
}

int wl_client_id(struct wl_client *c) { return c ? c->id : 0; }
int wl_client_fd(struct wl_client *c) { return c ? c->fd : -1; }
int wl_client_alive(struct wl_client *c) { return c ? c->alive : 0; }

int wl_client_post_event(struct wl_client *c, uint32_t obj_id, uint16_t opcode,
                         const uint8_t *payload, uint16_t plen) {
    if (!c || !c->alive || c->fd < 0) return -1;
    return _aix_wl_send_msg(c->fd, obj_id, opcode, payload, plen, -1);
}

int wl_display_pump(struct wl_server_display *dpy, int wait_ms) {
    if (!dpy || dpy->listen_fd < 0) return -1;
    struct pollfd pfds[WL_SRV_MAX_CLIENTS + 1];
    int map[WL_SRV_MAX_CLIENTS + 1];
    int np = 0;
    pfds[np].fd = dpy->listen_fd; pfds[np].events = POLLIN; pfds[np].revents = 0; map[np] = -1; np++;
    for (int i = 0; i < WL_SRV_MAX_CLIENTS; i++) {
        if (dpy->clients[i].alive) {
            pfds[np].fd = dpy->clients[i].fd;
            pfds[np].events = POLLIN;
            pfds[np].revents = 0;
            map[np] = i;
            np++;
        }
    }
    int pr = poll(pfds, (nfds_t)np, wait_ms);
    if (pr <= 0) return 0;

    int events = 0;
    if (pfds[0].revents & POLLIN) {
        int cfd = accept(dpy->listen_fd, NULL, NULL);
        if (cfd >= 0) {
            int fl = fcntl(cfd, F_GETFL, 0);
            if (fl >= 0) fcntl(cfd, F_SETFL, fl | O_NONBLOCK);
            int slot = -1;
            for (int i = 0; i < WL_SRV_MAX_CLIENTS; i++) if (!dpy->clients[i].alive) { slot = i; break; }
            if (slot >= 0) {
                dpy->clients[slot].alive = 1;
                dpy->clients[slot].id = dpy->next_cid++;
                dpy->clients[slot].fd = cfd;
                events++;
            } else close(cfd);
        }
    }

    for (int k = 1; k < np; k++) {
        int ci = map[k];
        if (ci < 0 || !dpy->clients[ci].alive) continue;
        if (!(pfds[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
        for (int burst = 0; burst < 32; burst++) {
            uint32_t oid = 0; uint16_t op = 0, plen = 0; int got_fd = -1;
            uint8_t pl[512];
            int r = _aix_wl_recv_msg(dpy->clients[ci].fd, &oid, &op, pl, sizeof(pl), &plen, &got_fd);
            if (r == 0) break;
            if (r < 0) {
                if (got_fd >= 0) close(got_fd);
                if (dpy->on_disc) dpy->on_disc(&dpy->clients[ci], dpy->user_data);
                close(dpy->clients[ci].fd);
                dpy->clients[ci].fd = -1;
                dpy->clients[ci].alive = 0;
                events++;
                break;
            }
            if (oid == WL_DISPLAY_ID && op == WL_DISPLAY_SYNC && plen >= 4U) {
                uint32_t cb_id = wl_get_u32(pl);
                uint8_t ev[4]; wl_put_u32(ev, 0U);
                wl_client_post_event(&dpy->clients[ci], cb_id, WL_CALLBACK_DONE, ev, 4);
                wl_put_u32(ev, cb_id);
                wl_client_post_event(&dpy->clients[ci], WL_DISPLAY_ID, WL_DISPLAY_DELETE_ID, ev, 4);
            } else if (oid == WL_DISPLAY_ID && op == WL_DISPLAY_GET_REGISTRY && plen >= 4U) {
                uint32_t reg_id = wl_get_u32(pl);
                for (int g = 0; g < dpy->nglobals; g++) {
                    uint8_t ev[128]; uint16_t off = 0;
                    wl_put_u32(ev + off, (uint32_t)(g + 1)); off += 4;
                    off += wl_put_str(ev + off, dpy->globals[g].iface);
                    wl_put_u32(ev + off, dpy->globals[g].version); off += 4;
                    wl_client_post_event(&dpy->clients[ci], reg_id, WL_REGISTRY_GLOBAL, ev, off);
                }
            } else if (dpy->on_msg) {
                dpy->on_msg(&dpy->clients[ci], oid, op, pl, plen, got_fd, dpy->user_data);
            } else if (got_fd >= 0) {
                close(got_fd);
            }
            events++;
        }
    }
    return events;
}
