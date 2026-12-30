#include "wb_port.h"
#include "intuition/intuition.h"
#include "libraries/gadtools.h"
#include "graphics/rastport.h"
#include "graphics/layers.h"
#include "workbench_apps.h"
#include "libraries/printer_vendors.h"
#include "libraries/scanner_vendors.h"

/* Clean-room Workbench Default Scanner Application (SYS:Tools/Scanner)
 * Supports Canon, HP & Epson USB and WiFi (eSCL AirScan / BJNP-Scan) scanners,
 * B&W / Gray8 / Colour modes, interactive mouse-drag preview crop rectangle,
 * numeric crop & exact pixel output scaling (with aspect lock),
 * save to all 10 GID_PICTURE DataType formats, direct Scan-to-PDF,
 * and direct Copy-to-Printer (with pre-print Output Settings Requester). */

#define SCAN_CANV_X  10
#define SCAN_CANV_Y  10
#define SCAN_CANV_W  320
#define SCAN_CANV_H  240

static const char *const g_sc_drv_lbls[] = {
    "Epson ESC/I (USB)", "Epson eSCL AirScan",
    "HP SCL (USB)", "HP eSCL AirScan",
    "Canon PIXMA (USB)", "Canon eSCL AirScan", NULL
};
static const char *const g_sc_tr_lbls[] = {
    "USB", "WiFi-eSCL", "WiFi-BJNP", "Virtual", NULL
};
static const char *const g_sc_mode_lbls[] = {
    "Colour", "Gray8", "B&W 1-bit", NULL
};
static const char *const g_sc_dpi_lbls[] = {
    "75", "150", "300", "600", NULL
};
static const char *const g_sc_fmt_lbls[] = {
    "PNG", "JPEG", "BMP", "ILBM", "GIF", "WebP", "TGA", "PNM", "QOI", "ICO", NULL
};
static const char *const g_sc_prn_lbls[] = {
    "PDF File", "Epson ESC/P2", "Epson ESC/P-R", "Epson PWG",
    "HP PCL3", "HP PCL5", "HP PWG", "Canon BJC", "Canon BJNP", "Canon PWG", NULL
};
static const char *const g_sc_ptr_lbls[] = {
    "File/PDF", "USB", "WiFi-IPP", "WiFi-RAW9100", "WiFi-BJNP", NULL
};
static const uint16_t g_sc_dpi_vals[4] = { 75U, 150U, 300U, 600U };

typedef struct scan_app_st {
    struct Gadget *glist;
    struct Gadget *g_drv, *g_tr, *g_dpi, *g_host, *g_port, *g_mode, *g_fmt;
    struct Gadget *g_cx, *g_cy, *g_cw, *g_ch, *g_asp;
    struct Gadget *g_ow, *g_oh, *g_bri, *g_con;
    struct Gadget *g_path, *g_pdrv, *g_ptr, *g_pport, *g_phost, *g_prev;
    scan_prefs_t     prefs;
    scan_crop_rect_t crop;
    scan_image_t     raw;
    ULONG           *out_argb;
    uint32_t         out_w, out_h;
    /* Preview fit rect in client coordinates */
    int              fit_x, fit_y, fit_w, fit_h;
    BOOL             dragging;
    int              drag_x0, drag_y0;
    char             status[112];
} scan_app_st_t;

static int sc_dpi_idx(uint16_t dpi) {
    for (int i = 0; i < 4; i++) if (g_sc_dpi_vals[i] == dpi) return i;
    return 1;
}

static void sc_set_int_gad(struct Gadget *g, int val) {
    if (!g || !g->SpecialInfo) return;
    struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
    if (!si->Buffer || si->MaxChars <= 1) return;
    wb_snprintf(si->Buffer, (size_t)si->MaxChars, "%d", val);
    si->BufferPos = si->NumChars = (WORD)wb_strlen(si->Buffer);
}

static int sc_get_int_gad(struct Gadget *g, int def) {
    if (!g || !g->SpecialInfo) return def;
    struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
    if (!si->Buffer || !si->Buffer[0]) return def;
    return wb_atoi(si->Buffer);
}

static void sc_set_str_gad(struct Gadget *g, const char *txt) {
    if (!g || !g->SpecialInfo || !txt) return;
    struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
    if (!si->Buffer || si->MaxChars <= 1) return;
    wb_strncpy(si->Buffer, txt, (size_t)si->MaxChars - 1U);
    si->Buffer[si->MaxChars - 1U] = '\0';
    si->BufferPos = si->NumChars = (WORD)wb_strlen(si->Buffer);
}

static void sc_update_path_ext(scan_app_st_t *st) {
    if (!st || !st->g_path || !st->g_path->SpecialInfo) return;
    char tmp[96];
    wb_strncpy(tmp, ((struct StringInfo *)st->g_path->SpecialInfo)->Buffer, sizeof(tmp) - 1U);
    tmp[sizeof(tmp) - 1U] = '\0';
    char *dot = NULL;
    for (char *q = tmp; *q; q++) if (*q == '.') dot = q;
    if (dot) *dot = '\0';
    wb_snprintf(st->prefs.output_path, sizeof(st->prefs.output_path), "%s.%s",
                tmp[0] ? tmp : "RAM:scan_out", dt_pic_fmt_ext(st->prefs.out_format));
    sc_set_str_gad(st->g_path, st->prefs.output_path);
}

static void sc_sync_from_gads(scan_app_st_t *st) {
    if (!st) return;
    if (st->g_drv)  st->prefs.driver_id = (uint8_t)(gt_get_val(st->g_drv) % (SCAN_DRV_MAX + 1U));
    if (st->g_tr)   st->prefs.transport = (uint8_t)(gt_get_val(st->g_tr) % (SCAN_TRANS_MAX + 1U));
    if (st->g_dpi)  st->prefs.dpi = g_sc_dpi_vals[gt_get_val(st->g_dpi) & 3U];
    if (st->g_mode) st->prefs.color_mode = (uint8_t)(gt_get_val(st->g_mode) % 3U);
    if (st->g_fmt)  st->prefs.out_format = (uint8_t)(gt_get_val(st->g_fmt) % DT_PIC_FMT_COUNT);
    if (st->g_host && st->g_host->SpecialInfo) {
        wb_strncpy(st->prefs.net_host, ((struct StringInfo *)st->g_host->SpecialInfo)->Buffer, sizeof(st->prefs.net_host) - 1U);
        st->prefs.net_host[sizeof(st->prefs.net_host) - 1U] = '\0';
    }
    int pt = sc_get_int_gad(st->g_port, (int)st->prefs.net_port);
    if (pt > 0 && pt < 65536) st->prefs.net_port = (uint16_t)pt;

    int cx = sc_get_int_gad(st->g_cx, (int)st->crop.x);
    int cy = sc_get_int_gad(st->g_cy, (int)st->crop.y);
    int cw = sc_get_int_gad(st->g_cw, (int)st->crop.w);
    int ch = sc_get_int_gad(st->g_ch, (int)st->crop.h);
    st->crop.x = (cx < 0) ? 0U : (uint32_t)cx;
    st->crop.y = (cy < 0) ? 0U : (uint32_t)cy;
    st->crop.w = (cw < 0) ? 0U : (uint32_t)cw;
    st->crop.h = (ch < 0) ? 0U : (uint32_t)ch;

    if (st->g_asp) st->prefs.keep_aspect = gt_get_val(st->g_asp) ? 1U : 0U;
    int ow = sc_get_int_gad(st->g_ow, 0);
    int oh = sc_get_int_gad(st->g_oh, 0);
    st->prefs.out_scale_w = (ow > 0 && ow <= 4096) ? (uint16_t)ow : 0U;
    st->prefs.out_scale_h = (oh > 0 && oh <= 4096) ? (uint16_t)oh : 0U;

    int br = sc_get_int_gad(st->g_bri, 0);
    int co = sc_get_int_gad(st->g_con, 0);
    if (br < -50) br = -50;
    if (br > 50) br = 50;
    if (co < -50) co = -50;
    if (co > 50) co = 50;
    st->prefs.brightness = (int8_t)br;
    st->prefs.contrast = (int8_t)co;

    if (st->g_path && st->g_path->SpecialInfo) {
        wb_strncpy(st->prefs.output_path, ((struct StringInfo *)st->g_path->SpecialInfo)->Buffer, sizeof(st->prefs.output_path) - 1U);
        st->prefs.output_path[sizeof(st->prefs.output_path) - 1U] = '\0';
    }
    if (st->g_pdrv) st->prefs.copy_printer_drv = (uint8_t)(gt_get_val(st->g_pdrv) % (PRN_DRV_MAX + 1U));
    if (st->g_ptr)  st->prefs.copy_printer_trans = (uint8_t)(gt_get_val(st->g_ptr) % (PRN_TRANS_MAX + 1U));
    int ppt = sc_get_int_gad(st->g_pport, (int)st->prefs.copy_printer_port);
    if (ppt > 0 && ppt < 65536) st->prefs.copy_printer_port = (uint16_t)ppt;
    if (st->g_phost && st->g_phost->SpecialInfo) {
        wb_strncpy(st->prefs.copy_printer_host, ((struct StringInfo *)st->g_phost->SpecialInfo)->Buffer, sizeof(st->prefs.copy_printer_host) - 1U);
        st->prefs.copy_printer_host[sizeof(st->prefs.copy_printer_host) - 1U] = '\0';
    }
    if (st->g_prev) st->prefs.preview_before_copy = gt_get_val(st->g_prev) ? 1U : 0U;
}

static void sc_clamp_crop(scan_app_st_t *st) {
    if (!st || !st->raw.w || !st->raw.h) return;
    if (st->crop.x >= st->raw.w) st->crop.x = 0U;
    if (st->crop.y >= st->raw.h) st->crop.y = 0U;
    if (st->crop.w == 0U || st->crop.x + st->crop.w > st->raw.w) st->crop.w = st->raw.w - st->crop.x;
    if (st->crop.h == 0U || st->crop.y + st->crop.h > st->raw.h) st->crop.h = st->raw.h - st->crop.y;
}

static void sc_rebuild_output(scan_app_st_t *st) {
    if (!st || !st->raw.argb) return;
    sc_clamp_crop(st);
    if (st->out_argb) { wb_free(st->out_argb); st->out_argb = NULL; }
    st->out_w = st->out_h = 0U;
    const scan_crop_rect_t *cr = (st->crop.w > 0U && st->crop.h > 0U) ? &st->crop : NULL;
    if (dt_pic_crop_scale(st->raw.argb, st->raw.w, st->raw.h, cr,
                          st->prefs.out_scale_w, st->prefs.out_scale_h,
                          st->prefs.keep_aspect ? TRUE : FALSE,
                          st->prefs.color_mode, st->prefs.brightness, st->prefs.contrast,
                          &st->out_argb, &st->out_w, &st->out_h) != 0) {
        st->out_argb = NULL;
    }
}

static void sc_do_acquire(scan_app_st_t *st, BOOL is_preview) {
    if (!st) return;
    if (st->raw.argb) { wb_free(st->raw.argb); st->raw.argb = NULL; }
    st->raw.w = st->raw.h = 0U;
    if (scan_acquire_image(&st->prefs, is_preview, &st->raw, st->status, sizeof(st->status)) == 0 && st->raw.argb) {
        if (st->crop.w == 0U || st->crop.h == 0U || st->crop.x >= st->raw.w || st->crop.y >= st->raw.h) {
            st->crop.x = 0U; st->crop.y = 0U; st->crop.w = st->raw.w; st->crop.h = st->raw.h;
            sc_set_int_gad(st->g_cx, 0);
            sc_set_int_gad(st->g_cy, 0);
            sc_set_int_gad(st->g_cw, (int)st->crop.w);
            sc_set_int_gad(st->g_ch, (int)st->crop.h);
        }
        sc_rebuild_output(st);
    }
}

static void sc_draw_rect_outline(struct RastPort *rp, int x, int y, int w, int h, ULONG col) {
    if (w < 2 || h < 2) return;
    gfx_fill_rect_argb(rp, x, y, w, 1, col);
    gfx_fill_rect_argb(rp, x, y + h - 1, w, 1, col);
    gfx_fill_rect_argb(rp, x, y, 1, h, col);
    gfx_fill_rect_argb(rp, x + w - 1, y, 1, h, col);
}

static void sc_app_draw(struct Window *w, struct RastPort *rp) {
    scan_app_st_t *st = (scan_app_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);

    /* Left preview canvas */
    gfx_fill_rect_argb(rp, SCAN_CANV_X, SCAN_CANV_Y, SCAN_CANV_W, SCAN_CANV_H, 0xFF202630U);
    gfx_draw_bevel(rp, SCAN_CANV_X, SCAN_CANV_Y, SCAN_CANV_W, SCAN_CANV_H, TRUE, 0xFFFFFFFFU, 0xFF444444U);

    /* Right section label */
    gfx_draw_text_argb(rp, 342, 134, "Crop (px) - drag canvas or edit:", -1, 0xFF003366U, 0, FALSE);

    if (st && st->raw.argb && st->raw.w > 0U && st->raw.h > 0U) {
        int maxw = SCAN_CANV_W - 8;
        int maxh = SCAN_CANV_H - 8;
        int fw = maxw;
        int fh = (int)((st->raw.h * (uint32_t)fw) / st->raw.w);
        if (fh > maxh) {
            fh = maxh;
            fw = (int)((st->raw.w * (uint32_t)fh) / st->raw.h);
        }
        if (fw < 16) fw = 16;
        if (fh < 16) fh = 16;
        int fx = SCAN_CANV_X + (SCAN_CANV_W - fw) / 2;
        int fy = SCAN_CANV_Y + (SCAN_CANV_H - fh) / 2;
        st->fit_x = fx; st->fit_y = fy; st->fit_w = fw; st->fit_h = fh;

        /* Blit preview (mode-adjusted copy without crop so crop box sits over full bed) */
        uint32_t dw = 0U, dh = 0U;
        ULONG *scaled = NULL;
        if (dt_pic_crop_scale(st->raw.argb, st->raw.w, st->raw.h, NULL,
                              (uint32_t)fw, (uint32_t)fh, FALSE,
                              st->prefs.color_mode, st->prefs.brightness, st->prefs.contrast,
                              &scaled, &dw, &dh) == 0 && scaled) {
            gfx_blit_argb_alpha(rp, fx, fy, (LONG)dw, (LONG)dh, scaled, (LONG)dw);
            wb_free(scaled);
        }

        /* Interactive crop rectangle overlay + corner handles */
        int rx = fx + (int)((st->crop.x * (uint32_t)fw) / st->raw.w);
        int ry = fy + (int)((st->crop.y * (uint32_t)fh) / st->raw.h);
        int rw = (int)((st->crop.w * (uint32_t)fw) / st->raw.w);
        int rh = (int)((st->crop.h * (uint32_t)fh) / st->raw.h);
        if (rw < 4) rw = 4;
        if (rh < 4) rh = 4;
        if (rx + rw > fx + fw) rw = (fx + fw) - rx;
        if (ry + rh > fy + fh) rh = (fy + fh) - ry;
        sc_draw_rect_outline(rp, rx - 1, ry - 1, rw + 2, rh + 2, 0xFF000000U);
        sc_draw_rect_outline(rp, rx, ry, rw, rh, 0xFFFFEE22U);
        /* 4 corner drag handles */
        gfx_fill_rect_argb(rp, rx - 2, ry - 2, 5, 5, 0xFFFFEE22U);
        gfx_fill_rect_argb(rp, rx + rw - 3, ry - 2, 5, 5, 0xFFFFEE22U);
        gfx_fill_rect_argb(rp, rx - 2, ry + rh - 3, 5, 5, 0xFFFFEE22U);
        gfx_fill_rect_argb(rp, rx + rw - 3, ry + rh - 3, 5, 5, 0xFFFFEE22U);

        /* Summary bar directly below canvas */
        char info[96];
        wb_snprintf(info, sizeof(info), "Bed:%ux%u %s | Crop:%u,%u %ux%u -> Out:%ux%u %s",
                    (unsigned)st->raw.w, (unsigned)st->raw.h, scan_mode_name(st->prefs.color_mode),
                    (unsigned)st->crop.x, (unsigned)st->crop.y, (unsigned)st->crop.w, (unsigned)st->crop.h,
                    (unsigned)(st->out_w ? st->out_w : st->crop.w),
                    (unsigned)(st->out_h ? st->out_h : st->crop.h),
                    dt_pic_fmt_name(st->prefs.out_format));
        gfx_draw_text_argb(rp, SCAN_CANV_X, 261, info, -1, 0xFF002255U, 0, FALSE);
    } else {
        gfx_draw_text_argb(rp, SCAN_CANV_X + 78, SCAN_CANV_Y + 124, "Click Preview or Scan", -1, 0xFFCCCCCCU, 0, FALSE);
    }

    /* Bottom status bar */
    gfx_fill_rect_argb(rp, 8, ih - 24, iw - 16, 18, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 14, ih - 11, (st && st->status[0]) ? st->status : "Ready.", -1, 0xFFFFFFFFU, 0, FALSE);
}

static void sc_app_close(struct Window *w) {
    scan_app_st_t *st = (scan_app_st_t *)w->UserData;
    w->UserData = NULL;
    CloseWindow(w);
    if (st) {
        if (st->raw.argb) wb_free(st->raw.argb);
        if (st->out_argb) wb_free(st->out_argb);
        if (st->glist) FreeGadgets(st->glist);
        wb_free(st);
    }
}

static void sc_update_crop_from_drag(scan_app_st_t *st, int cx1, int cy1) {
    if (!st || !st->raw.w || !st->raw.h || st->fit_w <= 0 || st->fit_h <= 0) return;
    int x0 = st->drag_x0, y0 = st->drag_y0;
    int x1 = cx1, y1 = cy1;
    if (x0 < st->fit_x) x0 = st->fit_x;
    if (x0 > st->fit_x + st->fit_w) x0 = st->fit_x + st->fit_w;
    if (x1 < st->fit_x) x1 = st->fit_x;
    if (x1 > st->fit_x + st->fit_w) x1 = st->fit_x + st->fit_w;
    if (y0 < st->fit_y) y0 = st->fit_y;
    if (y0 > st->fit_y + st->fit_h) y0 = st->fit_y + st->fit_h;
    if (y1 < st->fit_y) y1 = st->fit_y;
    if (y1 > st->fit_y + st->fit_h) y1 = st->fit_y + st->fit_h;
    if (x1 < x0) { int t = x0; x0 = x1; x1 = t; }
    if (y1 < y0) { int t = y0; y0 = y1; y1 = t; }
    if (x1 - x0 < 6 || y1 - y0 < 6) return;
    st->crop.x = (uint32_t)(((x0 - st->fit_x) * (int)st->raw.w) / st->fit_w);
    st->crop.y = (uint32_t)(((y0 - st->fit_y) * (int)st->raw.h) / st->fit_h);
    st->crop.w = (uint32_t)(((x1 - x0) * (int)st->raw.w) / st->fit_w);
    st->crop.h = (uint32_t)(((y1 - y0) * (int)st->raw.h) / st->fit_h);
    sc_clamp_crop(st);
    sc_set_int_gad(st->g_cx, (int)st->crop.x);
    sc_set_int_gad(st->g_cy, (int)st->crop.y);
    sc_set_int_gad(st->g_cw, (int)st->crop.w);
    sc_set_int_gad(st->g_ch, (int)st->crop.h);
}

static void sc_app_ev(struct Window *w, struct IntuiMessage *m) {
    scan_app_st_t *st = (scan_app_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { sc_app_close(w); return; }

    int mx = (int)m->MouseX - (int)w->BorderLeft;
    int my = (int)m->MouseY - (int)w->BorderTop;

    if (m->Class == IDCMP_MOUSEBUTTONS) {
        UWORD code = (UWORD)(m->Code & 0x7FFFU);
        if (code == SELECTDOWN && mx >= SCAN_CANV_X && mx < SCAN_CANV_X + SCAN_CANV_W &&
            my >= SCAN_CANV_Y && my < SCAN_CANV_Y + SCAN_CANV_H && st->raw.argb) {
            st->dragging = TRUE;
            st->drag_x0 = mx;
            st->drag_y0 = my;
            return;
        }
        if ((m->Code == SELECTUP || code == SELECTUP) && st->dragging) {
            st->dragging = FALSE;
            sc_update_crop_from_drag(st, mx, my);
            sc_rebuild_output(st);
            wb_snprintf(st->status, sizeof(st->status), "Crop updated: %u,%u %ux%u -> %ux%u",
                        (unsigned)st->crop.x, (unsigned)st->crop.y, (unsigned)st->crop.w, (unsigned)st->crop.h,
                        (unsigned)st->out_w, (unsigned)st->out_h);
            intuition_redraw_window(w);
            return;
        }
    }
    if (m->Class == IDCMP_MOUSEMOVE && st->dragging) {
        sc_update_crop_from_drag(st, mx, my);
        intuition_redraw_window(w);
        return;
    }

    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        sc_sync_from_gads(st);
        if (gid == 7) {
            sc_update_path_ext(st);
            sc_rebuild_output(st);
            intuition_redraw_window(w);
        } else if ((gid >= 1 && gid <= 16) || gid == 21) {
            sc_rebuild_output(st);
            intuition_redraw_window(w);
        } else if (gid == 20) {
            /* Reset Crop */
            if (st->raw.w && st->raw.h) {
                st->crop.x = 0U; st->crop.y = 0U; st->crop.w = st->raw.w; st->crop.h = st->raw.h;
                sc_set_int_gad(st->g_cx, 0);
                sc_set_int_gad(st->g_cy, 0);
                sc_set_int_gad(st->g_cw, (int)st->crop.w);
                sc_set_int_gad(st->g_ch, (int)st->crop.h);
                sc_rebuild_output(st);
                wb_strcpy(st->status, "Crop reset to full flatbed.");
                intuition_redraw_window(w);
            }
        } else if (gid == 30) {
            sc_do_acquire(st, TRUE);
            intuition_redraw_window(w);
        } else if (gid == 31) {
            sc_do_acquire(st, FALSE);
            intuition_redraw_window(w);
        } else if (gid == 32) {
            if (!st->out_argb) sc_rebuild_output(st);
            ULONG bytes = 0U;
            if (st->out_argb && scan_save_format_file(st->out_argb, st->out_w, st->out_h,
                                                      st->prefs.color_mode, st->prefs.out_format,
                                                      st->prefs.output_path, &bytes) == 0) {
                wb_snprintf(st->status, sizeof(st->status), "Saved %s '%s' (%u B)",
                            dt_pic_fmt_name(st->prefs.out_format), st->prefs.output_path, (unsigned)bytes);
            } else {
                wb_strcpy(st->status, "Save image failed.");
            }
            intuition_redraw_window(w);
        } else if (gid == 33) {
            if (!st->out_argb) sc_rebuild_output(st);
            char pdfp[112];
            wb_strncpy(pdfp, st->prefs.output_path, sizeof(pdfp) - 5U);
            pdfp[sizeof(pdfp) - 5U] = '\0';
            char *dot = NULL;
            for (char *q = pdfp; *q; q++) if (*q == '.') dot = q;
            if (dot) *dot = '\0';
            wb_strcat(pdfp, ".pdf");
            ULONG bytes = 0U;
            if (st->out_argb && scan_save_pdf_file(st->out_argb, st->out_w, st->out_h,
                                                   st->prefs.color_mode, pdfp, &bytes) == 0) {
                wb_snprintf(st->status, sizeof(st->status), "Saved PDF '%s' (%u B)", pdfp, (unsigned)bytes);
            } else {
                wb_strcpy(st->status, "Scan to PDF failed.");
            }
            intuition_redraw_window(w);
        } else if (gid == 34) {
            if (!st->out_argb) sc_rebuild_output(st);
            if (st->out_argb) {
                (void)scan_copy_to_printer(st->out_argb, st->out_w, st->out_h, &st->prefs,
                                           st->status, sizeof(st->status));
            }
            intuition_redraw_window(w);
        } else if (gid == 35) {
            sc_app_close(w);
        }
    }
}

void wb_app_scanner_ex(int mode_override, int cx, int cy, int cw, int ch,
                       int sw, int sh, BOOL open_copy_req) {
    scan_app_st_t *st = (scan_app_st_t *)wb_zalloc(sizeof(scan_app_st_t));
    if (!st) return;
    scan_prefs_get(&st->prefs);
    if (mode_override >= 0 && mode_override <= 2) st->prefs.color_mode = (uint8_t)mode_override;
    if (sw > 0) st->prefs.out_scale_w = (uint16_t)sw;
    if (sh > 0) st->prefs.out_scale_h = (uint16_t)sh;
    if (cw > 0 && ch > 0) {
        st->crop.x = (uint32_t)(cx > 0 ? cx : 0);
        st->crop.y = (uint32_t)(cy > 0 ? cy : 0);
        st->crop.w = (uint32_t)cw;
        st->crop.h = (uint32_t)ch;
    }

    struct Gadget *glist = NULL, *g = CreateContext(&glist);

    /* Right column controls (x=342..624) */
    struct NewGadget n1 = { 384, 30, 236, 20, (STRPTR)"Drv:", NULL, 1, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_sc_drv_lbls }, { GTCY_Active, (IPTR)st->prefs.driver_id }, { TAG_DONE, 0 } };
    g = st->g_drv = CreateGadgetA(CYCLE_KIND, g, &n1, t1);

    struct NewGadget n2 = { 384, 56, 110, 20, (STRPTR)"Trn:", NULL, 2, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)g_sc_tr_lbls }, { GTCY_Active, (IPTR)st->prefs.transport }, { TAG_DONE, 0 } };
    g = st->g_tr = CreateGadgetA(CYCLE_KIND, g, &n2, t2);

    struct NewGadget n3 = { 540, 56, 80, 20, (STRPTR)"DPI:", NULL, 3, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t3[] = { { GTCY_Labels, (IPTR)g_sc_dpi_lbls }, { GTCY_Active, (IPTR)sc_dpi_idx(st->prefs.dpi) }, { TAG_DONE, 0 } };
    g = st->g_dpi = CreateGadgetA(CYCLE_KIND, g, &n3, t3);

    struct NewGadget n4 = { 384, 82, 146, 20, (STRPTR)"Host:", NULL, 4, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t4[] = { { GTST_String, (IPTR)st->prefs.net_host }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    g = st->g_host = CreateGadgetA(STRING_KIND, g, &n4, t4);

    struct NewGadget n5 = { 564, 82, 56, 20, (STRPTR)"Pt:", NULL, 5, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t5[] = { { GTIN_Number, (IPTR)st->prefs.net_port }, { GTIN_MaxChars, 6 }, { TAG_DONE, 0 } };
    g = st->g_port = CreateGadgetA(INTEGER_KIND, g, &n5, t5);

    struct NewGadget n6 = { 384, 108, 110, 20, (STRPTR)"Mode:", NULL, 6, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (IPTR)g_sc_mode_lbls }, { GTCY_Active, (IPTR)st->prefs.color_mode }, { TAG_DONE, 0 } };
    g = st->g_mode = CreateGadgetA(CYCLE_KIND, g, &n6, t6);

    struct NewGadget n7 = { 540, 108, 80, 20, (STRPTR)"Fmt:", NULL, 7, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t7[] = { { GTCY_Labels, (IPTR)g_sc_fmt_lbls }, { GTCY_Active, (IPTR)st->prefs.out_format }, { TAG_DONE, 0 } };
    g = st->g_fmt = CreateGadgetA(CYCLE_KIND, g, &n7, t7);

    struct NewGadget n8 = { 364, 162, 42, 20, (STRPTR)"X:", NULL, 8, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t8[] = { { GTIN_Number, (IPTR)st->crop.x }, { GTIN_MaxChars, 5 }, { TAG_DONE, 0 } };
    g = st->g_cx = CreateGadgetA(INTEGER_KIND, g, &n8, t8);

    struct NewGadget n9 = { 430, 162, 42, 20, (STRPTR)"Y:", NULL, 9, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t9[] = { { GTIN_Number, (IPTR)st->crop.y }, { GTIN_MaxChars, 5 }, { TAG_DONE, 0 } };
    g = st->g_cy = CreateGadgetA(INTEGER_KIND, g, &n9, t9);

    struct NewGadget n10 = { 500, 162, 42, 20, (STRPTR)"W:", NULL, 10, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t10[] = { { GTIN_Number, (IPTR)st->crop.w }, { GTIN_MaxChars, 5 }, { TAG_DONE, 0 } };
    g = st->g_cw = CreateGadgetA(INTEGER_KIND, g, &n10, t10);

    struct NewGadget n11 = { 568, 162, 46, 20, (STRPTR)"H:", NULL, 11, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t11[] = { { GTIN_Number, (IPTR)st->crop.h }, { GTIN_MaxChars, 5 }, { TAG_DONE, 0 } };
    g = st->g_ch = CreateGadgetA(INTEGER_KIND, g, &n11, t11);

    struct NewGadget breset = { 346, 188, 104, 20, (STRPTR)"Reset Crop", NULL, 20, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &breset, NULL);

    struct NewGadget nasp = { 466, 190, 18, 16, (STRPTR)"Keep Aspect", NULL, 12, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tasp[] = { { GTCB_Checked, st->prefs.keep_aspect ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_asp = CreateGadgetA(CHECKBOX_KIND, g, &nasp, tasp);

    struct NewGadget now = { 392, 218, 72, 20, (STRPTR)"OutW:", NULL, 13, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tow[] = { { GTIN_Number, (IPTR)st->prefs.out_scale_w }, { GTIN_MaxChars, 5 }, { TAG_DONE, 0 } };
    g = st->g_ow = CreateGadgetA(INTEGER_KIND, g, &now, tow);

    struct NewGadget noh = { 526, 218, 72, 20, (STRPTR)"OutH:", NULL, 14, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem toh[] = { { GTIN_Number, (IPTR)st->prefs.out_scale_h }, { GTIN_MaxChars, 5 }, { TAG_DONE, 0 } };
    g = st->g_oh = CreateGadgetA(INTEGER_KIND, g, &noh, toh);

    struct NewGadget nbr = { 392, 244, 72, 20, (STRPTR)"Bri:", NULL, 15, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tbr[] = { { GTIN_Number, (IPTR)st->prefs.brightness }, { GTIN_MaxChars, 4 }, { TAG_DONE, 0 } };
    g = st->g_bri = CreateGadgetA(INTEGER_KIND, g, &nbr, tbr);

    struct NewGadget nco = { 526, 244, 72, 20, (STRPTR)"Con:", NULL, 16, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tco[] = { { GTIN_Number, (IPTR)st->prefs.contrast }, { GTIN_MaxChars, 4 }, { TAG_DONE, 0 } };
    g = st->g_con = CreateGadgetA(INTEGER_KIND, g, &nco, tco);

    /* Output path & copy printer settings */
    struct NewGadget npath = { 92, 294, 326, 20, (STRPTR)"Out File:", NULL, 17, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tpath[] = { { GTST_String, (IPTR)st->prefs.output_path }, { GTST_MaxChars, 95 }, { TAG_DONE, 0 } };
    g = st->g_path = CreateGadgetA(STRING_KIND, g, &npath, tpath);

    struct NewGadget bapply = { 430, 293, 190, 22, (STRPTR)"Apply Crop/Scale", NULL, 21, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bapply, NULL);

    struct NewGadget npd = { 92, 322, 204, 20, (STRPTR)"Copy Prn:", NULL, 18, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tpd[] = { { GTCY_Labels, (IPTR)g_sc_prn_lbls }, { GTCY_Active, (IPTR)st->prefs.copy_printer_drv }, { TAG_DONE, 0 } };
    g = st->g_pdrv = CreateGadgetA(CYCLE_KIND, g, &npd, tpd);

    struct NewGadget npt = { 354, 322, 128, 20, (STRPTR)"PrnTr:", NULL, 19, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tpt[] = { { GTCY_Labels, (IPTR)g_sc_ptr_lbls }, { GTCY_Active, (IPTR)st->prefs.copy_printer_trans }, { TAG_DONE, 0 } };
    g = st->g_ptr = CreateGadgetA(CYCLE_KIND, g, &npt, tpt);

    struct NewGadget npp = { 540, 322, 80, 20, (STRPTR)"Pt:", NULL, 22, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tpp[] = { { GTIN_Number, (IPTR)st->prefs.copy_printer_port }, { GTIN_MaxChars, 6 }, { TAG_DONE, 0 } };
    g = st->g_pport = CreateGadgetA(INTEGER_KIND, g, &npp, tpp);

    struct NewGadget nph = { 92, 350, 204, 20, (STRPTR)"Prn Host:", NULL, 23, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tph[] = { { GTST_String, (IPTR)st->prefs.copy_printer_host }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    g = st->g_phost = CreateGadgetA(STRING_KIND, g, &nph, tph);

    struct NewGadget nprv = { 318, 352, 18, 16, (STRPTR)"Preview Before Copy", NULL, 24, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tprv[] = { { GTCB_Checked, st->prefs.preview_before_copy ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_prev = CreateGadgetA(CHECKBOX_KIND, g, &nprv, tprv);

    /* Action buttons row */
    struct NewGadget bp  = { 14,  388, 86,  24, (STRPTR)"Preview", NULL, 30, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bp, NULL);
    struct NewGadget bs  = { 108, 388, 72,  24, (STRPTR)"Scan", NULL, 31, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bs, NULL);
    struct NewGadget bsv = { 188, 388, 108, 24, (STRPTR)"Save Image", NULL, 32, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bsv, NULL);
    struct NewGadget bpf = { 304, 388, 118, 24, (STRPTR)"Scan to PDF", NULL, 33, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bpf, NULL);
    struct NewGadget bcp = { 430, 388, 128, 24, (STRPTR)"Copy->Printer", NULL, 34, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bcp, NULL);
    struct NewGadget bcl = { 566, 388, 56,  24, (STRPTR)"Close", NULL, 35, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bcl, NULL);

    st->glist = glist;
    sc_do_acquire(st, TRUE);

    struct TagItem wt[] = {
        { WA_Left, 0 }, { WA_Top, 20 }, { WA_Width, 654 }, { WA_Height, 472 },
        { WA_Title, (IPTR)"AmigaOS Scanner (Canon / HP / Epson)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_REPORTMOUSE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->OnRedraw = sc_app_draw;
        w->OnEvent = sc_app_ev;
        w->OnClose = sc_app_close;
    } else {
        if (st->raw.argb) wb_free(st->raw.argb);
        if (st->out_argb) wb_free(st->out_argb);
        FreeGadgets(glist);
        wb_free(st);
        return;
    }
    if (open_copy_req && st->out_argb) {
        st->prefs.preview_before_copy = 1U;
        (void)scan_copy_to_printer(st->out_argb, st->out_w, st->out_h, &st->prefs,
                                   st->status, sizeof(st->status));
    }
    intuition_redraw_all();
}

void wb_app_scanner(void) {
    wb_app_scanner_ex(-1, 0, 0, 0, 0, 0, 0, FALSE);
}
