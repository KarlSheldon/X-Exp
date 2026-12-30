#include "ag.h"
#include "font_data.h"
#include "toolbar_minimal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- GIMP 3.2 Dark-Slate Theme Colors ---- */
#define COL_BG_WELL      0xFF1C1E22U
#define COL_PANEL        0xFF2B2D31U
#define COL_PANEL_ALT    0xFF33363CU
#define COL_HEADER       0xFF383C44U
#define COL_BORDER_DARK  0xFF181A1EU
#define COL_BORDER_LIGHT 0xFF4B505BU
#define COL_BTN          0xFF3C4049U
#define COL_BTN_ACTIVE   0xFF3B78C2U
#define COL_ACCENT       0xFF4A90E2U
#define COL_TEXT         0xFFE6EAF0U
#define COL_TEXT_DIM     0xFFA2AAB8U
#define COL_RULER_BG     0xFF25272BU
#define COL_RULER_TICK   0xFF8892A2U
#define COL_CHECK_A      0xFF666666U
#define COL_CHECK_B      0xFF999999U

/* ---- Procedural 16x16 ARGB32 Icon Atlas ---- */
static uint32_t s_icons[AG_ICON_COUNT][AG_ICON_DIM * AG_ICON_DIM];
static int      s_icons_built = 0;

static void ic_px(uint32_t *ic, int x, int y, uint32_t col)
{
    if (x >= 0 && y >= 0 && x < 16 && y < 16) ic[y * 16 + x] = col;
}

static void ic_rect(uint32_t *ic, int x0, int y0, int x1, int y1, uint32_t col, int fill)
{
    int y, x;
    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            if (fill || x == x0 || x == x1 || y == y0 || y == y1) ic_px(ic, x, y, col);
        }
    }
}

static void ic_line(uint32_t *ic, int x0, int y0, int x1, int y1, uint32_t col)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        ic_px(ic, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        {
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
}

void ag_build_icons(void)
{
    int i, y, x;
    const uint32_t W = 0xFFEAEFF5U, B = 0xFF5BA4F8U, Y = 0xFFF5C242U, R = 0xFFEB5757U, G = 0xFF6FCF97U, D = 0xFF8C96A8U, P = 0xFFC084FCU;
    if (s_icons_built) return;
    memset(s_icons, 0, sizeof(s_icons));

    /* NEW */
    ic_rect(s_icons[AG_ICON_NEW], 3, 1, 12, 14, W, 0);
    ic_line(s_icons[AG_ICON_NEW], 8, 5, 8, 11, G);
    ic_line(s_icons[AG_ICON_NEW], 5, 8, 11, 8, G);
    /* OPEN */
    ic_rect(s_icons[AG_ICON_OPEN], 2, 5, 13, 13, Y, 0);
    ic_rect(s_icons[AG_ICON_OPEN], 2, 3, 7, 5, Y, 1);
    /* SAVE */
    ic_rect(s_icons[AG_ICON_SAVE], 2, 2, 13, 13, B, 0);
    ic_rect(s_icons[AG_ICON_SAVE], 4, 2, 11, 6, W, 1);
    ic_rect(s_icons[AG_ICON_SAVE], 4, 9, 11, 13, W, 0);
    /* EXPORT */
    ic_rect(s_icons[AG_ICON_EXPORT], 2, 3, 10, 13, W, 0);
    ic_line(s_icons[AG_ICON_EXPORT], 7, 8, 14, 8, G);
    ic_line(s_icons[AG_ICON_EXPORT], 11, 5, 14, 8, G);
    ic_line(s_icons[AG_ICON_EXPORT], 11, 11, 14, 8, G);
    /* IMPORT (DataTypes) */
    ic_rect(s_icons[AG_ICON_IMPORT], 5, 3, 13, 13, W, 0);
    ic_line(s_icons[AG_ICON_IMPORT], 1, 8, 9, 8, B);
    ic_line(s_icons[AG_ICON_IMPORT], 6, 5, 9, 8, B);
    ic_line(s_icons[AG_ICON_IMPORT], 6, 11, 9, 8, B);
    /* CUT */
    ic_line(s_icons[AG_ICON_CUT], 4, 3, 12, 11, W);
    ic_line(s_icons[AG_ICON_CUT], 12, 3, 4, 11, W);
    ic_rect(s_icons[AG_ICON_CUT], 3, 11, 5, 13, R, 0);
    ic_rect(s_icons[AG_ICON_CUT], 10, 11, 12, 13, R, 0);
    /* COPY */
    ic_rect(s_icons[AG_ICON_COPY], 2, 2, 9, 10, D, 0);
    ic_rect(s_icons[AG_ICON_COPY], 6, 5, 13, 13, W, 0);
    /* PASTE */
    ic_rect(s_icons[AG_ICON_PASTE], 3, 3, 12, 14, Y, 0);
    ic_rect(s_icons[AG_ICON_PASTE], 6, 1, 9, 4, W, 1);
    /* UNDO */
    ic_line(s_icons[AG_ICON_UNDO], 3, 7, 11, 7, Y);
    ic_line(s_icons[AG_ICON_UNDO], 3, 7, 6, 4, Y);
    ic_line(s_icons[AG_ICON_UNDO], 3, 7, 6, 10, Y);
    ic_line(s_icons[AG_ICON_UNDO], 11, 7, 11, 12, Y);
    /* REDO */
    ic_line(s_icons[AG_ICON_REDO], 4, 7, 12, 7, G);
    ic_line(s_icons[AG_ICON_REDO], 12, 7, 9, 4, G);
    ic_line(s_icons[AG_ICON_REDO], 12, 7, 9, 10, G);
    ic_line(s_icons[AG_ICON_REDO], 4, 7, 4, 12, G);
    /* ZOOM IN / OUT / FIT */
    for (i = AG_ICON_ZOOM_IN; i <= AG_ICON_ZOOM_FIT; i++) {
        ic_rect(s_icons[i], 2, 2, 10, 10, B, 0);
        ic_line(s_icons[i], 10, 10, 14, 14, W);
    }
    ic_line(s_icons[AG_ICON_ZOOM_IN], 6, 4, 6, 8, W);
    ic_line(s_icons[AG_ICON_ZOOM_IN], 4, 6, 8, 6, W);
    ic_line(s_icons[AG_ICON_ZOOM_OUT], 4, 6, 8, 6, W);
    ic_rect(s_icons[AG_ICON_ZOOM_FIT], 4, 4, 8, 8, Y, 0);
    /* ENHANCED SCALING */
    ic_rect(s_icons[AG_ICON_SCALE_SMOOTH], 2, 2, 13, 13, B, 0);
    ic_rect(s_icons[AG_ICON_SCALE_SMOOTH], 4, 4, 8, 8, G, 1);
    ic_line(s_icons[AG_ICON_SCALE_SMOOTH], 8, 8, 12, 12, Y);
    ic_line(s_icons[AG_ICON_SCALE_SMOOTH], 10, 12, 12, 12, Y);
    ic_line(s_icons[AG_ICON_SCALE_SMOOTH], 12, 10, 12, 12, Y);
    /* GRID */
    for (i = 2; i <= 14; i += 4) {
        ic_line(s_icons[AG_ICON_GRID], i, 2, i, 14, D);
        ic_line(s_icons[AG_ICON_GRID], 2, i, 14, i, D);
    }
    /* MOVE */
    ic_line(s_icons[AG_ICON_MOVE], 8, 1, 8, 14, W);
    ic_line(s_icons[AG_ICON_MOVE], 1, 8, 14, 8, W);
    ic_line(s_icons[AG_ICON_MOVE], 8, 1, 6, 3, B); ic_line(s_icons[AG_ICON_MOVE], 8, 1, 10, 3, B);
    ic_line(s_icons[AG_ICON_MOVE], 8, 14, 6, 12, B); ic_line(s_icons[AG_ICON_MOVE], 8, 14, 10, 12, B);
    /* RECT SEL */
    for (i = 2; i <= 13; i += 2) {
        ic_px(s_icons[AG_ICON_RECT_SEL], i, 3, W);
        ic_px(s_icons[AG_ICON_RECT_SEL], i, 12, W);
        ic_px(s_icons[AG_ICON_RECT_SEL], 2, i, W);
        ic_px(s_icons[AG_ICON_RECT_SEL], 13, i, W);
    }
    /* ELLIPSE SEL */
    for (y = 2; y <= 13; y++) {
        for (x = 2; x <= 13; x++) {
            int dx = x - 8, dy = y - 8;
            int d2 = dx * dx + dy * dy;
            if (d2 >= 20 && d2 <= 30 && ((x + y) & 1)) ic_px(s_icons[AG_ICON_ELLIPSE_SEL], x, y, W);
        }
    }
    /* LASSO */
    ic_rect(s_icons[AG_ICON_LASSO_SEL], 3, 3, 12, 10, Y, 0);
    ic_line(s_icons[AG_ICON_LASSO_SEL], 8, 10, 8, 14, Y);
    /* WAND */
    ic_line(s_icons[AG_ICON_WAND_SEL], 3, 13, 11, 5, W);
    ic_line(s_icons[AG_ICON_WAND_SEL], 11, 2, 11, 8, Y);
    ic_line(s_icons[AG_ICON_WAND_SEL], 8, 5, 14, 5, Y);
    /* CROP */
    ic_line(s_icons[AG_ICON_CROP], 4, 1, 4, 12, W);
    ic_line(s_icons[AG_ICON_CROP], 1, 4, 12, 4, W);
    ic_line(s_icons[AG_ICON_CROP], 12, 4, 12, 15, W);
    ic_line(s_icons[AG_ICON_CROP], 4, 12, 15, 12, W);
    /* EYEDROP */
    ic_line(s_icons[AG_ICON_EYEDROP], 3, 13, 11, 5, B);
    ic_rect(s_icons[AG_ICON_EYEDROP], 10, 2, 13, 5, R, 1);
    /* BUCKET */
    ic_rect(s_icons[AG_ICON_BUCKET], 4, 5, 11, 12, B, 1);
    ic_line(s_icons[AG_ICON_BUCKET], 11, 8, 14, 13, Y);
    /* GRADIENT */
    for (x = 2; x <= 13; x++) {
        uint32_t v = (uint32_t)((x - 2) * 255 / 11);
        uint32_t c = 0xFF000000U | (v << 16) | (v << 8) | 220U;
        ic_line(s_icons[AG_ICON_GRADIENT], x, 3, x, 12, c);
    }
    /* BRUSH */
    ic_line(s_icons[AG_ICON_BRUSH], 12, 2, 6, 9, Y);
    ic_rect(s_icons[AG_ICON_BRUSH], 3, 9, 7, 13, R, 1);
    /* PENCIL */
    ic_line(s_icons[AG_ICON_PENCIL], 3, 13, 12, 4, Y);
    ic_line(s_icons[AG_ICON_PENCIL], 4, 13, 13, 4, Y);
    ic_px(s_icons[AG_ICON_PENCIL], 2, 14, W);
    /* AIRBRUSH */
    ic_line(s_icons[AG_ICON_AIRBRUSH], 5, 11, 13, 3, D);
    ic_px(s_icons[AG_ICON_AIRBRUSH], 2, 12, B); ic_px(s_icons[AG_ICON_AIRBRUSH], 4, 14, B);
    ic_px(s_icons[AG_ICON_AIRBRUSH], 2, 14, B); ic_px(s_icons[AG_ICON_AIRBRUSH], 3, 10, B);
    /* ERASER */
    ic_rect(s_icons[AG_ICON_ERASER], 3, 6, 12, 12, 0xFFF299A5U, 1);
    ic_rect(s_icons[AG_ICON_ERASER], 3, 6, 8, 12, W, 1);
    /* CLONE */
    ic_rect(s_icons[AG_ICON_CLONE], 6, 2, 9, 8, D, 1);
    ic_rect(s_icons[AG_ICON_CLONE], 3, 9, 12, 13, B, 1);
    /* SMUDGE */
    ic_line(s_icons[AG_ICON_SMUDGE], 4, 12, 11, 4, Y);
    ic_rect(s_icons[AG_ICON_SMUDGE], 9, 2, 13, 6, W, 0);
    /* DODGE */
    ic_rect(s_icons[AG_ICON_DODGE], 4, 2, 11, 9, Y, 1);
    ic_line(s_icons[AG_ICON_DODGE], 8, 9, 8, 14, W);
    /* PATH (Vector) */
    ic_line(s_icons[AG_ICON_PATH], 3, 12, 8, 3, B);
    ic_line(s_icons[AG_ICON_PATH], 8, 3, 13, 12, B);
    ic_rect(s_icons[AG_ICON_PATH], 7, 2, 9, 4, Y, 1);
    ic_rect(s_icons[AG_ICON_PATH], 2, 11, 4, 13, Y, 1);
    ic_rect(s_icons[AG_ICON_PATH], 12, 11, 14, 13, Y, 1);
    /* TEXT */
    ic_line(s_icons[AG_ICON_TEXT], 3, 3, 12, 3, W);
    ic_line(s_icons[AG_ICON_TEXT], 8, 3, 8, 13, W);
    ic_line(s_icons[AG_ICON_TEXT], 5, 13, 11, 13, W);
    /* LAYERS / CHANNELS / HISTORY / HISTOGRAM / SWATCHES */
    ic_rect(s_icons[AG_ICON_LAYER_NEW], 2, 4, 10, 10, B, 0);
    ic_rect(s_icons[AG_ICON_LAYER_NEW], 5, 7, 13, 13, G, 0);
    ic_rect(s_icons[AG_ICON_LAYER_VEC], 3, 3, 12, 12, Y, 0);
    ic_line(s_icons[AG_ICON_LAYER_VEC], 3, 12, 12, 3, B);
    ic_rect(s_icons[AG_ICON_LAYER_DUP], 2, 2, 9, 9, W, 0);
    ic_rect(s_icons[AG_ICON_LAYER_DUP], 6, 6, 13, 13, B, 0);
    ic_line(s_icons[AG_ICON_LAYER_DEL], 3, 3, 12, 12, R);
    ic_line(s_icons[AG_ICON_LAYER_DEL], 12, 3, 3, 12, R);
    ic_rect(s_icons[AG_ICON_CHANNELS], 2, 3, 13, 5, R, 1);
    ic_rect(s_icons[AG_ICON_CHANNELS], 2, 7, 13, 9, G, 1);
    ic_rect(s_icons[AG_ICON_CHANNELS], 2, 11, 13, 13, B, 1);
    ic_rect(s_icons[AG_ICON_HISTORY], 3, 3, 12, 12, Y, 0);
    ic_line(s_icons[AG_ICON_HISTORY], 8, 5, 8, 8, W);
    ic_line(s_icons[AG_ICON_HISTORY], 8, 8, 11, 9, W);
    ic_line(s_icons[AG_ICON_HISTOGRAM], 3, 13, 3, 9, B);
    ic_line(s_icons[AG_ICON_HISTOGRAM], 6, 13, 6, 5, G);
    ic_line(s_icons[AG_ICON_HISTOGRAM], 9, 13, 9, 3, Y);
    ic_line(s_icons[AG_ICON_HISTOGRAM], 12, 13, 12, 7, R);
    ic_rect(s_icons[AG_ICON_SWATCHES], 2, 2, 7, 7, R, 1);
    ic_rect(s_icons[AG_ICON_SWATCHES], 8, 2, 13, 7, Y, 1);
    ic_rect(s_icons[AG_ICON_SWATCHES], 2, 8, 7, 13, G, 1);
    ic_rect(s_icons[AG_ICON_SWATCHES], 8, 8, 13, 13, B, 1);
    /* FLIP / ROTATE / FILTERS / COLORS / AREXX / CLIPBOARD */
    ic_line(s_icons[AG_ICON_FLIP_H], 8, 2, 8, 13, D);
    ic_rect(s_icons[AG_ICON_FLIP_H], 2, 4, 6, 11, B, 1);
    ic_rect(s_icons[AG_ICON_FLIP_H], 10, 4, 14, 11, W, 0);
    ic_line(s_icons[AG_ICON_FLIP_V], 2, 8, 13, 8, D);
    ic_rect(s_icons[AG_ICON_FLIP_V], 4, 2, 11, 6, B, 1);
    ic_rect(s_icons[AG_ICON_FLIP_V], 4, 10, 11, 14, W, 0);
    ic_rect(s_icons[AG_ICON_ROTATE], 4, 4, 11, 11, G, 0);
    ic_line(s_icons[AG_ICON_ROTATE], 11, 2, 14, 5, Y);
    ic_line(s_icons[AG_ICON_FILTER], 3, 3, 13, 3, B);
    ic_line(s_icons[AG_ICON_FILTER], 3, 3, 8, 9, B);
    ic_line(s_icons[AG_ICON_FILTER], 13, 3, 8, 9, B);
    ic_line(s_icons[AG_ICON_FILTER], 8, 9, 8, 14, Y);
    /* BLUR (soft drop) */
    ic_rect(s_icons[AG_ICON_BLUR], 6, 3, 9, 12, B, 1);
    ic_rect(s_icons[AG_ICON_BLUR], 4, 6, 11, 11, 0xFF93C5FDU, 0);
    /* SHARPEN (triangle) */
    ic_line(s_icons[AG_ICON_SHARPEN], 8, 2, 3, 13, Y);
    ic_line(s_icons[AG_ICON_SHARPEN], 8, 2, 13, 13, Y);
    ic_line(s_icons[AG_ICON_SHARPEN], 3, 13, 13, 13, Y);
    /* EMBOSS (bevel square) */
    ic_rect(s_icons[AG_ICON_EMBOSS], 3, 3, 12, 12, D, 1);
    ic_line(s_icons[AG_ICON_EMBOSS], 3, 3, 12, 3, W);
    ic_line(s_icons[AG_ICON_EMBOSS], 3, 3, 3, 12, W);
    /* EDGE (outline diamond) */
    ic_line(s_icons[AG_ICON_EDGE], 8, 2, 14, 8, G);
    ic_line(s_icons[AG_ICON_EDGE], 14, 8, 8, 14, G);
    ic_line(s_icons[AG_ICON_EDGE], 8, 14, 2, 8, G);
    ic_line(s_icons[AG_ICON_EDGE], 2, 8, 8, 2, G);
    /* VIGNETTE */
    ic_rect(s_icons[AG_ICON_VIGNETTE], 2, 2, 13, 13, D, 0);
    ic_rect(s_icons[AG_ICON_VIGNETTE], 5, 5, 10, 10, W, 1);
    /* SHADOW */
    ic_rect(s_icons[AG_ICON_SHADOW], 5, 5, 13, 13, D, 1);
    ic_rect(s_icons[AG_ICON_SHADOW], 2, 2, 10, 10, W, 1);
    /* COLORS */
    ic_rect(s_icons[AG_ICON_COLORS], 2, 2, 8, 8, R, 1);
    ic_rect(s_icons[AG_ICON_COLORS], 7, 4, 13, 10, G, 1);
    ic_rect(s_icons[AG_ICON_COLORS], 4, 7, 10, 13, B, 1);
    /* AREXX (lightning/script) */
    ic_line(s_icons[AG_ICON_AREXX], 10, 2, 5, 8, P);
    ic_line(s_icons[AG_ICON_AREXX], 5, 8, 10, 8, Y);
    ic_line(s_icons[AG_ICON_AREXX], 10, 8, 6, 14, P);
    /* CLIPBOARD */
    ic_rect(s_icons[AG_ICON_CLIPBOARD], 3, 3, 12, 14, B, 0);
    ic_rect(s_icons[AG_ICON_CLIPBOARD], 5, 1, 10, 4, Y, 1);
    ic_line(s_icons[AG_ICON_CLIPBOARD], 5, 7, 10, 7, W);
    ic_line(s_icons[AG_ICON_CLIPBOARD], 5, 10, 10, 10, W);

    s_icons_built = 1;
}

uint32_t *ag_get_icon(int icon_id)
{
    if (!s_icons_built) ag_build_icons();
    if (icon_id < 0 || icon_id >= AG_ICON_COUNT) icon_id = 0;
    return s_icons[icon_id];
}

/* ---- Software Framebuffer Primitives ---- */

static void fb_fill(AgApp *app, int x, int y, int w, int h, uint32_t col)
{
    int x0 = ag_clamp(x, 0, app->fb_w);
    int y0 = ag_clamp(y, 0, app->fb_h);
    int x1 = ag_clamp(x + w, 0, app->fb_w);
    int y1 = ag_clamp(y + h, 0, app->fb_h);
    int ry, rx;
    for (ry = y0; ry < y1; ry++) {
        uint32_t *row = app->fb + (size_t)ry * (size_t)app->fb_w;
        for (rx = x0; rx < x1; rx++) row[rx] = col;
    }
}

static void fb_rect(AgApp *app, int x, int y, int w, int h, uint32_t col)
{
    fb_fill(app, x, y, w, 1, col);
    fb_fill(app, x, y + h - 1, w, 1, col);
    fb_fill(app, x, y, 1, h, col);
    fb_fill(app, x + w - 1, y, 1, h, col);
}

static void fb_bevel(AgApp *app, int x, int y, int w, int h, uint32_t bg, int active)
{
    fb_fill(app, x, y, w, h, active ? COL_BTN_ACTIVE : bg);
    fb_fill(app, x, y, w, 1, active ? COL_ACCENT : COL_BORDER_LIGHT);
    fb_fill(app, x, y, 1, h, active ? COL_ACCENT : COL_BORDER_LIGHT);
    fb_fill(app, x, y + h - 1, w, 1, COL_BORDER_DARK);
    fb_fill(app, x + w - 1, y, 1, h, COL_BORDER_DARK);
}

static void fb_text(AgApp *app, int x, int y, const char *s, uint32_t col)
{
    if (!s) return;
    while (*s) {
        unsigned char ch = (unsigned char)*s++;
        if (ch >= 32 && ch < 128) {
            const uint8_t *g = fw_font8x8[ch - 32];
            int gy, gx;
            for (gy = 0; gy < 8; gy++) {
                int py = y + gy;
                uint8_t bits = g[gy];
                if (py < 0 || py >= app->fb_h) continue;
                for (gx = 0; gx < 8; gx++) {
                    int px = x + gx;
                    if (px >= 0 && px < app->fb_w && (bits & (0x80U >> gx))) {
                        app->fb[(size_t)py * (size_t)app->fb_w + (size_t)px] = col;
                    }
                }
            }
        }
        x += 8;
    }
}

static void fb_text_clip(AgApp *app, int x, int y, int max_chars, const char *s, uint32_t col)
{
    char buf[64];
    int n = max_chars < 63 ? max_chars : 63;
    if (!s || n <= 0) return;
    ag_strlcpy(buf, s, (size_t)(n + 1));
    fb_text(app, x, y, buf, col);
}

static void fb_icon(AgApp *app, int x, int y, int icon_id)
{
    uint32_t *ic = ag_get_icon(icon_id);
    int iy, ix;
    for (iy = 0; iy < 16; iy++) {
        int py = y + iy;
        if (py < 0 || py >= app->fb_h) continue;
        for (ix = 0; ix < 16; ix++) {
            int px = x + ix;
            uint32_t c = ic[iy * 16 + ix];
            if (px >= 0 && px < app->fb_w && (c >> 24) > 128) {
                app->fb[(size_t)py * (size_t)app->fb_w + (size_t)px] = c;
            }
        }
    }
}

/* ---- UI Layout Geometry ---- */

void ag_layout_ui(AgApp *app)
{
    int w = app->win_w > 320 ? app->win_w : 640;
    int h = app->win_h > 200 ? app->win_h : 480;
    int top_y = 0;
    int status_h = 22;
    int left_w = app->opts.show_docks ? 172 : 0;
    int right_w = app->opts.show_docks ? 228 : 0;

    if (w < 640) { left_w = app->opts.show_docks ? 136 : 0; right_w = app->opts.show_docks ? 176 : 0; }

    if (app->opts.show_ribbon) {
        app->rc_ribbon_tabs.x = 0; app->rc_ribbon_tabs.y = 0;
        app->rc_ribbon_tabs.w = w; app->rc_ribbon_tabs.h = 22;
        app->rc_ribbon_bar.x  = 0; app->rc_ribbon_bar.y  = 22;
        app->rc_ribbon_bar.w  = w; app->rc_ribbon_bar.h  = 40;
        top_y = 62;
    } else {
        memset(&app->rc_ribbon_tabs, 0, sizeof(app->rc_ribbon_tabs));
        memset(&app->rc_ribbon_bar, 0, sizeof(app->rc_ribbon_bar));
    }

    {
        int body_h = h - top_y - status_h;
        if (body_h < 64) body_h = 64;

        app->rc_left_dock.x = 0; app->rc_left_dock.y = top_y;
        app->rc_left_dock.w = left_w; app->rc_left_dock.h = body_h;

        app->rc_toolbox.x = 0; app->rc_toolbox.y = top_y;
        app->rc_toolbox.w = left_w; app->rc_toolbox.h = (body_h * 52) / 100;
        if (app->rc_toolbox.h > 286) app->rc_toolbox.h = 286;

        app->rc_toolopts.x = 0; app->rc_toolopts.y = top_y + app->rc_toolbox.h;
        app->rc_toolopts.w = left_w; app->rc_toolopts.h = body_h - app->rc_toolbox.h;

        app->rc_right_dock.x = w - right_w; app->rc_right_dock.y = top_y;
        app->rc_right_dock.w = right_w; app->rc_right_dock.h = body_h;

        app->rc_upper_dock.x = w - right_w; app->rc_upper_dock.y = top_y;
        app->rc_upper_dock.w = right_w; app->rc_upper_dock.h = (body_h * 54) / 100;

        app->rc_lower_dock.x = w - right_w; app->rc_lower_dock.y = top_y + app->rc_upper_dock.h;
        app->rc_lower_dock.w = right_w; app->rc_lower_dock.h = body_h - app->rc_upper_dock.h;

        app->rc_canvas_area.x = left_w; app->rc_canvas_area.y = top_y;
        app->rc_canvas_area.w = w - left_w - right_w; app->rc_canvas_area.h = body_h;
    }

    app->rc_status_bar.x = 0; app->rc_status_bar.y = h - status_h;
    app->rc_status_bar.w = w; app->rc_status_bar.h = status_h;
}

/* ---- Ribbon Definitions (Icon + Text Buttons on Every Tab) ---- */
typedef struct AgRibbonBtn {
    int         cmd;
    int         icon;
    const char *label;
} AgRibbonBtn;

static const AgRibbonBtn s_rib_file[] = {
    { AG_CMD_NEW,                  AG_ICON_NEW,          "New"    },
    { AG_CMD_OPEN,                 AG_ICON_OPEN,         "Open"   },
    { AG_CMD_SAVE_XCF,             AG_ICON_SAVE,         "Save"   },
    { AG_CMD_SAVE_AS,              AG_ICON_SAVE,         "SaveAs" },
    { AG_CMD_IMPORT_DT,            AG_ICON_IMPORT,       "ImpDT"  },
    { AG_CMD_EXPORT_PNG,           AG_ICON_EXPORT,       "PNG"    },
    { AG_CMD_EXPORT_ILBM,          AG_ICON_EXPORT,       "ILBM"   },
    { AG_CMD_CUT,                  AG_ICON_CUT,          "Cut"    },
    { AG_CMD_COPY,                 AG_ICON_COPY,         "Copy"   },
    { AG_CMD_PASTE,                AG_ICON_PASTE,        "Paste"  },
    { AG_CMD_CLIP_UNIT_CYCLE,      AG_ICON_CLIPBOARD,    "Clip#"  },
    { AG_CMD_UNDO,                 AG_ICON_UNDO,         "Undo"   },
    { AG_CMD_REDO,                 AG_ICON_REDO,         "Redo"   },
    { AG_CMD_TOGGLE_ENHANCED_SCALE,AG_ICON_SCALE_SMOOTH, "Scale"  },
    { AG_CMD_AREXX_RUN,            AG_ICON_AREXX,        "ARexx"  },
    { AG_CMD_TOGGLE_GRID,          AG_ICON_GRID,         "Grid"   },
    { 0, 0, NULL }
};

static const AgRibbonBtn s_rib_paint[] = {
    { AG_CMD_TOOL_BASE + AG_TOOL_BRUSH,    AG_ICON_BRUSH,    "Brush"  },
    { AG_CMD_TOOL_BASE + AG_TOOL_PENCIL,   AG_ICON_PENCIL,   "Pencil" },
    { AG_CMD_TOOL_BASE + AG_TOOL_AIRBRUSH, AG_ICON_AIRBRUSH, "Air"    },
    { AG_CMD_TOOL_BASE + AG_TOOL_ERASER,   AG_ICON_ERASER,   "Eraser" },
    { AG_CMD_TOOL_BASE + AG_TOOL_BUCKET,   AG_ICON_BUCKET,   "Fill"   },
    { AG_CMD_TOOL_BASE + AG_TOOL_GRADIENT, AG_ICON_GRADIENT, "Grad"   },
    { AG_CMD_TOOL_BASE + AG_TOOL_CLONE,    AG_ICON_CLONE,    "Clone"  },
    { AG_CMD_TOOL_BASE + AG_TOOL_SMUDGE,   AG_ICON_SMUDGE,   "Smudge" },
    { AG_CMD_TOOL_BASE + AG_TOOL_DODGE,    AG_ICON_DODGE,    "Dodge"  },
    { AG_CMD_TOOL_BASE + AG_TOOL_PATH,     AG_ICON_PATH,     "Vector" },
    { AG_CMD_TOOL_BASE + AG_TOOL_TEXT,     AG_ICON_TEXT,     "Text"   },
    { AG_CMD_TOOL_BASE + AG_TOOL_EYEDROP,  AG_ICON_EYEDROP,  "Pick"   },
    { AG_CMD_COL_SWAP_FGBG,                AG_ICON_COLORS,   "Swap"   },
    { AG_CMD_AREXX_M3,                     AG_ICON_AREXX,    "Macro"  },
    { 0, 0, NULL }
};

static const AgRibbonBtn s_rib_select[] = {
    { AG_CMD_TOOL_BASE + AG_TOOL_RECT_SEL,    AG_ICON_RECT_SEL,    "Rect"   },
    { AG_CMD_TOOL_BASE + AG_TOOL_ELLIPSE_SEL, AG_ICON_ELLIPSE_SEL, "Oval"   },
    { AG_CMD_TOOL_BASE + AG_TOOL_LASSO_SEL,   AG_ICON_LASSO_SEL,   "Lasso"  },
    { AG_CMD_TOOL_BASE + AG_TOOL_WAND_SEL,    AG_ICON_WAND_SEL,    "Wand"   },
    { AG_CMD_SEL_ALL,                         AG_ICON_RECT_SEL,    "All"    },
    { AG_CMD_SEL_NONE,                        AG_ICON_LAYER_DEL,   "None"   },
    { AG_CMD_SEL_INVERT,                      AG_ICON_COLORS,      "InvSel" },
    { AG_CMD_EXPORT_DT_SEL,                   AG_ICON_EXPORT,      "ExpSel" },
    { AG_CMD_TOOL_BASE + AG_TOOL_CROP,        AG_ICON_CROP,        "Crop"   },
    { AG_CMD_TOOL_BASE + AG_TOOL_MOVE,        AG_ICON_MOVE,        "Move"   },
    { AG_CMD_IMG_FLIP_H,                      AG_ICON_FLIP_H,      "FlipH"  },
    { AG_CMD_IMG_FLIP_V,                      AG_ICON_FLIP_V,      "FlipV"  },
    { AG_CMD_IMG_ROTATE_CW,                   AG_ICON_ROTATE,      "Rot90"  },
    { AG_CMD_IMG_SCALE_HALF,                  AG_ICON_SCALE_SMOOTH,"50%"    },
    { 0, 0, NULL }
};

static const AgRibbonBtn s_rib_layers[] = {
    { AG_CMD_LAYER_NEW,         AG_ICON_LAYER_NEW, "+Layer" },
    { AG_CMD_LAYER_NEW_VECTOR,  AG_ICON_LAYER_VEC, "+Vec"   },
    { AG_CMD_LAYER_NEW_TEXT,    AG_ICON_TEXT,      "+Text"  },
    { AG_CMD_LAYER_DUP,         AG_ICON_LAYER_DUP, "Dup"    },
    { AG_CMD_LAYER_DEL,         AG_ICON_LAYER_DEL, "Del"    },
    { AG_CMD_LAYER_RASTERIZE,   AG_ICON_FILTER,    "Rast"   },
    { AG_CMD_IMG_FLATTEN,       AG_ICON_SAVE,      "Flat"   },
    { AG_CMD_COL_BRIGHT_UP,     AG_ICON_DODGE,     "Brit+"  },
    { AG_CMD_COL_CONTRAST_UP,   AG_ICON_COLORS,    "Cont+"  },
    { AG_CMD_COL_VIBRANCE_UP,   AG_ICON_SWATCHES,  "Vibr+"  },
    { AG_CMD_COL_INVERT,        AG_ICON_COLORS,    "Invert" },
    { AG_CMD_COL_DESATURATE,    AG_ICON_CHANNELS,  "Gray"   },
    { AG_CMD_COL_AUTO_LEVELS,   AG_ICON_HISTOGRAM, "Levels" },
    { 0, 0, NULL }
};

static const AgRibbonBtn s_rib_filters[] = {
    { AG_CMD_FLT_BLUR,        AG_ICON_BLUR,      "Blur"    },
    { AG_CMD_FLT_SHARPEN,     AG_ICON_SHARPEN,   "Sharp"   },
    { AG_CMD_FLT_EMBOSS,      AG_ICON_EMBOSS,    "Emboss"  },
    { AG_CMD_FLT_EDGE,        AG_ICON_EDGE,      "Edge"    },
    { AG_CMD_FLT_POSTERIZE,   AG_ICON_SWATCHES,  "Poster"  },
    { AG_CMD_FLT_PIXELIZE,    AG_ICON_GRID,      "Pixel"   },
    { AG_CMD_FLT_NOISE,       AG_ICON_AIRBRUSH,  "Noise"   },
    { AG_CMD_COL_SEPIA,       AG_ICON_COLORS,    "Sepia"   },
    { AG_CMD_FLT_VIGNETTE,    AG_ICON_VIGNETTE,  "Vign"    },
    { AG_CMD_FLT_DROP_SHADOW, AG_ICON_SHADOW,    "Shadow"  },
    { AG_CMD_FLT_NDE_TOGGLE,  AG_ICON_FILTER,    "NDE On"  },
    { AG_CMD_FLT_NDE_CLEAR,   AG_ICON_LAYER_DEL, "ClrNDE"  },
    { AG_CMD_AREXX_M1,        AG_ICON_AREXX,     "Vintage" },
    { 0, 0, NULL }
};

static const AgRibbonBtn *ribbon_for_tab(AgRibbonTab tab)
{
    switch (tab) {
    case AG_TAB_FILE:    return s_rib_file;
    case AG_TAB_PAINT:   return s_rib_paint;
    case AG_TAB_SELECT:  return s_rib_select;
    case AG_TAB_LAYERS:  return s_rib_layers;
    case AG_TAB_FILTERS: return s_rib_filters;
    default:             return s_rib_paint;
    }
}

/* ---- Render Sections ---- */

typedef struct AgTipRect { int x, y, w, h, cmd; const char *lbl; } AgTipRect;
static AgTipRect g_ag_tips[64];
static int g_ag_tip_cnt = 0;
static int g_ag_hover_x = -1, g_ag_hover_y = -1;

int ag_set_hover_pos(int mx, int my)
{
    static int last_idx = -1;
    g_ag_hover_x = mx;
    g_ag_hover_y = my;
    int idx = -1;
    for (int i = g_ag_tip_cnt - 1; i >= 0; i--) {
        if (mx >= g_ag_tips[i].x && mx < g_ag_tips[i].x + g_ag_tips[i].w &&
            my >= g_ag_tips[i].y && my < g_ag_tips[i].y + g_ag_tips[i].h) {
            idx = i; break;
        }
    }
    if (idx != last_idx) { last_idx = idx; return 1; }
    return 0;
}

static void ag_record_tip(int x, int y, int w, int h, int cmd, const char *lbl)
{
    if (g_ag_tip_cnt >= 64 || !lbl || !lbl[0]) return;
    g_ag_tips[g_ag_tip_cnt].x = x;
    g_ag_tips[g_ag_tip_cnt].y = y;
    g_ag_tips[g_ag_tip_cnt].w = w;
    g_ag_tips[g_ag_tip_cnt].h = h;
    g_ag_tips[g_ag_tip_cnt].cmd = cmd;
    g_ag_tips[g_ag_tip_cnt].lbl = lbl;
    g_ag_tip_cnt++;
}

static void render_ribbon(AgApp *app)
{
    static const char *tab_names[AG_TAB_COUNT] = {
        "File & Edit", "Paint & Draw", "Select & Xform", "Layers & Colors", "Filters (NDE)"
    };
    static const int tab_icons[AG_TAB_COUNT] = {
        AG_ICON_OPEN, AG_ICON_BRUSH, AG_ICON_RECT_SEL, AG_ICON_LAYER_NEW, AG_ICON_FILTER
    };
    const AgRibbonBtn *btns;
    int i, x = 4;

    if (!app->opts.show_ribbon) return;

    /* Tab header strip WITH 16x16 icons on every tab */
    fb_fill(app, app->rc_ribbon_tabs.x, app->rc_ribbon_tabs.y, app->rc_ribbon_tabs.w, app->rc_ribbon_tabs.h, COL_BORDER_DARK);
    for (i = 0; i < AG_TAB_COUNT; i++) {
        int tw = 24 + (int)strlen(tab_names[i]) * 8 + 10;
        int act = (app->ribbon_tab == (AgRibbonTab)i);
        fb_bevel(app, x, 2, tw, 20, act ? COL_HEADER : COL_PANEL, act);
        fb_icon(app, x + 4, 4, tab_icons[i]);
        fb_text(app, x + 24, 8, tab_names[i], act ? COL_TEXT : COL_TEXT_DIM);
        x += tw + 2;
    }
    fb_text(app, app->fb_w - 176, 8, "ARexx: AMIGIMP.1", COL_TEXT_DIM);

    /* Icon + Text Ribbon Bar */
    fb_fill(app, app->rc_ribbon_bar.x, app->rc_ribbon_bar.y, app->rc_ribbon_bar.w, app->rc_ribbon_bar.h, COL_HEADER);
    fb_fill(app, 0, app->rc_ribbon_bar.y + app->rc_ribbon_bar.h - 1, app->fb_w, 1, COL_BORDER_DARK);

    g_ag_tip_cnt = 0;
    btns = ribbon_for_tab(app->ribbon_tab);
    x = 4;
    for (i = 0; btns[i].label; i++) {
        int bw = 54;
        int active = 0;
        if (x + bw > app->fb_w - 4) break;
        if (btns[i].cmd >= AG_CMD_TOOL_BASE && btns[i].cmd < AG_CMD_TOOL_BASE + AG_TOOL_COUNT) {
            active = ((int)app->tool.active_tool == btns[i].cmd - AG_CMD_TOOL_BASE);
        } else if (btns[i].cmd == AG_CMD_TOGGLE_GRID) {
            active = app->opts.show_grid;
        } else if (btns[i].cmd == AG_CMD_TOGGLE_ENHANCED_SCALE) {
            active = app->opts.enhanced_scaling;
        }
        fb_bevel(app, x, app->rc_ribbon_bar.y + 3, bw, 34, COL_BTN, active);
        ag_record_tip(x, app->rc_ribbon_bar.y + 3, bw, 34, btns[i].cmd, btns[i].label);
        fb_icon(app, x + (bw - 16) / 2, app->rc_ribbon_bar.y + 6, btns[i].icon);
        {
            int lw = (int)strlen(btns[i].label) * 8;
            int tx = x + (bw - lw) / 2;
            if (tx < x + 2) tx = x + 2;
            fb_text_clip(app, tx, app->rc_ribbon_bar.y + 25, 6, btns[i].label, active ? 0xFFFFFFFFU : COL_TEXT);
        }
        x += bw + 3;
    }
}

static void render_slider(AgApp *app, int x, int y, int w, const char *label, int val, int maxv)
{
    char buf[40];
    int fill_w = maxv > 0 ? (w - 2) * ag_clamp(val, 0, maxv) / maxv : 0;
    fb_fill(app, x, y, w, 16, COL_BORDER_DARK);
    fb_fill(app, x + 1, y + 1, fill_w, 14, COL_BTN_ACTIVE);
    fb_rect(app, x, y, w, 16, COL_BORDER_LIGHT);
    snprintf(buf, sizeof(buf), "%s: %d", label, val);
    fb_text_clip(app, x + 5, y + 4, (w - 8) / 8, buf, COL_TEXT);
}

static void render_left_dock(AgApp *app)
{
    static const int tool_icons[AG_TOOL_COUNT] = {
        AG_ICON_MOVE, AG_ICON_RECT_SEL, AG_ICON_ELLIPSE_SEL, AG_ICON_LASSO_SEL,
        AG_ICON_WAND_SEL, AG_ICON_CROP, AG_ICON_EYEDROP, AG_ICON_ZOOM_IN,
        AG_ICON_BUCKET, AG_ICON_GRADIENT, AG_ICON_BRUSH, AG_ICON_PENCIL,
        AG_ICON_AIRBRUSH, AG_ICON_ERASER, AG_ICON_CLONE, AG_ICON_SMUDGE,
        AG_ICON_DODGE, AG_ICON_PATH, AG_ICON_TEXT
    };
    int cols = 4, bw = 34, bh = 24, i;
    int bx0 = app->rc_toolbox.x + 8;
    int by0 = app->rc_toolbox.y + 22;
    char buf[48];

    if (!app->opts.show_docks || app->rc_left_dock.w <= 0) return;
    if (app->rc_left_dock.w < 156) { cols = 3; bw = 36; }

    fb_fill(app, app->rc_left_dock.x, app->rc_left_dock.y, app->rc_left_dock.w, app->rc_left_dock.h, COL_PANEL);
    fb_fill(app, app->rc_left_dock.x + app->rc_left_dock.w - 1, app->rc_left_dock.y, 1, app->rc_left_dock.h, COL_BORDER_DARK);

    fb_fill(app, app->rc_toolbox.x, app->rc_toolbox.y, app->rc_toolbox.w - 1, 18, COL_HEADER);
    fb_text(app, app->rc_toolbox.x + 6, app->rc_toolbox.y + 5, "Toolbox", COL_TEXT);

    for (i = 0; i < AG_TOOL_COUNT; i++) {
        int col = i % cols;
        int row = i / cols;
        int tx = bx0 + col * (bw + 4);
        int ty = by0 + row * (bh + 3);
        int act = ((int)app->tool.active_tool == i);
        if (ty + bh > app->rc_toolbox.y + app->rc_toolbox.h - 46) break;
        fb_bevel(app, tx, ty, bw, bh, COL_BTN, act);
        fb_icon(app, tx + (bw - 16) / 2, ty + 4, tool_icons[i]);
    }

    /* FG / BG Color Swatches */
    {
        int swy = app->rc_toolbox.y + app->rc_toolbox.h - 42;
        int swx = app->rc_toolbox.x + 12;
        fb_fill(app, swx + 16, swy + 10, 26, 22, app->tool.bg_color);
        fb_rect(app, swx + 16, swy + 10, 26, 22, COL_TEXT);
        fb_fill(app, swx, swy, 26, 22, app->tool.fg_color);
        fb_rect(app, swx, swy, 26, 22, COL_TEXT);
        fb_bevel(app, swx + 50, swy + 2, 46, 15, COL_BTN, 0);
        fb_text(app, swx + 56, swy + 6, "Swap", COL_TEXT);
        fb_bevel(app, swx + 50, swy + 19, 46, 15, COL_BTN, 0);
        fb_text(app, swx + 54, swy + 23, "Dflt", COL_TEXT);
    }

    /* Tool Options Dock */
    {
        int oy = app->rc_toolopts.y;
        int ox = app->rc_toolopts.x + 6;
        int ow = app->rc_toolopts.w - 14;
        fb_fill(app, app->rc_toolopts.x, oy, app->rc_toolopts.w - 1, 18, COL_HEADER);
        fb_text_clip(app, ox, oy + 5, ow / 8, ag_tool_name(app->tool.active_tool), COL_ACCENT);

        snprintf(buf, sizeof(buf), "Mode: %s", ag_blend_name(app->tool.paint_mode));
        fb_bevel(app, ox, oy + 24, ow, 18, COL_BTN, 0);
        fb_text_clip(app, ox + 4, oy + 29, (ow - 8) / 8, buf, COL_TEXT);

        render_slider(app, ox, oy + 48, ow, "Opacity", app->tool.opacity, 100);
        render_slider(app, ox, oy + 70, ow, "Size",    app->tool.brush_size, 64);
        render_slider(app, ox, oy + 92, ow, "Hard",    app->tool.hardness, 100);
        render_slider(app, ox, oy + 114, ow, "Tol",    app->tool.tolerance, 255);

        {
            static const char *bnames[AG_BRUSH_COUNT] = {
                "Round Soft", "Round Hard", "Square", "Callig",
                "Star", "Airbrush", "Charcoal", "Hatch"
            };
            snprintf(buf, sizeof(buf), "Tip: %s", bnames[app->tool.brush_shape % AG_BRUSH_COUNT]);
            fb_bevel(app, ox, oy + 138, ow, 18, COL_BTN, 0);
            fb_text_clip(app, ox + 4, oy + 143, (ow - 8) / 8, buf, COL_TEXT);
        }
    }
}

static void render_right_dock(AgApp *app)
{
    int rx, ry, rw;
    if (!app->opts.show_docks || app->rc_right_dock.w <= 0) return;

    rx = app->rc_right_dock.x;
    ry = app->rc_right_dock.y;
    rw = app->rc_right_dock.w;

    fb_fill(app, rx, ry, rw, app->rc_right_dock.h, COL_PANEL);
    fb_fill(app, rx, ry, 1, app->rc_right_dock.h, COL_BORDER_DARK);

    /* ---- Upper Dock: Icon + Label Tabs (Layers | Chan | Paths | Hist) ---- */
    {
        static const char *utabs[4] = { "Lyr", "Chn", "Vec", "Hst" };
        static const int   uicons[4] = { AG_ICON_LAYER_NEW, AG_ICON_CHANNELS, AG_ICON_PATH, AG_ICON_HISTORY };
        int tx = rx + 2, i;
        int uy = app->rc_upper_dock.y;
        int uh = app->rc_upper_dock.h;
        fb_fill(app, rx + 1, uy, rw - 1, 20, COL_BORDER_DARK);
        for (i = 0; i < 4; i++) {
            int tw = (rw - 10) / 4;
            int act = (app->upper_dock == (AgUpperDockTab)i);
            fb_bevel(app, tx, uy + 1, tw, 19, act ? COL_HEADER : COL_PANEL, act);
            fb_icon(app, tx + 2, uy + 3, uicons[i]);
            fb_text_clip(app, tx + 20, uy + 7, (tw - 22) / 8, utabs[i], act ? COL_TEXT : COL_TEXT_DIM);
            tx += tw + 2;
        }

        if (app->upper_dock == AG_DOCK_LAYERS) {
            AgLayer *act_ly = (app->img.layer_count > 0) ? &app->img.layers[app->img.active_layer] : NULL;
            char buf[48];
            int ycur = uy + 24;
            if (act_ly) {
                snprintf(buf, sizeof(buf), "Blend: %s", ag_blend_name(act_ly->blend));
                fb_bevel(app, rx + 6, ycur, rw - 12, 16, COL_BTN, 0);
                fb_text_clip(app, rx + 10, ycur + 4, (rw - 20) / 8, buf, COL_TEXT);
                ycur += 20;
                render_slider(app, rx + 6, ycur, rw - 12, "Layer Op", (act_ly->opacity * 100) / 255, 100);
                ycur += 20;
            }
            for (i = app->img.layer_count - 1; i >= 0; i--) {
                AgLayer *ly = &app->img.layers[i];
                int is_sel = (i == app->img.active_layer) || ((app->img.sel_layers_mask & (1U << i)) != 0);
                int row_h = 26;
                int ty, txp;
                if (ycur + row_h > uy + uh - 26) break;
                fb_fill(app, rx + 4, ycur, rw - 8, row_h - 2, is_sel ? COL_BTN_ACTIVE : COL_PANEL_ALT);
                fb_rect(app, rx + 4, ycur, rw - 8, row_h - 2, is_sel ? COL_ACCENT : COL_BORDER_DARK);
                fb_bevel(app, rx + 7, ycur + 4, 16, 16, COL_BTN, ly->visible);
                fb_text(app, rx + 11, ycur + 8, ly->visible ? "V" : "-", COL_TEXT);
                for (ty = 0; ty < 16; ty++) {
                    int sy = (ty * ly->h) / 16;
                    for (txp = 0; txp < 22; txp++) {
                        int sx = (txp * ly->w) / 22;
                        uint32_t px = ly->pixels ? ly->pixels[(size_t)sy * (size_t)ly->w + (size_t)sx] : 0;
                        uint32_t bg = (((txp >> 2) ^ (ty >> 2)) & 1) ? COL_CHECK_A : COL_CHECK_B;
                        uint32_t c  = ag_blend_pixel(bg, px, AG_BLEND_NORMAL, 255);
                        int fx = rx + 26 + txp, fy = ycur + 4 + ty;
                        if (fx < app->fb_w && fy < app->fb_h) {
                            app->fb[(size_t)fy * (size_t)app->fb_w + (size_t)fx] = c;
                        }
                    }
                }
                {
                    const char *badge = (ly->type == AG_LAYER_VECTOR) ? (ly->rasterized ? "[R]" : "[V]") :
                                        (ly->type == AG_LAYER_TEXT)   ? (ly->rasterized ? "[R]" : "[T]") :
                                        (ly->nde_enabled && ly->nde_filter != AG_NDE_NONE) ? "[fx]" : "";
                    snprintf(buf, sizeof(buf), "%s %s", badge, ly->name);
                    fb_text_clip(app, rx + 52, ycur + 8, (rw - 60) / 8, buf, COL_TEXT);
                }
                ycur += row_h;
            }
            {
                static const char *lbtns[6] = { "+New", "+Vec", "+Txt", "Dup", "Up", "Del" };
                int by = uy + uh - 22;
                int bx = rx + 4;
                int bw = (rw - 18) / 6;
                for (i = 0; i < 6; i++) {
                    fb_bevel(app, bx, by, bw, 18, COL_BTN, 0);
                    fb_text_clip(app, bx + 2, by + 5, bw / 8, lbtns[i], COL_TEXT);
                    bx += bw + 2;
                }
            }
        } else if (app->upper_dock == AG_DOCK_CHANNELS) {
            static const char *cnames[4] = { "Red", "Green", "Blue", "Alpha" };
            static const uint32_t ccols[4] = { 0xFFEF4444U, 0xFF22C55EU, 0xFF3B82F6U, 0xFFCBD5E1U };
            for (i = 0; i < 4; i++) {
                int cy = uy + 26 + i * 28;
                fb_fill(app, rx + 6, cy, rw - 12, 24, COL_PANEL_ALT);
                fb_bevel(app, rx + 10, cy + 4, 16, 16, COL_BTN, app->img.chan_vis[i]);
                fb_text(app, rx + 14, cy + 8, app->img.chan_vis[i] ? "V" : "-", COL_TEXT);
                fb_fill(app, rx + 32, cy + 5, 16, 14, ccols[i]);
                fb_text(app, rx + 54, cy + 8, cnames[i], COL_TEXT);
            }
        } else if (app->upper_dock == AG_DOCK_PATHS) {
            int cy = uy + 26;
            fb_text(app, rx + 8, cy, "GIMP 3.2 Vector Layers", COL_ACCENT);
            cy += 18;
            for (i = 0; i < app->img.layer_count; i++) {
                AgLayer *ly = &app->img.layers[i];
                if (ly->type == AG_LAYER_VECTOR) {
                    fb_fill(app, rx + 6, cy, rw - 12, 22, (i == app->img.active_layer) ? COL_BTN_ACTIVE : COL_PANEL_ALT);
                    fb_text_clip(app, rx + 10, cy + 7, (rw - 24) / 8, ly->name, COL_TEXT);
                    cy += 26;
                }
            }
        } else if (app->upper_dock == AG_DOCK_HISTORY) {
            int cy = uy + 26;
            for (i = 0; i < app->undo_count; i++) {
                int cur = (i == app->undo_pos - 1);
                if (cy + 18 > uy + uh - 6) break;
                fb_fill(app, rx + 6, cy, rw - 12, 16, cur ? COL_BTN_ACTIVE : COL_PANEL_ALT);
                fb_text_clip(app, rx + 10, cy + 4, (rw - 20) / 8, app->undo[i].label,
                             (i < app->undo_pos) ? COL_TEXT : COL_TEXT_DIM);
                cy += 18;
            }
        }
    }

    /* ---- Lower Dock: Icon + Label Tabs (Color | Brush | Swat | Hist) ---- */
    {
        static const char *ltabs[4] = { "Col", "Brs", "Swt", "Hst" };
        static const int   licons[4] = { AG_ICON_COLORS, AG_ICON_BRUSH, AG_ICON_SWATCHES, AG_ICON_HISTOGRAM };
        int tx = rx + 2, i;
        int ly = app->rc_lower_dock.y;
        int lh = app->rc_lower_dock.h;
        fb_fill(app, rx + 1, ly, rw - 1, 20, COL_BORDER_DARK);
        for (i = 0; i < 4; i++) {
            int tw = (rw - 10) / 4;
            int act = (app->lower_dock == (AgLowerDockTab)i);
            fb_bevel(app, tx, ly + 1, tw, 19, act ? COL_HEADER : COL_PANEL, act);
            fb_icon(app, tx + 2, ly + 3, licons[i]);
            fb_text_clip(app, tx + 20, ly + 7, (tw - 22) / 8, ltabs[i], act ? COL_TEXT : COL_TEXT_DIM);
            tx += tw + 2;
        }

        if (app->lower_dock == AG_LDOCK_COLORS) {
            int r = (int)((app->tool.fg_color >> 16) & 0xFFU);
            int g = (int)((app->tool.fg_color >> 8)  & 0xFFU);
            int b = (int)(app->tool.fg_color & 0xFFU);
            int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
            int k = 255 - mx;
            int c = mx > 0 ? ((mx - r) * 100) / mx : 0;
            int m = mx > 0 ? ((mx - g) * 100) / mx : 0;
            int y = mx > 0 ? ((mx - b) * 100) / mx : 0;
            int tic = c + m + y + (k * 100) / 255;
            char buf[48];

            render_slider(app, rx + 8, ly + 28, rw - 16, "R", r, 255);
            render_slider(app, rx + 8, ly + 50, rw - 16, "G", g, 255);
            render_slider(app, rx + 8, ly + 72, rw - 16, "B", b, 255);

            fb_fill(app, rx + 8, ly + 96, 48, 28, app->tool.fg_color);
            fb_rect(app, rx + 8, ly + 96, 48, 28, COL_TEXT);
            snprintf(buf, sizeof(buf), "#%02X%02X%02X", r, g, b);
            fb_text(app, rx + 64, ly + 100, buf, COL_TEXT);
            snprintf(buf, sizeof(buf), "Ink: %d%%", tic);
            fb_text(app, rx + 64, ly + 114, buf, COL_TEXT_DIM);
        } else if (app->lower_dock == AG_LDOCK_BRUSHES) {
            static const char *bn[AG_BRUSH_COUNT] = {
                "Soft", "Hard", "Sqre", "Call", "Star", "Air", "Char", "Htch"
            };
            for (i = 0; i < AG_BRUSH_COUNT; i++) {
                int bx = rx + 8 + (i % 4) * 50;
                int by = ly + 28 + (i / 4) * 44;
                int act = ((int)app->tool.brush_shape == i);
                if (bx + 46 > rx + rw) continue;
                fb_bevel(app, bx, by, 46, 38, COL_BTN, act);
                fb_text(app, bx + 6, by + 15, bn[i], COL_TEXT);
            }
        } else if (app->lower_dock == AG_LDOCK_SWATCHES) {
            for (i = 0; i < AG_PALETTE_SIZE; i++) {
                int sx = rx + 8 + (i % 8) * 25;
                int sy = ly + 28 + (i / 8) * 25;
                if (sx + 21 > rx + rw) continue;
                fb_fill(app, sx, sy, 21, 21, app->palette[i]);
                fb_rect(app, sx, sy, 21, 21, (app->palette[i] == app->tool.fg_color) ? 0xFFFFFFFFU : COL_BORDER_DARK);
            }
        } else if (app->lower_dock == AG_LDOCK_HISTOGRAM) {
            uint32_t peak = 1;
            int hx = rx + 8, hy = ly + 28, hw = rw - 16, hh = lh - 42;
            if (app->img.hist_dirty) ag_img_compute_histogram(&app->img);
            for (i = 0; i < 64; i++) {
                if (app->img.hist_l[i] > peak) peak = app->img.hist_l[i];
            }
            if (hh > 24) {
                fb_fill(app, hx, hy, hw, hh, COL_BORDER_DARK);
                for (i = 0; i < 64; i++) {
                    int bar_x = hx + (i * hw) / 64;
                    int bar_w = (hw / 64) + 1;
                    int bh = (int)((uint64_t)app->img.hist_l[i] * (uint64_t)(hh - 4) / peak);
                    fb_fill(app, bar_x, hy + hh - 2 - bh, bar_w, bh, 0xFF88A4C8U);
                }
                fb_rect(app, hx, hy, hw, hh, COL_BORDER_LIGHT);
            }
        }
    }
}

/* ---- Pure-Integer 16.8 Fixed-Point Bilinear Sample (MC68060-optimized) ---- */
static uint32_t sample_bilinear_16_8(const uint32_t *src, int w, int h, int fx, int fy)
{
    int x0 = fx >> 8, y0 = fy >> 8;
    int tx = fx & 0xFF, ty = fy & 0xFF;
    int x1, y1;
    uint32_t c00, c10, c01, c11;
    uint32_t itx = (uint32_t)(256 - tx), ity = (uint32_t)(256 - ty);
    uint32_t w00 = (itx * ity) >> 8;
    uint32_t w10 = ((uint32_t)tx * ity) >> 8;
    uint32_t w01 = (itx * (uint32_t)ty) >> 8;
    uint32_t w11 = ((uint32_t)tx * (uint32_t)ty) >> 8;
    uint32_t a, r, g, b;

    x0 = ag_clamp(x0, 0, w - 1);
    y0 = ag_clamp(y0, 0, h - 1);
    x1 = (x0 + 1 < w) ? x0 + 1 : x0;
    y1 = (y0 + 1 < h) ? y0 + 1 : y0;

    c00 = src[(size_t)y0 * (size_t)w + (size_t)x0];
    c10 = src[(size_t)y0 * (size_t)w + (size_t)x1];
    c01 = src[(size_t)y1 * (size_t)w + (size_t)x0];
    c11 = src[(size_t)y1 * (size_t)w + (size_t)x1];

    a = (((c00 >> 24) & 0xFFU) * w00 + ((c10 >> 24) & 0xFFU) * w10 + ((c01 >> 24) & 0xFFU) * w01 + ((c11 >> 24) & 0xFFU) * w11) >> 8;
    r = (((c00 >> 16) & 0xFFU) * w00 + ((c10 >> 16) & 0xFFU) * w10 + ((c01 >> 16) & 0xFFU) * w01 + ((c11 >> 16) & 0xFFU) * w11) >> 8;
    g = (((c00 >> 8)  & 0xFFU) * w00 + ((c10 >> 8)  & 0xFFU) * w10 + ((c01 >> 8)  & 0xFFU) * w01 + ((c11 >> 8)  & 0xFFU) * w11) >> 8;
    b = ((c00 & 0xFFU)         * w00 + (c10 & 0xFFU)         * w10 + (c01 & 0xFFU)         * w01 + (c11 & 0xFFU)         * w11) >> 8;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

static void render_canvas(AgApp *app)
{
    int cx = app->rc_canvas_area.x;
    int cy = app->rc_canvas_area.y;
    int cw = app->rc_canvas_area.w;
    int ch = app->rc_canvas_area.h;
    int tab_h = 20;
    int ruler = app->opts.show_rulers ? 16 : 0;
    int vx = cx + ruler;
    int vy = cy + tab_h + ruler;
    int vw = cw - ruler;
    int vh = ch - tab_h - ruler;
    int dpi_scale = app->opts.screen_dpi > 0 ? app->opts.screen_dpi : 96;
    int disp_w, disp_h, ox, oy;
    int y, x;
    char buf[96];

    if (cw <= 0 || ch <= 0) return;

    /* Document Tab Bar */
    fb_fill(app, cx, cy, cw, tab_h, COL_BORDER_DARK);
    fb_bevel(app, cx + 2, cy + 2, cw > 296 ? 296 : cw - 4, tab_h - 2, COL_HEADER, 1);
    snprintf(buf, sizeof(buf), "%.22s (%dx%d)%s",
             app->img.filename, app->img.w, app->img.h, app->img.modified ? "*" : "");
    fb_text_clip(app, cx + 8, cy + 7, 35, buf, COL_TEXT);

    fb_fill(app, cx, cy + tab_h, cw, ch - tab_h, COL_BG_WELL);

    /* Enhanced DPI & AGA 2:1 Aspect Ratio aware canvas dimensions */
    disp_w = (int)((int64_t)app->img.w * app->zoom_pct * dpi_scale / (100 * 96));
    disp_h = (int)((int64_t)app->img.h * app->zoom_pct * dpi_scale / (100 * 96));
    if (app->opts.aspect_2x) disp_h = disp_h / 2;
    if (disp_w < 1) disp_w = 1;
    if (disp_h < 1) disp_h = 1;
    ox = vx + (vw - disp_w) / 2 - app->pan_x;
    oy = vy + (vh - disp_h) / 2 - app->pan_y;

    /* Rulers */
    if (ruler > 0) {
        fb_fill(app, cx, cy + tab_h, cw, ruler, COL_RULER_BG);
        fb_fill(app, cx, cy + tab_h, ruler, ch - tab_h, COL_RULER_BG);
        fb_fill(app, cx, cy + tab_h + ruler - 1, cw, 1, COL_BORDER_DARK);
        fb_fill(app, cx + ruler - 1, cy + tab_h, 1, ch - tab_h, COL_BORDER_DARK);
        for (x = vx; x < cx + cw; x += 20) fb_fill(app, x, cy + tab_h + ruler - 5, 1, 5, COL_RULER_TICK);
        for (y = vy; y < cy + ch; y += 20) fb_fill(app, cx + ruler - 5, y, 5, 1, COL_RULER_TICK);
    }

    /* Blit Composited Image (16.8 fixed-point bilinear when Enhanced Scaling is ON) */
    {
        int y0 = ag_clamp(oy, vy, cy + ch);
        int y1 = ag_clamp(oy + disp_h, vy, cy + ch);
        int x0 = ag_clamp(ox, vx, cx + cw);
        int x1 = ag_clamp(ox + disp_w, vx, cx + cw);
        int use_bilinear = app->opts.enhanced_scaling && (disp_w != app->img.w || disp_h != app->img.h);

        for (y = y0; y < y1; y++) {
            int fy = (int)(((int64_t)(y - oy) * app->img.h * 256) / disp_h);
            int iy = fy >> 8;
            uint32_t *dst_row = app->fb + (size_t)y * (size_t)app->fb_w;
            if (iy < 0 || iy >= app->img.h) continue;
            for (x = x0; x < x1; x++) {
                int fx = (int)(((int64_t)(x - ox) * app->img.w * 256) / disp_w);
                int ix = fx >> 8;
                uint32_t bg, px, out;
                if (ix < 0 || ix >= app->img.w) continue;
                bg = (((x >> 3) ^ (y >> 3)) & 1) ? COL_CHECK_A : COL_CHECK_B;
                px = use_bilinear
                    ? sample_bilinear_16_8(app->img.composite, app->img.w, app->img.h, fx, fy)
                    : app->img.composite[(size_t)iy * (size_t)app->img.w + (size_t)ix];
                out = ((px >> 24) == 255U) ? px : ag_blend_pixel(bg, px, AG_BLEND_NORMAL, 255);
                if (app->opts.show_grid && ((ix & 15) == 0 || (iy & 15) == 0)) {
                    out = ag_blend_pixel(out, 0x55FFFFFFU, AG_BLEND_NORMAL, 255);
                }
                if (app->img.sel.active) {
                    uint8_t m = app->img.sel.mask[(size_t)iy * (size_t)app->img.w + (size_t)ix];
                    if (m) {
                        int edge = (ix == 0 || iy == 0 || ix == app->img.w - 1 || iy == app->img.h - 1 ||
                                    !app->img.sel.mask[(size_t)iy * (size_t)app->img.w + (size_t)(ix - 1)] ||
                                    !app->img.sel.mask[(size_t)iy * (size_t)app->img.w + (size_t)(ix + 1)] ||
                                    !app->img.sel.mask[(size_t)(iy - 1) * (size_t)app->img.w + (size_t)ix] ||
                                    !app->img.sel.mask[(size_t)(iy + 1) * (size_t)app->img.w + (size_t)ix]);
                        if (edge) out = (((x + y + app->marching_phase) & 4) ? 0xFFFFFFFFU : 0xFF000000U);
                    }
                }
                dst_row[x] = out;
            }
        }
        fb_rect(app, ox - 1, oy - 1, disp_w + 2, disp_h + 2, COL_BORDER_LIGHT);
        {
            uint32_t mask = app->img.sel_layers_mask ? app->img.sel_layers_mask : (1U << app->img.active_layer);
            int sel_cnt = 0;
            for (int li = 0; li < app->img.layer_count; li++) if (mask & (1U << li)) sel_cnt++;
            if (app->tool.active_tool == AG_TOOL_MOVE || sel_cnt > 1) {
                for (int li = 0; li < app->img.layer_count; li++) {
                    if (!(mask & (1U << li))) continue;
                    AgLayer *ly = &app->img.layers[li];
                    if (!ly->visible) continue;
                    int lx = ox + (int)((int64_t)ly->offset_x * disp_w / (app->img.w ? app->img.w : 1));
                    int ly_p = oy + (int)((int64_t)ly->offset_y * disp_h / (app->img.h ? app->img.h : 1));
                    int lw_p = (int)((int64_t)ly->w * disp_w / (app->img.w ? app->img.w : 1));
                    int lh_p = (int)((int64_t)ly->h * disp_h / (app->img.h ? app->img.h : 1));
                    fb_rect(app, lx, ly_p, lw_p, lh_p, (li == app->img.active_layer) ? 0xFF38C8FFU : 0xFFFFC838U);
                }
            }
        }
    }
}

static void render_status_bar(AgApp *app)
{
    int sy = app->rc_status_bar.y;
    int sw = app->rc_status_bar.w;
    char buf[128];

    fb_fill(app, 0, sy, sw, app->rc_status_bar.h, COL_HEADER);
    fb_fill(app, 0, sy, sw, 1, COL_BORDER_DARK);

    snprintf(buf, sizeof(buf), "(%d,%d) %dx%d L:%d/%d C:%d %.48s",
             app->cursor_cx, app->cursor_cy, app->img.w, app->img.h,
             app->img.active_layer + 1, app->img.layer_count,
             app->opts.clip_unit, app->status_msg);
    fb_text_clip(app, 8, sy + 7, (sw - 292) / 8, buf, COL_TEXT);

    /* Enhanced Scaling + DPI + Interactive Zoom Controls on right side */
    {
        int sx = sw - 284;
        char zbuf[16];
        fb_bevel(app, sx, sy + 3, 58, 16, COL_BTN, app->opts.enhanced_scaling);
        fb_text(app, sx + 5, sy + 7, app->opts.enhanced_scaling ? "Smooth" : "Pixel", COL_TEXT);

        snprintf(zbuf, sizeof(zbuf), "%ddpi", app->opts.screen_dpi);
        fb_bevel(app, sx + 62, sy + 3, 52, 16, COL_BTN, app->opts.aspect_2x);
        fb_text_clip(app, sx + 66, sy + 7, 6, zbuf, COL_TEXT);

        {
            int zx = sw - 160;
            fb_bevel(app, zx, sy + 3, 22, 16, COL_BTN, 0);
            fb_text(app, zx + 7, sy + 7, "-", COL_TEXT);
            snprintf(zbuf, sizeof(zbuf), "%d%%", app->zoom_pct);
            fb_bevel(app, zx + 25, sy + 3, 48, 16, COL_PANEL_ALT, 0);
            fb_text(app, zx + 31, sy + 7, zbuf, COL_TEXT);
            fb_bevel(app, zx + 76, sy + 3, 22, 16, COL_BTN, 0);
            fb_text(app, zx + 83, sy + 7, "+", COL_TEXT);
            fb_bevel(app, zx + 102, sy + 3, 48, 16, COL_BTN, 0);
            fb_text(app, zx + 114, sy + 7, "Fit", COL_TEXT);
        }
    }
}

void ag_render_app(AgApp *app)
{
    size_t need;
    if (!app) return;
    if (app->win_w < 320) app->win_w = 320;
    if (app->win_h < 200) app->win_h = 200;

    need = (size_t)app->win_w * (size_t)app->win_h;
    if (!app->fb || app->fb_w != app->win_w || app->fb_h != app->win_h) {
        free(app->fb);
        app->fb = (uint32_t *)malloc(need * sizeof(uint32_t));
        app->fb_w = app->win_w;
        app->fb_h = app->win_h;
    }
    if (!app->fb) return;

    if (app->dirty_composite) {
        ag_img_composite(&app->img);
        app->dirty_composite = 0;
    }

    ag_layout_ui(app);
    render_ribbon(app);
    render_left_dock(app);
    render_canvas(app);
    render_right_dock(app);
    render_status_bar(app);
    for (int ti = g_ag_tip_cnt - 1; ti >= 0; ti--) {
        const AgTipRect *tr = &g_ag_tips[ti];
        if (g_ag_hover_x >= tr->x && g_ag_hover_x < tr->x + tr->w &&
            g_ag_hover_y >= tr->y && g_ag_hover_y < tr->y + tr->h && tr->lbl && tr->lbl[0]) {
            const char *tip = tr->lbl;
            switch (tr->cmd) {
            case AG_CMD_OPEN:       tip = "Open Image / XCF (File Browser)"; break;
            case AG_CMD_SAVE_XCF:   tip = "Save Image / XCF"; break;
            case AG_CMD_SAVE_AS:    tip = "Save Image As... (File Browser)"; break;
            case AG_CMD_NEW:        tip = "New Image Canvas"; break;
            case AG_CMD_UNDO:       tip = "Undo Last Action (Ctrl+Z)"; break;
            case AG_CMD_REDO:       tip = "Redo Action (Ctrl+Y)"; break;
            case AG_CMD_CUT:        tip = "Cut Selection (Ctrl+X)"; break;
            case AG_CMD_COPY:       tip = "Copy Selection (Ctrl+C)"; break;
            case AG_CMD_PASTE:      tip = "Paste Clipboard (Ctrl+V)"; break;
            case AG_CMD_TOGGLE_GRID:tip = "Toggle Pixel Grid"; break;
            default: break;
            }
            int tw = (int)strlen(tip) * 8 + 12;
            int th = 18;
            int tx = g_ag_hover_x + 12;
            int ty = tr->y + tr->h + 4;
            if (tx + tw > app->fb_w - 4) tx = app->fb_w - tw - 4;
            if (tx < 4) tx = 4;
            if (ty + th > app->fb_h - 4) ty = tr->y - th - 4;
            if (ty < 4) ty = 4;
            fb_fill(app, tx, ty, tw, th, 0xFFFFF8D0U);
            fb_rect(app, tx, ty, tw, th, 0xFF333333U);
            fb_text(app, tx + 6, ty + 5, tip, 0xFF101010U);
            break;
        }
    }
    app->dirty_render = 0;
}
