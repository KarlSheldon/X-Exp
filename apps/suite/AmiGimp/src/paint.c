#include "ag.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Fast Integer Pixel Blending (MC68060-optimized) ---- */

/* Exact division-free rounding divide by 255 for 0 <= x <= 65025 (huge MC68060 speedup) */
#define AG_DIV255(x) ((((uint32_t)(x) + 128U) + (((uint32_t)(x) + 128U) >> 8)) >> 8)

uint32_t ag_blend_pixel(uint32_t dst, uint32_t src, AgBlendMode mode, int opacity)
{
    uint32_t src_a = src >> 24;
    uint32_t sa;
    uint32_t da = (dst >> 24) & 0xFFU;
    uint32_t sr = (src >> 16) & 0xFFU, sg = (src >> 8) & 0xFFU, sb = src & 0xFFU;
    uint32_t dr = (dst >> 16) & 0xFFU, dg = (dst >> 8) & 0xFFU, db = dst & 0xFFU;
    uint32_t rr, rg, rb, out_a, inv_sa;

    if (src_a == 0U || opacity <= 0) {
        if (mode == AG_BLEND_OVERWRITE) return src & 0x00FFFFFFU;
        return dst;
    }
    if (opacity >= 255) {
        if (mode == AG_BLEND_NORMAL && src_a == 255U) return src;
        sa = src_a;
    } else {
        sa = AG_DIV255(src_a * (uint32_t)opacity);
    }

    /* GIMP 3.2 Overwrite Paint Mode: replaces destination color/alpha directly */
    if (mode == AG_BLEND_OVERWRITE) {
        return (sa << 24) | (sr << 16) | (sg << 8) | sb;
    }
    if (sa == 0U) return dst;

    switch (mode) {
    case AG_BLEND_MULTIPLY:
        rr = AG_DIV255(sr * dr);
        rg = AG_DIV255(sg * dg);
        rb = AG_DIV255(sb * db);
        break;
    case AG_BLEND_SCREEN:
        rr = 255U - AG_DIV255((255U - sr) * (255U - dr));
        rg = 255U - AG_DIV255((255U - sg) * (255U - dg));
        rb = 255U - AG_DIV255((255U - sb) * (255U - db));
        break;
    case AG_BLEND_OVERLAY:
        rr = (dr < 128U) ? AG_DIV255(2U * sr * dr) : (255U - AG_DIV255(2U * (255U - sr) * (255U - dr)));
        rg = (dg < 128U) ? AG_DIV255(2U * sg * dg) : (255U - AG_DIV255(2U * (255U - sg) * (255U - dg)));
        rb = (db < 128U) ? AG_DIV255(2U * sb * db) : (255U - AG_DIV255(2U * (255U - sb) * (255U - db)));
        break;
    case AG_BLEND_DARKEN:
        rr = sr < dr ? sr : dr;
        rg = sg < dg ? sg : dg;
        rb = sb < db ? sb : db;
        break;
    case AG_BLEND_LIGHTEN:
        rr = sr > dr ? sr : dr;
        rg = sg > dg ? sg : dg;
        rb = sb > db ? sb : db;
        break;
    case AG_BLEND_DIFFERENCE:
        rr = sr > dr ? (sr - dr) : (dr - sr);
        rg = sg > dg ? (sg - dg) : (dg - sg);
        rb = sb > db ? (sb - db) : (db - sb);
        break;
    case AG_BLEND_ADDITION:
        rr = sr + dr; if (rr > 255U) rr = 255U;
        rg = sg + dg; if (rg > 255U) rg = 255U;
        rb = sb + db; if (rb > 255U) rb = 255U;
        break;
    case AG_BLEND_SUBTRACT:
        rr = dr > sr ? (dr - sr) : 0U;
        rg = dg > sg ? (dg - sg) : 0U;
        rb = db > sb ? (db - sb) : 0U;
        break;
    case AG_BLEND_NORMAL:
    default:
        rr = sr; rg = sg; rb = sb;
        break;
    }

    if (da == 0U) {
        return (sa << 24) | (rr << 16) | (rg << 8) | rb;
    }
    if (sa == 255U) {
        return 0xFF000000U | (rr << 16) | (rg << 8) | rb;
    }

    inv_sa = 255U - sa;
    out_a = sa + AG_DIV255(da * inv_sa);
    if (out_a == 0U) return 0U;
    rr = AG_DIV255(rr * sa + dr * inv_sa);
    rg = AG_DIV255(rg * sa + dg * inv_sa);
    rb = AG_DIV255(rb * sa + db * inv_sa);
    return (out_a << 24) | (rr << 16) | (rg << 8) | rb;
}

/* ---- Selection Mask Helpers ---- */

void ag_sel_clear(AgImage *img)
{
    if (!img || !img->sel.mask) return;
    memset(img->sel.mask, 0, (size_t)img->w * (size_t)img->h);
    img->sel.active = 0;
}

void ag_sel_all(AgImage *img)
{
    if (!img || !img->sel.mask) return;
    memset(img->sel.mask, 255, (size_t)img->w * (size_t)img->h);
    img->sel.active = 1;
    img->sel.x0 = 0;
    img->sel.y0 = 0;
    img->sel.x1 = img->w - 1;
    img->sel.y1 = img->h - 1;
}

void ag_sel_invert(AgImage *img)
{
    size_t n, i;
    int any = 0;
    if (!img || !img->sel.mask) return;
    n = (size_t)img->w * (size_t)img->h;
    for (i = 0; i < n; i++) {
        img->sel.mask[i] = (uint8_t)(255U - img->sel.mask[i]);
        if (img->sel.mask[i]) any = 1;
    }
    img->sel.active = any;
    img->sel.x0 = 0; img->sel.y0 = 0;
    img->sel.x1 = img->w - 1; img->sel.y1 = img->h - 1;
}

void ag_sel_rect(AgImage *img, int x0, int y0, int x1, int y1)
{
    int y;
    if (!img || !img->sel.mask) return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    x0 = ag_clamp(x0, 0, img->w - 1);
    y0 = ag_clamp(y0, 0, img->h - 1);
    x1 = ag_clamp(x1, 0, img->w - 1);
    y1 = ag_clamp(y1, 0, img->h - 1);
    ag_sel_clear(img);
    for (y = y0; y <= y1; y++) {
        memset(img->sel.mask + (size_t)y * (size_t)img->w + (size_t)x0, 255, (size_t)(x1 - x0 + 1));
    }
    img->sel.active = 1;
    img->sel.x0 = x0; img->sel.y0 = y0;
    img->sel.x1 = x1; img->sel.y1 = y1;
}

void ag_sel_ellipse(AgImage *img, int x0, int y0, int x1, int y1)
{
    int y, x, cx, cy, rx, ry;
    if (!img || !img->sel.mask) return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    x0 = ag_clamp(x0, 0, img->w - 1);
    y0 = ag_clamp(y0, 0, img->h - 1);
    x1 = ag_clamp(x1, 0, img->w - 1);
    y1 = ag_clamp(y1, 0, img->h - 1);
    ag_sel_clear(img);
    cx = (x0 + x1) / 2; cy = (y0 + y1) / 2;
    rx = (x1 - x0) / 2; ry = (y1 - y0) / 2;
    if (rx < 1) rx = 1;
    if (ry < 1) ry = 1;
    for (y = y0; y <= y1; y++) {
        double dy = (double)(y - cy) / (double)ry;
        for (x = x0; x <= x1; x++) {
            double dx = (double)(x - cx) / (double)rx;
            if (dx * dx + dy * dy <= 1.0) {
                img->sel.mask[(size_t)y * (size_t)img->w + (size_t)x] = 255;
            }
        }
    }
    img->sel.active = 1;
    img->sel.x0 = x0; img->sel.y0 = y0;
    img->sel.x1 = x1; img->sel.y1 = y1;
}

static int color_dist(uint32_t a, uint32_t b)
{
    int dr = abs((int)((a >> 16) & 0xFFU) - (int)((b >> 16) & 0xFFU));
    int dg = abs((int)((a >> 8)  & 0xFFU) - (int)((b >> 8)  & 0xFFU));
    int db = abs((int)(a & 0xFFU)         - (int)(b & 0xFFU));
    int da = abs((int)((a >> 24) & 0xFFU) - (int)((b >> 24) & 0xFFU));
    return (dr + dg + db + da) / 3;
}

void ag_sel_wand(AgImage *img, int sx, int sy, int tolerance)
{
    int w, h, head = 0, tail = 0;
    int *qx, *qy;
    uint32_t seed;
    int minx, miny, maxx, maxy;
    if (!img || !img->composite || !img->sel.mask) return;
    w = img->w; h = img->h;
    if (sx < 0 || sy < 0 || sx >= w || sy >= h) return;

    ag_sel_clear(img);
    qx = (int *)malloc((size_t)w * (size_t)h * sizeof(int));
    qy = (int *)malloc((size_t)w * (size_t)h * sizeof(int));
    if (!qx || !qy) { free(qx); free(qy); return; }

    seed = img->composite[(size_t)sy * (size_t)w + (size_t)sx];
    img->sel.mask[(size_t)sy * (size_t)w + (size_t)sx] = 255;
    qx[tail] = sx; qy[tail] = sy; tail++;
    minx = maxx = sx; miny = maxy = sy;

    while (head < tail) {
        int cx = qx[head], cy = qy[head];
        static const int dx[4] = { 1, -1, 0, 0 };
        static const int dy[4] = { 0, 0, 1, -1 };
        int k;
        head++;
        for (k = 0; k < 4; k++) {
            int nx = cx + dx[k], ny = cy + dy[k];
            size_t idx;
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            idx = (size_t)ny * (size_t)w + (size_t)nx;
            if (img->sel.mask[idx]) continue;
            if (color_dist(img->composite[idx], seed) <= tolerance) {
                img->sel.mask[idx] = 255;
                qx[tail] = nx; qy[tail] = ny; tail++;
                if (nx < minx) minx = nx;
                if (nx > maxx) maxx = nx;
                if (ny < miny) miny = ny;
                if (ny > maxy) maxy = ny;
            }
        }
    }
    free(qx); free(qy);
    img->sel.active = 1;
    img->sel.x0 = minx; img->sel.y0 = miny;
    img->sel.x1 = maxx; img->sel.y1 = maxy;
}

/* ---- Brush / Paint Tools ---- */

static int brush_dab_alpha(AgBrushShape shape, int dx, int dy, int r, int hardness)
{
    int dist2 = dx * dx + dy * dy;
    int r2 = r * r;
    if (r <= 1) return (dx == 0 && dy == 0) ? 255 : 0;

    switch (shape) {
    case AG_BRUSH_ROUND_HARD:
        return (dist2 <= r2) ? 255 : 0;
    case AG_BRUSH_SQUARE:
        return (abs(dx) <= r && abs(dy) <= r) ? 255 : 0;
    case AG_BRUSH_CALLIGRAPHY:
        return (abs(dx + dy) <= (r / 3 + 1) && abs(dx - dy) <= r) ? 255 : 0;
    case AG_BRUSH_STAR:
        if (abs(dx) <= 1 && abs(dy) <= r) return 255;
        if (abs(dy) <= 1 && abs(dx) <= r) return 255;
        if (abs(abs(dx) - abs(dy)) <= 1 && abs(dx) <= (r * 3) / 4) return 200;
        return 0;
    case AG_BRUSH_CROSSHATCH:
        if (dist2 > r2) return 0;
        return (((dx + dy) & 3) == 0 || ((dx - dy) & 3) == 0) ? 220 : 0;
    case AG_BRUSH_CHARCOAL:
        if (dist2 > r2) return 0;
        return (((dx * 37 ^ dy * 91) & 3) != 0) ? (255 - (dist2 * 180) / (r2 + 1)) : 0;
    case AG_BRUSH_AIRBRUSH:
        if (dist2 > r2) return 0;
        return (96 * (r2 - dist2)) / (r2 + 1);
    case AG_BRUSH_ROUND_SOFT:
    default: {
        int hard_r = (r * ag_clamp(hardness, 0, 100)) / 100;
        int hard_r2 = hard_r * hard_r;
        if (dist2 > r2) return 0;
        if (dist2 <= hard_r2) return 255;
        return (255 * (r2 - dist2)) / (r2 - hard_r2 + 1);
    }
    }
}

void ag_paint_dab(AgApp *app, int cx, int cy)
{
    AgLayer *ly;
    int r, dy, dx, lx, ly_y;
    int opac;
    AgTool tool;

    if (!app || app->img.layer_count <= 0) return;
    ly = &app->img.layers[app->img.active_layer];
    if (!ly->pixels || ly->locked) return;
    /* GIMP 3.2 Non-destructive guard: require Rasterize before painting on Vector/Text layers */
    if (ly->type != AG_LAYER_RASTER && !ly->rasterized) {
        ag_strlcpy(app->status_msg, "Non-destructive layer: use Layer -> Rasterize to paint", sizeof(app->status_msg));
        return;
    }

    tool = app->tool.active_tool;
    r = ag_clamp(app->tool.brush_size / 2, 0, 32);
    if (tool == AG_TOOL_PENCIL && r == 0) r = 0;
    opac = (app->tool.opacity * 255) / 100;
    if (tool == AG_TOOL_AIRBRUSH) opac = opac / 3 + 1;

    for (dy = -r; dy <= r; dy++) {
        int py = cy + dy;
        ly_y = py - ly->offset_y;
        if (py < 0 || py >= app->img.h || ly_y < 0 || ly_y >= ly->h) continue;
        for (dx = -r; dx <= r; dx++) {
            int px = cx + dx;
            int a;
            size_t lidx;
            lx = px - ly->offset_x;
            if (px < 0 || px >= app->img.w || lx < 0 || lx >= ly->w) continue;
            if (app->img.sel.active && app->img.sel.mask[(size_t)py * (size_t)app->img.w + (size_t)px] == 0) {
                continue;
            }
            a = (tool == AG_TOOL_PENCIL)
                ? brush_dab_alpha(AG_BRUSH_ROUND_HARD, dx, dy, r, 100)
                : brush_dab_alpha(app->tool.brush_shape, dx, dy, r, app->tool.hardness);
            if (a <= 0) continue;

            lidx = (size_t)ly_y * (size_t)ly->w + (size_t)lx;
            if (tool == AG_TOOL_ERASER) {
                uint32_t d = ly->pixels[lidx];
                int da = (int)((d >> 24) & 0xFFU);
                int na = da - (a * opac) / 255;
                if (na < 0) na = 0;
                ly->pixels[lidx] = ((uint32_t)na << 24) | (d & 0x00FFFFFFU);
            } else if (tool == AG_TOOL_DODGE) {
                uint32_t d = ly->pixels[lidx];
                int dr = ag_clamp((int)((d >> 16) & 0xFFU) + (a * 24) / 255, 0, 255);
                int dg = ag_clamp((int)((d >> 8)  & 0xFFU) + (a * 24) / 255, 0, 255);
                int db = ag_clamp((int)(d & 0xFFU)         + (a * 24) / 255, 0, 255);
                ly->pixels[lidx] = (d & 0xFF000000U) | ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
            } else if (tool == AG_TOOL_SMUDGE) {
                int sx = ag_clamp(lx - 1, 0, ly->w - 1);
                int sy = ag_clamp(ly_y - 1, 0, ly->h - 1);
                uint32_t sp = ly->pixels[(size_t)sy * (size_t)ly->w + (size_t)sx];
                ly->pixels[lidx] = ag_blend_pixel(ly->pixels[lidx], sp, AG_BLEND_NORMAL, (a * opac) / 510);
            } else if (tool == AG_TOOL_CLONE && app->tool.clone_set) {
                int sx = ag_clamp(app->tool.clone_src_x + dx, 0, ly->w - 1);
                int sy = ag_clamp(app->tool.clone_src_y + dy, 0, ly->h - 1);
                uint32_t sp = ly->pixels[(size_t)sy * (size_t)ly->w + (size_t)sx];
                ly->pixels[lidx] = ag_blend_pixel(ly->pixels[lidx], sp, app->tool.paint_mode, (a * opac) / 255);
            } else if (app->tool.paint_mode == AG_BLEND_OVERWRITE) {
                if (a >= 250 && opac >= 250) {
                    ly->pixels[lidx] = app->tool.fg_color;
                } else {
                    uint32_t src = (app->tool.fg_color & 0x00FFFFFFU) | ((uint32_t)a << 24);
                    ly->pixels[lidx] = ag_blend_pixel(ly->pixels[lidx], src, AG_BLEND_NORMAL, opac);
                }
            } else {
                uint32_t src = (app->tool.fg_color & 0x00FFFFFFU) | ((uint32_t)a << 24);
                ly->pixels[lidx] = ag_blend_pixel(ly->pixels[lidx], src, app->tool.paint_mode, opac);
            }
        }
    }
    app->img.modified = 1;
    app->dirty_composite = 1;
    app->dirty_render = 1;
}

void ag_paint_stroke(AgApp *app, int x0, int y0, int x1, int y1)
{
    int dx = abs(x1 - x0), dy = abs(y1 - y0);
    int steps = dx > dy ? dx : dy;
    int spacing = app->tool.brush_size / 4;
    int i;
    if (spacing < 1) spacing = 1;
    if (steps == 0) {
        ag_paint_dab(app, x0, y0);
        return;
    }
    for (i = 0; i <= steps; i += spacing) {
        int x = x0 + (x1 - x0) * i / steps;
        int y = y0 + (y1 - y0) * i / steps;
        ag_paint_dab(app, x, y);
    }
}

void ag_paint_bucket(AgApp *app, int sx, int sy, uint32_t color)
{
    AgLayer *ly;
    int w, h, head = 0, tail = 0;
    int *qx, *qy;
    uint8_t *vis;
    uint32_t seed;
    int opac;

    if (!app || app->img.layer_count <= 0) return;
    ly = &app->img.layers[app->img.active_layer];
    if (!ly->pixels || ly->locked) return;
    if (ly->type != AG_LAYER_RASTER && !ly->rasterized) {
        ag_strlcpy(app->status_msg, "Non-destructive layer: Rasterize before bucket fill", sizeof(app->status_msg));
        return;
    }
    w = ly->w; h = ly->h;
    sx -= ly->offset_x; sy -= ly->offset_y;
    if (sx < 0 || sy < 0 || sx >= w || sy >= h) return;

    qx  = (int *)malloc((size_t)w * (size_t)h * sizeof(int));
    qy  = (int *)malloc((size_t)w * (size_t)h * sizeof(int));
    vis = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
    if (!qx || !qy || !vis) { free(qx); free(qy); free(vis); return; }

    seed = ly->pixels[(size_t)sy * (size_t)w + (size_t)sx];
    opac = (app->tool.opacity * 255) / 100;
    vis[(size_t)sy * (size_t)w + (size_t)sx] = 1;
    qx[tail] = sx; qy[tail] = sy; tail++;

    while (head < tail) {
        int cx = qx[head], cy = qy[head];
        static const int dx[4] = { 1, -1, 0, 0 };
        static const int dy[4] = { 0, 0, 1, -1 };
        int k;
        size_t idx = (size_t)cy * (size_t)w + (size_t)cx;
        head++;
        if (!app->img.sel.active || app->img.sel.mask[idx]) {
            ly->pixels[idx] = ag_blend_pixel(ly->pixels[idx], color, app->tool.paint_mode, opac);
        }
        for (k = 0; k < 4; k++) {
            int nx = cx + dx[k], ny = cy + dy[k];
            size_t nidx;
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
            nidx = (size_t)ny * (size_t)w + (size_t)nx;
            if (vis[nidx]) continue;
            if (color_dist(ly->pixels[nidx], seed) <= app->tool.tolerance) {
                vis[nidx] = 1;
                qx[tail] = nx; qy[tail] = ny; tail++;
            }
        }
    }
    free(qx); free(qy); free(vis);
    app->img.modified = 1;
    app->dirty_composite = 1;
    app->dirty_render = 1;
}

void ag_paint_gradient(AgApp *app, int x0, int y0, int x1, int y1)
{
    AgLayer *ly;
    int y, x, dx, dy, len2, opac;
    uint32_t c0 = app->tool.fg_color, c1 = app->tool.bg_color;
    int r0 = (int)((c0 >> 16) & 0xFFU), g0 = (int)((c0 >> 8) & 0xFFU), b0 = (int)(c0 & 0xFFU);
    int r1 = (int)((c1 >> 16) & 0xFFU), g1 = (int)((c1 >> 8) & 0xFFU), b1 = (int)(c1 & 0xFFU);

    if (!app || app->img.layer_count <= 0) return;
    ly = &app->img.layers[app->img.active_layer];
    if (!ly->pixels || ly->locked) return;
    if (ly->type != AG_LAYER_RASTER && !ly->rasterized) return;

    dx = x1 - x0; dy = y1 - y0;
    len2 = dx * dx + dy * dy;
    if (len2 < 1) len2 = 1;
    opac = (app->tool.opacity * 255) / 100;

    for (y = 0; y < ly->h; y++) {
        for (x = 0; x < ly->w; x++) {
            size_t idx = (size_t)y * (size_t)ly->w + (size_t)x;
            int t, r, g, b;
            uint32_t col;
            if (app->img.sel.active && app->img.sel.mask[idx] == 0) continue;
            t = ((x - x0) * dx + (y - y0) * dy) * 256 / len2;
            t = ag_clamp(t, 0, 256);
            r = r0 + ((r1 - r0) * t) / 256;
            g = g0 + ((g1 - g0) * t) / 256;
            b = b0 + ((b1 - b0) * t) / 256;
            col = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            ly->pixels[idx] = ag_blend_pixel(ly->pixels[idx], col, app->tool.paint_mode, opac);
        }
    }
    app->img.modified = 1;
    app->dirty_composite = 1;
    app->dirty_render = 1;
}

/* ---- Filters & Color Adjustments (Destructive & GIMP 3.2 NDE) ---- */

void ag_apply_filter_buf(uint32_t *buf, int w, int h, AgNdeFilter flt, int strength)
{
    size_t n = (size_t)w * (size_t)h, i;
    int y, x;
    if (!buf || w <= 0 || h <= 0 || flt == AG_NDE_NONE) return;
    if (strength <= 0) strength = 50;

    switch (flt) {
    case AG_NDE_INVERT:
        for (i = 0; i < n; i++) {
            uint32_t px = buf[i];
            buf[i] = (px & 0xFF000000U) | ((~px) & 0x00FFFFFFU);
        }
        break;
    case AG_NDE_DESATURATE:
        for (i = 0; i < n; i++) {
            uint32_t px = buf[i];
            uint32_t r = (px >> 16) & 0xFFU, g = (px >> 8) & 0xFFU, b = px & 0xFFU;
            uint32_t l = (r * 77U + g * 150U + b * 29U) >> 8;
            buf[i] = (px & 0xFF000000U) | (l << 16) | (l << 8) | l;
        }
        break;
    case AG_NDE_SEPIA:
        for (i = 0; i < n; i++) {
            uint32_t px = buf[i];
            int r = (int)((px >> 16) & 0xFFU), g = (int)((px >> 8) & 0xFFU), b = (int)(px & 0xFFU);
            int nr = ag_clamp((r * 101 + g * 197 + b * 48) >> 8, 0, 255);
            int ng = ag_clamp((r * 89  + g * 175 + b * 43) >> 8, 0, 255);
            int nb = ag_clamp((r * 70  + g * 137 + b * 33) >> 8, 0, 255);
            buf[i] = (px & 0xFF000000U) | ((uint32_t)nr << 16) | ((uint32_t)ng << 8) | (uint32_t)nb;
        }
        break;
    case AG_NDE_BRIGHT_CONTRAST: {
        int delta = (strength - 50) * 2;
        for (i = 0; i < n; i++) {
            uint32_t px = buf[i];
            int r = ag_clamp((int)((px >> 16) & 0xFFU) + delta, 0, 255);
            int g = ag_clamp((int)((px >> 8)  & 0xFFU) + delta, 0, 255);
            int b = ag_clamp((int)(px & 0xFFU)         + delta, 0, 255);
            buf[i] = (px & 0xFF000000U) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
        break;
    }
    case AG_NDE_VIBRANCE:
        /* GIMP 3.2 Vibrance: boosts muted colors more than already-saturated ones */
        for (i = 0; i < n; i++) {
            uint32_t px = buf[i];
            int r = (int)((px >> 16) & 0xFFU), g = (int)((px >> 8) & 0xFFU), b = (int)(px & 0xFFU);
            int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
            int avg = (r + g + b) / 3;
            int amt = ((255 - (mx - avg)) * strength) / 255;
            r = ag_clamp(r + ((r - avg) * amt) / 128, 0, 255);
            g = ag_clamp(g + ((g - avg) * amt) / 128, 0, 255);
            b = ag_clamp(b + ((b - avg) * amt) / 128, 0, 255);
            buf[i] = (px & 0xFF000000U) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
        break;
    case AG_NDE_POSTERIZE: {
        int levels = ag_clamp(2 + (100 - strength) / 15, 2, 8);
        int step = 255 / (levels - 1);
        for (i = 0; i < n; i++) {
            uint32_t px = buf[i];
            int r = ((((int)((px >> 16) & 0xFFU) * (levels - 1) + 127) / 255) * step);
            int g = ((((int)((px >> 8)  & 0xFFU) * (levels - 1) + 127) / 255) * step);
            int b = ((((int)(px & 0xFFU)         * (levels - 1) + 127) / 255) * step);
            buf[i] = (px & 0xFF000000U) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
        break;
    }
    case AG_NDE_PIXELIZE: {
        int bs = ag_clamp(strength / 8, 2, 16);
        for (y = 0; y < h; y += bs) {
            for (x = 0; x < w; x += bs) {
                uint32_t col = buf[(size_t)y * (size_t)w + (size_t)x];
                int by, bx;
                for (by = y; by < y + bs && by < h; by++) {
                    for (bx = x; bx < x + bs && bx < w; bx++) {
                        buf[(size_t)by * (size_t)w + (size_t)bx] = col;
                    }
                }
            }
        }
        break;
    }
    case AG_NDE_VIGNETTE: {
        int cx = w / 2, cy = h / 2;
        int maxd2 = cx * cx + cy * cy + 1;
        for (y = 0; y < h; y++) {
            int dy = y - cy;
            for (x = 0; x < w; x++) {
                int dx = x - cx;
                int d2 = dx * dx + dy * dy;
                int f = 256 - (d2 * 180) / maxd2;
                uint32_t px = buf[(size_t)y * (size_t)w + (size_t)x];
                int r, g, b;
                if (f < 48) f = 48;
                r = (((int)((px >> 16) & 0xFFU)) * f) >> 8;
                g = (((int)((px >> 8)  & 0xFFU)) * f) >> 8;
                b = (((int)(px & 0xFFU))         * f) >> 8;
                buf[(size_t)y * (size_t)w + (size_t)x] =
                    (px & 0xFF000000U) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
        break;
    }
    case AG_NDE_BLUR:
    case AG_NDE_SHARPEN:
    case AG_NDE_EMBOSS:
    case AG_NDE_EDGE: {
        uint32_t *copy = (uint32_t *)malloc(n * sizeof(uint32_t));
        if (!copy) break;
        memcpy(copy, buf, n * sizeof(uint32_t));
        for (y = 1; y < h - 1; y++) {
            for (x = 1; x < w - 1; x++) {
                uint32_t c00 = copy[(size_t)(y - 1) * (size_t)w + (size_t)(x - 1)];
                uint32_t c01 = copy[(size_t)(y - 1) * (size_t)w + (size_t)x];
                uint32_t c02 = copy[(size_t)(y - 1) * (size_t)w + (size_t)(x + 1)];
                uint32_t c10 = copy[(size_t)y * (size_t)w + (size_t)(x - 1)];
                uint32_t c11 = copy[(size_t)y * (size_t)w + (size_t)x];
                uint32_t c12 = copy[(size_t)y * (size_t)w + (size_t)(x + 1)];
                uint32_t c20 = copy[(size_t)(y + 1) * (size_t)w + (size_t)(x - 1)];
                uint32_t c21 = copy[(size_t)(y + 1) * (size_t)w + (size_t)x];
                uint32_t c22 = copy[(size_t)(y + 1) * (size_t)w + (size_t)(x + 1)];
                int ch, res[3];
                for (ch = 0; ch < 3; ch++) {
                    int sh = (2 - ch) * 8;
                    int p00 = (int)((c00 >> sh) & 0xFFU), p01 = (int)((c01 >> sh) & 0xFFU), p02 = (int)((c02 >> sh) & 0xFFU);
                    int p10 = (int)((c10 >> sh) & 0xFFU), p11 = (int)((c11 >> sh) & 0xFFU), p12 = (int)((c12 >> sh) & 0xFFU);
                    int p20 = (int)((c20 >> sh) & 0xFFU), p21 = (int)((c21 >> sh) & 0xFFU), p22 = (int)((c22 >> sh) & 0xFFU);
                    if (flt == AG_NDE_BLUR) {
                        res[ch] = (p00 + 2 * p01 + p02 + 2 * p10 + 4 * p11 + 2 * p12 + p20 + 2 * p21 + p22) >> 4;
                    } else if (flt == AG_NDE_SHARPEN) {
                        res[ch] = ag_clamp(5 * p11 - p01 - p10 - p12 - p21, 0, 255);
                    } else if (flt == AG_NDE_EMBOSS) {
                        res[ch] = ag_clamp(128 - 2 * p00 - p01 - p10 + p12 + p21 + 2 * p22, 0, 255);
                    } else {
                        int gx = -p00 + p02 - 2 * p10 + 2 * p12 - p20 + p22;
                        int gy = -p00 - 2 * p01 - p02 + p20 + 2 * p21 + p22;
                        res[ch] = ag_clamp((abs(gx) + abs(gy)) >> 1, 0, 255);
                    }
                }
                buf[(size_t)y * (size_t)w + (size_t)x] =
                    (c11 & 0xFF000000U) | ((uint32_t)res[0] << 16) | ((uint32_t)res[1] << 8) | (uint32_t)res[2];
            }
        }
        free(copy);
        break;
    }
    default:
        break;
    }
}

void ag_apply_color_op(AgApp *app, int cmd)
{
    AgLayer *ly;
    size_t n, i;
    if (!app || app->img.layer_count <= 0) return;
    ly = &app->img.layers[app->img.active_layer];
    if (!ly->pixels) return;

    if (ly->type != AG_LAYER_RASTER && !ly->rasterized) {
        /* Apply as non-destructive filter on non-destructive layers! */
        if (cmd == AG_CMD_COL_INVERT) { ly->nde_filter = AG_NDE_INVERT; ly->nde_enabled = 1; }
        else if (cmd == AG_CMD_COL_DESATURATE) { ly->nde_filter = AG_NDE_DESATURATE; ly->nde_enabled = 1; }
        else if (cmd == AG_CMD_COL_SEPIA) { ly->nde_filter = AG_NDE_SEPIA; ly->nde_enabled = 1; }
        else if (cmd == AG_CMD_COL_VIBRANCE_UP) { ly->nde_filter = AG_NDE_VIBRANCE; ly->nde_enabled = 1; ly->nde_strength = 60; }
        else {
            ag_strlcpy(app->status_msg, "NDE Layer: Rasterize or apply NDE filter", sizeof(app->status_msg));
            return;
        }
        app->dirty_composite = 1;
        app->dirty_render = 1;
        ag_strlcpy(app->status_msg, "Applied Non-Destructive Color Filter", sizeof(app->status_msg));
        return;
    }

    ag_undo_push(app, "Color Adjust");
    n = (size_t)ly->w * (size_t)ly->h;
    if (cmd == AG_CMD_COL_BRIGHT_UP) {
        ag_apply_filter_buf(ly->pixels, ly->w, ly->h, AG_NDE_BRIGHT_CONTRAST, 62);
    } else if (cmd == AG_CMD_COL_BRIGHT_DN) {
        ag_apply_filter_buf(ly->pixels, ly->w, ly->h, AG_NDE_BRIGHT_CONTRAST, 38);
    } else if (cmd == AG_CMD_COL_CONTRAST_UP) {
        for (i = 0; i < n; i++) {
            uint32_t px = ly->pixels[i];
            int r = ag_clamp((((int)((px >> 16) & 0xFFU) - 128) * 5) / 4 + 128, 0, 255);
            int g = ag_clamp((((int)((px >> 8)  & 0xFFU) - 128) * 5) / 4 + 128, 0, 255);
            int b = ag_clamp((((int)(px & 0xFFU)         - 128) * 5) / 4 + 128, 0, 255);
            ly->pixels[i] = (px & 0xFF000000U) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    } else if (cmd == AG_CMD_COL_VIBRANCE_UP) {
        ag_apply_filter_buf(ly->pixels, ly->w, ly->h, AG_NDE_VIBRANCE, 55);
    } else if (cmd == AG_CMD_COL_INVERT) {
        ag_apply_filter_buf(ly->pixels, ly->w, ly->h, AG_NDE_INVERT, 100);
    } else if (cmd == AG_CMD_COL_DESATURATE) {
        ag_apply_filter_buf(ly->pixels, ly->w, ly->h, AG_NDE_DESATURATE, 100);
    } else if (cmd == AG_CMD_COL_SEPIA) {
        ag_apply_filter_buf(ly->pixels, ly->w, ly->h, AG_NDE_SEPIA, 100);
    } else if (cmd == AG_CMD_COL_THRESHOLD) {
        for (i = 0; i < n; i++) {
            uint32_t px = ly->pixels[i];
            uint32_t l = (((px >> 16) & 0xFFU) * 77U + ((px >> 8) & 0xFFU) * 150U + (px & 0xFFU) * 29U) >> 8;
            uint32_t v = l >= 128U ? 0x00FFFFFFU : 0x00000000U;
            ly->pixels[i] = (px & 0xFF000000U) | v;
        }
    } else if (cmd == AG_CMD_COL_AUTO_LEVELS) {
        int lo = 255, hi = 0;
        for (i = 0; i < n; i++) {
            if ((ly->pixels[i] >> 24) == 0) continue;
            int r = (int)((ly->pixels[i] >> 16) & 0xFFU);
            int g = (int)((ly->pixels[i] >> 8)  & 0xFFU);
            int b = (int)(ly->pixels[i] & 0xFFU);
            if (r < lo) lo = r;
            if (g < lo) lo = g;
            if (b < lo) lo = b;
            if (r > hi) hi = r;
            if (g > hi) hi = g;
            if (b > hi) hi = b;
        }
        if (hi > lo) {
            int span = hi - lo;
            for (i = 0; i < n; i++) {
                uint32_t px = ly->pixels[i];
                int r = ag_clamp(((int)((px >> 16) & 0xFFU) - lo) * 255 / span, 0, 255);
                int g = ag_clamp(((int)((px >> 8)  & 0xFFU) - lo) * 255 / span, 0, 255);
                int b = ag_clamp(((int)(px & 0xFFU)         - lo) * 255 / span, 0, 255);
                ly->pixels[i] = (px & 0xFF000000U) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
    }
    app->img.modified = 1;
    app->dirty_composite = 1;
    app->dirty_render = 1;
}

void ag_apply_filter_cmd(AgApp *app, int cmd)
{
    AgLayer *ly;
    AgNdeFilter flt = AG_NDE_NONE;
    if (!app || app->img.layer_count <= 0) return;
    ly = &app->img.layers[app->img.active_layer];
    if (!ly->pixels) return;

    if (cmd == AG_CMD_FLT_NDE_TOGGLE) {
        ly->nde_enabled = !ly->nde_enabled;
        app->dirty_composite = 1; app->dirty_render = 1;
        snprintf(app->status_msg, sizeof(app->status_msg), "Layer NDE Filter: %s", ly->nde_enabled ? "ON" : "OFF");
        return;
    }
    if (cmd == AG_CMD_FLT_NDE_CLEAR) {
        ly->nde_filter = AG_NDE_NONE;
        ly->nde_enabled = 0;
        app->dirty_composite = 1; app->dirty_render = 1;
        ag_strlcpy(app->status_msg, "Cleared Non-Destructive Filter", sizeof(app->status_msg));
        return;
    }

    switch (cmd) {
    case AG_CMD_FLT_BLUR:       flt = AG_NDE_BLUR; break;
    case AG_CMD_FLT_SHARPEN:    flt = AG_NDE_SHARPEN; break;
    case AG_CMD_FLT_EMBOSS:     flt = AG_NDE_EMBOSS; break;
    case AG_CMD_FLT_EDGE:       flt = AG_NDE_EDGE; break;
    case AG_CMD_FLT_POSTERIZE:  flt = AG_NDE_POSTERIZE; break;
    case AG_CMD_FLT_PIXELIZE:   flt = AG_NDE_PIXELIZE; break;
    case AG_CMD_FLT_VIGNETTE:   flt = AG_NDE_VIGNETTE; break;
    default: break;
    }

    if (cmd == AG_CMD_FLT_NOISE && ly->type == AG_LAYER_RASTER) {
        size_t n = (size_t)ly->w * (size_t)ly->h, i;
        uint32_t seed = 0x13579BDFU;
        ag_undo_push(app, "Add Noise");
        for (i = 0; i < n; i++) {
            uint32_t px = ly->pixels[i];
            int d;
            seed = seed * 1664525U + 1013904223U;
            d = (int)((seed >> 24) & 0x3FU) - 32;
            ly->pixels[i] = (px & 0xFF000000U) |
                ((uint32_t)ag_clamp((int)((px >> 16) & 0xFFU) + d, 0, 255) << 16) |
                ((uint32_t)ag_clamp((int)((px >> 8)  & 0xFFU) + d, 0, 255) << 8)  |
                (uint32_t)ag_clamp((int)(px & 0xFFU) + d, 0, 255);
        }
        app->img.modified = 1; app->dirty_composite = 1; app->dirty_render = 1;
        ag_strlcpy(app->status_msg, "Applied RGB Noise", sizeof(app->status_msg));
        return;
    }

    if (cmd == AG_CMD_FLT_DROP_SHADOW && ly->type == AG_LAYER_RASTER) {
        int y, x;
        uint32_t *copy = (uint32_t *)malloc((size_t)ly->w * (size_t)ly->h * sizeof(uint32_t));
        if (!copy) return;
        ag_undo_push(app, "Drop Shadow");
        memcpy(copy, ly->pixels, (size_t)ly->w * (size_t)ly->h * sizeof(uint32_t));
        for (y = 0; y < ly->h; y++) {
            for (x = 0; x < ly->w; x++) {
                int sx = x - 5, sy = y - 5;
                if (sx >= 0 && sy >= 0 && (copy[(size_t)sy * (size_t)ly->w + (size_t)sx] >> 24) > 64) {
                    size_t idx = (size_t)y * (size_t)ly->w + (size_t)x;
                    if ((ly->pixels[idx] >> 24) < 64) {
                        ly->pixels[idx] = ag_blend_pixel(ly->pixels[idx], 0x99000000U, AG_BLEND_NORMAL, 255);
                    }
                }
            }
        }
        free(copy);
        app->img.modified = 1; app->dirty_composite = 1; app->dirty_render = 1;
        ag_strlcpy(app->status_msg, "Applied Drop Shadow", sizeof(app->status_msg));
        return;
    }

    if (flt != AG_NDE_NONE) {
        /* Attach as GIMP 3.2 Non-Destructive Filter on non-destructive layers, or apply directly on raster */
        if (ly->type != AG_LAYER_RASTER && !ly->rasterized) {
            ly->nde_filter = flt;
            ly->nde_enabled = 1;
            ly->nde_strength = 55;
            snprintf(app->status_msg, sizeof(app->status_msg), "Attached NDE Filter: %s", ag_nde_name(flt));
        } else {
            ag_undo_push(app, ag_nde_name(flt));
            ag_apply_filter_buf(ly->pixels, ly->w, ly->h, flt, 55);
            snprintf(app->status_msg, sizeof(app->status_msg), "Applied Filter: %s", ag_nde_name(flt));
        }
        app->img.modified = 1;
        app->dirty_composite = 1;
        app->dirty_render = 1;
    }
}
