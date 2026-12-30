#include "aix_disp_out.h"
#include "bp_font_cp437.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void aix_x11wl_read_prefs(aix_x11wl_prefs_t *out) {
    if (!out) return;
    out->x11_mode = AIX_DISP_SCALED;
    out->wl_mode  = AIX_DISP_SCALED;
    out->x11_x64  = 0;
    out->wl_x64   = 0;
    out->glx_x64  = 0;

    uint32_t magic = amiga_mesa_rd(PV_MESA_MAGIC);
    if (magic == PV_MESA_MAGIC_VAL) {
        uint32_t cfg = amiga_mesa_rd(PV_MESA_X11WL_CFG);
        if (cfg != 0U) {
            out->x11_x64  = (cfg & MESA_X11WL_X11_X64) ? 1 : 0;
            out->wl_x64   = (cfg & MESA_X11WL_WL_X64) ? 1 : 0;
            out->x11_mode = (int)((cfg >> MESA_X11WL_X11_MODE_SH) & MESA_X11WL_MODE_MASK);
            out->wl_mode  = (int)((cfg >> MESA_X11WL_WL_MODE_SH) & MESA_X11WL_MODE_MASK);
            out->glx_x64  = (cfg & MESA_X11WL_GLX_X64) ? 1 : 0;
            if (out->x11_mode > 2) out->x11_mode = AIX_DISP_SCALED;
            if (out->wl_mode > 2)  out->wl_mode  = AIX_DISP_SCALED;
            return;
        }
    }
    FILE *f = fopen("/sys/Prefs/Env-Archive/Sys/x11wayland.ini", "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "x11_mode=", 9) == 0) out->x11_mode = atoi(line + 9) % 3;
        else if (strncmp(line, "wl_mode=", 8) == 0) out->wl_mode = atoi(line + 8) % 3;
        else if (strncmp(line, "x11_x64=", 8) == 0) out->x11_x64 = atoi(line + 8) ? 1 : 0;
        else if (strncmp(line, "wl_x64=", 7) == 0)  out->wl_x64  = atoi(line + 7) ? 1 : 0;
        else if (strncmp(line, "glx_x64=", 8) == 0) out->glx_x64 = atoi(line + 8) ? 1 : 0;
    }
    fclose(f);
}

int aix_disp_open(aix_disp_out_t *d, const char *title, uint32_t w, uint32_t h, int mode, int is_wl, int use_x64) {
    if (!d) return -1;
    memset(d, 0, sizeof(*d));
    d->mode = mode;
    d->w = w;
    d->h = h;
    d->is_wl = is_wl;
    d->use_x64 = use_x64;
    d->handle = -1;
    snprintf(d->title, sizeof(d->title), "%s", title ? title : (is_wl ? "aixwayland" : "XaiX"));

    if (mode == AIX_DISP_FULLSCREEN) {
        amiga_gfx_scr_open_t rq;
        memset(&rq, 0, sizeof(rq));
        rq.left = 0; rq.top = 0;
        rq.w = (uint16_t)w;
        rq.h = (uint16_t)h;
        rq.depth = 32;
        rq.flags = 0; /* frontmost */
        rq.display_id = 0x50001000U; /* RTG ARGB32 */
        snprintf(rq.title, sizeof(rq.title), "%s", d->title);
        d->handle = amiga_gfx_scr_open(&rq);
        if (d->handle <= 0) return -1;
        return 0;
    }

    unsigned long wflags = AMIGA_WB_WIN_RAW_RMB;
    if (mode == AIX_DISP_FIXED) wflags |= AMIGA_WB_WIN_FIXED;
    else                        wflags |= AMIGA_WB_WIN_SCALED;
    d->handle = amiga_wb_win_open(d->title, w, h, wflags);
    if (d->handle < 0) return -1;
    return 0;
}

void aix_disp_close(aix_disp_out_t *d) {
    if (!d || d->handle < 0) return;
    if (d->mode == AIX_DISP_FULLSCREEN) amiga_gfx_scr_close(d->handle);
    else amiga_wb_win_close(d->handle);
    d->handle = -1;
}

int aix_disp_present(aix_disp_out_t *d, const uint32_t *argb) {
    if (!d || d->handle < 0 || !argb) return -1;
    if (d->mode == AIX_DISP_FULLSCREEN) {
        return amiga_gfx_scr_blit(d->handle, 0, 0, d->w, d->h, 0, argb);
    }
    return amiga_wb_win_blit(d->handle, argb, d->w, d->h);
}

int aix_disp_poll_event(aix_disp_out_t *d, amiga_wb_event_t *ev, uint32_t wait_ms) {
    if (!d || d->handle < 0 || !ev) return -1;
    if (d->mode == AIX_DISP_FULLSCREEN) {
        return amiga_gfx_scr_poll_event(d->handle, ev, wait_ms);
    }
    return amiga_wb_win_poll_event(d->handle, ev, wait_ms);
}

int aix_disp_set_title(aix_disp_out_t *d, const char *title) {
    if (!d || d->handle < 0 || !title) return -1;
    snprintf(d->title, sizeof(d->title), "%s", title);
    if (d->mode == AIX_DISP_FULLSCREEN) return 0;
    return amiga_wb_win_set_title(d->handle, title);
}

int aix_disp_set_size(aix_disp_out_t *d, uint32_t w, uint32_t h) {
    if (!d || d->handle < 0) return -1;
    if (d->mode == AIX_DISP_FULLSCREEN) return 0;
    return amiga_wb_win_set_size(d->handle, w, h);
}

int aix_disp_is_front(aix_disp_out_t *d) {
    if (!d || d->handle < 0) return 0;
    if (d->mode == AIX_DISP_FULLSCREEN) return amiga_gfx_scr_is_front(d->handle);
    return 1;
}

int aix_disp_toggle_depth(aix_disp_out_t *d) {
    if (!d || d->handle < 0 || d->mode != AIX_DISP_FULLSCREEN) return 0;
    /* Intuition SDEPTH_TOFRONT=0, SDEPTH_TOBACK=1 */
    unsigned long f = amiga_gfx_scr_is_front(d->handle) ? 1UL : 0UL;
    return amiga_gfx_scr_depth(d->handle, f);
}

int aix_x64_available(int is_wl, int want_x64) {
    (void)is_wl;
    if (!want_x64) return 0;
    if (amiga_mesa_rd(PV_MESA_MAGIC) != PV_MESA_MAGIC_VAL) return 0;
    return (amiga_mesa_rd(PV_MESA_X11WL_AUTH) == 1U) ? 1 : 0;
}

int aix_x64_fill_try(aix_disp_out_t *d, uint32_t *dst, uint32_t dw, uint32_t dh,
                     int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t argb, int alpha) {
    if (!d || !d->use_x64 || !dst || dw == 0 || dh == 0 || w == 0 || h == 0) return -1;
    if (dw * dh > 1024U * 768U) return -1;
    if (amiga_mesa_rd(PV_MESA_MAGIC) != PV_MESA_MAGIC_VAL ||
        amiga_mesa_rd(PV_MESA_X11WL_AUTH) != 1U) {
        d->x64_active = 0;
        return -1;
    }
    amiga_mesa_req_t rq;
    memset(&rq, 0, sizeof(rq));
    rq.buf_va  = (unsigned int)(uintptr_t)dst;
    rq.pkt_len = (unsigned int)argb;
    rq.a0 = ((dw & 0xFFFFU) << 16) | (dh & 0xFFFFU);
    rq.a2 = (((uint32_t)x & 0xFFFFU) << 16) | ((uint32_t)y & 0xFFFFU);
    rq.a3 = ((w & 0xFFFFU) << 16) | (h & 0xFFFFU);
    rq.a5 = MESA_BLIT_SOLID | (alpha ? MESA_BLIT_ALPHA : 0U) | (d->is_wl ? MESA_BLIT_WL_TAG : 0U);
    rq.cmd = MESA_CMD_X11WL_BLIT;
    int rc = amiga_mesa_submit(&rq);
    d->x64_active = (rc == 0) ? 1 : 0;
    return rc;
}

int aix_x64_blit_try(aix_disp_out_t *d, uint32_t *dst, uint32_t dw, uint32_t dh,
                     const uint32_t *src, uint32_t sw, uint32_t sh,
                     int32_t dx, int32_t dy, uint32_t bw, uint32_t bh,
                     int32_t sx, int32_t sy, int alpha, int scale) {
    if (!d || !d->use_x64 || !dst || !src || dw == 0 || dh == 0 || sw == 0 || sh == 0 || bw == 0 || bh == 0) return -1;
    if (dw * dh > 1024U * 768U || sw * sh > 1024U * 768U) return -1;
    if (amiga_mesa_rd(PV_MESA_MAGIC) != PV_MESA_MAGIC_VAL ||
        amiga_mesa_rd(PV_MESA_X11WL_AUTH) != 1U) {
        d->x64_active = 0;
        return -1;
    }
    amiga_mesa_req_t rq;
    memset(&rq, 0, sizeof(rq));
    rq.buf_va = (unsigned int)(uintptr_t)dst;
    rq.pkt_va = (unsigned int)(uintptr_t)src;
    rq.a0 = ((dw & 0xFFFFU) << 16) | (dh & 0xFFFFU);
    rq.a1 = ((sw & 0xFFFFU) << 16) | (sh & 0xFFFFU);
    rq.a2 = (((uint32_t)dx & 0xFFFFU) << 16) | ((uint32_t)dy & 0xFFFFU);
    rq.a3 = ((bw & 0xFFFFU) << 16) | (bh & 0xFFFFU);
    rq.a4 = (((uint32_t)sx & 0xFFFFU) << 16) | ((uint32_t)sy & 0xFFFFU);
    rq.a5 = (alpha ? MESA_BLIT_ALPHA : 0U) | (scale ? MESA_BLIT_SCALE : 0U) | (d->is_wl ? MESA_BLIT_WL_TAG : 0U);
    rq.cmd = MESA_CMD_X11WL_BLIT;
    int rc = amiga_mesa_submit(&rq);
    d->x64_active = (rc == 0) ? 1 : 0;
    return rc;
}

void aix_sw_fill_rect(uint32_t *dst, uint32_t dw, uint32_t dh,
                      int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t argb, int alpha) {
    if (!dst || w == 0 || h == 0) return;
    int32_t x0 = x, y0 = y, x1 = x + (int32_t)w, y1 = y + (int32_t)h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int32_t)dw) x1 = (int32_t)dw;
    if (y1 > (int32_t)dh) y1 = (int32_t)dh;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t sa = (argb >> 24) & 0xFFU;
    if (alpha && sa < 255U) {
        if (sa == 0U) return;
        uint32_t sr = (argb >> 16) & 0xFFU, sg = (argb >> 8) & 0xFFU, sb = argb & 0xFFU;
        uint32_t inv = 255U - sa;
        for (int32_t ry = y0; ry < y1; ry++) {
            uint32_t *row = dst + (uint32_t)ry * dw;
            for (int32_t rx = x0; rx < x1; rx++) {
                uint32_t dp = row[rx];
                uint32_t r = (sr * sa + ((dp >> 16) & 0xFFU) * inv) / 255U;
                uint32_t g = (sg * sa + ((dp >> 8) & 0xFFU) * inv) / 255U;
                uint32_t b = (sb * sa + (dp & 0xFFU) * inv) / 255U;
                row[rx] = 0xFF000000U | (r << 16) | (g << 8) | b;
            }
        }
    } else {
        uint32_t px = argb | 0xFF000000U;
        for (int32_t ry = y0; ry < y1; ry++) {
            uint32_t *row = dst + (uint32_t)ry * dw;
            for (int32_t rx = x0; rx < x1; rx++) row[rx] = px;
        }
    }
}

void aix_sw_blit_rect(uint32_t *dst, uint32_t dw, uint32_t dh,
                      const uint32_t *src, uint32_t sw, uint32_t sh,
                      int32_t dx, int32_t dy, uint32_t bw, uint32_t bh,
                      int32_t sx, int32_t sy, int alpha, int scale) {
    if (!dst || !src || bw == 0 || bh == 0 || sw == 0 || sh == 0) return;
    int32_t x0 = dx, y0 = dy, x1 = dx + (int32_t)bw, y1 = dy + (int32_t)bh;
    int32_t sx0 = sx, sy0 = sy;
    if (x0 < 0) { if (!scale) sx0 -= x0; x0 = 0; }
    if (y0 < 0) { if (!scale) sy0 -= y0; y0 = 0; }
    if (x1 > (int32_t)dw) x1 = (int32_t)dw;
    if (y1 > (int32_t)dh) y1 = (int32_t)dh;
    if (x0 >= x1 || y0 >= y1) return;

    if (scale) {
        uint32_t sx_step = (sw << 16) / bw;
        uint32_t sy_step = (sh << 16) / bh;
        uint32_t sy_fp = (uint32_t)(y0 - dy) * sy_step;
        uint32_t sx_init = (uint32_t)(x0 - dx) * sx_step;
        for (int32_t y = y0; y < y1; y++, sy_fp += sy_step) {
            uint32_t ry = sy_fp >> 16; if (ry >= sh) ry = sh - 1U;
            const uint32_t *srow = src + ry * sw;
            uint32_t *drow = dst + (uint32_t)y * dw;
            uint32_t sx_fp = sx_init;
            for (int32_t x = x0; x < x1; x++, sx_fp += sx_step) {
                uint32_t rx = sx_fp >> 16; if (rx >= sw) rx = sw - 1U;
                uint32_t sp = srow[rx];
                if (alpha) {
                    uint32_t sa = (sp >> 24) & 0xFFU;
                    if (sa == 0U) continue;
                    if (sa == 255U) { drow[x] = sp; continue; }
                    uint32_t inv = 255U - sa, dp = drow[x];
                    uint32_t r = (((sp >> 16) & 0xFFU) * sa + ((dp >> 16) & 0xFFU) * inv) / 255U;
                    uint32_t g = (((sp >> 8) & 0xFFU) * sa + ((dp >> 8) & 0xFFU) * inv) / 255U;
                    uint32_t b = ((sp & 0xFFU) * sa + (dp & 0xFFU) * inv) / 255U;
                    drow[x] = 0xFF000000U | (r << 16) | (g << 8) | b;
                } else {
                    drow[x] = sp | 0xFF000000U;
                }
            }
        }
        return;
    }

    if (sx0 < 0) { x0 -= sx0; sx0 = 0; }
    if (sy0 < 0) { y0 -= sy0; sy0 = 0; }
    int32_t cw = x1 - x0, ch = y1 - y0;
    if (sx0 + cw > (int32_t)sw) cw = (int32_t)sw - sx0;
    if (sy0 + ch > (int32_t)sh) ch = (int32_t)sh - sy0;
    if (cw <= 0 || ch <= 0) return;

    for (int32_t r = 0; r < ch; r++) {
        const uint32_t *srow = src + (uint32_t)(sy0 + r) * sw + (uint32_t)sx0;
        uint32_t *drow = dst + (uint32_t)(y0 + r) * dw + (uint32_t)x0;
        if (!alpha) {
            memcpy(drow, srow, (size_t)cw * 4U);
        } else {
            for (int32_t c = 0; c < cw; c++) {
                uint32_t sp = srow[c];
                uint32_t sa = (sp >> 24) & 0xFFU;
                if (sa == 0U) continue;
                if (sa == 255U) { drow[c] = sp; continue; }
                uint32_t inv = 255U - sa, dp = drow[c];
                uint32_t rr = (((sp >> 16) & 0xFFU) * sa + ((dp >> 16) & 0xFFU) * inv) / 255U;
                uint32_t gg = (((sp >> 8) & 0xFFU) * sa + ((dp >> 8) & 0xFFU) * inv) / 255U;
                uint32_t bb = ((sp & 0xFFU) * sa + (dp & 0xFFU) * inv) / 255U;
                drow[c] = 0xFF000000U | (rr << 16) | (gg << 8) | bb;
            }
        }
    }
}

void aix_draw_text8x16(uint32_t *dst, uint32_t dw, uint32_t dh,
                       int32_t x, int32_t y, const char *s, uint32_t fg, uint32_t bg, int opaque) {
    if (!dst || !s) return;
    int32_t cx = x;
    while (*s) {
        unsigned char ch = (unsigned char)*s++;
        if (ch < 32 || ch > 126) ch = ' ';
        const uint8_t *glyph = g_bp_ascii_8x16[ch - 32];
        for (int row = 0; row < 16; row++) {
            int32_t py = y + row;
            if (py < 0 || py >= (int32_t)dh) continue;
            uint8_t bits = glyph[row];
            uint32_t *drow = dst + (uint32_t)py * dw;
            for (int col = 0; col < 8; col++) {
                int32_t px = cx + col;
                if (px < 0 || px >= (int32_t)dw) continue;
                if (bits & (0x80U >> col)) drow[px] = fg | 0xFF000000U;
                else if (opaque)           drow[px] = bg | 0xFF000000U;
            }
        }
        cx += 8;
    }
}

void aix_draw_cursor(uint32_t *dst, uint32_t dw, uint32_t dh, int32_t mx, int32_t my, int style) {
    static const uint16_t arrow[14] = {
        0x8000, 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00,
        0xFF00, 0xF800, 0xD800, 0x8C00, 0x0C00, 0x0600, 0x0600
    };
    uint32_t fill = style ? 0xFF38BDF8U : 0xFFFFFFFFU;
    uint32_t edge = style ? 0xFF0F172AU : 0xFF000000U;
    for (int r = 0; r < 14; r++) {
        int32_t py = my + r;
        if (py < 0 || py >= (int32_t)dh) continue;
        for (int c = 0; c < 12; c++) {
            int32_t px = mx + c;
            if (px < 0 || px >= (int32_t)dw) continue;
            if (arrow[r] & (0x8000U >> c)) {
                dst[(uint32_t)py * dw + (uint32_t)px] = fill;
            } else if ((c > 0 && (arrow[r] & (0x8000U >> (c - 1)))) ||
                       (r > 0 && (arrow[r - 1] & (0x8000U >> c)))) {
                dst[(uint32_t)py * dw + (uint32_t)px] = edge;
            }
        }
    }
}
