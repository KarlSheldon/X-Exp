/* Clean-room cairo.library v1.18 (ARGB32 2D vector surface rasterizer, integer math).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-144 (20 functions).
 */
#include "aminet_lib_common.h"

typedef struct {
    ULONG  format;
    LONG   w, h, stride;
    ULONG *data;
    ULONG  bytes;
    int    owns;
} cairo_surf_t;

typedef struct {
    cairo_surf_t *surf;
    ULONG argb;
    LONG  line_w;
    LONG  cur_x, cur_y;
    LONG  rect_x, rect_y, rect_w, rect_h;
    int   has_rect;
    LONG  seg_x0[32], seg_y0[32], seg_x1[32], seg_y1[32];
    int   nseg;
    LONG  arc_cx, arc_cy, arc_r;
    int   has_arc;
} cairo_ctx_t;

struct Library *cairo_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 1;
    lib->lib_Revision = 18;
    return lib;
}

cairo_surf_t *c_cairo_image_surface_create(ULONG fmt, LONG w, LONG h) {
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048) return NULL;
    cairo_surf_t *s = (cairo_surf_t *)am_AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR);
    if (!s) return NULL;
    s->format = fmt; s->w = w; s->h = h; s->stride = w * 4;
    s->bytes = (ULONG)s->stride * (ULONG)h;
    s->data = (ULONG *)am_AllocMem(s->bytes, MEMF_PUBLIC | MEMF_CLEAR);
    if (!s->data) { am_FreeMem(s, sizeof(*s)); return NULL; }
    s->owns = 1;
    return s;
}
cairo_surf_t *c_cairo_image_surface_create_for_data(ULONG *data, ULONG fmt, LONG w, LONG h, LONG stride) {
    if (!data || w <= 0 || h <= 0) return NULL;
    cairo_surf_t *s = (cairo_surf_t *)am_AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR);
    if (!s) return NULL;
    s->format = fmt; s->w = w; s->h = h; s->stride = stride ? stride : w * 4;
    s->data = data; s->owns = 0;
    return s;
}
void c_cairo_surface_destroy(cairo_surf_t *s) {
    if (!s) return;
    if (s->owns && s->data && s->bytes) am_FreeMem(s->data, s->bytes);
    am_FreeMem(s, sizeof(*s));
}
APTR c_cairo_surface_get_data(cairo_surf_t *s) { return s ? s->data : NULL; }
LONG c_cairo_surface_get_width(cairo_surf_t *s) { return s ? s->w : 0; }
LONG c_cairo_surface_get_height(cairo_surf_t *s) { return s ? s->h : 0; }
LONG c_cairo_surface_get_stride(cairo_surf_t *s) { return s ? s->stride : 0; }

cairo_ctx_t *c_cairo_create(cairo_surf_t *s) {
    cairo_ctx_t *cr = (cairo_ctx_t *)am_AllocMem(sizeof(*cr), MEMF_PUBLIC | MEMF_CLEAR);
    if (!cr) return NULL;
    cr->surf = s;
    cr->argb = 0xFFFFFFFFUL;
    cr->line_w = 1;
    return cr;
}
void c_cairo_destroy(cairo_ctx_t *cr) {
    if (cr) am_FreeMem(cr, sizeof(*cr));
}
/* Integer 0..255 RGBA channels */
void c_cairo_set_source_rgba(cairo_ctx_t *cr, ULONG r, ULONG g, ULONG b, ULONG a) {
    if (!cr) return;
    cr->argb = ((a & 0xFFU) << 24) | ((r & 0xFFU) << 16) | ((g & 0xFFU) << 8) | (b & 0xFFU);
}
void c_cairo_set_line_width(cairo_ctx_t *cr, LONG lw) {
    if (cr) cr->line_w = (lw > 0) ? lw : 1;
}
void c_cairo_move_to(cairo_ctx_t *cr, LONG x, LONG y) {
    if (!cr) return;
    cr->cur_x = x; cr->cur_y = y;
}
void c_cairo_line_to(cairo_ctx_t *cr, LONG x, LONG y) {
    if (!cr) return;
    if (cr->nseg < 32) {
        cr->seg_x0[cr->nseg] = cr->cur_x; cr->seg_y0[cr->nseg] = cr->cur_y;
        cr->seg_x1[cr->nseg] = x; cr->seg_y1[cr->nseg] = y;
        cr->nseg++;
    }
    cr->cur_x = x; cr->cur_y = y;
}
void c_cairo_rectangle(cairo_ctx_t *cr, LONG x, LONG y, LONG w, LONG h) {
    if (!cr) return;
    cr->rect_x = x; cr->rect_y = y; cr->rect_w = w; cr->rect_h = h;
    cr->has_rect = 1;
}
void c_cairo_arc(cairo_ctx_t *cr, LONG cx, LONG cy, LONG r, LONG a0, LONG a1) {
    (void)a0; (void)a1;
    if (!cr) return;
    cr->arc_cx = cx; cr->arc_cy = cy; cr->arc_r = r;
    cr->has_arc = 1;
}

static void cr_blend_px(cairo_surf_t *s, LONG x, LONG y, ULONG argb) {
    if (!s || !s->data || x < 0 || y < 0 || x >= s->w || y >= s->h) return;
    ULONG *row = (ULONG *)((UBYTE *)s->data + (ULONG)y * (ULONG)s->stride);
    ULONG a = (argb >> 24) & 0xFFU;
    if (a == 255) { row[x] = argb; return; }
    if (a == 0) return;
    ULONG d = row[x];
    ULONG inv = 255U - a;
    ULONG rr = (((argb >> 16) & 0xFFU) * a + ((d >> 16) & 0xFFU) * inv) / 255U;
    ULONG gg = (((argb >> 8) & 0xFFU) * a + ((d >> 8) & 0xFFU) * inv) / 255U;
    ULONG bb = ((argb & 0xFFU) * a + (d & 0xFFU) * inv) / 255U;
    row[x] = 0xFF000000UL | (rr << 16) | (gg << 8) | bb;
}

static void cr_line(cairo_surf_t *s, LONG x0, LONG y0, LONG x1, LONG y1, ULONG argb) {
    LONG dx = x1 - x0; if (dx < 0) dx = -dx;
    LONG dy = y1 - y0; if (dy < 0) dy = -dy;
    dy = -dy;
    LONG sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    LONG err = dx + dy, guard = 0;
    while (guard++ < 4096) {
        cr_blend_px(s, x0, y0, argb);
        if (x0 == x1 && y0 == y1) break;
        LONG e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void c_cairo_fill(cairo_ctx_t *cr) {
    if (!cr || !cr->surf) return;
    if (cr->has_rect) {
        for (LONG y = cr->rect_y; y < cr->rect_y + cr->rect_h; y++)
            for (LONG x = cr->rect_x; x < cr->rect_x + cr->rect_w; x++)
                cr_blend_px(cr->surf, x, y, cr->argb);
        cr->has_rect = 0;
    }
    if (cr->has_arc && cr->arc_r > 0) {
        LONG r2 = cr->arc_r * cr->arc_r;
        for (LONG dy = -cr->arc_r; dy <= cr->arc_r; dy++)
            for (LONG dx = -cr->arc_r; dx <= cr->arc_r; dx++)
                if (dx * dx + dy * dy <= r2)
                    cr_blend_px(cr->surf, cr->arc_cx + dx, cr->arc_cy + dy, cr->argb);
        cr->has_arc = 0;
    }
    cr->nseg = 0;
}
void c_cairo_stroke(cairo_ctx_t *cr) {
    if (!cr || !cr->surf) return;
    if (cr->has_rect) {
        LONG x0 = cr->rect_x, y0 = cr->rect_y;
        LONG x1 = x0 + cr->rect_w - 1, y1 = y0 + cr->rect_h - 1;
        cr_line(cr->surf, x0, y0, x1, y0, cr->argb);
        cr_line(cr->surf, x1, y0, x1, y1, cr->argb);
        cr_line(cr->surf, x1, y1, x0, y1, cr->argb);
        cr_line(cr->surf, x0, y1, x0, y0, cr->argb);
        cr->has_rect = 0;
    }
    for (int i = 0; i < cr->nseg; i++) {
        cr_line(cr->surf, cr->seg_x0[i], cr->seg_y0[i], cr->seg_x1[i], cr->seg_y1[i], cr->argb);
    }
    cr->nseg = 0;
    cr->has_arc = 0;
}
void c_cairo_paint(cairo_ctx_t *cr) {
    if (!cr || !cr->surf) return;
    for (LONG y = 0; y < cr->surf->h; y++)
        for (LONG x = 0; x < cr->surf->w; x++)
            cr_blend_px(cr->surf, x, y, cr->argb);
}
LONG c_cairo_version(void) { return 11800L; }
CONST_STRPTR c_cairo_version_string(void) { return "1.18.0"; }

AMINET_LIB_BASE_STUBS(cr, cairo_init)
LVO_FN3(_cr_isurf,   c_cairo_image_surface_create,          "%d0", "%d1", "%d2")
LVO_FN5(_cr_isurfd,  c_cairo_image_surface_create_for_data, "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN1(_cr_sdest,   c_cairo_surface_destroy,               "%a0")
LVO_FN1(_cr_sdata,   c_cairo_surface_get_data,              "%a0")
LVO_FN1(_cr_sw,      c_cairo_surface_get_width,             "%a0")
LVO_FN1(_cr_sh,      c_cairo_surface_get_height,            "%a0")
LVO_FN1(_cr_sstr,    c_cairo_surface_get_stride,            "%a0")
LVO_FN1(_cr_create,  c_cairo_create,                        "%a0")
LVO_FN1(_cr_dest,    c_cairo_destroy,                       "%a0")
LVO_FN5(_cr_rgba,    c_cairo_set_source_rgba,               "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN2(_cr_lw,      c_cairo_set_line_width,                "%a0", "%d0")
LVO_FN3(_cr_move,    c_cairo_move_to,                       "%a0", "%d0", "%d1")
LVO_FN3(_cr_line,    c_cairo_line_to,                       "%a0", "%d0", "%d1")
LVO_FN5(_cr_rect,    c_cairo_rectangle,                     "%a0", "%d0", "%d1", "%d2", "%d3")
LVO_FN6(_cr_arc,     c_cairo_arc,                           "%a0", "%d0", "%d1", "%d2", "%d3", "%d4")
LVO_FN1(_cr_fill,    c_cairo_fill,                          "%a0")
LVO_FN1(_cr_stroke,  c_cairo_stroke,                        "%a0")
LVO_FN1(_cr_paint,   c_cairo_paint,                         "%a0")
LVO_FN0(_cr_ver,     c_cairo_version)
LVO_FN0(_cr_vstr,    c_cairo_version_string)

static const ULONG g_cr_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_cr_open_entry, (ULONG)_cr_close_entry, (ULONG)_cr_expunge_entry, (ULONG)_cr_extfunc_entry,
    (ULONG)_cr_isurf,  /* -30 */  (ULONG)_cr_isurfd, /* -36 */
    (ULONG)_cr_sdest,  /* -42 */  (ULONG)_cr_sdata,  /* -48 */
    (ULONG)_cr_sw,     /* -54 */  (ULONG)_cr_sh,     /* -60 */
    (ULONG)_cr_sstr,   /* -66 */  (ULONG)_cr_create, /* -72 */
    (ULONG)_cr_dest,   /* -78 */  (ULONG)_cr_rgba,   /* -84 */
    (ULONG)_cr_lw,     /* -90 */  (ULONG)_cr_move,   /* -96 */
    (ULONG)_cr_line,   /* -102 */ (ULONG)_cr_rect,   /* -108 */
    (ULONG)_cr_arc,    /* -114 */ (ULONG)_cr_fill,   /* -120 */
    (ULONG)_cr_stroke, /* -126 */ (ULONG)_cr_paint,  /* -132 */
    (ULONG)_cr_ver,    /* -138 */ (ULONG)_cr_vstr,   /* -144 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(cr, "cairo.library", "cairo 1.18 (Clean-Room)", 1)
