/* Clean-room render.library v40.8 (on-disk Amiga Hunk shared library).
 * LVOs (-30..-144): CreateRMHandlerA, DeleteRMHandler, AllocRenderMem, FreeRenderMem,
 * CreateHistogramA, DeleteHistogram, AddRGB, AddRGBImageA, ExtractPaletteA,
 * CreatePaletteA, DeletePalette, ImportPaletteA, ExportPaletteA, CountRGB, BestPen,
 * RenderA, ScaleA, ConvertChunkyA, Chunky2BitMapA, BitMap2ChunkyA.
 */
#include "aminet_lib_common.h"

typedef struct { ULONG magic; } rmh_t;
typedef struct {
    ULONG entries[256];
    ULONG count;
    ULONG colors;
} rnd_pal_t;
typedef struct {
    ULONG total;
    ULONG bins[256];
    ULONG rgb[256];
} rnd_hist_t;

struct Library *rnd_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 40;
    lib->lib_Revision = 8;
    return lib;
}

APTR c_CreateRMHandlerA(const struct TagItem *tags) {
    (void)tags;
    rmh_t *h = (rmh_t *)am_AllocMem(sizeof(*h), MEMF_PUBLIC | MEMF_CLEAR);
    if (h) h->magic = 0x524D4831U;
    return h;
}
void c_DeleteRMHandler(APTR h) { if (h) am_FreeMem(h, sizeof(rmh_t)); }
APTR c_AllocRenderMem(APTR rmh, ULONG sz) { (void)rmh; return sz ? am_AllocMem(sz, MEMF_PUBLIC | MEMF_CLEAR) : NULL; }
void c_FreeRenderMem(APTR rmh, APTR p, ULONG sz) { (void)rmh; am_FreeMem(p, sz); }

APTR c_CreateHistogramA(const struct TagItem *tags) {
    (void)tags;
    return am_AllocMem(sizeof(rnd_hist_t), MEMF_PUBLIC | MEMF_CLEAR);
}
void c_DeleteHistogram(APTR h) { if (h) am_FreeMem(h, sizeof(rnd_hist_t)); }
LONG c_AddRGB(rnd_hist_t *h, ULONG rgb, ULONG count) {
    if (!h) return -1;
    ULONG idx = (((rgb >> 21) & 7U) << 5) | (((rgb >> 13) & 7U) << 2) | ((rgb >> 6) & 3U);
    h->bins[idx] += count;
    h->rgb[idx] = rgb & 0x00FFFFFFU;
    h->total += count;
    return 0;
}
LONG c_AddRGBImageA(rnd_hist_t *h, const ULONG *rgb, UWORD w, UWORD hgt, const struct TagItem *tags) {
    (void)tags;
    if (!h || !rgb) return -1;
    ULONG n = (ULONG)w * (ULONG)hgt;
    for (ULONG i = 0; i < n; i++) (void)c_AddRGB(h, rgb[i], 1);
    return 0;
}
APTR c_CreatePaletteA(const struct TagItem *tags) {
    (void)tags;
    rnd_pal_t *p = (rnd_pal_t *)am_AllocMem(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR);
    if (p) {
        p->colors = 256;
        for (ULONG i = 0; i < 256; i++) p->entries[i] = (i << 16) | (i << 8) | i;
    }
    return p;
}
void c_DeletePalette(APTR p) { if (p) am_FreeMem(p, sizeof(rnd_pal_t)); }
LONG c_ExtractPaletteA(rnd_hist_t *h, rnd_pal_t *pal, ULONG num, const struct TagItem *tags) {
    (void)tags;
    if (!h || !pal) return -1;
    if (num == 0 || num > 256) num = 256;
    ULONG k = 0;
    for (ULONG i = 0; i < 256 && k < num; i++) {
        if (h->bins[i] > 0) pal->entries[k++] = h->rgb[i];
    }
    while (k < num) { pal->entries[k] = (k << 16) | (k << 8) | k; k++; }
    pal->colors = num;
    return 0;
}
void c_ImportPaletteA(rnd_pal_t *pal, const ULONG *tab, ULONG num, const struct TagItem *tags) {
    (void)tags;
    if (!pal || !tab) return;
    if (num > 256) num = 256;
    for (ULONG i = 0; i < num; i++) pal->entries[i] = tab[i] & 0x00FFFFFFU;
    pal->colors = num;
}
void c_ExportPaletteA(rnd_pal_t *pal, ULONG *tab, const struct TagItem *tags) {
    (void)tags;
    if (!pal || !tab) return;
    for (ULONG i = 0; i < pal->colors && i < 256; i++) tab[i] = pal->entries[i];
}
ULONG c_CountRGB(rnd_hist_t *h, ULONG rgb) {
    if (!h) return 0;
    ULONG idx = (((rgb >> 21) & 7U) << 5) | (((rgb >> 13) & 7U) << 2) | ((rgb >> 6) & 3U);
    return h->bins[idx];
}
LONG c_BestPen(rnd_pal_t *pal, ULONG rgb) {
    if (!pal || pal->colors == 0) return 0;
    LONG rr = (LONG)((rgb >> 16) & 0xFF), gg = (LONG)((rgb >> 8) & 0xFF), bb = (LONG)(rgb & 0xFF);
    ULONG best = 0; LONG bestd = 0x7FFFFFFF;
    for (ULONG i = 0; i < pal->colors && i < 256; i++) {
        LONG pr = (LONG)((pal->entries[i] >> 16) & 0xFF);
        LONG pg = (LONG)((pal->entries[i] >> 8) & 0xFF);
        LONG pb = (LONG)(pal->entries[i] & 0xFF);
        LONG dr = rr - pr, dg = gg - pg, db = bb - pb;
        LONG d = dr * dr + dg * dg + db * db;
        if (d < bestd) { bestd = d; best = i; if (d == 0) break; }
    }
    return (LONG)best;
}
LONG c_RenderA(const ULONG *src, UWORD w, UWORD h, UBYTE *dst, rnd_pal_t *pal, const struct TagItem *tags) {
    (void)tags;
    if (!src || !dst || !pal) return -1;
    ULONG n = (ULONG)w * (ULONG)h;
    for (ULONG i = 0; i < n; i++) dst[i] = (UBYTE)c_BestPen(pal, src[i]);
    return 0;
}
LONG c_ScaleA(APTR engine, const ULONG *src, ULONG *dst, const struct TagItem *tags) {
    (void)engine;
    if (!src || !dst) return -1;
    ULONG sw = am_tag_get(tags, TAG_USER + 1, 1);
    ULONG sh = am_tag_get(tags, TAG_USER + 2, 1);
    ULONG dw = am_tag_get(tags, TAG_USER + 3, sw);
    ULONG dh = am_tag_get(tags, TAG_USER + 4, sh);
    if (!sw || !sh || !dw || !dh) return -1;
    for (ULONG y = 0; y < dh; y++) {
        ULONG sy = (y * sh) / dh;
        for (ULONG x = 0; x < dw; x++) {
            ULONG sx = (x * sw) / dw;
            dst[y * dw + x] = src[sy * sw + sx];
        }
    }
    return 0;
}
LONG c_ConvertChunkyA(const UBYTE *src, rnd_pal_t *spal, UWORD w, UWORD h, UBYTE *dst, rnd_pal_t *dpal, const struct TagItem *tags) {
    (void)tags;
    if (!src || !dst || !spal || !dpal) return -1;
    UBYTE lut[256];
    for (ULONG i = 0; i < 256; i++) lut[i] = (UBYTE)c_BestPen(dpal, spal->entries[i]);
    ULONG n = (ULONG)w * (ULONG)h;
    for (ULONG i = 0; i < n; i++) dst[i] = lut[src[i]];
    return 0;
}
typedef struct {
    UWORD BytesPerRow;
    UWORD Rows;
    UBYTE Flags;
    UBYTE Depth;
    UWORD pad;
    UBYTE *Planes[8];
} rnd_bitmap_t;

#define RND_SourceWidth (TAG_USER + 20U)
#define RND_DestWidth   (TAG_USER + 21U)

void c_Chunky2BitMapA(const UBYTE *c, UWORD sx, UWORD sy, UWORD w, UWORD h, APTR bm, UWORD dx, UWORD dy, const struct TagItem *tags) {
    if (!c || !bm || !w || !h) return;
    rnd_bitmap_t *b = (rnd_bitmap_t *)bm;
    ULONG src_stride = am_tag_get(tags, RND_SourceWidth, (ULONG)sx + (ULONG)w);
    if (src_stride < (ULONG)w) src_stride = (ULONG)w;
    UBYTE depth = (b->Depth > 8U) ? 8U : b->Depth;
    for (UWORD row = 0; row < h; row++) {
        ULONG drow = (ULONG)dy + (ULONG)row;
        if (drow >= b->Rows) break;
        const UBYTE *sptr = c + ((ULONG)sy + (ULONG)row) * src_stride + (ULONG)sx;
        ULONG row_off = drow * (ULONG)b->BytesPerRow;
        for (UWORD col = 0; col < w; col++) {
            ULONG dcol = (ULONG)dx + (ULONG)col;
            ULONG byte_idx = dcol >> 3;
            if (byte_idx >= b->BytesPerRow) break;
            UBYTE mask = (UBYTE)(0x80U >> (dcol & 7U));
            UBYTE nmask = (UBYTE)~mask;
            UBYTE pix = sptr[col];
            for (UBYTE p = 0; p < depth; p++) {
                UBYTE *plane = b->Planes[p];
                if (!plane) continue;
                if ((pix >> p) & 1U) plane[row_off + byte_idx] |= mask;
                else plane[row_off + byte_idx] &= nmask;
            }
        }
    }
}
void c_BitMap2ChunkyA(APTR bm, UWORD sx, UWORD sy, UWORD w, UWORD h, UBYTE *c, const struct TagItem *tags) {
    if (!bm || !c || !w || !h) return;
    const rnd_bitmap_t *b = (const rnd_bitmap_t *)bm;
    ULONG dst_stride = am_tag_get(tags, RND_DestWidth, (ULONG)w);
    if (dst_stride < (ULONG)w) dst_stride = (ULONG)w;
    UBYTE depth = (b->Depth > 8U) ? 8U : b->Depth;
    for (UWORD row = 0; row < h; row++) {
        ULONG srow = (ULONG)sy + (ULONG)row;
        UBYTE *dptr = c + (ULONG)row * dst_stride;
        if (srow >= b->Rows) {
            for (UWORD col = 0; col < w; col++) dptr[col] = 0;
            continue;
        }
        ULONG row_off = srow * (ULONG)b->BytesPerRow;
        for (UWORD col = 0; col < w; col++) {
            ULONG scol = (ULONG)sx + (ULONG)col;
            ULONG byte_idx = scol >> 3;
            if (byte_idx >= b->BytesPerRow) { dptr[col] = 0; continue; }
            UBYTE mask = (UBYTE)(0x80U >> (scol & 7U));
            UBYTE pix = 0;
            for (UBYTE p = 0; p < depth; p++) {
                const UBYTE *plane = b->Planes[p];
                if (plane && (plane[row_off + byte_idx] & mask)) pix |= (UBYTE)(1U << p);
            }
            dptr[col] = pix;
        }
    }
}

typedef struct { ULONG sw, sh, dw, dh; } rnd_scale_eng_t;
typedef struct { rnd_pal_t *pal; } rnd_map_eng_t;

APTR c_AllocRenderVec(APTR rmh, ULONG sz) {
    (void)rmh;
    if (!sz) sz = 1;
    ULONG *p = (ULONG *)am_AllocMem(sz + 4, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p[0] = sz + 4;
    return p + 1;
}
void c_FreeRenderVec(APTR mem) {
    if (!mem) return;
    ULONG *p = ((ULONG *)mem) - 1;
    if (p[0] >= 4) am_FreeMem(p, p[0]);
}
ULONG c_QueryHistogram(rnd_hist_t *h, ULONG tag) {
    if (!h) return 0;
    if (tag == 1) return h->total;
    ULONG used = 0;
    for (int i = 0; i < 256; i++) if (h->bins[i]) used++;
    return used;
}
LONG c_AddChunkyImageA(rnd_hist_t *h, const UBYTE *chk, UWORD w, UWORD hgt, rnd_pal_t *pal, const struct TagItem *tags) {
    (void)tags;
    if (!h || !chk || !pal) return -1;
    ULONG n = (ULONG)w * (ULONG)hgt;
    for (ULONG i = 0; i < n; i++) {
        (void)c_AddRGB(h, pal->entries[chk[i]], 1);
    }
    return 0;
}
void c_Planar2ChunkyA(const UBYTE *const *planes, UWORD bpr, UWORD w, UWORD h, UBYTE depth, UBYTE *dst, const struct TagItem *tags) {
    (void)tags;
    if (!planes || !dst || !w || !h) return;
    if (depth > 8) depth = 8;
    for (UWORD y = 0; y < h; y++) {
        ULONG roff = (ULONG)y * (ULONG)bpr;
        UBYTE *row = dst + (ULONG)y * (ULONG)w;
        for (UWORD x = 0; x < w; x++) {
            ULONG bi = x >> 3;
            UBYTE m = (UBYTE)(0x80U >> (x & 7U));
            UBYTE p = 0;
            for (UBYTE d = 0; d < depth; d++) {
                if (planes[d] && (planes[d][roff + bi] & m)) p |= (UBYTE)(1U << d);
            }
            row[x] = p;
        }
    }
}
void c_Chunky2RGBA(const UBYTE *chk, UWORD w, UWORD h, ULONG *rgb, rnd_pal_t *pal, const struct TagItem *tags) {
    (void)tags;
    if (!chk || !rgb || !pal) return;
    ULONG n = (ULONG)w * (ULONG)h;
    for (ULONG i = 0; i < n; i++) rgb[i] = 0xFF000000U | pal->entries[chk[i]];
}
APTR c_CreateScaleEngineA(ULONG sw, ULONG sh, ULONG dw, ULONG dh, const struct TagItem *tags) {
    (void)tags;
    rnd_scale_eng_t *e = (rnd_scale_eng_t *)am_AllocMem(sizeof(*e), MEMF_PUBLIC | MEMF_CLEAR);
    if (e) { e->sw = sw; e->sh = sh; e->dw = dw; e->dh = dh; }
    return e;
}
void c_DeleteScaleEngine(APTR e) { if (e) am_FreeMem(e, sizeof(rnd_scale_eng_t)); }
APTR c_CreateMapEngineA(rnd_pal_t *pal, const struct TagItem *tags) {
    (void)tags;
    rnd_map_eng_t *e = (rnd_map_eng_t *)am_AllocMem(sizeof(*e), MEMF_PUBLIC | MEMF_CLEAR);
    if (e) e->pal = pal;
    return e;
}
void c_DeleteMapEngine(APTR e) { if (e) am_FreeMem(e, sizeof(rnd_map_eng_t)); }
LONG c_MapRGBArrayA(rnd_map_eng_t *e, const ULONG *rgb, UWORD w, UWORD h, UBYTE *dst, const struct TagItem *tags) {
    (void)tags;
    if (!e || !e->pal || !rgb || !dst) return -1;
    ULONG n = (ULONG)w * (ULONG)h;
    for (ULONG i = 0; i < n; i++) dst[i] = (UBYTE)c_BestPen(e->pal, rgb[i]);
    return 0;
}
void c_MixRGBArrayA(const ULONG *src, UWORD w, UWORD h, ULONG *dst, ULONG ratio, const struct TagItem *tags) {
    (void)tags;
    if (!src || !dst) return;
    if (ratio > 256) ratio = 256;
    ULONG inv = 256 - ratio;
    ULONG n = (ULONG)w * (ULONG)h;
    for (ULONG i = 0; i < n; i++) {
        ULONG s = src[i], d = dst[i];
        ULONG r = (((s >> 16) & 0xFFU) * ratio + ((d >> 16) & 0xFFU) * inv) >> 8;
        ULONG g = (((s >> 8) & 0xFFU) * ratio + ((d >> 8) & 0xFFU) * inv) >> 8;
        ULONG b = ((s & 0xFFU) * ratio + (d & 0xFFU) * inv) >> 8;
        dst[i] = 0xFF000000U | (r << 16) | (g << 8) | b;
    }
}
void c_TintRGBArrayA(const ULONG *src, UWORD w, UWORD h, ULONG rgb, ULONG ratio, ULONG *dst, const struct TagItem *tags) {
    (void)tags;
    if (!src || !dst) return;
    if (ratio > 256) ratio = 256;
    ULONG inv = 256 - ratio;
    ULONG tr = (rgb >> 16) & 0xFFU, tg = (rgb >> 8) & 0xFFU, tb = rgb & 0xFFU;
    ULONG n = (ULONG)w * (ULONG)h;
    for (ULONG i = 0; i < n; i++) {
        ULONG s = src[i];
        ULONG r = (tr * ratio + ((s >> 16) & 0xFFU) * inv) >> 8;
        ULONG g = (tg * ratio + ((s >> 8) & 0xFFU) * inv) >> 8;
        ULONG b = (tb * ratio + (s & 0xFFU) * inv) >> 8;
        dst[i] = 0xFF000000U | (r << 16) | (g << 8) | b;
    }
}
static ULONG rnd_luma(ULONG rgb) {
    return (((rgb >> 16) & 0xFFU) * 77U + ((rgb >> 8) & 0xFFU) * 150U + (rgb & 0xFFU) * 29U) >> 8;
}
void c_SortPaletteA(rnd_pal_t *pal, ULONG mode, const struct TagItem *tags) {
    (void)tags;
    if (!pal || pal->colors < 2) return;
    ULONG n = pal->colors > 256 ? 256 : pal->colors;
    for (ULONG i = 0; i < n; i++) {
        for (ULONG j = i + 1; j < n; j++) {
            ULONG a = rnd_luma(pal->entries[i]), b = rnd_luma(pal->entries[j]);
            if ((mode == 0 && b < a) || (mode != 0 && b > a)) {
                ULONG tmp = pal->entries[i]; pal->entries[i] = pal->entries[j]; pal->entries[j] = tmp;
            }
        }
    }
}
void c_FlushPalette(rnd_pal_t *pal) {
    if (pal) pal->count = 0;
}

AMINET_LIB_BASE_STUBS(rnd, rnd_init)
LVO_FN1(_rnd_crmh,     c_CreateRMHandlerA,   "%a0")
LVO_FN1(_rnd_delrmh,   c_DeleteRMHandler,    "%a0")
LVO_FN2(_rnd_alloc,    c_AllocRenderMem,     "%a0", "%d0")
LVO_FN3(_rnd_free,     c_FreeRenderMem,      "%a0", "%a1", "%d0")
LVO_FN1(_rnd_crhist,   c_CreateHistogramA,   "%a0")
LVO_FN1(_rnd_delhist,  c_DeleteHistogram,    "%a0")
LVO_FN3(_rnd_addrgb,   c_AddRGB,             "%a0", "%d0", "%d1")
LVO_FN5(_rnd_addimg,   c_AddRGBImageA,       "%a0", "%a1", "%d0", "%d1", "%a2")
LVO_FN4(_rnd_extpal,   c_ExtractPaletteA,    "%a0", "%a1", "%d0", "%a2")
LVO_FN1(_rnd_crpal,    c_CreatePaletteA,     "%a0")
LVO_FN1(_rnd_delpal,   c_DeletePalette,      "%a0")
LVO_FN4(_rnd_imppal,   c_ImportPaletteA,     "%a0", "%a1", "%d0", "%a2")
LVO_FN3(_rnd_exppal,   c_ExportPaletteA,     "%a0", "%a1", "%a2")
LVO_FN2(_rnd_cntrgb,   c_CountRGB,           "%a0", "%d0")
LVO_FN2(_rnd_bestpen,  c_BestPen,            "%a0", "%d0")
LVO_FN6(_rnd_render,   c_RenderA,            "%a0", "%d0", "%d1", "%a1", "%a2", "%a3")
LVO_FN4(_rnd_scale,    c_ScaleA,             "%a0", "%a1", "%a2", "%a3")
LVO_FN7(_rnd_convchk,  c_ConvertChunkyA,     "%a0", "%a1", "%d0", "%d1", "%a2", "%a3", "%a4")
LVO_FN9(_rnd_c2bm,     c_Chunky2BitMapA,     "%a0", "%d0", "%d1", "%d2", "%d3", "%a1", "%d4", "%d5", "%a2")
LVO_FN7(_rnd_bm2c,     c_BitMap2ChunkyA,     "%a0", "%d0", "%d1", "%d2", "%d3", "%a1", "%a2")
LVO_FN2(_rnd_avec,     c_AllocRenderVec,     "%a0", "%d0")
LVO_FN1(_rnd_fvec,     c_FreeRenderVec,      "%a0")
LVO_FN2(_rnd_qhist,    c_QueryHistogram,     "%a0", "%d0")
LVO_FN6(_rnd_addchk,   c_AddChunkyImageA,    "%a0", "%a1", "%d0", "%d1", "%a2", "%a3")
LVO_FN7(_rnd_p2c,      c_Planar2ChunkyA,     "%a0", "%d0", "%d1", "%d2", "%d3", "%a1", "%a2")
LVO_FN6(_rnd_c2rgb,    c_Chunky2RGBA,        "%a0", "%d0", "%d1", "%a1", "%a2", "%a3")
LVO_FN5(_rnd_crseng,   c_CreateScaleEngineA, "%d0", "%d1", "%d2", "%d3", "%a0")
LVO_FN1(_rnd_delseng,  c_DeleteScaleEngine,  "%a0")
LVO_FN2(_rnd_crmeng,   c_CreateMapEngineA,   "%a0", "%a1")
LVO_FN1(_rnd_delmeng,  c_DeleteMapEngine,    "%a0")
LVO_FN6(_rnd_maprgb,   c_MapRGBArrayA,       "%a0", "%a1", "%d0", "%d1", "%a2", "%a3")
LVO_FN6(_rnd_mixrgb,   c_MixRGBArrayA,       "%a0", "%d0", "%d1", "%a1", "%d2", "%a2")
LVO_FN7(_rnd_tintrgb,  c_TintRGBArrayA,      "%a0", "%d0", "%d1", "%d2", "%d3", "%a1", "%a2")
LVO_FN3(_rnd_sortpal,  c_SortPaletteA,       "%a0", "%d0", "%a1")
LVO_FN1(_rnd_flushpal, c_FlushPalette,       "%a0")

static const ULONG g_rnd_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rnd_open_entry, (ULONG)_rnd_close_entry, (ULONG)_rnd_expunge_entry, (ULONG)_rnd_extfunc_entry,
    (ULONG)_rnd_crmh,     /* -30 */
    (ULONG)_rnd_delrmh,   /* -36 */
    (ULONG)_rnd_alloc,    /* -42 */
    (ULONG)_rnd_free,     /* -48 */
    (ULONG)_rnd_crhist,   /* -54 */
    (ULONG)_rnd_delhist,  /* -60 */
    (ULONG)_rnd_addrgb,   /* -66 */
    (ULONG)_rnd_addimg,   /* -72 */
    (ULONG)_rnd_extpal,   /* -78 */
    (ULONG)_rnd_crpal,    /* -84 */
    (ULONG)_rnd_delpal,   /* -90 */
    (ULONG)_rnd_imppal,   /* -96 */
    (ULONG)_rnd_exppal,   /* -102 */
    (ULONG)_rnd_cntrgb,   /* -108 */
    (ULONG)_rnd_bestpen,  /* -114 */
    (ULONG)_rnd_render,   /* -120 */
    (ULONG)_rnd_scale,    /* -126 */
    (ULONG)_rnd_convchk,  /* -132 */
    (ULONG)_rnd_c2bm,     /* -138 */
    (ULONG)_rnd_bm2c,     /* -144 */
    (ULONG)_rnd_avec,     /* -150 AllocRenderVec */
    (ULONG)_rnd_fvec,     /* -156 FreeRenderVec */
    (ULONG)_rnd_qhist,    /* -162 QueryHistogram */
    (ULONG)_rnd_addchk,   /* -168 AddChunkyImageA */
    (ULONG)_rnd_p2c,      /* -174 Planar2ChunkyA */
    (ULONG)_rnd_c2rgb,    /* -180 Chunky2RGBA */
    (ULONG)_rnd_crseng,   /* -186 CreateScaleEngineA */
    (ULONG)_rnd_delseng,  /* -192 DeleteScaleEngine */
    (ULONG)_rnd_crmeng,   /* -198 CreateMapEngineA */
    (ULONG)_rnd_delmeng,  /* -204 DeleteMapEngine */
    (ULONG)_rnd_maprgb,   /* -210 MapRGBArrayA */
    (ULONG)_rnd_mixrgb,   /* -216 MixRGBArrayA */
    (ULONG)_rnd_tintrgb,  /* -222 TintRGBArrayA */
    (ULONG)_rnd_sortpal,  /* -228 SortPaletteA */
    (ULONG)_rnd_flushpal, /* -234 FlushPalette */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rnd, "render.library", "render 40.8 (Clean-Room)", 40)
