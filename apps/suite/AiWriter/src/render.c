#include "fw.h"
#include "font_data.h"
#include "toolbar_minimal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Classic Amiga Workbench 3.1 palette */
#define COL_CHROME     0xFFAEAEAEU
#define COL_CHROME_DK  0xFF8C8C8CU
#define COL_HILITE     0xFFFFFFFFU
#define COL_SHADOW     0xFF484848U
#define COL_BLACK      0xFF101010U
#define COL_WHITE      0xFFFFFFFFU
#define COL_BLUE       0xFF5577AAU
#define COL_BLUE_LT    0xFFB8D0F0U
#define COL_PASTE      0xFF7D8591U
#define COL_GUIDE      0xFFA8C4E0U
#define COL_RULER_BG   0xFFD4D4D4U
#define COL_GOLD       0xFFE8C440U
#define COL_RED        0xFFB82828U
#define COL_GREEN      0xFF207838U

/* Procedural 16x16 ARGB32 toolbar icon store */
static uint32_t g_icons[FW_ICON_COUNT][FW_ICON_DIM * FW_ICON_DIM];
static int g_icons_built = 0;

static void ic_px(int id, int x, int y, uint32_t col)
{
    if (id < 0 || id >= FW_ICON_COUNT || x < 0 || x >= 16 || y < 0 || y >= 16) return;
    g_icons[id][y * 16 + x] = col;
}

static void ic_rect(int id, int x0, int y0, int x1, int y1, uint32_t col, int fill)
{
    int x, y;
    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            if (fill || x == x0 || x == x1 || y == y0 || y == y1) ic_px(id, x, y, col);
        }
    }
}

static void ic_line(int id, int x0, int y0, int x1, int y1, uint32_t col)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        ic_px(id, x0, y0, col);
        if (x0 == x1 && y0 == y1) break;
        {
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
}

static void ic_glyph(int id, int ox, int oy, char ch, uint32_t col)
{
    const uint8_t *g = fw_get_glyph((unsigned char)ch);
    int r, c;
    for (r = 0; r < 8; r++) {
        for (c = 0; c < 8; c++) {
            if (g[r] & (0x80 >> c)) ic_px(id, ox + c, oy + r, col);
        }
    }
}

void fw_build_toolbar_icons(void)
{
    int i, x, y;
    if (g_icons_built) return;
    memset(g_icons, 0, sizeof(g_icons));

    /* New: white page with folded corner */
    ic_rect(FW_ICON_NEW, 3, 2, 12, 14, COL_WHITE, 1);
    ic_rect(FW_ICON_NEW, 3, 2, 12, 14, COL_BLACK, 0);
    ic_line(FW_ICON_NEW, 9, 2, 12, 5, COL_BLACK);
    ic_rect(FW_ICON_NEW, 10, 2, 12, 4, COL_CHROME, 1);
    ic_line(FW_ICON_NEW, 5, 6, 10, 6, 0xFF6078A0U);
    ic_line(FW_ICON_NEW, 5, 9, 10, 9, 0xFF6078A0U);
    ic_line(FW_ICON_NEW, 5, 12, 9, 12, 0xFF6078A0U);

    /* Open: yellow Amiga folder */
    ic_rect(FW_ICON_OPEN, 2, 4, 7, 6, COL_GOLD, 1);
    ic_rect(FW_ICON_OPEN, 2, 5, 13, 13, 0xFFD8A830U, 1);
    ic_rect(FW_ICON_OPEN, 2, 5, 13, 13, COL_BLACK, 0);
    ic_line(FW_ICON_OPEN, 3, 6, 12, 6, 0xFFFFF0A0U);
    ic_rect(FW_ICON_OPEN, 2, 8, 13, 13, COL_GOLD, 1);
    ic_rect(FW_ICON_OPEN, 2, 8, 13, 13, COL_BLACK, 0);

    /* Save: 3.5" Amiga floppy */
    ic_rect(FW_ICON_SAVE, 2, 2, 13, 13, 0xFF285898U, 1);
    ic_rect(FW_ICON_SAVE, 2, 2, 13, 13, COL_BLACK, 0);
    ic_rect(FW_ICON_SAVE, 4, 2, 11, 6, 0xFFD8D8D8U, 1);
    ic_rect(FW_ICON_SAVE, 5, 3, 6, 5, COL_BLACK, 1);
    ic_rect(FW_ICON_SAVE, 4, 9, 11, 13, COL_WHITE, 1);
    ic_line(FW_ICON_SAVE, 5, 11, 10, 11, COL_RED);

    /* Print */
    ic_rect(FW_ICON_PRINT, 4, 2, 11, 6, COL_WHITE, 1);
    ic_rect(FW_ICON_PRINT, 4, 2, 11, 6, COL_BLACK, 0);
    ic_rect(FW_ICON_PRINT, 2, 6, 13, 11, 0xFFD0D0D0U, 1);
    ic_rect(FW_ICON_PRINT, 2, 6, 13, 11, COL_BLACK, 0);
    ic_rect(FW_ICON_PRINT, 4, 10, 11, 14, COL_WHITE, 1);
    ic_rect(FW_ICON_PRINT, 4, 10, 11, 14, COL_BLACK, 0);
    ic_px(FW_ICON_PRINT, 11, 8, COL_GREEN);

    /* Cut: scissors */
    ic_line(FW_ICON_CUT, 4, 3, 10, 11, COL_BLACK);
    ic_line(FW_ICON_CUT, 11, 3, 5, 11, COL_BLACK);
    ic_rect(FW_ICON_CUT, 3, 10, 5, 13, COL_BLUE, 0);
    ic_rect(FW_ICON_CUT, 10, 10, 12, 13, COL_BLUE, 0);

    /* Copy: two pages */
    ic_rect(FW_ICON_COPY, 2, 2, 9, 10, COL_WHITE, 1);
    ic_rect(FW_ICON_COPY, 2, 2, 9, 10, COL_BLACK, 0);
    ic_rect(FW_ICON_COPY, 6, 5, 13, 13, COL_WHITE, 1);
    ic_rect(FW_ICON_COPY, 6, 5, 13, 13, COL_BLUE, 0);

    /* Paste: clipboard + page */
    ic_rect(FW_ICON_PASTE, 3, 3, 12, 14, 0xFF986830U, 1);
    ic_rect(FW_ICON_PASTE, 3, 3, 12, 14, COL_BLACK, 0);
    ic_rect(FW_ICON_PASTE, 6, 2, 9, 4, 0xFFC8C8C8U, 1);
    ic_rect(FW_ICON_PASTE, 5, 6, 12, 13, COL_WHITE, 1);
    ic_rect(FW_ICON_PASTE, 5, 6, 12, 13, COL_BLACK, 0);

    /* Undo: blue curved arrow */
    ic_line(FW_ICON_UNDO, 3, 7, 7, 3, 0xFF1C4E9AU);
    ic_line(FW_ICON_UNDO, 3, 7, 7, 11, 0xFF1C4E9AU);
    ic_line(FW_ICON_UNDO, 4, 7, 11, 7, 0xFF1C4E9AU);
    ic_line(FW_ICON_UNDO, 11, 7, 12, 9, 0xFF1C4E9AU);
    ic_line(FW_ICON_UNDO, 12, 9, 12, 12, 0xFF1C4E9AU);
    ic_line(FW_ICON_UNDO, 12, 12, 9, 12, 0xFF1C4E9AU);

    /* Bold / Italic / Underline glyphs */
    ic_glyph(FW_ICON_BOLD, 4, 4, 'B', COL_BLACK);
    ic_glyph(FW_ICON_BOLD, 5, 4, 'B', COL_BLACK);
    for (y = 3; y < 12; y++) {
        int shear = (12 - y) / 3;
        const uint8_t *g = fw_get_glyph('I');
        for (x = 0; x < 8; x++) {
            if (g[y - 3] & (0x80 >> x)) ic_px(FW_ICON_ITALIC, 3 + x + shear, y, COL_BLACK);
        }
    }
    ic_glyph(FW_ICON_UNDER, 4, 3, 'U', COL_BLACK);
    ic_line(FW_ICON_UNDER, 3, 12, 12, 12, COL_BLACK);

    /* Find: magnifying glass */
    ic_rect(FW_ICON_FIND, 3, 3, 9, 9, 0xFFAAD4F8U, 1);
    ic_rect(FW_ICON_FIND, 3, 3, 9, 9, COL_BLACK, 0);
    ic_line(FW_ICON_FIND, 9, 9, 13, 13, COL_BLACK);
    ic_line(FW_ICON_FIND, 10, 9, 13, 12, COL_BLACK);

    /* Spellcheck: A + green checkmark */
    ic_glyph(FW_ICON_SPELL, 1, 2, 'A', 0xFF1C4E9AU);
    ic_line(FW_ICON_SPELL, 4, 11, 7, 14, COL_GREEN);
    ic_line(FW_ICON_SPELL, 7, 14, 13, 8, COL_GREEN);
    ic_line(FW_ICON_SPELL, 7, 13, 13, 7, COL_GREEN);

    /* Zoom Out / In */
    for (i = FW_ICON_ZOOMOUT; i <= FW_ICON_ZOOMIN; i++) {
        ic_rect(i, 3, 3, 9, 9, COL_WHITE, 1);
        ic_rect(i, 3, 3, 9, 9, COL_BLACK, 0);
        ic_line(i, 9, 9, 13, 13, COL_BLACK);
        ic_line(i, 5, 6, 7, 6, 0xFF1C4E9AU);
    }
    ic_line(FW_ICON_ZOOMIN, 6, 5, 6, 7, 0xFF1C4E9AU);

    /* Text tool: crisp I-beam */
    ic_line(FW_ICON_TEXTTOOL, 5, 2, 10, 2, COL_BLACK);
    ic_line(FW_ICON_TEXTTOOL, 7, 2, 7, 13, COL_BLACK);
    ic_line(FW_ICON_TEXTTOOL, 8, 2, 8, 13, COL_BLACK);
    ic_line(FW_ICON_TEXTTOOL, 5, 13, 10, 13, COL_BLACK);

    /* Select tool: pointer arrow */
    ic_line(FW_ICON_SELECT, 4, 2, 4, 12, COL_BLACK);
    ic_line(FW_ICON_SELECT, 4, 2, 11, 9, COL_BLACK);
    ic_line(FW_ICON_SELECT, 4, 12, 7, 9, COL_BLACK);
    ic_line(FW_ICON_SELECT, 7, 9, 11, 9, COL_BLACK);
    ic_line(FW_ICON_SELECT, 7, 9, 9, 14, COL_BLACK);

    /* Diagonal Line */
    ic_line(FW_ICON_LINE, 3, 12, 12, 3, COL_BLACK);
    ic_line(FW_ICON_LINE, 3, 13, 12, 4, COL_BLACK);

    /* Ortho Line */
    ic_line(FW_ICON_ORTHO, 2, 8, 13, 8, COL_BLACK);
    ic_line(FW_ICON_ORTHO, 8, 2, 8, 13, COL_BLACK);

    /* Box */
    ic_rect(FW_ICON_BOX, 3, 4, 12, 11, COL_WHITE, 1);
    ic_rect(FW_ICON_BOX, 3, 4, 12, 11, COL_BLACK, 0);

    /* Oval */
    ic_rect(FW_ICON_OVAL, 4, 4, 11, 11, COL_WHITE, 1);
    ic_line(FW_ICON_OVAL, 5, 3, 10, 3, COL_BLACK);
    ic_line(FW_ICON_OVAL, 5, 12, 10, 12, COL_BLACK);
    ic_line(FW_ICON_OVAL, 3, 5, 3, 10, COL_BLACK);
    ic_line(FW_ICON_OVAL, 12, 5, 12, 10, COL_BLACK);
    ic_px(FW_ICON_OVAL, 4, 4, COL_BLACK);
    ic_px(FW_ICON_OVAL, 11, 4, COL_BLACK);
    ic_px(FW_ICON_OVAL, 4, 11, COL_BLACK);
    ic_px(FW_ICON_OVAL, 11, 11, COL_BLACK);

    /* Crop */
    ic_line(FW_ICON_CROP, 4, 2, 4, 11, COL_BLACK);
    ic_line(FW_ICON_CROP, 4, 11, 13, 11, COL_BLACK);
    ic_line(FW_ICON_CROP, 2, 4, 11, 4, COL_BLUE);
    ic_line(FW_ICON_CROP, 11, 4, 11, 13, COL_BLUE);

    /* Insert ILBM picture */
    ic_rect(FW_ICON_ILBM, 2, 3, 13, 12, 0xFF88C0F0U, 1);
    ic_rect(FW_ICON_ILBM, 2, 3, 13, 12, COL_BLACK, 0);
    ic_rect(FW_ICON_ILBM, 4, 5, 6, 7, COL_GOLD, 1);
    ic_line(FW_ICON_ILBM, 3, 11, 7, 7, COL_GREEN);
    ic_line(FW_ICON_ILBM, 7, 7, 10, 10, COL_GREEN);
    ic_line(FW_ICON_ILBM, 10, 10, 12, 8, COL_GREEN);

    /* Bring Front / Send Back */
    ic_rect(FW_ICON_FRONT, 2, 2, 9, 9, COL_CHROME, 1);
    ic_rect(FW_ICON_FRONT, 2, 2, 9, 9, COL_BLACK, 0);
    ic_rect(FW_ICON_FRONT, 6, 6, 13, 13, 0xFF4488D0U, 1);
    ic_rect(FW_ICON_FRONT, 6, 6, 13, 13, COL_BLACK, 0);

    ic_rect(FW_ICON_BACK, 6, 6, 13, 13, 0xFF4488D0U, 1);
    ic_rect(FW_ICON_BACK, 6, 6, 13, 13, COL_BLACK, 0);
    ic_rect(FW_ICON_BACK, 2, 2, 9, 9, COL_WHITE, 1);
    ic_rect(FW_ICON_BACK, 2, 2, 9, 9, COL_BLACK, 0);

    /* Page Setup */
    ic_rect(FW_ICON_PAGESETUP, 3, 2, 12, 13, COL_WHITE, 1);
    ic_rect(FW_ICON_PAGESETUP, 3, 2, 12, 13, COL_BLACK, 0);
    ic_rect(FW_ICON_PAGESETUP, 5, 4, 10, 11, COL_GUIDE, 0);

    g_icons_built = 1;
}

uint32_t *fw_get_toolbar_icon(int icon_id)
{
    if (!g_icons_built) fw_build_toolbar_icons();
    if (icon_id < 0 || icon_id >= FW_ICON_COUNT) return g_icons[0];
    return g_icons[icon_id];
}

/* Framebuffer drawing helpers with clipping */
typedef struct FwClip {
    int x0, y0, x1, y1;
} FwClip;

static FwClip g_clip;

static void set_clip(FwApp *app, int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > app->win_w) x1 = app->win_w;
    if (y1 > app->win_h) y1 = app->win_h;
    g_clip.x0 = x0; g_clip.y0 = y0; g_clip.x1 = x1; g_clip.y1 = y1;
}

static inline void put_px(FwApp *app, int x, int y, uint32_t col)
{
    if (x >= g_clip.x0 && x < g_clip.x1 && y >= g_clip.y0 && y < g_clip.y1) {
        app->fb[(size_t)y * (size_t)app->win_w + (size_t)x] = col;
    }
}

static inline void blend_px(FwApp *app, int x, int y, uint32_t ink_argb, uint8_t alpha)
{
    if (alpha == 0) return;
    if (x < g_clip.x0 || x >= g_clip.x1 || y < g_clip.y0 || y >= g_clip.y1) return;
    if (alpha == 255) {
        app->fb[(size_t)y * (size_t)app->win_w + (size_t)x] = ink_argb;
        return;
    }
    {
        uint32_t *dstp = &app->fb[(size_t)y * (size_t)app->win_w + (size_t)x];
        uint32_t dst = *dstp;
        uint32_t inv = 255U - (uint32_t)alpha;
        uint32_t r = (((ink_argb >> 16) & 0xFFU) * alpha + ((dst >> 16) & 0xFFU) * inv + 127U) / 255U;
        uint32_t g = (((ink_argb >> 8)  & 0xFFU) * alpha + ((dst >> 8)  & 0xFFU) * inv + 127U) / 255U;
        uint32_t b = ((ink_argb         & 0xFFU) * alpha + (dst         & 0xFFU) * inv + 127U) / 255U;
        *dstp = 0xFF000000U | (r << 16) | (g << 8) | b;
    }
}

static void fill_rect(FwApp *app, int x, int y, int w, int h, uint32_t col)
{
    int x0 = x < g_clip.x0 ? g_clip.x0 : x;
    int y0 = y < g_clip.y0 ? g_clip.y0 : y;
    int x1 = (x + w) > g_clip.x1 ? g_clip.x1 : (x + w);
    int y1 = (y + h) > g_clip.y1 ? g_clip.y1 : (y + h);
    int yy, xx;
    for (yy = y0; yy < y1; yy++) {
        uint32_t *row = app->fb + (size_t)yy * (size_t)app->win_w;
        for (xx = x0; xx < x1; xx++) row[xx] = col;
    }
}

static void stroke_rect(FwApp *app, int x, int y, int w, int h, uint32_t col)
{
    fill_rect(app, x, y, w, 1, col);
    fill_rect(app, x, y + h - 1, w, 1, col);
    fill_rect(app, x, y, 1, h, col);
    fill_rect(app, x + w - 1, y, 1, h, col);
}

static void draw_bevel(FwApp *app, int x, int y, int w, int h, int sunken, uint32_t bg)
{
    uint32_t tl = sunken ? COL_SHADOW : COL_HILITE;
    uint32_t br = sunken ? COL_HILITE : COL_SHADOW;
    fill_rect(app, x, y, w, h, bg);
    fill_rect(app, x, y, w, 1, tl);
    fill_rect(app, x, y, 1, h, tl);
    fill_rect(app, x, y + h - 1, w, 1, br);
    fill_rect(app, x + w - 1, y, 1, h, br);
}

static void draw_line(FwApp *app, int x0, int y0, int x1, int y1, uint32_t col, int thick)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int t = thick > 1 ? thick : 1;
    for (;;) {
        fill_rect(app, x0 - t / 2, y0 - t / 2, t, t, col);
        if (x0 == x1 && y0 == y1) break;
        {
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
}

/* Integer midpoint ellipse (zero transcendental FPU instructions!) */
static void draw_ellipse(FwApp *app, int cx, int cy, int rx, int ry, uint32_t col, int fill, uint32_t fill_col)
{
    int y, x;
    if (rx < 1 || ry < 1) return;
    {
        int64_t rx2 = (int64_t)rx * rx;
        int64_t ry2 = (int64_t)ry * ry;
        int64_t thr = rx2 * ry2;
        for (y = -ry; y <= ry; y++) {
            int64_t y2 = (int64_t)y * y;
            for (x = -rx; x <= rx; x++) {
                int64_t d = (int64_t)x * x * ry2 + y2 * rx2;
                if (d <= thr) {
                    if (fill) {
                        put_px(app, cx + x, cy + y, fill_col);
                    }
                    if (d >= thr - (rx2 + ry2) * 2) {
                        put_px(app, cx + x, cy + y, col);
                    }
                }
            }
        }
    }
}

static void draw_icon(FwApp *app, int icon_id, int ox, int oy)
{
    uint32_t *src = fw_get_toolbar_icon(icon_id);
    int y, x;
    for (y = 0; y < FW_ICON_DIM; y++) {
        for (x = 0; x < FW_ICON_DIM; x++) {
            uint32_t px = src[y * FW_ICON_DIM + x];
            if ((px >> 24) >= 128) put_px(app, ox + x, oy + y, px);
        }
    }
}

static void draw_text_ui(FwApp *app, int ox, int oy, const char *s, uint32_t col, int max_chars)
{
    int x = ox, n = 0;
    while (s && *s && (max_chars <= 0 || n < max_chars)) {
        const uint8_t *g = fw_get_glyph((unsigned char)*s);
        int r, c;
        for (r = 0; r < 8; r++) {
            for (c = 0; c < 8; c++) {
                if (g[r] & (0x80 >> c)) put_px(app, x + c, oy + r, col);
            }
        }
        x += 7;
        s++;
        n++;
    }
}

static int draw_styled_char(FwApp *app, int x, int baseline_y, char ch, const FwTextAttr *a, int zoom_pct)
{
    uint32_t col = fw_color_argb(a->color_idx);

    if (fw_fonts_is_outline((int)a->font_id)) {
        FwGlyphBitmap gb;
        int pt = (a->size_pt >= 6 && a->size_pt <= 96) ? (int)a->size_pt : 12;
        int px_h = (pt * zoom_pct) / 100;
        int by = baseline_y;
        int gy, gx;
        if (px_h < 6) px_h = 6;
        if (a->position == FW_POS_SUPER) { by -= (px_h * 4) / 10; px_h = (px_h * 7) / 10; }
        else if (a->position == FW_POS_SUB) { by += (px_h * 2) / 10; px_h = (px_h * 7) / 10; }
        if (fw_fonts_render_glyph(a, ch, zoom_pct, &gb)) {
            int adv_px = gb.advance_x > 0 ? gb.advance_x : 2;
            if (gb.alpha && gb.width > 0 && gb.height > 0) {
                int ox0 = x + gb.left;
                int oy0 = by - gb.top;
                for (gy = 0; gy < gb.height; gy++) {
                    const uint8_t *src = gb.alpha + (size_t)gy * (size_t)gb.width;
                    for (gx = 0; gx < gb.width; gx++) {
                        if (src[gx]) blend_px(app, ox0 + gx, oy0 + gy, col, src[gx]);
                    }
                }
            }
            if (a->style_flags & FW_STYLE_UNDERLINE) {
                fill_rect(app, x, by + 1, adv_px, 1, col);
            }
            if (a->style_flags & FW_STYLE_DBLUNDER) {
                fill_rect(app, x, by + 1, adv_px, 1, col);
                fill_rect(app, x, by + 3, adv_px, 1, col);
            }
            if (a->style_flags & FW_STYLE_STRIKE) {
                fill_rect(app, x, by - (px_h * 3) / 10, adv_px, 1, col);
            }
            return adv_px;
        }
    }

    {
        int pt = (a->size_pt >= 6 && a->size_pt <= 96) ? (int)a->size_pt : 12;
        int px_h = (pt * zoom_pct) / 100;
        int wp = a->width_pct ? a->width_pct : 100;
        int adv_em = fw_glyph_adv_em100((int)a->font_id, (unsigned char)ch);
        int px_w, adv_px, top_y, r, c, oy, ox;
        const uint8_t *g;
        int shear_pct = (a->style_flags & FW_STYLE_ITALIC) ? (a->oblique_pct ? a->oblique_pct : 15) : 0;

    if (px_h < 6) px_h = 6;
    if (a->position == FW_POS_SUPER) {
        baseline_y -= (px_h * 4) / 10;
        px_h = (px_h * 7) / 10;
    } else if (a->position == FW_POS_SUB) {
        baseline_y += (px_h * 2) / 10;
        px_h = (px_h * 7) / 10;
    }
    if (a->case_mode == FW_CASE_ALLCAPS && islower((unsigned char)ch)) {
        ch = (char)toupper((unsigned char)ch);
    } else if (a->case_mode == FW_CASE_SMALLCAPS && islower((unsigned char)ch)) {
        ch = (char)toupper((unsigned char)ch);
        px_h = (px_h * 4) / 5;
    }
    if (a->style_flags & FW_STYLE_BOLD) adv_em += 10;
    adv_px = (px_h * adv_em * wp) / 10000;
    if (adv_px < 3) adv_px = 3;
    /* Keep rendered glyph slightly narrower than advance so letters never collide */
    px_w = (adv_px > 3) ? (adv_px - 1) : adv_px;
    if (ch == ' ') px_w = 0;
    top_y = baseline_y - (px_h * 8) / 10;
    g = fw_get_glyph((unsigned char)ch);

    for (oy = 0; oy < px_h; oy++) {
        int shear = shear_pct ? (((px_h - oy) * shear_pct) / 100) : 0;
        r = (oy * 8) / px_h;
        if (r > 7) r = 7;
        for (ox = 0; ox < px_w; ox++) {
            c = (ox * 8) / px_w;
            if (c > 7) c = 7;
            if (g[r] & (0x80 >> c)) {
                put_px(app, x + ox + shear, top_y + oy, col);
                if (a->style_flags & FW_STYLE_BOLD) put_px(app, x + ox + shear + 1, top_y + oy, col);
            }
        }
    }
    if (a->style_flags & FW_STYLE_UNDERLINE) {
        fill_rect(app, x, baseline_y + 1, adv_px, 1, col);
    }
    if (a->style_flags & FW_STYLE_DBLUNDER) {
        fill_rect(app, x, baseline_y + 1, adv_px, 1, col);
        fill_rect(app, x, baseline_y + 3, adv_px, 1, col);
    }
    if (a->style_flags & FW_STYLE_STRIKE) {
        fill_rect(app, x, top_y + px_h / 2, adv_px, 1, col);
    }
    return adv_px;
    }
}

static void add_hit(FwApp *app, int x, int y, int w, int h, int kind, int param)
{
    if (app->hit_count >= FW_MAX_HITBOXES) return;
    app->hits[app->hit_count].x = x;
    app->hits[app->hit_count].y = y;
    app->hits[app->hit_count].w = w;
    app->hits[app->hit_count].h = h;
    app->hits[app->hit_count].kind = kind;
    app->hits[app->hit_count].param = param;
    app->hit_count++;
}

void fw_app_init(FwApp *app)
{
    memset(app, 0, sizeof(*app));
    fw_default_prefs(&app->prefs);
    fw_fonts_init();
    fw_fonts_scan_defaults(app->prefs.font_drawer);
    fw_doc_init(&app->doc);
    fw_layout_init(&app->layout);
    fw_spell_init(&app->dict);
    fw_build_toolbar_icons();
    app->zoom_pct = 100;
    app->active_tb_tab = FW_TBTAB_ACTION;
    app->win_w = 800;
    app->win_h = 600;
    app->running = 1;
    app->dirty_render = 1;
    app->caret_visible = 1;
    fw_strlcpy(app->arexx_port_name, "AIWITER.1", sizeof(app->arexx_port_name));
    fw_strlcpy(app->dlg_dir, ".", sizeof(app->dlg_dir));
    fw_ui_set_status(app, "Ready - AiWriter %s (Amiga 68060)", FW_VERSION);
}

void fw_app_free(FwApp *app)
{
    fw_clip_hist_free(app);
    fw_doc_free(&app->doc);
    fw_layout_free(&app->layout);
    fw_spell_free(&app->dict);
    fw_fonts_shutdown();
    fw_plat_shutdown();
    free(app->fb);
    app->fb = NULL;
    app->fb_cap = 0;
}

int fw_save_ppm(const char *path, const uint32_t *fb, int w, int h)
{
    FILE *fp;
    int y, x;
    if (!path || !fb || w <= 0 || h <= 0) return 0;
    fp = fopen(path, "wb");
    if (!fp) return 0;
    fprintf(fp, "P6\n%d %d\n255\n", w, h);
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            uint32_t px = fb[(size_t)y * (size_t)w + (size_t)x];
            uint8_t rgb[3];
            rgb[0] = (uint8_t)((px >> 16) & 0xFFU);
            rgb[1] = (uint8_t)((px >> 8) & 0xFFU);
            rgb[2] = (uint8_t)(px & 0xFFU);
            fwrite(rgb, 1, 3, fp);
        }
    }
    fclose(fp);
    return 1;
}

static void render_top_toolbar(FwApp *app, int y)
{
    static const struct { int icon; int cmd; } btns[] = {
        { FW_ICON_NEW,     FW_CMD_NEW },
        { FW_ICON_OPEN,    FW_CMD_OPEN },
        { FW_ICON_SAVE,    FW_CMD_SAVE },
        { FW_ICON_PRINT,   FW_CMD_PRINT },
        { -1, 0 },
        { FW_ICON_CUT,     FW_CMD_CUT },
        { FW_ICON_COPY,    FW_CMD_COPY },
        { FW_ICON_PASTE,   FW_CMD_PASTE },
        { FW_ICON_UNDO,    FW_CMD_UNDO },
        { -1, 0 },
        { FW_ICON_BOLD,    FW_CMD_STYLE_BOLD },
        { FW_ICON_ITALIC,  FW_CMD_STYLE_ITALIC },
        { FW_ICON_UNDER,   FW_CMD_STYLE_UNDER },
        { -1, 0 },
        { FW_ICON_FIND,    FW_CMD_FIND },
        { FW_ICON_SPELL,   FW_CMD_SPELLER },
        { FW_ICON_ZOOMOUT, FW_CMD_ZOOM_OUT },
        { FW_ICON_ZOOMIN,  FW_CMD_ZOOM_IN }
    };
    int x = 4, i;
    draw_bevel(app, 0, y, app->win_w, 28, 0, COL_CHROME);
    for (i = 0; i < (int)(sizeof(btns) / sizeof(btns[0])); i++) {
        if (btns[i].icon < 0) {
            fill_rect(app, x + 2, y + 4, 1, 20, COL_SHADOW);
            fill_rect(app, x + 3, y + 4, 1, 20, COL_HILITE);
            x += 7;
            continue;
        }
        {
            int active = 0;
            if (btns[i].cmd == FW_CMD_STYLE_BOLD && (app->doc.cur_attr.style_flags & FW_STYLE_BOLD)) active = 1;
            if (btns[i].cmd == FW_CMD_STYLE_ITALIC && (app->doc.cur_attr.style_flags & FW_STYLE_ITALIC)) active = 1;
            if (btns[i].cmd == FW_CMD_STYLE_UNDER && (app->doc.cur_attr.style_flags & FW_STYLE_UNDERLINE)) active = 1;
            draw_bevel(app, x, y + 3, 24, 22, active, active ? COL_BLUE_LT : COL_CHROME);
            draw_icon(app, btns[i].icon, x + 4, y + 6);
            add_hit(app, x, y + 3, 24, 22, 1, btns[i].cmd);
            x += 26;
        }
    }
}

static void render_cmd_strip(FwApp *app, int y)
{
    FwParagraph *cp = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para];
    const FwTextAttr *a = &app->doc.cur_attr;
    char szbuf[16];
    int x = 4, i;
    draw_bevel(app, 0, y, app->win_w, 26, 0, COL_CHROME);

    /* Style dropdown (cycles styles on click) */
    draw_bevel(app, x, y + 3, 76, 20, 1, COL_WHITE);
    draw_text_ui(app, x + 4, y + 9, app->doc.styles[cp->fmt.style_id < app->doc.style_count ? cp->fmt.style_id : 0].name, COL_BLACK, 9);
    draw_text_ui(app, x + 66, y + 9, "v", COL_BLUE, 1);
    add_hit(app, x, y + 3, 76, 20, 2, 1);
    x += 79;

    /* Font dropdown */
    draw_bevel(app, x, y + 3, 76, 20, 1, COL_WHITE);
    draw_text_ui(app, x + 4, y + 9, fw_font_name(a->font_id), COL_BLACK, 9);
    draw_text_ui(app, x + 66, y + 9, "v", COL_BLUE, 1);
    add_hit(app, x, y + 3, 76, 20, 2, 2);
    x += 79;

    /* Size dropdown */
    snprintf(szbuf, sizeof(szbuf), "%d", (int)a->size_pt);
    draw_bevel(app, x, y + 3, 30, 20, 1, COL_WHITE);
    draw_text_ui(app, x + 4, y + 9, szbuf, COL_BLACK, 3);
    draw_text_ui(app, x + 21, y + 9, "v", COL_BLUE, 1);
    add_hit(app, x, y + 3, 30, 20, 2, 3);
    x += 34;

    /* P B I U toggles */
    {
        const char *lbl[4] = { "P", "B", "I", "U" };
        int cmds[4] = { FW_CMD_STYLE_NORMAL, FW_CMD_STYLE_BOLD, FW_CMD_STYLE_ITALIC, FW_CMD_STYLE_UNDER };
        int act[4] = {
            a->style_flags == 0,
            (a->style_flags & FW_STYLE_BOLD) != 0,
            (a->style_flags & FW_STYLE_ITALIC) != 0,
            (a->style_flags & FW_STYLE_UNDERLINE) != 0
        };
        for (i = 0; i < 4; i++) {
            draw_bevel(app, x, y + 3, 18, 20, act[i], act[i] ? COL_BLUE : COL_CHROME);
            draw_text_ui(app, x + 6, y + 9, lbl[i], act[i] ? COL_WHITE : COL_BLACK, 1);
            add_hit(app, x, y + 3, 18, 20, 1, cmds[i]);
            x += 19;
        }
    }
    x += 4;

    /* 4 Justification selectors */
    for (i = 0; i < 4; i++) {
        int act = (cp->fmt.align == i);
        int ln;
        uint32_t lc = act ? COL_WHITE : COL_BLACK;
        draw_bevel(app, x, y + 3, 18, 20, act, act ? COL_BLUE : COL_CHROME);
        for (ln = 0; ln < 4; ln++) {
            int lw = (i == FW_ALIGN_FULL) ? 12 : ((ln & 1) ? 8 : 12);
            int lx = x + 3;
            if (i == FW_ALIGN_CENTER) lx = x + (18 - lw) / 2;
            else if (i == FW_ALIGN_RIGHT) lx = x + 15 - lw;
            fill_rect(app, lx, y + 7 + ln * 3, lw, 1, lc);
        }
        add_hit(app, x, y + 3, 18, 20, 1, FW_CMD_ALIGN_LEFT + i);
        x += 19;
    }
    x += 4;

    /* 4 Spacing selectors */
    {
        const char *sl[4] = { "1", "h", "2", "V" };
        for (i = 0; i < 4; i++) {
            int act = (cp->fmt.spacing == i);
            draw_bevel(app, x, y + 3, 18, 20, act, act ? COL_BLUE : COL_CHROME);
            draw_text_ui(app, x + 5, y + 9, i == 1 ? "\xbd" : sl[i], act ? COL_WHITE : COL_BLACK, 1);
            add_hit(app, x, y + 3, 18, 20, 1, FW_CMD_SPACE_SINGLE + i);
            x += 19;
        }
    }
    x += 4;

    /* 4 Tab stop selectors */
    {
        const char *tl[4] = { "L", "R", "C", "D" };
        for (i = 0; i < 4 && x + 18 < app->win_w; i++) {
            int act = (app->doc.active_tab_align == i);
            draw_bevel(app, x, y + 3, 16, 20, act, act ? COL_BLUE : COL_CHROME);
            draw_text_ui(app, x + 5, y + 9, tl[i], act ? COL_WHITE : COL_BLACK, 1);
            add_hit(app, x, y + 3, 16, 20, 2, 10 + i);
            x += 17;
        }
    }
    x += 3;

    /* Hyphenation toggle */
    if (x + 20 < app->win_w) {
        int act = cp->fmt.hyphen_on != 0;
        draw_bevel(app, x, y + 3, 18, 20, act, act ? COL_BLUE : COL_CHROME);
        draw_text_ui(app, x + 5, y + 9, "H", act ? COL_WHITE : COL_BLACK, 1);
        add_hit(app, x, y + 3, 18, 20, 1, FW_CMD_HYPHEN_TOGGLE);
        x += 22;
    }

    /* Master / Body selectors & Ruler toggle */
    {
        static const struct { const char *lbl; int sec; int w; int cmd; } secs[] = {
            { "Body", FW_SEC_BODY, 34, FW_CMD_SEC_BODY },
            { "LM", FW_SEC_LMASTER, 22, FW_CMD_SEC_LMASTER },
            { "RM", FW_SEC_RMASTER, 22, FW_CMD_SEC_RMASTER }
        };
        for (i = 0; i < 3 && x + secs[i].w < app->win_w; i++) {
            int act = (app->doc.active_sec == secs[i].sec);
            draw_bevel(app, x, y + 3, secs[i].w, 20, act, act ? COL_BLUE : COL_CHROME);
            draw_text_ui(app, x + 3, y + 9, secs[i].lbl, act ? COL_WHITE : COL_BLACK, 4);
            add_hit(app, x, y + 3, secs[i].w, 20, 1, secs[i].cmd);
            x += secs[i].w + 2;
        }
    }
    if (x + 24 < app->win_w) {
        draw_bevel(app, x, y + 3, 26, 20, app->prefs.ruler_mode > 0, COL_CHROME);
        draw_text_ui(app, x + 3, y + 9, "Rul", COL_BLACK, 3);
        add_hit(app, x, y + 3, 26, 20, 1, FW_CMD_CYCLE_RULER);
    }
}

static void render_draw_toolbar(FwApp *app, int y)
{
    static const struct { int icon; int cmd; int tool; } tools[] = {
        { FW_ICON_TEXTTOOL,  FW_CMD_TOOL_TEXT,   FW_TOOL_TEXT },
        { FW_ICON_SELECT,    FW_CMD_TOOL_SELECT, FW_TOOL_SELECT },
        { FW_ICON_LINE,      FW_CMD_TOOL_LINE,   FW_TOOL_LINE },
        { FW_ICON_ORTHO,     FW_CMD_TOOL_ORTHO,  FW_TOOL_ORTHO },
        { FW_ICON_BOX,       FW_CMD_TOOL_BOX,    FW_TOOL_BOX },
        { FW_ICON_OVAL,      FW_CMD_TOOL_OVAL,   FW_TOOL_OVAL },
        { FW_ICON_CROP,      FW_CMD_TOOL_CROP,   FW_TOOL_CROP },
        { -1, 0, -1 },
        { FW_ICON_ILBM,      FW_CMD_INSERT_ILBM, -1 },
        { FW_ICON_FRONT,     FW_CMD_GFX_FRONT,   -1 },
        { FW_ICON_BACK,      FW_CMD_GFX_BACK,    -1 },
        { -1, 0, -1 },
        { FW_ICON_PAGESETUP, FW_CMD_PAGE_SETUP,  -1 }
    };
    int x = 4, i;
    draw_bevel(app, 0, y, app->win_w, 28, 0, COL_CHROME);
    for (i = 0; i < (int)(sizeof(tools) / sizeof(tools[0])); i++) {
        if (tools[i].icon < 0) {
            fill_rect(app, x + 2, y + 4, 1, 20, COL_SHADOW);
            fill_rect(app, x + 3, y + 4, 1, 20, COL_HILITE);
            x += 7;
            continue;
        }
        if (x + 24 > app->win_w) break;
        {
            int act = (tools[i].tool >= 0 && app->doc.active_tool == tools[i].tool);
            draw_bevel(app, x, y + 3, 24, 22, act, act ? COL_BLUE_LT : COL_CHROME);
            draw_icon(app, tools[i].icon, x + 4, y + 6);
            add_hit(app, x, y + 3, 24, 22, 1, tools[i].cmd);
            x += 26;
        }
    }
}

static int resolve_active_tb_tab(const FwApp *app)
{
    int vis[3];
    int k;
    vis[FW_TBTAB_ACTION] = app->prefs.show_tb_action ? 1 : 0;
    vis[FW_TBTAB_FORMAT] = app->prefs.show_tb_format ? 1 : 0;
    vis[FW_TBTAB_DRAW]   = app->prefs.show_tb_draw   ? 1 : 0;
    if (app->active_tb_tab >= 0 && app->active_tb_tab < 3 && vis[app->active_tb_tab]) {
        return app->active_tb_tab;
    }
    for (k = 0; k < 3; k++) {
        if (vis[k]) return k;
    }
    return -1;
}

static void render_toolbar_tabs(FwApp *app, int y, int active_tab)
{
    static const struct { const char *lbl; int w; int tab; int cmd; } tabs[3] = {
        { "Action",  68, FW_TBTAB_ACTION, FW_CMD_TB_TAB_ACTION },
        { "Format",  68, FW_TBTAB_FORMAT, FW_CMD_TB_TAB_FORMAT },
        { "Drawing", 76, FW_TBTAB_DRAW,   FW_CMD_TB_TAB_DRAW }
    };
    int vis[3];
    int x = 4, i;
    vis[0] = app->prefs.show_tb_action ? 1 : 0;
    vis[1] = app->prefs.show_tb_format ? 1 : 0;
    vis[2] = app->prefs.show_tb_draw   ? 1 : 0;

    /* Tab strip background and bottom highlight seam */
    fill_rect(app, 0, y, app->win_w, 20, COL_CHROME_DK);
    fill_rect(app, 0, y + 19, app->win_w, 1, COL_HILITE);

    for (i = 0; i < 3; i++) {
        int tw, act, lx;
        if (!vis[i]) continue;
        tw = tabs[i].w;
        act = (tabs[i].tab == active_tab);
        if (x + tw > app->win_w - 64) break;
        if (act) {
            /* Raised active tab with blue top accent and open bottom merging into toolbar pane */
            fill_rect(app, x, y + 1, tw, 19, COL_CHROME);
            fill_rect(app, x, y + 1, tw, 2, COL_BLUE);
            fill_rect(app, x, y + 1, 1, 18, COL_HILITE);
            fill_rect(app, x + tw - 1, y + 1, 1, 20, COL_SHADOW);
            fill_rect(app, x + 1, y + 19, tw - 2, 2, COL_CHROME);
            lx = x + (tw - (int)strlen(tabs[i].lbl) * 6) / 2;
            draw_text_ui(app, lx, y + 7, tabs[i].lbl, COL_BLACK, 10);
        } else {
            /* Recessed inactive tab */
            fill_rect(app, x, y + 3, tw, 16, 0xFF9C9C9CU);
            fill_rect(app, x, y + 3, tw, 1, COL_HILITE);
            fill_rect(app, x, y + 3, 1, 16, COL_HILITE);
            fill_rect(app, x + tw - 1, y + 3, 1, 16, COL_SHADOW);
            fill_rect(app, x, y + 18, tw, 1, COL_SHADOW);
            lx = x + (tw - (int)strlen(tabs[i].lbl) * 6) / 2;
            draw_text_ui(app, lx, y + 7, tabs[i].lbl, COL_BLACK, 10);
        }
        add_hit(app, x, y + 1, tw, 19, 1, tabs[i].cmd);
        x += tw + 3;
    }

    /* Compact switch back to Stacked mode */
    if (app->win_w > x + 64) {
        int bx = app->win_w - 62;
        draw_bevel(app, bx, y + 2, 58, 16, 0, COL_CHROME);
        draw_text_ui(app, bx + 11, y + 6, "Stack", COL_BLACK, 6);
        add_hit(app, bx, y + 2, 58, 16, 1, FW_CMD_TOGGLE_TB_TABBED);
    }
}

static void draw_marker_tri(FwApp *app, int cx, int cy, int point_down, uint32_t col)
{
    int r;
    for (r = 0; r < 5; r++) {
        int y = point_down ? cy - 4 + r : cy + 4 - r;
        int hw = 4 - r;
        fill_rect(app, cx - hw, y, hw * 2 + 1, 1, col);
    }
}

static void render_rulers(FwApp *app, int rx, int ry, int rw, int vy, int vh)
{
    const FwPageSetup *s = &app->doc.setup;
    FwParagraph *cp = &app->doc.secs[app->doc.active_sec].paras[app->doc.cur_para];
    int32_t pw_dp = s->landscape ? s->page_h : s->page_w;
    int32_t ph_dp = s->landscape ? s->page_w : s->page_h;
    int32_t body_x_dp = s->margin_left;
    int px_per_in_x = fw_dp_to_px_x(app, 720);
    int px_per_in_y = fw_dp_to_px_y(app, 720);
    int in_idx, i;
    char num[8];

    if (px_per_in_x < 16) px_per_in_x = 16;
    if (px_per_in_y < 16) px_per_in_y = 16;

    /* Horizontal ruler */
    app->ruler_x0 = rx;
    app->ruler_y = ry;
    app->ruler_w = rw;
    draw_bevel(app, rx, ry, rw, 20, 1, COL_RULER_BG);
    set_clip(app, rx + 1, ry + 1, rx + rw - 1, ry + 19);
    for (in_idx = 0; in_idx <= (pw_dp / 720) + 1; in_idx++) {
        int ix = app->page_scr_x + fw_dp_to_px_x(app, in_idx * 720);
        int q;
        fill_rect(app, ix, ry + 10, 1, 9, COL_BLACK);
        snprintf(num, sizeof(num), "%d", in_idx);
        draw_text_ui(app, ix + 2, ry + 3, num, COL_BLACK, 2);
        for (q = 1; q < 8; q++) {
            int qx = ix + (q * px_per_in_x) / 8;
            int th = (q == 4) ? 7 : ((q & 1) ? 3 : 5);
            fill_rect(app, qx, ry + 19 - th, 1, th, COL_SHADOW);
        }
    }
    /* Margin & Indent markers relative to page left margin */
    {
        int lm_x = app->page_scr_x + fw_dp_to_px_x(app, body_x_dp + cp->fmt.left_margin);
        int fi_x = app->page_scr_x + fw_dp_to_px_x(app, body_x_dp + cp->fmt.left_margin + cp->fmt.first_indent);
        int rm_x = app->page_scr_x + fw_dp_to_px_x(app, body_x_dp + cp->fmt.right_margin);
        int hz_x = rm_x - fw_dp_to_px_x(app, cp->fmt.hot_zone);
        /* Hot zone shade */
        fill_rect(app, hz_x, ry + 16, rm_x - hz_x, 3, COL_GUIDE);
        draw_marker_tri(app, lm_x, ry + 14, 0, COL_BLUE);
        draw_marker_tri(app, fi_x, ry + 6, 1, COL_BLACK);
        draw_marker_tri(app, rm_x, ry + 14, 0, COL_BLUE);
        /* Tab stops */
        for (i = 0; i < cp->fmt.tab_count; i++) {
            int tx = app->page_scr_x + fw_dp_to_px_x(app, body_x_dp + cp->fmt.tabs[i].pos_dp);
            const char *tc = (cp->fmt.tabs[i].align == FW_TAB_RIGHT) ? "r" :
                             (cp->fmt.tabs[i].align == FW_TAB_CENTER) ? "c" :
                             (cp->fmt.tabs[i].align == FW_TAB_DECIMAL) ? "d" : "l";
            fill_rect(app, tx, ry + 12, 1, 7, COL_RED);
            draw_text_ui(app, tx + 1, ry + 10, tc, COL_RED, 1);
        }
    }
    set_clip(app, 0, 0, app->win_w, app->win_h);

    /* Vertical ruler */
    if (app->prefs.ruler_mode == 2) {
        int vx = rx - 20;
        app->vruler_x = vx;
        app->vruler_y0 = vy;
        app->vruler_h = vh;
        draw_bevel(app, vx, vy, 20, vh, 1, COL_RULER_BG);
        set_clip(app, vx + 1, vy + 1, vx + 19, vy + vh - 1);
        for (in_idx = 0; in_idx <= (ph_dp / 720) + 1; in_idx++) {
            int iy = app->page_scr_y + fw_dp_to_px_y(app, in_idx * 720);
            int q;
            fill_rect(app, vx + 10, iy, 9, 1, COL_BLACK);
            snprintf(num, sizeof(num), "%d", in_idx);
            draw_text_ui(app, vx + 2, iy + 2, num, COL_BLACK, 2);
            for (q = 1; q < 4; q++) {
                int qy = iy + (q * px_per_in_y) / 4;
                fill_rect(app, vx + 14, qy, 5, 1, COL_SHADOW);
            }
        }
        set_clip(app, 0, 0, app->win_w, app->win_h);
    }
}

/* Pure integer 8-bit bilinear sampler (zero FPU) for smooth scaled ILBM clip art */
static uint32_t sample_ilbm_bilinear(const uint32_t *argb, int img_w, int img_h,
                                     int sx0, int sy0, int sw, int sh,
                                     int xx, int yy, int gw, int gh)
{
    int64_t u_fx = (gw > 1) ? (((int64_t)xx * (sw - 1) * 256) / (gw - 1)) : 0;
    int64_t v_fx = (gh > 1) ? (((int64_t)yy * (sh - 1) * 256) / (gh - 1)) : 0;
    int ix = sx0 + (int)(u_fx >> 8);
    int iy = sy0 + (int)(v_fx >> 8);
    int fx = (int)(u_fx & 255);
    int fy = (int)(v_fx & 255);
    int ix1 = (ix + 1 < sx0 + sw && ix + 1 < img_w) ? ix + 1 : ix;
    int iy1 = (iy + 1 < sy0 + sh && iy + 1 < img_h) ? iy + 1 : iy;
    uint32_t c00, c10, c01, c11;
    int w00, w10, w01, w11;
    uint32_t r, g, b;
    if (ix < 0) ix = 0;
    if (iy < 0) iy = 0;
    if (ix >= img_w) ix = img_w - 1;
    if (iy >= img_h) iy = img_h - 1;
    if (ix1 >= img_w) ix1 = img_w - 1;
    if (iy1 >= img_h) iy1 = img_h - 1;
    c00 = argb[(size_t)iy  * (size_t)img_w + (size_t)ix];
    c10 = argb[(size_t)iy  * (size_t)img_w + (size_t)ix1];
    c01 = argb[(size_t)iy1 * (size_t)img_w + (size_t)ix];
    c11 = argb[(size_t)iy1 * (size_t)img_w + (size_t)ix1];
    w00 = (256 - fx) * (256 - fy);
    w10 = fx * (256 - fy);
    w01 = (256 - fx) * fy;
    w11 = fx * fy;
    r = (uint32_t)((((c00 >> 16) & 0xFFU) * w00 + ((c10 >> 16) & 0xFFU) * w10 +
                    ((c01 >> 16) & 0xFFU) * w01 + ((c11 >> 16) & 0xFFU) * w11 + 32768) >> 16);
    g = (uint32_t)((((c00 >> 8)  & 0xFFU) * w00 + ((c10 >> 8)  & 0xFFU) * w10 +
                    ((c01 >> 8)  & 0xFFU) * w01 + ((c11 >> 8)  & 0xFFU) * w11 + 32768) >> 16);
    b = (uint32_t)(((c00 & 0xFFU) * w00 + (c10 & 0xFFU) * w10 +
                    (c01 & 0xFFU) * w01 + (c11 & 0xFFU) * w11 + 32768) >> 16);
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void render_graphic(FwApp *app, const FwGraphic *g, int px, int py)
{
    int gx = px + fw_dp_to_px_x(app, g->x);
    int gy = py + fw_dp_to_px_y(app, g->y);
    int gw = fw_dp_to_px_x(app, g->w);
    int gh = fw_dp_to_px_y(app, g->h);
    uint32_t scol = fw_color_argb(g->stroke_color);
    uint32_t fcol = fw_color_argb(g->fill_color);
    int lw = g->line_width ? ((g->line_width * app->zoom_pct + 50) / 100) : 1;
    if (lw < 1) lw = 1;

    switch (g->type) {
        case FW_GFX_LINE:
        case FW_GFX_ORTHOLINE:
            draw_line(app, gx, gy, gx + gw, gy + gh, scol, lw);
            if (g->arrow_end) {
                draw_line(app, gx + gw, gy + gh, gx + gw - 7, gy + gh - 4, scol, lw);
                draw_line(app, gx + gw, gy + gh, gx + gw - 7, gy + gh + 4, scol, lw);
            }
            break;
        case FW_GFX_BOX:
        case FW_GFX_ROUND_BOX:
            if (g->filled) fill_rect(app, gx, gy, gw, gh, fcol);
            stroke_rect(app, gx, gy, gw, gh, scol);
            if (lw > 1) stroke_rect(app, gx + 1, gy + 1, gw - 2, gh - 2, scol);
            break;
        case FW_GFX_OVAL:
            draw_ellipse(app, gx + gw / 2, gy + gh / 2, gw / 2, gh / 2, scol, g->filled, fcol);
            break;
        case FW_GFX_ILBM:
            if (g->argb && g->img_w > 0 && g->img_h > 0 && gw > 0 && gh > 0) {
                int sx0 = g->crop_l, sy0 = g->crop_t;
                int sw = g->img_w - g->crop_l - g->crop_r;
                int sh = g->img_h - g->crop_t - g->crop_b;
                int yy, xx;
                int use_bilinear;
                if (sw < 1) { sx0 = 0; sw = g->img_w; }
                if (sh < 1) { sy0 = 0; sh = g->img_h; }
                use_bilinear = (gw != sw || gh != sh);
                for (yy = 0; yy < gh; yy++) {
                    int dy = gy + yy;
                    if (dy < g_clip.y0 || dy >= g_clip.y1) continue;
                    for (xx = 0; xx < gw; xx++) {
                        int dx = gx + xx;
                        if (dx < g_clip.x0 || dx >= g_clip.x1) continue;
                        if (use_bilinear) {
                            put_px(app, dx, dy, sample_ilbm_bilinear(g->argb, g->img_w, g->img_h,
                                                                     sx0, sy0, sw, sh, xx, yy, gw, gh));
                        } else {
                            int sy = sy0 + yy, sx = sx0 + xx;
                            if (sy >= 0 && sy < g->img_h && sx >= 0 && sx < g->img_w) {
                                put_px(app, dx, dy, g->argb[sy * g->img_w + sx]);
                            }
                        }
                    }
                }
            } else {
                draw_bevel(app, gx, gy, gw, gh, 1, COL_RULER_BG);
                draw_text_ui(app, gx + 4, gy + 4, "ILBM", COL_SHADOW, 8);
            }
            break;
        default:
            break;
    }
}

static void draw_spell_squiggle(FwApp *app, int x0, int x1, int base_y)
{
    const uint32_t col = 0xFFD81818U;
    int px;
    int thick = (app->zoom_pct >= 150) ? 1 : 0;
    if (x1 <= x0) return;
    for (px = x0; px < x1; px++) {
        int phase = px & 3;
        int dy = (phase == 1) ? 1 : ((phase == 3) ? -1 : 0);
        put_px(app, px, base_y + 2 + dy, col);
        if (thick) put_px(app, px, base_y + 3 + dy, col);
    }
}

static void render_section_lines(FwApp *app, int sec_idx, int pg, int page_x, int page_y)
{
    const FwDocument *doc = &app->doc;
    const FwLayout *lay = &app->layout;
    int sel_p0 = 0, sel_c0 = 0, sel_p1 = 0, sel_c1 = 0;
    int has_sel = (sec_idx == doc->active_sec) && fw_doc_get_sel(doc, &sel_p0, &sel_c0, &sel_p1, &sel_c1);
    int do_spell = (app->prefs.live_spell || app->spell_marks_active);
    int dpi_x = fw_eff_dpi_x(app);
    int dpi_y = fw_eff_dpi_y(app);
    int eff_zoom_y = (app->zoom_pct * dpi_y) / 72;
    int i;
    if (eff_zoom_y < 12) eff_zoom_y = 12;
    if (do_spell && !app->dict.loaded) fw_spell_load_default(&app->dict);

    for (i = 0; i < lay->line_count; i++) {
        const FwLayoutLine *ln = &lay->lines[i];
        const FwParagraph *par;
        int32_t line_tw, align_dx = 0;
        int sx, sy, c;
        int32_t base_dp;

        if (ln->sec_idx != sec_idx) continue;
        if (sec_idx == FW_SEC_BODY && ln->page_idx != pg) continue;
        par = &doc->secs[sec_idx].paras[ln->para_idx];
        if (par->fmt.table_flags & FW_TBL_ROW) {
            int ncols = par->fmt.tab_count > 0 ? (int)par->fmt.tab_count : 1;
            int col_i, cstart = 0;
            int rx0 = page_x + fw_dp_to_px_x(app, ln->x_dp);
            int ry0 = page_y + fw_dp_to_px_y(app, ln->y_dp);
            int rh_px = fw_dp_to_px_y(app, ln->height_dp);
            int rw_px = fw_dp_to_px_x(app, (par->fmt.tab_count > 0) ? par->fmt.tabs[ncols - 1].pos_dp : ln->width_dp);
            uint32_t bg = (par->fmt.table_flags & FW_TBL_HEADER) ? 0xFFDCE6F2U :
                          ((par->fmt.table_flags & FW_TBL_ALT) ? 0xFFF4F7FBU : COL_WHITE);
            int saved_x0 = g_clip.x0, saved_y0 = g_clip.y0, saved_x1 = g_clip.x1, saved_y1 = g_clip.y1;
            int base_y_px = page_y + fw_dp_to_px_y(app, ln->y_dp + ln->ascent_dp);
            if (rh_px < 1) rh_px = 1;
            if (rw_px < 1) rw_px = 1;
            fill_rect(app, rx0, ry0, rw_px, rh_px, bg);
            /* Horizontal row borders */
            fill_rect(app, rx0, ry0, rw_px, 1, (par->fmt.table_flags & FW_TBL_HEADER) ? 0xFF6B7B8EU : 0xFFB8C4D0U);
            fill_rect(app, rx0, ry0 + rh_px - 1, rw_px, 1,
                      (par->fmt.table_flags & (FW_TBL_HEADER | FW_TBL_LAST)) ? 0xFF6B7B8EU : 0xFFB8C4D0U);
            /* Outer left/right borders */
            fill_rect(app, rx0, ry0, 1, rh_px, 0xFF6B7B8EU);
            fill_rect(app, rx0 + rw_px - 1, ry0, 1, rh_px, 0xFF6B7B8EU);

            for (col_i = 0; col_i < ncols; col_i++) {
                int cend = cstart, k;
                int32_t cx0_dp = (col_i == 0) ? 0 : par->fmt.tabs[col_i - 1].pos_dp;
                int32_t cx1_dp = (col_i < par->fmt.tab_count) ? par->fmt.tabs[col_i].pos_dp : ln->width_dp;
                int cx0_px = page_x + fw_dp_to_px_x(app, ln->x_dp + cx0_dp);
                int cx1_px = page_x + fw_dp_to_px_x(app, ln->x_dp + cx1_dp);
                int32_t tw_dp, tx_dp;
                int tx_px;
                int is_right = (col_i < par->fmt.tab_count && par->fmt.tabs[col_i].align == FW_TAB_RIGHT);
                while (cend < par->len && par->text[cend] != '\t') cend++;
                if (col_i > 0) fill_rect(app, cx0_px, ry0, 1, rh_px, 0xFFB8C4D0U);
                if (cend > cstart && cx1_px > cx0_px + 4) {
                    int cl0 = cx0_px + 2 > saved_x0 ? cx0_px + 2 : saved_x0;
                    int cl1 = cx1_px - 2 < saved_x1 ? cx1_px - 2 : saved_x1;
                    if (cl1 > cl0) {
                        set_clip(app, cl0, saved_y0, cl1, saved_y1);
                        tw_dp = fw_measure_text_dp(doc, par, cstart, cend, pg + doc->setup.first_page_num);
                        tx_dp = is_right ? (ln->x_dp + cx1_dp - tw_dp - 40) : (ln->x_dp + cx0_dp + 40);
                        if (tx_dp < ln->x_dp + cx0_dp + 20) tx_dp = ln->x_dp + cx0_dp + 20;
                        tx_px = page_x + fw_dp_to_px_x(app, tx_dp);
                        for (k = cstart; k < cend; k++) {
                            const FwTextAttr *a = &doc->attrs.items[par->attr_ids[k]];
                            FwTextAttr adj = *a;
                            int adv_px;
                            if (dpi_x != dpi_y) {
                                int wp = adj.width_pct ? (int)adj.width_pct : 100;
                                wp = (wp * dpi_x) / dpi_y;
                                if (wp < 50) wp = 50;
                                if (wp > 200) wp = 200;
                                adj.width_pct = (uint8_t)wp;
                            }
                            if (has_sel) {
                                int in_sel = 0;
                                if (ln->para_idx > sel_p0 && ln->para_idx < sel_p1) in_sel = 1;
                                else if (ln->para_idx == sel_p0 && ln->para_idx == sel_p1) in_sel = (k >= sel_c0 && k < sel_c1);
                                else if (ln->para_idx == sel_p0) in_sel = (k >= sel_c0);
                                else if (ln->para_idx == sel_p1) in_sel = (k < sel_c1);
                                adv_px = fw_dp_to_px_x(app, fw_measure_char_dp(a, par->text[k]));
                                if (adv_px < 1) adv_px = 1;
                                if (in_sel) fill_rect(app, tx_px, ry0 + 1, adv_px, rh_px - 2, COL_BLUE_LT);
                            } else {
                                adv_px = fw_dp_to_px_x(app, fw_measure_char_dp(a, par->text[k]));
                                if (adv_px < 1) adv_px = 1;
                            }
                            draw_styled_char(app, tx_px, base_y_px, par->text[k], &adj, eff_zoom_y);
                            tx_px += adv_px;
                        }
                        set_clip(app, saved_x0, saved_y0, saved_x1, saved_y1);
                    }
                }
                cstart = (cend < par->len) ? cend + 1 : par->len;
            }
            continue;
        }
        line_tw = fw_measure_text_dp(doc, par, ln->start_col, ln->end_col, pg + doc->setup.first_page_num);
        if (par->fmt.align == FW_ALIGN_CENTER && ln->width_dp > line_tw) align_dx = (ln->width_dp - line_tw) / 2;
        else if (par->fmt.align == FW_ALIGN_RIGHT && ln->width_dp > line_tw) align_dx = ln->width_dp - line_tw;

        base_dp = ln->x_dp + align_dx;
        sy = page_y + fw_dp_to_px_y(app, ln->y_dp + ln->ascent_dp);
        sx = page_x + fw_dp_to_px_x(app, base_dp);

        /* Draw characters with selection highlight and optional red spell squiggles */
        c = ln->start_col;
        {
            char prev_ch = 0;
            int bad_end = -1;
            int bad_x0 = 0, bad_x1 = 0;
            int bad_active = 0;
            while (c < ln->end_col) {
                const FwTextAttr *a = &doc->attrs.items[par->attr_ids[c]];
                FwTextAttr adj = *a;
                int in_sel = 0;
                if (dpi_x != dpi_y) {
                    int wp = adj.width_pct ? (int)adj.width_pct : 100;
                    wp = (wp * dpi_x) / dpi_y;
                    if (wp < 50) wp = 50;
                    if (wp > 200) wp = 200;
                    adj.width_pct = (uint8_t)wp;
                }
                if (has_sel) {
                    if (ln->para_idx > sel_p0 && ln->para_idx < sel_p1) in_sel = 1;
                    else if (ln->para_idx == sel_p0 && ln->para_idx == sel_p1) in_sel = (c >= sel_c0 && c < sel_c1);
                    else if (ln->para_idx == sel_p0) in_sel = (c >= sel_c0);
                    else if (ln->para_idx == sel_p1) in_sel = (c < sel_c1);
                }
                if (par->text[c] == FW_FIELD_START) {
                    char exp[96];
                    int j = c + 1;
                    const char *ep;
                    if (bad_active) {
                        draw_spell_squiggle(app, bad_x0, bad_x1, sy);
                        bad_active = 0;
                    }
                    while (j < ln->end_col && par->text[j] != FW_FIELD_END) j++;
                    if (j < ln->end_col) j++;
                    fw_doc_expand_text(doc, pg + doc->setup.first_page_num, par->text + c, j - c, exp, sizeof(exp));
                    for (ep = exp; *ep; ep++) {
                        int32_t kdp = prev_ch ? fw_fonts_kern_dp(a, prev_ch, *ep) : 0;
                        sx += fw_dp_to_px_x(app, kdp);
                        draw_styled_char(app, sx, sy, *ep, &adj, eff_zoom_y);
                        sx += fw_dp_to_px_x(app, fw_measure_char_dp(a, *ep));
                        prev_ch = *ep;
                    }
                    c = j;
                } else if (par->text[c] == '\t') {
                    int32_t rel_dp = fw_px_to_dp_x(app, sx - page_x) - ln->x_dp;
                    int32_t nxt_dp = fw_layout_next_tab_dp(doc, par, ln->end_col, c, rel_dp);
                    if (bad_active) {
                        draw_spell_squiggle(app, bad_x0, bad_x1, sy);
                        bad_active = 0;
                    }
                    sx = page_x + fw_dp_to_px_x(app, ln->x_dp + nxt_dp);
                    prev_ch = 0;
                    c++;
                } else {
                    int adv_px;
                    int32_t kdp = (prev_ch && c > ln->start_col && par->attr_ids[c] == par->attr_ids[c - 1])
                                  ? fw_fonts_kern_dp(a, prev_ch, par->text[c]) : 0;
                    int32_t adv_dp = fw_measure_char_dp(a, par->text[c]);
                    int next_px;
                    int ch_is_word = (isalpha((unsigned char)par->text[c]) || par->text[c] == '\'');
                    if (do_spell) {
                        if (ch_is_word && c >= bad_end) {
                            int ws = c, we = c;
                            char wbuf[64];
                            int wl = 0, k;
                            while (ws > 0 && (isalpha((unsigned char)par->text[ws - 1]) || par->text[ws - 1] == '\'')) ws--;
                            while (we < par->len && (isalpha((unsigned char)par->text[we]) || par->text[we] == '\'')) we++;
                            for (k = ws; k < we && wl < 63; k++) wbuf[wl++] = par->text[k];
                            wbuf[wl] = '\0';
                            bad_end = we;
                            if (isalpha((unsigned char)par->text[ws]) &&
                                fw_spell_should_check_span(par->text, par->len, ws, we) &&
                                !fw_spell_check_word(&app->dict, wbuf)) {
                                bad_active = 1;
                                bad_x0 = sx + fw_dp_to_px_x(app, kdp);
                                bad_x1 = bad_x0;
                            } else {
                                bad_active = 0;
                            }
                        } else if (!ch_is_word && bad_active) {
                            draw_spell_squiggle(app, bad_x0, bad_x1, sy);
                            bad_active = 0;
                        }
                    }
                    if (par->text[c] == ' ' && ln->space_count > 0 && ln->extra_space_dp > 0) {
                        adv_dp += ln->extra_space_dp / ln->space_count;
                    }
                    sx += fw_dp_to_px_x(app, kdp);
                    adv_px = fw_dp_to_px_x(app, adv_dp);
                    if (adv_px < 1) adv_px = 1;
                    if (in_sel) {
                        int lh_px = fw_dp_to_px_y(app, ln->height_dp);
                        fill_rect(app, sx, page_y + fw_dp_to_px_y(app, ln->y_dp), adv_px, lh_px, COL_BLUE_LT);
                    }
                    next_px = draw_styled_char(app, sx, sy, par->text[c], &adj, eff_zoom_y);
                    (void)next_px;
                    sx += adv_px;
                    if (do_spell && bad_active && ch_is_word && c < bad_end) {
                        bad_x1 = sx;
                    }
                    prev_ch = par->text[c];
                    c++;
                }
            }
            if (bad_active) {
                draw_spell_squiggle(app, bad_x0, bad_x1, sy);
            }
        }
    }
}

static void render_status_bar(FwApp *app, int y)
{
    FwDocStats st;
    int pg = 0, line_no = 1;
    int32_t cx_dp = 0, cy_dp = 0, ch_dp = 140;
    char buf[96];
    int x = 6;

    fw_doc_compute_stats(&app->doc, &app->layout, &st);
    fw_layout_pos_to_point(&app->layout, &app->doc, app->doc.active_sec,
                           app->doc.cur_para, app->doc.cur_col,
                           &pg, &cx_dp, &cy_dp, &ch_dp, &line_no);

    draw_bevel(app, 0, y, app->win_w, 22, 0, COL_CHROME);

    snprintf(buf, sizeof(buf), "Ln:%d.%d\"", (int)(cy_dp / 720), (int)(((cy_dp % 720) * 10) / 720));
    draw_bevel(app, x, y + 3, 74, 16, 1, COL_CHROME);
    draw_text_ui(app, x + 4, y + 7, buf, COL_BLACK, 10);
    x += 78;

    snprintf(buf, sizeof(buf), "Pos:%d.%d\"", (int)(cx_dp / 720), (int)(((cx_dp % 720) * 10) / 720));
    draw_bevel(app, x, y + 3, 78, 16, 1, COL_CHROME);
    draw_text_ui(app, x + 4, y + 7, buf, COL_BLACK, 11);
    x += 82;

    /* Page navigation buttons */
    draw_bevel(app, x, y + 3, 20, 16, 0, COL_CHROME); draw_text_ui(app, x + 3, y + 7, "|<", COL_BLACK, 2);
    add_hit(app, x, y + 3, 20, 16, 3, 1); x += 21;
    draw_bevel(app, x, y + 3, 16, 16, 0, COL_CHROME); draw_text_ui(app, x + 5, y + 7, "<", COL_BLACK, 1);
    add_hit(app, x, y + 3, 16, 16, 3, 2); x += 18;

    snprintf(buf, sizeof(buf), "Page %d/%d", app->cur_page + 1, app->layout.page_count);
    draw_bevel(app, x, y + 3, 74, 16, 1, COL_WHITE);
    draw_text_ui(app, x + 6, y + 7, buf, COL_BLACK, 10);
    add_hit(app, x, y + 3, 74, 16, 1, FW_CMD_GOTO_PAGE);
    x += 76;

    draw_bevel(app, x, y + 3, 16, 16, 0, COL_CHROME); draw_text_ui(app, x + 5, y + 7, ">", COL_BLACK, 1);
    add_hit(app, x, y + 3, 16, 16, 3, 3); x += 17;
    draw_bevel(app, x, y + 3, 20, 16, 0, COL_CHROME); draw_text_ui(app, x + 3, y + 7, ">|", COL_BLACK, 2);
    add_hit(app, x, y + 3, 20, 16, 3, 4); x += 24;

    snprintf(buf, sizeof(buf), "W:%d", st.words);
    draw_bevel(app, x, y + 3, 46, 16, 1, COL_CHROME);
    draw_text_ui(app, x + 4, y + 7, buf, COL_BLACK, 6);
    x += 49;

    /* Interactive Zoom & Fit controls */
    draw_bevel(app, x, y + 3, 14, 16, 0, COL_CHROME); draw_text_ui(app, x + 4, y + 7, "-", COL_BLACK, 1);
    add_hit(app, x, y + 3, 14, 16, 1, FW_CMD_ZOOM_OUT); x += 15;

    snprintf(buf, sizeof(buf), "%d%%", app->zoom_pct);
    draw_bevel(app, x, y + 3, 38, 16, 1, COL_WHITE);
    draw_text_ui(app, x + 3, y + 7, buf, COL_BLACK, 5);
    add_hit(app, x, y + 3, 38, 16, 3, 5); x += 39;

    draw_bevel(app, x, y + 3, 14, 16, 0, COL_CHROME); draw_text_ui(app, x + 4, y + 7, "+", COL_BLACK, 1);
    add_hit(app, x, y + 3, 14, 16, 1, FW_CMD_ZOOM_IN); x += 15;

    {
        const char *flbl = (app->fit_mode == FW_FIT_WIDTH) ? "FW" :
                           (app->fit_mode == FW_FIT_PAGE) ? "FP" : "Fit";
        int fact = (app->fit_mode != FW_FIT_NONE);
        draw_bevel(app, x, y + 3, 28, 16, fact, fact ? COL_BLUE : COL_CHROME);
        draw_text_ui(app, x + 4, y + 7, flbl, fact ? COL_WHITE : COL_BLACK, 3);
        add_hit(app, x, y + 3, 28, 16, 3, 6); x += 31;
    }

    if (fw_eff_dpi_x(app) != 72 || fw_eff_dpi_y(app) != 72) {
        if (fw_eff_dpi_x(app) != fw_eff_dpi_y(app)) {
            snprintf(buf, sizeof(buf), "%dx%d", fw_eff_dpi_x(app), fw_eff_dpi_y(app));
        } else {
            snprintf(buf, sizeof(buf), "%ddpi", fw_eff_dpi_x(app));
        }
        draw_bevel(app, x, y + 3, 42, 16, 1, COL_CHROME);
        draw_text_ui(app, x + 3, y + 7, buf, COL_BLACK, 5);
        add_hit(app, x, y + 3, 42, 16, 1, FW_CMD_DPI_CYCLE); x += 45;
    }

    {
        char cbuf[8];
        int cact = (app->clip_hist_count > 0 || fw_plat_clip_inspect((int)(app->prefs.clip_unit % 10), NULL, NULL));
        snprintf(cbuf, sizeof(cbuf), "C:%d", (int)(app->prefs.clip_unit % 10));
        draw_bevel(app, x, y + 3, 30, 16, cact, cact ? COL_BLUE : COL_CHROME);
        draw_text_ui(app, x + 5, y + 7, cbuf, cact ? COL_WHITE : COL_BLACK, 3);
        add_hit(app, x, y + 3, 30, 16, 1, FW_CMD_CLIP_MANAGER);
        x += 33;
    }

    {
        const char *rlbl = app->arexx_rec_active ? "REC" : "RX";
        uint32_t rbg = app->arexx_rec_active ? COL_RED : (app->arexx_port_active ? COL_GREEN : COL_CHROME);
        uint32_t rfg = (app->arexx_rec_active || app->arexx_port_active) ? COL_WHITE : COL_BLACK;
        int ract = (app->arexx_rec_active || app->arexx_port_active) ? 1 : 0;
        draw_bevel(app, x, y + 3, 28, 16, ract, rbg);
        draw_text_ui(app, x + (app->arexx_rec_active ? 4 : 7), y + 7, rlbl, rfg, 3);
        add_hit(app, x, y + 3, 28, 16, 1, FW_CMD_AREXX_CONSOLE);
        x += 31;
    }

    {
        const char *slbl = app->prefs.live_spell ? "UK:Live" :
                           (app->spell_marks_active ? "UK:Chk" : "UK:Man");
        uint32_t sbg = app->prefs.live_spell ? COL_BLUE :
                       (app->spell_marks_active ? COL_RED : COL_CHROME);
        uint32_t sfg = (app->prefs.live_spell || app->spell_marks_active) ? COL_WHITE : COL_BLACK;
        int sact = (app->prefs.live_spell || app->spell_marks_active) ? 1 : 0;
        draw_bevel(app, x, y + 3, 58, 16, sact, sbg);
        draw_text_ui(app, x + 5, y + 7, slbl, sfg, 7);
        add_hit(app, x, y + 3, 58, 16, 1, FW_CMD_TOGGLE_LIVE_SPELL);
        x += 61;
    }

    if (x + 40 < app->win_w) {
        draw_bevel(app, x, y + 3, app->win_w - x - 4, 16, 1, COL_CHROME);
        draw_text_ui(app, x + 4, y + 7, app->status_msg, COL_BLACK, (app->win_w - x - 12) / 7);
    }
}

static void render_dialog(FwApp *app)
{
    int dw = (app->dlg_id == FW_DLG_CLIPBOARD || app->dlg_id == FW_DLG_AREXX_CONSOLE) ? 480 : 420;
    int dh = (app->dlg_id == FW_DLG_CLIPBOARD || app->dlg_id == FW_DLG_AREXX_CONSOLE) ? 330 :
             ((app->dlg_item_count > 8) ? (82 + app->dlg_item_count * 22) : 260);
    int dx, dy, i;
    const char *title = "AiWriter";
    if (app->dlg_id == FW_DLG_NONE) return;
    if (dw > app->win_w - 40) dw = app->win_w - 40;
    if (dh > app->win_h - 40) dh = app->win_h - 40;
    dx = (app->win_w - dw) / 2;
    dy = (app->win_h - dh) / 2;

    switch (app->dlg_id) {
        case FW_DLG_FILE_OPEN:         title = "Open Document"; break;
        case FW_DLG_FILE_SAVE:         title = "Save Document As"; break;
        case FW_DLG_FILE_SAVE_DOCX:    title = "Save As Microsoft Word (.docx)"; break;
        case FW_DLG_FILE_SAVE_ODT:     title = "Save As OpenDocument (.odt)"; break;
        case FW_DLG_FILE_SAVE_RTF:     title = "Save As Rich Text (.rtf)"; break;
        case FW_DLG_FILE_SAVE_HTML:    title = "Save As HTML5 (.html)"; break;
        case FW_DLG_FILE_SAVE_MD:      title = "Save As Markdown (.md)"; break;
        case FW_DLG_FILE_SAVE_GUIDE:   title = "Save As AmigaGuide (.guide)"; break;
        case FW_DLG_FILE_EXPORT_PDF:   title = "Export PDF Document (.pdf)"; break;
        case FW_DLG_FILE_IMPORT_ANY:   title = "Import File (DataTypes / Any)"; break;
        case FW_DLG_FILE_IMPORT_TEXT:  title = "Import Text / Document"; break;
        case FW_DLG_FILE_IMPORT_TABLE: title = "Import Table / Spreadsheet"; break;
        case FW_DLG_FILE_CLIP_IMPORT:  title = "Load Clipboard File"; break;
        case FW_DLG_FILE_CLIP_EXPORT:  title = "Save Clipboard File"; break;
        case FW_DLG_FILE_ILBM:         title = "Insert Graphic (ILBM/PNG/BMP/GIF/DT)"; break;
        case FW_DLG_FILE_MERGE:        title = "Print Merge (CSV Data)"; break;
        case FW_DLG_FILE_AREXX:        title = "Run ARexx Script"; break;
        case FW_DLG_FILE_AREXX_SAVE:   title = "Save Recorded ARexx Macro (.rexx)"; break;
        case FW_DLG_AREXX_CONSOLE:     title = "ARexx Console & Macro Manager"; break;
        case FW_DLG_CLIPBOARD:         title = "Clipboard Manager & History"; break;
        case FW_DLG_PASTE_SPECIAL:     title = "Paste Special"; break;
        case FW_DLG_PAGE_SETUP:        title = "Page Setup"; break;
        case FW_DLG_TYPE_SPECS:        title = "Type Specs"; break;
        case FW_DLG_PARAGRAPH:         title = "Paragraph & Tabs"; break;
        case FW_DLG_FIND:              title = "Find & Replace"; break;
        case FW_DLG_SPELLER:           title = "Speller"; break;
        case FW_DLG_THESAURUS:         title = "Thesaurus"; break;
        case FW_DLG_STATS:             title = "Document Statistics"; break;
        case FW_DLG_PRINT:             title = "Print / Export Document"; break;
        case FW_DLG_STYLES:            title = "Styles Manager"; break;
        case FW_DLG_PREFS:             title = "Preferences"; break;
        case FW_DLG_ABOUT:             title = "About AiWriter"; break;
        case FW_DLG_HELP:              title = "Quick Reference (F1)"; break;
        case FW_DLG_GOTO:              title = "Go To Page"; break;
        case FW_DLG_MERGE_FIELD:       title = "Insert Merge Field"; break;
        case FW_DLG_GFX_SETTINGS:      title = "Graphic Settings"; break;
        case FW_DLG_FILE_FONT:         title = "Open Font (TTF/OTF/IF/WB .font)"; break;
        case FW_DLG_FONT_PICKER:       title = "Select Document Font"; break;
        default: break;
    }

    /* Drop shadow + beveled Amiga requester */
    fill_rect(app, dx + 5, dy + 5, dw, dh, 0xFF282C34U);
    draw_bevel(app, dx, dy, dw, dh, 0, COL_CHROME);
    stroke_rect(app, dx + 1, dy + 1, dw - 2, dh - 2, COL_BLACK);
    fill_rect(app, dx + 2, dy + 2, dw - 4, 20, COL_BLUE);
    draw_text_ui(app, dx + 10, dy + 8, title, COL_WHITE, (dw - 40) / 7);
    draw_bevel(app, dx + dw - 20, dy + 4, 16, 16, 0, COL_CHROME);
    draw_text_ui(app, dx + dw - 15, dy + 8, "X", COL_BLACK, 1);
    add_hit(app, dx + dw - 20, dy + 4, 16, 16, 4, 99);

    if (app->dlg_id == FW_DLG_FILE_OPEN || app->dlg_id == FW_DLG_FILE_SAVE ||
        app->dlg_id == FW_DLG_FILE_SAVE_DOCX || app->dlg_id == FW_DLG_FILE_SAVE_ODT ||
        app->dlg_id == FW_DLG_FILE_SAVE_RTF || app->dlg_id == FW_DLG_FILE_SAVE_HTML ||
        app->dlg_id == FW_DLG_FILE_SAVE_MD || app->dlg_id == FW_DLG_FILE_SAVE_GUIDE ||
        app->dlg_id == FW_DLG_FILE_EXPORT_PDF || app->dlg_id == FW_DLG_FILE_IMPORT_ANY ||
        app->dlg_id == FW_DLG_FILE_IMPORT_TEXT || app->dlg_id == FW_DLG_FILE_IMPORT_TABLE ||
        app->dlg_id == FW_DLG_FILE_CLIP_IMPORT || app->dlg_id == FW_DLG_FILE_CLIP_EXPORT ||
        app->dlg_id == FW_DLG_FILE_ILBM || app->dlg_id == FW_DLG_FILE_MERGE ||
        app->dlg_id == FW_DLG_FILE_AREXX || app->dlg_id == FW_DLG_FILE_AREXX_SAVE ||
        app->dlg_id == FW_DLG_FILE_FONT) {
        draw_text_ui(app, dx + 12, dy + 30, "Dir:", COL_BLACK, 4);
        draw_bevel(app, dx + 46, dy + 26, dw - 60, 18, 1, COL_WHITE);
        draw_text_ui(app, dx + 50, dy + 31, app->dlg_dir, COL_BLACK, (dw - 72) / 7);

        draw_bevel(app, dx + 12, dy + 50, dw - 24, 134, 1, COL_WHITE);
        for (i = 0; i < 9 && (app->dlg_file_scroll + i) < app->dlg_file_count; i++) {
            int idx = app->dlg_file_scroll + i;
            int ry = dy + 54 + i * 14;
            int sel = (idx == app->dlg_sel_idx);
            if (sel) fill_rect(app, dx + 14, ry - 1, dw - 28, 13, COL_BLUE);
            draw_text_ui(app, dx + 18, ry + 2, app->dlg_files[idx].is_dir ? "[D]" : "   ", sel ? COL_WHITE : COL_BLUE, 3);
            draw_text_ui(app, dx + 44, ry + 2, app->dlg_files[idx].name, sel ? COL_WHITE : COL_BLACK, (dw - 68) / 7);
            add_hit(app, dx + 14, ry - 1, dw - 28, 13, 4, 100 + idx);
        }

        draw_text_ui(app, dx + 12, dy + 194, "File:", COL_BLACK, 5);
        draw_bevel(app, dx + 52, dy + 190, dw - 64, 18, 1, COL_WHITE);
        draw_text_ui(app, dx + 56, dy + 195, app->dlg_buf1, COL_BLACK, (dw - 76) / 7);

        draw_bevel(app, dx + 12, dy + dh - 32, 78, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 34, dy + dh - 25, "OK", COL_BLACK, 4);
        add_hit(app, dx + 12, dy + dh - 32, 78, 22, 4, 1);

        draw_bevel(app, dx + 98, dy + dh - 32, 78, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 114, dy + dh - 25, "Parent", COL_BLACK, 6);
        add_hit(app, dx + 98, dy + dh - 32, 78, 22, 4, 2);

        draw_bevel(app, dx + dw - 90, dy + dh - 32, 78, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 72, dy + dh - 25, "Cancel", COL_BLACK, 6);
        add_hit(app, dx + dw - 90, dy + dh - 32, 78, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_AREXX_CONSOLE) {
        char info[96];
        int vis_rows = 8;
        int bx, bw, btn_y;

        /* Row 1: Port & RexxMast & Recorder status */
        snprintf(info, sizeof(info), "Port: %s | RexxMast: %s | Rec: %s (%d)",
                 app->arexx_port_name[0] ? app->arexx_port_name : "AIWITER.1",
                 app->arexx_rexxmast_avail ? "ON" : "Built-in",
                 app->arexx_rec_active ? "REC" : "IDLE",
                 app->arexx_rec_count);
        draw_bevel(app, dx + 12, dy + 28, dw - 24, 18, 1, app->arexx_rec_active ? 0xFFF8D8D8U : COL_WHITE);
        draw_text_ui(app, dx + 17, dy + 33, info, app->arexx_rec_active ? COL_RED : COL_BLACK, (dw - 36) / 7);

        /* Row 2: Quick macro buttons M1..M5 + Run File... */
        bx = dx + 12;
        for (i = 0; i < 5; i++) {
            char ml[8];
            snprintf(ml, sizeof(ml), "M%d", i + 1);
            draw_bevel(app, bx, dy + 51, 56, 20, 0, COL_RULER_BG);
            draw_text_ui(app, bx + 20, dy + 57, ml, COL_BLUE, 2);
            add_hit(app, bx, dy + 51, 56, 20, 4, 201 + i);
            bx += 60;
        }
        draw_bevel(app, bx, dy + 51, dw - (bx - dx) - 12, 20, 0, COL_CHROME);
        draw_text_ui(app, bx + 36, dy + 57, "Run File...", COL_BLACK, 11);
        add_hit(app, bx, dy + 51, dw - (bx - dx) - 12, 20, 4, 206);

        /* Row 3: Command input + Execute */
        draw_text_ui(app, dx + 12, dy + 81, "Cmd:", COL_BLACK, 4);
        draw_bevel(app, dx + 46, dy + 76, dw - 134, 20, 1, COL_WHITE);
        draw_text_ui(app, dx + 51, dy + 82, app->dlg_buf1, COL_BLACK, (dw - 146) / 7);
        draw_bevel(app, dx + dw - 82, dy + 76, 70, 20, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 71, dy + 82, "Execute", COL_BLACK, 7);
        add_hit(app, dx + dw - 82, dy + 76, 70, 20, 4, 1);

        /* Row 4: Scrollable log (8 visible rows x 22 px) */
        draw_bevel(app, dx + 12, dy + 102, dw - 46, 184, 1, COL_WHITE);
        if (app->arexx_log_count == 0) {
            draw_text_ui(app, dx + 24, dy + 186, "(Type an ARexx command above or run M1-M5)", COL_SHADOW, 46);
        } else {
            for (i = 0; i < vis_rows && (app->arexx_log_scroll + i) < app->arexx_log_count; i++) {
                int idx = app->arexx_log_scroll + i;
                const FwArexxLogEntry *e = &app->arexx_log[idx];
                int ry = dy + 106 + i * 22;
                char rc_tag[10];
                char line[96];
                uint32_t rcol = (e->rc >= 10) ? COL_RED : (e->rc == 5 ? COL_BLUE : COL_GREEN);
                snprintf(rc_tag, sizeof(rc_tag), "[%2d]", e->rc);
                draw_text_ui(app, dx + 16, ry + 5, rc_tag, rcol, 4);
                if (e->reply[0]) snprintf(line, sizeof(line), "%.26s => %.28s", e->cmd, e->reply);
                else snprintf(line, sizeof(line), "%.56s", e->cmd);
                draw_text_ui(app, dx + 48, ry + 5, line, COL_BLACK, (dw - 92) / 7);
                add_hit(app, dx + 14, ry, dw - 50, 20, 4, 100 + idx);
            }
        }
        draw_bevel(app, dx + dw - 32, dy + 102, 20, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 26, dy + 109, "^", COL_BLACK, 1);
        add_hit(app, dx + dw - 32, dy + 102, 20, 22, 4, 3);
        draw_bevel(app, dx + dw - 32, dy + 264, 20, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 26, dy + 271, "v", COL_BLACK, 1);
        add_hit(app, dx + dw - 32, dy + 264, 20, 22, 4, 4);

        /* Row 5: 5 bottom action buttons */
        btn_y = dy + dh - 34;
        bw = (dw - 24 - 16) / 5;
        bx = dx + 12;
        draw_bevel(app, bx, btn_y, bw, 22, app->arexx_rec_active, app->arexx_rec_active ? COL_RED : COL_CHROME);
        draw_text_ui(app, bx + (app->arexx_rec_active ? 14 : 20), btn_y + 7,
                     app->arexx_rec_active ? "Stop Rec" : "Record",
                     app->arexx_rec_active ? COL_WHITE : COL_BLACK, 8);
        add_hit(app, bx, btn_y, bw, 22, 4, 5);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 14, btn_y + 7, "Play Rec", COL_BLACK, 8);
        add_hit(app, bx, btn_y, bw, 22, 4, 6);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 7, btn_y + 7, "Save Rec...", COL_BLACK, 11);
        add_hit(app, bx, btn_y, bw, 22, 4, 7);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 10, btn_y + 7, "Clear Log", COL_BLACK, 9);
        add_hit(app, bx, btn_y, bw, 22, 4, 8);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 22, btn_y + 7, "Close", COL_BLACK, 5);
        add_hit(app, bx, btn_y, bw, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_CLIPBOARD) {
        char info[96] = "";
        int cur_u = (int)(app->prefs.clip_unit % 10);
        int vis_rows = 8;
        int bx, bw, btn_y1, btn_y2;

        /* Row 1: Unit selector buttons 0..9 */
        draw_text_ui(app, dx + 12, dy + 32, "Unit:", COL_BLACK, 5);
        for (i = 0; i < 10; i++) {
            int ux = dx + 52 + i * 32;
            int act = (i == cur_u);
            int has = fw_plat_clip_inspect(i, NULL, NULL);
            char ul[4];
            snprintf(ul, sizeof(ul), "%d", i);
            draw_bevel(app, ux, dy + 28, 28, 18, act, act ? COL_BLUE : (has ? COL_RULER_BG : COL_CHROME));
            draw_text_ui(app, ux + 11, dy + 33, ul, act ? COL_WHITE : (has ? COL_BLUE : COL_BLACK), 1);
            add_hit(app, ux, dy + 28, 28, 18, 4, 200 + i);
        }

        /* Row 2: Active unit summary */
        fw_clip_unit_summary(cur_u, info, sizeof(info));
        draw_bevel(app, dx + 12, dy + 51, dw - 24, 18, 1, COL_WHITE);
        draw_text_ui(app, dx + 17, dy + 56, info, COL_BLACK, (dw - 36) / 7);

        /* History list (8 visible rows x 20 px) */
        draw_bevel(app, dx + 12, dy + 74, dw - 46, 168, 1, COL_WHITE);
        if (app->clip_hist_count == 0) {
            draw_text_ui(app, dx + 24, dy + 148, "(Clipboard history is empty)", COL_SHADOW, 32);
        } else {
            for (i = 0; i < vis_rows && (app->clip_hist_scroll + i) < app->clip_hist_count; i++) {
                int idx = app->clip_hist_scroll + i;
                const FwClipHistItem *it = &app->clip_hist[idx];
                int ry = dy + 78 + i * 20;
                int sel = (idx == app->dlg_sel_idx);
                char line[96];
                snprintf(line, sizeof(line), "%s[%-4s] U%d %5uB %.28s",
                         it->pinned ? "P " : "  ",
                         fw_clip_kind_tag(it->kind),
                         (int)it->unit,
                         (unsigned)it->iff_len,
                         it->preview);
                if (sel) fill_rect(app, dx + 14, ry - 1, dw - 50, 18, COL_BLUE);
                draw_text_ui(app, dx + 18, ry + 4, line,
                             sel ? COL_WHITE : (it->pinned ? COL_BLUE : COL_BLACK), (dw - 60) / 7);
                add_hit(app, dx + 14, ry - 1, dw - 50, 18, 4, 100 + idx);
            }
        }
        draw_bevel(app, dx + dw - 32, dy + 74, 20, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 26, dy + 81, "^", COL_BLACK, 1);
        add_hit(app, dx + dw - 32, dy + 74, 20, 22, 4, 3);
        draw_bevel(app, dx + dw - 32, dy + 220, 20, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 26, dy + 227, "v", COL_BLACK, 1);
        add_hit(app, dx + dw - 32, dy + 220, 20, 22, 4, 4);

        /* Action button rows */
        btn_y1 = dy + dh - 62;
        btn_y2 = dy + dh - 34;
        bw = (dw - 24 - 16) / 5;
        bx = dx + 12;
        draw_bevel(app, bx, btn_y1, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 22, btn_y1 + 7, "Paste", COL_BLACK, 5);
        add_hit(app, bx, btn_y1, bw, 22, 4, 1);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y1, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 22, btn_y1 + 7, "Plain", COL_BLACK, 5);
        add_hit(app, bx, btn_y1, bw, 22, 4, 5);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y1, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 12, btn_y1 + 7, "As Table", COL_BLACK, 8);
        add_hit(app, bx, btn_y1, bw, 22, 4, 6);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y1, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 22, btn_y1 + 7, "Style", COL_BLACK, 5);
        add_hit(app, bx, btn_y1, bw, 22, 4, 7);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y1, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 8, btn_y1 + 7, "Pin/Unpin", COL_BLACK, 9);
        add_hit(app, bx, btn_y1, bw, 22, 4, 8);

        bx = dx + 12;
        draw_bevel(app, bx, btn_y2, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 16, btn_y2 + 7, "Load...", COL_BLACK, 7);
        add_hit(app, bx, btn_y2, bw, 22, 4, 9);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y2, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 16, btn_y2 + 7, "Save...", COL_BLACK, 7);
        add_hit(app, bx, btn_y2, bw, 22, 4, 10);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y2, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 18, btn_y2 + 7, "Delete", COL_BLACK, 6);
        add_hit(app, bx, btn_y2, bw, 22, 4, 11);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y2, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 22, btn_y2 + 7, "Clear", COL_BLACK, 5);
        add_hit(app, bx, btn_y2, bw, 22, 4, 12);
        bx += bw + 4;
        draw_bevel(app, bx, btn_y2, bw, 22, 0, COL_CHROME);
        draw_text_ui(app, bx + 22, btn_y2 + 7, "Close", COL_BLACK, 5);
        add_hit(app, bx, btn_y2, bw, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_FONT_PICKER) {
        int fc = fw_fonts_count();
        draw_text_ui(app, dx + 14, dy + 30, "Outline, Workbench (.font) & Bitmap Fonts:", COL_BLACK, 46);
        draw_bevel(app, dx + 14, dy + 46, dw - 52, 166, 1, COL_WHITE);
        for (i = 0; i < 11 && (app->dlg_file_scroll + i) < fc; i++) {
            int idx = app->dlg_file_scroll + i;
            int ry = dy + 50 + i * 14;
            int sel = (idx == app->dlg_sel_idx);
            FwFontInfo fi;
            char line[64];
            if (!fw_fonts_get_info(idx, &fi)) continue;
            snprintf(line, sizeof(line), "[%-3s] %.36s", fw_fonts_kind_tag(fi.kind), fi.name);
            if (sel) fill_rect(app, dx + 16, ry - 1, dw - 56, 13, COL_BLUE);
            draw_text_ui(app, dx + 20, ry + 2, line, sel ? COL_WHITE : COL_BLACK, (dw - 64) / 7);
            add_hit(app, dx + 16, ry - 1, dw - 56, 13, 4, 100 + idx);
        }
        draw_bevel(app, dx + dw - 34, dy + 46, 20, 20, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 28, dy + 52, "^", COL_BLACK, 1);
        add_hit(app, dx + dw - 34, dy + 46, 20, 20, 4, 3);
        draw_bevel(app, dx + dw - 34, dy + 192, 20, 20, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 28, dy + 198, "v", COL_BLACK, 1);
        add_hit(app, dx + dw - 34, dy + 192, 20, 20, 4, 4);

        draw_bevel(app, dx + 14, dy + dh - 34, 68, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 30, dy + dh - 27, "Apply", COL_BLACK, 5);
        add_hit(app, dx + 14, dy + dh - 34, 68, 22, 4, 1);
        draw_bevel(app, dx + 88, dy + dh - 34, 102, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 98, dy + dh - 27, "Open File...", COL_BLACK, 12);
        add_hit(app, dx + 88, dy + dh - 34, 102, 22, 4, 2);
        draw_bevel(app, dx + 196, dy + dh - 34, 96, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 206, dy + dh - 27, "WB Font...", COL_BLACK, 10);
        add_hit(app, dx + 196, dy + dh - 34, 96, 22, 4, 5);
        draw_bevel(app, dx + dw - 84, dy + dh - 34, 70, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 70, dy + dh - 27, "Cancel", COL_BLACK, 6);
        add_hit(app, dx + dw - 84, dy + dh - 34, 70, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_FIND || app->dlg_id == FW_DLG_GOTO ||
               app->dlg_id == FW_DLG_MERGE_FIELD) {
        const char *lbl1 = (app->dlg_id == FW_DLG_GOTO) ? "Page #:" :
                           (app->dlg_id == FW_DLG_MERGE_FIELD) ? "Field:" : "Find:";
        draw_text_ui(app, dx + 16, dy + 44, lbl1, COL_BLACK, 8);
        draw_bevel(app, dx + 82, dy + 38, dw - 100, 20, 1, COL_WHITE);
        draw_text_ui(app, dx + 86, dy + 44, app->dlg_buf1, COL_BLACK, (dw - 112) / 7);
        if (app->dlg_id == FW_DLG_FIND) {
            draw_text_ui(app, dx + 16, dy + 78, "Replace:", COL_BLACK, 8);
            draw_bevel(app, dx + 82, dy + 72, dw - 100, 20, 1, COL_WHITE);
            draw_text_ui(app, dx + 86, dy + 78, app->dlg_buf2, COL_BLACK, (dw - 112) / 7);
            add_hit(app, dx + 82, dy + 38, dw - 100, 20, 4, 10);
            add_hit(app, dx + 82, dy + 72, dw - 100, 20, 4, 11);
        }
        draw_text_ui(app, dx + 16, dy + 114, app->dlg_msg, COL_BLUE, (dw - 32) / 7);
        draw_bevel(app, dx + 16, dy + dh - 34, 88, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 38, dy + dh - 27, app->dlg_id == FW_DLG_FIND ? "Find" : "OK", COL_BLACK, 6);
        add_hit(app, dx + 16, dy + dh - 34, 88, 22, 4, 1);
        if (app->dlg_id == FW_DLG_FIND) {
            draw_bevel(app, dx + 114, dy + dh - 34, 96, 22, 0, COL_CHROME);
            draw_text_ui(app, dx + 124, dy + dh - 27, "Replace All", COL_BLACK, 11);
            add_hit(app, dx + 114, dy + dh - 34, 96, 22, 4, 2);
        }
        draw_bevel(app, dx + dw - 94, dy + dh - 34, 78, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 76, dy + dh - 27, "Close", COL_BLACK, 5);
        add_hit(app, dx + dw - 94, dy + dh - 34, 78, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_SPELLER || app->dlg_id == FW_DLG_THESAURUS) {
        draw_text_ui(app, dx + 16, dy + 34, app->dlg_id == FW_DLG_SPELLER ? "Word:" : "Lookup:", COL_BLACK, 8);
        draw_bevel(app, dx + 76, dy + 30, 180, 18, 1, COL_WHITE);
        draw_text_ui(app, dx + 80, dy + 35, app->dlg_buf1, COL_RED, 24);
        draw_text_ui(app, dx + 16, dy + 56, "Change / Suggestions:", COL_BLACK, 24);
        draw_bevel(app, dx + 16, dy + 72, dw - 32, 110, 1, COL_WHITE);
        for (i = 0; i < app->dlg_item_count && i < 7; i++) {
            int ry = dy + 76 + i * 14;
            int sel = (i == app->dlg_sel_idx);
            if (sel) fill_rect(app, dx + 18, ry - 1, dw - 36, 13, COL_BLUE);
            draw_text_ui(app, dx + 22, ry + 2, app->dlg_items[i], sel ? COL_WHITE : COL_BLACK, 32);
            add_hit(app, dx + 18, ry - 1, dw - 36, 13, 4, 100 + i);
        }
        draw_text_ui(app, dx + 16, dy + 190, app->dlg_msg, COL_BLUE, (dw - 32) / 7);
        draw_bevel(app, dx + 16, dy + dh - 34, 80, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 28, dy + dh - 27, "Replace", COL_BLACK, 7);
        add_hit(app, dx + 16, dy + dh - 34, 80, 22, 4, 1);
        if (app->dlg_id == FW_DLG_SPELLER) {
            draw_bevel(app, dx + 104, dy + dh - 34, 62, 22, 0, COL_CHROME);
            draw_text_ui(app, dx + 118, dy + dh - 27, "Skip", COL_BLACK, 4);
            add_hit(app, dx + 104, dy + dh - 34, 62, 22, 4, 2);
            draw_bevel(app, dx + 174, dy + dh - 34, 62, 22, 0, COL_CHROME);
            draw_text_ui(app, dx + 188, dy + dh - 27, "Add", COL_BLACK, 3);
            add_hit(app, dx + 174, dy + dh - 34, 62, 22, 4, 3);
        }
        draw_bevel(app, dx + dw - 86, dy + dh - 34, 70, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 70, dy + dh - 27, "Close", COL_BLACK, 5);
        add_hit(app, dx + dw - 86, dy + dh - 34, 70, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_STATS) {
        FwDocStats st;
        char lines[7][64];
        fw_doc_compute_stats(&app->doc, &app->layout, &st);
        snprintf(lines[0], 64, "Pages:               %d", st.pages);
        snprintf(lines[1], 64, "Paragraphs:          %d", st.paragraphs);
        snprintf(lines[2], 64, "Lines:               %d", st.lines);
        snprintf(lines[3], 64, "Words:               %d", st.words);
        snprintf(lines[4], 64, "Chars (with spaces): %d", st.chars_with_spaces);
        snprintf(lines[5], 64, "Chars (no spaces):   %d", st.chars_no_spaces);
        snprintf(lines[6], 64, "Graphics Objects:    %d", st.graphics);
        for (i = 0; i < 7; i++) draw_text_ui(app, dx + 30, dy + 42 + i * 20, lines[i], COL_BLACK, 44);
        draw_bevel(app, dx + dw / 2 - 40, dy + dh - 34, 80, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw / 2 - 8, dy + dh - 27, "OK", COL_BLACK, 2);
        add_hit(app, dx + dw / 2 - 40, dy + dh - 34, 80, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_ABOUT) {
        char port_line[96];
        snprintf(port_line, sizeof(port_line), "ARexx Port: %.40s (rexxsyslib v36+)",
                 app->arexx_port_name[0] ? app->arexx_port_name : "AIWITER.1");
        draw_text_ui(app, dx + 26, dy + 38, "AiWriter 1.0 (Amiga 68060)", COL_BLUE, 44);
        draw_text_ui(app, dx + 26, dy + 60, "Motorola 68060 Amiga Word Processor", COL_BLACK, 44);
        draw_text_ui(app, dx + 26, dy + 82, "Target: AmigaOS 3.1+ MC68060 + FPU", COL_BLACK, 44);
        draw_text_ui(app, dx + 26, dy + 104, app->native_toolbar_active
            ? "UI: toolbar.library v47 Window Menus"
            : "UI: GadTools Menus + Built-in Toolbars", COL_GREEN, 44);
        draw_text_ui(app, dx + 26, dy + 126, "Fonts: TTF, OTF CFF, Intellifont, WB .font", COL_BLACK, 44);
        draw_text_ui(app, dx + 26, dy + 148, "Formats: SWRT,DOCX,ODT,RTF,HTML,MD,PDF,CSV", COL_BLACK, 44);
        draw_text_ui(app, dx + 26, dy + 170, "DataTypes + Full IFF Clipboard (m68060)", COL_SHADOW, 44);
        draw_text_ui(app, dx + 26, dy + 192, port_line, COL_BLUE, 44);
        draw_bevel(app, dx + dw / 2 - 40, dy + dh - 34, 80, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw / 2 - 8, dy + dh - 27, "OK", COL_BLACK, 2);
        add_hit(app, dx + dw / 2 - 40, dy + dh - 34, 80, 22, 4, 99);
    } else if (app->dlg_id == FW_DLG_HELP) {
        static const char *const hk[] = {
            "R-Amiga+N/O/S/P : New/Open/Save/Print",
            "R-Amiga+X/C/V/A : Cut/Copy/Paste/SelAll",
            "R-Amiga+H/Y     : Paste Spec / Clip Mgr",
            "R-Amiga+D/M     : ARexx Console / Script",
            "R-Amiga+B/I/U   : Bold/Italic/Underline",
            "R-Amiga+F/R/Z   : Find / Replace / Undo",
            "F1 Help | F5 Stats | F7 Speller",
            "Arrows / Ctrl+Arrow (Word) / Alt+Arrow",
            "Shift+Move       : Extend selection"
        };
        for (i = 0; i < 9; i++) draw_text_ui(app, dx + 20, dy + 36 + i * 19, hk[i], COL_BLACK, 48);
        draw_bevel(app, dx + dw / 2 - 40, dy + dh - 34, 80, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw / 2 - 8, dy + dh - 27, "OK", COL_BLACK, 2);
        add_hit(app, dx + dw / 2 - 40, dy + dh - 34, 80, 22, 4, 99);
    } else {
        /* Option-cycling dialogs (Page Setup, Type Specs, Paragraph, Print, Prefs, Styles, Gfx) */
        for (i = 0; i < app->dlg_item_count && i < 12; i++) {
            int ry = dy + 34 + i * 22;
            draw_bevel(app, dx + 20, ry, dw - 40, 19, 0, COL_RULER_BG);
            draw_text_ui(app, dx + 28, ry + 5, app->dlg_items[i], COL_BLACK, (dw - 56) / 7);
            add_hit(app, dx + 20, ry, dw - 40, 19, 4, 100 + i);
        }
        draw_bevel(app, dx + 20, dy + dh - 34, 84, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + 44, dy + dh - 27, "Apply", COL_BLACK, 5);
        add_hit(app, dx + 20, dy + dh - 34, 84, 22, 4, 1);
        draw_bevel(app, dx + dw - 96, dy + dh - 34, 76, 22, 0, COL_CHROME);
        draw_text_ui(app, dx + dw - 78, dy + dh - 27, "Cancel", COL_BLACK, 6);
        add_hit(app, dx + dw - 96, dy + dh - 34, 76, 22, 4, 99);
    }
}

void fw_app_apply_fit_zoom(FwApp *app)
{
    const FwPageSetup *s;
    int32_t pw_dp, ph_dp;
    int top_tb_h, cmd_h, draw_h, total_tb_h, left_tb_w, ruler_h, vruler_w;
    int avail_w, avail_h;
    int dpi_x, dpi_y;
    int zw, zh, target;

    if (!app || app->fit_mode == FW_FIT_NONE) return;
    s = &app->doc.setup;
    pw_dp = s->landscape ? s->page_h : s->page_w;
    ph_dp = s->landscape ? s->page_w : s->page_h;
    if (pw_dp < 720) pw_dp = 6120;
    if (ph_dp < 720) ph_dp = 7920;

    if (app->prefs.tabbed_toolbars) {
        int atab = resolve_active_tb_tab(app);
        total_tb_h = (atab < 0) ? 0 : (20 + (atab == FW_TBTAB_FORMAT ? 26 : 28));
    } else {
        top_tb_h = (!app->native_toolbar_active && app->prefs.show_tb_action) ? 28 : 0;
        cmd_h = app->prefs.show_tb_format ? 26 : 0;
        draw_h = app->prefs.show_tb_draw ? 28 : 0;
        total_tb_h = top_tb_h + cmd_h + draw_h;
    }
    left_tb_w = 0;
    ruler_h = app->prefs.ruler_mode > 0 ? 20 : 0;
    vruler_w = app->prefs.ruler_mode == 2 ? 20 : 0;
    avail_w = app->win_w - (left_tb_w + vruler_w) - 14 - 36;
    avail_h = app->win_h - (total_tb_h + ruler_h) - 22 - 12 - 36;
    if (avail_w < 64) avail_w = 64;
    if (avail_h < 64) avail_h = 64;

    dpi_x = fw_eff_dpi_x(app);
    dpi_y = fw_eff_dpi_y(app);
    zw = (int)(((int64_t)avail_w * 72000) / ((int64_t)pw_dp * dpi_x));
    zh = (int)(((int64_t)avail_h * 72000) / ((int64_t)ph_dp * dpi_y));
    target = (app->fit_mode == FW_FIT_WIDTH) ? zw : (zw < zh ? zw : zh);
    if (target < 25) target = 25;
    if (target > 400) target = 400;
    app->zoom_pct = target;
}

static const char *fw_hit_tooltip(int kind, int param)
{
    if (kind == 1) {
        switch (param) {
        case FW_CMD_NEW:               return "New Document";
        case FW_CMD_OPEN:              return "Open Document (File Browser)";
        case FW_CMD_SAVE:              return "Save Document";
        case FW_CMD_PRINT:             return "Print to Printer / Export PDF";
        case FW_CMD_CUT:               return "Cut Selection to Clipboard (Ctrl+X)";
        case FW_CMD_COPY:              return "Copy Selection to Clipboard (Ctrl+C)";
        case FW_CMD_PASTE:             return "Paste from Clipboard (Ctrl+V)";
        case FW_CMD_UNDO:              return "Undo Last Change (Ctrl+Z)";
        case FW_CMD_STYLE_BOLD:        return "Bold Text (Ctrl+B)";
        case FW_CMD_STYLE_ITALIC:      return "Italic Text (Ctrl+I)";
        case FW_CMD_STYLE_UNDER:       return "Underline Text (Ctrl+U)";
        case FW_CMD_ALIGN_LEFT:        return "Align Paragraph Left";
        case FW_CMD_ALIGN_CENTER:      return "Center Paragraph";
        case FW_CMD_ALIGN_RIGHT:       return "Align Paragraph Right";
        case FW_CMD_ALIGN_FULL:        return "Justify Paragraph Full";
        case FW_CMD_FIND:              return "Find & Replace (Ctrl+F)";
        case FW_CMD_SPELLER:           return "Spell Check Document (Red Underline)";
        case FW_CMD_ZOOM_OUT:          return "Zoom Out (-)";
        case FW_CMD_ZOOM_IN:           return "Zoom In (+)";
        case FW_CMD_TOGGLE_LIVE_SPELL: return "Toggle Live Red-Underline Spell Check";
        case FW_CMD_CLIP_MANAGER:      return "Open Clipboard Manager";
        case FW_CMD_AREXX_CONSOLE:     return "Open ARexx Macro Console";
        case FW_CMD_DPI_CYCLE:         return "Cycle Display DPI";
        case FW_CMD_INSERT_PB:         return "Insert Page Break";
        case FW_CMD_INSERT_ILBM:       return "Insert Image / Graphic";
        case FW_CMD_FONT_PICKER:       return "Choose Font";
        default: return NULL;
        }
    }
    if (kind == 2) {
        switch (param) {
        case 1:  return "Paragraph Style";
        case 2:  return "Font Family";
        case 3:  return "Font Size";
        case 10: return "New Tab Stop: Left-Aligned";
        case 11: return "New Tab Stop: Right-Aligned";
        case 12: return "New Tab Stop: Center-Aligned";
        case 13: return "New Tab Stop: Decimal-Aligned";
        default: return NULL;
        }
    }
    if (kind == 3) {
        switch (param) {
        case FW_TOOL_TEXT:   return "Text Cursor Tool";
        case FW_TOOL_SELECT: return "Select / Move Object";
        case FW_TOOL_CROP:   return "Crop Graphic";
        case FW_TOOL_LINE:   return "Draw Line";
        case FW_TOOL_ORTHO:  return "Draw Orthogonal Line";
        case FW_TOOL_BOX:    return "Draw Rectangle";
        case FW_TOOL_OVAL:   return "Draw Oval / Circle";
        default: return NULL;
        }
    }
    return NULL;
}

static void render_hover_tooltip(FwApp *app)
{
    int hx = app->hover_x, hy = app->hover_y, i;
    const char *tip = NULL;
    if (app->dlg_id != FW_DLG_NONE || hx < 0 || hy < 0 || (hy > 140 && hy < app->win_h - 26)) return;
    for (i = app->hit_count - 1; i >= 0; i--) {
        const FwHitBox *h = &app->hits[i];
        if (hx >= h->x && hx < h->x + h->w && hy >= h->y && hy < h->y + h->h) {
            tip = fw_hit_tooltip(h->kind, h->param);
            if (tip) break;
        }
    }
    if (!tip || !tip[0]) return;
    int tw = (int)strlen(tip) * 7 + 12;
    int th = 18;
    int tx = hx + 10;
    int ty = hy + 16;
    if (tx + tw + 4 > app->win_w) tx = app->win_w - tw - 4;
    if (tx < 2) tx = 2;
    if (ty + th + 4 > app->win_h) ty = hy - th - 6;
    if (ty < 2) ty = 2;
    fill_rect(app, tx + 2, ty + 2, tw, th, 0xFF383830U);
    fill_rect(app, tx, ty, tw, th, 0xFFFFFFD8U);
    stroke_rect(app, tx, ty, tw, th, 0xFF3A3A28U);
    draw_text_ui(app, tx + 6, ty + 5, tip, 0xFF181810U, (int)strlen(tip));
}

void fw_render(FwApp *app)
{
    int tabbed = app->prefs.tabbed_toolbars ? 1 : 0;
    int active_tab = tabbed ? resolve_active_tb_tab(app) : -1;
    int tab_h = (tabbed && active_tab >= 0) ? 20 : 0;
    int top_tb_h = (!tabbed && !app->native_toolbar_active && app->prefs.show_tb_action) ? 28 : 0;
    int cmd_y = top_tb_h;
    int cmd_h = (!tabbed && app->prefs.show_tb_format) ? 26 : 0;
    int draw_y = cmd_y + cmd_h;
    int draw_h = (!tabbed && app->prefs.show_tb_draw) ? 28 : 0;
    int ruler_y = tabbed ? ((active_tab < 0) ? 0 : (tab_h + (active_tab == FW_TBTAB_FORMAT ? 26 : 28)))
                         : (draw_y + draw_h);
    int ruler_h = app->prefs.ruler_mode > 0 ? 20 : 0;
    int vruler_w = app->prefs.ruler_mode == 2 ? 20 : 0;
    int status_h = 22;
    int sb_w = 14, sb_h = 12;
    int canvas_x = vruler_w;
    int canvas_y = ruler_y + ruler_h;
    int canvas_w = app->win_w - canvas_x - sb_w;
    int canvas_h = app->win_h - canvas_y - status_h - sb_h;
    const FwPageSetup *s = &app->doc.setup;
    int32_t pw_dp = s->landscape ? s->page_h : s->page_w;
    int32_t ph_dp = s->landscape ? s->page_w : s->page_h;
    int page_w_px, page_h_px, px, py, i;
    int max_sx, max_sy;
    char ptab[16];

    if (!app->fb || app->fb_cap < (size_t)app->win_w * (size_t)app->win_h) {
        free(app->fb);
        app->fb_cap = (size_t)app->win_w * (size_t)app->win_h;
        app->fb = (uint32_t *)malloc(app->fb_cap * sizeof(uint32_t));
        if (!app->fb) return;
    }

    if (app->layout.dirty || app->layout.line_count == 0) {
        fw_layout_compute(&app->layout, &app->doc);
    }
    if (app->cur_page >= app->layout.page_count) app->cur_page = app->layout.page_count - 1;
    if (app->cur_page < 0) app->cur_page = 0;

    app->hit_count = 0;
    if (canvas_w < 64) canvas_w = 64;
    if (canvas_h < 64) canvas_h = 64;
    app->canvas_x = canvas_x;
    app->canvas_y = canvas_y;
    app->canvas_w = canvas_w;
    app->canvas_h = canvas_h;

    if (app->fit_mode != FW_FIT_NONE) fw_app_apply_fit_zoom(app);
    if (app->zoom_pct < 25) app->zoom_pct = 25;
    if (app->zoom_pct > 400) app->zoom_pct = 400;

    page_w_px = fw_dp_to_px_x(app, pw_dp);
    page_h_px = fw_dp_to_px_y(app, ph_dp);
    app->content_total_w = page_w_px + 48;
    app->content_total_h = page_h_px + 48;
    max_sx = app->content_total_w - canvas_w;
    max_sy = app->content_total_h - canvas_h;
    if (max_sx < 0) max_sx = 0;
    if (max_sy < 0) max_sy = 0;
    if (app->scroll_x < 0) app->scroll_x = 0;
    if (app->scroll_x > max_sx) app->scroll_x = max_sx;
    if (app->scroll_y < 0) app->scroll_y = 0;
    if (app->scroll_y > max_sy) app->scroll_y = max_sy;

    px = canvas_x + (page_w_px + 24 < canvas_w ? (canvas_w - page_w_px) / 2 : 18) - app->scroll_x;
    py = canvas_y + (page_h_px + 36 < canvas_h ? (canvas_h - page_h_px) / 2 : 20) - app->scroll_y;
    app->page_scr_x = px;
    app->page_scr_y = py;
    app->page_scr_w = page_w_px;
    app->page_scr_h = page_h_px;

    set_clip(app, 0, 0, app->win_w, app->win_h);
    fill_rect(app, 0, 0, app->win_w, app->win_h, COL_CHROME);

    /* Pasteboard area */
    set_clip(app, canvas_x, canvas_y, canvas_x + canvas_w, canvas_y + canvas_h);
    fill_rect(app, canvas_x, canvas_y, canvas_w, canvas_h, COL_PASTE);

    /* Paper sheet with page tab and section tab */
    fill_rect(app, px + 5, py + 5, page_w_px, page_h_px, 0xFF424852U);
    snprintf(ptab, sizeof(ptab), "%d", (int)(app->cur_page + s->first_page_num));
    draw_bevel(app, px, py - 15, 36, 16, 0, COL_CHROME);
    draw_text_ui(app, px + 14, py - 11, ptab, COL_BLACK, 4);

    fill_rect(app, px, py, page_w_px, page_h_px, COL_WHITE);
    stroke_rect(app, px, py, page_w_px, page_h_px, COL_BLACK);

    /* Optional margin & column guides */
    if (app->prefs.show_guides) {
        int gx = px + fw_dp_to_px_x(app, s->margin_left);
        int gy = py + fw_dp_to_px_y(app, s->margin_top + s->header_h);
        int gw = fw_dp_to_px_x(app, pw_dp - s->margin_left - s->margin_right);
        int gh = fw_dp_to_px_y(app, ph_dp - s->margin_top - s->margin_bottom - s->header_h - s->footer_h);
        stroke_rect(app, gx, gy, gw, gh, COL_GUIDE);
        if (s->columns > 1) {
            int cw = ((pw_dp - s->margin_left - s->margin_right) - s->col_gap * (s->columns - 1)) / s->columns;
            int col;
            for (col = 1; col < s->columns; col++) {
                int cx = px + fw_dp_to_px_x(app, s->margin_left + col * cw + (col - 1) * s->col_gap);
                fill_rect(app, cx, gy, 1, gh, COL_GUIDE);
                cx = px + fw_dp_to_px_x(app, s->margin_left + col * (cw + s->col_gap));
                fill_rect(app, cx, gy, 1, gh, COL_GUIDE);
            }
        }
    }

    /* Render graphics clipped to page */
    set_clip(app, canvas_x > px ? canvas_x : px,
             canvas_y > py ? canvas_y : py,
             (canvas_x + canvas_w) < (px + page_w_px) ? (canvas_x + canvas_w) : (px + page_w_px),
             (canvas_y + canvas_h) < (py + page_h_px) ? (canvas_y + canvas_h) : (py + page_h_px));

    for (i = 0; i < app->doc.gfx_count; i++) {
        const FwGraphic *g = &app->doc.gfx[i];
        int show = 0;
        if (app->doc.active_sec == FW_SEC_LMASTER && g->page_idx == -1) show = 1;
        else if (app->doc.active_sec == FW_SEC_RMASTER && g->page_idx == -2) show = 1;
        else if (app->doc.active_sec == FW_SEC_BODY) {
            if (g->page_idx == app->cur_page) show = 1;
            else if (g->page_idx == -1 && (app->cur_page % 2 == 1)) show = 1;
            else if (g->page_idx == -2 && (app->cur_page % 2 == 0)) show = 1;
        }
        if (show) {
            render_graphic(app, g, px, py);
            if (g->selected || i == app->doc.selected_gfx) {
                int gx = px + fw_dp_to_px_x(app, g->x);
                int gy = py + fw_dp_to_px_y(app, g->y);
                int gw = fw_dp_to_px_x(app, g->w);
                int gh = fw_dp_to_px_y(app, g->h);
                stroke_rect(app, gx - 2, gy - 2, gw + 4, gh + 4, COL_BLUE);
                fill_rect(app, gx - 3, gy - 3, 5, 5, COL_BLUE);
                fill_rect(app, gx + gw - 2, gy - 3, 5, 5, COL_BLUE);
                fill_rect(app, gx - 3, gy + gh - 2, 5, 5, COL_BLUE);
                fill_rect(app, gx + gw - 2, gy + gh - 2, 5, 5, COL_BLUE);
            }
        }
    }

    /* Render live drag shape preview */
    if (app->drag_mode == 2) {
        int rx0 = app->drag_start_x, ry0 = app->drag_start_y;
        int rx1 = app->drag_cur_x, ry1 = app->drag_cur_y;
        if (app->doc.active_tool == FW_TOOL_LINE || app->doc.active_tool == FW_TOOL_ORTHO) {
            draw_line(app, rx0, ry0, rx1, ry1, COL_BLUE, 1);
        } else {
            int lx = rx0 < rx1 ? rx0 : rx1, ly = ry0 < ry1 ? ry0 : ry1;
            stroke_rect(app, lx, ly, abs(rx1 - rx0), abs(ry1 - ry0), COL_BLUE);
        }
    }

    /* Text layers */
    if (app->doc.active_sec == FW_SEC_BODY) {
        render_section_lines(app, (app->cur_page % 2 == 1) ? FW_SEC_LMASTER : FW_SEC_RMASTER, app->cur_page, px, py);
        render_section_lines(app, FW_SEC_HEADER, app->cur_page, px, py);
        render_section_lines(app, FW_SEC_FOOTER, app->cur_page, px, py);
    }
    render_section_lines(app, app->doc.active_sec, app->cur_page, px, py);

    /* Caret */
    if (app->caret_visible && app->dlg_id == FW_DLG_NONE && app->doc.active_tool == FW_TOOL_TEXT) {
        int pg = 0, ln_no = 1;
        int32_t cx_dp = 0, cy_dp = 0, ch_dp = 140;
        if (fw_layout_pos_to_point(&app->layout, &app->doc, app->doc.active_sec,
                                   app->doc.cur_para, app->doc.cur_col,
                                   &pg, &cx_dp, &cy_dp, &ch_dp, &ln_no)) {
            if (app->doc.active_sec != FW_SEC_BODY || pg == app->cur_page) {
                int cx = px + fw_dp_to_px_x(app, cx_dp);
                int cy = py + fw_dp_to_px_y(app, cy_dp);
                int ch = fw_dp_to_px_y(app, ch_dp);
                fill_rect(app, cx, cy, 2, ch > 8 ? ch : 12, COL_BLACK);
            }
        }
    }

    /* Section tab at bottom-left of page */
    set_clip(app, canvas_x, canvas_y, canvas_x + canvas_w, canvas_y + canvas_h);
    draw_bevel(app, px, py + page_h_px - 1, 104, 15, 0, COL_CHROME);
    draw_text_ui(app, px + 6, py + page_h_px + 3, fw_section_name(app->doc.active_sec), COL_BLACK, 12);

    /* Chrome strips (always cleanly drawn over pasteboard edges) */
    set_clip(app, 0, 0, app->win_w, app->win_h);
    if (tabbed) {
        if (active_tab >= 0) {
            if (active_tab == FW_TBTAB_ACTION) render_top_toolbar(app, tab_h);
            else if (active_tab == FW_TBTAB_FORMAT) render_cmd_strip(app, tab_h);
            else if (active_tab == FW_TBTAB_DRAW) render_draw_toolbar(app, tab_h);
            render_toolbar_tabs(app, 0, active_tab);
        }
    } else {
        if (!app->native_toolbar_active && app->prefs.show_tb_action) {
            render_top_toolbar(app, 0);
        }
        if (app->prefs.show_tb_format) {
            render_cmd_strip(app, cmd_y);
        }
        if (app->prefs.show_tb_draw) {
            render_draw_toolbar(app, draw_y);
        }
    }
    if (ruler_h > 0) {
        if (vruler_w > 0) draw_bevel(app, 0, ruler_y, vruler_w, ruler_h, 0, COL_CHROME);
        render_rulers(app, canvas_x, ruler_y, canvas_w, canvas_y, canvas_h + sb_h);
    }

    /* Scrollbars */
    {
        int vsx = canvas_x + canvas_w;
        int track_h = canvas_h - 24;
        int v_den = max_sy > 0 ? max_sy : 1;
        int thumb_h, thumb_y;
        int htrack_w = canvas_w - 24;
        int h_den = max_sx > 0 ? max_sx : 1;
        int thumb_w, thumb_x;

        if (track_h < 18) track_h = 18;
        thumb_h = (track_h * canvas_h) / (app->content_total_h > 1 ? app->content_total_h : 1);
        if (thumb_h < 18) thumb_h = 18;
        if (thumb_h > track_h) thumb_h = track_h;
        thumb_y = canvas_y + (max_sy > 0 ? ((app->scroll_y * (track_h - thumb_h)) / v_den) : 0);
        draw_bevel(app, vsx, canvas_y, sb_w, canvas_h, 1, COL_CHROME_DK);
        draw_bevel(app, vsx + 1, thumb_y, sb_w - 2, thumb_h, 0, COL_CHROME);
        add_hit(app, vsx, canvas_y, sb_w, track_h, 5, 1);
        draw_bevel(app, vsx, canvas_y + canvas_h - 24, sb_w, 12, 0, COL_CHROME);
        draw_text_ui(app, vsx + 4, canvas_y + canvas_h - 22, "^", COL_BLACK, 1);
        add_hit(app, vsx, canvas_y + canvas_h - 24, sb_w, 12, 5, 2);
        draw_bevel(app, vsx, canvas_y + canvas_h - 12, sb_w, 12, 0, COL_CHROME);
        draw_text_ui(app, vsx + 4, canvas_y + canvas_h - 10, "v", COL_BLACK, 1);
        add_hit(app, vsx, canvas_y + canvas_h - 12, sb_w, 12, 5, 3);

        /* Proportional Horizontal scrollbar with < / > buttons */
        if (htrack_w < 18) htrack_w = 18;
        thumb_w = (htrack_w * canvas_w) / (app->content_total_w > 1 ? app->content_total_w : 1);
        if (thumb_w < 18) thumb_w = 18;
        if (thumb_w > htrack_w) thumb_w = htrack_w;
        thumb_x = canvas_x + (max_sx > 0 ? ((app->scroll_x * (htrack_w - thumb_w)) / h_den) : 0);
        draw_bevel(app, canvas_x, canvas_y + canvas_h, canvas_w, sb_h, 1, COL_CHROME_DK);
        draw_bevel(app, thumb_x, canvas_y + canvas_h + 1, thumb_w, sb_h - 2, 0, COL_CHROME);
        add_hit(app, canvas_x, canvas_y + canvas_h, htrack_w, sb_h, 6, 1);
        draw_bevel(app, canvas_x + canvas_w - 24, canvas_y + canvas_h, 12, sb_h, 0, COL_CHROME);
        draw_text_ui(app, canvas_x + canvas_w - 21, canvas_y + canvas_h + 2, "<", COL_BLACK, 1);
        add_hit(app, canvas_x + canvas_w - 24, canvas_y + canvas_h, 12, sb_h, 6, 2);
        draw_bevel(app, canvas_x + canvas_w - 12, canvas_y + canvas_h, 12, sb_h, 0, COL_CHROME);
        draw_text_ui(app, canvas_x + canvas_w - 9, canvas_y + canvas_h + 2, ">", COL_BLACK, 1);
        add_hit(app, canvas_x + canvas_w - 12, canvas_y + canvas_h, 12, sb_h, 6, 3);
        draw_bevel(app, vsx, canvas_y + canvas_h, sb_w, sb_h, 0, COL_CHROME);
    }

    /* Status bar */
    render_status_bar(app, app->win_h - status_h);

    /* Modal requester overlay */
    render_dialog(app);

    /* Hover tooltip popup */
    render_hover_tooltip(app);
    app->dirty_render = 0;
}
