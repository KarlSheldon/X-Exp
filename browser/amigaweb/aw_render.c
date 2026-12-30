#define _GNU_SOURCE
#include "aw_common.h"
#include "aw_media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <time.h>
#include <setjmp.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <png.h>
#include <jpeglib.h>
#include <webp/decode.h>
#define NANOSVG_IMPLEMENTATION
#include <nanosvg/nanosvg.h>
#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvg/nanosvgrast.h>
#include <amigaos68k/amiga_lvo.h>
#include "aw_fast_ascii.h"

static uint32_t aw_ren_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

#define AW_FACE_SANS_REG  0
#define AW_FACE_SANS_BOLD 1
#define AW_FACE_SANS_ITAL 2
#define AW_FACE_SANS_BI   3
#define AW_FACE_SERIF_REG 4
#define AW_FACE_SERIF_BLD 5
#define AW_FACE_MONO_REG  6
#define AW_FACE_MONO_BOLD 7
#define AW_FACE_COUNT     8

static FT_Library g_ft = NULL;
static FT_Face    g_faces[AW_FACE_COUNT];
static int        g_face_px[AW_FACE_COUNT];

/* 2-way set-associative 1024-slot FreeType Glyph Cache backed by a single 256 KiB slab */
#define AW_GLYPH_SETS        512
#define AW_GLYPH_WAYS        2
#define AW_GLYPH_SLAB_BYTES  (256U * 1024U)

typedef struct aw_glyph_entry {
    uint32_t key; /* (face_idx<<24) | (px<<16) | ch, 0 = empty */
    int16_t  bmp_left;
    int16_t  bmp_top;
    uint16_t w;
    uint16_t h;
    int16_t  adv_x;
    uint16_t pad;
    uint32_t slab_off;
} aw_glyph_entry_t;

static aw_glyph_entry_t        g_glyph_tab[AW_GLYPH_SETS][AW_GLYPH_WAYS];
static uint8_t                 g_glyph_lru[AW_GLYPH_SETS];
static const aw_glyph_entry_t *g_ascii_cache[AW_FACE_COUNT][96];
static int                     g_ascii_px[AW_FACE_COUNT];
static uint8_t                *g_glyph_slab = NULL;
static size_t                  g_glyph_used = 0;
static uint32_t                g_glyph_hits = 0;
static uint32_t                g_glyph_misses = 0;

void aw_glyph_cache_clear(void) {
    memset(g_glyph_tab, 0, sizeof(g_glyph_tab));
    memset(g_glyph_lru, 0, sizeof(g_glyph_lru));
    memset(g_ascii_cache, 0, sizeof(g_ascii_cache));
    memset(g_ascii_px, 0, sizeof(g_ascii_px));
    g_glyph_used = 0;
}

void aw_glyph_cache_stats(uint32_t *hits, uint32_t *misses, size_t *bytes) {
    if (hits) *hits = g_glyph_hits;
    if (misses) *misses = g_glyph_misses;
    if (bytes) *bytes = g_glyph_used;
}

static FT_Face aw_try_load_face(const char *p1, const char *p2, const char *p3, const char *p4) {
    FT_Face f = NULL;
    if (p1 && FT_New_Face(g_ft, p1, 0, &f) == 0) return f;
    if (p2 && FT_New_Face(g_ft, p2, 0, &f) == 0) return f;
    if (p3 && FT_New_Face(g_ft, p3, 0, &f) == 0) return f;
    if (p4 && FT_New_Face(g_ft, p4, 0, &f) == 0) return f;
    return NULL;
}

static bool aw_face_tried[AW_FACE_COUNT];

static void aw_ensure_face(int idx) {
    if (idx < 0 || idx >= AW_FACE_COUNT || g_faces[idx] || aw_face_tried[idx] || !g_ft) return;
    aw_face_tried[idx] = true;
    switch (idx) {
        case AW_FACE_SANS_REG:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Arial.ttf",
                "/sys/Fonts/_TrueType/LiberationSans-Regular.ttf",
                "/sys/Fonts/_TrueType/DejaVuSans.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf");
            break;
        case AW_FACE_SANS_BOLD:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Arial_Bold.ttf",
                "/sys/Fonts/_TrueType/LiberationSans-Bold.ttf",
                "/sys/Fonts/_TrueType/DejaVuSans-Bold.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf");
            break;
        case AW_FACE_SANS_ITAL:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Arial_Italic.ttf",
                "/sys/Fonts/_TrueType/LiberationSans-Italic.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf",
                NULL);
            break;
        case AW_FACE_SANS_BI:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Arial_Bold_Italic.ttf",
                "/sys/Fonts/_TrueType/LiberationSans-BoldItalic.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf",
                NULL);
            break;
        case AW_FACE_SERIF_REG:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Times_New_Roman.ttf",
                "/sys/Fonts/_TrueType/LiberationSerif-Regular.ttf",
                "/sys/Fonts/_TrueType/DejaVuSerif.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf");
            break;
        case AW_FACE_SERIF_BLD:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Times_New_Roman_Bold.ttf",
                "/sys/Fonts/_TrueType/LiberationSerif-Bold.ttf",
                "/sys/Fonts/_TrueType/DejaVuSerif-Bold.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf");
            break;
        case AW_FACE_MONO_REG:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Courier_New.ttf",
                "/sys/Fonts/_TrueType/DejaVuSansMono.ttf",
                "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf");
            break;
        case AW_FACE_MONO_BOLD:
            g_faces[idx] = aw_try_load_face(
                "/sys/Fonts/_TrueType/Courier_New_Bold.ttf",
                "/sys/Fonts/_TrueType/DejaVuSansMono-Bold.ttf",
                "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
                "/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf");
            break;
        default: break;
    }
}

int aw_render_init(void) {
    memset(g_faces, 0, sizeof(g_faces));
    memset(g_face_px, 0, sizeof(g_face_px));
    memset(aw_face_tried, 0, sizeof(aw_face_tried));
    if (FT_Init_FreeType(&g_ft) == 0) {
        aw_ensure_face(AW_FACE_SANS_REG);
    }
    if (!g_glyph_slab) g_glyph_slab = (uint8_t *)malloc(AW_GLYPH_SLAB_BYTES);
    aw_glyph_cache_clear();
    return 0;
}

static int aw_pick_face_idx(uint16_t font_flags) {
    int idx = AW_FACE_SANS_REG;
    if (font_flags & AW_FONT_MONO) {
        idx = (font_flags & AW_FONT_BOLD) ? AW_FACE_MONO_BOLD : AW_FACE_MONO_REG;
        aw_ensure_face(idx);
        if (!g_faces[idx]) { idx = AW_FACE_MONO_REG; aw_ensure_face(idx); }
    } else if (font_flags & AW_FONT_SERIF) {
        idx = (font_flags & AW_FONT_BOLD) ? AW_FACE_SERIF_BLD : AW_FACE_SERIF_REG;
        aw_ensure_face(idx);
        if (!g_faces[idx]) { idx = AW_FACE_SERIF_REG; aw_ensure_face(idx); }
    } else {
        if ((font_flags & AW_FONT_BOLD) && (font_flags & AW_FONT_ITALIC)) idx = AW_FACE_SANS_BI;
        else if (font_flags & AW_FONT_BOLD) idx = AW_FACE_SANS_BOLD;
        else if (font_flags & AW_FONT_ITALIC) idx = AW_FACE_SANS_ITAL;
        aw_ensure_face(idx);
        if (!g_faces[idx] && (font_flags & AW_FONT_BOLD)) { idx = AW_FACE_SANS_BOLD; aw_ensure_face(idx); }
    }
    if (!g_faces[idx]) { idx = AW_FACE_SANS_REG; aw_ensure_face(idx); }
    return idx;
}

void aw_render_shutdown(void) {
    aw_glyph_cache_clear();
    free(g_glyph_slab);
    g_glyph_slab = NULL;
    for (int i = 0; i < AW_FACE_COUNT; i++) {
        if (g_faces[i]) { FT_Done_Face(g_faces[i]); g_faces[i] = NULL; }
        g_face_px[i] = 0;
        aw_face_tried[i] = false;
    }
    if (g_ft) { FT_Done_FreeType(g_ft); g_ft = NULL; }
}

/* ==================== Shared Bounded LRU Image Cache ==================== */
static void aw_img_free_slot(aw_app_t *app, int i) {
    if (app->img_cache[i].argb) {
        if (app->img_cache_bytes >= app->img_cache[i].bytes)
            app->img_cache_bytes -= app->img_cache[i].bytes;
        else
            app->img_cache_bytes = 0;
        if (app->img_cache[i].anim_frames && app->img_cache[i].anim_count > 0) {
            for (int f = 0; f < app->img_cache[i].anim_count; f++) {
                free(app->img_cache[i].anim_frames[f].argb);
            }
            free(app->img_cache[i].anim_frames);
        } else {
            free(app->img_cache[i].argb);
        }
        app->img_cache[i].argb = NULL;
    }
    free(app->img_cache[i].key);
    app->img_cache[i].key = NULL;
    app->img_cache[i].w = 0;
    app->img_cache[i].h = 0;
    app->img_cache[i].bytes = 0;
    app->img_cache[i].last_tick = 0;
    app->img_cache[i].opaque = false;
    app->img_cache[i].anim_count = 0;
    app->img_cache[i].anim_cur = 0;
    app->img_cache[i].anim_next_ms = 0;
    app->img_cache[i].anim_frames = NULL;
}

void aw_img_cache_clear(aw_app_t *app) {
    if (!app) return;
    for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
        if (app->img_cache[i].argb || app->img_cache[i].key) {
            aw_img_free_slot(app, i);
        }
    }
    app->img_cache_bytes = 0;
}

int aw_img_cache_put_anim(aw_app_t *app, const char *key, aw_anim_frame_t *frames,
                          int count, int w, int h) {
    if (!app || !key || !frames || count <= 0 || w <= 0 || h <= 0) {
        if (frames) {
            for (int i = 0; i < count; i++) free(frames[i].argb);
            free(frames);
        }
        return -1;
    }
    if (count == 1) {
        uint32_t *single = frames[0].argb;
        int fw = frames[0].w ? (int)frames[0].w : w;
        int fh = frames[0].h ? (int)frames[0].h : h;
        free(frames);
        return aw_img_cache_put(app, key, single, fw, fh);
    }
    size_t total_bytes = 0;
    for (int i = 0; i < count; i++) {
        total_bytes += (size_t)frames[i].w * (size_t)frames[i].h * 4U;
    }
    size_t budget = app->img_cache_budget ? app->img_cache_budget : AW_IMG_CACHE_DEF;
    if (total_bytes > budget) {
        uint32_t *single = frames[0].argb;
        int fw = frames[0].w ? (int)frames[0].w : w;
        int fh = frames[0].h ? (int)frames[0].h : h;
        for (int i = 1; i < count; i++) free(frames[i].argb);
        free(frames);
        return aw_img_cache_put(app, key, single, fw, fh);
    }
    while (app->img_cache_bytes + total_bytes > budget) {
        int victim = -1;
        uint32_t oldest = UINT32_MAX;
        for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
            if (app->img_cache[i].argb && app->img_cache[i].last_tick < oldest) {
                oldest = app->img_cache[i].last_tick;
                victim = i;
            }
        }
        if (victim < 0) break;
        aw_img_free_slot(app, victim);
        app->img_cache_evictions++;
    }
    int slot = -1;
    for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
        if (!app->img_cache[i].argb) { slot = i; break; }
    }
    if (slot < 0) {
        int victim = 0;
        uint32_t oldest = app->img_cache[0].last_tick;
        for (int i = 1; i < AW_IMG_CACHE_SLOTS; i++) {
            if (app->img_cache[i].last_tick < oldest) {
                oldest = app->img_cache[i].last_tick;
                victim = i;
            }
        }
        aw_img_free_slot(app, victim);
        app->img_cache_evictions++;
        slot = victim;
    }
    app->img_cache[slot].key = strdup(key);
    if (!app->img_cache[slot].key) {
        for (int i = 0; i < count; i++) free(frames[i].argb);
        free(frames);
        return -1;
    }
    app->img_cache[slot].argb = frames[0].argb;
    app->img_cache[slot].w = (int)frames[0].w;
    app->img_cache[slot].h = (int)frames[0].h;
    app->img_cache[slot].bytes = total_bytes;
    app->img_cache[slot].last_tick = ++app->img_cache_tick;
    app->img_cache[slot].opaque = false;
    app->img_cache[slot].anim_count = count;
    app->img_cache[slot].anim_cur = 0;
    app->img_cache[slot].anim_next_ms = aw_ren_now_ms() + (uint32_t)(frames[0].delay_ms ? frames[0].delay_ms : 100);
    app->img_cache[slot].anim_frames = frames;
    app->img_cache_bytes += total_bytes;
    return slot;
}

int aw_img_cache_get(aw_app_t *app, const char *key) {
    if (!app || !key || !key[0]) return -1;
    for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
        if (app->img_cache[i].key && app->img_cache[i].argb &&
            strcmp(app->img_cache[i].key, key) == 0) {
            app->img_cache[i].last_tick = ++app->img_cache_tick;
            app->img_cache_hits++;
            return i;
        }
    }
    return -1;
}

int aw_img_cache_put(aw_app_t *app, const char *key, uint32_t *argb, int w, int h) {
    if (!app || !key || !argb || w <= 0 || h <= 0) {
        free(argb);
        return -1;
    }
    size_t bytes = (size_t)w * (size_t)h * 4U;
    size_t budget = app->img_cache_budget ? app->img_cache_budget : AW_IMG_CACHE_DEF;
    if (bytes > budget) {
        free(argb);
        return -1;
    }
    /* Evict LRU entries until bytes fit within budget */
    while (app->img_cache_bytes + bytes > budget) {
        int victim = -1;
        uint32_t oldest = UINT32_MAX;
        for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
            if (app->img_cache[i].argb && app->img_cache[i].last_tick < oldest) {
                oldest = app->img_cache[i].last_tick;
                victim = i;
            }
        }
        if (victim < 0) break;
        aw_img_free_slot(app, victim);
        app->img_cache_evictions++;
    }
    int slot = -1;
    for (int i = 0; i < AW_IMG_CACHE_SLOTS; i++) {
        if (!app->img_cache[i].argb) { slot = i; break; }
    }
    if (slot < 0) {
        int victim = 0;
        uint32_t oldest = app->img_cache[0].last_tick;
        for (int i = 1; i < AW_IMG_CACHE_SLOTS; i++) {
            if (app->img_cache[i].last_tick < oldest) {
                oldest = app->img_cache[i].last_tick;
                victim = i;
            }
        }
        aw_img_free_slot(app, victim);
        app->img_cache_evictions++;
        slot = victim;
    }
    app->img_cache[slot].key = strdup(key);
    if (!app->img_cache[slot].key) { free(argb); return -1; }
    bool opaque = true;
    size_t npix = (size_t)w * (size_t)h;
    for (size_t i = 0; i < npix; i++) {
        if ((argb[i] >> 24) != 255U) { opaque = false; break; }
    }
    app->img_cache[slot].argb = argb;
    app->img_cache[slot].w = w;
    app->img_cache[slot].h = h;
    app->img_cache[slot].bytes = bytes;
    app->img_cache[slot].last_tick = ++app->img_cache_tick;
    app->img_cache[slot].opaque = opaque;
    app->img_cache_bytes += bytes;
    return slot;
}

/* ==================== Single-Buffer Pixel Helpers ==================== */
static inline uint32_t aw_div255(uint32_t v) {
    return (v + 1U + (v >> 8)) >> 8;
}

static void aw_swizzle_rgba_to_argb_inplace(uint8_t *buf, size_t n_pixels) {
#ifdef __AMIGAOS68K_POSIX__
    if (n_pixels >= 64U && n_pixels <= 0x01000000U) {
        amiga_xexp_req_t xr;
        memset(&xr, 0, sizeof(xr));
        xr.op = AMIGA_XEXP_DT_RGBA32_TO_ARGB;
        xr.src_va = (uint32_t)(uintptr_t)buf;
        xr.dst_va = (uint32_t)(uintptr_t)buf;
        xr.arg[0] = (uint32_t)n_pixels;
        if (amiga_xexp_call(&xr) == 0 && xr.res == 0U) return;
    }
#endif
    uint32_t *out = (uint32_t *)buf;
    for (size_t i = 0; i < n_pixels; i++) {
        uint8_t r = buf[i * 4 + 0];
        uint8_t g = buf[i * 4 + 1];
        uint8_t b = buf[i * 4 + 2];
        uint8_t a = buf[i * 4 + 3];
        out[i] = aw_argb(a, r, g, b);
    }
}

static void aw_downscale_argb_inplace(uint32_t **argb, int *w, int *h, int max_w, int max_h) {
    int sw = *w, sh = *h;
    if (!*argb || sw <= 0 || sh <= 0) return;
    if (sw <= max_w && sh <= max_h) return;
    int dw = sw, dh = sh;
    if (dw > max_w) { dh = (int)(((long long)dh * max_w) / dw); dw = max_w; }
    if (dh > max_h) { dw = (int)(((long long)dw * max_h) / dh); dh = max_h; }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    uint32_t *dst = (uint32_t *)malloc((size_t)dw * (size_t)dh * 4U);
    if (!dst) return;
#ifdef __AMIGAOS68K_POSIX__
    {
        amiga_xexp_req_t xr;
        memset(&xr, 0, sizeof(xr));
        xr.op = AMIGA_XEXP_DT_SCALE_BILIN;
        xr.src_va = (uint32_t)(uintptr_t)(*argb);
        xr.dst_va = (uint32_t)(uintptr_t)dst;
        xr.arg[0] = (uint32_t)sw;
        xr.arg[1] = (uint32_t)sh;
        xr.arg[2] = (uint32_t)dw;
        xr.arg[3] = (uint32_t)dh;
        if (amiga_xexp_call(&xr) == 0 && xr.res == 0U) {
            free(*argb);
            *argb = dst;
            *w = dw;
            *h = dh;
            return;
        }
    }
#endif
    const uint32_t *src = *argb;
    for (int y = 0; y < dh; y++) {
        int sy0 = (int)(((long long)y * sh) / dh);
        int sy1 = (int)(((long long)(y + 1) * sh) / dh);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > sh) sy1 = sh;
        for (int x = 0; x < dw; x++) {
            int sx0 = (int)(((long long)x * sw) / dw);
            int sx1 = (int)(((long long)(x + 1) * sw) / dw);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sx1 > sw) sx1 = sw;
            uint32_t sa = 0, sr = 0, sg = 0, sb = 0, cnt = 0;
            for (int yy = sy0; yy < sy1; yy++) {
                const uint32_t *srow = src + (size_t)yy * (size_t)sw;
                for (int xx = sx0; xx < sx1; xx++) {
                    uint32_t p = srow[xx];
                    sa += (p >> 24) & 255U;
                    sr += (p >> 16) & 255U;
                    sg += (p >> 8) & 255U;
                    sb += p & 255U;
                    cnt++;
                }
            }
            if (cnt == 0) cnt = 1;
            dst[(size_t)y * (size_t)dw + (size_t)x] =
                aw_argb((uint8_t)(sa / cnt), (uint8_t)(sr / cnt),
                        (uint8_t)(sg / cnt), (uint8_t)(sb / cnt));
        }
    }
    free(*argb);
    *argb = dst;
    *w = dw;
    *h = dh;
}

static inline void aw_put_px_fast(uint32_t *dst_ptr, uint32_t c) {
    uint32_t a = c >> 24;
    if (a == 255U) { *dst_ptr = c; return; }
    if (a == 0U) return;
    uint32_t dst = *dst_ptr;
    uint32_t ia = 255U - a;
    uint32_t r = aw_div255(((c >> 16) & 255U) * a + ((dst >> 16) & 255U) * ia);
    uint32_t g = aw_div255(((c >> 8) & 255U) * a + ((dst >> 8) & 255U) * ia);
    uint32_t b = aw_div255((c & 255U) * a + (dst & 255U) * ia);
    *dst_ptr = 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void aw_fill_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, uint32_t c) {
    uint32_t a = c >> 24;
    if (a == 0U) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > fw) w = fw - x;
    if (y + h > fh) h = fh - y;
    if (w <= 0 || h <= 0) return;
#ifdef __AMIGAOS68K_POSIX__
    if ((size_t)w * (size_t)h >= 1024U) {
        amiga_xexp_req_t xr;
        memset(&xr, 0, sizeof(xr));
        xr.op = (a == 255U) ? AMIGA_XEXP_FILL_RECT : AMIGA_XEXP_BLEND_RECT;
        xr.dst_va = (uint32_t)(uintptr_t)fb;
        xr.arg[0] = (uint32_t)fw;
        xr.arg[1] = (uint32_t)x;
        xr.arg[2] = (uint32_t)y;
        xr.arg[3] = (uint32_t)w;
        xr.arg[4] = (uint32_t)h;
        xr.arg[5] = c;
        if (amiga_xexp_call(&xr) == 0 && xr.res == 0U) return;
    }
#endif
    int end = x + w;
    if (a < 255U) {
        for (int j = y; j < y + h; j++) {
            uint32_t *row = fb + j * fw;
            for (int i = x; i < end; i++) aw_put_px_fast(&row[i], c);
        }
        return;
    }
    for (int j = y; j < y + h; j++) {
        uint32_t *row = fb + j * fw;
        int i = x;
        for (; i + 4 <= end; i += 4) {
            row[i]     = c;
            row[i + 1] = c;
            row[i + 2] = c;
            row[i + 3] = c;
        }
        for (; i < end; i++) row[i] = c;
    }
}

static void aw_draw_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, int bw, uint32_t c) {
    aw_fill_rect(fb, fw, fh, x, y, w, bw, c);
    aw_fill_rect(fb, fw, fh, x, y + h - bw, w, bw, c);
    aw_fill_rect(fb, fw, fh, x, y, bw, h, c);
    aw_fill_rect(fb, fw, fh, x + w - bw, y, bw, h, c);
}

static void aw_blit_img(uint32_t *fb, int fw, int fh, int dx, int dy,
                        const uint32_t *src, int sw, int sh, bool opaque, int clip_y0, int clip_y1) {
    if (!src || sw <= 0 || sh <= 0) return;
    int y0 = dy < clip_y0 ? clip_y0 : dy;
    if (y0 < 0) y0 = 0;
    int y1 = dy + sh;
    if (y1 > clip_y1) y1 = clip_y1;
    if (y1 > fh) y1 = fh;
    int x0 = dx < 0 ? 0 : dx;
    int x1 = dx + sw;
    if (x1 > fw) x1 = fw;
    if (x0 >= x1 || y0 >= y1) return;
    int sx0 = x0 - dx;
    int n = x1 - x0;
    if (opaque) {
        size_t row_bytes = (size_t)n * 4U;
        for (int py = y0; py < y1; py++) {
            const uint32_t *sr = src + (size_t)(py - dy) * (size_t)sw + (size_t)sx0;
            uint32_t *dr = fb + (size_t)py * (size_t)fw + (size_t)x0;
            memcpy(dr, sr, row_bytes);
        }
        return;
    }
    for (int py = y0; py < y1; py++) {
        const uint32_t *sr = src + (size_t)(py - dy) * (size_t)sw + (size_t)sx0;
        uint32_t *dr = fb + (size_t)py * (size_t)fw + (size_t)x0;
        for (int i = 0; i < n; i++) {
            uint32_t c = sr[i];
            uint32_t a = c >> 24;
            if (a == 255U) dr[i] = c;
            else if (a) aw_put_px_fast(&dr[i], c);
        }
    }
}

static void aw_blit_img_scaled_clip(uint32_t *fb, int fw, int fh, int dx, int dy, int dw, int dh,
                                    const uint32_t *src, int sw, int sh, bool opaque,
                                    int clip_x0, int clip_y0, int clip_x1, int clip_y1) {
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    if (dw == sw && dh == sh && clip_x0 <= 0 && clip_x1 >= fw) {
        aw_blit_img(fb, fw, fh, dx, dy, src, sw, sh, opaque, clip_y0, clip_y1);
        return;
    }
    int y0 = dy < clip_y0 ? clip_y0 : dy;
    if (y0 < 0) y0 = 0;
    int y1 = dy + dh;
    if (y1 > clip_y1) y1 = clip_y1;
    if (y1 > fh) y1 = fh;
    int x0 = dx < clip_x0 ? clip_x0 : dx;
    if (x0 < 0) x0 = 0;
    int x1 = dx + dw;
    if (x1 > clip_x1) x1 = clip_x1;
    if (x1 > fw) x1 = fw;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t step_x = (uint32_t)(((uint64_t)(uint32_t)sw << 16) / (uint32_t)dw);
    uint32_t step_y = (uint32_t)(((uint64_t)(uint32_t)sh << 16) / (uint32_t)dh);
    uint32_t start_fx = (uint32_t)(x0 - dx) * step_x;
    uint32_t fy = (uint32_t)(y0 - dy) * step_y;
    int n = x1 - x0;
    for (int py = y0; py < y1; py++, fy += step_y) {
        int sy = (int)(fy >> 16);
        if (sy >= sh) sy = sh - 1;
        const uint32_t *sr = src + (size_t)sy * (size_t)sw;
        uint32_t *dr = fb + (size_t)py * (size_t)fw + (size_t)x0;
        uint32_t fx = start_fx;
        if (opaque) {
            for (int i = 0; i < n; i++, fx += step_x) {
                int sx = (int)(fx >> 16);
                if (sx >= sw) sx = sw - 1;
                dr[i] = sr[sx];
            }
        } else {
            for (int i = 0; i < n; i++, fx += step_x) {
                int sx = (int)(fx >> 16);
                if (sx >= sw) sx = sw - 1;
                uint32_t c = sr[sx];
                uint32_t a = c >> 24;
                if (a == 255U) dr[i] = c;
                else if (a) aw_put_px_fast(&dr[i], c);
            }
        }
    }
}


static const aw_glyph_entry_t *aw_glyph_get(int face_idx, int px, uint32_t ch) {
    if (face_idx < 0 || face_idx >= AW_FACE_COUNT) face_idx = AW_FACE_SANS_REG;
    if (ch >= 32U && ch < 128U && g_ascii_px[face_idx] == px) {
        const aw_glyph_entry_t *ae = g_ascii_cache[face_idx][ch - 32U];
        if (ae) { g_glyph_hits++; return ae; }
    }
    FT_Face face = g_faces[face_idx];
    if (!face) return NULL;
    uint32_t key = ((uint32_t)(face_idx & 0x0F) << 24) | ((uint32_t)(px & 0xFF) << 16) | (ch & 0xFFFFU);
    if (key == 0U) key = 1U;
    uint32_t set = ((key * 2654435761U) >> 23) & (AW_GLYPH_SETS - 1U);
    if (g_glyph_slab) {
        if (g_glyph_tab[set][0].key == key) {
            g_glyph_hits++;
            g_glyph_lru[set] = 1U;
            if (ch >= 32U && ch < 128U) {
                if (g_ascii_px[face_idx] != px) {
                    memset(g_ascii_cache[face_idx], 0, sizeof(g_ascii_cache[face_idx]));
                    g_ascii_px[face_idx] = px;
                }
                g_ascii_cache[face_idx][ch - 32U] = &g_glyph_tab[set][0];
            }
            return &g_glyph_tab[set][0];
        }
        if (g_glyph_tab[set][1].key == key) {
            g_glyph_hits++;
            g_glyph_lru[set] = 0U;
            if (ch >= 32U && ch < 128U) {
                if (g_ascii_px[face_idx] != px) {
                    memset(g_ascii_cache[face_idx], 0, sizeof(g_ascii_cache[face_idx]));
                    g_ascii_px[face_idx] = px;
                }
                g_ascii_cache[face_idx][ch - 32U] = &g_glyph_tab[set][1];
            }
            return &g_glyph_tab[set][1];
        }
    }
    g_glyph_misses++;
    if (g_face_px[face_idx] != px) {
        FT_Set_Pixel_Sizes(face, 0, (FT_UInt)px);
        g_face_px[face_idx] = px;
    }
    if (FT_Load_Char(face, (FT_ULong)ch, FT_LOAD_RENDER | FT_LOAD_NO_HINTING) != 0) return NULL;
    FT_GlyphSlot g = face->glyph;
    size_t gw = g->bitmap.width;
    size_t gh = g->bitmap.rows;
    size_t need = gw * gh;
    if (!g_glyph_slab || need > 4096U) return NULL;
    if (g_glyph_used + need > AW_GLYPH_SLAB_BYTES) aw_glyph_cache_clear();
    uint32_t off = (uint32_t)g_glyph_used;
    for (size_t r = 0; r < gh; r++) {
        memcpy(g_glyph_slab + off + r * gw, g->bitmap.buffer + r * (size_t)g->bitmap.pitch, gw);
    }
    g_glyph_used += need;
    uint8_t way = (g_glyph_tab[set][0].key == 0U) ? 0U :
                  ((g_glyph_tab[set][1].key == 0U) ? 1U : g_glyph_lru[set]);
    g_glyph_lru[set] = (uint8_t)(way ^ 1U);
    aw_glyph_entry_t *e = &g_glyph_tab[set][way];
    /* Invalidate any stale ASCII direct-cache pointer referencing this evicted slot */
    if (e->key) {
        int ef = (int)((e->key >> 24) & 0x0FU);
        int ep = (int)((e->key >> 16) & 0xFFU);
        uint32_t ec = e->key & 0xFFFFU;
        if (ef < AW_FACE_COUNT && ec >= 32U && ec < 128U && g_ascii_px[ef] == ep && g_ascii_cache[ef][ec - 32U] == e) {
            g_ascii_cache[ef][ec - 32U] = NULL;
        }
    }
    e->key = key;
    e->bmp_left = (int16_t)g->bitmap_left;
    e->bmp_top = (int16_t)g->bitmap_top;
    e->w = (uint16_t)gw;
    e->h = (uint16_t)gh;
    e->adv_x = (int16_t)(g->advance.x >> 6);
    e->slab_off = off;
    if (ch >= 32U && ch < 128U) {
        if (g_ascii_px[face_idx] != px) {
            memset(g_ascii_cache[face_idx], 0, sizeof(g_ascii_cache[face_idx]));
            g_ascii_px[face_idx] = px;
        }
        g_ascii_cache[face_idx][ch - 32U] = e;
    }
    return e;
}

static uint32_t aw_utf8_next(const char **pp) {
    const unsigned char *s = (const unsigned char *)*pp;
    unsigned char c = *s;
    if (c == 0) return 0;
    if (c < 0x80U) { *pp = (const char *)(s + 1); return c; }
    if ((c & 0xE0U) == 0xC0U && (s[1] & 0xC0U) == 0x80U) {
        uint32_t cp = ((uint32_t)(c & 0x1FU) << 6) | (uint32_t)(s[1] & 0x3FU);
        *pp = (const char *)(s + 2);
        return cp;
    }
    if ((c & 0xF0U) == 0xE0U && (s[1] & 0xC0U) == 0x80U && (s[2] & 0xC0U) == 0x80U) {
        uint32_t cp = ((uint32_t)(c & 0x0FU) << 12) | ((uint32_t)(s[1] & 0x3FU) << 6) | (uint32_t)(s[2] & 0x3FU);
        *pp = (const char *)(s + 3);
        return cp;
    }
    if ((c & 0xF8U) == 0xF0U && s[1] && s[2] && s[3]) {
        *pp = (const char *)(s + 4);
        return 0x2022U; /* compact fallback for 4-byte emoji/sym */
    }
    *pp = (const char *)(s + 1);
    return (uint32_t)c;
}

int aw_measure_char(uint32_t cp, int px, uint16_t font_flags) {
    if (px < 8) px = 12;
    if (px > 48) px = 48;
    int fidx = aw_pick_face_idx(font_flags);
    if (!g_faces[fidx]) {
        return (px * 58) / 100 > 4 ? (px * 58) / 100 : 4;
    }
    const aw_glyph_entry_t *ge = aw_glyph_get(fidx, px, cp);
    if (!ge) return (cp == ' ') ? (px / 3) : (px / 2);
    return ge->adv_x > 0 ? (int)ge->adv_x : (px / 3);
}

int aw_measure_text(const char *s, size_t len, int px, uint16_t font_flags) {
    if (!s || len == 0) return 0;
    if (px < 8) px = 12;
    if (px > 48) px = 48;
    int fidx = aw_pick_face_idx(font_flags);
    bool have_ft = (g_faces[fidx] != NULL);
    int total = 0;
    const char *p = s;
    const char *end = s + len;
    while (p < end && *p) {
        if (*p == '\n') break;
        const char *prev = p;
        uint32_t ch = aw_utf8_next(&p);
        if (p > end) p = end;
        if (p == prev) break;
        if (ch < 32U) continue;
        if (!have_ft) {
            total += (px * 58) / 100 > 4 ? (px * 58) / 100 : 4;
        } else {
            const aw_glyph_entry_t *ge = aw_glyph_get(fidx, px, ch);
            total += ge ? (int)ge->adv_x : (px / 3);
        }
    }
    return total;
}

static int aw_draw_text_ex(uint32_t *fb, int fw, int fh, int x, int y, const char *s,
                           int px_size, uint32_t color, uint16_t font_flags,
                           int max_w, int clip_x0, int clip_y0, int clip_x1, int clip_y1,
                           int letter_spacing) {
    if (!s || !s[0]) return 0;
    uint32_t alpha_mul = color >> 24;
    if (alpha_mul == 0U) alpha_mul = 255U;
    int px = px_size > 8 ? px_size : 12;
    if (px > 48) px = 48;
    int cx0 = clip_x0 < 0 ? 0 : clip_x0;
    int cx1 = clip_x1 > fw ? fw : clip_x1;
    int cy0 = clip_y0 < 0 ? 0 : clip_y0;
    int cy1 = clip_y1 > fh ? fh : clip_y1;
    if (cx0 >= cx1 || cy0 >= cy1) return 0;
    if (y - px - 4 > cy1 || y + (px / 2) + 4 < cy0) return 0;
    int fidx = aw_pick_face_idx(font_flags);
    if (!g_faces[fidx]) {
        int cx = x;
        for (const char *p = s; *p && (max_w <= 0 || cx - x + 7 <= max_w); p++) {
            if (*p != ' ' && cx + 5 > cx0 && cx + 1 < cx1) {
                aw_fill_rect(fb, fw, fh, cx + 1, y - 6, 4, 6, (alpha_mul << 24) | (color & 0x00FFFFFFU));
            }
            cx += 6 + letter_spacing;
        }
        return cx - x;
    }
    uint32_t opaque_c = 0xFF000000U | (color & 0x00FFFFFFU);
    uint32_t fg_rb = color & 0x00FF00FFU;
    uint32_t fg_g  = color & 0x0000FF00U;
    int cx = x;
    const char *p = s;
    while (*p) {
        if (*p == '\n') break;
        uint32_t ch = aw_utf8_next(&p);
        if (ch < 32U) continue;
        if (max_w > 0 && cx - x + px / 2 > max_w) break;
        if (cx >= cx1) break;
        const aw_glyph_entry_t *ge = aw_glyph_get(fidx, px, ch);
        if (!ge) {
            if (g_glyph_slab) { cx += px / 2 + letter_spacing; continue; }
            continue;
        }
        int gx = cx + ge->bmp_left;
        int gy = y - ge->bmp_top;
        int ry0 = gy < cy0 ? cy0 - gy : 0;
        int ry1 = gy + (int)ge->h > cy1 ? cy1 - gy : (int)ge->h;
        int rx0 = gx < cx0 ? cx0 - gx : 0;
        int rx1 = gx + (int)ge->w > cx1 ? cx1 - gx : (int)ge->w;
        const uint8_t *bmp = g_glyph_slab + ge->slab_off;
        for (int r = ry0; r < ry1; r++) {
            uint32_t *drow = fb + (size_t)(gy + r) * (size_t)fw + (size_t)gx;
            const uint8_t *srow = bmp + (size_t)r * (size_t)ge->w;
            for (int c = rx0; c < rx1; c++) {
                uint32_t a = srow[c];
                if (alpha_mul < 255U) a = aw_div255(a * alpha_mul);
                if (a > 8U) {
                    if (a == 255U) {
                        drow[c] = opaque_c;
                    } else {
                        uint32_t dst = drow[c];
                        uint32_t ia = 255U - a;
                        uint32_t rb = ((fg_rb * a + (dst & 0x00FF00FFU) * ia + 0x00800080U) >> 8) & 0x00FF00FFU;
                        uint32_t gg = ((fg_g  * a + (dst & 0x0000FF00U) * ia + 0x00008000U) >> 8) & 0x0000FF00U;
                        drow[c] = 0xFF000000U | rb | gg;
                    }
                }
            }
        }
        cx += ge->adv_x + letter_spacing;
        if (cx < x) cx = x;
    }
    return cx - x;
}


static int aw_draw_text(uint32_t *fb, int fw, int fh, int x, int y, const char *s,
                        int px_size, uint32_t color, bool mono, int max_w, int clip_y0, int clip_y1) {
    return aw_draw_text_ex(fb, fw, fh, x, y, s, px_size, color,
                           mono ? AW_FONT_MONO : 0U, max_w, 0, clip_y0, fw, clip_y1, 0);
}

static int aw_draw_text_wrap_clip(uint32_t *fb, int fw, int fh, int x, int y, const char *s,
                                  int px_size, uint32_t color, uint16_t font_flags,
                                  int max_w, int clip_x0, int clip_y0, int clip_x1, int clip_y1,
                                  int letter_spacing, uint32_t text_shadow_color, int ts_x, int ts_y) {
    if (!s || !s[0]) return 0;
    int lh = px_size + 5;
    if (max_w < 24) max_w = 24;
    const char *p = s;
    int row = 0;
    while (*p && row < 200) {
        int ly = y + row * lh;
        if (ly > clip_y1) break;
        const char *nl = strchr(p, '\n');
        size_t seg_len = nl ? (size_t)(nl - p) : strlen(p);
        if (seg_len == 0 && nl) { row++; p = nl + 1; continue; }
        /* Measure how much fits in max_w */
        size_t take = 0, last_sp = 0;
        int wsum = 0;
        const char *scan = p;
        const char *seg_end = p + seg_len;
        while (scan < seg_end) {
            const char *prev = scan;
            uint32_t cp = aw_utf8_next(&scan);
            if (scan > seg_end) scan = seg_end;
            if (scan == prev) break;
            int cw = aw_measure_char(cp, px_size, font_flags) + letter_spacing;
            if (cw < 1) cw = 1;
            if (wsum + cw > max_w && take > 0) break;
            wsum += cw;
            take = (size_t)(scan - p);
            if (cp == ' ') last_sp = take;
        }
        if (take < seg_len && last_sp > 0 && !(font_flags & AW_FONT_MONO)) take = last_sp;
        if (take == 0) take = seg_len < 16 ? seg_len : 16;
        if (ly + lh >= clip_y0) {
            char line[512];
            size_t cp = take < sizeof(line) - 1 ? take : sizeof(line) - 1;
            memcpy(line, p, cp);
            line[cp] = 0;
            if (text_shadow_color >> 24) {
                aw_draw_text_ex(fb, fw, fh, x + ts_x, ly + px_size + ts_y, line, px_size,
                                text_shadow_color, font_flags, max_w + 8,
                                clip_x0, clip_y0, clip_x1, clip_y1, letter_spacing);
            }
            aw_draw_text_ex(fb, fw, fh, x, ly + px_size, line, px_size, color, font_flags,
                            max_w + 8, clip_x0, clip_y0, clip_x1, clip_y1, letter_spacing);
        }
        p += take;
        if (take == seg_len && nl) p = nl + 1;
        else while (*p == ' ') p++;
        row++;
    }
    return row * lh;
}

/* ==================== Single-Buffer Image Decoders ==================== */
typedef struct aw_png_src { const uint8_t *d; size_t len, pos; } aw_png_src_t;
static void aw_png_read(png_structp png, png_bytep out, png_size_t n) {
    aw_png_src_t *s = (aw_png_src_t *)png_get_io_ptr(png);
    if (s->pos + n > s->len) png_error(png, "EOF");
    memcpy(out, s->d + s->pos, n);
    s->pos += n;
}

static int aw_dec_png(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh) {
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) return -1;
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); return -1; }
    if (setjmp(png_jmpbuf(png))) { png_destroy_read_struct(&png, &info, NULL); return -1; }
    aw_png_src_t src = { d, len, 0 };
    png_set_read_fn(png, &src, aw_png_read);
    png_read_info(png, info);
    png_uint_32 w = png_get_image_width(png, info);
    png_uint_32 h = png_get_image_height(png, info);
    if (w == 0 || h == 0 || w > 4096 || h > 4096) {
        png_destroy_read_struct(&png, &info, NULL);
        return -1;
    }
    int ct = png_get_color_type(png, info);
    int bd = png_get_bit_depth(png, info);
    if (bd == 16) png_set_strip_16(png);
    if (ct == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ct == PNG_COLOR_TYPE_GRAY && bd < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
    png_read_update_info(png, info);

    uint8_t *buf = (uint8_t *)malloc((size_t)w * (size_t)h * 4U);
    png_bytep *rows = (png_bytep *)malloc((size_t)h * sizeof(png_bytep));
    if (!buf || !rows) { free(buf); free(rows); png_destroy_read_struct(&png, &info, NULL); return -1; }
    for (png_uint_32 y = 0; y < h; y++) rows[y] = buf + (size_t)y * (size_t)w * 4U;
    png_read_image(png, rows);
    png_destroy_read_struct(&png, &info, NULL);
    free(rows);
    /* Single-buffer in-place swizzle + viewport cap downscale */
    aw_swizzle_rgba_to_argb_inplace(buf, (size_t)w * (size_t)h);
    uint32_t *argb = (uint32_t *)buf;
    int iw = (int)w, ih = (int)h;
    aw_downscale_argb_inplace(&argb, &iw, &ih, AW_IMG_MAX_W, AW_IMG_MAX_H);
    *out = argb; *ow = iw; *oh = ih;
    return 0;
}

struct aw_jpeg_err {
    struct jpeg_error_mgr pub;
    jmp_buf jb;
};

static void aw_jpeg_error_exit(j_common_ptr cinfo) {
    struct aw_jpeg_err *e = (struct aw_jpeg_err *)cinfo->err;
    longjmp(e->jb, 1);
}

static int aw_dec_jpeg(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh) {
    struct jpeg_decompress_struct cinfo;
    struct aw_jpeg_err jerr;
    uint32_t * volatile argb = NULL;
    uint8_t * volatile row = NULL;
    memset(&cinfo, 0, sizeof(cinfo));
    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = aw_jpeg_error_exit;
    if (setjmp(jerr.jb)) {
        free(row);
        free(argb);
        jpeg_destroy_decompress(&cinfo);
        return -1;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, d, len);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) { jpeg_destroy_decompress(&cinfo); return -1; }
    cinfo.out_color_space = JCS_RGB;
    /* Hardware-friendly libjpeg DCT downscale when image exceeds viewport */
    cinfo.scale_num = 1;
    if (cinfo.image_width > (JDIMENSION)(AW_IMG_MAX_W * 4) || cinfo.image_height > (JDIMENSION)(AW_IMG_MAX_H * 4))
        cinfo.scale_denom = 8;
    else if (cinfo.image_width > (JDIMENSION)(AW_IMG_MAX_W * 2) || cinfo.image_height > (JDIMENSION)(AW_IMG_MAX_H * 2))
        cinfo.scale_denom = 4;
    else if (cinfo.image_width > (JDIMENSION)AW_IMG_MAX_W || cinfo.image_height > (JDIMENSION)AW_IMG_MAX_H)
        cinfo.scale_denom = 2;
    else
        cinfo.scale_denom = 1;

    jpeg_start_decompress(&cinfo);
    int w = (int)cinfo.output_width, h = (int)cinfo.output_height;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        jpeg_destroy_decompress(&cinfo);
        return -1;
    }
    uint32_t *argb_buf = (uint32_t *)malloc((size_t)w * (size_t)h * 4U);
    uint8_t *row_buf = (uint8_t *)malloc((size_t)w * 3U);
    argb = argb_buf;
    row = row_buf;
    if (!argb_buf || !row_buf) { free(argb_buf); free(row_buf); jpeg_destroy_decompress(&cinfo); return -1; }
    while (cinfo.output_scanline < cinfo.output_height) {
        int y = (int)cinfo.output_scanline;
        JSAMPROW rp = row_buf;
        jpeg_read_scanlines(&cinfo, &rp, 1);
        for (int x = 0; x < w; x++) {
            argb_buf[y * w + x] = aw_argb(255, row_buf[x * 3], row_buf[x * 3 + 1], row_buf[x * 3 + 2]);
        }
    }
    free(row_buf);
    row = NULL;
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    aw_downscale_argb_inplace(&argb_buf, &w, &h, AW_IMG_MAX_W, AW_IMG_MAX_H);
    *out = argb_buf; *ow = w; *oh = h;
    return 0;
}


int aw_decode_svg_bytes(const char *svg_text, uint32_t **out_argb, int *out_w, int *out_h) {
    if (!svg_text) return -1;
    char *copy = strdup(svg_text);
    if (!copy) return -1;
    NSVGimage *img = nsvgParse(copy, "px", 96.0f);
    free(copy);
    if (!img) return -1;
    int w = (int)img->width, h = (int)img->height;
    if (w <= 0) w = 240;
    if (h <= 0) h = 100;
    if (w > 640) { h = (h * 640) / w; w = 640; }
    if (h > 320) { w = (w * 320) / h; h = 320; }
    float scale = (img->width > 0) ? ((float)w / img->width) : 1.0f;
    NSVGrasterizer *rast = nsvgCreateRasterizer();
    uint8_t *buf = (uint8_t *)calloc((size_t)w * (size_t)h * 4U, 1);
    if (!rast || !buf) {
        free(buf);
        if (rast) nsvgDeleteRasterizer(rast);
        nsvgDelete(img);
        return -1;
    }
    nsvgRasterize(rast, img, 0, 0, scale, buf, w, h, w * 4);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(img);
    aw_swizzle_rgba_to_argb_inplace(buf, (size_t)w * (size_t)h);
    *out_argb = (uint32_t *)buf; *out_w = w; *out_h = h;
    return 0;
}

static bool aw_buf_contains_svg(const uint8_t *data, size_t len) {
    size_t scan = len < 2048U ? len : 2048U;
    if (scan < 4U) return false;
    for (size_t i = 0; i + 4U <= scan; i++) {
        if (data[i] == '<' && (data[i + 1] == 's' || data[i + 1] == 'S') &&
            (data[i + 2] == 'v' || data[i + 2] == 'V') &&
            (data[i + 3] == 'g' || data[i + 3] == 'G')) return true;
    }
    return false;
}

/* Clean-room in-memory BMP decoder (24/32-bit uncompressed) */
static int aw_dec_bmp(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh) {
    if (len < 54 || d[0] != 'B' || d[1] != 'M') return -1;
    uint32_t off = (uint32_t)d[10] | ((uint32_t)d[11] << 8) | ((uint32_t)d[12] << 16) | ((uint32_t)d[13] << 24);
    int32_t w = (int32_t)((uint32_t)d[18] | ((uint32_t)d[19] << 8) | ((uint32_t)d[20] << 16) | ((uint32_t)d[21] << 24));
    int32_t h = (int32_t)((uint32_t)d[22] | ((uint32_t)d[23] << 8) | ((uint32_t)d[24] << 16) | ((uint32_t)d[25] << 24));
    uint16_t bpp = (uint16_t)((uint16_t)d[28] | ((uint16_t)d[29] << 8));
    bool top_down = false;
    if (h < 0) { h = -h; top_down = true; }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || (bpp != 24 && bpp != 32)) return -1;
    size_t row_bytes = (((size_t)w * bpp + 31U) / 32U) * 4U;
    if ((size_t)off + row_bytes * (size_t)h > len) return -1;
    uint32_t *argb = (uint32_t *)malloc((size_t)w * (size_t)h * 4U);
    if (!argb) return -1;
    for (int y = 0; y < h; y++) {
        int sy = top_down ? y : (h - 1 - y);
        const uint8_t *sr = d + off + (size_t)sy * row_bytes;
        uint32_t *dr = argb + (size_t)y * (size_t)w;
        if (bpp == 32) {
            for (int x = 0; x < w; x++) {
                uint8_t b = sr[x * 4], g = sr[x * 4 + 1], r = sr[x * 4 + 2], a = sr[x * 4 + 3];
                dr[x] = aw_argb(a ? a : 255, r, g, b);
            }
        } else {
            for (int x = 0; x < w; x++) {
                dr[x] = aw_argb(255, sr[x * 3 + 2], sr[x * 3 + 1], sr[x * 3]);
            }
        }
    }
    int iw = w, ih = h;
    aw_downscale_argb_inplace(&argb, &iw, &ih, AW_IMG_MAX_W, AW_IMG_MAX_H);
    *out = argb; *ow = iw; *oh = ih;
    return 0;
}

/* Clean-room in-memory GIF87a/89a first-frame LZW decoder */
static int aw_dec_gif(const uint8_t *d, size_t len, uint32_t **out, int *ow, int *oh) {
    if (len < 14 || (memcmp(d, "GIF87a", 6) != 0 && memcmp(d, "GIF89a", 6) != 0)) return -1;
    int gw = (int)d[6] | ((int)d[7] << 8);
    int gh = (int)d[8] | ((int)d[9] << 8);
    uint8_t packed = d[10];
    if (gw <= 0 || gh <= 0 || gw > 2048 || gh > 2048) return -1;
    size_t pos = 13;
    uint32_t gct[256];
    for (int i = 0; i < 256; i++) gct[i] = 0xFF000000U;
    if (packed & 0x80U) {
        int n = 1 << ((packed & 7U) + 1);
        if (pos + (size_t)n * 3U > len) return -1;
        for (int i = 0; i < n; i++) {
            gct[i] = aw_argb(255, d[pos], d[pos + 1], d[pos + 2]);
            pos += 3;
        }
    }
    int trans_idx = -1;
    while (pos < len) {
        uint8_t blk = d[pos++];
        if (blk == 0x3BU) break;
        if (blk == 0x21U) {
            if (pos >= len) break;
            uint8_t lbl = d[pos++];
            if (lbl == 0xF9U && pos < len && d[pos] == 4 && pos + 5 <= len) {
                if (d[pos + 1] & 1U) trans_idx = d[pos + 4];
            }
            while (pos < len) {
                uint8_t sz = d[pos++];
                if (sz == 0) break;
                pos += sz;
            }
            continue;
        }
        if (blk == 0x2CU) {
            if (pos + 9 > len) return -1;
            int ix = (int)d[pos] | ((int)d[pos + 1] << 8);
            int iy = (int)d[pos + 2] | ((int)d[pos + 3] << 8);
            int iw = (int)d[pos + 4] | ((int)d[pos + 5] << 8);
            int ih = (int)d[pos + 6] | ((int)d[pos + 7] << 8);
            uint8_t ipk = d[pos + 8];
            pos += 9;
            uint32_t *ct = gct;
            uint32_t lct[256];
            if (ipk & 0x80U) {
                int n = 1 << ((ipk & 7U) + 1);
                if (pos + (size_t)n * 3U > len) return -1;
                for (int i = 0; i < n; i++) {
                    lct[i] = aw_argb(255, d[pos], d[pos + 1], d[pos + 2]);
                    pos += 3;
                }
                ct = lct;
            }
            if (pos >= len) return -1;
            int min_cs = d[pos++];
            if (min_cs < 2 || min_cs > 8) return -1;
            /* Concatenate sub-blocks */
            size_t bcap = len - pos + 4, blen = 0;
            uint8_t *bs = (uint8_t *)malloc(bcap);
            if (!bs) return -1;
            while (pos < len) {
                uint8_t sz = d[pos++];
                if (sz == 0) break;
                if (pos + sz > len) { free(bs); return -1; }
                memcpy(bs + blen, d + pos, sz);
                blen += sz;
                pos += sz;
            }
            size_t npix = (size_t)gw * (size_t)gh;
            uint32_t *argb = (uint32_t *)calloc(npix, 4U);
            if (!argb) { free(bs); return -1; }
            int clear = 1 << min_cs, eoi = clear + 1, next_code = eoi + 1;
            int cs = min_cs + 1, mask = (1 << cs) - 1;
            int prefix[4096]; uint8_t suffix[4096], stack[4096];
            for (int i = 0; i < clear; i++) { prefix[i] = -1; suffix[i] = (uint8_t)i; }
            size_t bit_pos = 0, out_i = 0, max_out = (size_t)iw * (size_t)ih;
            int old_code = -1, first = 0;
            bool interlace = (ipk & 0x40U) != 0;
            static const int istart[4] = { 0, 4, 2, 1 };
            static const int istep[4]  = { 8, 8, 4, 2 };
            int ipass = 0, irow = 0;
            while (out_i < max_out && (bit_pos >> 3) < blen) {
                size_t byte_i = bit_pos >> 3;
                uint32_t acc = bs[byte_i];
                if (byte_i + 1 < blen) acc |= (uint32_t)bs[byte_i + 1] << 8;
                if (byte_i + 2 < blen) acc |= (uint32_t)bs[byte_i + 2] << 16;
                int code = (int)((acc >> (bit_pos & 7)) & (uint32_t)mask);
                bit_pos += (size_t)cs;
                if (code == clear) {
                    cs = min_cs + 1; mask = (1 << cs) - 1; next_code = eoi + 1; old_code = -1; continue;
                }
                if (code == eoi) break;
                int in_code = code, sp = 0;
                if (code >= next_code) {
                    if (old_code < 0 || sp >= 4096) break;
                    stack[sp++] = (uint8_t)first;
                    code = old_code;
                }
                while (code >= clear && sp < 4095) {
                    stack[sp++] = suffix[code];
                    code = prefix[code];
                }
                if (code < 0 || code >= 256) break;
                first = suffix[code];
                stack[sp++] = (uint8_t)first;
                while (sp > 0 && out_i < max_out) {
                    uint8_t ci = stack[--sp];
                    int px = (int)(out_i % (size_t)iw);
                    int py_raw = (int)(out_i / (size_t)iw);
                    int py = py_raw;
                    if (interlace) {
                        py = istart[ipass] + irow * istep[ipass];
                        if (px == iw - 1) {
                            irow++;
                            while (ipass < 3 && istart[ipass] + irow * istep[ipass] >= ih) { ipass++; irow = 0; }
                        }
                    }
                    int dx = ix + px, dy = iy + py;
                    if (dx >= 0 && dx < gw && dy >= 0 && dy < gh) {
                        argb[(size_t)dy * (size_t)gw + (size_t)dx] = (ci == trans_idx) ? 0U : ct[ci];
                    }
                    out_i++;
                }
                if (old_code >= 0 && next_code < 4096) {
                    prefix[next_code] = old_code;
                    suffix[next_code] = (uint8_t)first;
                    next_code++;
                    if (next_code > mask && cs < 12) { cs++; mask = (1 << cs) - 1; }
                }
                old_code = in_code;
            }
            free(bs);
            aw_downscale_argb_inplace(&argb, &gw, &gh, AW_IMG_MAX_W, AW_IMG_MAX_H);
            *out = argb; *ow = gw; *oh = gh;
            return 0;
        }
    }
    return -1;
}

static int aw_b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static uint8_t *aw_b64_decode(const char *s, size_t len, size_t *out_len) {
    uint8_t *out = (uint8_t *)malloc((len * 3U) / 4U + 4U);
    if (!out) return NULL;
    size_t o = 0;
    int buf = 0, bits = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '=') break;
        int v = aw_b64_val(c);
        if (v < 0) continue;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[o++] = (uint8_t)((buf >> bits) & 0xFF);
        }
    }
    out[o] = 0;
    if (out_len) *out_len = o;
    return out;
}

static int aw_hex1(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int aw_decode_data_uri_image(aw_app_t *app, const char *uri, int *out_w, int *out_h) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!app || !uri || strncasecmp(uri, "data:image/", 11) != 0) return -1;
    int ci = aw_img_cache_get(app, uri);
    if (ci >= 0) {
        if (out_w) *out_w = app->img_cache[ci].w;
        if (out_h) *out_h = app->img_cache[ci].h;
        return ci;
    }
    const char *comma = strchr(uri, ',');
    if (!comma) return -1;
    const char *b64p = strcasestr(uri, ";base64,");
    const char *svgp = strcasestr(uri, "svg+xml");
    bool is_b64 = (b64p != NULL && b64p < comma + 1);
    bool is_svg = (svgp != NULL && svgp < comma);
    const char *payload = comma + 1;
    size_t plen = strlen(payload);
    uint8_t *raw = NULL;
    size_t rlen = 0;
    if (is_b64) {
        raw = aw_b64_decode(payload, plen, &rlen);
    } else {
        raw = (uint8_t *)malloc(plen + 1U);
        if (raw) {
            for (size_t i = 0; i < plen; i++) {
                if (payload[i] == '%' && i + 2 < plen) {
                    int h1 = aw_hex1(payload[i + 1]), h2 = aw_hex1(payload[i + 2]);
                    if (h1 >= 0 && h2 >= 0) {
                        raw[rlen++] = (uint8_t)((h1 << 4) | h2);
                        i += 2;
                        continue;
                    }
                }
                raw[rlen++] = (uint8_t)payload[i];
            }
            raw[rlen] = 0;
        }
    }
    if (!raw || rlen == 0) { free(raw); return -1; }
    uint32_t *argb = NULL; int iw = 0, ih = 0;
    int rc = is_svg ? aw_decode_svg_bytes((const char *)raw, &argb, &iw, &ih)
                    : aw_decode_image_bytes(raw, rlen, "data", &argb, &iw, &ih);
    free(raw);
    if (rc != 0 || !argb) return -1;
    ci = aw_img_cache_put(app, uri, argb, iw, ih);
    if (ci >= 0) {
        if (out_w) *out_w = app->img_cache[ci].w;
        if (out_h) *out_h = app->img_cache[ci].h;
    }
    return ci;
}

int aw_decode_image_bytes(const uint8_t *data, size_t len, const char *hint,
                          uint32_t **out_argb, int *out_w, int *out_h) {
    if (!data || len < 8) return -1;
    /* Auto-gunzip SVGZ (or any gzipped SVG) before checking headers */
    if (len >= 18 && data[0] == 0x1FU && data[1] == 0x8BU) {
        uint8_t *raw = NULL; size_t rlen = 0;
        if (aw_gunzip_bytes(data, len, &raw, &rlen) == 0 && raw) {
            int rc = -1;
            if (aw_buf_contains_svg(raw, rlen)) {
                rc = aw_decode_svg_bytes((const char *)raw, out_argb, out_w, out_h);
            } else {
                rc = aw_decode_image_bytes(raw, rlen, hint, out_argb, out_w, out_h);
            }
            free(raw);
            if (rc == 0) return 0;
        }
    }
    if (memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0) return aw_dec_png(data, len, out_argb, out_w, out_h);
    if (data[0] == 0xFF && data[1] == 0xD8) return aw_dec_jpeg(data, len, out_argb, out_w, out_h);
    if (len >= 12 && memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WEBP", 4) == 0)
        return aw_dec_webp_fast(data, len, out_argb, out_w, out_h);
    if (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0)
        return aw_dec_gif(data, len, out_argb, out_w, out_h);
    if (data[0] == 'B' && data[1] == 'M')
        return aw_dec_bmp(data, len, out_argb, out_w, out_h);
    /* TIFF (little-endian II* or big-endian MM*) */
    if ((data[0] == 'I' && data[1] == 'I' && data[2] == 0x2A && data[3] == 0x00) ||
        (data[0] == 'M' && data[1] == 'M' && data[2] == 0x00 && data[3] == 0x2A)) {
        if (aw_dec_tiff(data, len, out_argb, out_w, out_h) == 0) return 0;
    }
    /* ICO container with embedded PNG or BMP/DIB + AND mask */
    if (len >= 22 && data[0] == 0 && data[1] == 0 && data[2] == 1 && data[3] == 0) {
        if (aw_dec_ico(data, len, out_argb, out_w, out_h) == 0) return 0;
    }
    if (aw_buf_contains_svg(data, len)) {
        char *tmp = (char *)malloc(len + 1U);
        if (!tmp) return -1;
        memcpy(tmp, data, len);
        tmp[len] = 0;
        int rc = aw_decode_svg_bytes(tmp, out_argb, out_w, out_h);
        free(tmp);
        return rc;
    }
    /* Fallback: delegate to Kickstart datatypes.library v47.4 (ILBM, QOI, TGA, PNM, PCX, PICT, ICNS, KOALA, XPM, etc.) */
    return aw_dt_decode_picture_mem(hint, data, len, out_argb, out_w, out_h);
}

int aw_hit_test_box(aw_tab_t *tab, int vx, int vy) {
    if (!tab) return -1;
    int sy = vy + tab->scroll_y;
    bool use_chunks = (tab->chunk_min_y && tab->chunk_max_y && tab->chunk_count > 0);
    if (use_chunks) {
        for (int c = tab->chunk_count - 1; c >= 0; c--) {
            if (sy < tab->chunk_min_y[c] || sy >= tab->chunk_max_y[c]) continue;
            int i0 = c * AW_BOX_CHUNK;
            int i1 = i0 + AW_BOX_CHUNK;
            if (i1 > tab->box_count) i1 = tab->box_count;
            for (int i = i1 - 1; i >= i0; i--) {
                aw_layout_box_t *b = &tab->boxes[i];
                if ((b->flags & (AW_BOX_IS_INPUT | AW_BOX_IS_BUTTON | AW_BOX_IS_LINK | AW_BOX_IS_MEDIA)) &&
                    vx >= b->x && vx < b->x + b->w && sy >= b->y && sy < b->y + b->h) {
                    return i;
                }
            }
        }
        return -1;
    }
    for (int i = tab->box_count - 1; i >= 0; i--) {
        aw_layout_box_t *b = &tab->boxes[i];
        if ((b->flags & (AW_BOX_IS_INPUT | AW_BOX_IS_BUTTON | AW_BOX_IS_LINK | AW_BOX_IS_MEDIA)) &&
            vx >= b->x && vx < b->x + b->w && sy >= b->y && sy < b->y + b->h) {
            return i;
        }
    }
    return -1;
}

const char *aw_hit_test_link(aw_tab_t *tab, int vx, int vy) {
    int bi = aw_hit_test_box(tab, vx, vy);
    if (bi >= 0 && (tab->boxes[bi].flags & AW_BOX_IS_LINK)) return tab->boxes[bi].href;
    return NULL;
}

/* ==================== Modern Vector Icon & Rounded Primitives ==================== */
static inline void aw_px(uint32_t *fb, int W, int H, int x, int y, uint32_t col) {
    if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) fb[y * W + x] = col;
}

static void aw_fill_rrect(uint32_t *fb, int W, int H, int x, int y, int w, int h, uint32_t col) {
    if (w <= 2 || h <= 2) { aw_fill_rect(fb, W, H, x, y, w, h, col); return; }
    aw_fill_rect(fb, W, H, x + 1, y, w - 2, 1, col);
    aw_fill_rect(fb, W, H, x, y + 1, w, h - 2, col);
    aw_fill_rect(fb, W, H, x + 1, y + h - 1, w - 2, 1, col);
}

static void aw_draw_rrect(uint32_t *fb, int W, int H, int x, int y, int w, int h, uint32_t col) {
    if (w <= 2 || h <= 2) { aw_draw_rect(fb, W, H, x, y, w, h, 1, col); return; }
    aw_fill_rect(fb, W, H, x + 1, y, w - 2, 1, col);
    aw_fill_rect(fb, W, H, x + 1, y + h - 1, w - 2, 1, col);
    aw_fill_rect(fb, W, H, x, y + 1, 1, h - 2, col);
    aw_fill_rect(fb, W, H, x + w - 1, y + 1, 1, h - 2, col);
}

static inline int aw_clamp_radius(int w, int h, int r) {
    if (r <= 0 || w <= 0 || h <= 0) return 0;
    int max_r = (w < h ? w : h) / 2;
    if (r == 255 || r > max_r) return max_r;
    return r;
}

static inline uint32_t aw_mod_alpha(uint32_t c, uint32_t op) {
    if (op >= 255U) return c;
    uint32_t a = aw_div255(((c >> 24) & 255U) * op);
    return (a << 24) | (c & 0x00FFFFFFU);
}

static inline uint32_t aw_lerp_argb(uint32_t c1, uint32_t c2, uint32_t t255) {
    uint32_t it = 255U - t255;
    uint32_t a = aw_div255(((c1 >> 24) & 255U) * it + ((c2 >> 24) & 255U) * t255);
    uint32_t r = aw_div255(((c1 >> 16) & 255U) * it + ((c2 >> 16) & 255U) * t255);
    uint32_t g = aw_div255(((c1 >> 8) & 255U) * it + ((c2 >> 8) & 255U) * t255);
    uint32_t b = aw_div255((c1 & 255U) * it + (c2 & 255U) * t255);
    return (a << 24) | (r << 16) | (g << 8) | b;
}


static void aw_fill_rect_clip(uint32_t *fb, int W, int H, int x, int y, int w, int h,
                              uint32_t col, int cx0, int cy0, int cx1, int cy1) {
    if ((col >> 24) == 0U || w <= 0 || h <= 0) return;
    int x0 = x < cx0 ? cx0 : x;
    int y0 = y < cy0 ? cy0 : y;
    int x1 = x + w; if (x1 > cx1) x1 = cx1;
    int y1 = y + h; if (y1 > cy1) y1 = cy1;
    if (x0 >= x1 || y0 >= y1) return;
    aw_fill_rect(fb, W, H, x0, y0, x1 - x0, y1 - y0, col);
}

/* Compute horizontal inset at row dy (0..h-1) for a rounded rect of radius r */
static int aw_rrect_inset(int h, int r, int row) {
    int dr = -1;
    if (row < r) dr = r - 1 - row;
    else if (row >= h - r) dr = row - (h - r);
    if (dr < 0) return 0;
    int r2 = r * r;
    /* Find smallest inset >= 0 where (r - 1 - ins)^2 + dr^2 <= r2 (half-pixel feel: (r-ins)^2 + dr^2 <= r2+r) */
    int target = r2 + r / 2;
    int d2 = dr * dr;
    int ins = 0;
    while (ins < r) {
        int dx = r - ins;
        if (dx * dx + d2 <= target) break;
        ins++;
    }
    return ins;
}

static void aw_fill_rrect_rad(uint32_t *fb, int W, int H, int x, int y, int w, int h,
                              int rad, uint32_t col, int cx0, int cy0, int cx1, int cy1) {
    if ((col >> 24) == 0U || w <= 0 || h <= 0) return;
    int r = aw_clamp_radius(w, h, rad);
    if (r < 2) { aw_fill_rect_clip(fb, W, H, x, y, w, h, col, cx0, cy0, cx1, cy1); return; }
    int ry0 = y < cy0 ? cy0 - y : 0;
    int ry1 = y + h > cy1 ? cy1 - y : h;
    if (ry0 >= ry1) return;
    for (int row = ry0; row < ry1; row++) {
        if (row >= r && row < h - r) {
            int mid_end = (h - r < ry1) ? (h - r) : ry1;
            aw_fill_rect_clip(fb, W, H, x, y + row, w, mid_end - row, col, cx0, cy0, cx1, cy1);
            row = mid_end - 1;
            continue;
        }
        int ins = aw_rrect_inset(h, r, row);
        int span = w - ins * 2;
        if (span > 0) aw_fill_rect_clip(fb, W, H, x + ins, y + row, span, 1, col, cx0, cy0, cx1, cy1);
    }
}

static void aw_draw_dashed_h(uint32_t *fb, int W, int H, int x, int y, int w, int thick,
                             uint32_t col, int style, int cx0, int cy0, int cx1, int cy1) {
    if (thick <= 0 || w <= 0 || y + thick <= cy0 || y >= cy1) return;
    if (style == AW_BSTYLE_NONE) return;
    if (style == AW_BSTYLE_SOLID) {
        aw_fill_rect_clip(fb, W, H, x, y, w, thick, col, cx0, cy0, cx1, cy1);
        return;
    }
    if (style == AW_BSTYLE_DOUBLE) {
        int lw = thick >= 3 ? (thick / 3) : 1;
        aw_fill_rect_clip(fb, W, H, x, y, w, lw, col, cx0, cy0, cx1, cy1);
        if (thick >= 3) aw_fill_rect_clip(fb, W, H, x, y + thick - lw, w, lw, col, cx0, cy0, cx1, cy1);
        return;
    }
    int on_len = (style == AW_BSTYLE_DOTTED) ? (thick > 1 ? thick : 1) : (thick * 4 < 4 ? 4 : thick * 3);
    int off_len = (style == AW_BSTYLE_DOTTED) ? (thick > 1 ? thick : 2) : 3;
    int step = on_len + off_len;
    for (int dx = 0; dx < w; dx += step) {
        int dw = (dx + on_len > w) ? (w - dx) : on_len;
        aw_fill_rect_clip(fb, W, H, x + dx, y, dw, thick, col, cx0, cy0, cx1, cy1);
    }
}

static void aw_draw_dashed_v(uint32_t *fb, int W, int H, int x, int y, int h, int thick,
                             uint32_t col, int style, int cx0, int cy0, int cx1, int cy1) {
    if (thick <= 0 || h <= 0 || x + thick <= cx0 || x >= cx1) return;
    if (style == AW_BSTYLE_NONE) return;
    if (style == AW_BSTYLE_SOLID) {
        aw_fill_rect_clip(fb, W, H, x, y, thick, h, col, cx0, cy0, cx1, cy1);
        return;
    }
    if (style == AW_BSTYLE_DOUBLE) {
        int lw = thick >= 3 ? (thick / 3) : 1;
        aw_fill_rect_clip(fb, W, H, x, y, lw, h, col, cx0, cy0, cx1, cy1);
        if (thick >= 3) aw_fill_rect_clip(fb, W, H, x + thick - lw, y, lw, h, col, cx0, cy0, cx1, cy1);
        return;
    }
    int on_len = (style == AW_BSTYLE_DOTTED) ? (thick > 1 ? thick : 1) : (thick * 4 < 4 ? 4 : thick * 3);
    int off_len = (style == AW_BSTYLE_DOTTED) ? (thick > 1 ? thick : 2) : 3;
    int step = on_len + off_len;
    for (int dy = 0; dy < h; dy += step) {
        int dh = (dy + on_len > h) ? (h - dy) : on_len;
        aw_fill_rect_clip(fb, W, H, x, y + dy, thick, dh, col, cx0, cy0, cx1, cy1);
    }
}

static void aw_draw_rrect_rad(uint32_t *fb, int W, int H, int x, int y, int w, int h,
                              int rad, int thick, uint32_t col, int style,
                              int cx0, int cy0, int cx1, int cy1) {
    if ((col >> 24) == 0U || w <= 0 || h <= 0 || thick <= 0 || style == AW_BSTYLE_NONE) return;
    int r = aw_clamp_radius(w, h, rad);
    if (r < 2) {
        aw_draw_dashed_h(fb, W, H, x, y, w, thick, col, style, cx0, cy0, cx1, cy1);
        aw_draw_dashed_h(fb, W, H, x, y + h - thick, w, thick, col, style, cx0, cy0, cx1, cy1);
        aw_draw_dashed_v(fb, W, H, x, y + thick, h - thick * 2, thick, col, style, cx0, cy0, cx1, cy1);
        aw_draw_dashed_v(fb, W, H, x + w - thick, y + thick, h - thick * 2, thick, col, style, cx0, cy0, cx1, cy1);
        return;
    }
    int ry0 = y < cy0 ? cy0 - y : 0;
    int ry1 = y + h > cy1 ? cy1 - y : h;
    int inner_r = r - thick;
    if (inner_r < 0) inner_r = 0;
    int prev_ins = r;
    for (int row = ry0; row < ry1; row++) {
        if (row < thick || row >= h - thick) {
            int ins = aw_rrect_inset(h, r, row);
            int span = w - ins * 2;
            if (span > 0) aw_draw_dashed_h(fb, W, H, x + ins, y + row, span, 1, col, style, cx0, cy0, cx1, cy1);
            prev_ins = ins;
            continue;
        }
        if (row >= r && row < h - r) {
            int mid_end = (h - r < ry1) ? (h - r) : ry1;
            aw_draw_dashed_v(fb, W, H, x, y + row, mid_end - row, thick, col, style, cx0, cy0, cx1, cy1);
            aw_draw_dashed_v(fb, W, H, x + w - thick, y + row, mid_end - row, thick, col, style, cx0, cy0, cx1, cy1);
            row = mid_end - 1;
            prev_ins = 0;
            continue;
        }
        int ins_out = aw_rrect_inset(h, r, row);
        int ins_in = (inner_r >= 1 && row >= thick && row < h - thick)
                     ? (thick + aw_rrect_inset(h - thick * 2, inner_r, row - thick))
                     : (ins_out + thick);
        if (ins_in < ins_out + thick) ins_in = ins_out + thick;
        int sw = ins_in - ins_out;
        if (sw < 1) sw = 1;
        /* Connect steep corner rows without gaps */
        if (row > ry0 && row < r && ins_out < prev_ins - 1) sw = prev_ins - ins_out;
        if (sw > w / 2) sw = w / 2;
        if (style == AW_BSTYLE_SOLID || ((row + ins_out) & 3) < 2 || style == AW_BSTYLE_DOUBLE) {
            aw_fill_rect_clip(fb, W, H, x + ins_out, y + row, sw, 1, col, cx0, cy0, cx1, cy1);
            aw_fill_rect_clip(fb, W, H, x + w - ins_out - sw, y + row, sw, 1, col, cx0, cy0, cx1, cy1);
        }
        prev_ins = ins_out;
    }
}

static void aw_fill_gradient_rect(uint32_t *fb, int W, int H, int x, int y, int w, int h,
                                  int rad, uint32_t c1, uint32_t c2, uint8_t dir, uint32_t op,
                                  int cx0, int cy0, int cx1, int cy1) {
    if (w <= 0 || h <= 0) return;
    if (dir == AW_GRAD_TO_TOP)   { uint32_t t = c1; c1 = c2; c2 = t; dir = AW_GRAD_TO_BOTTOM; }
    if (dir == AW_GRAD_TO_LEFT)  { uint32_t t = c1; c1 = c2; c2 = t; dir = AW_GRAD_TO_RIGHT; }
    int r = aw_clamp_radius(w, h, rad);
    int ry0 = y < cy0 ? cy0 - y : 0;
    int ry1 = y + h > cy1 ? cy1 - y : h;
    if (ry0 >= ry1) return;
    uint32_t lut[256];
    bool all_opaque = true;
    for (int k = 0; k < 256; k++) {
        uint32_t c = aw_mod_alpha(aw_lerp_argb(c1, c2, (uint32_t)k), op);
        lut[k] = c;
        if ((c >> 24) != 255U) all_opaque = false;
    }
    if (dir == AW_GRAD_TO_BOTTOM) {
#ifdef __AMIGAOS68K_POSIX__
        if (r < 2 && all_opaque && x >= cx0 && y >= cy0 && x + w <= cx1 && y + h <= cy1 &&
            x >= 0 && y >= 0 && x + w <= W && y + h <= H && w * h >= 512) {
            amiga_xexp_req_t xr;
            memset(&xr, 0, sizeof(xr));
            xr.op = AMIGA_XEXP_GRAD_RECT;
            xr.dst_va = (uint32_t)(uintptr_t)fb;
            xr.arg[0] = (uint32_t)W;
            xr.arg[1] = (uint32_t)x;
            xr.arg[2] = (uint32_t)y;
            xr.arg[3] = (uint32_t)w;
            xr.arg[4] = (uint32_t)h;
            xr.arg[5] = c1;
            xr.arg[6] = c2;
            if (amiga_xexp_call(&xr) == 0 && xr.res == 0U) return;
        }
#endif
        int denom = h > 1 ? (h - 1) : 1;
        for (int row = ry0; row < ry1; row++) {
            uint32_t col = lut[(row * 255) / denom];
            if ((col >> 24) == 0U) continue;
            int ins = (r >= 2 && (row < r || row >= h - r)) ? aw_rrect_inset(h, r, row) : 0;
            int span = w - ins * 2;
            if (span > 0) aw_fill_rect_clip(fb, W, H, x + ins, y + row, span, 1, col, cx0, cy0, cx1, cy1);
        }
        return;
    }
    int rx0_base = x < cx0 ? cx0 - x : 0;
    int rx1_base = x + w > cx1 ? cx1 - x : w;
    if (rx0_base >= rx1_base) return;
    if (dir == AW_GRAD_TO_RIGHT) {
        uint32_t step = (w > 1) ? (uint32_t)((255U << 16) / (uint32_t)(w - 1)) : 0U;
        for (int row = ry0; row < ry1; row++) {
            int ins = (r >= 2 && (row < r || row >= h - r)) ? aw_rrect_inset(h, r, row) : 0;
            int c0 = ins > rx0_base ? ins : rx0_base;
            int c1e = (w - ins) < rx1_base ? (w - ins) : rx1_base;
            if (c0 >= c1e) continue;
            uint32_t *drow = fb + (size_t)(y + row) * (size_t)W + (size_t)x;
            uint32_t fp = (uint32_t)c0 * step;
            if (all_opaque) {
                for (int colx = c0; colx < c1e; colx++, fp += step) {
                    drow[colx] = lut[fp >> 16];
                }
            } else {
                for (int colx = c0; colx < c1e; colx++, fp += step) {
                    uint32_t col = lut[fp >> 16];
                    if ((col >> 24) == 255U) drow[colx] = col;
                    else if (col >> 24) aw_put_px_fast(&drow[colx], col);
                }
            }
        }
        return;
    }
    /* Diagonal AW_GRAD_TO_BR with 16.16 fixed-point stepping */
    uint32_t step = (w + h > 2) ? (uint32_t)((255U << 16) / (uint32_t)(w + h - 2)) : 0U;
    for (int row = ry0; row < ry1; row++) {
        int ins = (r >= 2 && (row < r || row >= h - r)) ? aw_rrect_inset(h, r, row) : 0;
        int c0 = ins > rx0_base ? ins : rx0_base;
        int c1e = (w - ins) < rx1_base ? (w - ins) : rx1_base;
        if (c0 >= c1e) continue;
        uint32_t *drow = fb + (size_t)(y + row) * (size_t)W + (size_t)x;
        uint32_t fp = (uint32_t)(c0 + row) * step;
        if (all_opaque) {
            for (int colx = c0; colx < c1e; colx++, fp += step) {
                drow[colx] = lut[fp >> 16];
            }
        } else {
            for (int colx = c0; colx < c1e; colx++, fp += step) {
                uint32_t col = lut[fp >> 16];
                if ((col >> 24) == 255U) drow[colx] = col;
                else if (col >> 24) aw_put_px_fast(&drow[colx], col);
            }
        }
    }
}

static void aw_draw_box_shadow(uint32_t *fb, int W, int H, int x, int y, int w, int h,
                               int rad, uint32_t scol, int sx, int sy, int blur, uint32_t op,
                               int cx0, int cy0, int cx1, int cy1) {
    uint32_t sa = aw_div255(((scol >> 24) & 255U) * op);
    if (sa == 0U || w <= 0 || h <= 0) return;
    if (sa > 120U) sa = 120U;
    uint32_t rgb = scol & 0x00FFFFFFU;
    int spread = blur / 4;
    if (spread > 3) spread = 3;
    if (spread >= 1) {
        uint32_t ha = sa / 3;
        if (ha > 0U) {
            aw_fill_rrect_rad(fb, W, H, x + sx - spread, y + sy - spread,
                              w + spread * 2, h + spread * 2, rad == 255 ? 255 : (rad + spread),
                              (ha << 24) | rgb, cx0, cy0, cx1, cy1);
        }
    }
    aw_fill_rrect_rad(fb, W, H, x + sx, y + sy, w, h, rad,
                      (sa << 24) | rgb, cx0, cy0, cx1, cy1);
}

static void aw_draw_line_px(uint32_t *fb, int W, int H, int x0, int y0, int x1, int y1, uint32_t col) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        aw_px(fb, W, H, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void aw_icon_lock(uint32_t *fb, int W, int H, int x, int y, uint32_t col) {
    /* Shackle */
    aw_fill_rect(fb, W, H, x + 3, y + 1, 4, 1, col);
    aw_fill_rect(fb, W, H, x + 2, y + 2, 1, 3, col);
    aw_fill_rect(fb, W, H, x + 7, y + 2, 1, 3, col);
    /* Body */
    aw_fill_rrect(fb, W, H, x + 1, y + 5, 8, 6, col);
    aw_px(fb, W, H, x + 4, y + 7, 0xFF15803DU);
    aw_px(fb, W, H, x + 5, y + 7, 0xFF15803DU);
    aw_px(fb, W, H, x + 4, y + 8, 0xFF15803DU);
    aw_px(fb, W, H, x + 5, y + 8, 0xFF15803DU);
}

static void aw_icon_globe(uint32_t *fb, int W, int H, int x, int y, uint32_t col) {
    aw_draw_rrect(fb, W, H, x + 1, y + 1, 8, 9, col);
    aw_fill_rect(fb, W, H, x + 1, y + 5, 8, 1, col);
    aw_fill_rect(fb, W, H, x + 4, y + 1, 1, 9, col);
    aw_px(fb, W, H, x + 2, y + 3, col); aw_px(fb, W, H, x + 7, y + 3, col);
    aw_px(fb, W, H, x + 2, y + 7, col); aw_px(fb, W, H, x + 7, y + 7, col);
}

static void aw_icon_star(uint32_t *fb, int W, int H, int x, int y, uint32_t col, bool filled) {
    static const uint16_t mask_full[11] = {
        0x0040, 0x00E0, 0x00E0, 0x01F0,
        0x3FFC, 0x1FF8, 0x0FF0, 0x07E0,
        0x0E70, 0x1C38, 0x300C
    };
    static const uint16_t mask_out[11] = {
        0x0040, 0x00A0, 0x00A0, 0x0110,
        0x3E7C, 0x1008, 0x0810, 0x0420,
        0x0A50, 0x1818, 0x300C
    };
    const uint16_t *m = filled ? mask_full : mask_out;
    for (int r = 0; r < 11; r++) {
        for (int c = 0; c < 14; c++) {
            if (m[r] & (1U << (13 - c))) aw_px(fb, W, H, x + c, y + r, col);
        }
    }
}

static void aw_icon_downloads(uint32_t *fb, int W, int H, int x, int y, uint32_t col) {
    aw_fill_rect(fb, W, H, x + 7, y + 2, 2, 7, col);
    aw_draw_line_px(fb, W, H, x + 4, y + 6, x + 7, y + 9, col);
    aw_draw_line_px(fb, W, H, x + 11, y + 6, x + 8, y + 9, col);
    aw_draw_line_px(fb, W, H, x + 4, y + 7, x + 7, y + 10, col);
    aw_draw_line_px(fb, W, H, x + 11, y + 7, x + 8, y + 10, col);
    aw_fill_rect(fb, W, H, x + 2, y + 11, 2, 3, col);
    aw_fill_rect(fb, W, H, x + 12, y + 11, 2, 3, col);
    aw_fill_rect(fb, W, H, x + 2, y + 12, 12, 2, col);
}

static void aw_draw_shadow(uint32_t *fb, int W, int H, int x, int y, int w, int h) {
    aw_fill_rect(fb, W, H, x + 4, y + h, w, 4, 0xFF0A0E14U);
    aw_fill_rect(fb, W, H, x + w, y + 4, 4, h, 0xFF0A0E14U);
}

void aw_render_status_bar(aw_app_t *app, uint32_t render_ms) {
    if (!app || !app->fb) return;
    int W = app->win_w, H = app->win_h;
    uint32_t *fb = app->fb;
    int sh_h = (app->download_count > 0) ? AW_SHELF_H : 0;
    int vy1 = H - AW_STATUS_H - sh_h;
    if (vy1 < 0) vy1 = 0;
    int sty = vy1;
    aw_tab_t *tab = &app->tabs[app->active_tab];

    aw_fill_rect(fb, W, H, 0, sty, W, AW_STATUS_H, 0xFF161C28U);
    aw_fill_rect(fb, W, H, 0, sty, W, 1, 0xFF2D3748U);

    if (app->load_active) {
        int bar_w = (W >= 720) ? 180 : 120;
        int bar_h = 12;
        int bar_x = W - 210 - bar_w;
        if (bar_x < 180) bar_x = 180;
        int bar_y = sty + (AW_STATUS_H - bar_h) / 2;

        /* Left status message (clipped before progress bar) */
        const char *lmsg = app->load_stage[0] ? app->load_stage : "Loading...";
        char lbuf[160];
        if (tab->url[0]) {
            snprintf(lbuf, sizeof(lbuf), "%s: %s", lmsg, tab->url);
            lmsg = lbuf;
        }
        aw_draw_text(fb, W, H, 10, sty + 15, lmsg, 10, 0xFF38BDF8U, false,
                     bar_x - 18, sty, sty + AW_STATUS_H);

        /* Progress bar track + border */
        aw_fill_rect(fb, W, H, bar_x, bar_y, bar_w, bar_h, 0xFF0F172AU);
        aw_draw_rrect(fb, W, H, bar_x, bar_y, bar_w, bar_h, 0xFF334155U);

        int inner_w = bar_w - 2;
        int inner_h = bar_h - 2;
        if (app->load_pct > 0) {
            int p = app->load_pct > 100 ? 100 : app->load_pct;
            int fw = (inner_w * p) / 100;
            if (fw < 6) fw = 6;
            if (fw > inner_w) fw = inner_w;
            aw_fill_rect(fb, W, H, bar_x + 1, bar_y + 1, fw, inner_h, 0xFF0284C7U);
            aw_fill_rect(fb, W, H, bar_x + 1, bar_y + 1, fw, 3, 0xFF38BDF8U);
        } else {
            /* Smooth indeterminate sliding pill while DNS/TLS connects */
            int seg_w = inner_w / 3;
            int travel = inner_w - seg_w;
            if (travel < 1) travel = 1;
            int pos = (int)((app->load_phase * 12U) % (uint32_t)(travel * 2));
            if (pos > travel) pos = travel * 2 - pos;
            aw_fill_rect(fb, W, H, bar_x + 1 + pos, bar_y + 1, seg_w, inner_h, 0xFF0EA5E9U);
            aw_fill_rect(fb, W, H, bar_x + 1 + pos, bar_y + 1, seg_w, 3, 0xFF7DD3FCU);
        }

        /* Right percentage / bytes telemetry */
        char rmsg[112];
        if (app->load_dl_total > 0) {
            snprintf(rmsg, sizeof(rmsg), "%d%%  %lu/%lu KB  (Esc=Stop)",
                     app->load_pct > 0 ? app->load_pct : 0,
                     app->load_dl_now / 1024UL,
                     app->load_dl_total / 1024UL);
        } else if (app->load_dl_now > 0) {
            snprintf(rmsg, sizeof(rmsg), "%d%%  %lu KB  (Esc=Stop)",
                     app->load_pct > 0 ? app->load_pct : 0,
                     app->load_dl_now / 1024UL);
        } else {
            snprintf(rmsg, sizeof(rmsg), "%d%%  Connecting... (Esc=Stop)",
                     app->load_pct > 0 ? app->load_pct : 0);
        }
        aw_draw_text(fb, W, H, bar_x + bar_w + 10, sty + 15, rmsg, 10, 0xFFCBD5E1U,
                     true, W - (bar_x + bar_w + 16), sty, sty + AW_STATUS_H);
        return;
    }

    bool show_toast = (app->toast_msg[0] && aw_ren_now_ms() < app->toast_until_ms);
    char hbuf[200];
    const char *lmsg;
    uint32_t lcol;
    if (show_toast) {
        lmsg = app->toast_msg;
        lcol = 0xFF4ADE80U;
    } else if (app->hover_url[0]) {
        snprintf(hbuf, sizeof(hbuf), "-> %s", app->hover_url);
        lmsg = hbuf;
        lcol = 0xFF38BDF8U;
    } else {
        lmsg = tab->url[0] ? tab->url : "Ready";
        lcol = 0xFF94A3B8U;
    }
    aw_draw_text(fb, W, H, 10, sty + 15, lmsg, 10, lcol, false, W - 332, sty, sty + AW_STATUS_H);
    char rmsg[144];
    snprintf(rmsg, sizeof(rmsg), "Zoom: %d%% | %s | %s | %ums",
             app->zoom_pct ? app->zoom_pct : 100,
             aw_search_engine_name(app->search_engine),
             app->low_mem ? "LOW" : (app->high_mem ? "HIGH" : "STD"),
             (unsigned)render_ms);
    aw_draw_text(fb, W, H, W - 314, sty + 15, rmsg, 10, 0xFF94A3B8U, true, 306, sty, sty + AW_STATUS_H);
}

void aw_render_frame(aw_app_t *app) {
    if (!app || !app->fb) return;
    uint32_t t_r0 = aw_ren_now_ms();
    uint32_t *fb = app->fb;
    int W = app->win_w, H = app->win_h;
    aw_tab_t *tab = &app->tabs[app->active_tab];

    /* 1. Dynamic-width Tab Strip (y = 0 .. AW_TABBAR_H; native menus & toolbar live in toolbar.library chrome above GZZ client) */
    aw_fill_rect(fb, W, H, 0, 0, W, AW_TABBAR_H, 0xFF161C28U);
    aw_fill_rect(fb, W, H, 0, AW_TABBAR_H - 1, W, 1, 0xFF273247U);
    {
        int tw = app->tab_count > 0 ? (W - 44) / app->tab_count : 176;
        if (tw > 176) tw = 176;
        if (tw < 68) tw = 68;
        int tx = 6;
        for (int i = 0; i < app->tab_count; i++) {
            bool act = (i == app->active_tab);
            aw_fill_rrect(fb, W, H, tx, 4, tw - 4, AW_TABBAR_H - 4, act ? 0xFF263042U : 0xFF1E2533U);
            if (act) aw_fill_rect(fb, W, H, tx + 1, 4, tw - 6, 2, 0xFF38BDF8U);
            uint32_t dot = app->tabs[i].is_tls ? 0xFF22C55EU : 0xFF64748BU;
            aw_fill_rrect(fb, W, H, tx + 7, 13, 6, 6, dot);
            aw_draw_text(fb, W, H, tx + 17, 21, app->tabs[i].title[0] ? app->tabs[i].title : "New Tab",
                         11, act ? 0xFFFFFFFFU : 0xFF94A3B8U, false, tw - 44, 0, AW_TABBAR_H);
            if (app->tab_count > 1) {
                aw_draw_text(fb, W, H, tx + tw - 20, 20, "x", 11, 0xFF94A3B8U, true, 16, 0, AW_TABBAR_H);
            }
            tx += tw;
        }
        aw_fill_rrect(fb, W, H, tx + 2, 5, 24, 19, 0xFF263042U);
        aw_draw_text(fb, W, H, tx + 9, 20, "+", 14, 0xFFE2E8F0U, true, 16, 0, AW_TABBAR_H);
    }

    /* 2. Full-width Omnibox Bar (y = AW_TABBAR_H .. AW_CHROME_TOP) */
    aw_fill_rect(fb, W, H, 0, AW_TABBAR_H, W, AW_NAVBAR_H, 0xFF263042U);
    aw_fill_rect(fb, W, H, 0, AW_CHROME_TOP - 1, W, 1, 0xFF3B4861U);
    {
        int ux = AW_OMNI_X, uy = AW_OMNI_Y, uw = AW_OMNI_W(W);
        aw_fill_rrect(fb, W, H, ux, uy, uw, AW_OMNI_H, 0xFF121722U);
        aw_draw_rrect(fb, W, H, ux, uy, uw, AW_OMNI_H, app->url_focused ? 0xFF38BDF8U : 0xFF475569U);

        bool is_ftp = (strncasecmp(tab->url, "ftp://", 6) == 0);
        bool is_http = (strncasecmp(tab->url, "http://", 7) == 0);
        bool is_about = (strncasecmp(tab->url, "about:", 6) == 0);
        const char *badge = tab->is_tls ? "TLS" : (is_ftp ? "FTP" : (is_http ? "WEB" : (is_about ? "SYS" : "FILE")));
        uint32_t bcol = tab->is_tls ? 0xFF15803DU : (is_ftp ? 0xFF2563EBU : 0xFF334155U);
        aw_fill_rrect(fb, W, H, ux + 4, uy + 4, AW_OMNI_PROTO_W, 20, bcol);
        if (tab->is_tls) aw_icon_lock(fb, W, H, ux + 7, uy + 8, 0xFFBBF7D0U);
        else aw_icon_globe(fb, W, H, ux + 7, uy + 9, 0xFFCBD5E1U);
        aw_draw_text(fb, W, H, ux + 20, uy + 18, badge, 9, 0xFFFFFFFFU, true, 30, uy, uy + AW_OMNI_H);

        static const uint32_t eng_cols[AW_SEARCH_COUNT] = {
            0xFF2563EBU, /* Google */
            0xFFD97706U, /* DuckDuckGo */
            0xFF7C3AEDU, /* Aminet */
            0xFF475569U  /* Wikipedia */
        };
        int se = (app->search_engine >= 0 && app->search_engine < AW_SEARCH_COUNT) ? app->search_engine : 0;
        aw_fill_rrect(fb, W, H, ux + AW_OMNI_ENG_OFF, uy + 4, AW_OMNI_ENG_W, 20, eng_cols[se]);
        const char *etag = aw_search_engine_tag(se);
        aw_draw_text(fb, W, H, ux + AW_OMNI_ENG_OFF + ((int)strlen(etag) == 1 ? 13 : 6), uy + 18,
                     etag, 10, 0xFFFFFFFFU, true, AW_OMNI_ENG_W - 6, uy, uy + AW_OMNI_H);

        int text_x = ux + AW_OMNI_ENG_OFF + AW_OMNI_ENG_W + 8;
        int text_w = uw - (AW_OMNI_ENG_OFF + AW_OMNI_ENG_W + 8) - AW_OMNI_GO_W - AW_OMNI_STAR_W - 6;
        if (text_w < 20) text_w = 20;
        if (app->url_focused && !app->url_edit[0]) {
            aw_draw_text(fb, W, H, text_x, uy + 19, "Search or enter web address...", 11,
                         0xFF64748BU, false, text_w, uy, uy + AW_OMNI_H);
            aw_fill_rect(fb, W, H, text_x, uy + 6, 2, 16, 0xFF38BDF8U);
        } else {
            const char *ot = app->url_focused ? app->url_edit : tab->url;
            int tw_px = aw_draw_text(fb, W, H, text_x, uy + 19, ot, 12,
                                     0xFFE2E8F0U, true, text_w, uy, uy + AW_OMNI_H);
            if (app->url_focused) aw_fill_rect(fb, W, H, text_x + tw_px + 1, uy + 6, 2, 16, 0xFF38BDF8U);
        }

        /* Inline Favourite Star */
        bool is_fav = aw_is_favourite(app, tab->url);
        int star_x = ux + uw - AW_OMNI_GO_W - AW_OMNI_STAR_W + 5;
        aw_icon_star(fb, W, H, star_x, uy + 8, is_fav ? 0xFFFACC15U : 0xFF94A3B8U, is_fav);

        /* Inline Go Button */
        int go_x = ux + uw - AW_OMNI_GO_W;
        aw_fill_rrect(fb, W, H, go_x, uy + 3, AW_OMNI_GO_W - 3, AW_OMNI_H - 6, 0xFF2563EBU);
        aw_draw_text(fb, W, H, go_x + 7, uy + 18, "Go", 10, 0xFFFFFFFFU, true, AW_OMNI_GO_W - 6, uy, uy + AW_OMNI_H);
    }

    /* 2b. Optional Find-in-Page Bar (y = AW_CHROME_TOP .. vy0) */
    int vy0 = aw_viewport_top(app);
    if (app->show_find) {
        int fy = AW_CHROME_TOP;
        aw_fill_rect(fb, W, H, 0, fy, W, AW_FINDBAR_H, 0xFF1E293BU);
        aw_fill_rect(fb, W, H, 0, vy0 - 1, W, 1, 0xFF38BDF8U);
        aw_draw_text(fb, W, H, 10, fy + 19, "Find:", 11, 0xFF94A3B8U, true, 40, fy, vy0);
        int ix = 48, iw = W - 270;
        if (iw < 80) iw = 80;
        aw_fill_rrect(fb, W, H, ix, fy + 4, iw, 22, 0xFF0F172AU);
        aw_draw_rrect(fb, W, H, ix, fy + 4, iw, 22, app->find_focused ? 0xFF38BDF8U : 0xFF475569U);
        if (!app->find_query[0]) {
            aw_draw_text(fb, W, H, ix + 8, fy + 19, "Type to search page...", 11,
                         0xFF64748BU, false, iw - 14, fy, vy0);
            if (app->find_focused) aw_fill_rect(fb, W, H, ix + 7, fy + 7, 2, 16, 0xFF38BDF8U);
        } else {
            int ftw = aw_draw_text(fb, W, H, ix + 8, fy + 19, app->find_query, 11,
                                   0xFFE2E8F0U, true, iw - 14, fy, vy0);
            if (app->find_focused) aw_fill_rect(fb, W, H, ix + 9 + ftw, fy + 7, 2, 16, 0xFF38BDF8U);
        }
        char fcnt[32];
        snprintf(fcnt, sizeof(fcnt), "%d/%d", app->find_cur, app->find_matches);
        aw_draw_text(fb, W, H, W - 212, fy + 19, fcnt, 10,
                     app->find_matches > 0 ? 0xFF4ADE80U : 0xFF94A3B8U, true, 76, fy, vy0);
        aw_fill_rrect(fb, W, H, W - 130, fy + 4, 44, 22, 0xFF334155U);
        aw_draw_text(fb, W, H, W - 122, fy + 19, "Prev", 10, 0xFFFFFFFFU, true, 36, fy, vy0);
        aw_fill_rrect(fb, W, H, W - 82, fy + 4, 46, 22, 0xFF334155U);
        aw_draw_text(fb, W, H, W - 74, fy + 19, "Next", 10, 0xFFFFFFFFU, true, 38, fy, vy0);
        aw_fill_rrect(fb, W, H, W - 32, fy + 4, 24, 22, 0xFF475569U);
        aw_draw_text(fb, W, H, W - 24, fy + 19, "X", 10, 0xFFFFFFFFU, true, 16, fy, vy0);
    }

    /* 3. Viewport (respects page's body background color + 64-box chunk culling) */
    int dt_h = app->show_devtools ? AW_DEVTOOLS_H : 0;
    int sh_h = (app->download_count > 0) ? AW_SHELF_H : 0;
    int vy1 = H - dt_h - sh_h - AW_STATUS_H;
    uint32_t vbg = tab->page_bg ? tab->page_bg : 0xFF101C2EU;
    aw_fill_rect(fb, W, H, 0, vy0, W, vy1 - vy0, vbg);

    int vis_top = tab->scroll_y;
    int vis_bot = tab->scroll_y + (vy1 - vy0);
    bool use_chunks = (tab->chunk_min_y && tab->chunk_max_y && tab->chunk_count > 0);
    int c_end = use_chunks ? tab->chunk_count : 1;
    bool find_active = (app->show_find && app->find_query[0] != '\0');

    for (int c = 0; c < c_end; c++) {
        if (use_chunks && (tab->chunk_max_y[c] < vis_top || tab->chunk_min_y[c] >= vis_bot)) continue;
        int i0 = use_chunks ? (c * AW_BOX_CHUNK) : 0;
        int i1 = use_chunks ? (i0 + AW_BOX_CHUNK) : tab->box_count;
        if (i1 > tab->box_count) i1 = tab->box_count;
        for (int i = i0; i < i1; i++) {
            aw_layout_box_t *b = &tab->boxes[i];
            int dy = vy0 + b->y - tab->scroll_y;
            if (dy + b->h < vy0 || dy >= vy1) continue;
            int cx0 = 0, cy0 = vy0, cx1 = W, cy1 = vy1;
            if (b->clip_y1 > b->clip_y0) {
                int scy0 = vy0 + b->clip_y0 - tab->scroll_y;
                int scy1 = vy0 + b->clip_y1 - tab->scroll_y;
                if (b->clip_x0 > cx0) cx0 = b->clip_x0;
                if (b->clip_x1 > b->clip_x0 && b->clip_x1 < cx1) cx1 = b->clip_x1;
                if (scy0 > cy0) cy0 = scy0;
                if (scy1 < cy1) cy1 = scy1;
                if (cx0 >= cx1 || cy0 >= cy1) continue;
            }
            uint32_t op = b->opacity ? b->opacity : 255U;
            if (b->shadow_color >> 24) {
                aw_draw_box_shadow(fb, W, H, b->x, dy, b->w, b->h, b->border_radius,
                                   b->shadow_color, b->shadow_x, b->shadow_y,
                                   b->shadow_blur, op, cx0, cy0, cx1, cy1);
            }
            if (b->flags & AW_BOX_HAS_BG) {
                if ((b->flags & AW_BOX_HAS_GRADIENT) && (b->bg2 >> 24) > 0) {
                    aw_fill_gradient_rect(fb, W, H, b->x, dy, b->w, b->h, b->border_radius,
                                          b->bg, b->bg2, b->grad_dir, op, cx0, cy0, cx1, cy1);
                } else {
                    uint32_t bg = aw_mod_alpha(b->bg, op);
                    if (b->border_radius >= 2) {
                        aw_fill_rrect_rad(fb, W, H, b->x, dy, b->w, b->h, b->border_radius,
                                          bg, cx0, cy0, cx1, cy1);
                    } else {
                        aw_fill_rect_clip(fb, W, H, b->x, dy, b->w, b->h, bg, cx0, cy0, cx1, cy1);
                    }
                }
            }
            if (find_active && b->text && b->text[0] && strcasestr(b->text, app->find_query) != NULL) {
                uint32_t hcol = (i == app->find_box_idx) ? 0x99F59E0BU : 0x55FACC15U;
                aw_fill_rect_clip(fb, W, H, b->x, dy, b->w, b->h, hcol, cx0, cy0, cx1, cy1);
            }
            if ((b->flags & AW_BOX_HAS_BORDER) && b->border_style != AW_BSTYLE_NONE) {
                uint32_t bc = b->border_color;
                if ((b->flags & AW_BOX_IS_INPUT) && tab->focused_field == b->img_idx) bc = 0xFF38BDF8U;
                bc = aw_mod_alpha(bc, op);
                int bt = b->border_top ? b->border_top : b->border_w;
                int br = b->border_right ? b->border_right : b->border_w;
                int bb = b->border_bottom ? b->border_bottom : b->border_w;
                int bl = b->border_left ? b->border_left : b->border_w;
                /* If per-side borders were explicitly specified, honor zeros */
                if (b->border_top || b->border_right || b->border_bottom || b->border_left) {
                    bt = b->border_top; br = b->border_right; bb = b->border_bottom; bl = b->border_left;
                }
                if (b->border_radius >= 2 && bt > 0 && bt == br && bt == bb && bt == bl) {
                    aw_draw_rrect_rad(fb, W, H, b->x, dy, b->w, b->h, b->border_radius,
                                      bt, bc, b->border_style, cx0, cy0, cx1, cy1);
                } else {
                    if (bt > 0) aw_draw_dashed_h(fb, W, H, b->x, dy, b->w, bt, bc, b->border_style, cx0, cy0, cx1, cy1);
                    if (bb > 0) aw_draw_dashed_h(fb, W, H, b->x, dy + b->h - bb, b->w, bb, bc, b->border_style, cx0, cy0, cx1, cy1);
                    if (bl > 0) aw_draw_dashed_v(fb, W, H, b->x, dy, b->h, bl, bc, b->border_style, cx0, cy0, cx1, cy1);
                    if (br > 0) aw_draw_dashed_v(fb, W, H, b->x + b->w - br, dy, b->h, br, bc, b->border_style, cx0, cy0, cx1, cy1);
                }
            }
            if (b->flags & AW_BOX_IS_INPUT) {
                const char *val = (tab->forms && b->img_idx >= 0 && b->img_idx < tab->form_count)
                                  ? tab->forms[b->img_idx].value : "";
                bool is_pw = (tab->forms && b->img_idx >= 0 && b->img_idx < tab->form_count)
                             && tab->forms[b->img_idx].is_password;
                char mask[192];
                if (is_pw) {
                    size_t ml = strlen(val);
                    if (ml >= sizeof(mask)) ml = sizeof(mask) - 1;
                    memset(mask, '*', ml);
                    mask[ml] = 0;
                    val = mask;
                }
                int fs = b->font_size ? b->font_size : 13;
                int by = dy + (b->h + fs) / 2 - 2;
                uint32_t tc = b->fg;
                if (!val[0] && b->text && b->text[0]) { val = b->text; tc = 0xFF94A3B8U; }
                int tw_px = aw_draw_text_ex(fb, W, H, b->x + 8, by, val, fs, tc, b->font_flags,
                                            b->w - 16, cx0, cy0, cx1, cy1, 0);
                if (tab->focused_field == b->img_idx) {
                    aw_fill_rect_clip(fb, W, H, b->x + 9 + tw_px, dy + 5, 2, b->h - 10,
                                      0xFF0F172AU, cx0, cy0, cx1, cy1);
                }
            } else if (b->flags & AW_BOX_IS_BUTTON) {
                const char *lbl = b->text ? b->text : "Submit";
                int fs = b->font_size ? b->font_size : 13;
                int tw = aw_measure_text(lbl, strlen(lbl), fs, b->font_flags);
                if (b->letter_spacing != 0 && lbl[0]) {
                    tw += (int)strlen(lbl) * (int)b->letter_spacing;
                    if (tw < 0) tw = 0;
                }
                int lx = b->x + (b->w > tw ? (b->w - tw) / 2 : 6);
                int by = dy + (b->h + fs) / 2 - 2;
                if (b->text_shadow_color >> 24) {
                    aw_draw_text_ex(fb, W, H, lx + b->text_shadow_x, by + b->text_shadow_y, lbl,
                                    fs, b->text_shadow_color, b->font_flags, b->w - 6,
                                    cx0, cy0, cx1, cy1, b->letter_spacing);
                }
                aw_draw_text_ex(fb, W, H, lx, by, lbl, fs, b->fg, b->font_flags,
                                b->w - 6, cx0, cy0, cx1, cy1, b->letter_spacing);
            } else if ((b->flags & AW_BOX_IS_MEDIA) && b->img_idx >= 0 && b->img_idx < tab->media_count) {
                aw_media_slot_t *ms = &tab->media[b->img_idx];
                int bx = b->x, bw = b->w, bh = b->h;
                int ctrl_h = 28;
                aw_fill_rrect_rad(fb, W, H, bx, dy, bw, bh, 8, 0xFF0F172AU, cx0, cy0, cx1, cy1);
                aw_draw_rrect_rad(fb, W, H, bx, dy, bw, bh, 8, 1, 0xFF334155U, AW_BSTYLE_SOLID, cx0, cy0, cx1, cy1);
                if (ms->kind == AW_MEDIA_VIDEO) {
                    int vh = bh - ctrl_h;
                    if (vh < 24) vh = 24;
                    if (ms->frames && ms->frame_count > 0 && ms->frame_cur >= 0 && ms->frame_cur < ms->frame_count &&
                        ms->frames[ms->frame_cur].argb) {
                        aw_anim_frame_t *fr = &ms->frames[ms->frame_cur];
                        aw_blit_img_scaled_clip(fb, W, H, bx + 2, dy + 2, bw - 4, vh - 2,
                                                fr->argb, (int)fr->w, (int)fr->h, true,
                                                cx0, cy0, cx1, cy1);
                    } else if (ms->poster_idx >= 0 && ms->poster_idx < AW_IMG_CACHE_SLOTS && app->img_cache[ms->poster_idx].argb) {
                        aw_img_entry_t *pm = &app->img_cache[ms->poster_idx];
                        aw_blit_img_scaled_clip(fb, W, H, bx + 2, dy + 2, bw - 4, vh - 2,
                                                pm->argb, pm->w, pm->h, pm->opaque,
                                                cx0, cy0, cx1, cy1);
                    } else {
                        char vinfo[96];
                        snprintf(vinfo, sizeof(vinfo), "%s  %dx%d",
                                 ms->vcodec[0] ? ms->vcodec : "Video", ms->orig_w, ms->orig_h);
                        aw_draw_text_ex(fb, W, H, bx + 16, dy + vh / 2 + 4, vinfo, 13, 0xFF94A3B8U,
                                        AW_FONT_BOLD, bw - 32, cx0, cy0, cx1, cy1, 0);
                    }
                    /* Codec pill badge top-right */
                    char cbadge[48];
                    snprintf(cbadge, sizeof(cbadge), "%s/%s",
                             ms->vcodec[0] ? ms->vcodec : "VID", ms->dt_name[0] ? ms->dt_name : "media");
                    int cbw = aw_measure_text(cbadge, strlen(cbadge), 9, AW_FONT_BOLD) + 12;
                    if (cbw < bw - 16) {
                        aw_fill_rrect_rad(fb, W, H, bx + bw - cbw - 6, dy + 6, cbw, 16, 8, 0xCC0284C7U, cx0, cy0, cx1, cy1);
                        aw_draw_text_ex(fb, W, H, bx + bw - cbw, dy + 17, cbadge, 9, 0xFFFFFFFFU,
                                        AW_FONT_BOLD, cbw - 6, cx0, cy0, cx1, cy1, 0);
                    }
                } else {
                    /* Audio player top metadata + waveform bar */
                    char atitle[140];
                    if (ms->title[0] && ms->artist[0])
                        snprintf(atitle, sizeof(atitle), "%s - %s", ms->artist, ms->title);
                    else if (ms->title[0])
                        snprintf(atitle, sizeof(atitle), "%s", ms->title);
                    else {
                        const char *sl = strrchr(ms->src, '/');
                        snprintf(atitle, sizeof(atitle), "%s", sl ? sl + 1 : (ms->src[0] ? ms->src : "Audio"));
                    }
                    aw_draw_text_ex(fb, W, H, bx + 12, dy + 18, atitle, 11, 0xFFE2E8F0U,
                                    AW_FONT_BOLD, bw - 120, cx0, cy0, cx1, cy1, 0);
                    char cbadge[48];
                    snprintf(cbadge, sizeof(cbadge), "%s %luHz",
                             ms->acodec[0] ? ms->acodec : (ms->dt_name[0] ? ms->dt_name : "AUD"),
                             (unsigned long)(ms->pcm_rate ? ms->pcm_rate : 0));
                    int cbw = aw_measure_text(cbadge, strlen(cbadge), 9, AW_FONT_BOLD) + 10;
                    aw_fill_rrect_rad(fb, W, H, bx + bw - cbw - 8, dy + 6, cbw, 15, 7, 0xFF1E3A5FU, cx0, cy0, cx1, cy1);
                    aw_draw_text_ex(fb, W, H, bx + bw - cbw - 3, dy + 16, cbadge, 9, 0xFF7DD3FCU,
                                    AW_FONT_BOLD, cbw - 4, cx0, cy0, cx1, cy1, 0);
                    /* Compact PCM waveform preview */
                    int wy = dy + 24, wh = bh - ctrl_h - 26;
                    if (wh >= 8) {
                        int nbars = (bw - 24) / 4;
                        if (nbars > 64) nbars = 64;
                        if (nbars < 8) nbars = 8;
                        for (int bi = 0; bi < nbars; bi++) {
                            int amp = 2 + ((bi * 7 + (ms->playing ? (int)(ms->pos_ms / 80U) : 0)) % (wh > 4 ? wh - 3 : 2));
                            if (ms->pcm16 && ms->pcm16_frames > 0) {
                                uint32_t idx = (uint32_t)(((uint64_t)bi * ms->pcm16_frames) / (uint32_t)nbars) * (uint32_t)(ms->pcm_ch ? ms->pcm_ch : 1);
                                int s = (int)ms->pcm16[idx];
                                if (s < 0) s = -s;
                                amp = 2 + (s * (wh - 2)) / 32768;
                                if (amp > wh) amp = wh;
                            }
                            uint32_t bcol = (ms->duration_ms > 0 && (uint32_t)(bi * 100 / nbars) <= (uint32_t)((uint64_t)ms->pos_ms * 100ULL / ms->duration_ms))
                                            ? 0xFF38BDF8U : 0xFF334155U;
                            aw_fill_rect_clip(fb, W, H, bx + 12 + bi * 4, wy + wh - amp, 2, amp, bcol, cx0, cy0, cx1, cy1);
                        }
                    }
                }
                /* Bottom transport control bar */
                int cby = dy + bh - ctrl_h;
                aw_fill_rect_clip(fb, W, H, bx + 1, cby, bw - 2, ctrl_h - 1, 0xFF1E293BU, cx0, cy0, cx1, cy1);
                aw_fill_rect_clip(fb, W, H, bx + 1, cby, bw - 2, 1, 0xFF334155U, cx0, cy0, cx1, cy1);
                /* Play/Pause button */
                aw_fill_rrect_rad(fb, W, H, bx + 6, cby + 4, 26, 20, 5, ms->playing ? 0xFF0284C7U : 0xFF2563EBU, cx0, cy0, cx1, cy1);
                aw_draw_text_ex(fb, W, H, bx + (ms->playing ? 12 : 15), cby + 18,
                                ms->playing ? "||" : ">", 11, 0xFFFFFFFFU, AW_FONT_BOLD, 20, cx0, cy0, cx1, cy1, 0);
                /* Seek track */
                int sx0 = bx + 40, sw_bar = bw - 148;
                if (sw_bar < 32) sw_bar = 32;
                int sy_bar = cby + 11;
                aw_fill_rrect_rad(fb, W, H, sx0, sy_bar, sw_bar, 6, 3, 0xFF0F172AU, cx0, cy0, cx1, cy1);
                int prog_w = (ms->duration_ms > 0)
                             ? (int)(((uint64_t)ms->pos_ms * (uint64_t)sw_bar) / ms->duration_ms) : 0;
                if (prog_w > sw_bar) prog_w = sw_bar;
                if (prog_w > 0) aw_fill_rrect_rad(fb, W, H, sx0, sy_bar, prog_w, 6, 3, 0xFF38BDF8U, cx0, cy0, cx1, cy1);
                /* Time readout */
                char tstr[32];
                uint32_t ps = ms->pos_ms / 1000U;
                uint32_t ds = ms->duration_ms ? ((ms->duration_ms + 500U) / 1000U) : 0U;
                if (ms->duration_ms > 0 && ds == 0U) ds = 1U;
                snprintf(tstr, sizeof(tstr), "%u:%02u/%u:%02u", ps / 60U, ps % 60U, ds / 60U, ds % 60U);
                aw_draw_text_ex(fb, W, H, sx0 + sw_bar + 8, cby + 17, tstr, 9, 0xFFCBD5E1U,
                                AW_FONT_MONO, 64, cx0, cy0, cx1, cy1, 0);
                /* Mute button */
                aw_fill_rrect_rad(fb, W, H, bx + bw - 34, cby + 4, 28, 20, 5,
                                  ms->muted ? 0xFF991B1BU : 0xFF334155U, cx0, cy0, cx1, cy1);
                aw_draw_text_ex(fb, W, H, bx + bw - 30, cby + 17,
                                ms->muted ? "OFF" : "SND", 9, 0xFFFFFFFFU, AW_FONT_BOLD, 24, cx0, cy0, cx1, cy1, 0);
            } else if ((b->flags & AW_BOX_IS_IMAGE) && b->img_idx >= 0 && b->img_idx < AW_IMG_CACHE_SLOTS) {
                aw_img_entry_t *im = &app->img_cache[b->img_idx];
                if (im->argb) {
                    aw_blit_img_scaled_clip(fb, W, H, b->x, dy, b->w, b->h,
                                            im->argb, im->w, im->h, im->opaque, cx0, cy0, cx1, cy1);
                }
            } else if ((b->flags & AW_BOX_INLINE_RUN) && b->text && b->text[0]) {
                int fs = b->font_size ? b->font_size : 14;
                uint16_t ff = b->font_flags;
                if (b->flags & AW_BOX_BOLD) ff |= AW_FONT_BOLD;
                if (b->flags & AW_BOX_MONO) ff |= AW_FONT_MONO;
                int base_y = dy + (b->h + fs) / 2 - 2;
                if (b->text_shadow_color >> 24) {
                    aw_draw_text_ex(fb, W, H, b->x + b->text_shadow_x, base_y + b->text_shadow_y,
                                    b->text, fs, b->text_shadow_color, ff, b->w + 16,
                                    cx0, cy0, cx1, cy1, b->letter_spacing);
                }
                int adv = aw_draw_text_ex(fb, W, H, b->x, base_y, b->text, fs, b->fg, ff,
                                          b->w + 16, cx0, cy0, cx1, cy1, b->letter_spacing);
                bool want_ul = ((b->flags & AW_BOX_UNDERLINE) != 0) ||
                               (((b->flags & AW_BOX_IS_LINK) != 0) && ((b->flags & AW_BOX_NO_UNDERLINE) == 0));
                if (want_ul && adv > 1) {
                    aw_fill_rect_clip(fb, W, H, b->x, base_y + 2, adv, 1, b->fg, cx0, cy0, cx1, cy1);
                }
                if ((b->flags & AW_BOX_STRIKE) && adv > 1) {
                    aw_fill_rect_clip(fb, W, H, b->x, base_y - fs / 3, adv, 1, b->fg, cx0, cy0, cx1, cy1);
                }
                if ((ff & AW_FONT_OVERLINE) && adv > 1) {
                    aw_fill_rect_clip(fb, W, H, b->x, base_y - fs + 1, adv, 1, b->fg, cx0, cy0, cx1, cy1);
                }
            } else if (b->text && b->text[0]) {
                int fs = b->font_size ? b->font_size : 13;
                uint16_t ff = b->font_flags;
                if (b->flags & AW_BOX_BOLD) ff |= AW_FONT_BOLD;
                if (b->flags & AW_BOX_MONO) ff |= AW_FONT_MONO;
                int tx_draw = b->x;
                if (b->flags & (AW_BOX_CENTER | AW_BOX_RIGHT)) {
                    int est = aw_measure_text(b->text, strlen(b->text), fs, ff);
                    if (b->letter_spacing != 0) est += (int)strlen(b->text) * (int)b->letter_spacing;
                    if (est < b->w) {
                        if (b->flags & AW_BOX_CENTER) tx_draw = b->x + (b->w - est) / 2;
                        else tx_draw = b->x + b->w - est - 2;
                    }
                }
                aw_draw_text_wrap_clip(fb, W, H, tx_draw, dy, b->text, fs,
                                       b->fg, ff, b->w - (tx_draw - b->x),
                                       cx0, cy0, cx1, cy1, b->letter_spacing,
                                       b->text_shadow_color, b->text_shadow_x, b->text_shadow_y);
            }
        }
    }

    /* Interactive 10px proportional vertical scrollbar */
    {
        int vh = vy1 - vy0;
        if (vh > 16 && tab->content_h > vh) {
            int track_x = W - 11, track_y = vy0 + 2, track_h = vh - 4;
            aw_fill_rrect(fb, W, H, track_x, track_y, 9, track_h, 0xFF1F2736U);
            int thumb_h = (int)(((int64_t)track_h * (int64_t)vh) / (int64_t)tab->content_h);
            if (thumb_h < 22) thumb_h = 22;
            if (thumb_h > track_h) thumb_h = track_h;
            int max_scroll = tab->content_h - vh;
            int sy = tab->scroll_y;
            if (sy < 0) sy = 0;
            if (sy > max_scroll) sy = max_scroll;
            int thumb_y = track_y + (max_scroll > 0 ? (int)(((int64_t)(track_h - thumb_h) * (int64_t)sy) / (int64_t)max_scroll) : 0);
            aw_fill_rrect(fb, W, H, track_x + 1, thumb_y, 7, thumb_h, app->sb_dragging ? 0xFF7DD3FCU : 0xFF38BDF8U);
        }
    }

    /* 3b. Bottom Status Bar (toast | hover URL | progress bar | current URL + perf) */
    uint32_t render_ms = aw_ren_now_ms() - t_r0;
    aw_render_status_bar(app, render_ms);

    /* 4. Downloads Shelf */
    if (sh_h > 0) {
        int sy = vy1 + AW_STATUS_H;
        aw_fill_rect(fb, W, H, 0, sy, W, sh_h, 0xFF1E2533U);
        aw_fill_rect(fb, W, H, 0, sy, W, 1, 0xFF3B4861U);
        aw_download_entry_t *dl = &app->downloads[app->download_count - 1];
        char dtxt[192];
        snprintf(dtxt, sizeof(dtxt), "Latest: %s (%lu B) [%s]", dl->filename, (unsigned long)dl->bytes, dl->status);
        aw_draw_text(fb, W, H, 10, sy + 21, dtxt, 11, 0xFF4ADE80U, true, W - 200, sy, sy + sh_h);
        aw_fill_rrect(fb, W, H, W - 160, sy + 6, 68, 22, 0xFF2563EBU);
        aw_draw_text(fb, W, H, W - 142, sy + 21, "Open", 11, 0xFFFFFFFFU, true, 56, sy, sy + sh_h);
        aw_fill_rrect(fb, W, H, W - 82, sy + 6, 74, 22, 0xFF475569U);
        aw_draw_text(fb, W, H, W - 66, sy + 21, "List", 11, 0xFFFFFFFFU, true, 64, sy, sy + sh_h);
    }

    /* 5. Collapsible DevTools Drawer */
    if (dt_h > 0) {
        int dy = H - dt_h;
        aw_fill_rect(fb, W, H, 0, dy, W, dt_h, 0xFF121722U);
        aw_fill_rect(fb, W, H, 0, dy, W, 24, 0xFF1E2533U);
        aw_fill_rect(fb, W, H, 0, dy, W, 1, 0xFF3B4861U);

        static const char *dt_tabs[] = { "Console", "Network", "Memory" };
        for (int i = 0; i < 3; i++) {
            int dx = 6 + i * 78;
            aw_fill_rrect(fb, W, H, dx, dy + 2, 74, 20, app->devtools_tab == i ? 0xFF2563EBU : 0xFF2D3748U);
            aw_draw_text(fb, W, H, dx + 12, dy + 16, dt_tabs[i], 11, 0xFFFFFFFFU, true, 62, dy, dy + 24);
        }
        aw_fill_rrect(fb, W, H, W - 70, dy + 2, 62, 20, 0xFF15803DU);
        aw_draw_text(fb, W, H, W - 56, dy + 16, "Trim", 11, 0xFFFFFFFFU, true, 50, dy, dy + 24);
        char info[192];
        snprintf(info, sizeof(info), "AmigaWeb 2.1 | DL: %s", app->downloads_dir_amiga);
        aw_draw_text(fb, W, H, 248, dy + 16, info, 11, 0xFF94A3B8U, true, W - 328, dy, dy + 24);

        int ry = dy + 40;
        if (app->devtools_tab == 0) {
            int start = app->console_count > 8 ? app->console_count - 8 : 0;
            for (int i = start; i < app->console_count && ry < H - 4; i++) {
                aw_console_entry_t *ce = &app->console[i];
                uint32_t col = 0xFFE2E8F0U;
                const char *pfx = "[JS] ";
                if (ce->level == 'E') { col = 0xFFFC8181U; pfx = "[ERR] "; }
                else if (ce->level == 'W') { col = 0xFFF6E05EU; pfx = "[WRN] "; }
                else if (ce->level == 'L') { col = 0xFF9AE6B4U; pfx = "[LUA] "; }
                else if (ce->level == 'M') { col = 0xFF63B3EDU; pfx = "[WASM] "; }
                char line[256];
                snprintf(line, sizeof(line), "%s%s", pfx, ce->text);
                aw_draw_text(fb, W, H, 10, ry, line, 11, col, true, W - 20, dy + 24, H);
                ry += 15;
            }
        } else if (app->devtools_tab == 1) {
            int start = app->netlog_count > 8 ? app->netlog_count - 8 : 0;
            for (int i = start; i < app->netlog_count && ry < H - 4; i++) {
                aw_netlog_entry_t *ne = &app->netlog[i];
                char line[256];
                snprintf(line, sizeof(line), "%-4s %3ld %-7s %-8s %6luB %4lums %s",
                         ne->method, ne->status, ne->proto, ne->enc,
                         (unsigned long)ne->bytes, (unsigned long)ne->ms, ne->url);
                aw_draw_text(fb, W, H, 10, ry, line, 11, 0xFF90CDF4U, true, W - 20, dy + 24, H);
                ry += 15;
            }
        } else {
            aw_mem_stats_t ms;
            aw_collect_mem_stats(app, &ms);
            uint32_t frame_ms = ms.last_render_ms ? ms.last_render_ms : render_ms;
            char lines[7][160];
            snprintf(lines[0], sizeof(lines[0]), "App struct : %lu B (was 8,353,032 B | %.1fx smaller) | Frame: %ums Blit: %ums",
                     (unsigned long)ms.app_struct_bytes,
                     ms.app_struct_bytes ? (8353032.0 / (double)ms.app_struct_bytes) : 0.0,
                     (unsigned)frame_ms, (unsigned)ms.last_blit_ms);
            snprintf(lines[1], sizeof(lines[1]), "DOM/CSS    : %d/%d nodes, %d rules, %d/%d boxes | arenas=%lu B",
                     ms.total_nodes, app->max_nodes, ms.total_rules, ms.total_boxes, app->max_boxes,
                     (unsigned long)(ms.arena_doc_bytes + ms.arena_layout_bytes));
            snprintf(lines[2], sizeof(lines[2]), "Image cache: %lu/%lu B (%d/%d, hits=%u, ev=%u) | Shed=%d",
                     (unsigned long)ms.img_cache_bytes, (unsigned long)app->img_cache_budget,
                     ms.img_slots_used, AW_IMG_CACHE_SLOTS, ms.img_hits, ms.img_evictions, ms.inactive_shed);
            snprintf(lines[3], sizeof(lines[3]), "HTTP cache : %lu/%lu B (%d/%d, hits=%u, rad=%u, miss=%u, ev=%u)",
                     (unsigned long)ms.http_cache_bytes, (unsigned long)app->http_cache_budget,
                     ms.http_slots_used, AW_HTTP_CACHE_SLOTS, ms.http_hits, ms.rad_hits, ms.http_misses, ms.http_evictions);
            snprintf(lines[4], sizeof(lines[4]), "Glyph cache: %lu/%u B (ASCII direct + 2-way, hits=%u, miss=%u) | heap=%lu free=%lu",
                     (unsigned long)ms.glyph_cache_bytes, (unsigned)AW_GLYPH_SLAB_BYTES, ms.glyph_hits, ms.glyph_misses,
                     (unsigned long)ms.heap_used, (unsigned long)ms.heap_free);
            snprintf(lines[5], sizeof(lines[5]), "68060/HMEM : Exec=%lu KiB | HighMem=%u/%u MiB | RAD=%u | Tabs=%d/%d",
                     (unsigned long)(ms.exec_free_bytes / 1024U),
                     (unsigned)ms.hmem_free_mib, (unsigned)ms.hmem_total_mib,
                     (unsigned)ms.rad_count, app->tab_count, AW_MAX_TABS);
            snprintf(lines[6], sizeof(lines[6]), "Profile    : %s | JS=%s (%luMiB) | CA=%s | Search=%s | [Trim]",
                     app->low_mem ? "LOW-MEM" : (app->high_mem ? "HIGH-MEM" : "STANDARD"),
                     app->js_engine == AW_JS_ENGINE_MUJS ? "MuJS" :
                     (app->js_engine == AW_JS_ENGINE_OFF ? "OFF" : "QuickJS"),
                     (unsigned long)(app->js_mem_limit >> 20),
                     app->use_full_ca ? "full" : "fast",
                     aw_search_engine_name(app->search_engine));
            for (int i = 0; i < 7 && ry < H - 4; i++) {
                aw_draw_text(fb, W, H, 10, ry, lines[i], 11,
                             i == 0 ? 0xFF9AE6B4U : (i == 4 || i == 5 ? 0xFF63B3EDU : 0xFFE2E8F0U),
                             true, W - 20, dy + 24, H);
                ry += 17;
            }
        }
    }

    /* 6. Floating Favourites List Panel */
    if (app->show_bookmarks) {
        int px = W - AW_FAV_PANEL_W - 10, py = vy0 + 4;
        int ph = 36 + (app->bookmark_count > 0 ? app->bookmark_count : 1) * AW_FAV_ROW_H + 8;
        if (ph > AW_FAV_PANEL_MAX_H) ph = AW_FAV_PANEL_MAX_H;
        aw_draw_shadow(fb, W, H, px, py, AW_FAV_PANEL_W, ph);
        aw_fill_rrect(fb, W, H, px, py, AW_FAV_PANEL_W, ph, 0xFF1A2232U);
        aw_draw_rrect(fb, W, H, px, py, AW_FAV_PANEL_W, ph, 0xFF38BDF8U);
        aw_fill_rect(fb, W, H, px + 1, py + 1, AW_FAV_PANEL_W - 2, 30, 0xFF243044U);
        aw_icon_star(fb, W, H, px + 10, py + 10, 0xFFFACC15U, true);
        char fh[64];
        snprintf(fh, sizeof(fh), "Favourites (%d)", app->bookmark_count);
        aw_draw_text(fb, W, H, px + 28, py + 20, fh, 12, 0xFFFFFFFFU, false, 160, py, py + 31);
        aw_fill_rrect(fb, W, H, px + AW_FAV_PANEL_W - 88, py + 6, 54, 20, 0xFF15803DU);
        aw_draw_text(fb, W, H, px + AW_FAV_PANEL_W - 80, py + 20, "+ Add", 10, 0xFFFFFFFFU, true, 46, py, py + 31);
        aw_fill_rrect(fb, W, H, px + AW_FAV_PANEL_W - 28, py + 6, 22, 20, 0xFF475569U);
        aw_draw_text(fb, W, H, px + AW_FAV_PANEL_W - 20, py + 20, "X", 10, 0xFFFFFFFFU, true, 16, py, py + 31);

        int fy = py + 35;
        if (app->bookmark_count == 0) {
            aw_draw_text(fb, W, H, px + 14, fy + 16, "No favourites yet. Click + Add or Star.", 11,
                         0xFF94A3B8U, false, AW_FAV_PANEL_W - 28, py, py + ph);
        } else {
            for (int i = 0; i < app->bookmark_count && fy + AW_FAV_ROW_H <= py + ph - 2; i++) {
                if (i & 1) aw_fill_rect(fb, W, H, px + 4, fy, AW_FAV_PANEL_W - 8, AW_FAV_ROW_H - 1, 0xFF1F293BU);
                aw_icon_star(fb, W, H, px + 10, fy + 7, 0xFFFACC15U, true);
                aw_draw_text(fb, W, H, px + 28, fy + 12, app->bookmarks[i][0], 11,
                             0xFFF1F5F9U, false, AW_FAV_PANEL_W - 64, py + 31, py + ph);
                aw_draw_text(fb, W, H, px + 28, fy + 23, app->bookmarks[i][1], 9,
                             0xFF64748BU, true, AW_FAV_PANEL_W - 64, py + 31, py + ph);
                aw_fill_rrect(fb, W, H, px + AW_FAV_PANEL_W - 28, fy + 4, 20, 18, 0xFF7F1D1DU);
                aw_draw_text(fb, W, H, px + AW_FAV_PANEL_W - 21, fy + 17, "x", 10, 0xFFFCA5A5U, true, 14, fy, fy + AW_FAV_ROW_H);
                fy += AW_FAV_ROW_H;
            }
        }
    }

    /* 7. Floating Downloads List Panel */
    if (app->show_downloads) {
        int px = W - AW_DL_PANEL_W - 10, py = vy0 + 4;
        int rows = app->download_count > 0 ? app->download_count : 1;
        int ph = 36 + rows * AW_DL_ROW_H + 8;
        if (ph > AW_DL_PANEL_MAX_H) ph = AW_DL_PANEL_MAX_H;
        aw_draw_shadow(fb, W, H, px, py, AW_DL_PANEL_W, ph);
        aw_fill_rrect(fb, W, H, px, py, AW_DL_PANEL_W, ph, 0xFF1A2232U);
        aw_draw_rrect(fb, W, H, px, py, AW_DL_PANEL_W, ph, 0xFF38BDF8U);
        aw_fill_rect(fb, W, H, px + 1, py + 1, AW_DL_PANEL_W - 2, 30, 0xFF243044U);
        aw_icon_downloads(fb, W, H, px + 8, py + 7, 0xFF38BDF8U);
        char dh[64];
        snprintf(dh, sizeof(dh), "Downloads (%d)", app->download_count);
        aw_draw_text(fb, W, H, px + 28, py + 20, dh, 12, 0xFFFFFFFFU, false, 160, py, py + 31);
        aw_fill_rrect(fb, W, H, px + AW_DL_PANEL_W - 140, py + 6, 54, 20, 0xFF2563EBU);
        aw_draw_text(fb, W, H, px + AW_DL_PANEL_W - 133, py + 20, "Folder", 10, 0xFFFFFFFFU, true, 48, py, py + 31);
        aw_fill_rrect(fb, W, H, px + AW_DL_PANEL_W - 82, py + 6, 48, 20, 0xFF475569U);
        aw_draw_text(fb, W, H, px + AW_DL_PANEL_W - 73, py + 20, "Clear", 10, 0xFFFFFFFFU, true, 42, py, py + 31);
        aw_fill_rrect(fb, W, H, px + AW_DL_PANEL_W - 28, py + 6, 22, 20, 0xFF475569U);
        aw_draw_text(fb, W, H, px + AW_DL_PANEL_W - 20, py + 20, "X", 10, 0xFFFFFFFFU, true, 16, py, py + 31);

        int dy = py + 35;
        if (app->download_count == 0) {
            aw_draw_text(fb, W, H, px + 14, dy + 17, "No downloads yet - Save a page or download a file.", 11,
                         0xFF94A3B8U, false, AW_DL_PANEL_W - 28, py, py + ph);
        } else {
            for (int i = app->download_count - 1; i >= 0 && dy + AW_DL_ROW_H <= py + ph - 2; i--) {
                aw_download_entry_t *dl = &app->downloads[i];
                if ((app->download_count - 1 - i) & 1) {
                    aw_fill_rect(fb, W, H, px + 4, dy, AW_DL_PANEL_W - 8, AW_DL_ROW_H - 1, 0xFF1F293BU);
                }
                char sz[32];
                if (dl->bytes >= 1048576U) snprintf(sz, sizeof(sz), "%.1f MiB", (double)dl->bytes / 1048576.0);
                else if (dl->bytes >= 1024U) snprintf(sz, sizeof(sz), "%.1f KiB", (double)dl->bytes / 1024.0);
                else snprintf(sz, sizeof(sz), "%lu B", (unsigned long)dl->bytes);
                char meta[96];
                snprintf(meta, sizeof(meta), "%s  -  %s", sz, dl->status);
                aw_draw_text(fb, W, H, px + 12, dy + 13, dl->filename, 11, 0xFFF1F5F9U, false, AW_DL_PANEL_W - 122, py + 31, py + ph);
                aw_draw_text(fb, W, H, px + 12, dy + 25, meta, 9, dl->ok ? 0xFF4ADE80U : 0xFFFC8181U, true, AW_DL_PANEL_W - 122, py + 31, py + ph);
                aw_fill_rrect(fb, W, H, px + AW_DL_PANEL_W - 102, dy + 5, 46, 18, dl->ok ? 0xFF15803DU : 0xFF475569U);
                aw_draw_text(fb, W, H, px + AW_DL_PANEL_W - 94, dy + 18, dl->ok ? "OK" : "ERR", 9, 0xFFFFFFFFU, true, 36, dy, dy + AW_DL_ROW_H);
                aw_fill_rrect(fb, W, H, px + AW_DL_PANEL_W - 52, dy + 5, 44, 18, 0xFF2563EBU);
                aw_draw_text(fb, W, H, px + AW_DL_PANEL_W - 44, dy + 18, "Open", 9, 0xFFFFFFFFU, true, 38, dy, dy + AW_DL_ROW_H);
                dy += AW_DL_ROW_H;
            }
        }
    }

    /* 8. About AmigaWeb 2.1 Modal Card */
    if (app->show_about) {
        int mw = 440, mh = 204;
        int mx = (W - mw) / 2, my = (H - mh) / 2;
        aw_draw_shadow(fb, W, H, mx, my, mw, mh);
        aw_fill_rrect(fb, W, H, mx, my, mw, mh, 0xFF1A2232U);
        aw_draw_rrect(fb, W, H, mx, my, mw, mh, 0xFF38BDF8U);
        aw_fill_rect(fb, W, H, mx + 1, my + 1, mw - 2, 34, 0xFF243044U);
        aw_icon_globe(fb, W, H, mx + 14, my + 12, 0xFF38BDF8U);
        aw_draw_text(fb, W, H, mx + 32, my + 23, "About AmigaWeb 2.1", 13, 0xFFFFFFFFU, false, mw - 48, my, my + 35);
        char a1[128], a2[128], a3[128];
        snprintf(a1, sizeof(a1), "Native MC68060 Browser (libcurl / mbedTLS / Lexbor / FreeType)");
        snprintf(a2, sizeof(a2), "Chrome: toolbar.library v47.1 menus & docked icon toolbar");
        snprintf(a3, sizeof(a3), "Profile: %s | Search: %s | TLS CA: %s | Print: LVO op 26",
                 app->low_mem ? "LOW" : (app->high_mem ? "HIGH" : "STD"),
                 aw_search_engine_name(app->search_engine),
                 app->use_full_ca ? "full" : "fast");
        aw_draw_text(fb, W, H, mx + 18, my + 62, a1, 11, 0xFFE2E8F0U, false, mw - 36, my, my + mh);
        aw_draw_text(fb, W, H, mx + 18, my + 88, a2, 11, 0xFF38BDF8U, false, mw - 36, my, my + mh);
        aw_draw_text(fb, W, H, mx + 18, my + 114, a3, 11, 0xFF9AE6B4U, false, mw - 36, my, my + mh);
        aw_fill_rrect(fb, W, H, mx + mw / 2 - 44, my + mh - 42, 88, 28, 0xFF2563EBU);
        aw_draw_text(fb, W, H, mx + mw / 2 - 10, my + mh - 23, "OK", 12, 0xFFFFFFFFU, true, 40, my, my + mh);
    }
}
