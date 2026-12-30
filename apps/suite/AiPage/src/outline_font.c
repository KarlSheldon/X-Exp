#include "fw.h"
#include "font_data.h"
#include "outline_font.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __AMIGA__
#include <proto/exec.h>
#include <proto/bullet.h>
#include <proto/diskfont.h>
#include <proto/graphics.h>
#include <diskfont/diskfont.h>
#include <diskfont/diskfonttag.h>
#include <diskfont/glyph.h>
#include <graphics/text.h>
#include <utility/tagitem.h>
#endif

/* Clean-room outline & Workbench bitmap font engine supporting:
 *   1. TrueType (.ttf / .ttc, SFNT 0x00010000 / 'true' / 'ttcf', simple + compound glyf)
 *   2. OpenType CFF (.otf, SFNT 'OTTO', Type 2 CharString stack interpreter)
 *   3. Compugraphic Intellifont (.otag + CGIF v1 / CGI2 v2 .type files)
 *   4. Native AmigaOS bullet.library v39+ bridge for classic FAIS Intellifont files
 *   5. Amiga Intuition / Workbench bitmap fonts (.font + Hunk DiskFontHeader + diskfont.library)
 *
 * Pure C99 integer / fixed-point math (zero transcendental FPU instructions).
 */

/* ==================== 24.8 Fixed-Point 4x4 AA Scanline Rasterizer ==================== */
typedef struct aa_edge {
    int32_t x0, y0, x1, y1;
} aa_edge_t;

typedef struct aa_canvas {
    aa_edge_t *edges;
    int count;
    int cap;
    int32_t cur_x, cur_y;
    int32_t start_x, start_y;
    int has_start;
} aa_canvas_t;

static void aa_init(aa_canvas_t *cv)
{
    memset(cv, 0, sizeof(*cv));
}

static void aa_free(aa_canvas_t *cv)
{
    free(cv->edges);
    memset(cv, 0, sizeof(*cv));
}

static void aa_push_edge(aa_canvas_t *cv, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    if (y0 == y1) return;
    if (cv->count >= cv->cap) {
        int ncap = cv->cap ? cv->cap * 2 : 128;
        aa_edge_t *ne = (aa_edge_t *)realloc(cv->edges, (size_t)ncap * sizeof(aa_edge_t));
        if (!ne) return;
        cv->edges = ne;
        cv->cap = ncap;
    }
    cv->edges[cv->count].x0 = x0;
    cv->edges[cv->count].y0 = y0;
    cv->edges[cv->count].x1 = x1;
    cv->edges[cv->count].y1 = y1;
    cv->count++;
}

static void aa_close(aa_canvas_t *cv)
{
    if (!cv->has_start) return;
    if (cv->cur_x != cv->start_x || cv->cur_y != cv->start_y) {
        aa_push_edge(cv, cv->cur_x, cv->cur_y, cv->start_x, cv->start_y);
    }
    cv->has_start = 0;
}

static void aa_moveto(aa_canvas_t *cv, int32_t x, int32_t y)
{
    if (cv->has_start) aa_close(cv);
    cv->cur_x = cv->start_x = x;
    cv->cur_y = cv->start_y = y;
    cv->has_start = 1;
}

static void aa_lineto(aa_canvas_t *cv, int32_t x, int32_t y)
{
    if (!cv->has_start) { aa_moveto(cv, x, y); return; }
    aa_push_edge(cv, cv->cur_x, cv->cur_y, x, y);
    cv->cur_x = x;
    cv->cur_y = y;
}

static void aa_quadto(aa_canvas_t *cv, int32_t cx, int32_t cy, int32_t ex, int32_t ey, int depth)
{
    int32_t x0 = cv->cur_x, y0 = cv->cur_y;
    int32_t mx = (x0 + 2 * cx + ex) >> 2;
    int32_t my = (y0 + 2 * cy + ey) >> 2;
    int32_t lx = (x0 + ex) >> 1;
    int32_t ly = (y0 + ey) >> 1;
    int32_t dx = mx - lx;
    int32_t dy = my - ly;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    if (depth >= 5 || (dx + dy) <= 64) {
        aa_lineto(cv, ex, ey);
        return;
    }
    {
        int32_t x01 = (x0 + cx) >> 1, y01 = (y0 + cy) >> 1;
        int32_t x12 = (cx + ex) >> 1, y12 = (cy + ey) >> 1;
        int32_t x012 = (x01 + x12) >> 1, y012 = (y01 + y12) >> 1;
        aa_quadto(cv, x01, y01, x012, y012, depth + 1);
        aa_quadto(cv, x12, y12, ex, ey, depth + 1);
    }
}

static void aa_cubicto(aa_canvas_t *cv, int32_t c1x, int32_t c1y,
                       int32_t c2x, int32_t c2y, int32_t ex, int32_t ey, int depth)
{
    int32_t x0 = cv->cur_x, y0 = cv->cur_y;
    int32_t ux = 3 * c1x - 2 * x0 - ex;
    int32_t uy = 3 * c1y - 2 * y0 - ey;
    int32_t vx = 3 * c2x - x0 - 2 * ex;
    int32_t vy = 3 * c2y - y0 - 2 * ey;
    int32_t mx, my;
    if (ux < 0) ux = -ux;
    if (uy < 0) uy = -uy;
    if (vx < 0) vx = -vx;
    if (vy < 0) vy = -vy;
    mx = ux > vx ? ux : vx;
    my = uy > vy ? uy : vy;
    if (depth >= 6 || (mx + my) <= 192) {
        aa_lineto(cv, ex, ey);
        return;
    }
    {
        int32_t x01 = (x0 + c1x) >> 1, y01 = (y0 + c1y) >> 1;
        int32_t x12 = (c1x + c2x) >> 1, y12 = (c1y + c2y) >> 1;
        int32_t x23 = (c2x + ex) >> 1, y23 = (c2y + ey) >> 1;
        int32_t x012 = (x01 + x12) >> 1, y012 = (y01 + y12) >> 1;
        int32_t x123 = (x12 + x23) >> 1, y123 = (y12 + y23) >> 1;
        int32_t x0123 = (x012 + x123) >> 1, y0123 = (y012 + y123) >> 1;
        aa_cubicto(cv, x01, y01, x012, y012, x0123, y0123, depth + 1);
        aa_cubicto(cv, x123, y123, x23, y23, ex, ey, depth + 1);
    }
}

typedef struct xing_t {
    int32_t x;
    int     dir;
} xing_t;

typedef struct gcache_slot {
    int      used;
    uint32_t cp;
    uint16_t px;
    uint8_t  style;
    uint8_t  width_pct;
    uint8_t  oblique_pct;
    uint32_t last_tick;
    int      left, top, width, height, advance_x;
    uint8_t *alpha;
} gcache_slot_t;

#define FW_GCACHE_SLOTS 128

typedef struct gcache_t {
    gcache_slot_t slots[FW_GCACHE_SLOTS];
    uint32_t      tick;
} gcache_t;

static void gc_clear(gcache_t *gc)
{
    int i;
    for (i = 0; i < FW_GCACHE_SLOTS; i++) {
        free(gc->slots[i].alpha);
    }
    memset(gc, 0, sizeof(*gc));
}

static gcache_slot_t *gc_find(gcache_t *gc, uint32_t cp, uint16_t px, uint8_t style,
                              uint8_t wp, uint8_t ob)
{
    int i;
    for (i = 0; i < FW_GCACHE_SLOTS; i++) {
        gcache_slot_t *s = &gc->slots[i];
        if (s->used && s->cp == cp && s->px == px && s->style == style &&
            s->width_pct == wp && s->oblique_pct == ob) {
            s->last_tick = ++gc->tick;
            return s;
        }
    }
    return NULL;
}

static gcache_slot_t *gc_alloc(gcache_t *gc, uint32_t cp, uint16_t px, uint8_t style,
                               uint8_t wp, uint8_t ob)
{
    int i, victim = 0;
    uint32_t oldest = 0xFFFFFFFFU;
    for (i = 0; i < FW_GCACHE_SLOTS; i++) {
        if (!gc->slots[i].used) { victim = i; break; }
        if (gc->slots[i].last_tick < oldest) { oldest = gc->slots[i].last_tick; victim = i; }
    }
    free(gc->slots[victim].alpha);
    memset(&gc->slots[victim], 0, sizeof(gcache_slot_t));
    gc->slots[victim].used = 1;
    gc->slots[victim].cp = cp;
    gc->slots[victim].px = px;
    gc->slots[victim].style = style;
    gc->slots[victim].width_pct = wp;
    gc->slots[victim].oblique_pct = ob;
    gc->slots[victim].last_tick = ++gc->tick;
    return &gc->slots[victim];
}

static int aa_rasterize(const aa_canvas_t *cv, int32_t adv_px, int px_hint,
                        uint8_t style, gcache_slot_t *out)
{
    int smear = 0;
    int32_t minx = 0x7FFFFFFF, maxx = -0x7FFFFFFF;
    int32_t miny = 0x7FFFFFFF, maxy = -0x7FFFFFFF;
    int px0, py0, px1, py1, w, h, i, row, sy, col;
    uint8_t *alpha;
    int16_t cov_stk[256];
    int16_t *cov;
    static const int sub_y[4] = { 32, 96, 160, 224 };
    xing_t xings[256];

    if (style & FW_STYLE_BOLD) {
        smear = (px_hint >= 22) ? (px_hint / 15) : 1;
        if (smear < 1) smear = 1;
        if (smear > 3) smear = 3;
    }
    out->left = 0; out->top = 0; out->width = 0; out->height = 0;
    out->advance_x = (int)(adv_px + smear);
    free(out->alpha);
    out->alpha = NULL;
    if (!cv || cv->count == 0) return 1;

    for (i = 0; i < cv->count; i++) {
        const aa_edge_t *e = &cv->edges[i];
        if (e->x0 < minx) minx = e->x0;
        if (e->x0 > maxx) maxx = e->x0;
        if (e->x1 < minx) minx = e->x1;
        if (e->x1 > maxx) maxx = e->x1;
        if (e->y0 < miny) miny = e->y0;
        if (e->y0 > maxy) maxy = e->y0;
        if (e->y1 < miny) miny = e->y1;
        if (e->y1 > maxy) maxy = e->y1;
    }
    px0 = (int)(minx >> 8) - 1;
    py0 = (int)(miny >> 8) - 1;
    px1 = (int)((maxx + 255) >> 8) + 1 + smear;
    py1 = (int)((maxy + 255) >> 8) + 1;
    w = px1 - px0;
    h = py1 - py0;
    if (w <= 0 || h <= 0 || w > 384 || h > 384) return 1;

    alpha = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
    if (!alpha) return 0;
    cov = (w <= 256) ? cov_stk : (int16_t *)malloc((size_t)w * sizeof(int16_t));
    if (!cov) { free(alpha); return 0; }

    for (row = 0; row < h; row++) {
        int32_t base_y = (int32_t)(py0 + row) << 8;
        uint8_t *dst = alpha + (size_t)row * (size_t)w;
        memset(cov, 0, (size_t)w * sizeof(int16_t));
        for (sy = 0; sy < 4; sy++) {
            int32_t y = base_y + sub_y[sy];
            int nx = 0, a, b, wind = 0;
            for (i = 0; i < cv->count && nx < 256; i++) {
                const aa_edge_t *e = &cv->edges[i];
                int32_t y0 = e->y0, y1 = e->y1, x0 = e->x0, x1 = e->x1;
                int dir = 1;
                if (y0 > y1) {
                    int32_t t;
                    t = y0; y0 = y1; y1 = t;
                    t = x0; x0 = x1; x1 = t;
                    dir = -1;
                }
                if (y < y0 || y >= y1) continue;
                xings[nx].x = x0 + (int32_t)(((int64_t)(x1 - x0) * (int64_t)(y - y0)) / (int64_t)(y1 - y0));
                xings[nx].dir = dir;
                nx++;
            }
            for (a = 1; a < nx; a++) {
                xing_t k = xings[a];
                b = a - 1;
                while (b >= 0 && xings[b].x > k.x) { xings[b + 1] = xings[b]; b--; }
                xings[b + 1] = k;
            }
            for (a = 0; a + 1 < nx; a++) {
                wind += xings[a].dir;
                if (wind != 0) {
                    int32_t sx0 = (xings[a].x - ((int32_t)px0 << 8) + 32) >> 6;
                    int32_t sx1 = (xings[a + 1].x - ((int32_t)px0 << 8) + 32) >> 6;
                    int32_t sx;
                    if (sx0 < 0) sx0 = 0;
                    if (sx1 > w * 4) sx1 = w * 4;
                    for (sx = sx0; sx < sx1; sx++) cov[sx >> 2] += 16;
                }
            }
        }
        for (col = 0; col < w; col++) {
            int v = cov[col];
            if (v > 255) v = 255;
            dst[col] = (uint8_t)v;
        }
        if (smear > 0) {
            for (col = w - 1; col >= 1; col--) {
                uint8_t mx = dst[col];
                int s;
                for (s = 1; s <= smear && col - s >= 0; s++) {
                    if (dst[col - s] > mx) mx = dst[col - s];
                }
                dst[col] = mx;
            }
        }
    }
    if (cov != cov_stk) free(cov);

    out->left = px0;
    out->top = -py0;
    out->width = w;
    out->height = h;
    out->alpha = alpha;
    return 1;
}

/* ==================== Common SFNT & CFF Structures ==================== */
typedef struct sfnt_tbl {
    uint32_t off;
    uint32_t len;
} sfnt_tbl_t;

typedef struct cff_index {
    const uint8_t *base;
    uint32_t len;
    uint32_t count;
    uint8_t  off_size;
    uint32_t data_off;
} cff_index_t;

typedef struct cff_fd {
    cff_index_t lsubrs;
    int32_t def_w;
    int32_t nom_w;
} cff_fd_t;

#define CFF_MAX_FDS 16

#define FW_AMIGA_MAX_STRIKES 8

typedef struct fw_amiga_strike {
    uint16_t       ysize;
    uint16_t       xsize;
    uint16_t       baseline;
    uint16_t       bold_smear;
    uint16_t       modulo;
    uint8_t        lo_char;
    uint8_t        hi_char;
    uint8_t        flags;
    uint8_t        style;
    uint8_t       *hunk_data;
    size_t         hunk_len;
    const uint8_t *char_data;
    const uint8_t *char_loc;
    const uint8_t *char_space;
    const uint8_t *char_kern;
#ifdef __AMIGA__
    void          *os_textfont;
    int            os_borrowed;
#endif
} fw_amiga_strike_t;

typedef struct fw_font_face {
    int      used;
    int      kind;
    char     name[48];
    char     path[256];
    uint8_t *raw;
    size_t   len;
    uint16_t upem;
    int16_t  ascender;
    int16_t  descender;
    uint16_t num_glyphs;
    uint16_t num_hmetrics;
    uint16_t loca_fmt;
    uint8_t  is_fixed;
    /* SFNT tables */
    sfnt_tbl_t cmap, hmtx, loca, glyf, kern, cff, name_tbl, post;
    /* CFF tables */
    cff_index_t cff_cs, cff_gsubrs, cff_lsubrs;
    int32_t  cff_def_w, cff_nom_w;
    int      cff_is_cid;
    uint32_t cff_fdselect_off;
    cff_fd_t cff_fds[CFF_MAX_FDS];
    int      cff_fd_count;
    /* Intellifont CGIF / CGI2 */
    uint16_t if_hdr_sz;
    uint32_t if_kern_off;
    uint16_t if_nkern;
    uint16_t if_flags;
    /* Amiga Intuition / Workbench bitmap strikes */
    fw_amiga_strike_t wb_strikes[FW_AMIGA_MAX_STRIKES];
    int      wb_strike_count;
    /* Native Amiga bullet.library handle */
#ifdef __AMIGA__
    void    *bullet_ge;
    uint8_t *bullet_otag_raw;
    char     bullet_otag_path[256];
#endif
    gcache_t *cache;
} fw_font_face_t;

static fw_font_face_t g_faces[FW_MAX_FONTS];
static int g_face_count = 0;
static int g_fonts_inited = 0;

#ifdef __AMIGA__
extern struct GfxBase *GfxBase;
struct Library *BulletBase = NULL;
struct Library *DiskfontBase = NULL;
static struct GfxBase *s_own_gfx_base = NULL;

static struct GfxBase *ensure_gfx_base(void)
{
    if (GfxBase) return GfxBase;
    if (!s_own_gfx_base) {
        s_own_gfx_base = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 36);
        if (s_own_gfx_base) GfxBase = s_own_gfx_base;
    }
    return GfxBase;
}
#endif

static int16_t read_bes16(const uint8_t *p)
{
    return (int16_t)fw_read_be16(p);
}

static uint32_t sfnt_find_table(const uint8_t *data, size_t len, uint32_t dir_off,
                                const char *tag4, sfnt_tbl_t *out)
{
    uint16_t ntables, i;
    if (!data || (size_t)dir_off + 12 > len) return 0;
    ntables = fw_read_be16(data + dir_off + 4);
    for (i = 0; i < ntables; i++) {
        size_t rec = (size_t)dir_off + 12 + (size_t)i * 16;
        if (rec + 16 > len) break;
        if (memcmp(data + rec, tag4, 4) == 0) {
            uint32_t off = fw_read_be32(data + rec + 8);
            uint32_t tlen = fw_read_be32(data + rec + 12);
            if ((size_t)off <= len && (size_t)tlen <= len - off) {
                out->off = off;
                out->len = tlen;
                return 1;
            }
        }
    }
    return 0;
}

static uint16_t sfnt_cmap_lookup(const uint8_t *cmap, uint32_t clen, uint32_t cp)
{
    uint16_t nsub, i;
    uint32_t sub12 = 0, sub4 = 0, sub6 = 0, sub0 = 0;
    if (!cmap || clen < 4) return 0;
    nsub = fw_read_be16(cmap + 2);
    for (i = 0; i < nsub; i++) {
        uint32_t r = 4U + (uint32_t)i * 8U;
        uint16_t pid, eid, fmt;
        uint32_t soff;
        if (r + 8U > clen) break;
        pid = fw_read_be16(cmap + r);
        eid = fw_read_be16(cmap + r + 2);
        soff = fw_read_be32(cmap + r + 4);
        if (soff + 4 > clen) continue;
        fmt = fw_read_be16(cmap + soff);
        if (fmt == 12 && (pid == 3 || pid == 0)) sub12 = soff;
        else if (fmt == 4 && pid == 3 && (eid == 1 || eid == 10)) sub4 = soff;
        else if (fmt == 4 && pid == 0 && !sub4) sub4 = soff;
        else if (fmt == 6 && !sub6) sub6 = soff;
        else if (fmt == 0 && !sub0) sub0 = soff;
    }
    if (sub12 && sub12 + 16 <= clen) {
        uint32_t ng = fw_read_be32(cmap + sub12 + 12);
        int lo = 0, hi = (int)ng - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            uint32_t g = sub12 + 16U + (uint32_t)mid * 12U;
            uint32_t sc, ec, sg;
            if (g + 12 > clen) break;
            sc = fw_read_be32(cmap + g);
            ec = fw_read_be32(cmap + g + 4);
            sg = fw_read_be32(cmap + g + 8);
            if (cp < sc) hi = mid - 1;
            else if (cp > ec) lo = mid + 1;
            else return (uint16_t)(sg + (cp - sc));
        }
    }
    if (sub4 && sub4 + 14 <= clen && cp <= 0xFFFFU) {
        const uint8_t *t = cmap + sub4;
        uint32_t tlen = fw_read_be16(t + 2);
        uint16_t segCount;
        uint32_t endC, startC, idDelta, idRange;
        int lo, hi;
        if (sub4 + tlen > clen) tlen = clen - sub4;
        segCount = (uint16_t)(fw_read_be16(t + 6) >> 1);
        endC = 14;
        startC = endC + (uint32_t)segCount * 2U + 2U;
        idDelta = startC + (uint32_t)segCount * 2U;
        idRange = idDelta + (uint32_t)segCount * 2U;
        if (idRange + (uint32_t)segCount * 2U <= tlen) {
            lo = 0; hi = (int)segCount - 1;
            while (lo <= hi) {
                int mid = (lo + hi) >> 1;
                uint16_t ec = fw_read_be16(t + endC + (uint32_t)mid * 2U);
                uint16_t sc, ro, gid;
                int16_t delta;
                if (cp > ec) { lo = mid + 1; continue; }
                sc = fw_read_be16(t + startC + (uint32_t)mid * 2U);
                if (cp < sc) { hi = mid - 1; continue; }
                delta = read_bes16(t + idDelta + (uint32_t)mid * 2U);
                ro = fw_read_be16(t + idRange + (uint32_t)mid * 2U);
                if (ro == 0) return (uint16_t)(cp + (uint32_t)delta);
                if (idRange + (uint32_t)mid * 2U + ro + (cp - sc) * 2U + 2U <= tlen) {
                    gid = fw_read_be16(t + idRange + (uint32_t)mid * 2U + ro + (cp - sc) * 2U);
                    if (gid != 0) return (uint16_t)(gid + (uint32_t)delta);
                }
                return 0;
            }
        }
    }
    if (sub6 && sub6 + 10 <= clen && cp <= 0xFFFFU) {
        uint16_t first = fw_read_be16(cmap + sub6 + 6);
        uint16_t cnt = fw_read_be16(cmap + sub6 + 8);
        if (cp >= first && (cp - first) < cnt) {
            uint32_t pos = sub6 + 10U + (cp - first) * 2U;
            if (pos + 2 <= clen) return fw_read_be16(cmap + pos);
        }
    }
    if (sub0 && sub0 + 262 <= clen && cp < 256) {
        return cmap[sub0 + 6 + cp];
    }
    return 0;
}

static int32_t sfnt_hmtx_adv(const fw_font_face_t *f, uint16_t gid)
{
    uint32_t off;
    if (!f->hmtx.len || f->num_hmetrics == 0) return f->upem / 2;
    if (gid >= f->num_hmetrics) gid = (uint16_t)(f->num_hmetrics - 1);
    off = (uint32_t)gid * 4U;
    if (off + 2 > f->hmtx.len) return f->upem / 2;
    return (int32_t)fw_read_be16(f->raw + f->hmtx.off + off);
}

static int32_t sfnt_kern_pair(const fw_font_face_t *f, uint16_t lg, uint16_t rg)
{
    uint32_t off, klen, i;
    uint16_t ntables;
    if (!f->kern.len || f->kern.len < 4) return 0;
    klen = f->kern.len;
    ntables = fw_read_be16(f->raw + f->kern.off + 2);
    off = 4;
    for (i = 0; i < ntables && off + 6 <= klen; i++) {
        const uint8_t *st = f->raw + f->kern.off + off;
        uint16_t slen = fw_read_be16(st + 2);
        uint16_t cov = fw_read_be16(st + 4);
        if (slen < 6 || off + slen > klen) break;
        if ((cov >> 8) == 0 && (cov & 1) && slen >= 14) {
            uint16_t npairs = fw_read_be16(st + 6);
            uint32_t key = ((uint32_t)lg << 16) | (uint32_t)rg;
            int lo = 0, hi = (int)npairs - 1;
            while (lo <= hi) {
                int mid = (lo + hi) >> 1;
                uint32_t po = 14U + (uint32_t)mid * 6U;
                uint32_t ek;
                if (po + 6 > slen) break;
                ek = fw_read_be32(st + po);
                if (ek == key) return (int32_t)read_bes16(st + po + 4);
                if (ek < key) lo = mid + 1;
                else hi = mid - 1;
            }
        }
        off += slen;
    }
    return 0;
}

static void sfnt_read_name(const uint8_t *nt, uint32_t nlen, uint16_t target_id, char *out, size_t cap)
{
    uint16_t count, str_off, i;
    if (!nt || nlen < 6 || !cap) return;
    count = fw_read_be16(nt + 2);
    str_off = fw_read_be16(nt + 4);
    for (i = 0; i < count; i++) {
        uint32_t r = 6U + (uint32_t)i * 12U;
        uint16_t pid, nid, slen, soff;
        if (r + 12 > nlen) break;
        pid = fw_read_be16(nt + r);
        nid = fw_read_be16(nt + r + 6);
        slen = fw_read_be16(nt + r + 8);
        soff = fw_read_be16(nt + r + 10);
        if (nid != target_id || (uint32_t)str_off + soff + slen > nlen) continue;
        if (pid == 3 && slen >= 2) {
            size_t o = 0;
            uint32_t p;
            for (p = 0; p + 1 < slen && o + 1 < cap; p += 2) {
                uint16_t wc = fw_read_be16(nt + str_off + soff + p);
                out[o++] = (wc >= 32 && wc < 127) ? (char)wc : ' ';
            }
            out[o] = '\0';
            if (o > 0) return;
        } else if (pid == 1 && slen >= 1) {
            size_t o = 0;
            uint32_t p;
            for (p = 0; p < slen && o + 1 < cap; p++) {
                uint8_t ch = nt[str_off + soff + p];
                out[o++] = (ch >= 32 && ch < 127) ? (char)ch : ' ';
            }
            out[o] = '\0';
            if (o > 0) return;
        }
    }
}

/* ==================== TrueType glyf Outline Decoder ==================== */
static int ttf_glyph_span(const fw_font_face_t *f, uint16_t gid, uint32_t *out_off, uint32_t *out_len)
{
    uint32_t a, b;
    if (!f->loca.len || !f->glyf.len || gid >= f->num_glyphs) return 0;
    if (f->loca_fmt == 0) {
        if ((uint32_t)(gid + 2) * 2U > f->loca.len) return 0;
        a = (uint32_t)fw_read_be16(f->raw + f->loca.off + (uint32_t)gid * 2U) * 2U;
        b = (uint32_t)fw_read_be16(f->raw + f->loca.off + (uint32_t)(gid + 1) * 2U) * 2U;
    } else {
        if ((uint32_t)(gid + 2) * 4U > f->loca.len) return 0;
        a = fw_read_be32(f->raw + f->loca.off + (uint32_t)gid * 4U);
        b = fw_read_be32(f->raw + f->loca.off + (uint32_t)(gid + 1) * 4U);
    }
    if (b <= a || b > f->glyf.len) return 0;
    *out_off = f->glyf.off + a;
    *out_len = b - a;
    return 1;
}

typedef struct ttf_xform {
    int32_t m00, m01, m10, m11; /* 16.16 fixed */
    int32_t tx, ty;             /* font units */
} ttf_xform_t;

static void ttf_emit_pt(const fw_font_face_t *f, int32_t x, int32_t y,
                        const ttf_xform_t *xf, int px, int xmul4, int32_t shear,
                        int32_t *ox, int32_t *oy)
{
    int32_t rx = (int32_t)(((int64_t)x * xf->m00 + (int64_t)y * xf->m01) >> 16) + xf->tx;
    int32_t ry = (int32_t)(((int64_t)x * xf->m10 + (int64_t)y * xf->m11) >> 16) + xf->ty;
    int32_t sx = (int32_t)(((int64_t)rx * 64 * xmul4 * px) / (int64_t)f->upem);
    int32_t sy = (int32_t)(-((int64_t)ry * 256 * px) / (int64_t)f->upem);
    if (shear) sx += (int32_t)(((int64_t)ry * shear * px) / (int64_t)f->upem);
    *ox = sx;
    *oy = sy;
}

static void ttf_emit_glyph(const fw_font_face_t *f, uint16_t gid, const ttf_xform_t *xf,
                           int px, int xmul4, int32_t shear, aa_canvas_t *cv, int depth)
{
    uint32_t goff, glen;
    const uint8_t *g;
    int16_t ncont;
    if (depth > 4) return;
    if (!ttf_glyph_span(f, gid, &goff, &glen) || glen < 10) return;
    g = f->raw + goff;
    ncont = read_bes16(g);

    if (ncont >= 0) {
        uint16_t npts, ins_len;
        uint32_t p;
        uint8_t flags[512];
        int32_t xs[512], ys[512];
        int i = 0, c, start = 0;
        if (ncont == 0 || 10 + (uint32_t)ncont * 2U + 2U > glen) return;
        npts = (uint16_t)(fw_read_be16(g + 10 + (uint32_t)(ncont - 1) * 2U) + 1);
        if (npts > 512) return;
        ins_len = fw_read_be16(g + 10 + (uint32_t)ncont * 2U);
        p = 10U + (uint32_t)ncont * 2U + 2U + ins_len;
        while (i < npts && p < glen) {
            uint8_t fl = g[p++];
            flags[i++] = fl;
            if (fl & 8) {
                uint8_t rep = (p < glen) ? g[p++] : 0;
                while (rep-- > 0 && i < npts) flags[i++] = fl;
            }
        }
        if (i < npts) return;
        {
            int32_t cur = 0;
            for (i = 0; i < npts; i++) {
                uint8_t fl = flags[i];
                if (fl & 2) {
                    int32_t d = (p < glen) ? (int32_t)g[p++] : 0;
                    cur += (fl & 16) ? d : -d;
                } else if (!(fl & 16)) {
                    if (p + 2 <= glen) cur += (int32_t)read_bes16(g + p);
                    p += 2;
                }
                xs[i] = cur;
            }
            cur = 0;
            for (i = 0; i < npts; i++) {
                uint8_t fl = flags[i];
                if (fl & 4) {
                    int32_t d = (p < glen) ? (int32_t)g[p++] : 0;
                    cur += (fl & 32) ? d : -d;
                } else if (!(fl & 32)) {
                    if (p + 2 <= glen) cur += (int32_t)read_bes16(g + p);
                    p += 2;
                }
                ys[i] = cur;
            }
        }
        for (c = 0; c < ncont; c++) {
            int end = (int)fw_read_be16(g + 10 + (uint32_t)c * 2U);
            int cnt = end - start + 1;
            int idx, prev_on = 1;
            int32_t start_x = 0, start_y = 0, cx = 0, cy = 0;
            if (end >= npts || cnt < 2) { start = end + 1; continue; }
            {
                int32_t x0, y0, xlast, ylast;
                ttf_emit_pt(f, xs[start], ys[start], xf, px, xmul4, shear, &x0, &y0);
                if (flags[start] & 1) {
                    start_x = x0; start_y = y0;
                    aa_moveto(cv, start_x, start_y);
                    idx = start + 1;
                } else {
                    ttf_emit_pt(f, xs[end], ys[end], xf, px, xmul4, shear, &xlast, &ylast);
                    if (flags[end] & 1) {
                        start_x = xlast; start_y = ylast;
                    } else {
                        start_x = (x0 + xlast) >> 1;
                        start_y = (y0 + ylast) >> 1;
                    }
                    aa_moveto(cv, start_x, start_y);
                    idx = start;
                }
                for (; idx <= end; idx++) {
                    int32_t px_i, py_i;
                    ttf_emit_pt(f, xs[idx], ys[idx], xf, px, xmul4, shear, &px_i, &py_i);
                    if (flags[idx] & 1) {
                        if (prev_on) aa_lineto(cv, px_i, py_i);
                        else aa_quadto(cv, cx, cy, px_i, py_i, 0);
                        prev_on = 1;
                    } else {
                        if (!prev_on) {
                            aa_quadto(cv, cx, cy, (cx + px_i) >> 1, (cy + py_i) >> 1, 0);
                        }
                        cx = px_i; cy = py_i;
                        prev_on = 0;
                    }
                }
                if (!prev_on) aa_quadto(cv, cx, cy, start_x, start_y, 0);
                aa_close(cv);
            }
            start = end + 1;
        }
    } else {
        /* Compound glyph */
        uint32_t p = 10;
        uint16_t fl;
        do {
            uint16_t cgid;
            int32_t arg1 = 0, arg2 = 0;
            ttf_xform_t sub;
            if (p + 4 > glen) break;
            fl = fw_read_be16(g + p); p += 2;
            cgid = fw_read_be16(g + p); p += 2;
            if (fl & 1) {
                if (p + 4 > glen) break;
                arg1 = (int32_t)read_bes16(g + p);
                arg2 = (int32_t)read_bes16(g + p + 2);
                p += 4;
            } else {
                if (p + 2 > glen) break;
                arg1 = (int32_t)(int8_t)g[p];
                arg2 = (int32_t)(int8_t)g[p + 1];
                p += 2;
            }
            sub.m00 = 65536; sub.m01 = 0; sub.m10 = 0; sub.m11 = 65536;
            sub.tx = (fl & 2) ? arg1 : 0;
            sub.ty = (fl & 2) ? arg2 : 0;
            if (fl & 8) {
                int32_t sc = (p + 2 <= glen) ? (int32_t)read_bes16(g + p) * 4 : 65536;
                p += 2;
                sub.m00 = sub.m11 = sc;
            } else if (fl & 64) {
                if (p + 4 > glen) break;
                sub.m00 = (int32_t)read_bes16(g + p) * 4;
                sub.m11 = (int32_t)read_bes16(g + p + 2) * 4;
                p += 4;
            } else if (fl & 128) {
                if (p + 8 > glen) break;
                sub.m00 = (int32_t)read_bes16(g + p) * 4;
                sub.m01 = (int32_t)read_bes16(g + p + 2) * 4;
                sub.m10 = (int32_t)read_bes16(g + p + 4) * 4;
                sub.m11 = (int32_t)read_bes16(g + p + 6) * 4;
                p += 8;
            }
            /* Compose with parent transform */
            {
                ttf_xform_t comp;
                comp.m00 = (int32_t)(((int64_t)xf->m00 * sub.m00 + (int64_t)xf->m01 * sub.m10) >> 16);
                comp.m01 = (int32_t)(((int64_t)xf->m00 * sub.m01 + (int64_t)xf->m01 * sub.m11) >> 16);
                comp.m10 = (int32_t)(((int64_t)xf->m10 * sub.m00 + (int64_t)xf->m11 * sub.m10) >> 16);
                comp.m11 = (int32_t)(((int64_t)xf->m10 * sub.m01 + (int64_t)xf->m11 * sub.m11) >> 16);
                comp.tx  = xf->tx + (int32_t)(((int64_t)xf->m00 * sub.tx + (int64_t)xf->m01 * sub.ty) >> 16);
                comp.ty  = xf->ty + (int32_t)(((int64_t)xf->m10 * sub.tx + (int64_t)xf->m11 * sub.ty) >> 16);
                ttf_emit_glyph(f, cgid, &comp, px, xmul4, shear, cv, depth + 1);
            }
        } while (fl & 32);
    }
}

/* ==================== OpenType CFF / Type 2 CharString Decoder ==================== */
static uint32_t cff_read_off(const uint8_t *p, uint8_t off_sz)
{
    uint32_t v = 0, i;
    for (i = 0; i < off_sz; i++) v = (v << 8) | p[i];
    return v;
}

static int cff_parse_index(const uint8_t *base, uint32_t len, uint32_t off,
                           cff_index_t *out, uint32_t *next_off)
{
    uint16_t cnt;
    uint8_t osz;
    uint32_t offs_pos, last_off;
    memset(out, 0, sizeof(*out));
    if (off + 2 > len) return 0;
    cnt = fw_read_be16(base + off);
    if (cnt == 0) {
        if (next_off) *next_off = off + 2;
        return 1;
    }
    if (off + 3 > len) return 0;
    osz = base[off + 2];
    if (osz < 1 || osz > 4) return 0;
    offs_pos = off + 3;
    if (offs_pos + (uint32_t)(cnt + 1) * osz > len) return 0;
    last_off = cff_read_off(base + offs_pos + (uint32_t)cnt * osz, osz);
    out->base = base;
    out->len = len;
    out->count = cnt;
    out->off_size = osz;
    out->data_off = offs_pos + (uint32_t)(cnt + 1) * osz - 1;
    if (next_off) *next_off = out->data_off + last_off;
    return 1;
}

static int cff_index_item(const cff_index_t *ix, uint32_t idx, const uint8_t **out_p, uint32_t *out_len)
{
    uint32_t o0, o1, opos;
    if (!ix->base || idx >= ix->count) return 0;
    opos = ix->data_off + 1 - (ix->count + 1) * ix->off_size;
    o0 = cff_read_off(ix->base + opos + idx * ix->off_size, ix->off_size);
    o1 = cff_read_off(ix->base + opos + (idx + 1) * ix->off_size, ix->off_size);
    if (o1 < o0 || ix->data_off + o1 > ix->len) return 0;
    *out_p = ix->base + ix->data_off + o0;
    *out_len = o1 - o0;
    return 1;
}

static int32_t cff_subr_bias(uint32_t count)
{
    if (count < 1240) return 107;
    if (count < 33900) return 1131;
    return 32768;
}

static void cff_skip_bcd(const uint8_t *d, uint32_t len, uint32_t *io_p)
{
    while (*io_p < len) {
        uint8_t b = d[(*io_p)++];
        if ((b & 0x0F) == 0x0F || (b >> 4) == 0x0F) break;
    }
}

static void cff_parse_dict(const uint8_t *d, uint32_t len,
                           void (*cb)(void *ctx, int op, const int32_t *args, int nargs),
                           void *ctx)
{
    int32_t args[48];
    int nargs = 0;
    uint32_t p = 0;
    while (p < len) {
        uint8_t b = d[p++];
        if (b <= 21) {
            int op = b;
            if (b == 12 && p < len) op = 1200 + d[p++];
            cb(ctx, op, args, nargs);
            nargs = 0;
        } else if (b == 28 && p + 2 <= len) {
            if (nargs < 48) args[nargs++] = (int32_t)read_bes16(d + p);
            p += 2;
        } else if (b == 29 && p + 4 <= len) {
            if (nargs < 48) args[nargs++] = fw_read_be32s(d + p);
            p += 4;
        } else if (b == 30) {
            cff_skip_bcd(d, len, &p);
            if (nargs < 48) args[nargs++] = 0;
        } else if (b >= 32 && b <= 246) {
            if (nargs < 48) args[nargs++] = (int32_t)b - 139;
        } else if (b >= 247 && b <= 250 && p < len) {
            if (nargs < 48) args[nargs++] = ((int32_t)b - 247) * 256 + (int32_t)d[p++] + 108;
        } else if (b >= 251 && b <= 254 && p < len) {
            if (nargs < 48) args[nargs++] = -((int32_t)b - 251) * 256 - (int32_t)d[p++] - 108;
        } else {
            break;
        }
    }
}

typedef struct cff_dict_ctx {
    uint32_t cs_off;
    uint32_t priv_sz;
    uint32_t priv_off;
    uint32_t fdarray_off;
    uint32_t fdselect_off;
    uint32_t subrs_off;
    int32_t  def_w;
    int32_t  nom_w;
} cff_dict_ctx_t;

static void top_dict_cb(void *ctx, int op, const int32_t *args, int nargs)
{
    cff_dict_ctx_t *dc = (cff_dict_ctx_t *)ctx;
    if (op == 17 && nargs >= 1) dc->cs_off = (uint32_t)args[0];
    else if (op == 18 && nargs >= 2) { dc->priv_sz = (uint32_t)args[0]; dc->priv_off = (uint32_t)args[1]; }
    else if (op == 1236 && nargs >= 1) dc->fdarray_off = (uint32_t)args[0];
    else if (op == 1237 && nargs >= 1) dc->fdselect_off = (uint32_t)args[0];
}

static void priv_dict_cb(void *ctx, int op, const int32_t *args, int nargs)
{
    cff_dict_ctx_t *dc = (cff_dict_ctx_t *)ctx;
    if (op == 19 && nargs >= 1) dc->subrs_off = (uint32_t)args[0];
    else if (op == 20 && nargs >= 1) dc->def_w = args[0];
    else if (op == 21 && nargs >= 1) dc->nom_w = args[0];
}

static int cff_fdselect_lookup(const fw_font_face_t *f, uint16_t gid)
{
    const uint8_t *base;
    uint32_t len, off;
    uint8_t fmt;
    if (!f->cff_is_cid || !f->cff_fdselect_off) return 0;
    base = f->raw + f->cff.off;
    len = f->cff.len;
    off = f->cff_fdselect_off;
    if (off >= len) return 0;
    fmt = base[off++];
    if (fmt == 0 && off + gid < len) return base[off + gid];
    if (fmt == 3 && off + 2 <= len) {
        uint16_t nr = fw_read_be16(base + off), i;
        off += 2;
        for (i = 0; i < nr && off + 5 <= len; i++) {
            uint16_t first = fw_read_be16(base + off);
            uint8_t fd = base[off + 2];
            uint16_t next = fw_read_be16(base + off + 3);
            if (gid >= first && gid < next) return fd;
            off += 3;
        }
    }
    return 0;
}

typedef struct t2_state {
    const fw_font_face_t *f;
    const cff_index_t    *lsubrs;
    aa_canvas_t          *cv;
    int      px;
    int      xmul4;
    int32_t  shear;
    int32_t  cx, cy;      /* 16.16 font units */
    int32_t  stk[64];     /* 16.16 fixed */
    int      sp;
    int      nstems;
    int      saw_width;
    int      done;
} t2_state_t;

static inline int32_t t2_sx(const t2_state_t *st, int32_t x16, int32_t y16)
{
    int64_t upem = (int64_t)(st->f->upem ? st->f->upem : 1000);
    int64_t sx = (((int64_t)x16 * 64 * st->xmul4 * st->px) / upem) >> 16;
    if (st->shear) sx += (((int64_t)y16 * st->shear * st->px) / upem) >> 16;
    return (int32_t)sx;
}

static inline int32_t t2_sy(const t2_state_t *st, int32_t y16)
{
    int64_t upem = (int64_t)(st->f->upem ? st->f->upem : 1000);
    return (int32_t)((-((int64_t)y16 * 256 * st->px) / upem) >> 16);
}

static void t2_rmove(t2_state_t *st, int32_t dx, int32_t dy)
{
    st->cx += dx; st->cy += dy;
    aa_moveto(st->cv, t2_sx(st, st->cx, st->cy), t2_sy(st, st->cy));
}

static void t2_rline(t2_state_t *st, int32_t dx, int32_t dy)
{
    st->cx += dx; st->cy += dy;
    aa_lineto(st->cv, t2_sx(st, st->cx, st->cy), t2_sy(st, st->cy));
}

static void t2_rrcurve(t2_state_t *st, int32_t dx1, int32_t dy1,
                       int32_t dx2, int32_t dy2, int32_t dx3, int32_t dy3)
{
    int32_t x1 = st->cx + dx1, y1 = st->cy + dy1;
    int32_t x2 = x1 + dx2, y2 = y1 + dy2;
    int32_t x3 = x2 + dx3, y3 = y2 + dy3;
    aa_cubicto(st->cv,
               t2_sx(st, x1, y1), t2_sy(st, y1),
               t2_sx(st, x2, y2), t2_sy(st, y2),
               t2_sx(st, x3, y3), t2_sy(st, y3), 0);
    st->cx = x3; st->cy = y3;
}

static void t2_exec(t2_state_t *st, const uint8_t *cs, uint32_t len, int depth)
{
    uint32_t p = 0;
    if (depth > 10 || st->done) return;
    while (p < len && !st->done) {
        uint8_t b = cs[p++];
        if (b >= 32 && b <= 246) {
            if (st->sp < 64) st->stk[st->sp++] = ((int32_t)b - 139) << 16;
        } else if (b >= 247 && b <= 250 && p < len) {
            if (st->sp < 64) st->stk[st->sp++] = (((int32_t)b - 247) * 256 + (int32_t)cs[p++] + 108) << 16;
        } else if (b >= 251 && b <= 254 && p < len) {
            if (st->sp < 64) st->stk[st->sp++] = (-((int32_t)b - 251) * 256 - (int32_t)cs[p++] - 108) << 16;
        } else if (b == 28 && p + 2 <= len) {
            if (st->sp < 64) st->stk[st->sp++] = (int32_t)read_bes16(cs + p) << 16;
            p += 2;
        } else if (b == 255 && p + 4 <= len) {
            if (st->sp < 64) st->stk[st->sp++] = fw_read_be32s(cs + p);
            p += 4;
        } else if (b == 1 || b == 3 || b == 18 || b == 23) {
            /* hstem/vstem/hstemhm/vstemhm */
            if (!st->saw_width && (st->sp & 1)) st->saw_width = 1;
            st->nstems += st->sp / 2;
            st->sp = 0;
        } else if (b == 19 || b == 20) {
            /* hintmask / cntrmask */
            if (st->sp > 0) {
                if (!st->saw_width && (st->sp & 1)) st->saw_width = 1;
                st->nstems += st->sp / 2;
                st->sp = 0;
            }
            p += (uint32_t)((st->nstems + 7) / 8);
        } else if (b == 21) {
            /* rmoveto */
            int i = (!st->saw_width && st->sp > 2) ? 1 : 0;
            st->saw_width = 1;
            if (st->sp - i >= 2) t2_rmove(st, st->stk[i], st->stk[i + 1]);
            st->sp = 0;
        } else if (b == 22) {
            /* hmoveto */
            int i = (!st->saw_width && st->sp > 1) ? 1 : 0;
            st->saw_width = 1;
            if (st->sp - i >= 1) t2_rmove(st, st->stk[i], 0);
            st->sp = 0;
        } else if (b == 4) {
            /* vmoveto */
            int i = (!st->saw_width && st->sp > 1) ? 1 : 0;
            st->saw_width = 1;
            if (st->sp - i >= 1) t2_rmove(st, 0, st->stk[i]);
            st->sp = 0;
        } else if (b == 5) {
            /* rlineto */
            int i;
            for (i = 0; i + 1 < st->sp; i += 2) t2_rline(st, st->stk[i], st->stk[i + 1]);
            st->sp = 0;
        } else if (b == 6 || b == 7) {
            /* hlineto / vlineto */
            int horiz = (b == 6), i;
            for (i = 0; i < st->sp; i++) {
                if (horiz) t2_rline(st, st->stk[i], 0);
                else t2_rline(st, 0, st->stk[i]);
                horiz = !horiz;
            }
            st->sp = 0;
        } else if (b == 8) {
            /* rrcurveto */
            int i;
            for (i = 0; i + 5 < st->sp; i += 6)
                t2_rrcurve(st, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], st->stk[i+4], st->stk[i+5]);
            st->sp = 0;
        } else if (b == 24) {
            /* rcurveline */
            int i = 0;
            while (i + 5 < st->sp - 2) {
                t2_rrcurve(st, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], st->stk[i+4], st->stk[i+5]);
                i += 6;
            }
            if (i + 1 < st->sp) t2_rline(st, st->stk[i], st->stk[i+1]);
            st->sp = 0;
        } else if (b == 25) {
            /* rlinecurve */
            int i = 0;
            while (i + 1 < st->sp - 6) {
                t2_rline(st, st->stk[i], st->stk[i+1]);
                i += 2;
            }
            if (i + 5 < st->sp)
                t2_rrcurve(st, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], st->stk[i+4], st->stk[i+5]);
            st->sp = 0;
        } else if (b == 26) {
            /* vvcurveto */
            int i = 0;
            int32_t dx1 = 0;
            if (st->sp & 1) dx1 = st->stk[i++];
            while (i + 3 < st->sp) {
                t2_rrcurve(st, dx1, st->stk[i], st->stk[i+1], st->stk[i+2], 0, st->stk[i+3]);
                dx1 = 0; i += 4;
            }
            st->sp = 0;
        } else if (b == 27) {
            /* hhcurveto */
            int i = 0;
            int32_t dy1 = 0;
            if (st->sp & 1) dy1 = st->stk[i++];
            while (i + 3 < st->sp) {
                t2_rrcurve(st, st->stk[i], dy1, st->stk[i+1], st->stk[i+2], st->stk[i+3], 0);
                dy1 = 0; i += 4;
            }
            st->sp = 0;
        } else if (b == 30 || b == 31) {
            /* vhcurveto / hvcurveto */
            int vert = (b == 30), i = 0;
            while (i + 3 < st->sp) {
                int last = (i + 5 == st->sp);
                int32_t extra = last ? st->stk[i + 4] : 0;
                if (vert) t2_rrcurve(st, 0, st->stk[i], st->stk[i+1], st->stk[i+2], st->stk[i+3], extra);
                else      t2_rrcurve(st, st->stk[i], 0, st->stk[i+1], st->stk[i+2], extra, st->stk[i+3]);
                i += last ? 5 : 4;
                vert = !vert;
            }
            st->sp = 0;
        } else if (b == 10 || b == 29) {
            /* callsubr / callgsubr */
            const cff_index_t *ix = (b == 10) ? st->lsubrs : &st->f->cff_gsubrs;
            if (st->sp > 0) {
                int32_t idx = (st->stk[--st->sp] >> 16) + cff_subr_bias(ix->count);
                const uint8_t *sp_buf = NULL;
                uint32_t sp_len = 0;
                if (idx >= 0 && cff_index_item(ix, (uint32_t)idx, &sp_buf, &sp_len)) {
                    t2_exec(st, sp_buf, sp_len, depth + 1);
                }
            }
        } else if (b == 11) {
            return;
        } else if (b == 14) {
            aa_close(st->cv);
            st->done = 1;
            return;
        } else if (b == 12 && p < len) {
            uint8_t op2 = cs[p++];
            if (op2 == 34 && st->sp >= 7) { /* hflex */
                t2_rrcurve(st, st->stk[0], 0, st->stk[1], st->stk[2], st->stk[3], 0);
                t2_rrcurve(st, st->stk[4], 0, st->stk[5], -st->stk[2], st->stk[6], 0);
                st->sp = 0;
            } else if (op2 == 35 && st->sp >= 12) { /* flex */
                t2_rrcurve(st, st->stk[0], st->stk[1], st->stk[2], st->stk[3], st->stk[4], st->stk[5]);
                t2_rrcurve(st, st->stk[6], st->stk[7], st->stk[8], st->stk[9], st->stk[10], st->stk[11]);
                st->sp = 0;
            } else if (op2 == 36 && st->sp >= 9) { /* hflex1 */
                int32_t dy = st->stk[1] + st->stk[3] + st->stk[7];
                t2_rrcurve(st, st->stk[0], st->stk[1], st->stk[2], st->stk[3], st->stk[4], 0);
                t2_rrcurve(st, st->stk[5], 0, st->stk[6], st->stk[7], st->stk[8], -dy);
                st->sp = 0;
            } else if (op2 == 37 && st->sp >= 11) { /* flex1 */
                int32_t dx = st->stk[0]+st->stk[2]+st->stk[4]+st->stk[6]+st->stk[8];
                int32_t dy = st->stk[1]+st->stk[3]+st->stk[5]+st->stk[7]+st->stk[9];
                int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
                t2_rrcurve(st, st->stk[0], st->stk[1], st->stk[2], st->stk[3], st->stk[4], st->stk[5]);
                if (adx > ady) t2_rrcurve(st, st->stk[6], st->stk[7], st->stk[8], st->stk[9], st->stk[10], -dy);
                else           t2_rrcurve(st, st->stk[6], st->stk[7], st->stk[8], st->stk[9], -dx, st->stk[10]);
                st->sp = 0;
            } else {
                st->sp = 0;
            }
        }
    }
}

/* ==================== Compugraphic Intellifont (CGIF / CGI2) ==================== */
static const uint8_t *cgif_find_glyph(const fw_font_face_t *f, uint32_t cp)
{
    uint32_t tbl = f->if_hdr_sz;
    int lo = 0, hi = (int)f->num_glyphs - 1;
    uint16_t i;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint32_t off = tbl + (uint32_t)mid * 12U;
        uint16_t ec;
        if (off + 12U > f->len) break;
        ec = fw_read_be16(f->raw + off);
        if (ec == (uint16_t)cp) return f->raw + off;
        if (ec < (uint16_t)cp) lo = mid + 1;
        else hi = mid - 1;
    }
    for (i = 0; i < f->num_glyphs && tbl + (uint32_t)(i + 1) * 12U <= f->len; i++) {
        const uint8_t *e = f->raw + tbl + (uint32_t)i * 12U;
        if (fw_read_be16(e) == (uint16_t)cp) return e;
    }
    return NULL;
}

static int32_t cgif_kern_pair(const fw_font_face_t *f, uint32_t lcp, uint32_t rcp)
{
    uint32_t key;
    int lo, hi;
    if (!f->if_kern_off || !f->if_nkern) return 0;
    key = ((lcp & 0xFFFFU) << 16) | (rcp & 0xFFFFU);
    lo = 0; hi = (int)f->if_nkern - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint32_t off = f->if_kern_off + (uint32_t)mid * 6U;
        uint32_t ek;
        if (off + 6U > f->len) break;
        ek = fw_read_be32(f->raw + off);
        if (ek == key) return (int32_t)read_bes16(f->raw + off + 4);
        if (ek < key) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

/* ==================== .otag Tag-List Parser ==================== */
#define FW_OTAG_ID      0x80001001U
#define FW_OT_INDIRECT  0x00010000U
#define FW_OT_FILEIDENT 0x80000100U
#define FW_OT_ENGINE    0x80000101U
#define FW_OT_FAMILY    0x80000102U
#define FW_OT_ISFIXED   0x80000107U

static int parse_otag_buf(const uint8_t *buf, size_t len,
                          char *eng, size_t eng_sz,
                          char *fam, size_t fam_sz,
                          char *file_ref, size_t ref_sz,
                          int *is_fixed)
{
    size_t pos = 0;
    if (!buf || len < 16) return 0;
    if (fw_read_be32(buf) != FW_OTAG_ID) return 0;
    pos = 8;
    while (pos + 8 <= len) {
        uint32_t tag = fw_read_be32(buf + pos);
        uint32_t val = fw_read_be32(buf + pos + 4);
        pos += 8;
        if (tag == 0) break;
        if (tag == (FW_OT_ENGINE | FW_OT_INDIRECT) && val < len && eng) {
            fw_strlcpy(eng, (const char *)(buf + val), eng_sz);
        } else if (tag == (FW_OT_FAMILY | FW_OT_INDIRECT) && val < len && fam) {
            fw_strlcpy(fam, (const char *)(buf + val), fam_sz);
        } else if (tag == (FW_OT_FILEIDENT | FW_OT_INDIRECT) && val < len && file_ref) {
            fw_strlcpy(file_ref, (const char *)(buf + val), ref_sz);
        } else if (tag == FW_OT_ISFIXED && is_fixed) {
            *is_fixed = (val != 0);
        }
    }
    return 1;
}

/* ==================== Built-in & Font Registry ==================== */
static void free_face(fw_font_face_t *f)
{
    int i;
    if (!f || !f->used) return;
    for (i = 0; i < f->wb_strike_count; i++) {
#ifdef __AMIGA__
        if (f->wb_strikes[i].os_textfont && !f->wb_strikes[i].os_borrowed && ensure_gfx_base()) {
            CloseFont((struct TextFont *)f->wb_strikes[i].os_textfont);
        }
#endif
        free(f->wb_strikes[i].hunk_data);
    }
#ifdef __AMIGA__
    if (f->bullet_ge && BulletBase) {
        CloseEngine((struct GlyphEngine *)f->bullet_ge);
        f->bullet_ge = NULL;
    }
    free(f->bullet_otag_raw);
    f->bullet_otag_raw = NULL;
#endif
    if (f->cache) {
        gc_clear(f->cache);
        free(f->cache);
    }
    free(f->raw);
    memset(f, 0, sizeof(*f));
}

void fw_fonts_init(void)
{
    static const char *const builtin_names[4] = { "SoftSerif", "SoftSans", "Topaz", "Courier" };
    int i;
    if (g_fonts_inited) return;
    memset(g_faces, 0, sizeof(g_faces));
    for (i = 0; i < 4; i++) {
        g_faces[i].used = 1;
        g_faces[i].kind = FW_FONTTYPE_BITMAP;
        g_faces[i].upem = 1000;
        g_faces[i].ascender = 800;
        g_faces[i].descender = -200;
        g_faces[i].is_fixed = (uint8_t)(i >= 2);
        fw_strlcpy(g_faces[i].name, builtin_names[i], sizeof(g_faces[i].name));
    }
    g_face_count = 4;
    g_fonts_inited = 1;
}

void fw_fonts_shutdown(void)
{
    int i;
    for (i = 0; i < g_face_count; i++) free_face(&g_faces[i]);
    g_face_count = 0;
    g_fonts_inited = 0;
#ifdef __AMIGA__
    if (BulletBase)   { CloseLibrary(BulletBase);   BulletBase = NULL; }
    if (DiskfontBase) { CloseLibrary(DiskfontBase); DiskfontBase = NULL; }
    if (s_own_gfx_base) {
        if (GfxBase == s_own_gfx_base) GfxBase = NULL;
        CloseLibrary((struct Library *)s_own_gfx_base);
        s_own_gfx_base = NULL;
    }
#endif
}

int fw_fonts_count(void)
{
    if (!g_fonts_inited) fw_fonts_init();
    return g_face_count;
}

int fw_fonts_get_info(int font_id, FwFontInfo *out)
{
    const fw_font_face_t *f;
    if (!g_fonts_inited) fw_fonts_init();
    if (!out || font_id < 0 || font_id >= g_face_count || !g_faces[font_id].used) return 0;
    f = &g_faces[font_id];
    out->id = font_id;
    out->kind = f->kind;
    out->upem = f->upem;
    out->ascender = f->ascender;
    out->descender = f->descender;
    out->is_fixed = f->is_fixed;
    out->num_glyphs = f->num_glyphs;
    fw_strlcpy(out->name, f->name, sizeof(out->name));
    fw_strlcpy(out->path, f->path, sizeof(out->path));
    return 1;
}

const char *fw_fonts_name(int font_id)
{
    if (!g_fonts_inited) fw_fonts_init();
    if (font_id >= 0 && font_id < g_face_count && g_faces[font_id].used) {
        return g_faces[font_id].name;
    }
    return "SoftSerif";
}

const char *fw_fonts_kind_tag(int kind)
{
    switch (kind) {
        case FW_FONTTYPE_TRUETYPE:    return "TTF";
        case FW_FONTTYPE_OPENTYPE:    return "OTF";
        case FW_FONTTYPE_INTELLIFONT: return "IF";
        case FW_FONTTYPE_BULLET:      return "BUL";
        case FW_FONTTYPE_AMIGAFONT:   return "WB";
        default:                      return "BMP";
    }
}

int fw_fonts_is_outline(int font_id)
{
    if (!g_fonts_inited) fw_fonts_init();
    if (font_id >= 0 && font_id < g_face_count && g_faces[font_id].used) {
        return g_faces[font_id].kind != FW_FONTTYPE_BITMAP;
    }
    return 0;
}

int fw_fonts_find_by_name(const char *name)
{
    int i;
    if (!g_fonts_inited) fw_fonts_init();
    if (!name || !*name) return -1;
    for (i = 0; i < g_face_count; i++) {
        if (g_faces[i].used && fw_strcasecmp(g_faces[i].name, name) == 0) return i;
    }
    for (i = 0; i < g_face_count; i++) {
        const char *fn = g_faces[i].name;
        const char *p = fn;
        size_t nlen = strlen(name);
        while (*p) {
            if (fw_strncasecmp(p, name, nlen) == 0) return i;
            p++;
        }
    }
    return -1;
}

static uint8_t *read_file_all(const char *path, size_t *out_len)
{
    FILE *fp = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || sz > 16 * 1024 * 1024) { fclose(fp); return NULL; }
    buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return NULL;
    }
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

static void base_no_ext(const char *path, char *out, size_t cap)
{
    const char *s = strrchr(path, '/');
    const char *c = strrchr(path, ':');
    const char *b = s ? s + 1 : (c ? c + 1 : path);
    char *dot;
    fw_strlcpy(out, b, cap);
    dot = strrchr(out, '.');
    if (dot) *dot = '\0';
}

static int load_sfnt_into(fw_font_face_t *f, uint8_t *buf, size_t len, const char *path, const char *override_name)
{
    uint32_t dir_off = 0, sig;
    sfnt_tbl_t head_t = {0}, maxp_t = {0}, hhea_t = {0};

    if (len < 12) return 0;
    sig = fw_read_be32(buf);
    if (sig == 0x74746366U && len >= 16) { /* 'ttcf' TrueType Collection -> face 0 */
        dir_off = fw_read_be32(buf + 12);
        if ((size_t)dir_off + 12 > len) return 0;
        sig = fw_read_be32(buf + dir_off);
    }
    if (sig != 0x00010000U && sig != 0x74727565U && sig != 0x4F54544FU) return 0;

    f->raw = buf;
    f->len = len;
    f->kind = (sig == 0x4F54544FU) ? FW_FONTTYPE_OPENTYPE : FW_FONTTYPE_TRUETYPE;
    if (!sfnt_find_table(buf, len, dir_off, "head", &head_t) || head_t.len < 52) return 0;
    if (!sfnt_find_table(buf, len, dir_off, "maxp", &maxp_t) || maxp_t.len < 6) return 0;
    if (!sfnt_find_table(buf, len, dir_off, "hhea", &hhea_t) || hhea_t.len < 36) return 0;
    if (!sfnt_find_table(buf, len, dir_off, "cmap", &f->cmap)) return 0;
    sfnt_find_table(buf, len, dir_off, "hmtx", &f->hmtx);
    sfnt_find_table(buf, len, dir_off, "kern", &f->kern);
    sfnt_find_table(buf, len, dir_off, "name", &f->name_tbl);
    sfnt_find_table(buf, len, dir_off, "post", &f->post);

    f->upem = fw_read_be16(buf + head_t.off + 18);
    if (!f->upem) f->upem = 1000;
    f->loca_fmt = fw_read_be16(buf + head_t.off + 50);
    f->num_glyphs = fw_read_be16(buf + maxp_t.off + 4);
    f->ascender = read_bes16(buf + hhea_t.off + 4);
    f->descender = read_bes16(buf + hhea_t.off + 6);
    f->num_hmetrics = fw_read_be16(buf + hhea_t.off + 34);
    if (f->post.len >= 16) f->is_fixed = (uint8_t)(fw_read_be32(buf + f->post.off + 12) != 0);

    if (f->kind == FW_FONTTYPE_TRUETYPE) {
        if (!sfnt_find_table(buf, len, dir_off, "loca", &f->loca) ||
            !sfnt_find_table(buf, len, dir_off, "glyf", &f->glyf)) return 0;
    } else {
        uint32_t p, next;
        cff_index_t name_ix, top_ix, str_ix;
        cff_dict_ctx_t dc;
        const uint8_t *td = NULL;
        uint32_t td_len = 0;
        if (!sfnt_find_table(buf, len, dir_off, "CFF ", &f->cff) || f->cff.len < 8) return 0;
        p = buf[f->cff.off + 2]; /* hdrSize */
        if (!cff_parse_index(buf + f->cff.off, f->cff.len, p, &name_ix, &next)) return 0;
        if (!cff_parse_index(buf + f->cff.off, f->cff.len, next, &top_ix, &next)) return 0;
        if (!cff_parse_index(buf + f->cff.off, f->cff.len, next, &str_ix, &next)) return 0;
        if (!cff_parse_index(buf + f->cff.off, f->cff.len, next, &f->cff_gsubrs, &next)) return 0;
        if (!cff_index_item(&top_ix, 0, &td, &td_len)) return 0;
        memset(&dc, 0, sizeof(dc));
        cff_parse_dict(td, td_len, top_dict_cb, &dc);
        if (!dc.cs_off || !cff_parse_index(buf + f->cff.off, f->cff.len, dc.cs_off, &f->cff_cs, &next)) return 0;
        if (dc.fdarray_off && dc.fdselect_off) {
            cff_index_t fd_ix;
            uint32_t fi;
            f->cff_is_cid = 1;
            f->cff_fdselect_off = dc.fdselect_off;
            if (cff_parse_index(buf + f->cff.off, f->cff.len, dc.fdarray_off, &fd_ix, &next)) {
                f->cff_fd_count = (int)(fd_ix.count < CFF_MAX_FDS ? fd_ix.count : CFF_MAX_FDS);
                for (fi = 0; fi < (uint32_t)f->cff_fd_count; fi++) {
                    const uint8_t *fdp = NULL; uint32_t fdl = 0;
                    if (cff_index_item(&fd_ix, fi, &fdp, &fdl)) {
                        cff_dict_ctx_t fdc, pdc;
                        memset(&fdc, 0, sizeof(fdc));
                        cff_parse_dict(fdp, fdl, top_dict_cb, &fdc);
                        if (fdc.priv_sz > 0 && fdc.priv_off + fdc.priv_sz <= f->cff.len) {
                            memset(&pdc, 0, sizeof(pdc));
                            cff_parse_dict(buf + f->cff.off + fdc.priv_off, fdc.priv_sz, priv_dict_cb, &pdc);
                            f->cff_fds[fi].def_w = pdc.def_w;
                            f->cff_fds[fi].nom_w = pdc.nom_w;
                            if (pdc.subrs_off > 0) {
                                cff_parse_index(buf + f->cff.off, f->cff.len, fdc.priv_off + pdc.subrs_off,
                                                &f->cff_fds[fi].lsubrs, &next);
                            }
                        }
                    }
                }
            }
        } else if (dc.priv_sz > 0 && dc.priv_off + dc.priv_sz <= f->cff.len) {
            cff_dict_ctx_t pdc;
            memset(&pdc, 0, sizeof(pdc));
            cff_parse_dict(buf + f->cff.off + dc.priv_off, dc.priv_sz, priv_dict_cb, &pdc);
            f->cff_def_w = pdc.def_w;
            f->cff_nom_w = pdc.nom_w;
            if (pdc.subrs_off > 0) {
                cff_parse_index(buf + f->cff.off, f->cff.len, dc.priv_off + pdc.subrs_off,
                                &f->cff_lsubrs, &next);
            }
        }
    }

    if (override_name && override_name[0]) {
        fw_strlcpy(f->name, override_name, sizeof(f->name));
    } else if (f->name_tbl.len > 6) {
        sfnt_read_name(buf + f->name_tbl.off, f->name_tbl.len, 1, f->name, sizeof(f->name));
    }
    if (!f->name[0]) base_no_ext(path, f->name, sizeof(f->name));
    fw_strlcpy(f->path, path, sizeof(f->path));
    return 1;
}

static int load_cgif_into(fw_font_face_t *f, uint8_t *buf, size_t len, const char *path, const char *override_name)
{
    int is_v2;
    if (len < 12) return 0;
    is_v2 = (memcmp(buf, "CGI2", 4) == 0);
    if (!is_v2 && memcmp(buf, "CGIF", 4) != 0) return 0;
    if (is_v2 && len < 20) return 0;

    f->raw = buf;
    f->len = len;
    f->kind = FW_FONTTYPE_INTELLIFONT;
    f->upem = fw_read_be16(buf + 4);
    if (!f->upem) f->upem = 1000;
    f->ascender = read_bes16(buf + 6);
    f->descender = read_bes16(buf + 8);
    f->num_glyphs = fw_read_be16(buf + 10);
    f->if_hdr_sz = is_v2 ? 20 : 12;
    if (is_v2) {
        f->if_kern_off = fw_read_be32(buf + 12);
        f->if_nkern = fw_read_be16(buf + 16);
        f->if_flags = fw_read_be16(buf + 18);
        if (f->if_flags & 1) f->is_fixed = 1;
        if ((size_t)f->if_kern_off + (size_t)f->if_nkern * 6U > len) f->if_nkern = 0;
    }
    if (override_name && override_name[0]) fw_strlcpy(f->name, override_name, sizeof(f->name));
    else base_no_ext(path, f->name, sizeof(f->name));
    fw_strlcpy(f->path, path, sizeof(f->path));
    return 1;
}

#ifdef __AMIGA__
static int load_bullet_into(fw_font_face_t *f, const char *otag_path, const char *fam, int is_fixed)
{
    uint8_t *obuf;
    size_t olen = 0;
    struct GlyphEngine *ge;
    struct TagItem tags[4];
    if (!BulletBase) BulletBase = OpenLibrary((CONST_STRPTR)"bullet.library", 39);
    if (!BulletBase) return 0;
    obuf = read_file_all(otag_path, &olen);
    if (!obuf) return 0;
    ge = OpenEngine();
    if (!ge) { free(obuf); return 0; }
    tags[0].ti_Tag = OT_OTagPath;  tags[0].ti_Data = (ULONG)otag_path;
    tags[1].ti_Tag = OT_OTagList;  tags[1].ti_Data = (ULONG)obuf;
    tags[2].ti_Tag = OT_DeviceDPI; tags[2].ti_Data = (72UL << 16) | 72UL;
    tags[3].ti_Tag = TAG_DONE;     tags[3].ti_Data = 0;
    SetInfoA(ge, tags);
    f->bullet_ge = ge;
    f->bullet_otag_raw = obuf;
    fw_strlcpy(f->bullet_otag_path, otag_path, sizeof(f->bullet_otag_path));
    f->kind = FW_FONTTYPE_BULLET;
    f->upem = 1000;
    f->ascender = 800;
    f->descender = -200;
    f->is_fixed = (uint8_t)is_fixed;
    if (fam && fam[0]) fw_strlcpy(f->name, fam, sizeof(f->name));
    else base_no_ext(otag_path, f->name, sizeof(f->name));
    fw_strlcpy(f->path, otag_path, sizeof(f->path));
    return 1;
}
#endif

/* ==================== Amiga Intuition / Workbench Bitmap Fonts ==================== */
#define FW_HUNK_HEADER 0x000003F3U
#define FW_HUNK_CODE   0x000003E9U
#define FW_HUNK_DATA   0x000003EAU
#define FW_HUNK_RELOC32 0x000003ECU
#define FW_HUNK_END    0x000003F2U
#define FW_FCH_ID      0x0F00U
#define FW_TFCH_ID     0x0F02U
#define FW_OFCH_ID     0x0F03U
#define FW_DFH_ID      0x0F80U

static void free_strike(fw_amiga_strike_t *st)
{
    if (!st) return;
#ifdef __AMIGA__
    if (st->os_textfont && !st->os_borrowed && ensure_gfx_base()) {
        CloseFont((struct TextFont *)st->os_textfont);
    }
#endif
    free(st->hunk_data);
    memset(st, 0, sizeof(*st));
}

static int parse_amiga_hunk_strike(const uint8_t *buf, size_t len, fw_amiga_strike_t *st,
                                   char *out_name, size_t name_cap)
{
    size_t pos, num_hunks, i, code_off = 0, code_len = 0;
    size_t dfh_base = 0;
    int found_code = 0, found_dfh = 0;
    uint32_t cd_off, cl_off, cs_off, ck_off;
    uint16_t nglyphs, lo, hi, modulo, ysize;

    memset(st, 0, sizeof(*st));
    if (!buf || len < 32 || fw_read_be32(buf) != FW_HUNK_HEADER) return 0;

    pos = 4;
    /* Skip resident library names */
    while (pos + 4 <= len) {
        uint32_t nlongs = fw_read_be32(buf + pos);
        pos += 4;
        if (nlongs == 0) break;
        if ((size_t)nlongs * 4U > len - pos) return 0;
        pos += (size_t)nlongs * 4U;
    }
    if (pos + 12 > len) return 0;
    num_hunks = (size_t)fw_read_be32(buf + pos);
    pos += 12; /* table_size, first_hunk, last_hunk */
    if (num_hunks == 0 || num_hunks > 64 || num_hunks * 4U > len - pos) return 0;
    pos += num_hunks * 4U; /* hunk size table */

    /* Locate first HUNK_CODE / HUNK_DATA payload */
    for (i = 0; i < 16 && pos + 8 <= len; i++) {
        uint32_t htype = fw_read_be32(buf + pos) & 0x3FFFFFFFU;
        uint32_t hlongs;
        pos += 4;
        if (htype == FW_HUNK_CODE || htype == FW_HUNK_DATA) {
            hlongs = fw_read_be32(buf + pos);
            pos += 4;
            if ((size_t)hlongs * 4U > len - pos) return 0;
            code_off = pos;
            code_len = (size_t)hlongs * 4U;
            found_code = 1;
            break;
        } else if (htype == FW_HUNK_END) {
            continue;
        } else if (htype == FW_HUNK_RELOC32) {
            while (pos + 4 <= len) {
                uint32_t cnt = fw_read_be32(buf + pos);
                pos += 4;
                if (cnt == 0) break;
                if (pos + 4 + (size_t)cnt * 4U > len) return 0;
                pos += 4 + (size_t)cnt * 4U;
            }
        } else {
            return 0;
        }
    }
    if (!found_code || code_len < 110) return 0;

    /* Standard DiskFontHeader starts at hunk offset 4 (after MOVEQ #0,D0; RTS) */
    if (fw_read_be16(buf + code_off + 4 + 14) == FW_DFH_ID) {
        dfh_base = 4;
        found_dfh = 1;
    } else {
        size_t scan;
        for (scan = 4; scan <= 64 && scan + 106 <= code_len; scan += 2) {
            if (fw_read_be16(buf + code_off + scan + 14) == FW_DFH_ID) {
                dfh_base = scan;
                found_dfh = 1;
                break;
            }
        }
    }
    if (!found_dfh || dfh_base + 106 > code_len) return 0;

    {
        const uint8_t *dfh = buf + code_off + dfh_base;
        ysize  = fw_read_be16(dfh + 74);
        lo     = dfh[86];
        hi     = dfh[87];
        modulo = fw_read_be16(dfh + 92);
        cd_off = fw_read_be32(dfh + 88);
        cl_off = fw_read_be32(dfh + 94);
        cs_off = fw_read_be32(dfh + 98);
        ck_off = fw_read_be32(dfh + 102);

        if (ysize == 0 || ysize > 255 || hi < lo) return 0;
        nglyphs = (uint16_t)(hi - lo + 2); /* includes undef glyph at index hi-lo+1 */
        if (modulo == 0 || (size_t)cd_off >= code_len || (size_t)modulo * (size_t)ysize > code_len - cd_off) {
            return 0;
        }
        if ((size_t)cl_off >= code_len || (size_t)nglyphs * 4U > code_len - cl_off) return 0;
        if (cs_off != 0 && ((size_t)cs_off >= code_len || (size_t)nglyphs * 2U > code_len - cs_off)) cs_off = 0;
        if (ck_off != 0 && ((size_t)ck_off >= code_len || (size_t)nglyphs * 2U > code_len - ck_off)) ck_off = 0;

        st->hunk_data = (uint8_t *)malloc(code_len);
        if (!st->hunk_data) return 0;
        memcpy(st->hunk_data, buf + code_off, code_len);
        st->hunk_len   = code_len;
        st->ysize      = ysize;
        st->style      = dfh[76];
        st->flags      = dfh[77];
        st->xsize      = fw_read_be16(dfh + 78);
        st->baseline   = fw_read_be16(dfh + 80);
        st->bold_smear = fw_read_be16(dfh + 82);
        st->lo_char    = (uint8_t)lo;
        st->hi_char    = (uint8_t)hi;
        st->modulo     = modulo;
        st->char_data  = st->hunk_data + cd_off;
        st->char_loc   = st->hunk_data + cl_off;
        st->char_space = cs_off ? (st->hunk_data + cs_off) : NULL;
        st->char_kern  = ck_off ? (st->hunk_data + ck_off) : NULL;
        if (st->baseline == 0 || st->baseline > st->ysize) st->baseline = (uint16_t)((st->ysize * 4) / 5);
        if (st->bold_smear == 0) st->bold_smear = 1;
        if (out_name && name_cap > 0) {
            char nb[33];
            memcpy(nb, dfh + 22, 32);
            nb[32] = '\0';
            fw_strlcpy(out_name, nb, name_cap);
        }
    }
    return 1;
}

static void insert_wb_strike_sorted(fw_font_face_t *f, const fw_amiga_strike_t *st)
{
    int i, pos;
    /* Replace same-size strike if new one is plain style and old wasn't */
    for (i = 0; i < f->wb_strike_count; i++) {
        if (f->wb_strikes[i].ysize == st->ysize) {
            if (st->style == 0 && f->wb_strikes[i].style != 0) {
                free_strike(&f->wb_strikes[i]);
                f->wb_strikes[i] = *st;
            } else {
                fw_amiga_strike_t tmp = *st;
                free_strike(&tmp);
            }
            return;
        }
    }
    if (f->wb_strike_count >= FW_AMIGA_MAX_STRIKES) {
        fw_amiga_strike_t tmp = *st;
        free_strike(&tmp);
        return;
    }
    pos = f->wb_strike_count++;
    while (pos > 0 && f->wb_strikes[pos - 1].ysize > st->ysize) {
        f->wb_strikes[pos] = f->wb_strikes[pos - 1];
        pos--;
    }
    f->wb_strikes[pos] = *st;
}

static void resolve_sibling_path(const char *base_file, const char *rel, char *out, size_t cap)
{
    const char *sl = strrchr(base_file, '/');
    const char *cl = strrchr(base_file, ':');
    if (strchr(rel, ':') || rel[0] == '/') {
        fw_strlcpy(out, rel, cap);
    } else if (sl && (!cl || sl > cl)) {
        size_t dl = (size_t)(sl - base_file + 1);
        if (dl >= cap) dl = cap - 1;
        memcpy(out, base_file, dl);
        out[dl] = '\0';
        fw_strlcpy(out + dl, rel, cap - dl);
    } else if (cl) {
        size_t dl = (size_t)(cl - base_file + 1);
        if (dl >= cap) dl = cap - 1;
        memcpy(out, base_file, dl);
        out[dl] = '\0';
        fw_strlcpy(out + dl, rel, cap - dl);
    } else {
        fw_strlcpy(out, rel, cap);
    }
}

static int load_amiga_font_into(fw_font_face_t *f, const uint8_t *buf, size_t len, const char *path)
{
    uint16_t fid, nent, i;
    int pass;
    char strike_name[48] = "";

    if (!buf || len < 4) return 0;
    fid = fw_read_be16(buf);
    if (fid != FW_FCH_ID && fid != FW_TFCH_ID && fid != FW_OFCH_ID) return 0;
    nent = fw_read_be16(buf + 2);
    if (nent == 0 || nent > 64) return 0;

    /* Pass 0: plain style (style == 0) strikes; Pass 1: any remaining if empty */
    for (pass = 0; pass < 2; pass++) {
        if (pass == 1 && f->wb_strike_count > 0) break;
        for (i = 0; i < nent && 4U + (size_t)(i + 1) * 260U <= len; i++) {
            const uint8_t *ent = buf + 4U + (size_t)i * 260U;
            uint8_t style = ent[258];
            char rel[256];
            char spath[512];
            uint8_t *sbuf;
            size_t slen = 0;
            fw_amiga_strike_t st;

            if (pass == 0 && style != 0) continue;
            if (pass == 1 && style == 0) continue;
            memcpy(rel, ent, 255);
            rel[255] = '\0';
            if (!rel[0]) continue;
            resolve_sibling_path(path, rel, spath, sizeof(spath));
            sbuf = read_file_all(spath, &slen);
            if (!sbuf) continue;
            if (parse_amiga_hunk_strike(sbuf, slen, &st, strike_name[0] ? NULL : strike_name, sizeof(strike_name))) {
                insert_wb_strike_sorted(f, &st);
            }
            free(sbuf);
        }
    }
    if (f->wb_strike_count == 0) return 0;

    {
        const fw_amiga_strike_t *s0 = &f->wb_strikes[0];
        f->kind = FW_FONTTYPE_AMIGAFONT;
        f->upem = s0->ysize ? s0->ysize : 8;
        f->ascender = (int16_t)s0->baseline;
        f->descender = -(int16_t)((int)s0->ysize - (int)s0->baseline);
        f->is_fixed = (uint8_t)((s0->flags & 0x20U) ? 0 : 1);
        f->num_glyphs = (uint16_t)(s0->hi_char - s0->lo_char + 1);
    }
    base_no_ext(path, f->name, sizeof(f->name));
    if (!f->name[0] && strike_name[0]) fw_strlcpy(f->name, strike_name, sizeof(f->name));
    fw_strlcpy(f->path, path, sizeof(f->path));
    return 1;
}

#ifdef __AMIGA__
static int fill_strike_from_textfont(struct TextFont *tf, fw_amiga_strike_t *st, int borrowed)
{
    if (!tf || tf->tf_YSize == 0 || !tf->tf_CharData || !tf->tf_CharLoc || tf->tf_HiChar < tf->tf_LoChar) {
        return 0;
    }
    memset(st, 0, sizeof(*st));
    st->ysize      = tf->tf_YSize;
    st->xsize      = tf->tf_XSize;
    st->baseline   = tf->tf_Baseline ? tf->tf_Baseline : (UWORD)((tf->tf_YSize * 4) / 5);
    st->bold_smear = tf->tf_BoldSmear ? tf->tf_BoldSmear : 1;
    st->modulo     = tf->tf_Modulo;
    st->lo_char    = tf->tf_LoChar;
    st->hi_char    = tf->tf_HiChar;
    st->flags      = tf->tf_Flags;
    st->style      = tf->tf_Style;
    st->char_data  = (const uint8_t *)tf->tf_CharData;
    st->char_loc   = (const uint8_t *)tf->tf_CharLoc;
    st->char_space = (const uint8_t *)tf->tf_CharSpace;
    st->char_kern  = (const uint8_t *)tf->tf_CharKern;
    st->os_textfont = tf;
    st->os_borrowed = borrowed;
    return 1;
}

static int wrap_os_textfont(fw_font_face_t *f, struct TextFont *tf, const char *name, int borrowed)
{
    fw_amiga_strike_t st;
    if (!fill_strike_from_textfont(tf, &st, borrowed)) return 0;
    f->wb_strikes[0] = st;
    f->wb_strike_count = 1;
    f->kind = FW_FONTTYPE_AMIGAFONT;
    f->upem = st.ysize ? st.ysize : 8;
    f->ascender = (int16_t)st.baseline;
    f->descender = -(int16_t)((int)st.ysize - (int)st.baseline);
    f->is_fixed = (uint8_t)((st.flags & FPF_PROPORTIONAL) ? 0 : 1);
    f->num_glyphs = (uint16_t)(st.hi_char - st.lo_char + 1);
    fw_strlcpy(f->name, name && name[0] ? name : "Workbench", sizeof(f->name));
    snprintf(f->path, sizeof(f->path), "FONTS:%s.font", f->name);
    return 1;
}
#endif

static int ends_with_ci(const char *s, const char *ext)
{
    size_t ls = strlen(s), le = strlen(ext);
    if (ls < le) return 0;
    return fw_strcasecmp(s + ls - le, ext) == 0;
}

static void strip_font_ext(const char *in, char *out, size_t cap)
{
    fw_strlcpy(out, in, cap);
    if (ends_with_ci(out, ".font")) {
        out[strlen(out) - 5] = '\0';
    }
}

int fw_fonts_open_file(const char *path)
{
    uint8_t *buf;
    size_t len = 0;
    char otag_eng[32] = "", otag_fam[48] = "", otag_ref[256] = "";
    char target_path[512];
    int otag_fixed = 0, i, slot;
    fw_font_face_t *f;

    if (!g_fonts_inited) fw_fonts_init();
    if (!path || !*path) return -1;

    /* Check if already loaded by path */
    for (i = 4; i < g_face_count; i++) {
        if (g_faces[i].used && fw_strcasecmp(g_faces[i].path, path) == 0) return i;
    }
    if (g_face_count >= FW_MAX_FONTS) return -1;

    buf = read_file_all(path, &len);
    if (!buf) return -1;

    /* Handle Amiga .otag indirection */
    if (len >= 16 && fw_read_be32(buf) == FW_OTAG_ID) {
        if (!parse_otag_buf(buf, len, otag_eng, sizeof(otag_eng), otag_fam, sizeof(otag_fam),
                            otag_ref, sizeof(otag_ref), &otag_fixed)) {
            free(buf);
            return -1;
        }
        free(buf);
        buf = NULL;
        /* Check if family already loaded */
        if (otag_fam[0]) {
            for (i = 4; i < g_face_count; i++) {
                if (g_faces[i].used && fw_strcasecmp(g_faces[i].name, otag_fam) == 0) return i;
            }
        }
        if (otag_ref[0]) {
            resolve_sibling_path(path, otag_ref, target_path, sizeof(target_path));
            buf = read_file_all(target_path, &len);
        }
        slot = g_face_count;
        f = &g_faces[slot];
        memset(f, 0, sizeof(*f));
        if (buf && (load_sfnt_into(f, buf, len, target_path, otag_fam) ||
                    load_cgif_into(f, buf, len, target_path, otag_fam))) {
            f->used = 1;
            if (otag_fixed) f->is_fixed = 1;
            g_face_count++;
            return slot;
        }
        free(buf);
#ifdef __AMIGA__
        if (load_bullet_into(f, path, otag_fam, otag_fixed)) {
            f->used = 1;
            g_face_count++;
            return slot;
        }
#endif
        memset(f, 0, sizeof(*f));
        return -1;
    }

    slot = g_face_count;
    f = &g_faces[slot];
    memset(f, 0, sizeof(*f));

    /* Handle Amiga .font contents file */
    if (ends_with_ci(path, ".font") ||
        (len >= 264 && (fw_read_be16(buf) == FW_FCH_ID || fw_read_be16(buf) == FW_TFCH_ID))) {
        int ok = load_amiga_font_into(f, buf, len, path);
        free(buf);
        if (ok) {
            for (i = 4; i < g_face_count; i++) {
                if (g_faces[i].used && fw_strcasecmp(g_faces[i].name, f->name) == 0) {
                    f->used = 1;
                    free_face(f);
                    return i;
                }
            }
            f->used = 1;
            g_face_count++;
            return slot;
        }
        memset(f, 0, sizeof(*f));
        return -1;
    }

    /* Handle direct Amiga Hunk DiskFont bitmap strike file */
    if (len >= 32 && fw_read_be32(buf) == FW_HUNK_HEADER) {
        fw_amiga_strike_t st;
        char sname[48] = "";
        int ok = parse_amiga_hunk_strike(buf, len, &st, sname, sizeof(sname));
        free(buf);
        if (ok) {
            f->wb_strikes[0] = st;
            f->wb_strike_count = 1;
            f->kind = FW_FONTTYPE_AMIGAFONT;
            f->upem = st.ysize ? st.ysize : 8;
            f->ascender = (int16_t)st.baseline;
            f->descender = -(int16_t)((int)st.ysize - (int)st.baseline);
            f->is_fixed = (uint8_t)((st.flags & 0x20U) ? 0 : 1);
            f->num_glyphs = (uint16_t)(st.hi_char - st.lo_char + 1);
            if (sname[0]) fw_strlcpy(f->name, sname, sizeof(f->name));
            else base_no_ext(path, f->name, sizeof(f->name));
            fw_strlcpy(f->path, path, sizeof(f->path));
            for (i = 4; i < g_face_count; i++) {
                if (g_faces[i].used && fw_strcasecmp(g_faces[i].name, f->name) == 0) {
                    f->used = 1;
                    free_face(f);
                    return i;
                }
            }
            f->used = 1;
            g_face_count++;
            return slot;
        }
        memset(f, 0, sizeof(*f));
        return -1;
    }

    if (load_sfnt_into(f, buf, len, path, NULL) || load_cgif_into(f, buf, len, path, NULL)) {
        /* Deduplicate by resolved family name */
        for (i = 4; i < g_face_count; i++) {
            if (g_faces[i].used && fw_strcasecmp(g_faces[i].name, f->name) == 0) {
                free(f->raw);
                memset(f, 0, sizeof(*f));
                return i;
            }
        }
        f->used = 1;
        g_face_count++;
        return slot;
    }
    free(buf);
    memset(f, 0, sizeof(*f));
    return -1;
}

int fw_fonts_register_wb_textfont(void *textfont_ptr, const char *override_name)
{
#ifdef __AMIGA__
    struct TextFont *tf = (struct TextFont *)textfont_ptr;
    char nm[48] = "";
    int i, slot;
    fw_font_face_t *f;
    if (!g_fonts_inited) fw_fonts_init();
    if (!tf) return -1;
    if (override_name && override_name[0]) {
        strip_font_ext(override_name, nm, sizeof(nm));
    } else if (tf->tf_Message.mn_Node.ln_Name) {
        strip_font_ext((const char *)tf->tf_Message.mn_Node.ln_Name, nm, sizeof(nm));
    }
    if (!nm[0]) fw_strlcpy(nm, "Workbench", sizeof(nm));
    for (i = 4; i < g_face_count; i++) {
        if (g_faces[i].used && g_faces[i].kind == FW_FONTTYPE_AMIGAFONT &&
            fw_strcasecmp(g_faces[i].name, nm) == 0) {
            return i;
        }
    }
    if (g_face_count >= FW_MAX_FONTS) return -1;
    slot = g_face_count;
    f = &g_faces[slot];
    memset(f, 0, sizeof(*f));
    if (wrap_os_textfont(f, tf, nm, 1)) {
        f->used = 1;
        g_face_count++;
        return slot;
    }
    memset(f, 0, sizeof(*f));
    return -1;
#else
    (void)textfont_ptr;
    (void)override_name;
    return -1;
#endif
}

int fw_fonts_open_amiga(const char *font_name, int pref_ysize)
{
    char clean[64];
    char cand[256];
    int i, fid;
    if (!g_fonts_inited) fw_fonts_init();
    if (!font_name || !*font_name) return -1;

    strip_font_ext(font_name, clean, sizeof(clean));
    if (!clean[0]) return -1;

    /* Return already-loaded matching Workbench font first, or any exact match */
    for (i = 4; i < g_face_count; i++) {
        if (g_faces[i].used && g_faces[i].kind == FW_FONTTYPE_AMIGAFONT &&
            fw_strcasecmp(g_faces[i].name, clean) == 0) {
            return i;
        }
    }

    /* Check portable .font files on disk */
    {
        static const char *const prefixes[] = {
            "Fonts/%s.font",
            "support/Fonts/%s.font",
            "PROGDIR:Fonts/%s.font",
            "FONTS:%s.font",
            NULL
        };
        for (i = 0; prefixes[i]; i++) {
            snprintf(cand, sizeof(cand), prefixes[i], clean);
            fid = fw_fonts_open_file(cand);
            if (fid >= 4) return fid;
        }
    }

#ifdef __AMIGA__
    if (g_face_count < FW_MAX_FONTS) {
        char fname_ext[80];
        struct TextAttr ta;
        struct TextFont *tf = NULL;
        snprintf(fname_ext, sizeof(fname_ext), "%s.font", clean);
        memset(&ta, 0, sizeof(ta));
        ta.ta_Name = (STRPTR)fname_ext;
        ta.ta_YSize = (UWORD)(pref_ysize >= 6 && pref_ysize <= 96 ? pref_ysize : 11);
        ta.ta_Style = FS_NORMAL;
        ta.ta_Flags = FPF_DISKFONT;

        if (!DiskfontBase) DiskfontBase = OpenLibrary((CONST_STRPTR)"diskfont.library", 36);
        if (DiskfontBase) tf = OpenDiskFont(&ta);
        if (!tf && ensure_gfx_base()) {
            ta.ta_Flags = FPF_ROMFONT;
            tf = OpenFont(&ta);
        }
        if (tf) {
            int slot = g_face_count;
            fw_font_face_t *f = &g_faces[slot];
            memset(f, 0, sizeof(*f));
            if (wrap_os_textfont(f, tf, clean, 0)) {
                f->used = 1;
                g_face_count++;
                return slot;
            }
            if (ensure_gfx_base()) CloseFont(tf);
            memset(f, 0, sizeof(*f));
        }
    }
#else
    (void)pref_ysize;
#endif
    return fw_fonts_find_by_name(clean);
}

#ifdef __AMIGA__
static void fw_fonts_scan_amiga_system(void)
{
    LONG buf_sz = 16384;
    struct AvailFontsHeader *afh;
    if (g_face_count >= FW_MAX_FONTS - 4) return;
    if (!DiskfontBase) DiskfontBase = OpenLibrary((CONST_STRPTR)"diskfont.library", 36);
    if (!DiskfontBase) return;
    afh = (struct AvailFontsHeader *)malloc((size_t)buf_sz);
    if (!afh) return;
    if (AvailFonts((STRPTR)afh, buf_sz, AFF_MEMORY | AFF_DISK | AFF_BITMAP) == 0 &&
        afh->afh_NumEntries > 0) {
        struct AvailFonts *af = (struct AvailFonts *)(afh + 1);
        UWORD i;
        for (i = 0; i < afh->afh_NumEntries && g_face_count < FW_MAX_FONTS - 4; i++) {
            const char *raw_nm = (const char *)af[i].af_Attr.ta_Name;
            if (!raw_nm || !raw_nm[0]) continue;
            fw_fonts_open_amiga(raw_nm, (int)af[i].af_Attr.ta_YSize);
        }
    }
    free(afh);
}
#endif

int fw_fonts_scan_dir(const char *dir)
{
    FwDirEntry ents[64];
    int n, i, loaded = 0;
    if (!dir || !*dir) return 0;
    n = fw_plat_list_dir(dir, ents, 64);
    if (n <= 0) return 0;
    /* Pass 1: .otag first so Intellifont pairs get full family metadata */
    for (i = 0; i < n; i++) {
        if (!ents[i].is_dir && ends_with_ci(ents[i].name, ".otag")) {
            char full[384];
            size_t dl = strlen(dir);
            snprintf(full, sizeof(full), (dir[dl - 1] == '/' || dir[dl - 1] == ':') ? "%s%s" : "%s/%s", dir, ents[i].name);
            if (fw_fonts_open_file(full) >= 4) loaded++;
        }
    }
    /* Pass 2: .ttf, .ttc, .otf, .type */
    for (i = 0; i < n; i++) {
        if (!ents[i].is_dir && (ends_with_ci(ents[i].name, ".ttf") ||
                                ends_with_ci(ents[i].name, ".ttc") ||
                                ends_with_ci(ents[i].name, ".otf") ||
                                ends_with_ci(ents[i].name, ".type"))) {
            char full[384];
            size_t dl = strlen(dir);
            snprintf(full, sizeof(full), (dir[dl - 1] == '/' || dir[dl - 1] == ':') ? "%s%s" : "%s/%s", dir, ents[i].name);
            if (fw_fonts_open_file(full) >= 4) loaded++;
        }
    }
    /* Pass 3: Amiga Workbench .font bitmap families */
    for (i = 0; i < n; i++) {
        if (!ents[i].is_dir && ends_with_ci(ents[i].name, ".font")) {
            char full[384];
            size_t dl = strlen(dir);
            snprintf(full, sizeof(full), (dir[dl - 1] == '/' || dir[dl - 1] == ':') ? "%s%s" : "%s/%s", dir, ents[i].name);
            if (fw_fonts_open_file(full) >= 4) loaded++;
        }
    }
    return loaded;
}

void fw_fonts_scan_defaults(const char *pref_drawer)
{
    if (!g_fonts_inited) fw_fonts_init();
    if (pref_drawer && *pref_drawer) fw_fonts_scan_dir(pref_drawer);
    fw_fonts_scan_dir("Fonts");
    fw_fonts_scan_dir("support/Fonts");
#ifdef __AMIGA__
    fw_fonts_scan_dir("PROGDIR:Fonts");
    fw_fonts_scan_dir("FONTS:_Bullet_Outlines");
    fw_fonts_scan_dir("FONTS:");
    fw_fonts_scan_amiga_system();
#endif
}

/* ==================== Metrics, Kerning & Glyph Rendering ==================== */
static int calc_effective_pt(const FwTextAttr *a, char ch, char *out_ch)
{
    int sz = (a->size_pt >= 6 && a->size_pt <= 96) ? (int)a->size_pt : 12;
    if (a->position != FW_POS_NORMAL) sz = (sz * 7) / 10;
    if (a->case_mode == FW_CASE_ALLCAPS && islower((unsigned char)ch)) {
        ch = (char)toupper((unsigned char)ch);
    } else if (a->case_mode == FW_CASE_SMALLCAPS && islower((unsigned char)ch)) {
        ch = (char)toupper((unsigned char)ch);
        sz = (sz * 4) / 5;
    }
    if (out_ch) *out_ch = ch;
    return sz;
}

static const fw_amiga_strike_t *wb_select_strike(const fw_font_face_t *f, int target_px)
{
    int i, best = -1, best_diff = 999999;
    if (!f || f->wb_strike_count <= 0) return NULL;
    /* 1. Exact strike match */
    for (i = 0; i < f->wb_strike_count; i++) {
        if ((int)f->wb_strikes[i].ysize == target_px) return &f->wb_strikes[i];
    }
    /* 2. Smallest strike >= target_px within 1.5x (clean downsampling) */
    for (i = 0; i < f->wb_strike_count; i++) {
        int ys = (int)f->wb_strikes[i].ysize;
        if (ys >= target_px && ys * 2 <= target_px * 3) return &f->wb_strikes[i];
    }
    /* 3. Closest strike overall (tie-break larger) */
    for (i = 0; i < f->wb_strike_count; i++) {
        int ys = (int)f->wb_strikes[i].ysize;
        int d = abs(ys - target_px);
        if (d < best_diff || (d == best_diff && best >= 0 && ys > (int)f->wb_strikes[best].ysize)) {
            best_diff = d;
            best = i;
        }
    }
    return best >= 0 ? &f->wb_strikes[best] : &f->wb_strikes[0];
}

static void wb_glyph_metrics(const fw_amiga_strike_t *st, uint8_t cp,
                             int *out_bit_off, int *out_bit_w, int *out_space, int *out_kern)
{
    int idx = (cp >= st->lo_char && cp <= st->hi_char)
              ? (int)(cp - st->lo_char)
              : (int)(st->hi_char - st->lo_char + 1);
    const uint8_t *lp = st->char_loc + (size_t)idx * 4U;
    *out_bit_off = (int)fw_read_be16(lp);
    *out_bit_w   = (int)fw_read_be16(lp + 2);
    *out_space   = st->char_space ? (int)read_bes16(st->char_space + (size_t)idx * 2U) : (int)st->xsize;
    *out_kern    = st->char_kern  ? (int)read_bes16(st->char_kern  + (size_t)idx * 2U) : 0;
}

static int wb_render_glyph(const fw_font_face_t *f, uint8_t cp, int px_h, int wp, int ob,
                           uint8_t style_flags, gcache_slot_t *slot)
{
    const fw_amiga_strike_t *st = wb_select_strike(f, px_h);
    int bit_off, bit_w, space, kern, adv_strike;
    int bold = (style_flags & FW_STYLE_BOLD) != 0;
    int ys;

    if (!st || !st->char_data || !st->char_loc || st->ysize == 0) return 0;
    ys = (int)st->ysize;
    wb_glyph_metrics(st, cp, &bit_off, &bit_w, &space, &kern);
    adv_strike = space + kern;
    if (adv_strike < 0) adv_strike = 0;

    /* Crisp 1:1 native Workbench bitmap strike path */
    if (ys == px_h && wp == 100 && ob == 0) {
        int smear = bold ? (int)(st->bold_smear ? st->bold_smear : 1) : 0;
        int w = (bit_w > 0) ? (bit_w + smear) : 0;
        int h = ys;
        if (w > 0 && h > 0 && w <= 384 && h <= 280) {
            uint8_t *alpha = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
            if (alpha) {
                int y, x, s;
                for (y = 0; y < h; y++) {
                    const uint8_t *row = st->char_data + (size_t)y * (size_t)st->modulo;
                    uint8_t *dst = alpha + (size_t)y * (size_t)w;
                    for (x = 0; x < bit_w; x++) {
                        int b = bit_off + x;
                        if (b >= 0 && (b >> 3) < (int)st->modulo &&
                            (row[b >> 3] & (0x80 >> (b & 7)))) {
                            dst[x] = 255;
                            for (s = 1; s <= smear && x + s < w; s++) dst[x + s] = 255;
                        }
                    }
                }
                slot->alpha = alpha;
                slot->width = w;
                slot->height = h;
            }
        }
        slot->left = kern;
        slot->top = (int)st->baseline;
        slot->advance_x = adv_strike + smear;
        if (slot->advance_x < 1) slot->advance_x = 1;
        return 1;
    }

    /* Scaled / italic / width% path: pure-integer 4x4 supersampled box filter */
    {
        int out_h = px_h;
        int smear_px = bold ? ((px_h >= 22) ? (px_h / 15) : 1) : 0;
        int shear_pad = ob ? (px_h * ob) / 100 + 2 : 0;
        int den_x = ys * 100;
        int num_x = px_h * wp;
        int out_w_base = (bit_w > 0) ? ((bit_w * num_x + den_x / 2) / den_x) : 0;
        int out_w = (bit_w > 0) ? ((out_w_base > 0 ? out_w_base : 1) + shear_pad + smear_px) : 0;
        if (out_w > 384) out_w = 384;
        if (out_h > 280) out_h = 280;

        if (out_w > 0 && out_h > 0) {
            uint8_t *alpha = (uint8_t *)calloc((size_t)out_w * (size_t)out_h, 1);
            if (alpha) {
                int oy, ox, sy, sx;
                int bold_src = bold ? (int)(st->bold_smear ? st->bold_smear : 1) : 0;
                for (oy = 0; oy < out_h; oy++) {
                    uint8_t *dst = alpha + (size_t)oy * (size_t)out_w;
                    for (ox = 0; ox < out_w; ox++) {
                        int hits = 0;
                        for (sy = 0; sy < 4; sy++) {
                            int ysub = oy * 4 + sy;
                            int src_y = (ysub * ys) / (out_h * 4);
                            int shear_sub = ob ? (((out_h * 4 - ysub) * ob) / 100) : 0;
                            const uint8_t *row;
                            if (src_y < 0 || src_y >= ys) continue;
                            row = st->char_data + (size_t)src_y * (size_t)st->modulo;
                            for (sx = 0; sx < 4; sx++) {
                                int xsub = ox * 4 + sx - shear_sub;
                                int src_x, s, hit = 0;
                                if (xsub < 0) continue;
                                src_x = (int)(((int64_t)xsub * den_x) / ((int64_t)num_x * 4));
                                for (s = 0; s <= bold_src; s++) {
                                    int gx = src_x - s;
                                    if (gx >= 0 && gx < bit_w) {
                                        int b = bit_off + gx;
                                        if ((b >> 3) < (int)st->modulo &&
                                            (row[b >> 3] & (0x80 >> (b & 7)))) {
                                            hit = 1;
                                            break;
                                        }
                                    }
                                }
                                hits += hit;
                            }
                        }
                        if (hits > 0) dst[ox] = (uint8_t)((hits * 255 + 8) / 16);
                    }
                }
                slot->alpha = alpha;
                slot->width = out_w;
                slot->height = out_h;
            }
        }
        slot->left = (kern * num_x) / den_x;
        slot->top = ((int)st->baseline * px_h) / ys;
        slot->advance_x = (adv_strike * num_x + den_x / 2) / den_x + smear_px;
        if (slot->advance_x < 1) slot->advance_x = 1;
    }
    return 1;
}

int32_t fw_fonts_measure_char_dp(const FwTextAttr *a, char ch)
{
    const fw_font_face_t *f;
    char eff_ch = ch;
    int sz, wp, smear_dp = 0;

    if (!g_fonts_inited) fw_fonts_init();
    if (ch == '\t') return 360;
    sz = calc_effective_pt(a, ch, &eff_ch);
    wp = (a->width_pct >= 50 && a->width_pct <= 200) ? (int)a->width_pct : 100;

    if (a->font_id >= g_face_count || !g_faces[a->font_id].used || g_faces[a->font_id].kind == FW_FONTTYPE_BITMAP) {
        int adv = fw_glyph_adv_em100((int)a->font_id, (unsigned char)eff_ch);
        if (a->style_flags & FW_STYLE_BOLD) adv += 10;
        return (int32_t)((sz * adv * wp) / 1000);
    }

    f = &g_faces[a->font_id];
    if (a->style_flags & FW_STYLE_BOLD) smear_dp = (sz >= 22) ? (sz / 15) * 10 : 10;

    if (f->kind == FW_FONTTYPE_TRUETYPE || f->kind == FW_FONTTYPE_OPENTYPE) {
        uint16_t gid = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, (uint8_t)eff_ch);
        int32_t raw_adv = sfnt_hmtx_adv(f, gid);
        return (int32_t)(((int64_t)raw_adv * sz * 10 * wp) / ((int64_t)f->upem * 100)) + smear_dp;
    }
    if (f->kind == FW_FONTTYPE_INTELLIFONT) {
        const uint8_t *ge = cgif_find_glyph(f, (uint8_t)eff_ch);
        int32_t raw_adv = ge ? (int32_t)read_bes16(ge + 2) : (f->upem / 2);
        return (int32_t)(((int64_t)raw_adv * sz * 10 * wp) / ((int64_t)f->upem * 100)) + smear_dp;
    }
    if (f->kind == FW_FONTTYPE_AMIGAFONT) {
        const fw_amiga_strike_t *st = wb_select_strike(f, sz);
        if (st && st->ysize > 0 && st->char_loc) {
            int bit_off, bit_w, space, kern, adv;
            wb_glyph_metrics(st, (uint8_t)eff_ch, &bit_off, &bit_w, &space, &kern);
            adv = space + kern;
            if (adv < 0) adv = 0;
            return (int32_t)(((int64_t)adv * sz * 10 * wp) / ((int64_t)st->ysize * 100)) + smear_dp;
        }
    }
    return (int32_t)((sz * 55 * wp) / 1000) + smear_dp;
}

int32_t fw_fonts_kern_dp(const FwTextAttr *a, char prev_ch, char ch)
{
    const fw_font_face_t *f;
    int32_t kv = 0;
    int sz;
    if (!g_fonts_inited) fw_fonts_init();
    if (!prev_ch || !ch || a->font_id >= g_face_count) return 0;
    f = &g_faces[a->font_id];
    if (f->kind == FW_FONTTYPE_BITMAP || f->kind == FW_FONTTYPE_AMIGAFONT) return 0;
    sz = calc_effective_pt(a, ch, NULL);
    if (f->kind == FW_FONTTYPE_TRUETYPE || f->kind == FW_FONTTYPE_OPENTYPE) {
        uint16_t lg = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, (uint8_t)prev_ch);
        uint16_t rg = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, (uint8_t)ch);
        if (lg && rg) kv = sfnt_kern_pair(f, lg, rg);
    } else if (f->kind == FW_FONTTYPE_INTELLIFONT) {
        kv = cgif_kern_pair(f, (uint8_t)prev_ch, (uint8_t)ch);
    }
    if (!kv) return 0;
    return (int32_t)(((int64_t)kv * sz * 10) / (int64_t)(f->upem ? f->upem : 1000));
}

int fw_fonts_render_glyph(const FwTextAttr *a, char ch, int zoom_pct, FwGlyphBitmap *out)
{
    fw_font_face_t *f;
    char eff_ch = ch;
    int sz, px_h, wp, ob;
    gcache_slot_t *slot;
    int32_t adv_px = 0, shear = 0;
    int xmul4;

    if (!g_fonts_inited) fw_fonts_init();
    if (!out || a->font_id >= g_face_count || !g_faces[a->font_id].used) return 0;
    f = &g_faces[a->font_id];
    if (f->kind == FW_FONTTYPE_BITMAP) return 0;

    sz = calc_effective_pt(a, ch, &eff_ch);
    px_h = (sz * zoom_pct) / 100;
    if (px_h < 6) px_h = 6;
    if (px_h > 280) px_h = 280;
    wp = (a->width_pct >= 50 && a->width_pct <= 200) ? (int)a->width_pct : 100;
    ob = (a->style_flags & FW_STYLE_ITALIC) ? (a->oblique_pct ? (int)a->oblique_pct : 15) : 0;

    if (!f->cache) {
        f->cache = (gcache_t *)calloc(1, sizeof(gcache_t));
        if (!f->cache) return 0;
    }

    slot = gc_find(f->cache, (uint8_t)eff_ch, (uint16_t)px_h, a->style_flags, (uint8_t)wp, (uint8_t)ob);
    if (slot) {
        out->left = slot->left;
        out->top = slot->top;
        out->width = slot->width;
        out->height = slot->height;
        out->advance_x = slot->advance_x;
        out->alpha = slot->alpha;
        return 1;
    }

    slot = gc_alloc(f->cache, (uint8_t)eff_ch, (uint16_t)px_h, a->style_flags, (uint8_t)wp, (uint8_t)ob);
    if (!slot) return 0;

    if (f->kind == FW_FONTTYPE_AMIGAFONT) {
        if (wb_render_glyph(f, (uint8_t)eff_ch, px_h, wp, ob, a->style_flags, slot)) {
            out->left = slot->left;
            out->top = slot->top;
            out->width = slot->width;
            out->height = slot->height;
            out->advance_x = slot->advance_x;
            out->alpha = slot->alpha;
            return 1;
        }
        return 0;
    }

    xmul4 = (wp * 4) / 100;
    if (xmul4 < 2) xmul4 = 2;
    shear = (ob * 256) / 100;

#ifdef __AMIGA__
    if (f->kind == FW_FONTTYPE_BULLET && f->bullet_ge && BulletBase) {
        struct GlyphMap *gm = NULL;
        struct TagItem stags[3], otags[2];
        stags[0].ti_Tag = OT_PointHeight; stags[0].ti_Data = (ULONG)px_h << 16;
        stags[1].ti_Tag = OT_GlyphCode;   stags[1].ti_Data = (ULONG)(uint8_t)eff_ch;
        stags[2].ti_Tag = TAG_DONE;       stags[2].ti_Data = 0;
        SetInfoA((struct GlyphEngine *)f->bullet_ge, stags);
        otags[0].ti_Tag = OT_GlyphMap;    otags[0].ti_Data = (ULONG)&gm;
        otags[1].ti_Tag = TAG_DONE;       otags[1].ti_Data = 0;
        if (ObtainInfoA((struct GlyphEngine *)f->bullet_ge, otags) == 0 && gm && gm->glm_BitMap) {
            int bw = gm->glm_BlackWidth, bh = gm->glm_BlackHeight;
            if (bw > 0 && bh > 0 && bw <= 384 && bh <= 384) {
                uint8_t *alpha = (uint8_t *)calloc((size_t)bw * (size_t)bh, 1);
                if (alpha) {
                    int y, x;
                    for (y = 0; y < bh; y++) {
                        const uint8_t *src = gm->glm_BitMap + (size_t)(gm->glm_BlackTop + y) * gm->glm_BMModulo;
                        for (x = 0; x < bw; x++) {
                            int sx = gm->glm_BlackLeft + x;
                            if (src[sx >> 3] & (0x80 >> (sx & 7))) alpha[y * bw + x] = 255;
                        }
                    }
                    slot->alpha = alpha;
                    slot->width = bw;
                    slot->height = bh;
                    slot->left = (int)(gm->glm_BlackLeft - (gm->glm_XOrigin >> 16));
                    slot->top  = (int)((gm->glm_YOrigin >> 16) - gm->glm_BlackTop);
                }
            }
            slot->advance_x = (int)((gm->glm_Width * px_h + 32768) >> 16);
            ReleaseInfoA((struct GlyphEngine *)f->bullet_ge, otags);
            out->left = slot->left; out->top = slot->top;
            out->width = slot->width; out->height = slot->height;
            out->advance_x = slot->advance_x; out->alpha = slot->alpha;
            return 1;
        }
    }
#endif

    {
        aa_canvas_t cv;
        aa_init(&cv);
        if (f->kind == FW_FONTTYPE_TRUETYPE) {
            uint16_t gid = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, (uint8_t)eff_ch);
            ttf_xform_t xf = { 65536, 0, 0, 65536, 0, 0 };
            adv_px = (int32_t)(((int64_t)sfnt_hmtx_adv(f, gid) * px_h * wp) / ((int64_t)f->upem * 100));
            if (gid) ttf_emit_glyph(f, gid, &xf, px_h, xmul4, shear, &cv, 0);
        } else if (f->kind == FW_FONTTYPE_OPENTYPE) {
            uint16_t gid = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, (uint8_t)eff_ch);
            const uint8_t *cs = NULL;
            uint32_t cs_len = 0;
            adv_px = (int32_t)(((int64_t)sfnt_hmtx_adv(f, gid) * px_h * wp) / ((int64_t)f->upem * 100));
            if (gid && cff_index_item(&f->cff_cs, gid, &cs, &cs_len)) {
                t2_state_t st;
                memset(&st, 0, sizeof(st));
                st.f = f;
                st.lsubrs = f->cff_is_cid ? &f->cff_fds[cff_fdselect_lookup(f, gid) % CFF_MAX_FDS].lsubrs
                                          : &f->cff_lsubrs;
                st.cv = &cv;
                st.px = px_h;
                st.xmul4 = xmul4;
                st.shear = shear;
                t2_exec(&st, cs, cs_len, 0);
                aa_close(&cv);
            }
        } else if (f->kind == FW_FONTTYPE_INTELLIFONT) {
            const uint8_t *ge = cgif_find_glyph(f, (uint8_t)eff_ch);
            if (ge) {
                int32_t raw_adv = (int32_t)read_bes16(ge + 2);
                uint16_t ncmds = fw_read_be16(ge + 4);
                uint32_t off = fw_read_be32(ge + 8);
                uint16_t i;
                adv_px = (int32_t)(((int64_t)raw_adv * px_h * wp) / ((int64_t)f->upem * 100));
                for (i = 0; i < ncmds && off < f->len; i++) {
                    uint8_t op = f->raw[off++];
                    if (op == 0) break;
                    if ((op == 1 || op == 2) && off + 4 <= f->len) {
                        int32_t gx = read_bes16(f->raw + off);
                        int32_t gy = read_bes16(f->raw + off + 2);
                        int32_t sx = (int32_t)(((int64_t)gx * 64 * xmul4 * px_h) / (int64_t)f->upem) +
                                     (int32_t)(((int64_t)gy * shear * px_h) / (int64_t)f->upem);
                        int32_t sy = (int32_t)(-((int64_t)gy * 256 * px_h) / (int64_t)f->upem);
                        off += 4;
                        if (op == 1) aa_moveto(&cv, sx, sy);
                        else aa_lineto(&cv, sx, sy);
                    } else if (op == 3 && off + 8 <= f->len) {
                        int32_t cx = read_bes16(f->raw + off), cy = read_bes16(f->raw + off + 2);
                        int32_t ex = read_bes16(f->raw + off + 4), ey = read_bes16(f->raw + off + 6);
                        off += 8;
                        aa_quadto(&cv,
                            (int32_t)(((int64_t)cx * 64 * xmul4 * px_h) / (int64_t)f->upem) + (int32_t)(((int64_t)cy * shear * px_h) / (int64_t)f->upem),
                            (int32_t)(-((int64_t)cy * 256 * px_h) / (int64_t)f->upem),
                            (int32_t)(((int64_t)ex * 64 * xmul4 * px_h) / (int64_t)f->upem) + (int32_t)(((int64_t)ey * shear * px_h) / (int64_t)f->upem),
                            (int32_t)(-((int64_t)ey * 256 * px_h) / (int64_t)f->upem), 0);
                    } else if (op == 4) {
                        aa_close(&cv);
                    } else {
                        break;
                    }
                }
                aa_close(&cv);
            } else {
                adv_px = (px_h * 2) / 5;
            }
        }
        aa_rasterize(&cv, adv_px, px_h, a->style_flags, slot);
        aa_free(&cv);
    }

    out->left = slot->left;
    out->top = slot->top;
    out->width = slot->width;
    out->height = slot->height;
    out->advance_x = slot->advance_x;
    out->alpha = slot->alpha;
    return 1;
}
