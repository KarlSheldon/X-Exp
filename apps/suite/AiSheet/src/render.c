#include "aisheet.h"
#include "font_data.h"
#include "font_engine.h"
#include "toolbar_minimal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Procedural 16x16 ARGB32 Toolbar Icons ==================== */

static uint32_t g_icons[AS_ICON_COUNT][AS_ICON_DIM * AS_ICON_DIM];
static int g_icons_built = 0;

static void ic_px(uint32_t *buf, int x, int y, uint32_t col)
{
    if (x >= 0 && x < AS_ICON_DIM && y >= 0 && y < AS_ICON_DIM) {
        buf[y * AS_ICON_DIM + x] = col;
    }
}

static void ic_rect(uint32_t *buf, int x0, int y0, int x1, int y1, uint32_t col, int fill)
{
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            if (fill || x == x0 || x == x1 || y == y0 || y == y1) ic_px(buf, x, y, col);
        }
    }
}

void as_build_toolbar_icons(void)
{
    if (g_icons_built) return;
    memset(g_icons, 0, sizeof(g_icons));
    const uint32_t K = 0xFF1A222CU, W = 0xFFFFFFFFU, B = 0xFF2B62B8U,
                   G = 0xFF2E8B57U, R = 0xFFC83232U, Y = 0xFFE5B828U, S = 0xFF708090U;

    /* NEW */
    ic_rect(g_icons[AS_ICON_NEW], 3, 1, 12, 14, W, 1);
    ic_rect(g_icons[AS_ICON_NEW], 3, 1, 12, 14, K, 0);
    ic_rect(g_icons[AS_ICON_NEW], 9, 1, 12, 4, B, 1);
    /* OPEN */
    ic_rect(g_icons[AS_ICON_OPEN], 2, 4, 13, 13, Y, 1);
    ic_rect(g_icons[AS_ICON_OPEN], 2, 4, 13, 13, K, 0);
    ic_rect(g_icons[AS_ICON_OPEN], 2, 2, 7, 4, Y, 1);
    /* SAVE */
    ic_rect(g_icons[AS_ICON_SAVE], 2, 2, 13, 13, B, 1);
    ic_rect(g_icons[AS_ICON_SAVE], 2, 2, 13, 13, K, 0);
    ic_rect(g_icons[AS_ICON_SAVE], 4, 2, 11, 6, W, 1);
    ic_rect(g_icons[AS_ICON_SAVE], 5, 9, 10, 13, S, 1);
    /* PDF */
    ic_rect(g_icons[AS_ICON_PDF], 2, 2, 13, 14, R, 1);
    ic_rect(g_icons[AS_ICON_PDF], 2, 2, 13, 14, K, 0);
    ic_rect(g_icons[AS_ICON_PDF], 4, 5, 11, 10, W, 1);
    /* PRINT */
    ic_rect(g_icons[AS_ICON_PRINT], 4, 2, 11, 6, W, 1);
    ic_rect(g_icons[AS_ICON_PRINT], 2, 6, 13, 11, S, 1);
    ic_rect(g_icons[AS_ICON_PRINT], 2, 6, 13, 11, K, 0);
    ic_rect(g_icons[AS_ICON_PRINT], 4, 10, 11, 14, W, 1);
    /* CUT / COPY / PASTE */
    ic_rect(g_icons[AS_ICON_CUT], 4, 3, 6, 12, R, 1);
    ic_rect(g_icons[AS_ICON_CUT], 9, 3, 11, 12, R, 1);
    ic_rect(g_icons[AS_ICON_COPY], 2, 2, 10, 11, W, 1);
    ic_rect(g_icons[AS_ICON_COPY], 2, 2, 10, 11, K, 0);
    ic_rect(g_icons[AS_ICON_COPY], 5, 5, 13, 14, W, 1);
    ic_rect(g_icons[AS_ICON_COPY], 5, 5, 13, 14, B, 0);
    ic_rect(g_icons[AS_ICON_PASTE], 3, 3, 12, 14, Y, 1);
    ic_rect(g_icons[AS_ICON_PASTE], 5, 5, 10, 12, W, 1);
    /* UNDO / REDO */
    ic_rect(g_icons[AS_ICON_UNDO], 3, 7, 12, 9, B, 1);
    ic_rect(g_icons[AS_ICON_UNDO], 3, 5, 5, 11, B, 1);
    ic_rect(g_icons[AS_ICON_REDO], 3, 7, 12, 9, G, 1);
    ic_rect(g_icons[AS_ICON_REDO], 10, 5, 12, 11, G, 1);
    /* SUM */
    ic_rect(g_icons[AS_ICON_SUM], 3, 2, 12, 3, B, 1);
    ic_rect(g_icons[AS_ICON_SUM], 3, 12, 12, 13, B, 1);
    ic_rect(g_icons[AS_ICON_SUM], 5, 4, 8, 11, B, 1);
    /* SORT ASC / DESC */
    ic_rect(g_icons[AS_ICON_SORT_ASC], 3, 10, 5, 13, G, 1);
    ic_rect(g_icons[AS_ICON_SORT_ASC], 7, 6, 9, 13, G, 1);
    ic_rect(g_icons[AS_ICON_SORT_ASC], 11, 2, 13, 13, G, 1);
    ic_rect(g_icons[AS_ICON_SORT_DESC], 3, 2, 5, 13, R, 1);
    ic_rect(g_icons[AS_ICON_SORT_DESC], 7, 6, 9, 13, R, 1);
    ic_rect(g_icons[AS_ICON_SORT_DESC], 11, 10, 13, 13, R, 1);
    /* FIND */
    ic_rect(g_icons[AS_ICON_FIND], 3, 3, 9, 9, B, 0);
    ic_rect(g_icons[AS_ICON_FIND], 10, 10, 13, 13, K, 1);
    /* BOLD / ITALIC / UNDER */
    ic_rect(g_icons[AS_ICON_BOLD], 4, 2, 7, 13, K, 1);
    ic_rect(g_icons[AS_ICON_BOLD], 7, 2, 11, 6, K, 0);
    ic_rect(g_icons[AS_ICON_BOLD], 7, 7, 11, 13, K, 0);
    ic_rect(g_icons[AS_ICON_ITALIC], 6, 2, 10, 3, K, 1);
    ic_rect(g_icons[AS_ICON_ITALIC], 7, 4, 8, 11, K, 1);
    ic_rect(g_icons[AS_ICON_ITALIC], 5, 12, 9, 13, K, 1);
    ic_rect(g_icons[AS_ICON_UNDER], 4, 2, 5, 10, K, 1);
    ic_rect(g_icons[AS_ICON_UNDER], 10, 2, 11, 10, K, 1);
    ic_rect(g_icons[AS_ICON_UNDER], 3, 12, 12, 13, K, 1);
    /* ALIGN L/C/R */
    for (int r = 0; r < 4; r++) {
        int y = 3 + r * 3;
        ic_rect(g_icons[AS_ICON_ALIGN_L], 2, y, (r & 1) ? 9 : 13, y + 1, K, 1);
        ic_rect(g_icons[AS_ICON_ALIGN_C], (r & 1) ? 4 : 2, y, (r & 1) ? 11 : 13, y + 1, K, 1);
        ic_rect(g_icons[AS_ICON_ALIGN_R], (r & 1) ? 6 : 2, y, 13, y + 1, K, 1);
    }
    /* GFX / TEXTBOX / CHART */
    ic_rect(g_icons[AS_ICON_GFX], 2, 2, 13, 13, W, 1);
    ic_rect(g_icons[AS_ICON_GFX], 2, 2, 13, 13, K, 0);
    ic_rect(g_icons[AS_ICON_GFX], 4, 8, 11, 12, G, 1);
    ic_rect(g_icons[AS_ICON_GFX], 9, 4, 11, 6, Y, 1);
    ic_rect(g_icons[AS_ICON_TEXTBOX], 2, 3, 13, 12, Y, 1);
    ic_rect(g_icons[AS_ICON_TEXTBOX], 2, 3, 13, 12, B, 0);
    ic_rect(g_icons[AS_ICON_TEXTBOX], 4, 6, 11, 7, K, 1);
    ic_rect(g_icons[AS_ICON_TEXTBOX], 4, 9, 9, 10, K, 1);
    ic_rect(g_icons[AS_ICON_CHART], 2, 2, 13, 13, W, 1);
    ic_rect(g_icons[AS_ICON_CHART], 3, 8, 5, 12, B, 1);
    ic_rect(g_icons[AS_ICON_CHART], 7, 5, 9, 12, G, 1);
    ic_rect(g_icons[AS_ICON_CHART], 11, 3, 12, 12, R, 1);
    /* RECALC / ZOOM */
    ic_rect(g_icons[AS_ICON_RECALC], 3, 3, 12, 12, G, 0);
    ic_rect(g_icons[AS_ICON_RECALC], 6, 6, 9, 9, G, 1);
    ic_rect(g_icons[AS_ICON_ZOOMOUT], 3, 7, 12, 8, K, 1);
    ic_rect(g_icons[AS_ICON_ZOOMIN], 3, 7, 12, 8, K, 1);
    ic_rect(g_icons[AS_ICON_ZOOMIN], 7, 3, 8, 12, K, 1);

    g_icons_built = 1;
}

uint32_t *as_get_toolbar_icon(int icon_id)
{
    if (!g_icons_built) as_build_toolbar_icons();
    if (icon_id < 0 || icon_id >= AS_ICON_COUNT) return g_icons[0];
    return g_icons[icon_id];
}

/* ==================== 32-bit ARGB Drawing Primitives ==================== */

typedef struct Canvas {
    uint32_t *px;
    int       w, h;
    int       cx0, cy0, cx1, cy1;
} Canvas;

static void cv_clip(Canvas *cv, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > cv->w) x1 = cv->w; if (y1 > cv->h) y1 = cv->h;
    cv->cx0 = x0; cv->cy0 = y0; cv->cx1 = x1; cv->cy1 = y1;
}

static void cv_reset_clip(Canvas *cv)
{
    cv->cx0 = 0; cv->cy0 = 0; cv->cx1 = cv->w; cv->cy1 = cv->h;
}

static void cv_blend_px(Canvas *cv, int x, int y, uint32_t fg, uint8_t alpha)
{
    if (x < cv->cx0 || x >= cv->cx1 || y < cv->cy0 || y >= cv->cy1 || alpha == 0) return;
    if (alpha == 255) { cv->px[(size_t)y * cv->w + x] = fg; return; }
    uint32_t bg = cv->px[(size_t)y * cv->w + x];
    uint32_t a = alpha, ia = 255U - a;
    uint32_t r = (((fg >> 16) & 0xFF) * a + ((bg >> 16) & 0xFF) * ia) / 255U;
    uint32_t g = (((fg >> 8)  & 0xFF) * a + ((bg >> 8)  & 0xFF) * ia) / 255U;
    uint32_t b = (( fg        & 0xFF) * a + ( bg        & 0xFF) * ia) / 255U;
    cv->px[(size_t)y * cv->w + x] = 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void cv_fill(Canvas *cv, int x, int y, int w, int h, uint32_t col)
{
    int x0 = x < cv->cx0 ? cv->cx0 : x;
    int y0 = y < cv->cy0 ? cv->cy0 : y;
    int x1 = (x + w) > cv->cx1 ? cv->cx1 : (x + w);
    int y1 = (y + h) > cv->cy1 ? cv->cy1 : (y + h);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *row = cv->px + (size_t)yy * cv->w;
        for (int xx = x0; xx < x1; xx++) row[xx] = col;
    }
}

static void cv_rect(Canvas *cv, int x, int y, int w, int h, uint32_t col)
{
    cv_fill(cv, x, y, w, 1, col);
    cv_fill(cv, x, y + h - 1, w, 1, col);
    cv_fill(cv, x, y, 1, h, col);
    cv_fill(cv, x + w - 1, y, 1, h, col);
}

static void cv_bevel(Canvas *cv, int x, int y, int w, int h, uint32_t bg, int recessed)
{
    uint32_t hi = recessed ? 0xFF606870U : 0xFFFFFFFFU;
    uint32_t lo = recessed ? 0xFFFFFFFFU : 0xFF555D66U;
    cv_fill(cv, x, y, w, h, bg);
    cv_fill(cv, x, y, w, 1, hi);
    cv_fill(cv, x, y, 1, h, hi);
    cv_fill(cv, x, y + h - 1, w, 1, lo);
    cv_fill(cv, x + w - 1, y, 1, h, lo);
}

static void cv_line(Canvas *cv, int x0, int y0, int x1, int y1, uint32_t col)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        cv_blend_px(cv, x0, y0, col, 255);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Built-in crisp 8x8 bitmap text for UI chrome */
static void cv_draw_ui_text(Canvas *cv, int x, int y, const char *s, uint32_t col, int bold)
{
    if (!s) return;
    int cx = x;
    for (; *s; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *glyph = as_font_8x8[ch - 32];
        for (int gy = 0; gy < 8; gy++) {
            uint8_t row = glyph[gy];
            for (int gx = 0; gx < 8; gx++) {
                if (row & (0x80 >> gx)) {
                    cv_blend_px(cv, cx + gx, y + gy, col, 255);
                    if (bold) cv_blend_px(cv, cx + gx + 1, y + gy, col, 255);
                }
            }
        }
        cx += bold ? 8 : 7;
    }
}

/* Sub-pixel Xiaolin Wu anti-aliased line drawer */
static void cv_line_aa(Canvas *cv, double x0, double y0, double x1, double y1, uint32_t col)
{
    int steep = fabs(y1 - y0) > fabs(x1 - x0);
    if (steep) { double t = x0; x0 = y0; y0 = t; t = x1; x1 = y1; y1 = t; }
    if (x0 > x1) { double t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    double dx = x1 - x0, dy = y1 - y0;
    double grad = (dx > 1e-6) ? (dy / dx) : 0.0;
    int ix0 = (int)floor(x0 + 0.5), ix1 = (int)floor(x1 + 0.5);
    double intery = y0 + grad * (ix0 - x0);
    for (int x = ix0; x <= ix1; x++) {
        int iy = (int)floor(intery);
        double f = intery - (double)iy;
        uint8_t a0 = (uint8_t)((1.0 - f) * 255.0);
        uint8_t a1 = (uint8_t)(f * 255.0);
        if (steep) {
            cv_blend_px(cv, iy,     x, col, a0);
            cv_blend_px(cv, iy + 1, x, col, a1);
        } else {
            cv_blend_px(cv, x, iy,     col, a0);
            cv_blend_px(cv, x, iy + 1, col, a1);
        }
        intery += grad;
    }
}

/* Built-in 8x8 glyph for Latin-1 Pound Sterling (0xA3) */
static const uint8_t g_glyph_pound[8] = {
    0x1C, 0x36, 0x30, 0x7C, 0x30, 0x30, 0x7E, 0x00
};

/* Unified font text renderer (Workbench / TTF / OTF / Intellifont / Bitmap fallback) */
static void cv_draw_styled_text(Canvas *cv, int x, int y, int font_id, int pt_size,
                                uint8_t flags, int zoom_pct, const char *s, uint32_t col)
{
    if (!s || !*s) return;
    int px_h = (pt_size * zoom_pct) / 100;
    if (px_h < 6) px_h = 6;
    AsFontInfo fi;
    int has_fi = as_fonts_get_info(font_id, &fi);
    int use_engine = (has_fi && fi.kind != AS_FONTTYPE_BITMAP);
    int cx = x;
    int baseline = y + (px_h * 4) / 5;
    if (use_engine && fi.upem > 0 && fi.ascender > 0) {
        int asc_px = (int)(((int64_t)fi.ascender * px_h + fi.upem / 2) / fi.upem);
        if (asc_px >= (px_h / 2) && asc_px <= px_h) baseline = y + asc_px;
    }

    const char *p = s;
    uint32_t prev_cp = 0;
    while (*p) {
        uint32_t cp = as_utf8_next(&p);
        if (use_engine) {
            AsGlyphBitmap gb;
            if (prev_cp) cx += as_fonts_kerning(font_id, pt_size, prev_cp, cp, zoom_pct);
            if (as_fonts_render_glyph_cp(font_id, pt_size, flags, cp, zoom_pct, &gb)) {
                if (gb.alpha && gb.width > 0 && gb.height > 0) {
                    int gx0 = cx + gb.left;
                    int gy0 = baseline - gb.top;
                    for (int gy = 0; gy < gb.height; gy++) {
                        for (int gx = 0; gx < gb.width; gx++) {
                            uint8_t a = gb.alpha[gy * gb.width + gx];
                            if (a) cv_blend_px(cv, gx0 + gx, gy0 + gy, col, a);
                        }
                    }
                }
                cx += gb.advance_x;
                prev_cp = cp;
                continue;
            }
        }
        /* Fractional-height scaled bitmap fallback with proper £ glyph */
        const uint8_t *glyph = (cp == 0xA3) ? g_glyph_pound :
                               ((cp >= 32 && cp <= 126) ? as_font_8x8[cp - 32] : as_font_8x8['?' - 32]);
        int gh = (px_h >= 10) ? px_h : 8;
        int gw = (gh * 7) / 8;
        if (gw < 6) gw = 6;
        int ty = y + (px_h - gh) / 2;
        for (int dy = 0; dy < gh; dy++) {
            int gy = (dy * 8) / gh;
            uint8_t row = glyph[gy];
            int ital = (flags & AS_STYLE_ITALIC) ? ((gh - 1 - dy) / 5) : 0;
            for (int dx = 0; dx < gw; dx++) {
                int gx = (dx * 8) / gw;
                if (row & (0x80 >> gx)) {
                    cv_blend_px(cv, cx + dx + ital, ty + dy, col, 255);
                    if (flags & AS_STYLE_BOLD)
                        cv_blend_px(cv, cx + dx + ital + 1, ty + dy, col, 255);
                }
            }
        }
        cx += gw + ((flags & AS_STYLE_BOLD) ? 1 : 0);
        prev_cp = cp;
    }
    if (flags & AS_STYLE_UNDERLINE) {
        cv_fill(cv, x, baseline + 2, cx - x, 1, col);
    }
}

/* Pure-integer adaptive image scaler: area-averaging box filter for >2x downscale, 16.8 bilinear otherwise */
static void cv_blit_scaled(Canvas *cv, const uint32_t *src, int sw, int sh, int dx, int dy, int dw, int dh)
{
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;
    if (dw == sw && dh == sh) {
        for (int y = 0; y < dh; y++) {
            int yy = dy + y;
            if (yy < cv->cy0 || yy >= cv->cy1) continue;
            for (int x = 0; x < dw; x++) {
                int xx = dx + x;
                if (xx < cv->cx0 || xx >= cv->cx1) continue;
                uint32_t px = src[(size_t)y * sw + x];
                uint8_t a = (uint8_t)(px >> 24);
                if (a > 0) cv_blend_px(cv, xx, yy, px, a);
            }
        }
        return;
    }

    /* Area-averaging box filter when downscaling by more than 2x on either axis */
    if (dw * 2 < sw || dh * 2 < sh) {
        for (int y = 0; y < dh; y++) {
            int yy = dy + y;
            if (yy < cv->cy0 || yy >= cv->cy1) continue;
            int sy0 = (y * sh) / dh;
            int sy1 = ((y + 1) * sh) / dh;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            if (sy1 > sh) sy1 = sh;
            for (int x = 0; x < dw; x++) {
                int xx = dx + x;
                if (xx < cv->cx0 || xx >= cv->cx1) continue;
                int sx0 = (x * sw) / dw;
                int sx1 = ((x + 1) * sw) / dw;
                if (sx1 <= sx0) sx1 = sx0 + 1;
                if (sx1 > sw) sx1 = sw;
                uint32_t sa = 0, sr = 0, sg = 0, sb = 0, cnt = 0;
                for (int sy = sy0; sy < sy1; sy++) {
                    const uint32_t *row = src + (size_t)sy * sw;
                    for (int sx = sx0; sx < sx1; sx++) {
                        uint32_t p = row[sx];
                        sa += (p >> 24) & 0xFF;
                        sr += (p >> 16) & 0xFF;
                        sg += (p >> 8)  & 0xFF;
                        sb +=  p        & 0xFF;
                        cnt++;
                    }
                }
                if (cnt == 0) continue;
                uint32_t a = sa / cnt;
                if (a == 0) continue;
                uint32_t out = 0xFF000000U | ((sr / cnt) << 16) | ((sg / cnt) << 8) | (sb / cnt);
                cv_blend_px(cv, xx, yy, out, (uint8_t)a);
            }
        }
        return;
    }

    int32_t step_x = (sw > 1 && dw > 1) ? (((sw - 1) << 8) / (dw - 1)) : 0;
    int32_t step_y = (sh > 1 && dh > 1) ? (((sh - 1) << 8) / (dh - 1)) : 0;

    for (int y = 0; y < dh; y++) {
        int yy = dy + y;
        if (yy < cv->cy0 || yy >= cv->cy1) continue;
        int32_t fy = y * step_y;
        int sy0 = fy >> 8;
        int sy1 = (sy0 + 1 < sh) ? sy0 + 1 : sy0;
        uint32_t wy1 = (uint32_t)(fy & 255);
        uint32_t wy0 = 256U - wy1;
        const uint32_t *r0 = src + (size_t)sy0 * sw;
        const uint32_t *r1 = src + (size_t)sy1 * sw;

        for (int x = 0; x < dw; x++) {
            int xx = dx + x;
            if (xx < cv->cx0 || xx >= cv->cx1) continue;
            int32_t fx = x * step_x;
            int sx0 = fx >> 8;
            int sx1 = (sx0 + 1 < sw) ? sx0 + 1 : sx0;
            uint32_t wx1 = (uint32_t)(fx & 255);
            uint32_t wx0 = 256U - wx1;

            uint32_t c00 = r0[sx0], c10 = r0[sx1], c01 = r1[sx0], c11 = r1[sx1];
            uint32_t w00 = (wx0 * wy0) >> 8, w10 = (wx1 * wy0) >> 8;
            uint32_t w01 = (wx0 * wy1) >> 8, w11 = (wx1 * wy1) >> 8;

            uint32_t a = (((c00 >> 24) & 0xFF) * w00 + ((c10 >> 24) & 0xFF) * w10 +
                          ((c01 >> 24) & 0xFF) * w01 + ((c11 >> 24) & 0xFF) * w11) >> 8;
            if (a == 0) continue;
            uint32_t r = (((c00 >> 16) & 0xFF) * w00 + ((c10 >> 16) & 0xFF) * w10 +
                          ((c01 >> 16) & 0xFF) * w01 + ((c11 >> 16) & 0xFF) * w11) >> 8;
            uint32_t g = (((c00 >> 8)  & 0xFF) * w00 + ((c10 >> 8)  & 0xFF) * w10 +
                          ((c01 >> 8)  & 0xFF) * w01 + ((c11 >> 8)  & 0xFF) * w11) >> 8;
            uint32_t b = (( c00        & 0xFF) * w00 + ( c10        & 0xFF) * w10 +
                          ( c01        & 0xFF) * w01 + ( c11        & 0xFF) * w11) >> 8;
            uint32_t out = 0xFF000000U | ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (b & 0xFF);
            cv_blend_px(cv, xx, yy, out, (uint8_t)a);
        }
    }
}

int as_app_screen_scale(const AsApp *app)
{
    if (!app) return 100;
    if (app->ui_scale_pct > 0) {
        int s = app->ui_scale_pct;
        if (s < 75) s = 75;
        if (s > 200) s = 200;
        return s;
    }
    /* Auto screen scaling based on physical resolution & DPI */
    if (app->win_w >= 2200) return 200;
    if (app->win_w >= 1600 || app->dpi_x >= 144) return 150;
    if (app->win_w >= 1200 || app->dpi_x >= 120) return 125;
    if (app->win_h > 0 && app->win_h <= 280) return 75; /* Compact fit for 640x256 HIRES */
    return 100;
}

void as_app_logical_size(const AsApp *app, int *lw, int *lh)
{
    int pw = (app && app->win_w > 0) ? app->win_w : 800;
    int ph = (app && app->win_h > 0) ? app->win_h : 600;
    int uis = as_app_screen_scale(app);
    int w = (uis == 100) ? pw : ((pw * 100 + uis / 2) / uis);
    int h = (uis == 100) ? ph : ((ph * 100 + uis / 2) / uis);
    if (w < 320) w = 320;
    if (h < 200) h = 200;
    if (lw) *lw = w;
    if (lh) *lh = h;
}

void as_app_effective_scale(const AsApp *app, int *sx_pct, int *sy_pct)
{
    int z = app ? app->zoom_pct : 100;
    int dx = (app && app->dpi_x >= 36) ? app->dpi_x : 96;
    int dy = (app && app->dpi_y >= 36) ? app->dpi_y : 96;

    if (app && app->wb && app->fit_mode != 0) {
        const AsSheet *sh = as_wb_active(app->wb);
        if (sh) {
            int lw = 800, lh = 600;
            as_app_logical_size(app, &lw, &lh);
            int tb_y, tb_h, fb_y, fb_h, grid_y, grid_h, tab_y, status_y;
            as_ui_layout_metrics(app, &tb_y, &tb_h, &fb_y, &fb_h, &grid_y, &grid_h, &tab_y, &status_y);
            int avail_w = lw - 50;
            int avail_h = grid_h - 24;
            uint32_t mc = sh->cell_count ? sh->max_col : 5;
            uint32_t mr = sh->cell_count ? sh->max_row : 12;
            int tot_w = 0, tot_h = 0;
            for (uint32_t c = 0; c <= mc && c < 40; c++) tot_w += as_sheet_col_width(sh, c);
            for (uint32_t r = 0; r <= mr && r < 100; r++) tot_h += as_sheet_row_height(sh, r);
            if (tot_w > 0 && avail_w > 40) {
                int zw = (avail_w * 100) / tot_w;
                if (app->fit_mode == 2 && tot_h > 0 && avail_h > 40) {
                    int zh = (avail_h * 100) / tot_h;
                    if (zh < zw) zw = zh;
                }
                z = zw;
            }
        }
    }
    if (z < 25) z = 25;
    if (z > 400) z = 400;

    int ex = (z * dx) / 96;
    int ey = (z * dy) / 96;
    if (ex < 25) ex = 25;
    if (ex > 600) ex = 600;
    if (ey < 25) ey = 25;
    if (ey > 600) ey = 600;
    if (sx_pct) *sx_pct = ex;
    if (sy_pct) *sy_pct = ey;
}

/* ==================== Layout Metrics ==================== */

void as_ui_layout_metrics(const AsApp *app, int *tb_y, int *tb_h, int *fb_y, int *fb_h,
                          int *grid_y, int *grid_h, int *tab_y, int *status_y)
{
    int lw = 800, lh = 600;
    as_app_logical_size(app, &lw, &lh);
    (void)lw;
    int top = app->native_tb_height;
    int t_h = 0;
    if (app->toolbars_visible) {
        /* Tab strip (20px) + active toolbar row (30px) in tabbed mode; or 3 stacked rows */
        t_h = app->tabbed_toolbars ? 50 : 88;
    }
    int f_y = top + t_h;
    int f_h = 26;
    int g_y = f_y + f_h;
    int st_h = 22;
    int sh_tab_h = 22;
    int g_h = lh - g_y - st_h - sh_tab_h;
    if (g_h < 40) g_h = 40;

    if (tb_y) *tb_y = top;
    if (tb_h) *tb_h = t_h;
    if (fb_y) *fb_y = f_y;
    if (fb_h) *fb_h = f_h;
    if (grid_y) *grid_y = g_y;
    if (grid_h) *grid_h = g_h;
    if (tab_y) *tab_y = g_y + g_h;
    if (status_y) *status_y = lh - st_h;
}

/* ==================== Tabbed Top Toolbars ==================== */

typedef struct TbBtnDef {
    int         cmd;
    int         icon;
    const char *label;
    int         w;
} TbBtnDef;

static const TbBtnDef g_tab_home_btns[] = {
    { AS_CMD_NEW,             AS_ICON_NEW,       "New",   48 },
    { AS_CMD_OPEN,            AS_ICON_OPEN,      "Open",  52 },
    { AS_CMD_SAVE,            AS_ICON_SAVE,      "Save",  52 },
    { AS_CMD_EXPORT_PDF_SHEET,AS_ICON_PDF,       "PDF",   46 },
    { AS_CMD_CUT,             AS_ICON_CUT,       "Cut",   46 },
    { AS_CMD_COPY,            AS_ICON_COPY,      "Copy",  52 },
    { AS_CMD_PASTE,           AS_ICON_PASTE,     "Paste", 56 },
    { AS_CMD_UNDO,            AS_ICON_UNDO,      "Undo",  52 },
    { AS_CMD_REDO,            AS_ICON_REDO,      "Redo",  52 },
    { AS_CMD_AUTOSUM,         AS_ICON_SUM,       "Sum",   48 },
    { AS_CMD_SORT_ASC,        AS_ICON_SORT_ASC,  "A-Z",   46 },
    { AS_CMD_SORT_DESC,       AS_ICON_SORT_DESC, "Z-A",   46 },
    { AS_CMD_FIND,            AS_ICON_FIND,      "Find",  50 },
    { AS_CMD_ZOOM_OUT,        AS_ICON_ZOOMOUT,   "-",     26 },
    { AS_CMD_ZOOM_IN,         AS_ICON_ZOOMIN,    "+",     26 },
    { 0, 0, NULL, 0 }
};

static const TbBtnDef g_tab_fmt_btns[] = {
    { AS_CMD_FONT_PICKER,   -1,              "Font...", 62 },
    { AS_CMD_FONT_SIZE_DN,  -1,              "A-",      28 },
    { AS_CMD_FONT_SIZE_UP,  -1,              "A+",      28 },
    { AS_CMD_STYLE_BOLD,    AS_ICON_BOLD,    "B",       32 },
    { AS_CMD_STYLE_ITALIC,  AS_ICON_ITALIC,  "I",       32 },
    { AS_CMD_STYLE_UNDER,   AS_ICON_UNDER,   "U",       32 },
    { AS_CMD_ALIGN_LEFT,    AS_ICON_ALIGN_L, "L",       28 },
    { AS_CMD_ALIGN_CENTER,  AS_ICON_ALIGN_C, "C",       28 },
    { AS_CMD_ALIGN_RIGHT,   AS_ICON_ALIGN_R, "R",       28 },
    { AS_CMD_NFMT_CURRENCY, -1,              "Cur",     38 },
    { AS_CMD_NFMT_PERCENT,  -1,              "%",       26 },
    { AS_CMD_NFMT_COMMA,    -1,              "0,0",     34 },
    { AS_CMD_NFMT_FIXED,    -1,              ".00",     34 },
    { AS_CMD_BORDER_ALL,    -1,              "Box",     38 },
    { AS_CMD_BG_CYCLE,      -1,              "Fill",    42 },
    { AS_CMD_FG_CYCLE,      -1,              "Ink",     38 },
    { 0, 0, NULL, 0 }
};

static const TbBtnDef g_tab_ins_btns[] = {
    { AS_CMD_ROW_INSERT,     -1,              "+Row",     48 },
    { AS_CMD_ROW_DELETE,     -1,              "-Row",     48 },
    { AS_CMD_COL_INSERT,     -1,              "+Col",     48 },
    { AS_CMD_COL_DELETE,     -1,              "-Col",     48 },
    { AS_CMD_INS_IMAGE,      AS_ICON_GFX,     "Image",    64 },
    { AS_CMD_INS_TEXTBLOCK,  AS_ICON_TEXTBOX, "TextBox",  74 },
    { AS_CMD_INS_CHART_BAR,  AS_ICON_CHART,   "Bar",      48 },
    { AS_CMD_INS_CHART_LINE, AS_ICON_CHART,   "Line",     52 },
    { AS_CMD_INS_CHART_PIE,  AS_ICON_CHART,   "Pie",      48 },
    { AS_CMD_OBJ_FRONT,      -1,              "Front",    48 },
    { AS_CMD_OBJ_BACK,       -1,              "Back",     44 },
    { AS_CMD_OBJ_DELETE,     -1,              "DelObj",   54 },
    { 0, 0, NULL, 0 }
};

static const TbBtnDef g_tab_data_btns[] = {
    { AS_CMD_RECALC,          AS_ICON_RECALC, "Recalc",   68 },
    { AS_CMD_TOGGLE_AUTOCALC, -1,             "Auto",     44 },
    { AS_CMD_TOGGLE_GRID,     -1,             "Grid",     44 },
    { AS_CMD_TOGGLE_FORMULAS, -1,             "fxView",   54 },
    { AS_CMD_FREEZE_PANES,    -1,             "Freeze",   56 },
    { AS_CMD_SAVE_XLSX,       -1,             "Excel",    50 },
    { AS_CMD_SAVE_WK1,        -1,             "1-2-3",    50 },
    { AS_CMD_SAVE_CSV,        -1,             "CSV",      40 },
    { AS_CMD_EXPORT_PDF_SEL,  AS_ICON_PDF,    "PDFSel",   64 },
    { AS_CMD_DT_IMPORT_GFX,   -1,             "DT:Img",   56 },
    { AS_CMD_DT_EXPORT_ILBM,  -1,             "DT:Out",   56 },
    { 0, 0, NULL, 0 }
};

static const TbBtnDef *get_tab_btns(int tab)
{
    switch (tab) {
        case AS_TAB_FORMAT: return g_tab_fmt_btns;
        case AS_TAB_INSERT: return g_tab_ins_btns;
        case AS_TAB_DATA:   return g_tab_data_btns;
        default:            return g_tab_home_btns;
    }
}

typedef struct AsTipRect { int x, y, w, h, cmd; const char *lbl; } AsTipRect;
static AsTipRect g_as_tips[64];
static int g_as_tip_cnt = 0;
static int g_as_hover_x = -1, g_as_hover_y = -1;

int as_set_hover_pos(int mx, int my)
{
    static int last_idx = -1;
    g_as_hover_x = mx;
    g_as_hover_y = my;
    int idx = -1;
    for (int i = g_as_tip_cnt - 1; i >= 0; i--) {
        if (mx >= g_as_tips[i].x && mx < g_as_tips[i].x + g_as_tips[i].w &&
            my >= g_as_tips[i].y && my < g_as_tips[i].y + g_as_tips[i].h) {
            idx = i; break;
        }
    }
    if (idx != last_idx) { last_idx = idx; return 1; }
    return 0;
}

static void as_record_tip(int x, int y, int w, int h, int cmd, const char *lbl)
{
    if (g_as_tip_cnt >= 64 || !lbl || !lbl[0]) return;
    g_as_tips[g_as_tip_cnt].x = x;
    g_as_tips[g_as_tip_cnt].y = y;
    g_as_tips[g_as_tip_cnt].w = w;
    g_as_tips[g_as_tip_cnt].h = h;
    g_as_tips[g_as_tip_cnt].cmd = cmd;
    g_as_tips[g_as_tip_cnt].lbl = lbl;
    g_as_tip_cnt++;
}

static void draw_toolbar_row(Canvas *cv, const TbBtnDef *btns, int y)
{
    cv_fill(cv, 0, y, cv->w, 30, 0xFFBCC4CCU);
    cv_fill(cv, 0, y + 29, cv->w, 1, 0xFF606870U);
    int x = 4;
    for (int i = 0; btns[i].cmd != 0; i++) {
        int bw = btns[i].w;
        if (x + bw > cv->w - 4) break;
        cv_bevel(cv, x, y + 3, bw, 24, 0xFFD2D8DFU, 0);
        as_record_tip(x, y + 3, bw, 24, btns[i].cmd, btns[i].label ? btns[i].label : "Action");
        if (btns[i].icon >= 0) {
            cv_blit_scaled(cv, as_get_toolbar_icon(btns[i].icon), AS_ICON_DIM, AS_ICON_DIM,
                           x + 4, y + 7, 16, 16);
            if (btns[i].label && bw > 34) {
                cv_draw_ui_text(cv, x + 22, y + 11, btns[i].label, 0xFF101820U, 0);
            }
        } else if (btns[i].label) {
            cv_draw_ui_text(cv, x + 6, y + 11, btns[i].label, 0xFF101820U, 0);
        }
        x += bw + 3;
    }
}

static void draw_toolbars(Canvas *cv, const AsApp *app, int tb_y)
{
    g_as_tip_cnt = 0;
    if (!app->toolbars_visible) return;
    if (app->tabbed_toolbars) {
        /* Tab strip across the top */
        static const char *tab_names[AS_TAB_COUNT] = { "Home", "Format", "Insert", "Data" };
        cv_fill(cv, 0, tb_y, cv->w, 20, 0xFF8C96A0U);
        int tx = 6;
        for (int t = 0; t < AS_TAB_COUNT; t++) {
            int active = (app->active_tab == t);
            int tw = 74;
            cv_bevel(cv, tx, tb_y + (active ? 1 : 3), tw, active ? 19 : 17,
                     active ? 0xFFBCC4CCU : 0xFFA2AAB4U, 0);
            if (active) cv_fill(cv, tx + 1, tb_y + 19, tw - 2, 2, 0xFFBCC4CCU);
            cv_draw_ui_text(cv, tx + 12, tb_y + 7, tab_names[t],
                            active ? 0xFF0A2458U : 0xFF202830U, active);
            as_record_tip(tx, tb_y + 1, tw, 19, -10 - t, tab_names[t]);
            tx += tw + 3;
        }
        /* Stack toggle button on right */
        cv_bevel(cv, cv->w - 64, tb_y + 2, 58, 16, 0xFFC8D0D8U, 0);
        cv_draw_ui_text(cv, cv->w - 56, tb_y + 6, "Stack", 0xFF101820U, 0);
        as_record_tip(cv->w - 64, tb_y + 2, 58, 16, -1, "Show All Toolbars Stacked");

        draw_toolbar_row(cv, get_tab_btns(app->active_tab), tb_y + 20);
    } else {
        draw_toolbar_row(cv, g_tab_home_btns, tb_y);
        draw_toolbar_row(cv, g_tab_fmt_btns,  tb_y + 29);
        draw_toolbar_row(cv, g_tab_ins_btns,  tb_y + 58);
        cv_bevel(cv, cv->w - 64, tb_y + 4, 58, 22, 0xFFC8D0D8U, 0);
        cv_draw_ui_text(cv, cv->w - 52, tb_y + 11, "Tabs", 0xFF101820U, 1);
        as_record_tip(cv->w - 64, tb_y + 4, 58, 22, -2, "Switch Back to Tabbed Toolbars");
    }
}

/* ==================== Chart Rendering ==================== */

static void draw_chart(Canvas *cv, const AsWorkbook *wb, const AsSheet *sh, const AsObject *o,
                       int ox, int oy, int ow, int oh)
{
    cv_bevel(cv, ox, oy, ow, oh, 0xFFF8FAFCU, 0);
    cv_rect(cv, ox, oy, ow, oh, 0xFF335588U);
    cv_draw_ui_text(cv, ox + 8, oy + 6, o->chart_title, 0xFF102850U, 1);

    double vals[32];
    int nv = 0;
    double vmax = 1.0, vmin = 0.0;
    for (uint32_t r = o->r0; r <= o->r1 && nv < 32; r++) {
        for (uint32_t c = o->c0; c <= o->c1 && nv < 32; c++) {
            const AsCell *cl = as_sheet_get(sh, c, r);
            if (cl && (cl->type == AS_CELL_NUMBER || (cl->type == AS_CELL_FORMULA && !cl->is_str_res))) {
                vals[nv] = cl->num_val;
                if (vals[nv] > vmax) vmax = vals[nv];
                if (vals[nv] < vmin) vmin = vals[nv];
                nv++;
            }
        }
    }
    (void)wb;
    if (nv == 0) {
        cv_draw_ui_text(cv, ox + 12, oy + oh / 2, "(No numeric data)", 0xFF707880U, 0);
        return;
    }

    static const uint32_t pal[6] = {
        0xFF2B6CB0U, 0xFF2F855AU, 0xFFC53030U, 0xFFD69E2EU, 0xFF805AD5U, 0xFF319795U
    };
    int px0 = ox + 14, py0 = oy + 22, pw = ow - 28, ph = oh - 34;
    if (pw < 20 || ph < 20) return;

    if (o->chart_kind == AS_CHART_PIE) {
        double sum = 0.0;
        for (int i = 0; i < nv; i++) if (vals[i] > 0) sum += vals[i];
        if (sum <= 0.0) return;
        int cx = px0 + pw / 2, cy = py0 + ph / 2;
        int rad = (pw < ph ? pw : ph) / 2 - 4;
        if (rad < 10) rad = 10;
        for (int dy = -rad - 1; dy <= rad + 1; dy++) {
            for (int dx = -rad - 1; dx <= rad + 1; dx++) {
                double dist = sqrt((double)(dx * dx + dy * dy));
                if (dist <= (double)rad + 0.5) {
                    double cov = (double)rad + 0.5 - dist;
                    if (cov > 1.0) cov = 1.0;
                    double ang = atan2((double)dy, (double)dx);
                    if (ang < 0) ang += 6.28318530718;
                    double frac = ang / 6.28318530718;
                    double acc = 0.0;
                    int seg = 0;
                    for (int i = 0; i < nv; i++) {
                        acc += (vals[i] > 0 ? vals[i] : 0) / sum;
                        if (frac <= acc) { seg = i; break; }
                    }
                    cv_blend_px(cv, cx + dx, cy + dy, pal[seg % 6], (uint8_t)(cov * 255.0));
                }
            }
        }
    } else if (o->chart_kind == AS_CHART_LINE) {
        for (int g = 1; g <= 3; g++) {
            int gy = py0 + (ph * g) / 4;
            cv_fill(cv, px0, gy, pw, 1, 0xFFE2E8F0U);
        }
        cv_line(cv, px0, py0 + ph, px0 + pw, py0 + ph, 0xFF404850U);
        cv_line(cv, px0, py0, px0, py0 + ph, 0xFF404850U);
        double span = (vmax - vmin > 1e-9) ? (vmax - vmin) : 1.0;
        double prev_x = 0, prev_y = 0;
        for (int i = 0; i < nv; i++) {
            double x = (double)px0 + (nv > 1 ? ((double)i * pw) / (nv - 1) : pw * 0.5);
            double y = (double)(py0 + ph) - (((vals[i] - vmin) / span) * (ph - 4));
            if (i > 0) {
                cv_line_aa(cv, prev_x, prev_y, x, y, 0xFF2B6CB0U);
                cv_line_aa(cv, prev_x, prev_y + 1.0, x, y + 1.0, 0xFF2B6CB0U);
            }
            cv_fill(cv, (int)x - 2, (int)y - 2, 5, 5, 0xFFC53030U);
            prev_x = x; prev_y = y;
        }
    } else {
        /* BAR chart with subtle horizontal gridlines & 3D highlight edge */
        for (int g = 1; g <= 3; g++) {
            int gy = py0 + (ph * g) / 4;
            cv_fill(cv, px0, gy, pw, 1, 0xFFE2E8F0U);
        }
        cv_line(cv, px0, py0 + ph, px0 + pw, py0 + ph, 0xFF404850U);
        int bw = pw / nv;
        if (bw < 6) bw = 6;
        for (int i = 0; i < nv; i++) {
            double v = vals[i] > 0 ? vals[i] : 0;
            int bh = (int)((v / vmax) * (ph - 6));
            int bx = px0 + i * bw + 4;
            int by = py0 + ph - bh;
            int rw = bw - 8;
            if (rw < 3) rw = 3;
            cv_fill(cv, bx, by, rw, bh, pal[i % 6]);
            cv_fill(cv, bx + 1, by + 1, 2, bh > 2 ? bh - 2 : 0, 0x60FFFFFFU);
            cv_rect(cv, bx, by, rw, bh, 0xFF202830U);
        }
    }
}

/* ==================== Main WYSIWYG Frame Render ==================== */

void as_render(AsApp *app)
{
    if (!app || !app->wb) return;
    if (app->fb_w != app->win_w || app->fb_h != app->win_h || !app->fb) {
        free(app->fb);
        app->fb_w = app->win_w;
        app->fb_h = app->win_h;
        app->fb = (uint32_t *)calloc((size_t)app->fb_w * (size_t)app->fb_h, sizeof(uint32_t));
        if (!app->fb) return;
    }

    int uis = as_app_screen_scale(app);
    int lw = app->fb_w, lh = app->fb_h;
    int use_scale_fb = (uis != 100);
    if (use_scale_fb) {
        as_app_logical_size(app, &lw, &lh);
        if (app->scale_w != lw || app->scale_h != lh || !app->scale_fb) {
            free(app->scale_fb);
            app->scale_w = lw;
            app->scale_h = lh;
            app->scale_fb = (uint32_t *)calloc((size_t)lw * (size_t)lh, sizeof(uint32_t));
            if (!app->scale_fb) {
                use_scale_fb = 0;
                lw = app->fb_w; lh = app->fb_h;
            }
        }
    }

    Canvas cv = { use_scale_fb ? app->scale_fb : app->fb, lw, lh, 0, 0, lw, lh };
    cv_fill(&cv, 0, 0, cv.w, cv.h, 0xFFB0B8C0U);

    int tb_y, tb_h, fb_y, fb_h, grid_y, grid_h, tab_y, status_y;
    as_ui_layout_metrics(app, &tb_y, &tb_h, &fb_y, &fb_h, &grid_y, &grid_h, &tab_y, &status_y);

    AsSheet *sh = as_wb_active(app->wb);
    if (!sh) return;

    /* 1. Tabbed Toolbars across the top */
    draw_toolbars(&cv, app, tb_y);

    /* 2. Formula Bar */
    cv_fill(&cv, 0, fb_y, cv.w, fb_h, 0xFFC6CCD4U);
    cv_fill(&cv, 0, fb_y + fb_h - 1, cv.w, 1, 0xFF606870U);
    /* Active Cell Address Box */
    cv_bevel(&cv, 4, fb_y + 3, 76, 20, 0xFFFFFFFFU, 1);
    {
        char cname[16], addr[40];
        as_col_to_name(sh->cur_col, cname, sizeof(cname));
        snprintf(addr, sizeof(addr), "%s%u", cname, (unsigned)(sh->cur_row + 1));
        cv_draw_ui_text(&cv, 10, fb_y + 9, addr, 0xFF0A2458U, 1);
    }
    /* fx / X / OK buttons */
    cv_bevel(&cv, 84, fb_y + 3, 24, 20, 0xFFD4DAE2U, 0);
    cv_draw_ui_text(&cv, 89, fb_y + 9, "fx", 0xFF104080U, 1);
    /* Formula input field */
    cv_bevel(&cv, 112, fb_y + 3, cv.w - 118, 20, 0xFFFFFFFFU, 1);
    cv_clip(&cv, 115, fb_y + 4, cv.w - 10, fb_y + 22);
    if (app->editing_cell && app->edit_buf) {
        if (app->edit_sel_anchor >= 0 && (size_t)app->edit_sel_anchor != app->edit_cursor) {
            size_t s0 = (size_t)app->edit_sel_anchor < app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
            size_t s1 = (size_t)app->edit_sel_anchor > app->edit_cursor ? (size_t)app->edit_sel_anchor : app->edit_cursor;
            int sx0 = 118 + (int)s0 * 7;
            int sx1 = 118 + (int)s1 * 7;
            cv_fill(&cv, sx0, fb_y + 5, sx1 - sx0, 16, 0xFF3377DDU);
        }
        cv_draw_ui_text(&cv, 118, fb_y + 9, app->edit_buf, 0xFF101820U, 0);
        int caret_x = 118 + (int)app->edit_cursor * 7;
        cv_fill(&cv, caret_x, fb_y + 6, 2, 14, 0xFF2050B0U);
    } else {
        AsCell *ac = as_sheet_get(sh, sh->cur_col, sh->cur_row);
        if (ac && ac->raw) cv_draw_ui_text(&cv, 118, fb_y + 9, ac->raw, 0xFF101820U, 0);
    }
    cv_reset_clip(&cv);

    /* 3. Spreadsheet Grid (DPI + Zoom + Fit-aware) */
    int sx_pct = 100, sy_pct = 100;
    as_app_effective_scale(app, &sx_pct, &sy_pct);
    int font_scale = (sx_pct < sy_pct) ? sx_pct : sy_pct;

    const int row_hdr_w = 46;
    const int col_hdr_h = 20;
    uint32_t sel_c0, sel_r0, sel_c1, sel_r1;
    as_sheet_selection_norm(sh, &sel_c0, &sel_r0, &sel_c1, &sel_r1);

    cv_clip(&cv, 0, grid_y, cv.w, grid_y + grid_h);
    cv_fill(&cv, 0, grid_y, cv.w, grid_h, 0xFFFFFFFFU);

    /* Corner box */
    cv_bevel(&cv, 0, grid_y, row_hdr_w, col_hdr_h, 0xFFC2C8D0U, 0);

    /* Column headers */
    int x = row_hdr_w;
    for (uint32_t c = sh->scroll_col; c < AS_MAX_COLS && x < cv.w; c++) {
        int cw = (as_sheet_col_width(sh, c) * sx_pct) / 100;
        if (cw < 16) cw = 16;
        int in_sel = (c >= sel_c0 && c <= sel_c1);
        cv_bevel(&cv, x, grid_y, cw, col_hdr_h, in_sel ? 0xFFAEC6E8U : 0xFFC8CED6U, 0);
        char cname[16];
        as_col_to_name(c, cname, sizeof(cname));
        int tw = (int)strlen(cname) * 7;
        cv_draw_ui_text(&cv, x + (cw - tw) / 2, grid_y + 6, cname, 0xFF101820U, in_sel);
        x += cw;
    }

    /* Pass 1: Row headers, backgrounds, gridlines, borders */
    int y = grid_y + col_hdr_h;
    for (uint32_t r = sh->scroll_row; r < AS_MAX_ROWS && y < grid_y + grid_h; r++) {
        int rh = (as_sheet_row_height(sh, r) * sy_pct) / 100;
        if (rh < 14) rh = 14;
        int r_sel = (r >= sel_r0 && r <= sel_r1);
        cv_bevel(&cv, 0, y, row_hdr_w, rh, r_sel ? 0xFFAEC6E8U : 0xFFC8CED6U, 0);
        char rnum[16];
        snprintf(rnum, sizeof(rnum), "%u", (unsigned)(r + 1));
        cv_draw_ui_text(&cv, 6, y + (rh - 8) / 2, rnum, 0xFF101820U, r_sel);

        int cx = row_hdr_w;
        for (uint32_t c = sh->scroll_col; c < AS_MAX_COLS && cx < cv.w; c++) {
            int cw = (as_sheet_col_width(sh, c) * sx_pct) / 100;
            if (cw < 16) cw = 16;
            const AsCell *cell = as_sheet_get(sh, c, r);
            int is_sel = (c >= sel_c0 && c <= sel_c1 && r >= sel_r0 && r <= sel_r1);
            int is_cur = (c == sh->cur_col && r == sh->cur_row);

            uint32_t bg = 0xFFFFFFFFU;
            if (cell && (cell->style.bg_argb >> 24) > 0) bg = cell->style.bg_argb;
            if (is_sel && !is_cur) bg = 0xFFDCEBFFU;
            cv_fill(&cv, cx, y, cw, rh, bg);

            if (app->wb->show_grid) {
                cv_fill(&cv, cx + cw - 1, y, 1, rh, 0xFFD4DAE0U);
                cv_fill(&cv, cx, y + rh - 1, cw, 1, 0xFFD4DAE0U);
            }
            if (cell && cell->style.border) {
                if (cell->style.border & AS_BORDER_TOP)    cv_fill(&cv, cx, y, cw, 1, 0xFF202830U);
                if (cell->style.border & AS_BORDER_BOTTOM) cv_fill(&cv, cx, y + rh - 1, cw, 1, 0xFF202830U);
                if (cell->style.border & AS_BORDER_LEFT)   cv_fill(&cv, cx, y, 1, rh, 0xFF202830U);
                if (cell->style.border & AS_BORDER_RIGHT)  cv_fill(&cv, cx + cw - 1, y, 1, rh, 0xFF202830U);
            }
            cx += cw;
        }
        y += rh;
    }

    /* Pass 2: Cell text (with Final Calc / Excel overflow across empty right cells) & focus frame */
    y = grid_y + col_hdr_h;
    for (uint32_t r = sh->scroll_row; r < AS_MAX_ROWS && y < grid_y + grid_h; r++) {
        int rh = (as_sheet_row_height(sh, r) * sy_pct) / 100;
        if (rh < 14) rh = 14;
        int cx = row_hdr_w;
        for (uint32_t c = sh->scroll_col; c < AS_MAX_COLS && cx < cv.w; c++) {
            int cw = (as_sheet_col_width(sh, c) * sx_pct) / 100;
            if (cw < 16) cw = 16;
            const AsCell *cell = as_sheet_get(sh, c, r);
            int is_cur = (c == sh->cur_col && r == sh->cur_row);

            if (cell && cell->type != AS_CELL_EMPTY) {
                char txt[512];
                as_sheet_format_cell(app->wb, cell, txt, sizeof(txt));
                if (txt[0]) {
                    int eff_fid = (cell->style.font_id == 0 && app->default_font_id > 0)
                                  ? app->default_font_id : cell->style.font_id;
                    int tw = as_fonts_measure_text(eff_fid, cell->style.font_size,
                                                   cell->style.flags, txt, font_scale);
                    int align = cell->style.align;
                    if (align == AS_ALIGN_AUTO) {
                        align = (cell->type == AS_CELL_NUMBER || (cell->type == AS_CELL_FORMULA && !cell->is_str_res))
                                ? AS_ALIGN_RIGHT : AS_ALIGN_LEFT;
                    }
                    int clip_w = cw;
                    if (align == AS_ALIGN_LEFT && tw + 8 > cw) {
                        uint32_t nc = c + 1;
                        while (nc < AS_MAX_COLS && cx + clip_w < cv.w && clip_w < tw + 12) {
                            const AsCell *nb = as_sheet_get(sh, nc, r);
                            if (nb && nb->type != AS_CELL_EMPTY) break;
                            int ncw = (as_sheet_col_width(sh, nc) * sx_pct) / 100;
                            if (ncw < 16) ncw = 16;
                            clip_w += ncw;
                            nc++;
                        }
                    }
                    cv_clip(&cv, cx + 2, y + 1, cx + clip_w - 2, y + rh - 1);
                    int tx = cx + 4;
                    if (align == AS_ALIGN_RIGHT) tx = cx + cw - tw - 4;
                    else if (align == AS_ALIGN_CENTER) tx = cx + (cw - tw) / 2;
                    if (tx < cx + 2) tx = cx + 2;
                    int px_h = (cell->style.font_size * font_scale) / 100;
                    int ty = y + (rh - px_h) / 2;
                    if (ty < y + 1) ty = y + 1;
                    cv_draw_styled_text(&cv, tx, ty, eff_fid, cell->style.font_size,
                                        cell->style.flags, font_scale, txt, cell->style.fg_argb);
                    cv_clip(&cv, 0, grid_y, cv.w, grid_y + grid_h);
                }
            }

            if (is_cur) {
                cv_rect(&cv, cx, y, cw, rh, 0xFF1A52A8U);
                cv_rect(&cv, cx + 1, y + 1, cw - 2, rh - 2, 0xFF1A52A8U);
                cv_fill(&cv, cx + cw - 4, y + rh - 4, 5, 5, 0xFF1A52A8U);
            }
            cx += cw;
        }
        y += rh;
    }

    /* 4. Embedded Objects (Graphics, Editable Text Blocks, Charts) */
    cv_clip(&cv, row_hdr_w, grid_y + col_hdr_h, cv.w, grid_y + grid_h);
    int scroll_px_x = 0, scroll_px_y = 0;
    for (uint32_t c = 0; c < sh->scroll_col; c++) scroll_px_x += as_sheet_col_width(sh, c);
    for (uint32_t r = 0; r < sh->scroll_row; r++) scroll_px_y += as_sheet_row_height(sh, r);

    for (int i = 0; i < sh->obj_count; i++) {
        const AsObject *o = &sh->objects[i];
        int ox = row_hdr_w + ((o->x - scroll_px_x) * sx_pct) / 100;
        int oy = grid_y + col_hdr_h + ((o->y - scroll_px_y) * sy_pct) / 100;
        int ow = (o->w * sx_pct) / 100;
        int oh = (o->h * sy_pct) / 100;
        if (ox + ow < row_hdr_w || oy + oh < grid_y + col_hdr_h || ox > cv.w || oy > grid_y + grid_h)
            continue;

        if (o->type == AS_OBJ_IMAGE && o->argb) {
            cv_blit_scaled(&cv, o->argb, o->img_w, o->img_h, ox, oy, ow, oh);
            cv_rect(&cv, ox, oy, ow, oh, 0xFF405060U);
        } else if (o->type == AS_OBJ_TEXTBLOCK) {
            if (o->has_bg) cv_fill(&cv, ox, oy, ow, oh, o->bg_argb);
            if (o->has_border) cv_rect(&cv, ox, oy, ow, oh, o->border_argb);
            const char *txt = (app->editing_textblk && app->selected_obj_id == o->id && app->edit_buf)
                              ? app->edit_buf : (o->text ? o->text : "");
            int tfid = (o->font_id == 0 && app->default_font_id > 0) ? app->default_font_id : o->font_id;
            cv_clip(&cv, ox + 4, oy + 4, ox + ow - 4, oy + oh - 4);
            int ly = oy + 6;
            const char *p = txt;
            while (*p && ly < oy + oh - 4) {
                char line[256];
                int n = 0;
                while (*p && *p != '\n' && n < 255) line[n++] = *p++;
                if (*p == '\n') p++;
                line[n] = '\0';
                cv_draw_styled_text(&cv, ox + 6, ly, tfid, o->font_size,
                                    o->style_flags, font_scale, line, o->fg_argb);
                ly += ((o->font_size + 5) * sy_pct) / 100;
            }
            if (app->editing_textblk && app->selected_obj_id == o->id) {
                cv_fill(&cv, ox + 6 + (int)app->edit_cursor * 7, oy + 6, 2, 12, 0xFFD02020U);
            }
            cv_clip(&cv, row_hdr_w, grid_y + col_hdr_h, cv.w, grid_y + grid_h);
        } else if (o->type == AS_OBJ_CHART) {
            draw_chart(&cv, app->wb, sh, o, ox, oy, ow, oh);
        }

        if (o->selected || app->selected_obj_id == o->id) {
            cv_rect(&cv, ox - 1, oy - 1, ow + 2, oh + 2, 0xFF1A52A8U);
            cv_fill(&cv, ox + ow - 6, oy + oh - 6, 7, 7, 0xFF1A52A8U);
        }
    }
    cv_reset_clip(&cv);

    /* 5. Bottom Sheet Tabs Bar */
    cv_fill(&cv, 0, tab_y, cv.w, 22, 0xFF9EA6B0U);
    cv_fill(&cv, 0, tab_y, cv.w, 1, 0xFF555D66U);
    {
        int sx = 6;
        for (int s = 0; s < app->wb->sheet_count; s++) {
            int act = (s == app->wb->active_sheet);
            int sw = (int)strlen(app->wb->sheets[s]->name) * 7 + 18;
            if (sw < 54) sw = 54;
            cv_bevel(&cv, sx, tab_y + (act ? 1 : 3), sw, act ? 20 : 18,
                     act ? 0xFFFFFFFFU : 0xFFC2C8D0U, 0);
            cv_draw_ui_text(&cv, sx + 8, tab_y + 7, app->wb->sheets[s]->name,
                            act ? 0xFF0A2458U : 0xFF202830U, act);
            sx += sw + 2;
        }
        cv_bevel(&cv, sx + 2, tab_y + 3, 22, 17, 0xFFD0D6DEU, 0);
        cv_draw_ui_text(&cv, sx + 9, tab_y + 7, "+", 0xFF104080U, 1);
    }

    /* 6. Status Bar (with interactive DPI & Zoom/Fit badge) */
    cv_fill(&cv, 0, status_y, cv.w, 22, 0xFFBAC2CCU);
    cv_fill(&cv, 0, status_y, cv.w, 1, 0xFF555D66U);
    {
        double sum = 0.0; int cnt = 0;
        for (uint32_t r = sel_r0; r <= sel_r1 && (r - sel_r0) < 200; r++) {
            for (uint32_t c = sel_c0; c <= sel_c1 && (c - sel_c0) < 50; c++) {
                const AsCell *cl = as_sheet_get(sh, c, r);
                if (cl && (cl->type == AS_CELL_NUMBER || (cl->type == AS_CELL_FORMULA && !cl->is_str_res))) {
                    sum += cl->num_val;
                    cnt++;
                }
            }
        }
        char left_st[180];
        if (app->status_msg[0]) {
            as_strlcpy(left_st, app->status_msg, sizeof(left_st));
        } else if (cnt > 0) {
            snprintf(left_st, sizeof(left_st), "Ready | Sum: %.4g  Avg: %.4g  Cnt: %d", sum, sum / cnt, cnt);
        } else {
            snprintf(left_st, sizeof(left_st), "Ready | Cells: %lu | %s",
                     (unsigned long)sh->cell_count, app->wb->auto_calc ? "AUTO" : "MAN");
        }
        cv_draw_ui_text(&cv, 8, status_y + 7, left_st, 0xFF101820U, 0);

        AsCell *ac = as_sheet_get(sh, sh->cur_col, sh->cur_row);
        int fid = (ac && ac->style.font_id > 0) ? ac->style.font_id : app->default_font_id;
        char right_st[160];
        const char *fm = (app->fit_mode == 1) ? "FW " : (app->fit_mode == 2 ? "FP " : "");
        char scr_tag[24] = "";
        if (uis != 100) snprintf(scr_tag, sizeof(scr_tag), "Scr:%d%% | ", uis);
        if (app->clip_unit > 0) {
            snprintf(right_st, sizeof(right_st), "Clip:U%d | %s%s | %s%d%% | %ddpi",
                     app->clip_unit, scr_tag, as_fonts_name(fid), fm, sx_pct, app->dpi_x);
        } else {
            snprintf(right_st, sizeof(right_st), "%s%s | %s%d%% | %ddpi",
                     scr_tag, as_fonts_name(fid), fm, sx_pct, app->dpi_x);
        }
        int rw = (int)strlen(right_st) * 7 + 12;
        cv_bevel(&cv, cv.w - rw - 4, status_y + 2, rw, 18, 0xFFD0D6DEU, 1);
        cv_draw_ui_text(&cv, cv.w - rw + 2, status_y + 7, right_st, 0xFF102850U, 0);
    }

    /* 7. Modal Dialog Overlay */
    if (app->modal != AS_MODAL_NONE) {
        int dw = 400, dh = 180;
        if (app->modal == AS_MODAL_FONT_PICKER || app->modal == AS_MODAL_HELP ||
            app->modal == AS_MODAL_CLIP_HISTORY) dh = 260;
        int dx = (cv.w - dw) / 2, dy = (cv.h - dh) / 2;
        cv_fill(&cv, dx + 4, dy + 4, dw, dh, 0xFF303840U);
        cv_bevel(&cv, dx, dy, dw, dh, 0xFFD4DAE2U, 0);
        cv_fill(&cv, dx + 2, dy + 2, dw - 4, 22, 0xFF1A4B8CU);

        if (app->modal == AS_MODAL_ABOUT) {
            cv_draw_ui_text(&cv, dx + 10, dy + 9, "About AiSheet 1.0", 0xFFFFFFFFU, 1);
            cv_draw_ui_text(&cv, dx + 16, dy + 42, "AiSheet 1.0 - Amiga 68060 Spreadsheet", 0xFF101820U, 1);
            cv_draw_ui_text(&cv, dx + 16, dy + 62, "Final Calc-inspired English Edition", 0xFF202830U, 0);
            cv_draw_ui_text(&cv, dx + 16, dy + 82, "Fonts: Intuition/WB, TTF, OTF, Intellifont", 0xFF202830U, 0);
            cv_draw_ui_text(&cv, dx + 16, dy + 100, "IO: IFF ASHT, PDF, XLSX/XLS, WK1, CSV, DT", 0xFF202830U, 0);
            cv_draw_ui_text(&cv, dx + 16, dy + 138, "Press Enter or Esc to close", 0xFF1A4B8CU, 0);
        } else if (app->modal == AS_MODAL_HELP) {
            cv_draw_ui_text(&cv, dx + 10, dy + 9, "AiSheet Keyboard & Formula Help", 0xFFFFFFFFU, 1);
            cv_draw_ui_text(&cv, dx + 14, dy + 38, "Arrows: Move cell | Shift+Arrows: Select range", 0xFF101820U, 0);
            cv_draw_ui_text(&cv, dx + 14, dy + 56, "F2 / Type: Edit cell | Enter: Commit | Esc: Cancel", 0xFF101820U, 0);
            cv_draw_ui_text(&cv, dx + 14, dy + 74, "F9: Recalculate | Del: Clear cell/object", 0xFF101820U, 0);
            cv_draw_ui_text(&cv, dx + 14, dy + 98, "Formulas: =SUM(A1:A10), =AVG(...), =IF(A1>0,1,0)", 0xFF102850U, 0);
            cv_draw_ui_text(&cv, dx + 14, dy + 116, "  =PMT(r,n,pv), =VLOOKUP(...), =Sheet2!A1*2", 0xFF102850U, 0);
            cv_draw_ui_text(&cv, dx + 14, dy + 140, "Objects: Insert Image/TextBox/Chart via Insert tab", 0xFF101820U, 0);
            cv_draw_ui_text(&cv, dx + 14, dy + 158, "Double-click TextBox to edit text inline", 0xFF101820U, 0);
            cv_draw_ui_text(&cv, dx + 14, dy + 226, "Press Enter or Esc to close", 0xFF1A4B8CU, 0);
        } else if (app->modal == AS_MODAL_FONT_PICKER) {
            int nf = as_fonts_count();
            int max_show = 10;
            char fhdr[80];
            snprintf(fhdr, sizeof(fhdr), "Font Picker (WB/TTF/OTF/IF) [%d-%d/%d]",
                     nf ? app->font_picker_scroll + 1 : 0,
                     (app->font_picker_scroll + max_show < nf) ? (app->font_picker_scroll + max_show) : nf,
                     nf);
            cv_draw_ui_text(&cv, dx + 10, dy + 9, fhdr, 0xFFFFFFFFU, 1);
            for (int i = 0; i < max_show && (app->font_picker_scroll + i) < nf; i++) {
                int fid = app->font_picker_scroll + i;
                AsFontInfo fi;
                as_fonts_get_info(fid, &fi);
                int ry = dy + 34 + i * 20;
                AsCell *ac = as_sheet_get(sh, sh->cur_col, sh->cur_row);
                int cur = (ac && ac->style.font_id == fid);
                cv_bevel(&cv, dx + 12, ry, dw - 24, 18, cur ? 0xFFAEC6E8U : 0xFFFFFFFFU, 1);
                char flbl[80];
                snprintf(flbl, sizeof(flbl), "[%s] %s", as_fonts_kind_tag(fi.kind), fi.name);
                cv_draw_ui_text(&cv, dx + 18, ry + 5, flbl, 0xFF101820U, cur);
            }
            cv_draw_ui_text(&cv, dx + 14, dy + dh - 20, "Up/Dn scroll | Click to apply | Esc close", 0xFF1A4B8CU, 0);
        } else if (app->modal == AS_MODAL_CLIP_HISTORY) {
            char hdr[64];
            snprintf(hdr, sizeof(hdr), "Clipboard History (Active Unit %d)", app->clip_unit);
            cv_draw_ui_text(&cv, dx + 10, dy + 9, hdr, 0xFFFFFFFFU, 1);
            for (int i = 0; i < app->wb->clip_hist_count && i < AS_CLIP_HIST_MAX; i++) {
                int ry = dy + 34 + i * 24;
                cv_bevel(&cv, dx + 12, ry, dw - 24, 21, (i == 0) ? 0xFFDCEBFFU : 0xFFFFFFFFU, 1);
                char clbl[96];
                snprintf(clbl, sizeof(clbl), "[%d] %.46s", i + 1, app->wb->clip_hist[i].label);
                cv_draw_ui_text(&cv, dx + 18, ry + 6, clbl, 0xFF101820U, i == 0);
            }
            cv_draw_ui_text(&cv, dx + 14, dy + dh - 20, "Click or press 1-8 to recall & paste | Esc to close", 0xFF1A4B8CU, 0);
        } else {
            const char *title = (app->modal == AS_MODAL_FIND) ? "Find Text / Value" :
                                (app->modal == AS_MODAL_GOTO ? "Go To Cell (e.g. C12)" :
                                (app->modal == AS_MODAL_AREXX_CMD ? "Run ARexx Command" : "Rename Active Sheet"));
            cv_draw_ui_text(&cv, dx + 10, dy + 9, title, 0xFFFFFFFFU, 1);
            cv_bevel(&cv, dx + 16, dy + 58, dw - 32, 24, 0xFFFFFFFFU, 1);
            cv_draw_ui_text(&cv, dx + 22, dy + 66, app->modal_input, 0xFF101820U, 0);
            cv_draw_ui_text(&cv, dx + 16, dy + 120, "Press Enter to confirm, Esc to cancel", 0xFF1A4B8CU, 0);
        }
    }

    if (app->modal == AS_MODAL_NONE) {
        for (int ti = g_as_tip_cnt - 1; ti >= 0; ti--) {
            const AsTipRect *tr = &g_as_tips[ti];
            if (g_as_hover_x >= tr->x && g_as_hover_x < tr->x + tr->w &&
                g_as_hover_y >= tr->y && g_as_hover_y < tr->y + tr->h && tr->lbl && tr->lbl[0]) {
                const char *tip = tr->lbl;
                switch (tr->cmd) {
                case AS_CMD_NEW:         tip = "New Workbook"; break;
                case AS_CMD_OPEN:        tip = "Open Spreadsheet (File Browser)"; break;
                case AS_CMD_SAVE:        tip = "Save Workbook"; break;
                case AS_CMD_EXPORT_PDF_SHEET: tip = "Export Sheet to PDF"; break;
                case AS_CMD_CUT:         tip = "Cut Selection (Ctrl+X)"; break;
                case AS_CMD_COPY:        tip = "Copy Selection (Ctrl+C)"; break;
                case AS_CMD_PASTE:       tip = "Paste from Clipboard (Ctrl+V)"; break;
                case AS_CMD_UNDO:        tip = "Undo (Ctrl+Z)"; break;
                case AS_CMD_REDO:        tip = "Redo (Ctrl+Y)"; break;
                case AS_CMD_STYLE_BOLD:   tip = "Toggle Bold (Ctrl+B)"; break;
                case AS_CMD_STYLE_ITALIC: tip = "Toggle Italic (Ctrl+I)"; break;
                case AS_CMD_STYLE_UNDER:  tip = "Toggle Underline (Ctrl+U)"; break;
                case AS_CMD_SORT_ASC:    tip = "Sort Range Ascending"; break;
                case AS_CMD_SORT_DESC:   tip = "Sort Range Descending"; break;
                case AS_CMD_AUTOSUM:     tip = "Insert AutoSum Formula"; break;
                case AS_CMD_PRINT:       tip = "Print to Printer"; break;
                default: break;
                }
                int tw = (int)strlen(tip) * 7 + 12;
                int th = 18;
                int tx = g_as_hover_x + 12;
                int ty = tr->y + tr->h + 4;
                if (tx + tw > cv.w - 4) tx = cv.w - tw - 4;
                if (tx < 4) tx = 4;
                if (ty + th > cv.h - 4) ty = tr->y - th - 4;
                if (ty < 4) ty = 4;
                cv_fill(&cv, tx, ty, tw, th, 0xFFFFF8D0U);
                cv_rect(&cv, tx, ty, tw, th, 0xFF333333U);
                cv_draw_ui_text(&cv, tx + 6, ty + 5, tip, 0xFF101010U, 0);
                break;
            }
        }
    }

    /* 8. Present logical scaled canvas to physical screen framebuffer */
    if (use_scale_fb && app->scale_fb) {
        if (app->fb_w == lw * 2 && app->fb_h == lh * 2) {
            /* Fast crisp 2x integer pixel-doubling */
            for (int y = 0; y < lh; y++) {
                const uint32_t *src = app->scale_fb + (size_t)y * lw;
                uint32_t *d0 = app->fb + (size_t)(y * 2) * app->fb_w;
                uint32_t *d1 = d0 + app->fb_w;
                for (int x = 0; x < lw; x++) {
                    uint32_t p = src[x];
                    d0[x * 2] = p; d0[x * 2 + 1] = p;
                    d1[x * 2] = p; d1[x * 2 + 1] = p;
                }
            }
        } else {
            Canvas phys = { app->fb, app->fb_w, app->fb_h, 0, 0, app->fb_w, app->fb_h };
            cv_blit_scaled(&phys, app->scale_fb, lw, lh, 0, 0, app->fb_w, app->fb_h);
        }
    }

    app->need_redraw = 0;
}

/* Render clean sheet/selection bitmap for IFF ILBM / DataTypes export & Amiga Clipboard */
int as_render_sheet_bitmap(const AsWorkbook *wb, int sheet_idx, int selection_only,
                           uint32_t **argb_out, int *w_out, int *h_out)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !argb_out || !w_out || !h_out) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];
    uint32_t c0 = 0, r0 = 0, c1 = sh->max_col, r1 = sh->max_row;
    if (selection_only) as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    else if (sh->cell_count == 0) { c1 = 4; r1 = 8; }
    if (c1 - c0 > 20) c1 = c0 + 20;
    if (r1 - r0 > 60) r1 = r0 + 60;

    int w = 4, h = 4;
    for (uint32_t c = c0; c <= c1; c++) w += as_sheet_col_width(sh, c);
    for (uint32_t r = r0; r <= r1; r++) h += as_sheet_row_height(sh, r);
    if (w > 2048) w = 2048;
    if (h > 2048) h = 2048;

    uint32_t *px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!px) return 0;
    Canvas cv = { px, w, h, 0, 0, w, h };
    cv_fill(&cv, 0, 0, w, h, 0xFFFFFFFFU);

    int y = 2;
    for (uint32_t r = r0; r <= r1 && y < h; r++) {
        int rh = as_sheet_row_height(sh, r);
        int x = 2;
        for (uint32_t c = c0; c <= c1 && x < w; c++) {
            int cw = as_sheet_col_width(sh, c);
            const AsCell *cell = as_sheet_get(sh, c, r);
            if (cell && (cell->style.bg_argb >> 24) > 0) cv_fill(&cv, x, y, cw, rh, cell->style.bg_argb);
            cv_rect(&cv, x, y, cw, rh, 0xFFD0D6DCU);
            if (cell && cell->type != AS_CELL_EMPTY) {
                char txt[256];
                as_sheet_format_cell(wb, cell, txt, sizeof(txt));
                cv_clip(&cv, x + 2, y + 1, x + cw - 2, y + rh - 1);
                cv_draw_styled_text(&cv, x + 4, y + 4, cell->style.font_id, cell->style.font_size,
                                    cell->style.flags, 100, txt, cell->style.fg_argb);
                cv_reset_clip(&cv);
            }
            x += cw;
        }
        y += rh;
    }

    *argb_out = px; *w_out = w; *h_out = h;
    return 1;
}
