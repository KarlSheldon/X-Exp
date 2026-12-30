#include "gfx.h"
#include "font8x8.h"
#include "math68060.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Classic AmigaBASIC/Workbench default 16-color palette (0..15) */
static const uint8_t ab_default_rgb[16][3] = {
    {  0,  85, 170 }, /* 0  AmigaBASIC blue */
    { 255, 255, 255 }, /* 1  white */
    {   0,   0,   0 }, /* 2  black */
    { 255, 136,   0 }, /* 3  orange */
    { 221,  51,  51 }, /* 4  red */
    {  51, 187,  68 }, /* 5  green */
    {  68, 136, 255 }, /* 6  sky blue */
    { 255, 221,  34 }, /* 7  yellow */
    { 170,  68, 221 }, /* 8  purple */
    {   0, 204, 204 }, /* 9  cyan */
    { 255, 119, 170 }, /* 10 pink */
    { 136, 136, 136 }, /* 11 gray */
    { 170, 119,  68 }, /* 12 brown */
    { 170, 255,  68 }, /* 13 lime */
    { 204, 204, 204 }, /* 14 light gray */
    {  34,  68, 119 }  /* 15 deep blue */
};

static uint32_t pack_argb(int r, int g, int b)
{
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void gfx_init_palette(GfxContext *g)
{
    int i;
    if (!g) return;
    for (i = 0; i < 16; ++i) {
        g->palette_argb[i] = pack_argb(ab_default_rgb[i][0],
                                       ab_default_rgb[i][1],
                                       ab_default_rgb[i][2]);
    }
    /* Extended IDE/UI colors 16..31 */
    g->palette_argb[16] = 0x001E293B; /* slate dark */
    g->palette_argb[17] = 0x00263548; /* slate mid */
    g->palette_argb[18] = 0x00334155; /* border */
    g->palette_argb[19] = 0x000F172A; /* dark editor bg */
    g->palette_argb[20] = 0x00E2E8F0; /* light text */
    g->palette_argb[21] = 0x0060A5FA; /* keyword blue */
    g->palette_argb[22] = 0x004ADE80; /* string green */
    g->palette_argb[23] = 0x00FBBF24; /* number amber */
    g->palette_argb[24] = 0x0094A3B8; /* comment gray */
    g->palette_argb[25] = 0x00F87171; /* breakpoint/error red */
    g->palette_argb[26] = 0x001D4ED8; /* selection blue */
    g->palette_argb[27] = 0x00D4D0C8; /* WB3.1 gray */
    g->palette_argb[28] = 0x00808080; /* WB shadow */
    g->palette_argb[29] = 0x000044AA; /* Classic AmigaBASIC blue */
    g->palette_argb[30] = 0x00002266; /* Classic deep blue */
    g->palette_argb[31] = 0x000066CC; /* Classic highlight */
    /* 32..255: 6x6x6 RGB cube + grayscale ramp */
    for (i = 32; i < 256; ++i) {
        if (i >= 248) {
            int gy = (i - 248) * 32;
            if (gy > 255) gy = 255;
            g->palette_argb[i] = pack_argb(gy, gy, gy);
        } else {
            int idx = i - 32;
            int r = ((idx / 36) % 6) * 51;
            int gr = ((idx / 6) % 6) * 51;
            int b = (idx % 6) * 51;
            g->palette_argb[i] = pack_argb(r, gr, b);
        }
    }
}

void gfx_reset_state(GfxContext *g)
{
    int i;
    if (!g) return;
    gfx_init_palette(g);
    g->fg_pen = 1;
    g->bg_pen = 0;
    g->cur_x = 0;
    g->cur_y = 0;
    g->text_row = 0;
    g->text_col = 0;
    g->line_pat = 0xFFFFU;
    g->area_pat_rows = 1;
    g->area_pat[0] = 0xFFFFU;
    for (i = 1; i < 16; ++i) g->area_pat[i] = 0xFFFFU;
    g->area_count = 0;
    g->active_win = 0;
    memset(g->windows, 0, sizeof(g->windows));
    for (i = 0; i < GFX_MAX_OBJECTS; ++i) {
        free(g->objects[i].pixels);
        free(g->objects[i].bg_save);
        memset(&g->objects[i], 0, sizeof(g->objects[i]));
    }
    g->dirty = 0;
    g->draw_ops = 0;
}

GfxContext *gfx_create(int width, int height, int depth)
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

void gfx_destroy(GfxContext *g)
{
    int i;
    if (!g) return;
    for (i = 0; i < GFX_MAX_OBJECTS; ++i) {
        free(g->objects[i].pixels);
        free(g->objects[i].bg_save);
    }
    free(g->fb);
    free(g);
}

int gfx_resize(GfxContext *g, int width, int height, int depth)
{
    uint8_t *nfb;
    if (!g || width <= 0 || height <= 0) return -1;
    nfb = (uint8_t *)calloc((size_t)width * (size_t)height, 1);
    if (!nfb) return -1;
    free(g->fb);
    g->fb = nfb;
    g->width = width;
    g->height = height;
    if (depth > 0) g->depth = depth;
    g->cur_x = 0;
    g->cur_y = 0;
    g->text_row = 0;
    g->text_col = 0;
    return 0;
}

void gfx_set_palette_f(GfxContext *g, int reg, double r, double gr, double b)
{
    int ir, ig, ib;
    if (!g || reg < 0 || reg > 255) return;
    if (r < 0.0) r = 0.0; else if (r > 1.0) r = 1.0;
    if (gr < 0.0) gr = 0.0; else if (gr > 1.0) gr = 1.0;
    if (b < 0.0) b = 0.0; else if (b > 1.0) b = 1.0;
    ir = (int)(r * 255.0 + 0.5);
    ig = (int)(gr * 255.0 + 0.5);
    ib = (int)(b * 255.0 + 0.5);
    g->palette_argb[reg] = pack_argb(ir, ig, ib);
}

static void get_clip(const GfxContext *g, int *x0, int *y0, int *x1, int *y1, int *ox, int *oy)
{
    if (g->active_win > 0 && g->active_win < GFX_MAX_WINDOWS &&
        g->windows[g->active_win].active) {
        const GfxWindow *w = &g->windows[g->active_win];
        *ox = w->inner_x;
        *oy = w->inner_y;
        *x0 = w->inner_x;
        *y0 = w->inner_y;
        *x1 = w->inner_x + w->inner_w - 1;
        *y1 = w->inner_y + w->inner_h - 1;
    } else {
        *ox = 0;
        *oy = 0;
        *x0 = 0;
        *y0 = 0;
        *x1 = g->width - 1;
        *y1 = g->height - 1;
    }
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 >= g->width) *x1 = g->width - 1;
    if (*y1 >= g->height) *y1 = g->height - 1;
}

void gfx_clear(GfxContext *g, int color)
{
    if (!g || !g->fb) return;
    memset(g->fb, (uint8_t)(color & 0xff), (size_t)g->width * (size_t)g->height);
    g->cur_x = 0;
    g->cur_y = 0;
    g->text_row = 0;
    g->text_col = 0;
}

void gfx_clear_win(GfxContext *g, int color)
{
    int x0, y0, x1, y1, ox, oy, y;
    if (!g || !g->fb) return;
    get_clip(g, &x0, &y0, &x1, &y1, &ox, &oy);
    for (y = y0; y <= y1; ++y) {
        memset(g->fb + y * g->width + x0, (uint8_t)(color & 0xff), (size_t)(x1 - x0 + 1));
    }
    g->cur_x = 0;
    g->cur_y = 0;
    g->text_row = 0;
    g->text_col = 0;
    if (g->active_win > 0 && g->active_win < GFX_MAX_WINDOWS && g->windows[g->active_win].active) {
        g->windows[g->active_win].cur_x = 0;
        g->windows[g->active_win].cur_y = 0;
    }
}

void gfx_plot_raw(GfxContext *g, int x, int y, uint8_t color)
{
    if (!g || !g->fb) return;
    if (x < 0 || y < 0 || x >= g->width || y >= g->height) return;
    g->fb[y * g->width + x] = color;
}

void gfx_pset(GfxContext *g, int x, int y, int color)
{
    int x0, y0, x1, y1, ox, oy;
    if (!g || !g->fb) return;
    get_clip(g, &x0, &y0, &x1, &y1, &ox, &oy);
    g->cur_x = x;
    g->cur_y = y;
    x += ox;
    y += oy;
    if (x < x0 || y < y0 || x > x1 || y > y1) return;
    g->fb[y * g->width + x] = (uint8_t)(color & 0xff);
}

int gfx_point(const GfxContext *g, int x, int y)
{
    int x0, y0, x1, y1, ox, oy;
    if (!g || !g->fb) return -1;
    get_clip(g, &x0, &y0, &x1, &y1, &ox, &oy);
    x += ox;
    y += oy;
    if (x < x0 || y < y0 || x > x1 || y > y1) return -1;
    return (int)g->fb[y * g->width + x];
}

void gfx_fill_rect_raw(GfxContext *g, int x, int y, int w, int h, uint8_t color)
{
    int yy, x0, x1, y0, y1;
    if (!g || !g->fb || w <= 0 || h <= 0) return;
    x0 = x < 0 ? 0 : x;
    y0 = y < 0 ? 0 : y;
    x1 = x + w;
    y1 = y + h;
    if (x1 > g->width) x1 = g->width;
    if (y1 > g->height) y1 = g->height;
    if (x0 >= x1 || y0 >= y1) return;
    for (yy = y0; yy < y1; ++yy) {
        memset(g->fb + yy * g->width + x0, color, (size_t)(x1 - x0));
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

static void plot_clipped_abs(GfxContext *g, int ax, int ay, int x0, int y0, int x1, int y1, uint8_t c)
{
    if (ax >= x0 && ay >= y0 && ax <= x1 && ay <= y1) {
        g->fb[ay * g->width + ax] = c;
    }
}

void gfx_line(GfxContext *g, int lx0, int ly0, int lx1, int ly1, int color, int style)
{
    int cx0, cy0, cx1, cy1, ox, oy;
    uint8_t c = (uint8_t)(color & 0xff);
    if (!g || !g->fb) return;
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);

    if (style == 1 || style == 2) {
        int x0 = lx0 < lx1 ? lx0 : lx1;
        int x1 = lx0 > lx1 ? lx0 : lx1;
        int y0 = ly0 < ly1 ? ly0 : ly1;
        int y1 = ly0 > ly1 ? ly0 : ly1;
        int x, y;
        if (style == 2) {
            for (y = y0; y <= y1; ++y) {
                int ay = y + oy;
                if (ay < cy0 || ay > cy1) continue;
                int ax0 = x0 + ox, ax1 = x1 + ox;
                if (ax0 < cx0) ax0 = cx0;
                if (ax1 > cx1) ax1 = cx1;
                if (ax0 <= ax1) memset(g->fb + ay * g->width + ax0, c, (size_t)(ax1 - ax0 + 1));
            }
        } else {
            for (x = x0; x <= x1; ++x) {
                plot_clipped_abs(g, x + ox, y0 + oy, cx0, cy0, cx1, cy1, c);
                plot_clipped_abs(g, x + ox, y1 + oy, cx0, cy0, cx1, cy1, c);
            }
            for (y = y0; y <= y1; ++y) {
                plot_clipped_abs(g, x0 + ox, y + oy, cx0, cy0, cx1, cy1, c);
                plot_clipped_abs(g, x1 + ox, y + oy, cx0, cy0, cx1, cy1, c);
            }
        }
    } else {
        int x0 = lx0, y0 = ly0, x1 = lx1, y1 = ly1;
        int dx = x1 > x0 ? (x1 - x0) : (x0 - x1);
        int sx = x0 < x1 ? 1 : -1;
        int dy = -(y1 > y0 ? (y1 - y0) : (y0 - y1));
        int sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        int bit = 15;
        for (;;) {
            if ((g->line_pat >> bit) & 1U) {
                plot_clipped_abs(g, x0 + ox, y0 + oy, cx0, cy0, cx1, cy1, c);
            }
            bit = (bit - 1) & 15;
            if (x0 == x1 && y0 == y1) break;
            {
                int e2 = 2 * err;
                if (e2 >= dy) { err += dy; x0 += sx; }
                if (e2 <= dx) { err += dx; y0 += sy; }
            }
        }
    }
    g->cur_x = lx1;
    g->cur_y = ly1;
}

void gfx_circle(GfxContext *g, int cx, int cy, int r, int color,
                double start_rad, double end_rad, double aspect)
{
    int cx0, cy0, cx1, cy1, ox, oy;
    uint8_t c = (uint8_t)(color & 0xff);
    int steps, i;
    double two_pi = 6.28318530717958647692;
    double s_ang, e_ang;
    int rx, ry;
    if (!g || !g->fb || r < 0) return;
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);

    if (aspect <= 0.0) aspect = 1.0;
    if (aspect < 1.0) {
        rx = r;
        ry = (int)(r * aspect + 0.5);
    } else {
        rx = (int)(r / aspect + 0.5);
        ry = r;
    }
    if (rx <= 0 && ry <= 0) {
        plot_clipped_abs(g, cx + ox, cy + oy, cx0, cy0, cx1, cy1, c);
        return;
    }

    s_ang = start_rad;
    e_ang = end_rad;
    if (s_ang < 0.0) s_ang = ab_fabs(s_ang);
    if (e_ang < 0.0) e_ang = ab_fabs(e_ang);
    if (s_ang == 0.0 && e_ang == 0.0) {
        e_ang = two_pi;
    } else if (e_ang < s_ang) {
        e_ang += two_pi;
    }

    steps = (rx > ry ? rx : ry) * 8;
    if (steps < 32) steps = 32;
    if (steps > 2048) steps = 2048;

    for (i = 0; i <= steps; ++i) {
        double a = s_ang + (e_ang - s_ang) * ((double)i / (double)steps);
        int px = cx + (int)((double)rx * ab_cos(a) + (ab_cos(a) >= 0 ? 0.5 : -0.5));
        int py = cy - (int)((double)ry * ab_sin(a) + (ab_sin(a) >= 0 ? 0.5 : -0.5));
        plot_clipped_abs(g, px + ox, py + oy, cx0, cy0, cx1, cy1, c);
    }
    if (start_rad < 0.0) {
        int px = cx + (int)((double)rx * ab_cos(ab_fabs(start_rad)));
        int py = cy - (int)((double)ry * ab_sin(ab_fabs(start_rad)));
        gfx_line(g, cx, cy, px, py, color, 0);
    }
    if (end_rad < 0.0) {
        int px = cx + (int)((double)rx * ab_cos(ab_fabs(end_rad)));
        int py = cy - (int)((double)ry * ab_sin(ab_fabs(end_rad)));
        gfx_line(g, cx, cy, px, py, color, 0);
    }
    g->cur_x = cx;
    g->cur_y = cy;
}

typedef struct FloodSpan { int x, y; } FloodSpan;

void gfx_paint(GfxContext *g, int sx, int sy, int fill_c, int border_c)
{
    int cx0, cy0, cx1, cy1, ox, oy;
    uint8_t fc = (uint8_t)(fill_c & 0xff);
    uint8_t seed;
    uint8_t *fb;
    int w;
    size_t cap, sp = 0;
    FloodSpan *stk;

    if (!g || !g->fb) return;
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);
    sx += ox;
    sy += oy;
    if (sx < cx0 || sy < cy0 || sx > cx1 || sy > cy1) return;

    fb = g->fb;
    w = g->width;
    seed = fb[sy * w + sx];
    if (border_c >= 0) {
        uint8_t bc = (uint8_t)(border_c & 0xff);
        if (seed == bc || seed == fc) return;
    } else {
        if (seed == fc) return;
    }

    cap = 4096;
    stk = (FloodSpan *)malloc(cap * sizeof(FloodSpan));
    if (!stk) return;
    stk[sp].x = sx;
    stk[sp].y = sy;
    sp++;

    while (sp > 0) {
        int x, y, xl, xr;
        int span_up = 0, span_dn = 0;
        sp--;
        x = stk[sp].x;
        y = stk[sp].y;

        if (y < cy0 || y > cy1 || x < cx0 || x > cx1) continue;
        if (border_c >= 0) {
            uint8_t bc = (uint8_t)(border_c & 0xff);
            if (fb[y * w + x] == bc || fb[y * w + x] == fc) continue;
            xl = x;
            while (xl > cx0 && fb[y * w + (xl - 1)] != bc && fb[y * w + (xl - 1)] != fc) xl--;
            xr = x;
            while (xr < cx1 && fb[y * w + (xr + 1)] != bc && fb[y * w + (xr + 1)] != fc) xr++;
        } else {
            if (fb[y * w + x] != seed) continue;
            xl = x;
            while (xl > cx0 && fb[y * w + (xl - 1)] == seed) xl--;
            xr = x;
            while (xr < cx1 && fb[y * w + (xr + 1)] == seed) xr++;
        }

        memset(fb + y * w + xl, fc, (size_t)(xr - xl + 1));

        for (x = xl; x <= xr; ++x) {
            if (y > cy0) {
                uint8_t p = fb[(y - 1) * w + x];
                int match = (border_c >= 0) ? (p != (uint8_t)(border_c & 0xff) && p != fc) : (p == seed);
                if (match && !span_up) {
                    if (sp >= cap) {
                        size_t ncap = cap * 2;
                        FloodSpan *tmp = (FloodSpan *)realloc(stk, ncap * sizeof(FloodSpan));
                        if (!tmp) break;
                        stk = tmp;
                        cap = ncap;
                    }
                    stk[sp].x = x;
                    stk[sp].y = y - 1;
                    sp++;
                    span_up = 1;
                } else if (!match) {
                    span_up = 0;
                }
            }
            if (y < cy1) {
                uint8_t p = fb[(y + 1) * w + x];
                int match = (border_c >= 0) ? (p != (uint8_t)(border_c & 0xff) && p != fc) : (p == seed);
                if (match && !span_dn) {
                    if (sp >= cap) {
                        size_t ncap = cap * 2;
                        FloodSpan *tmp = (FloodSpan *)realloc(stk, ncap * sizeof(FloodSpan));
                        if (!tmp) break;
                        stk = tmp;
                        cap = ncap;
                    }
                    stk[sp].x = x;
                    stk[sp].y = y + 1;
                    sp++;
                    span_dn = 1;
                } else if (!match) {
                    span_dn = 0;
                }
            }
        }
    }
    free(stk);
}

void gfx_area_add(GfxContext *g, int x, int y)
{
    if (!g) return;
    if (g->area_count < GFX_MAX_AREA_PTS) {
        g->area_xs[g->area_count] = x;
        g->area_ys[g->area_count] = y;
        g->area_count++;
    }
}

void gfx_area_fill(GfxContext *g, int mode)
{
    int n, i, j, y, min_y, max_y;
    int cx0, cy0, cx1, cy1, ox, oy;
    int nodes[GFX_MAX_AREA_PTS];
    uint8_t fg;
    if (!g || !g->fb) return;
    n = g->area_count;
    g->area_count = 0;
    if (n < 3) return;
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);
    fg = (uint8_t)(g->fg_pen & 0xff);

    min_y = max_y = g->area_ys[0] + oy;
    for (i = 1; i < n; ++i) {
        int py = g->area_ys[i] + oy;
        if (py < min_y) min_y = py;
        if (py > max_y) max_y = py;
    }
    if (min_y < cy0) min_y = cy0;
    if (max_y > cy1) max_y = cy1;

    for (y = min_y; y <= max_y; ++y) {
        int nn = 0;
        j = n - 1;
        for (i = 0; i < n; ++i) {
            int yi = g->area_ys[i] + oy;
            int yj = g->area_ys[j] + oy;
            int xi = g->area_xs[i] + ox;
            int xj = g->area_xs[j] + ox;
            if ((yi < y && yj >= y) || (yj < y && yi >= y)) {
                nodes[nn++] = xi + (int)((double)(y - yi) / (double)(yj - yi) * (double)(xj - xi));
                if (nn >= GFX_MAX_AREA_PTS) break;
            }
            j = i;
        }
        /* Insertion sort intersections */
        for (i = 1; i < nn; ++i) {
            int key = nodes[i], k = i - 1;
            while (k >= 0 && nodes[k] > key) { nodes[k + 1] = nodes[k]; k--; }
            nodes[k + 1] = key;
        }
        for (i = 0; i + 1 < nn; i += 2) {
            int xs = nodes[i];
            int xe = nodes[i + 1];
            int x;
            uint16_t pat = (g->area_pat_rows > 0) ? g->area_pat[y % g->area_pat_rows] : 0xFFFFU;
            if (xs < cx0) xs = cx0;
            if (xe > cx1) xe = cx1;
            for (x = xs; x <= xe; ++x) {
                if ((pat >> (15 - (x & 15))) & 1U) {
                    if (mode == 1) g->fb[y * g->width + x] ^= fg;
                    else g->fb[y * g->width + x] = fg;
                }
            }
        }
    }
}

void gfx_scroll(GfxContext *g, int x1, int y1, int x2, int y2, int dx, int dy)
{
    int cx0, cy0, cx1, cy1, ox, oy;
    int rx0, ry0, rx1, ry1, rw, rh, y;
    uint8_t *tmp;
    uint8_t bg;
    if (!g || !g->fb) return;
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);
    bg = (uint8_t)(g->bg_pen & 0xff);

    rx0 = (x1 < x2 ? x1 : x2) + ox;
    rx1 = (x1 > x2 ? x1 : x2) + ox;
    ry0 = (y1 < y2 ? y1 : y2) + oy;
    ry1 = (y1 > y2 ? y1 : y2) + oy;
    if (rx0 < cx0) rx0 = cx0;
    if (ry0 < cy0) ry0 = cy0;
    if (rx1 > cx1) rx1 = cx1;
    if (ry1 > cy1) ry1 = cy1;
    rw = rx1 - rx0 + 1;
    rh = ry1 - ry0 + 1;
    if (rw <= 0 || rh <= 0) return;

    tmp = (uint8_t *)malloc((size_t)rw * (size_t)rh);
    if (!tmp) return;
    memset(tmp, bg, (size_t)rw * (size_t)rh);

    for (y = 0; y < rh; ++y) {
        int ny = y + dy;
        if (ny < 0 || ny >= rh) continue;
        {
            int x;
            for (x = 0; x < rw; ++x) {
                int nx = x + dx;
                if (nx < 0 || nx >= rw) continue;
                tmp[ny * rw + nx] = g->fb[(ry0 + y) * g->width + (rx0 + x)];
            }
        }
    }
    for (y = 0; y < rh; ++y) {
        memcpy(g->fb + (ry0 + y) * g->width + rx0, tmp + y * rw, (size_t)rw);
    }
    free(tmp);
}

void gfx_get_bob(const GfxContext *g, int x1, int y1, int x2, int y2,
                 int16_t *arr, size_t len, int *err)
{
    int ox, oy, cx0, cy0, cx1, cy1;
    int rx0, ry0, rx1, ry1, bw, bh, y, x;
    if (err) *err = 0;
    if (!g || !g->fb || !arr) { if (err) *err = 1; return; }
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);
    rx0 = (x1 < x2 ? x1 : x2) + ox;
    rx1 = (x1 > x2 ? x1 : x2) + ox;
    ry0 = (y1 < y2 ? y1 : y2) + oy;
    ry1 = (y1 > y2 ? y1 : y2) + oy;
    bw = rx1 - rx0 + 1;
    bh = ry1 - ry0 + 1;
    if (bw <= 0 || bh <= 0 || len < (size_t)(4 + bw * bh)) {
        if (err) *err = 1;
        return;
    }
    arr[0] = (int16_t)bw;
    arr[1] = (int16_t)bh;
    arr[2] = 0;
    arr[3] = 0;
    for (y = 0; y < bh; ++y) {
        for (x = 0; x < bw; ++x) {
            int ax = rx0 + x, ay = ry0 + y;
            uint8_t px = 0;
            if (ax >= 0 && ay >= 0 && ax < g->width && ay < g->height) {
                px = g->fb[ay * g->width + ax];
            }
            arr[4 + y * bw + x] = (int16_t)px;
        }
    }
}

void gfx_put_bob(GfxContext *g, int x, int y, const int16_t *arr,
                 size_t len, int mode, int *err)
{
    int ox, oy, cx0, cy0, cx1, cy1;
    int bw, bh, dy, dx;
    if (err) *err = 0;
    if (!g || !g->fb || !arr || len < 4) { if (err) *err = 1; return; }
    bw = arr[0];
    bh = arr[1];
    if (bw <= 0 || bh <= 0 || len < (size_t)(4 + bw * bh)) {
        if (err) *err = 1;
        return;
    }
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);
    for (dy = 0; dy < bh; ++dy) {
        int ay = y + dy + oy;
        if (ay < cy0 || ay > cy1) continue;
        for (dx = 0; dx < bw; ++dx) {
            int ax = x + dx + ox;
            uint8_t src, *dst;
            if (ax < cx0 || ax > cx1) continue;
            src = (uint8_t)(arr[4 + dy * bw + dx] & 0xff);
            dst = &g->fb[ay * g->width + ax];
            switch (mode) {
            case 0: *dst = src; break;                  /* PSET */
            case 1: *dst = (uint8_t)(~src); break;      /* PRESET */
            case 2: *dst = (uint8_t)(*dst & src); break;/* AND */
            case 3: *dst = (uint8_t)(*dst | src); break;/* OR */
            case 4:
            default: *dst = (uint8_t)(*dst ^ src); break;/* XOR */
            }
        }
    }
}

void gfx_open_window(GfxContext *g, int id, int x1, int y1, int x2, int y2, const char *title)
{
    GfxWindow *w;
    int wx0, wy0, wx1, wy1;
    if (!g || id < 1 || id >= GFX_MAX_WINDOWS) return;
    wx0 = x1 < x2 ? x1 : x2;
    wx1 = x1 > x2 ? x1 : x2;
    wy0 = y1 < y2 ? y1 : y2;
    wy1 = y1 > y2 ? y1 : y2;
    if (wx0 < 0) wx0 = 0;
    if (wy0 < 0) wy0 = 0;
    if (wx1 >= g->width) wx1 = g->width - 1;
    if (wy1 >= g->height) wy1 = g->height - 1;
    w = &g->windows[id];
    memset(w, 0, sizeof(*w));
    w->active = 1;
    w->x = wx0;
    w->y = wy0;
    w->w = wx1 - wx0 + 1;
    w->h = wy1 - wy0 + 1;
    w->inner_x = wx0 + 2;
    w->inner_y = wy0 + 12;
    w->inner_w = w->w - 4;
    w->inner_h = w->h - 14;
    if (w->inner_w < 1) { w->inner_x = wx0; w->inner_w = w->w; }
    if (w->inner_h < 1) { w->inner_y = wy0; w->inner_h = w->h; }
    snprintf(w->title, sizeof(w->title), "%s", title ? title : "");

    gfx_fill_rect_raw(g, w->x, w->y, w->w, w->h, (uint8_t)(g->bg_pen & 0xff));
    gfx_rect_raw(g, w->x, w->y, w->w, w->h, 1);
    if (w->h >= 12) {
        gfx_fill_rect_raw(g, w->x + 1, w->y + 1, w->w - 2, 10, 1);
        gfx_draw_text_raw(g, w->x + 4, w->y + 2, w->title, (uint8_t)(g->bg_pen & 0xff), 1, 0);
    }
    g->active_win = id;
    g->text_row = 0;
    g->text_col = 0;
}

void gfx_close_window(GfxContext *g, int id)
{
    if (!g || id < 1 || id >= GFX_MAX_WINDOWS) return;
    memset(&g->windows[id], 0, sizeof(GfxWindow));
    if (g->active_win == id) g->active_win = 0;
}

void gfx_draw_char_raw(GfxContext *g, int x, int y, unsigned char ch,
                       uint8_t fg, uint8_t bg, int use_bg)
{
    const unsigned char *glyph;
    int r, c;
    if (!g || !g->fb) return;
    if (ch < 32 || ch > 126) ch = ' ';
    glyph = ab_font8x8[ch - 32];
    for (r = 0; r < 8; ++r) {
        int py = y + r;
        unsigned char bits;
        if (py < 0 || py >= g->height) continue;
        bits = glyph[r];
        for (c = 0; c < 8; ++c) {
            int px = x + c;
            if (px < 0 || px >= g->width) continue;
            if (bits & (0x80 >> c)) {
                g->fb[py * g->width + px] = fg;
            } else if (use_bg) {
                g->fb[py * g->width + px] = bg;
            }
        }
    }
}

void gfx_draw_text_raw(GfxContext *g, int x, int y, const char *s,
                       uint8_t fg, uint8_t bg, int use_bg)
{
    int cx = x;
    if (!g || !s) return;
    while (*s) {
        gfx_draw_char_raw(g, cx, y, (unsigned char)*s++, fg, bg, use_bg);
        cx += 8;
    }
}

void gfx_print_str(GfxContext *g, const char *s, size_t len)
{
    int cx0, cy0, cx1, cy1, ox, oy;
    int cols, rows;
    size_t i;
    if (!g || !g->fb || !s) return;
    get_clip(g, &cx0, &cy0, &cx1, &cy1, &ox, &oy);
    cols = (cx1 - cx0 + 1) / 8;
    rows = (cy1 - cy0 + 1) / 8;
    if (cols < 1) cols = 1;
    if (rows < 1) rows = 1;

    for (i = 0; i < len; ++i) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '\r') {
            g->text_col = 0;
        } else if (ch == '\n') {
            g->text_col = 0;
            g->text_row++;
        } else if (ch == '\t') {
            g->text_col = (g->text_col + 8) & ~7;
        } else {
            int px = cx0 + g->text_col * 8;
            int py = cy0 + g->text_row * 8;
            gfx_draw_char_raw(g, px, py, ch,
                              (uint8_t)(g->fg_pen & 0xff),
                              (uint8_t)(g->bg_pen & 0xff), 1);
            g->text_col++;
        }
        if (g->text_col >= cols) {
            g->text_col = 0;
            g->text_row++;
        }
        if (g->text_row >= rows) {
            gfx_scroll(g, cx0 - ox, cy0 - oy, cx1 - ox, cy1 - oy, 0, -8);
            g->text_row = rows - 1;
        }
    }
}

static void obj_restore_bg(GfxContext *g, GfxObject *o)
{
    int y, x;
    if (!o->has_bg || !o->bg_save) return;
    for (y = 0; y < o->h; ++y) {
        int ay = o->bg_y + y;
        if (ay < 0 || ay >= g->height) continue;
        for (x = 0; x < o->w; ++x) {
            int ax = o->bg_x + x;
            if (ax < 0 || ax >= g->width) continue;
            g->fb[ay * g->width + ax] = o->bg_save[y * o->w + x];
        }
    }
    o->has_bg = 0;
}

static void obj_save_and_draw(GfxContext *g, GfxObject *o)
{
    int ix = (int)(o->x + 0.5);
    int iy = (int)(o->y + 0.5);
    int y, x;
    if (!o->active || !o->visible || !o->pixels || o->w <= 0 || o->h <= 0) return;
    if (!o->bg_save) {
        o->bg_save = (uint8_t *)malloc((size_t)o->w * (size_t)o->h);
        if (!o->bg_save) return;
    }
    o->bg_x = ix;
    o->bg_y = iy;
    for (y = 0; y < o->h; ++y) {
        int ay = iy + y;
        for (x = 0; x < o->w; ++x) {
            int ax = ix + x;
            if (ax >= 0 && ay >= 0 && ax < g->width && ay < g->height) {
                o->bg_save[y * o->w + x] = g->fb[ay * g->width + ax];
                uint8_t p = o->pixels[y * o->w + x];
                if (p != 0) g->fb[ay * g->width + ax] = p;
            } else {
                o->bg_save[y * o->w + x] = 0;
            }
        }
    }
    o->has_bg = 1;
}

void gfx_objects_step(GfxContext *g, double dt)
{
    int i;
    if (!g || !g->fb) return;
    /* Erase old backgrounds in reverse order */
    for (i = GFX_MAX_OBJECTS - 1; i >= 1; --i) {
        if (g->objects[i].has_bg) obj_restore_bg(g, &g->objects[i]);
    }
    /* Integrate motion */
    if (dt > 0.0) {
        for (i = 1; i < GFX_MAX_OBJECTS; ++i) {
            GfxObject *o = &g->objects[i];
            if (o->active && o->moving) {
                o->vx += o->ax * dt;
                o->vy += o->ay * dt;
                o->x += o->vx * dt;
                o->y += o->vy * dt;
            }
        }
    }
    /* Save new backgrounds and draw visible objects */
    for (i = 1; i < GFX_MAX_OBJECTS; ++i) {
        if (g->objects[i].active && g->objects[i].visible) {
            obj_save_and_draw(g, &g->objects[i]);
        }
    }
}

int gfx_object_hit(const GfxContext *g, int id)
{
    const GfxObject *a, *b;
    int i;
    if (!g || id < 1 || id >= GFX_MAX_OBJECTS) return 0;
    a = &g->objects[id];
    if (!a->active || !a->visible) return 0;
    for (i = 1; i < GFX_MAX_OBJECTS; ++i) {
        if (i == id) continue;
        b = &g->objects[i];
        if (!b->active || !b->visible) continue;
        if (a->x < b->x + b->w && a->x + a->w > b->x &&
            a->y < b->y + b->h && a->y + a->h > b->y) {
            return i;
        }
    }
    return 0;
}

int gfx_save_ppm(const GfxContext *g, const char *path)
{
    FILE *fp;
    int i, total;
    uint8_t *row;
    if (!g || !g->fb || !path) return -1;
    fp = fopen(path, "wb");
    if (!fp) return -1;
    fprintf(fp, "P6\n%d %d\n255\n", g->width, g->height);
    row = (uint8_t *)malloc((size_t)g->width * 3U);
    if (!row) { fclose(fp); return -1; }
    total = g->height;
    for (i = 0; i < total; ++i) {
        int x;
        const uint8_t *src = g->fb + i * g->width;
        for (x = 0; x < g->width; ++x) {
            uint32_t c = g->palette_argb[src[x]];
            row[x * 3]     = (uint8_t)((c >> 16) & 0xff);
            row[x * 3 + 1] = (uint8_t)((c >> 8) & 0xff);
            row[x * 3 + 2] = (uint8_t)(c & 0xff);
        }
        fwrite(row, 1, (size_t)g->width * 3U, fp);
    }
    free(row);
    fclose(fp);
    return 0;
}

void gfx_mark_dirty(GfxContext *g, int immediate)
{
    if (!g) return;
    g->dirty = 1;
    if (!g->open) return;
    if (immediate) {
        gfx_plat_present(g);
        g->dirty = 0;
        g->draw_ops = 0;
    } else {
        g->draw_ops++;
        if (g->draw_ops >= 256) {
            gfx_plat_present(g);
            g->dirty = 0;
            g->draw_ops = 0;
        }
    }
}
