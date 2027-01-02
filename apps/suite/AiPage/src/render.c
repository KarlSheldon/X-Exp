#include "ap.h"
#include "font_data.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AMIGAOS68K_POSIX__
#include <amigaos68k/amiga_lvo.h>
#endif

/* ==================== x64 Host 2D GPU Blitter Bridge ==================== */
static int s_gpu_probed = 0, s_gpu_ok = 0;
static int gpu_available(void)
{
#ifdef __AMIGAOS68K_POSIX__
    if (!s_gpu_probed) {
        amiga_gpu_info_t gi;
        s_gpu_probed = 1;
        s_gpu_ok = (amiga_gpu_ctl(0, &gi, 0) == 0) ? 1 : 0;
    }
    return s_gpu_ok;
#else
    return 0;
#endif
}

static int gpu_fill_rect(uint32_t *fb, int fw, int x, int y, int w, int h, uint32_t col)
{
#ifdef __AMIGAOS68K_POSIX__
    return 0; /* app->fb is in guest RAM; direct 32-bit fill avoids 4.8MB kernel bounce */
    amiga_gpu_fill_req_t req;
    req.dst_ptr = (uint32_t)(uintptr_t)fb;
    req.dst_stride = (uint32_t)fw;
    req.x = x; req.y = y; req.w = w; req.h = h; req.color = col;
    return amiga_gpu_ctl(1, &req, 0) == 0;
#else
    (void)fb; (void)fw; (void)x; (void)y; (void)w; (void)h; (void)col;
    return 0;
#endif
}

static void gpu_blit_full(const uint32_t *src, uint32_t *dst, int w, int h)
{
#ifdef __AMIGAOS68K_POSIX__
    if (0 && gpu_available()) {
        amiga_gpu_blit_req_t req;
        req.src_ptr = (uint32_t)(uintptr_t)src; req.src_stride = (uint32_t)w; req.sx = 0; req.sy = 0;
        req.dst_ptr = (uint32_t)(uintptr_t)dst; req.dst_stride = (uint32_t)w; req.dx = 0; req.dy = 0;
        req.w = w; req.h = h; req.op_param = 0; req.key_argb = 0;
        if (amiga_gpu_ctl(2, &req, 0) == 0) return;
    }
#endif
    memcpy(dst, src, (size_t)w * (size_t)h * sizeof(uint32_t));
}

/* ==================== 2D Framebuffer Primitives ==================== */

static void fb_put(uint32_t *fb, int fw, int fh, int x, int y, uint32_t col)
{
    if (x >= 0 && y >= 0 && x < fw && y < fh) fb[y * fw + x] = col;
}

static void fb_blend(uint32_t *fb, int fw, int fh, int x, int y, uint32_t col, uint8_t alpha)
{
    uint32_t dst, r, g, b;
    if (x < 0 || y < 0 || x >= fw || y >= fh || alpha == 0) return;
    if (alpha == 255) { fb[y * fw + x] = col | 0xFF000000U; return; }
    dst = fb[y * fw + x];
    r = ((((col >> 16) & 0xFFU) * alpha) + (((dst >> 16) & 0xFFU) * (255U - alpha))) / 255U;
    g = ((((col >> 8)  & 0xFFU) * alpha) + (((dst >> 8)  & 0xFFU) * (255U - alpha))) / 255U;
    b = (((col & 0xFFU)         * alpha) + ((dst & 0xFFU)         * (255U - alpha))) / 255U;
    fb[y * fw + x] = 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void fb_fill_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, uint32_t col)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > fw ? fw : x + w;
    int y1 = y + h > fh ? fh : y + h;
    int px, py;
    if (x1 > x0 && y1 > y0 && gpu_fill_rect(fb, fw, x0, y0, x1 - x0, y1 - y0, col)) return;
    for (py = y0; py < y1; py++) {
        uint32_t *row = fb + py * fw;
        for (px = x0; px < x1; px++) row[px] = col;
    }
}

static void fb_stroke_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h, int thick, uint32_t col)
{
    if (thick < 1) thick = 1;
    fb_fill_rect(fb, fw, fh, x, y, w, thick, col);
    fb_fill_rect(fb, fw, fh, x, y + h - thick, w, thick, col);
    fb_fill_rect(fb, fw, fh, x, y, thick, h, col);
    fb_fill_rect(fb, fw, fh, x + w - thick, y, thick, h, col);
}

static void fb_bevel_rect(uint32_t *fb, int fw, int fh, int x, int y, int w, int h,
                          uint32_t fill, int pressed)
{
    uint32_t hi = pressed ? 0xFF4C5460U : 0xFFFFFFFFU;
    uint32_t lo = pressed ? 0xFFEAEFF6U : 0xFF5A6270U;
    fb_fill_rect(fb, fw, fh, x, y, w, h, fill);
    fb_fill_rect(fb, fw, fh, x, y, w, 1, hi);
    fb_fill_rect(fb, fw, fh, x, y, 1, h, hi);
    fb_fill_rect(fb, fw, fh, x, y + h - 1, w, 1, lo);
    fb_fill_rect(fb, fw, fh, x + w - 1, y, 1, h, lo);
}

static void fb_line(uint32_t *fb, int fw, int fh, int x0, int y0, int x1, int y1, int thick, uint32_t col)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, t = thick > 1 ? thick : 1, half = t / 2;
    for (;;) {
        if (t == 1) fb_put(fb, fw, fh, x0, y0, col);
        else fb_fill_rect(fb, fw, fh, x0 - half, y0 - half, t, t, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void fb_dashed_hline(uint32_t *fb, int fw, int fh, int x0, int x1, int y, uint32_t col)
{
    int x;
    for (x = x0; x <= x1; x++) {
        if (((x - x0) & 7) < 4) fb_put(fb, fw, fh, x, y, col);
    }
}

static void fb_dashed_vline(uint32_t *fb, int fw, int fh, int x, int y0, int y1, uint32_t col)
{
    int y;
    for (y = y0; y <= y1; y++) {
        if (((y - y0) & 7) < 4) fb_put(fb, fw, fh, x, y, col);
    }
}

static void fb_oval(uint32_t *fb, int fw, int fh, int x, int y, int w, int h,
                    uint8_t fill_col, int border_px, uint8_t border_col)
{
    double cx = x + w * 0.5, cy = y + h * 0.5;
    double rx = w * 0.5, ry = h * 0.5;
    int px, py;
    if (rx < 1.0 || ry < 1.0) return;
    double irx = rx - border_px, iry = ry - border_px;
    uint32_t fc = ap_color_argb(fill_col);
    uint32_t bc = ap_color_argb(border_col);
    for (py = y; py < y + h; py++) {
        if (py < 0 || py >= fh) continue;
        double dy = (py + 0.5 - cy);
        for (px = x; px < x + w; px++) {
            if (px < 0 || px >= fw) continue;
            double dx = (px + 0.5 - cx);
            double d = (dx * dx) / (rx * rx) + (dy * dy) / (ry * ry);
            if (d <= 1.0) {
                int in_inner = (irx > 0.5 && iry > 0.5) &&
                               ((dx * dx) / (irx * irx) + (dy * dy) / (iry * iry) <= 1.0);
                if (!in_inner && border_px > 0) fb[py * fw + px] = bc;
                else if (fill_col != AP_COL_NONE) fb[py * fw + px] = fc;
            }
        }
    }
}

/* Built-in 8x8 UI font drawing */
static void fb_ui_text(uint32_t *fb, int fw, int fh, int x, int y, const char *s, uint32_t col)
{
    int cx = x;
    if (!s) return;
    while (*s) {
        unsigned char ch = (unsigned char)*s++;
        if (ch >= 32 && ch < 127) {
            const uint8_t *g = fw_font8x8[ch - 32];
            int r, c;
            for (r = 0; r < 8; r++) {
                uint8_t bits = g[r];
                for (c = 0; c < 8; c++) {
                    if (bits & (0x80U >> c)) fb_put(fb, fw, fh, cx + c, y + r, col);
                }
            }
        }
        cx += 7;
    }
}

/* ==================== Coordinate Conversions ==================== */

int ap_eff_dpi_x(const ApApp *app)
{
    int dpi = (app && app->prefs.dpi > 0) ? app->prefs.dpi : 96;
    if (dpi < 36) dpi = 36;
    if (dpi > 288) dpi = 288;
    return dpi;
}

int ap_eff_dpi_y(const ApApp *app)
{
    int dx = ap_eff_dpi_x(app);
    if (app && app->prefs.aspect_2x) return dx / 2 > 18 ? dx / 2 : 18;
    return dx;
}

int ap_dp_to_px_x(const ApApp *app, int32_t dp)
{
    int dpi = ap_eff_dpi_x(app);
    int zoom = (app && app->zoom_pct > 0) ? app->zoom_pct : 100;
    return (int)(((int64_t)dp * dpi * zoom) / 72000LL);
}

int ap_dp_to_px_y(const ApApp *app, int32_t dp)
{
    int dpi = ap_eff_dpi_y(app);
    int zoom = (app && app->zoom_pct > 0) ? app->zoom_pct : 100;
    return (int)(((int64_t)dp * dpi * zoom) / 72000LL);
}

int ap_dp_to_px(const ApApp *app, int32_t dp)
{
    return ap_dp_to_px_x(app, dp);
}

int32_t ap_px_to_dp_x(const ApApp *app, int px)
{
    int dpi = ap_eff_dpi_x(app);
    int zoom = (app && app->zoom_pct > 0) ? app->zoom_pct : 100;
    int64_t denom = (int64_t)dpi * zoom;
    if (denom <= 0) denom = 9600;
    return (int32_t)(((int64_t)px * 72000LL) / denom);
}

int32_t ap_px_to_dp_y(const ApApp *app, int px)
{
    int dpi = ap_eff_dpi_y(app);
    int zoom = (app && app->zoom_pct > 0) ? app->zoom_pct : 100;
    int64_t denom = (int64_t)dpi * zoom;
    if (denom <= 0) denom = 9600;
    return (int32_t)(((int64_t)px * 72000LL) / denom);
}

int32_t ap_px_to_dp(const ApApp *app, int px)
{
    return ap_px_to_dp_x(app, px);
}

void ap_page_origin_px(const ApApp *app, int *ox, int *oy)
{
    const ApPage *pg = ap_doc_active_page_c(&app->doc);
    int pw = pg ? ap_dp_to_px_x(app, pg->width_dp) : 600;
    int ph = pg ? ap_dp_to_px_y(app, pg->height_dp) : 800;
    int view_x = app->ruler_w;
    int view_y = app->toolbar_h + app->ruler_h;
    int view_w = app->win_w - view_x - 12;
    int view_h = app->win_h - view_y - app->status_h - 12;
    int base_x = view_x + (view_w > pw + 32 ? (view_w - pw) / 2 : 20);
    int base_y = view_y + (view_h > ph + 32 ? (view_h - ph) / 2 : 16);
    if (ox) *ox = base_x - app->scroll_x;
    if (oy) *oy = base_y - app->scroll_y;
}

/* ==================== Toolbar Icons (16x16 ARGB32 for toolbar.library) ==================== */

static uint32_t s_icons[AP_ICON_COUNT][AP_ICON_DIM * AP_ICON_DIM];
static int s_icons_ready = 0;

static void init_toolbar_icons(void)
{
    int i, x, y;
    if (s_icons_ready) return;
    s_icons_ready = 1;
    memset(s_icons, 0, sizeof(s_icons));
    for (i = 0; i < AP_ICON_COUNT; i++) {
        uint32_t *ic = s_icons[i];
        uint32_t bg = (i == AP_ICON_PDF) ? 0xFFC02028U :
                      (i == AP_ICON_WORD) ? 0xFF1E4E98U :
                      (i == AP_ICON_TEXTBOX) ? 0xFF285888U :
                      (i == AP_ICON_GFXBOX) ? 0xFF247850U : 0xFF3A4454U;
        for (y = 1; y < 15; y++) {
            for (x = 1; x < 15; x++) {
                ic[y * 16 + x] = (x == 1 || x == 14 || y == 1 || y == 14) ? 0xFF181C24U : bg;
            }
        }
        /* Draw a crisp letter badge inside */
        char ch = (i == AP_ICON_TEXTBOX) ? 'T' : (i == AP_ICON_GFXBOX) ? 'G' :
                  (i == AP_ICON_BOLD) ? 'B' : (i == AP_ICON_ITALIC) ? 'I' :
                  (i == AP_ICON_UNDER) ? 'U' : (i == AP_ICON_PDF) ? 'P' : 'W';
        const uint8_t *g = fw_font8x8[(unsigned char)ch - 32];
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                if (g[y] & (0x80U >> x)) ic[(4 + y) * 16 + (4 + x)] = 0xFFFFFFFFU;
            }
        }
    }
}

const uint32_t *ap_get_toolbar_icon(int icon_id)
{
    init_toolbar_icons();
    if (icon_id < 0 || icon_id >= AP_ICON_COUNT) icon_id = 0;
    return s_icons[icon_id];
}

/* Pure-integer 16.8 fixed-point bilinear sample (MC68060-friendly, zero FPU in inner loop) */
static inline uint32_t sample_bilinear_16_8(const uint32_t *src, int sw, int sh,
                                            int32_t fx8, int32_t fy8)
{
    int x0 = fx8 >> 8;
    int y0 = fy8 >> 8;
    int x1 = x0 + 1;
    int y1 = y0 + 1;
    uint32_t wx = (uint32_t)(fx8 & 0xFF);
    uint32_t wy = (uint32_t)(fy8 & 0xFF);
    uint32_t ix = 256U - wx;
    uint32_t iy = 256U - wy;
    uint32_t c00, c10, c01, c11;
    uint32_t w00, w10, w01, w11;
    uint32_t a, r, g, b;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x0 >= sw) x0 = sw - 1;
    if (y0 >= sh) y0 = sh - 1;
    if (x1 >= sw) x1 = sw - 1;
    if (y1 >= sh) y1 = sh - 1;

    c00 = src[y0 * sw + x0];
    c10 = src[y0 * sw + x1];
    c01 = src[y1 * sw + x0];
    c11 = src[y1 * sw + x1];

    w00 = (ix * iy) >> 8;
    w10 = (wx * iy) >> 8;
    w01 = (ix * wy) >> 8;
    w11 = (wx * wy) >> 8;

    a = (((c00 >> 24) & 0xFFU) * w00 + ((c10 >> 24) & 0xFFU) * w10 +
         ((c01 >> 24) & 0xFFU) * w01 + ((c11 >> 24) & 0xFFU) * w11) >> 8;
    r = (((c00 >> 16) & 0xFFU) * w00 + ((c10 >> 16) & 0xFFU) * w10 +
         ((c01 >> 16) & 0xFFU) * w01 + ((c11 >> 16) & 0xFFU) * w11) >> 8;
    g = (((c00 >> 8)  & 0xFFU) * w00 + ((c10 >> 8)  & 0xFFU) * w10 +
         ((c01 >> 8)  & 0xFFU) * w01 + ((c11 >> 8)  & 0xFFU) * w11) >> 8;
    b = ((c00 & 0xFFU) * w00 + (c10 & 0xFFU) * w10 +
         (c01 & 0xFFU) * w01 + (c11 & 0xFFU) * w11) >> 8;
    if (a > 255U) a = 255U;
    if (r > 255U) r = 255U;
    if (g > 255U) g = 255U;
    if (b > 255U) b = 255U;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

/* ==================== Box & Page Rendering ==================== */

static void fb_wavy_underline(uint32_t *fb, int fw, int fh,
                              int c0, int c1, int r0, int r1,
                              int x0, int x1, int y, uint32_t col)
{
    int x;
    if (x0 < c0) x0 = c0;
    if (x1 > c1) x1 = c1;
    for (x = x0; x < x1; x++) {
        int dy = ((x >> 1) & 1) ? 1 : 0;
        int py = y + dy;
        if (py >= r0 && py < r1) fb_put(fb, fw, fh, x, py, col);
    }
}

static void draw_box_clipped(uint32_t *fb, int fw, int fh,
                             int clip_x0, int clip_y0, int clip_x1, int clip_y1,
                             const ApBox *b, int ox, int oy, int dpi_x, int dpi_y, int zoom,
                             int page_num, int is_selected, int text_edit, int caret_pos, int sel_anchor,
                             int show_spell)
{
    int bx = ox + (int)(((int64_t)b->x * dpi_x * zoom) / 72000LL);
    int by = oy + (int)(((int64_t)b->y * dpi_y * zoom) / 72000LL);
    int bw = (int)(((int64_t)b->w * dpi_x * zoom) / 72000LL);
    int bh = (int)(((int64_t)b->h * dpi_y * zoom) / 72000LL);
    int bpx = b->border_w > 0 ? (int)(((int64_t)b->border_w * dpi_x * zoom) / 72000LL) : 0;
    if (b->border_w > 0 && bpx < 1) bpx = 1;

    if (b->type == AP_BOX_LINE) {
        fb_line(fb, fw, fh, bx, by, bx + bw, by + bh, bpx > 0 ? bpx : 1, ap_color_argb(b->border_col));
        return;
    }

    if (bw < 2) bw = 2;
    if (bh < 2) bh = 2;
    if (bx + bw < clip_x0 || bx >= clip_x1 || by + bh < clip_y0 || by >= clip_y1) return;

    if (b->type == AP_BOX_OVAL) {
        fb_oval(fb, fw, fh, bx, by, bw, bh, b->fill_col, bpx, b->border_col);
        return;
    }

    /* Fill */
    if (b->fill_col != AP_COL_NONE) {
        int fx0 = bx > clip_x0 ? bx : clip_x0;
        int fy0 = by > clip_y0 ? by : clip_y0;
        int fx1 = bx + bw < clip_x1 ? bx + bw : clip_x1;
        int fy1 = by + bh < clip_y1 ? by + bh : clip_y1;
        if (fx1 > fx0 && fy1 > fy0) {
            fb_fill_rect(fb, fw, fh, fx0, fy0, fx1 - fx0, fy1 - fy0, ap_color_argb(b->fill_col));
        }
    }

    /* Graphic content with pure-integer 16.8 bilinear scaling */
    if (b->type == AP_BOX_GRAPHIC) {
        if (b->argb && b->img_w > 0 && b->img_h > 0) {
            int dx = bx + bpx, dy = by + bpx, dw = bw - 2 * bpx, dh = bh - 2 * bpx;
            int rx = dx, ry = dy, rw = dw, rh = dh;
            int px, py;
            if (b->scale_mode == AP_IMG_FIT && dw > 0 && dh > 0) {
                double sx = (double)dw / b->img_w;
                double sy = (double)dh / b->img_h;
                double sc = sx < sy ? sx : sy;
                rw = (int)(b->img_w * sc);
                rh = (int)(b->img_h * sc);
                rx = dx + (dw - rw) / 2;
                ry = dy + (dh - rh) / 2;
            }
            if (rw > 0 && rh > 0) {
                int32_t step_x8 = (b->img_w > 1 && rw > 1) ? (((b->img_w - 1) << 8) / (rw - 1)) : 0;
                int32_t step_y8 = (b->img_h > 1 && rh > 1) ? (((b->img_h - 1) << 8) / (rh - 1)) : 0;
                for (py = 0; py < rh; py++) {
                    int ty = ry + py;
                    int32_t fy8 = py * step_y8;
                    if (ty < clip_y0 || ty >= clip_y1 || ty < dy || ty >= dy + dh) continue;
                    for (px = 0; px < rw; px++) {
                        int tx = rx + px;
                        uint32_t c;
                        if (tx < clip_x0 || tx >= clip_x1 || tx < dx || tx >= dx + dw) continue;
                        c = sample_bilinear_16_8(b->argb, b->img_w, b->img_h, px * step_x8, fy8);
                        fb_blend(fb, fw, fh, tx, ty, c, (uint8_t)((c >> 24) & 0xFFU));
                    }
                }
            }
        } else {
            /* Empty graphic frame placeholder X */
            fb_line(fb, fw, fh, bx, by, bx + bw - 1, by + bh - 1, 1, 0xFF9AA4B2U);
            fb_line(fb, fw, fh, bx + bw - 1, by, bx, by + bh - 1, 1, 0xFF9AA4B2U);
            if (bw > 70 && bh > 20) {
                fb_ui_text(fb, fw, fh, bx + 6, by + 6, "Graphic", 0xFF5A6474U);
            }
        }
    }

    /* Text content */
    if (b->type == AP_BOX_TEXT && b->text) {
        int pad_x = (int)(((int64_t)b->pad_dp * dpi_x * zoom) / 72000LL);
        int pad_y = (int)(((int64_t)b->pad_dp * dpi_y * zoom) / 72000LL);
        int tx0 = bx + pad_x;
        int ty0 = by + pad_y;
        int tw  = bw - 2 * pad_x;
        int th  = bh - 2 * pad_y;
        int sz_px = (int)(((int64_t)(b->attr.size_pt > 0 ? b->attr.size_pt : 11) * dpi_y * zoom) / 7200LL);
        int lead_dp = b->leading_dp > 0 ? b->leading_dp : (b->attr.size_pt * 12);
        int lead_px = (int)(((int64_t)lead_dp * dpi_y * zoom) / 72000LL);
        uint32_t tcol = ap_color_argb(b->attr.color);
        int eff_zoom = (zoom * dpi_x) / 72;
        if (sz_px < 4) sz_px = 4;
        if (lead_px < sz_px + 2) lead_px = sz_px + 2;
        if (eff_zoom < 25) eff_zoom = 25;

        if (tw > 8 && th > 4) {
            /* Expand %P page number token only when not actively editing */
            char expbuf[4096];
            const char *src = b->text;
            int slen = b->text_len;
            if (!text_edit && strstr(b->text, "%P")) {
                int i, elen = 0;
                for (i = 0; i < b->text_len && elen < (int)sizeof(expbuf) - 16; i++) {
                    if (b->text[i] == '%' && i + 1 < b->text_len && b->text[i + 1] == 'P') {
                        elen += snprintf(expbuf + elen, sizeof(expbuf) - (size_t)elen, "%d", page_num);
                        i++;
                    } else {
                        expbuf[elen++] = b->text[i];
                    }
                }
                expbuf[elen] = '\0';
                src = expbuf;
                slen = elen;
            }

            int inner_c0 = tx0 > clip_x0 ? tx0 : clip_x0;
            int inner_c1 = (tx0 + tw) < clip_x1 ? (tx0 + tw) : clip_x1;
            int inner_r0 = ty0 > clip_y0 ? ty0 : clip_y0;
            int inner_r1 = (ty0 + th) < clip_y1 ? (ty0 + th) : clip_y1;

            int pos = 0;
            int cy = ty0;
            int caret_drawn = 0;

            while (pos <= slen && cy + sz_px <= ty0 + th + lead_px / 2) {
                /* Measure one wrapped line */
                int lstart = pos, lend = pos, last_sp = -1;
                int lw_px = 0;
                while (lend < slen && src[lend] != '\n') {
                    int32_t adv_dp = fw_fonts_measure_char_dp(&b->attr, src[lend]);
                    int adv_px = (int)(((int64_t)adv_dp * dpi_x * zoom) / 72000LL);
                    if (adv_px < 1) adv_px = 1;
                    if (src[lend] == ' ') last_sp = lend;
                    if (lw_px + adv_px > tw && lend > lstart) {
                        if (last_sp > lstart) {
                            lend = last_sp;
                        }
                        break;
                    }
                    lw_px += adv_px;
                    lend++;
                }
                /* Recompute exact line width if broken at space */
                lw_px = 0;
                {
                    int k;
                    for (k = lstart; k < lend; k++) {
                        int32_t adv_dp = fw_fonts_measure_char_dp(&b->attr, src[k]);
                        int adv_px = (int)(((int64_t)adv_dp * dpi_x * zoom) / 72000LL);
                        if (adv_px < 1) adv_px = 1;
                        lw_px += adv_px;
                    }
                }

                int lx = tx0;
                if (b->align == AP_ALIGN_CENTER) lx = tx0 + (tw - lw_px) / 2;
                else if (b->align == AP_ALIGN_RIGHT) lx = tx0 + tw - lw_px;
                if (lx < tx0) lx = tx0;

                int cur_x = lx;
                int base_y = cy + (sz_px * 4) / 5;
                int in_word = 0, ws = 0, wx0 = 0;
                int k;
                for (k = lstart; k <= lend; k++) {
                    if (show_spell) {
                        int is_wc = 0;
                        if (k < lend) {
                            unsigned char ch = (unsigned char)src[k];
                            if (isalpha(ch)) is_wc = 1;
                            else if (ch == '\'' && in_word && k + 1 < lend && isalpha((unsigned char)src[k + 1])) is_wc = 1;
                        }
                        if (is_wc && !in_word) {
                            in_word = 1;
                            ws = k;
                            wx0 = cur_x;
                        } else if (!is_wc && in_word) {
                            int wl = k - ws;
                            if (wl >= 2 && !ap_spell_check_word(src + ws, wl)) {
                                fb_wavy_underline(fb, fw, fh, inner_c0, inner_c1, inner_r0, inner_r1,
                                                  wx0, cur_x, base_y + 2, 0xFFD81818U);
                            }
                            in_word = 0;
                        }
                    }

                    if (text_edit && is_selected && k == caret_pos && !caret_drawn) {
                        fb_fill_rect(fb, fw, fh, cur_x, cy, 2, sz_px + 2, 0xFFD01820U);
                        caret_drawn = 1;
                    }
                    if (k == lend) break;

                    /* Selection highlight */
                    if (text_edit && is_selected && sel_anchor >= 0 && sel_anchor != caret_pos) {
                        int sa = sel_anchor < caret_pos ? sel_anchor : caret_pos;
                        int se = sel_anchor > caret_pos ? sel_anchor : caret_pos;
                        if (k >= sa && k < se) {
                            int32_t ad = fw_fonts_measure_char_dp(&b->attr, src[k]);
                            int ap = (int)(((int64_t)ad * dpi_x * zoom) / 72000LL);
                            if (ap < 2) ap = 2;
                            fb_fill_rect(fb, fw, fh, cur_x, cy, ap, sz_px + 2, 0xFFBCD6F8U);
                        }
                    }

                    FwGlyphBitmap gb;
                    if (fw_fonts_render_glyph(&b->attr, src[k], eff_zoom, &gb)) {
                        if (gb.alpha && gb.width > 0 && gb.height > 0) {
                            int gx, gy;
                            for (gy = 0; gy < gb.height; gy++) {
                                int py = base_y - gb.top + gy;
                                if (py < inner_r0 || py >= inner_r1) continue;
                                for (gx = 0; gx < gb.width; gx++) {
                                    int px = cur_x + gb.left + gx;
                                    if (px < inner_c0 || px >= inner_c1) continue;
                                    uint8_t a = gb.alpha[gy * gb.width + gx];
                                    if (a > 0) fb_blend(fb, fw, fh, px, py, tcol, a);
                                }
                            }
                        }
                        cur_x += gb.advance_x > 0 ? gb.advance_x : 1;
                    } else {
                        /* 2x2 supersampled anti-aliased bitmap fallback (SoftSerif/SoftSans/Topaz/Courier) */
                        unsigned char uch = (unsigned char)src[k];
                        int32_t ad = fw_fonts_measure_char_dp(&b->attr, src[k]);
                        int ap = (int)(((int64_t)ad * dpi_x * zoom) / 72000LL);
                        if (ap < 2) ap = 2;
                        if (uch >= 32 && uch < 127) {
                            const uint8_t *g = fw_font8x8[uch - 32];
                            int gh = sz_px > 5 ? sz_px : 5;
                            int gw = ap > 3 ? ap : 3;
                            int bold = (b->attr.style_flags & FW_STYLE_BOLD) ? 1 : 0;
                            int ital = (b->attr.style_flags & FW_STYLE_ITALIC) ? 1 : 0;
                            int py, px;
                            for (py = 0; py < gh; py++) {
                                int ty = cy + py;
                                int slant = ital ? ((gh - py) / 5) : 0;
                                if (ty < inner_r0 || ty >= inner_r1) continue;
                                for (px = 0; px < gw; px++) {
                                    int tx = cur_x + px + slant;
                                    int hits = 0, sy_i, sx_i;
                                    if (tx < inner_c0 || tx >= inner_c1) continue;
                                    for (sy_i = 0; sy_i < 2; sy_i++) {
                                        int sy = ((py * 2 + sy_i) * 8) / (gh * 2);
                                        uint8_t bits;
                                        if (sy > 7) sy = 7;
                                        bits = g[sy];
                                        if (!bits) continue;
                                        for (sx_i = 0; sx_i < 2; sx_i++) {
                                            int sx = ((px * 2 + sx_i) * 8) / (gw * 2);
                                            if (sx > 7) sx = 7;
                                            if (bits & (0x80U >> sx)) hits++;
                                        }
                                    }
                                    if (hits > 0) {
                                        uint8_t alpha = (uint8_t)((hits * 255) / 4);
                                        fb_blend(fb, fw, fh, tx, ty, tcol, alpha);
                                        if (bold && tx + 1 < inner_c1) {
                                            fb_blend(fb, fw, fh, tx + 1, ty, tcol, (uint8_t)((alpha * 3) / 4));
                                        }
                                    }
                                }
                            }
                        }
                        cur_x += ap;
                    }
                }

                if (b->attr.style_flags & FW_STYLE_UNDERLINE) {
                    fb_fill_rect(fb, fw, fh, lx, base_y + 2, cur_x - lx, 1, tcol);
                }
                if (b->attr.style_flags & FW_STYLE_STRIKE) {
                    fb_fill_rect(fb, fw, fh, lx, cy + sz_px / 2, cur_x - lx, 1, tcol);
                }

                cy += lead_px;
                if (lend >= slen) break;
                pos = lend;
                if (src[pos] == '\n' || src[pos] == ' ') pos++;
            }
        }
    }

    /* Border */
    if (bpx > 0) {
        fb_stroke_rect(fb, fw, fh, bx, by, bw, bh, bpx, ap_color_argb(b->border_col));
    }

    /* Link indicator badge */
    if (b->next_link_id != 0) {
        fb_fill_rect(fb, fw, fh, bx + bw - 14, by + bh - 12, 14, 12, 0xFF1A5CC0U);
        fb_ui_text(fb, fw, fh, bx + bw - 12, by + bh - 10, ">", 0xFFFFFFFFU);
    }
    if (b->locked && is_selected) {
        fb_fill_rect(fb, fw, fh, bx + 2, by + 2, 34, 11, 0xFFC02828U);
        fb_ui_text(fb, fw, fh, bx + 4, by + 4, "LOCK", 0xFFFFFFFFU);
    }

    /* Selection handles */
    if (is_selected) {
        int hx[3] = { bx - 3, bx + bw / 2 - 3, bx + bw - 3 };
        int hy[3] = { by - 3, by + bh / 2 - 3, by + bh - 3 };
        int r, c;
        uint32_t scol = text_edit ? 0xFFCC2228U : 0xFF1A62D8U;
        fb_stroke_rect(fb, fw, fh, bx - 1, by - 1, bw + 2, bh + 2, 1, scol);
        for (r = 0; r < 3; r++) {
            for (c = 0; c < 3; c++) {
                if (r == 1 && c == 1) continue;
                fb_fill_rect(fb, fw, fh, hx[c], hy[r], 6, 6, scol);
                fb_fill_rect(fb, fw, fh, hx[c] + 1, hy[r] + 1, 4, 4, 0xFFFFFFFFU);
            }
        }
    }
}

int ap_render_page_to_buffer(const ApDocument *doc, int page_idx, int zoom_pct,
                             uint32_t **out_argb, int *out_w, int *out_h)
{
    const ApPage *pg;
    int dpi = 96;
    int w, h, i;
    uint32_t *buf;
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || !out_argb || !out_w || !out_h) return 0;
    pg = &doc->pages[page_idx];
    w = (int)(((int64_t)pg->width_dp * dpi * zoom_pct) / 72000LL);
    h = (int)(((int64_t)pg->height_dp * dpi * zoom_pct) / 72000LL);
    if (w < 64) w = 64;
    if (h < 64) h = 64;
    if (w > 2400) w = 2400;
    if (h > 3200) h = 3200;
    buf = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (!buf) return 0;
    fb_fill_rect(buf, w, h, 0, 0, w, h, 0xFFFFFFFFU);
    if (pg->show_template) {
        const ApPage *tmpl = ((page_idx + 1) & 1) ? &doc->tmpl_odd : &doc->tmpl_even;
        for (i = 0; i < tmpl->box_count; i++) {
            draw_box_clipped(buf, w, h, 0, 0, w, h, &tmpl->boxes[i], 0, 0, dpi, dpi, zoom_pct, page_idx + 1, 0, 0, 0, -1, 0);
        }
    }
    for (i = 0; i < pg->box_count; i++) {
        draw_box_clipped(buf, w, h, 0, 0, w, h, &pg->boxes[i], 0, 0, dpi, dpi, zoom_pct, page_idx + 1, 0, 0, 0, -1, 0);
    }
    *out_argb = buf;
    *out_w = w;
    *out_h = h;
    return 1;
}

/* ==================== Procedural 14x14 Toolbar Icons ==================== */

static void draw_btn_icon(uint32_t *fb, int fw, int fh, int x, int y, int cmd, int active)
{
    uint32_t ink = active ? 0xFFFFFFFFU : 0xFF1A2230U;
    uint32_t acc = active ? 0xFFFFE066U : 0xFF1A5CC0U;
    uint32_t red = 0xFFC8242CU;
    uint32_t grn = 0xFF1E8442U;
    uint32_t gld = 0xFFE6A420U;
    uint32_t wht = 0xFFFFFFFFU;
    uint32_t sky = 0xFF7CB4F0U;

    switch (cmd) {
    /* ---- File & View ---- */
    case AP_CMD_NEW:
        fb_fill_rect(fb, fw, fh, x + 2, y + 1, 9, 12, wht);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 1, 9, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 8, y + 1, 3, 3, 0xFFB0B8C8U);
        fb_line(fb, fw, fh, x + 8, y + 1, x + 10, y + 3, 1, ink);
        break;
    case AP_CMD_OPEN:
        fb_fill_rect(fb, fw, fh, x + 1, y + 2, 5, 2, gld);
        fb_fill_rect(fb, fw, fh, x + 1, y + 4, 12, 8, gld);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 4, 12, 8, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 5, 10, 1, wht);
        break;
    case AP_CMD_SAVE:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 12, acc);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 3, y + 1, 7, 5, wht);
        fb_fill_rect(fb, fw, fh, x + 4, y + 8, 6, 4, 0xFFD8E0ECU);
        break;
    case AP_CMD_EXPORT_PDF_DOC:
    case AP_CMD_EXPORT_PDF_PAGE:
    case AP_CMD_EXPORT_PDF_SEL:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 12, red);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 3, y + 4, 8, 2, wht);
        fb_fill_rect(fb, fw, fh, x + 3, y + 7, 6, 1, wht);
        fb_fill_rect(fb, fw, fh, x + 3, y + 9, 8, 1, wht);
        break;
    case AP_CMD_SAVE_DOCX:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 0xFF1E4E98U);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 1, ink);
        fb_line(fb, fw, fh, x + 3, y + 4, x + 4, y + 10, 1, wht);
        fb_line(fb, fw, fh, x + 4, y + 10, x + 7, y + 6, 1, wht);
        fb_line(fb, fw, fh, x + 7, y + 6, x + 9, y + 10, 1, wht);
        fb_line(fb, fw, fh, x + 9, y + 10, x + 10, y + 4, 1, wht);
        break;
    case AP_CMD_SAVE_RTF:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 0xFF16747CU);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 3, y + 4, 8, 1, wht);
        fb_fill_rect(fb, fw, fh, x + 3, y + 7, 6, 1, wht);
        fb_fill_rect(fb, fw, fh, x + 3, y + 10, 8, 1, wht);
        break;
    case AP_CMD_CUT:
        fb_line(fb, fw, fh, x + 3, y + 2, x + 11, y + 10, 1, ink);
        fb_line(fb, fw, fh, x + 11, y + 2, x + 3, y + 10, 1, ink);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 9, 4, 4, 1, red);
        fb_stroke_rect(fb, fw, fh, x + 8, y + 9, 4, 4, 1, red);
        break;
    case AP_CMD_COPY:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 8, 9, wht);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 8, 9, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 5, y + 4, 8, 9, wht);
        fb_stroke_rect(fb, fw, fh, x + 5, y + 4, 8, 9, 1, acc);
        break;
    case AP_CMD_PASTE:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 11, gld);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 10, 11, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 1, 6, 3, 0xFF606878U);
        fb_fill_rect(fb, fw, fh, x + 4, y + 5, 6, 6, wht);
        break;
    case AP_CMD_UNDO:
        fb_line(fb, fw, fh, x + 3, y + 6, x + 7, y + 2, 1, acc);
        fb_line(fb, fw, fh, x + 3, y + 6, x + 7, y + 10, 1, acc);
        fb_fill_rect(fb, fw, fh, x + 4, y + 5, 7, 2, acc);
        fb_fill_rect(fb, fw, fh, x + 9, y + 6, 2, 5, acc);
        break;
    case AP_CMD_ZOOM_OUT:
    case AP_CMD_ZOOM_IN:
    case AP_CMD_VIEW_100:
        fb_oval(fb, fw, fh, x + 1, y + 1, 9, 9, AP_COL_SKY, 1, AP_COL_BLACK);
        fb_line(fb, fw, fh, x + 8, y + 8, x + 12, y + 12, 2, ink);
        if (cmd == AP_CMD_ZOOM_IN || cmd == AP_CMD_ZOOM_OUT) {
            fb_fill_rect(fb, fw, fh, x + 3, y + 5, 5, 1, ink);
            if (cmd == AP_CMD_ZOOM_IN) fb_fill_rect(fb, fw, fh, x + 5, y + 3, 1, 5, ink);
        } else {
            fb_fill_rect(fb, fw, fh, x + 5, y + 3, 1, 5, ink);
        }
        break;
    case AP_CMD_VIEW_FIT_WIDTH:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 10, wht);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 10, 10, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 7, 6, 1, acc);
        fb_put(fb, fw, fh, x + 5, y + 6, acc); fb_put(fb, fw, fh, x + 5, y + 8, acc);
        fb_put(fb, fw, fh, x + 8, y + 6, acc); fb_put(fb, fw, fh, x + 8, y + 8, acc);
        break;
    case AP_CMD_VIEW_FIT_PAGE:
        fb_fill_rect(fb, fw, fh, x + 2, y + 1, 10, 12, wht);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 1, 10, 12, 1, ink);
        fb_stroke_rect(fb, fw, fh, x + 4, y + 3, 6, 8, 1, acc);
        break;
    case AP_CMD_TOGGLE_GRID: {
        int gx, gy;
        for (gy = 2; gy <= 11; gy += 3)
            for (gx = 2; gx <= 11; gx += 3)
                fb_fill_rect(fb, fw, fh, x + gx, y + gy, 2, 2, acc);
        break;
    }
    case AP_CMD_TOGGLE_SNAP:
        fb_stroke_rect(fb, fw, fh, x + 3, y + 2, 8, 9, 2, red);
        fb_fill_rect(fb, fw, fh, x + 3, y + 1, 8, 3, active ? 0xFF6B9BE0U : 0xFFDCE2EAU);
        fb_fill_rect(fb, fw, fh, x + 3, y + 2, 2, 3, 0xFF9AA4B2U);
        fb_fill_rect(fb, fw, fh, x + 9, y + 2, 2, 3, 0xFF9AA4B2U);
        break;
    case AP_CMD_TOGGLE_RULERS:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 4, gld);
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 4, 12, gld);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 4, 1, ink);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 4, 12, 1, ink);
        break;

    /* ---- Tools ---- */
    case AP_CMD_TOOL_POINTER:
        fb_line(fb, fw, fh, x + 3, y + 1, x + 3, y + 11, 2, ink);
        fb_line(fb, fw, fh, x + 3, y + 1, x + 11, y + 8, 2, ink);
        fb_line(fb, fw, fh, x + 3, y + 9, x + 10, y + 8, 1, ink);
        fb_line(fb, fw, fh, x + 6, y + 8, x + 9, y + 12, 2, ink);
        break;
    case AP_CMD_TOOL_TEXT:
        fb_fill_rect(fb, fw, fh, x + 4, y + 1, 6, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 6, y + 2, 2, 10, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 11, 6, 2, ink);
        break;
    case AP_CMD_TOOL_BOX_TEXT:
    case AP_CMD_BOX_NEW_TEXT:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 12, wht);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 1, acc);
        fb_fill_rect(fb, fw, fh, x + 3, y + 3, 8, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 6, y + 4, 2, 7, ink);
        if (cmd == AP_CMD_BOX_NEW_TEXT) {
            fb_fill_rect(fb, fw, fh, x + 9, y + 9, 5, 1, grn);
            fb_fill_rect(fb, fw, fh, x + 11, y + 7, 1, 5, grn);
        }
        break;
    case AP_CMD_TOOL_BOX_GFX:
    case AP_CMD_BOX_NEW_GFX:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 12, sky);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 9, y + 3, 2, 2, gld);
        fb_line(fb, fw, fh, x + 2, y + 11, x + 6, y + 6, 1, grn);
        fb_line(fb, fw, fh, x + 6, y + 6, x + 9, y + 9, 1, grn);
        fb_line(fb, fw, fh, x + 9, y + 9, x + 12, y + 11, 1, grn);
        fb_fill_rect(fb, fw, fh, x + 2, y + 10, 10, 2, grn);
        break;
    case AP_CMD_TOOL_LINE:
        fb_line(fb, fw, fh, x + 2, y + 11, x + 11, y + 2, 2, red);
        break;
    case AP_CMD_TOOL_RECT:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 10, sky);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 10, 10, 1, ink);
        break;
    case AP_CMD_TOOL_OVAL:
        fb_oval(fb, fw, fh, x + 1, y + 2, 12, 10, AP_COL_CREAM, 1, AP_COL_NAVY);
        break;
    case AP_CMD_TOOL_HAND:
        fb_fill_rect(fb, fw, fh, x + 4, y + 5, 6, 7, gld);
        fb_stroke_rect(fb, fw, fh, x + 4, y + 5, 6, 7, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 2, 1, 4, ink);
        fb_fill_rect(fb, fw, fh, x + 6, y + 1, 1, 5, ink);
        fb_fill_rect(fb, fw, fh, x + 8, y + 2, 1, 4, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 7, 2, 3, gld);
        break;
    case AP_CMD_TOOL_MOP:
        fb_line(fb, fw, fh, x + 7, y + 1, x + 7, y + 8, 2, gld);
        fb_fill_rect(fb, fw, fh, x + 3, y + 8, 8, 4, red);
        fb_stroke_rect(fb, fw, fh, x + 3, y + 8, 8, 4, 1, ink);
        break;
    case AP_CMD_TOOL_LINK:
        fb_stroke_rect(fb, fw, fh, x + 1, y + 4, 6, 6, 1, acc);
        fb_stroke_rect(fb, fw, fh, x + 7, y + 4, 6, 6, 1, acc);
        fb_fill_rect(fb, fw, fh, x + 5, y + 6, 4, 2, red);
        break;
    case AP_CMD_BOX_TO_FRONT:
        fb_fill_rect(fb, fw, fh, x + 5, y + 5, 7, 7, 0xFFA0AAB8U);
        fb_stroke_rect(fb, fw, fh, x + 5, y + 5, 7, 7, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 7, 7, acc);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 7, 7, 1, wht);
        break;
    case AP_CMD_BOX_TO_BACK:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 7, 7, acc);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 7, 7, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 5, y + 5, 7, 7, wht);
        fb_stroke_rect(fb, fw, fh, x + 5, y + 5, 7, 7, 1, ink);
        break;
    case AP_CMD_BOX_CLONE:
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 7, 7, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 5, y + 5, 7, 7, sky);
        fb_stroke_rect(fb, fw, fh, x + 5, y + 5, 7, 7, 1, acc);
        break;
    case AP_CMD_BOX_LOCK:
        fb_stroke_rect(fb, fw, fh, x + 4, y + 1, 6, 6, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 3, y + 6, 8, 7, gld);
        fb_stroke_rect(fb, fw, fh, x + 3, y + 6, 8, 7, 1, ink);
        break;
    case AP_CMD_BOX_WRAP:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 4, 6, 6, sky);
        fb_stroke_rect(fb, fw, fh, x + 4, y + 4, 6, 6, 1, acc);
        fb_fill_rect(fb, fw, fh, x + 2, y + 11, 10, 1, ink);
        break;
    case AP_CMD_BOX_DELETE:
        fb_line(fb, fw, fh, x + 3, y + 3, x + 11, y + 11, 2, red);
        fb_line(fb, fw, fh, x + 11, y + 3, x + 3, y + 11, 2, red);
        break;

    /* ---- Typography ---- */
    case AP_CMD_FONT_PICKER:
        fb_ui_text(fb, fw, fh, x + 1, y + 3, "Aa", acc);
        break;
    case AP_CMD_FONT_WORKBENCH:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 12, wht);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 12, 12, 1, acc);
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 12, 3, acc);
        fb_ui_text(fb, fw, fh, x + 4, y + 5, "A", red);
        break;
    case AP_CMD_FONT_OPEN:
        fb_ui_text(fb, fw, fh, x + 1, y + 3, "T+", grn);
        break;
    case AP_CMD_SIZE_DEC:
        fb_ui_text(fb, fw, fh, x + 1, y + 4, "a-", ink);
        break;
    case AP_CMD_SIZE_INC:
        fb_ui_text(fb, fw, fh, x + 1, y + 2, "A+", acc);
        break;
    case AP_CMD_STYLE_PLAIN:
        fb_ui_text(fb, fw, fh, x + 3, y + 3, "P", ink);
        break;
    case AP_CMD_STYLE_BOLD:
        fb_ui_text(fb, fw, fh, x + 3, y + 3, "B", ink);
        fb_ui_text(fb, fw, fh, x + 4, y + 3, "B", ink);
        break;
    case AP_CMD_STYLE_ITALIC:
        fb_line(fb, fw, fh, x + 6, y + 2, x + 10, y + 2, 1, ink);
        fb_line(fb, fw, fh, x + 8, y + 2, x + 5, y + 11, 2, ink);
        fb_line(fb, fw, fh, x + 3, y + 11, x + 7, y + 11, 1, ink);
        break;
    case AP_CMD_STYLE_UNDER:
        fb_ui_text(fb, fw, fh, x + 3, y + 2, "U", ink);
        fb_fill_rect(fb, fw, fh, x + 3, y + 11, 8, 1, ink);
        break;
    case AP_CMD_ALIGN_LEFT:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 5, 7, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 8, 9, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 11, 6, 1, ink);
        break;
    case AP_CMD_ALIGN_CENTER:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 5, 6, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 3, y + 8, 8, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 11, 6, 1, ink);
        break;
    case AP_CMD_ALIGN_RIGHT:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 5, y + 5, 7, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 3, y + 8, 9, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 6, y + 11, 6, 1, ink);
        break;
    case AP_CMD_ALIGN_JUSTIFY:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 5, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 8, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 11, 10, 1, ink);
        break;
    case AP_CMD_LEAD_DEC:
    case AP_CMD_LEAD_INC:
        fb_fill_rect(fb, fw, fh, x + 2, y + 3, 7, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 8, 7, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 11, y + 2, 1, 9, acc);
        break;
    case AP_CMD_COLOR_CYCLE:
        fb_fill_rect(fb, fw, fh, x + 1, y + 2, 4, 10, red);
        fb_fill_rect(fb, fw, fh, x + 5, y + 2, 4, 10, grn);
        fb_fill_rect(fb, fw, fh, x + 9, y + 2, 4, 10, acc);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 2, 12, 10, 1, ink);
        break;
    case AP_CMD_TAG_HEADLINE:
        fb_fill_rect(fb, fw, fh, x + 1, y + 2, 12, 4, acc);
        fb_fill_rect(fb, fw, fh, x + 1, y + 8, 9, 2, ink);
        break;
    case AP_CMD_TAG_BODY:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 5, 10, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 8, 10, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 11, 7, 1, ink);
        break;
    case AP_CMD_TAG_QUOTE:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 10, 0xFFFAF6E8U);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 10, 10, 1, gld);
        fb_ui_text(fb, fw, fh, x + 4, y + 3, "\"", acc);
        break;
    case AP_CMD_BOX_FILL_CYCLE:
        fb_fill_rect(fb, fw, fh, x + 2, y + 2, 10, 10, gld);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 10, 10, 1, ink);
        break;
    case AP_CMD_BOX_BORDER_CYCLE:
        fb_stroke_rect(fb, fw, fh, x + 2, y + 2, 10, 10, 2, ink);
        break;

    /* ---- Insert & Export ---- */
    case AP_CMD_IMPORT_ANY:
    case AP_CMD_IMPORT_GFX:
    case AP_CMD_IMPORT_TEXT:
        fb_fill_rect(fb, fw, fh, x + 4, y + 1, 9, 12, wht);
        fb_stroke_rect(fb, fw, fh, x + 4, y + 1, 9, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 1, y + 6, 7, 2, grn);
        fb_line(fb, fw, fh, x + 5, y + 4, x + 8, y + 7, 1, grn);
        fb_line(fb, fw, fh, x + 5, y + 10, x + 8, y + 7, 1, grn);
        break;
    case AP_CMD_EXPORT_DT_IMG:
        fb_fill_rect(fb, fw, fh, x + 1, y + 1, 9, 12, sky);
        fb_stroke_rect(fb, fw, fh, x + 1, y + 1, 9, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 6, y + 6, 7, 2, acc);
        fb_line(fb, fw, fh, x + 10, y + 4, x + 13, y + 7, 1, acc);
        fb_line(fb, fw, fh, x + 10, y + 10, x + 13, y + 7, 1, acc);
        break;
    case AP_CMD_PAGE_ADD:
        fb_fill_rect(fb, fw, fh, x + 2, y + 1, 9, 12, wht);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 1, 9, 12, 1, ink);
        fb_fill_rect(fb, fw, fh, x + 5, y + 6, 5, 1, grn);
        fb_fill_rect(fb, fw, fh, x + 7, y + 4, 1, 5, grn);
        break;
    case AP_CMD_PAGE_SETUP:
        fb_fill_rect(fb, fw, fh, x + 2, y + 1, 10, 12, wht);
        fb_stroke_rect(fb, fw, fh, x + 2, y + 1, 10, 12, 1, ink);
        fb_stroke_rect(fb, fw, fh, x + 4, y + 3, 6, 8, 1, acc);
        break;
    case AP_CMD_BOX_ALTER:
        fb_fill_rect(fb, fw, fh, x + 2, y + 3, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 2, y + 9, 10, 2, ink);
        fb_fill_rect(fb, fw, fh, x + 4, y + 1, 3, 5, acc);
        fb_fill_rect(fb, fw, fh, x + 8, y + 7, 3, 5, red);
        break;
    case AP_CMD_SPELL_CHECK:
        /* ABC + green checkmark */
        fb_ui_text(fb, fw, fh, x + 1, y + 1, "A", ink);
        fb_line(fb, fw, fh, x + 5, y + 10, x + 8, y + 13, 2, grn);
        fb_line(fb, fw, fh, x + 8, y + 13, x + 13, y + 6, 2, grn);
        break;
    case AP_CMD_SPELL_TOGGLE_LIVE:
        /* Live red squiggle under text */
        fb_ui_text(fb, fw, fh, x + 3, y + 1, "U", ink);
        fb_wavy_underline(fb, fw, fh, x, x + 14, y, y + 14, x + 1, x + 13, y + 11, active ? 0xFFFFE066U : red);
        break;
    default:
        break;
    }
}

/* ==================== Top Tabbed Toolbars ==================== */

#define AP_TB_ROW_H 38

static void add_btn(ApApp *app, int x, int y, int w, int h, int cmd, int active, int is_tab, const char *label)
{
    if (app->btn_count >= AP_MAX_UI_BTNS) return;
    ApUiBtn *b = &app->btns[app->btn_count++];
    b->x = x; b->y = y; b->w = w; b->h = h;
    b->cmd = cmd; b->active = active; b->is_tab = is_tab; b->label = label;
}

static void draw_toolbar_row_file(ApApp *app, int y)
{
    int x = 6;
    struct { const char *lbl; int w; int cmd; int act; } items[] = {
        { "New",   38, AP_CMD_NEW, 0 },
        { "Open",  40, AP_CMD_OPEN, 0 },
        { "Save",  40, AP_CMD_SAVE, 0 },
        { "PDF",   38, AP_CMD_EXPORT_PDF_PAGE, 0 },
        { "DOCX",  42, AP_CMD_SAVE_DOCX, 0 },
        { "Cut",   36, AP_CMD_CUT, 0 },
        { "Copy",  40, AP_CMD_COPY, 0 },
        { "Paste", 44, AP_CMD_PASTE, 0 },
        { "Undo",  40, AP_CMD_UNDO, 0 },
        { "Z-",    30, AP_CMD_ZOOM_OUT, 0 },
        { "100%",  40, AP_CMD_VIEW_100, app->zoom_pct == 100 && app->fit_mode == 0 },
        { "Z+",    30, AP_CMD_ZOOM_IN, 0 },
        { "FW",    30, AP_CMD_VIEW_FIT_WIDTH, app->fit_mode == 1 },
        { "FP",    30, AP_CMD_VIEW_FIT_PAGE, app->fit_mode == 2 },
        { "Grid",  40, AP_CMD_TOGGLE_GRID, app->prefs.show_grid },
        { "Snap",  40, AP_CMD_TOGGLE_SNAP, app->prefs.snap_grid },
        { "Rul",   34, AP_CMD_TOGGLE_RULERS, app->prefs.show_rulers },
        { "Spell", 42, AP_CMD_SPELL_CHECK, app->dlg_kind == AP_DLG_SPELLER },
        { "Live",  38, AP_CMD_SPELL_TOGGLE_LIVE, app->prefs.live_spell }
    };
    size_t i;
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y, app->fb_w, AP_TB_ROW_H, 0xFFC8CED8U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y + AP_TB_ROW_H - 1, app->fb_w, 1, 0xFF6A7280U);
    for (i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (x + items[i].w > app->fb_w - 4) break;
        add_btn(app, x, y + 2, items[i].w, AP_TB_ROW_H - 5, items[i].cmd, items[i].act, 0, items[i].lbl);
        x += items[i].w + 3;
    }
}

static void draw_toolbar_row_tools(ApApp *app, int y)
{
    int x = 6;
    ApBox *sel = ap_doc_selected_box(&app->doc);
    struct { const char *lbl; int w; int cmd; int act; } items[] = {
        { "Ptr",   36, AP_CMD_TOOL_POINTER,  app->active_tool == AP_TOOL_POINTER },
        { "Text",  40, AP_CMD_TOOL_TEXT,     app->active_tool == AP_TOOL_TEXT },
        { "TBox",  40, AP_CMD_TOOL_BOX_TEXT, app->active_tool == AP_TOOL_BOX_TEXT },
        { "GBox",  40, AP_CMD_TOOL_BOX_GFX,  app->active_tool == AP_TOOL_BOX_GFX },
        { "Line",  38, AP_CMD_TOOL_LINE,     app->active_tool == AP_TOOL_LINE },
        { "Rect",  38, AP_CMD_TOOL_RECT,     app->active_tool == AP_TOOL_RECT },
        { "Oval",  38, AP_CMD_TOOL_OVAL,     app->active_tool == AP_TOOL_OVAL },
        { "Hand",  40, AP_CMD_TOOL_HAND,     app->active_tool == AP_TOOL_HAND },
        { "Mop",   36, AP_CMD_TOOL_MOP,      app->active_tool == AP_TOOL_MOP },
        { "Link",  38, AP_CMD_TOOL_LINK,     app->active_tool == AP_TOOL_LINK },
        { "Front", 44, AP_CMD_BOX_TO_FRONT,  0 },
        { "Back",  40, AP_CMD_BOX_TO_BACK,   0 },
        { "Clone", 44, AP_CMD_BOX_CLONE,     0 },
        { "Lock",  40, AP_CMD_BOX_LOCK,      sel ? sel->locked : 0 },
        { "Wrap",  40, AP_CMD_BOX_WRAP,      sel ? sel->wrap_around : 0 },
        { "Del",   36, AP_CMD_BOX_DELETE,    0 }
    };
    size_t i;
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y, app->fb_w, AP_TB_ROW_H, 0xFFC8CED8U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y + AP_TB_ROW_H - 1, app->fb_w, 1, 0xFF6A7280U);
    for (i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (x + items[i].w > app->fb_w - 4) break;
        add_btn(app, x, y + 2, items[i].w, AP_TB_ROW_H - 5, items[i].cmd, items[i].act, 0, items[i].lbl);
        x += items[i].w + 3;
    }
}

static void draw_toolbar_row_type(ApApp *app, int y)
{
    int x = 6;
    ApBox *sel = ap_doc_selected_box(&app->doc);
    uint8_t sf = sel ? sel->attr.style_flags : 0;
    uint8_t al = sel ? sel->align : AP_ALIGN_LEFT;
    struct { const char *lbl; int w; int cmd; int act; } items[] = {
        { "Fonts",  46, AP_CMD_FONT_PICKER,    0 },
        { "WBFont", 50, AP_CMD_FONT_WORKBENCH, 0 },
        { "TTF+",   38, AP_CMD_FONT_OPEN,      0 },
        { "Sz-",    32, AP_CMD_SIZE_DEC,       0 },
        { "Sz+",    32, AP_CMD_SIZE_INC,       0 },
        { "P",      26, AP_CMD_STYLE_PLAIN,    sf == 0 },
        { "B",      26, AP_CMD_STYLE_BOLD,     (sf & FW_STYLE_BOLD) != 0 },
        { "I",      26, AP_CMD_STYLE_ITALIC,   (sf & FW_STYLE_ITALIC) != 0 },
        { "U",      26, AP_CMD_STYLE_UNDER,    (sf & FW_STYLE_UNDERLINE) != 0 },
        { "L",      26, AP_CMD_ALIGN_LEFT,     al == AP_ALIGN_LEFT },
        { "C",      26, AP_CMD_ALIGN_CENTER,   al == AP_ALIGN_CENTER },
        { "R",      26, AP_CMD_ALIGN_RIGHT,    al == AP_ALIGN_RIGHT },
        { "J",      26, AP_CMD_ALIGN_JUSTIFY,  al == AP_ALIGN_JUSTIFY },
        { "Ld-",    32, AP_CMD_LEAD_DEC,       0 },
        { "Ld+",    32, AP_CMD_LEAD_INC,       0 },
        { "Col",    34, AP_CMD_COLOR_CYCLE,    0 },
        { "Head",   40, AP_CMD_TAG_HEADLINE,   sel && sel->style_tag == 1 },
        { "Body",   40, AP_CMD_TAG_BODY,       sel && sel->style_tag == 0 },
        { "Quote",  44, AP_CMD_TAG_QUOTE,      sel && sel->style_tag == 4 },
        { "Fill",   36, AP_CMD_BOX_FILL_CYCLE, 0 },
        { "Brd",    34, AP_CMD_BOX_BORDER_CYCLE, 0 }
    };
    size_t i;
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y, app->fb_w, AP_TB_ROW_H, 0xFFC8CED8U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y + AP_TB_ROW_H - 1, app->fb_w, 1, 0xFF6A7280U);
    for (i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (x + items[i].w > app->fb_w - 4) break;
        add_btn(app, x, y + 2, items[i].w, AP_TB_ROW_H - 5, items[i].cmd, items[i].act, 0, items[i].lbl);
        x += items[i].w + 3;
    }
}

static void draw_toolbar_row_insert(ApApp *app, int y)
{
    int x = 6;
    struct { const char *lbl; int w; int cmd; int act; } items[] = {
        { "+Text",   46, AP_CMD_BOX_NEW_TEXT,     0 },
        { "+Gfx",    42, AP_CMD_BOX_NEW_GFX,      0 },
        { "ImpDT",   48, AP_CMD_IMPORT_ANY,       0 },
        { "ImpGfx",  52, AP_CMD_IMPORT_GFX,       0 },
        { "ImpTxt",  52, AP_CMD_IMPORT_TEXT,      0 },
        { "PDFDoc",  52, AP_CMD_EXPORT_PDF_DOC,   0 },
        { "PDFPg",   48, AP_CMD_EXPORT_PDF_PAGE,  0 },
        { "PDFSel",  52, AP_CMD_EXPORT_PDF_SEL,   0 },
        { "Word",    42, AP_CMD_SAVE_DOCX,        0 },
        { "RTF",     36, AP_CMD_SAVE_RTF,         0 },
        { "ExpDT",   48, AP_CMD_EXPORT_DT_IMG,    0 },
        { "+Page",   46, AP_CMD_PAGE_ADD,         0 },
        { "Setup",   46, AP_CMD_PAGE_SETUP,       0 },
        { "Alter",   46, AP_CMD_BOX_ALTER,        0 }
    };
    size_t i;
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y, app->fb_w, AP_TB_ROW_H, 0xFFC8CED8U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, y + AP_TB_ROW_H - 1, app->fb_w, 1, 0xFF6A7280U);
    for (i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (x + items[i].w > app->fb_w - 4) break;
        add_btn(app, x, y + 2, items[i].w, AP_TB_ROW_H - 5, items[i].cmd, items[i].act, 0, items[i].lbl);
        x += items[i].w + 3;
    }
}

static void render_toolbars(ApApp *app)
{
    int y = 0, i;
    app->btn_count = 0;

    if (app->prefs.tabbed_toolbars) {
        /* Top tab strip (22 px) */
        static const char *const tab_lbls[AP_TAB_COUNT] = {
            "File & View", "Tools", "Typography", "Insert & Export"
        };
        static const int tab_cmds[AP_TAB_COUNT] = {
            AP_CMD_TB_TAB_FILE, AP_CMD_TB_TAB_TOOLS, AP_CMD_TB_TAB_TYPE, AP_CMD_TB_TAB_INSERT
        };
        int tx = 6;
        fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, 0, app->fb_w, 22, 0xFFA4AEBEU);
        fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, 21, app->fb_w, 1, 0xFF5A6270U);
        for (i = 0; i < AP_TAB_COUNT; i++) {
            int tw = (int)strlen(tab_lbls[i]) * 7 + 18;
            add_btn(app, tx, 2, tw, 20, tab_cmds[i], app->prefs.active_tab == i, 1, tab_lbls[i]);
            tx += tw + 3;
        }
        if (app->fb_w > tx + 64) {
            add_btn(app, app->fb_w - 58, 2, 52, 18, AP_CMD_TB_TABBED, 0, 0, "Stack");
        }
        y = 22;
        if (app->prefs.active_tab == AP_TAB_FILE) draw_toolbar_row_file(app, y);
        else if (app->prefs.active_tab == AP_TAB_TOOLS) draw_toolbar_row_tools(app, y);
        else if (app->prefs.active_tab == AP_TAB_TYPE) draw_toolbar_row_type(app, y);
        else draw_toolbar_row_insert(app, y);
        y += AP_TB_ROW_H;
    } else {
        if (app->prefs.show_tb_file)   { draw_toolbar_row_file(app, y);   y += AP_TB_ROW_H; }
        if (app->prefs.show_tb_tools)  { draw_toolbar_row_tools(app, y);  y += AP_TB_ROW_H; }
        if (app->prefs.show_tb_type)   { draw_toolbar_row_type(app, y);   y += AP_TB_ROW_H; }
        if (app->prefs.show_tb_insert) { draw_toolbar_row_insert(app, y); y += AP_TB_ROW_H; }
    }
    app->toolbar_h = y;

    /* Draw all toolbar buttons & tabs */
    for (i = 0; i < app->btn_count; i++) {
        const ApUiBtn *b = &app->btns[i];
        uint32_t fill;
        uint32_t fg = 0xFF141820U;
        if (b->is_tab) {
            fill = b->active ? 0xFFC8CED8U : 0xFF8C96A8U;
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, b->x, b->y, b->w, b->h, fill);
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, b->x, b->y, b->w, 1, 0xFFFFFFFFU);
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, b->x, b->y, 1, b->h, 0xFFFFFFFFU);
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, b->x + b->w - 1, b->y, 1, b->h, 0xFF4C5460U);
            if (b->active) {
                fb_fill_rect(app->fb, app->fb_w, app->fb_h, b->x + 1, b->y + 1, b->w - 2, 2, 0xFF1A5CC0U);
            } else {
                fg = 0xFF1E2430U;
            }
            {
                int lw = (int)strlen(b->label) * 7;
                int tx = b->x + (b->w - lw) / 2;
                int ty = b->y + (b->h - 8) / 2;
                fb_ui_text(app->fb, app->fb_w, app->fb_h, tx, ty, b->label, fg);
            }
        } else {
            fill = b->active ? 0xFF6B9BE0U : 0xFFDCE2EAU;
            if (b->active) fg = 0xFFFFFFFFU;
            fb_bevel_rect(app->fb, app->fb_w, app->fb_h, b->x, b->y, b->w, b->h, fill, b->active);
            if (b->h >= 30) {
                /* Icon-above-label button */
                draw_btn_icon(app->fb, app->fb_w, app->fb_h, b->x + (b->w - 14) / 2, b->y + 3, b->cmd, b->active);
                int lw = (int)strlen(b->label) * 7;
                int tx = b->x + (b->w - lw) / 2;
                fb_ui_text(app->fb, app->fb_w, app->fb_h, tx, b->y + b->h - 11, b->label, fg);
            } else {
                int lw = (int)strlen(b->label) * 7;
                int tx = b->x + (b->w - lw) / 2;
                int ty = b->y + (b->h - 8) / 2;
                fb_ui_text(app->fb, app->fb_w, app->fb_h, tx, ty, b->label, fg);
            }
        }
    }
}

/* ==================== Rulers & Status Bar ==================== */

static void render_rulers(ApApp *app, int ox, int oy)
{
    int top = app->toolbar_h;
    int step_x, step_y, i;
    if (!app->prefs.show_rulers) {
        app->ruler_h = 0;
        app->ruler_w = 0;
        return;
    }
    app->ruler_h = 18;
    app->ruler_w = 22;

    /* Corner box */
    fb_bevel_rect(app->fb, app->fb_w, app->fb_h, 0, top, app->ruler_w, app->ruler_h, 0xFFB8C0CCU, 0);
    fb_ui_text(app->fb, app->fb_w, app->fb_h, 4, top + 5, "in", 0xFF1A202CU);

    /* Horizontal ruler */
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, app->ruler_w, top, app->fb_w - app->ruler_w, app->ruler_h, 0xFFE6EAF0U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, app->ruler_w, top + app->ruler_h - 1, app->fb_w - app->ruler_w, 1, 0xFF6A7280U);
    step_x = ap_dp_to_px_x(app, 720); /* 1 inch X */
    if (step_x < 18) step_x = 18;
    for (i = 0; i <= 14; i++) {
        int rx = ox + (i * step_x);
        char nb[8];
        if (rx >= app->ruler_w && rx < app->fb_w) {
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, rx, top + 2, 1, 14, 0xFF283040U);
            snprintf(nb, sizeof(nb), "%d", i);
            fb_ui_text(app->fb, app->fb_w, app->fb_h, rx + 2, top + 3, nb, 0xFF283040U);
        }
        int half = rx + step_x / 2;
        if (half >= app->ruler_w && half < app->fb_w) {
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, half, top + 10, 1, 6, 0xFF5A6474U);
        }
    }
    if (app->mouse_x >= app->ruler_w && app->mouse_x < app->fb_w) {
        fb_fill_rect(app->fb, app->fb_w, app->fb_h, app->mouse_x, top, 1, app->ruler_h, 0xFFD01820U);
    }

    /* Vertical ruler */
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, top + app->ruler_h, app->ruler_w,
                 app->fb_h - top - app->ruler_h - app->status_h, 0xFFE6EAF0U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, app->ruler_w - 1, top + app->ruler_h, 1,
                 app->fb_h - top - app->ruler_h - app->status_h, 0xFF6A7280U);
    step_y = ap_dp_to_px_y(app, 720); /* 1 inch Y (handles AGA 2:1) */
    if (step_y < 14) step_y = 14;
    for (i = 0; i <= 16; i++) {
        int ry = oy + (i * step_y);
        char nb[8];
        if (ry >= top + app->ruler_h && ry < app->fb_h - app->status_h) {
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, 2, ry, 18, 1, 0xFF283040U);
            snprintf(nb, sizeof(nb), "%d", i);
            fb_ui_text(app->fb, app->fb_w, app->fb_h, 3, ry + 2, nb, 0xFF283040U);
        }
    }
    if (app->mouse_y >= top + app->ruler_h && app->mouse_y < app->fb_h - app->status_h) {
        fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, app->mouse_y, app->ruler_w, 1, 0xFFD01820U);
    }
}

static void render_scrollbars(ApApp *app, int ox, int oy, int pw, int ph)
{
    int view_x = app->ruler_w;
    int view_y = app->toolbar_h + app->ruler_h;
    int sb_w = 12;
    int view_w = app->fb_w - view_x - sb_w;
    int view_h = app->fb_h - view_y - app->status_h - sb_w;
    int content_w = pw + 40;
    int content_h = ph + 40;

    if (view_w < 60 || view_h < 60) return;

    /* Vertical scrollbar track (right edge) */
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, app->fb_w - sb_w, view_y, sb_w, view_h, 0xFFB0B8C4U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, app->fb_w - sb_w, view_y, 1, view_h, 0xFF6A7280U);
    {
        int thumb_h = (content_h > view_h) ? (view_h * view_h) / content_h : view_h - 4;
        int max_sc = content_h > view_h ? content_h - view_h : 1;
        int sc = app->scroll_y;
        int thumb_y;
        if (thumb_h < 22) thumb_h = 22;
        if (thumb_h > view_h - 4) thumb_h = view_h - 4;
        if (sc < 0) sc = 0;
        if (sc > max_sc) sc = max_sc;
        thumb_y = view_y + 2 + ((view_h - 4 - thumb_h) * sc) / max_sc;
        fb_bevel_rect(app->fb, app->fb_w, app->fb_h, app->fb_w - sb_w + 2, thumb_y, sb_w - 3, thumb_h, 0xFFDCE2EAU, 0);
    }

    /* Horizontal scrollbar track (bottom edge above status bar) */
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, view_x, view_y + view_h, view_w, sb_w, 0xFFB0B8C4U);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, view_x, view_y + view_h, view_w, 1, 0xFF6A7280U);
    {
        int thumb_w = (content_w > view_w) ? (view_w * view_w) / content_w : view_w - 4;
        int max_sc = content_w > view_w ? content_w - view_w : 1;
        int sc = app->scroll_x;
        int thumb_x;
        if (thumb_w < 22) thumb_w = 22;
        if (thumb_w > view_w - 4) thumb_w = view_w - 4;
        if (sc < 0) sc = 0;
        if (sc > max_sc) sc = max_sc;
        thumb_x = view_x + 2 + ((view_w - 4 - thumb_w) * sc) / max_sc;
        fb_bevel_rect(app->fb, app->fb_w, app->fb_h, thumb_x, view_y + view_h + 2, thumb_w, sb_w - 3, 0xFFDCE2EAU, 0);
    }

    /* Corner square */
    fb_bevel_rect(app->fb, app->fb_w, app->fb_h, app->fb_w - sb_w, view_y + view_h, sb_w, sb_w, 0xFFB8C0CCU, 0);
    (void)ox; (void)oy;
}

static void render_status_bar(ApApp *app)
{
    int sy = app->fb_h - app->status_h;
    int x = 6;
    int first_sb_btn = app->btn_count;
    int rx = app->fb_w - 6;
    char pbuf[384];
    static char s_zoom_lbl[16];
    static char s_dpi_lbl[20];
    const ApBox *sel = ap_doc_selected_box(&app->doc);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, sy, app->fb_w, app->status_h, 0xFFB8C0CCU);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, sy, app->fb_w, 1, 0xFF5A6270U);

    /* Professional Page 2.0 Page Number Navigator buttons */
    add_btn(app, x, sy + 3, 22, 18, AP_CMD_PAGE_FIRST, 0, 0, "|<"); x += 24;
    add_btn(app, x, sy + 3, 18, 18, AP_CMD_PAGE_PREV,  0, 0, "<");  x += 20;
    if (app->doc.edit_template == 1) snprintf(pbuf, sizeof(pbuf), "Tmpl:Odd");
    else if (app->doc.edit_template == 2) snprintf(pbuf, sizeof(pbuf), "Tmpl:Even");
    else snprintf(pbuf, sizeof(pbuf), "Pg %d/%d", app->doc.cur_page + 1, app->doc.page_count);
    fb_bevel_rect(app->fb, app->fb_w, app->fb_h, x, sy + 3, 66, 18, 0xFFFFFFFFU, 1);
    fb_ui_text(app->fb, app->fb_w, app->fb_h, x + 5, sy + 8, pbuf, 0xFF141820U);
    x += 68;
    add_btn(app, x, sy + 3, 18, 18, AP_CMD_PAGE_NEXT,  0, 0, ">");  x += 20;
    add_btn(app, x, sy + 3, 22, 18, AP_CMD_PAGE_LAST,  0, 0, ">|"); x += 28;

    /* Right-aligned interactive Zoom, DPI & UK Spell controls */
    if (app->prefs.aspect_2x) snprintf(s_dpi_lbl, sizeof(s_dpi_lbl), "%d/2:1", app->prefs.dpi);
    else snprintf(s_dpi_lbl, sizeof(s_dpi_lbl), "%ddpi", app->prefs.dpi);
    snprintf(s_zoom_lbl, sizeof(s_zoom_lbl), "%d%%", app->zoom_pct);

    if (rx - 220 > x) {
        int dw = (int)strlen(s_dpi_lbl) * 7 + 10;
        rx -= dw; add_btn(app, rx, sy + 3, dw, 18, AP_CMD_DPI_CYCLE, app->prefs.aspect_2x, 0, s_dpi_lbl); rx -= 4;
        rx -= 24; add_btn(app, rx, sy + 3, 24, 18, AP_CMD_VIEW_FIT_PAGE,  app->fit_mode == 2, 0, "FP"); rx -= 2;
        rx -= 24; add_btn(app, rx, sy + 3, 24, 18, AP_CMD_VIEW_FIT_WIDTH, app->fit_mode == 1, 0, "FW"); rx -= 4;
        rx -= 18; add_btn(app, rx, sy + 3, 18, 18, AP_CMD_ZOOM_IN,  0, 0, "+"); rx -= 2;
        rx -= 40; add_btn(app, rx, sy + 3, 40, 18, AP_CMD_VIEW_100, app->zoom_pct == 100 && app->fit_mode == 0, 0, s_zoom_lbl); rx -= 2;
        rx -= 18; add_btn(app, rx, sy + 3, 18, 18, AP_CMD_ZOOM_OUT, 0, 0, "-"); rx -= 6;
    }
    if (rx - 98 > x) {
        rx -= 30; add_btn(app, rx, sy + 3, 30, 18, AP_CMD_SPELL_CHECK, app->dlg_kind == AP_DLG_SPELLER, 0, "Chk"); rx -= 2;
        rx -= 58; add_btn(app, rx, sy + 3, 58, 18, AP_CMD_SPELL_TOGGLE_LIVE, app->prefs.live_spell, 0,
                          app->prefs.live_spell ? "UK:Live" : "UK:Post"); rx -= 6;
    }

    /* Draw all status bar buttons we just appended */
    {
        int i;
        for (i = first_sb_btn; i < app->btn_count; i++) {
            const ApUiBtn *b = &app->btns[i];
            uint32_t bg = b->active ? 0xFF6B9BE0U : 0xFFDCE2EAU;
            uint32_t fg = b->active ? 0xFFFFFFFFU : 0xFF141820U;
            fb_bevel_rect(app->fb, app->fb_w, app->fb_h, b->x, b->y, b->w, b->h, bg, b->active);
            int lw = (int)strlen(b->label) * 7;
            fb_ui_text(app->fb, app->fb_w, app->fb_h, b->x + (b->w - lw) / 2, b->y + 5, b->label, fg);
        }
    }

    if (sel) {
        snprintf(pbuf, sizeof(pbuf), "Box#%u %s %.1f\"x%.1f\" | %s %dpt | U%d | %s",
                 (unsigned)sel->id,
                 sel->type == AP_BOX_TEXT ? "Text" : sel->type == AP_BOX_GRAPHIC ? "Gfx" :
                 sel->type == AP_BOX_OVAL ? "Oval" : sel->type == AP_BOX_LINE ? "Line" : "Rect",
                 sel->w / 720.0, sel->h / 720.0,
                 fw_fonts_name(sel->attr.font_id), sel->attr.size_pt,
                 app->prefs.clip_unit, app->status_msg);
    } else {
        snprintf(pbuf, sizeof(pbuf), "Clip U%d | Fonts:%d | %s",
                 app->prefs.clip_unit, fw_fonts_count(), app->status_msg);
    }
    /* Clip status text so it never overlaps right-side zoom controls */
    {
        int max_chars = (rx - x) / 7;
        if (max_chars > 0) {
            if ((int)strlen(pbuf) > max_chars) pbuf[max_chars] = '\0';
            fb_ui_text(app->fb, app->fb_w, app->fb_h, x, sy + 8, pbuf, 0xFF141820U);
        }
    }
}

/* ==================== Modal Dialogs ==================== */

static void render_dialog(ApApp *app)
{
    int dw = 420, dh = 240, dx, dy;
    const char *title = "AiPage 2.0";
    char line[320];

    if (app->dlg_kind == AP_DLG_NONE) return;
    if (app->dlg_kind == AP_DLG_FONT_PICKER) { dw = 460; dh = 310; title = "Font Picker (TTF / OTF / Intellifont / Workbench)"; }
    else if (app->dlg_kind == AP_DLG_SPELLER){ dw = 460; dh = 260; title = "UK English Spell Checker"; }
    else if (app->dlg_kind == AP_DLG_ABOUT)  { dw = 440; dh = 230; title = "About AiPage 2.0"; }
    else if (app->dlg_kind == AP_DLG_HELP)   { dw = 480; dh = 290; title = "AiPage 2.0 Quick Reference"; }
    else if (app->dlg_kind == AP_DLG_INFO)   { dw = 420; dh = 220; title = "Document Information"; }
    else if (app->dlg_kind == AP_DLG_PAGE_SETUP) { dw = 420; dh = 220; title = "Page Setup (Cols / Margins)"; }
    else if (app->dlg_kind == AP_DLG_BOX_ALTER)  { dw = 420; dh = 220; title = "Alter Active Box"; }
    else if (app->dlg_kind == AP_DLG_GOTO)   { dw = 340; dh = 130; title = "Go To Page"; }
    else if (app->dlg_kind == AP_DLG_FIND)   { dw = 400; dh = 140; title = "Find Text in Document"; }
    else { dw = 440; dh = 140; title = "Enter File Path"; }

    dx = (app->fb_w - dw) / 2;
    dy = (app->fb_h - dh) / 2;
    if (dx < 8) dx = 8;
    if (dy < 8) dy = 8;

    /* Shadow + Window frame */
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, dx + 6, dy + 6, dw, dh, 0xFF3A404AU);
    fb_bevel_rect(app->fb, app->fb_w, app->fb_h, dx, dy, dw, dh, 0xFFD4DAE4U, 0);
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, dx + 2, dy + 2, dw - 4, 22, 0xFF1A4684U);
    fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 10, dy + 9, title, 0xFFFFFFFFU);

    if (app->dlg_kind == AP_DLG_FONT_PICKER) {
        int i, cnt = fw_fonts_count(), max_vis = 12;
        int start = app->dlg_scroll;
        if (start < 0) start = 0;
        for (i = 0; i < max_vis && start + i < cnt; i++) {
            FwFontInfo fi;
            int idx = start + i;
            int ry = dy + 32 + i * 19;
            int is_sel = (idx == app->dlg_sel_idx);
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, dx + 12, ry, dw - 24, 18,
                         is_sel ? 0xFF1A5CC0U : 0xFFFFFFFFU);
            if (fw_fonts_get_info(idx, &fi)) {
                snprintf(line, sizeof(line), "[%s] %-30s (%d glyphs)",
                         fw_fonts_kind_tag(fi.kind), fi.name, fi.num_glyphs);
                fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, ry + 5, line,
                           is_sel ? 0xFFFFFFFFU : 0xFF141820U);
            }
        }
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 14, dy + dh - 26,
                   "Up/Down: Select | Enter: Apply | W: WB Font | Esc: Close", 0xFF283040U);
    } else if (app->dlg_kind == AP_DLG_SPELLER) {
        const char *uk_hint = app->spell_has_hit ? ap_spell_us_to_uk(app->spell_hit.word) : NULL;
        int i;
        snprintf(line, sizeof(line), "Not in UK dictionary: \"%s\" (Page %d, Box #%u)",
                 app->spell_hit.word, app->spell_hit.page_idx + 1, (unsigned)app->spell_hit.box_id);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 36, line, 0xFFB01818U);
        if (uk_hint) {
            snprintf(line, sizeof(line), "British English spelling preferred: \"%s\"", uk_hint);
            fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 54, line, 0xFF1A4684U);
        } else {
            snprintf(line, sizeof(line), "Mode: %s | UK Dict: %d words",
                     app->prefs.live_spell ? "Live (in-work)" : "Post-work (manual)",
                     ap_spell_dict_count());
            fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 54, line, 0xFF3A4454U);
        }
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 78, "Suggestions (press 1-5 to replace):", 0xFF141820U);
        if (app->spell_hit.sugg_count == 0) {
            fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 24, dy + 98, "(No suggestions found)", 0xFF5A6474U);
        } else {
            for (i = 0; i < app->spell_hit.sugg_count && i < 5; i++) {
                int ry = dy + 96 + i * 22;
                fb_fill_rect(app->fb, app->fb_w, app->fb_h, dx + 16, ry, dw - 32, 19,
                             i == 0 ? 0xFFE6F0FFU : 0xFFFFFFFFU);
                snprintf(line, sizeof(line), "  [%d]  %s", i + 1, app->spell_hit.suggs[i]);
                fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 20, ry + 5, line, 0xFF141820U);
            }
        }
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 14, dy + dh - 26,
                   "1-5: Replace | I: Ignore | L: Learn | N: Next | Esc: Close", 0xFF1A4684U);
    } else if (app->dlg_kind == AP_DLG_ABOUT) {
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 40, "AiPage 2.0 - Amiga 68060 Desktop Publishing", 0xFF1A3A6CU);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 60, "Inspired by Gold Disk Professional Page 2.0", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 84, "- Tabbed top toolbars & toolbar.library v47 menus", 0xFF283040U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 102, "- TrueType, OpenType, Intellifont & Workbench fonts", 0xFF283040U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 120, "- Amiga IFF Clipboard & DataTypes import/export", 0xFF283040U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 138, "- Native IFF AIPG, PDF 1.4, Word .docx & UK Speller", 0xFF283040U);
        snprintf(line, sizeof(line), "- Full ARexx Host Port: %s (60+ commands)",
                 app->rexx_port_name[0] ? app->rexx_port_name : "AIPAGE.1");
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 156, line, 0xFF283040U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 178, "Built with m68k-amigaos-gcc (-m68060 -m68881)", 0xFF4A5464U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + dh - 26, "Press Enter or Esc to close", 0xFF1A4684U);
    } else if (app->dlg_kind == AP_DLG_HELP) {
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 38, "Tools: Ptr=Move/Resize, Text=Edit Block, TBox/GBox=Draw", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 58, "Double-click any Text Box to type directly on the page.", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 78, "Link Tool: Click source Text Box, then target Text Box.", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 98, "Tabs: Switch File&View / Tools / Typography / Insert.", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 118, "Export: PDF (Doc/Page/Selection), Word .docx, RTF, DT.", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 138, "Fonts: Load .ttf/.otf/.type/.otag or Amiga WB .font.", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 158, "UK Spell: Toggle UK:Live / UK:Post or click Spell/Chk.", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 178, "ARexx: Project -> Run ARexx Macro... (Port: AIPAGE.1)", 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + dh - 26, "Press Enter or Esc to close", 0xFF1A4684U);
    } else if (app->dlg_kind == AP_DLG_INFO) {
        int p, total_boxes = 0, text_boxes = 0, gfx_boxes = 0;
        for (p = 0; p < app->doc.page_count; p++) {
            int j;
            total_boxes += app->doc.pages[p].box_count;
            for (j = 0; j < app->doc.pages[p].box_count; j++) {
                if (app->doc.pages[p].boxes[j].type == AP_BOX_TEXT) text_boxes++;
                else if (app->doc.pages[p].boxes[j].type == AP_BOX_GRAPHIC) gfx_boxes++;
            }
        }
        snprintf(line, sizeof(line), "File: %s", app->doc.filename);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 42, line, 0xFF141820U);
        snprintf(line, sizeof(line), "Pages: %d (Active: %d) | Columns: %d",
                 app->doc.page_count, app->doc.cur_page + 1, ap_doc_active_page_c(&app->doc)->columns);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 64, line, 0xFF141820U);
        snprintf(line, sizeof(line), "Boxes: %d total (%d Text, %d Graphic)", total_boxes, text_boxes, gfx_boxes);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 86, line, 0xFF141820U);
        snprintf(line, sizeof(line), "Loaded Fonts: %d (Bitmap / WB / TTF / OTF / IF)", fw_fonts_count());
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 108, line, 0xFF141820U);
        snprintf(line, sizeof(line), "UK Spell: %s (%d dict words)",
                 app->prefs.live_spell ? "Live (in-work)" : "Post-work (manual)", ap_spell_dict_count());
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 130, line, 0xFF141820U);
        snprintf(line, sizeof(line), "ARexx Host Port: %s",
                 app->rexx_port_name[0] ? app->rexx_port_name : "AIPAGE.1");
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 152, line, 0xFF1A4684U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + dh - 26, "Press Enter or Esc to close", 0xFF1A4684U);
    } else if (app->dlg_kind == AP_DLG_PAGE_SETUP) {
        const ApPage *pg = ap_doc_active_page_c(&app->doc);
        snprintf(line, sizeof(line), "Page Size: %.2f\" x %.2f\" (Letter/A4: press L/A)",
                 pg->width_dp / 720.0, pg->height_dp / 720.0);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 44, line, 0xFF141820U);
        snprintf(line, sizeof(line), "Columns: %d (press 1..6) | Gutter: %.2f\"", pg->columns, pg->gutter_dp / 720.0);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 72, line, 0xFF141820U);
        snprintf(line, sizeof(line), "Margins: L=%.2f\" R=%.2f\" T=%.2f\" B=%.2f\"",
                 pg->margin_l / 720.0, pg->margin_r / 720.0, pg->margin_t / 720.0, pg->margin_b / 720.0);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 100, line, 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + dh - 26, "1-6: Cols | L: Letter | A: A4 | Enter/Esc: Done", 0xFF1A4684U);
    } else if (app->dlg_kind == AP_DLG_BOX_ALTER) {
        const ApBox *b = ap_doc_selected_box(&app->doc);
        if (b) {
            snprintf(line, sizeof(line), "Box #%u | X=%.2f\" Y=%.2f\" W=%.2f\" H=%.2f\"",
                     (unsigned)b->id, b->x / 720.0, b->y / 720.0, b->w / 720.0, b->h / 720.0);
            fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 44, line, 0xFF141820U);
            snprintf(line, sizeof(line), "Border: %.1fpt (%s) | Fill: %s",
                     b->border_w / 10.0, ap_color_name(b->border_col), ap_color_name(b->fill_col));
            fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 72, line, 0xFF141820U);
            snprintf(line, sizeof(line), "Locked: %s | Text Wrap: %s",
                     b->locked ? "Yes" : "No", b->wrap_around ? "Yes" : "No");
            fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + 100, line, 0xFF141820U);
        }
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 18, dy + dh - 26, "B: Border | F: Fill | L: Lock | W: Wrap | Enter: OK", 0xFF1A4684U);
    } else {
        /* Text input prompt */
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 40, "Value / Path:", 0xFF141820U);
        fb_bevel_rect(app->fb, app->fb_w, app->fb_h, dx + 16, dy + 58, dw - 32, 24, 0xFFFFFFFFU, 1);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 22, dy + 66, app->dlg_input, 0xFF141820U);
        fb_ui_text(app->fb, app->fb_w, app->fb_h, dx + 16, dy + dh - 26, "Enter: Confirm | Esc: Cancel", 0xFF1A4684U);
    }
}

/* ==================== Full Workspace Renderer ==================== */

static uint32_t *s_cache_fb = NULL;
static int s_cache_w = 0, s_cache_h = 0, s_cache_valid = 0;
static int s_c_page = -1, s_c_zoom = 0, s_c_sx = 0, s_c_sy = 0, s_c_tool = -1, s_c_tb = -1;
static int s_c_rulers = -1, s_c_guides = -1, s_c_grid = -1, s_c_tmpl = -1, s_c_boxes = -1;
static uint32_t s_c_sel = 0;
static int s_c_text_edit = 0, s_c_caret = -1, s_c_anchor = -1, s_c_drag_moved = 0;
static uint32_t s_c_hash = 0;

void ap_render_app(ApApp *app)
{
    const ApPage *pg;
    int ox, oy, pw, ph, i;
    int view_x, view_y, view_x1, view_y1;
    int fast_hit = 0;

    if (!app || app->win_w < 160 || app->win_h < 120) return;
    if (!app->fb || app->fb_w != app->win_w || app->fb_h != app->win_h) {
        free(app->fb);
        app->fb = (uint32_t *)malloc((size_t)app->win_w * (size_t)app->win_h * sizeof(uint32_t));
        app->fb_w = app->win_w;
        app->fb_h = app->win_h;
        if (!app->fb) return;
    }

    app->status_h = 24;
    if (app->fit_mode != 0) ap_compute_fit_zoom(app);

    pg = ap_doc_active_page_c(&app->doc);
    int cur_boxes = pg ? pg->box_count : 0;
    uint32_t ghash = (uint32_t)cur_boxes;
    if (pg && !app->drag.active) {
        for (i = 0; i < pg->box_count; i++) {
            const ApBox *b = &pg->boxes[i];
            ghash = ghash * 1315423911u ^ (uint32_t)b->x ^ ((uint32_t)b->y << 8) ^ ((uint32_t)b->w << 16) ^ ((uint32_t)b->h << 24) ^ (uint32_t)b->text_len ^ ((uint32_t)b->selected << 31);
        }
    }
    if (!app->drag.active && s_c_drag_moved) { s_cache_valid = 0; s_c_drag_moved = 0; }
    if (app->drag.active && (app->drag.mode == 1 || app->drag.mode == 2)) s_c_drag_moved = 1;
    int can_fast = (app->dlg_kind == AP_DLG_NONE && s_cache_valid && s_cache_fb &&
                    (app->drag.active || ghash == s_c_hash) &&
                    s_cache_w == app->fb_w && s_cache_h == app->fb_h &&
                    s_c_page == app->doc.cur_page && s_c_zoom == app->zoom_pct &&
                    s_c_sx == app->scroll_x && s_c_sy == app->scroll_y &&
                    s_c_tool == app->active_tool && s_c_tb == app->prefs.active_tab &&
                    s_c_rulers == app->prefs.show_rulers && s_c_guides == app->prefs.show_guides &&
                    s_c_grid == app->prefs.show_grid && s_c_tmpl == app->doc.edit_template &&
                    s_c_boxes == cur_boxes && s_c_sel == app->doc.sel_box_id &&
                    s_c_text_edit == app->doc.text_edit_active &&
                    s_c_caret == app->doc.caret_pos && s_c_anchor == app->doc.sel_anchor &&
                    (app->drag.active ? (app->drag.mode == 1 || app->drag.mode == 2 || app->drag.mode == 3 || app->drag.mode == 8) : 1));
    if (can_fast) {
        gpu_blit_full(s_cache_fb, app->fb, app->fb_w, app->fb_h);
        ap_page_origin_px(app, &ox, &oy);
        pw = pg ? ap_dp_to_px_x(app, pg->width_dp) : 600;
        ph = pg ? ap_dp_to_px_y(app, pg->height_dp) : 800;
        fast_hit = 1;
        goto draw_overlays;
    }

    /* Clear pasteboard */
    fb_fill_rect(app->fb, app->fb_w, app->fb_h, 0, 0, app->fb_w, app->fb_h, 0xFF6E7888U);

    /* Top tabbed toolbars */
    render_toolbars(app);
    app->ruler_h = app->prefs.show_rulers ? 18 : 0;
    app->ruler_w = app->prefs.show_rulers ? 22 : 0;

    pg = ap_doc_active_page_c(&app->doc);
    ap_clamp_scroll(app);
    ap_page_origin_px(app, &ox, &oy);
    pw = pg ? ap_dp_to_px_x(app, pg->width_dp) : 600;
    ph = pg ? ap_dp_to_px_y(app, pg->height_dp) : 800;

    view_x  = app->ruler_w;
    view_y  = app->toolbar_h + app->ruler_h;
    view_x1 = app->fb_w - 12;
    view_y1 = app->fb_h - app->status_h - 12;

    /* Paper drop shadow + white sheet */
    fb_fill_rect(app->fb, app->fb_w, app->fb_h,
                 (ox + 6 > view_x ? ox + 6 : view_x), (oy + 6 > view_y ? oy + 6 : view_y),
                 pw, ph, 0xFF444C58U);
    {
        int sx0 = ox > view_x ? ox : view_x;
        int sy0 = oy > view_y ? oy : view_y;
        int sx1 = ox + pw < view_x1 ? ox + pw : view_x1;
        int sy1 = oy + ph < view_y1 ? oy + ph : view_y1;
        if (sx1 > sx0 && sy1 > sy0) {
            fb_fill_rect(app->fb, app->fb_w, app->fb_h, sx0, sy0, sx1 - sx0, sy1 - sy0,
                         app->doc.edit_template ? 0xFFFAF6E8U : 0xFFFFFFFFU);
        }
        fb_stroke_rect(app->fb, app->fb_w, app->fb_h, ox, oy, pw, ph, 1, 0xFF28303CU);
    }

    /* Non-printing grid & column guides */
    if (pg && app->prefs.show_grid && app->prefs.grid_dp > 0) {
        int gx, gy;
        for (gy = pg->margin_t; gy <= pg->height_dp - pg->margin_b; gy += app->prefs.grid_dp) {
            int py = oy + ap_dp_to_px_y(app, gy);
            if (py < view_y || py >= view_y1) continue;
            for (gx = pg->margin_l; gx <= pg->width_dp - pg->margin_r; gx += app->prefs.grid_dp) {
                int px = ox + ap_dp_to_px_x(app, gx);
                if (px >= view_x && px < view_x1) fb_put(app->fb, app->fb_w, app->fb_h, px, py, 0xFFC8D2E0U);
            }
        }
    }
    if (pg && app->prefs.show_guides) {
        int ml = ox + ap_dp_to_px_x(app, pg->margin_l);
        int mr = ox + ap_dp_to_px_x(app, pg->width_dp - pg->margin_r);
        int mt = oy + ap_dp_to_px_y(app, pg->margin_t);
        int mb = oy + ap_dp_to_px_y(app, pg->height_dp - pg->margin_b);
        fb_dashed_hline(app->fb, app->fb_w, app->fb_h, ml > view_x ? ml : view_x, mr < view_x1 ? mr : view_x1, mt, 0xFF88A8D8U);
        fb_dashed_hline(app->fb, app->fb_w, app->fb_h, ml > view_x ? ml : view_x, mr < view_x1 ? mr : view_x1, mb, 0xFF88A8D8U);
        fb_dashed_vline(app->fb, app->fb_w, app->fb_h, ml, mt > view_y ? mt : view_y, mb < view_y1 ? mb : view_y1, 0xFF88A8D8U);
        fb_dashed_vline(app->fb, app->fb_w, app->fb_h, mr, mt > view_y ? mt : view_y, mb < view_y1 ? mb : view_y1, 0xFF88A8D8U);
        if (pg->columns > 1) {
            int32_t content_w = pg->width_dp - pg->margin_l - pg->margin_r;
            int32_t col_w = (content_w - (pg->columns - 1) * pg->gutter_dp) / pg->columns;
            for (i = 0; i < pg->columns - 1; i++) {
                int32_t g0 = pg->margin_l + (i + 1) * col_w + i * pg->gutter_dp;
                int32_t g1 = g0 + pg->gutter_dp;
                int x0 = ox + ap_dp_to_px_x(app, g0);
                int x1 = ox + ap_dp_to_px_x(app, g1);
                if (x0 >= view_x && x0 < view_x1)
                    fb_dashed_vline(app->fb, app->fb_w, app->fb_h, x0, mt > view_y ? mt : view_y, mb < view_y1 ? mb : view_y1, 0xFFA4C8E8U);
                if (x1 >= view_x && x1 < view_x1)
                    fb_dashed_vline(app->fb, app->fb_w, app->fb_h, x1, mt > view_y ? mt : view_y, mb < view_y1 ? mb : view_y1, 0xFFA4C8E8U);
            }
        }
    }

    /* Template overlay when viewing body page */
    if (pg && app->doc.edit_template == 0 && pg->show_template) {
        const ApPage *tmpl = ((app->doc.cur_page + 1) & 1) ? &app->doc.tmpl_odd : &app->doc.tmpl_even;
        for (i = 0; i < tmpl->box_count; i++) {
            draw_box_clipped(app->fb, app->fb_w, app->fb_h, view_x, view_y, view_x1, view_y1,
                             &tmpl->boxes[i], ox, oy, ap_eff_dpi_x(app), ap_eff_dpi_y(app), app->zoom_pct,
                             app->doc.cur_page + 1, 0, 0, 0, -1, 0);
        }
    }

    /* Active page boxes */
    if (pg) {
        int show_spell = app->prefs.live_spell || app->spell_marks_active;
        for (i = 0; i < pg->box_count; i++) {
            const ApBox *b = &pg->boxes[i];
            int is_sel = (b->id == app->doc.sel_box_id) || b->selected;
            draw_box_clipped(app->fb, app->fb_w, app->fb_h, view_x, view_y, view_x1, view_y1,
                             b, ox, oy, ap_eff_dpi_x(app), ap_eff_dpi_y(app), app->zoom_pct,
                             app->doc.cur_page + 1, is_sel,
                             is_sel && app->doc.text_edit_active,
                             app->doc.caret_pos, app->doc.sel_anchor, show_spell);
        }
    }

    if (!s_cache_fb || s_cache_w != app->fb_w || s_cache_h != app->fb_h) {
        free(s_cache_fb);
        s_cache_fb = (uint32_t *)malloc((size_t)app->fb_w * (size_t)app->fb_h * sizeof(uint32_t));
        s_cache_w = app->fb_w; s_cache_h = app->fb_h;
    }
    if (s_cache_fb && !app->drag.active) {
        gpu_blit_full(app->fb, s_cache_fb, app->fb_w, app->fb_h);
        s_cache_valid = 1;
        s_c_page = app->doc.cur_page; s_c_zoom = app->zoom_pct;
        s_c_sx = app->scroll_x; s_c_sy = app->scroll_y;
        s_c_tool = app->active_tool; s_c_tb = app->prefs.active_tab;
        s_c_rulers = app->prefs.show_rulers; s_c_guides = app->prefs.show_guides;
        s_c_grid = app->prefs.show_grid; s_c_tmpl = app->doc.edit_template;
        s_c_boxes = cur_boxes; s_c_sel = app->doc.sel_box_id;
        s_c_text_edit = app->doc.text_edit_active;
        s_c_caret = app->doc.caret_pos; s_c_anchor = app->doc.sel_anchor; s_c_hash = ghash;
    } else if (app->drag.active && (app->drag.mode == 4 || app->drag.mode == 5 || app->drag.mode == 6 || app->drag.mode == 7)) {
        s_cache_valid = 0;
    }

draw_overlays:
    /* Live interactive drag previews (move, resize, rubberband create, marquee area select) */
    if (app->drag.active && (app->drag.mode == 1 || app->drag.mode == 2) && pg && fast_hit) {
        for (i = 0; i < pg->box_count; i++) {
            const ApBox *b = &pg->boxes[i];
            if ((b->selected || b->id == app->doc.sel_box_id)) {
                int bx = ox + ap_dp_to_px_x(app, b->x);
                int by = oy + ap_dp_to_px_y(app, b->y);
                int bw = ap_dp_to_px_x(app, b->w);
                int bh = ap_dp_to_px_y(app, b->h);
                if (bw < 0) { bx += bw; bw = -bw; }
                if (bh < 0) { by += bh; bh = -bh; }
                fb_stroke_rect(app->fb, app->fb_w, app->fb_h, bx, by, bw > 2 ? bw : 2, bh > 2 ? bh : 2, 2, 0xFF1A62D8U);
            }
        }
    } else if (app->drag.active && (app->drag.mode == 3 || app->drag.mode == 8)) {
        int rx = ox + ap_dp_to_px_x(app, app->drag.cur_x);
        int ry = oy + ap_dp_to_px_y(app, app->drag.cur_y);
        int rw = ap_dp_to_px_x(app, app->drag.cur_w);
        int rh = ap_dp_to_px_y(app, app->drag.cur_h);
        if (rw < 0) { rx += rw; rw = -rw; }
        if (rh < 0) { ry += rh; rh = -rh; }
        fb_stroke_rect(app->fb, app->fb_w, app->fb_h, rx, ry, rw > 2 ? rw : 2, rh > 2 ? rh : 2, 1,
                       app->drag.mode == 8 ? 0xFF2288FFU : 0xFF1A62D8U);
    }

    render_rulers(app, ox, oy);
    render_scrollbars(app, ox, oy, pw, ph);
    render_status_bar(app);
    render_dialog(app);
    if (app->dlg_kind == AP_DLG_NONE) {
        for (int bi = app->btn_count - 1; bi >= 0; bi--) {
            const ApUiBtn *b = &app->btns[bi];
            if (b->label && b->label[0] &&
                app->mouse_x >= b->x && app->mouse_x < b->x + b->w &&
                app->mouse_y >= b->y && app->mouse_y < b->y + b->h) {
                const char *tip = b->label;
                switch (b->cmd) {
                case AP_CMD_NEW:              tip = "New Document"; break;
                case AP_CMD_OPEN:             tip = "Open Document (File Browser)"; break;
                case AP_CMD_SAVE:             tip = "Save Document"; break;
                case AP_CMD_EXPORT_PDF_PAGE:  tip = "Export Page to PDF"; break;
                case AP_CMD_SAVE_DOCX:        tip = "Export to DOCX"; break;
                case AP_CMD_CUT:              tip = "Cut Selection (Ctrl+X)"; break;
                case AP_CMD_COPY:             tip = "Copy Selection (Ctrl+C)"; break;
                case AP_CMD_PASTE:            tip = "Paste from Clipboard (Ctrl+V)"; break;
                case AP_CMD_UNDO:             tip = "Undo Last Change (Ctrl+Z)"; break;
                case AP_CMD_ZOOM_OUT:         tip = "Zoom Out (-)"; break;
                case AP_CMD_ZOOM_IN:          tip = "Zoom In (+)"; break;
                case AP_CMD_VIEW_100:         tip = "Actual Size (100%)"; break;
                case AP_CMD_VIEW_FIT_WIDTH:   tip = "Fit Page Width"; break;
                case AP_CMD_VIEW_FIT_PAGE:    tip = "Fit Full Page"; break;
                case AP_CMD_SPELL_CHECK:      tip = "Spell Check Document (Red Underline)"; break;
                case AP_CMD_SPELL_TOGGLE_LIVE:tip = "Toggle Live Red-Underline Spell Check"; break;
                case AP_CMD_TB_TABBED:        tip = "Toggle Tabbed / Stacked Toolbars"; break;
                case AP_CMD_PAGE_FIRST:       tip = "First Page"; break;
                case AP_CMD_PAGE_PREV:        tip = "Previous Page"; break;
                case AP_CMD_PAGE_NEXT:        tip = "Next Page"; break;
                case AP_CMD_PAGE_LAST:        tip = "Last Page"; break;
                case AP_CMD_DPI_CYCLE:        tip = "Cycle Display DPI"; break;
                default: break;
                }
                int tw = (int)strlen(tip) * 8 + 12;
                int th = 18;
                int tx = app->mouse_x + 12;
                int ty = b->y + b->h + 4;
                if (tx + tw > app->fb_w - 4) tx = app->fb_w - tw - 4;
                if (tx < 4) tx = 4;
                if (ty + th > app->fb_h - 4) ty = b->y - th - 4;
                if (ty < 4) ty = 4;
                fb_fill_rect(app->fb, app->fb_w, app->fb_h, tx, ty, tw, th, 0xFFFFF8D0U);
                fb_stroke_rect(app->fb, app->fb_w, app->fb_h, tx, ty, tw, th, 1, 0xFF333333U);
                fb_ui_text(app->fb, app->fb_w, app->fb_h, tx + 6, ty + 5, tip, 0xFF101010U);
                break;
            }
        }
    }
    app->dirty_render = 0;
}
