/* Clean-room warp3d.library v4.3 (on-disk Amiga Hunk shared library, 0 B ROM cost).
 * Supports BOTH:
 *   1. Mesa 3D / x64 Host Bridge acceleration (PV_MESA_BASE = 0xFF011000) when
 *      'mesa3d.x64' is authorized and MESA_FLAG_WARP3D_ACCEL is enabled in Mesa3D Prefs.
 *   2. Exact built-in MC68060 software rasterizer fallback (Z-buffer, Flat/Gouraud
 *      triangles, Bresenham wireframe lines) whenever disabled or unavailable.
 * LVOs: -30..-66 (7 functions). */
#include "aminet_lib_common.h"

#define W3D_PV_MESA_BASE        0xFF011000UL
#define W3D_PV_MESA_MAGIC_VAL   0x4D455341UL
#define W3D_PV_MESA_MAGIC       0x00UL
#define W3D_PV_MESA_FLAGS       0x1CUL
#define W3D_PV_MESA_CMD         0x20UL
#define W3D_PV_MESA_RES         0x24UL
#define W3D_PV_MESA_BUF_PA      0x28UL
#define W3D_PV_MESA_ZBUF_PA     0x2CUL
#define W3D_PV_MESA_PKT_PA      0x30UL
#define W3D_PV_MESA_PKT_LEN     0x34UL
#define W3D_PV_MESA_ARG0        0x38UL
#define W3D_PV_MESA_ARG1        0x3CUL
#define W3D_PV_MESA_ARG2        0x40UL
#define W3D_PV_MESA_ARG3        0x44UL
#define W3D_PV_MESA_ARG4        0x48UL
#define W3D_PV_MESA_ARG5        0x4CUL
#define W3D_PV_MESA_AUTH_STATE  0x50UL

#define W3D_MESA_FLAG_ACCEL     (1UL << 0)
#define W3D_MESA_FLAG_FORCE_SW  (1UL << 4)
#define W3D_MESA_CMD_CLEAR      2UL
#define W3D_MESA_CMD_DRAW_TRIS  5UL

static inline ULONG w3d_pv_r32(ULONG off) {
    return *(volatile ULONG *)(W3D_PV_MESA_BASE + off);
}
static inline void w3d_pv_w32(ULONG off, ULONG val) {
    *(volatile ULONG *)(W3D_PV_MESA_BASE + off) = val;
}

static int w3d_mesa_accel_active(void) {
    if (w3d_pv_r32(W3D_PV_MESA_MAGIC) != W3D_PV_MESA_MAGIC_VAL) return 0;
    if (w3d_pv_r32(W3D_PV_MESA_AUTH_STATE) == 0UL) return 0;
    ULONG fl = w3d_pv_r32(W3D_PV_MESA_FLAGS);
    if ((fl & W3D_MESA_FLAG_ACCEL) == 0UL) return 0;
    if ((fl & W3D_MESA_FLAG_FORCE_SW) != 0UL) return 0;
    return 1;
}

typedef struct {
    LONG sx, sy;   /* screen pixel coords */
    LONG sz;       /* 16.16 depth (smaller = closer) */
    ULONG color;   /* ARGB vertex color */
} w3d_vtx_t;

typedef struct {
    LONG  sx, sy;
    ULONG sz;
    ULONG argb;
    LONG  u, v;
} w3d_mesa_vtx_t;

typedef struct {
    ULONG *argb;
    LONG  *zbuf;
    LONG   w, h;
    ULONG  clear_col;
    ULONG  flags;  /* bit 0 = ztest, bit 1 = zwrite, bit 2 = gouraud */
    LONG   lock_cnt;
    ULONG  blend_src, blend_dst;
    ULONG  alpha_mode, alpha_ref;
    LONG   sc_x, sc_y, sc_w, sc_h;
    int    sc_on;
} w3d_ctx_t;

typedef struct {
    ULONG w, h;
    ULONG *data;
    ULONG bytes;
} w3d_tex_t;

struct Library *w3d_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 4;
    lib->lib_Revision = 3;
    return lib;
}

w3d_ctx_t *c_W3DCreateContext(ULONG *argb, LONG w, LONG h, ULONG flags) {
    if (!argb || w <= 0 || h <= 0 || w > 1024 || h > 1024) return NULL;
    w3d_ctx_t *c = (w3d_ctx_t *)am_AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    ULONG zbytes = (ULONG)w * (ULONG)h * 4U;
    c->zbuf = (LONG *)am_AllocMem(zbytes, MEMF_PUBLIC);
    if (!c->zbuf) { am_FreeMem(c, sizeof(*c)); return NULL; }
    c->argb = argb;
    c->w = w; c->h = h;
    c->clear_col = 0xFF0A101EU;
    c->flags = flags;
    return c;
}

void c_W3DDestroyContext(w3d_ctx_t *c) {
    if (!c) return;
    if (c->zbuf) am_FreeMem(c->zbuf, (ULONG)c->w * (ULONG)c->h * 4U);
    am_FreeMem(c, sizeof(*c));
}

void c_W3DClear(w3d_ctx_t *c, ULONG argb) {
    if (!c || !c->argb) return;
    c->clear_col = argb;
    if (w3d_mesa_accel_active() && c->w <= 512 && c->h <= 512) {
        w3d_pv_w32(W3D_PV_MESA_BUF_PA,  (ULONG)c->argb);
        w3d_pv_w32(W3D_PV_MESA_ZBUF_PA, (ULONG)c->zbuf);
        w3d_pv_w32(W3D_PV_MESA_ARG0,    (ULONG)c->w);
        w3d_pv_w32(W3D_PV_MESA_ARG1,    (ULONG)c->h);
        w3d_pv_w32(W3D_PV_MESA_ARG2,    (ULONG)c->w);
        w3d_pv_w32(W3D_PV_MESA_ARG4,    0x7FFFFFFFUL);
        w3d_pv_w32(W3D_PV_MESA_ARG5,    argb);
        w3d_pv_w32(W3D_PV_MESA_CMD,     W3D_MESA_CMD_CLEAR);
        if ((LONG)w3d_pv_r32(W3D_PV_MESA_RES) == 0) return;
    }
    ULONG n = (ULONG)c->w * (ULONG)c->h;
    for (ULONG i = 0; i < n; i++) {
        c->argb[i] = argb;
        if (c->zbuf) c->zbuf[i] = 0x7FFFFFFF;
    }
}

void c_W3DSetState(w3d_ctx_t *c, ULONG flags) {
    if (c) c->flags = flags;
}

static LONG w3d_edge(LONG ax, LONG ay, LONG bx, LONG by, LONG px, LONG py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

void c_W3DDrawTriangle(w3d_ctx_t *c, const w3d_vtx_t *v0, const w3d_vtx_t *v1, const w3d_vtx_t *v2) {
    if (!c || !c->argb || !v0 || !v1 || !v2) return;
    if (w3d_mesa_accel_active() && c->w <= 512 && c->h <= 512) {
        w3d_mesa_vtx_t pkt[3];
        const w3d_vtx_t *vs[3] = { v0, v1, v2 };
        for (int i = 0; i < 3; i++) {
            pkt[i].sx = vs[i]->sx;
            pkt[i].sy = vs[i]->sy;
            pkt[i].sz = (vs[i]->sz < 0) ? 0UL : (ULONG)vs[i]->sz;
            pkt[i].argb = 0xFF000000UL | vs[i]->color;
            pkt[i].u = 0; pkt[i].v = 0;
        }
        w3d_pv_w32(W3D_PV_MESA_BUF_PA,  (ULONG)c->argb);
        w3d_pv_w32(W3D_PV_MESA_ZBUF_PA, (ULONG)c->zbuf);
        w3d_pv_w32(W3D_PV_MESA_PKT_PA,  (ULONG)pkt);
        w3d_pv_w32(W3D_PV_MESA_PKT_LEN, 1UL);
        w3d_pv_w32(W3D_PV_MESA_ARG0,    (ULONG)c->w);
        w3d_pv_w32(W3D_PV_MESA_ARG1,    (ULONG)c->h);
        w3d_pv_w32(W3D_PV_MESA_ARG2,    c->flags & 7UL);
        w3d_pv_w32(W3D_PV_MESA_ARG3,    (ULONG)c->w);
        w3d_pv_w32(W3D_PV_MESA_ARG4,    1UL); /* tag as Warp3D op */
        w3d_pv_w32(W3D_PV_MESA_CMD,     W3D_MESA_CMD_DRAW_TRIS);
        if ((LONG)w3d_pv_r32(W3D_PV_MESA_RES) >= 0) return;
    }
    LONG area = w3d_edge(v0->sx, v0->sy, v1->sx, v1->sy, v2->sx, v2->sy);
    if (area == 0) return;
    int flip = (area < 0);
    if (flip) area = -area;
    LONG minx = v0->sx, maxx = v0->sx, miny = v0->sy, maxy = v0->sy;
    if (v1->sx < minx) minx = v1->sx;
    if (v1->sx > maxx) maxx = v1->sx;
    if (v2->sx < minx) minx = v2->sx;
    if (v2->sx > maxx) maxx = v2->sx;
    if (v1->sy < miny) miny = v1->sy;
    if (v1->sy > maxy) maxy = v1->sy;
    if (v2->sy < miny) miny = v2->sy;
    if (v2->sy > maxy) maxy = v2->sy;
    if (minx < 0) minx = 0;
    if (maxx >= c->w) maxx = c->w - 1;
    if (miny < 0) miny = 0;
    if (maxy >= c->h) maxy = c->h - 1;
    int ztest = (c->flags & 1U) != 0;
    int zwrite = (c->flags & 2U) != 0;
    int gouraud = (c->flags & 4U) != 0;
    LONG r0 = (LONG)((v0->color >> 16) & 0xFFU), g0 = (LONG)((v0->color >> 8) & 0xFFU), b0 = (LONG)(v0->color & 0xFFU);
    LONG r1 = (LONG)((v1->color >> 16) & 0xFFU), g1 = (LONG)((v1->color >> 8) & 0xFFU), b1 = (LONG)(v1->color & 0xFFU);
    LONG r2 = (LONG)((v2->color >> 16) & 0xFFU), g2 = (LONG)((v2->color >> 8) & 0xFFU), b2 = (LONG)(v2->color & 0xFFU);

    for (LONG y = miny; y <= maxy; y++) {
        for (LONG x = minx; x <= maxx; x++) {
            LONG w0 = w3d_edge(v1->sx, v1->sy, v2->sx, v2->sy, x, y);
            LONG w1 = w3d_edge(v2->sx, v2->sy, v0->sx, v0->sy, x, y);
            LONG w2 = w3d_edge(v0->sx, v0->sy, v1->sx, v1->sy, x, y);
            if (flip) { w0 = -w0; w1 = -w1; w2 = -w2; }
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            ULONG idx = (ULONG)y * (ULONG)c->w + (ULONG)x;
            LONG z = (w0 * v0->sz + w1 * v1->sz + w2 * v2->sz) / area;
            if (ztest && c->zbuf && z >= c->zbuf[idx]) continue;
            if (zwrite && c->zbuf) c->zbuf[idx] = z;
            if (gouraud) {
                ULONG rr = (ULONG)((w0 * r0 + w1 * r1 + w2 * r2) / area);
                ULONG gg = (ULONG)((w0 * g0 + w1 * g1 + w2 * g2) / area);
                ULONG bb = (ULONG)((w0 * b0 + w1 * b1 + w2 * b2) / area);
                if (rr > 255U) rr = 255U;
                if (gg > 255U) gg = 255U;
                if (bb > 255U) bb = 255U;
                c->argb[idx] = 0xFF000000U | (rr << 16) | (gg << 8) | bb;
            } else {
                c->argb[idx] = 0xFF000000U | v0->color;
            }
        }
    }
}

void c_W3DDrawLine(w3d_ctx_t *c, LONG x0, LONG y0, LONG x1, LONG y1, ULONG col) {
    if (!c || !c->argb) return;
    LONG dx = x1 - x0; if (dx < 0) dx = -dx;
    LONG dy = y1 - y0; if (dy < 0) dy = -dy;
    dy = -dy;
    LONG sx = (x0 < x1) ? 1 : -1;
    LONG sy = (y0 < y1) ? 1 : -1;
    LONG err = dx + dy;
    LONG guard = 0;
    while (guard++ < 4096) {
        if (x0 >= 0 && x0 < c->w && y0 >= 0 && y0 < c->h) {
            c->argb[(ULONG)y0 * (ULONG)c->w + (ULONG)x0] = col;
        }
        if (x0 == x1 && y0 == y1) break;
        LONG e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

ULONG c_W3DQueryDriver(void) {
    /* Bit 0..3: SW Z-buffer | Flat | Gouraud | Wireframe; Bit 4: Mesa/x64 bridge accel */
    return w3d_mesa_accel_active() ? 0x0000001FUL : 0x0000000FUL;
}

ULONG c_W3DGetState(w3d_ctx_t *c, ULONG state) {
    if (!c) return 0UL;
    return (c->flags & state) ? 1UL : 0UL;
}
LONG c_W3DLockHardware(w3d_ctx_t *c) {
    if (!c) return -1;
    c->lock_cnt++;
    return 0;
}
void c_W3DUnLockHardware(w3d_ctx_t *c) {
    if (c && c->lock_cnt > 0) c->lock_cnt--;
}
LONG c_W3DWaitIdle(w3d_ctx_t *c) {
    if (!c) return -1;
    c->lock_cnt = 0;
    return 0;
}
LONG c_W3DCheckIdle(w3d_ctx_t *c) {
    if (!c) return -1;
    return (c->lock_cnt > 0) ? 1 : 0;
}

void c_W3DDrawPoint(w3d_ctx_t *c, LONG x, LONG y, ULONG col) {
    if (!c || !c->argb) return;
    if (c->sc_on) {
        if (x < c->sc_x || y < c->sc_y || x >= c->sc_x + c->sc_w || y >= c->sc_y + c->sc_h) return;
    }
    if (x >= 0 && x < c->w && y >= 0 && y < c->h) {
        c->argb[(ULONG)y * (ULONG)c->w + (ULONG)x] = col;
    }
}

void c_W3DDrawTriFan(w3d_ctx_t *c, const w3d_vtx_t *verts, LONG count) {
    if (!c || !verts || count < 3) return;
    for (LONG i = 1; i + 1 < count; i++) {
        c_W3DDrawTriangle(c, &verts[0], &verts[i], &verts[i + 1]);
    }
}

void c_W3DDrawTriStrip(w3d_ctx_t *c, const w3d_vtx_t *verts, LONG count) {
    if (!c || !verts || count < 3) return;
    for (LONG i = 0; i + 2 < count; i++) {
        if (i & 1) c_W3DDrawTriangle(c, &verts[i + 1], &verts[i], &verts[i + 2]);
        else       c_W3DDrawTriangle(c, &verts[i], &verts[i + 1], &verts[i + 2]);
    }
}

APTR c_W3DAllocTexObj(w3d_ctx_t *c, ULONG w, ULONG h, const ULONG *data) {
    (void)c;
    if (!w || !h || w > 512 || h > 512) return NULL;
    w3d_tex_t *t = (w3d_tex_t *)am_AllocMem(sizeof(*t), MEMF_PUBLIC | MEMF_CLEAR);
    if (!t) return NULL;
    t->w = w; t->h = h; t->bytes = w * h * 4U;
    t->data = (ULONG *)am_AllocMem(t->bytes, MEMF_PUBLIC | MEMF_CLEAR);
    if (!t->data) { am_FreeMem(t, sizeof(*t)); return NULL; }
    if (data) memcpy(t->data, data, t->bytes);
    return t;
}

void c_W3DFreeTexObj(w3d_ctx_t *c, w3d_tex_t *t) {
    (void)c;
    if (!t) return;
    if (t->data && t->bytes) am_FreeMem(t->data, t->bytes);
    am_FreeMem(t, sizeof(*t));
}

LONG c_W3DSetBlendMode(w3d_ctx_t *c, ULONG src, ULONG dst) {
    if (!c) return -1;
    c->blend_src = src; c->blend_dst = dst;
    return 0;
}

LONG c_W3DSetAlphaMode(w3d_ctx_t *c, ULONG mode, ULONG ref) {
    if (!c) return -1;
    c->alpha_mode = mode; c->alpha_ref = ref;
    return 0;
}

LONG c_W3DSetScissor(w3d_ctx_t *c, LONG x, LONG y, LONG w, LONG h) {
    if (!c) return -1;
    c->sc_x = x; c->sc_y = y; c->sc_w = w; c->sc_h = h;
    c->sc_on = (w > 0 && h > 0) ? 1 : 0;
    return 0;
}

void c_W3DClearZBuffer(w3d_ctx_t *c, LONG zval) {
    if (!c || !c->zbuf) return;
    ULONG n = (ULONG)c->w * (ULONG)c->h;
    for (ULONG i = 0; i < n; i++) c->zbuf[i] = zval;
}

LONG c_W3DReadZPixel(w3d_ctx_t *c, LONG x, LONG y) {
    if (!c || !c->zbuf || x < 0 || y < 0 || x >= c->w || y >= c->h) return 0;
    return c->zbuf[(ULONG)y * (ULONG)c->w + (ULONG)x];
}

LONG c_W3DFlushFrame(w3d_ctx_t *c) {
    if (!c) return -1;
    return 0;
}

AMINET_LIB_BASE_STUBS(w3d, w3d_init)
LVO_FN4(_w3d_create,  c_W3DCreateContext,  "%a0", "%d0", "%d1", "%d2")
LVO_FN1(_w3d_destroy, c_W3DDestroyContext, "%a0")
LVO_FN2(_w3d_clear,   c_W3DClear,          "%a0", "%d0")
LVO_FN2(_w3d_state,   c_W3DSetState,       "%a0", "%d0")
LVO_FN4(_w3d_tri,     c_W3DDrawTriangle,   "%a0", "%a1", "%a2", "%a3")
LVO_FN6(_w3d_line,    c_W3DDrawLine,       "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN0(_w3d_query,   c_W3DQueryDriver)
LVO_FN2(_w3d_gstate,  c_W3DGetState,       "%a0", "%d0")
LVO_FN1(_w3d_lock,    c_W3DLockHardware,   "%a0")
LVO_FN1(_w3d_unlock,  c_W3DUnLockHardware, "%a0")
LVO_FN1(_w3d_wait,    c_W3DWaitIdle,       "%a0")
LVO_FN1(_w3d_check,   c_W3DCheckIdle,      "%a0")
LVO_FN4(_w3d_pt,      c_W3DDrawPoint,      "%a0", "%d0", "%d1", "%d2")
LVO_FN3(_w3d_fan,     c_W3DDrawTriFan,     "%a0", "%a1", "%d0")
LVO_FN3(_w3d_strip,   c_W3DDrawTriStrip,   "%a0", "%a1", "%d0")
LVO_FN4(_w3d_atex,    c_W3DAllocTexObj,    "%a0", "%d0", "%d1", "%a1")
LVO_FN2(_w3d_ftex,    c_W3DFreeTexObj,     "%a0", "%a1")
LVO_FN3(_w3d_blend,   c_W3DSetBlendMode,   "%a0", "%d0", "%d1")
LVO_FN3(_w3d_alpha,   c_W3DSetAlphaMode,   "%a0", "%d0", "%d1")
LVO_FN5(_w3d_scis,    c_W3DSetScissor,     "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN2(_w3d_clrz,    c_W3DClearZBuffer,   "%a0", "%d0")
LVO_FN3(_w3d_rdz,     c_W3DReadZPixel,     "%a0", "%d0", "%d1")
LVO_FN1(_w3d_flush,   c_W3DFlushFrame,     "%a0")

static const ULONG g_w3d_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_w3d_open_entry, (ULONG)_w3d_close_entry, (ULONG)_w3d_expunge_entry, (ULONG)_w3d_extfunc_entry,
    (ULONG)_w3d_create,  /* -30 */
    (ULONG)_w3d_destroy, /* -36 */
    (ULONG)_w3d_clear,   /* -42 */
    (ULONG)_w3d_state,   /* -48 */
    (ULONG)_w3d_tri,     /* -54 */
    (ULONG)_w3d_line,    /* -60 */
    (ULONG)_w3d_query,   /* -66 */
    (ULONG)_w3d_gstate,  /* -72 W3D_GetState */
    (ULONG)_w3d_lock,    /* -78 W3D_LockHardware */
    (ULONG)_w3d_unlock,  /* -84 W3D_UnLockHardware */
    (ULONG)_w3d_wait,    /* -90 W3D_WaitIdle */
    (ULONG)_w3d_check,   /* -96 W3D_CheckIdle */
    (ULONG)_w3d_pt,      /* -102 W3D_DrawPoint */
    (ULONG)_w3d_fan,     /* -108 W3D_DrawTriFan */
    (ULONG)_w3d_strip,   /* -114 W3D_DrawTriStrip */
    (ULONG)_w3d_atex,    /* -120 W3D_AllocTexObj */
    (ULONG)_w3d_ftex,    /* -126 W3D_FreeTexObj */
    (ULONG)_w3d_blend,   /* -132 W3D_SetBlendMode */
    (ULONG)_w3d_alpha,   /* -138 W3D_SetAlphaMode */
    (ULONG)_w3d_scis,    /* -144 W3D_SetScissor */
    (ULONG)_w3d_clrz,    /* -150 W3D_ClearZBuffer */
    (ULONG)_w3d_rdz,     /* -156 W3D_ReadZPixel */
    (ULONG)_w3d_flush,   /* -162 W3D_FlushFrame */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(w3d, "warp3d.library", "warp3d 4.3 (Mesa/x64 + SW)", 4)
