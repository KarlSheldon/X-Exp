#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <X11/X.h>
#include <X11/Xatom.h>
#include "aix_disp_out.h"

#define MAX_CLIENTS   32
#define MAX_WINS      96
#define MAX_PIXMAPS   48
#define MAX_GCS       96
#define MAX_ATOMS     96
#define MAX_SHMS      24
#define MAX_PROPS     128
#define BAR_H         22
#define TITLE_H       18
#define X_EXT_SHM_MAJ    130
#define X_EXT_RANDR_MAJ  140
#define X_EXT_RENDER_MAJ 150
#define X_EXT_GLX_MAJ    155
#define ROOT_XID      0x00000100U
#define RX_BUF_CAP    131072U

typedef struct x_client {
    int      alive;
    int      fd;
    int      id;
    int      setup_done;
    int      byte_order; /* 'B' or 'l' */
    uint16_t seq;
    uint32_t xid_base;
    uint8_t *rx;
    uint32_t rx_len;
    uint32_t rx_cap;
} x_client_t;

typedef struct x_win {
    int      used;
    uint32_t id;
    uint32_t parent;
    int      owner; /* client slot */
    int      x, y, w, h, bw;
    int      mapped;
    uint32_t bg;
    uint32_t border_px;
    uint32_t event_mask;
    uint32_t *buf;
    int      buf_w, buf_h;
    int      z;
    char     title[64];
} x_win_t;

typedef struct x_pix {
    int      used;
    uint32_t id;
    int      owner;
    int      w, h;
    uint32_t *buf;
} x_pix_t;

typedef struct x_gc {
    int      used;
    uint32_t id;
    int      owner;
    uint32_t fg, bg;
    int      func, lw;
} x_gc_t;

typedef struct x_shm {
    int      used;
    uint32_t id;
    int      owner;
    int      fd;
    void    *addr;
    size_t   size;
} x_shm_t;

typedef struct x_prop {
    int      used;
    uint32_t wid;
    uint32_t atom;
    uint32_t type;
    uint8_t  format;
    uint32_t len;
    uint8_t *data;
} x_prop_t;

static volatile sig_atomic_t g_quit = 0;
static volatile sig_atomic_t g_toggle_depth = 0;

static aix_disp_out_t g_disp;
static uint32_t *g_fb = NULL;
static uint32_t g_scr_w = 640, g_scr_h = 440;
static int g_disp_num = 0;
static int g_wm_on = 1;
static int g_dirty = 1;
static int g_mx = 320, g_my = 220;
static int g_btn_mask = 0;
static int g_drag_win = -1, g_drag_ox = 0, g_drag_oy = 0;
static int g_focus_win = -1;
static uint32_t g_next_z = 1;
static uint32_t g_wm_delete_atom = 68;
static uint32_t g_wm_protocols_atom = 69;

static x_client_t g_clients[MAX_CLIENTS];
static x_win_t    g_wins[MAX_WINS];
static x_pix_t    g_pix[MAX_PIXMAPS];
static x_gc_t     g_gcs[MAX_GCS];
static x_shm_t    g_shms[MAX_SHMS];
static x_prop_t   g_props[MAX_PROPS];
static char       g_atoms[MAX_ATOMS][48];
static int        g_atom_cnt = 70;

static void on_sig(int sig) {
    if (sig == SIGUSR1) g_toggle_depth = 1;
    else g_quit = 1;
}

static uint64_t now_ms(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static uint16_t rd16(const x_client_t *c, const uint8_t *p) {
    if (!c || c->byte_order == 'B') return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
    return (uint16_t)(((uint16_t)p[1] << 8) | p[0]);
}
static uint32_t rd32(const x_client_t *c, const uint8_t *p) {
    if (!c || c->byte_order == 'B') return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}
static void wr16(const x_client_t *c, uint8_t *p, uint16_t v) {
    if (!c || c->byte_order == 'B') { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
    else { p[1] = (uint8_t)(v >> 8); p[0] = (uint8_t)v; }
}
static void wr32(const x_client_t *c, uint8_t *p, uint32_t v) {
    if (!c || c->byte_order == 'B') { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
    else { p[3] = (uint8_t)(v >> 24); p[2] = (uint8_t)(v >> 16); p[1] = (uint8_t)(v >> 8); p[0] = (uint8_t)v; }
}

static int send_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, MSG_NOSIGNAL);
        if (n > 0) { sent += (size_t)n; continue; }
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd = { fd, POLLOUT, 0 }; poll(&pfd, 1, 20); continue;
        }
        return -1;
    }
    return 0;
}

static void init_atoms(void) {
    memset(g_atoms, 0, sizeof(g_atoms));
    strcpy(g_atoms[XA_ATOM], "ATOM");
    strcpy(g_atoms[XA_CARDINAL], "CARDINAL");
    strcpy(g_atoms[XA_STRING], "STRING");
    strcpy(g_atoms[XA_WINDOW], "WINDOW");
    strcpy(g_atoms[XA_WM_NAME], "WM_NAME");
    strcpy(g_atoms[g_wm_delete_atom], "WM_DELETE_WINDOW");
    strcpy(g_atoms[g_wm_protocols_atom], "WM_PROTOCOLS");
}

static uint32_t intern_atom(const char *nm, int only_if_exists) {
    for (int i = 1; i < g_atom_cnt; i++) if (g_atoms[i][0] && strcmp(g_atoms[i], nm) == 0) return (uint32_t)i;
    if (only_if_exists || g_atom_cnt >= MAX_ATOMS) return 0;
    uint32_t id = (uint32_t)g_atom_cnt++;
    snprintf(g_atoms[id], sizeof(g_atoms[id]), "%s", nm);
    return id;
}

static int find_win(uint32_t id) {
    for (int i = 0; i < MAX_WINS; i++) if (g_wins[i].used && g_wins[i].id == id) return i;
    return -1;
}
static int find_pix(uint32_t id) {
    for (int i = 0; i < MAX_PIXMAPS; i++) if (g_pix[i].used && g_pix[i].id == id) return i;
    return -1;
}
static int find_gc(uint32_t id) {
    for (int i = 0; i < MAX_GCS; i++) if (g_gcs[i].used && g_gcs[i].id == id) return i;
    return -1;
}
static int find_shm(uint32_t id) {
    for (int i = 0; i < MAX_SHMS; i++) if (g_shms[i].used && g_shms[i].id == id) return i;
    return -1;
}

static uint32_t *get_drawable(uint32_t id, int *ow, int *oh) {
    int wi = find_win(id);
    if (wi >= 0 && g_wins[wi].buf) { *ow = g_wins[wi].buf_w; *oh = g_wins[wi].buf_h; return g_wins[wi].buf; }
    int pi = find_pix(id);
    if (pi >= 0 && g_pix[pi].buf) { *ow = g_pix[pi].w; *oh = g_pix[pi].h; return g_pix[pi].buf; }
    return NULL;
}

static void draw_pixel(uint32_t *buf, int bw, int bh, int x, int y, uint32_t col, int func) {
    if (x < 0 || y < 0 || x >= bw || y >= bh) return;
    uint32_t *p = &buf[(uint32_t)y * (uint32_t)bw + (uint32_t)x];
    if (func == GXxor) *p = (*p ^ col) | 0xFF000000U;
    else if (func == GXinvert) *p = (~(*p)) | 0xFF000000U;
    else *p = col | 0xFF000000U;
}

static void draw_line(uint32_t *buf, int bw, int bh, int x0, int y0, int x1, int y1, uint32_t col, int func, int lw) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int r = (lw > 1) ? (lw / 2) : 0;
    for (int g = 0; g < 4096; g++) {
        if (r == 0) draw_pixel(buf, bw, bh, x0, y0, col, func);
        else {
            for (int oy = -r; oy <= r; oy++)
                for (int ox = -r; ox <= r; ox++)
                    draw_pixel(buf, bw, bh, x0 + ox, y0 + oy, col, func);
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void fill_rect(uint32_t *buf, int bw, int bh, int x, int y, int w, int h, uint32_t col) {
    if (w <= 0 || h <= 0) return;
    if (aix_x64_fill_try(&g_disp, buf, (uint32_t)bw, (uint32_t)bh, x, y, (uint32_t)w, (uint32_t)h, col | 0xFF000000U, 0) != 0) {
        aix_sw_fill_rect(buf, (uint32_t)bw, (uint32_t)bh, x, y, (uint32_t)w, (uint32_t)h, col | 0xFF000000U, 0);
    }
}

static void draw_ellipse(uint32_t *buf, int bw, int bh, int x, int y, int w, int h, uint32_t col, int filled) {
    if (w <= 0 || h <= 0) return;
    int cx = x + w / 2, cy = y + h / 2;
    int rx = w / 2, ry = h / 2;
    if (rx <= 0 || ry <= 0) return;
    if (filled) {
        for (int py = -ry; py <= ry; py++) {
            for (int px = -rx; px <= rx; px++) {
                long v = (long)px * px * ry * ry + (long)py * py * rx * rx;
                if (v <= (long)rx * rx * ry * ry) draw_pixel(buf, bw, bh, cx + px, cy + py, col, GXcopy);
            }
        }
    } else {
        for (int py = -ry; py <= ry; py++) {
            for (int px = -rx; px <= rx; px++) {
                long v = (long)px * px * ry * ry + (long)py * py * rx * rx;
                long lim = (long)rx * rx * ry * ry;
                long inner = (long)(rx - 1) * (rx - 1) * (ry - 1) * (ry - 1);
                if (v <= lim && v >= inner) draw_pixel(buf, bw, bh, cx + px, cy + py, col, GXcopy);
            }
        }
    }
}

static void send_xevent(int cslot, uint8_t ev[32]) {
    if (cslot < 0 || cslot >= MAX_CLIENTS || !g_clients[cslot].alive || !g_clients[cslot].setup_done) return;
    wr16(&g_clients[cslot], ev + 2, g_clients[cslot].seq);
    send_all(g_clients[cslot].fd, ev, 32);
}

static void send_expose(int wi) {
    x_win_t *w = &g_wins[wi];
    if (!w->used || w->id == ROOT_XID || !w->mapped) return;
    uint8_t ev[32]; memset(ev, 0, 32);
    ev[0] = Expose;
    wr32(&g_clients[w->owner], ev + 4, w->id);
    wr16(&g_clients[w->owner], ev + 8, 0);
    wr16(&g_clients[w->owner], ev + 10, 0);
    wr16(&g_clients[w->owner], ev + 12, (uint16_t)w->w);
    wr16(&g_clients[w->owner], ev + 14, (uint16_t)w->h);
    wr16(&g_clients[w->owner], ev + 16, 0);
    send_xevent(w->owner, ev);
}

static void send_wm_delete(int wi) {
    x_win_t *w = &g_wins[wi];
    if (!w->used || w->owner < 0) return;
    uint8_t ev[32]; memset(ev, 0, 32);
    ev[0] = ClientMessage; ev[1] = 32;
    wr32(&g_clients[w->owner], ev + 4, w->id);
    wr32(&g_clients[w->owner], ev + 8, g_wm_protocols_atom);
    wr32(&g_clients[w->owner], ev + 12, g_wm_delete_atom);
    send_xevent(w->owner, ev);
}

static void free_win_slot(int wi) {
    if (wi < 0 || wi >= MAX_WINS || !g_wins[wi].used) return;
    if (g_wins[wi].buf) free(g_wins[wi].buf);
    for (int i = 0; i < MAX_PROPS; i++) {
        if (g_props[i].used && g_props[i].wid == g_wins[wi].id) {
            if (g_props[i].data) free(g_props[i].data);
            memset(&g_props[i], 0, sizeof(g_props[i]));
        }
    }
    if (g_focus_win == wi) g_focus_win = -1;
    if (g_drag_win == wi) g_drag_win = -1;
    memset(&g_wins[wi], 0, sizeof(g_wins[wi]));
    g_dirty = 1;
}

static void close_client(int ci) {
    x_client_t *c = &g_clients[ci];
    if (!c->alive) return;
    for (int i = 0; i < MAX_WINS; i++) if (g_wins[i].used && g_wins[i].owner == ci && g_wins[i].id != ROOT_XID) free_win_slot(i);
    for (int i = 0; i < MAX_PIXMAPS; i++) if (g_pix[i].used && g_pix[i].owner == ci) { free(g_pix[i].buf); memset(&g_pix[i], 0, sizeof(g_pix[i])); }
    for (int i = 0; i < MAX_GCS; i++) if (g_gcs[i].used && g_gcs[i].owner == ci) memset(&g_gcs[i], 0, sizeof(g_gcs[i]));
    for (int i = 0; i < MAX_SHMS; i++) {
        if (g_shms[i].used && g_shms[i].owner == ci) {
            if (g_shms[i].addr && g_shms[i].size) munmap(g_shms[i].addr, g_shms[i].size);
            if (g_shms[i].fd >= 0) close(g_shms[i].fd);
            memset(&g_shms[i], 0, sizeof(g_shms[i]));
        }
    }
    if (c->fd >= 0) close(c->fd);
    if (c->rx) free(c->rx);
    memset(c, 0, sizeof(*c));
    c->fd = -1;
    g_dirty = 1;
}

static void handle_setup(int ci, const uint8_t *req) {
    x_client_t *c = &g_clients[ci];
    c->byte_order = (req[0] == 'l') ? 'l' : 'B';
    c->setup_done = 1;
    const char *vendor = "AmI x64 Native X11R7 Server (XaiX)";
    uint16_t vlen = (uint16_t)strlen(vendor);
    uint16_t vpad = (uint16_t)((4U - (vlen & 3U)) & 3U);
    uint32_t body_len = 32U + vlen + vpad + 8U + 40U + 8U + 24U;
    uint8_t *rep = (uint8_t *)calloc(1, 8U + body_len);
    if (!rep) return;
    rep[0] = 1; /* Success */
    wr16(c, rep + 2, 11); wr16(c, rep + 4, 0);
    wr16(c, rep + 6, (uint16_t)(body_len / 4U));
    uint8_t *b = rep + 8;
    wr32(c, b + 0, 12101000U);       /* release */
    wr32(c, b + 4, c->xid_base);     /* resource-id-base */
    wr32(c, b + 8, 0x001FFFFFU);     /* resource-id-mask */
    wr32(c, b + 12, 256U);           /* motion buffer */
    wr16(c, b + 16, vlen);
    wr16(c, b + 18, 0xFFFFU);        /* max request length */
    b[20] = 1; b[21] = 1;            /* 1 screen, 1 format */
    b[22] = MSBFirst; b[23] = MSBFirst; b[24] = 32; b[25] = 32;
    b[26] = 8; b[27] = 255;
    memcpy(b + 32, vendor, vlen);
    size_t off = 32U + vlen + vpad;
    b[off + 0] = 24; b[off + 1] = 32; b[off + 2] = 32; off += 8;
    /* SCREEN */
    wr32(c, b + off + 0, ROOT_XID);
    wr32(c, b + off + 4, 0x20U);
    wr32(c, b + off + 8, 0xFFFFFFFFU);
    wr32(c, b + off + 12, 0xFF000000U);
    wr16(c, b + off + 20, (uint16_t)g_scr_w);
    wr16(c, b + off + 22, (uint16_t)g_scr_h);
    wr16(c, b + off + 24, (uint16_t)(g_scr_w / 4U));
    wr16(c, b + off + 26, (uint16_t)(g_scr_h / 4U));
    wr32(c, b + off + 32, 0x21U);
    b[off + 38] = 24; b[off + 39] = 1;
    off += 40;
    /* DEPTH + VISUALTYPE */
    b[off] = 24; wr16(c, b + off + 2, 1); off += 8;
    wr32(c, b + off, 0x21U); b[off + 4] = TrueColor; b[off + 5] = 8; wr16(c, b + off + 6, 256);
    wr32(c, b + off + 8, 0x00FF0000U); wr32(c, b + off + 12, 0x0000FF00U); wr32(c, b + off + 16, 0x000000FFU);
    send_all(c->fd, rep, 8U + body_len);
    free(rep);
}

static void handle_req(int ci, const uint8_t *r, uint32_t rlen, int got_fd) {
    x_client_t *c = &g_clients[ci];
    uint8_t op = r[0];
    c->seq++;

    if (op == X_CreateWindow && rlen >= 32) {
        int slot = -1;
        for (int i = 0; i < MAX_WINS; i++) if (!g_wins[i].used) { slot = i; break; }
        if (slot >= 0) {
            x_win_t *w = &g_wins[slot];
            memset(w, 0, sizeof(*w));
            w->used = 1; w->owner = ci;
            w->id = rd32(c, r + 4); w->parent = rd32(c, r + 8);
            w->x = (int16_t)rd16(c, r + 12); w->y = (int16_t)rd16(c, r + 14);
            w->w = (int)rd16(c, r + 16); w->h = (int)rd16(c, r + 18);
            w->bw = (int)rd16(c, r + 20);
            if (w->w < 1) w->w = 1; if (w->h < 1) w->h = 1;
            if (w->w > 1024) w->w = 1024; if (w->h > 768) w->h = 768;
            w->bg = 0xFFFFFFFFU;
            uint32_t vmask = rd32(c, r + 28);
            uint32_t vo = 32;
            if ((vmask & CWBackPixel) && vo + 4 <= rlen) { w->bg = rd32(c, r + vo) | 0xFF000000U; vo += 4; }
            if ((vmask & CWBorderPixel) && vo + 4 <= rlen) { w->border_px = rd32(c, r + vo) | 0xFF000000U; vo += 4; }
            if ((vmask & CWEventMask) && vo + 4 <= rlen) { w->event_mask = rd32(c, r + vo); vo += 4; }
            w->buf_w = w->w; w->buf_h = w->h;
            w->buf = (uint32_t *)calloc((size_t)w->w * (size_t)w->h, 4U);
            if (w->buf) fill_rect(w->buf, w->w, w->h, 0, 0, w->w, w->h, w->bg);
            w->z = (int)g_next_z++;
            snprintf(w->title, sizeof(w->title), "X11 Window 0x%x", (unsigned)w->id);
            /* Auto-cascade top-level windows and keep titlebar below top bar */
            int min_y = ((g_disp.mode == AIX_DISP_FULLSCREEN) ? 20 : 0) + BAR_H + (g_wm_on ? TITLE_H : 0) + 4;
            if (w->parent == ROOT_XID && w->x == 0 && w->y == 0) {
                w->x = 24 + (slot % 6) * 32;
                w->y = min_y + 12 + (slot % 6) * 26;
            } else if (w->parent == ROOT_XID && w->y < min_y) {
                w->y = min_y;
            }
            g_focus_win = slot;
        }
    } else if (op == X_ChangeWindowAttributes && rlen >= 12) {
        int wi = find_win(rd32(c, r + 4));
        if (wi >= 0) {
            uint32_t m = rd32(c, r + 8), vo = 12;
            if ((m & CWBackPixel) && vo + 4 <= rlen) { g_wins[wi].bg = rd32(c, r + vo) | 0xFF000000U; vo += 4; }
            if ((m & CWEventMask) && vo + 4 <= rlen) { g_wins[wi].event_mask = rd32(c, r + vo); vo += 4; }
        }
    } else if (op == X_DestroyWindow && rlen >= 8) {
        free_win_slot(find_win(rd32(c, r + 4)));
    } else if (op == X_MapWindow && rlen >= 8) {
        int wi = find_win(rd32(c, r + 4));
        if (wi >= 0) {
            g_wins[wi].mapped = 1; g_wins[wi].z = (int)g_next_z++; g_focus_win = wi;
            send_expose(wi);
            g_dirty = 1;
        }
    } else if (op == X_UnmapWindow && rlen >= 8) {
        int wi = find_win(rd32(c, r + 4));
        if (wi >= 0) { g_wins[wi].mapped = 0; g_dirty = 1; }
    } else if (op == X_ConfigureWindow && rlen >= 12) {
        int wi = find_win(rd32(c, r + 4));
        if (wi >= 0) {
            x_win_t *w = &g_wins[wi];
            uint16_t m = rd16(c, r + 8); uint32_t vo = 12;
            if ((m & CWX) && vo + 4 <= rlen) { w->x = (int)rd32(c, r + vo); vo += 4; }
            if ((m & CWY) && vo + 4 <= rlen) { w->y = (int)rd32(c, r + vo); vo += 4; }
            if ((m & CWWidth) && vo + 4 <= rlen) { w->w = (int)rd32(c, r + vo); vo += 4; }
            if ((m & CWHeight) && vo + 4 <= rlen) { w->h = (int)rd32(c, r + vo); vo += 4; }
            if ((m & CWBorderWidth) && vo + 4 <= rlen) { w->bw = (int)rd32(c, r + vo); vo += 4; }
            if ((m & CWSibling) && vo + 4 <= rlen) vo += 4;
            if ((m & CWStackMode) && vo + 4 <= rlen) {
                uint32_t sm = rd32(c, r + vo);
                if (sm == Above) w->z = (int)g_next_z++;
                else if (sm == Below) w->z = 1;
            }
            if ((m & (CWWidth | CWHeight)) && w->w > 0 && w->h > 0 && (w->w != w->buf_w || w->h != w->buf_h)) {
                uint32_t *nb = (uint32_t *)calloc((size_t)w->w * (size_t)w->h, 4U);
                if (nb) {
                    fill_rect(nb, w->w, w->h, 0, 0, w->w, w->h, w->bg);
                    if (w->buf) { aix_sw_blit_rect(nb, (uint32_t)w->w, (uint32_t)w->h, w->buf, (uint32_t)w->buf_w, (uint32_t)w->buf_h, 0, 0, (uint32_t)w->buf_w, (uint32_t)w->buf_h, 0, 0, 0, 0); free(w->buf); }
                    w->buf = nb; w->buf_w = w->w; w->buf_h = w->h;
                }
            }
            g_dirty = 1;
        }
    } else if (op == X_GetGeometry && rlen >= 8) {
        int wi = find_win(rd32(c, r + 4));
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; rep[1] = 24; wr16(c, rep + 2, c->seq);
        wr32(c, rep + 8, ROOT_XID);
        if (wi >= 0) {
            wr16(c, rep + 12, (uint16_t)g_wins[wi].x); wr16(c, rep + 14, (uint16_t)g_wins[wi].y);
            wr16(c, rep + 16, (uint16_t)g_wins[wi].w); wr16(c, rep + 18, (uint16_t)g_wins[wi].h);
        } else {
            wr16(c, rep + 16, (uint16_t)g_scr_w); wr16(c, rep + 18, (uint16_t)g_scr_h);
        }
        send_all(c->fd, rep, 32);
    } else if (op == X_QueryPointer && rlen >= 8) {
        int wi = find_win(rd32(c, r + 4));
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; rep[1] = 1; wr16(c, rep + 2, c->seq);
        wr32(c, rep + 8, ROOT_XID);
        wr16(c, rep + 16, (uint16_t)g_mx); wr16(c, rep + 18, (uint16_t)g_my);
        int lx = (wi >= 0) ? (g_mx - g_wins[wi].x) : g_mx;
        int ly = (wi >= 0) ? (g_my - g_wins[wi].y) : g_my;
        wr16(c, rep + 20, (uint16_t)lx); wr16(c, rep + 22, (uint16_t)ly);
        wr16(c, rep + 24, (uint16_t)g_btn_mask);
        send_all(c->fd, rep, 32);
    } else if (op == X_GetInputFocus) {
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; rep[1] = RevertToPointerRoot; wr16(c, rep + 2, c->seq);
        wr32(c, rep + 8, (g_focus_win >= 0 && g_wins[g_focus_win].used) ? g_wins[g_focus_win].id : ROOT_XID);
        send_all(c->fd, rep, 32);
    } else if (op == X_SetInputFocus && rlen >= 8) {
        int wi = find_win(rd32(c, r + 4));
        if (wi >= 0) { g_focus_win = wi; g_dirty = 1; }
    } else if (op == X_InternAtom && rlen >= 8) {
        uint16_t nl = rd16(c, r + 4);
        char nm[48]; size_t cp = nl < sizeof(nm) - 1 && 8U + nl <= rlen ? nl : 0;
        memcpy(nm, r + 8, cp); nm[cp] = '\0';
        uint32_t a = intern_atom(nm, r[1]);
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; wr16(c, rep + 2, c->seq); wr32(c, rep + 8, a);
        send_all(c->fd, rep, 32);
    } else if (op == X_ChangeProperty && rlen >= 24) {
        uint32_t wid = rd32(c, r + 4), atom = rd32(c, r + 8), type = rd32(c, r + 12);
        uint8_t fmt = r[16]; uint32_t nel = rd32(c, r + 20);
        uint32_t nbytes = nel * (uint32_t)(fmt / 8);
        if (24U + nbytes <= rlen) {
            if (atom == XA_WM_NAME) {
                int wi = find_win(wid);
                if (wi >= 0) {
                    size_t cp = nbytes < sizeof(g_wins[wi].title) - 1 ? nbytes : sizeof(g_wins[wi].title) - 1;
                    memcpy(g_wins[wi].title, r + 24, cp); g_wins[wi].title[cp] = '\0';
                    g_dirty = 1;
                }
            }
            int pi = -1;
            for (int i = 0; i < MAX_PROPS; i++) if (g_props[i].used && g_props[i].wid == wid && g_props[i].atom == atom) { pi = i; break; }
            if (pi < 0) for (int i = 0; i < MAX_PROPS; i++) if (!g_props[i].used) { pi = i; break; }
            if (pi >= 0) {
                if (g_props[pi].data) free(g_props[pi].data);
                g_props[pi].used = 1; g_props[pi].wid = wid; g_props[pi].atom = atom;
                g_props[pi].type = type; g_props[pi].format = fmt; g_props[pi].len = nbytes;
                g_props[pi].data = nbytes ? (uint8_t *)malloc(nbytes) : NULL;
                if (g_props[pi].data) memcpy(g_props[pi].data, r + 24, nbytes);
            }
        }
    } else if (op == X_GetProperty && rlen >= 24) {
        uint32_t wid = rd32(c, r + 4), atom = rd32(c, r + 8);
        int pi = -1;
        for (int i = 0; i < MAX_PROPS; i++) if (g_props[i].used && g_props[i].wid == wid && g_props[i].atom == atom) { pi = i; break; }
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; wr16(c, rep + 2, c->seq);
        if (pi >= 0 && g_props[pi].len > 0) {
            uint32_t pad = (4U - (g_props[pi].len & 3U)) & 3U;
            rep[1] = g_props[pi].format;
            wr32(c, rep + 4, (g_props[pi].len + pad) / 4U);
            wr32(c, rep + 8, g_props[pi].type);
            wr32(c, rep + 16, g_props[pi].len / (uint32_t)(g_props[pi].format ? g_props[pi].format / 8 : 1));
            send_all(c->fd, rep, 32);
            send_all(c->fd, g_props[pi].data, g_props[pi].len);
            if (pad) { uint8_t z[4] = {0}; send_all(c->fd, z, pad); }
        } else send_all(c->fd, rep, 32);
    } else if (op == X_CreatePixmap && rlen >= 16) {
        for (int i = 0; i < MAX_PIXMAPS; i++) if (!g_pix[i].used) {
            g_pix[i].used = 1; g_pix[i].owner = ci; g_pix[i].id = rd32(c, r + 4);
            g_pix[i].w = rd16(c, r + 12); g_pix[i].h = rd16(c, r + 14);
            if (g_pix[i].w < 1) g_pix[i].w = 1; if (g_pix[i].h < 1) g_pix[i].h = 1;
            g_pix[i].buf = (uint32_t *)calloc((size_t)g_pix[i].w * (size_t)g_pix[i].h, 4U);
            break;
        }
    } else if (op == X_FreePixmap && rlen >= 8) {
        int pi = find_pix(rd32(c, r + 4));
        if (pi >= 0) { free(g_pix[pi].buf); memset(&g_pix[pi], 0, sizeof(g_pix[pi])); }
    } else if (op == X_CreateGC && rlen >= 16) {
        for (int i = 0; i < MAX_GCS; i++) if (!g_gcs[i].used) {
            x_gc_t *g = &g_gcs[i]; memset(g, 0, sizeof(*g));
            g->used = 1; g->owner = ci; g->id = rd32(c, r + 4); g->fg = 0xFFFFFFFFU; g->bg = 0xFF000000U; g->func = GXcopy; g->lw = 1;
            uint32_t m = rd32(c, r + 12), vo = 16;
            if ((m & GCFunction) && vo + 4 <= rlen) { g->func = (int)rd32(c, r + vo); vo += 4; }
            if ((m & GCForeground) && vo + 4 <= rlen) { g->fg = rd32(c, r + vo) | 0xFF000000U; vo += 4; }
            if ((m & GCBackground) && vo + 4 <= rlen) { g->bg = rd32(c, r + vo) | 0xFF000000U; vo += 4; }
            if ((m & GCLineWidth) && vo + 4 <= rlen) { g->lw = (int)rd32(c, r + vo); vo += 4; }
            break;
        }
    } else if (op == X_ChangeGC && rlen >= 12) {
        int gi = find_gc(rd32(c, r + 4));
        if (gi >= 0) {
            x_gc_t *g = &g_gcs[gi]; uint32_t m = rd32(c, r + 8), vo = 12;
            if ((m & GCFunction) && vo + 4 <= rlen) { g->func = (int)rd32(c, r + vo); vo += 4; }
            if ((m & GCForeground) && vo + 4 <= rlen) { g->fg = rd32(c, r + vo) | 0xFF000000U; vo += 4; }
            if ((m & GCBackground) && vo + 4 <= rlen) { g->bg = rd32(c, r + vo) | 0xFF000000U; vo += 4; }
            if ((m & GCLineWidth) && vo + 4 <= rlen) { g->lw = (int)rd32(c, r + vo); vo += 4; }
        }
    } else if (op == X_FreeGC && rlen >= 8) {
        int gi = find_gc(rd32(c, r + 4)); if (gi >= 0) memset(&g_gcs[gi], 0, sizeof(g_gcs[gi]));
    } else if (op == X_ClearArea && rlen >= 16) {
        int wi = find_win(rd32(c, r + 4));
        if (wi >= 0 && g_wins[wi].buf) {
            int x = (int16_t)rd16(c, r + 8), y = (int16_t)rd16(c, r + 10);
            int w = rd16(c, r + 12), h = rd16(c, r + 14);
            if (w == 0) w = g_wins[wi].buf_w - x;
            if (h == 0) h = g_wins[wi].buf_h - y;
            fill_rect(g_wins[wi].buf, g_wins[wi].buf_w, g_wins[wi].buf_h, x, y, w, h, g_wins[wi].bg);
            g_dirty = 1;
        }
    } else if (op == X_CopyArea && rlen >= 28) {
        int sw, sh, dw, dh;
        uint32_t *sb = get_drawable(rd32(c, r + 4), &sw, &sh);
        uint32_t *db = get_drawable(rd32(c, r + 8), &dw, &dh);
        if (sb && db) {
            int sx = (int16_t)rd16(c, r + 16), sy = (int16_t)rd16(c, r + 18);
            int dx = (int16_t)rd16(c, r + 20), dy = (int16_t)rd16(c, r + 22);
            int w = rd16(c, r + 24), h = rd16(c, r + 26);
            if (aix_x64_blit_try(&g_disp, db, (uint32_t)dw, (uint32_t)dh, sb, (uint32_t)sw, (uint32_t)sh, dx, dy, (uint32_t)w, (uint32_t)h, sx, sy, 0, 0) != 0)
                aix_sw_blit_rect(db, (uint32_t)dw, (uint32_t)dh, sb, (uint32_t)sw, (uint32_t)sh, dx, dy, (uint32_t)w, (uint32_t)h, sx, sy, 0, 0);
            g_dirty = 1;
        }
    } else if ((op == X_PolyLine || op == X_PolyPoint) && rlen >= 16) {
        int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
        int gi = find_gc(rd32(c, r + 8));
        if (db && gi >= 0) {
            int n = (int)((rlen - 12U) / 4U);
            int px = 0, py = 0;
            for (int i = 0; i < n; i++) {
                int x = (int16_t)rd16(c, r + 12 + i * 4), y = (int16_t)rd16(c, r + 14 + i * 4);
                if (op == X_PolyPoint) draw_pixel(db, dw, dh, x, y, g_gcs[gi].fg, g_gcs[gi].func);
                else if (i > 0) draw_line(db, dw, dh, px, py, x, y, g_gcs[gi].fg, g_gcs[gi].func, g_gcs[gi].lw);
                px = x; py = y;
            }
            g_dirty = 1;
        }
    } else if (op == X_PolySegment && rlen >= 20) {
        int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
        int gi = find_gc(rd32(c, r + 8));
        if (db && gi >= 0) {
            int n = (int)((rlen - 12U) / 8U);
            for (int i = 0; i < n; i++) {
                draw_line(db, dw, dh, (int16_t)rd16(c, r + 12 + i * 8), (int16_t)rd16(c, r + 14 + i * 8),
                          (int16_t)rd16(c, r + 16 + i * 8), (int16_t)rd16(c, r + 18 + i * 8),
                          g_gcs[gi].fg, g_gcs[gi].func, g_gcs[gi].lw);
            }
            g_dirty = 1;
        }
    } else if ((op == X_PolyRectangle || op == X_PolyFillRectangle) && rlen >= 20) {
        int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
        int gi = find_gc(rd32(c, r + 8));
        if (db && gi >= 0) {
            int n = (int)((rlen - 12U) / 8U);
            for (int i = 0; i < n; i++) {
                int x = (int16_t)rd16(c, r + 12 + i * 8), y = (int16_t)rd16(c, r + 14 + i * 8);
                int w = rd16(c, r + 16 + i * 8), h = rd16(c, r + 18 + i * 8);
                if (op == X_PolyFillRectangle) fill_rect(db, dw, dh, x, y, w, h, g_gcs[gi].fg);
                else {
                    draw_line(db, dw, dh, x, y, x + w, y, g_gcs[gi].fg, g_gcs[gi].func, 1);
                    draw_line(db, dw, dh, x + w, y, x + w, y + h, g_gcs[gi].fg, g_gcs[gi].func, 1);
                    draw_line(db, dw, dh, x + w, y + h, x, y + h, g_gcs[gi].fg, g_gcs[gi].func, 1);
                    draw_line(db, dw, dh, x, y + h, x, y, g_gcs[gi].fg, g_gcs[gi].func, 1);
                }
            }
            g_dirty = 1;
        }
    } else if ((op == X_PolyArc || op == X_PolyFillArc) && rlen >= 24) {
        int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
        int gi = find_gc(rd32(c, r + 8));
        if (db && gi >= 0) {
            draw_ellipse(db, dw, dh, (int16_t)rd16(c, r + 12), (int16_t)rd16(c, r + 14),
                         rd16(c, r + 16), rd16(c, r + 18), g_gcs[gi].fg, op == X_PolyFillArc);
            g_dirty = 1;
        }
    } else if (op == X_ImageText8 && rlen >= 16) {
        int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
        int gi = find_gc(rd32(c, r + 8));
        if (db && gi >= 0) {
            uint8_t sl = r[1]; if (16U + sl > rlen) sl = (uint8_t)(rlen - 16U);
            char txt[256]; memcpy(txt, r + 16, sl); txt[sl] = '\0';
            int x = (int16_t)rd16(c, r + 12), y = (int16_t)rd16(c, r + 14) - 12;
            aix_draw_text8x16(db, (uint32_t)dw, (uint32_t)dh, x, y, txt, g_gcs[gi].fg, g_gcs[gi].bg, 1);
            g_dirty = 1;
        }
    } else if (op == X_PutImage && rlen >= 24) {
        int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
        int iw = rd16(c, r + 12), ih = rd16(c, r + 14);
        int dx = (int16_t)rd16(c, r + 16), dy = (int16_t)rd16(c, r + 18);
        if (db && iw > 0 && ih > 0 && 24U + (uint32_t)iw * (uint32_t)ih * 4U <= rlen) {
            const uint32_t *src = (const uint32_t *)(r + 24);
            if (aix_x64_blit_try(&g_disp, db, (uint32_t)dw, (uint32_t)dh, src, (uint32_t)iw, (uint32_t)ih, dx, dy, (uint32_t)iw, (uint32_t)ih, 0, 0, 0, 0) != 0)
                aix_sw_blit_rect(db, (uint32_t)dw, (uint32_t)dh, src, (uint32_t)iw, (uint32_t)ih, dx, dy, (uint32_t)iw, (uint32_t)ih, 0, 0, 0, 0);
            g_dirty = 1;
        }
    } else if (op == X_GetImage && rlen >= 20) {
        int sw, sh; uint32_t *sb = get_drawable(rd32(c, r + 4), &sw, &sh);
        int gx = (int16_t)rd16(c, r + 8), gy = (int16_t)rd16(c, r + 10);
        int gw = rd16(c, r + 12), gh = rd16(c, r + 14);
        uint32_t words = (uint32_t)gw * (uint32_t)gh;
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; rep[1] = 24; wr16(c, rep + 2, c->seq);
        wr32(c, rep + 4, words); wr32(c, rep + 8, 0x21U);
        send_all(c->fd, rep, 32);
        uint32_t *row = (uint32_t *)calloc((size_t)gw, 4U);
        if (row) {
            for (int ry = 0; ry < gh; ry++) {
                for (int rx = 0; rx < gw; rx++) {
                    int sx = gx + rx, sy = gy + ry;
                    row[rx] = (sb && sx >= 0 && sy >= 0 && sx < sw && sy < sh) ? sb[(uint32_t)sy * (uint32_t)sw + (uint32_t)sx] : 0xFF000000U;
                }
                send_all(c->fd, row, (size_t)gw * 4U);
            }
            free(row);
        }
    } else if (op == X_QueryExtension && rlen >= 8) {
        uint16_t nl = rd16(c, r + 4);
        char nm[32]; size_t cp = (nl < 31 && 8U + nl <= rlen) ? nl : 0;
        memcpy(nm, r + 8, cp); nm[cp] = '\0';
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; wr16(c, rep + 2, c->seq);
        if (strcmp(nm, "MIT-SHM") == 0) { rep[8] = 1; rep[9] = X_EXT_SHM_MAJ; }
        else if (strcmp(nm, "RANDR") == 0) { rep[8] = 1; rep[9] = X_EXT_RANDR_MAJ; }
        else if (strcmp(nm, "RENDER") == 0) { rep[8] = 1; rep[9] = X_EXT_RENDER_MAJ; }
        else if (strcmp(nm, "GLX") == 0) { rep[8] = 1; rep[9] = X_EXT_GLX_MAJ; }
        send_all(c->fd, rep, 32);
    } else if (op == X_ListExtensions) {
        const char *exts[4] = { "MIT-SHM", "RANDR", "RENDER", "GLX" };
        uint8_t buf[64]; uint32_t off = 0;
        for (int i = 0; i < 4; i++) { uint8_t l = (uint8_t)strlen(exts[i]); buf[off++] = l; memcpy(buf + off, exts[i], l); off += l; }
        uint32_t pad = (4U - (off & 3U)) & 3U;
        while (pad--) buf[off++] = 0;
        uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; rep[1] = 4; wr16(c, rep + 2, c->seq); wr32(c, rep + 4, off / 4U);
        send_all(c->fd, rep, 32); send_all(c->fd, buf, off);
    } else if (op == X_EXT_SHM_MAJ) {
        uint8_t sub = r[1];
        if (sub == 1 && rlen >= 12 && got_fd >= 0) { /* AttachFD */
            uint32_t seg = rd32(c, r + 4), sz = rd32(c, r + 8);
            void *addr = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, got_fd, 0);
            if (addr != MAP_FAILED) {
                int slot = -1;
                for (int i = 0; i < MAX_SHMS; i++) if (!g_shms[i].used) { slot = i; break; }
                if (slot >= 0) {
                    g_shms[slot].used = 1; g_shms[slot].owner = ci; g_shms[slot].id = seg;
                    g_shms[slot].fd = got_fd; g_shms[slot].addr = addr; g_shms[slot].size = sz;
                    got_fd = -1;
                } else munmap(addr, sz);
            }
        } else if (sub == 2 && rlen >= 8) { /* Detach */
            int si = find_shm(rd32(c, r + 4));
            if (si >= 0) {
                if (g_shms[si].addr) munmap(g_shms[si].addr, g_shms[si].size);
                if (g_shms[si].fd >= 0) close(g_shms[si].fd);
                memset(&g_shms[si], 0, sizeof(g_shms[si]));
            }
        } else if (sub == 3 && rlen >= 28) { /* PutImage */
            int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
            int si = find_shm(rd32(c, r + 8));
            if (db && si >= 0 && g_shms[si].addr) {
                uint32_t sw = rd16(c, r + 12), sh = rd16(c, r + 14);
                int sx = rd16(c, r + 16), sy = rd16(c, r + 18);
                uint32_t bw = rd16(c, r + 20), bh = rd16(c, r + 22);
                int dx = rd16(c, r + 24), dy = rd16(c, r + 26);
                if (sw * sh * 4U <= g_shms[si].size) {
                    const uint32_t *src = (const uint32_t *)g_shms[si].addr;
                    if (aix_x64_blit_try(&g_disp, db, (uint32_t)dw, (uint32_t)dh, src, sw, sh, dx, dy, bw, bh, sx, sy, 0, 0) != 0)
                        aix_sw_blit_rect(db, (uint32_t)dw, (uint32_t)dh, src, sw, sh, dx, dy, bw, bh, sx, sy, 0, 0);
                    g_dirty = 1;
                }
            }
        }
    } else if (op == X_EXT_RANDR_MAJ) {
        if (r[1] == 1) {
            uint8_t rep[32]; memset(rep, 0, 32); rep[0] = 1; wr16(c, rep + 2, c->seq);
            wr16(c, rep + 8, (uint16_t)g_scr_w); wr16(c, rep + 10, (uint16_t)g_scr_h);
            send_all(c->fd, rep, 32);
        }
    } else if (op == X_EXT_RENDER_MAJ && rlen >= 20) {
        int dw, dh; uint32_t *db = get_drawable(rd32(c, r + 4), &dw, &dh);
        if (db) {
            uint32_t col = rd32(c, r + 8);
            int x = (int16_t)rd16(c, r + 12), y = (int16_t)rd16(c, r + 14);
            uint32_t w = rd16(c, r + 16), h = rd16(c, r + 18);
            int alpha = (r[1] == 3) ? 1 : 0; /* PictOpOver */
            if (aix_x64_fill_try(&g_disp, db, (uint32_t)dw, (uint32_t)dh, x, y, w, h, col, alpha) != 0)
                aix_sw_fill_rect(db, (uint32_t)dw, (uint32_t)dh, x, y, w, h, col, alpha);
            g_dirty = 1;
        }
    }
    if (got_fd >= 0) close(got_fd);
}

static void render_desktop(void) {
    /* Classic X11R6 woven slate-blue root background */
    if (aix_x64_fill_try(&g_disp, g_fb, g_scr_w, g_scr_h, 0, 0, g_scr_w, g_scr_h, 0xFF284868U, 0) != 0) {
        for (uint32_t y = 0; y < g_scr_h; y++) {
            uint32_t *row = g_fb + y * g_scr_w;
            uint32_t base = ((y & 3U) == 0) ? 0xFF254260U : 0xFF2A4A6AU;
            for (uint32_t x = 0; x < g_scr_w; x++) row[x] = (((x + y) & 3U) == 0) ? 0xFF223C58U : base;
        }
    } else {
        for (uint32_t y = BAR_H; y < g_scr_h; y += 8)
            aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, 0, (int32_t)y, g_scr_w, 1, 0xFF223E5CU, 0);
    }

    /* Sort mapped windows by z order */
    int order[MAX_WINS], nw = 0;
    for (int i = 0; i < MAX_WINS; i++) if (g_wins[i].used && g_wins[i].mapped && g_wins[i].parent == ROOT_XID) order[nw++] = i;
    for (int i = 0; i < nw - 1; i++)
        for (int j = i + 1; j < nw; j++)
            if (g_wins[order[j]].z < g_wins[order[i]].z) { int t = order[i]; order[i] = order[j]; order[j] = t; }

    for (int k = 0; k < nw; k++) {
        int wi = order[k];
        x_win_t *w = &g_wins[wi];
        int focused = (wi == g_focus_win);
        if (g_wm_on) {
            /* Drop shadow */
            aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, w->x + 3, w->y + 3, (uint32_t)(w->w + 4), (uint32_t)(w->h + TITLE_H + 4), 0x66000000U, 1);
            /* Frame border */
            aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, w->x - 2, w->y - TITLE_H - 2, (uint32_t)(w->w + 4), (uint32_t)(w->h + TITLE_H + 4), 0xFF9AA5B1U, 0);
            /* Titlebar */
            uint32_t tbg = focused ? 0xFF1E5689U : 0xFF52606DU;
            aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, w->x, w->y - TITLE_H, (uint32_t)w->w, TITLE_H, tbg, 0);
            aix_draw_text8x16(g_fb, g_scr_w, g_scr_h, w->x + 6, w->y - TITLE_H + 1, w->title, 0xFFFFFFFFU, 0, 0);
            /* Close button [X] */
            int cx = w->x + w->w - 16, cy = w->y - TITLE_H + 2;
            aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, cx, cy, 14, 14, 0xFFC0392BU, 0);
            aix_draw_text8x16(g_fb, g_scr_w, g_scr_h, cx + 3, cy - 1, "x", 0xFFFFFFFFU, 0, 0);
        }
        if (w->buf) {
            if (aix_x64_blit_try(&g_disp, g_fb, g_scr_w, g_scr_h, w->buf, (uint32_t)w->buf_w, (uint32_t)w->buf_h,
                                 w->x, w->y, (uint32_t)w->w, (uint32_t)w->h, 0, 0, 0, 0) != 0) {
                aix_sw_blit_rect(g_fb, g_scr_w, g_scr_h, w->buf, (uint32_t)w->buf_w, (uint32_t)w->buf_h,
                                 w->x, w->y, (uint32_t)w->w, (uint32_t)w->h, 0, 0, 0, 0);
            }
        }
    }

    /* Top X11 status bar (below Intuition screen title bar in fullscreen mode) */
    int bar_y = (g_disp.mode == AIX_DISP_FULLSCREEN) ? 20 : 0;
    aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, 0, bar_y, g_scr_w, BAR_H, 0xFF102030U, 0);
    aix_sw_fill_rect(g_fb, g_scr_w, g_scr_h, 0, bar_y + BAR_H - 1, g_scr_w, 1, 0xFF3A6A94U, 0);
    int ncli = 0; for (int i = 0; i < MAX_CLIENTS; i++) if (g_clients[i].alive) ncli++;
    const char *mstr = (g_disp.mode == AIX_DISP_FULLSCREEN) ? "FULLSCREEN" : (g_disp.mode == AIX_DISP_FIXED ? "FIXED" : "SCALED");
    const char *bstr = aix_x64_available(0, g_disp.use_x64) ? "x64-bridge" : "68k-SW";
    char bar[128];
    snprintf(bar, sizeof(bar), " XaiX :%d  [%s]  [%s]  clients:%d  wins:%d%s",
             g_disp_num, mstr, bstr, ncli, nw,
             g_disp.mode == AIX_DISP_FULLSCREEN ? "  | Amiga+M: WB" : "");
    aix_draw_text8x16(g_fb, g_scr_w, g_scr_h, 4, bar_y + 3, bar, 0xFFE2E8F0U, 0, 0);

    if (g_disp.mode == AIX_DISP_FULLSCREEN) aix_draw_cursor(g_fb, g_scr_w, g_scr_h, g_mx, g_my, 0);
    aix_disp_present(&g_disp, g_fb);
    g_dirty = 0;
}

static void handle_disp_event(const amiga_wb_event_t *ev) {
    if (ev->type == AIX_EV_CLOSE) { g_quit = 1; return; }
    if (ev->type == AIX_EV_MOUSE_MOVE) {
        g_mx = ev->x; g_my = ev->y;
        if (g_drag_win >= 0 && g_wins[g_drag_win].used) {
            int min_y = ((g_disp.mode == AIX_DISP_FULLSCREEN) ? 20 : 0) + BAR_H + (g_wm_on ? TITLE_H : 0);
            g_wins[g_drag_win].x = g_mx - g_drag_ox;
            g_wins[g_drag_win].y = g_my - g_drag_oy;
            if (g_wins[g_drag_win].y < min_y) g_wins[g_drag_win].y = min_y;
            g_dirty = 1;
        } else if (g_focus_win >= 0 && g_wins[g_focus_win].used && g_wins[g_focus_win].mapped) {
            x_win_t *w = &g_wins[g_focus_win];
            uint8_t me[32]; memset(me, 0, 32); me[0] = MotionNotify;
            wr32(&g_clients[w->owner], me + 8, ROOT_XID);
            wr32(&g_clients[w->owner], me + 12, w->id);
            wr16(&g_clients[w->owner], me + 20, (uint16_t)g_mx); wr16(&g_clients[w->owner], me + 22, (uint16_t)g_my);
            wr16(&g_clients[w->owner], me + 24, (uint16_t)(g_mx - w->x)); wr16(&g_clients[w->owner], me + 26, (uint16_t)(g_my - w->y));
            wr16(&g_clients[w->owner], me + 28, (uint16_t)g_btn_mask);
            if (w->event_mask & PointerMotionMask) send_xevent(w->owner, me);
        }
        if (g_disp.mode == AIX_DISP_FULLSCREEN) g_dirty = 1;
    } else if (ev->type == AIX_EV_MOUSE_DOWN || ev->type == AIX_EV_MOUSE_UP) {
        g_mx = ev->x; g_my = ev->y;
        int btn = ((ev->code & 0xFFU) == 0x69U || (ev->code & 0xFFU) == 0xE9U) ? Button3 : Button1;
        if (ev->type == AIX_EV_MOUSE_DOWN) g_btn_mask |= (btn == Button1 ? Button1Mask : Button3Mask);
        else { g_btn_mask &= ~(btn == Button1 ? Button1Mask : Button3Mask); g_drag_win = -1; }

        int hit = -1, best_z = -1, in_title = 0, in_close = 0;
        for (int i = 0; i < MAX_WINS; i++) {
            x_win_t *w = &g_wins[i];
            if (!w->used || !w->mapped || w->parent != ROOT_XID) continue;
            int ty = g_wm_on ? (w->y - TITLE_H) : w->y;
            if (g_mx >= w->x && g_mx < w->x + w->w && g_my >= ty && g_my < w->y + w->h && w->z > best_z) {
                best_z = w->z; hit = i;
                in_title = (g_wm_on && g_my < w->y);
                in_close = (in_title && g_mx >= w->x + w->w - 16);
            }
        }
        if (hit >= 0) {
            if (ev->type == AIX_EV_MOUSE_DOWN) {
                g_wins[hit].z = (int)g_next_z++; g_focus_win = hit; g_dirty = 1;
                if (in_close) { send_wm_delete(hit); return; }
                if (in_title && btn == Button1) { g_drag_win = hit; g_drag_ox = g_mx - g_wins[hit].x; g_drag_oy = g_my - g_wins[hit].y; return; }
            }
            x_win_t *w = &g_wins[hit];
            uint8_t be[32]; memset(be, 0, 32);
            be[0] = (ev->type == AIX_EV_MOUSE_DOWN) ? ButtonPress : ButtonRelease;
            be[1] = (uint8_t)btn;
            wr32(&g_clients[w->owner], be + 8, ROOT_XID);
            wr32(&g_clients[w->owner], be + 12, w->id);
            wr16(&g_clients[w->owner], be + 20, (uint16_t)g_mx); wr16(&g_clients[w->owner], be + 22, (uint16_t)g_my);
            wr16(&g_clients[w->owner], be + 24, (uint16_t)(g_mx - w->x)); wr16(&g_clients[w->owner], be + 26, (uint16_t)(g_my - w->y));
            wr16(&g_clients[w->owner], be + 28, (uint16_t)g_btn_mask);
            send_xevent(w->owner, be);
        }
    } else if (ev->type == AIX_EV_KEY || ev->type == AIX_EV_KEY_UP) {
        if (g_focus_win >= 0 && g_wins[g_focus_win].used) {
            x_win_t *w = &g_wins[g_focus_win];
            uint8_t ke[32]; memset(ke, 0, 32);
            ke[0] = (ev->type == AIX_EV_KEY) ? KeyPress : KeyRelease;
            ke[1] = (uint8_t)(ev->code & 0x7FU);
            wr32(&g_clients[w->owner], ke + 8, ROOT_XID);
            wr32(&g_clients[w->owner], ke + 12, w->id);
            send_xevent(w->owner, ke);
        }
    }
}

int main(int argc, char **argv) {
    aix_x11wl_prefs_t prefs;
    aix_x11wl_read_prefs(&prefs);
    int mode = prefs.x11_mode;
    int use_x64 = prefs.x11_x64;
    int listen_tcp = 0;
    uint32_t hold_ms = 0;
    const char *ready_file = NULL;

    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == ':' && argv[i][1] >= '0' && argv[i][1] <= '9') g_disp_num = atoi(argv[i] + 1);
        else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            i++;
            if (strcmp(argv[i], "fixed") == 0) mode = AIX_DISP_FIXED;
            else if (strcmp(argv[i], "fullscreen") == 0) mode = AIX_DISP_FULLSCREEN;
            else mode = AIX_DISP_SCALED;
        } else if (strcmp(argv[i], "--geometry") == 0 && i + 1 < argc) {
            sscanf(argv[++i], "%ux%u", &g_scr_w, &g_scr_h);
        } else if (strcmp(argv[i], "--x64-bridge") == 0) use_x64 = 1;
        else if (strcmp(argv[i], "--no-x64-bridge") == 0) use_x64 = 0;
        else if (strcmp(argv[i], "--no-wm") == 0) g_wm_on = 0;
        else if (strcmp(argv[i], "--listen-tcp") == 0) listen_tcp = 1;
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
    init_atoms();
    for (int i = 0; i < MAX_CLIENTS; i++) g_clients[i].fd = -1;

    /* Root window */
    g_wins[0].used = 1; g_wins[0].id = ROOT_XID; g_wins[0].owner = -1;
    g_wins[0].w = (int)g_scr_w; g_wins[0].h = (int)g_scr_h; g_wins[0].mapped = 1;

    g_fb = (uint32_t *)calloc((size_t)g_scr_w * (size_t)g_scr_h, 4U);
    if (!g_fb) return 1;
    char title[64];
    snprintf(title, sizeof(title), "XaiX X11 Server :%d", g_disp_num);
    if (aix_disp_open(&g_disp, title, g_scr_w, g_scr_h, mode, 0, use_x64) != 0) {
        fprintf(stderr, "XaiX: failed to open display output\n");
        free(g_fb); return 1;
    }

    mkdir("/tmp/.X11-unix", 0777);
    char spath[108];
    snprintf(spath, sizeof(spath), "/tmp/.X11-unix/X%d", g_disp_num);
    unlink(spath);
    int ufd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un sa; memset(&sa, 0, sizeof(sa)); sa.sun_family = AF_UNIX; strncpy(sa.sun_path, spath, sizeof(sa.sun_path) - 1);
    if (ufd < 0 || bind(ufd, (struct sockaddr *)&sa, sizeof(sa)) < 0 || listen(ufd, 16) < 0) {
        fprintf(stderr, "XaiX: failed to bind %s: %s\n", spath, strerror(errno));
        aix_disp_close(&g_disp); free(g_fb); return 1;
    }
    chmod(spath, 0666);
    fcntl(ufd, F_SETFL, fcntl(ufd, F_GETFL, 0) | O_NONBLOCK);

    int tfd = -1;
    if (listen_tcp) {
        tfd = socket(AF_INET, SOCK_STREAM, 0);
        if (tfd >= 0) {
            int one = 1; setsockopt(tfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
            struct sockaddr_in sin; memset(&sin, 0, sizeof(sin));
            sin.sin_family = AF_INET; sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK); sin.sin_port = htons((uint16_t)(6000 + g_disp_num));
            if (bind(tfd, (struct sockaddr *)&sin, sizeof(sin)) < 0 || listen(tfd, 8) < 0) { close(tfd); tfd = -1; }
            else fcntl(tfd, F_SETFL, fcntl(tfd, F_GETFL, 0) | O_NONBLOCK);
        }
    }

    render_desktop();
    if (ready_file) {
        FILE *rf = fopen(ready_file, "w");
        if (rf) { fprintf(rf, "READY :%d pid=%d mode=%d x64=%d\n", g_disp_num, (int)getpid(), mode, aix_x64_available(0, use_x64)); fclose(rf); }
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

        struct pollfd pfds[MAX_CLIENTS + 2];
        int pmap[MAX_CLIENTS + 2], np = 0;
        pfds[np].fd = ufd; pfds[np].events = POLLIN; pfds[np].revents = 0; pmap[np] = -1; np++;
        if (tfd >= 0) { pfds[np].fd = tfd; pfds[np].events = POLLIN; pfds[np].revents = 0; pmap[np] = -2; np++; }
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (g_clients[i].alive) { pfds[np].fd = g_clients[i].fd; pfds[np].events = POLLIN; pfds[np].revents = 0; pmap[np] = i; np++; }
        }
        int pr = poll(pfds, (nfds_t)np, 12);
        if (pr > 0) {
            for (int k = 0; k < np; k++) {
                if (!(pfds[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
                if (pmap[k] < 0) {
                    int cfd = accept(pfds[k].fd, NULL, NULL);
                    if (cfd >= 0) {
                        fcntl(cfd, F_SETFL, fcntl(cfd, F_GETFL, 0) | O_NONBLOCK);
                        int slot = -1; for (int i = 0; i < MAX_CLIENTS; i++) if (!g_clients[i].alive) { slot = i; break; }
                        if (slot >= 0) {
                            g_clients[slot].alive = 1; g_clients[slot].fd = cfd; g_clients[slot].id = slot + 1;
                            g_clients[slot].xid_base = (uint32_t)(slot + 1) << 21;
                            g_clients[slot].rx = (uint8_t *)malloc(RX_BUF_CAP);
                            g_clients[slot].rx_cap = RX_BUF_CAP; g_clients[slot].rx_len = 0;
                            g_dirty = 1;
                        } else close(cfd);
                    }
                } else {
                    int ci = pmap[k]; x_client_t *c = &g_clients[ci];
                    for (int burst = 0; burst < 64 && c->alive && c->rx; burst++) {
                        int got_fd = -1;
                        struct iovec iov = { c->rx + c->rx_len, c->rx_cap - c->rx_len };
                        struct msghdr msg; memset(&msg, 0, sizeof(msg)); msg.msg_iov = &iov; msg.msg_iovlen = 1;
                        union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr a; } ctrl; memset(&ctrl, 0, sizeof(ctrl));
                        msg.msg_control = ctrl.b; msg.msg_controllen = sizeof(ctrl.b);
                        ssize_t r = recvmsg(c->fd, &msg, 0);
                        if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) { close_client(ci); break; }
                        if (r <= 0) break;
                        for (struct cmsghdr *cm = CMSG_FIRSTHDR(&msg); cm; cm = CMSG_NXTHDR(&msg, cm))
                            if (cm->cmsg_level == SOL_SOCKET && cm->cmsg_type == SCM_RIGHTS) memcpy(&got_fd, CMSG_DATA(cm), sizeof(int));
                        c->rx_len += (uint32_t)r;
                        uint32_t pos = 0;
                        while (c->alive && pos < c->rx_len) {
                            uint32_t rem = c->rx_len - pos;
                            if (!c->setup_done) {
                                if (rem < 12) break;
                                handle_setup(ci, c->rx + pos);
                                pos += 12;
                            } else {
                                if (rem < 4) break;
                                uint32_t req_len = (uint32_t)rd16(c, c->rx + pos + 2) * 4U;
                                if (req_len < 4) { close_client(ci); break; }
                                if (rem < req_len) break;
                                handle_req(ci, c->rx + pos, req_len, got_fd);
                                got_fd = -1;
                                pos += req_len;
                            }
                        }
                        if (got_fd >= 0) close(got_fd);
                        if (c->alive && pos > 0) {
                            if (pos < c->rx_len) memmove(c->rx, c->rx + pos, c->rx_len - pos);
                            c->rx_len -= pos;
                        }
                    }
                }
            }
        }
        uint64_t t = now_ms();
        if (g_dirty && ((pr <= 0 && (t - last_draw) >= 40) || (t - last_draw) >= 180)) { render_desktop(); last_draw = t; }
    }

    for (int i = 0; i < MAX_CLIENTS; i++) close_client(i);
    if (tfd >= 0) close(tfd);
    close(ufd); unlink(spath);
    aix_disp_close(&g_disp);
    free(g_fb);
    return 0;
}
