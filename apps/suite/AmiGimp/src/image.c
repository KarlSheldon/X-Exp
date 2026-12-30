#include "ag.h"
#include "font_data.h"
#include "toolbar_minimal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Utility helpers ---- */

void ag_strlcpy(char *dst, const char *src, size_t cap)
{
    size_t n;
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

int ag_strcasecmp(const char *a, const char *b)
{
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    while (*a && *b) {
        int ca = (unsigned char)*a++;
        int cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return ca - cb;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

uint16_t ag_read_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

uint32_t ag_read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

void ag_write_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)((v >> 8) & 0xFFU);
    p[1] = (uint8_t)(v & 0xFFU);
}

void ag_write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8)  & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

uint16_t ag_read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t ag_read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void ag_write_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

void ag_write_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

int ag_clamp(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ---- Default 32-color Artist / Amiga Palette ---- */
static const uint32_t s_default_palette[AG_PALETTE_SIZE] = {
    0xFF000000U, 0xFF222034U, 0xFF45283CU, 0xFF663931U,
    0xFF8F563BU, 0xFFDF7126U, 0xFFD9A066U, 0xFFEEC39AU,
    0xFFFBF236U, 0xFF99E550U, 0xFF6ABE30U, 0xFF37946EU,
    0xFF4B692FU, 0xFF524B24U, 0xFF323C39U, 0xFF3F3F74U,
    0xFF306082U, 0xFF5B6EE1U, 0xFF639BFFU, 0xFF5FCDE4U,
    0xFFCBDBFCU, 0xFFFFFFFFU, 0xFF9BADB7U, 0xFF847E87U,
    0xFF696A6AU, 0xFF595652U, 0xFF76428AU, 0xFFAC3232U,
    0xFFD95763U, 0xFFD77BBAU, 0xFF8F974AU, 0xFF8A6F30U
};

/* ---- Procedural Rasterization for GIMP 3.2 Vector & Text Layers ---- */

static void draw_pixel_clip(uint32_t *buf, int w, int h, int x, int y, uint32_t col)
{
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    buf[(size_t)y * (size_t)w + (size_t)x] = col;
}

static void draw_thick_line(uint32_t *buf, int w, int h, int x0, int y0, int x1, int y1, int thick, uint32_t col)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int r = thick > 1 ? thick / 2 : 0;
    for (;;) {
        int oy, ox;
        for (oy = -r; oy <= r; oy++) {
            for (ox = -r; ox <= r; ox++) {
                if (ox * ox + oy * oy <= r * r + r)
                    draw_pixel_clip(buf, w, h, x0 + ox, y0 + oy, col);
            }
        }
        if (x0 == x1 && y0 == y1) break;
        {
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
}

void ag_layer_rerender_procedural(AgLayer *ly)
{
    int w, h, x, y;
    if (!ly || !ly->pixels) return;
    if (ly->type == AG_LAYER_RASTER || ly->rasterized) return;

    w = ly->w;
    h = ly->h;
    memset(ly->pixels, 0, (size_t)w * (size_t)h * sizeof(uint32_t));

    if (ly->type == AG_LAYER_VECTOR) {
        int x0 = ly->vec_x0 < ly->vec_x1 ? ly->vec_x0 : ly->vec_x1;
        int y0 = ly->vec_y0 < ly->vec_y1 ? ly->vec_y0 : ly->vec_y1;
        int x1 = ly->vec_x0 < ly->vec_x1 ? ly->vec_x1 : ly->vec_x0;
        int y1 = ly->vec_y0 < ly->vec_y1 ? ly->vec_y1 : ly->vec_y0;
        int sw = ly->vec_stroke_w > 0 ? ly->vec_stroke_w : 2;

        if (ly->vec_shape == AG_VEC_RECT) {
            if (ly->vec_has_fill) {
                for (y = ag_clamp(y0, 0, h - 1); y <= ag_clamp(y1, 0, h - 1); y++) {
                    for (x = ag_clamp(x0, 0, w - 1); x <= ag_clamp(x1, 0, w - 1); x++) {
                        ly->pixels[(size_t)y * (size_t)w + (size_t)x] = ly->vec_fill_col;
                    }
                }
            }
            if (ly->vec_has_stroke) {
                draw_thick_line(ly->pixels, w, h, x0, y0, x1, y0, sw, ly->vec_stroke_col);
                draw_thick_line(ly->pixels, w, h, x1, y0, x1, y1, sw, ly->vec_stroke_col);
                draw_thick_line(ly->pixels, w, h, x1, y1, x0, y1, sw, ly->vec_stroke_col);
                draw_thick_line(ly->pixels, w, h, x0, y1, x0, y0, sw, ly->vec_stroke_col);
            }
        } else if (ly->vec_shape == AG_VEC_ELLIPSE) {
            int cx = (x0 + x1) / 2;
            int cy = (y0 + y1) / 2;
            int rx = (x1 - x0) / 2;
            int ry = (y1 - y0) / 2;
            if (rx < 1) rx = 1;
            if (ry < 1) ry = 1;
            for (y = ag_clamp(y0 - sw, 0, h - 1); y <= ag_clamp(y1 + sw, 0, h - 1); y++) {
                double dy = (double)(y - cy) / (double)ry;
                for (x = ag_clamp(x0 - sw, 0, w - 1); x <= ag_clamp(x1 + sw, 0, w - 1); x++) {
                    double dx = (double)(x - cx) / (double)rx;
                    double d2 = dx * dx + dy * dy;
                    if (ly->vec_has_fill && d2 <= 1.0) {
                        ly->pixels[(size_t)y * (size_t)w + (size_t)x] = ly->vec_fill_col;
                    }
                    if (ly->vec_has_stroke) {
                        double inner = 1.0 - (double)sw / (double)(rx < ry ? rx : ry);
                        if (inner < 0.0) inner = 0.0;
                        if (d2 <= 1.0 + 0.04 && d2 >= inner * inner) {
                            ly->pixels[(size_t)y * (size_t)w + (size_t)x] = ly->vec_stroke_col;
                        }
                    }
                }
            }
        } else if (ly->vec_shape == AG_VEC_STAR) {
            int cx = (x0 + x1) / 2;
            int cy = (y0 + y1) / 2;
            int rx = (x1 - x0) / 2;
            int ry = (y1 - y0) / 2;
            int pts_x[10], pts_y[10], i;
            if (rx < 4) rx = 4;
            if (ry < 4) ry = 4;
            for (i = 0; i < 10; i++) {
                double ang = -1.5707963 + (double)i * 0.62831853;
                double rscale = (i & 1) ? 0.42 : 1.0;
                pts_x[i] = cx + (int)(cos(ang) * (double)rx * rscale);
                pts_y[i] = cy + (int)(sin(ang) * (double)ry * rscale);
            }
            if (ly->vec_has_fill) {
                for (y = ag_clamp(y0, 0, h - 1); y <= ag_clamp(y1, 0, h - 1); y++) {
                    for (x = ag_clamp(x0, 0, w - 1); x <= ag_clamp(x1, 0, w - 1); x++) {
                        int inside = 0, j = 9;
                        for (i = 0; i < 10; j = i++) {
                            if (((pts_y[i] > y) != (pts_y[j] > y)) &&
                                (x < (pts_x[j] - pts_x[i]) * (y - pts_y[i]) / (pts_y[j] - pts_y[i] + 0) + pts_x[i])) {
                                inside = !inside;
                            }
                        }
                        if (inside) ly->pixels[(size_t)y * (size_t)w + (size_t)x] = ly->vec_fill_col;
                    }
                }
            }
            if (ly->vec_has_stroke) {
                for (i = 0; i < 10; i++) {
                    int nxt = (i + 1) % 10;
                    draw_thick_line(ly->pixels, w, h, pts_x[i], pts_y[i], pts_x[nxt], pts_y[nxt], sw, ly->vec_stroke_col);
                }
            }
        } else if (ly->vec_shape == AG_VEC_POLYLINE && ly->vec_pt_count >= 2) {
            int i;
            for (i = 0; i < ly->vec_pt_count - 1; i++) {
                draw_thick_line(ly->pixels, w, h,
                                ly->vec_pts_x[i], ly->vec_pts_y[i],
                                ly->vec_pts_x[i + 1], ly->vec_pts_y[i + 1],
                                sw, ly->vec_stroke_col);
            }
        }
    } else if (ly->type == AG_LAYER_TEXT) {
        int scale = ag_clamp(ly->text_scale, 1, 6);
        int cx = ly->text_x;
        int cy = ly->text_y;
        const char *p = ly->text_str;
        while (*p) {
            unsigned char ch = (unsigned char)*p++;
            if (ch == '\n') {
                cx = ly->text_x;
                cy += 10 * scale;
                continue;
            }
            if (ch >= 32 && ch < 128) {
                const uint8_t *g = fw_font8x8[ch - 32];
                int gy, gx, sy, sx;
                for (gy = 0; gy < 8; gy++) {
                    uint8_t bits = g[gy];
                    for (gx = 0; gx < 8; gx++) {
                        if (bits & (0x80U >> gx)) {
                            for (sy = 0; sy < scale; sy++) {
                                for (sx = 0; sx < scale; sx++) {
                                    /* Subtle drop shadow for readability */
                                    draw_pixel_clip(ly->pixels, w, h,
                                                    cx + gx * scale + sx + 1,
                                                    cy + gy * scale + sy + 1,
                                                    0xAA000000U);
                                    draw_pixel_clip(ly->pixels, w, h,
                                                    cx + gx * scale + sx,
                                                    cy + gy * scale + sy,
                                                    ly->text_color);
                                }
                            }
                        }
                    }
                }
            }
            cx += 8 * scale;
        }
    }
}

/* ---- Image Creation & Management ---- */

void ag_img_free(AgImage *img)
{
    int i;
    if (!img) return;
    for (i = 0; i < img->layer_count; i++) {
        free(img->layers[i].pixels);
        img->layers[i].pixels = NULL;
    }
    free(img->composite);
    img->composite = NULL;
    free(img->sel.mask);
    img->sel.mask = NULL;
    img->sel.active = 0;
    img->layer_count = 0;
    img->active_layer = 0;
    img->w = 0;
    img->h = 0;
}

int ag_img_create(AgImage *img, int w, int h, uint32_t bg_color)
{
    if (!img || w <= 0 || h <= 0 || w > AG_MAX_IMG_W || h > AG_MAX_IMG_H) return 0;
    ag_img_free(img);
    memset(img, 0, sizeof(*img));
    img->w = w;
    img->h = h;
    ag_strlcpy(img->filename, "Untitled.xcf", sizeof(img->filename));
    img->chan_vis[0] = img->chan_vis[1] = img->chan_vis[2] = img->chan_vis[3] = 1;
    img->composite = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
    img->sel.mask  = (uint8_t *)calloc((size_t)w * (size_t)h, 1);
    if (!img->composite || !img->sel.mask) {
        ag_img_free(img);
        return 0;
    }
    if (ag_layer_add_raster(img, "Background", bg_color) < 0) {
        ag_img_free(img);
        return 0;
    }
    img->active_layer = 0;
    img->modified = 0;
    img->hist_dirty = 1;
    ag_img_composite(img);
    return 1;
}

int ag_layer_add_raster(AgImage *img, const char *name, uint32_t fill_col)
{
    AgLayer *ly;
    size_t n, i;
    if (!img || img->layer_count >= AG_MAX_LAYERS) return -1;
    ly = &img->layers[img->layer_count];
    memset(ly, 0, sizeof(*ly));
    ag_strlcpy(ly->name, name ? name : "Layer", sizeof(ly->name));
    ly->type    = AG_LAYER_RASTER;
    ly->visible = 1;
    ly->opacity = 255;
    ly->blend   = AG_BLEND_NORMAL;
    ly->w       = img->w;
    ly->h       = img->h;
    n = (size_t)img->w * (size_t)img->h;
    ly->pixels  = (uint32_t *)malloc(n * sizeof(uint32_t));
    if (!ly->pixels) return -1;
    for (i = 0; i < n; i++) ly->pixels[i] = fill_col;
    img->active_layer = img->layer_count;
    img->layer_count++;
    img->modified = 1;
    return img->active_layer;
}

int ag_layer_add_vector(AgImage *img, const char *name, AgVecShape shape,
                        int x0, int y0, int x1, int y1,
                        uint32_t stroke_col, uint32_t fill_col, int stroke_w)
{
    int idx = ag_layer_add_raster(img, name ? name : "Vector Layer", 0x00000000U);
    AgLayer *ly;
    if (idx < 0) return -1;
    ly = &img->layers[idx];
    ly->type           = AG_LAYER_VECTOR;
    ly->vec_shape      = shape;
    ly->vec_x0         = x0;
    ly->vec_y0         = y0;
    ly->vec_x1         = x1;
    ly->vec_y1         = y1;
    ly->vec_stroke_w   = stroke_w;
    ly->vec_stroke_col = stroke_col;
    ly->vec_fill_col   = fill_col;
    ly->vec_has_fill   = ((fill_col >> 24) > 0) ? 1 : 0;
    ly->vec_has_stroke = ((stroke_col >> 24) > 0 && stroke_w > 0) ? 1 : 0;
    ag_layer_rerender_procedural(ly);
    return idx;
}

int ag_layer_add_text(AgImage *img, const char *name, const char *text,
                      int x, int y, int scale, uint32_t color)
{
    int idx = ag_layer_add_raster(img, name ? name : "Text Layer", 0x00000000U);
    AgLayer *ly;
    if (idx < 0) return -1;
    ly = &img->layers[idx];
    ly->type       = AG_LAYER_TEXT;
    ly->text_x     = x;
    ly->text_y     = y;
    ly->text_scale = ag_clamp(scale, 1, 6);
    ly->text_color = color;
    ag_strlcpy(ly->text_str, text ? text : "AmiGimp 3.2", sizeof(ly->text_str));
    ag_layer_rerender_procedural(ly);
    return idx;
}

int ag_layer_duplicate(AgImage *img, int idx)
{
    AgLayer *src, *dst;
    size_t bytes;
    int i;
    if (!img || idx < 0 || idx >= img->layer_count || img->layer_count >= AG_MAX_LAYERS) return -1;
    for (i = img->layer_count; i > idx + 1; i--) {
        img->layers[i] = img->layers[i - 1];
    }
    src = &img->layers[idx];
    dst = &img->layers[idx + 1];
    *dst = *src;
    bytes = (size_t)src->w * (size_t)src->h * sizeof(uint32_t);
    dst->pixels = (uint32_t *)malloc(bytes);
    if (!dst->pixels) {
        for (i = idx + 1; i < img->layer_count; i++) img->layers[i] = img->layers[i + 1];
        return -1;
    }
    memcpy(dst->pixels, src->pixels, bytes);
    {
        char orig[AG_MAX_NAME];
        ag_strlcpy(orig, src->name, sizeof(orig));
        snprintf(dst->name, sizeof(dst->name), "%.36s copy", orig);
    }
    img->layer_count++;
    img->active_layer = idx + 1;
    img->modified = 1;
    return img->active_layer;
}

int ag_layer_delete(AgImage *img, int idx)
{
    int i;
    if (!img || img->layer_count <= 1 || idx < 0 || idx >= img->layer_count) return 0;
    free(img->layers[idx].pixels);
    for (i = idx; i < img->layer_count - 1; i++) {
        img->layers[i] = img->layers[i + 1];
    }
    img->layer_count--;
    if (img->active_layer >= img->layer_count) img->active_layer = img->layer_count - 1;
    img->modified = 1;
    return 1;
}

int ag_layer_move(AgImage *img, int idx, int delta)
{
    int dst = idx + delta;
    AgLayer tmp;
    if (!img || idx < 0 || idx >= img->layer_count || dst < 0 || dst >= img->layer_count) return 0;
    tmp = img->layers[idx];
    img->layers[idx] = img->layers[dst];
    img->layers[dst] = tmp;
    img->active_layer = dst;
    img->modified = 1;
    return 1;
}

int ag_layer_merge_down(AgImage *img, int idx)
{
    AgLayer *top, *bot;
    int y, x;
    if (!img || idx <= 0 || idx >= img->layer_count) return 0;
    top = &img->layers[idx];
    bot = &img->layers[idx - 1];
    if (bot->type != AG_LAYER_RASTER) bot->rasterized = 1;
    for (y = 0; y < img->h; y++) {
        int sy = y - top->offset_y;
        if (sy < 0 || sy >= top->h) continue;
        for (x = 0; x < img->w; x++) {
            int sx = x - top->offset_x;
            uint32_t sp;
            if (sx < 0 || sx >= top->w) continue;
            sp = top->pixels[(size_t)sy * (size_t)top->w + (size_t)sx];
            if ((sp >> 24) == 0) continue;
            bot->pixels[(size_t)y * (size_t)bot->w + (size_t)x] =
                ag_blend_pixel(bot->pixels[(size_t)y * (size_t)bot->w + (size_t)x],
                               sp, top->blend, top->opacity);
        }
    }
    return ag_layer_delete(img, idx);
}

void ag_img_flatten(AgImage *img)
{
    size_t n;
    if (!img || img->layer_count <= 0) return;
    ag_img_composite(img);
    n = (size_t)img->w * (size_t)img->h;
    while (img->layer_count > 1) {
        ag_layer_delete(img, img->layer_count - 1);
    }
    img->layers[0].type = AG_LAYER_RASTER;
    img->layers[0].visible = 1;
    img->layers[0].opacity = 255;
    img->layers[0].blend = AG_BLEND_NORMAL;
    img->layers[0].offset_x = 0;
    img->layers[0].offset_y = 0;
    img->layers[0].nde_filter = AG_NDE_NONE;
    img->layers[0].nde_enabled = 0;
    ag_strlcpy(img->layers[0].name, "Background", sizeof(img->layers[0].name));
    memcpy(img->layers[0].pixels, img->composite, n * sizeof(uint32_t));
    img->active_layer = 0;
    img->modified = 1;
}

/* ---- Compositor & Histogram ---- */

void ag_img_composite(AgImage *img)
{
    size_t n, i;
    int li, y, x;
    uint32_t *tmp_nde = NULL;

    if (!img || !img->composite || img->w <= 0 || img->h <= 0) return;
    n = (size_t)img->w * (size_t)img->h;
    memset(img->composite, 0, n * sizeof(uint32_t));

    for (li = 0; li < img->layer_count; li++) {
        AgLayer *ly = &img->layers[li];
        const uint32_t *src_buf = ly->pixels;
        if (!ly->visible || !ly->pixels || ly->opacity <= 0) continue;

        /* Apply Non-Destructive Filter (NDE) on a temporary buffer if active */
        if (ly->nde_enabled && ly->nde_filter != AG_NDE_NONE) {
            if (!tmp_nde) tmp_nde = (uint32_t *)malloc(n * sizeof(uint32_t));
            if (tmp_nde) {
                memcpy(tmp_nde, ly->pixels, n * sizeof(uint32_t));
                ag_apply_filter_buf(tmp_nde, ly->w, ly->h, ly->nde_filter, ly->nde_strength);
                src_buf = tmp_nde;
            }
        }

        if (ly->offset_x == 0 && ly->offset_y == 0 && ly->w == img->w && ly->h == img->h) {
            if (li == 0 && ly->blend == AG_BLEND_NORMAL && ly->opacity == 255) {
                memcpy(img->composite, src_buf, n * sizeof(uint32_t));
            } else {
                for (i = 0; i < n; i++) {
                    uint32_t sp = src_buf[i];
                    if ((sp >> 24) == 0 && ly->blend != AG_BLEND_OVERWRITE) continue;
                    img->composite[i] = ag_blend_pixel(img->composite[i], sp, ly->blend, ly->opacity);
                }
            }
        } else {
            for (y = 0; y < img->h; y++) {
                int sy = y - ly->offset_y;
                if (sy < 0 || sy >= ly->h) continue;
                for (x = 0; x < img->w; x++) {
                    int sx = x - ly->offset_x;
                    uint32_t sp;
                    if (sx < 0 || sx >= ly->w) continue;
                    sp = src_buf[(size_t)sy * (size_t)ly->w + (size_t)sx];
                    if ((sp >> 24) == 0 && ly->blend != AG_BLEND_OVERWRITE) continue;
                    img->composite[(size_t)y * (size_t)img->w + (size_t)x] =
                        ag_blend_pixel(img->composite[(size_t)y * (size_t)img->w + (size_t)x],
                                       sp, ly->blend, ly->opacity);
                }
            }
        }
    }
    free(tmp_nde);

    /* Apply channel visibility masks (R, G, B, Alpha) */
    if (!img->chan_vis[0] || !img->chan_vis[1] || !img->chan_vis[2] || !img->chan_vis[3]) {
        uint32_t mask = 0;
        if (img->chan_vis[0]) mask |= 0x00FF0000U;
        if (img->chan_vis[1]) mask |= 0x0000FF00U;
        if (img->chan_vis[2]) mask |= 0x000000FFU;
        for (i = 0; i < n; i++) {
            uint32_t px = img->composite[i];
            uint32_t a  = img->chan_vis[3] ? (px & 0xFF000000U) : 0xFF000000U;
            img->composite[i] = a | (px & mask);
        }
    }
    img->hist_dirty = 1;
}

void ag_img_compute_histogram(AgImage *img)
{
    size_t n, i;
    if (!img || !img->composite) return;
    memset(img->hist_r, 0, sizeof(img->hist_r));
    memset(img->hist_g, 0, sizeof(img->hist_g));
    memset(img->hist_b, 0, sizeof(img->hist_b));
    memset(img->hist_l, 0, sizeof(img->hist_l));
    n = (size_t)img->w * (size_t)img->h;
    for (i = 0; i < n; i++) {
        uint32_t px = img->composite[i];
        if ((px >> 24) == 0) continue;
        {
            uint32_t r = (px >> 16) & 0xFFU;
            uint32_t g = (px >> 8)  & 0xFFU;
            uint32_t b = px & 0xFFU;
            uint32_t l = (r * 77U + g * 150U + b * 29U) >> 8;
            img->hist_r[r >> 2]++;
            img->hist_g[g >> 2]++;
            img->hist_b[b >> 2]++;
            img->hist_l[l >> 2]++;
        }
    }
    img->hist_dirty = 0;
}

/* ---- Geometric Image Operations ---- */

void ag_img_flip(AgImage *img, int horizontal)
{
    int li, y, x;
    if (!img) return;
    for (li = 0; li < img->layer_count; li++) {
        AgLayer *ly = &img->layers[li];
        if (!ly->pixels) continue;
        if (horizontal) {
            for (y = 0; y < ly->h; y++) {
                uint32_t *row = ly->pixels + (size_t)y * (size_t)ly->w;
                for (x = 0; x < ly->w / 2; x++) {
                    uint32_t t = row[x];
                    row[x] = row[ly->w - 1 - x];
                    row[ly->w - 1 - x] = t;
                }
            }
        } else {
            for (y = 0; y < ly->h / 2; y++) {
                uint32_t *r0 = ly->pixels + (size_t)y * (size_t)ly->w;
                uint32_t *r1 = ly->pixels + (size_t)(ly->h - 1 - y) * (size_t)ly->w;
                for (x = 0; x < ly->w; x++) {
                    uint32_t t = r0[x];
                    r0[x] = r1[x];
                    r1[x] = t;
                }
            }
        }
    }
    img->modified = 1;
}

void ag_img_rotate90(AgImage *img, int clockwise)
{
    int nw, nh, li, y, x;
    uint32_t *nc;
    uint8_t  *nm;
    if (!img || img->w <= 0 || img->h <= 0) return;
    nw = img->h;
    nh = img->w;
    nc = (uint32_t *)calloc((size_t)nw * (size_t)nh, sizeof(uint32_t));
    nm = (uint8_t *)calloc((size_t)nw * (size_t)nh, 1);
    if (!nc || !nm) { free(nc); free(nm); return; }

    for (li = 0; li < img->layer_count; li++) {
        AgLayer *ly = &img->layers[li];
        uint32_t *np = (uint32_t *)calloc((size_t)nw * (size_t)nh, sizeof(uint32_t));
        if (!np) continue;
        for (y = 0; y < ly->h; y++) {
            for (x = 0; x < ly->w; x++) {
                int dx = clockwise ? (ly->h - 1 - y) : y;
                int dy = clockwise ? x : (ly->w - 1 - x);
                np[(size_t)dy * (size_t)nw + (size_t)dx] = ly->pixels[(size_t)y * (size_t)ly->w + (size_t)x];
            }
        }
        free(ly->pixels);
        ly->pixels = np;
        ly->w = nw;
        ly->h = nh;
        ly->offset_x = 0;
        ly->offset_y = 0;
        if (ly->type != AG_LAYER_RASTER) ly->rasterized = 1;
    }
    free(img->composite);
    free(img->sel.mask);
    img->composite = nc;
    img->sel.mask  = nm;
    img->sel.active = 0;
    img->w = nw;
    img->h = nh;
    img->modified = 1;
}

int ag_img_scale(AgImage *img, int new_w, int new_h)
{
    int li, y, x;
    uint32_t *nc;
    uint8_t  *nm;
    if (!img || new_w < 8 || new_h < 8 || new_w > AG_MAX_IMG_W || new_h > AG_MAX_IMG_H) return 0;
    nc = (uint32_t *)calloc((size_t)new_w * (size_t)new_h, sizeof(uint32_t));
    nm = (uint8_t *)calloc((size_t)new_w * (size_t)new_h, 1);
    if (!nc || !nm) { free(nc); free(nm); return 0; }

    for (li = 0; li < img->layer_count; li++) {
        AgLayer *ly = &img->layers[li];
        uint32_t *np = (uint32_t *)calloc((size_t)new_w * (size_t)new_h, sizeof(uint32_t));
        if (!np) continue;
        for (y = 0; y < new_h; y++) {
            int sy = (int)((int64_t)y * ly->h / new_h);
            for (x = 0; x < new_w; x++) {
                int sx = (int)((int64_t)x * ly->w / new_w);
                np[(size_t)y * (size_t)new_w + (size_t)x] = ly->pixels[(size_t)sy * (size_t)ly->w + (size_t)sx];
            }
        }
        free(ly->pixels);
        ly->pixels = np;
        ly->w = new_w;
        ly->h = new_h;
        ly->offset_x = 0;
        ly->offset_y = 0;
        if (ly->type != AG_LAYER_RASTER) ly->rasterized = 1;
    }
    free(img->composite);
    free(img->sel.mask);
    img->composite = nc;
    img->sel.mask  = nm;
    img->sel.active = 0;
    img->w = new_w;
    img->h = new_h;
    img->modified = 1;
    return 1;
}

int ag_img_crop(AgImage *img, int x0, int y0, int x1, int y1)
{
    int nw, nh, li, y, x;
    uint32_t *nc;
    uint8_t  *nm;
    if (!img) return 0;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    x0 = ag_clamp(x0, 0, img->w - 1);
    y0 = ag_clamp(y0, 0, img->h - 1);
    x1 = ag_clamp(x1, 0, img->w - 1);
    y1 = ag_clamp(y1, 0, img->h - 1);
    nw = x1 - x0 + 1;
    nh = y1 - y0 + 1;
    if (nw < 8 || nh < 8) return 0;

    nc = (uint32_t *)calloc((size_t)nw * (size_t)nh, sizeof(uint32_t));
    nm = (uint8_t *)calloc((size_t)nw * (size_t)nh, 1);
    if (!nc || !nm) { free(nc); free(nm); return 0; }

    for (li = 0; li < img->layer_count; li++) {
        AgLayer *ly = &img->layers[li];
        uint32_t *np = (uint32_t *)calloc((size_t)nw * (size_t)nh, sizeof(uint32_t));
        if (!np) continue;
        for (y = 0; y < nh; y++) {
            int sy = y + y0 - ly->offset_y;
            if (sy < 0 || sy >= ly->h) continue;
            for (x = 0; x < nw; x++) {
                int sx = x + x0 - ly->offset_x;
                if (sx < 0 || sx >= ly->w) continue;
                np[(size_t)y * (size_t)nw + (size_t)x] = ly->pixels[(size_t)sy * (size_t)ly->w + (size_t)sx];
            }
        }
        free(ly->pixels);
        ly->pixels = np;
        ly->w = nw;
        ly->h = nh;
        ly->offset_x = 0;
        ly->offset_y = 0;
        if (ly->type != AG_LAYER_RASTER) ly->rasterized = 1;
    }
    free(img->composite);
    free(img->sel.mask);
    img->composite = nc;
    img->sel.mask  = nm;
    img->sel.active = 0;
    img->w = nw;
    img->h = nh;
    img->modified = 1;
    return 1;
}

/* ---- Undo / History Stack ---- */

void ag_undo_clear(AgApp *app)
{
    int i;
    for (i = 0; i < app->undo_count; i++) {
        free(app->undo[i].saved_layer.pixels);
        app->undo[i].saved_layer.pixels = NULL;
    }
    app->undo_count = 0;
    app->undo_pos = 0;
}

void ag_undo_push(AgApp *app, const char *label)
{
    AgLayer *ly;
    AgUndoStep *st;
    size_t bytes;
    int i;

    if (!app || app->img.layer_count <= 0) return;
    ly = &app->img.layers[app->img.active_layer];
    if (!ly->pixels) return;

    /* Drop redo tail if branching */
    for (i = app->undo_pos; i < app->undo_count; i++) {
        free(app->undo[i].saved_layer.pixels);
        app->undo[i].saved_layer.pixels = NULL;
    }
    app->undo_count = app->undo_pos;

    if (app->undo_count >= AG_MAX_UNDO) {
        free(app->undo[0].saved_layer.pixels);
        memmove(&app->undo[0], &app->undo[1], (AG_MAX_UNDO - 1) * sizeof(AgUndoStep));
        app->undo_count = AG_MAX_UNDO - 1;
        app->undo_pos = app->undo_count;
    }

    st = &app->undo[app->undo_count];
    memset(st, 0, sizeof(*st));
    ag_strlcpy(st->label, label ? label : "Edit", sizeof(st->label));
    st->img_w = app->img.w;
    st->img_h = app->img.h;
    st->layer_idx = app->img.active_layer;
    st->layer_count = app->img.layer_count;
    st->saved_layer = *ly;
    bytes = (size_t)ly->w * (size_t)ly->h * sizeof(uint32_t);
    st->saved_layer.pixels = (uint32_t *)malloc(bytes);
    if (!st->saved_layer.pixels) return;
    memcpy(st->saved_layer.pixels, ly->pixels, bytes);
    app->undo_count++;
    app->undo_pos = app->undo_count;
}

int ag_undo_perform(AgApp *app)
{
    AgUndoStep *st;
    AgLayer *ly;
    size_t bytes;
    uint32_t *swap_buf;

    if (!app || app->undo_pos <= 0) return 0;
    app->undo_pos--;
    st = &app->undo[app->undo_pos];
    if (st->layer_idx < 0 || st->layer_idx >= app->img.layer_count) return 0;
    ly = &app->img.layers[st->layer_idx];
    if (ly->w != st->saved_layer.w || ly->h != st->saved_layer.h) return 0;

    bytes = (size_t)ly->w * (size_t)ly->h * sizeof(uint32_t);
    swap_buf = (uint32_t *)malloc(bytes);
    if (!swap_buf) return 0;
    memcpy(swap_buf, ly->pixels, bytes);
    memcpy(ly->pixels, st->saved_layer.pixels, bytes);
    memcpy(st->saved_layer.pixels, swap_buf, bytes);
    free(swap_buf);

    app->img.active_layer = st->layer_idx;
    app->dirty_composite = 1;
    app->dirty_render = 1;
    snprintf(app->status_msg, sizeof(app->status_msg), "Undo: %s", st->label);
    return 1;
}

int ag_redo_perform(AgApp *app)
{
    AgUndoStep *st;
    AgLayer *ly;
    size_t bytes;
    uint32_t *swap_buf;

    if (!app || app->undo_pos >= app->undo_count) return 0;
    st = &app->undo[app->undo_pos];
    if (st->layer_idx < 0 || st->layer_idx >= app->img.layer_count) return 0;
    ly = &app->img.layers[st->layer_idx];
    if (ly->w != st->saved_layer.w || ly->h != st->saved_layer.h) return 0;

    bytes = (size_t)ly->w * (size_t)ly->h * sizeof(uint32_t);
    swap_buf = (uint32_t *)malloc(bytes);
    if (!swap_buf) return 0;
    memcpy(swap_buf, ly->pixels, bytes);
    memcpy(ly->pixels, st->saved_layer.pixels, bytes);
    memcpy(st->saved_layer.pixels, swap_buf, bytes);
    free(swap_buf);

    app->undo_pos++;
    app->img.active_layer = st->layer_idx;
    app->dirty_composite = 1;
    app->dirty_render = 1;
    snprintf(app->status_msg, sizeof(app->status_msg), "Redo: %s", st->label);
    return 1;
}

int ag_undo_jump(AgApp *app, int target_idx)
{
    if (!app || target_idx < 0 || target_idx > app->undo_count) return 0;
    while (app->undo_pos > target_idx) {
        if (!ag_undo_perform(app)) break;
    }
    while (app->undo_pos < target_idx) {
        if (!ag_redo_perform(app)) break;
    }
    return 1;
}

/* ---- Rich Demo Composition (showcases GIMP 3.2 layers & Amiga heritage) ---- */

void ag_img_create_demo(AgApp *app)
{
    int w = 480, h = 320, y, x;
    AgLayer *bg, *art;

    if (!ag_img_create(&app->img, w, h, 0xFF182234U)) return;
    ag_strlcpy(app->img.filename, "Amiga_Boing_Studio.xcf", sizeof(app->img.filename));

    /* Layer 0: Twilight sky + horizon gradient */
    bg = &app->img.layers[0];
    for (y = 0; y < h; y++) {
        uint32_t r, g, b;
        if (y < 210) {
            r = (uint32_t)(18 + (y * 55) / 210);
            g = (uint32_t)(28 + (y * 78) / 210);
            b = (uint32_t)(64 + (y * 96) / 210);
        } else {
            int gy = y - 210;
            r = (uint32_t)(30 + (gy * 25) / 110);
            g = (uint32_t)(34 + (gy * 28) / 110);
            b = (uint32_t)(52 + (gy * 40) / 110);
        }
        for (x = 0; x < w; x++) {
            uint32_t col = 0xFF000000U | (r << 16) | (g << 8) | b;
            /* Perspective floor grid below horizon */
            if (y >= 210) {
                int gy = y - 210;
                int gx = ((x - w / 2) * 160) / (gy + 24);
                if ((gy % 16 == 0) || (abs(gx) % 48 < 3)) {
                    col = 0xFF8B5CF6U;
                }
            }
            bg->pixels[(size_t)y * (size_t)w + (size_t)x] = col;
        }
    }

    /* Layer 1: Raster Layer — Classic Amiga Boing-inspired shaded sphere */
    if (ag_layer_add_raster(&app->img, "Boing Sphere", 0x00000000U) >= 0) {
        int cx = 240, cy = 152, rad = 82;
        art = &app->img.layers[1];
        for (y = cy - rad; y <= cy + rad; y++) {
            for (x = cx - rad; x <= cx + rad; x++) {
                int dx = x - cx, dy = y - cy;
                int d2 = dx * dx + dy * dy;
                if (d2 <= rad * rad) {
                    double nz = sqrt((double)(rad * rad - d2)) / (double)rad;
                    double nx = (double)dx / (double)rad;
                    double ny = (double)dy / (double)rad;
                    double u  = atan2(nx, nz) * 4.2;
                    double v  = asin(ny) * 4.2;
                    int check = (((int)floor(u) + (int)floor(v)) & 1);
                    double lit = 0.25 + 0.75 * (nx * -0.45 + ny * -0.55 + nz * 0.70);
                    double spec = (nx * -0.45 + ny * -0.55 + nz * 0.70);
                    int r, g, b;
                    if (lit < 0.18) lit = 0.18;
                    if (lit > 1.0) lit = 1.0;
                    spec = spec > 0.86 ? (spec - 0.86) * 6.5 : 0.0;
                    if (spec > 1.0) spec = 1.0;
                    if (check) {
                        r = (int)(235 * lit + 255 * spec);
                        g = (int)(36  * lit + 255 * spec);
                        b = (int)(44  * lit + 255 * spec);
                    } else {
                        r = (int)(248 * lit + 255 * spec);
                        g = (int)(248 * lit + 255 * spec);
                        b = (int)(252 * lit + 255 * spec);
                    }
                    art->pixels[(size_t)y * (size_t)w + (size_t)x] =
                        0xFF000000U |
                        ((uint32_t)ag_clamp(r, 0, 255) << 16) |
                        ((uint32_t)ag_clamp(g, 0, 255) << 8)  |
                        (uint32_t)ag_clamp(b, 0, 255);
                }
            }
        }
    }

    /* Layer 2: GIMP 3.2 Vector Layer — Golden Star Badge */
    ag_layer_add_vector(&app->img, "Vector Star Badge", AG_VEC_STAR,
                        356, 36, 436, 116, 0xFFFFF0A0U, 0xFFE69F00U, 3);

    /* Layer 3: GIMP 3.2 Text Layer — Title Banner */
    ag_layer_add_text(&app->img, "Title Text", "AmiGimp 3.2", 24, 24, 3, 0xFFF2F6FFU);
    ag_layer_add_text(&app->img, "Subtitle", "Amiga 68060 RTG/AGA", 26, 54, 1, 0xFF93C5FDU);

    app->img.active_layer = 1;
    app->img.modified = 0;
    ag_img_composite(&app->img);
    ag_undo_clear(app);
    ag_undo_push(app, "Open Image");
}

/* ---- Application Lifecycle ---- */

void ag_app_init(AgApp *app)
{
    memset(app, 0, sizeof(*app));
    memcpy(app->palette, s_default_palette, sizeof(s_default_palette));

    app->opts.use_toolbar      = 1;
    app->opts.use_winmenu      = 1;
    app->opts.show_ribbon      = 1;
    app->opts.show_docks       = 1;
    app->opts.show_grid        = 0;
    app->opts.show_rulers      = 1;
    app->opts.enhanced_scaling = 1;
    app->opts.screen_dpi       = 96;
    app->opts.aspect_2x        = 0;
    app->opts.aspect_override  = -1;
    app->opts.win_w            = 1024;
    app->opts.win_h            = 680;
    app->opts.zoom_pct         = 100;
    app->opts.clip_unit        = 0;
    ag_strlcpy(app->opts.arexx_port, "AMIGIMP.1", sizeof(app->opts.arexx_port));

    app->win_w = app->opts.win_w;
    app->win_h = app->opts.win_h;
    app->zoom_pct = 100;
    app->running = 1;
    app->dirty_composite = 1;
    app->dirty_render = 1;

    app->tool.active_tool = AG_TOOL_BRUSH;
    app->tool.paint_mode  = AG_BLEND_NORMAL;
    app->tool.opacity     = 100;
    app->tool.brush_size  = 12;
    app->tool.hardness    = 75;
    app->tool.brush_shape = AG_BRUSH_ROUND_SOFT;
    app->tool.tolerance   = 32;
    app->tool.fg_color    = 0xFFEF4444U;
    app->tool.bg_color    = 0xFFFFFFFFU;

    app->ribbon_tab = AG_TAB_PAINT;
    app->upper_dock = AG_DOCK_LAYERS;
    app->lower_dock = AG_LDOCK_COLORS;

    ag_build_icons();
    ag_img_create_demo(app);
    ag_strlcpy(app->status_msg, "AmiGimp 3.2 ready (ARexx/DT/Scale)", sizeof(app->status_msg));
}

void ag_app_free(AgApp *app)
{
    if (!app) return;
    ag_clip_free(&app->clip);
    ag_undo_clear(app);
    ag_img_free(&app->img);
    free(app->fb);
    app->fb = NULL;
}
