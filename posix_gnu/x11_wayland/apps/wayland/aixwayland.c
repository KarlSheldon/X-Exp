#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "wayland-server.h"
#include "aix_disp_out.h"

#define MAX_POOLS  32
#define MAX_BUFS   64
#define MAX_SURFS  48
#define PANEL_H    24
#define DEC_H      20

typedef struct wl_srv_pool {
    int       used;
    struct wl_client *client;
    uint32_t  id;
    int       fd;
    void     *addr;
    size_t    size;
} wl_srv_pool_t;

typedef struct wl_srv_buf {
    int       used;
    struct wl_client *client;
    uint32_t  id;
    int       pool_idx;
    int32_t   offset, w, h, stride;
    uint32_t  format;
} wl_srv_buf_t;

typedef struct wl_srv_surf {
    int       used;
    struct wl_client *client;
    uint32_t  id;
    uint32_t  xdg_surf_id;
    uint32_t  xdg_top_id;
    int       pending_buf;
    int       attached_buf;
    int       x, y, w, h;
    int       z;
    int       mapped;
    uint32_t  pending_frame_cb;
    char      title[64];
} wl_srv_surf_t;

typedef struct wl_seat_reg {
    struct wl_client *client;
    uint32_t comp_id;
    uint32_t shm_id;
    uint32_t seat_id;
    uint32_t xdg_base_id;
    uint32_t ptr_id;
    uint32_t kbd_id;
    uint32_t out_id;
} wl_seat_reg_t;

static volatile sig_atomic_t g_quit = 0;
static volatile sig_atomic_t g_toggle_depth = 0;

static aix_disp_out_t g_disp;
static uint32_t *g_fb = NULL;
static uint32_t g_scr_w = 640, g_scr_h = 440;
static char g_sock_name[64] = "wayland-0";
static int g_dirty = 1;
static int g_mx = 320, g_my = 220;
static int g_focus_surf = -1;
static int g_drag_surf = -1, g_drag_ox = 0, g_drag_oy = 0;
static uint32_t g_next_z = 1;
static uint32_t g_serial = 1;

static wl_srv_pool_t g_pools[MAX_POOLS];
static wl_srv_buf_t  g_bufs[MAX_BUFS];
static wl_srv_surf_t g_surfs[MAX_SURFS];
static wl_seat_reg_t g_seats[32];

static void on_sig(int sig) {
    if (sig == SIGUSR1) g_toggle_depth = 1;
    else g_quit = 1;
}

static uint64_t now_ms(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static int find_pool(struct wl_client *c, uint32_t id) {
    for (int i = 0; i < MAX_POOLS; i++) if (g_pools[i].used && g_pools[i].client == c && g_pools[i].id == id) return i;
    return -1;
}
static int find_buf(struct wl_client *c, uint32_t id) {
    for (int i = 0; i < MAX_BUFS; i++) if (g_bufs[i].used && g_bufs[i].client == c && g_bufs[i].id == id) return i;
    return -1;
}
static int find_surf(struct wl_client *c, uint32_t id) {
    for (int i = 0; i < MAX_SURFS; i++) if (g_surfs[i].used && g_surfs[i].client == c && g_surfs[i].id == id) return i;
    return -1;
}
static int find_surf_xdg(struct wl_client *c, uint32_t xid) {
    for (int i = 0; i < MAX_SURFS; i++) if (g_surfs[i].used && g_surfs[i].client == c && g_surfs[i].xdg_surf_id == xid) return i;
    return -1;
}
static int find_surf_top(struct wl_client *c, uint32_t tid) {
    for (int i = 0; i < MAX_SURFS; i++) if (g_surfs[i].used && g_surfs[i].client == c && g_surfs[i].xdg_top_id == tid) return i;
    return -1;
}

static wl_seat_reg_t *get_seat_reg(struct wl_client *c) {
    int id = wl_client_id(c);
    if (id <= 0 || id >= 32) return NULL;
    g_seats[id].client = c;
    return &g_seats[id];
}

static void on_client_disc(struct wl_client *c, void *ud) {
    (void)ud;
    int id = wl_client_id(c);
    if (id > 0 && id < 32) memset(&g_seats[id], 0, sizeof(g_seats[id]));
    for (int i = 0; i < MAX_SURFS; i++) if (g_surfs[i].used && g_surfs[i].client == c) {
        if (g_focus_surf == i) g_focus_surf = -1;
        if (g_drag_surf == i) g_drag_surf = -1;
        memset(&g_surfs[i], 0, sizeof(g_surfs[i]));
    }
    for (int i = 0; i < MAX_BUFS; i++) if (g_bufs[i].used && g_bufs[i].client == c) memset(&g_bufs[i], 0, sizeof(g_bufs[i]));
    for (int i = 0; i < MAX_POOLS; i++) if (g_pools[i].used && g_pools[i].client == c) {
        if (g_pools[i].addr && g_pools[i].size) munmap(g_pools[i].addr, g_pools[i].size);
        if (g_pools[i].fd >= 0) close(g_pools[i].fd);
        memset(&g_pools[i], 0, sizeof(g_pools[i]));
    }
    g_dirty = 1;
}

static void on_client_msg(struct wl_client *c, uint32_t oid, uint16_t op,
                          const uint8_t *pl, uint16_t plen, int got_fd, void *ud) {
    (void)ud;
    wl_seat_reg_t *cr = get_seat_reg(c);

    /* Registry bind: global iface advertised with names 1..5 */
    if (op == WL_REGISTRY_BIND && plen >= 12U &&
        (!cr || (oid != cr->comp_id && oid != cr->shm_id && oid != cr->seat_id && oid != cr->xdg_base_id)) &&
        find_surf(c, oid) < 0 && find_pool(c, oid) < 0 && find_buf(c, oid) < 0 &&
        find_surf_xdg(c, oid) < 0 && find_surf_top(c, oid) < 0) {
        uint32_t name = wl_get_u32(pl);
        char iface[64];
        uint16_t off = wl_get_str(pl + 4, (uint16_t)(plen - 4), iface, sizeof(iface));
        uint32_t new_id = (4 + off + 8 <= plen) ? wl_get_u32(pl + 4 + off + 4) : 0U;
        if (name == 1 || strcmp(iface, "wl_compositor") == 0) {
            if (cr) cr->comp_id = new_id;
        } else if (name == 2 || strcmp(iface, "wl_shm") == 0) {
            if (cr) cr->shm_id = new_id;
            uint8_t ev[4];
            wl_put_u32(ev, WL_SHM_FORMAT_ARGB8888); wl_client_post_event(c, new_id, WL_SHM_FORMAT, ev, 4);
            wl_put_u32(ev, WL_SHM_FORMAT_XRGB8888); wl_client_post_event(c, new_id, WL_SHM_FORMAT, ev, 4);
        } else if (name == 3 || strcmp(iface, "wl_seat") == 0) {
            if (cr) cr->seat_id = new_id;
            uint8_t ev[32];
            wl_put_u32(ev, WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_KEYBOARD);
            wl_client_post_event(c, new_id, WL_SEAT_CAPABILITIES, ev, 4);
            uint16_t n = wl_put_str(ev, "seat0");
            wl_client_post_event(c, new_id, WL_SEAT_NAME, ev, n);
        } else if (name == 4 || strcmp(iface, "wl_output") == 0) {
            if (cr) cr->out_id = new_id;
            uint8_t ev[16];
            wl_put_u32(ev, 1U); wl_put_u32(ev + 4, g_scr_w); wl_put_u32(ev + 8, g_scr_h); wl_put_u32(ev + 12, 60000U);
            wl_client_post_event(c, new_id, WL_OUTPUT_MODE, ev, 16);
            wl_client_post_event(c, new_id, WL_OUTPUT_DONE, NULL, 0);
        } else if (name == 5 || strcmp(iface, "xdg_wm_base") == 0) {
            if (cr) cr->xdg_base_id = new_id;
        }
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* wl_compositor.create_surface */
    if (cr && oid == cr->comp_id && op == WL_COMPOSITOR_CREATE_SURFACE && plen == 4U) {
        uint32_t sid = wl_get_u32(pl);
        for (int i = 0; i < MAX_SURFS; i++) if (!g_surfs[i].used) {
            wl_srv_surf_t *s = &g_surfs[i]; memset(s, 0, sizeof(*s));
            s->used = 1; s->client = c; s->id = sid; s->pending_buf = -1; s->attached_buf = -1;
            int ptop = (g_disp.mode == AIX_DISP_FULLSCREEN) ? 20 : 0;
            s->x = 28 + (i % 4) * 180; s->y = ptop + PANEL_H + DEC_H + 18 + (i % 4) * 28;
            s->w = 320; s->h = 200; s->z = (int)g_next_z++;
            snprintf(s->title, sizeof(s->title), "Wayland Surface #%d", i + 1);
            g_focus_surf = i;
            break;
        }
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* wl_seat.get_pointer / get_keyboard */
    if (cr && oid == cr->seat_id) {
        if (op == WL_SEAT_GET_POINTER && plen == 4U) cr->ptr_id = wl_get_u32(pl);
        else if (op == WL_SEAT_GET_KEYBOARD && plen == 4U) cr->kbd_id = wl_get_u32(pl);
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* xdg_wm_base.get_xdg_surface */
    if (cr && oid == cr->xdg_base_id) {
        if (op == XDG_WM_BASE_GET_XDG_SURFACE && plen == 8U) {
            int psi = find_surf(c, wl_get_u32(pl + 4));
            if (psi >= 0) g_surfs[psi].xdg_surf_id = wl_get_u32(pl);
        }
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* wl_shm.create_pool(new_id, size) with SCM_RIGHTS fd */
    if (cr && oid == cr->shm_id && op == WL_SHM_CREATE_POOL && plen == 8U && got_fd >= 0) {
        uint32_t pid = wl_get_u32(pl);
        uint32_t sz  = wl_get_u32(pl + 4);
        void *addr = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, got_fd, 0);
        if (addr != MAP_FAILED) {
            int slot = -1; for (int i = 0; i < MAX_POOLS; i++) if (!g_pools[i].used) { slot = i; break; }
            if (slot >= 0) {
                g_pools[slot].used = 1; g_pools[slot].client = c; g_pools[slot].id = pid;
                g_pools[slot].fd = got_fd; g_pools[slot].addr = addr; g_pools[slot].size = sz;
                return;
            }
            munmap(addr, sz);
        }
        close(got_fd);
        return;
    }

    /* wl_shm_pool.create_buffer */
    int pi = find_pool(c, oid);
    if (pi >= 0) {
        if (op == WL_SHM_POOL_CREATE_BUFFER && plen >= 24U) {
            for (int i = 0; i < MAX_BUFS; i++) if (!g_bufs[i].used) {
                g_bufs[i].used = 1; g_bufs[i].client = c; g_bufs[i].id = wl_get_u32(pl);
                g_bufs[i].pool_idx = pi;
                g_bufs[i].offset = (int32_t)wl_get_u32(pl + 4);
                g_bufs[i].w      = (int32_t)wl_get_u32(pl + 8);
                g_bufs[i].h      = (int32_t)wl_get_u32(pl + 12);
                g_bufs[i].stride = (int32_t)wl_get_u32(pl + 16);
                g_bufs[i].format = wl_get_u32(pl + 20);
                break;
            }
        } else if (op == WL_SHM_POOL_DESTROY) {
            if (g_pools[pi].addr && g_pools[pi].size) munmap(g_pools[pi].addr, g_pools[pi].size);
            if (g_pools[pi].fd >= 0) close(g_pools[pi].fd);
            memset(&g_pools[pi], 0, sizeof(g_pools[pi]));
        }
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* wl_buffer.destroy */
    int bi = find_buf(c, oid);
    if (bi >= 0 && op == WL_BUFFER_DESTROY) {
        memset(&g_bufs[bi], 0, sizeof(g_bufs[bi]));
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* wl_surface ops */
    int si = find_surf(c, oid);
    if (si >= 0) {
        wl_srv_surf_t *s = &g_surfs[si];
        if (op == WL_SURFACE_ATTACH && plen >= 4U) {
            s->pending_buf = find_buf(c, wl_get_u32(pl));
        } else if (op == WL_SURFACE_FRAME && plen >= 4U) {
            s->pending_frame_cb = wl_get_u32(pl);
        } else if (op == WL_SURFACE_COMMIT) {
            if (s->pending_buf >= 0) {
                int old = s->attached_buf;
                s->attached_buf = s->pending_buf;
                s->w = g_bufs[s->attached_buf].w;
                s->h = g_bufs[s->attached_buf].h;
                s->mapped = 1;
                if (old >= 0 && old != s->attached_buf && g_bufs[old].used) {
                    wl_client_post_event(c, g_bufs[old].id, WL_BUFFER_RELEASE, NULL, 0);
                }
            }
            if (s->pending_frame_cb) {
                uint8_t ev[4]; wl_put_u32(ev, (uint32_t)now_ms());
                wl_client_post_event(c, s->pending_frame_cb, WL_CALLBACK_DONE, ev, 4);
                s->pending_frame_cb = 0;
            }
            g_dirty = 1;
        } else if (op == WL_SURFACE_DESTROY) {
            if (g_focus_surf == si) g_focus_surf = -1;
            memset(s, 0, sizeof(*s));
            g_dirty = 1;
        }
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* xdg_wm_base.get_xdg_surface(new_id, surface_id) */
    if (op == XDG_WM_BASE_GET_XDG_SURFACE && plen == 8U) {
        int psi = find_surf(c, wl_get_u32(pl + 4));
        if (psi >= 0) g_surfs[psi].xdg_surf_id = wl_get_u32(pl);
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* xdg_surface.get_toplevel */
    int xsi = find_surf_xdg(c, oid);
    if (xsi >= 0) {
        if (op == XDG_SURFACE_GET_TOPLEVEL && plen == 4U) {
            uint32_t tid = wl_get_u32(pl);
            g_surfs[xsi].xdg_top_id = tid;
            uint8_t ev[8]; wl_put_u32(ev, (uint32_t)g_surfs[xsi].w); wl_put_u32(ev + 4, (uint32_t)g_surfs[xsi].h);
            wl_client_post_event(c, tid, XDG_TOPLEVEL_CONFIGURE, ev, 8);
            wl_put_u32(ev, g_serial++);
            wl_client_post_event(c, oid, XDG_SURFACE_CONFIGURE, ev, 4);
        }
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* xdg_toplevel.set_title */
    int tsi = find_surf_top(c, oid);
    if (tsi >= 0) {
        if (op == XDG_TOPLEVEL_SET_TITLE) {
            wl_get_str(pl, plen, g_surfs[tsi].title, sizeof(g_surfs[tsi].title));
            g_dirty = 1;
        }
        if (got_fd >= 0) close(got_fd);
        return;
    }

    /* wl_seat get_pointer/get_keyboard (ignore extra tracking unless needed) */
    if (op == WL_SEAT_GET_POINTER && plen == 4U) {
        wl_seat_reg_t *sr = get_seat_reg(c); if (sr) sr->ptr_id = wl_get_u32(pl);
    } else if (op == WL_SEAT_GET_KEYBOARD && plen == 4U) {
        wl_seat_reg_t *sr = get_seat_reg(c); if (sr) sr->kbd_id = wl_get_u32(pl);
    }
    if (got_fd >= 0) close(got_fd);
}

static void render_desktop(struct wl_server_display *srv) {
    /* Modern Wayland teal-slate gradient backdrop */
    for (uint32_t y = 0; y < g_scr_h; y++) {
        uint32_t t = (y * 255U) / (g_scr_h ? g_scr_h : 1U);
        uint32_t r = 14U + (t * 14U) / 255U;
        uint32_t g = 34U + (t * 38U) / 255U;
        uint32_t b = 48U + (t * 42U) / 255U;
        uint32_t c = 0xFF000000U | (r << 16) | (g << 8) | b;
        uint32_t *row = g_fb + y * g_scr_w;
        for (uint32_t x = 0; x < g_scr_w; x++) row[x] = c;
    }

    int order[MAX_SURFS], ns = 0;
    for (int i = 0; i < MAX_SURFS; i++) if (g_surfs[i].used && g_surfs[i].mapped) order[ns++] = i;
    for (int i = 0; i < ns - 1; i++)
        for (int j = i + 1; j < ns; j++)
            if (g_surfs[order[j]].z < g_surfs[order[i]].z) { int t = order[i]; order[i] = order[j]; order[j] = t; }

    for (int k = 0; k < ns; k++) {
        int si = order[k];
        wl_srv_surf_t *s = &g_surfs[si];
        int focused = (si == g_focus_surf);
        /* Soft drop shadow */
        if (aix_x64_fill_try(&g_disp, g_fb, g_scr_w, g_scr_h, s->x + 5, s->y - DEC_H + 5, (uint32_t)s->w, (uint32_t)(s->h + DEC_H), 0x55000000U, 1) != 0)
            aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, s->x + 5, s->y - DEC_H + 5, (uint32_t)s->w, (uint32_t)(s->h + DEC_H), 0x55000000U, 1);
        /* SSD header bar */
        uint32_t hbg = focused ? 0xFF0284C7U : 0xFF334155U;
        aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, s->x, s->y - DEC_H, (uint32_t)s->w, DEC_H, hbg, 0);
        aix_draw_text8x16(g_fb, g_scr_w, g_scr_h, s->x + 8, s->y - DEC_H + 2, s->title, 0xFFF8FAFDU, 0, 0);
        /* Close pill */
        aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, s->x + s->w - 18, s->y - DEC_H + 3, 14, 14, 0xFFEF4444U, 0);
        aix_draw_text8x16(g_fb, g_scr_w, g_scr_h, s->x + s->w - 15, s->y - DEC_H + 1, "x", 0xFFFFFFFFU, 0, 0);
        /* Composite attached wl_shm buffer */
        if (s->attached_buf >= 0 && g_bufs[s->attached_buf].used) {
            wl_srv_buf_t *b = &g_bufs[s->attached_buf];
            wl_srv_pool_t *p = &g_pools[b->pool_idx];
            if (p->used && p->addr && (size_t)b->offset + (size_t)b->h * (size_t)b->stride <= p->size) {
                const uint32_t *src = (const uint32_t *)((const uint8_t *)p->addr + b->offset);
                int alpha = (b->format == WL_SHM_FORMAT_ARGB8888) ? 1 : 0;
                if (aix_x64_blit_try(&g_disp, g_fb, g_scr_w, g_scr_h, src, (uint32_t)b->w, (uint32_t)b->h,
                                     s->x, s->y, (uint32_t)b->w, (uint32_t)b->h, 0, 0, alpha, 0) != 0) {
                    aix_sw_blit_rect(g_fb, g_scr_w, g_scr_h, src, (uint32_t)b->w, (uint32_t)b->h,
                                     s->x, s->y, (uint32_t)b->w, (uint32_t)b->h, 0, 0, alpha, 0);
                }
            }
        }
    }

    /* Top Wayland panel (below Intuition screen title bar in fullscreen mode) */
    int ptop = (g_disp.mode == AIX_DISP_FULLSCREEN) ? 20 : 0;
    if (aix_x64_fill_try(&g_disp, g_fb, g_scr_w, g_scr_h, 0, ptop, g_scr_w, PANEL_H, 0xE00B141CU, 1) != 0)
        aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, 0, ptop, g_scr_w, PANEL_H, 0xFF0B141CU, 0);
    aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, 0, ptop + PANEL_H - 1, g_scr_w, 1, 0xFF0EA5E9U, 0);
    const char *mstr = (g_disp.mode == AIX_DISP_FULLSCREEN) ? "FULLSCREEN" : (g_disp.mode == AIX_DISP_FIXED ? "FIXED" : "SCALED");
    const char *bstr = aix_x64_available(1, g_disp.use_x64) ? "x64-bridge" : "68k-SW";
    char panel[128];
    snprintf(panel, sizeof(panel), " aixwayland  %s  [%s]  [%s]  clients:%d  surfaces:%d%s",
             g_sock_name, mstr, bstr, wl_display_client_count(srv), ns,
             g_disp.mode == AIX_DISP_FULLSCREEN ? "  | Amiga+M: WB" : "");
    aix_draw_text8x16(g_fb, g_scr_w, g_scr_h, 4, ptop + 4, panel, 0xFFE0F2FEU, 0, 0);

    if (g_disp.mode == AIX_DISP_FULLSCREEN) aix_draw_cursor(g_fb, g_scr_w, g_scr_h, g_mx, g_my, 1);
    aix_disp_present(&g_disp, g_fb);
    g_dirty = 0;
}

static void handle_disp_event(const amiga_wb_event_t *ev) {
    if (ev->type == AIX_EV_CLOSE) { g_quit = 1; return; }
    if (ev->type == AIX_EV_MOUSE_MOVE) {
        g_mx = ev->x; g_my = ev->y;
        if (g_drag_surf >= 0 && g_surfs[g_drag_surf].used) {
            int min_y = ((g_disp.mode == AIX_DISP_FULLSCREEN) ? 20 : 0) + PANEL_H + DEC_H;
            g_surfs[g_drag_surf].x = g_mx - g_drag_ox;
            g_surfs[g_drag_surf].y = g_my - g_drag_oy;
            if (g_surfs[g_drag_surf].y < min_y) g_surfs[g_drag_surf].y = min_y;
            g_dirty = 1;
        }
        if (g_disp.mode == AIX_DISP_FULLSCREEN) g_dirty = 1;
    } else if (ev->type == AIX_EV_MOUSE_DOWN) {
        g_mx = ev->x; g_my = ev->y;
        int hit = -1, best_z = -1, in_hdr = 0, in_close = 0;
        for (int i = 0; i < MAX_SURFS; i++) {
            wl_srv_surf_t *s = &g_surfs[i];
            if (!s->used || !s->mapped) continue;
            if (g_mx >= s->x && g_mx < s->x + s->w && g_my >= s->y - DEC_H && g_my < s->y + s->h && s->z > best_z) {
                best_z = s->z; hit = i; in_hdr = (g_my < s->y); in_close = (in_hdr && g_mx >= s->x + s->w - 18);
            }
        }
        if (hit >= 0) {
            g_surfs[hit].z = (int)g_next_z++; g_focus_surf = hit; g_dirty = 1;
            if (in_close && g_surfs[hit].xdg_top_id) {
                wl_client_post_event(g_surfs[hit].client, g_surfs[hit].xdg_top_id, XDG_TOPLEVEL_CLOSE, NULL, 0);
            } else if (in_hdr) {
                g_drag_surf = hit; g_drag_ox = g_mx - g_surfs[hit].x; g_drag_oy = g_my - g_surfs[hit].y;
            }
        }
    } else if (ev->type == AIX_EV_MOUSE_UP) {
        g_drag_surf = -1;
    }
}

int main(int argc, char **argv) {
    aix_x11wl_prefs_t prefs;
    aix_x11wl_read_prefs(&prefs);
    int mode = prefs.wl_mode;
    int use_x64 = prefs.wl_x64;
    uint32_t hold_ms = 0;
    const char *ready_file = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) snprintf(g_sock_name, sizeof(g_sock_name), "%s", argv[++i]);
        else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            i++;
            if (strcmp(argv[i], "fixed") == 0) mode = AIX_DISP_FIXED;
            else if (strcmp(argv[i], "fullscreen") == 0) mode = AIX_DISP_FULLSCREEN;
            else mode = AIX_DISP_SCALED;
        } else if (strcmp(argv[i], "--geometry") == 0 && i + 1 < argc) {
            sscanf(argv[++i], "%ux%u", &g_scr_w, &g_scr_h);
        } else if (strcmp(argv[i], "--x64-bridge") == 0) use_x64 = 1;
        else if (strcmp(argv[i], "--no-x64-bridge") == 0) use_x64 = 0;
        else if (strcmp(argv[i], "--ready-file") == 0 && i + 1 < argc) ready_file = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = (uint32_t)strtoul(argv[++i], NULL, 10);
    }
    if (mode == AIX_DISP_FULLSCREEN) { g_scr_w = 1024; g_scr_h = 768; }
    if (g_scr_w < 320) g_scr_w = 320;
    if (g_scr_h < 240) g_scr_h = 240;

    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    signal(SIGUSR1, on_sig);
    signal(SIGPIPE, SIG_IGN);

    g_fb = (uint32_t *)calloc((size_t)g_scr_w * (size_t)g_scr_h, 4U);
    if (!g_fb) return 1;
    char title[64];
    snprintf(title, sizeof(title), "aixwayland (%s)", g_sock_name);
    if (aix_disp_open(&g_disp, title, g_scr_w, g_scr_h, mode, 1, use_x64) != 0) {
        fprintf(stderr, "aixwayland: failed to open display output\n");
        free(g_fb); return 1;
    }

    struct wl_server_display *srv = wl_display_create();
    if (!srv || wl_display_add_socket(srv, g_sock_name) != 0) {
        fprintf(stderr, "aixwayland: failed to bind socket %s\n", g_sock_name);
        if (srv) wl_display_destroy(srv);
        aix_disp_close(&g_disp); free(g_fb); return 1;
    }
    wl_display_add_global_info(srv, "wl_compositor", 4);
    wl_display_add_global_info(srv, "wl_shm", 1);
    wl_display_add_global_info(srv, "wl_seat", 5);
    wl_display_add_global_info(srv, "wl_output", 3);
    wl_display_add_global_info(srv, "xdg_wm_base", 2);
    wl_display_set_callbacks(srv, on_client_msg, on_client_disc, NULL);

    render_desktop(srv);
    if (ready_file) {
        FILE *rf = fopen(ready_file, "w");
        if (rf) { fprintf(rf, "READY %s pid=%d mode=%d x64=%d\n", g_sock_name, (int)getpid(), mode, aix_x64_available(1, use_x64)); fclose(rf); }
    }

    uint64_t t_start = now_ms(), last_draw = 0;
    while (!g_quit) {
        if (hold_ms && (now_ms() - t_start) >= hold_ms) break;
        if (g_toggle_depth) { g_toggle_depth = 0; aix_disp_toggle_depth(&g_disp); g_dirty = 1; }
        amiga_wb_event_t wev;
        for (int i = 0; i < 8; i++) {
            int rc = aix_disp_poll_event(&g_disp, &wev, 0);
            if (rc > 0) handle_disp_event(&wev);
            else break;
        }
        int evn = wl_display_pump(srv, 12);
        uint64_t t = now_ms();
        if (g_dirty && ((evn <= 0 && (t - last_draw) >= 40) || (t - last_draw) >= 180)) { render_desktop(srv); last_draw = t; }
    }

    wl_display_destroy(srv);
    aix_disp_close(&g_disp);
    free(g_fb);
    return 0;
}
