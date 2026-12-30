#include "gfx.h"
#include "font8x8.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Exact 16 ABasiC default color registers from ABasiC manual p. R-122 */
static const uint8_t ab_default_rgb4[16][3] = {
    { 6,  9, 15}, /* 0  dark blue */
    { 0,  0,  0}, /* 1  black */
    {15, 15, 15}, /* 2  white */
    {15,  9, 10}, /* 3  cherry red */
    {14,  3,  0}, /* 4  fire engine red */
    {15, 11,  0}, /* 5  orange */
    {15, 15,  2}, /* 6  yellow */
    {11, 15,  0}, /* 7  lime green */
    { 5, 13,  0}, /* 8  green */
    { 0, 14, 13}, /* 9  aqua */
    { 7, 13, 15}, /* 10 sky blue */
    {12,  0, 14}, /* 11 purple */
    {15,  2, 14}, /* 12 violet */
    {15, 13, 11}, /* 13 tan */
    {12,  9,  8}, /* 14 brown */
    {11, 11, 11}  /* 15 gray */
};

static uint32_t rgb4_to_argb(int r, int g, int b)
{
    uint32_t rr = (uint32_t)(r & 15) * 17U;
    uint32_t gg = (uint32_t)(g & 15) * 17U;
    uint32_t bb = (uint32_t)(b & 15) * 17U;
    return (rr << 16) | (gg << 8) | bb;
}

void gfx_init_default_palette(GfxContext *g)
{
    int i;
    for (i = 0; i < 16; ++i) {
        g->palette_rgb4[i][0] = ab_default_rgb4[i][0];
        g->palette_rgb4[i][1] = ab_default_rgb4[i][1];
        g->palette_rgb4[i][2] = ab_default_rgb4[i][2];
        g->palette_argb[i] = rgb4_to_argb(ab_default_rgb4[i][0],
                                          ab_default_rgb4[i][1],
                                          ab_default_rgb4[i][2]);
    }
    /* Extended IDE/UI colors 16..31 (clean modern + classic WB tones) */
    g->palette_argb[16] = 0x001E293B; /* slate dark */
    g->palette_argb[17] = 0x00263548; /* slate mid */
    g->palette_argb[18] = 0x00334155; /* border */
    g->palette_argb[19] = 0x000F172A; /* editor bg */
    g->palette_argb[20] = 0x00E2E8F0; /* light text */
    g->palette_argb[21] = 0x0060A5FA; /* keyword blue */
    g->palette_argb[22] = 0x004ADE80; /* string green */
    g->palette_argb[23] = 0x00FBBF24; /* number amber */
    g->palette_argb[24] = 0x0094A3B8; /* comment gray */
    g->palette_argb[25] = 0x00F87171; /* breakpoint red */
    g->palette_argb[26] = 0x001D4ED8; /* highlight blue */
    g->palette_argb[27] = 0x00D4D0C8; /* WB3.1 gray */
    g->palette_argb[28] = 0x00808080; /* WB shadow */
    g->palette_argb[29] = 0x000044AA; /* Classic ABasiC blue */
    g->palette_argb[30] = 0x00002266; /* Classic ABasiC deep blue */
    g->palette_argb[31] = 0x000066CC; /* Classic ABasiC highlight */
    for (i = 16; i < 32; ++i) {
        g->palette_rgb4[i][0] = (uint8_t)(((g->palette_argb[i] >> 16) & 0xff) >> 4);
        g->palette_rgb4[i][1] = (uint8_t)(((g->palette_argb[i] >> 8) & 0xff) >> 4);
        g->palette_rgb4[i][2] = (uint8_t)((g->palette_argb[i] & 0xff) >> 4);
    }
    /* Colors 32..255: RGB 6x6x6 cube + grayscale ramp for AGA 8-bit & RTG */
    for (i = 32; i < 256; ++i) {
        uint32_t idx = (uint32_t)(i - 32);
        uint32_t r = ((idx / 36U) % 6U) * 51U;
        uint32_t gr = ((idx / 6U) % 6U) * 51U;
        uint32_t b = (idx % 6U) * 51U;
        if (i >= 248) {
            uint32_t gy = (uint32_t)((i - 248) * 32);
            if (gy > 255) gy = 255;
            r = gr = b = gy;
        }
        g->palette_argb[i] = (r << 16) | (gr << 8) | b;
    }
}

void gfx_reset_state(GfxContext *g)
{
    if (!g) return;
    gfx_init_default_palette(g);
    g->pen_a = 2;  /* white foreground */
    g->pen_b = 0;  /* dark blue background */
    g->pen_o = 2;  /* white outline */
    g->draw_mode = 0;
    g->outline = 1;
    g->line_pat = 0xFFFFU;
    g->fill_pat_rows = 1;
    g->fill_pat[0] = 0xFFFFU;
    g->font_id = 0;
    g->cur_px = 0;
    g->cur_py = 0;
    g->text_cx = 0;
    g->text_cy = 0;
    g->graphic_text = 0;
    g->inverse = 0;
    g->active_win = 0;
    memset(g->windows, 0, sizeof(g->windows));
}

GfxContext *gfx_create_context(int width, int height, int depth)
{
    GfxContext *g = (GfxContext *)calloc(1, sizeof(GfxContext));
    if (!g) return NULL;
    if (width <= 0) width = 640;
    if (height <= 0) height = 256;
    if (depth <= 0) depth = 4;
    g->width = width;
    g->height = height;
    g->depth = depth;
    g->fb = (uint8_t *)calloc((size_t)width * (size_t)height, 1);
    if (!g->fb) {
        free(g);
        return NULL;
    }
    gfx_reset_state(g);
    snprintf(g->mode_desc, sizeof(g->mode_desc), "HEADLESS %dx%dx%d", width, height, depth);
    return g;
}

void gfx_destroy_context(GfxContext *g)
{
    if (!g) return;
    free(g->fb);
    free(g->saved_fb);
    free(g);
}

int gfx_resize_buffer(GfxContext *g, int width, int height, int depth)
{
    uint8_t *nfb;
    if (!g || width <= 0 || height <= 0) return -1;
    nfb = (uint8_t *)calloc((size_t)width * (size_t)height, 1);
    if (!nfb) return -1;
    free(g->fb);
    g->fb = nfb;
    g->width = width;
    g->height = height;
    g->depth = depth > 0 ? depth : g->depth;
    g->cur_px = 0;
    g->cur_py = 0;
    g->text_cx = 0;
    g->text_cy = 0;
    return 0;
}

void gfx_set_rgb4(GfxContext *g, int reg, int r, int gr, int b)
{
    if (!g || reg < 0 || reg > 255) return;
    if (r < 0) r = 0;
    if (r > 15) r = 15;
    if (gr < 0) gr = 0;
    if (gr > 15) gr = 15;
    if (b < 0) b = 0;
    if (b > 15) b = 15;
    if (reg < 32) {
        g->palette_rgb4[reg][0] = (uint8_t)r;
        g->palette_rgb4[reg][1] = (uint8_t)gr;
        g->palette_rgb4[reg][2] = (uint8_t)b;
    }
    g->palette_argb[reg] = rgb4_to_argb(r, gr, b);
}

void gfx_get_rgb4(const GfxContext *g, int reg, int *r, int *gr, int *b)
{
    if (!g || reg < 0 || reg >= 32) {
        if (r) *r = 0;
        if (gr) *gr = 0;
        if (b) *b = 0;
        return;
    }
    if (r) *r = g->palette_rgb4[reg][0];
    if (gr) *gr = g->palette_rgb4[reg][1];
    if (b) *b = g->palette_rgb4[reg][2];
}

static void get_clip(const GfxContext *g, int *x0, int *y0, int *x1, int *y1)
{
    if (g->active_win > 0 && g->active_win < GFX_MAX_WINDOWS &&
        g->windows[g->active_win].active) {
        const GfxWindow *w = &g->windows[g->active_win];
        *x0 = w->inner_x;
        *y0 = w->inner_y;
        *x1 = w->inner_x + w->inner_w - 1;
        *y1 = w->inner_y + w->inner_h - 1;
    } else {
        *x0 = 0;
        *y0 = 0;
        *x1 = g->width - 1;
        *y1 = g->height - 1;
    }
}

static void get_origin(const GfxContext *g, int *ox, int *oy)
{
    if (g->active_win > 0 && g->active_win < GFX_MAX_WINDOWS &&
        g->windows[g->active_win].active) {
        *ox = g->windows[g->active_win].inner_x;
        *oy = g->windows[g->active_win].inner_y;
    } else {
        *ox = 0;
        *oy = 0;
    }
}

void gfx_plot_raw(GfxContext *g, int x, int y, uint8_t color)
{
    if (!g || !g->fb) return;
    if (x < 0 || y < 0 || x >= g->width || y >= g->height) return;
    g->fb[y * g->width + x] = color;
}

void gfx_plot(GfxContext *g, int x, int y, int color)
{
    int cx0, cy0, cx1, cy1, ox, oy;
    get_clip(g, &cx0, &cy0, &cx1, &cy1);
    get_origin(g, &ox, &oy);
    x += ox;
    y += oy;
    if (x < cx0 || y < cy0 || x > cx1 || y > cy1) return;
    if (x < 0 || y < 0 || x >= g->width || y >= g->height) return;
    {
        uint8_t *dst = &g->fb[y * g->width + x];
        if (g->draw_mode == 2) *dst = (uint8_t)(*dst ^ (color & 0xff));
        else *dst = (uint8_t)(color & 0xff);
    }
}

void gfx_plot_pat(GfxContext *g, int x, int y, int set_bit)
{
    if (set_bit) {
        gfx_plot(g, x, y, g->pen_a);
    } else if (g->draw_mode == 1) {
        /* Errata R-104: JAM2 writes PENB at drawing point */
        gfx_plot(g, x, y, g->pen_b);
    }
}

int gfx_get_pixel(const GfxContext *g, int x, int y)
{
    int ox, oy;
    if (!g || !g->fb) return 0;
    get_origin(g, &ox, &oy);
    x += ox;
    y += oy;
    if (x < 0 || y < 0 || x >= g->width || y >= g->height) return 0;
    return (int)g->fb[y * g->width + x];
}

void gfx_clear(GfxContext *g, int color)
{
    if (!g || !g->fb) return;
    memset(g->fb, (uint8_t)(color & 0xff), (size_t)g->width * (size_t)g->height);
    g->cur_px = 0;
    g->cur_py = 0;
    g->text_cx = 0;
    g->text_cy = 0;
}

void gfx_clear_window(GfxContext *g, int win_id, int color)
{
    if (win_id > 0 && win_id < GFX_MAX_WINDOWS && g->windows[win_id].active) {
        GfxWindow *w = &g->windows[win_id];
        gfx_fill_rect_raw(g, w->inner_x, w->inner_y, w->inner_w, w->inner_h,
                          (uint8_t)(color & 0xff));
        w->cur_x = 0;
        w->cur_y = 0;
    } else {
        gfx_clear(g, color);
    }
}

void gfx_fill_rect_raw(GfxContext *g, int x, int y, int w, int h, uint8_t color)
{
    int x0, y0, x1, y1, ry;
    if (!g || !g->fb || w <= 0 || h <= 0) return;
    x0 = x < 0 ? 0 : x;
    y0 = y < 0 ? 0 : y;
    x1 = x + w > g->width ? g->width : x + w;
    y1 = y + h > g->height ? g->height : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    for (ry = y0; ry < y1; ++ry) {
        memset(g->fb + ry * g->width + x0, color, (size_t)(x1 - x0));
    }
}

void gfx_hline_raw(GfxContext *g, int x, int y, int w, uint8_t color)
{
    gfx_fill_rect_raw(g, x, y, w, 1, color);
}

void gfx_vline_raw(GfxContext *g, int x, int y, int h, uint8_t color)
{
    gfx_fill_rect_raw(g, x, y, 1, h, color);
}

void gfx_rect_raw(GfxContext *g, int x, int y, int w, int h, uint8_t color)
{
    if (w <= 0 || h <= 0) return;
    gfx_hline_raw(g, x, y, w, color);
    gfx_hline_raw(g, x, y + h - 1, w, color);
    gfx_vline_raw(g, x, y, h, color);
    gfx_vline_raw(g, x + w - 1, y, h, color);
}

void gfx_line(GfxContext *g, int x0, int y0, int x1, int y1, int color, int use_pat)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    int step = 0;
    int saved_pen = g->pen_a;
    g->pen_a = color;
    for (;;) {
        if (!use_pat || (g->line_pat & (1U << (15 - (step & 15))))) {
            gfx_plot(g, x0, y0, color);
        } else if (g->draw_mode == 1) {
            gfx_plot(g, x0, y0, g->pen_b);
        }
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
        step++;
    }
    g->pen_a = saved_pen;
}

static int sample_pattern(const GfxContext *g, int x, int y)
{
    int rows = g->fill_pat_rows > 0 ? g->fill_pat_rows : 1;
    int r = (y >= 0 ? y : -y) % rows;
    int bit = 15 - ((x >= 0 ? x : -x) & 15);
    return (g->fill_pat[r] >> bit) & 1;
}

void gfx_box(GfxContext *g, int x0, int y0, int x1, int y1, int fill)
{
    int lx = x0 < x1 ? x0 : x1;
    int rx = x0 < x1 ? x1 : x0;
    int ty = y0 < y1 ? y0 : y1;
    int by = y0 < y1 ? y1 : y0;
    if (fill) {
        int y, x;
        for (y = ty; y <= by; ++y) {
            for (x = lx; x <= rx; ++x) {
                gfx_plot_pat(g, x, y, sample_pattern(g, x, y));
            }
        }
        if (g->outline) {
            gfx_line(g, lx, ty, rx, ty, g->pen_o, 0);
            gfx_line(g, lx, by, rx, by, g->pen_o, 0);
            gfx_line(g, lx, ty, lx, by, g->pen_o, 0);
            gfx_line(g, rx, ty, rx, by, g->pen_o, 0);
        }
    } else {
        gfx_line(g, lx, ty, rx, ty, g->pen_a, 1);
        gfx_line(g, rx, ty, rx, by, g->pen_a, 1);
        gfx_line(g, rx, by, lx, by, g->pen_a, 1);
        gfx_line(g, lx, by, lx, ty, g->pen_a, 1);
    }
}

void gfx_circle(GfxContext *g, int cx, int cy, int r, double aspect)
{
    int steps, i;
    int prev_x = 0, prev_y = 0;
    double ry;
    if (r < 0) return;
    if (r == 0) { gfx_plot(g, cx, cy, g->pen_o); return; }
    if (aspect <= 0.01) aspect = 1.0;
    ry = (double)r * aspect;
    steps = (int)((double)r * 6.3) + 16;
    if (steps > 720) steps = 720;
    for (i = 0; i <= steps; ++i) {
        double a = (double)i * 6.283185307179586 / (double)steps;
        int x = cx + (int)floor(cos(a) * (double)r + 0.5);
        int y = cy + (int)floor(sin(a) * ry + 0.5);
        if (i > 0) gfx_line(g, prev_x, prev_y, x, y, g->pen_o, 0);
        prev_x = x;
        prev_y = y;
    }
}

void gfx_fill_polygon(GfxContext *g, const int *xs, const int *ys, int n)
{
    int i, miny, maxy, y;
    int nodes[128];
    if (n < 3) return;
    miny = maxy = ys[0];
    for (i = 1; i < n; ++i) {
        if (ys[i] < miny) miny = ys[i];
        if (ys[i] > maxy) maxy = ys[i];
    }
    if (miny < 0) miny = 0;
    if (maxy >= g->height) maxy = g->height - 1;
    for (y = miny; y <= maxy; ++y) {
        int ncnt = 0;
        int j = n - 1;
        for (i = 0; i < n; ++i) {
            if ((ys[i] < y && ys[j] >= y) || (ys[j] < y && ys[i] >= y)) {
                if (ncnt < 128) {
                    nodes[ncnt++] = xs[i] + (int)((double)(y - ys[i]) /
                        (double)(ys[j] - ys[i]) * (double)(xs[j] - xs[i]));
                }
            }
            j = i;
        }
        /* Insertion sort intersections */
        for (i = 1; i < ncnt; ++i) {
            int key = nodes[i], k = i - 1;
            while (k >= 0 && nodes[k] > key) { nodes[k + 1] = nodes[k]; k--; }
            nodes[k + 1] = key;
        }
        for (i = 0; i + 1 < ncnt; i += 2) {
            int x;
            for (x = nodes[i]; x <= nodes[i + 1]; ++x) {
                gfx_plot_pat(g, x, y, sample_pattern(g, x, y));
            }
        }
    }
    if (g->outline) {
        for (i = 0; i < n; ++i) {
            int j = (i + 1) % n;
            gfx_line(g, xs[i], ys[i], xs[j], ys[j], g->pen_o, 0);
        }
    }
}

/* Non-recursive scanline flood fill (mode 0 stops at PENO, mode 1 stops at != seed) */
void gfx_paint(GfxContext *g, int sx, int sy, int mode)
{
    int cx0, cy0, cx1, cy1, ox, oy;
    int w, h;
    uint8_t *visited;
    int *qx, *qy;
    int qhead = 0, qtail = 0, qcap;
    uint8_t target;
    uint8_t border = (uint8_t)(g->pen_o & 0xff);

    get_clip(g, &cx0, &cy0, &cx1, &cy1);
    get_origin(g, &ox, &oy);
    sx += ox;
    sy += oy;
    if (sx < cx0 || sy < cy0 || sx > cx1 || sy > cy1) return;
    target = g->fb[sy * g->width + sx];
    if (mode == 0 && target == border) return;
    if (mode == 1 && target == (uint8_t)(g->pen_a & 0xff) && g->fill_pat_rows == 1 && g->fill_pat[0] == 0xFFFFU) return;

    w = g->width;
    h = g->height;
    visited = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
    qcap = w * h;
    qx = (int *)malloc((size_t)qcap * sizeof(int));
    qy = (int *)malloc((size_t)qcap * sizeof(int));
    if (!visited || !qx || !qy) {
        free(visited); free(qx); free(qy);
        return;
    }

    qx[qtail] = sx;
    qy[qtail] = sy;
    qtail++;
    visited[sy * w + sx] = 1;

    while (qhead < qtail) {
        int x = qx[qhead], y = qy[qhead];
        int lx = x, rx = x, ix;
        qhead++;

        while (lx > cx0 && !visited[y * w + lx - 1]) {
            uint8_t c = g->fb[y * w + lx - 1];
            if ((mode == 0 && c == border) || (mode == 1 && c != target)) break;
            lx--;
        }
        while (rx < cx1 && !visited[y * w + rx + 1]) {
            uint8_t c = g->fb[y * w + rx + 1];
            if ((mode == 0 && c == border) || (mode == 1 && c != target)) break;
            rx++;
        }
        for (ix = lx; ix <= rx; ++ix) {
            int pbit = sample_pattern(g, ix - ox, y - oy);
            visited[y * w + ix] = 1;
            if (pbit) g->fb[y * w + ix] = (uint8_t)(g->pen_a & 0xff);
            else if (g->draw_mode == 1) g->fb[y * w + ix] = (uint8_t)(g->pen_b & 0xff);

            if (y > cy0 && !visited[(y - 1) * w + ix]) {
                uint8_t c = g->fb[(y - 1) * w + ix];
                if (!((mode == 0 && c == border) || (mode == 1 && c != target))) {
                    if (qtail < qcap) { qx[qtail] = ix; qy[qtail] = y - 1; qtail++; visited[(y - 1) * w + ix] = 1; }
                }
            }
            if (y < cy1 && !visited[(y + 1) * w + ix]) {
                uint8_t c = g->fb[(y + 1) * w + ix];
                if (!((mode == 0 && c == border) || (mode == 1 && c != target))) {
                    if (qtail < qcap) { qx[qtail] = ix; qy[qtail] = y + 1; qtail++; visited[(y + 1) * w + ix] = 1; }
                }
            }
        }
    }
    free(visited);
    free(qx);
    free(qy);
}

void gfx_draw_char_raw(GfxContext *g, int x, int y, unsigned char ch,
                       uint8_t fg, uint8_t bg, int use_bg, int scale_y)
{
    int row, col, sy;
    const uint8_t *glyph;
    if (ch < 32 || ch > 126) ch = ' ';
    glyph = ab_font8x8[ch - 32];
    if (scale_y < 1) scale_y = 1;
    for (row = 0; row < 8; ++row) {
        uint8_t bits = glyph[row];
        for (sy = 0; sy < scale_y; ++sy) {
            int py = y + row * scale_y + sy;
            for (col = 0; col < 8; ++col) {
                int px = x + col;
                if (bits & (0x80U >> col)) {
                    gfx_plot_raw(g, px, py, fg);
                } else if (use_bg) {
                    gfx_plot_raw(g, px, py, bg);
                }
            }
        }
    }
}

void gfx_draw_text_raw(GfxContext *g, int x, int y, const char *s,
                       uint8_t fg, uint8_t bg, int use_bg, int scale_y)
{
    if (!s) return;
    while (*s) {
        gfx_draw_char_raw(g, x, y, (unsigned char)*s, fg, bg, use_bg, scale_y);
        x += 8;
        s++;
    }
}

void gfx_print_at(GfxContext *g, int x, int y)
{
    int sy = (g->font_id == 2) ? 16 : 8;
    if (g->graphic_text) {
        g->cur_px = x;
        g->cur_py = y;
        g->text_cx = x / 8;
        g->text_cy = y / sy;
    } else {
        g->text_cx = x;
        g->text_cy = y;
        g->cur_px = x * 8;
        g->cur_py = y * sy;
    }
}

void gfx_print_str(GfxContext *g, const char *s, size_t len)
{
    int scale_y = (g->font_id == 2) ? 2 : 1;
    int ch_h = 8 * scale_y;
    int cx0, cy0, cx1, cy1;
    uint8_t fg = (uint8_t)(g->inverse ? g->pen_b : g->pen_a);
    uint8_t bg = (uint8_t)(g->inverse ? g->pen_a : g->pen_b);
    int use_bg = (g->draw_mode == 1 || g->inverse);
    size_t i;
    int px, py;
    get_clip(g, &cx0, &cy0, &cx1, &cy1);

    if (g->active_win > 0 && g->windows[g->active_win].active) {
        GfxWindow *w = &g->windows[g->active_win];
        px = w->inner_x + w->cur_x;
        py = w->inner_y + w->cur_y;
        for (i = 0; i < len; ++i) {
            unsigned char c = (unsigned char)s[i];
            if (c == '\r') continue;
            if (c == '\n') {
                px = w->inner_x;
                py += ch_h;
            } else {
                if (px + 8 > cx1 + 1) { px = w->inner_x; py += ch_h; }
                if (py + ch_h > cy1 + 1) {
                    /* simple wrap/scroll */
                    py = w->inner_y;
                }
                gfx_draw_char_raw(g, px, py, c, fg, bg, use_bg, scale_y);
                px += 8;
            }
        }
        w->cur_x = px - w->inner_x;
        w->cur_y = py - w->inner_y;
        return;
    }

    px = g->graphic_text ? g->cur_px : g->text_cx * 8;
    py = g->graphic_text ? g->cur_py : g->text_cy * ch_h;
    for (i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\r') continue;
        if (c == '\n') {
            px = 0;
            py += ch_h;
            if (py + ch_h > g->height) {
                /* Scroll framebuffer up one text row */
                memmove(g->fb, g->fb + ch_h * g->width,
                        (size_t)(g->height - ch_h) * (size_t)g->width);
                gfx_fill_rect_raw(g, 0, g->height - ch_h, g->width, ch_h,
                                  (uint8_t)(g->pen_b & 0xff));
                py = g->height - ch_h;
            }
        } else if (c == '\b') {
            if (px >= 8) px -= 8;
        } else {
            if (px + 8 > g->width) {
                px = 0;
                py += ch_h;
                if (py + ch_h > g->height) py = g->height - ch_h;
            }
            gfx_draw_char_raw(g, px, py, c, fg, bg, use_bg, scale_y);
            px += 8;
        }
    }
    g->cur_px = px;
    g->cur_py = py;
    g->text_cx = px / 8;
    g->text_cy = py / ch_h;
}

void gfx_set_font(GfxContext *g, int font_id)
{
    g->font_id = font_id;
    /* Errata R-105: FONT clears the screen or current window */
    gfx_clear_window(g, g->active_win, g->pen_b);
}

void gfx_open_window(GfxContext *g, int win_id, int x, int y, int w, int h,
                     const char *title)
{
    GfxWindow *win;
    if (win_id < 1 || win_id >= GFX_MAX_WINDOWS) return;
    if (w < 20) w = 20;
    if (h < 20) h = 20;
    win = &g->windows[win_id];
    win->active = 1;
    win->x = x;
    win->y = y;
    win->w = w;
    win->h = h;
    win->inner_x = x + 2;
    win->inner_y = y + 12;
    win->inner_w = w - 4;
    win->inner_h = h - 14;
    win->cur_x = 0;
    win->cur_y = 0;
    snprintf(win->title, sizeof(win->title), "%s", title ? title : "");

    /* Draw clean classic Amiga Intuition window frame */
    gfx_fill_rect_raw(g, x, y, w, h, (uint8_t)g->pen_b);
    gfx_rect_raw(g, x, y, w, h, 2);
    gfx_fill_rect_raw(g, x + 1, y + 1, w - 2, 10, 2);
    gfx_draw_text_raw(g, x + 4, y + 2, win->title, 0, 2, 0, 1);
}

void gfx_close_window(GfxContext *g, int win_id)
{
    if (win_id < 1 || win_id >= GFX_MAX_WINDOWS) return;
    g->windows[win_id].active = 0;
    if (g->active_win == win_id) g->active_win = 0;
}

/* Errata R-121 SSHAPE/GSHAPE array format:
 * arr[0] = width, arr[1] = height, arr[2] = depth, arr[3] = reserved,
 * arr[4..] = packed 4 pixels per 32-bit int (or 1 byte per pixel). */
void gfx_sshape(const GfxContext *g, int x0, int y0, int x1, int y1,
                int32_t *arr, size_t arr_len, int *err_out)
{
    int lx = x0 < x1 ? x0 : x1;
    int rx = x0 < x1 ? x1 : x0;
    int ty = y0 < y1 ? y0 : y1;
    int by = y0 < y1 ? y1 : y0;
    int w = rx - lx + 1;
    int h = by - ty + 1;
    size_t words_needed;
    int x, y;
    size_t p = 0;
    if (err_out) *err_out = 0;
    if (w <= 0 || h <= 0) { if (err_out) *err_out = 1; return; }
    words_needed = 4 + (((size_t)w * (size_t)h + 3U) / 4U);
    if (arr_len < words_needed) {
        if (err_out) *err_out = 1;
        return;
    }
    arr[0] = w;
    arr[1] = h;
    arr[2] = g->depth;
    arr[3] = 0;
    for (p = 4; p < words_needed; ++p) arr[p] = 0;
    p = 0;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            uint8_t pix = (uint8_t)gfx_get_pixel(g, lx + x, ty + y);
            size_t wi = 4 + (p / 4);
            int shift = (int)(24 - (p % 4) * 8);
            arr[wi] |= (int32_t)((uint32_t)pix << shift);
            p++;
        }
    }
}

void gfx_gshape(GfxContext *g, int x0, int y0, const int32_t *arr,
                size_t arr_len, int mode, int *err_out)
{
    int w, h, x, y, saved_dm;
    size_t words_needed, p = 0;
    if (err_out) *err_out = 0;
    if (arr_len < 4) { if (err_out) *err_out = 1; return; }
    w = arr[0];
    h = arr[1];
    if (w <= 0 || h <= 0) { if (err_out) *err_out = 1; return; }
    words_needed = 4 + (((size_t)w * (size_t)h + 3U) / 4U);
    if (arr_len < words_needed) { if (err_out) *err_out = 1; return; }
    saved_dm = g->draw_mode;
    g->draw_mode = mode;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            size_t wi = 4 + (p / 4);
            int shift = (int)(24 - (p % 4) * 8);
            uint8_t pix = (uint8_t)(((uint32_t)arr[wi] >> shift) & 0xffU);
            if (mode == 0 && pix == 0) {
                /* transparent bg in JAM1 */
            } else {
                gfx_plot(g, x0 + x, y0 + y, pix);
            }
            p++;
        }
    }
    g->draw_mode = saved_dm;
}

int gfx_save_ppm(const GfxContext *g, const char *path)
{
    FILE *fp;
    int i, total;
    if (!g || !g->fb || !path) return -1;
    fp = fopen(path, "wb");
    if (!fp) return -1;
    fprintf(fp, "P6\n%d %d\n255\n", g->width, g->height);
    total = g->width * g->height;
    for (i = 0; i < total; ++i) {
        uint32_t c = g->palette_argb[g->fb[i]];
        uint8_t rgb[3];
        rgb[0] = (uint8_t)((c >> 16) & 0xff);
        rgb[1] = (uint8_t)((c >> 8) & 0xff);
        rgb[2] = (uint8_t)(c & 0xff);
        fwrite(rgb, 1, 3, fp);
    }
    fclose(fp);
    return 0;
}
