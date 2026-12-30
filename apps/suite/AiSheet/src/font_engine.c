#include "aisheet.h"
#include "font_data.h"
#include "font_engine.h"

#ifdef __AMIGA__
#include <proto/dos.h>
#include <dos/dos.h>
#else
#include <dirent.h>
#endif

static uint16_t as_read_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t as_read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}
static int32_t as_read_be32s(const uint8_t *p)
{
    return (int32_t)as_read_be32(p);
}

typedef struct AsDirEnt { char name[128]; int is_dir; } AsDirEnt;
static int as_list_dir_fonts(const char *dir, AsDirEnt *ents, int max_ents)
{
    int n = 0;
#ifdef __AMIGA__
    BPTR lock = Lock((CONST_STRPTR)dir, ACCESS_READ);
    if (!lock) return 0;
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (fib && Examine(lock, fib)) {
        while (ExNext(lock, fib) && n < max_ents) {
            as_strlcpy(ents[n].name, (const char *)fib->fib_FileName, sizeof(ents[n].name));
            ents[n].is_dir = (fib->fib_DirEntryType > 0) ? 1 : 0;
            n++;
        }
    }
    if (fib) FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
#else
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < max_ents) {
        if (de->d_name[0] == '.') continue;
        as_strlcpy(ents[n].name, de->d_name, sizeof(ents[n].name));
        ents[n].is_dir = 0;
        n++;
    }
    closedir(d);
#endif
    return n;
}


#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __AMIGA__
#include <proto/exec.h>
#include <proto/bullet.h>
#include <diskfont/diskfonttag.h>
#include <diskfont/glyph.h>
#include <utility/tagitem.h>
#endif

/* Clean-room outline font engine supporting:
 *   1. TrueType (.ttf / .ttc, SFNT 0x00010000 / 'true' / 'ttcf', simple + compound glyf)
 *   2. OpenType CFF (.otf, SFNT 'OTTO', Type 2 CharString stack interpreter)
 *   3. Compugraphic Intellifont (.otag + CGIF v1 / CGI2 v2 .type files)
 *   4. Native AmigaOS bullet.library v39+ bridge for classic FAIS Intellifont files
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

#define AS_GCACHE_SLOTS 128

typedef struct gcache_t {
    gcache_slot_t slots[AS_GCACHE_SLOTS];
    uint32_t      tick;
} gcache_t;

static void gc_clear(gcache_t *gc)
{
    int i;
    for (i = 0; i < AS_GCACHE_SLOTS; i++) {
        free(gc->slots[i].alpha);
    }
    memset(gc, 0, sizeof(*gc));
}

static gcache_slot_t *gc_find(gcache_t *gc, uint32_t cp, uint16_t px, uint8_t style,
                              uint8_t wp, uint8_t ob)
{
    int i;
    for (i = 0; i < AS_GCACHE_SLOTS; i++) {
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
    for (i = 0; i < AS_GCACHE_SLOTS; i++) {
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

    if (style & AS_STYLE_BOLD) {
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

typedef struct as_font_face {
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
    uint8_t  is_bold;
    uint8_t  is_italic;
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
    /* Native Amiga bullet.library handle */
#ifdef __AMIGA__
    void    *bullet_ge;
    uint8_t *bullet_otag_raw;
    char     bullet_otag_path[256];
#endif
    void    *wb_handle;
    int      wb_size;
    gcache_t cache;
} as_font_face_t;

static as_font_face_t g_faces[AS_MAX_FONTS];
static int g_face_count = 0;
static int g_fonts_inited = 0;

#ifdef __AMIGA__
struct Library *BulletBase = NULL;
#endif

static int16_t read_bes16(const uint8_t *p)
{
    return (int16_t)as_read_be16(p);
}

static uint32_t sfnt_find_table(const uint8_t *data, size_t len, uint32_t dir_off,
                                const char *tag4, sfnt_tbl_t *out)
{
    uint16_t ntables, i;
    if (!data || (size_t)dir_off + 12 > len) return 0;
    ntables = as_read_be16(data + dir_off + 4);
    for (i = 0; i < ntables; i++) {
        size_t rec = (size_t)dir_off + 12 + (size_t)i * 16;
        if (rec + 16 > len) break;
        if (memcmp(data + rec, tag4, 4) == 0) {
            uint32_t off = as_read_be32(data + rec + 8);
            uint32_t tlen = as_read_be32(data + rec + 12);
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
    nsub = as_read_be16(cmap + 2);
    for (i = 0; i < nsub; i++) {
        uint32_t r = 4U + (uint32_t)i * 8U;
        uint16_t pid, eid, fmt;
        uint32_t soff;
        if (r + 8U > clen) break;
        pid = as_read_be16(cmap + r);
        eid = as_read_be16(cmap + r + 2);
        soff = as_read_be32(cmap + r + 4);
        if (soff + 4 > clen) continue;
        fmt = as_read_be16(cmap + soff);
        if (fmt == 12 && (pid == 3 || pid == 0)) sub12 = soff;
        else if (fmt == 4 && pid == 3 && (eid == 1 || eid == 10)) sub4 = soff;
        else if (fmt == 4 && pid == 0 && !sub4) sub4 = soff;
        else if (fmt == 6 && !sub6) sub6 = soff;
        else if (fmt == 0 && !sub0) sub0 = soff;
    }
    if (sub12 && sub12 + 16 <= clen) {
        uint32_t ng = as_read_be32(cmap + sub12 + 12);
        int lo = 0, hi = (int)ng - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            uint32_t g = sub12 + 16U + (uint32_t)mid * 12U;
            uint32_t sc, ec, sg;
            if (g + 12 > clen) break;
            sc = as_read_be32(cmap + g);
            ec = as_read_be32(cmap + g + 4);
            sg = as_read_be32(cmap + g + 8);
            if (cp < sc) hi = mid - 1;
            else if (cp > ec) lo = mid + 1;
            else return (uint16_t)(sg + (cp - sc));
        }
    }
    if (sub4 && sub4 + 14 <= clen && cp <= 0xFFFFU) {
        const uint8_t *t = cmap + sub4;
        uint32_t tlen = as_read_be16(t + 2);
        uint16_t segCount;
        uint32_t endC, startC, idDelta, idRange;
        int lo, hi;
        if (sub4 + tlen > clen) tlen = clen - sub4;
        segCount = (uint16_t)(as_read_be16(t + 6) >> 1);
        endC = 14;
        startC = endC + (uint32_t)segCount * 2U + 2U;
        idDelta = startC + (uint32_t)segCount * 2U;
        idRange = idDelta + (uint32_t)segCount * 2U;
        if (idRange + (uint32_t)segCount * 2U <= tlen) {
            lo = 0; hi = (int)segCount - 1;
            while (lo <= hi) {
                int mid = (lo + hi) >> 1;
                uint16_t ec = as_read_be16(t + endC + (uint32_t)mid * 2U);
                uint16_t sc, ro, gid;
                int16_t delta;
                if (cp > ec) { lo = mid + 1; continue; }
                sc = as_read_be16(t + startC + (uint32_t)mid * 2U);
                if (cp < sc) { hi = mid - 1; continue; }
                delta = read_bes16(t + idDelta + (uint32_t)mid * 2U);
                ro = as_read_be16(t + idRange + (uint32_t)mid * 2U);
                if (ro == 0) return (uint16_t)(cp + (uint32_t)delta);
                if (idRange + (uint32_t)mid * 2U + ro + (cp - sc) * 2U + 2U <= tlen) {
                    gid = as_read_be16(t + idRange + (uint32_t)mid * 2U + ro + (cp - sc) * 2U);
                    if (gid != 0) return (uint16_t)(gid + (uint32_t)delta);
                }
                return 0;
            }
        }
    }
    if (sub6 && sub6 + 10 <= clen && cp <= 0xFFFFU) {
        uint16_t first = as_read_be16(cmap + sub6 + 6);
        uint16_t cnt = as_read_be16(cmap + sub6 + 8);
        if (cp >= first && (cp - first) < cnt) {
            uint32_t pos = sub6 + 10U + (cp - first) * 2U;
            if (pos + 2 <= clen) return as_read_be16(cmap + pos);
        }
    }
    if (sub0 && sub0 + 262 <= clen && cp < 256) {
        return cmap[sub0 + 6 + cp];
    }
    return 0;
}

static int32_t sfnt_hmtx_adv(const as_font_face_t *f, uint16_t gid)
{
    uint32_t off;
    if (!f->hmtx.len || f->num_hmetrics == 0) return f->upem / 2;
    if (gid >= f->num_hmetrics) gid = (uint16_t)(f->num_hmetrics - 1);
    off = (uint32_t)gid * 4U;
    if (off + 2 > f->hmtx.len) return f->upem / 2;
    return (int32_t)as_read_be16(f->raw + f->hmtx.off + off);
}

static int32_t sfnt_kern_pair(const as_font_face_t *f, uint16_t lg, uint16_t rg)
{
    uint32_t off, klen, i;
    uint16_t ntables;
    if (!f->kern.len || f->kern.len < 4) return 0;
    klen = f->kern.len;
    ntables = as_read_be16(f->raw + f->kern.off + 2);
    off = 4;
    for (i = 0; i < ntables && off + 6 <= klen; i++) {
        const uint8_t *st = f->raw + f->kern.off + off;
        uint16_t slen = as_read_be16(st + 2);
        uint16_t cov = as_read_be16(st + 4);
        if (slen < 6 || off + slen > klen) break;
        if ((cov >> 8) == 0 && (cov & 1) && slen >= 14) {
            uint16_t npairs = as_read_be16(st + 6);
            uint32_t key = ((uint32_t)lg << 16) | (uint32_t)rg;
            int lo = 0, hi = (int)npairs - 1;
            while (lo <= hi) {
                int mid = (lo + hi) >> 1;
                uint32_t po = 14U + (uint32_t)mid * 6U;
                uint32_t ek;
                if (po + 6 > slen) break;
                ek = as_read_be32(st + po);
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
    count = as_read_be16(nt + 2);
    str_off = as_read_be16(nt + 4);
    for (i = 0; i < count; i++) {
        uint32_t r = 6U + (uint32_t)i * 12U;
        uint16_t pid, nid, slen, soff;
        if (r + 12 > nlen) break;
        pid = as_read_be16(nt + r);
        nid = as_read_be16(nt + r + 6);
        slen = as_read_be16(nt + r + 8);
        soff = as_read_be16(nt + r + 10);
        if (nid != target_id || (uint32_t)str_off + soff + slen > nlen) continue;
        if (pid == 3 && slen >= 2) {
            size_t o = 0;
            uint32_t p;
            for (p = 0; p + 1 < slen && o + 1 < cap; p += 2) {
                uint16_t wc = as_read_be16(nt + str_off + soff + p);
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
static int ttf_glyph_span(const as_font_face_t *f, uint16_t gid, uint32_t *out_off, uint32_t *out_len)
{
    uint32_t a, b;
    if (!f->loca.len || !f->glyf.len || gid >= f->num_glyphs) return 0;
    if (f->loca_fmt == 0) {
        if ((uint32_t)(gid + 2) * 2U > f->loca.len) return 0;
        a = (uint32_t)as_read_be16(f->raw + f->loca.off + (uint32_t)gid * 2U) * 2U;
        b = (uint32_t)as_read_be16(f->raw + f->loca.off + (uint32_t)(gid + 1) * 2U) * 2U;
    } else {
        if ((uint32_t)(gid + 2) * 4U > f->loca.len) return 0;
        a = as_read_be32(f->raw + f->loca.off + (uint32_t)gid * 4U);
        b = as_read_be32(f->raw + f->loca.off + (uint32_t)(gid + 1) * 4U);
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

static void ttf_emit_pt(const as_font_face_t *f, int32_t x, int32_t y,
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

static void ttf_emit_glyph(const as_font_face_t *f, uint16_t gid, const ttf_xform_t *xf,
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
        npts = (uint16_t)(as_read_be16(g + 10 + (uint32_t)(ncont - 1) * 2U) + 1);
        if (npts > 512) return;
        ins_len = as_read_be16(g + 10 + (uint32_t)ncont * 2U);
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
            int end = (int)as_read_be16(g + 10 + (uint32_t)c * 2U);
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
            fl = as_read_be16(g + p); p += 2;
            cgid = as_read_be16(g + p); p += 2;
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
    cnt = as_read_be16(base + off);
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
            if (nargs < 48) args[nargs++] = as_read_be32s(d + p);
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

static int cff_fdselect_lookup(const as_font_face_t *f, uint16_t gid)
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
        uint16_t nr = as_read_be16(base + off), i;
        off += 2;
        for (i = 0; i < nr && off + 5 <= len; i++) {
            uint16_t first = as_read_be16(base + off);
            uint8_t fd = base[off + 2];
            uint16_t next = as_read_be16(base + off + 3);
            if (gid >= first && gid < next) return fd;
            off += 3;
        }
    }
    return 0;
}

typedef struct t2_state {
    const as_font_face_t *f;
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
            if (st->sp < 64) st->stk[st->sp++] = as_read_be32s(cs + p);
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
static const uint8_t *cgif_find_glyph(const as_font_face_t *f, uint32_t cp)
{
    uint32_t tbl = f->if_hdr_sz;
    int lo = 0, hi = (int)f->num_glyphs - 1;
    uint16_t i;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint32_t off = tbl + (uint32_t)mid * 12U;
        uint16_t ec;
        if (off + 12U > f->len) break;
        ec = as_read_be16(f->raw + off);
        if (ec == (uint16_t)cp) return f->raw + off;
        if (ec < (uint16_t)cp) lo = mid + 1;
        else hi = mid - 1;
    }
    for (i = 0; i < f->num_glyphs && tbl + (uint32_t)(i + 1) * 12U <= f->len; i++) {
        const uint8_t *e = f->raw + tbl + (uint32_t)i * 12U;
        if (as_read_be16(e) == (uint16_t)cp) return e;
    }
    return NULL;
}

static int32_t cgif_kern_pair(const as_font_face_t *f, uint32_t lcp, uint32_t rcp)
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
        ek = as_read_be32(f->raw + off);
        if (ek == key) return (int32_t)read_bes16(f->raw + off + 4);
        if (ek < key) lo = mid + 1;
        else hi = mid - 1;
    }
    return 0;
}

/* ==================== .otag Tag-List Parser ==================== */
#define AS_OTAG_ID_STD   0x80000001U /* Real AmigaOS OT_FileIdent (TAG_USER | 1) */
#define AS_OTAG_ID_ALT   0x80001001U /* Alternate OT_Level1 ID */
#define AS_OT_INDIRECT_STD 0x00008000U
#define AS_OT_INDIRECT_ALT 0x00010000U
#define AS_OT_FILEIDENT_STD 0x80000001U
#define AS_OT_ENGINE_STD    0x80000002U
#define AS_OT_FAMILY_STD    0x80000003U
#define AS_OT_ISFIXED_STD   0x8000000BU
#define AS_OT_FILEIDENT_ALT 0x80000100U
#define AS_OT_ENGINE_ALT    0x80000101U
#define AS_OT_FAMILY_ALT    0x80000102U
#define AS_OT_ISFIXED_ALT   0x80000107U

static int is_otag_magic(uint32_t m)
{
    return (m == AS_OTAG_ID_STD || m == AS_OTAG_ID_ALT);
}

static int parse_otag_buf(const uint8_t *buf, size_t len,
                          char *eng, size_t eng_sz,
                          char *fam, size_t fam_sz,
                          char *file_ref, size_t ref_sz,
                          int *is_fixed)
{
    size_t pos = 0;
    if (!buf || len < 16) return 0;
    if (!is_otag_magic(as_read_be32(buf))) return 0;
    pos = 8;
    while (pos + 8 <= len) {
        uint32_t tag = as_read_be32(buf + pos);
        uint32_t val = as_read_be32(buf + pos + 4);
        pos += 8;
        if (tag == 0) break;
        if ((tag == (AS_OT_ENGINE_STD | AS_OT_INDIRECT_STD) ||
             tag == (AS_OT_ENGINE_ALT | AS_OT_INDIRECT_ALT)) && val < len && eng) {
            as_strlcpy(eng, (const char *)(buf + val), eng_sz);
        } else if ((tag == (AS_OT_FAMILY_STD | AS_OT_INDIRECT_STD) ||
                    tag == (AS_OT_FAMILY_ALT | AS_OT_INDIRECT_ALT)) && val < len && fam) {
            as_strlcpy(fam, (const char *)(buf + val), fam_sz);
        } else if ((tag == (AS_OT_FILEIDENT_STD | AS_OT_INDIRECT_STD) ||
                    tag == (AS_OT_FILEIDENT_ALT | AS_OT_INDIRECT_ALT)) && val < len && file_ref) {
            as_strlcpy(file_ref, (const char *)(buf + val), ref_sz);
        } else if ((tag == AS_OT_ISFIXED_STD || tag == AS_OT_ISFIXED_ALT) && is_fixed) {
            *is_fixed = (val != 0);
        }
    }
    return 1;
}

/* ==================== Built-in & Font Registry ==================== */
static void free_face(as_font_face_t *f)
{
    if (!f || !f->used) return;
#ifdef __AMIGA__
    if (f->bullet_ge && BulletBase) {
        CloseEngine((struct GlyphEngine *)f->bullet_ge);
        f->bullet_ge = NULL;
    }
    free(f->bullet_otag_raw);
    f->bullet_otag_raw = NULL;
#endif
    if (f->wb_handle) {
        as_plat_wb_font_close(f->wb_handle);
        f->wb_handle = NULL;
    }
    gc_clear(&f->cache);
    free(f->raw);
    memset(f, 0, sizeof(*f));
}

void as_fonts_init(void)
{
    static const char *const builtin_names[4] = { "SoftSerif", "SoftSans", "Topaz", "Courier" };
    int i;
    if (g_fonts_inited) return;
    memset(g_faces, 0, sizeof(g_faces));
    for (i = 0; i < 4; i++) {
        g_faces[i].used = 1;
        g_faces[i].kind = AS_FONTTYPE_BITMAP;
        g_faces[i].upem = 1000;
        g_faces[i].ascender = 800;
        g_faces[i].descender = -200;
        g_faces[i].is_fixed = (uint8_t)(i >= 2);
        as_strlcpy(g_faces[i].name, builtin_names[i], sizeof(g_faces[i].name));
    }
    g_face_count = 4;
    g_fonts_inited = 1;
}

void as_fonts_shutdown(void)
{
    int i;
    for (i = 0; i < g_face_count; i++) free_face(&g_faces[i]);
    g_face_count = 0;
    g_fonts_inited = 0;
#ifdef __AMIGA__
    if (BulletBase) { CloseLibrary(BulletBase); BulletBase = NULL; }
#endif
}

int as_fonts_count(void)
{
    if (!g_fonts_inited) as_fonts_init();
    return g_face_count;
}

int as_fonts_get_info(int font_id, AsFontInfo *out)
{
    const as_font_face_t *f;
    if (!g_fonts_inited) as_fonts_init();
    if (!out || font_id < 0 || font_id >= g_face_count || !g_faces[font_id].used) return 0;
    f = &g_faces[font_id];
    out->id = font_id;
    out->kind = f->kind;
    out->upem = f->upem;
    out->ascender = f->ascender;
    out->descender = f->descender;
    out->is_fixed = f->is_fixed;
    out->is_bold = f->is_bold;
    out->is_italic = f->is_italic;
    out->num_glyphs = f->num_glyphs;
    out->wb_size = f->wb_size;
    as_strlcpy(out->name, f->name, sizeof(out->name));
    as_strlcpy(out->path, f->path, sizeof(out->path));
    return 1;
}

const char *as_fonts_name(int font_id)
{
    if (!g_fonts_inited) as_fonts_init();
    if (font_id >= 0 && font_id < g_face_count && g_faces[font_id].used) {
        return g_faces[font_id].name;
    }
    return "SoftSerif";
}

const char *as_fonts_kind_tag(int kind)
{
    switch (kind) {
        case AS_FONTTYPE_TRUETYPE:    return "TTF";
        case AS_FONTTYPE_OPENTYPE:    return "OTF";
        case AS_FONTTYPE_INTELLIFONT: return "IF";
        case AS_FONTTYPE_BULLET:      return "BUL";
        case AS_FONTTYPE_WORKBENCH:   return "WB";
        default:                      return "BMP";
    }
}

int as_fonts_is_outline(int font_id)
{
    if (!g_fonts_inited) as_fonts_init();
    if (font_id >= 0 && font_id < g_face_count && g_faces[font_id].used) {
        return g_faces[font_id].kind != AS_FONTTYPE_BITMAP;
    }
    return 0;
}

int as_fonts_find_by_name(const char *name)
{
    int i, fallback = -1;
    if (!g_fonts_inited) as_fonts_init();
    if (!name || !*name) return -1;
    for (i = 0; i < g_face_count; i++) {
        if (g_faces[i].used && as_strcasecmp(g_faces[i].name, name) == 0) return i;
    }
    for (i = 0; i < g_face_count; i++) {
        if (!g_faces[i].used) continue;
        const char *fn = g_faces[i].name;
        const char *p = fn;
        size_t nlen = strlen(name);
        int matched = 0;
        while (*p) {
            if (as_strncasecmp(p, name, nlen) == 0) { matched = 1; break; }
            p++;
        }
        if (!matched) continue;
        int is_styled = (strstr(fn, "Bold") || strstr(fn, "Oblique") ||
                         strstr(fn, "Italic") || strstr(fn, "bold") ||
                         strstr(fn, "oblique") || strstr(fn, "italic") ||
                         strstr(fn, "Mono") || strstr(fn, "Condensed"));
        if (!is_styled) return i;
        if (fallback < 0) fallback = i;
    }
    return fallback;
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
    as_strlcpy(out, b, cap);
    dot = strrchr(out, '.');
    if (dot) *dot = '\0';
}

static int load_sfnt_into(as_font_face_t *f, uint8_t *buf, size_t len, const char *path, const char *override_name)
{
    uint32_t dir_off = 0, sig;
    sfnt_tbl_t head_t = {0}, maxp_t = {0}, hhea_t = {0}, os2_t = {0};

    if (len < 12) return 0;
    sig = as_read_be32(buf);
    if (sig == 0x74746366U && len >= 16) { /* 'ttcf' TrueType Collection -> face 0 */
        dir_off = as_read_be32(buf + 12);
        if ((size_t)dir_off + 12 > len) return 0;
        sig = as_read_be32(buf + dir_off);
    }
    if (sig != 0x00010000U && sig != 0x74727565U && sig != 0x4F54544FU) return 0;

    f->raw = buf;
    f->len = len;
    f->kind = (sig == 0x4F54544FU) ? AS_FONTTYPE_OPENTYPE : AS_FONTTYPE_TRUETYPE;
    if (!sfnt_find_table(buf, len, dir_off, "head", &head_t) || head_t.len < 52) return 0;
    if (!sfnt_find_table(buf, len, dir_off, "maxp", &maxp_t) || maxp_t.len < 6) return 0;
    if (!sfnt_find_table(buf, len, dir_off, "hhea", &hhea_t) || hhea_t.len < 36) return 0;
    if (!sfnt_find_table(buf, len, dir_off, "cmap", &f->cmap)) return 0;
    sfnt_find_table(buf, len, dir_off, "hmtx", &f->hmtx);
    sfnt_find_table(buf, len, dir_off, "kern", &f->kern);
    sfnt_find_table(buf, len, dir_off, "name", &f->name_tbl);
    sfnt_find_table(buf, len, dir_off, "post", &f->post);

    f->upem = as_read_be16(buf + head_t.off + 18);
    if (!f->upem) f->upem = 1000;
    f->loca_fmt = as_read_be16(buf + head_t.off + 50);
    f->num_glyphs = as_read_be16(buf + maxp_t.off + 4);
    f->ascender = read_bes16(buf + hhea_t.off + 4);
    f->descender = read_bes16(buf + hhea_t.off + 6);
    f->num_hmetrics = as_read_be16(buf + hhea_t.off + 34);
    if (f->post.len >= 16) f->is_fixed = (uint8_t)(as_read_be32(buf + f->post.off + 12) != 0);
    if (sfnt_find_table(buf, len, dir_off, "OS/2", &os2_t) && os2_t.len >= 72) {
        uint16_t weight = as_read_be16(buf + os2_t.off + 4);
        uint16_t fsel   = as_read_be16(buf + os2_t.off + 62);
        int16_t  tasc   = read_bes16(buf + os2_t.off + 68);
        int16_t  tdesc  = read_bes16(buf + os2_t.off + 70);
        if (weight >= 600 || (fsel & 32)) f->is_bold = 1;
        if (fsel & 1) f->is_italic = 1;
        if (tasc > 0 && f->ascender <= 0) f->ascender = tasc;
        if (tdesc < 0 && f->descender >= 0) f->descender = tdesc;
    }

    if (f->kind == AS_FONTTYPE_TRUETYPE) {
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
        as_strlcpy(f->name, override_name, sizeof(f->name));
    } else if (f->name_tbl.len > 6) {
        sfnt_read_name(buf + f->name_tbl.off, f->name_tbl.len, 1, f->name, sizeof(f->name));
    }
    if (!f->name[0]) base_no_ext(path, f->name, sizeof(f->name));
    as_strlcpy(f->path, path, sizeof(f->path));
    return 1;
}

static int load_cgif_into(as_font_face_t *f, uint8_t *buf, size_t len, const char *path, const char *override_name)
{
    int is_v2;
    if (len < 12) return 0;
    is_v2 = (memcmp(buf, "CGI2", 4) == 0);
    if (!is_v2 && memcmp(buf, "CGIF", 4) != 0) return 0;
    if (is_v2 && len < 20) return 0;

    f->raw = buf;
    f->len = len;
    f->kind = AS_FONTTYPE_INTELLIFONT;
    f->upem = as_read_be16(buf + 4);
    if (!f->upem) f->upem = 1000;
    f->ascender = read_bes16(buf + 6);
    f->descender = read_bes16(buf + 8);
    f->num_glyphs = as_read_be16(buf + 10);
    f->if_hdr_sz = is_v2 ? 20 : 12;
    if (is_v2) {
        f->if_kern_off = as_read_be32(buf + 12);
        f->if_nkern = as_read_be16(buf + 16);
        f->if_flags = as_read_be16(buf + 18);
        if (f->if_flags & 1) f->is_fixed = 1;
        if ((size_t)f->if_kern_off + (size_t)f->if_nkern * 6U > len) f->if_nkern = 0;
    }
    if (override_name && override_name[0]) as_strlcpy(f->name, override_name, sizeof(f->name));
    else base_no_ext(path, f->name, sizeof(f->name));
    as_strlcpy(f->path, path, sizeof(f->path));
    return 1;
}

#ifdef __AMIGA__
static int load_bullet_into(as_font_face_t *f, const char *otag_path, const char *fam, int is_fixed)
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
    as_strlcpy(f->bullet_otag_path, otag_path, sizeof(f->bullet_otag_path));
    f->kind = AS_FONTTYPE_BULLET;
    f->upem = 1000;
    f->ascender = 800;
    f->descender = -200;
    f->is_fixed = (uint8_t)is_fixed;
    if (fam && fam[0]) as_strlcpy(f->name, fam, sizeof(f->name));
    else base_no_ext(otag_path, f->name, sizeof(f->name));
    as_strlcpy(f->path, otag_path, sizeof(f->path));
    return 1;
}
#endif

int as_fonts_open_file(const char *path)
{
    uint8_t *buf;
    size_t len = 0;
    char otag_eng[32] = "", otag_fam[48] = "", otag_ref[256] = "";
    char target_path[512];
    int otag_fixed = 0, i, slot;
    as_font_face_t *f;

    if (!g_fonts_inited) as_fonts_init();
    if (!path || !*path) return -1;

    /* Check if already loaded by path */
    for (i = 4; i < g_face_count; i++) {
        if (g_faces[i].used && as_strcasecmp(g_faces[i].path, path) == 0) return i;
    }
    if (g_face_count >= AS_MAX_FONTS) return -1;

    buf = read_file_all(path, &len);
    if (!buf) return -1;

    /* Handle Amiga .otag indirection */
    if (len >= 16 && is_otag_magic(as_read_be32(buf))) {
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
                if (g_faces[i].used && as_strcasecmp(g_faces[i].name, otag_fam) == 0) return i;
            }
        }
        if (otag_ref[0]) {
            if (strchr(otag_ref, ':') || otag_ref[0] == '/') {
                as_strlcpy(target_path, otag_ref, sizeof(target_path));
            } else {
                const char *sl = strrchr(path, '/');
                const char *cl = strrchr(path, ':');
                if (sl) {
                    size_t dl = (size_t)(sl - path + 1);
                    if (dl >= sizeof(target_path)) dl = sizeof(target_path) - 1;
                    memcpy(target_path, path, dl);
                    target_path[dl] = '\0';
                    as_strlcpy(target_path + dl, otag_ref, sizeof(target_path) - dl);
                } else if (cl) {
                    size_t dl = (size_t)(cl - path + 1);
                    memcpy(target_path, path, dl);
                    target_path[dl] = '\0';
                    as_strlcpy(target_path + dl, otag_ref, sizeof(target_path) - dl);
                } else {
                    as_strlcpy(target_path, otag_ref, sizeof(target_path));
                }
            }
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
    if (load_sfnt_into(f, buf, len, path, NULL) || load_cgif_into(f, buf, len, path, NULL)) {
        /* Deduplicate by resolved family name */
        for (i = 4; i < g_face_count; i++) {
            if (g_faces[i].used && as_strcasecmp(g_faces[i].name, f->name) == 0) {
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

static int ends_with_ci(const char *s, const char *ext)
{
    size_t ls = strlen(s), le = strlen(ext);
    if (ls < le) return 0;
    return as_strcasecmp(s + ls - le, ext) == 0;
}

int as_fonts_scan_dir(const char *dir)
{
    AsDirEnt ents[64];
    int n, i, loaded = 0;
    if (!dir || !*dir) return 0;
    n = as_list_dir_fonts(dir, ents, 64);
    if (n <= 0) return 0;
    /* Pass 1: .otag first so Intellifont pairs get full family metadata */
    for (i = 0; i < n; i++) {
        if (!ents[i].is_dir && ends_with_ci(ents[i].name, ".otag")) {
            char full[384];
            size_t dl = strlen(dir);
            snprintf(full, sizeof(full), (dir[dl - 1] == '/' || dir[dl - 1] == ':') ? "%s%s" : "%s/%s", dir, ents[i].name);
            if (as_fonts_open_file(full) >= 4) loaded++;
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
            if (as_fonts_open_file(full) >= 4) loaded++;
        }
    }
    return loaded;
}

static void wb_scan_cb(const char *name, int size, void *ud);

void as_fonts_scan_defaults(const char *pref_drawer)
{
    if (!g_fonts_inited) as_fonts_init();
    as_fonts_scan_dir("/sys/Apps/AiSheet/support/Fonts");
    as_fonts_scan_dir("support/Fonts");
    if (pref_drawer && *pref_drawer) as_fonts_scan_dir(pref_drawer);
    as_fonts_scan_dir("Fonts");
    as_plat_wb_font_scan(wb_scan_cb, NULL);
#ifdef __AMIGA__
    as_fonts_scan_dir("PROGDIR:Fonts");
    as_fonts_scan_dir("FONTS:_Bullet_Outlines");
    as_fonts_scan_dir("FONTS:");
#endif
}

/* ==================== Workbench / Intuition Font Registration ==================== */

static void wb_scan_cb(const char *name, int size, void *ud)
{
    (void)ud;
    as_fonts_register_wb(name, size);
}

int as_fonts_register_wb(const char *font_name, int size)
{
    if (!g_fonts_inited) as_fonts_init();
    if (!font_name || !*font_name) return -1;
    if (size < 6) size = 8;
    if (size > 72) size = 72;

    char disp[48];
    snprintf(disp, sizeof(disp), "%s/%d", font_name, size);
    for (int i = 0; i < g_face_count; i++) {
        if (g_faces[i].used && as_strcasecmp(g_faces[i].name, disp) == 0) return i;
    }
    if (g_face_count >= AS_MAX_FONTS) return -1;

    void *h = as_plat_wb_font_open(font_name, size);
    if (!h) return -1;

    int slot = g_face_count++;
    as_font_face_t *f = &g_faces[slot];
    memset(f, 0, sizeof(*f));
    f->used = 1;
    f->kind = AS_FONTTYPE_WORKBENCH;
    f->upem = size * 100;
    f->ascender = (size * 80);
    f->descender = -(size * 20);
    f->num_glyphs = 224;
    f->wb_handle = h;
    f->wb_size = size;
    as_strlcpy(f->name, disp, sizeof(f->name));
    as_strlcpy(f->path, font_name, sizeof(f->path));
    return slot;
}

/* ==================== UTF-8 / Latin-1 & Metrics / Glyph Rendering ==================== */

uint32_t as_utf8_next(const char **p)
{
    const unsigned char *s;
    if (!p || !*p || !**p) return 0;
    s = (const unsigned char *)(*p);
    if (s[0] < 0x80) {
        *p += 1;
        return (uint32_t)s[0];
    }
    if ((s[0] & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
        uint32_t cp = ((uint32_t)(s[0] & 0x1F) << 6) | (uint32_t)(s[1] & 0x3F);
        *p += 2;
        return cp;
    }
    if ((s[0] & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        uint32_t cp = ((uint32_t)(s[0] & 0x0F) << 12) |
                      ((uint32_t)(s[1] & 0x3F) << 6) |
                      (uint32_t)(s[2] & 0x3F);
        *p += 3;
        return cp;
    }
    if ((s[0] & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        uint32_t cp = ((uint32_t)(s[0] & 0x07) << 18) |
                      ((uint32_t)(s[1] & 0x3F) << 12) |
                      ((uint32_t)(s[2] & 0x3F) << 6) |
                      (uint32_t)(s[3] & 0x3F);
        *p += 4;
        return cp;
    }
    /* Graceful fallback: treat standalone Amiga ISO-8859-1 byte (e.g. 0xA3 = £) as Latin-1 */
    *p += 1;
    return (uint32_t)s[0];
}

static uint8_t *scale_alpha_bilinear(const uint8_t *src, int sw, int sh, int dw, int dh)
{
    uint8_t *dst;
    int32_t step_x, step_y;
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || dw > 384 || dh > 384) return NULL;
    dst = (uint8_t *)calloc((size_t)dw * (size_t)dh, 1);
    if (!dst) return NULL;
    step_x = (sw > 1 && dw > 1) ? (((sw - 1) << 8) / (dw - 1)) : 0;
    step_y = (sh > 1 && dh > 1) ? (((sh - 1) << 8) / (dh - 1)) : 0;
    for (int y = 0; y < dh; y++) {
        int32_t fy = y * step_y;
        int sy0 = fy >> 8;
        int sy1 = (sy0 + 1 < sh) ? sy0 + 1 : sy0;
        uint32_t wy1 = (uint32_t)(fy & 255), wy0 = 256U - wy1;
        const uint8_t *r0 = src + (size_t)sy0 * (size_t)sw;
        const uint8_t *r1 = src + (size_t)sy1 * (size_t)sw;
        uint8_t *out_row = dst + (size_t)y * (size_t)dw;
        for (int x = 0; x < dw; x++) {
            int32_t fx = x * step_x;
            int sx0 = fx >> 8;
            int sx1 = (sx0 + 1 < sw) ? sx0 + 1 : sx0;
            uint32_t wx1 = (uint32_t)(fx & 255), wx0 = 256U - wx1;
            uint32_t v = ((uint32_t)r0[sx0] * wx0 * wy0 + (uint32_t)r0[sx1] * wx1 * wy0 +
                          (uint32_t)r1[sx0] * wx0 * wy1 + (uint32_t)r1[sx1] * wx1 * wy1) >> 16;
            out_row[x] = (uint8_t)(v > 255 ? 255 : v);
        }
    }
    return dst;
}

static int builtin_char_adv(int font_id, int px_h, uint8_t style_flags, uint32_t cp)
{
    (void)font_id;
    (void)cp;
    int adv = (px_h * 6) / 10;
    if (adv < 5) adv = 5;
    if (style_flags & AS_STYLE_BOLD) adv += 1;
    return adv;
}

int as_fonts_kerning(int font_id, int pt_size, uint32_t prev_cp, uint32_t cp, int zoom_pct)
{
    const as_font_face_t *f;
    int px_h;
    int32_t k = 0;
    if (!g_fonts_inited) as_fonts_init();
    if (!prev_cp || !cp || font_id < 0 || font_id >= g_face_count || !g_faces[font_id].used) return 0;
    f = &g_faces[font_id];
    if (f->is_fixed || f->kind == AS_FONTTYPE_BITMAP || f->kind == AS_FONTTYPE_WORKBENCH) return 0;
    if (pt_size < 6) pt_size = 6;
    if (pt_size > 72) pt_size = 72;
    px_h = (pt_size * zoom_pct) / 100;
    if (px_h < 6) px_h = 6;
    if (px_h > 200) px_h = 200;

    if (f->kind == AS_FONTTYPE_TRUETYPE || f->kind == AS_FONTTYPE_OPENTYPE) {
        if (!f->kern.len) return 0;
        uint16_t lg = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, prev_cp);
        uint16_t rg = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, cp);
        if (lg && rg) k = sfnt_kern_pair(f, lg, rg);
        if (k == 0) return 0;
        return (int)(((int64_t)k * px_h) / (int64_t)f->upem);
    }
    if (f->kind == AS_FONTTYPE_INTELLIFONT) {
        k = cgif_kern_pair(f, prev_cp, cp);
        if (k == 0) return 0;
        return (int)(((int64_t)k * px_h) / (int64_t)f->upem);
    }
#ifdef __AMIGA__
    if (f->kind == AS_FONTTYPE_BULLET && f->bullet_ge && BulletBase) {
        LONG kern_fp = 0;
        struct TagItem stags[4], otags[2];
        stags[0].ti_Tag = OT_PointHeight; stags[0].ti_Data = (ULONG)px_h << 16;
        stags[1].ti_Tag = OT_GlyphCode;   stags[1].ti_Data = (ULONG)prev_cp;
        stags[2].ti_Tag = OT_GlyphCode2;  stags[2].ti_Data = (ULONG)cp;
        stags[3].ti_Tag = TAG_DONE;       stags[3].ti_Data = 0;
        SetInfoA((struct GlyphEngine *)f->bullet_ge, stags);
        otags[0].ti_Tag = OT_TextKernPair; otags[0].ti_Data = (ULONG)&kern_fp;
        otags[1].ti_Tag = TAG_DONE;        otags[1].ti_Data = 0;
        if (ObtainInfoA((struct GlyphEngine *)f->bullet_ge, otags) == 0 && kern_fp != 0) {
            return (int)((kern_fp * px_h) >> 16);
        }
    }
#endif
    return 0;
}

int as_fonts_render_glyph_cp(int font_id, int pt_size, uint8_t style_flags,
                             uint32_t cp, int zoom_pct, AsGlyphBitmap *out)
{
    as_font_face_t *f;
    int px_h;
    gcache_slot_t *slot;
    int32_t adv_px = 0, shear = 0;
    int xmul4 = 4;
    uint8_t eff_style = style_flags;

    if (!g_fonts_inited) as_fonts_init();
    if (!out) return 0;
    if (font_id < 0 || font_id >= g_face_count || !g_faces[font_id].used) return 0;
    f = &g_faces[font_id];
    if (f->kind == AS_FONTTYPE_BITMAP) return 0;

    if (pt_size < 6) pt_size = 6;
    if (pt_size > 72) pt_size = 72;
    px_h = (pt_size * zoom_pct) / 100;
    if (px_h < 6) px_h = 6;
    if (px_h > 200) px_h = 200;

    /* Avoid double-bolding or double-slanting natively bold/italic faces */
    if (f->is_bold)   eff_style &= (uint8_t)~AS_STYLE_BOLD;
    if (f->is_italic) eff_style &= (uint8_t)~AS_STYLE_ITALIC;

    int ob = (eff_style & AS_STYLE_ITALIC) ? 15 : 0;
    slot = gc_find(&f->cache, cp, (uint16_t)px_h, eff_style, 100, (uint8_t)ob);
    if (slot) {
        out->left = slot->left; out->top = slot->top;
        out->width = slot->width; out->height = slot->height;
        out->advance_x = slot->advance_x; out->alpha = slot->alpha;
        return 1;
    }

    slot = gc_alloc(&f->cache, cp, (uint16_t)px_h, eff_style, 100, (uint8_t)ob);
    if (!slot) return 0;

    if (f->kind == AS_FONTTYPE_WORKBENCH && f->wb_handle) {
        uint8_t *alpha = NULL;
        int bw = 0, bh = 0, bl = 0, bt = 0, badv = 0;
        void *use_h = f->wb_handle;
        void *tmp_h = NULL;
        /* If scaled height differs from base Workbench size, try native diskfont size first */
        if (px_h != f->wb_size && f->path[0]) {
            tmp_h = as_plat_wb_font_open(f->path, px_h);
            if (tmp_h) use_h = tmp_h;
        }
        char ch8 = (cp < 256) ? (char)(uint8_t)cp : '?';
        int ok = as_plat_wb_font_render(use_h, ch8, style_flags, &alpha, &bw, &bh, &bl, &bt, &badv);
        if (tmp_h) as_plat_wb_font_close(tmp_h);
        if (ok) {
            /* If native font height still differs from target px_h, scale smoothly via bilinear filter */
            if (alpha && bh > 0 && bh != px_h) {
                int nw = (bw * px_h + bh / 2) / bh;
                int nh = px_h;
                if (nw < 1) nw = 1;
                uint8_t *scaled = scale_alpha_bilinear(alpha, bw, bh, nw, nh);
                if (scaled) {
                    free(alpha);
                    alpha = scaled;
                    bl   = (bl * px_h) / bh;
                    bt   = (bt * px_h + bh / 2) / bh;
                    badv = (badv * px_h + bh / 2) / bh;
                    bw = nw; bh = nh;
                }
            }
            slot->alpha = alpha;
            slot->width = bw;
            slot->height = bh;
            slot->left = bl;
            slot->top = bt;
            slot->advance_x = badv > 0 ? badv : (px_h * 6) / 10;
            out->left = slot->left; out->top = slot->top;
            out->width = slot->width; out->height = slot->height;
            out->advance_x = slot->advance_x; out->alpha = slot->alpha;
            return 1;
        }
        return 0;
    }

    shear = (ob * 256) / 100;

#ifdef __AMIGA__
    if (f->kind == AS_FONTTYPE_BULLET && f->bullet_ge && BulletBase) {
        struct GlyphMap *gm = NULL;
        struct TagItem stags[6], otags[2];
        int ti = 0;
        stags[ti].ti_Tag = OT_PointHeight; stags[ti++].ti_Data = (ULONG)px_h << 16;
        stags[ti].ti_Tag = OT_GlyphCode;   stags[ti++].ti_Data = (ULONG)cp;
        if (eff_style & AS_STYLE_ITALIC) {
            stags[ti].ti_Tag = OT_ShearSin; stags[ti++].ti_Data = (ULONG)16944; /* sin(~15 deg) in 16.16 */
            stags[ti].ti_Tag = OT_ShearCos; stags[ti++].ti_Data = (ULONG)63303; /* cos(~15 deg) in 16.16 */
        } else {
            stags[ti].ti_Tag = OT_ShearSin; stags[ti++].ti_Data = 0;
            stags[ti].ti_Tag = OT_ShearCos; stags[ti++].ti_Data = 65536;
        }
        stags[ti].ti_Tag = TAG_DONE;       stags[ti].ti_Data = 0;
        SetInfoA((struct GlyphEngine *)f->bullet_ge, stags);
        otags[0].ti_Tag = OT_GlyphMap;     otags[0].ti_Data = (ULONG)&gm;
        otags[1].ti_Tag = TAG_DONE;        otags[1].ti_Data = 0;
        if (ObtainInfoA((struct GlyphEngine *)f->bullet_ge, otags) == 0 && gm && gm->glm_BitMap) {
            int smear = (eff_style & AS_STYLE_BOLD) ? ((px_h >= 22) ? 2 : 1) : 0;
            int bw = gm->glm_BlackWidth, bh = gm->glm_BlackHeight;
            if (bw > 0 && bh > 0 && bw + smear <= 384 && bh <= 384) {
                int outw = bw + smear;
                uint8_t *alpha = (uint8_t *)calloc((size_t)outw * (size_t)bh, 1);
                if (alpha) {
                    for (int y = 0; y < bh; y++) {
                        const uint8_t *src = gm->glm_BitMap + (size_t)(gm->glm_BlackTop + y) * gm->glm_BMModulo;
                        uint8_t *dst = alpha + (size_t)y * (size_t)outw;
                        for (int x = 0; x < bw; x++) {
                            int sx = gm->glm_BlackLeft + x;
                            if (src[sx >> 3] & (0x80 >> (sx & 7))) {
                                dst[x] = 255;
                                for (int s = 1; s <= smear; s++) dst[x + s] = 255;
                            }
                        }
                    }
                    slot->alpha = alpha;
                    slot->width = outw;
                    slot->height = bh;
                    slot->left = (int)(gm->glm_BlackLeft - (gm->glm_XOrigin >> 16));
                    slot->top  = (int)((gm->glm_YOrigin >> 16) - gm->glm_BlackTop);
                }
            }
            slot->advance_x = (int)((gm->glm_Width * px_h + 32768) >> 16) + smear;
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
        if (f->kind == AS_FONTTYPE_TRUETYPE) {
            uint16_t gid = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, cp);
            ttf_xform_t xf = { 65536, 0, 0, 65536, 0, 0 };
            adv_px = (int32_t)(((int64_t)sfnt_hmtx_adv(f, gid) * px_h) / (int64_t)f->upem);
            if (gid) ttf_emit_glyph(f, gid, &xf, px_h, xmul4, shear, &cv, 0);
        } else if (f->kind == AS_FONTTYPE_OPENTYPE) {
            uint16_t gid = sfnt_cmap_lookup(f->raw + f->cmap.off, f->cmap.len, cp);
            const uint8_t *cs = NULL;
            uint32_t cs_len = 0;
            adv_px = (int32_t)(((int64_t)sfnt_hmtx_adv(f, gid) * px_h) / (int64_t)f->upem);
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
        } else if (f->kind == AS_FONTTYPE_INTELLIFONT) {
            const uint8_t *ge = cgif_find_glyph(f, cp);
            if (ge) {
                int32_t raw_adv = (int32_t)read_bes16(ge + 2);
                uint16_t ncmds = as_read_be16(ge + 4);
                uint32_t off = as_read_be32(ge + 8);
                adv_px = (int32_t)(((int64_t)raw_adv * px_h) / (int64_t)f->upem);
                for (uint16_t i = 0; i < ncmds && off < f->len; i++) {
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
        aa_rasterize(&cv, adv_px, px_h, eff_style, slot);
        aa_free(&cv);
    }

    out->left = slot->left; out->top = slot->top;
    out->width = slot->width; out->height = slot->height;
    out->advance_x = slot->advance_x; out->alpha = slot->alpha;
    return 1;
}

int as_fonts_render_glyph(int font_id, int pt_size, uint8_t style_flags,
                          char ch, int zoom_pct, AsGlyphBitmap *out)
{
    return as_fonts_render_glyph_cp(font_id, pt_size, style_flags, (uint8_t)ch, zoom_pct, out);
}

int as_fonts_measure_text(int font_id, int pt_size, uint8_t style_flags,
                          const char *text, int zoom_pct)
{
    if (!g_fonts_inited) as_fonts_init();
    if (!text || !*text) return 0;
    int px_h = (pt_size * zoom_pct) / 100;
    if (px_h < 6) px_h = 6;
    int total = 0;
    const char *p = text;
    if (font_id < 0 || font_id >= g_face_count || g_faces[font_id].kind == AS_FONTTYPE_BITMAP) {
        while (*p) {
            uint32_t cp = as_utf8_next(&p);
            total += builtin_char_adv(font_id, px_h, style_flags, cp);
        }
        return total;
    }
    uint32_t prev_cp = 0;
    while (*p) {
        uint32_t cp = as_utf8_next(&p);
        AsGlyphBitmap gb;
        if (prev_cp) total += as_fonts_kerning(font_id, pt_size, prev_cp, cp, zoom_pct);
        if (as_fonts_render_glyph_cp(font_id, pt_size, style_flags, cp, zoom_pct, &gb)) {
            total += gb.advance_x;
        } else {
            total += builtin_char_adv(font_id, px_h, style_flags, cp);
        }
        prev_cp = cp;
    }
    return total;
}
