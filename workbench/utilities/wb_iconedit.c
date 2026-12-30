/* Clean-room TrueColor Icon Converter & Editor GUI (IconEdit / IconConv)
 * for AmI x64 / AmigaOS 3.2 (icon.library v47.5).
 * Features:
 *  - Imports ANY graphics DataType (PNG, JPG, ILBM, SVG, GIF, WebP, BMP, ICO, TGA, TIFF, ...)
 *  - TrueColor ARGB32 editing up to 256x256 with checkerboard alpha & pixel grid
 *  - Drawing tools: Pencil, Eraser, Flood Fill, Line, Rect, Filled Rect, Ellipse, Picker
 *  - RGBA sliders + 16 quick swatches + Transparent swatch + Brush sizes 1/2/4
 *  - 6-level Undo/Redo, Cut/Copy/Paste, Flip H/V, Rotate 90 CW, Invert, Auto-Selected state
 *  - Resize (16x16..256x256, Bilinear/Nearest), Color Depth (32..1bpp, Floyd-Steinberg Dither)
 *  - Format selector: PNG TrueColor, OS4 Zlib ARGB, GlowIcons, Raw ARGB, NewIcons, MagicWB, Planar
 *  - Metadata-preserving Apply to any app/file/drawer (with or without existing .info)
 *  - Export to PNG/BMP/ILBM/ICO via dt_encode_picture / icon_encode_png_rgba
 *  - toolbar.library top toolbar w/ hover tooltips + window-attached Intuition menus
 *  - Headless ICONCONV CLI command for scripting & automated verification.
 */
#include "wb_port.h"
#include "workbench/workbench.h"
#include "workbench_apps.h"
#include "intuition/intuition.h"
#include "graphics/rastport.h"
#include "libraries/asl.h"
#include "libraries/toolbar.h"
#include "libraries/scanner_vendors.h"

#define IE_UNDO_MAX 6
#define IE_TOOL_PEN    0
#define IE_TOOL_ERASE  1
#define IE_TOOL_FILL   2
#define IE_TOOL_LINE   3
#define IE_TOOL_RECT   4
#define IE_TOOL_FRECT  5
#define IE_TOOL_OVAL   6
#define IE_TOOL_PICK   7

static const struct { UWORD w, h; const char *label; } g_sz_presets[9] = {
    { 16,  16,  "16x16"   },
    { 24,  24,  "24x24"   },
    { 32,  32,  "32x32"   },
    { 40,  36,  "40x36"   },
    { 48,  48,  "48x48"   },
    { 64,  64,  "64x64"   },
    { 96,  96,  "96x96"   },
    { 128, 128, "128x128" },
    { 256, 256, "256x256" },
};

static const UBYTE g_depth_presets[8] = { 32, 24, 16, 8, 4, 3, 2, 1 };
static const char *const g_depth_labels[8] = {
    "32b ARGB", "24b RGB", "16b 565", "8b 256c", "4b 16c", "3b MWB", "2b WB4", "1b Mono"
};

static const UBYTE g_fmt_presets[7] = {
    ICON_FMT_PNG, ICON_FMT_OS4_ARGB, ICON_FMT_GLOWICON,
    ICON_FMT_RAW_TRUECOLOR, ICON_FMT_NEWICON, ICON_FMT_MAGICWB, ICON_FMT_PLANAR
};
static const char *const g_fmt_labels[7] = {
    "PNG TrueCol", "OS4 Zlib", "GlowIcon", "Raw ARGB", "NewIcon", "MagicWB", "Planar"
};

static const char *const g_sel_labels[5] = { "Glow", "Invert", "Emboss", "Darken", "Halo" };
static const char *const g_tool_labels[8] = { "Pen", "Ers", "Fil", "Lin", "Rct", "Box", "Ovl", "Pck" };

static const ULONG g_ie_swatches[16] = {
    0xFF000000U, 0xFFFFFFFFU, 0xFFAAAAAAU, 0xFF555555U,
    0xFFEE3333U, 0xFF33AA44U, 0xFF3366CCU, 0xFFFFCC22U,
    0xFFFF7711U, 0xFF9944CCU, 0xFF22BBCCU, 0xFFFF66AAU,
    0xFF885522U, 0xFF99BBEAU, 0xFF88EE88U, 0xFF2B4C7EU,
};

typedef struct ie_undo_slot {
    ULONG *px;
    UWORD  w, h;
} ie_undo_slot_t;

typedef struct iconedit_st {
    UWORD  w, h;
    ULONG *img[2];          /* 0 = Normal, 1 = Selected */
    ULONG *src_px;          /* Original imported/opened image for non-destructive resize/depth */
    UWORD  src_w, src_h;
    ULONG *clip_px;
    UWORD  clip_w, clip_h;
    ULONG *canvas_fb;       /* Single-blit 360x360 canvas buffer */
    ie_undo_slot_t undo[IE_UNDO_MAX];
    int    undo_cnt;
    ie_undo_slot_t redo[IE_UNDO_MAX];
    int    redo_cnt;
    int    cur_state;       /* 0=Normal, 1=Selected */
    int    tool;
    int    brush;           /* 1, 2, 4 */
    UBYTE  cr, cg, cb, ca;
    int    sz_idx;
    int    depth_idx;
    int    fmt_idx;
    int    sel_style;
    BOOL   bilinear;
    BOOL   dither;
    BOOL   show_grid;
    BOOL   show_checker;
    int    zoom;
    BOOL   drawing;
    int    drag_slider;     /* -1 none, 0=R, 1=G, 2=B, 3=A */
    int    x0, y0, x1, y1;  /* Shape drag endpoints */
    int    hov_x, hov_y;
    char   current_path[192];
    char   target_path[192];
    char   status[112];
    APTR   tb_top;
    struct Menu *menu;
    struct Window *win;
} iconedit_st_t;

static struct Window *g_ie_win = NULL;

/* Canvas & layout geometry relative to (BorderLeft, BorderTop) */
#define IE_CANVAS_X   76
#define IE_CANVAS_Y   10
#define IE_CANVAS_W   360
#define IE_CANVAS_H   360
#define IE_PANEL_X    450
#define IE_PANEL_W    304

/* ==================== Memory & Undo Helpers ==================== */
static void ie_free_slot(ie_undo_slot_t *s) {
    if (s->px) { wb_free(s->px); s->px = NULL; }
    s->w = s->h = 0;
}

static void ie_clear_redo(iconedit_st_t *ie) {
    for (int i = 0; i < IE_UNDO_MAX; i++) ie_free_slot(&ie->redo[i]);
    ie->redo_cnt = 0;
}

static void ie_push_undo(iconedit_st_t *ie) {
    ULONG *cur = ie->img[ie->cur_state];
    if (!cur || !ie->w || !ie->h) return;
    ULONG sz = (ULONG)ie->w * (ULONG)ie->h * 4U;
    ULONG *cp = (ULONG *)wb_malloc(sz);
    if (!cp) return;
    wb_memcpy(cp, cur, sz);
    if (ie->undo_cnt >= IE_UNDO_MAX) {
        ie_free_slot(&ie->undo[0]);
        for (int i = 1; i < IE_UNDO_MAX; i++) ie->undo[i - 1] = ie->undo[i];
        ie->undo_cnt = IE_UNDO_MAX - 1;
    }
    ie->undo[ie->undo_cnt].px = cp;
    ie->undo[ie->undo_cnt].w = ie->w;
    ie->undo[ie->undo_cnt].h = ie->h;
    ie->undo_cnt++;
    ie_clear_redo(ie);
}

static void ie_do_undo(iconedit_st_t *ie) {
    if (ie->undo_cnt <= 0) { wb_strcpy(ie->status, "Nothing to undo"); return; }
    ie_undo_slot_t u = ie->undo[--ie->undo_cnt];
    if (ie->redo_cnt < IE_UNDO_MAX && ie->img[ie->cur_state]) {
        ULONG sz = (ULONG)ie->w * (ULONG)ie->h * 4U;
        ULONG *rc = (ULONG *)wb_malloc(sz);
        if (rc) {
            wb_memcpy(rc, ie->img[ie->cur_state], sz);
            ie->redo[ie->redo_cnt].px = rc;
            ie->redo[ie->redo_cnt].w = ie->w;
            ie->redo[ie->redo_cnt].h = ie->h;
            ie->redo_cnt++;
        }
    }
    if (ie->img[ie->cur_state]) wb_free(ie->img[ie->cur_state]);
    ie->img[ie->cur_state] = u.px;
    ie->w = u.w; ie->h = u.h;
    wb_strcpy(ie->status, "Undo");
}

static void ie_do_redo(iconedit_st_t *ie) {
    if (ie->redo_cnt <= 0) { wb_strcpy(ie->status, "Nothing to redo"); return; }
    ie_undo_slot_t r = ie->redo[--ie->redo_cnt];
    if (ie->undo_cnt < IE_UNDO_MAX && ie->img[ie->cur_state]) {
        ULONG sz = (ULONG)ie->w * (ULONG)ie->h * 4U;
        ULONG *uc = (ULONG *)wb_malloc(sz);
        if (uc) {
            wb_memcpy(uc, ie->img[ie->cur_state], sz);
            ie->undo[ie->undo_cnt].px = uc;
            ie->undo[ie->undo_cnt].w = ie->w;
            ie->undo[ie->undo_cnt].h = ie->h;
            ie->undo_cnt++;
        }
    }
    if (ie->img[ie->cur_state]) wb_free(ie->img[ie->cur_state]);
    ie->img[ie->cur_state] = r.px;
    ie->w = r.w; ie->h = r.h;
    wb_strcpy(ie->status, "Redo");
}

static void ie_set_src(iconedit_st_t *ie, const ULONG *px, UWORD w, UWORD h) {
    if (ie->src_px) { wb_free(ie->src_px); ie->src_px = NULL; }
    if (!px || !w || !h) { ie->src_w = ie->src_h = 0; return; }
    ULONG sz = (ULONG)w * (ULONG)h * 4U;
    ie->src_px = (ULONG *)wb_malloc(sz);
    if (ie->src_px) {
        wb_memcpy(ie->src_px, px, sz);
        ie->src_w = w; ie->src_h = h;
    }
}

static int ie_find_sz_idx(UWORD w, UWORD h) {
    for (int i = 0; i < 9; i++) {
        if (g_sz_presets[i].w == w && g_sz_presets[i].h == h) return i;
    }
    return 4; /* 48x48 */
}

static int ie_find_depth_idx(UBYTE bpp) {
    for (int i = 0; i < 8; i++) if (g_depth_presets[i] == bpp) return i;
    return 0;
}

static int ie_find_fmt_idx(UBYTE fmt) {
    for (int i = 0; i < 7; i++) if (g_fmt_presets[i] == fmt) return i;
    return 0;
}

static void ie_auto_zoom(iconedit_st_t *ie) {
    int zw = IE_CANVAS_W / (ie->w ? ie->w : 1);
    int zh = IE_CANVAS_H / (ie->h ? ie->h : 1);
    int z = zw < zh ? zw : zh;
    if (z < 1) z = 1;
    if (z > 16) z = 16;
    ie->zoom = z;
}

static ULONG ie_cur_color(const iconedit_st_t *ie) {
    return ((ULONG)ie->ca << 24) | ((ULONG)ie->cr << 16) | ((ULONG)ie->cg << 8) | (ULONG)ie->cb;
}

static void ie_set_color(iconedit_st_t *ie, ULONG c) {
    ie->ca = (UBYTE)((c >> 24) & 255U);
    ie->cr = (UBYTE)((c >> 16) & 255U);
    ie->cg = (UBYTE)((c >> 8) & 255U);
    ie->cb = (UBYTE)(c & 255U);
}

/* ==================== Drawing Operations ==================== */
static void ie_plot_brush(ULONG *px, UWORD w, UWORD h, int x, int y, int br, ULONG col) {
    int r0 = -(br / 2);
    int r1 = r0 + br;
    for (int dy = r0; dy < r1; dy++) {
        int py = y + dy;
        if (py < 0 || py >= (int)h) continue;
        for (int dx = r0; dx < r1; dx++) {
            int pxx = x + dx;
            if (pxx < 0 || pxx >= (int)w) continue;
            px[(ULONG)py * w + (ULONG)pxx] = col;
        }
    }
}

static void ie_draw_line(ULONG *px, UWORD w, UWORD h, int x0, int y0, int x1, int y1, int br, ULONG col) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 2048; guard++) {
        ie_plot_brush(px, w, h, x0, y0, br, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void ie_draw_rect_shape(ULONG *px, UWORD w, UWORD h, int x0, int y0, int x1, int y1, BOOL filled, ULONG col) {
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= (int)h) continue;
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= (int)w) continue;
            if (filled || x == x0 || x == x1 || y == y0 || y == y1) {
                px[(ULONG)y * w + (ULONG)x] = col;
            }
        }
    }
}

static void ie_draw_oval_shape(ULONG *px, UWORD w, UWORD h, int x0, int y0, int x1, int y1, ULONG col) {
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    int rx = (x1 - x0) / 2;
    int ry = (y1 - y0) / 2;
    if (rx < 1 || ry < 1) { ie_draw_rect_shape(px, w, h, x0, y0, x1, y1, FALSE, col); return; }
    int cx = (x0 + x1) / 2;
    int cy = (y0 + y1) / 2;
    int rx2 = rx * rx, ry2 = ry * ry;
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= (int)h) continue;
        int dy = y - cy;
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= (int)w) continue;
            int dx = x - cx;
            long v = (long)dx * dx * ry2 + (long)dy * dy * rx2;
            long lim = (long)rx2 * ry2;
            long tol = (long)(rx + ry) * (rx > ry ? rx : ry);
            if (v >= lim - tol && v <= lim + tol) px[(ULONG)y * w + (ULONG)x] = col;
        }
    }
}

static void ie_flood_fill(ULONG *px, UWORD w, UWORD h, int sx, int sy, ULONG new_col) {
    if (sx < 0 || sy < 0 || sx >= (int)w || sy >= (int)h) return;
    ULONG old_col = px[(ULONG)sy * w + (ULONG)sx];
    if (old_col == new_col) return;
    ULONG cap = (ULONG)w * (ULONG)h;
    UWORD *qx = (UWORD *)wb_malloc((size_t)cap * sizeof(UWORD));
    UWORD *qy = (UWORD *)wb_malloc((size_t)cap * sizeof(UWORD));
    if (!qx || !qy) { if (qx) wb_free(qx); if (qy) wb_free(qy); return; }
    ULONG head = 0, tail = 0;
    qx[tail] = (UWORD)sx; qy[tail] = (UWORD)sy; tail++;
    px[(ULONG)sy * w + (ULONG)sx] = new_col;
    while (head < tail) {
        int x = qx[head], y = qy[head]; head++;
        const int ddx[4] = { -1, 1, 0, 0 };
        const int ddy[4] = { 0, 0, -1, 1 };
        for (int k = 0; k < 4; k++) {
            int nx = x + ddx[k], ny = y + ddy[k];
            if (nx >= 0 && ny >= 0 && nx < (int)w && ny < (int)h) {
                ULONG idx = (ULONG)ny * w + (ULONG)nx;
                if (px[idx] == old_col && tail < cap) {
                    px[idx] = new_col;
                    qx[tail] = (UWORD)nx; qy[tail] = (UWORD)ny; tail++;
                }
            }
        }
    }
    wb_free(qx); wb_free(qy);
}

static void ie_flip_h(iconedit_st_t *ie) {
    ULONG *px = ie->img[ie->cur_state];
    if (!px) return;
    ie_push_undo(ie);
    for (UWORD y = 0; y < ie->h; y++) {
        for (UWORD x = 0; x < ie->w / 2; x++) {
            ULONG *a = &px[(ULONG)y * ie->w + x];
            ULONG *b = &px[(ULONG)y * ie->w + (ie->w - 1 - x)];
            ULONG t = *a; *a = *b; *b = t;
        }
    }
    wb_strcpy(ie->status, "Flipped horizontally");
}

static void ie_flip_v(iconedit_st_t *ie) {
    ULONG *px = ie->img[ie->cur_state];
    if (!px) return;
    ie_push_undo(ie);
    for (UWORD y = 0; y < ie->h / 2; y++) {
        for (UWORD x = 0; x < ie->w; x++) {
            ULONG *a = &px[(ULONG)y * ie->w + x];
            ULONG *b = &px[(ULONG)(ie->h - 1 - y) * ie->w + x];
            ULONG t = *a; *a = *b; *b = t;
        }
    }
    wb_strcpy(ie->status, "Flipped vertically");
}

static void ie_rotate_cw(iconedit_st_t *ie) {
    ULONG *px = ie->img[ie->cur_state];
    if (!px) return;
    ie_push_undo(ie);
    UWORD nw = ie->h, nh = ie->w;
    ULONG *dst = (ULONG *)wb_malloc((size_t)nw * (size_t)nh * 4U);
    if (!dst) return;
    for (UWORD y = 0; y < ie->h; y++) {
        for (UWORD x = 0; x < ie->w; x++) {
            dst[(ULONG)x * nw + (nw - 1 - y)] = px[(ULONG)y * ie->w + x];
        }
    }
    wb_free(px);
    ie->img[ie->cur_state] = dst;
    /* Keep other state same dimensions */
    int oth = 1 - ie->cur_state;
    if (ie->img[oth] && (ie->w != nw || ie->h != nh)) {
        ULONG *rs = icon_resize_argb(ie->img[oth], ie->w, ie->h, nw, nh, ie->bilinear);
        if (rs) { wb_free(ie->img[oth]); ie->img[oth] = rs; }
    }
    ie->w = nw; ie->h = nh;
    ie_auto_zoom(ie);
    wb_strcpy(ie->status, "Rotated 90 CW");
}

static void ie_invert(iconedit_st_t *ie) {
    ULONG *px = ie->img[ie->cur_state];
    if (!px) return;
    ie_push_undo(ie);
    ULONG n = (ULONG)ie->w * (ULONG)ie->h;
    for (ULONG i = 0; i < n; i++) {
        if (px[i] >> 24) px[i] = (px[i] & 0xFF000000U) | ((~px[i]) & 0x00FFFFFFU);
    }
    wb_strcpy(ie->status, "Inverted colors");
}

static void ie_regen_selected(iconedit_st_t *ie) {
    if (!ie->img[0]) return;
    ULONG *s = icon_generate_selected(ie->img[0], ie->w, ie->h, ie->sel_style);
    if (s) {
        if (ie->img[1]) wb_free(ie->img[1]);
        ie->img[1] = s;
        wb_snprintf(ie->status, sizeof(ie->status), "Generated Selected (%s)", g_sel_labels[ie->sel_style]);
    }
}

static void ie_do_resize(iconedit_st_t *ie, UWORD nw, UWORD nh) {
    if (nw < 8) nw = 8;
    if (nh < 8) nh = 8;
    if (nw > ICON_MAX_DIM) nw = ICON_MAX_DIM;
    if (nh > ICON_MAX_DIM) nh = ICON_MAX_DIM;
    ie_push_undo(ie);
    const ULONG *base_n = ie->src_px ? ie->src_px : ie->img[0];
    UWORD bw = ie->src_px ? ie->src_w : ie->w;
    UWORD bh = ie->src_px ? ie->src_h : ie->h;
    if (!base_n) return;
    ULONG *rn = icon_resize_argb(base_n, bw, bh, nw, nh, ie->bilinear);
    if (!rn) return;
    if (ie->img[0]) wb_free(ie->img[0]);
    ie->img[0] = rn;
    ULONG *rs = ie->img[1] ? icon_resize_argb(ie->img[1], ie->w, ie->h, nw, nh, ie->bilinear) :
                             icon_generate_selected(rn, nw, nh, ie->sel_style);
    if (ie->img[1]) wb_free(ie->img[1]);
    ie->img[1] = rs;
    ie->w = nw; ie->h = nh;
    ie->sz_idx = ie_find_sz_idx(nw, nh);
    ie_auto_zoom(ie);
    wb_snprintf(ie->status, sizeof(ie->status), "Resized to %dx%d (%s)", (int)nw, (int)nh,
                ie->bilinear ? "Bilinear" : "Nearest");
}

static void ie_do_depth(iconedit_st_t *ie, UBYTE bpp) {
    if (!ie->img[0]) return;
    ie_push_undo(ie);
    icon_convert_depth(ie->img[0], ie->w, ie->h, bpp, ie->dither);
    if (ie->img[1]) icon_convert_depth(ie->img[1], ie->w, ie->h, bpp, ie->dither);
    ie->depth_idx = ie_find_depth_idx(bpp);
    wb_snprintf(ie->status, sizeof(ie->status), "Depth -> %dbpp%s", (int)bpp, ie->dither ? " (FS Dither)" : "");
}

/* ==================== File Operations (ASL Requesters) ==================== */
static BOOL ie_asl_pick(const char *title, const char *init_dir, const char *init_file,
                        BOOL is_save, char *out_path, size_t out_cap) {
    struct TagItem tags[] = {
        { ASLFR_TitleText,     (ULONG)(uintptr_t)title },
        { ASLFR_InitialDrawer, (ULONG)(uintptr_t)(init_dir ? init_dir : "SYS:") },
        { ASLFR_InitialFile,   (ULONG)(uintptr_t)(init_file ? init_file : "") },
        { ASLFR_DoSaveMode,    is_save ? 1UL : 0UL },
        { TAG_DONE, 0 }
    };
    struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, tags);
    if (!fr) return FALSE;
    BOOL ok = AslRequest(fr, NULL) && fr->fr_File[0];
    if (ok) {
        if (fr->fr_Drawer[0]) {
            size_t dl = wb_strlen(fr->fr_Drawer);
            if (fr->fr_Drawer[dl - 1] == ':' || fr->fr_Drawer[dl - 1] == '/')
                wb_snprintf(out_path, out_cap, "%s%s", fr->fr_Drawer, fr->fr_File);
            else
                wb_snprintf(out_path, out_cap, "%s/%s", fr->fr_Drawer, fr->fr_File);
        } else {
            wb_strncpy(out_path, fr->fr_File, out_cap - 1);
            out_path[out_cap - 1] = '\0';
        }
    }
    FreeAslRequest(fr);
    return ok;
}

static void ie_new_blank(iconedit_st_t *ie, UWORD nw, UWORD nh) {
    if (ie->img[0]) wb_free(ie->img[0]);
    if (ie->img[1]) wb_free(ie->img[1]);
    ie->w = nw; ie->h = nh;
    ie->img[0] = (ULONG *)wb_zalloc((size_t)nw * (size_t)nh * 4U);
    ie->img[1] = (ULONG *)wb_zalloc((size_t)nw * (size_t)nh * 4U);
    ie_set_src(ie, ie->img[0], nw, nh);
    ie->current_path[0] = '\0';
    ie->target_path[0] = '\0';
    ie->sz_idx = ie_find_sz_idx(nw, nh);
    ie->depth_idx = 0;
    ie->fmt_idx = 0; /* PNG TrueColor */
    ie_auto_zoom(ie);
    wb_snprintf(ie->status, sizeof(ie->status), "New %dx%d TrueColor icon", (int)nw, (int)nh);
}

static BOOL ie_load_info_path(iconedit_st_t *ie, const char *path) {
    struct DiskObject *dob = icon_get_disk_object_raw(path);
    if (!dob || !dob->do_ARGBNormal || !dob->do_ImgW || !dob->do_ImgH) {
        if (dob) FreeDiskObject(dob);
        wb_snprintf(ie->status, sizeof(ie->status), "No .info for %s", path);
        return FALSE;
    }
    UWORD w = dob->do_ImgW, h = dob->do_ImgH;
    ULONG sz = (ULONG)w * (ULONG)h * 4U;
    ULONG *nrm = (ULONG *)wb_malloc(sz);
    ULONG *sel = dob->do_ARGBSelected ? (ULONG *)wb_malloc(sz) : icon_generate_selected(dob->do_ARGBNormal, w, h, ie->sel_style);
    if (!nrm || !sel) {
        if (nrm) wb_free(nrm);
        if (sel) wb_free(sel);
        FreeDiskObject(dob);
        return FALSE;
    }
    wb_memcpy(nrm, dob->do_ARGBNormal, sz);
    if (dob->do_ARGBSelected) wb_memcpy(sel, dob->do_ARGBSelected, sz);
    if (ie->img[0]) wb_free(ie->img[0]);
    if (ie->img[1]) wb_free(ie->img[1]);
    ie->img[0] = nrm; ie->img[1] = sel;
    ie->w = w; ie->h = h;
    ie_set_src(ie, nrm, w, h);
    ie->sz_idx = ie_find_sz_idx(w, h);
    ie->fmt_idx = ie_find_fmt_idx(dob->do_IconFormat);
    ie->depth_idx = ie_find_depth_idx(dob->do_ColorDepth ? dob->do_ColorDepth : 32);
    wb_strncpy(ie->current_path, path, sizeof(ie->current_path) - 1);
    wb_strncpy(ie->target_path, path, sizeof(ie->target_path) - 1);
    ie_auto_zoom(ie);
    wb_snprintf(ie->status, sizeof(ie->status), "Loaded %s (%dx%d, %db)",
                icon_format_name(dob->do_IconFormat), (int)w, (int)h,
                (int)(dob->do_ColorDepth ? dob->do_ColorDepth : 32));
    FreeDiskObject(dob);
    return TRUE;
}

static BOOL ie_import_path(iconedit_st_t *ie, const char *path) {
    ULONG *raw = NULL; UWORD rw = 0, rh = 0; char dfmt[36];
    if (!icon_import_from_datatype(path, &raw, &rw, &rh, dfmt, sizeof(dfmt)) || !raw) {
        wb_snprintf(ie->status, sizeof(ie->status), "Import failed: %s", path);
        return FALSE;
    }
    ie_set_src(ie, raw, rw, rh);
    UWORD tw = g_sz_presets[ie->sz_idx].w;
    UWORD th = g_sz_presets[ie->sz_idx].h;
    ULONG *scaled = icon_resize_argb(raw, rw, rh, tw, th, ie->bilinear);
    wb_free(raw);
    if (!scaled) return FALSE;
    icon_convert_depth(scaled, tw, th, g_depth_presets[ie->depth_idx], ie->dither);
    ULONG *sel = icon_generate_selected(scaled, tw, th, ie->sel_style);
    if (ie->img[0]) wb_free(ie->img[0]);
    if (ie->img[1]) wb_free(ie->img[1]);
    ie->img[0] = scaled; ie->img[1] = sel;
    ie->w = tw; ie->h = th;
    wb_strncpy(ie->current_path, path, sizeof(ie->current_path) - 1);
    ie_auto_zoom(ie);
    wb_snprintf(ie->status, sizeof(ie->status), "Imported %s %dx%d -> %dx%d",
                dfmt[0] ? dfmt : "Image", (int)rw, (int)rh, (int)tw, (int)th);
    return TRUE;
}

static void ie_apply_to_path(iconedit_st_t *ie, const char *tpath) {
    if (!tpath || !tpath[0] || !ie->img[0]) return;
    BOOL preserved = FALSE;
    UBYTE fmt = g_fmt_presets[ie->fmt_idx];
    UBYTE bpp = g_depth_presets[ie->depth_idx];
    if (icon_apply_to_target(tpath, ie->img[0], ie->img[1], ie->w, ie->h,
                             fmt, bpp, ICONF_CUSTOM, &preserved)) {
        wb_strncpy(ie->target_path, tpath, sizeof(ie->target_path) - 1);
        wb_snprintf(ie->status, sizeof(ie->status), "Applied %s %dx%d %db (%s)",
                    icon_format_name(fmt), (int)ie->w, (int)ie->h, (int)bpp,
                    preserved ? "kept .info meta" : "new .info");
    } else {
        wb_snprintf(ie->status, sizeof(ie->status), "Failed to write .info: %s", tpath);
    }
}

static void ie_export_path(iconedit_st_t *ie, const char *epath) {
    if (!epath || !epath[0] || !ie->img[0]) return;
    size_t l = wb_strlen(epath);
    UBYTE *buf = NULL; ULONG len = 0;
    BOOL ok = FALSE;
    if (l >= 4 && wb_stricmp(epath + l - 4, ".png") == 0) {
        ok = icon_encode_png_rgba(ie->img[ie->cur_state], ie->w, ie->h, NULL, 0, NULL, 0, &buf, &len);
    } else {
        uint8_t fmt = DT_PIC_FMT_PNG;
        if (l >= 4 && wb_stricmp(epath + l - 4, ".bmp") == 0) fmt = DT_PIC_FMT_BMP;
        else if (l >= 4 && wb_stricmp(epath + l - 4, ".ico") == 0) fmt = DT_PIC_FMT_ICO;
        else if (l >= 5 && wb_stricmp(epath + l - 5, ".ilbm") == 0) fmt = DT_PIC_FMT_ILBM;
        else if (l >= 4 && wb_stricmp(epath + l - 4, ".tga") == 0) fmt = DT_PIC_FMT_TGA;
        ok = (dt_encode_picture(fmt, ie->img[ie->cur_state], ie->w, ie->h, 0, &buf, &len) == 0);
    }
    if (ok && buf && len > 0) {
        int rc = wb_file_write_all(epath, buf, len);
        wb_free(buf);
        wb_snprintf(ie->status, sizeof(ie->status), rc == 0 ? "Exported %lu bytes" : "Export write failed", (unsigned long)len);
    } else {
        if (buf) wb_free(buf);
        wb_strcpy(ie->status, "Export encode failed");
    }
}

/* ==================== Menu & Toolbar Actions ==================== */
static void ie_action(iconedit_st_t *ie, struct Window *w, int act) {
    char p[192];
    switch (act) {
        case 1: ie_new_blank(ie, 48, 48); break;
        case 2:
            if (ie_asl_pick("Open .info Icon", "SYS:Tools", "", FALSE, p, sizeof(p))) ie_load_info_path(ie, p);
            break;
        case 3:
            if (ie_asl_pick("Import Graphics DataType", "SYS:Samples", "", FALSE, p, sizeof(p))) ie_import_path(ie, p);
            break;
        case 4:
            if (ie->target_path[0]) ie_apply_to_path(ie, ie->target_path);
            else if (ie_asl_pick("Save .info As", "RAM:", "Custom.info", TRUE, p, sizeof(p))) ie_apply_to_path(ie, p);
            break;
        case 5:
            if (ie_asl_pick("Save .info As", "RAM:", "Custom.info", TRUE, p, sizeof(p))) ie_apply_to_path(ie, p);
            break;
        case 6:
            if (ie_asl_pick("Apply Icon to App / File / Drawer", "SYS:Tools", "", FALSE, p, sizeof(p))) ie_apply_to_path(ie, p);
            break;
        case 7:
            if (ie_asl_pick("Export Image (PNG/BMP/ICO/ILBM)", "RAM:", "icon.png", TRUE, p, sizeof(p))) ie_export_path(ie, p);
            break;
        case 8:
            if (ie->img[ie->cur_state])
                wb_app_print_requester(ie->current_path, ie->img[ie->cur_state], ie->w, ie->h, "IconEdit Print", NULL, FALSE, FALSE);
            break;
        case 10: ie_do_undo(ie); break;
        case 11: ie_do_redo(ie); break;
        case 12: /* Cut */
            if (ie->img[ie->cur_state]) {
                if (ie->clip_px) wb_free(ie->clip_px);
                ULONG sz = (ULONG)ie->w * (ULONG)ie->h * 4U;
                ie->clip_px = (ULONG *)wb_malloc(sz);
                if (ie->clip_px) { wb_memcpy(ie->clip_px, ie->img[ie->cur_state], sz); ie->clip_w = ie->w; ie->clip_h = ie->h; }
                ie_push_undo(ie);
                wb_memset(ie->img[ie->cur_state], 0, sz);
                wb_strcpy(ie->status, "Cut to clipboard");
            }
            break;
        case 13: /* Copy */
            if (ie->img[ie->cur_state]) {
                if (ie->clip_px) wb_free(ie->clip_px);
                ULONG sz = (ULONG)ie->w * (ULONG)ie->h * 4U;
                ie->clip_px = (ULONG *)wb_malloc(sz);
                if (ie->clip_px) { wb_memcpy(ie->clip_px, ie->img[ie->cur_state], sz); ie->clip_w = ie->w; ie->clip_h = ie->h; }
                wb_strcpy(ie->status, "Copied to clipboard");
            }
            break;
        case 14: /* Paste */
            if (ie->clip_px) {
                ie_push_undo(ie);
                ULONG *rs = icon_resize_argb(ie->clip_px, ie->clip_w, ie->clip_h, ie->w, ie->h, ie->bilinear);
                if (rs) { wb_free(ie->img[ie->cur_state]); ie->img[ie->cur_state] = rs; wb_strcpy(ie->status, "Pasted from clipboard"); }
            }
            break;
        case 15:
            if (ie->img[ie->cur_state]) { ie_push_undo(ie); wb_memset(ie->img[ie->cur_state], 0, (ULONG)ie->w * (ULONG)ie->h * 4U); wb_strcpy(ie->status, "Cleared transparent"); }
            break;
        case 16: ie_flip_h(ie); break;
        case 17: ie_flip_v(ie); break;
        case 18: ie_rotate_cw(ie); break;
        case 19: ie_invert(ie); break;
        case 20: ie_regen_selected(ie); break;
        case 21: if (ie->zoom < 16) ie->zoom++; break;
        case 22: if (ie->zoom > 1) ie->zoom--; break;
        case 23: ie->show_grid = !ie->show_grid; break;
        case 24: ie->show_checker = !ie->show_checker; break;
        case 25: ie->bilinear = !ie->bilinear; wb_strcpy(ie->status, ie->bilinear ? "Resize: Bilinear" : "Resize: Nearest"); break;
        case 26: ie->dither = !ie->dither; wb_strcpy(ie->status, ie->dither ? "Dither: Floyd-Steinberg ON" : "Dither: OFF"); break;
        case 27: ie->cur_state = 0; wb_strcpy(ie->status, "Editing Normal image"); break;
        case 28: ie->cur_state = 1; wb_strcpy(ie->status, "Editing Selected image"); break;
        default: break;
    }
    if (w) intuition_redraw_window(w);
}

/* ==================== UI Rendering ==================== */
static void ie_btn(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, const char *lbl, BOOL active) {
    ULONG bg = active ? 0xFF5577AAU : 0xFFB8B8B8U;
    ULONG fg = active ? 0xFFFFFFFFU : 0xFF000000U;
    gfx_fill_rect_argb(rp, x, y, w, h, bg);
    gfx_draw_bevel(rp, x, y, w, h, active, 0xFFFFFFFFU, 0xFF000000U);
    if (lbl) {
        int tw = (int)wb_strlen(lbl) * 6;
        LONG tx = x + (w - tw) / 2;
        if (tx < x + 3) tx = x + 3;
        gfx_draw_text_argb(rp, tx, y + (h / 2) + 4, lbl, -1, fg, 0, FALSE);
    }
}

static void ie_draw(struct Window *w, struct RastPort *rp) {
    iconedit_st_t *ie = (iconedit_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!ie) return;

    /* Left tool palette (x=8..66) */
    for (int i = 0; i < 8; i++) {
        ie_btn(rp, 8, 10 + i * 24, 58, 22, g_tool_labels[i], ie->tool == i);
    }
    gfx_draw_text_argb(rp, 10, 214, "Brush:", -1, 0xFF000000U, 0, FALSE);
    ie_btn(rp, 8,  220, 18, 20, "1", ie->brush == 1);
    ie_btn(rp, 28, 220, 18, 20, "2", ie->brush == 2);
    ie_btn(rp, 48, 220, 18, 20, "4", ie->brush == 4);

    ie_btn(rp, 8, 250, 58, 22, "Normal", ie->cur_state == 0);
    ie_btn(rp, 8, 274, 58, 22, "Select", ie->cur_state == 1);
    ie_btn(rp, 8, 298, 58, 22, "AutoSel", FALSE);
    ie_btn(rp, 8, 324, 58, 22, "Grid", ie->show_grid);
    ie_btn(rp, 8, 348, 58, 22, "Alpha", ie->show_checker);

    /* Center Canvas (single-blit canvas_fb for fast redraw up to 256x256) */
    gfx_draw_bevel(rp, IE_CANVAS_X - 2, IE_CANVAS_Y - 2, IE_CANVAS_W + 4, IE_CANVAS_H + 4, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    ULONG *px = ie->img[ie->cur_state];
    int z = ie->zoom;
    int vis_w = IE_CANVAS_W / z; if (vis_w > (int)ie->w) vis_w = (int)ie->w;
    int vis_h = IE_CANVAS_H / z; if (vis_h > (int)ie->h) vis_h = (int)ie->h;
    int ox = (IE_CANVAS_W - vis_w * z) / 2;
    int oy = (IE_CANVAS_H - vis_h * z) / 2;

    if (px && ie->canvas_fb) {
        ULONG *fb = ie->canvas_fb;
        for (int i = 0; i < IE_CANVAS_W * IE_CANVAS_H; i++) fb[i] = 0xFF404040U;
        int cell = (ie->show_grid && z >= 4) ? (z - 1) : z;
        for (int y = 0; y < vis_h; y++) {
            int fy0 = oy + y * z;
            for (int x = 0; x < vis_w; x++) {
                ULONG c = px[(ULONG)y * ie->w + (ULONG)x];
                ULONG a = (c >> 24) & 255U;
                ULONG bg = ie->show_checker ? (((x + y) & 1) ? 0xFFB8B8B8U : 0xFFDCDCDCU) : 0xFF8899AAU;
                ULONG out = bg;
                if (a == 255U) out = c;
                else if (a > 0U) {
                    ULONG ia = 255U - a;
                    ULONG r = (((c >> 16) & 255U) * a + ((bg >> 16) & 255U) * ia) / 255U;
                    ULONG g = (((c >> 8) & 255U) * a + ((bg >> 8) & 255U) * ia) / 255U;
                    ULONG b = ((c & 255U) * a + (bg & 255U) * ia) / 255U;
                    out = 0xFF000000U | (r << 16) | (g << 8) | b;
                }
                int fx0 = ox + x * z;
                for (int dy = 0; dy < cell; dy++) {
                    ULONG *row = fb + (ULONG)(fy0 + dy) * IE_CANVAS_W + (ULONG)fx0;
                    for (int dx = 0; dx < cell; dx++) row[dx] = out;
                }
            }
        }
        gfx_blit_argb_opaque(rp, IE_CANVAS_X, IE_CANVAS_Y, IE_CANVAS_W, IE_CANVAS_H, fb, IE_CANVAS_W);
    } else if (px) {
        gfx_fill_rect_argb(rp, IE_CANVAS_X, IE_CANVAS_Y, IE_CANVAS_W, IE_CANVAS_H, 0xFF404040U);
        gfx_blit_argb_scaled(rp, IE_CANVAS_X + ox, IE_CANVAS_Y + oy, vis_w * z, vis_h * z, px, ie->w, ie->h);
    }

    /* Right Panel: Live Preview */
    gfx_fill_rect_argb(rp, IE_PANEL_X, 10, IE_PANEL_W, 84, 0xFF7D8E9EU);
    gfx_draw_bevel(rp, IE_PANEL_X, 10, IE_PANEL_W, 84, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    gfx_draw_text_argb(rp, IE_PANEL_X + 8, 22, "Live Preview (Normal / Selected):", -1, 0xFFFFFFFFU, 0, FALSE);
    for (int st = 0; st < 2; st++) {
        LONG bx = IE_PANEL_X + 20 + st * 92;
        LONG by = 28;
        if (ie->img[st]) {
            int pw = ie->w, ph = ie->h;
            if (pw > 56 || ph > 56) {
                int dw = 56, dh = (ph * 56) / pw;
                if (dh > 56) { dh = 56; dw = (pw * 56) / ph; }
                gfx_blit_argb_scaled(rp, bx + (56 - dw) / 2, by + (56 - dh) / 2, dw, dh, ie->img[st], pw, ph);
            } else {
                gfx_blit_argb_alpha(rp, bx + (56 - pw) / 2, by + (56 - ph) / 2, pw, ph, ie->img[st], pw);
            }
        }
        gfx_draw_bevel(rp, bx - 2, by - 2, 60, 60, (ie->cur_state == st), 0xFFFFFFFFU, 0xFF000000U);
    }
    char meta[48];
    wb_snprintf(meta, sizeof(meta), "%dx%d", (int)ie->w, (int)ie->h);
    gfx_draw_text_argb(rp, IE_PANEL_X + 210, 44, meta, -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, IE_PANEL_X + 210, 60, g_fmt_labels[ie->fmt_idx], -1, 0xFFFFEE99U, 0, FALSE);
    gfx_draw_text_argb(rp, IE_PANEL_X + 210, 76, g_depth_labels[ie->depth_idx], -1, 0xFFFFFFFFU, 0, FALSE);

    /* Color Swatches + Transparent */
    ULONG cur_c = ie_cur_color(ie);
    for (int i = 0; i < 16; i++) {
        LONG sx = IE_PANEL_X + (i % 8) * 30;
        LONG sy = 104 + (i / 8) * 22;
        gfx_fill_rect_argb(rp, sx, sy, 26, 18, g_ie_swatches[i]);
        gfx_draw_bevel(rp, sx, sy, 26, 18, (g_ie_swatches[i] == cur_c), 0xFFFFFFFFU, 0xFF000000U);
    }
    ie_btn(rp, IE_PANEL_X + 244, 104, 60, 18, "Transp", ie->ca == 0);
    gfx_fill_rect_argb(rp, IE_PANEL_X + 244, 126, 60, 18, ie->ca ? (cur_c | 0xFF000000U) : 0xFFDCDCDCU);
    gfx_draw_bevel(rp, IE_PANEL_X + 244, 126, 60, 18, TRUE, 0xFFFFFFFFU, 0xFF000000U);

    /* RGBA Sliders (0..255) */
    const char *sl_lbl[4] = { "R", "G", "B", "A" };
    const UBYTE sl_val[4] = { ie->cr, ie->cg, ie->cb, ie->ca };
    const ULONG sl_col[4] = { 0xFFDD3333U, 0xFF33AA44U, 0xFF3366EEU, 0xFF555555U };
    for (int k = 0; k < 4; k++) {
        LONG sy = 152 + k * 20;
        gfx_draw_text_argb(rp, IE_PANEL_X, sy + 12, sl_lbl[k], -1, 0xFF000000U, 0, FALSE);
        gfx_fill_rect_argb(rp, IE_PANEL_X + 16, sy + 2, 240, 12, 0xFFCCCCCCU);
        gfx_fill_rect_argb(rp, IE_PANEL_X + 16, sy + 2, (LONG)((sl_val[k] * 240U) / 255U), 12, sl_col[k]);
        gfx_draw_bevel(rp, IE_PANEL_X + 16, sy + 2, 240, 12, TRUE, 0xFFFFFFFFU, 0xFF000000U);
        char vb[8]; wb_snprintf(vb, sizeof(vb), "%d", (int)sl_val[k]);
        gfx_draw_text_argb(rp, IE_PANEL_X + 264, sy + 12, vb, -1, 0xFF000000U, 0, FALSE);
    }

    /* Converter Controls */
    ie_btn(rp, IE_PANEL_X,       242, 148, 22, "Import Image...", FALSE);
    ie_btn(rp, IE_PANEL_X + 154, 242, 150, 22, "Open .info...", FALSE);

    char sb[40];
    wb_snprintf(sb, sizeof(sb), "Size: %s", g_sz_presets[ie->sz_idx].label);
    ie_btn(rp, IE_PANEL_X,       268, 126, 22, sb, FALSE);
    ie_btn(rp, IE_PANEL_X + 130, 268, 92,  22, ie->bilinear ? "Bilinear" : "Nearest", ie->bilinear);
    ie_btn(rp, IE_PANEL_X + 226, 268, 78,  22, "Resize", FALSE);

    wb_snprintf(sb, sizeof(sb), "Depth: %s", g_depth_labels[ie->depth_idx]);
    ie_btn(rp, IE_PANEL_X,       294, 146, 22, sb, FALSE);
    ie_btn(rp, IE_PANEL_X + 150, 294, 72,  22, "Dither", ie->dither);
    ie_btn(rp, IE_PANEL_X + 226, 294, 78,  22, "Quant", FALSE);

    wb_snprintf(sb, sizeof(sb), "Format: %s", g_fmt_labels[ie->fmt_idx]);
    ie_btn(rp, IE_PANEL_X,       320, 180, 22, sb, FALSE);
    wb_snprintf(sb, sizeof(sb), "Sel: %s", g_sel_labels[ie->sel_style]);
    ie_btn(rp, IE_PANEL_X + 184, 320, 120, 22, sb, FALSE);

    ie_btn(rp, IE_PANEL_X,       348, 148, 24, "Apply to App...", FALSE);
    ie_btn(rp, IE_PANEL_X + 154, 348, 72,  24, "Save", FALSE);
    ie_btn(rp, IE_PANEL_X + 230, 348, 74,  24, "Export", FALSE);

    /* Status Bar & Target Info */
    LONG sy = 382;
    gfx_fill_rect_argb(rp, 8, sy, IE_PANEL_X + IE_PANEL_W - 8, 22, 0xFFE6EBF0U);
    gfx_draw_bevel(rp, 8, sy, IE_PANEL_X + IE_PANEL_W - 8, 22, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    gfx_draw_text_argb(rp, 14, sy + 15, ie->status, -1, 0xFF002255U, 0, FALSE);
    if (ie->hov_x >= 0 && ie->hov_y >= 0 && ie->hov_x < (int)ie->w && ie->hov_y < (int)ie->h && px) {
        ULONG hp = px[(ULONG)ie->hov_y * ie->w + (ULONG)ie->hov_x];
        char hb[36];
        wb_snprintf(hb, sizeof(hb), "(%d,%d) #%08X", ie->hov_x, ie->hov_y, (unsigned int)hp);
        gfx_draw_text_argb(rp, 590, sy + 15, hb, -1, 0xFF333333U, 0, FALSE);
    }
    char tb[128];
    wb_snprintf(tb, sizeof(tb), "Target: %s", ie->target_path[0] ? ie->target_path : "(none - use Apply to App...)");
    gfx_draw_text_argb(rp, 12, sy + 36, tb, -1, 0xFF222222U, 0, FALSE);
}

static BOOL ie_canvas_hit(const iconedit_st_t *ie, LONG ix, LONG iy, int *gx, int *gy) {
    int z = ie->zoom;
    int vis_w = IE_CANVAS_W / z; if (vis_w > (int)ie->w) vis_w = (int)ie->w;
    int vis_h = IE_CANVAS_H / z; if (vis_h > (int)ie->h) vis_h = (int)ie->h;
    int ox = IE_CANVAS_X + (IE_CANVAS_W - vis_w * z) / 2;
    int oy = IE_CANVAS_Y + (IE_CANVAS_H - vis_h * z) / 2;
    if (ix < ox || iy < oy || ix >= ox + vis_w * z || iy >= oy + vis_h * z) return FALSE;
    *gx = (int)((ix - ox) / z);
    *gy = (int)((iy - oy) / z);
    return TRUE;
}

static void ie_ev(struct Window *w, struct IntuiMessage *m) {
    iconedit_st_t *ie = (iconedit_st_t *)w->UserData;
    if (!ie) return;
    if (m->Class == IDCMP_CLOSEWINDOW) {
        if (w->OnClose) w->OnClose(w);
        return;
    }
    if (m->Class == IDCMP_MENUPICK) {
        UWORD code = m->Code;
        int mn = MENUNUM(code), it = ITEMNUM(code);
        if (mn == 0) {
            if (it == 0) ie_action(ie, w, 1);
            else if (it == 1) ie_action(ie, w, 2);
            else if (it == 2) ie_action(ie, w, 3);
            else if (it == 3) ie_action(ie, w, 4);
            else if (it == 4) ie_action(ie, w, 5);
            else if (it == 5) ie_action(ie, w, 6);
            else if (it == 6) ie_action(ie, w, 7);
            else if (it == 7) ie_action(ie, w, 8);
            else if (it == 8 && w->OnClose) w->OnClose(w);
        } else if (mn == 1) {
            if (it == 0) ie_action(ie, w, 10);
            else if (it == 1) ie_action(ie, w, 11);
            else if (it == 2) ie_action(ie, w, 12);
            else if (it == 3) ie_action(ie, w, 13);
            else if (it == 4) ie_action(ie, w, 14);
            else if (it == 5) ie_action(ie, w, 15);
            else if (it == 6) ie_action(ie, w, 16);
            else if (it == 7) ie_action(ie, w, 17);
            else if (it == 8) ie_action(ie, w, 18);
            else if (it == 9) ie_action(ie, w, 19);
            else if (it == 10) ie_action(ie, w, 20);
        } else if (mn == 2) {
            if (it >= 0 && it < 9) { ie_do_resize(ie, g_sz_presets[it].w, g_sz_presets[it].h); intuition_redraw_window(w); }
            else if (it == 9) ie_action(ie, w, 25);
        } else if (mn == 3) {
            if (it >= 0 && it < 8) { ie_do_depth(ie, g_depth_presets[it]); intuition_redraw_window(w); }
            else if (it == 8) ie_action(ie, w, 26);
        } else if (mn == 4) {
            if (it >= 0 && it < 7) { ie->fmt_idx = it; wb_snprintf(ie->status, sizeof(ie->status), "Format: %s", g_fmt_labels[it]); intuition_redraw_window(w); }
        } else if (mn == 5) {
            if (it == 0) ie_action(ie, w, 27);
            else if (it == 1) ie_action(ie, w, 28);
            else if (it == 2) ie_action(ie, w, 23);
            else if (it == 3) ie_action(ie, w, 24);
            else if (it == 4) ie_action(ie, w, 21);
            else if (it == 5) ie_action(ie, w, 22);
        }
        return;
    }

    LONG ix = m->MouseX - w->BorderLeft;
    LONG iy = m->MouseY - w->BorderTop;

    if (m->Class == IDCMP_MOUSEMOVE) {
        int gx = -1, gy = -1;
        if (ie_canvas_hit(ie, ix, iy, &gx, &gy)) {
            ie->hov_x = gx; ie->hov_y = gy;
            if (ie->drawing && ie->img[ie->cur_state]) {
                if (ie->tool == IE_TOOL_PEN) {
                    ie_draw_line(ie->img[ie->cur_state], ie->w, ie->h, ie->x1, ie->y1, gx, gy, ie->brush, ie_cur_color(ie));
                    ie->x1 = gx; ie->y1 = gy;
                } else if (ie->tool == IE_TOOL_ERASE) {
                    ie_draw_line(ie->img[ie->cur_state], ie->w, ie->h, ie->x1, ie->y1, gx, gy, ie->brush, 0U);
                    ie->x1 = gx; ie->y1 = gy;
                } else {
                    ie->x1 = gx; ie->y1 = gy;
                }
            }
            intuition_redraw_window(w);
        } else if (ie->drag_slider >= 0) {
            int val = (int)(((ix - (IE_PANEL_X + 16)) * 255) / 240);
            if (val < 0) val = 0;
            if (val > 255) val = 255;
            if (ie->drag_slider == 0) ie->cr = (UBYTE)val;
            else if (ie->drag_slider == 1) ie->cg = (UBYTE)val;
            else if (ie->drag_slider == 2) ie->cb = (UBYTE)val;
            else if (ie->drag_slider == 3) ie->ca = (UBYTE)val;
            intuition_redraw_window(w);
        }
        return;
    }

    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTUP) {
        if (ie->drawing && ie->img[ie->cur_state]) {
            if (ie->tool == IE_TOOL_LINE) ie_draw_line(ie->img[ie->cur_state], ie->w, ie->h, ie->x0, ie->y0, ie->x1, ie->y1, ie->brush, ie_cur_color(ie));
            else if (ie->tool == IE_TOOL_RECT) ie_draw_rect_shape(ie->img[ie->cur_state], ie->w, ie->h, ie->x0, ie->y0, ie->x1, ie->y1, FALSE, ie_cur_color(ie));
            else if (ie->tool == IE_TOOL_FRECT) ie_draw_rect_shape(ie->img[ie->cur_state], ie->w, ie->h, ie->x0, ie->y0, ie->x1, ie->y1, TRUE, ie_cur_color(ie));
            else if (ie->tool == IE_TOOL_OVAL) ie_draw_oval_shape(ie->img[ie->cur_state], ie->w, ie->h, ie->x0, ie->y0, ie->x1, ie->y1, ie_cur_color(ie));
            ie->drawing = FALSE;
            intuition_redraw_window(w);
        }
        ie->drag_slider = -1;
        return;
    }

    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        /* Left tool buttons */
        if (ix >= 8 && ix < 66) {
            if (iy >= 10 && iy < 10 + 8 * 24) {
                int t = (int)((iy - 10) / 24);
                if (t >= 0 && t < 8) { ie->tool = t; intuition_redraw_window(w); return; }
            }
            if (iy >= 220 && iy < 240) {
                if (ix < 27) ie->brush = 1;
                else if (ix < 47) ie->brush = 2;
                else ie->brush = 4;
                intuition_redraw_window(w); return;
            }
            if (iy >= 250 && iy < 272) { ie_action(ie, w, 27); return; }
            if (iy >= 274 && iy < 296) { ie_action(ie, w, 28); return; }
            if (iy >= 298 && iy < 320) { ie_action(ie, w, 20); return; }
            if (iy >= 324 && iy < 346) { ie_action(ie, w, 23); return; }
            if (iy >= 348 && iy < 370) { ie_action(ie, w, 24); return; }
        }
        /* Canvas click */
        int gx = 0, gy = 0;
        if (ie_canvas_hit(ie, ix, iy, &gx, &gy) && ie->img[ie->cur_state]) {
            if (ie->tool == IE_TOOL_PICK) {
                ie_set_color(ie, ie->img[ie->cur_state][(ULONG)gy * ie->w + (ULONG)gx]);
                wb_strcpy(ie->status, "Picked pixel color");
            } else if (ie->tool == IE_TOOL_FILL) {
                ie_push_undo(ie);
                ie_flood_fill(ie->img[ie->cur_state], ie->w, ie->h, gx, gy, ie_cur_color(ie));
            } else {
                ie_push_undo(ie);
                ie->drawing = TRUE;
                ie->x0 = ie->x1 = gx; ie->y0 = ie->y1 = gy;
                if (ie->tool == IE_TOOL_PEN) ie_plot_brush(ie->img[ie->cur_state], ie->w, ie->h, gx, gy, ie->brush, ie_cur_color(ie));
                else if (ie->tool == IE_TOOL_ERASE) ie_plot_brush(ie->img[ie->cur_state], ie->w, ie->h, gx, gy, ie->brush, 0U);
            }
            intuition_redraw_window(w);
            return;
        }
        /* Right panel interactions */
        if (ix >= IE_PANEL_X && ix < IE_PANEL_X + IE_PANEL_W) {
            if (iy >= 28 && iy < 88) {
                if (ix < IE_PANEL_X + 86) { ie_action(ie, w, 27); return; }
                if (ix >= IE_PANEL_X + 108 && ix < IE_PANEL_X + 172) { ie_action(ie, w, 28); return; }
            }
            if (iy >= 104 && iy < 148) {
                if (ix >= IE_PANEL_X + 244 && iy < 122) { ie->ca = 0; intuition_redraw_window(w); return; }
                int col_i = (int)((ix - IE_PANEL_X) / 30);
                int row_i = (int)((iy - 104) / 22);
                if (col_i >= 0 && col_i < 8 && row_i >= 0 && row_i < 2) {
                    ie_set_color(ie, g_ie_swatches[row_i * 8 + col_i]);
                    intuition_redraw_window(w);
                    return;
                }
            }
            if (iy >= 152 && iy < 232 && ix >= IE_PANEL_X + 16 && ix < IE_PANEL_X + 256) {
                int sl = (int)((iy - 152) / 20);
                int val = (int)(((ix - (IE_PANEL_X + 16)) * 255) / 240);
                if (val < 0) val = 0;
                if (val > 255) val = 255;
                if (sl == 0) ie->cr = (UBYTE)val;
                else if (sl == 1) ie->cg = (UBYTE)val;
                else if (sl == 2) ie->cb = (UBYTE)val;
                else if (sl == 3) ie->ca = (UBYTE)val;
                ie->drag_slider = sl;
                intuition_redraw_window(w);
                return;
            }
            if (iy >= 242 && iy < 264) {
                ie_action(ie, w, (ix < IE_PANEL_X + 152) ? 3 : 2);
                return;
            }
            if (iy >= 268 && iy < 290) {
                if (ix < IE_PANEL_X + 128) ie->sz_idx = (ie->sz_idx + 1) % 9;
                else if (ix < IE_PANEL_X + 224) ie->bilinear = !ie->bilinear;
                else ie_do_resize(ie, g_sz_presets[ie->sz_idx].w, g_sz_presets[ie->sz_idx].h);
                intuition_redraw_window(w);
                return;
            }
            if (iy >= 294 && iy < 316) {
                if (ix < IE_PANEL_X + 148) ie->depth_idx = (ie->depth_idx + 1) % 8;
                else if (ix < IE_PANEL_X + 224) ie->dither = !ie->dither;
                else ie_do_depth(ie, g_depth_presets[ie->depth_idx]);
                intuition_redraw_window(w);
                return;
            }
            if (iy >= 320 && iy < 342) {
                if (ix < IE_PANEL_X + 182) {
                    ie->fmt_idx = (ie->fmt_idx + 1) % 7;
                    wb_snprintf(ie->status, sizeof(ie->status), "Format: %s", g_fmt_labels[ie->fmt_idx]);
                } else {
                    ie->sel_style = (ie->sel_style + 1) % 5;
                    ie_regen_selected(ie);
                }
                intuition_redraw_window(w);
                return;
            }
            if (iy >= 348 && iy < 372) {
                if (ix < IE_PANEL_X + 152) ie_action(ie, w, 6);
                else if (ix < IE_PANEL_X + 228) ie_action(ie, w, 4);
                else ie_action(ie, w, 7);
                return;
            }
        }
    }
}

static struct Menu *ie_build_menu(void) {
    static struct IntuiText it_p[9], it_e[11], it_s[10], it_d[9], it_f[7], it_v[6];
    static struct MenuItem mi_p[9], mi_e[11], mi_s[10], mi_d[9], mi_f[7], mi_v[6];
    static struct Menu menus[6];
    static const char *const lp[9] = { "New (48x48)", "Open .info...", "Import Image...", "Save .info", "Save .info As...", "Apply to App...", "Export Image...", "Print...", "Quit" };
    static const UBYTE cp[9] = { 'N', 'O', 'I', 'S', 0, 'A', 'E', 'P', 'Q' };
    static const char *const le[11] = { "Undo", "Redo", "Cut", "Copy", "Paste", "Clear", "Flip Horiz", "Flip Vert", "Rotate 90 CW", "Invert Colors", "Auto Selected" };
    static const UBYTE ce[11] = { 'Z', 'Y', 'X', 'C', 'V', 0, 0, 0, 0, 0, 0 };
    static const char *const ls[10] = { "16x16", "24x24", "32x32", "40x36 (WB)", "48x48", "64x64", "96x96", "128x128", "256x256", "Toggle Bilinear" };
    static const char *const ld[9] = { "32-bit ARGB", "24-bit RGB", "16-bit RGB565", "8-bit (256 col)", "4-bit (16 col)", "3-bit MagicWB", "2-bit WB 4-col", "1-bit Mono", "Toggle Dither" };
    static const char *const lf[7] = { "PNG TrueColor", "OS4 Zlib ARGB", "GlowIcons IMAG", "Raw ARGB32", "NewIcons IM1/IM2", "MagicWB Planar", "Classic Planar" };
    static const char *const lv[6] = { "Normal State", "Selected State", "Toggle Grid", "Toggle Alpha", "Zoom In", "Zoom Out" };

    wb_memset(menus, 0, sizeof(menus));
    struct { const char *name; struct MenuItem *mi; struct IntuiText *it; const char *const *lbl; const UBYTE *cmd; int n; } spec[6] = {
        { "Project", mi_p, it_p, lp, cp, 9 },
        { "Edit",    mi_e, it_e, le, ce, 11 },
        { "Size",    mi_s, it_s, ls, NULL, 10 },
        { "Depth",   mi_d, it_d, ld, NULL, 9 },
        { "Format",  mi_f, it_f, lf, NULL, 7 },
        { "View",    mi_v, it_v, lv, NULL, 6 },
    };
    WORD mx = 6;
    for (int m = 0; m < 6; m++) {
        menus[m].NextMenu = (m < 5) ? &menus[m + 1] : NULL;
        menus[m].LeftEdge = mx;
        menus[m].Width = (WORD)(wb_strlen(spec[m].name) * 8 + 14);
        menus[m].Height = 16;
        menus[m].Flags = 0x0001U; /* MENUENABLED */
        menus[m].MenuName = (STRPTR)spec[m].name;
        menus[m].FirstItem = &spec[m].mi[0];
        mx += menus[m].Width + 4;
        for (int i = 0; i < spec[m].n; i++) {
            wb_memset(&spec[m].mi[i], 0, sizeof(struct MenuItem));
            wb_memset(&spec[m].it[i], 0, sizeof(struct IntuiText));
            spec[m].it[i].FrontPen = 1;
            spec[m].it[i].IText = (STRPTR)spec[m].lbl[i];
            spec[m].mi[i].NextItem = (i + 1 < spec[m].n) ? &spec[m].mi[i + 1] : NULL;
            spec[m].mi[i].TopEdge = (WORD)(i * 15);
            spec[m].mi[i].Width = 152;
            spec[m].mi[i].Height = 14;
            spec[m].mi[i].Flags = 0x0052U; /* ITEMTEXT | HIGHCOMP | ITEMENABLED */
            spec[m].mi[i].ItemFill = &spec[m].it[i];
            spec[m].mi[i].mi_Label = spec[m].lbl[i];
            if (spec[m].cmd && spec[m].cmd[i]) {
                spec[m].mi[i].Flags |= 0x0004U; /* COMMSEQ */
                spec[m].mi[i].Command = spec[m].cmd[i];
            }
        }
    }
    return &menus[0];
}

static APTR ie_build_toolbar(void) {
    struct TagItem ct[] = {
        { TBA_DockEdge, TB_DOCK_TOP },
        { TBA_TileWidth, 28 },
        { TBA_TileHeight, 26 },
        { TBA_Padding, 2 },
        { TBA_Spacing, 2 },
        { TAG_DONE, 0 }
    };
    APTR tb = win_tb_create(ct);
    if (!tb) return NULL;
    static const struct ToolbarTile tiles[] = {
        { 1,  FULLMENUNUM(0,0,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_NEW,     20, 20, "New",    "New 48x48 TrueColor icon", 0xFF5588CCU },
        { 2,  FULLMENUNUM(0,1,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_OPEN,    20, 20, "Open",   "Open existing .info icon", 0xFF5588CCU },
        { 3,  FULLMENUNUM(0,2,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_FOLDER,  20, 20, "Import", "Import any graphics DataType (PNG/JPG/ILBM/SVG/GIF/ICO/BMP...)", 0xFF44AA55U },
        { 4,  FULLMENUNUM(0,3,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_SAVE,    20, 20, "Save",   "Save .info icon", 0xFF44AA55U },
        { 6,  FULLMENUNUM(0,5,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_RUN,     20, 20, "Apply",  "Apply icon to app/file (preserves existing .info settings)", 0xFFEE8822U },
        { 8,  FULLMENUNUM(0,7,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_PRINT,   20, 20, "Print",  "Print icon preview", 0xFF666688U },
        { 90, MENUNULL,           TBF_SEPARATOR, TBG_NONE,    NULL,                          0,  0, NULL,     NULL, 0 },
        { 10, FULLMENUNUM(1,0,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_UNDO,    20, 20, "Undo",   "Undo last edit", 0xFF5577AAU },
        { 11, FULLMENUNUM(1,1,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_REDO,    20, 20, "Redo",   "Redo last edit", 0xFF5577AAU },
        { 12, FULLMENUNUM(1,2,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_CUT,     20, 20, "Cut",    "Cut image to clipboard", 0xFFCC6644U },
        { 13, FULLMENUNUM(1,3,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_COPY,    20, 20, "Copy",   "Copy image to clipboard", 0xFFCC6644U },
        { 14, FULLMENUNUM(1,4,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_PASTE,   20, 20, "Paste",  "Paste image from clipboard", 0xFFCC6644U },
        { 91, MENUNULL,           TBF_SEPARATOR, TBG_NONE,    NULL,                          0,  0, NULL,     NULL, 0 },
        { 21, FULLMENUNUM(5,4,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_ZOOMIN,  20, 20, "Zoom+",  "Zoom in canvas", 0xFF5588CCU },
        { 22, FULLMENUNUM(5,5,0), 0,             TBG_BUILTIN, (APTR)(uintptr_t)TBI_ZOOMOUT, 20, 20, "Zoom-",  "Zoom out canvas", 0xFF5588CCU },
    };
    for (int i = 0; i < (int)(sizeof(tiles) / sizeof(tiles[0])); i++) {
        win_tb_add_tile_struct(tb, &tiles[i]);
    }
    return tb;
}

static void ie_close(struct Window *w) {
    iconedit_st_t *ie = (iconedit_st_t *)w->UserData;
    w->UserData = NULL;
    if (g_ie_win == w) g_ie_win = NULL;
    if (ie && ie->tb_top) { win_tb_dispose(ie->tb_top); ie->tb_top = NULL; }
    CloseWindow(w);
    if (ie) {
        if (ie->img[0]) wb_free(ie->img[0]);
        if (ie->img[1]) wb_free(ie->img[1]);
        if (ie->src_px) wb_free(ie->src_px);
        if (ie->clip_px) wb_free(ie->clip_px);
        if (ie->canvas_fb) wb_free(ie->canvas_fb);
        for (int i = 0; i < IE_UNDO_MAX; i++) { ie_free_slot(&ie->undo[i]); ie_free_slot(&ie->redo[i]); }
        wb_free(ie);
    }
}

static BOOL is_image_ext(const char *path) {
    static const char *const exts[] = { ".png", ".jpg", ".jpeg", ".ilbm", ".iff", ".bmp", ".gif", ".webp", ".svg", ".ico", ".tga", ".tif", ".tiff", ".ppm", ".qoi", NULL };
    size_t l = wb_strlen(path);
    for (int i = 0; exts[i]; i++) {
        size_t el = wb_strlen(exts[i]);
        if (l > el && wb_stricmp(path + l - el, exts[i]) == 0) return TRUE;
    }
    return FALSE;
}

void wb_app_iconedit(const char *path) {
    if (g_ie_win) {
        if (g_ie_win->IsIconified) UniconifyWindow(g_ie_win);
        ActivateWindow(g_ie_win);
        if (path && path[0]) {
            iconedit_st_t *ie = (iconedit_st_t *)g_ie_win->UserData;
            if (ie) {
                if (is_image_ext(path)) ie_import_path(ie, path);
                else ie_load_info_path(ie, path);
                intuition_redraw_window(g_ie_win);
                gfx_present();
            }
        }
        return;
    }
    iconedit_st_t *ie = (iconedit_st_t *)wb_zalloc(sizeof(iconedit_st_t));
    if (!ie) return;
    ie->canvas_fb = (ULONG *)wb_malloc((size_t)IE_CANVAS_W * (size_t)IE_CANVAS_H * 4U);
    ie->cr = 0x33; ie->cg = 0x66; ie->cb = 0xCC; ie->ca = 0xFF;
    ie->brush = 1;
    ie->bilinear = TRUE;
    ie->dither = FALSE;
    ie->show_grid = TRUE;
    ie->show_checker = TRUE;
    ie->drag_slider = -1;
    ie->hov_x = ie->hov_y = -1;
    ie->sz_idx = 4; /* 48x48 */
    ie_new_blank(ie, 48, 48);

    if (path && path[0]) {
        if (is_image_ext(path)) ie_import_path(ie, path);
        else if (!ie_load_info_path(ie, path)) {
            wb_strncpy(ie->target_path, path, sizeof(ie->target_path) - 1);
            wb_snprintf(ie->status, sizeof(ie->status), "Target: %s (no .info yet)", path);
        }
    } else {
        wb_strcpy(ie->status, "Ready - Import any image or draw TrueColor icon");
    }

    struct TagItem wt[] = {
        { WA_Left, 110 }, { WA_Top, 36 }, { WA_Width, 772 }, { WA_Height, 524 },
        { WA_Title, (IPTR)"IconEdit - TrueColor Icon Converter & Editor" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_REPORTMOUSE },
        { WA_UserData, (IPTR)ie },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (!w) {
        if (ie->img[0]) wb_free(ie->img[0]);
        if (ie->img[1]) wb_free(ie->img[1]);
        if (ie->src_px) wb_free(ie->src_px);
        if (ie->canvas_fb) wb_free(ie->canvas_fb);
        wb_free(ie);
        return;
    }
    ie->win = w;
    ie->menu = ie_build_menu();
    win_tb_set_window_menu(w, ie->menu, TRUE);
    ie->tb_top = ie_build_toolbar();
    if (ie->tb_top) win_tb_attach(w, ie->tb_top, TB_DOCK_TOP);
    w->OnRedraw = ie_draw;
    w->OnEvent = ie_ev;
    w->OnClose = ie_close;
    g_ie_win = w;
    intuition_redraw_all();
    gfx_present();
}

/* ==================== ICONCONV Shell CLI ==================== */
static void ic_tok(const char **pp, char *out, int cap) {
    const char *p = *pp;
    while (*p == ' ' || *p == '\t') p++;
    int n = 0;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && n < cap - 1) out[n++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && n < cap - 1) out[n++] = *p++;
    }
    out[n] = '\0';
    *pp = p;
}

static int parse_icon_fmt(const char *s) {
    if (wb_stricmp(s, "PNG") == 0) return ICON_FMT_PNG;
    if (wb_stricmp(s, "OS4") == 0 || wb_stricmp(s, "OS4_ARGB") == 0) return ICON_FMT_OS4_ARGB;
    if (wb_stricmp(s, "GLOW") == 0 || wb_stricmp(s, "GLOWICON") == 0) return ICON_FMT_GLOWICON;
    if (wb_stricmp(s, "ARGB") == 0 || wb_stricmp(s, "RAW") == 0) return ICON_FMT_RAW_TRUECOLOR;
    if (wb_stricmp(s, "NEWICON") == 0 || wb_stricmp(s, "NI") == 0) return ICON_FMT_NEWICON;
    if (wb_stricmp(s, "MWB") == 0 || wb_stricmp(s, "MAGICWB") == 0) return ICON_FMT_MAGICWB;
    if (wb_stricmp(s, "PLANAR") == 0) return ICON_FMT_PLANAR;
    return -1;
}

int cmd_iconconv(const char *args) {
    extern void kcon_printf(const char *fmt, ...);
    extern void kcon_puts(const char *s);
    const char *p = args ? args : "";
    char tok[192];
    ic_tok(&p, tok, sizeof(tok));
    if (!tok[0]) { wb_app_iconedit(NULL); return 0; }

    if (wb_stricmp(tok, "INFO") == 0) {
        char path[192]; ic_tok(&p, path, sizeof(path));
        if (!path[0]) { kcon_puts("Usage: ICONCONV INFO <path>\n"); return 5; }
        struct DiskObject *dob = icon_get_disk_object_raw(path);
        if (!dob) { kcon_printf("ICONCONV: no .info for '%s'\n", path); return 10; }
        kcon_printf("Icon: %s\n  Format=%s Size=%dx%d Depth=%d Custom=%d Type=%d Stack=%ld Pos=(%ld,%ld)\n",
                    path, icon_format_name(dob->do_IconFormat), (int)dob->do_ImgW, (int)dob->do_ImgH,
                    (int)(dob->do_ColorDepth ? dob->do_ColorDepth : 32),
                    (dob->do_IconFlags & ICONF_CUSTOM) ? 1 : 0, (int)dob->do_Type,
                    (long)dob->do_StackSize, (long)dob->do_CurrentX, (long)dob->do_CurrentY);
        if (dob->do_DefaultTool) kcon_printf("  DefaultTool=%s\n", dob->do_DefaultTool);
        if (dob->do_ToolWindow)  kcon_printf("  ToolWindow=%s\n", dob->do_ToolWindow);
        kcon_printf("  ToolTypes=%d\n", dob->do_ToolTypeCount);
        for (int i = 0; i < dob->do_ToolTypeCount && i < 8; i++) {
            if (dob->do_ToolTypes[i]) kcon_printf("    %s\n", dob->do_ToolTypes[i]);
        }
        FreeDiskObject(dob);
        return 0;
    }

    if (wb_stricmp(tok, "IMPORT") == 0) {
        char img_path[192], target_path[192];
        img_path[0] = target_path[0] = '\0';
        ic_tok(&p, img_path, sizeof(img_path));
        UWORD tw = 48, th = 48;
        UBYTE fmt = ICON_FMT_PNG;
        UBYTE bpp = 32;
        BOOL dither = FALSE, bilinear = TRUE;
        char opt[64];
        while (1) {
            ic_tok(&p, opt, sizeof(opt));
            if (!opt[0]) break;
            if (wb_stricmp(opt, "APPLY") == 0 || wb_stricmp(opt, "TO") == 0) {
                ic_tok(&p, target_path, sizeof(target_path));
            } else if (wb_stricmp(opt, "SIZE") == 0) {
                char szs[32]; ic_tok(&p, szs, sizeof(szs));
                const char *xp = wb_strchr(szs, 'x');
                if (!xp) xp = wb_strchr(szs, 'X');
                if (xp) { tw = (UWORD)wb_atoi(szs); th = (UWORD)wb_atoi(xp + 1); }
                else if (szs[0]) { tw = th = (UWORD)wb_atoi(szs); }
            } else if (wb_stricmp(opt, "DEPTH") == 0) {
                char ds[16]; ic_tok(&p, ds, sizeof(ds));
                int v = wb_atoi(ds);
                if (v >= 1 && v <= 32) bpp = (UBYTE)v;
            } else if (wb_stricmp(opt, "FORMAT") == 0) {
                char fs[32]; ic_tok(&p, fs, sizeof(fs));
                int f = parse_icon_fmt(fs);
                if (f >= 0) fmt = (UBYTE)f;
            } else if (wb_stricmp(opt, "DITHER") == 0) {
                dither = TRUE;
            } else if (wb_stricmp(opt, "NEAREST") == 0) {
                bilinear = FALSE;
            }
        }
        if (!img_path[0] || !target_path[0]) {
            kcon_puts("Usage: ICONCONV IMPORT <img> APPLY <target> [SIZE WxH] [DEPTH bpp] [FORMAT PNG|OS4|GLOW|ARGB|NEWICON|MWB|PLANAR] [DITHER] [NEAREST]\n");
            return 5;
        }
        ULONG *raw = NULL; UWORD rw = 0, rh = 0; char dfmt[36];
        if (!icon_import_from_datatype(img_path, &raw, &rw, &rh, dfmt, sizeof(dfmt)) || !raw) {
            kcon_printf("ICONCONV: failed to import '%s'\n", img_path);
            return 10;
        }
        ULONG *scaled = icon_resize_argb(raw, rw, rh, tw, th, bilinear);
        wb_free(raw);
        if (!scaled) { kcon_puts("ICONCONV: out of memory resizing\n"); return 20; }
        icon_convert_depth(scaled, tw, th, bpp, dither);
        ULONG *sel = icon_generate_selected(scaled, tw, th, ICON_SEL_GLOW);
        BOOL preserved = FALSE;
        BOOL ok = icon_apply_to_target(target_path, scaled, sel, tw, th, fmt, bpp, ICONF_CUSTOM, &preserved);
        wb_free(scaled);
        if (sel) wb_free(sel);
        if (!ok) { kcon_printf("ICONCONV: failed to apply to '%s'\n", target_path); return 10; }
        kcon_printf("ICONCONV OK: %s (%s %dx%d) -> %s [%s %dx%d %dbpp preserved_meta=%d]\n",
                    img_path, dfmt[0] ? dfmt : "img", (int)rw, (int)rh,
                    target_path, icon_format_name(fmt), (int)tw, (int)th, (int)bpp, preserved ? 1 : 0);
        return 0;
    }

    /* Single argument: open GUI on that path */
    wb_app_iconedit(tok);
    return 0;
}
