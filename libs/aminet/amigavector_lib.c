/* Clean-room amigavector.library v1.0 (on-disk Amiga Hunk shared library, 0 B ROM cost).
 * Vector graphics canvas, affine transform, path builder, cubic Bezier, AA lines,
 * filled polygons, circles, and ellipses.
 * LVOs: -30..-84 (10 functions). */
#include "aminet_lib_common.h"

typedef struct {
    ULONG *argb;
    LONG   w, h;
    LONG   stride;
    LONG   cur_x, cur_y;
    LONG   pts_x[128];
    LONG   pts_y[128];
    LONG   npts;
    ULONG  color;
    LONG   m00, m01, m02; /* 16.16 fixed-point 2x3 affine matrix */
    LONG   m10, m11, m12;
} av_ctx_t;

struct Library *av_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    return lib;
}

static LONG av_abs(LONG v) { return v < 0 ? -v : v; }

static void av_plot(av_ctx_t *c, LONG x, LONG y, ULONG argb) {
    if (!c || !c->argb || x < 0 || y < 0 || x >= c->w || y >= c->h) return;
    c->argb[(ULONG)y * (ULONG)c->stride + (ULONG)x] = argb;
}

static void av_blend_px(av_ctx_t *c, LONG x, LONG y, ULONG argb, ULONG a) {
    if (!c || !c->argb || x < 0 || y < 0 || x >= c->w || y >= c->h || a == 0U) return;
    if (a > 255U) a = 255U;
    ULONG *p = &c->argb[(ULONG)y * (ULONG)c->stride + (ULONG)x];
    ULONG dp = *p;
    ULONG inv = 255U - a;
    ULONG r = (((argb >> 16) & 0xFFU) * a + ((dp >> 16) & 0xFFU) * inv) / 255U;
    ULONG g = (((argb >> 8) & 0xFFU) * a + ((dp >> 8) & 0xFFU) * inv) / 255U;
    ULONG b = ((argb & 0xFFU) * a + (dp & 0xFFU) * inv) / 255U;
    *p = 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void av_xf(av_ctx_t *c, LONG x, LONG y, LONG *ox, LONG *oy) {
    *ox = (c->m00 * x + c->m01 * y + c->m02) >> 16;
    *oy = (c->m10 * x + c->m11 * y + c->m12) >> 16;
}

av_ctx_t *c_AVCreateContext(ULONG *argb, LONG w, LONG h) {
    if (!argb || w <= 0 || h <= 0) return NULL;
    av_ctx_t *c = (av_ctx_t *)am_AllocMem(sizeof(*c), MEMF_PUBLIC | MEMF_CLEAR);
    if (!c) return NULL;
    c->argb = argb;
    c->w = w; c->h = h; c->stride = w;
    c->color = 0xFFFFFFFFU;
    c->m00 = 65536; c->m11 = 65536;
    return c;
}

void c_AVDestroyContext(av_ctx_t *c) {
    if (c) am_FreeMem(c, sizeof(*c));
}

void c_AVSetColor(av_ctx_t *c, ULONG argb) {
    if (c) c->color = argb;
}

void c_AVSetTransform(av_ctx_t *c, const LONG *m6) {
    if (!c) return;
    if (!m6) {
        c->m00 = 65536; c->m01 = 0; c->m02 = 0;
        c->m10 = 0; c->m11 = 65536; c->m12 = 0;
        return;
    }
    c->m00 = m6[0]; c->m01 = m6[1]; c->m02 = m6[2];
    c->m10 = m6[3]; c->m11 = m6[4]; c->m12 = m6[5];
}

void c_AVBeginPath(av_ctx_t *c) {
    if (c) c->npts = 0;
}

void c_AVMoveTo(av_ctx_t *c, LONG x, LONG y) {
    if (!c) return;
    LONG tx, ty; av_xf(c, x, y, &tx, &ty);
    c->cur_x = tx; c->cur_y = ty;
    if (c->npts < 128) { c->pts_x[c->npts] = tx; c->pts_y[c->npts] = ty; c->npts++; }
}

void c_AVLineTo(av_ctx_t *c, LONG x, LONG y) {
    if (!c) return;
    LONG tx, ty; av_xf(c, x, y, &tx, &ty);
    c->cur_x = tx; c->cur_y = ty;
    if (c->npts < 128) { c->pts_x[c->npts] = tx; c->pts_y[c->npts] = ty; c->npts++; }
}

void c_AVCurveTo(av_ctx_t *c, LONG cx1, LONG cy1, LONG cx2, LONG cy2, LONG ex, LONG ey) {
    if (!c) return;
    LONG p0x = c->cur_x, p0y = c->cur_y;
    LONG p1x, p1y, p2x, p2y, p3x, p3y;
    av_xf(c, cx1, cy1, &p1x, &p1y);
    av_xf(c, cx2, cy2, &p2x, &p2y);
    av_xf(c, ex, ey, &p3x, &p3y);
    /* Fixed-point cubic Bezier subdivision (12 segments) */
    for (LONG i = 1; i <= 12 && c->npts < 128; i++) {
        LONG t = (i * 256) / 12;
        LONG u = 256 - t;
        LONG uu = (u * u) >> 8;
        LONG tt = (t * t) >> 8;
        LONG uuu = (uu * u) >> 8;
        LONG ttt = (tt * t) >> 8;
        LONG b1 = (3 * uu * t) >> 8;
        LONG b2 = (3 * u * tt) >> 8;
        LONG x = (uuu * p0x + b1 * p1x + b2 * p2x + ttt * p3x) >> 8;
        LONG y = (uuu * p0y + b1 * p1y + b2 * p2y + ttt * p3y) >> 8;
        c->pts_x[c->npts] = x;
        c->pts_y[c->npts] = y;
        c->npts++;
    }
    c->cur_x = p3x; c->cur_y = p3y;
}

static void av_draw_line_aa(av_ctx_t *c, LONG x0, LONG y0, LONG x1, LONG y1) {
    LONG dx = av_abs(x1 - x0);
    LONG dy = -av_abs(y1 - y0);
    LONG sx = (x0 < x1) ? 1 : -1;
    LONG sy = (y0 < y1) ? 1 : -1;
    LONG err = dx + dy;
    LONG guard = 0;
    while (guard++ < 4096) {
        av_plot(c, x0, y0, c->color);
        if (x0 == x1 && y0 == y1) break;
        LONG e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; av_blend_px(c, x0, y0 + sy, c->color, 96U); }
        if (e2 <= dx) { err += dx; y0 += sy; av_blend_px(c, x0 + sx, y0, c->color, 96U); }
    }
}

void c_AVStrokePath(av_ctx_t *c, LONG closed) {
    if (!c || c->npts < 2) return;
    for (LONG i = 0; i < c->npts - 1; i++) {
        av_draw_line_aa(c, c->pts_x[i], c->pts_y[i], c->pts_x[i + 1], c->pts_y[i + 1]);
    }
    if (closed && c->npts > 2) {
        av_draw_line_aa(c, c->pts_x[c->npts - 1], c->pts_y[c->npts - 1], c->pts_x[0], c->pts_y[0]);
    }
}

void c_AVFillPath(av_ctx_t *c) {
    if (!c || c->npts < 3) return;
    LONG miny = c->pts_y[0], maxy = c->pts_y[0];
    for (LONG i = 1; i < c->npts; i++) {
        if (c->pts_y[i] < miny) miny = c->pts_y[i];
        if (c->pts_y[i] > maxy) maxy = c->pts_y[i];
    }
    if (miny < 0) miny = 0;
    if (maxy >= c->h) maxy = c->h - 1;
    LONG xs[64];
    for (LONG y = miny; y <= maxy; y++) {
        LONG nx = 0;
        for (LONG i = 0, j = c->npts - 1; i < c->npts && nx < 64; j = i++) {
            LONG yi = c->pts_y[i], yj = c->pts_y[j];
            if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                xs[nx++] = c->pts_x[i] + ((y - yi) * (c->pts_x[j] - c->pts_x[i])) / (yj - yi);
            }
        }
        for (LONG a = 1; a < nx; a++) {
            LONG k = xs[a], b = a - 1;
            while (b >= 0 && xs[b] > k) { xs[b + 1] = xs[b]; b--; }
            xs[b + 1] = k;
        }
        for (LONG a = 0; a + 1 < nx; a += 2) {
            LONG x0 = xs[a] < 0 ? 0 : xs[a];
            LONG x1 = xs[a + 1] >= c->w ? (c->w - 1) : xs[a + 1];
            for (LONG x = x0; x <= x1; x++) av_plot(c, x, y, c->color);
        }
    }
}

void c_AVDrawEllipse(av_ctx_t *c, LONG cx, LONG cy, LONG rx, LONG ry, LONG filled) {
    if (!c || rx <= 0 || ry <= 0) return;
    LONG rx2 = rx * rx, ry2 = ry * ry;
    for (LONG dy = -ry; dy <= ry; dy++) {
        LONG y = cy + dy;
        if (y < 0 || y >= c->h) continue;
        LONG rem = rx2 * (ry2 - dy * dy);
        if (rem < 0) continue;
        LONG target = rem / ry2;
        LONG x = 0;
        while ((x + 1) * (x + 1) <= target) x++;
        if (filled) {
            for (LONG px = cx - x; px <= cx + x; px++) av_plot(c, px, y, c->color);
        } else {
            av_plot(c, cx - x, y, c->color);
            av_plot(c, cx + x, y, c->color);
        }
    }
}

AMINET_LIB_BASE_STUBS(av, av_init)
LVO_FN3(_av_create,  c_AVCreateContext,  "%a0", "%d0", "%d1")
LVO_FN1(_av_destroy, c_AVDestroyContext, "%a0")
LVO_FN2(_av_color,   c_AVSetColor,       "%a0", "%d0")
LVO_FN2(_av_xform,   c_AVSetTransform,   "%a0", "%a1")
LVO_FN1(_av_begin,   c_AVBeginPath,      "%a0")
LVO_FN3(_av_moveto,  c_AVMoveTo,         "%a0", "%d0", "%d1")
LVO_FN3(_av_lineto,  c_AVLineTo,         "%a0", "%d0", "%d1")
LVO_FN2(_av_stroke,  c_AVStrokePath,     "%a0", "%d0")
LVO_FN1(_av_fill,    c_AVFillPath,       "%a0")
LVO_FN6(_av_ellipse, c_AVDrawEllipse,    "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")

static const ULONG g_av_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_av_open_entry, (ULONG)_av_close_entry, (ULONG)_av_expunge_entry, (ULONG)_av_extfunc_entry,
    (ULONG)_av_create,  /* -30 */
    (ULONG)_av_destroy, /* -36 */
    (ULONG)_av_color,   /* -42 */
    (ULONG)_av_xform,   /* -48 */
    (ULONG)_av_begin,   /* -54 */
    (ULONG)_av_moveto,  /* -60 */
    (ULONG)_av_lineto,  /* -66 */
    (ULONG)_av_stroke,  /* -72 */
    (ULONG)_av_fill,    /* -78 */
    (ULONG)_av_ellipse, /* -84 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(av, "amigavector.library", "amigavector 1.0 (Clean-Room)", 1)
