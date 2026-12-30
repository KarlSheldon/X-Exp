#include "font_internal.h"
#include "utility/tagitem.h"

/* Clean-room AmigaOS diskfont.library v47.3 & bullet.library v40.1:
 *  - Shared integer 4x4 supersampled non-zero winding AA rasterizer (up to 512x512)
 *  - Generation-invalidated LRU glyph cache (caches zero-ink glyphs like space)
 *  - Engine 1: Amiga Bitmap fonts (built-in Topaz 8/9 ISO-8859-1, AMBF, native Hunk
 *              DiskFontHeader 0x000003F3/DFH_ID, BDF, PSF2, real NewScaledDiskFont)
 *  - Engine 2: Compugraphic Intellifont (.otag + CGIF v1 / CGI2 v2 Bezier + kern)
 *  - Unified OpenDiskFont / AvailFonts / FixFonts / OutlineFont / CharsetInfo */

ULONG g_font_cache_gen = 1;

/* ==================== Clean-Room Topaz 8x8 Bitmap Font (0x20..0x7E) ==================== */
static const UBYTE g_topaz8[95][8] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x18,0x18,0x18,0x18,0x18,0x00,0x18,0x00}, /* ! */
    {0x6C,0x6C,0x24,0x00,0x00,0x00,0x00,0x00}, /* " */
    {0x24,0x7E,0x24,0x24,0x7E,0x24,0x00,0x00}, /* # */
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, /* $ */
    {0x62,0x64,0x08,0x10,0x26,0x46,0x00,0x00}, /* % */
    {0x38,0x44,0x38,0x52,0x4C,0x36,0x00,0x00}, /* & */
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, /* ' */
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, /* ( */
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, /* ) */
    {0x00,0x24,0x18,0x7E,0x18,0x24,0x00,0x00}, /* * */
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, /* + */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, /* , */
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, /* - */
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, /* . */
    {0x02,0x04,0x08,0x10,0x20,0x40,0x00,0x00}, /* / */
    {0x3C,0x46,0x4A,0x52,0x62,0x3C,0x00,0x00}, /* 0 */
    {0x18,0x38,0x18,0x18,0x18,0x7E,0x00,0x00}, /* 1 */
    {0x3C,0x42,0x04,0x18,0x20,0x7E,0x00,0x00}, /* 2 */
    {0x3C,0x42,0x1C,0x02,0x42,0x3C,0x00,0x00}, /* 3 */
    {0x08,0x18,0x28,0x48,0x7E,0x08,0x00,0x00}, /* 4 */
    {0x7E,0x40,0x7C,0x02,0x42,0x3C,0x00,0x00}, /* 5 */
    {0x1C,0x20,0x7C,0x42,0x42,0x3C,0x00,0x00}, /* 6 */
    {0x7E,0x02,0x04,0x08,0x10,0x10,0x00,0x00}, /* 7 */
    {0x3C,0x42,0x3C,0x42,0x42,0x3C,0x00,0x00}, /* 8 */
    {0x3C,0x42,0x3E,0x02,0x04,0x38,0x00,0x00}, /* 9 */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, /* : */
    {0x00,0x18,0x18,0x00,0x18,0x18,0x30,0x00}, /* ; */
    {0x06,0x18,0x60,0x60,0x18,0x06,0x00,0x00}, /* < */
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, /* = */
    {0x60,0x18,0x06,0x06,0x18,0x60,0x00,0x00}, /* > */
    {0x3C,0x42,0x04,0x18,0x00,0x18,0x00,0x00}, /* ? */
    {0x3C,0x42,0x5E,0x56,0x40,0x3C,0x00,0x00}, /* @ */
    {0x18,0x24,0x42,0x7E,0x42,0x42,0x00,0x00}, /* A */
    {0x7C,0x42,0x7C,0x42,0x42,0x7C,0x00,0x00}, /* B */
    {0x3C,0x42,0x40,0x40,0x42,0x3C,0x00,0x00}, /* C */
    {0x78,0x44,0x42,0x42,0x44,0x78,0x00,0x00}, /* D */
    {0x7E,0x40,0x7C,0x40,0x40,0x7E,0x00,0x00}, /* E */
    {0x7E,0x40,0x7C,0x40,0x40,0x40,0x00,0x00}, /* F */
    {0x3C,0x42,0x40,0x4E,0x42,0x3A,0x00,0x00}, /* G */
    {0x42,0x42,0x7E,0x42,0x42,0x42,0x00,0x00}, /* H */
    {0x3C,0x18,0x18,0x18,0x18,0x3C,0x00,0x00}, /* I */
    {0x1E,0x04,0x04,0x04,0x44,0x38,0x00,0x00}, /* J */
    {0x44,0x48,0x70,0x48,0x44,0x42,0x00,0x00}, /* K */
    {0x40,0x40,0x40,0x40,0x40,0x7E,0x00,0x00}, /* L */
    {0x42,0x66,0x5A,0x42,0x42,0x42,0x00,0x00}, /* M */
    {0x42,0x62,0x52,0x4A,0x46,0x42,0x00,0x00}, /* N */
    {0x3C,0x42,0x42,0x42,0x42,0x3C,0x00,0x00}, /* O */
    {0x7C,0x42,0x42,0x7C,0x40,0x40,0x00,0x00}, /* P */
    {0x3C,0x42,0x42,0x4A,0x44,0x3A,0x00,0x00}, /* Q */
    {0x7C,0x42,0x42,0x7C,0x48,0x44,0x00,0x00}, /* R */
    {0x3C,0x40,0x3C,0x02,0x42,0x3C,0x00,0x00}, /* S */
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x00,0x00}, /* T */
    {0x42,0x42,0x42,0x42,0x42,0x3C,0x00,0x00}, /* U */
    {0x42,0x42,0x42,0x24,0x24,0x18,0x00,0x00}, /* V */
    {0x42,0x42,0x42,0x5A,0x66,0x42,0x00,0x00}, /* W */
    {0x42,0x24,0x18,0x18,0x24,0x42,0x00,0x00}, /* X */
    {0x42,0x24,0x18,0x18,0x18,0x18,0x00,0x00}, /* Y */
    {0x7E,0x04,0x08,0x10,0x20,0x7E,0x00,0x00}, /* Z */
    {0x38,0x20,0x20,0x20,0x20,0x20,0x38,0x00}, /* [ */
    {0x40,0x20,0x10,0x08,0x04,0x02,0x00,0x00}, /* \ */
    {0x1C,0x04,0x04,0x04,0x04,0x04,0x1C,0x00}, /* ] */
    {0x18,0x24,0x42,0x00,0x00,0x00,0x00,0x00}, /* ^ */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00}, /* _ */
    {0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}, /* ` */
    {0x00,0x00,0x3C,0x02,0x3E,0x42,0x3E,0x00}, /* a */
    {0x40,0x40,0x7C,0x42,0x42,0x42,0x7C,0x00}, /* b */
    {0x00,0x00,0x3C,0x40,0x40,0x40,0x3C,0x00}, /* c */
    {0x02,0x02,0x3E,0x42,0x42,0x42,0x3E,0x00}, /* d */
    {0x00,0x00,0x3C,0x42,0x7E,0x40,0x3C,0x00}, /* e */
    {0x1C,0x20,0x78,0x20,0x20,0x20,0x20,0x00}, /* f */
    {0x00,0x00,0x3E,0x42,0x3E,0x02,0x3C,0x00}, /* g */
    {0x40,0x40,0x7C,0x42,0x42,0x42,0x42,0x00}, /* h */
    {0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}, /* i */
    {0x06,0x00,0x0E,0x06,0x06,0x46,0x3C,0x00}, /* j */
    {0x40,0x40,0x44,0x48,0x70,0x48,0x44,0x00}, /* k */
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, /* l */
    {0x00,0x00,0x76,0x49,0x49,0x49,0x49,0x00}, /* m */
    {0x00,0x00,0x7C,0x42,0x42,0x42,0x42,0x00}, /* n */
    {0x00,0x00,0x3C,0x42,0x42,0x42,0x3C,0x00}, /* o */
    {0x00,0x00,0x7C,0x42,0x42,0x7C,0x40,0x40}, /* p */
    {0x00,0x00,0x3E,0x42,0x42,0x3E,0x02,0x02}, /* q */
    {0x00,0x00,0x5C,0x62,0x40,0x40,0x40,0x00}, /* r */
    {0x00,0x00,0x3E,0x40,0x3C,0x02,0x7C,0x00}, /* s */
    {0x20,0x20,0x78,0x20,0x20,0x24,0x18,0x00}, /* t */
    {0x00,0x00,0x42,0x42,0x42,0x42,0x3E,0x00}, /* u */
    {0x00,0x00,0x42,0x42,0x24,0x24,0x18,0x00}, /* v */
    {0x00,0x00,0x49,0x49,0x49,0x5A,0x24,0x00}, /* w */
    {0x00,0x00,0x42,0x24,0x18,0x24,0x42,0x00}, /* x */
    {0x00,0x00,0x42,0x42,0x3E,0x02,0x3C,0x00}, /* y */
    {0x00,0x00,0x7E,0x04,0x18,0x20,0x7E,0x00}, /* z */
    {0x0C,0x18,0x18,0x30,0x18,0x18,0x0C,0x00}, /* { */
    {0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, /* | */
    {0x30,0x18,0x18,0x0C,0x18,0x18,0x30,0x00}, /* } */
    {0x00,0x00,0x32,0x4C,0x00,0x00,0x00,0x00}, /* ~ */
};

/* Clean-room ISO-8859-1 symbol table (0xA1..0xBF + 0xD7, 0xDF, 0xF7) */
static const struct { UBYTE cp; UBYTE rows[8]; } g_topaz_l1[] = {
    { 0xA1, {0x18,0x00,0x18,0x18,0x18,0x18,0x18,0x00} }, /* ¡ */
    { 0xA2, {0x18,0x3C,0x58,0x58,0x58,0x3C,0x18,0x00} }, /* ¢ */
    { 0xA3, {0x1C,0x22,0x20,0x78,0x20,0x42,0x7C,0x00} }, /* £ */
    { 0xA4, {0x00,0x42,0x3C,0x24,0x3C,0x42,0x00,0x00} }, /* ¤ */
    { 0xA5, {0x42,0x24,0x18,0x7E,0x18,0x7E,0x18,0x00} }, /* ¥ */
    { 0xA6, {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00} }, /* ¦ */
    { 0xA7, {0x1C,0x22,0x38,0x44,0x38,0x44,0x38,0x00} }, /* § */
    { 0xA8, {0x24,0x24,0x00,0x00,0x00,0x00,0x00,0x00} }, /* ¨ */
    { 0xA9, {0x3C,0x42,0x99,0xA1,0xA1,0x99,0x42,0x3C} }, /* © */
    { 0xAA, {0x38,0x08,0x38,0x48,0x3C,0x00,0x7E,0x00} }, /* ª */
    { 0xAB, {0x00,0x12,0x24,0x48,0x24,0x12,0x00,0x00} }, /* « */
    { 0xAC, {0x00,0x00,0x00,0x7E,0x02,0x02,0x00,0x00} }, /* ¬ */
    { 0xAE, {0x3C,0x42,0xB9,0xA5,0xB9,0xA5,0x42,0x3C} }, /* ® */
    { 0xAF, {0x7E,0x00,0x00,0x00,0x00,0x00,0x00,0x00} }, /* ¯ */
    { 0xB0, {0x1C,0x24,0x1C,0x00,0x00,0x00,0x00,0x00} }, /* ° */
    { 0xB1, {0x18,0x18,0x7E,0x18,0x18,0x00,0x7E,0x00} }, /* ± */
    { 0xB2, {0x38,0x08,0x10,0x20,0x3C,0x00,0x00,0x00} }, /* ² */
    { 0xB3, {0x38,0x08,0x18,0x08,0x38,0x00,0x00,0x00} }, /* ³ */
    { 0xB4, {0x0C,0x18,0x00,0x00,0x00,0x00,0x00,0x00} }, /* ´ */
    { 0xB5, {0x00,0x00,0x44,0x44,0x44,0x78,0x40,0x40} }, /* µ */
    { 0xB6, {0x3E,0x54,0x54,0x34,0x14,0x14,0x14,0x00} }, /* ¶ */
    { 0xB7, {0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00} }, /* · */
    { 0xB8, {0x00,0x00,0x00,0x00,0x00,0x10,0x08,0x30} }, /* ¸ */
    { 0xB9, {0x18,0x38,0x18,0x18,0x3C,0x00,0x00,0x00} }, /* ¹ */
    { 0xBA, {0x18,0x24,0x24,0x18,0x00,0x3C,0x00,0x00} }, /* º */
    { 0xBB, {0x00,0x48,0x24,0x12,0x24,0x48,0x00,0x00} }, /* » */
    { 0xBC, {0x40,0x42,0x44,0x08,0x16,0x2E,0x02,0x00} }, /* ¼ */
    { 0xBD, {0x40,0x42,0x44,0x0C,0x12,0x24,0x0E,0x00} }, /* ½ */
    { 0xBE, {0x60,0x22,0x64,0x08,0x16,0x2E,0x02,0x00} }, /* ¾ */
    { 0xBF, {0x18,0x00,0x18,0x30,0x40,0x42,0x3C,0x00} }, /* ¿ */
    { 0xD7, {0x00,0x42,0x24,0x18,0x24,0x42,0x00,0x00} }, /* × */
    { 0xDF, {0x38,0x44,0x48,0x44,0x44,0x48,0x40,0x00} }, /* ß */
    { 0xF7, {0x18,0x00,0x00,0x7E,0x00,0x00,0x18,0x00} }, /* ÷ */
};

/* Base letter + accent overlay for ISO-8859-1 0xC0..0xFF (0=none,1=grave,2=acute,3=circ,4=tilde,5=uml,6=ring,7=cedilla,8=slash) */
static UBYTE topaz_get_row(ULONG cp, int row) {
    if (row < 0 || row >= 8) return 0;
    if (cp >= 32 && cp <= 126) return g_topaz8[cp - 32][row];
    if (cp == 0xA0 || cp == 0xAD || cp < 32) return 0;
    for (int i = 0; i < (int)(sizeof(g_topaz_l1) / sizeof(g_topaz_l1[0])); i++) {
        if (g_topaz_l1[i].cp == cp) return g_topaz_l1[i].rows[row];
    }
    if (cp == 0xC6) { /* Æ */
        static const UBYTE r[8] = {0x3E,0x48,0x48,0x7E,0x48,0x48,0x4E,0x00};
        return r[row];
    }
    if (cp == 0xE6) { /* æ */
        static const UBYTE r[8] = {0x00,0x00,0x3C,0x0A,0x3E,0x48,0x36,0x00};
        return r[row];
    }
    if (cp >= 0xC0 && cp <= 0xFF) {
        static const struct { UBYTE base; UBYTE acc; } map[64] = {
            {'A',1},{'A',2},{'A',3},{'A',4},{'A',5},{'A',6},{'A',0},{'C',7},
            {'E',1},{'E',2},{'E',3},{'E',5},{'I',1},{'I',2},{'I',3},{'I',5},
            {'D',8},{'N',4},{'O',1},{'O',2},{'O',3},{'O',4},{'O',5},{'x',0},
            {'O',8},{'U',1},{'U',2},{'U',3},{'U',5},{'Y',2},{'P',0},{'s',0},
            {'a',1},{'a',2},{'a',3},{'a',4},{'a',5},{'a',6},{'a',0},{'c',7},
            {'e',1},{'e',2},{'e',3},{'e',5},{'i',1},{'i',2},{'i',3},{'i',5},
            {'o',8},{'n',4},{'o',1},{'o',2},{'o',3},{'o',4},{'o',5},{'/',0},
            {'o',8},{'u',1},{'u',2},{'u',3},{'u',5},{'y',2},{'p',0},{'y',5}
        };
        UBYTE base = map[cp - 0xC0].base;
        UBYTE acc = map[cp - 0xC0].acc;
        UBYTE bits = 0;
        if (base >= 32 && base <= 126) {
            if (base >= 'A' && base <= 'Z' && acc >= 1 && acc <= 6) {
                /* Shift uppercase down by 1 row to make room for diacritic */
                bits = (row >= 2) ? g_topaz8[base - 32][row - 2] : 0;
            } else {
                bits = g_topaz8[base - 32][row];
            }
        }
        if (acc == 1 && row == 0) bits |= 0x30;
        else if (acc == 1 && row == 1) bits |= 0x18;
        else if (acc == 2 && row == 0) bits |= 0x0C;
        else if (acc == 2 && row == 1) bits |= 0x18;
        else if (acc == 3 && row == 0) bits |= 0x18;
        else if (acc == 3 && row == 1) bits |= 0x24;
        else if (acc == 4 && row == 0) bits |= 0x2C;
        else if (acc == 4 && row == 1) bits |= 0x64;
        else if (acc == 5 && row == 0) bits |= 0x24;
        else if (acc == 6 && row == 0) bits |= 0x18;
        else if (acc == 6 && row == 1) bits |= 0x18;
        else if (acc == 7 && row == 7) bits |= 0x18;
        else if (acc == 8 && row == 3) bits |= 0x7E;
        return bits;
    }
    return 0;
}

/* ==================== Shared AA Scanline Rasterizer (24.8 fixed-point) ==================== */
void aa_init(aa_canvas_t *cv) {
    wb_memset(cv, 0, sizeof(*cv));
}
void aa_reset(aa_canvas_t *cv) {
    cv->count = 0; cv->has_start = 0;
}
void aa_free(aa_canvas_t *cv) {
    if (cv->edges) wb_free(cv->edges);
    wb_memset(cv, 0, sizeof(*cv));
}
static void aa_push_edge(aa_canvas_t *cv, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    if (y0 == y1) return; /* horizontal edges don't affect winding scanlines */
    if (cv->count >= cv->cap) {
        int ncap = cv->cap ? cv->cap * 2 : 128;
        aa_edge_t *ne = (aa_edge_t *)wb_malloc((size_t)ncap * sizeof(aa_edge_t));
        if (!ne) return;
        if (cv->edges && cv->count > 0) wb_memcpy(ne, cv->edges, (size_t)cv->count * sizeof(aa_edge_t));
        if (cv->edges) wb_free(cv->edges);
        cv->edges = ne; cv->cap = ncap;
    }
    cv->edges[cv->count].x0 = x0;
    cv->edges[cv->count].y0 = y0;
    cv->edges[cv->count].x1 = x1;
    cv->edges[cv->count].y1 = y1;
    cv->count++;
}
void aa_moveto(aa_canvas_t *cv, int32_t x, int32_t y) {
    if (cv->has_start) aa_close(cv);
    cv->cur_x = cv->start_x = x;
    cv->cur_y = cv->start_y = y;
    cv->has_start = 1;
}
void aa_lineto(aa_canvas_t *cv, int32_t x, int32_t y) {
    if (!cv->has_start) { aa_moveto(cv, x, y); return; }
    aa_push_edge(cv, cv->cur_x, cv->cur_y, x, y);
    cv->cur_x = x; cv->cur_y = y;
}
void aa_close(aa_canvas_t *cv) {
    if (!cv->has_start) return;
    if (cv->cur_x != cv->start_x || cv->cur_y != cv->start_y) {
        aa_push_edge(cv, cv->cur_x, cv->cur_y, cv->start_x, cv->start_y);
    }
    cv->has_start = 0;
}
void aa_quadto(aa_canvas_t *cv, int32_t cx, int32_t cy, int32_t ex, int32_t ey, int depth) {
    int32_t x0 = cv->cur_x, y0 = cv->cur_y;
    int32_t mx = (x0 + 2 * cx + ex) >> 2;
    int32_t my = (y0 + 2 * cy + ey) >> 2;
    int32_t lx = (x0 + ex) >> 1;
    int32_t ly = (y0 + ey) >> 1;
    int32_t dx = mx - lx; if (dx < 0) dx = -dx;
    int32_t dy = my - ly; if (dy < 0) dy = -dy;
    if (depth >= 5 || (dx + dy) <= 64) { /* <= 0.25 px tolerance */
        aa_lineto(cv, ex, ey);
        return;
    }
    int32_t x01 = (x0 + cx) >> 1, y01 = (y0 + cy) >> 1;
    int32_t x12 = (cx + ex) >> 1, y12 = (cy + ey) >> 1;
    int32_t x012 = (x01 + x12) >> 1, y012 = (y01 + y12) >> 1;
    aa_quadto(cv, x01, y01, x012, y012, depth + 1);
    aa_quadto(cv, x12, y12, ex, ey, depth + 1);
}
void aa_cubicto(aa_canvas_t *cv, int32_t c1x, int32_t c1y, int32_t c2x, int32_t c2y, int32_t ex, int32_t ey, int depth) {
    int32_t x0 = cv->cur_x, y0 = cv->cur_y;
    /* Chord deviation flatness metric */
    int32_t ux = 3 * c1x - 2 * x0 - ex; if (ux < 0) ux = -ux;
    int32_t uy = 3 * c1y - 2 * y0 - ey; if (uy < 0) uy = -uy;
    int32_t vx = 3 * c2x - x0 - 2 * ex; if (vx < 0) vx = -vx;
    int32_t vy = 3 * c2y - y0 - 2 * ey; if (vy < 0) vy = -vy;
    int32_t mx = (ux > vx) ? ux : vx;
    int32_t my = (uy > vy) ? uy : vy;
    if (depth >= 6 || (mx + my) <= 192) {
        aa_lineto(cv, ex, ey);
        return;
    }
    int32_t x01 = (x0 + c1x) >> 1, y01 = (y0 + c1y) >> 1;
    int32_t x12 = (c1x + c2x) >> 1, y12 = (c1y + c2y) >> 1;
    int32_t x23 = (c2x + ex) >> 1, y23 = (c2y + ey) >> 1;
    int32_t x012 = (x01 + x12) >> 1, y012 = (y01 + y12) >> 1;
    int32_t x123 = (x12 + x23) >> 1, y123 = (y12 + y23) >> 1;
    int32_t x0123 = (x012 + x123) >> 1, y0123 = (y012 + y123) >> 1;
    aa_cubicto(cv, x01, y01, x012, y012, x0123, y0123, depth + 1);
    aa_cubicto(cv, x123, y123, x23, y23, ex, ey, depth + 1);
}

typedef struct { int32_t x; int dir; } xing_t;

BOOL aa_rasterize_ex(const aa_canvas_t *cv, int32_t advance_px, UWORD px_hint, UBYTE style, wb_glyph_t *out) {
    int smear = 0;
    if (style & FSF_BOLD) {
        smear = (px_hint >= 24) ? (int)(px_hint / 14) : 1;
        if (smear < 1) smear = 1;
        if (smear > 4) smear = 4;
    }
    out->left = 0; out->top = 0; out->width = 0; out->height = 0;
    out->advance_x = (WORD)(advance_px + smear);
    if (out->alpha) { wb_free(out->alpha); out->alpha = NULL; }
    if (!cv || cv->count == 0) return TRUE;

    int32_t minx = 0x7FFFFFFF, maxx = -0x7FFFFFFF;
    int32_t miny = 0x7FFFFFFF, maxy = -0x7FFFFFFF;
    for (int i = 0; i < cv->count; i++) {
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
    int px0 = (minx >> 8) - 1;
    int py0 = (miny >> 8) - 1;
    int px1 = ((maxx + 255) >> 8) + 1 + smear;
    int py1 = ((maxy + 255) >> 8) + 1;
    int w = px1 - px0;
    int h = py1 - py0;
    if (w <= 0 || h <= 0 || w > 512 || h > 512) return TRUE;

    UBYTE *alpha = (UBYTE *)wb_zalloc((size_t)w * (size_t)h);
    if (!alpha) return FALSE;

    int16_t cov_stk[256];
    int16_t *cov = (w <= 256) ? cov_stk : (int16_t *)wb_malloc((size_t)w * sizeof(int16_t));
    if (!cov) { wb_free(alpha); return FALSE; }

    /* 4x4 subpixel scanline fill using non-zero winding rule */
    static const int sub_y[4] = {32, 96, 160, 224};
    xing_t xings[256];

    for (int row = 0; row < h; row++) {
        int base_y = (py0 + row) << 8;
        wb_memset(cov, 0, (size_t)w * sizeof(int16_t));
        for (int sy = 0; sy < 4; sy++) {
            int32_t y = base_y + sub_y[sy];
            int nx = 0;
            for (int i = 0; i < cv->count && nx < 256; i++) {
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
                int32_t dy = y1 - y0;
                int32_t ix = x0 + (int32_t)(((int64_t)(x1 - x0) * (int64_t)(y - y0)) / (int64_t)dy);
                xings[nx].x = ix;
                xings[nx].dir = dir;
                nx++;
            }
            for (int a = 1; a < nx; a++) {
                xing_t k = xings[a];
                int b = a - 1;
                while (b >= 0 && xings[b].x > k.x) { xings[b + 1] = xings[b]; b--; }
                xings[b + 1] = k;
            }
            int wind = 0;
            for (int a = 0; a + 1 < nx; a++) {
                wind += xings[a].dir;
                if (wind != 0) {
                    int32_t sx0 = (xings[a].x - (px0 << 8) + 32) >> 6;
                    int32_t sx1 = (xings[a + 1].x - (px0 << 8) + 32) >> 6;
                    if (sx0 < 0) sx0 = 0;
                    if (sx1 > w * 4) sx1 = w * 4;
                    for (int32_t sx = sx0; sx < sx1; sx++) {
                        cov[sx >> 2] += 16; /* 16 subpixels * 16 = 256 -> clamp 255 */
                    }
                }
            }
        }
        UBYTE *dst = alpha + (size_t)row * (size_t)w;
        for (int col = 0; col < w; col++) {
            int v = cov[col];
            if (v > 255) v = 255;
            dst[col] = (UBYTE)v;
        }
        if (smear > 0) {
            for (int col = w - 1; col >= 1; col--) {
                UBYTE mx = dst[col];
                for (int s = 1; s <= smear && col - s >= 0; s++) {
                    if (dst[col - s] > mx) mx = dst[col - s];
                }
                dst[col] = mx;
            }
        }
    }
    if (cov != cov_stk) wb_free(cov);

    out->left = (WORD)px0;
    out->top = (WORD)(-py0); /* y upward from baseline */
    out->width = (UWORD)w;
    out->height = (UWORD)h;
    out->alpha = alpha;
    return TRUE;
}

BOOL aa_rasterize(const aa_canvas_t *cv, int32_t advance_px, UBYTE style, wb_glyph_t *out) {
    return aa_rasterize_ex(cv, advance_px, 16, style, out);
}

/* ==================== Shared LRU Glyph Cache ==================== */
const wb_glyph_t *gc_find(glyph_cache_t *gc, ULONG cp, UWORD px, UBYTE style) {
    if (!gc) return NULL;
    if (gc->gen != g_font_cache_gen) { gc_clear(gc); return NULL; }
    for (int i = 0; i < GLYPH_CACHE_SZ; i++) {
        if (gc->slots[i].valid && gc->slots[i].codepoint == cp &&
            gc->slots[i].px_size == px && gc->slots[i].style == style) {
            gc->slots[i].stamp = ++gc->tick;
            return &gc->slots[i];
        }
    }
    return NULL;
}
wb_glyph_t *gc_alloc(glyph_cache_t *gc, ULONG cp, UWORD px, UBYTE style) {
    if (gc->gen != g_font_cache_gen) gc_clear(gc);
    int best = 0;
    ULONG min_s = 0xFFFFFFFFU;
    for (int i = 0; i < GLYPH_CACHE_SZ; i++) {
        if (!gc->slots[i].valid) { best = i; break; }
        if (gc->slots[i].stamp < min_s) { min_s = gc->slots[i].stamp; best = i; }
    }
    if (gc->slots[best].alpha) wb_free(gc->slots[best].alpha);
    wb_memset(&gc->slots[best], 0, sizeof(wb_glyph_t));
    gc->slots[best].codepoint = cp;
    gc->slots[best].px_size = px;
    gc->slots[best].style = style;
    gc->slots[best].valid = 1;
    gc->slots[best].stamp = ++gc->tick;
    return &gc->slots[best];
}
void gc_clear(glyph_cache_t *gc) {
    if (!gc) return;
    for (int i = 0; i < GLYPH_CACHE_SZ; i++) {
        if (gc->slots[i].alpha) wb_free(gc->slots[i].alpha);
    }
    wb_memset(gc, 0, sizeof(*gc));
    gc->gen = g_font_cache_gen;
}
void font_clear_cache_all(void) {
    g_font_cache_gen++;
}

/* ==================== .otag Parser (Intellifont / TrueType / OpenType / WOFF) ==================== */
BOOL otag_parse_ex(const UBYTE *buf, ULONG len, char *out_engine, size_t eng_sz,
                   char *out_family, size_t fam_sz, char *out_file, size_t file_sz,
                   ULONG *out_yfactor, ULONG *out_space_w, BOOL *out_is_fixed) {
    if (!buf || len < 16) return FALSE;
    if (wb_be32(buf) != OTAG_ID) return FALSE;
    if (out_engine && eng_sz) out_engine[0] = 0;
    if (out_family && fam_sz) out_family[0] = 0;
    if (out_file && file_sz)  out_file[0] = 0;
    if (out_yfactor) *out_yfactor = 0;
    if (out_space_w) *out_space_w = 0;
    if (out_is_fixed) *out_is_fixed = FALSE;
    for (ULONG pos = 8; pos + 8 <= len; pos += 8) {
        ULONG tag = wb_be32(buf + pos);
        ULONG val = wb_be32(buf + pos + 4);
        if (tag == TAG_DONE) break;
        if (tag == (OT_Engine | OT_Indirect) && val < len && out_engine && eng_sz) {
            wb_strncpy(out_engine, (const char *)(buf + val), eng_sz - 1);
            out_engine[eng_sz - 1] = 0;
        } else if (tag == (OT_Family | OT_Indirect) && val < len && out_family && fam_sz) {
            wb_strncpy(out_family, (const char *)(buf + val), fam_sz - 1);
            out_family[fam_sz - 1] = 0;
        } else if (tag == (OT_FileIdent | OT_Indirect) && val < len && out_file && file_sz) {
            wb_strncpy(out_file, (const char *)(buf + val), file_sz - 1);
            out_file[file_sz - 1] = 0;
        } else if (tag == OT_YSizeFactor && out_yfactor) {
            *out_yfactor = val;
        } else if (tag == OT_SpaceWidth && out_space_w) {
            *out_space_w = val;
        } else if (tag == OT_IsFixed && out_is_fixed) {
            *out_is_fixed = (val != 0);
        }
    }
    return TRUE;
}
BOOL otag_parse(const UBYTE *buf, ULONG len, char *out_engine, size_t eng_sz,
                char *out_family, size_t fam_sz, char *out_file, size_t file_sz) {
    return otag_parse_ex(buf, len, out_engine, eng_sz, out_family, fam_sz, out_file, file_sz, NULL, NULL, NULL);
}

/* ==================== Engine 1: Amiga Bitmap Fonts (Topaz / AMBF / Hunk / BDF / PSF2) ==================== */
typedef struct bmp_font_data {
    UBYTE *raw_file;
    ULONG  raw_len;
    const UBYTE *char_data;
    ULONG  data_len;
    const UBYTE *char_loc;
    ULONG  loc_count;
    const UBYTE *char_space;
    ULONG  space_count;
    const UBYTE *char_kern;
    ULONG  kern_count;
    BOOL   builtin;
    BOOL   is_psf;
    UWORD  src_ysize;
    UWORD  src_xsize;
    UWORD  src_baseline;
    UWORD  psf_charsize;
    ULONG  psf_len;
    UWORD  scale_num;
    UWORD  scale_den;
    glyph_cache_t cache;
} bmp_font_data_t;

static void bmp_close(APTR ed) {
    bmp_font_data_t *d = (bmp_font_data_t *)ed;
    if (!d) return;
    gc_clear(&d->cache);
    if (d->raw_file) wb_free(d->raw_file);
    wb_free(d);
}

static int bmp_sample_src(const bmp_font_data_t *d, const struct TextFont *tf, ULONG cp, int row, int col, int bit_off, int src_w, int src_h) {
    if (row < 0 || row >= src_h || col < 0 || col >= src_w) return 0;
    if (d->builtin) {
        int sr = (src_h == 9) ? (row < 8 ? row : 7) : (row * 8 / (src_h ? src_h : 1));
        int sc = (src_w > 0) ? (col * 8 / src_w) : col;
        if (sr >= 0 && sr < 8 && sc >= 0 && sc < 8) {
            return (topaz_get_row(cp, sr) & (0x80 >> sc)) != 0;
        }
        return 0;
    }
    if (d->is_psf && d->char_data) {
        ULONG gidx = (cp < d->psf_len) ? cp : ' ';
        ULONG mod = (ULONG)((src_w + 7) >> 3);
        ULONG off = gidx * (ULONG)d->psf_charsize + (ULONG)row * mod + (ULONG)(col >> 3);
        if (off < d->data_len) return (d->char_data[off] & (0x80 >> (col & 7))) != 0;
        return 0;
    }
    if (d->char_data) {
        int bx = bit_off + col;
        if (bx < 0) return 0;
        ULONG byte_off = (ULONG)row * (ULONG)tf->tf_Modulo + (ULONG)(bx >> 3);
        if (byte_off < d->data_len) return (d->char_data[byte_off] & (0x80 >> (bx & 7))) != 0;
    }
    return 0;
}

static const wb_glyph_t *bmp_render_glyph(struct TextFont *tf, ULONG cp, UBYTE style) {
    bmp_font_data_t *d = (bmp_font_data_t *)tf->tf_EngineData;
    if (!d) return NULL;
    const wb_glyph_t *hit = gc_find(&d->cache, cp, tf->tf_YSize, style);
    if (hit) return hit;

    wb_glyph_t *g = gc_alloc(&d->cache, cp, tf->tf_YSize, style);
    ULONG orig_cp = cp;
    if (cp < tf->tf_LoChar || cp > tf->tf_HiChar) cp = ' ';
    int idx = (int)cp - (int)tf->tf_LoChar;

    int src_h = d->src_ysize ? d->src_ysize : (tf->tf_YSize ? tf->tf_YSize : 8);
    int src_w = d->src_xsize ? d->src_xsize : (tf->tf_XSize ? tf->tf_XSize : 8);
    int bit_off = idx * src_w;
    int adv_src = src_w;
    int kern_src = 0;
    if (!d->builtin && !d->is_psf && d->char_loc && (ULONG)idx < d->loc_count) {
        bit_off = wb_be16(d->char_loc + idx * 4);
        src_w = wb_be16(d->char_loc + idx * 4 + 2);
        adv_src = src_w;
    }
    if (!d->builtin && !d->is_psf && d->char_space && (ULONG)idx < d->space_count)
        adv_src = wb_bes16(d->char_space + idx * 2);
    if (!d->builtin && !d->is_psf && d->char_kern && (ULONG)idx < d->kern_count)
        kern_src = wb_bes16(d->char_kern + idx * 2);
    if (src_w < 0 || src_w > 128) src_w = d->src_xsize ? d->src_xsize : 8;
    if (adv_src <= 0) adv_src = src_w ? src_w : 6;

    int snum = d->scale_num ? d->scale_num : tf->tf_YSize;
    int sden = d->scale_den ? d->scale_den : src_h;
    if (sden <= 0) sden = 1;
    int ext_mul = (style & FSF_EXTENDED) ? 5 : 4;
    int dst_h = tf->tf_YSize ? tf->tf_YSize : src_h;
    int gw = (src_w * snum * ext_mul + (sden * 2)) / (sden * 4);
    int adv = (adv_src * snum * ext_mul + (sden * 2)) / (sden * 4);
    int kern = (kern_src * snum * ext_mul) / (sden * 4);
    if (gw < 0) gw = 0;
    if (gw > 192) gw = 192;
    if (adv <= 0) adv = (gw > 0) ? gw : ((dst_h + 1) / 2);

    int smear = 0;
    if (style & FSF_BOLD) {
        smear = tf->tf_BoldSmear ? (int)tf->tf_BoldSmear : 1;
        if (smear > 4) smear = 4;
        adv += smear;
    }
    int shear_pad = (style & FSF_ITALIC) ? (dst_h / 4 + 1) : 0;
    int ow = gw + smear + shear_pad;
    if (ow < 1) ow = 1;
    UBYTE *alpha = (UBYTE *)wb_zalloc((size_t)ow * (size_t)dst_h);
    if (!alpha) return g;

    if (gw > 0 && orig_cp != ' ' && orig_cp != 0xA0) {
        for (int row = 0; row < dst_h; row++) {
            int shear = (style & FSF_ITALIC) ? ((dst_h - 1 - row) / 4) : 0;
            for (int col = 0; col < gw; col++) {
                int cov = 0;
                if (snum < sden) {
                    /* 2x2 area box filter when downscaling */
                    int r0 = (row * src_h) / dst_h;
                    int r1 = ((row * 2 + 1) * src_h) / (dst_h * 2);
                    int c0 = (col * src_w) / gw;
                    int c1 = ((col * 2 + 1) * src_w) / (gw * 2);
                    int hits = 0;
                    hits += bmp_sample_src(d, tf, cp, r0, c0, bit_off, src_w, src_h);
                    hits += bmp_sample_src(d, tf, cp, r0, c1, bit_off, src_w, src_h);
                    hits += bmp_sample_src(d, tf, cp, r1, c0, bit_off, src_w, src_h);
                    hits += bmp_sample_src(d, tf, cp, r1, c1, bit_off, src_w, src_h);
                    cov = (hits * 255) / 4;
                } else {
                    int sr = (row * src_h) / dst_h;
                    int sc = (col * src_w) / gw;
                    cov = bmp_sample_src(d, tf, cp, sr, sc, bit_off, src_w, src_h) ? 255 : 0;
                }
                if (cov > 0) {
                    for (int s = 0; s <= smear; s++) {
                        int tx = col + shear + s;
                        if (tx >= 0 && tx < ow && (UBYTE)cov > alpha[row * ow + tx]) {
                            alpha[row * ow + tx] = (UBYTE)cov;
                        }
                    }
                }
            }
        }
    }
    g->left = (WORD)kern;
    g->top = (WORD)tf->tf_Baseline;
    g->width = (UWORD)ow;
    g->height = (UWORD)dst_h;
    g->advance_x = (WORD)adv;
    g->alpha = alpha;
    return g;
}

struct TextFont *font_builtin_topaz(UWORD ysize) {
    struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
    bmp_font_data_t *d = (bmp_font_data_t *)wb_zalloc(sizeof(bmp_font_data_t));
    if (!tf || !d) { wb_free(tf); wb_free(d); return NULL; }
    UWORD sz = (ysize >= 12) ? ysize : ((ysize == 9) ? 9 : 8);
    d->builtin = TRUE;
    d->src_ysize = (sz == 9) ? 9 : 8;
    d->src_xsize = 8;
    d->src_baseline = (sz == 9) ? 7 : 6;
    d->scale_num = sz;
    d->scale_den = d->src_ysize;
    d->cache.gen = g_font_cache_gen;
    tf->tf_YSize = sz;
    tf->tf_XSize = (sz >= 12) ? (UWORD)((sz * 8 + 4) / 8) : 8;
    tf->tf_Baseline = (UWORD)(sz >= 12 ? (sz * 6 / 8) : d->src_baseline);
    tf->tf_BoldSmear = 1;
    tf->tf_LoChar = 32;
    tf->tf_HiChar = 255;
    tf->tf_Flags = FPF_ROMFONT | FPF_DESIGNED;
    tf->tf_FontKind = FONTKIND_BITMAP;
    tf->tf_NumGlyphs = 224;
    wb_strcpy(tf->tf_FontName, "topaz.font");
    tf->tf_Message.mn_Node.ln_Name = tf->tf_FontName;
    wb_strcpy(tf->tf_FamilyName, "topaz");
    wb_strcpy(tf->tf_StyleName, "Regular");
    if (d->src_ysize == 8 || d->src_ysize == 9) {
        static BOOL g_topaz_ndk_init = FALSE;
        static UBYTE g_topaz8_cd[8 * 224];
        static UBYTE g_topaz9_cd[9 * 224];
        static UBYTE g_topaz_loc[224 * 4];
        if (!g_topaz_ndk_init) {
            for (int i = 0; i < 224; i++) {
                ULONG cp = (ULONG)(32 + i);
                for (int r = 0; r < 8; r++) g_topaz8_cd[r * 224 + i] = topaz_get_row(cp, r);
                for (int r = 0; r < 9; r++) g_topaz9_cd[r * 224 + i] = (r < 8) ? topaz_get_row(cp, r) : 0;
                ULONG bit_off = (ULONG)(i * 8);
                g_topaz_loc[i * 4 + 0] = (UBYTE)(bit_off >> 8);
                g_topaz_loc[i * 4 + 1] = (UBYTE)(bit_off & 0xFFU);
                g_topaz_loc[i * 4 + 2] = 0;
                g_topaz_loc[i * 4 + 3] = 8;
            }
            g_topaz_ndk_init = TRUE;
        }
        tf->tf_CharData = (d->src_ysize == 9) ? (APTR)g_topaz9_cd : (APTR)g_topaz8_cd;
        tf->tf_Modulo = 224;
        tf->tf_CharLoc = (APTR)g_topaz_loc;
        tf->tf_CharSpace = NULL;
        tf->tf_CharKern = NULL;
    }
    tf->tf_EngineData = d;
    tf->tf_EngineClose = bmp_close;
    tf->tf_RenderGlyph = bmp_render_glyph;
    wb_font_reg_native(tf);
    return tf;
}

/* Native AmigaOS Hunk DiskFontHeader (0x000003F3) bitmap font loader */
static struct TextFont *load_hunk_diskfont(const UBYTE *buf, ULONG len, const char *name, UWORD req_ysize, UBYTE style) {
    if (len < 64 || wb_be32(buf) != 0x000003F3U) return NULL;
    ULONG p = 4;
    /* Skip resident library names */
    while (p + 4 <= len) {
        ULONG nl = wb_be32(buf + p); p += 4;
        if (nl == 0) break;
        p += nl * 4U;
        if (p > len) return NULL;
    }
    if (p + 12 > len) return NULL;
    ULONG table_sz = wb_be32(buf + p); p += 4;
    (void)wb_be32(buf + p); p += 4; /* first hunk */
    (void)wb_be32(buf + p); p += 4; /* last hunk */
    if (table_sz == 0 || table_sz > 64 || p + table_sz * 4U > len) return NULL;
    ULONG hunk0_cap = (wb_be32(buf + p) & 0x3FFFFFFFU) * 4U;
    p += table_sz * 4U;
    if (hunk0_cap < 112 || hunk0_cap > 4U * 1024U * 1024U) return NULL;

    UBYTE *hunk = NULL;
    ULONG hunk_sz = 0;
    BOOL got_hunk0 = FALSE;
    while (p + 4 <= len) {
        ULONG htype = wb_be32(buf + p) & 0x3FFFFFFFU; p += 4;
        if (htype == 0x000003E9U || htype == 0x000003EAU) { /* HUNK_CODE / HUNK_DATA */
            if (p + 4 > len) break;
            ULONG nlongs = wb_be32(buf + p); p += 4;
            ULONG nbytes = nlongs * 4U;
            if (p + nbytes > len) break;
            if (!got_hunk0) {
                ULONG alloc_sz = (nbytes > hunk0_cap) ? nbytes : hunk0_cap;
                hunk = (UBYTE *)wb_zalloc(alloc_sz);
                if (!hunk) return NULL;
                wb_memcpy(hunk, buf + p, nbytes);
                hunk_sz = alloc_sz;
                got_hunk0 = TRUE;
            }
            p += nbytes;
        } else if (htype == 0x000003EBU) { /* HUNK_BSS */
            if (p + 4 > len) break;
            p += 4;
        } else if (htype == 0x000003ECU) { /* HUNK_RELOC32 */
            while (p + 4 <= len) {
                ULONG nrel = wb_be32(buf + p); p += 4;
                if (nrel == 0) break;
                if (p + 4 + nrel * 4U > len) { p = len; break; }
                p += 4 + nrel * 4U; /* hunk-0 relative offsets already match base 0 */
            }
        } else if (htype == 0x000003F0U) { /* HUNK_SYMBOL */
            while (p + 4 <= len) {
                ULONG sl = wb_be32(buf + p) & 0x00FFFFFFU; p += 4;
                if (sl == 0) break;
                p += sl * 4U + 4U;
            }
        } else if (htype == 0x000003F1U) { /* HUNK_DEBUG */
            if (p + 4 > len) break;
            ULONG dl = wb_be32(buf + p); p += 4 + dl * 4U;
        } else if (htype == 0x000003F2U) { /* HUNK_END */
            if (got_hunk0) break;
        } else {
            break;
        }
    }
    if (!hunk || hunk_sz < 110) { if (hunk) wb_free(hunk); return NULL; }

    /* Locate DFH_ID (0x0F80) inside hunk header (standard offset is 18) */
    ULONG dfh_id_off = 0;
    for (ULONG off = 14; off <= 64 && off + 92 <= hunk_sz; off += 2) {
        if (wb_be16(hunk + off) == DFH_ID) { dfh_id_off = off; break; }
    }
    if (!dfh_id_off) { wb_free(hunk); return NULL; }

    ULONG tf_off = dfh_id_off + 40U;
    if (tf_off + 52U > hunk_sz) { wb_free(hunk); return NULL; }
    const UBYTE *t = hunk + tf_off;
    UWORD ysize = wb_be16(t + 20);
    UBYTE fstyle = t[22];
    UBYTE fflags = t[23];
    UWORD xsize = wb_be16(t + 24);
    UWORD baseline = wb_be16(t + 26);
    UWORD smear = wb_be16(t + 28);
    UBYTE lo = t[32];
    UBYTE hi = t[33];
    ULONG cd_off = wb_be32(t + 34);
    UWORD modulo = wb_be16(t + 38);
    ULONG cl_off = wb_be32(t + 40);
    ULONG cs_off = wb_be32(t + 44);
    ULONG ck_off = wb_be32(t + 48);
    if (!ysize || hi < lo || cd_off >= hunk_sz) { wb_free(hunk); return NULL; }

    struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
    bmp_font_data_t *d = (bmp_font_data_t *)wb_zalloc(sizeof(bmp_font_data_t));
    if (!tf || !d) { wb_free(tf); wb_free(d); wb_free(hunk); return NULL; }
    ULONG nchars = (ULONG)(hi - lo + 1);
    d->raw_file = hunk;
    d->raw_len = hunk_sz;
    d->char_data = hunk + cd_off;
    d->data_len = hunk_sz - cd_off;
    if (cl_off && cl_off + nchars * 4U <= hunk_sz) { d->char_loc = hunk + cl_off; d->loc_count = nchars; }
    if (cs_off && cs_off + nchars * 2U <= hunk_sz) { d->char_space = hunk + cs_off; d->space_count = nchars; }
    if (ck_off && ck_off + nchars * 2U <= hunk_sz) { d->char_kern = hunk + ck_off; d->kern_count = nchars; }
    d->src_ysize = ysize;
    d->src_xsize = xsize ? xsize : 8;
    d->src_baseline = baseline ? baseline : (UWORD)(ysize * 3 / 4);
    d->scale_num = (req_ysize && req_ysize != ysize) ? req_ysize : ysize;
    d->scale_den = ysize;
    d->cache.gen = g_font_cache_gen;

    tf->tf_YSize = d->scale_num;
    tf->tf_XSize = (UWORD)((d->src_xsize * d->scale_num + ysize / 2) / ysize);
    tf->tf_Baseline = (UWORD)((d->src_baseline * d->scale_num + ysize / 2) / ysize);
    tf->tf_BoldSmear = smear ? smear : 1;
    tf->tf_Modulo = modulo;
    tf->tf_LoChar = lo;
    tf->tf_HiChar = hi;
    tf->tf_Flags = (UBYTE)(fflags | FPF_DISKFONT | ((d->scale_num == ysize) ? FPF_DESIGNED : 0));
    tf->tf_Style = (UBYTE)(fstyle | style);
    tf->tf_FontKind = FONTKIND_BITMAP;
    tf->tf_NumGlyphs = (UWORD)nchars;
    const char *dfh_nm = (const char *)(hunk + dfh_id_off + 8U);
    wb_strncpy(tf->tf_FontName, name ? name : dfh_nm, sizeof(tf->tf_FontName) - 1);
    tf->tf_Message.mn_Node.ln_Name = tf->tf_FontName;
    wb_strncpy(tf->tf_FamilyName, dfh_nm, sizeof(tf->tf_FamilyName) - 1);
    wb_strcpy(tf->tf_StyleName, "Regular");
    tf->tf_CharData  = (APTR)d->char_data;
    tf->tf_CharLoc   = (APTR)d->char_loc;
    tf->tf_CharSpace = (APTR)d->char_space;
    tf->tf_CharKern  = (APTR)d->char_kern;
    tf->tf_EngineData = d;
    tf->tf_EngineClose = bmp_close;
    tf->tf_RenderGlyph = bmp_render_glyph;
    wb_font_reg_native(tf);
    return tf;
}

/* Load clean-room binary Amiga bitmap font file ("AMBF" OR native AmigaOS Hunk DiskFontHeader) */
struct TextFont *font_load_amiga_bitmap(const char *path, const char *name, UWORD req_ysize, UBYTE style) {
    UBYTE *buf = NULL; ULONG len = 0;
    if (!path || wb_file_read_all(path, &buf, &len) != 0 || len < 32) {
        if (buf) wb_free(buf);
        return font_builtin_topaz(req_ysize);
    }
    if (wb_be32(buf) == 0x000003F3U) {
        struct TextFont *htf = load_hunk_diskfont(buf, len, name, req_ysize, style);
        wb_free(buf);
        return htf ? htf : font_builtin_topaz(req_ysize);
    }
    if (wb_memcmp(buf, "AMBF", 4) != 0) {
        wb_free(buf);
        return font_builtin_topaz(req_ysize);
    }
    struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
    bmp_font_data_t *d = (bmp_font_data_t *)wb_zalloc(sizeof(bmp_font_data_t));
    if (!tf || !d) { wb_free(tf); wb_free(d); wb_free(buf); return NULL; }
    UWORD ysize = wb_be16(buf + 4);
    UWORD xsize = wb_be16(buf + 6);
    UWORD baseline = wb_be16(buf + 8);
    UBYTE lo = buf[10];
    UBYTE hi = buf[11];
    UWORD modulo = wb_be16(buf + 12);
    UBYTE flags = (UBYTE)wb_be16(buf + 14);
    ULONG cd_off = wb_be32(buf + 16);
    ULONG cl_off = wb_be32(buf + 20);
    ULONG cs_off = wb_be32(buf + 24);
    ULONG ck_off = wb_be32(buf + 28);
    if (!ysize || hi < lo || cd_off >= len) {
        wb_free(tf); wb_free(d); wb_free(buf);
        return font_builtin_topaz(req_ysize);
    }
    ULONG nchars = (ULONG)(hi - lo + 1);
    d->raw_file = buf;
    d->raw_len = len;
    d->char_data = buf + cd_off;
    d->data_len = len - cd_off;
    if (cl_off && cl_off + nchars * 4U <= len) { d->char_loc = buf + cl_off; d->loc_count = nchars; }
    if (cs_off && cs_off + nchars * 2U <= len) { d->char_space = buf + cs_off; d->space_count = nchars; }
    if (ck_off && ck_off + nchars * 2U <= len) { d->char_kern = buf + ck_off; d->kern_count = nchars; }
    d->src_ysize = ysize;
    d->src_xsize = xsize ? xsize : 8;
    d->src_baseline = baseline ? baseline : (UWORD)(ysize * 3 / 4);
    d->scale_num = (req_ysize && req_ysize != ysize) ? req_ysize : ysize;
    d->scale_den = ysize;
    d->cache.gen = g_font_cache_gen;

    tf->tf_YSize = d->scale_num;
    tf->tf_XSize = (UWORD)((d->src_xsize * d->scale_num + ysize / 2) / ysize);
    tf->tf_Baseline = (UWORD)((d->src_baseline * d->scale_num + ysize / 2) / ysize);
    tf->tf_BoldSmear = 1;
    tf->tf_LoChar = lo;
    tf->tf_HiChar = hi;
    tf->tf_Modulo = modulo;
    tf->tf_Flags = (UBYTE)(flags | FPF_DISKFONT | ((d->scale_num == ysize) ? FPF_DESIGNED : 0));
    tf->tf_Style = style;
    tf->tf_FontKind = FONTKIND_BITMAP;
    tf->tf_NumGlyphs = (UWORD)nchars;
    wb_strncpy(tf->tf_FontName, name ? name : "bitmap.font", sizeof(tf->tf_FontName) - 1);
    tf->tf_Message.mn_Node.ln_Name = tf->tf_FontName;
    wb_strncpy(tf->tf_FamilyName, tf->tf_FontName, sizeof(tf->tf_FamilyName) - 1);
    wb_strcpy(tf->tf_StyleName, "Regular");
    tf->tf_CharData  = (APTR)d->char_data;
    tf->tf_CharLoc   = (APTR)d->char_loc;
    tf->tf_CharSpace = (APTR)d->char_space;
    tf->tf_CharKern  = (APTR)d->char_kern;
    tf->tf_EngineData = d;
    tf->tf_EngineClose = bmp_close;
    tf->tf_RenderGlyph = bmp_render_glyph;
    wb_font_reg_native(tf);
    return tf;
}

/* ==================== BDF & PSF2 Bitmap Font Loader ==================== */
static int hex_nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

struct TextFont *font_open_bdf_psf(const char *path, UWORD req_ysize, UBYTE style) {
    UBYTE *buf = NULL; ULONG len = 0;
    if (!path || wb_file_read_all(path, &buf, &len) != 0 || len < 16) {
        if (buf) wb_free(buf);
        return NULL;
    }
    const char *base = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == ':' || *p == '\\') base = p + 1;

    /* PSF2: 0x72 0xB5 0x4A 0x86 (little-endian fields) */
    if (len >= 32 && buf[0] == 0x72 && buf[1] == 0xB5 && buf[2] == 0x4A && buf[3] == 0x86) {
        ULONG hdr_sz = wb_le32(buf + 8);
        ULONG nglyph = wb_le32(buf + 16);
        ULONG csz = wb_le32(buf + 20);
        ULONG gh = wb_le32(buf + 24);
        ULONG gw = wb_le32(buf + 28);
        if (!gh || !gw || !csz || hdr_sz >= len || nglyph == 0 || gh > 64 || gw > 64) {
            wb_free(buf); return NULL;
        }
        struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
        bmp_font_data_t *d = (bmp_font_data_t *)wb_zalloc(sizeof(bmp_font_data_t));
        if (!tf || !d) { wb_free(tf); wb_free(d); wb_free(buf); return NULL; }
        d->raw_file = buf;
        d->raw_len = len;
        d->char_data = buf + hdr_sz;
        d->data_len = len - hdr_sz;
        d->is_psf = TRUE;
        d->psf_charsize = (UWORD)csz;
        d->psf_len = nglyph;
        d->src_ysize = (UWORD)gh;
        d->src_xsize = (UWORD)gw;
        d->src_baseline = (UWORD)(gh * 3 / 4);
        d->scale_num = req_ysize ? req_ysize : (UWORD)gh;
        d->scale_den = (UWORD)gh;
        d->cache.gen = g_font_cache_gen;
        tf->tf_YSize = d->scale_num;
        tf->tf_XSize = (UWORD)((gw * d->scale_num + gh / 2) / gh);
        tf->tf_Baseline = (UWORD)((d->src_baseline * d->scale_num + gh / 2) / gh);
        tf->tf_BoldSmear = 1;
        tf->tf_LoChar = 0;
        tf->tf_HiChar = (UBYTE)(nglyph > 255 ? 255 : nglyph - 1);
        tf->tf_Modulo = (UWORD)((gw + 7) >> 3);
        tf->tf_Flags = FPF_DISKFONT | ((d->scale_num == gh) ? FPF_DESIGNED : 0);
        tf->tf_Style = style;
        tf->tf_FontKind = FONTKIND_BDF_PSF;
        tf->tf_NumGlyphs = (UWORD)(nglyph > 65535 ? 65535 : nglyph);
        wb_strncpy(tf->tf_FontName, base, sizeof(tf->tf_FontName) - 1);
        tf->tf_Message.mn_Node.ln_Name = tf->tf_FontName;
        wb_strncpy(tf->tf_FamilyName, base, sizeof(tf->tf_FamilyName) - 1);
        wb_strcpy(tf->tf_StyleName, "PSF2");
        tf->tf_EngineData = d;
        tf->tf_EngineClose = bmp_close;
        tf->tf_RenderGlyph = bmp_render_glyph;
    wb_font_reg_native(tf);
        return tf;
    }

    /* BDF: "STARTFONT " text format (packed into internal AMBF-style buffer for CP 32..255) */
    if (wb_memcmp(buf, "STARTFONT ", 10) != 0) { wb_free(buf); return NULL; }
    int fbw = 8, fbh = 12, fbx = 0, fby = -2;
    const char *txt = (const char *)buf;
    const char *bb = wb_strstr(txt, "FONTBOUNDINGBOX ");
    if (bb) {
        const char *q = bb + 16;
        fbw = wb_atoi(q); while (*q && *q != ' ') q++; while (*q == ' ') q++;
        fbh = wb_atoi(q); while (*q && *q != ' ') q++; while (*q == ' ') q++;
        fbx = wb_atoi(q); while (*q && *q != ' ') q++; while (*q == ' ') q++;
        fby = wb_atoi(q);
    }
    if (fbw < 2) fbw = 8;
    if (fbw > 48) fbw = 48;
    if (fbh < 4) fbh = 12;
    if (fbh > 48) fbh = 48;
    const int lo = 32, hi = 255, nchars = hi - lo + 1;
    int modulo = ((nchars * fbw) + 15) / 16 * 2;
    ULONG cd_sz = (ULONG)modulo * (ULONG)fbh;
    ULONG cl_sz = (ULONG)nchars * 4U;
    ULONG cs_sz = (ULONG)nchars * 2U;
    UBYTE *pack = (UBYTE *)wb_zalloc(cd_sz + cl_sz + cs_sz);
    if (!pack) { wb_free(buf); return NULL; }
    UBYTE *cdata = pack;
    UBYTE *cloc = pack + cd_sz;
    UBYTE *cspace = cloc + cl_sz;
    for (int i = 0; i < nchars; i++) {
        wb_wbe16(cloc + i * 4, (UWORD)(i * fbw));
        wb_wbe16(cloc + i * 4 + 2, (UWORD)fbw);
        wb_wbe16(cspace + i * 2, (UWORD)fbw);
    }

    int cur_cp = -1, dw = fbw, bw = fbw, bh = fbh, bx = fbx, by = fby;
    BOOL in_bm = FALSE;
    int bm_row = 0;
    ULONG pos = 0;
    while (pos < len) {
        ULONG ls = pos;
        while (pos < len && buf[pos] != '\n' && buf[pos] != '\r') pos++;
        ULONG ll = pos - ls;
        while (pos < len && (buf[pos] == '\n' || buf[pos] == '\r')) pos++;
        if (ll == 0) continue;
        char line[128];
        if (ll >= sizeof(line)) ll = sizeof(line) - 1;
        wb_memcpy(line, buf + ls, ll); line[ll] = 0;
        if (wb_strncmp(line, "ENDCHAR", 7) == 0) { in_bm = FALSE; cur_cp = -1; continue; }
        if (in_bm) {
            if (cur_cp >= lo && cur_cp <= hi && bm_row < bh) {
                int idx = cur_cp - lo;
                int baseline_row = fbh + fby;
                int dst_r = baseline_row - (by + bh) + bm_row;
                if (dst_r >= 0 && dst_r < fbh) {
                    int bit_x = idx * fbw;
                    for (int hx = 0; line[hx] && line[hx + 1] && hx / 2 < 8; hx += 2) {
                        int hi_n = hex_nib(line[hx]), lo_n = hex_nib(line[hx + 1]);
                        if (hi_n < 0 || lo_n < 0) break;
                        UBYTE bytev = (UBYTE)((hi_n << 4) | lo_n);
                        for (int b = 0; b < 8; b++) {
                            int sc = (hx / 2) * 8 + b;
                            if (sc >= bw) break;
                            int dc = bx + sc - fbx;
                            if ((bytev & (0x80 >> b)) && dc >= 0 && dc < fbw) {
                                int tx = bit_x + dc;
                                cdata[dst_r * modulo + (tx >> 3)] |= (UBYTE)(0x80 >> (tx & 7));
                            }
                        }
                    }
                }
            }
            bm_row++;
            continue;
        }
        if (wb_strncmp(line, "ENCODING ", 9) == 0) { cur_cp = wb_atoi(line + 9); }
        else if (wb_strncmp(line, "DWIDTH ", 7) == 0) { dw = wb_atoi(line + 7); }
        else if (wb_strncmp(line, "BBX ", 4) == 0) {
            const char *q = line + 4;
            bw = wb_atoi(q); while (*q && *q != ' ') q++; while (*q == ' ') q++;
            bh = wb_atoi(q); while (*q && *q != ' ') q++; while (*q == ' ') q++;
            bx = wb_atoi(q); while (*q && *q != ' ') q++; while (*q == ' ') q++;
            by = wb_atoi(q);
        } else if (wb_strncmp(line, "BITMAP", 6) == 0) {
            in_bm = TRUE; bm_row = 0;
            if (cur_cp >= lo && cur_cp <= hi && dw > 0) {
                wb_wbe16(cspace + (cur_cp - lo) * 2, (UWORD)dw);
            }
        }
    }
    wb_free(buf);

    struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
    bmp_font_data_t *d = (bmp_font_data_t *)wb_zalloc(sizeof(bmp_font_data_t));
    if (!tf || !d) { wb_free(tf); wb_free(d); wb_free(pack); return NULL; }
    d->raw_file = pack;
    d->raw_len = cd_sz + cl_sz + cs_sz;
    d->char_data = cdata;
    d->data_len = cd_sz;
    d->char_loc = cloc;
    d->loc_count = (ULONG)nchars;
    d->char_space = cspace;
    d->space_count = (ULONG)nchars;
    d->src_ysize = (UWORD)fbh;
    d->src_xsize = (UWORD)fbw;
    d->src_baseline = (UWORD)((fbh + fby > 0) ? (fbh + fby) : (fbh * 3 / 4));
    d->scale_num = req_ysize ? req_ysize : (UWORD)fbh;
    d->scale_den = (UWORD)fbh;
    d->cache.gen = g_font_cache_gen;
    tf->tf_YSize = d->scale_num;
    tf->tf_XSize = (UWORD)((fbw * d->scale_num + fbh / 2) / fbh);
    tf->tf_Baseline = (UWORD)((d->src_baseline * d->scale_num + fbh / 2) / fbh);
    tf->tf_BoldSmear = 1;
    tf->tf_LoChar = (UBYTE)lo;
    tf->tf_HiChar = (UBYTE)hi;
    tf->tf_Modulo = (UWORD)modulo;
    tf->tf_Flags = FPF_DISKFONT | ((d->scale_num == fbh) ? FPF_DESIGNED : 0);
    tf->tf_Style = style;
    tf->tf_FontKind = FONTKIND_BDF_PSF;
    tf->tf_NumGlyphs = (UWORD)nchars;
    wb_strncpy(tf->tf_FontName, base, sizeof(tf->tf_FontName) - 1);
    tf->tf_Message.mn_Node.ln_Name = tf->tf_FontName;
    wb_strncpy(tf->tf_FamilyName, base, sizeof(tf->tf_FamilyName) - 1);
    wb_strcpy(tf->tf_StyleName, "BDF");
    tf->tf_EngineData = d;
    tf->tf_EngineClose = bmp_close;
    tf->tf_RenderGlyph = bmp_render_glyph;
    wb_font_reg_native(tf);
    return tf;
}

struct TextFont *NewScaledDiskFont(struct TextFont *src, struct TextAttr *dstAttr) {
    if (!src || !dstAttr) return NULL;
    UWORD dst_y = dstAttr->ta_YSize ? dstAttr->ta_YSize : src->tf_YSize;
    if (src->tf_FontKind == FONTKIND_BITMAP || src->tf_FontKind == FONTKIND_BDF_PSF) {
        bmp_font_data_t *sd = (bmp_font_data_t *)src->tf_EngineData;
        if (!sd) return font_builtin_topaz(dst_y);
        struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
        bmp_font_data_t *d = (bmp_font_data_t *)wb_zalloc(sizeof(bmp_font_data_t));
        if (!tf || !d) { wb_free(tf); wb_free(d); return NULL; }
        wb_memcpy(tf, src, sizeof(struct TextFont));
        wb_memset(&tf->tf_Message, 0, sizeof(tf->tf_Message));
        wb_memcpy(d, sd, sizeof(bmp_font_data_t));
        wb_memset(&d->cache, 0, sizeof(d->cache));
        d->cache.gen = g_font_cache_gen;
        if (sd->raw_file && sd->raw_len > 0) {
            d->raw_file = (UBYTE *)wb_malloc(sd->raw_len);
            if (!d->raw_file) { wb_free(tf); wb_free(d); return NULL; }
            wb_memcpy(d->raw_file, sd->raw_file, sd->raw_len);
            if (sd->char_data)  d->char_data  = d->raw_file + (size_t)(sd->char_data  - sd->raw_file);
            if (sd->char_loc)   d->char_loc   = d->raw_file + (size_t)(sd->char_loc   - sd->raw_file);
            if (sd->char_space) d->char_space = d->raw_file + (size_t)(sd->char_space - sd->raw_file);
            if (sd->char_kern)  d->char_kern  = d->raw_file + (size_t)(sd->char_kern  - sd->raw_file);
        }
        UWORD den = sd->src_ysize ? sd->src_ysize : (src->tf_YSize ? src->tf_YSize : 8);
        d->scale_num = dst_y;
        d->scale_den = den;
        tf->tf_YSize = dst_y;
        tf->tf_XSize = (UWORD)((sd->src_xsize * dst_y + den / 2) / den);
        tf->tf_Baseline = (UWORD)((sd->src_baseline * dst_y + den / 2) / den);
        tf->tf_Style = dstAttr->ta_Style ? dstAttr->ta_Style : src->tf_Style;
        tf->tf_Flags = (UBYTE)((src->tf_Flags & ~FPF_DESIGNED) | FPF_DISKFONT);
        tf->tf_EngineData = d;
        tf->tf_EngineClose = bmp_close;
        tf->tf_RenderGlyph = bmp_render_glyph;
    wb_font_reg_native(tf);
        return tf;
    }
    struct TextAttr ta = *dstAttr;
    if (!ta.ta_Name || !ta.ta_Name[0]) ta.ta_Name = src->tf_FontName;
    return OpenDiskFont(&ta);
}

/* ==================== Engine 2: Compugraphic Intellifont (CGIF v1 / CGI2 v2) ==================== */
typedef struct cgif_data {
    UBYTE *raw;
    ULONG  len;
    UWORD  upem;
    WORD   ascender, descender;
    UWORD  nglyphs;
    UWORD  hdr_sz;
    ULONG  kern_off;
    UWORD  nkern;
    UWORD  flags;
    glyph_cache_t cache;
    char   family[48];
} cgif_data_t;

static void cgif_close(APTR ed) {
    cgif_data_t *d = (cgif_data_t *)ed;
    if (!d) return;
    gc_clear(&d->cache);
    if (d->raw) wb_free(d->raw);
    wb_free(d);
}

static WORD cgif_kern_pair(struct TextFont *tf, ULONG lcp, ULONG rcp) {
    cgif_data_t *d = (cgif_data_t *)tf->tf_EngineData;
    if (!d || !d->kern_off || d->nkern == 0 || !d->upem) return 0;
    ULONG key = ((lcp & 0xFFFFU) << 16) | (rcp & 0xFFFFU);
    int lo = 0, hi = (int)d->nkern - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        ULONG off = d->kern_off + (ULONG)mid * 6U;
        if (off + 6U > d->len) break;
        ULONG ek = wb_be32(d->raw + off);
        if (ek == key) {
            int32_t kv = wb_bes16(d->raw + off + 4);
            return (WORD)((kv * (int32_t)tf->tf_YSize) / (int32_t)d->upem);
        }
        if (ek < key) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

static const UBYTE *cgif_find_glyph(const cgif_data_t *d, ULONG cp) {
    if (!d || !d->raw || d->nglyphs == 0) return NULL;
    ULONG tbl = d->hdr_sz;
    /* Binary search (table sorted by codepoint); linear fallback if unsorted */
    int lo = 0, hi = (int)d->nglyphs - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        ULONG off = tbl + (ULONG)mid * 12U;
        if (off + 12U > d->len) break;
        UWORD ec = wb_be16(d->raw + off);
        if (ec == (UWORD)cp) return d->raw + off;
        if (ec < (UWORD)cp) lo = mid + 1; else hi = mid - 1;
    }
    for (UWORD i = 0; i < d->nglyphs && tbl + (ULONG)(i + 1) * 12U <= d->len; i++) {
        const UBYTE *e = d->raw + tbl + (ULONG)i * 12U;
        if (wb_be16(e) == (UWORD)cp) return e;
    }
    return NULL;
}

static BOOL cgif_build_canvas(cgif_data_t *d, ULONG cp, int px, UBYTE style, aa_canvas_t *cv, int32_t *out_adv) {
    *out_adv = px / 2;
    if (!d || !d->raw || d->len < d->hdr_sz) return FALSE;
    const UBYTE *found = cgif_find_glyph(d, cp);
    if (!found) { *out_adv = px * 2 / 5; return TRUE; }
    int32_t adv = wb_bes16(found + 2);
    UWORD ncmds = wb_be16(found + 4);
    ULONG off = wb_be32(found + 8);
    int32_t xmul = (style & FSF_EXTENDED) ? 5 : 4;
    *out_adv = (adv * px * xmul + d->upem * 2) / (d->upem * 4);
    int32_t shear = (style & FSF_ITALIC) ? 56 : 0; /* ~0.22 slant in 8-bit */
    for (UWORD i = 0; i < ncmds && off < d->len; i++) {
        UBYTE op = d->raw[off++];
        if (op == 0) break;
        if (op == 1 && off + 4 <= d->len) {
            int32_t gx = wb_bes16(d->raw + off);
            int32_t gy = wb_bes16(d->raw + off + 2);
            off += 4;
            int32_t sx = ((gx * 256 * xmul) / 4) * px / d->upem + (gy * shear * px) / d->upem;
            int32_t sy = -(gy * 256 * px) / d->upem;
            aa_moveto(cv, sx, sy);
        } else if (op == 2 && off + 4 <= d->len) {
            int32_t gx = wb_bes16(d->raw + off);
            int32_t gy = wb_bes16(d->raw + off + 2);
            off += 4;
            int32_t sx = ((gx * 256 * xmul) / 4) * px / d->upem + (gy * shear * px) / d->upem;
            int32_t sy = -(gy * 256 * px) / d->upem;
            aa_lineto(cv, sx, sy);
        } else if (op == 3 && off + 8 <= d->len) {
            int32_t cx = wb_bes16(d->raw + off), cy = wb_bes16(d->raw + off + 2);
            int32_t ex = wb_bes16(d->raw + off + 4), ey = wb_bes16(d->raw + off + 6);
            off += 8;
            aa_quadto(cv, ((cx * 256 * xmul) / 4) * px / d->upem + (cy * shear * px) / d->upem, -(cy * 256 * px) / d->upem,
                          ((ex * 256 * xmul) / 4) * px / d->upem + (ey * shear * px) / d->upem, -(ey * 256 * px) / d->upem, 0);
        } else if (op == 4) {
            aa_close(cv);
        } else {
            break;
        }
    }
    aa_close(cv);
    return TRUE;
}

static const wb_glyph_t *cgif_render_glyph(struct TextFont *tf, ULONG cp, UBYTE style) {
    cgif_data_t *d = (cgif_data_t *)tf->tf_EngineData;
    if (!d) return NULL;
    const wb_glyph_t *hit = gc_find(&d->cache, cp, tf->tf_YSize, style);
    if (hit) return hit;
    wb_glyph_t *g = gc_alloc(&d->cache, cp, tf->tf_YSize, style);
    aa_canvas_t cv; aa_init(&cv);
    int32_t adv = tf->tf_YSize / 2;
    cgif_build_canvas(d, cp, tf->tf_YSize, style, &cv, &adv);
    aa_rasterize_ex(&cv, adv, tf->tf_YSize, style, g);
    aa_free(&cv);
    return g;
}

static void resolve_font_ref(const char *path, char *out, size_t out_sz);

struct TextFont *font_open_intellifont(const char *otag_path, const char *type_path, UWORD px_size, UBYTE style) {
    char fam[48] = "CGTimes", eng[32] = "bullet", ref[128] = "";
    BOOL is_fixed = FALSE;
    if (otag_path && otag_path[0]) {
        UBYTE *ob = NULL; ULONG ol = 0;
        char res_otag[256];
        resolve_font_ref(otag_path, res_otag, sizeof(res_otag));
        if (wb_file_read_all(res_otag, &ob, &ol) == 0) {
            otag_parse_ex(ob, ol, eng, sizeof(eng), fam, sizeof(fam), ref, sizeof(ref), NULL, NULL, &is_fixed);
            wb_free(ob);
        }
    }
    const char *tp = (type_path && type_path[0]) ? type_path : ref;
    char res_tp[256];
    if (tp && tp[0]) resolve_font_ref(tp, res_tp, sizeof(res_tp));
    else res_tp[0] = 0;
    UBYTE *buf = NULL; ULONG len = 0;
    if (!res_tp[0] || wb_file_read_all(res_tp, &buf, &len) != 0 || len < 12) {
        if (buf) wb_free(buf);
        return NULL;
    }
    BOOL is_v2 = (wb_memcmp(buf, "CGI2", 4) == 0);
    if (!is_v2 && wb_memcmp(buf, "CGIF", 4) != 0) { wb_free(buf); return NULL; }
    if (is_v2 && len < 20) { wb_free(buf); return NULL; }

    struct TextFont *tf = (struct TextFont *)wb_zalloc(sizeof(struct TextFont));
    cgif_data_t *d = (cgif_data_t *)wb_zalloc(sizeof(cgif_data_t));
    if (!tf || !d) { wb_free(tf); wb_free(d); wb_free(buf); return NULL; }
    d->raw = buf; d->len = len;
    d->upem = wb_be16(buf + 4); if (!d->upem) d->upem = 1000;
    d->ascender = wb_bes16(buf + 6);
    d->descender = wb_bes16(buf + 8);
    d->nglyphs = wb_be16(buf + 10);
    d->hdr_sz = is_v2 ? 20 : 12;
    if (is_v2) {
        d->kern_off = wb_be32(buf + 12);
        d->nkern = wb_be16(buf + 16);
        d->flags = wb_be16(buf + 18);
        if (d->flags & 1) is_fixed = TRUE;
        if (d->kern_off + (ULONG)d->nkern * 6U > len) d->nkern = 0;
    }
    d->cache.gen = g_font_cache_gen;
    wb_strncpy(d->family, fam, sizeof(d->family) - 1);

    if (px_size < 6) px_size = 12;
    tf->tf_YSize = px_size;
    const UBYTE *eg = cgif_find_glyph(d, '0');
    if (eg) tf->tf_XSize = (UWORD)((wb_bes16(eg + 2) * px_size + d->upem / 2) / d->upem);
    if (!tf->tf_XSize) tf->tf_XSize = (UWORD)(px_size * 3 / 5);
    tf->tf_Baseline = (UWORD)((d->ascender * px_size) / d->upem);
    if (tf->tf_Baseline == 0) tf->tf_Baseline = (UWORD)(px_size * 3 / 4);
    tf->tf_LoChar = 32; tf->tf_HiChar = 255;
    tf->tf_Style = style;
    tf->tf_Flags = (UBYTE)(FPF_DISKFONT | (is_fixed ? 0 : FPF_PROPORTIONAL));
    tf->tf_FontKind = FONTKIND_INTELLIFONT;
    tf->tf_NumGlyphs = d->nglyphs;
    tf->tf_Upem = d->upem;
    wb_strncpy(tf->tf_FontName, fam, sizeof(tf->tf_FontName) - 1);
    tf->tf_Message.mn_Node.ln_Name = tf->tf_FontName;
    wb_strncpy(tf->tf_FamilyName, fam, sizeof(tf->tf_FamilyName) - 1);
    wb_strcpy(tf->tf_StyleName, (style & FSF_BOLD) ? ((style & FSF_ITALIC) ? "Bold Italic" : "Bold")
                                                   : ((style & FSF_ITALIC) ? "Italic" : "Regular"));
    tf->tf_EngineData = d;
    tf->tf_EngineClose = cgif_close;
    tf->tf_RenderGlyph = cgif_render_glyph;
    tf->tf_KernPair = cgif_kern_pair;
    wb_font_reg_native(tf);
    return tf;
}

/* ==================== bullet.library (Intellifont + Universal Outline Engine) ==================== */
typedef struct bullet_eng {
    struct TextFont *tf;
    ULONG point_height; /* 16.16 fixed-point */
    ULONG set_factor;   /* 16.16 fixed-point */
    ULONG xdpi, ydpi;
    LONG  shear_sin;
    LONG  embolden_x;
    ULONG glyph_code;
    ULONG glyph_code2;
    UBYTE style;
    struct GlyphMap last_gm;
    struct GlyphMap last_gm8;
    UBYTE *mono_buf;
    ULONG  mono_cap;
    char   otag_path[192];
    char   file_path[192];
} bullet_eng_t;

struct GlyphEngine *OpenEngine(void) {
    struct GlyphEngine *ge = (struct GlyphEngine *)wb_zalloc(sizeof(struct GlyphEngine));
    bullet_eng_t *be = (bullet_eng_t *)wb_zalloc(sizeof(bullet_eng_t));
    if (!ge || !be) { wb_free(ge); wb_free(be); return NULL; }
    wb_strcpy(ge->gle_Name, "bullet.library");
    be->point_height = 16U << 16;
    be->set_factor = 1U << 16;
    be->xdpi = 72; be->ydpi = 72;
    ge->gle_Internal = be;
    return ge;
}
void CloseEngine(struct GlyphEngine *ge) {
    if (!ge) return;
    bullet_eng_t *be = (bullet_eng_t *)ge->gle_Internal;
    if (be) {
        if (be->tf) CloseFont(be->tf);
        if (be->mono_buf) wb_free(be->mono_buf);
        wb_free(be);
    }
    wb_free(ge);
}
static void bullet_apply_size(bullet_eng_t *be) {
    if (!be || !be->tf) return;
    ULONG ydpi = be->ydpi ? be->ydpi : 72U;
    UWORD px = (UWORD)(((uint64_t)(be->point_height >> 16) * ydpi + 36U) / 72U);
    if (px < 6) px = 12;
    UWORD upem = be->tf->tf_Upem ? be->tf->tf_Upem : 1000;
    be->tf->tf_YSize = px;
    be->tf->tf_Baseline = (UWORD)(px * 3 / 4);
    be->tf->tf_XSize = (UWORD)((px * 3 + 2) / 5);
    (void)upem;
}
static void bullet_load_from_otag_list(bullet_eng_t *be, const struct TagItem *list) {
    if (!be || !list) return;
    const char *file = NULL;
    struct TagItem *p = (struct TagItem *)list, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == OT_FileIdent || ti->ti_Tag == (OT_FileIdent | OT_Indirect)) {
            if (ti->ti_Data) file = (const char *)(uintptr_t)ti->ti_Data;
        }
    }
    if (file && file[0]) {
        if (be->tf) CloseFont(be->tf);
        wb_strncpy(be->file_path, file, sizeof(be->file_path) - 1);
        be->tf = OpenDiskFontPath(file, (UWORD)(be->point_height >> 16), be->style);
        bullet_apply_size(be);
    }
}
ULONG SetInfoA(struct GlyphEngine *ge, const struct TagItem *tags) {
    if (!ge || !ge->gle_Internal) return 1;
    bullet_eng_t *be = (bullet_eng_t *)ge->gle_Internal;
    ULONG err = 0;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == OT_PointHeight) {
            be->point_height = ti->ti_Data ? ti->ti_Data : (12U << 16);
            bullet_apply_size(be);
        } else if (ti->ti_Tag == OT_SetFactor) {
            be->set_factor = ti->ti_Data ? ti->ti_Data : (1U << 16);
        } else if (ti->ti_Tag == OT_DeviceDPI) {
            be->xdpi = (ti->ti_Data >> 16) ? (ti->ti_Data >> 16) : 72;
            be->ydpi = (ti->ti_Data & 0xFFFFU) ? (ti->ti_Data & 0xFFFFU) : 72;
            bullet_apply_size(be);
        } else if (ti->ti_Tag == OT_DotSize) {
            /* Accepted for compatibility */
        } else if (ti->ti_Tag == OT_GlyphCode) {
            be->glyph_code = ti->ti_Data;
        } else if (ti->ti_Tag == OT_GlyphCode2) {
            be->glyph_code2 = ti->ti_Data;
        } else if (ti->ti_Tag == OT_ShearSin) {
            be->shear_sin = (LONG)ti->ti_Data;
            if (ti->ti_Data != 0) be->style |= FSF_ITALIC;
            else be->style &= (UBYTE)~FSF_ITALIC;
        } else if (ti->ti_Tag == OT_EmboldenX) {
            be->embolden_x = (LONG)ti->ti_Data;
            if (ti->ti_Data != 0) be->style |= FSF_BOLD;
            else be->style &= (UBYTE)~FSF_BOLD;
        } else if (ti->ti_Tag == OT_UnderLined) {
            if (ti->ti_Data != 0) be->style |= FSF_UNDERLINED;
            else be->style &= (UBYTE)~FSF_UNDERLINED;
        } else if (ti->ti_Tag == OT_OTagPath || ti->ti_Tag == (OT_OTagPath | OT_Indirect)) {
            const char *op = (const char *)(uintptr_t)ti->ti_Data;
            if (op && op[0]) {
                wb_strncpy(be->otag_path, op, sizeof(be->otag_path) - 1);
                if (be->tf) CloseFont(be->tf);
                be->tf = OpenDiskFontPath(op, (UWORD)(be->point_height >> 16), be->style);
                if (!be->tf) err = 1;
                bullet_apply_size(be);
            }
        } else if (ti->ti_Tag == OT_OTagList) {
            bullet_load_from_otag_list(be, (const struct TagItem *)(uintptr_t)ti->ti_Data);
            if (!be->tf) err = 1;
        } else if (ti->ti_Tag == OT_FileIdent || ti->ti_Tag == (OT_FileIdent | OT_Indirect)) {
            const char *fp = (const char *)(uintptr_t)ti->ti_Data;
            if (fp && fp[0]) {
                wb_strncpy(be->file_path, fp, sizeof(be->file_path) - 1);
                if (be->tf) CloseFont(be->tf);
                be->tf = OpenDiskFontPath(fp, (UWORD)(be->point_height >> 16), be->style);
                if (!be->tf) err = 1;
                bullet_apply_size(be);
            }
        }
    }
    return err;
}
ULONG ObtainInfoA(struct GlyphEngine *ge, struct TagItem *tags) {
    if (!ge || !ge->gle_Internal) return 1;
    bullet_eng_t *be = (bullet_eng_t *)ge->gle_Internal;
    if (!be->tf || !be->tf->tf_RenderGlyph) return 1;

    BOOL need_glyph = FALSE;
    struct TagItem *scan = tags, *ti;
    while ((ti = NextTagItem(&scan)) != NULL) {
        if (ti->ti_Tag == OT_GlyphMap || ti->ti_Tag == OT_GlyphMap8Bit || ti->ti_Tag == OT_GlyphWidth)
            need_glyph = TRUE;
    }
    const wb_glyph_t *g = need_glyph ? be->tf->tf_RenderGlyph(be->tf, be->glyph_code, be->style) : NULL;
    if (need_glyph && !g) return 1;

    if (g) {
        /* 8-bit AA coverage GlyphMap */
        wb_memset(&be->last_gm8, 0, sizeof(be->last_gm8));
        be->last_gm8.glm_BMModulo = g->width;
        be->last_gm8.glm_BMRows = g->height;
        be->last_gm8.glm_BlackWidth = g->width;
        be->last_gm8.glm_BlackHeight = g->height;
        be->last_gm8.glm_XOrigin = (-(LONG)g->left) << 16;
        be->last_gm8.glm_YOrigin = ((LONG)g->top) << 16;
        be->last_gm8.glm_X0 = g->left;
        be->last_gm8.glm_Y0 = g->top;
        be->last_gm8.glm_X1 = (WORD)(g->left + (WORD)g->width);
        be->last_gm8.glm_Y1 = (WORD)(g->top - (WORD)g->height);
        be->last_gm8.glm_Width = ((LONG)g->advance_x) << 16;
        be->last_gm8.glm_BitMap = g->alpha;

        /* Classic 1-bit MSB-first monochrome GlyphMap */
        UWORD mmod = (UWORD)((g->width + 7U) >> 3);
        ULONG msz = (ULONG)mmod * (ULONG)g->height;
        if (msz > be->mono_cap) {
            if (be->mono_buf) wb_free(be->mono_buf);
            be->mono_buf = (UBYTE *)wb_malloc(msz ? msz : 1);
            be->mono_cap = be->mono_buf ? msz : 0;
        }
        if (be->mono_buf && msz > 0) {
            wb_memset(be->mono_buf, 0, msz);
            if (g->alpha) {
                for (UWORD r = 0; r < g->height; r++) {
                    for (UWORD c = 0; c < g->width; c++) {
                        if (g->alpha[(ULONG)r * g->width + c] >= 96) {
                            be->mono_buf[(ULONG)r * mmod + (c >> 3)] |= (UBYTE)(0x80 >> (c & 7));
                        }
                    }
                }
            }
        }
        wb_memset(&be->last_gm, 0, sizeof(be->last_gm));
        be->last_gm.glm_BMModulo = mmod;
        be->last_gm.glm_BMRows = g->height;
        be->last_gm.glm_BlackLeft = 0;
        be->last_gm.glm_BlackTop = 0;
        be->last_gm.glm_BlackWidth = g->width;
        be->last_gm.glm_BlackHeight = g->height;
        be->last_gm.glm_XOrigin = (-(LONG)g->left) << 16;
        be->last_gm.glm_YOrigin = ((LONG)g->top) << 16;
        be->last_gm.glm_X0 = g->left;
        be->last_gm.glm_Y0 = g->top;
        be->last_gm.glm_X1 = (WORD)(g->left + (WORD)g->width);
        be->last_gm.glm_Y1 = (WORD)(g->top - (WORD)g->height);
        be->last_gm.glm_Width = ((LONG)g->advance_x) << 16;
        be->last_gm.glm_BitMap = msz ? be->mono_buf : NULL;
    }

    struct TagItem *p = tags;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == OT_GlyphMap && ti->ti_Data) {
            *(struct GlyphMap **)(uintptr_t)ti->ti_Data = &be->last_gm;
        } else if (ti->ti_Tag == OT_GlyphMap8Bit && ti->ti_Data) {
            *(struct GlyphMap **)(uintptr_t)ti->ti_Data = &be->last_gm8;
        } else if (ti->ti_Tag == OT_GlyphWidth && ti->ti_Data) {
            *(LONG *)(uintptr_t)ti->ti_Data = g ? (((LONG)g->advance_x) << 16) : 0;
        } else if ((ti->ti_Tag == OT_TextKernPair || ti->ti_Tag == OT_DesignKernPair) && ti->ti_Data) {
            WORD kp = be->tf->tf_KernPair ? be->tf->tf_KernPair(be->tf, be->glyph_code, be->glyph_code2) : 0;
            *(LONG *)(uintptr_t)ti->ti_Data = ((LONG)kp) << 16;
        } else if (ti->ti_Tag == OT_IsFixed && ti->ti_Data) {
            *(ULONG *)(uintptr_t)ti->ti_Data = (be->tf->tf_Flags & FPF_PROPORTIONAL) ? 0U : 1U;
        }
    }
    return 0;
}
void ReleaseInfoA(struct GlyphEngine *ge, const struct TagItem *tags) {
    (void)ge; (void)tags;
}

/* ==================== DiskFont Control, E-Engine, OutlineFont, CharsetInfo ==================== */
static LONG g_df_xdpi = 72, g_df_ydpi = 72, g_df_xdotp = 100, g_df_ydotp = 100;
static LONG g_df_sort = 0, g_df_cache = 1, g_df_charset = 4; /* ISO-8859-1 */

LONG GetDiskFontCtrl(LONG tagid) {
    switch ((ULONG)tagid) {
        case DFCTRL_XDPI:     return g_df_xdpi;
        case DFCTRL_YDPI:     return g_df_ydpi;
        case DFCTRL_XDOTP:    return g_df_xdotp;
        case DFCTRL_YDOTP:    return g_df_ydotp;
        case DFCTRL_SORTMODE: return g_df_sort;
        case DFCTRL_CACHE:    return g_df_cache;
        case DFCTRL_CHARSET:  return g_df_charset;
        default:              return 0;
    }
}
void SetDiskFontCtrlA(const struct TagItem *taglist) {
    struct TagItem *p = (struct TagItem *)taglist, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case DFCTRL_XDPI:     g_df_xdpi = (LONG)ti->ti_Data; break;
            case DFCTRL_YDPI:     g_df_ydpi = (LONG)ti->ti_Data; break;
            case DFCTRL_XDOTP:    g_df_xdotp = (LONG)ti->ti_Data; break;
            case DFCTRL_YDOTP:    g_df_ydotp = (LONG)ti->ti_Data; break;
            case DFCTRL_SORTMODE: g_df_sort = (LONG)ti->ti_Data; break;
            case DFCTRL_CACHE:    g_df_cache = (LONG)ti->ti_Data; break;
            case DFCTRL_CHARSET:  g_df_charset = (LONG)ti->ti_Data; break;
            default: break;
        }
    }
}

LONG EOpenEngine(struct GlyphEngine *ee) {
    if (!ee) return 1;
    bullet_eng_t *be = (bullet_eng_t *)wb_zalloc(sizeof(bullet_eng_t));
    if (!be) return 1;
    wb_strcpy(ee->gle_Name, "bullet.library");
    be->point_height = 16U << 16;
    be->set_factor = 1U << 16;
    be->xdpi = (ULONG)g_df_xdpi;
    be->ydpi = (ULONG)g_df_ydpi;
    ee->gle_Internal = be;
    return 0;
}
void ECloseEngine(struct GlyphEngine *ee) {
    if (!ee) return;
    bullet_eng_t *be = (bullet_eng_t *)ee->gle_Internal;
    if (be) {
        if (be->tf) CloseFont(be->tf);
        if (be->mono_buf) wb_free(be->mono_buf);
        wb_free(be);
        ee->gle_Internal = NULL;
    }
}
ULONG ESetInfoA(struct GlyphEngine *ee, const struct TagItem *taglist) { return SetInfoA(ee, taglist); }
ULONG EObtainInfoA(struct GlyphEngine *ee, struct TagItem *taglist) { return ObtainInfoA(ee, taglist); }
void EReleaseInfoA(struct GlyphEngine *ee, const struct TagItem *taglist) { ReleaseInfoA(ee, taglist); }

static char g_fonts_dir[128] = "SYS:Fonts";

void diskfont_set_search_dir(const char *dir) {
    if (dir && dir[0]) {
        wb_strncpy(g_fonts_dir, dir, sizeof(g_fonts_dir) - 1);
        g_fonts_dir[sizeof(g_fonts_dir) - 1] = 0;
    }
}

static int has_ext(const char *s, const char *ext) {
    if (!s || !ext) return 0;
    size_t sl = wb_strlen(s), el = wb_strlen(ext);
    return (sl >= el && wb_stricmp(s + sl - el, ext) == 0);
}

static void strip_ext(const char *in, char *out, size_t cap) {
    wb_strncpy(out, in, cap - 1); out[cap - 1] = 0;
    char *dot = NULL;
    for (char *p = out; *p; p++) if (*p == '.') dot = p;
    if (dot && (wb_stricmp(dot, ".font") == 0 || wb_stricmp(dot, ".otag") == 0 ||
                wb_stricmp(dot, ".ttf") == 0 || wb_stricmp(dot, ".otf") == 0 ||
                wb_stricmp(dot, ".ttc") == 0 || wb_stricmp(dot, ".woff") == 0 ||
                wb_stricmp(dot, ".type") == 0 || wb_stricmp(dot, ".bdf") == 0 ||
                wb_stricmp(dot, ".psf") == 0)) {
        *dot = 0;
    }
}

static void join_path(char *out, size_t cap, const char *dir, const char *name) {
    size_t dl = wb_strlen(dir);
    if (dl > 0 && (dir[dl - 1] == '/' || dir[dl - 1] == ':')) wb_snprintf(out, cap, "%s%s", dir, name);
    else wb_snprintf(out, cap, "%s/%s", dir, name);
}

static int diskfont_get_search_dirs(char dirs[4][192]) {
    int n = 0;
#ifdef PFS3_FREESTANDING
    int ac = vfs_assign_count();
    for (int i = 0; i < ac; i++) {
        k68_assign_t one;
        if (vfs_assign_get(i, &one) != 0) continue;
        if (wb_stricmp(one.name, "FONTS") == 0) {
            if (one.target[0] && n < 4) {
                wb_strncpy(dirs[n], one.target, 191);
                dirs[n][191] = 0;
                n++;
            }
            for (int e = 0; e < one.extra_cnt && n < 4; e++) {
                if (!one.extra[e][0]) continue;
                BOOL dup = FALSE;
                for (int k = 0; k < n; k++) {
                    if (wb_stricmp(dirs[k], one.extra[e]) == 0) { dup = TRUE; break; }
                }
                if (!dup) {
                    wb_strncpy(dirs[n], one.extra[e], 191);
                    dirs[n][191] = 0;
                    n++;
                }
            }
            break;
        }
    }
#endif
    if (n == 0) {
        wb_strncpy(dirs[0], g_fonts_dir, 191);
        dirs[0][191] = 0;
        n = 1;
    }
    return n;
}

static void resolve_font_ref(const char *path, char *out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = 0;
    if (!path || !path[0]) return;
    if (!wb_file_exists(path)) {
        const char *rest = NULL;
        if (wb_strnicmp(path, "SYS:Fonts/", 10) == 0) {
            rest = path + 10;
        } else if (wb_strnicmp(path, "FONTS:", 6) == 0) {
            rest = path + 6;
            while (*rest == '/') rest++;
        }
        if (rest) {
            char dirs[4][192];
            int ndirs = diskfont_get_search_dirs(dirs);
            for (int d = 0; d < ndirs; d++) {
                join_path(out, out_sz, dirs[d], rest);
                if (wb_file_exists(out)) return;
            }
            join_path(out, out_sz, dirs[0], rest);
            return;
        }
    }
    wb_strncpy(out, path, out_sz - 1);
    out[out_sz - 1] = 0;
}

/* ==================== FontContentsHeader (.font) Helpers ==================== */
struct FontContentsHeader *NewFontContents(APTR fontsLock, const char *fontName) {
    (void)fontsLock;
    if (!fontName || !fontName[0]) return NULL;
    char base[64]; strip_ext(fontName, base, sizeof(base));
    char fdir[256]; join_path(fdir, sizeof(fdir), g_fonts_dir, base);
    wb_dirent_t *ents = (wb_dirent_t *)wb_malloc(32 * sizeof(wb_dirent_t));
    if (!ents) return NULL;
    int cnt = wb_dir_list(fdir, ents, 32);
    if (cnt <= 0) { wb_free(ents); return NULL; }
    int valid = 0;
    UWORD sizes[32];
    for (int i = 0; i < cnt && valid < 32; i++) {
        if (ents[i].is_dir) continue;
        int v = wb_atoi(ents[i].name);
        if (v >= 4 && v <= 128) sizes[valid++] = (UWORD)v;
    }
    wb_free(ents);
    if (valid <= 0 || valid > 32) return NULL;
    /* Sort ascending */
    for (int a = 0; a < valid; a++) {
        for (int b = a + 1; b < valid; b++) {
            if (sizes[b] < sizes[a]) { UWORD t = sizes[a]; sizes[a] = sizes[b]; sizes[b] = t; }
        }
    }
    size_t sz = sizeof(struct FontContentsHeader) + (size_t)valid * sizeof(struct FontContents);
    struct FontContentsHeader *fch = (struct FontContentsHeader *)wb_zalloc(sz);
    if (!fch) return NULL;
    fch->fch_FileID = FCH_ID;
    fch->fch_NumEntries = (UWORD)valid;
    struct FontContents *fc = (struct FontContents *)(fch + 1);
    for (int i = 0; i < valid; i++) {
        wb_snprintf(fc[i].fc_FileName, sizeof(fc[i].fc_FileName), "%s/%u", base, (unsigned)sizes[i]);
        fc[i].fc_YSize = sizes[i];
        fc[i].fc_Style = 0;
        fc[i].fc_Flags = FPF_DISKFONT | FPF_DESIGNED;
    }
    return fch;
}
void DisposeFontContents(struct FontContentsHeader *fch) {
    if (fch) wb_free(fch);
}
BOOL WriteFontContents(APTR fontsLock, const char *fontName, const struct FontContentsHeader *fch) {
    (void)fontsLock;
    if (!fontName || !fch) return FALSE;
    char base[64]; strip_ext(fontName, base, sizeof(base));
    char fname[80]; wb_snprintf(fname, sizeof(fname), "%s.font", base);
    char fpath[256]; join_path(fpath, sizeof(fpath), g_fonts_dir, fname);
    ULONG n = fch->fch_NumEntries;
    ULONG total = 4U + n * 260U;
    UBYTE *buf = (UBYTE *)wb_zalloc(total);
    if (!buf) return FALSE;
    wb_wbe16(buf, fch->fch_FileID ? fch->fch_FileID : FCH_ID);
    wb_wbe16(buf + 2, (UWORD)n);
    const struct FontContents *fc = (const struct FontContents *)(fch + 1);
    for (ULONG i = 0; i < n; i++) {
        UBYTE *dst = buf + 4U + i * 260U;
        wb_strncpy((char *)dst, fc[i].fc_FileName, 255);
        wb_wbe16(dst + 256, fc[i].fc_YSize);
        dst[258] = fc[i].fc_Style;
        dst[259] = fc[i].fc_Flags;
    }
    int rc = wb_file_write_all(fpath, buf, total);
    wb_free(buf);
    return (rc == 0) ? TRUE : FALSE;
}

struct OutlineFont *OpenOutlineFont(const char *name, struct List *list, ULONG flags) {
    (void)list; (void)flags;
    if (!name || !name[0]) return NULL;
    char base[64]; strip_ext(name, base, sizeof(base));
    char fname[80]; wb_snprintf(fname, sizeof(fname), "%s.otag", base);
    char eng[32] = "bullet", fam[48] = "", ref[192] = "";
    char opath[256];
    opath[0] = 0;
    BOOL found_otag = FALSE;
    char dirs[4][192];
    int ndirs = diskfont_get_search_dirs(dirs);

    if (wb_strchr(name, ':') || wb_strchr(name, '/')) {
        resolve_font_ref(name, opath, sizeof(opath));
        UBYTE *ob = NULL; ULONG ol = 0;
        if (wb_file_read_all(opath, &ob, &ol) == 0) {
            otag_parse(ob, ol, eng, sizeof(eng), fam, sizeof(fam), ref, sizeof(ref));
            wb_free(ob);
            found_otag = TRUE;
        }
    } else {
        for (int d = 0; d < ndirs; d++) {
            join_path(opath, sizeof(opath), dirs[d], fname);
            UBYTE *ob = NULL; ULONG ol = 0;
            if (wb_file_read_all(opath, &ob, &ol) == 0) {
                otag_parse(ob, ol, eng, sizeof(eng), fam, sizeof(fam), ref, sizeof(ref));
                wb_free(ob);
                found_otag = TRUE;
                break;
            }
        }
    }

    if (found_otag) {
        if (ref[0]) {
            char rref[256];
            resolve_font_ref(ref, rref, sizeof(rref));
            wb_strncpy(ref, rref, sizeof(ref) - 1);
            ref[sizeof(ref) - 1] = 0;
        }
    } else {
        /* Try direct outline directories across all FONTS: search dirs */
        BOOL found_ref = FALSE;
        for (int d = 0; d < ndirs && !found_ref; d++) {
            char probe[256];
            wb_snprintf(probe, sizeof(probe), "%s/_TrueType/%s.ttf", dirs[d], base);
            if (wb_file_exists(probe)) { wb_strcpy(ref, probe); wb_strcpy(fam, base); found_ref = TRUE; break; }
            wb_snprintf(probe, sizeof(probe), "%s/_OpenType/%s.otf", dirs[d], base);
            if (wb_file_exists(probe)) { wb_strcpy(ref, probe); wb_strcpy(fam, base); found_ref = TRUE; break; }
            wb_snprintf(probe, sizeof(probe), "%s/_Bullet/%s.type", dirs[d], base);
            if (wb_file_exists(probe)) { wb_strcpy(ref, probe); wb_strcpy(fam, base); found_ref = TRUE; break; }
        }
        if (!found_ref) return NULL;
    }
    struct OutlineFont *olf = (struct OutlineFont *)wb_zalloc(sizeof(struct OutlineFont));
    if (!olf) return NULL;
    olf->olf_EEngine = OpenEngine();
    if (!olf->olf_EEngine) { wb_free(olf); return NULL; }
    wb_strncpy(olf->olf_Name, fam[0] ? fam : base, sizeof(olf->olf_Name) - 1);
    wb_strncpy(olf->olf_OTagPath, opath, sizeof(olf->olf_OTagPath) - 1);
    wb_strncpy(olf->olf_FilePath, ref, sizeof(olf->olf_FilePath) - 1);
    struct TagItem st[] = {
        { OT_FileIdent, (IPTR)(ref[0] ? ref : opath) },
        { OT_PointHeight, 16U << 16 },
        { TAG_DONE, 0 }
    };
    SetInfoA(olf->olf_EEngine, st);
    return olf;
}
void CloseOutlineFont(struct OutlineFont *olf, struct List *list) {
    (void)list;
    if (!olf) return;
    if (olf->olf_EEngine) CloseEngine(olf->olf_EEngine);
    if (olf->olf_OTagList) wb_free(olf->olf_OTagList);
    if (olf->olf_Font) CloseFont(olf->olf_Font);
    wb_free(olf);
}

IPTR ObtainCharsetInfo(ULONG knownTag, IPTR knownValue, ULONG wantedTag) {
    static const struct { ULONG mib; const char *name; const char *mime; } cs[] = {
        { 4,    "ISO-8859-1",   "ISO-8859-1" },
        { 111,  "ISO-8859-15",  "ISO-8859-15" },
        { 106,  "UTF-8",        "UTF-8" },
        { 2252, "windows-1252", "windows-1252" },
    };
    int hit = -1;
    for (int i = 0; i < 4; i++) {
        if (knownTag == DFCS_NUMBER && cs[i].mib == (ULONG)knownValue) { hit = i; break; }
        if (knownTag == DFCS_NAME && knownValue && wb_stricmp(cs[i].name, (const char *)(uintptr_t)knownValue) == 0) { hit = i; break; }
        if (knownTag == DFCS_MIMENAME && knownValue && wb_stricmp(cs[i].mime, (const char *)(uintptr_t)knownValue) == 0) { hit = i; break; }
    }
    if (hit < 0) return 0;
    if (wantedTag == DFCS_NUMBER) return (IPTR)cs[hit].mib;
    if (wantedTag == DFCS_NAME) return (IPTR)cs[hit].name;
    if (wantedTag == DFCS_MIMENAME) return (IPTR)cs[hit].mime;
    return 0;
}

/* ==================== Unified OpenDiskFontPath & OpenDiskFont ==================== */
struct TextFont *OpenDiskFontPath(const char *fullpath, UWORD ysize, UBYTE style) {
    if (!fullpath || !fullpath[0]) return font_builtin_topaz(ysize);
    /* Handle TTC optional #face suffix (e.g., font.ttc#1) */
    char clean[256], resolved[256], hash_suf[16] = "";
    wb_strncpy(clean, fullpath, sizeof(clean) - 1); clean[sizeof(clean) - 1] = 0;
    char *hash = wb_strchr(clean, '#');
    if (hash) { wb_strncpy(hash_suf, hash, sizeof(hash_suf) - 1); *hash = 0; }
    resolve_font_ref(clean, resolved, sizeof(resolved));
    char resolved_with_hash[280];
    wb_snprintf(resolved_with_hash, sizeof(resolved_with_hash), "%s%s", resolved, hash_suf);
    if (has_ext(resolved, ".ttf") || has_ext(resolved, ".ttc") || has_ext(resolved, ".woff"))
        return font_open_truetype(resolved_with_hash, ysize, style);
    if (has_ext(resolved, ".otf"))
        return font_open_opentype(resolved, ysize, style);
    if (has_ext(resolved, ".bdf") || has_ext(resolved, ".psf"))
        return font_open_bdf_psf(resolved, ysize, style);
    if (has_ext(resolved, ".type"))
        return font_open_intellifont(NULL, resolved, ysize, style);
    if (has_ext(resolved, ".otag")) {
        UBYTE *ob = NULL; ULONG ol = 0;
        char eng[32] = "", fam[48] = "", ref[192] = "", rref[256] = "";
        if (wb_file_read_all(resolved, &ob, &ol) == 0) {
            otag_parse(ob, ol, eng, sizeof(eng), fam, sizeof(fam), ref, sizeof(ref));
            wb_free(ob);
        }
        if (ref[0]) {
            resolve_font_ref(ref, rref, sizeof(rref));
            if (wb_stricmp(eng, "truetype") == 0 || has_ext(rref, ".ttf") || has_ext(rref, ".ttc") || has_ext(rref, ".woff"))
                return font_open_truetype(rref, ysize, style);
            if (wb_stricmp(eng, "opentype") == 0 || has_ext(rref, ".otf"))
                return font_open_opentype(rref, ysize, style);
        }
        return font_open_intellifont(resolved, rref[0] ? rref : NULL, ysize, style);
    }
    return font_load_amiga_bitmap(resolved, clean, ysize, style);
}

static struct TextFont *try_styled_outline(const char *fonts_dir, const char *base, UWORD sz, UBYTE req_style) {
    static const char *const suffixes[4] = { "-BoldItalic", "-BoldOblique", "-Bold", "-Italic" };
    static const char *const alt_ital[2] = { "-Oblique", "-Regular" };
    char path[256];
    if ((req_style & (FSF_BOLD | FSF_ITALIC)) == (FSF_BOLD | FSF_ITALIC)) {
        for (int s = 0; s < 2; s++) {
            wb_snprintf(path, sizeof(path), "%s/_TrueType/%s%s.ttf", fonts_dir, base, suffixes[s]);
            if (wb_file_exists(path)) {
                struct TextFont *tf = font_open_truetype(path, sz, (UBYTE)(req_style & ~(FSF_BOLD | FSF_ITALIC)));
                if (tf) { tf->tf_Style |= (FSF_BOLD | FSF_ITALIC); return tf; }
            }
            wb_snprintf(path, sizeof(path), "%s/_OpenType/%s%s.otf", fonts_dir, base, suffixes[s]);
            if (wb_file_exists(path)) {
                struct TextFont *tf = font_open_opentype(path, sz, (UBYTE)(req_style & ~(FSF_BOLD | FSF_ITALIC)));
                if (tf) { tf->tf_Style |= (FSF_BOLD | FSF_ITALIC); return tf; }
            }
        }
    } else if (req_style & FSF_BOLD) {
        wb_snprintf(path, sizeof(path), "%s/_TrueType/%s-Bold.ttf", fonts_dir, base);
        if (wb_file_exists(path)) {
            struct TextFont *tf = font_open_truetype(path, sz, (UBYTE)(req_style & ~FSF_BOLD));
            if (tf) { tf->tf_Style |= FSF_BOLD; return tf; }
        }
        wb_snprintf(path, sizeof(path), "%s/_OpenType/%s-Bold.otf", fonts_dir, base);
        if (wb_file_exists(path)) {
            struct TextFont *tf = font_open_opentype(path, sz, (UBYTE)(req_style & ~FSF_BOLD));
            if (tf) { tf->tf_Style |= FSF_BOLD; return tf; }
        }
    } else if (req_style & FSF_ITALIC) {
        const char *ital_sufs[2] = { "-Italic", alt_ital[0] };
        for (int s = 0; s < 2; s++) {
            wb_snprintf(path, sizeof(path), "%s/_TrueType/%s%s.ttf", fonts_dir, base, ital_sufs[s]);
            if (wb_file_exists(path)) {
                struct TextFont *tf = font_open_truetype(path, sz, (UBYTE)(req_style & ~FSF_ITALIC));
                if (tf) { tf->tf_Style |= FSF_ITALIC; return tf; }
            }
            wb_snprintf(path, sizeof(path), "%s/_OpenType/%s%s.otf", fonts_dir, base, ital_sufs[s]);
            if (wb_file_exists(path)) {
                struct TextFont *tf = font_open_opentype(path, sz, (UBYTE)(req_style & ~FSF_ITALIC));
                if (tf) { tf->tf_Style |= FSF_ITALIC; return tf; }
            }
        }
    }
    (void)alt_ital;
    return NULL;
}

static struct TextFont *try_open_fch_font(const char *fonts_dir, const char *base, UWORD req_sz, UBYTE st, const char *orig_nm) {
    char fpath[256];
    wb_snprintf(fpath, sizeof(fpath), "%s/%s.font", fonts_dir, base);
    UBYTE *fb = NULL; ULONG fl = 0;
    if (wb_file_read_all(fpath, &fb, &fl) != 0 || fl < 4) { if (fb) wb_free(fb); return NULL; }
    UWORD fid = wb_be16(fb);
    UWORD cnt = wb_be16(fb + 2);
    if ((fid != FCH_ID && fid != TFCH_ID && fid != OFCH_ID) || cnt == 0) { wb_free(fb); return NULL; }
    ULONG esz = 260U;
    int best_idx = -1;
    int best_diff = 0x7FFFFFFF;
    char best_rel[256] = "";
    UWORD best_sz = 0;
    for (UWORD i = 0; i < cnt && 4U + (ULONG)(i + 1) * esz <= fl; i++) {
        const UBYTE *e = fb + 4U + (ULONG)i * esz;
        UWORD es = wb_be16(e + 256);
        int diff = (int)es - (int)req_sz;
        if (diff < 0) diff = -diff;
        if (diff < best_diff) {
            best_diff = diff;
            best_idx = (int)i;
            best_sz = es;
            wb_strncpy(best_rel, (const char *)e, 255);
            best_rel[255] = 0;
        }
    }
    wb_free(fb);
    if (best_idx < 0 || !best_rel[0]) return NULL;
    char full[256];
    join_path(full, sizeof(full), fonts_dir, best_rel);
    if (!wb_file_exists(full)) return NULL;
    struct TextFont *base_tf = font_load_amiga_bitmap(full, orig_nm, best_sz, st);
    if (!base_tf) return NULL;
    if (req_sz && best_sz && req_sz != best_sz) {
        struct TextAttr dst = { (STRPTR)orig_nm, req_sz, st, 0 };
        struct TextFont *sc = NewScaledDiskFont(base_tf, &dst);
        if (sc) { CloseFont(base_tf); return sc; }
    }
    return base_tf;
}

struct TextFont *OpenDiskFont(const struct TextAttr *ta) {
    if (!ta || !ta->ta_Name || !ta->ta_Name[0]) return font_builtin_topaz(ta ? ta->ta_YSize : 8);
    const char *nm = ta->ta_Name;
    UWORD sz = ta->ta_YSize ? ta->ta_YSize : 12;
    UBYTE st = ta->ta_Style;

    /* 0. Direct full paths / FONTS: prefix */
    if (wb_strchr(nm, ':') || wb_strchr(nm, '/')) {
        struct TextFont *tf = OpenDiskFontPath(nm, sz, st);
        if (tf) return tf;
    }

    /* 1. Resident AddFont() list exact match */
    int rc = font_resident_list_count();
    for (int i = 0; i < rc; i++) {
        struct TextFont *rf = font_resident_list_get(i);
        if (rf && rf->tf_YSize == sz && wb_stricmp(rf->tf_FontName, nm) == 0) {
            rf->tf_Accessors++;
            return rf;
        }
    }

    char base[64];
    strip_ext(nm, base, sizeof(base));

    /* 2. Built-in Topaz 8/9 (unless user explicitly asks for larger disk strike) */
    if (wb_stricmp(base, "topaz") == 0 && (sz == 8 || sz == 9)) {
        struct TextFont *tf = font_builtin_topaz(sz);
        if (tf) tf->tf_Style = st;
        return tf;
    }

    char dirs[4][192];
    int ndirs = diskfont_get_search_dirs(dirs);

    /* 3. Native styled outline face matching (Bold/Italic/Oblique) */
    if (st & (FSF_BOLD | FSF_ITALIC)) {
        for (int d = 0; d < ndirs; d++) {
            struct TextFont *stf = try_styled_outline(dirs[d], base, sz, st);
            if (stf) return stf;
        }
    }

    char path[256];
    /* 4. Outline directories: _TrueType (.ttf/.ttc/.woff), _OpenType (.otf/.woff), .otag, _Bullet (.type) */
    for (int d = 0; d < ndirs; d++) {
        const char *fdir = dirs[d];
        const char *tt_exts[3] = { ".ttf", ".ttc", ".woff" };
        for (int i = 0; i < 3; i++) {
            wb_snprintf(path, sizeof(path), "%s/_TrueType/%s%s", fdir, base, tt_exts[i]);
            if (wb_file_exists(path)) {
                struct TextFont *tf = font_open_truetype(path, sz, st);
                if (tf) return tf;
            }
        }
        const char *ot_exts[2] = { ".otf", ".woff" };
        for (int i = 0; i < 2; i++) {
            wb_snprintf(path, sizeof(path), "%s/_OpenType/%s%s", fdir, base, ot_exts[i]);
            if (wb_file_exists(path)) {
                struct TextFont *tf = font_open_opentype(path, sz, st);
                if (tf) return tf;
            }
        }
        wb_snprintf(path, sizeof(path), "%s/%s.otag", fdir, base);
        if (wb_file_exists(path)) {
            struct TextFont *tf = OpenDiskFontPath(path, sz, st);
            if (tf) return tf;
        }
        wb_snprintf(path, sizeof(path), "%s/_Bullet/%s.type", fdir, base);
        if (wb_file_exists(path)) {
            struct TextFont *tf = font_open_intellifont(NULL, path, sz, st);
            if (tf) return tf;
        }
        /* 5. Top-level font files (.ttf/.otf/.ttc/.woff/.bdf/.psf) */
        const char *top_exts[6] = { ".ttf", ".otf", ".ttc", ".woff", ".bdf", ".psf" };
        for (int i = 0; i < 6; i++) {
            wb_snprintf(path, sizeof(path), "%s/%s%s", fdir, base, top_exts[i]);
            if (wb_file_exists(path)) {
                struct TextFont *tf = OpenDiskFontPath(path, sz, st);
                if (tf) return tf;
            }
        }
        /* 6. Amiga .font FontContentsHeader (exact or closest + NewScaledDiskFont) */
        struct TextFont *ftf = try_open_fch_font(fdir, base, sz, st, nm);
        if (ftf) return ftf;

        /* 7. Direct bitmap strike <base>/<size> */
        wb_snprintf(path, sizeof(path), "%s/%s/%u", fdir, base, (unsigned)sz);
        if (wb_file_exists(path)) return font_load_amiga_bitmap(path, nm, sz, st);
        static const UWORD try_sizes[] = {18, 15, 13, 12, 11, 9, 8};
        for (int i = 0; i < 7; i++) {
            wb_snprintf(path, sizeof(path), "%s/%s/%u", fdir, base, (unsigned)try_sizes[i]);
            if (wb_file_exists(path)) return font_load_amiga_bitmap(path, nm, sz, st);
        }
    }
    return font_builtin_topaz(sz);
}

struct TextFont *OpenFont(const struct TextAttr *ta) {
    return OpenDiskFont(ta);
}

#define WB_NATIVE_FONTS_MAX 128
static const struct TextFont *g_native_fonts[WB_NATIVE_FONTS_MAX];

void wb_font_reg_native(struct TextFont *tf) {
    if (!tf) return;
    for (int i = 0; i < WB_NATIVE_FONTS_MAX; i++) {
        if (g_native_fonts[i] == tf) return;
    }
    for (int i = 0; i < WB_NATIVE_FONTS_MAX; i++) {
        if (!g_native_fonts[i]) { g_native_fonts[i] = tf; return; }
    }
}

void wb_font_unreg_native(struct TextFont *tf) {
    if (!tf) return;
    for (int i = 0; i < WB_NATIVE_FONTS_MAX; i++) {
        if (g_native_fonts[i] == tf) { g_native_fonts[i] = NULL; return; }
    }
}

BOOL wb_font_is_native(const struct TextFont *tf) {
    if (!tf) return FALSE;
    for (int i = 0; i < WB_NATIVE_FONTS_MAX; i++) {
        if (g_native_fonts[i] == tf) return TRUE;
    }
    return FALSE;
}

void CloseFont(struct TextFont *tf) {
    if (!tf) return;
    if (tf->tf_Accessors > 0) { tf->tf_Accessors--; return; }
    if (!wb_font_is_native(tf)) return;
    wb_font_unreg_native(tf);
    if (tf->tf_EngineClose && tf->tf_EngineData) tf->tf_EngineClose(tf->tf_EngineData);
    wb_free(tf);
}

/* ==================== Dynamic AvailFonts (NDK Contract: 0 on fit, else byte deficit) ==================== */
static const char *path_base(const char *p) {
    if (!p) return "";
    const char *base = p;
    for (const char *s = p; *s; s++) {
        if (*s == '/' || *s == ':' || *s == '\\') base = s + 1;
    }
    return base;
}

#define AF_MAX_ENTRIES 512
#define AF_MAX_COVERED 256

typedef struct af_tmp {
    char  name[64];
    UWORD ysize;
    UWORD type;
    UBYTE style;
    UBYTE tflags;
} af_tmp_t;

typedef struct af_accum {
    af_tmp_t *items;
    int max_e;
    int count;
    BOOL emit_type;
    char (*covered)[64];
    int n_covered;
} af_accum_t;

static void af_add(af_accum_t *ac, const char *name, UWORD sz, UWORD type, UBYTE style, UBYTE tflags) {
    if (!ac->items || !name || !name[0]) return;
    /* Deduplicate by (name, sz) */
    for (int i = 0; i < ac->count; i++) {
        if (ac->items[i].ysize == sz && wb_stricmp(ac->items[i].name, name) == 0) return;
    }
    if (ac->count >= ac->max_e) return;
    af_tmp_t *it = &ac->items[ac->count++];
    wb_strncpy(it->name, name, sizeof(it->name) - 1);
    it->name[sizeof(it->name) - 1] = 0;
    it->ysize = sz;
    it->type = ac->emit_type ? type : (UWORD)(type & ~(AFF_BITMAP | AFF_OTAG));
    it->style = style;
    it->tflags = tflags;
}

static void af_scan_outline_dir(af_accum_t *ac, const char *fonts_dir, const char *sub,
                                const char *e1, const char *e2, const char *e3) {
    char dirp[256]; join_path(dirp, sizeof(dirp), fonts_dir, sub);
    wb_dirent_t *ents = (wb_dirent_t *)wb_malloc(256 * sizeof(wb_dirent_t));
    if (!ents) return;
    int cnt = wb_dir_list(dirp, ents, 256);
    for (int i = 0; i < cnt; i++) {
        if (ents[i].is_dir) continue;
        const char *nm = ents[i].name;
        if ((e1 && has_ext(nm, e1)) || (e2 && has_ext(nm, e2)) || (e3 && has_ext(nm, e3))) {
            BOOL is_cov = FALSE;
            if (ac->covered) {
                for (int k = 0; k < ac->n_covered; k++) {
                    if (wb_stricmp(ac->covered[k], nm) == 0) { is_cov = TRUE; break; }
                }
            }
            if (!is_cov) af_add(ac, nm, 14, (UWORD)(AFF_DISK | AFF_OTAG | AFF_SCALED), 0, FPF_DISKFONT);
        }
    }
    wb_free(ents);
}

LONG AvailFonts(APTR buffer, LONG bufBytes, ULONG flags) {
    if (flags == 0) flags = AFF_MEMORY | AFF_DISK | AFF_BITMAP | AFF_OTAG | AFF_SCALED;
    BOOL want_mem  = (flags & AFF_MEMORY) != 0;
    BOOL want_disk = (flags & AFF_DISK) != 0;
    BOOL want_bmp  = ((flags & (AFF_BITMAP | AFF_OTAG)) == 0) || ((flags & AFF_BITMAP) != 0);
    BOOL want_otag = ((flags & (AFF_BITMAP | AFF_OTAG)) == 0) || ((flags & AFF_OTAG) != 0);
    BOOL tagged    = (flags & AFF_TAGGED) != 0;
    BOOL emit_type = (flags & AFF_TYPE) != 0;

    af_tmp_t *items = (af_tmp_t *)wb_zalloc(AF_MAX_ENTRIES * sizeof(af_tmp_t));
    char (*covered)[64] = (char (*)[64])wb_zalloc((size_t)AF_MAX_COVERED * 64U);
    if (!items) {
        if (covered) wb_free(covered);
        if (buffer && bufBytes >= 2) *(UWORD *)buffer = 0;
        return 0;
    }
    af_accum_t ac = { items, AF_MAX_ENTRIES, 0, emit_type, covered, 0 };

    /* 1. Resident memory fonts (AddFont + built-in Topaz) */
    if (want_mem) {
        if (want_bmp) {
            af_add(&ac, "topaz.font", 8, (UWORD)(AFF_MEMORY | AFF_BITMAP), 0, FPF_ROMFONT);
            af_add(&ac, "topaz.font", 9, (UWORD)(AFF_MEMORY | AFF_BITMAP), 0, FPF_ROMFONT);
        }
        int rc = font_resident_list_count();
        for (int i = 0; i < rc; i++) {
            struct TextFont *rf = font_resident_list_get(i);
            if (!rf) continue;
            BOOL is_bm = (rf->tf_FontKind == FONTKIND_BITMAP || rf->tf_FontKind == FONTKIND_BDF_PSF);
            if ((is_bm && want_bmp) || (!is_bm && want_otag)) {
                af_add(&ac, rf->tf_FontName, rf->tf_YSize,
                       (UWORD)(AFF_MEMORY | (is_bm ? AFF_BITMAP : (AFF_OTAG | AFF_SCALED))),
                       rf->tf_Style, rf->tf_Flags);
            }
        }
    }

    /* 2. Dynamic disk scan across all FONTS: assign directories */
    int disk_before = ac.count;
    if (want_disk) {
        char dirs[4][192];
        int ndirs = diskfont_get_search_dirs(dirs);
        wb_dirent_t *ents = (wb_dirent_t *)wb_malloc(512 * sizeof(wb_dirent_t));
        for (int d = 0; d < ndirs; d++) {
            const char *fdir = dirs[d];
            if (ents) {
                int cnt = wb_dir_list(fdir, ents, 512);
                for (int i = 0; i < cnt; i++) {
                    const char *nm = ents[i].name;
                    if (ents[i].is_dir) continue;
                    if (want_bmp && has_ext(nm, ".font")) {
                        char fp[256]; join_path(fp, sizeof(fp), fdir, nm);
                        UBYTE *fb = NULL; ULONG fl = 0;
                        if (wb_file_read_all(fp, &fb, &fl) == 0 && fl >= 4) {
                            UWORD fid = wb_be16(fb), nent = wb_be16(fb + 2);
                            if (fid == FCH_ID || fid == TFCH_ID || fid == OFCH_ID) {
                                for (UWORD j = 0; j < nent && 4U + (ULONG)(j + 1) * 260U <= fl; j++) {
                                    const UBYTE *fe = fb + 4U + (ULONG)j * 260U;
                                    UWORD sz = wb_be16(fe + 256U);
                                    UBYTE st = fe[258];
                                    UBYTE tf = fe[259];
                                    af_add(&ac, nm, sz ? sz : 8, (UWORD)(AFF_DISK | AFF_BITMAP), st, tf);
                                }
                            }
                            wb_free(fb);
                        }
                    } else if (want_otag && has_ext(nm, ".otag")) {
                        char fp[256]; join_path(fp, sizeof(fp), fdir, nm);
                        char eng[32] = "", fam[48] = "", ref[128] = "";
                        UBYTE *ob = NULL; ULONG ol = 0;
                        if (wb_file_read_all(fp, &ob, &ol) == 0) {
                            otag_parse(ob, ol, eng, sizeof(eng), fam, sizeof(fam), ref, sizeof(ref));
                            wb_free(ob);
                        }
                        if (ac.covered && ref[0] && ac.n_covered < AF_MAX_COVERED) {
                            wb_strncpy(ac.covered[ac.n_covered], path_base(ref), 63);
                            ac.covered[ac.n_covered][63] = 0;
                            ac.n_covered++;
                        }
                        af_add(&ac, nm, 16, (UWORD)(AFF_DISK | AFF_OTAG | AFF_SCALED), 0, FPF_DISKFONT);
                    } else if (want_otag && (has_ext(nm, ".ttf") || has_ext(nm, ".ttc") || has_ext(nm, ".woff"))) {
                        af_add(&ac, nm, 14, (UWORD)(AFF_DISK | AFF_OTAG | AFF_SCALED), 0, FPF_DISKFONT);
                    } else if (want_otag && has_ext(nm, ".otf")) {
                        af_add(&ac, nm, 15, (UWORD)(AFF_DISK | AFF_OTAG | AFF_SCALED), 0, FPF_DISKFONT);
                    } else if (want_bmp && (has_ext(nm, ".bdf") || has_ext(nm, ".psf"))) {
                        af_add(&ac, nm, 12, (UWORD)(AFF_DISK | AFF_BITMAP), 0, FPF_DISKFONT);
                    }
                }
            }
            if (want_otag) {
                af_scan_outline_dir(&ac, fdir, "_TrueType", ".ttf", ".ttc", ".woff");
                af_scan_outline_dir(&ac, fdir, "_OpenType", ".otf", ".woff", NULL);
                af_scan_outline_dir(&ac, fdir, "_Bullet",   ".type", NULL, NULL);
            }
        }
        if (ents) wb_free(ents);
    }
    /* Fallback to Topaz 8/9 if nothing found (e.g., unit test without asset dir) */
    if (want_disk && ac.count == disk_before && ac.count == 0 && want_bmp) {
        af_add(&ac, "topaz.font", 8, (UWORD)(AFF_DISK | AFF_BITMAP), 0, FPF_ROMFONT);
        af_add(&ac, "topaz.font", 9, (UWORD)(AFF_DISK | AFF_BITMAP), 0, FPF_ROMFONT);
    }

    size_t hdr_sz = tagged
        ? offsetof(struct TAvailFontsHeader, tafh_Entries)
        : offsetof(struct AvailFontsHeader, afh_Entries);
    size_t ent_sz = tagged ? sizeof(struct TAvailFonts) : sizeof(struct AvailFonts);

    /* Compute exact total required buffer size with deduplicated tail strings */
    size_t uniq_str_bytes = 0;
    for (int i = 0; i < ac.count; i++) {
        BOOL dup_name = FALSE;
        for (int j = 0; j < i; j++) {
            if (wb_stricmp(items[j].name, items[i].name) == 0) { dup_name = TRUE; break; }
        }
        if (!dup_name) uniq_str_bytes += wb_strlen(items[i].name) + 1U;
    }
    size_t total_needed = hdr_sz + (size_t)ac.count * ent_sz + uniq_str_bytes;

    if (!buffer || bufBytes < (LONG)hdr_sz) {
        if (buffer && bufBytes >= 2) *(UWORD *)buffer = 0;
        if (covered) wb_free(covered);
        wb_free(items);
        return (LONG)total_needed;
    }

    UBYTE *base = (UBYTE *)buffer;
    size_t str_top = (size_t)bufBytes;
    int written = 0;

    for (int i = 0; i < ac.count; i++) {
        STRPTR sptr = NULL;
        for (int j = 0; j < written; j++) {
            if (wb_stricmp(items[j].name, items[i].name) == 0) {
                if (tagged) {
                    struct TAvailFonts *prev = (struct TAvailFonts *)(base + hdr_sz);
                    sptr = prev[j].taf_Attr.tta_Name;
                } else {
                    struct AvailFonts *prev = (struct AvailFonts *)(base + hdr_sz);
                    sptr = prev[j].af_Attr.ta_Name;
                }
                break;
            }
        }
        size_t need_str = sptr ? 0U : (wb_strlen(items[i].name) + 1U);
        size_t next_end = hdr_sz + (size_t)(written + 1) * ent_sz;
        if (next_end > str_top || (str_top - next_end) < need_str) break;
        if (!sptr) {
            str_top -= need_str;
            wb_memcpy(base + str_top, items[i].name, need_str);
            sptr = (STRPTR)(base + str_top);
        }
        if (tagged) {
            struct TAvailFonts *dst = (struct TAvailFonts *)(base + hdr_sz);
            dst[written].taf_Type = items[i].type;
            dst[written].taf_Attr.tta_Name = sptr;
            dst[written].taf_Attr.tta_YSize = items[i].ysize;
            dst[written].taf_Attr.tta_Style = items[i].style;
            dst[written].taf_Attr.tta_Flags = items[i].tflags;
            dst[written].taf_Attr.tta_Tags = NULL;
        } else {
            struct AvailFonts *dst = (struct AvailFonts *)(base + hdr_sz);
            dst[written].af_Type = items[i].type;
            dst[written].af_Attr.ta_Name = sptr;
            dst[written].af_Attr.ta_YSize = items[i].ysize;
            dst[written].af_Attr.ta_Style = items[i].style;
            dst[written].af_Attr.ta_Flags = items[i].tflags;
        }
        written++;
    }

    *(UWORD *)buffer = (UWORD)written;
    int total_found = ac.count;
    if (covered) wb_free(covered);
    wb_free(items);

    if (written < total_found || (size_t)bufBytes < total_needed) {
        LONG deficit = (LONG)total_needed - bufBytes;
        return (deficit > 0) ? deficit : 1;
    }
    return 0;
}

/* ==================== Real FixFonts Indexer ==================== */
static void write_simple_otag(const char *path, const char *engine, const char *family, const char *file_ident) {
    ULONG s_eng = (ULONG)wb_strlen(engine) + 1U;
    ULONG s_fam = (ULONG)wb_strlen(family) + 1U;
    ULONG s_fil = (ULONG)wb_strlen(file_ident) + 1U;
    ULONG base = 40U;
    ULONG total = base + s_eng + s_fam + s_fil;
    UBYTE *buf = (UBYTE *)wb_zalloc(total);
    if (!buf) return;
    wb_wbe32(buf + 0, OTAG_ID);
    wb_wbe32(buf + 4, 0);
    wb_wbe32(buf + 8,  OT_Engine | OT_Indirect);    wb_wbe32(buf + 12, base);
    wb_wbe32(buf + 16, OT_Family | OT_Indirect);    wb_wbe32(buf + 20, base + s_eng);
    wb_wbe32(buf + 24, OT_FileIdent | OT_Indirect); wb_wbe32(buf + 28, base + s_eng + s_fam);
    wb_wbe32(buf + 32, TAG_DONE);                   wb_wbe32(buf + 36, 0);
    wb_memcpy(buf + base, engine, s_eng);
    wb_memcpy(buf + base + s_eng, family, s_fam);
    wb_memcpy(buf + base + s_eng + s_fam, file_ident, s_fil);
    (void)wb_file_write_all(path, buf, total);
    wb_free(buf);
}

static void fix_outline_subdir(const char *fonts_dir, const char *sub, const char *eng, df_fix_stats_t *st) {
    char dp[256]; join_path(dp, sizeof(dp), fonts_dir, sub);
    wb_dirent_t *ents = (wb_dirent_t *)wb_malloc(64 * sizeof(wb_dirent_t));
    if (!ents) return;
    int cnt = wb_dir_list(dp, ents, 64);
    for (int i = 0; i < cnt; i++) {
        if (ents[i].is_dir) continue;
        const char *nm = ents[i].name;
        if (!(has_ext(nm, ".ttf") || has_ext(nm, ".otf") || has_ext(nm, ".ttc") ||
              has_ext(nm, ".woff") || has_ext(nm, ".type"))) continue;
        char stem[64]; strip_ext(nm, stem, sizeof(stem));
        char otag_name[80]; wb_snprintf(otag_name, sizeof(otag_name), "%s.otag", stem);
        char otag_path[256]; join_path(otag_path, sizeof(otag_path), fonts_dir, otag_name);
        if (!wb_file_exists(otag_path)) {
            char ref[256];
            wb_snprintf(ref, sizeof(ref), "%s/%s/%s", fonts_dir, sub, nm);
            write_simple_otag(otag_path, eng, stem, ref);
            if (st) { st->otags_created++; st->otags_total++; }
        }
    }
    wb_free(ents);
}

int diskfont_fix_fonts_stats(const char *fonts_dir, df_fix_stats_t *out_stats) {
    df_fix_stats_t st; wb_memset(&st, 0, sizeof(st));
    if (fonts_dir && fonts_dir[0]) diskfont_set_search_dir(fonts_dir);
    wb_dirent_t *ents = (wb_dirent_t *)wb_malloc(128 * sizeof(wb_dirent_t));
    if (ents) {
        int cnt = wb_dir_list(g_fonts_dir, ents, 128);
        for (int i = 0; i < cnt; i++) {
            if (!ents[i].is_dir) {
                if (has_ext(ents[i].name, ".otag")) st.otags_total++;
                continue;
            }
            if (ents[i].name[0] == '_') continue;
            struct FontContentsHeader *fch = NewFontContents(NULL, ents[i].name);
            if (fch) {
                if (WriteFontContents(NULL, ents[i].name, fch)) {
                    st.bitmap_fonts++;
                    st.total_fonts += fch->fch_NumEntries;
                }
                DisposeFontContents(fch);
            }
        }
        wb_free(ents);
    }
    fix_outline_subdir(g_fonts_dir, "_TrueType", "truetype", &st);
    fix_outline_subdir(g_fonts_dir, "_OpenType", "opentype", &st);
    fix_outline_subdir(g_fonts_dir, "_Bullet",   "bullet",   &st);
    st.total_fonts += st.otags_total;
    font_clear_cache_all();
    if (out_stats) *out_stats = st;
    return st.total_fonts;
}

void diskfont_fix_fonts(const char *fonts_dir) {
    df_fix_stats_t st;
    (void)diskfont_fix_fonts_stats(fonts_dir, &st);
}
