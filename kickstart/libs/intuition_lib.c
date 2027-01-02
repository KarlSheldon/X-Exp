#include "wb_port.h"
#include "intuition/intuition.h"
#include "intuition/classusr.h"
#include "libraries/gadtools.h"
#include "libraries/asl.h"
#include "libraries/diskfont.h"
#include "libraries/commodities.h"
#include "libraries/keymap.h"
#include "graphics/layers.h"
#include "libraries/toolbar.h"

/* Clean-room AmigaOS intuition.library v47.20 (OS 3.1/3.2 look & feel):
 *  - Authentic 3D beveled windows: Close, Dragbar, Iconify (3.2), Zoom/Zip, Depth,
 *    bottom-right Sizing gadget, H/V proportional scrollbars + arrows!
 *  - Pull-down menu bar activated by RMB (or clicking screen bar) with submenus,
 *    checkmarks, ghosted items, and Right-Amiga/Left-Alt keyboard shortcuts!
 *  - Full BOOPSI object dispatcher (MakeClass/NewObjectA/SetAttrsA/GetAttr/DoMethodA)
 *  - Software AmigaOS 3.1/3.2 arrow pointer & busy clock pointer!
 *  - Modal EasyRequestArgs / AutoRequest dialogs! */

static struct Screen *g_wb_screen = NULL;
static struct Screen *g_front_screen = NULL;
static struct Window *g_active_win = NULL;

static inline struct Screen *active_screen(void) {
    return g_front_screen ? g_front_screen : g_wb_screen;
}

#define MAX_PUB_SCREENS 16
static struct {
    struct Screen *scr;
    char name[64];
} g_pub_screens[MAX_PUB_SCREENS];

static BOOL pub_str_eq(const char *a, const char *b) {
    if (!a || !b) return FALSE;
    while (*a && *b) {
        if (*a != *b) return FALSE;
        a++; b++;
    }
    return (*a == '\0' && *b == '\0');
}

static void pub_screen_register(struct Screen *s, const char *name) {
    if (!s || !name || !name[0]) return;
    int free_slot = -1;
    for (int i = 0; i < MAX_PUB_SCREENS; i++) {
        if (g_pub_screens[i].scr == s) {
            wb_strncpy(g_pub_screens[i].name, name, sizeof(g_pub_screens[i].name) - 1);
            g_pub_screens[i].name[sizeof(g_pub_screens[i].name) - 1] = '\0';
            return;
        }
        if (!g_pub_screens[i].scr && free_slot < 0) free_slot = i;
    }
    if (free_slot >= 0) {
        g_pub_screens[free_slot].scr = s;
        wb_strncpy(g_pub_screens[free_slot].name, name, sizeof(g_pub_screens[free_slot].name) - 1);
        g_pub_screens[free_slot].name[sizeof(g_pub_screens[free_slot].name) - 1] = '\0';
    }
}

static void pub_screen_unregister(struct Screen *s) {
    if (!s) return;
    for (int i = 0; i < MAX_PUB_SCREENS; i++) {
        if (g_pub_screens[i].scr == s) {
            g_pub_screens[i].scr = NULL;
            g_pub_screens[i].name[0] = '\0';
        }
    }
}

static void screen_unlink(struct Screen *s) {
    if (!s) return;
    if (g_front_screen == s) {
        g_front_screen = s->NextScreen;
        s->NextScreen = NULL;
        return;
    }
    struct Screen *p = g_front_screen;
    int guard = 0;
    while (p && p->NextScreen && guard++ < 64) {
        if (p->NextScreen == s) {
            p->NextScreen = s->NextScreen;
            s->NextScreen = NULL;
            return;
        }
        p = p->NextScreen;
    }
    s->NextScreen = NULL;
}

static void screen_prepend(struct Screen *s) {
    if (!s) return;
    screen_unlink(s);
    s->NextScreen = g_front_screen;
    g_front_screen = s;
}

static void screen_append(struct Screen *s) {
    if (!s) return;
    screen_unlink(s);
    if (!g_front_screen) { g_front_screen = s; return; }
    struct Screen *p = g_front_screen;
    int guard = 0;
    while (p->NextScreen && guard++ < 64) p = p->NextScreen;
    p->NextScreen = s;
}
#ifdef PFS3_FREESTANDING
extern void exec_sync_lib_bases(struct Window *act_win, struct Screen *act_scr,
                                struct Screen *first_scr, WORD mx, WORD my,
                                ULONG sec, ULONG usec, struct TextFont *def_font,
                                WORD scr_w, WORD scr_h);
#endif
static void sync_bases_now(void);
static LONG g_mx = 512, g_my = 384;
static BOOL g_lmb = FALSE, g_rmb = FALSE, g_busy = FALSE, g_ptr_hidden = FALSE;
static BOOL g_rmb_trapped = FALSE;
static intuition_scr_input_cb_t g_custom_scr_input_cb = NULL;
void intuition_set_custom_screen_input_cb(intuition_scr_input_cb_t cb) { g_custom_scr_input_cb = cb; }
static BOOL g_blanked = FALSE;
static int  g_ptr_preset = 0;
static BOOL g_custom_ptr_en = FALSE;
static ULONG g_custom_ptr[256];
static LONG g_custom_hot_x = 0, g_custom_hot_y = 0;
static int  g_mouse_speed = 1;
static int  g_mouse_accel_thresh = 0;
static int  g_mouse_accel_mult = 1;
static BOOL g_button_swap = FALSE;
static int  g_dblclick_ms = 650;
static UWORD g_cur_key_qual = 0;
static BOOL g_clicktofront_active = FALSE;
static UWORD g_ctf_qual_mask = 0;
static BOOL g_ctf_single_click = FALSE;
static BOOL g_ctf_shift_back = TRUE;
static ULONG g_last_lmb_ms = 0, g_last_activity_ms = 0;
static LONG g_last_lmb_x = -1, g_last_lmb_y = -1;
static ULONG g_rmb_down_ms = 0;
static LONG g_rmb_down_x = -1, g_rmb_down_y = -1;
static char g_bar_right[96] = "";
static struct TextFont *g_default_font = NULL;
static ULONG g_ib_lock = 0;
static BOOL g_beep_flash = FALSE;
static UWORD g_dri_pens[12] = { 0, 1, 2, 3, 2, 1, 3, 0, 2, 1, 2, 1 };

/* Callbacks registered by Workbench desktop */
static void (*g_desktop_redraw_cb)(struct Screen *scr, struct RastPort *rp) = NULL;
static void (*g_blanker_cb)(struct Screen *scr, struct RastPort *rp, BOOL active) = NULL;
static void (*g_win_snap_cb)(struct Window *win, UWORD qual) = NULL;
static void (*g_desktop_click_cb)(LONG mx, LONG my, UWORD btn, BOOL dbl, UWORD qual) = NULL;
static void (*g_desktop_drag_move_cb)(LONG mx, LONG my) = NULL;
static void (*g_desktop_drag_up_cb)(LONG mx, LONG my) = NULL;
static BOOL (*g_desktop_rmb_cb)(LONG mx, LONG my, UWORD qual) = NULL;
static void (*g_iconify_add_cb)(struct Window *win) = NULL;
static void (*g_iconify_rm_cb)(struct Window *win) = NULL;
static void (*g_beep_cb)(void) = NULL;
static struct Menu *g_default_menu = NULL;
static void (*g_default_menu_cb)(UWORD code) = NULL;

/* Drag / Resize / Scroll interaction state */
enum { DRAG_NONE = 0, DRAG_WIN_MOVE, DRAG_WIN_SIZE, DRAG_VSCROLL, DRAG_HSCROLL, DRAG_DESKTOP, DRAG_GAD_SLIDER, DRAG_STR_SEL };
static int g_drag_mode = DRAG_NONE;
static struct Window *g_drag_win = NULL;
static LONG g_drag_ox = 0, g_drag_oy = 0;
static WORD g_drag_orig_x = 0, g_drag_orig_y = 0, g_drag_orig_w = 0, g_drag_orig_h = 0;
static LONG g_scroll_grab_off = 0;

/* System-wide GTYP_STRGADGET / STRING_KIND / INTEGER_KIND text selection state */
static struct Window *g_str_sel_win = NULL;
static struct Gadget *g_str_sel_gad = NULL;
static int g_str_sel_anchor = -1;
static LONG g_str_drag_gx = 0;

static void str_sel_clear(void) {
    g_str_sel_win = NULL;
    g_str_sel_gad = NULL;
    g_str_sel_anchor = -1;
}

static BOOL str_sel_get_range(const struct Window *w, const struct Gadget *g,
                              const struct StringInfo *si, int *out_s0, int *out_s1) {
    if (!w || !g || !si || !si->Buffer) return FALSE;
    if (g_str_sel_win != w || g_str_sel_gad != g || g_str_sel_anchor < 0) return FALSE;
    int len = (int)wb_strlen(si->Buffer);
    int a = g_str_sel_anchor;
    int b = si->BufferPos;
    if (a < 0) a = 0;
    if (a > len) a = len;
    if (b < 0) b = 0;
    if (b > len) b = len;
    if (a == b) return FALSE;
    if (out_s0) *out_s0 = (a < b) ? a : b;
    if (out_s1) *out_s1 = (a > b) ? a : b;
    return TRUE;
}

static int str_x_to_pos(struct RastPort *rp, const char *s, LONG local_x) {
    if (!s || local_x <= 0) return 0;
    int len = (int)wb_strlen(s);
    LONG prev = 0;
    for (int i = 1; i <= len; i++) {
        LONG w = (LONG)(rp ? TextLength(rp, s, (ULONG)i) : (i * 8));
        if (local_x < (prev + w) / 2) return i - 1;
        prev = w;
    }
    return len;
}

static void str_sel_delete_range(struct Window *w, struct Gadget *g, struct StringInfo *si, int *io_pos, int *io_len) {
    int s0 = 0, s1 = 0;
    if (!str_sel_get_range(w, g, si, &s0, &s1)) return;
    int len = *io_len;
    if (s1 > len) s1 = len;
    if (s0 < 0) s0 = 0;
    if (s1 > s0) {
        wb_memmove(si->Buffer + s0, si->Buffer + s1, (size_t)(len - s1 + 1));
        len -= (s1 - s0);
        *io_len = len;
        *io_pos = s0;
        si->BufferPos = (WORD)s0;
        si->NumChars = (WORD)len;
    }
    str_sel_clear();
}

/* Pull-down & MagicMenu pop-up menu state */
static BOOL g_menu_open = FALSE;
static BOOL g_menu_popup = FALSE;
static LONG g_menu_pop_x = 0, g_menu_pop_y = 0;
static struct Menu *g_open_menu_strip = NULL;
static struct Window *g_menu_win = NULL;
static int g_sel_menu = -1, g_sel_item = -1, g_sel_sub = -1;
static int g_last_sel_menu = 0;

/* Font anti-alias / shadow settings (from Font Prefs) */
static BOOL g_fx_icon_aa = TRUE, g_fx_icon_sh = TRUE;
static BOOL g_fx_sys_aa  = TRUE, g_fx_sys_sh  = FALSE;
static BOOL g_fx_menu_aa = TRUE, g_fx_menu_sh = FALSE;

/* MagicMenu clone preferences (from Menu Prefs / menu.prefs) */
static BOOL  g_mm_enabled = TRUE;
static BOOL  g_mm_active_cx = TRUE;
static BOOL  g_mm_sticky = TRUE;
static UBYTE g_mm_style = 1;           /* 0=Flat, 1=MagicMenu 3D, 2=Classic Retro, 3=Modern Shadow */
static BOOL  g_mm_drop_shadow = TRUE;
static BOOL  g_mm_remember_last = TRUE;
static BOOL  g_mm_keyboard_nav = TRUE;
static UBYTE g_mm_hi_style = 0;        /* 0=Accent Bar, 1=Invert, 2=3D Raised */
static UBYTE g_mm_opacity_pct = 96;    /* 50..100 */

void intuition_set_font_fx(BOOL icon_aa, BOOL icon_sh, BOOL sys_aa, BOOL sys_sh, BOOL menu_aa, BOOL menu_sh) {
    g_fx_icon_aa = icon_aa; g_fx_icon_sh = icon_sh;
    g_fx_sys_aa  = sys_aa;  g_fx_sys_sh  = sys_sh;
    g_fx_menu_aa = menu_aa; g_fx_menu_sh = menu_sh;
    (void)g_fx_icon_aa; (void)g_fx_icon_sh;
}

void intuition_set_magicmenu_opts(BOOL enabled, BOOL sticky, UBYTE style, BOOL drop_shadow,
                                  BOOL remember_last, BOOL keyboard_nav, UBYTE hi_style, UBYTE opacity_pct) {
    g_mm_enabled = enabled;
    g_mm_sticky = sticky;
    g_mm_style = (style <= 3) ? style : 1;
    g_mm_drop_shadow = drop_shadow;
    g_mm_remember_last = remember_last;
    g_mm_keyboard_nav = keyboard_nav;
    g_mm_hi_style = (hi_style <= 2) ? hi_style : 0;
    g_mm_opacity_pct = (opacity_pct >= 50 && opacity_pct <= 100) ? opacity_pct : 96;
}

void intuition_set_magicmenu_active(BOOL active) { g_mm_active_cx = active; }

/* Active pressed gadget */
static struct Gadget *g_active_gad = NULL;
static struct Window *g_active_gad_win = NULL;
static struct Requester *g_active_gad_req = NULL;

/* Backing-store pixel saves for active modal Requesters */
#define MAX_ACTIVE_REQS 8
typedef struct req_save {
    struct Requester *req;
    struct Window    *win;
    LONG x, y, w, h;
    ULONG *saved_px;
} req_save_t;
static req_save_t g_req_saves[MAX_ACTIVE_REQS];

/* Pointer save-under buffer (24x24 pixels) */
static ULONG g_ptr_under[24 * 24];
static LONG g_ptr_ux = -1, g_ptr_uy = -1;
static BOOL g_ptr_saved = FALSE;

static void redraw_window_raw(struct Window *win);
static void draw_screen_bar(struct Screen *scr);
static void draw_open_menus(struct Screen *scr);
static void restore_pointer_under(void);

/* USB/PS2 HID modifier byte -> Amiga IEQUALIFIER_* bitmask */
static UWORD hid_mod_to_amiga_qual(UBYTE mod) {
    UWORD q = 0;
    if (mod & 0x01U) q |= IEQUALIFIER_CONTROL;
    if (mod & 0x02U) q |= IEQUALIFIER_LSHIFT;
    if (mod & 0x04U) q |= IEQUALIFIER_LALT;
    if (mod & 0x08U) q |= IEQUALIFIER_LCOMMAND;
    if (mod & 0x10U) q |= IEQUALIFIER_CONTROL;
    if (mod & 0x20U) q |= IEQUALIFIER_RSHIFT;
    if (mod & 0x40U) q |= IEQUALIFIER_RALT;
    if (mod & 0x80U) q |= IEQUALIFIER_RCOMMAND;
    return q;
}

/* BOOPSI class registry & dispatcher live in kickstart/libs/boopsi_core.c */

static void handle_mouse_button(BOOL new_lmb, BOOL new_rmb, UWORD qual);
static void handle_key_event(UWORD rawkey, UBYTE ascii, UWORD amiga_qual, BOOL is_up);

static void cx_ievent_injector_cb(const struct InputEvent *ie) {
    if (!ie) return;
    if (ie->ie_Class == IECLASS_RAWKEY) {
        UBYTE asc = 0;
        char buf[4];
        if (MapRawKey(ie->ie_Code & 0x7FU, ie->ie_Qualifier, buf, 1, AskKeyMapDefault()) > 0) asc = (UBYTE)buf[0];
        handle_key_event(ie->ie_Code & 0x7FU, asc, ie->ie_Qualifier, (ie->ie_Code & 0x80U) != 0);
    } else if (ie->ie_Class == IECLASS_RAWMOUSE) {
        BOOL nl = g_lmb, nr = g_rmb;
        if (ie->ie_Code == SELECTDOWN) nl = TRUE;
        else if (ie->ie_Code == SELECTUP) nl = FALSE;
        else if (ie->ie_Code == MENUDOWN) nr = TRUE;
        else if (ie->ie_Code == MENUUP) nr = FALSE;
        if (ie->ie_X || ie->ie_Y) {
            struct Screen *scr = active_screen();
            if (scr) {
                LONG nx = g_mx + (LONG)ie->ie_X;
                LONG ny = g_my + (LONG)ie->ie_Y;
                if (nx < 0) nx = 0;
                if (ny < 0) ny = 0;
                if (nx >= scr->Width) nx = scr->Width - 1;
                if (ny >= scr->Height) ny = scr->Height - 1;
                g_mx = nx; g_my = ny;
            }
        }
        if (nl != g_lmb || nr != g_rmb) handle_mouse_button(nl, nr, ie->ie_Qualifier);
    }
}

/* Mixed-mode Z-order screen compositor (m68k_kernel/gui/gfx_screen_sprite_engine.c) */
extern void gfx_set_screen_list_head(struct Screen **head_ptr);
extern BOOL gfx_is_multi_screen_active(struct Screen *front_screen);
extern void gfx_screen_classify_mode(struct Screen *s, ULONG display_id, UWORD w, UWORD h, UWORD depth);
extern struct BitMap *gfx_screen_alloc_backing(UWORD w, UWORD h, UWORD depth, ULONG mode_flags);
extern void gfx_screen_free_backing(struct BitMap *bm);
extern void gfx_composite_screens_zorder(struct BitMap *dst_bm, struct Screen *front_screen);
extern struct ColorMap *gfx_get_global_cm(void);

/* ==================== Init & Callbacks ==================== */
void intuition_init(void) {
    gfx_init_compositor();
    gfx_set_screen_list_head(&g_front_screen);
    if (!g_default_font) g_default_font = font_builtin_topaz(8);
    intuition_register_base_classes();
    cx_set_ievent_injector(cx_ievent_injector_cb);
    g_last_activity_ms = wb_millis();
}

void intuition_set_desktop_redraw(void (*fn)(struct Screen *, struct RastPort *)) { g_desktop_redraw_cb = fn; }
void intuition_set_blanker_hook(void (*fn)(struct Screen *, struct RastPort *, BOOL)) { g_blanker_cb = fn; }
void intuition_set_win_snap_hook(void (*fn)(struct Window *, UWORD)) { g_win_snap_cb = fn; }
int intuition_get_window_list(struct Window **out, int max) {
    int n = 0;
    struct Screen *scr = active_screen();
    if (!scr || !out || max <= 0) return 0;
    for (struct Window *w = scr->FirstWindow; w && n < max; w = w->NextWindow) {
        if (w->Flags & WFLG_BACKDROP) continue;
        out[n++] = w;
    }
    return n;
}
void intuition_set_mouse_accel(int thresh, int mult) {
    g_mouse_accel_thresh = (thresh < 0) ? 0 : thresh;
    g_mouse_accel_mult = (mult < 1) ? 1 : ((mult > 4) ? 4 : mult);
}
void intuition_set_button_swap(BOOL swap) { g_button_swap = swap; }
void intuition_set_clicktofront_opts(UWORD qual_mask, BOOL single_click, BOOL send_to_back_shift) {
    g_ctf_qual_mask = qual_mask;
    g_ctf_single_click = single_click;
    g_ctf_shift_back = send_to_back_shift;
}
void intuition_set_menu_active_query(void (*cb)(LONG, LONG, UWORD, BOOL, UWORD)) { g_desktop_click_cb = cb; }
void intuition_set_desktop_drag(void (*mv)(LONG, LONG), void (*up)(LONG, LONG)) {
    g_desktop_drag_move_cb = mv; g_desktop_drag_up_cb = up;
}
void intuition_set_desktop_rmb_cb(BOOL (*cb)(LONG, LONG, UWORD)) {
    g_desktop_rmb_cb = cb;
}
void intuition_register_iconified_appicon(void (*add_cb)(struct Window *), void (*rm_cb)(struct Window *)) {
    g_iconify_add_cb = add_cb; g_iconify_rm_cb = rm_cb;
}
static LONG (*g_tray_draw_cb)(struct Screen *scr, struct RastPort *rp, LONG bh) = NULL;
static BOOL (*g_tray_click_cb)(LONG mx, LONG my, BOOL dbl) = NULL;

void intuition_set_bar_tray_cb(LONG (*draw_fn)(struct Screen *scr, struct RastPort *rp, LONG bh),
                               BOOL (*click_fn)(LONG mx, LONG my, BOOL dbl)) {
    g_tray_draw_cb = draw_fn;
    g_tray_click_cb = click_fn;
}

void intuition_set_screen_bar_info(const char *s) {
    if (s) wb_strncpy(g_bar_right, s, sizeof(g_bar_right) - 1);
}
void intuition_set_default_menu(struct Menu *m, void (*cb)(UWORD)) {
    g_default_menu = m; g_default_menu_cb = cb;
}
void intuition_set_busy(BOOL b) { g_busy = b; }
void intuition_set_pointer_preset(int p) { g_ptr_preset = p; g_custom_ptr_en = FALSE; }
void intuition_set_custom_pointer(const ULONG *argb16x16, LONG hot_x, LONG hot_y, BOOL enable) {
    if (enable && argb16x16) {
        wb_memcpy(g_custom_ptr, argb16x16, sizeof(g_custom_ptr));
        g_custom_hot_x = hot_x;
        g_custom_hot_y = hot_y;
        g_custom_ptr_en = TRUE;
    } else {
        g_custom_ptr_en = FALSE;
    }
}
void intuition_set_beep_hook(void (*fn)(void)) { g_beep_cb = fn; }
void intuition_set_clicktofront_active(BOOL active) { g_clicktofront_active = active; }
void intuition_set_mouse_speed(int s) { g_mouse_speed = (s < 1) ? 1 : ((s > 4) ? 4 : s); }
void intuition_set_dblclick_ms(int ms) { g_dblclick_ms = (ms < 150) ? 150 : ((ms > 900) ? 900 : ms); }
void intuition_set_pointer_hidden(BOOL h) { g_ptr_hidden = h; }
void intuition_set_screen_blanked(BOOL b) { g_blanked = b; }
BOOL intuition_is_screen_blanked(void) { return g_blanked; }
BOOL intuition_menu_is_open(void) { return g_menu_open; }
void intuition_open_menu_preview(struct Menu *strip, int menu_idx) {
    if (!strip || menu_idx < 0) {
        g_menu_open = FALSE;
        g_menu_popup = FALSE;
        g_menu_win = NULL;
        g_open_menu_strip = NULL;
        g_sel_menu = -1;
        g_sel_item = -1;
        g_sel_sub = -1;
        intuition_redraw_all();
        return;
    }
    int cnt = 0;
    for (struct Menu *m = strip; m; m = m->NextMenu) cnt++;
    if (cnt <= 0) return;
    if (menu_idx >= cnt) menu_idx = cnt - 1;
    g_menu_open = TRUE;
    g_menu_popup = FALSE;
    g_menu_win = NULL;
    g_open_menu_strip = strip;
    g_sel_menu = menu_idx;
    g_sel_item = -1;
    g_sel_sub = -1;
    intuition_redraw_all();
}
ULONG intuition_idle_ms(void) { return wb_millis() - g_last_activity_ms; }
void intuition_reset_idle(void) { g_last_activity_ms = wb_millis(); g_blanked = FALSE; g_ptr_hidden = FALSE; }
struct Screen *intuition_get_wb_screen(void) { return g_wb_screen; }
struct Window *intuition_active_window(void) { return g_active_win; }
void intuition_get_mouse_pos(LONG *x, LONG *y) { if (x) *x = g_mx; if (y) *y = g_my; }
void intuition_inject_mouse_pos(LONG x, LONG y) {
    if (!g_wb_screen) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= g_wb_screen->Width) x = g_wb_screen->Width - 1;
    if (y >= g_wb_screen->Height) y = g_wb_screen->Height - 1;
    g_mx = x; g_my = y;
}

void intuition_resize_screen(ULONG w, ULONG h, ULONG mode_id) {
    (void)mode_id;
    if (!g_wb_screen || w < 320U || h < 200U) return;
    g_wb_screen->Width = (WORD)w;
    g_wb_screen->Height = (WORD)h;
    g_wb_screen->ViewPort.DWidth = (WORD)w;
    g_wb_screen->ViewPort.DHeight = (WORD)h;
    if (g_wb_screen->sc_BitMapPtr) {
        wb_memcpy(g_wb_screen->BitMap, g_wb_screen->sc_BitMapPtr, 40);
    }
    if (g_wb_screen->sc_LayerInfoPtr) {
        g_wb_screen->sc_LayerInfoPtr->ScreenW = (WORD)w;
        g_wb_screen->sc_LayerInfoPtr->ScreenH = (WORD)h;
        Layer_RebuildClipRects(g_wb_screen->sc_LayerInfoPtr);
    }
    for (struct Window *win = g_wb_screen->FirstWindow; win; win = win->NextWindow) {
        WORD nw = win->Width, nh = win->Height;
        WORD max_w = (WORD)w;
        WORD max_h = (WORD)((LONG)h - (LONG)g_wb_screen->BarHeight);
        if (nw > max_w) nw = max_w;
        if (nh > max_h) nh = max_h;
        if (nw < 120 && max_w >= 120) nw = 120;
        if (nh < 60 && max_h >= 60) nh = 60;
        WORD nx = win->LeftEdge, ny = win->TopEdge;
        if (nx + nw > (WORD)w) nx = (WORD)((WORD)w - nw);
        if (ny + nh > (WORD)h) ny = (WORD)((WORD)h - nh);
        if (nx < 0) nx = 0;
        if (ny < g_wb_screen->BarHeight) ny = g_wb_screen->BarHeight;
        if (win->WLayer) {
            if (nx != win->LeftEdge || ny != win->TopEdge) MoveLayer(0, win->WLayer, nx - win->LeftEdge, ny - win->TopEdge);
            if (nw != win->Width || nh != win->Height) SizeLayer(0, win->WLayer, nw - win->Width, nh - win->Height);
        }
        win->LeftEdge = nx; win->TopEdge = ny;
        win->Width = nw; win->Height = nh;
    }
    if (g_mx >= (LONG)w) g_mx = (LONG)w - 1;
    if (g_my >= (LONG)h) g_my = (LONG)h - 1;
    if (g_mx < 0) g_mx = 0;
    if (g_my < 0) g_my = 0;
    g_ptr_saved = FALSE;
    intuition_redraw_all();
}

/* ==================== Pointer Save/Restore & Classic Amiga Arrow/Busy Clock ==================== */
static const char *const g_ptr_os31[16] = {
    "110000000000",
    "121000000000",
    "122100000000",
    "132210000000",
    "133221000000",
    "133322100000",
    "133332210000",
    "133332110000",
    "133222100000",
    "131221000000",
    "110122100000",
    "000122100000",
    "000012210000",
    "000012210000",
    "000001100000",
    "000000000000"
};

static const char *const g_ptr_busy[16] = {
    "0000111111000000",
    "0011222222110000",
    "0122221122221000",
    "0122221122221000",
    "1222221122222100",
    "1222221122222100",
    "1222221122222100",
    "1222221111222100",
    "1222222222122100",
    "1222222222222100",
    "1222222222222100",
    "0122222222221000",
    "0122222222221000",
    "0011222222110000",
    "0000111111000000",
    "0000000000000000"
};

static void restore_pointer_under(void) {
    if (!g_ptr_saved) return;
    struct BitMap *bm = gfx_get_screen_bm();
    if (!bm || !bm->bm_ARGB) return;
    for (int r = 0; r < 18; r++) {
        LONG y = g_ptr_uy + r;
        if (y < 0 || y >= (LONG)bm->bm_Height) continue;
        for (int c = 0; c < 18; c++) {
            LONG x = g_ptr_ux + c;
            if (x < 0 || x >= (LONG)bm->bm_Width) continue;
            bm->bm_ARGB[(ULONG)y * bm->bm_Stride + (ULONG)x] = g_ptr_under[r * 18 + c];
        }
    }
    gfx_invalidate_rect(g_ptr_ux, g_ptr_uy, 18, 18);
    g_ptr_saved = FALSE;
}

void intuition_draw_pointer(BOOL busy) {
    if (g_ptr_hidden || g_blanked) return;
    struct BitMap *bm = gfx_get_screen_bm();
    if (!bm || !bm->bm_ARGB) return;
    LONG hx = (g_custom_ptr_en && !busy) ? g_custom_hot_x : 0;
    LONG hy = (g_custom_ptr_en && !busy) ? g_custom_hot_y : 0;
    g_ptr_ux = g_mx - hx; g_ptr_uy = g_my - hy;
    for (int r = 0; r < 18; r++) {
        LONG y = g_ptr_uy + r;
        if (y < 0 || y >= (LONG)bm->bm_Height) continue;
        for (int c = 0; c < 18; c++) {
            LONG x = g_ptr_ux + c;
            if (x < 0 || x >= (LONG)bm->bm_Width) continue;
            g_ptr_under[r * 18 + c] = bm->bm_ARGB[(ULONG)y * bm->bm_Stride + (ULONG)x];
        }
    }
    g_ptr_saved = TRUE;

    if (g_custom_ptr_en && !busy) {
        for (int r = 0; r < 16; r++) {
            LONG y = g_ptr_uy + r;
            if (y < 0 || y >= (LONG)bm->bm_Height) continue;
            for (int c = 0; c < 16; c++) {
                ULONG px = g_custom_ptr[r * 16 + c];
                if ((px >> 24) < 128) continue;
                LONG x = g_ptr_ux + c;
                if (x < 0 || x >= (LONG)bm->bm_Width) continue;
                bm->bm_ARGB[(ULONG)y * bm->bm_Stride + (ULONG)x] = px | 0xFF000000U;
            }
        }
        gfx_invalidate_rect(g_ptr_ux, g_ptr_uy, 18, 18);
        return;
    }

    ULONG c_out = 0xFF000000U;
    ULONG c_fill = (g_ptr_preset == 1) ? 0xFFFFFFFFU : ((g_ptr_preset == 2) ? 0xFFFF8800U : 0xFFEE5533U);
    ULONG c_hi   = (g_ptr_preset == 1) ? 0xFF3366AAU : ((g_ptr_preset == 2) ? 0xFFDD2222U : 0xFFFFFFFFU);
    if (busy) { c_fill = 0xFFEEEEFFU; c_hi = 0xFFEE4444U; }

    for (int r = 0; r < 16; r++) {
        const char *row = busy ? g_ptr_busy[r] : g_ptr_os31[r];
        LONG y = g_ptr_uy + r;
        if (y < 0 || y >= (LONG)bm->bm_Height) continue;
        for (int c = 0; row[c]; c++) {
            char ch = row[c];
            if (ch == '0') continue;
            LONG x = g_ptr_ux + c;
            if (x < 0 || x >= (LONG)bm->bm_Width) continue;
            bm->bm_ARGB[(ULONG)y * bm->bm_Stride + (ULONG)x] = (ch == '1') ? c_out : ((ch == '2') ? c_hi : c_fill);
        }
    }
    gfx_invalidate_rect(g_ptr_ux, g_ptr_uy, 18, 18);
}

/* ==================== Live Theme Helpers ==================== */
static ULONG i_contrast_text(ULONG bg, ULONG preferred) {
    int bl = gfx_argb_luma(bg);
    int pl = gfx_argb_luma(preferred);
    int diff = bl > pl ? (bl - pl) : (pl - bl);
    if (diff >= 72) return preferred;
    return bl < 128 ? 0xFFFFFFFFU : 0xFF000000U;
}

static void i_draw_themed_bevel(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h,
                                BOOL recessed, ULONG shine, ULONG shadow, const rx_theme_t *th) {
    if (!rp || w < 2 || h < 2) return;
    if (th->style == 2 || !th->look_3d) {
        ULONG edge = recessed ? gfx_argb_shade(shadow, -10) : shadow;
        gfx_fill_rect_argb(rp, x, y, w, 1, edge);
        gfx_fill_rect_argb(rp, x, y + h - 1, w, 1, edge);
        gfx_fill_rect_argb(rp, x, y, 1, h, edge);
        gfx_fill_rect_argb(rp, x + w - 1, y, 1, h, edge);
        return;
    }
    gfx_draw_bevel(rp, x, y, w, h, recessed, shine, shadow);
    if (th->bevel == 1 && w >= 6 && h >= 6) {
        gfx_draw_bevel(rp, x + 1, y + 1, w - 2, h - 2, recessed,
                       gfx_argb_shade(shine, -16), gfx_argb_shade(shadow, 18));
    }
}

ULONG intuition_theme_text_argb(const struct RastPort *rp) {
    ULONG bg = gfx_pen_to_argb(rp, 0);
    ULONG p1 = gfx_pen_to_argb(rp, 1);
    return i_contrast_text(bg, p1);
}

ULONG intuition_theme_accent_argb(const struct RastPort *rp) {
    ULONG bg = gfx_pen_to_argb(rp, 0);
    ULONG acc = gfx_pen_to_argb(rp, 3);
    int bl = gfx_argb_luma(bg);
    int al = gfx_argb_luma(acc);
    int diff = bl > al ? (bl - al) : (al - bl);
    if (diff >= 56) return acc;
    return intuition_theme_text_argb(rp);
}

void intuition_draw_window_bg(struct Window *win, struct RastPort *rp) {
    if (!win || !rp) return;
    LONG iw = win->Width - win->BorderLeft - win->BorderRight;
    LONG ih = win->Height - win->BorderTop - win->BorderBottom;
    if (iw <= 0 || ih <= 0) return;
    rx_theme_t th; rx_get_theme(&th);
    int pid = (win->WScreen) ? win->WScreen->WinPatternID : th.win_pattern;
    if (pid > 0) {
        ULONG c0 = th.pat_c0 ? th.pat_c0 : gfx_pen_to_argb(rp, 0);
        ULONG c1 = th.pat_c1 ? th.pat_c1 : gfx_argb_shade(c0, -18);
        gfx_draw_pattern_rect(rp, 0, 0, iw, ih, pid, c0, c1);
    } else {
        gfx_fill_rect_argb(rp, 0, 0, iw, ih, gfx_pen_to_argb(rp, 0));
    }
}

/* ==================== System Gadgets Vector Renderer (sysiclass) ==================== */
void intuition_draw_sys_image(struct RastPort *rp, int id, LONG x, LONG y, LONG w, LONG h, BOOL pressed) {
    rx_theme_t th; rx_get_theme(&th);
    ULONG base = gfx_pen_to_argb(rp, pressed ? 3 : 0);
    ULONG shine = 0, shadow = 0;
    intuition_theme_bevel_colors(gfx_pen_to_argb(rp, 0), &shine, &shadow);
    ULONG ink = i_contrast_text(base, gfx_argb_luma(base) < 115 ? 0xFFFFFFFFU : 0xFF000000U);
    ULONG face_hi = gfx_argb_luma(base) < 115 ? gfx_argb_shade(base, 40) : 0xFFFFFFFFU;
    if (th.style == 1 && th.title_gradient) {
        ULONG top = pressed ? gfx_argb_shade(base, -14) : gfx_argb_shade(base, 18);
        ULONG bot = pressed ? gfx_argb_shade(base, 16) : gfx_argb_shade(base, -14);
        gfx_fill_gradient_v_argb(rp, x, y, w, h, top, bot);
    } else {
        gfx_fill_rect_argb(rp, x, y, w, h, base);
    }
    i_draw_themed_bevel(rp, x, y, w, h, pressed, shine, shadow, &th);
    LONG cx = x + w / 2, cy = y + h / 2;
    BOOL simple = (th.glyph == 1);
    switch (id) {
        case SYSIA_Close:
            if (simple) {
                gfx_draw_line_argb(rp, cx - 3, cy - 3, cx + 3, cy + 3, ink);
                gfx_draw_line_argb(rp, cx + 3, cy - 3, cx - 3, cy + 3, ink);
            } else {
                gfx_fill_rect_argb(rp, cx - 2, cy - 3, 5, 7, ink);
                gfx_fill_rect_argb(rp, cx - 1, cy - 2, 3, 5, face_hi);
            }
            break;
        case SYSIA_Depth:
            if (simple) {
                gfx_draw_bevel(rp, x + 5, y + 5, w - 10, h - 10, FALSE, ink, ink);
                gfx_fill_rect_argb(rp, x + 7, y + 7, w - 14, h - 14, face_hi);
            } else {
                gfx_draw_bevel(rp, x + 5, y + 4, w - 10, h - 10, FALSE, ink, ink);
                gfx_fill_rect_argb(rp, x + 8, y + 7, w - 12, h - 11, face_hi);
                gfx_draw_bevel(rp, x + 8, y + 7, w - 12, h - 11, FALSE, ink, ink);
            }
            break;
        case SYSIA_Zoom:
            gfx_draw_bevel(rp, x + 4, y + 4, w - 8, h - 8, FALSE, ink, ink);
            if (!simple) {
                gfx_fill_rect_argb(rp, x + 5, y + 5, (w - 10) / 2, (h - 10) / 2, face_hi);
                gfx_draw_bevel(rp, x + 5, y + 5, (w - 10) / 2 + 1, (h - 10) / 2 + 1, FALSE, ink, ink);
            } else {
                gfx_fill_rect_argb(rp, x + 5, y + 5, w - 10, 2, ink);
            }
            break;
        case SYSIA_Iconify:
            gfx_draw_bevel(rp, x + 4, y + 4, w - 8, h - 8, FALSE, ink, ink);
            if (simple) gfx_fill_rect_argb(rp, x + 6, y + h - 7, w - 12, 2, ink);
            else gfx_fill_rect_argb(rp, x + 6, y + h - 9, 5, 3, ink);
            break;
        case SYSIA_Size:
            gfx_draw_line_argb(rp, x + 4, y + h - 3, x + w - 3, y + 4, shine);
            gfx_draw_line_argb(rp, x + 5, y + h - 3, x + w - 3, y + 5, ink);
            if (!simple) {
                gfx_draw_line_argb(rp, x + 9, y + h - 3, x + w - 3, y + 9, shine);
                gfx_draw_line_argb(rp, x + 10, y + h - 3, x + w - 3, y + 10, ink);
            }
            break;
        case SYSIA_UpArrow:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx - i, cy - 2 + i, i * 2 + 1, 1, ink);
            break;
        case SYSIA_DnArrow:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx - 3 + i, cy - 2 + i, (4 - i) * 2 - 1, 1, ink);
            break;
        case SYSIA_LtArrow:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx - 2 + i, cy - i, 1, i * 2 + 1, ink);
            break;
        case SYSIA_RtArrow:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx - 2 + i, cy - 3 + i, 1, (4 - i) * 2 - 1, ink);
            break;
        case SYSIA_Check:
            gfx_draw_line_argb(rp, x + 3, y + h / 2, x + w / 2 - 1, y + h - 4, ink);
            gfx_draw_line_argb(rp, x + w / 2 - 1, y + h - 4, x + w - 3, y + 3, ink);
            gfx_draw_line_argb(rp, x + 3, y + h / 2 + 1, x + w / 2 - 1, y + h - 3, ink);
            break;
        case SYSIA_Amiga:
            gfx_fill_rect_argb(rp, x, y, w, h, face_hi);
            i_draw_themed_bevel(rp, x, y, w, h, FALSE, shine, shadow, &th);
            gfx_draw_text_argb(rp, x + 3, y + h - 3, "A", 1, ink, 0, FALSE);
            break;
    }
}

/* ==================== Gadget Rendering (GadTools + Intuition) ==================== */
#define NDK_GFLG_RELRIGHT  0x0008U
#define NDK_GFLG_RELBOTTOM 0x0010U
#define NDK_GFLG_RELWIDTH  0x0020U
#define NDK_GFLG_RELHEIGHT 0x0040U

static void gadget_calc_rect(const struct Window *win, const struct Gadget *g,
                             LONG sx, LONG sy, LONG *ox, LONG *oy, LONG *ow, LONG *oh) {
    LONG gx = (g->Flags & NDK_GFLG_RELRIGHT)  ? (win->LeftEdge + win->Width + g->LeftEdge)
                                              : (win->LeftEdge + g->LeftEdge - sx);
    LONG gy = (g->Flags & NDK_GFLG_RELBOTTOM) ? (win->TopEdge + win->Height + g->TopEdge)
                                              : (win->TopEdge + g->TopEdge - sy);
    LONG gw = (g->Flags & NDK_GFLG_RELWIDTH)  ? (win->Width + g->Width)  : g->Width;
    LONG gh = (g->Flags & NDK_GFLG_RELHEIGHT) ? (win->Height + g->Height) : g->Height;
    *ox = gx; *oy = gy; *ow = gw; *oh = gh;
}

static void draw_single_gadget(struct Window *win, struct RastPort *rp, struct Gadget *g) {
    if (!g) return;
    rx_theme_t th; rx_get_theme(&th);
    ULONG grey = gfx_pen_to_argb(rp, 0), blue = gfx_pen_to_argb(rp, 3);
    ULONG shine = 0, shadow = 0;
    intuition_theme_bevel_colors(grey, &shine, &shadow);
    ULONG ink = intuition_theme_text_argb(rp);
    BOOL dark_theme = (gfx_argb_luma(grey) < 110) ? TRUE : FALSE;
    ULONG field_bg = dark_theme ? gfx_argb_shade(grey, -26) : 0xFFFFFFFFU;
    ULONG field_tx = dark_theme ? 0xFFFFFFFFU : 0xFF000000U;
    LONG sx = (!win->CustomScroll && (win->Flags & WFLG_HSCROLL)) ? win->ScrollX : 0;
    LONG sy = (!win->CustomScroll && (win->Flags & WFLG_VSCROLL)) ? win->ScrollY : 0;
    LONG gx = 0, gy = 0, gw = 0, gh = 0;
    gadget_calc_rect(win, g, sx, sy, &gx, &gy, &gw, &gh);
    if (gw <= 0 || gh <= 0) return;
    BOOL dis = (g->Flags & GFLG_DISABLED) != 0;
    BOOL sel = (g->Flags & GFLG_SELECTED) != 0;
    ULONG txt_col = dis ? gfx_argb_shade(grey, dark_theme ? 42 : -48) : ink;
    ULONG sel_tx = i_contrast_text(blue, 0xFFFFFFFFU);
    ULONG btn_base = sel ? blue : gfx_argb_shade(grey, dark_theme ? 16 : 12);

    gt_gadget_ext_t *ex = gt_find_ext(g);
    if (ex && ex->gt_OnDraw) { ex->gt_OnDraw(win, g, rp); return; }

    /* Classic Intuition non-GadTools gadgets (no sidecar record) */
    if (!ex) {
        if (boopsi_is_object(g)) {
            extern BOOL rx_render_standalone_gadget(struct RastPort *rp, APTR obj, LONG gx, LONG gy, LONG gw, LONG gh);
            if (rx_render_standalone_gadget(rp, g, gx, gy, gw, gh)) return;
        }
        if ((g->GadgetType & 7U) == GTYP_PROPGADGET) {
            ULONG track = gfx_argb_shade(grey, -28);
            gfx_fill_rect_argb(rp, gx, gy, gw, gh, track);
            i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            struct PropInfo *pi = (struct PropInfo *)g->SpecialInfo;
            LONG kx = gx + 2, ky = gy + 2, kw = gw - 4, kh = gh - 4;
            if (pi && kw > 0 && kh > 0) {
                if (pi->Flags & FREEHORIZ) {
                    ULONG body = pi->HorizBody ? pi->HorizBody : MAXBODY;
                    LONG nkw = (LONG)((ULONG)kw * body / MAXBODY);
                    if (nkw < 12) nkw = 12;
                    if (nkw > kw) nkw = kw;
                    kx = gx + 2 + (LONG)((ULONG)(kw - nkw) * pi->HorizPot / MAXPOT);
                    kw = nkw;
                }
                if (pi->Flags & FREEVERT) {
                    ULONG body = pi->VertBody ? pi->VertBody : MAXBODY;
                    LONG nkh = (LONG)((ULONG)kh * body / MAXBODY);
                    if (nkh < 12) nkh = 12;
                    if (nkh > kh) nkh = kh;
                    ky = gy + 2 + (LONG)((ULONG)(kh - nkh) * pi->VertPot / MAXPOT);
                    kh = nkh;
                }
            }
            if (kw > 0 && kh > 0) {
                if (!pi || (pi->Flags & AUTOKNOB) || !g->GadgetRender) {
                    gfx_fill_rect_argb(rp, kx, ky, kw, kh, sel ? blue : btn_base);
                    i_draw_themed_bevel(rp, kx, ky, kw, kh, sel, shine, shadow, &th);
                } else if (g->Flags & GFLG_GADGIMAGE) {
                    DrawImage(rp, (struct Image *)g->GadgetRender, kx, ky);
                } else {
                    gfx_fill_rect_argb(rp, kx, ky, kw, kh, sel ? blue : btn_base);
                    i_draw_themed_bevel(rp, kx, ky, kw, kh, sel, shine, shadow, &th);
                }
            }
            if (g->GadgetText) PrintIText(rp, g->GadgetText, gx, gy);
            return;
        }
        if ((g->GadgetType & 7U) == GTYP_STRGADGET) {
            gfx_fill_rect_argb(rp, gx, gy, gw, gh, field_bg);
            i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
            const char *s = (si && si->Buffer) ? si->Buffer : "";
            LONG ty = gy + (gh + rp->TxHeight) / 2 - 2;
            struct Rectangle old_clip = rp->ClipBounds;
            BOOL old_hc = rp->HasClip;
            rp->HasClip = TRUE;
            rp->ClipBounds.MinX = (WORD)(gx + 3); rp->ClipBounds.MinY = (WORD)(gy + 2);
            rp->ClipBounds.MaxX = (WORD)(gx + gw - 4); rp->ClipBounds.MaxY = (WORD)(gy + gh - 3);
            int s0 = 0, s1 = 0;
            BOOL has_sel = (win->ActiveStrGadget == g) && str_sel_get_range(win, g, si, &s0, &s1);
            if (has_sel) {
                WORD x0 = TextLength(rp, s, (ULONG)s0);
                WORD x1 = TextLength(rp, s, (ULONG)s1);
                gfx_fill_rect_argb(rp, gx + 5 + x0, gy + 3, (LONG)(x1 - x0), gh - 6, blue);
            }
            gfx_draw_text_argb(rp, gx + 5, ty, s, -1, field_tx, 0, FALSE);
            if (has_sel && s1 > s0) {
                WORD x0 = TextLength(rp, s, (ULONG)s0);
                gfx_draw_text_argb(rp, gx + 5 + x0, ty, s + s0, s1 - s0, 0xFFFFFFFFU, 0, FALSE);
            }
            if (win->ActiveStrGadget == g) {
                WORD curw = TextLength(rp, s, (ULONG)(si ? si->BufferPos : (int)wb_strlen(s)));
                gfx_fill_rect_argb(rp, gx + 5 + curw, gy + 4, 2, gh - 8, blue);
            }
            rp->HasClip = old_hc; rp->ClipBounds = old_clip;
            if (g->GadgetText) PrintIText(rp, g->GadgetText, gx, gy);
            return;
        }
        if ((g->Flags & GFLG_GADGIMAGE) && g->GadgetRender) {
            struct Image *img = (struct Image *)g->GadgetRender;
            if (sel && (g->Flags & GFLG_GADGHIMAGE) && g->SelectRender) {
                img = (struct Image *)g->SelectRender;
            }
            DrawImage(rp, img, gx, gy);
            if (sel && !(g->Flags & GFLG_GADGHIMAGE) && (g->Flags & GFLG_GADGHIGHBITS) != GFLG_GADGHNONE) {
                i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            }
            if (g->GadgetText) PrintIText(rp, g->GadgetText, gx, gy);
            return;
        }
        if (!(g->Flags & GFLG_GADGIMAGE) && g->GadgetRender) {
            gfx_fill_rect_argb(rp, gx, gy, gw, gh, btn_base);
            DrawBorder(rp, (const struct Border *)((sel && (g->Flags & GFLG_GADGHIMAGE) && g->SelectRender) ? g->SelectRender : g->GadgetRender), gx, gy);
            if (g->GadgetText) PrintIText(rp, g->GadgetText, gx, gy);
            return;
        }
        gfx_fill_rect_argb(rp, gx, gy, gw, gh, btn_base);
        i_draw_themed_bevel(rp, gx, gy, gw, gh, sel, shine, shadow, &th);
        if (g->GadgetText) PrintIText(rp, g->GadgetText, gx, gy);
        return;
    }

    switch (ex->gt_Kind) {
        case CHECKBOX_KIND:
            gfx_fill_rect_argb(rp, gx, gy, gw, gh, field_bg);
            i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            if (ex->gt_Value) {
                if (th.glyph == 1) {
                    gfx_fill_rect_argb(rp, gx + 4, gy + 4, gw - 8, gh - 8, blue);
                } else {
                    ULONG ck = i_contrast_text(field_bg, blue);
                    gfx_draw_line_argb(rp, gx + 4, gy + gh / 2, gx + gw / 2 - 1, gy + gh - 5, ck);
                    gfx_draw_line_argb(rp, gx + gw / 2 - 1, gy + gh - 5, gx + gw - 4, gy + 4, ck);
                    gfx_draw_line_argb(rp, gx + 4, gy + gh / 2 + 1, gx + gw / 2 - 1, gy + gh - 4, ck);
                }
            }
            if (g->GadgetText && g->GadgetText->IText) {
                if (th.label_3d && !dark_theme && !dis) {
                    gfx_draw_text_argb(rp, gx + gw + 7, gy + gh / 2 + rp->TxBaseline / 2 + 1, g->GadgetText->IText, -1, shine, 0, FALSE);
                }
                gfx_draw_text_argb(rp, gx + gw + 6, gy + gh / 2 + rp->TxBaseline / 2, g->GadgetText->IText, -1, txt_col, 0, FALSE);
            }
            break;
        case STRING_KIND:
        case INTEGER_KIND: {
            gfx_fill_rect_argb(rp, gx, gy, gw, gh, field_bg);
            i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, win->ActiveStrGadget == g ? blue : shadow, &th);
            if (win->ActiveStrGadget == g && gw > 4 && gh > 4) {
                gfx_draw_bevel(rp, gx + 1, gy + 1, gw - 2, gh - 2, TRUE, gfx_argb_shade(blue, 36), blue);
            }
            struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
            const char *s = (si && si->Buffer) ? si->Buffer : "";
            LONG ty = gy + (gh + rp->TxHeight) / 2 - 2;
            struct Rectangle old_clip = rp->ClipBounds;
            BOOL old_hc = rp->HasClip;
            rp->HasClip = TRUE;
            rp->ClipBounds.MinX = (WORD)(gx + 3); rp->ClipBounds.MinY = (WORD)(gy + 2);
            rp->ClipBounds.MaxX = (WORD)(gx + gw - 4); rp->ClipBounds.MaxY = (WORD)(gy + gh - 3);
            int s0 = 0, s1 = 0;
            BOOL has_sel = (win->ActiveStrGadget == g) && str_sel_get_range(win, g, si, &s0, &s1);
            if (has_sel) {
                WORD x0 = TextLength(rp, s, (ULONG)s0);
                WORD x1 = TextLength(rp, s, (ULONG)s1);
                gfx_fill_rect_argb(rp, gx + 5 + x0, gy + 3, (LONG)(x1 - x0), gh - 6, blue);
            }
            gfx_draw_text_argb(rp, gx + 5, ty, s, -1, field_tx, 0, FALSE);
            if (has_sel && s1 > s0) {
                WORD x0 = TextLength(rp, s, (ULONG)s0);
                gfx_draw_text_argb(rp, gx + 5 + x0, ty, s + s0, s1 - s0, 0xFFFFFFFFU, 0, FALSE);
            }
            if (win->ActiveStrGadget == g) {
                WORD curw = TextLength(rp, s, (ULONG)(si ? si->BufferPos : (int)wb_strlen(s)));
                gfx_fill_rect_argb(rp, gx + 5 + curw, gy + 4, 2, gh - 8, blue);
            }
            rp->HasClip = old_hc; rp->ClipBounds = old_clip;
            if (g->GadgetText && g->GadgetText->IText) {
                WORD lw = TextLength(rp, g->GadgetText->IText, (ULONG)wb_strlen(g->GadgetText->IText));
                gfx_draw_text_argb(rp, gx - lw - 8, ty, g->GadgetText->IText, -1, txt_col, 0, FALSE);
            }
            break;
        }
        case CYCLE_KIND: {
            if (th.style == 1 && th.title_gradient) {
                ULONG top = sel ? gfx_argb_shade(btn_base, -14) : gfx_argb_shade(btn_base, 18);
                ULONG bot = sel ? gfx_argb_shade(btn_base, 16) : gfx_argb_shade(btn_base, -14);
                gfx_fill_gradient_v_argb(rp, gx, gy, gw, gh, top, bot);
            } else {
                gfx_fill_rect_argb(rp, gx, gy, gw, gh, btn_base);
            }
            i_draw_themed_bevel(rp, gx, gy, gw, gh, sel, shine, shadow, &th);
            ULONG gink = sel ? sel_tx : i_contrast_text(btn_base, ink);
            gfx_fill_rect_argb(rp, gx + 18, gy + 2, 1, gh - 4, shadow);
            gfx_fill_rect_argb(rp, gx + 19, gy + 2, 1, gh - 4, shine);
            gfx_draw_bevel(rp, gx + 5, gy + 5, 9, gh - 10, FALSE, gink, gink);
            gfx_fill_rect_argb(rp, gx + 12, gy + gh / 2, 4, 2, gink);
            const char *lbl = "";
            if (ex->gt_Labels && ex->gt_Value >= 0) {
                int lc = 0;
                while (ex->gt_Labels[lc] && lc < 256) lc++;
                if (ex->gt_Value < lc) lbl = ex->gt_Labels[ex->gt_Value];
            }
            gfx_draw_text_argb(rp, gx + 25, gy + (gh + rp->TxHeight) / 2 - 2, lbl, -1, gink, 0, FALSE);
            if (g->GadgetText && g->GadgetText->IText) {
                WORD lw = TextLength(rp, g->GadgetText->IText, (ULONG)wb_strlen(g->GadgetText->IText));
                gfx_draw_text_argb(rp, gx - lw - 8, gy + (gh + rp->TxHeight) / 2 - 2, g->GadgetText->IText, -1, txt_col, 0, FALSE);
            }
            break;
        }
        case SLIDER_KIND:
        case SCROLLER_KIND: {
            ULONG track = gfx_argb_shade(grey, -28);
            gfx_fill_rect_argb(rp, gx, gy, gw, gh, track);
            i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            LONG range = (ex->gt_Max > ex->gt_Min) ? (ex->gt_Max - ex->gt_Min) : 1;
            LONG val = ex->gt_Value;
            if (val < ex->gt_Min) val = ex->gt_Min;
            if (val > ex->gt_Max) val = ex->gt_Max;
            LONG kw = 16;
            LONG kx = gx + 2 + ((val - ex->gt_Min) * (gw - kw - 4)) / range;
            ULONG kcol = th.prop_3d ? gfx_argb_shade(grey, 18) : blue;
            if (th.style == 1 && th.title_gradient && th.prop_3d) {
                gfx_fill_gradient_v_argb(rp, kx, gy + 2, kw, gh - 4,
                                         gfx_argb_shade(kcol, 16), gfx_argb_shade(kcol, -14));
            } else {
                gfx_fill_rect_argb(rp, kx, gy + 2, kw, gh - 4, kcol);
            }
            i_draw_themed_bevel(rp, kx, gy + 2, kw, gh - 4, FALSE, shine, shadow, &th);
            if (th.prop_3d && gh >= 12) {
                gfx_fill_rect_argb(rp, kx + 6, gy + 5, 1, gh - 10, shadow);
                gfx_fill_rect_argb(rp, kx + 9, gy + 5, 1, gh - 10, shadow);
            }
            if (g->GadgetText && g->GadgetText->IText) {
                char lb[64];
                wb_snprintf(lb, sizeof(lb), "%s %ld", g->GadgetText->IText, (long)val);
                WORD lw = TextLength(rp, lb, (ULONG)wb_strlen(lb));
                gfx_draw_text_argb(rp, gx - lw - 8, gy + (gh + rp->TxHeight) / 2 - 2, lb, -1, txt_col, 0, FALSE);
            }
            break;
        }
        case LISTVIEW_KIND: {
            gfx_fill_rect_argb(rp, gx, gy, gw, gh, field_bg);
            i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            int row_h = (int)(rp->TxHeight + 5);
            if (row_h < 14) row_h = 14;
            int vis = (int)(gh - 4) / row_h;
            const char **items = (const char **)ex->gt_ListData;
            if (items) {
                BOOL old_clip = rp->HasClip;
                struct Rectangle old_bounds = rp->ClipBounds;
                LONG cx0 = rp->OriginX + gx + 2;
                LONG cy0 = rp->OriginY + gy + 2;
                LONG cx1 = rp->OriginX + gx + gw - 16;
                LONG cy1 = rp->OriginY + gy + gh - 3;
                if (old_clip) {
                    if (old_bounds.MinX > cx0) cx0 = old_bounds.MinX;
                    if (old_bounds.MinY > cy0) cy0 = old_bounds.MinY;
                    if (old_bounds.MaxX < cx1) cx1 = old_bounds.MaxX;
                    if (old_bounds.MaxY < cy1) cy1 = old_bounds.MaxY;
                }
                if (cx1 >= cx0 && cy1 >= cy0) {
                    rp->HasClip = TRUE;
                    rp->ClipBounds.MinX = (WORD)cx0;
                    rp->ClipBounds.MinY = (WORD)cy0;
                    rp->ClipBounds.MaxX = (WORD)cx1;
                    rp->ClipBounds.MaxY = (WORD)cy1;
                    for (int i = 0; i < vis && ex->gt_ListTop + i < ex->gt_ListCount; i++) {
                        int idx = ex->gt_ListTop + i;
                        LONG ry = gy + 2 + i * row_h;
                        BOOL is_sel = (idx == (int)ex->gt_Value);
                        if (is_sel) gfx_fill_rect_argb(rp, gx + 2, ry, gw - 16, row_h, blue);
                        gfx_draw_text_argb(rp, gx + 6, ry + row_h - 4, items[idx] ? items[idx] : "", -1, is_sel ? sel_tx : field_tx, 0, FALSE);
                    }
                }
                rp->HasClip = old_clip;
                rp->ClipBounds = old_bounds;
            }
            /* Mini right scrollbar track */
            gfx_fill_rect_argb(rp, gx + gw - 14, gy + 1, 13, gh - 2, gfx_argb_shade(grey, -28));
            i_draw_themed_bevel(rp, gx + gw - 14, gy + 1, 13, gh - 2, TRUE, shine, shadow, &th);
            if (ex->gt_ListCount > 0 && vis > 0) {
                int kh = (ex->gt_ListCount <= vis) ? (gh - 6) : ((vis * (gh - 6)) / ex->gt_ListCount);
                if (kh < 12) kh = 12;
                int max_top = ex->gt_ListCount - vis;
                int ky = (max_top > 0) ? (gy + 3 + (ex->gt_ListTop * (gh - 6 - kh)) / max_top) : (gy + 3);
                gfx_fill_rect_argb(rp, gx + gw - 12, ky, 9, kh, th.prop_3d ? gfx_argb_shade(grey, 16) : blue);
                i_draw_themed_bevel(rp, gx + gw - 12, ky, 9, kh, FALSE, shine, shadow, &th);
            }
            break;
        }
        case MX_KIND: {
            if (ex->gt_Labels) {
                int row_h = (int)(rp->TxHeight + 6);
                if (row_h < 16) row_h = 16;
                for (int i = 0; ex->gt_Labels[i]; i++) {
                    LONG ry = gy + i * row_h;
                    gfx_fill_rect_argb(rp, gx, ry + 1, 13, 13, field_bg);
                    i_draw_themed_bevel(rp, gx, ry + 1, 13, 13, (i == (int)ex->gt_Value), shine, shadow, &th);
                    if (i == (int)ex->gt_Value) {
                        gfx_fill_rect_argb(rp, gx + 4, ry + 5, 5, 5, blue);
                    }
                    gfx_draw_text_argb(rp, gx + 19, ry + 12, ex->gt_Labels[i], -1, txt_col, 0, FALSE);
                }
            }
            break;
        }
        case PALETTE_KIND: {
            i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            int ncolors = (ex->gt_Max > 0) ? (int)ex->gt_Max : 8;
            int rows = (ncolors <= 4) ? 1 : 2;
            int cols = (ncolors + rows - 1) / rows;
            LONG cw = (gw - 4) / cols, ch = (gh - 4) / rows;
            for (int r = 0; r < rows; r++) {
                for (int c = 0; c < cols; c++) {
                    int pen = r * cols + c;
                    if (pen >= ncolors) break;
                    LONG bx = gx + 2 + c * cw, by = gy + 2 + r * ch;
                    gfx_fill_rect_argb(rp, bx, by, cw, ch, gfx_pen_to_argb(rp, (ULONG)pen));
                    if (pen == (int)ex->gt_Value) {
                        gfx_draw_bevel(rp, bx, by, cw, ch, FALSE, 0xFFFFFFFFU, 0xFF000000U);
                        gfx_draw_bevel(rp, bx + 1, by + 1, cw - 2, ch - 2, TRUE, 0xFFFFFFFFU, 0xFF000000U);
                    }
                }
            }
            break;
        }
        case TEXT_KIND:
        case NUMBER_KIND: {
            if (ex->gt_Recessed) {
                gfx_fill_rect_argb(rp, gx, gy, gw, gh, field_bg);
                i_draw_themed_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow, &th);
            }
            char buf[64];
            const char *s = "";
            if (ex->gt_Kind == NUMBER_KIND) { wb_snprintf(buf, sizeof(buf), "%ld", (long)ex->gt_Value); s = buf; }
            else if (g->GadgetText && g->GadgetText->IText) s = g->GadgetText->IText;
            gfx_draw_text_argb(rp, gx + 4, gy + (gh + rp->TxHeight) / 2 - 2, s, -1, ex->gt_Recessed ? field_tx : txt_col, 0, FALSE);
            break;
        }
        default: { /* BUTTON_KIND / generic boolean gadget */
            if (th.style == 1 && th.title_gradient) {
                ULONG top = sel ? gfx_argb_shade(btn_base, -14) : gfx_argb_shade(btn_base, 18);
                ULONG bot = sel ? gfx_argb_shade(btn_base, 16) : gfx_argb_shade(btn_base, -14);
                gfx_fill_gradient_v_argb(rp, gx, gy, gw, gh, top, bot);
            } else {
                gfx_fill_rect_argb(rp, gx, gy, gw, gh, btn_base);
            }
            i_draw_themed_bevel(rp, gx, gy, gw, gh, sel, shine, (th.style == 2 && sel) ? blue : shadow, &th);
            if (g->GadgetText && g->GadgetText->IText) {
                WORD lw = TextLength(rp, g->GadgetText->IText, (ULONG)wb_strlen(g->GadgetText->IText));
                ULONG btx = sel ? sel_tx : i_contrast_text(btn_base, txt_col);
                gfx_draw_text_argb(rp, gx + (gw - lw) / 2, gy + (gh + rp->TxHeight) / 2 - 2,
                                   g->GadgetText->IText, -1, btx, 0, FALSE);
            }
            break;
        }
    }
}

/* ==================== Screen Bar & Pull-Down Menu Drawing ==================== */
static void draw_screen_bar(struct Screen *scr) {
    if (!g_menu_open && !scr->TitleVisible) return;
    rx_theme_t th; rx_get_theme(&th);
    struct RastPort *rp = &scr->RastPort;
    rp->HasClip = FALSE; rp->Layer = NULL; rp->OriginX = 0; rp->OriginY = 0;
    SetFont(rp, scr->sc_TextFont ? scr->sc_TextFont : g_default_font);
    ULONG bar_bg = g_beep_flash ? 0xFFEE4422U : (th.has_ext_colors ? th.menu_bg : gfx_pen_to_argb(rp, 2));
    ULONG bar_fg = g_beep_flash ? 0xFFFFFFFFU : (th.has_ext_colors ? th.menu_fg : i_contrast_text(bar_bg, gfx_pen_to_argb(rp, 1)));
    ULONG acc = gfx_pen_to_argb(rp, 3);
    ULONG dis = gfx_argb_shade(bar_bg, gfx_argb_luma(bar_bg) < 128 ? 60 : -65);
    LONG bh = scr->BarHeight ? scr->BarHeight : 20;
    if (!g_beep_flash && th.title_gradient && th.style != 2) {
        gfx_fill_gradient_v_argb(rp, 0, 0, scr->Width, bh - 1,
                                 gfx_argb_shade(bar_bg, 10), gfx_argb_shade(bar_bg, -14));
    } else {
        gfx_fill_rect_argb(rp, 0, 0, scr->Width, bh, bar_bg);
    }
    gfx_fill_rect_argb(rp, 0, bh - 1, scr->Width, 1, gfx_argb_shade(bar_bg, -72));
    if (th.style == 1 && !g_beep_flash) {
        gfx_fill_rect_argb(rp, 0, bh, scr->Width, 1, gfx_argb_shade(gfx_pen_to_argb(rp, 0), 36));
    }
    LONG ty = (bh + (LONG)rp->TxBaseline) / 2;
    if (ty > bh - 3) ty = bh - 3;

    BOOL old_aa = TRUE, old_sh = FALSE; ULONG old_sc = 0;
    gfx_get_text_fx(&old_aa, &old_sh, &old_sc);
    gfx_set_text_fx(g_fx_menu_aa, g_fx_menu_sh, 0);

    if (g_menu_open && g_open_menu_strip && !g_menu_win && !g_menu_popup) {
        LONG mx = 10;
        int mi = 0;
        ULONG hi_bg = th.has_ext_colors ? th.menu_hi_bg : ((th.style == 0) ? bar_fg : acc);
        ULONG hi_fg = th.has_ext_colors ? th.menu_hi_fg : ((th.style == 0) ? bar_bg : i_contrast_text(acc, 0xFFFFFFFFU));
        for (struct Menu *m = g_open_menu_strip; m; m = m->NextMenu, mi++) {
            WORD tw = TextLength(rp, m->MenuName, (ULONG)wb_strlen(m->MenuName));
            m->LeftEdge = (WORD)mx; m->TopEdge = 0; m->Width = (WORD)(tw + 16); m->Height = (WORD)bh;
            BOOL en = (m->Flags & MENUENABLED) != 0;
            BOOL hi = (mi == g_sel_menu) && en;
            if (hi) gfx_fill_rect_argb(rp, mx, 0, tw + 16, bh - 1, hi_bg);
            ULONG tc = !en ? dis : (hi ? hi_fg : bar_fg);
            gfx_draw_text_argb(rp, mx + 8, ty, m->MenuName, -1, tc, 0, FALSE);
            mx += tw + 18;
        }
    } else {
        const char *title = (g_active_win && g_active_win->ScreenTitle) ? g_active_win->ScreenTitle :
                            (scr->Title ? scr->Title : "AmI x64 v0.7");
        gfx_draw_text_argb(rp, 10, ty, title, -1, bar_fg, 0, FALSE);
        if (scr == g_wb_screen) {
            LONG tray_w = 0;
            if (g_tray_draw_cb) tray_w = g_tray_draw_cb(scr, rp, bh);
            if (g_bar_right[0]) {
                WORD rw = TextLength(rp, g_bar_right, (ULONG)wb_strlen(g_bar_right));
                gfx_draw_text_argb(rp, scr->Width - 28 - tray_w - rw, ty, g_bar_right, -1, bar_fg, 0, FALSE);
            }
        }
        /* Screen depth gadget at top-right */
        intuition_draw_sys_image(rp, SYSIA_Depth, scr->Width - 22, 1, 20, bh - 2, FALSE);
    }
    gfx_set_text_fx(old_aa, old_sh, old_sc);
}

static void mm_fill_box(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG bg, ULONG shine, ULONG shadow, const rx_theme_t *th) {
    if (g_mm_drop_shadow) {
        LONG sh_off = (g_mm_style == 3) ? 4 : 2;
        ULONG sh_col = (g_mm_style == 3) ? 0xFF181C24U : 0xFF222222U;
        gfx_fill_rect_argb(rp, x + sh_off, y + sh_off, w, h, sh_col);
    }
    if (g_mm_opacity_pct < 100U && rp->BitMap && rp->BitMap->bm_ARGB) {
        UBYTE alpha = (UBYTE)((ULONG)g_mm_opacity_pct * 255U / 100U);
        LONG x0 = x < 0 ? 0 : x;
        LONG y0 = y < 0 ? 0 : y;
        LONG x1 = (x + w > (LONG)rp->BitMap->bm_Width) ? (LONG)rp->BitMap->bm_Width : x + w;
        LONG y1 = (y + h > (LONG)rp->BitMap->bm_Height) ? (LONG)rp->BitMap->bm_Height : y + h;
        ULONG sr = (bg >> 16) & 0xFFU, sg = (bg >> 8) & 0xFFU, sb = bg & 0xFFU;
        for (LONG py = y0; py < y1; py++) {
            ULONG *row = rp->BitMap->bm_ARGB + (ULONG)py * rp->BitMap->bm_Stride;
            for (LONG px = x0; px < x1; px++) {
                ULONG d = row[px];
                ULONG dr = (d >> 16) & 0xFFU, dg = (d >> 8) & 0xFFU, db = d & 0xFFU;
                ULONG nr = (sr * alpha + dr * (255U - alpha)) / 255U;
                ULONG ng = (sg * alpha + dg * (255U - alpha)) / 255U;
                ULONG nb = (sb * alpha + db * (255U - alpha)) / 255U;
                row[px] = 0xFF000000U | (nr << 16) | (ng << 8) | nb;
            }
        }
    } else {
        gfx_fill_rect_argb(rp, x, y, w, h, bg);
    }
    if (g_mm_style == 0) {
        gfx_draw_bevel(rp, x, y, w, h, FALSE, shadow, shadow);
    } else if (g_mm_style == 1 || g_mm_style == 3) {
        i_draw_themed_bevel(rp, x, y, w, h, FALSE, shine, shadow, th);
        if (g_mm_style == 1) {
            gfx_draw_bevel(rp, x + 1, y + 1, w - 2, h - 2, FALSE, gfx_argb_shade(bg, 30), gfx_argb_shade(bg, -30));
        }
    } else {
        gfx_draw_bevel(rp, x, y, w, h, FALSE, 0xFF000000U, 0xFF000000U);
        gfx_draw_bevel(rp, x + 1, y + 1, w - 2, h - 2, FALSE, shine, shadow);
    }
}

static void mm_draw_item_bg(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG hi_bg, ULONG bg, ULONG shine, ULONG shadow) {
    if (g_mm_hi_style == 2) {
        gfx_fill_rect_argb(rp, x, y, w, h, hi_bg);
        gfx_draw_bevel(rp, x, y, w, h, FALSE, shine, shadow);
    } else {
        (void)bg; (void)shine; (void)shadow;
        gfx_fill_rect_argb(rp, x, y, w, h, hi_bg);
    }
}

static void mm_calc_popup_hdr(struct RastPort *rp, struct Menu *strip, LONG *out_w, LONG *out_h) {
    LONG mw = 128, mh = 4;
    for (struct Menu *m = strip; m; m = m->NextMenu) {
        WORD tw = TextLength(rp, m->MenuName ? m->MenuName : "", (ULONG)wb_strlen(m->MenuName ? m->MenuName : ""));
        if (tw + 38 > mw) mw = tw + 38;
        mh += 19;
    }
    *out_w = mw; *out_h = mh;
}

static LONG calc_submenu_width(struct RastPort *rp, struct MenuItem *first) {
    LONG smw = 110;
    for (struct MenuItem *si = first; si; si = si->NextItem) {
        if (si->mi_Label && si->mi_Label != NM_BARLABEL) {
            WORD tw = TextLength(rp, si->mi_Label, (ULONG)wb_strlen(si->mi_Label));
            if (tw + 44 > smw) smw = tw + 44;
        }
    }
    return smw;
}

static void draw_open_menus(struct Screen *scr) {
    if (!g_menu_open || !g_open_menu_strip) return;
    rx_theme_t th; rx_get_theme(&th);
    struct RastPort *rp = &scr->RastPort;
    rp->HasClip = FALSE; rp->Layer = NULL; rp->OriginX = 0; rp->OriginY = 0;
    SetFont(rp, scr->sc_TextFont ? scr->sc_TextFont : g_default_font);
    BOOL old_aa = TRUE, old_sh = FALSE; ULONG old_sc = 0;
    gfx_get_text_fx(&old_aa, &old_sh, &old_sc);
    gfx_set_text_fx(g_fx_menu_aa, g_fx_menu_sh, 0);

    ULONG bg = (g_mm_style == 2) ? 0xFFFFFFFFU : (th.has_ext_colors ? th.menu_bg : gfx_pen_to_argb(rp, 2));
    ULONG fg = (g_mm_style == 2) ? 0xFF002266U : (th.has_ext_colors ? th.menu_fg : i_contrast_text(bg, gfx_pen_to_argb(rp, 1)));
    ULONG acc = gfx_pen_to_argb(rp, 3);
    ULONG hi_bg = (g_mm_hi_style == 1) ? fg : (th.has_ext_colors ? th.menu_hi_bg : ((th.style == 0) ? fg : acc));
    ULONG hi_fg = (g_mm_hi_style == 1) ? bg : (th.has_ext_colors ? th.menu_hi_fg : ((th.style == 0) ? bg : i_contrast_text(acc, 0xFFFFFFFFU)));
    ULONG dis = gfx_argb_shade(bg, gfx_argb_luma(bg) < 128 ? 60 : -65);
    ULONG shine = 0, shadow = 0;
    intuition_theme_bevel_colors(bg, &shine, &shadow);

    LONG mx = 0, bh = 0;
    if (g_menu_popup) {
        LONG pw = 128, ph = 24;
        mm_calc_popup_hdr(rp, g_open_menu_strip, &pw, &ph);
        LONG px = g_menu_pop_x;
        LONG py = g_menu_pop_y;
        if (px + pw > scr->Width - 4) px = scr->Width - pw - 4;
        if (py + ph > scr->Height - 4) py = scr->Height - ph - 4;
        if (px < 2) px = 2;
        if (py < (LONG)(scr->BarHeight ? scr->BarHeight : 20)) py = (LONG)(scr->BarHeight ? scr->BarHeight : 20);
        mm_fill_box(rp, px, py, pw, ph, bg, shine, shadow, &th);
        LONG hy = py + 2;
        int mi = 0;
        for (struct Menu *m = g_open_menu_strip; m; m = m->NextMenu, mi++) {
            BOOL en = (m->Flags & MENUENABLED) != 0;
            BOOL hi = (mi == g_sel_menu) && en;
            if (hi) mm_draw_item_bg(rp, px + 2, hy, pw - 4, 18, hi_bg, bg, shine, shadow);
            ULONG tc = !en ? dis : (hi ? hi_fg : fg);
            gfx_draw_text_argb(rp, px + 10, hy + 13, m->MenuName ? m->MenuName : "", -1, tc, 0, FALSE);
            if (m->FirstItem) gfx_draw_text_argb(rp, px + pw - 14, hy + 13, ">", 1, tc, 0, FALSE);
            if (hi) bh = hy;
            hy += 19;
        }
        mx = px + pw - 2;
    }

    if (g_sel_menu < 0) {
        gfx_set_text_fx(old_aa, old_sh, old_sc);
        gfx_invalidate_rect(0, 0, scr->Width, scr->Height);
        return;
    }

    struct Menu *m = g_open_menu_strip;
    for (int i = 0; i < g_sel_menu && m; i++) m = m->NextMenu;
    if (!m || !(m->Flags & MENUENABLED)) {
        gfx_set_text_fx(old_aa, old_sh, old_sc);
        gfx_invalidate_rect(0, 0, scr->Width, scr->Height);
        return;
    }

    LONG maxw = 140, totalh = 4;
    for (struct MenuItem *it = m->FirstItem; it; it = it->NextItem) {
        const char *lbl = it->mi_Label ? it->mi_Label : "";
        if (lbl == NM_BARLABEL) { totalh += 7; continue; }
        WORD tw = TextLength(rp, lbl, (ULONG)wb_strlen(lbl));
        if (tw + 62 > maxw) maxw = tw + 62;
        totalh += 18;
    }
    if (!g_menu_popup) {
        bh = scr->BarHeight ? scr->BarHeight : 20;
        if (g_menu_win) {
            LONG mrx = 0, mry = 0, mrw = 0, mrh = 0;
            if (win_chrome_get_rect(g_menu_win, TB_DOCK_MENUBAR, &mrx, &mry, &mrw, &mrh)) {
                bh = g_menu_win->TopEdge + mry + mrh;
            }
        }
        mx = m->LeftEdge;
    } else {
        LONG pw = 128, ph = 24;
        mm_calc_popup_hdr(rp, g_open_menu_strip, &pw, &ph);
        if (mx + maxw > scr->Width - 2) {
            LONG px = g_menu_pop_x;
            if (px + pw > scr->Width - 4) px = scr->Width - pw - 4;
            if (px < 2) px = 2;
            mx = px - maxw + 2;
        }
    }
    if (mx + maxw > scr->Width - 2) mx = scr->Width - maxw - 2;
    if (mx < 2) mx = 2;
    if (bh + totalh > scr->Height - 2) bh = scr->Height - totalh - 2;
    if (bh < 20) bh = 20;
    mm_fill_box(rp, mx, bh, maxw, totalh, bg, shine, shadow, &th);

    LONG y = bh + 2;
    int ii = 0;
    for (struct MenuItem *it = m->FirstItem; it; it = it->NextItem, ii++) {
        const char *lbl = it->mi_Label ? it->mi_Label : "";
        if (lbl == NM_BARLABEL) {
            gfx_fill_rect_argb(rp, mx + 6, y + 3, maxw - 12, 1, dis);
            y += 7;
            continue;
        }
        BOOL hi = (ii == g_sel_item);
        BOOL en = (it->Flags & ITEMENABLED) != 0;
        if (hi && en) mm_draw_item_bg(rp, mx + 2, y, maxw - 4, 18, hi_bg, bg, shine, shadow);
        ULONG tc = !en ? dis : (hi ? hi_fg : fg);
        if (it->Flags & CHECKED) {
            gfx_draw_line_argb(rp, mx + 6, y + 9, mx + 9, y + 13, tc);
            gfx_draw_line_argb(rp, mx + 9, y + 13, mx + 14, y + 5, tc);
        }
        gfx_draw_text_argb(rp, mx + 18, y + 13, lbl, -1, tc, 0, FALSE);
        if (it->SubItem) {
            gfx_draw_text_argb(rp, mx + maxw - 14, y + 13, ">", 1, tc, 0, FALSE);
            if (hi && en) {
                LONG smw = calc_submenu_width(rp, it->SubItem);
                LONG smx = mx + maxw - 2, smy = y, smh = 4;
                for (struct MenuItem *si = it->SubItem; si; si = si->NextItem) {
                    smh += (si->mi_Label == NM_BARLABEL) ? 7 : 18;
                }
                if (smx + smw > scr->Width) smx = mx - smw + 2;
                mm_fill_box(rp, smx, smy, smw, smh, bg, shine, shadow, &th);
                LONG sy = smy + 2;
                int sidx = 0;
                for (struct MenuItem *si = it->SubItem; si; si = si->NextItem, sidx++) {
                    if (si->mi_Label == NM_BARLABEL) {
                        gfx_fill_rect_argb(rp, smx + 6, sy + 3, smw - 12, 1, dis);
                        sy += 7;
                        continue;
                    }
                    BOOL sen = (si->Flags & ITEMENABLED) != 0;
                    BOOL shi = (sidx == g_sel_sub) && sen;
                    if (shi) mm_draw_item_bg(rp, smx + 2, sy, smw - 4, 18, hi_bg, bg, shine, shadow);
                    ULONG stc = !sen ? dis : (shi ? hi_fg : fg);
                    if (si->Flags & CHECKED) {
                        gfx_draw_line_argb(rp, smx + 6, sy + 9, smx + 9, sy + 13, stc);
                        gfx_draw_line_argb(rp, smx + 9, sy + 13, smx + 14, sy + 5, stc);
                    }
                    gfx_draw_text_argb(rp, smx + 18, sy + 13, si->mi_Label ? si->mi_Label : "", -1, stc, 0, FALSE);
                    sy += 18;
                }
            }
        } else if (it->Command) {
            char ks[4] = { 'A', '-', (char)it->Command, 0 };
            gfx_draw_text_argb(rp, mx + maxw - 30, y + 13, ks, 3, tc, 0, FALSE);
        }
        y += 18;
    }
    gfx_set_text_fx(old_aa, old_sh, old_sc);
    gfx_invalidate_rect(0, 0, scr->Width, scr->Height);
}

/* ==================== Window Frame & Compositor ==================== */
void intuition_set_scroll(struct Window *win, LONG content_w, LONG content_h, LONG scroll_x, LONG scroll_y) {
    if (!win) return;
    LONG vis_w = win->GZZWidth > 0 ? win->GZZWidth : 1;
    LONG vis_h = win->GZZHeight > 0 ? win->GZZHeight : 1;
    if (content_w < 0) content_w = 0;
    if (content_h < 0) content_h = 0;
    win->ContentW = content_w;
    win->ContentH = content_h;

    LONG max_x = (content_w > vis_w) ? (content_w - vis_w) : 0;
    LONG max_y = (content_h > vis_h) ? (content_h - vis_h) : 0;
    if (scroll_x < 0) scroll_x = 0;
    if (scroll_x > max_x) scroll_x = max_x;
    if (scroll_y < 0) scroll_y = 0;
    if (scroll_y > max_y) scroll_y = max_y;
    win->ScrollX = scroll_x;
    win->ScrollY = scroll_y;

    if (max_y <= 0) {
        win->VScrollInfo.VertBody = MAXBODY;
        win->VScrollInfo.VertPot = 0;
    } else {
        ULONG b = ((ULONG)vis_h * MAXBODY) / (ULONG)content_h;
        if (b < 0x1000U) b = 0x1000U;
        if (b > MAXBODY) b = MAXBODY;
        win->VScrollInfo.VertBody = (UWORD)b;
        win->VScrollInfo.VertPot = (UWORD)(((ULONG)scroll_y * MAXPOT) / (ULONG)max_y);
    }

    if (max_x <= 0) {
        win->HScrollInfo.HorizBody = MAXBODY;
        win->HScrollInfo.HorizPot = 0;
    } else {
        ULONG b = ((ULONG)vis_w * MAXBODY) / (ULONG)content_w;
        if (b < 0x1000U) b = 0x1000U;
        if (b > MAXBODY) b = MAXBODY;
        win->HScrollInfo.HorizBody = (UWORD)b;
        win->HScrollInfo.HorizPot = (UWORD)(((ULONG)scroll_x * MAXPOT) / (ULONG)max_x);
    }
}

static void intuition_sync_auto_scroll(struct Window *w) {
    if (!w || w->CustomScroll || !(w->Flags & (WFLG_VSCROLL | WFLG_HSCROLL))) return;
    if (w->ContentW == 0 && w->ContentH == 0) {
        LONG cw = w->GZZWidth > 0 ? w->GZZWidth : 1;
        LONG ch = w->GZZHeight > 0 ? w->GZZHeight : 1;
        for (struct Gadget *g = w->FirstGadget; g; g = g->NextGadget) {
            LONG gx = (g->LeftEdge - w->BorderLeft) + g->Width + 10;
            LONG gy = (g->TopEdge - w->BorderTop) + g->Height + 10;
            if (gx > cw) cw = gx;
            if (gy > ch) ch = gy;
        }
        w->ContentW = cw;
        w->ContentH = ch;
    }
    LONG vis_w = w->GZZWidth > 0 ? w->GZZWidth : 1;
    LONG vis_h = w->GZZHeight > 0 ? w->GZZHeight : 1;
    LONG max_x = (w->ContentW > vis_w) ? (w->ContentW - vis_w) : 0;
    LONG max_y = (w->ContentH > vis_h) ? (w->ContentH - vis_h) : 0;
    LONG sx = (max_x > 0) ? (LONG)(((ULONG)w->HScrollInfo.HorizPot * (ULONG)max_x) / MAXPOT) : 0;
    LONG sy = (max_y > 0) ? (LONG)(((ULONG)w->VScrollInfo.VertPot * (ULONG)max_y) / MAXPOT) : 0;
    intuition_set_scroll(w, w->ContentW, w->ContentH, sx, sy);
}

static void draw_window_scrollbars(struct Window *win, struct RastPort *rp) {
    rx_theme_t th; rx_get_theme(&th);
    ULONG grey = gfx_pen_to_argb(rp, 0), acc = gfx_pen_to_argb(rp, 3);
    ULONG shine = 0, shadow = 0;
    intuition_theme_bevel_colors(grey, &shine, &shadow);
    ULONG track = gfx_argb_shade(grey, -28);
    BOOL act = (win == g_active_win);
    LONG x = win->LeftEdge, y = win->TopEdge, w = win->Width, h = win->Height;
    if (win->Flags & WFLG_VSCROLL) {
        LONG bl_r = win->BaseBorderRight ? win->BaseBorderRight : win->BorderRight;
        LONG bl_t = win->BaseBorderTop ? win->BaseBorderTop : win->BorderTop;
        LONG bl_b = win->BaseBorderBottom ? win->BaseBorderBottom : win->BorderBottom;
        LONG bx = x + w - bl_r;
        LONG by = y + bl_t;
        LONG bw = bl_r - 1;
        LONG bh = h - bl_t - bl_b;
        if (bh > 32) {
            intuition_draw_sys_image(rp, SYSIA_UpArrow, bx, by + bh - 28, bw, 14, FALSE);
            intuition_draw_sys_image(rp, SYSIA_DnArrow, bx, by + bh - 14, bw, 14, FALSE);
            LONG th_px = bh - 28;
            gfx_fill_rect_argb(rp, bx, by, bw, th_px, track);
            i_draw_themed_bevel(rp, bx, by, bw, th_px, TRUE, shine, shadow, &th);
            ULONG body = win->VScrollInfo.VertBody ? win->VScrollInfo.VertBody : MAXBODY;
            LONG kh = (LONG)((ULONG)(th_px - 4) * body / MAXBODY);
            if (kh < 14) kh = 14;
            if (kh > th_px - 4) kh = th_px - 4;
            LONG ky = by + 2 + (LONG)((ULONG)(th_px - 4 - kh) * win->VScrollInfo.VertPot / MAXPOT);
            ULONG kcol = (act && body < MAXBODY) ? acc : gfx_argb_shade(grey, 14);
            if (th.style == 1 && th.title_gradient && th.prop_3d) {
                gfx_fill_gradient_v_argb(rp, bx + 2, ky, bw - 4, kh,
                                         gfx_argb_shade(kcol, 16), gfx_argb_shade(kcol, -14));
            } else {
                gfx_fill_rect_argb(rp, bx + 2, ky, bw - 4, kh, kcol);
            }
            i_draw_themed_bevel(rp, bx + 2, ky, bw - 4, kh, FALSE, shine, shadow, &th);
            if (th.prop_3d && th.style != 2 && kh >= 18 && bw >= 10) {
                LONG midy = ky + kh / 2;
                gfx_fill_rect_argb(rp, bx + 4, midy - 2, bw - 8, 1, shadow);
                gfx_fill_rect_argb(rp, bx + 4, midy + 1, bw - 8, 1, shadow);
            }
        }
    }
    if (win->Flags & WFLG_HSCROLL) {
        LONG bl_l = win->BaseBorderLeft ? win->BaseBorderLeft : win->BorderLeft;
        LONG bl_r = win->BaseBorderRight ? win->BaseBorderRight : win->BorderRight;
        LONG bl_b = win->BaseBorderBottom ? win->BaseBorderBottom : win->BorderBottom;
        LONG bx = x + bl_l;
        LONG by = y + h - bl_b;
        LONG bw = w - bl_l - bl_r;
        LONG bh = bl_b - 1;
        if (bw > 32) {
            intuition_draw_sys_image(rp, SYSIA_LtArrow, bx + bw - 28, by, 14, bh, FALSE);
            intuition_draw_sys_image(rp, SYSIA_RtArrow, bx + bw - 14, by, 14, bh, FALSE);
            LONG tw = bw - 28;
            gfx_fill_rect_argb(rp, bx, by, tw, bh, track);
            i_draw_themed_bevel(rp, bx, by, tw, bh, TRUE, shine, shadow, &th);
            ULONG body = win->HScrollInfo.HorizBody ? win->HScrollInfo.HorizBody : MAXBODY;
            LONG kw = (LONG)((ULONG)(tw - 4) * body / MAXBODY);
            if (kw < 14) kw = 14;
            if (kw > tw - 4) kw = tw - 4;
            LONG kx = bx + 2 + (LONG)((ULONG)(tw - 4 - kw) * win->HScrollInfo.HorizPot / MAXPOT);
            ULONG kcol = (act && body < MAXBODY) ? acc : gfx_argb_shade(grey, 14);
            if (th.style == 1 && th.title_gradient && th.prop_3d) {
                gfx_fill_gradient_v_argb(rp, kx, by + 2, kw, bh - 4,
                                         gfx_argb_shade(kcol, 16), gfx_argb_shade(kcol, -14));
            } else {
                gfx_fill_rect_argb(rp, kx, by + 2, kw, bh - 4, kcol);
            }
            i_draw_themed_bevel(rp, kx, by + 2, kw, bh - 4, FALSE, shine, shadow, &th);
            if (th.prop_3d && th.style != 2 && kw >= 18 && bh >= 10) {
                LONG midx = kx + kw / 2;
                gfx_fill_rect_argb(rp, midx - 2, by + 4, 1, bh - 8, shadow);
                gfx_fill_rect_argb(rp, midx + 1, by + 4, 1, bh - 8, shadow);
            }
        }
    }
}

static void draw_window_frame_only(struct Window *win, struct RastPort *rp) {
    rx_theme_t th; rx_get_theme(&th);
    BOOL act = (win == g_active_win);
    ULONG base = gfx_pen_to_argb(rp, 0);
    ULONG acc = gfx_pen_to_argb(rp, 3);
    ULONG shine = 0, shadow = 0;
    intuition_theme_bevel_colors(base, &shine, &shadow);
    ULONG fill = act ? acc : base;
    ULONG title_fg = act ? ((gfx_argb_luma(acc) >= 140) ? 0xFF000000U : 0xFFFFFFFFU)
                         : i_contrast_text(fill, gfx_pen_to_argb(rp, 1));
    LONG x = win->LeftEdge, y = win->TopEdge, w = win->Width, h = win->Height;
    if (!(win->Flags & WFLG_BORDERLESS)) {
        LONG bl_l = win->BaseBorderLeft ? win->BaseBorderLeft : win->BorderLeft;
        LONG bl_r = win->BaseBorderRight ? win->BaseBorderRight : win->BorderRight;
        LONG bl_b = win->BaseBorderBottom ? win->BaseBorderBottom : win->BorderBottom;
        /* Titlebar & Frame (13-theme engine in .text handles non-Amiga chromes) */
        LONG th_px = win->BaseBorderTop ? win->BaseBorderTop : (win->BorderTop ? win->BorderTop : 20);
        extern BOOL theme_draw_window_chrome(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h,
                                             LONG th_px, LONG bl_l, LONG bl_r, LONG bl_b,
                                             BOOL act, const char *title, ULONG flags);
        if (!theme_draw_window_chrome(rp, x, y, w, h, th_px, bl_l, bl_r, bl_b, act, win->Title, win->Flags)) {
            if (act && th.title_gradient && th.style != 2) {
                gfx_fill_gradient_v_argb(rp, x + 1, y + 1, w - 2, th_px - 1,
                                         gfx_argb_shade(acc, 26), gfx_argb_shade(acc, -18));
            } else if (!act && th.title_gradient && th.style == 1) {
                gfx_fill_gradient_v_argb(rp, x + 1, y + 1, w - 2, th_px - 1,
                                         gfx_argb_shade(base, 12), gfx_argb_shade(base, -10));
            } else {
                gfx_fill_rect_argb(rp, x + 1, y + 1, w - 2, th_px - 1, fill);
            }
            gfx_fill_rect_argb(rp, x, y + th_px - 1, w, 1, shadow);
            /* Side/bottom active borders */
            gfx_fill_rect_argb(rp, x + 1, y + th_px, bl_l - 1, h - th_px - 1, fill);
            gfx_fill_rect_argb(rp, x + w - bl_r, y + th_px, bl_r - 1, h - th_px - 1, fill);
            gfx_fill_rect_argb(rp, x + 1, y + h - bl_b, w - 2, bl_b - 1, fill);
            /* Outer window bevel (Thick/Standard/Thin/Flat) */
            i_draw_themed_bevel(rp, x, y, w, h, FALSE,
                                (act && th.style == 1) ? gfx_argb_shade(acc, 48) : shine,
                                (act && th.style == 2) ? acc : shadow, &th);

            LONG tx0 = x + 6;
            if (win->Flags & WFLG_CLOSEGADGET) {
                intuition_draw_sys_image(rp, SYSIA_Close, x + 1, y + 1, 20, th_px - 2, FALSE);
                tx0 = x + 26;
            }
            LONG rx = x + w - 21;
            if (win->Flags & WFLG_DEPTHGADGET) {
                intuition_draw_sys_image(rp, SYSIA_Depth, rx, y + 1, 20, th_px - 2, FALSE);
                rx -= 20;
            }
            if (win->Flags & WFLG_HASZOOM) {
                intuition_draw_sys_image(rp, SYSIA_Zoom, rx, y + 1, 20, th_px - 2, FALSE);
                rx -= 20;
            }
            if (win->Flags & WFLG_ICONIFY) {
                intuition_draw_sys_image(rp, SYSIA_Iconify, rx, y + 1, 20, th_px - 2, FALSE);
                rx -= 20;
            }
            if (win->Title) {
                struct Rectangle oc = rp->ClipBounds;
                rp->HasClip = TRUE;
                rp->ClipBounds.MinX = (WORD)tx0; rp->ClipBounds.MinY = (WORD)(y + 1);
                rp->ClipBounds.MaxX = (WORD)(rx + 18); rp->ClipBounds.MaxY = (WORD)(y + th_px - 2);
                LONG ty = y + (th_px + (LONG)rp->TxBaseline) / 2;
                if (ty > y + th_px - 3) ty = y + th_px - 3;
                gfx_draw_text_argb(rp, tx0, ty, win->Title, -1, title_fg, 0, FALSE);
                rp->HasClip = FALSE; rp->ClipBounds = oc;
            }
        }
        draw_window_scrollbars(win, rp);
        if (win->Flags & WFLG_SIZEGADGET) {
            intuition_draw_sys_image(rp, SYSIA_Size, x + w - bl_r, y + h - bl_b,
                                     bl_r - 1, bl_b - 1, FALSE);
        }
    }
    /* Window-attached menu bar & docked 4-edge icon/tile toolbars */
    win_chrome_draw(win, rp);
}

static void redraw_window_raw(struct Window *win) {
    if (!win || !win->WScreen || win->IsIconified) return;
    struct Screen *scr = win->WScreen;
    struct RastPort *rp = &scr->RastPort;
    rp->Layer = win->WLayer; rp->OriginX = 0; rp->OriginY = 0; rp->HasClip = FALSE;
    SetFont(rp, scr->sc_TextFont ? scr->sc_TextFont : g_default_font);

    LONG x = win->LeftEdge, y = win->TopEdge, w = win->Width, h = win->Height;
    LONG ix0 = x + win->BorderLeft;
    LONG iy0 = y + win->BorderTop;
    LONG ix1 = x + w - win->BorderRight - 1;
    LONG iy1 = y + h - win->BorderBottom - 1;

    /* Interior fill (supports WBPattern Windows pattern + active palette) */
    if (ix1 >= ix0 && iy1 >= iy0) {
        struct RastPort bg_rp = *rp;
        bg_rp.OriginX = (WORD)ix0;
        bg_rp.OriginY = (WORD)iy0;
        bg_rp.HasClip = TRUE;
        bg_rp.ClipBounds.MinX = (WORD)ix0; bg_rp.ClipBounds.MinY = (WORD)iy0;
        bg_rp.ClipBounds.MaxX = (WORD)ix1; bg_rp.ClipBounds.MaxY = (WORD)iy1;
        bg_rp.Layer = win->WLayer;
        intuition_draw_window_bg(win, &bg_rp);
    }
    draw_window_frame_only(win, rp);

    /* Window inner clip for custom OnRedraw callback */
    BOOL auto_scr = (!win->CustomScroll && (win->Flags & (WFLG_VSCROLL | WFLG_HSCROLL))) ? TRUE : FALSE;
    LONG sx = (!win->CustomScroll && (win->Flags & WFLG_HSCROLL)) ? win->ScrollX : 0;
    LONG sy = (!win->CustomScroll && (win->Flags & WFLG_VSCROLL)) ? win->ScrollY : 0;
    if (win->OnRedraw && ix1 >= ix0 && iy1 >= iy0) {
        struct RastPort wrp = *rp;
        wrp.OriginX = (WORD)(ix0 - sx);
        wrp.OriginY = (WORD)(iy0 - sy);
        wrp.HasClip = TRUE;
        wrp.ClipBounds.MinX = (WORD)ix0; wrp.ClipBounds.MinY = (WORD)iy0;
        wrp.ClipBounds.MaxX = (WORD)ix1; wrp.ClipBounds.MaxY = (WORD)iy1;
        wrp.Layer = win->WLayer;
        SetFont(&wrp, scr->sc_TextFont ? scr->sc_TextFont : g_default_font);
        win->OnRedraw(win, &wrp);
    }

    /* Draw attached gadgets */
    rp->OriginX = 0; rp->OriginY = 0; rp->HasClip = TRUE;
    if (auto_scr && ix1 >= ix0 && iy1 >= iy0) {
        rp->ClipBounds.MinX = (WORD)ix0; rp->ClipBounds.MinY = (WORD)iy0;
        rp->ClipBounds.MaxX = (WORD)ix1; rp->ClipBounds.MaxY = (WORD)iy1;
    } else {
        rp->ClipBounds.MinX = (WORD)(x + 1); rp->ClipBounds.MinY = (WORD)(y + 1);
        rp->ClipBounds.MaxX = (WORD)(x + w - 2); rp->ClipBounds.MaxY = (WORD)(y + h - 2);
    }
    SetFont(rp, scr->sc_TextFont ? scr->sc_TextFont : g_default_font);
    for (struct Gadget *g = win->FirstGadget; g; g = g->NextGadget) {
        draw_single_gadget(win, rp, g);
    }
    rp->HasClip = FALSE;
    rp->Layer = NULL;
    win->NeedsRedraw = FALSE;
    gfx_invalidate_rect(x, y, w, h);
}

void intuition_redraw_window(struct Window *win) {
    if (!win || !win->WScreen || win->IsIconified) return;
    restore_pointer_under();
    redraw_window_raw(win);
    if (g_menu_open) {
        draw_screen_bar(win->WScreen);
        draw_open_menus(win->WScreen);
    }
    intuition_draw_pointer(g_busy);
    gfx_present();
}

static void redraw_single_screen(struct Screen *scr) {
    if (!scr) return;
    if (scr == g_wb_screen && g_desktop_redraw_cb) {
        g_desktop_redraw_cb(scr, &scr->RastPort);
    } else if (scr->sc_BitMapPtr && (scr->sc_BitMapPtr->Flags & BMF_RTG_ARGB32)) {
        if (scr->sc_BitMapPtr->bm_Width > scr->Width || scr->sc_BitMapPtr->bm_Height > scr->Height) {
            scr->RastPort.HasClip = FALSE;
            scr->RastPort.Layer = NULL;
            scr->RastPort.OriginX = 0;
            scr->RastPort.OriginY = 0;
            gfx_fill_rect_argb(&scr->RastPort, 0, 0,
                               (LONG)scr->sc_BitMapPtr->bm_Width,
                               (LONG)scr->sc_BitMapPtr->bm_Height, 0xFF000000U);
        }
        gfx_draw_pattern_rect(&scr->RastPort, 0, 0, scr->Width, scr->Height,
                              scr->WBPatternID, scr->WBPatternC0, scr->WBPatternC1);
    }
    struct Window *order[64];
    int n = 0;
    for (struct Window *w = scr->FirstWindow; w && n < 64; w = w->NextWindow) order[n++] = w;
    for (int i = n - 1; i >= 0; i--) {
        if (!order[i]->IsIconified && (order[i]->Flags & WFLG_BACKDROP)) redraw_window_raw(order[i]);
    }
    for (int i = n - 1; i >= 0; i--) {
        if (!order[i]->IsIconified && !(order[i]->Flags & WFLG_BACKDROP)) redraw_window_raw(order[i]);
    }
    draw_screen_bar(scr);
    draw_open_menus(scr);
}

static char g_tooltip_text[128];
static LONG g_tooltip_x = 0, g_tooltip_y = 0;
static BOOL g_tooltip_vis = FALSE;

void intuition_set_tooltip(LONG x, LONG y, const char *text) {
    if (!text || !text[0]) {
        if (g_tooltip_vis) { g_tooltip_vis = FALSE; g_tooltip_text[0] = '\0'; }
        return;
    }
    if (g_tooltip_vis && g_tooltip_x == x && g_tooltip_y == y && wb_strcmp(g_tooltip_text, text) == 0)
        return;
    g_tooltip_x = x;
    g_tooltip_y = y;
    wb_strncpy(g_tooltip_text, text, sizeof(g_tooltip_text) - 1);
    g_tooltip_text[sizeof(g_tooltip_text) - 1] = '\0';
    g_tooltip_vis = TRUE;
}

void intuition_clear_tooltip(void) {
    g_tooltip_vis = FALSE;
    g_tooltip_text[0] = '\0';
}

static void draw_tooltip_overlay(struct Screen *scr) {
    if (!g_tooltip_vis || !g_tooltip_text[0] || !scr) return;
    struct RastPort rp = scr->RastPort;
    rp.OriginX = 0;
    rp.OriginY = 0;
    rp.HasClip = FALSE;
    LONG tw = (LONG)wb_strlen(g_tooltip_text) * 8 + 12;
    if (scr->sc_TextFont) {
        SetFont(&rp, scr->sc_TextFont);
        LONG measured = (LONG)TextLength(&rp, g_tooltip_text, (ULONG)wb_strlen(g_tooltip_text));
        if (measured > 0) tw = measured + 12;
    }
    LONG th = (LONG)(rp.TxHeight > 0 ? rp.TxHeight : 10) + 8;
    LONG tx = g_tooltip_x + 12;
    LONG ty = g_tooltip_y + 18;
    if (tx + tw + 4 > scr->Width) tx = scr->Width - tw - 4;
    if (tx < 2) tx = 2;
    if (ty + th + 4 > scr->Height) ty = g_tooltip_y - th - 6;
    if (ty < 2) ty = 2;
    gfx_fill_rect_argb(&rp, tx + 2, ty + 2, tw, th, 0x60000000U);
    gfx_fill_rect_argb(&rp, tx, ty, tw, th, 0xFFFFFFD8U);
    gfx_fill_rect_argb(&rp, tx, ty, tw, 1, 0xFF3A3A28U);
    gfx_fill_rect_argb(&rp, tx, ty + th - 1, tw, 1, 0xFF3A3A28U);
    gfx_fill_rect_argb(&rp, tx, ty, 1, th, 0xFF3A3A28U);
    gfx_fill_rect_argb(&rp, tx + tw - 1, ty, 1, th, 0xFF3A3A28U);
    gfx_draw_text_argb(&rp, tx + 6, ty + th - 6, g_tooltip_text, -1, 0xFF181810U, 0, FALSE);
}

void intuition_redraw_all(void) {
    struct Screen *scr = active_screen();
    if (!scr) return;
    g_ptr_saved = FALSE;
    if (g_blanked && g_blanker_cb) {
        g_blanker_cb(scr, &scr->RastPort, TRUE);
        gfx_present_full();
        return;
    }
    if (gfx_is_multi_screen_active(g_front_screen)) {
        struct Screen *stack[16];
        int cnt = 0;
        for (struct Screen *s = g_front_screen; s && cnt < 16; s = s->NextScreen) stack[cnt++] = s;
        /* Redraw each screen's chrome/windows into its own backing BitMap (Workbench + custom) */
        for (int i = cnt - 1; i >= 0; i--) {
            if (stack[i] == g_wb_screen) redraw_single_screen(stack[i]);
            else if (stack[i]->FirstWindow) {
                for (struct Window *w = stack[i]->FirstWindow; w; w = w->NextWindow) {
                    if (!w->IsIconified && (w->OnRedraw != NULL || w->NeedsRedraw)) redraw_window_raw(w);
                }
                if (stack[i]->TitleVisible) draw_screen_bar(stack[i]);
            }
        }
        gfx_composite_screens_zorder(gfx_get_screen_bm(), g_front_screen);
        draw_tooltip_overlay(g_front_screen);
        intuition_draw_pointer(g_busy);
        gfx_present_full_raw();
        return;
    }
    /* Single-screen Workbench fast path */
    redraw_single_screen(scr);
    draw_tooltip_overlay(scr);
    intuition_draw_pointer(g_busy);
    gfx_present_full();
}

#define NDK_SA_DUMMY (TAG_USER + 32U)
static IPTR sa_get_tag2(Tag internal_tag, Tag ndk_tag, IPTR def_val, const struct TagItem *tags) {
    struct TagItem *ti = FindTagItem(internal_tag, (struct TagItem *)tags);
    if (!ti && ndk_tag) ti = FindTagItem(ndk_tag, (struct TagItem *)tags);
    return ti ? ti->ti_Data : def_val;
}

static void apply_sa_colors(struct ColorMap *cm, const struct TagItem *tags) {
    if (!cm || !cm->ColorTable || !tags) return;
    const UWORD *c12 = (const UWORD *)(uintptr_t)sa_get_tag2(SA_Colors, NDK_SA_DUMMY + 0x09U, 0U, tags);
    if (c12) {
        for (int i = 0; i < 64 && c12[i * 4] != 0xFFFFU; i++) {
            ULONG pen = (ULONG)c12[i * 4];
            if (pen < cm->Count) {
                ULONG r = (ULONG)(c12[i * 4 + 1] & 0x0FU) * 17U;
                ULONG g = (ULONG)(c12[i * 4 + 2] & 0x0FU) * 17U;
                ULONG b = (ULONG)(c12[i * 4 + 3] & 0x0FU) * 17U;
                cm->ColorTable[pen] = 0xFF000000U | (r << 16) | (g << 8) | b;
            }
        }
    }
    const ULONG *c32 = (const ULONG *)(uintptr_t)sa_get_tag2(SA_Colors32, NDK_SA_DUMMY + 0x23U, 0U, tags);
    if (c32) {
        const ULONG *p = c32;
        while (*p != 0U) {
            ULONG cnt = (*p >> 16) & 0xFFFFU;
            ULONG first = *p & 0xFFFFU;
            p++;
            for (ULONG i = 0; i < cnt; i++, p += 3) {
                if (first + i < cm->Count) {
                    ULONG r = (p[0] >> 24) & 0xFFU;
                    ULONG g = (p[1] >> 24) & 0xFFU;
                    ULONG b = (p[2] >> 24) & 0xFFU;
                    cm->ColorTable[first + i] = 0xFF000000U | (r << 16) | (g << 8) | b;
                }
            }
        }
    }
}

/* ==================== Screen & Window Management ==================== */
struct Screen *OpenScreenTagList(const struct NewScreen *ns, const struct TagItem *tags) {
    intuition_init();
    struct Screen *s = (struct Screen *)wb_zalloc(sizeof(struct Screen));
    if (!s) return NULL;
    struct BitMap *disp_bm = gfx_get_screen_bm();
    BOOL is_wb = (!g_wb_screen);
    WORD req_l = (WORD)sa_get_tag2(SA_Left, NDK_SA_DUMMY + 0x01U, ns ? (IPTR)(LONG)ns->LeftEdge : 0U, tags);
    WORD req_t = (WORD)sa_get_tag2(SA_Top,  NDK_SA_DUMMY + 0x02U, ns ? (IPTR)(LONG)ns->TopEdge  : 0U, tags);
    WORD req_w = (WORD)sa_get_tag2(SA_Width,  NDK_SA_DUMMY + 0x03U, ns ? (IPTR)(UWORD)ns->Width  : (IPTR)disp_bm->bm_Width,  tags);
    WORD req_h = (WORD)sa_get_tag2(SA_Height, NDK_SA_DUMMY + 0x04U, ns ? (IPTR)(UWORD)ns->Height : (IPTR)disp_bm->bm_Height, tags);
    if (req_w <= 0) req_w = (WORD)disp_bm->bm_Width;
    if (req_h <= 0) req_h = (WORD)disp_bm->bm_Height;
    if (req_w < 320) req_w = 320;
    if (req_h < 200) req_h = 200;
    if (req_w > (WORD)disp_bm->bm_Width)  req_w = (WORD)disp_bm->bm_Width;
    if (req_h > (WORD)disp_bm->bm_Height) req_h = (WORD)disp_bm->bm_Height;
    s->LeftEdge = req_l;
    s->TopEdge  = req_t;
    s->Width    = req_w;
    s->Height   = req_h;
    s->BarHeight = 20;
    s->Title = (STRPTR)sa_get_tag2(SA_Title, NDK_SA_DUMMY + 0x08U,
                                   (IPTR)(uintptr_t)(ns && ns->DefaultTitle ? ns->DefaultTitle : "AmI x64 v0.7"), tags);
    s->DefaultTitle = s->Title;
    ULONG req_depth = (ULONG)sa_get_tag2(SA_Depth, NDK_SA_DUMMY + 0x05U,
                                         ns ? (IPTR)(UBYTE)ns->Depth : (IPTR)4U, tags);
    if (req_depth == 0U) req_depth = 4U;
    ULONG req_disp = (ULONG)sa_get_tag2(SA_DisplayID, NDK_SA_DUMMY + 0x12U,
                                        is_wb ? 0x50001300U : 0U, tags);
    gfx_screen_classify_mode(s, req_disp, (UWORD)req_w, (UWORD)req_h, (UWORD)req_depth);

    struct BitMap *user_bm = (struct BitMap *)(uintptr_t)sa_get_tag2(SA_BitMap, NDK_SA_DUMMY + 0x0CU, 0U, tags);
    struct BitMap *bm = disp_bm;
    if (!is_wb) {
        if (user_bm) {
            bm = user_bm;
        } else {
            struct BitMap *own = gfx_screen_alloc_backing((UWORD)req_w, (UWORD)req_h, (UWORD)req_depth, s->sc_ModeFlags);
            if (own) { bm = own; s->sc_ModeFlags |= SCR_MF_OWN_BITMAP; }
        }
    }
    s->sc_BitMapPtr = bm;
    if (bm) wb_memcpy(s->BitMap, bm, 40);
    if (req_depth >= 1U && req_depth <= 8U) s->BitMap[5] = (UBYTE)req_depth;
    else if (s->BitMap[5] == 0 || s->BitMap[5] > 8) s->BitMap[5] = 4;

    s->sc_LayerInfoPtr = NewLayerInfo();
    InitRastPort(&s->RastPort);
    s->RastPort.BitMap = bm;
    if (!is_wb) {
        struct ColorMap *own_cm = GetColorMap(256);
        if (own_cm) {
            struct ColorMap *gcm = gfx_get_global_cm();
            if (gcm && gcm->ColorTable && own_cm->ColorTable) {
                ULONG cp = (own_cm->Count < gcm->Count) ? own_cm->Count : gcm->Count;
                wb_memcpy(own_cm->ColorTable, gcm->ColorTable, cp * 4U);
            }
            apply_sa_colors(own_cm, tags);
            s->RastPort.ColorMap = own_cm;
            s->sc_ModeFlags |= SCR_MF_OWN_COLORMAP;
        }
    }
    s->BarLayer = (struct Layer *)wb_zalloc(sizeof(struct Layer));
    if (s->BarLayer) {
        s->BarLayer->bounds.MinX = 0;
        s->BarLayer->bounds.MinY = 0;
        s->BarLayer->bounds.MaxX = (WORD)((s->Width > 0) ? (s->Width - 1) : 0);
        s->BarLayer->bounds.MaxY = (WORD)((s->BarHeight > 0) ? (s->BarHeight - 1) : 11);
        s->BarLayer->rp = &s->RastPort;
        s->BarLayer->LayerInfo = s->sc_LayerInfoPtr;
    }
    s->ViewPort.ColorMap = s->RastPort.ColorMap;
    s->ViewPort.DWidth   = s->Width;
    s->ViewPort.DHeight  = s->Height;
    s->ViewPort.DxOffset = s->LeftEdge;
    s->ViewPort.DyOffset = s->TopEdge;
    struct RasInfo *ri = (struct RasInfo *)wb_zalloc(sizeof(struct RasInfo));
    if (ri) {
        ri->BitMap = bm;
        s->ViewPort.RasInfo = ri;
    }
    struct TextAttr *sfont = (struct TextAttr *)(uintptr_t)sa_get_tag2(SA_Font, NDK_SA_DUMMY + 0x0AU,
                                                                       (IPTR)(uintptr_t)(ns ? ns->Font : NULL), tags);
    if (sfont) s->sc_TextAttr = *sfont;
    else {
        s->sc_TextAttr.ta_Name = (STRPTR)"topaz.font";
        s->sc_TextAttr.ta_YSize = 15;
        s->sc_TextAttr.ta_Style = 0;
        s->sc_TextAttr.ta_Flags = 0;
    }
    s->Font = &s->sc_TextAttr;
    s->sc_TextFont = g_default_font;
    if (s->sc_TextFont) SetFont(&s->RastPort, s->sc_TextFont);
    s->WBorTop = 4;
    s->WBorLeft = 4;
    s->WBorRight = 4;
    s->WBorBottom = 4;
    s->WBPatternID = 1;
    s->WBPatternC0 = 0xFFAAAAAAU;
    s->WBPatternC1 = 0xFF969696U;
    s->TitleVisible = TRUE;
    s->OpaqueDrag = TRUE;
    s->Flags = (UWORD)sa_get_tag2(SA_Type, NDK_SA_DUMMY + 0x0DU, ns ? (IPTR)ns->Type : (is_wb ? 0x0001U : 0x000FU), tags);
    BOOL open_behind = sa_get_tag2(SA_Behind, NDK_SA_DUMMY + 0x17U, 0U, tags) ? TRUE : FALSE;
    const char *pub_name = (const char *)(uintptr_t)sa_get_tag2(NDK_SA_DUMMY + 0x0FU, NDK_SA_DUMMY + 0x0FU, 0, tags);
    if (is_wb) {
        g_wb_screen = s;
        g_front_screen = s;
        s->NextScreen = NULL;
        pub_screen_register(s, (pub_name && pub_name[0]) ? pub_name : "Workbench");
    } else {
        if (pub_name && pub_name[0]) pub_screen_register(s, pub_name);
        if (open_behind) screen_append(s);
        else screen_prepend(s);
        intuition_redraw_all();
        gfx_present();
    }
    sync_bases_now();
    return s;
}
BOOL CloseScreen(struct Screen *s) {
    if (!s) return FALSE;
    pub_screen_unregister(s);
    struct Screen *nxt = s->NextScreen;
    screen_unlink(s);
    if (s == g_front_screen) g_front_screen = nxt ? nxt : g_wb_screen;
    if (s == g_wb_screen) g_wb_screen = g_front_screen;
    if (s->ViewPort.RasInfo) { wb_free(s->ViewPort.RasInfo); s->ViewPort.RasInfo = NULL; }
    if ((s->sc_ModeFlags & SCR_MF_OWN_COLORMAP) && s->ViewPort.ColorMap) {
        FreeColorMap(s->ViewPort.ColorMap);
        s->ViewPort.ColorMap = NULL;
        s->RastPort.ColorMap = NULL;
    }
    if ((s->sc_ModeFlags & SCR_MF_OWN_BITMAP) && s->sc_BitMapPtr) {
        gfx_screen_free_backing(s->sc_BitMapPtr);
        s->sc_BitMapPtr = NULL;
        s->RastPort.BitMap = NULL;
    }
    if (s->BarLayer) { wb_free(s->BarLayer); s->BarLayer = NULL; }
    if (s->sc_LayerInfoPtr) DisposeLayerInfo(s->sc_LayerInfoPtr);
    wb_free(s);
    sync_bases_now();
    if (active_screen()) { intuition_redraw_all(); gfx_present(); }
    return TRUE;
}
void ScreenToFront(struct Screen *s) {
    if (s && s != g_front_screen) {
        screen_prepend(s);
        sync_bases_now();
    }
    intuition_redraw_all();
    gfx_present();
}
void ShowTitle(struct Screen *s, BOOL sh) { if (s) s->TitleVisible = sh; }
void DisplayBeep(struct Screen *s) {
    if (!s) s = g_wb_screen;
    if (g_beep_cb) g_beep_cb();
    if (!s) return;
    BOOL ptr_in_bar = (g_my < (LONG)(s->BarHeight ? s->BarHeight : 20) + 4);
    g_beep_flash = TRUE;
    if (ptr_in_bar) restore_pointer_under();
    draw_screen_bar(s);
    if (ptr_in_bar) intuition_draw_pointer(g_busy);
    gfx_present();
    for (volatile int i = 0; i < 60000; i++) {}
    g_beep_flash = FALSE;
    if (ptr_in_bar) restore_pointer_under();
    draw_screen_bar(s);
    if (ptr_in_bar) intuition_draw_pointer(g_busy);
    gfx_present();
}

static struct Window *find_next_visible_window(struct Screen *scr, struct Window *skip) {
    if (!scr) return NULL;
    for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
        if (w != skip && !w->IsIconified && !(w->Flags & WFLG_BACKDROP)) return w;
    }
    for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
        if (w != skip && !w->IsIconified) return w;
    }
    return NULL;
}

static void set_active_win_internal(struct Window *w, BOOL to_front) {
    if (g_active_win == w) {
        if (w && to_front && !(w->Flags & WFLG_BACKDROP)) WindowToFront(w);
        return;
    }
    struct Window *old = g_active_win;
    if (old) {
        old->Flags &= ~WFLG_WINDOWACTIVE;
        intuition_post_msg(old, IDCMP_INACTIVEWINDOW, 0, g_cur_key_qual, NULL);
    }
    g_active_win = w;
    if (w) {
        w->Flags |= WFLG_WINDOWACTIVE;
        if (to_front && !(w->Flags & WFLG_BACKDROP)) WindowToFront(w);
        intuition_post_msg(w, IDCMP_ACTIVEWINDOW, 0, g_cur_key_qual, NULL);
    }
    sync_bases_now();
}

#define NDK_WA_DUMMY (TAG_USER + 99U)
static struct TagItem *wa_find_tag2(Tag internal_tag, Tag ndk_tag, const struct TagItem *tags) {
    struct TagItem *ti = FindTagItem(internal_tag, (struct TagItem *)tags);
    if (!ti && ndk_tag) ti = FindTagItem(ndk_tag, (struct TagItem *)tags);
    return ti;
}
static IPTR wa_get_tag2(Tag internal_tag, Tag ndk_tag, IPTR def_val, const struct TagItem *tags) {
    struct TagItem *ti = wa_find_tag2(internal_tag, ndk_tag, tags);
    return ti ? ti->ti_Data : def_val;
}

struct Window *OpenWindowTagList(const struct NewWindow *nw, const struct TagItem *tags) {
    if (!g_wb_screen) OpenScreenTagList(NULL, NULL);
    struct Screen *scr = (struct Screen *)(uintptr_t)wa_get_tag2(WA_CustomScreen, NDK_WA_DUMMY + 0x0DU, 0, tags);
    if (!scr) scr = (struct Screen *)(uintptr_t)wa_get_tag2(0, NDK_WA_DUMMY + 0x16U, 0, tags); /* WA_PubScreen */
    if (!scr && nw && nw->Type == 0x000FU /* CUSTOMSCREEN */ && nw->Screen) scr = nw->Screen;
    if (!scr) scr = g_wb_screen;
    struct Window *w = (struct Window *)wb_zalloc(sizeof(struct Window));
    if (!w) return NULL;
    w->WScreen = scr;
    w->Flags = (ULONG)wa_get_tag2(WA_Flags, NDK_WA_DUMMY + 0x08U, nw ? (IPTR)nw->Flags : (IPTR)(WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_HASZOOM | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_ACTIVATE), tags);
    if (wa_get_tag2(WA_SizeGadget, NDK_WA_DUMMY + 0x1EU, 0, tags))    w->Flags |= WFLG_SIZEGADGET;
    if (wa_get_tag2(WA_DragBar, NDK_WA_DUMMY + 0x1FU, 0, tags))       w->Flags |= WFLG_DRAGBAR;
    if (wa_get_tag2(WA_DepthGadget, NDK_WA_DUMMY + 0x20U, 0, tags))   w->Flags |= WFLG_DEPTHGADGET;
    if (wa_get_tag2(WA_CloseGadget, NDK_WA_DUMMY + 0x21U, 0, tags))   w->Flags |= WFLG_CLOSEGADGET;
    if (wa_get_tag2(WA_IconifyGadget, 0, 0, tags))                    w->Flags |= WFLG_ICONIFY;
    if (wa_get_tag2(WA_VScroll, 0, 0, tags))                          w->Flags |= WFLG_VSCROLL;
    if (wa_get_tag2(WA_HScroll, 0, 0, tags))                          w->Flags |= WFLG_HSCROLL;
    if (wa_get_tag2(WA_WindowMenu, 0, 0, tags)) {
        w->Flags |= WFLG_WINDOWMENU;
        w->WinMenuEnabled = TRUE;
    }
    if (wa_get_tag2(WA_Borderless, NDK_WA_DUMMY + 0x25U, 0, tags))    w->Flags |= WFLG_BORDERLESS;
    if (wa_get_tag2(WA_Backdrop, NDK_WA_DUMMY + 0x22U, 0, tags))      w->Flags |= WFLG_BACKDROP;
    if (wa_get_tag2(WA_GimmeZeroZero, NDK_WA_DUMMY + 0x2EU, 0, tags)) w->Flags |= WFLG_GIMMEZEROZERO;
    if (wa_get_tag2(WA_SimpleRefresh, NDK_WA_DUMMY + 0x29U, 0, tags)) w->Flags |= WFLG_SIMPLE_REFRESH;
    if (wa_get_tag2(0, NDK_WA_DUMMY + 0x2AU, 0, tags))                w->Flags &= ~WFLG_SIMPLE_REFRESH; /* WA_SmartRefresh */
    struct TagItem *act_ti = wa_find_tag2(WA_Activate, NDK_WA_DUMMY + 0x26U, tags);
    if (act_ti) {
        if (act_ti->ti_Data) w->Flags |= WFLG_ACTIVATE;
        else w->Flags &= ~WFLG_ACTIVATE;
    }

    if (w->Flags & WFLG_BORDERLESS) {
        w->BaseBorderLeft = w->BaseBorderTop = w->BaseBorderRight = w->BaseBorderBottom = 0;
        w->BorderLeft = w->BorderTop = w->BorderRight = w->BorderBottom = 0;
    } else {
        w->BaseBorderLeft = 4;
        w->BaseBorderTop = 20;
        w->BaseBorderRight = (WORD)((w->Flags & (WFLG_SIZEGADGET | WFLG_VSCROLL)) ? 18 : 4);
        w->BaseBorderBottom = (WORD)((w->Flags & (WFLG_SIZEGADGET | WFLG_HSCROLL)) ? 16 : 4);
        w->BorderLeft = (BYTE)w->BaseBorderLeft;
        w->BorderTop = (BYTE)w->BaseBorderTop;
        w->BorderRight = (BYTE)w->BaseBorderRight;
        w->BorderBottom = (BYTE)w->BaseBorderBottom;
    }

    w->LeftEdge = (WORD)wa_get_tag2(WA_Left, NDK_WA_DUMMY + 0x01U, nw ? (IPTR)nw->LeftEdge : 60, tags);
    w->TopEdge  = (WORD)wa_get_tag2(WA_Top,  NDK_WA_DUMMY + 0x02U, nw ? (IPTR)nw->TopEdge  : 40, tags);
    ULONG inner_w = (ULONG)wa_get_tag2(WA_InnerWidth, NDK_WA_DUMMY + 0x13U, 0, tags);
    ULONG inner_h = (ULONG)wa_get_tag2(WA_InnerHeight, NDK_WA_DUMMY + 0x14U, 0, tags);
    w->Width    = (WORD)(inner_w ? (inner_w + (ULONG)w->BorderLeft + (ULONG)w->BorderRight) : (ULONG)wa_get_tag2(WA_Width, NDK_WA_DUMMY + 0x03U, nw ? (IPTR)nw->Width : 360, tags));
    w->Height   = (WORD)(inner_h ? (inner_h + (ULONG)w->BorderTop + (ULONG)w->BorderBottom) : (ULONG)wa_get_tag2(WA_Height, NDK_WA_DUMMY + 0x04U, nw ? (IPTR)nw->Height : 220, tags));
    if (w->Width <= 0) w->Width = scr->Width;
    if (w->Height <= 0) {
        WORD dh = (WORD)(scr->Height - (WORD)(scr->BarHeight + 1));
        w->Height = (dh >= 120) ? dh : 120;
    }
    w->GZZWidth  = (WORD)(w->Width - w->BorderLeft - w->BorderRight);
    w->GZZHeight = (WORD)(w->Height - w->BorderTop - w->BorderBottom);
    w->MinWidth  = (WORD)wa_get_tag2(WA_MinWidth, NDK_WA_DUMMY + 0x0FU, (nw && nw->MinWidth) ? (IPTR)nw->MinWidth : 120, tags);
    w->MinHeight = (WORD)wa_get_tag2(WA_MinHeight, NDK_WA_DUMMY + 0x10U, (nw && nw->MinHeight) ? (IPTR)nw->MinHeight : 64, tags);
    w->MaxWidth  = (UWORD)wa_get_tag2(WA_MaxWidth, NDK_WA_DUMMY + 0x11U, (nw && nw->MaxWidth) ? (IPTR)nw->MaxWidth : (IPTR)scr->Width, tags);
    w->MaxHeight = (UWORD)wa_get_tag2(WA_MaxHeight, NDK_WA_DUMMY + 0x12U, (nw && nw->MaxHeight) ? (IPTR)nw->MaxHeight : (IPTR)scr->Height, tags);
    WORD *zoom = (WORD *)(uintptr_t)wa_get_tag2(WA_Zoom, NDK_WA_DUMMY + 0x1AU, 0, tags);
    if (zoom) {
        w->ZoomBox[0] = zoom[0]; w->ZoomBox[1] = zoom[1];
        w->ZoomBox[2] = zoom[2]; w->ZoomBox[3] = zoom[3];
        w->HasZoomBox = TRUE;
    }
    w->IDCMPFlags = (ULONG)wa_get_tag2(WA_IDCMP, NDK_WA_DUMMY + 0x07U, nw ? (IPTR)nw->IDCMPFlags : 0, tags);
#ifdef PFS3_FREESTANDING
    if (w->IDCMPFlags != 0) {
        w->UserPort = exec_create_port(NULL, 0);
    }
#endif
    const char *ttl = (const char *)(uintptr_t)wa_get_tag2(WA_Title, NDK_WA_DUMMY + 0x0BU, (IPTR)(uintptr_t)(nw ? nw->Title : ""), tags);
    if (ttl) {
        char *tc = (char *)wb_malloc(wb_strlen(ttl) + 1);
        wb_strcpy(tc, ttl); w->Title = tc;
    }
    w->ScreenTitle = (STRPTR)(uintptr_t)wa_get_tag2(WA_ScreenTitle, NDK_WA_DUMMY + 0x0CU, 0, tags);
    w->FirstGadget = (struct Gadget *)(uintptr_t)wa_get_tag2(WA_Gadgets, NDK_WA_DUMMY + 0x09U, (IPTR)(uintptr_t)(nw ? nw->FirstGadget : NULL), tags);
    w->UserData = (APTR)(uintptr_t)wa_get_tag2(WA_UserData, 0, 0, tags);
    w->VScrollInfo.VertBody = MAXBODY; w->HScrollInfo.HorizBody = MAXBODY;
    w->RPort = (struct RastPort *)wb_zalloc(sizeof(struct RastPort));
    InitRastPort(w->RPort);
    w->RPort->BitMap = scr->sc_BitMapPtr;
    {
        struct TextFont *wf = scr->sc_TextFont ? scr->sc_TextFont : g_default_font;
        if (wf) { SetFont(w->RPort, wf); w->IFont = wf; }
    }
    if (w->TopEdge < scr->BarHeight) w->TopEdge = scr->BarHeight;
    if (w->LeftEdge + w->Width > scr->Width) w->LeftEdge = (WORD)(scr->Width - w->Width);
    if (w->LeftEdge < 0) w->LeftEdge = 0;
    w->RPort->OriginX = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->LeftEdge + w->BorderLeft) : w->LeftEdge;
    w->RPort->OriginY = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->TopEdge  + w->BorderTop)  : w->TopEdge;
    if (w->Flags & WFLG_BACKDROP) {
        w->WLayer = CreateBehindLayer(scr->sc_LayerInfoPtr, scr->sc_BitMapPtr, w->LeftEdge, w->TopEdge,
                                      w->LeftEdge + w->Width - 1, w->TopEdge + w->Height - 1, LAYERSMART | LAYERBACKDROP, NULL);
        if (!scr->FirstWindow) scr->FirstWindow = w;
        else {
            struct Window *tail = scr->FirstWindow;
            while (tail->NextWindow) tail = tail->NextWindow;
            tail->NextWindow = w;
        }
    } else {
        w->WLayer = CreateUpfrontLayer(scr->sc_LayerInfoPtr, scr->sc_BitMapPtr, w->LeftEdge, w->TopEdge,
                                       w->LeftEdge + w->Width - 1, w->TopEdge + w->Height - 1, LAYERSMART, NULL);
        w->NextWindow = scr->FirstWindow;
        scr->FirstWindow = w;
    }
    w->RPort->Layer = w->WLayer;
    {
        APTR tb_t = (APTR)(uintptr_t)wa_get_tag2(WA_ToolbarTop, 0, 0, tags);
        APTR tb_b = (APTR)(uintptr_t)wa_get_tag2(WA_ToolbarBottom, 0, 0, tags);
        APTR tb_l = (APTR)(uintptr_t)wa_get_tag2(WA_ToolbarLeft, 0, 0, tags);
        APTR tb_r = (APTR)(uintptr_t)wa_get_tag2(WA_ToolbarRight, 0, 0, tags);
        if (tb_t) win_tb_attach(w, tb_t, TB_DOCK_TOP);
        if (tb_b) win_tb_attach(w, tb_b, TB_DOCK_BOTTOM);
        if (tb_l) win_tb_attach(w, tb_l, TB_DOCK_LEFT);
        if (tb_r) win_tb_attach(w, tb_r, TB_DOCK_RIGHT);
        win_chrome_recalc_borders(w);
        if (w->RPort) {
            w->RPort->OriginX = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->LeftEdge + w->BorderLeft) : w->LeftEdge;
            w->RPort->OriginY = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->TopEdge  + w->BorderTop)  : w->TopEdge;
        }
    }
    intuition_sync_auto_scroll(w);
    w->NeedsRedraw = TRUE;
    if (w->Flags & WFLG_ACTIVATE) set_active_win_internal(w, !(w->Flags & WFLG_BACKDROP));
    intuition_redraw_all();
    gfx_present();
    return w;
}

void StripIntuiMessages(struct MsgPort *mp, struct Window *win) {
#ifdef PFS3_FREESTANDING
    if (!mp) return;
    struct Node *n = mp->mp_MsgList.lh_Head;
    while (n && n->ln_Succ) {
        struct Node *nx = n->ln_Succ;
        struct IntuiMessage *im = (struct IntuiMessage *)n;
        if (!win || im->IDCMPWindow == win) {
            exec_remove(n);
            wb_free(im);
        }
        n = nx;
    }
#else
    (void)mp; (void)win;
#endif
}

void CloseWindow(struct Window *w) {
    if (!w || !w->WScreen) return;
    struct Screen *scr = w->WScreen;
    if (g_iconify_rm_cb && w->IsIconified) g_iconify_rm_cb(w);
    if (scr->FirstWindow == w) scr->FirstWindow = w->NextWindow;
    else {
        for (struct Window *p = scr->FirstWindow; p; p = p->NextWindow) {
            if (p->NextWindow == w) { p->NextWindow = w->NextWindow; break; }
        }
    }
    if (g_active_win == w) {
        g_active_win = NULL;
        struct Window *nw = find_next_visible_window(scr, w);
        if (nw) {
            nw->Flags |= WFLG_WINDOWACTIVE;
            g_active_win = nw;
            intuition_post_msg(nw, IDCMP_ACTIVEWINDOW, 0, g_cur_key_qual, NULL);
        }
    }
    while (w->FirstRequest != NULL) {
        EndRequest((struct Requester *)w->FirstRequest, w);
    }
    if (g_drag_win == w) { g_drag_win = NULL; g_drag_mode = DRAG_NONE; }
    if (g_str_sel_win == w) str_sel_clear();
    if (g_active_gad_win == w) { g_active_gad = NULL; g_active_gad_win = NULL; g_active_gad_req = NULL; }
    if (g_menu_win == w) { g_menu_open = FALSE; g_menu_win = NULL; g_open_menu_strip = NULL; g_sel_menu = -1; g_sel_item = -1; g_sel_sub = -1; }
    win_chrome_on_window_close(w);
#ifdef PFS3_FREESTANDING
    if (w->UserPort) {
        StripIntuiMessages(w->UserPort, w);
        exec_delete_port(w->UserPort);
        w->UserPort = NULL;
    }
#endif
    if (w->WLayer) DeleteLayer(0, w->WLayer);
    if (w->RPort) wb_free(w->RPort);
    if (w->Title) wb_free(w->Title);
    wb_free(w);
    sync_bases_now();
    intuition_redraw_all();
}

void ActivateWindow(struct Window *w) {
    if (!w) return;
    set_active_win_internal(w, TRUE);
}

void WindowToFront(struct Window *w) {
    if (!w || !w->WScreen) return;
    if (w->Flags & WFLG_BACKDROP) return;
    struct Screen *scr = w->WScreen;
    if (scr->FirstWindow != w) {
        for (struct Window *p = scr->FirstWindow; p; p = p->NextWindow) {
            if (p->NextWindow == w) { p->NextWindow = w->NextWindow; break; }
        }
        w->NextWindow = scr->FirstWindow;
        scr->FirstWindow = w;
    }
    if (w->WLayer) UpfrontLayer(0, w->WLayer);
    /* Re-float any AlwaysOnTop window (e.g. Task Manager) above normal windows */
    if (!w->AlwaysOnTop) {
        struct Window *prev = scr->FirstWindow;
        struct Window *cur = prev ? prev->NextWindow : NULL;
        while (cur) {
            struct Window *nxt = cur->NextWindow;
            if (cur->AlwaysOnTop && !cur->IsIconified) {
                prev->NextWindow = nxt;
                cur->NextWindow = scr->FirstWindow;
                scr->FirstWindow = cur;
                if (cur->WLayer) UpfrontLayer(0, cur->WLayer);
            } else {
                prev = cur;
            }
            cur = nxt;
        }
    }
}

void WindowToBack(struct Window *w) {
    if (!w || !w->WScreen || !w->NextWindow) return;
    struct Screen *scr = w->WScreen;
    if (scr->FirstWindow == w) scr->FirstWindow = w->NextWindow;
    else {
        for (struct Window *p = scr->FirstWindow; p; p = p->NextWindow) {
            if (p->NextWindow == w) { p->NextWindow = w->NextWindow; break; }
        }
    }
    struct Window *tail = scr->FirstWindow;
    while (tail->NextWindow) tail = tail->NextWindow;
    tail->NextWindow = w; w->NextWindow = NULL;
    if (w->WLayer) BehindLayer(0, w->WLayer);
    if (g_active_win == w) {
        w->Flags &= ~WFLG_WINDOWACTIVE;
        g_active_win = find_next_visible_window(scr, w);
        if (g_active_win) g_active_win->Flags |= WFLG_WINDOWACTIVE;
    }
}

void MoveWindow(struct Window *w, LONG dx, LONG dy) {
    if (!w || !w->WScreen) return;
    LONG nx = w->LeftEdge + dx, ny = w->TopEdge + dy;
    LONG miny = w->WScreen->BarHeight;
    if (ny < miny) ny = miny;
    if (ny > w->WScreen->Height - 24) ny = w->WScreen->Height - 24;
    if (nx < -w->Width + 60) nx = -w->Width + 60;
    if (nx > w->WScreen->Width - 40) nx = w->WScreen->Width - 40;
    if (w->WLayer) MoveLayer(0, w->WLayer, nx - w->LeftEdge, ny - w->TopEdge);
    w->LeftEdge = (WORD)nx; w->TopEdge = (WORD)ny;
    if (w->RPort) {
        w->RPort->OriginX = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->LeftEdge + w->BorderLeft) : w->LeftEdge;
        w->RPort->OriginY = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->TopEdge  + w->BorderTop)  : w->TopEdge;
    }
}

void SizeWindow(struct Window *w, LONG dx, LONG dy) {
    if (!w || !w->WScreen) return;
    LONG nw = w->Width + dx, nh = w->Height + dy;
    if (nw < w->MinWidth) nw = w->MinWidth;
    if (nh < w->MinHeight) nh = w->MinHeight;
    if (w->MaxWidth && nw > w->MaxWidth) nw = w->MaxWidth;
    if (w->MaxHeight && nh > w->MaxHeight) nh = w->MaxHeight;
    if (w->LeftEdge + nw > w->WScreen->Width) nw = w->WScreen->Width - w->LeftEdge;
    if (w->TopEdge + nh > w->WScreen->Height) nh = w->WScreen->Height - w->TopEdge;
    if (w->WLayer) SizeLayer(0, w->WLayer, nw - w->Width, nh - w->Height);
    w->Width = (WORD)nw; w->Height = (WORD)nh;
    w->GZZWidth = (WORD)(w->Width - w->BorderLeft - w->BorderRight);
    w->GZZHeight = (WORD)(w->Height - w->BorderTop - w->BorderBottom);
    if (w->RPort) {
        w->RPort->OriginX = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->LeftEdge + w->BorderLeft) : w->LeftEdge;
        w->RPort->OriginY = (w->Flags & WFLG_GIMMEZEROZERO) ? (WORD)(w->TopEdge  + w->BorderTop)  : w->TopEdge;
    }
    intuition_sync_auto_scroll(w);
}

void ChangeWindowBox(struct Window *w, LONG l, LONG t, LONG wi, LONG h) {
    if (!w) return;
    MoveWindow(w, l - w->LeftEdge, t - w->TopEdge);
    SizeWindow(w, wi - w->Width, h - w->Height);
}

void ZipWindow(struct Window *w) {
    if (!w || !w->WScreen) return;
    if (!w->HasZoomBox) {
        w->ZoomBox[0] = w->LeftEdge; w->ZoomBox[1] = w->TopEdge;
        w->ZoomBox[2] = w->Width; w->ZoomBox[3] = w->Height;
        w->HasZoomBox = TRUE;
        ChangeWindowBox(w, 8, w->WScreen->BarHeight + 2, w->WScreen->Width - 16, w->WScreen->Height - w->WScreen->BarHeight - 8);
        w->Flags |= WFLG_ZOOMED;
    } else {
        WORD ox = w->LeftEdge, oy = w->TopEdge, ow = w->Width, oh = w->Height;
        ChangeWindowBox(w, w->ZoomBox[0], w->ZoomBox[1], w->ZoomBox[2], w->ZoomBox[3]);
        w->ZoomBox[0] = ox; w->ZoomBox[1] = oy; w->ZoomBox[2] = ow; w->ZoomBox[3] = oh;
        w->Flags ^= WFLG_ZOOMED;
    }
    intuition_post_msg(w, IDCMP_NEWSIZE, 0, 0, NULL);
}

void IconifyWindow(struct Window *w) {
    if (!w || w->IsIconified) return;
    w->IsIconified = TRUE;
    w->Flags |= WFLG_ICONIFIED;
    w->Flags &= ~WFLG_WINDOWACTIVE;
    if (w->WLayer && w->WScreen) {
        w->WLayer->Flags |= LAYERHIDDEN;
        Layer_RebuildClipRects(w->WScreen->sc_LayerInfoPtr);
    }
    if (g_active_win == w) {
        g_active_win = find_next_visible_window(w->WScreen, w);
        if (g_active_win) g_active_win->Flags |= WFLG_WINDOWACTIVE;
    }
    if (g_iconify_add_cb) g_iconify_add_cb(w);
    if (w->OnIconify) w->OnIconify(w);
    intuition_redraw_all();
}

void UniconifyWindow(struct Window *w) {
    if (!w || !w->IsIconified) return;
    w->IsIconified = FALSE;
    w->Flags &= ~WFLG_ICONIFIED;
    if (w->WLayer && w->WScreen) {
        w->WLayer->Flags &= ~LAYERHIDDEN;
        UpfrontLayer(0, w->WLayer);
        Layer_RebuildClipRects(w->WScreen->sc_LayerInfoPtr);
    }
    if (g_iconify_rm_cb) g_iconify_rm_cb(w);
    ActivateWindow(w);
    intuition_redraw_all();
}

void SetWindowTitles(struct Window *w, STRPTR wt, STRPTR st) {
    if (!w) return;
    if (wt != (STRPTR)-1) {
        if (w->Title) { wb_free(w->Title); w->Title = NULL; }
        if (wt) {
            char *tc = (char *)wb_malloc(wb_strlen(wt) + 1);
            if (tc) { wb_strcpy(tc, wt); w->Title = tc; }
        }
        if (w->WScreen && !w->IsIconified) RefreshWindowFrame(w);
    }
    if (st != (STRPTR)-1) {
        w->ScreenTitle = st;
        if (w == g_active_win && w->WScreen) {
            struct Screen *scr = w->WScreen;
            BOOL ptr_in_bar = (g_my < (LONG)(scr->BarHeight ? scr->BarHeight : 20) + 4);
            if (ptr_in_bar) restore_pointer_under();
            draw_screen_bar(scr);
            if (ptr_in_bar) intuition_draw_pointer(g_busy);
            gfx_invalidate_rect(0, 0, scr->Width, scr->BarHeight ? scr->BarHeight : 20);
            gfx_present();
        }
    }
}
void RefreshWindowFrame(struct Window *w) {
    if (!w || !w->WScreen || w->IsIconified) return;
    if (w->OnRedraw) { intuition_redraw_window(w); return; }
    struct Screen *scr = w->WScreen;
    struct RastPort *rp = &scr->RastPort;
    LONG ix0 = w->LeftEdge + w->BorderLeft;
    LONG iy0 = w->TopEdge + (w->BorderTop ? w->BorderTop : 20);
    LONG ix1 = w->LeftEdge + w->Width - w->BorderRight;
    LONG iy1 = w->TopEdge + w->Height - w->BorderBottom;
    BOOL ptr_in_interior = (g_mx >= ix0 && g_mx + 24 <= ix1 && g_my >= iy0 && g_my + 24 <= iy1);
    BOOL ptr_on_frame = !ptr_in_interior &&
                        (g_mx + 24 > w->LeftEdge && g_mx < w->LeftEdge + w->Width &&
                         g_my + 24 > w->TopEdge && g_my < w->TopEdge + w->Height);
    if (ptr_on_frame) restore_pointer_under();
    struct Region *saved_clip = w->WLayer ? w->WLayer->ClipRegion : NULL;
    if (w->WLayer) w->WLayer->ClipRegion = NULL;
    rp->Layer = w->WLayer; rp->OriginX = 0; rp->OriginY = 0; rp->HasClip = FALSE;
    SetFont(rp, scr->sc_TextFont ? scr->sc_TextFont : g_default_font);
    draw_window_frame_only(w, rp);
    if (w->WLayer) w->WLayer->ClipRegion = saved_clip;
    rp->Layer = NULL;
    gfx_invalidate_rect(w->LeftEdge, w->TopEdge, w->Width, w->Height);
    if (ptr_on_frame) intuition_draw_pointer(g_busy);
    gfx_present();
}
static void req_gadget_rect(const struct Window *win, const struct Requester *req,
                            const struct Gadget *g, LONG *ox, LONG *oy, LONG *ow, LONG *oh) {
    LONG rx = win->LeftEdge + req->LeftEdge;
    LONG ry = win->TopEdge + req->TopEdge;
    LONG gx = (g->Flags & NDK_GFLG_RELRIGHT)  ? (rx + req->Width  + g->LeftEdge) : (rx + g->LeftEdge);
    LONG gy = (g->Flags & NDK_GFLG_RELBOTTOM) ? (ry + req->Height + g->TopEdge)  : (ry + g->TopEdge);
    LONG gw = (g->Flags & NDK_GFLG_RELWIDTH)  ? (req->Width  + g->Width)  : g->Width;
    LONG gh = (g->Flags & NDK_GFLG_RELHEIGHT) ? (req->Height + g->Height) : g->Height;
    *ox = gx; *oy = gy; *ow = gw; *oh = gh;
}

static void draw_req_gadget(struct Window *win, struct Requester *req,
                            struct RastPort *rp, struct Gadget *g) {
    if (!g || (g->GadgetType & GTYP_SYSGADGET)) return;
    LONG gx = 0, gy = 0, gw = 0, gh = 0;
    req_gadget_rect(win, req, g, &gx, &gy, &gw, &gh);
    if (gw <= 0 || gh <= 0) return;
    BOOL sel = (g->Flags & GFLG_SELECTED) != 0;
    ULONG shine = gfx_pen_to_argb(rp, 2), shadow = gfx_pen_to_argb(rp, 1);
    ULONG grey  = gfx_pen_to_argb(rp, 0), blue   = gfx_pen_to_argb(rp, 3);
    if ((g->GadgetType & 7U) == GTYP_STRGADGET) {
        gfx_fill_rect_argb(rp, gx, gy, gw, gh, 0xFFFFFFFFU);
        gfx_draw_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow);
        struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
        const char *s = (si && si->Buffer) ? si->Buffer : "";
        LONG ty = gy + (gh + rp->TxHeight) / 2 - 2;
        struct Rectangle old_clip = rp->ClipBounds;
        UBYTE old_hc = rp->HasClip;
        rp->HasClip = TRUE;
        rp->ClipBounds.MinX = (WORD)(gx + 3); rp->ClipBounds.MinY = (WORD)(gy + 2);
        rp->ClipBounds.MaxX = (WORD)(gx + gw - 4); rp->ClipBounds.MaxY = (WORD)(gy + gh - 3);
        gfx_draw_text_argb(rp, gx + 5, ty, s, -1, shadow, 0, FALSE);
        rp->HasClip = old_hc; rp->ClipBounds = old_clip;
    } else if ((g->Flags & GFLG_GADGIMAGE) && g->GadgetRender) {
        struct Image *img = (struct Image *)g->GadgetRender;
        if (sel && (g->Flags & GFLG_GADGHIMAGE) && g->SelectRender) img = (struct Image *)g->SelectRender;
        DrawImage(rp, img, gx, gy);
        if (sel && !(g->Flags & GFLG_GADGHIMAGE) && (g->Flags & GFLG_GADGHIGHBITS) != GFLG_GADGHNONE) {
            gfx_draw_bevel(rp, gx, gy, gw, gh, TRUE, shine, shadow);
        }
    } else if (!(g->Flags & GFLG_GADGIMAGE) && g->GadgetRender) {
        struct Border *b = (struct Border *)g->GadgetRender;
        if (sel && (g->Flags & GFLG_GADGHIMAGE) && g->SelectRender) b = (struct Border *)g->SelectRender;
        gfx_fill_rect_argb(rp, gx, gy, gw, gh, sel ? blue : grey);
        DrawBorder(rp, b, gx, gy);
    } else {
        gfx_fill_rect_argb(rp, gx, gy, gw, gh, sel ? blue : grey);
        gfx_draw_bevel(rp, gx, gy, gw, gh, sel, shine, shadow);
    }
    if (g->GadgetText) PrintIText(rp, g->GadgetText, gx, gy);
}

static void draw_requester(struct Window *win, struct Requester *req) {
    if (!win || !req || !win->WScreen || win->IsIconified) return;
    struct Screen *scr = win->WScreen;
    struct RastPort *rp = &scr->RastPort;
    LONG rx = win->LeftEdge + req->LeftEdge;
    LONG ry = win->TopEdge + req->TopEdge;
    LONG rw = req->Width, rh = req->Height;
    if (rw <= 0 || rh <= 0) return;
    BOOL ptr_ovl = (g_mx + 24 > rx && g_mx < rx + rw && g_my + 24 > ry && g_my < ry + rh);
    if (ptr_ovl) restore_pointer_under();
    rp->Layer = req->ReqLayer;
    rp->OriginX = 0; rp->OriginY = 0; rp->HasClip = FALSE;
    SetFont(rp, win->IFont ? win->IFont : (scr->sc_TextFont ? scr->sc_TextFont : g_default_font));
    if (!(req->Flags & NOREQBACKFILL)) {
        gfx_fill_rect_argb(rp, rx, ry, rw, rh, gfx_pen_to_argb(rp, req->BackFill));
    }
    if ((req->Flags & PREDRAWN) && req->ImageBMap) {
        BltBitMapRastPort(req->ImageBMap, 0, 0, rp, rx, ry, rw, rh, 0xC0U);
    } else if ((req->Flags & USEREQIMAGE) && req->ReqImage) {
        DrawImage(rp, req->ReqImage, rx, ry);
    }
    if (req->ReqBorder) DrawBorder(rp, req->ReqBorder, rx, ry);
    if (req->ReqText)   PrintIText(rp, req->ReqText, rx, ry);
    for (struct Gadget *g = req->ReqGadget; g; g = g->NextGadget) {
        draw_req_gadget(win, req, rp, g);
    }
    rp->HasClip = FALSE;
    rp->Layer = NULL;
    gfx_invalidate_rect(rx, ry, rw, rh);
    if (ptr_ovl) intuition_draw_pointer(g_busy);
    gfx_present();
}

BOOL Request(struct Requester *req, struct Window *win) {
    if (!req || !win || !win->WScreen || req->Width <= 0 || req->Height <= 0) return FALSE;
    struct Screen *scr = win->WScreen;
    LONG rw = req->Width, rh = req->Height;
    if (req->Flags & POINTREL) {
        req->LeftEdge = (WORD)(g_mx - win->LeftEdge + req->RelLeft);
        req->TopEdge  = (WORD)(g_my - win->TopEdge + req->RelTop);
    }
    LONG rx = win->LeftEdge + req->LeftEdge;
    LONG ry = win->TopEdge + req->TopEdge;
    LONG miny = scr->BarHeight ? scr->BarHeight : 20;
    if (rx + rw > scr->Width)  rx = scr->Width - rw;
    if (ry + rh > scr->Height) ry = scr->Height - rh;
    if (rx < 0) rx = 0;
    if (ry < miny) ry = miny;
    req->LeftEdge = (WORD)(rx - win->LeftEdge);
    req->TopEdge  = (WORD)(ry - win->TopEdge);

    /* Save underlying pixels so EndRequest() cleanly restores native 68k windows */
    BOOL ptr_ovl = (g_mx + 24 > rx && g_mx < rx + rw && g_my + 24 > ry && g_my < ry + rh);
    if (ptr_ovl) restore_pointer_under();
    if (scr->sc_BitMapPtr && scr->sc_BitMapPtr->bm_ARGB) {
        for (int i = 0; i < MAX_ACTIVE_REQS; i++) {
            if (!g_req_saves[i].req) {
                ULONG *buf = (ULONG *)wb_malloc((size_t)(rw * rh) * 4U);
                if (buf) {
                    ULONG stride = scr->sc_BitMapPtr->bm_Stride;
                    for (LONG yy = 0; yy < rh; yy++) {
                        LONG sy = ry + yy;
                        if (sy >= 0 && sy < (LONG)scr->sc_BitMapPtr->bm_Height) {
                            wb_memcpy(buf + (ULONG)(yy * rw),
                                      scr->sc_BitMapPtr->bm_ARGB + (ULONG)sy * stride + (ULONG)rx,
                                      (size_t)rw * 4U);
                        }
                    }
                    g_req_saves[i].req = req;
                    g_req_saves[i].win = win;
                    g_req_saves[i].x = rx; g_req_saves[i].y = ry;
                    g_req_saves[i].w = rw; g_req_saves[i].h = rh;
                    g_req_saves[i].saved_px = buf;
                }
                break;
            }
        }
    }
    if (ptr_ovl) intuition_draw_pointer(g_busy);

    req->OlderRequest = (struct Requester *)win->FirstRequest;
    win->FirstRequest = req;
    win->ReqCount++;
    req->RWindow = win;
    req->ReqLayer = CreateUpfrontLayer(scr->sc_LayerInfoPtr, scr->sc_BitMapPtr,
                                       rx, ry, rx + rw - 1, ry + rh - 1, LAYERSMART, NULL);
    if (req->ReqLayer && req->ReqLayer->rp) {
        req->ReqLayer->rp->OriginX = (WORD)rx;
        req->ReqLayer->rp->OriginY = (WORD)ry;
        SetFont(req->ReqLayer->rp, win->IFont ? win->IFont : (scr->sc_TextFont ? scr->sc_TextFont : g_default_font));
    }
    draw_requester(win, req);
    intuition_post_msg(win, IDCMP_REQSET, 0, g_cur_key_qual, req);
    return TRUE;
}

void EndRequest(struct Requester *req, struct Window *win) {
    if (!req || !win) return;
    /* Unlink from window's FirstRequest chain */
    if (win->FirstRequest == req) {
        win->FirstRequest = req->OlderRequest;
        if (win->ReqCount > 0) win->ReqCount--;
    } else {
        for (struct Requester *p = (struct Requester *)win->FirstRequest; p; p = p->OlderRequest) {
            if (p->OlderRequest == req) {
                p->OlderRequest = req->OlderRequest;
                if (win->ReqCount > 0) win->ReqCount--;
                break;
            }
        }
    }
    req->OlderRequest = NULL;
    if (g_active_gad_req == req) {
        g_active_gad = NULL;
        g_active_gad_win = NULL;
        g_active_gad_req = NULL;
    }
    if (req->ReqLayer) {
        DeleteLayer(0, req->ReqLayer);
        req->ReqLayer = NULL;
    }
    struct Screen *scr = win->WScreen;
    for (int i = 0; i < MAX_ACTIVE_REQS; i++) {
        if (g_req_saves[i].req == req && g_req_saves[i].win == win) {
            LONG rx = g_req_saves[i].x, ry = g_req_saves[i].y;
            LONG rw = g_req_saves[i].w, rh = g_req_saves[i].h;
            ULONG *buf = g_req_saves[i].saved_px;
            g_req_saves[i].req = NULL;
            g_req_saves[i].win = NULL;
            g_req_saves[i].saved_px = NULL;
            if (buf && scr && scr->sc_BitMapPtr && scr->sc_BitMapPtr->bm_ARGB) {
                BOOL ptr_ovl = (g_mx + 24 > rx && g_mx < rx + rw && g_my + 24 > ry && g_my < ry + rh);
                if (ptr_ovl) restore_pointer_under();
                ULONG stride = scr->sc_BitMapPtr->bm_Stride;
                for (LONG yy = 0; yy < rh; yy++) {
                    LONG dy = ry + yy;
                    if (dy >= 0 && dy < (LONG)scr->sc_BitMapPtr->bm_Height) {
                        wb_memcpy(scr->sc_BitMapPtr->bm_ARGB + (ULONG)dy * stride + (ULONG)rx,
                                  buf + (ULONG)(yy * rw),
                                  (size_t)rw * 4U);
                    }
                }
                gfx_invalidate_rect(rx, ry, rw, rh);
                if (ptr_ovl) intuition_draw_pointer(g_busy);
                gfx_present();
            }
            if (buf) wb_free(buf);
            break;
        }
    }
    intuition_post_msg(win, IDCMP_REQCLEAR, 0, g_cur_key_qual, req);
    if (win->OnRedraw) intuition_redraw_window(win);
}

void RefreshGList(struct Gadget *g, struct Window *w, APTR r, LONG n) {
    if (!w || !w->WScreen || w->IsIconified) return;
    if (r != NULL) {
        draw_requester(w, (struct Requester *)r);
        return;
    }
    if (w->OnRedraw) { intuition_redraw_window(w); return; }
    struct Screen *scr = w->WScreen;
    struct RastPort *rp = &scr->RastPort;
    LONG ix0 = w->LeftEdge + w->BorderLeft;
    LONG iy0 = w->TopEdge + (w->BorderTop ? w->BorderTop : 20);
    LONG ix1 = w->LeftEdge + w->Width - w->BorderRight;
    LONG iy1 = w->TopEdge + w->Height - w->BorderBottom;
    BOOL ptr_in_interior = (g_mx >= ix0 && g_mx + 24 <= ix1 && g_my >= iy0 && g_my + 24 <= iy1);
    BOOL ptr_ovl = !ptr_in_interior &&
                   (g_mx + 24 > w->LeftEdge && g_mx < w->LeftEdge + w->Width &&
                    g_my + 24 > w->TopEdge && g_my < w->TopEdge + w->Height);
    if (ptr_ovl) restore_pointer_under();
    rp->Layer = w->WLayer; rp->OriginX = 0; rp->OriginY = 0; rp->HasClip = TRUE;
    rp->ClipBounds.MinX = (WORD)(w->LeftEdge + 1);
    rp->ClipBounds.MinY = (WORD)(w->TopEdge + 1);
    rp->ClipBounds.MaxX = (WORD)(w->LeftEdge + w->Width - 2);
    rp->ClipBounds.MaxY = (WORD)(w->TopEdge + w->Height - 2);
    SetFont(rp, scr->sc_TextFont ? scr->sc_TextFont : g_default_font);
    LONG drawn = 0;
    for (struct Gadget *cg = g ? g : w->FirstGadget; cg && (n < 0 || drawn < n); cg = cg->NextGadget, drawn++) {
        draw_single_gadget(w, rp, cg);
    }
    rp->HasClip = FALSE;
    rp->Layer = NULL;
    gfx_invalidate_rect(w->LeftEdge, w->TopEdge, w->Width, w->Height);
    if (ptr_ovl) intuition_draw_pointer(g_busy);
    gfx_present();
}
void BeginRefresh(struct Window *w) { if (w && w->WLayer) BeginUpdate(w->WLayer); }
void EndRefresh(struct Window *w, BOOL c) { if (w && w->WLayer) EndUpdate(w->WLayer, c); }

BOOL SetMenuStrip(struct Window *w, struct Menu *m) {
    if (!w) return FALSE;
    w->MenuStrip = m;
    if (w->WinMenuEnabled) {
        win_chrome_recalc_borders(w);
        intuition_redraw_window(w);
    }
    return TRUE;
}
void ClearMenuStrip(struct Window *w) {
    if (!w) return;
    w->MenuStrip = NULL;
    if (g_menu_win == w) { g_menu_open = FALSE; g_menu_win = NULL; g_open_menu_strip = NULL; g_sel_menu = -1; g_sel_item = -1; g_sel_sub = -1; }
    if (w->WinMenuEnabled) {
        win_chrome_recalc_borders(w);
        intuition_redraw_window(w);
    }
}
BOOL SetWindowMenuMode(struct Window *w, BOOL attachToWindow) {
    if (!w) return FALSE;
    if (!attachToWindow && g_menu_win == w) {
        g_menu_open = FALSE; g_menu_win = NULL; g_open_menu_strip = NULL;
        g_sel_menu = -1; g_sel_item = -1; g_sel_sub = -1;
    }
    w->WinMenuEnabled = attachToWindow ? TRUE : FALSE;
    if (attachToWindow) w->Flags |= WFLG_WINDOWMENU;
    else w->Flags &= ~WFLG_WINDOWMENU;
    win_chrome_recalc_borders(w);
    intuition_redraw_window(w);
    return TRUE;
}
BOOL intuition_is_win_menu_open(struct Window *w, int *out_sel_menu) {
    if (!g_menu_open || !w || g_menu_win != w) return FALSE;
    if (out_sel_menu) *out_sel_menu = g_sel_menu;
    return TRUE;
}
void intuition_open_win_menu(struct Window *w, int menu_idx) {
    if (!w || !w->MenuStrip || !w->WinMenuEnabled) return;
    if (menu_idx < 0) {
        if (g_menu_win == w) {
            g_menu_open = FALSE; g_menu_win = NULL; g_open_menu_strip = NULL;
            g_sel_menu = -1; g_sel_item = -1; g_sel_sub = -1;
            intuition_redraw_all();
        }
        return;
    }
    if (g_active_win != w) set_active_win_internal(w, TRUE);
    g_menu_open = TRUE;
    g_menu_win = w;
    g_open_menu_strip = w->MenuStrip;
    g_sel_menu = menu_idx;
    g_sel_item = -1;
    g_sel_sub = -1;
    intuition_redraw_all();
}
struct MenuItem *ItemAddress(struct Menu *strip, ULONG mn) {
    if (!strip || mn == MENUNULL) return NULL;
    int m = (int)MENUNUM(mn), it = (int)ITEMNUM(mn), sb = (int)SUBNUM(mn);
    struct Menu *cm = strip;
    for (int i = 0; i < m && cm; i++) cm = cm->NextMenu;
    if (!cm) return NULL;
    if (it == NOITEM) return NULL;
    struct MenuItem *ci = cm->FirstItem;
    for (int i = 0; i < it && ci; i++) ci = ci->NextItem;
    if (!ci || sb == NOSUB) return ci;
    struct MenuItem *cs = ci->SubItem;
    for (int i = 0; i < sb && cs; i++) cs = cs->NextItem;
    return cs;
}
void OnMenu(struct Window *w, ULONG mn) {
    if (!w || !w->MenuStrip || mn == MENUNULL) return;
    if (ITEMNUM(mn) == NOITEM) {
        struct Menu *cm = w->MenuStrip;
        for (int i = 0; i < (int)MENUNUM(mn) && cm; i++) cm = cm->NextMenu;
        if (cm) cm->Flags |= MENUENABLED;
        return;
    }
    struct MenuItem *it = ItemAddress(w->MenuStrip, mn);
    if (it) it->Flags |= ITEMENABLED;
}
void OffMenu(struct Window *w, ULONG mn) {
    if (!w || !w->MenuStrip || mn == MENUNULL) return;
    if (ITEMNUM(mn) == NOITEM) {
        struct Menu *cm = w->MenuStrip;
        for (int i = 0; i < (int)MENUNUM(mn) && cm; i++) cm = cm->NextMenu;
        if (cm) cm->Flags &= ~MENUENABLED;
        return;
    }
    struct MenuItem *it = ItemAddress(w->MenuStrip, mn);
    if (it) it->Flags &= ~ITEMENABLED;
}

/* ==================== Messages & Modal Requesters ==================== */
void intuition_post_msg(struct Window *win, ULONG cls, UWORD code, UWORD qual, APTR iaddr) {
    if (!win) return;
    struct IntuiMessage msg;
    wb_memset(&msg, 0, sizeof(msg));
    msg.Class = cls; msg.Code = code; msg.Qualifier = qual; msg.IAddress = iaddr;
    msg.MouseX = (WORD)(g_mx - win->LeftEdge);
    msg.MouseY = (WORD)(g_my - win->TopEdge);
    msg.IDCMPWindow = win;
    msg.Seconds = wb_unix_time();
    msg.Micros = (wb_millis() % 1000U) * 1000U;
    if (win->OnEvent) {
        win->OnEvent(win, &msg);
    }
#ifdef PFS3_FREESTANDING
    else if (win->UserPort && (win->IDCMPFlags & cls)) {
        struct IntuiMessage *qm = (struct IntuiMessage *)wb_zalloc(sizeof(struct IntuiMessage));
        if (qm) {
            *qm = msg;
            qm->ExecMessage.mn_Node.ln_Type = NT_MESSAGE;
            qm->ExecMessage.mn_Length = (UWORD)sizeof(struct IntuiMessage);
            exec_put_msg(win->UserPort, &qm->ExecMessage);
        }
    }
#endif
}
struct IntuiMessage *intuition_get_imsg(struct MsgPort *mp) {
#ifdef PFS3_FREESTANDING
    if (!mp) return NULL;
    return (struct IntuiMessage *)exec_get_msg(mp);
#else
    (void)mp; return NULL;
#endif
}
void intuition_reply_imsg(struct IntuiMessage *msg) {
    if (msg) wb_free(msg);
}

typedef struct req_state { BOOL done; LONG result; const char *body; char btns[4][24]; int nbtns; } req_state_t;
static void req_draw(struct Window *w, struct RastPort *rp) {
    req_state_t *rs = (req_state_t *)w->UserData;
    if (!rs) return;
    LONG y = 18;
    const char *p = rs->body ? rs->body : "";
    while (*p) {
        const char *nl = wb_strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)wb_strlen(p);
        gfx_draw_text_argb(rp, 12, y, p, len, 0xFF000000U, 0, FALSE);
        y += rp->TxHeight + 5;
        if (!nl) break;
        p = nl + 1;
    }
}
static void req_ev(struct Window *w, struct IntuiMessage *m) {
    req_state_t *rs = (req_state_t *)w->UserData;
    if (!rs) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { rs->result = 0; rs->done = TRUE; }
    else if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (g) { rs->result = (LONG)g->GadgetID; rs->done = TRUE; }
    } else if (m->Class == IDCMP_VANILLAKEY) {
        if (m->Code == '\n' || m->Code == '\r') { rs->result = (rs->nbtns > 0) ? 1 : 0; rs->done = TRUE; }
        else if (m->Code == 0x1B) { rs->result = 0; rs->done = TRUE; }
    }
}
static void req_close(struct Window *w) { req_state_t *rs = (req_state_t *)w->UserData; if (rs) { rs->result = 0; rs->done = TRUE; } }

void intuition_run_modal_window(struct Window *win) {
    struct Window *prev_act = g_active_win;
    ActivateWindow(win);
    intuition_redraw_all();
    while (win->WScreen) {
        BOOL alive = FALSE;
        for (struct Window *c = win->WScreen->FirstWindow; c; c = c->NextWindow) if (c == win) { alive = TRUE; break; }
        if (!alive) break;
        intuition_poll_input();
        intuition_process_tick();
    }
    if (prev_act && g_wb_screen) {
        for (struct Window *c = g_wb_screen->FirstWindow; c; c = c->NextWindow) {
            if (c == prev_act) { ActivateWindow(prev_act); break; }
        }
    }
    intuition_redraw_all();
}

static void format_easy_body(char *out, size_t cap, const char *fmt, const APTR args) {
    if (!fmt) { out[0] = 0; return; }
    if (!args) { wb_strncpy(out, fmt, cap - 1); out[cap - 1] = 0; return; }
    const ULONG *ap = (const ULONG *)args;
    size_t o = 0;
    for (const char *p = fmt; *p && o + 1 < cap; p++) {
        if (*p == '%' && p[1]) {
            p++;
            BOOL is_long = FALSE;
            if (*p == 'l' && p[1]) { is_long = TRUE; p++; }
            if (*p == '%') { out[o++] = '%'; }
            else if (*p == 's') {
                const char *s = (const char *)(uintptr_t)(*ap++);
                if (!s) s = "(null)";
                while (*s && o + 1 < cap) out[o++] = *s++;
            } else if (*p == 'd' || *p == 'i') {
                LONG v = is_long ? (LONG)(*ap++) : (LONG)(*ap++);
                char tmp[24]; wb_snprintf(tmp, sizeof(tmp), "%ld", (long)v);
                for (int k = 0; tmp[k] && o + 1 < cap; k++) out[o++] = tmp[k];
            } else if (*p == 'u') {
                ULONG v = *ap++;
                char tmp[24]; wb_snprintf(tmp, sizeof(tmp), "%lu", (unsigned long)v);
                for (int k = 0; tmp[k] && o + 1 < cap; k++) out[o++] = tmp[k];
            } else if (*p == 'x' || *p == 'X') {
                ULONG v = *ap++;
                char tmp[24]; wb_snprintf(tmp, sizeof(tmp), (*p == 'X') ? "%lX" : "%lx", (unsigned long)v);
                for (int k = 0; tmp[k] && o + 1 < cap; k++) out[o++] = tmp[k];
            } else if (*p == 'c') {
                out[o++] = (char)(*ap++ & 0xFFU);
            } else {
                out[o++] = '%';
                if (o + 1 < cap) out[o++] = *p;
            }
        } else {
            out[o++] = *p;
        }
    }
    out[o] = 0;
}

void intuition_free_easy_req(struct Window *win);

LONG EasyRequestArgs(struct Window *parent, const struct EasyStruct *es, ULONG *idcmpPtr, const APTR args) {
    struct Window *rw = BuildEasyRequestArgs(parent, es, idcmpPtr ? *idcmpPtr : 0U, args);
    if (!rw) return 0;
    LONG res = -2;
    while (res == -2) res = SysReqHandler(rw, idcmpPtr, TRUE);
    intuition_free_easy_req(rw);
    return (res < 0) ? 0 : res;
}

BOOL AutoRequest(struct Window *win, struct IntuiText *body, struct IntuiText *pos, struct IntuiText *neg, ULONG pf, ULONG nf, UWORD w, UWORD h) {
    (void)pf; (void)nf; (void)w; (void)h;
    char btext[384] = "";
    size_t bo = 0;
    for (struct IntuiText *it = body; it; it = it->NextText) {
        if (it->IText) {
            if (bo > 0 && bo + 1 < sizeof(btext)) btext[bo++] = '\n';
            size_t l = wb_strlen(it->IText);
            if (bo + l >= sizeof(btext)) l = sizeof(btext) - 1 - bo;
            wb_memcpy(btext + bo, it->IText, l);
            bo += l;
            btext[bo] = 0;
        }
    }
    char gf[64];
    wb_snprintf(gf, sizeof(gf), "%s|%s", (pos && pos->IText) ? pos->IText : "OK", (neg && neg->IText) ? neg->IText : "Cancel");
    struct EasyStruct es = { sizeof(struct EasyStruct), 0, "System Request", btext, gf };
    return EasyRequestArgs(win, &es, NULL, NULL) == 1;
}

/* ==================== Input Hit-Testing & Event Dispatch ==================== */
static void update_menu_hover(struct Screen *scr, LONG mx, LONG my) {
    if (!g_menu_open || !g_open_menu_strip) return;
    struct RastPort *rp = &scr->RastPort;
    int old_m = g_sel_menu, old_i = g_sel_item, old_s = g_sel_sub;

    LONG bar_y0 = 0;
    LONG bh = scr->BarHeight ? scr->BarHeight : 20;
    LONG dx = 0, dd_top = bh;

    if (g_menu_popup) {
        LONG pw = 128, ph = 24;
        mm_calc_popup_hdr(rp, g_open_menu_strip, &pw, &ph);
        LONG px = g_menu_pop_x;
        LONG py = g_menu_pop_y;
        if (px + pw > scr->Width - 4) px = scr->Width - pw - 4;
        if (py + ph > scr->Height - 4) py = scr->Height - ph - 4;
        if (px < 2) px = 2;
        if (py < bh) py = bh;
        if (mx >= px && mx < px + pw && my >= py && my < py + ph) {
            int idx = (int)((my - (py + 2)) / 19);
            int mi = 0;
            for (struct Menu *m = g_open_menu_strip; m; m = m->NextMenu, mi++) {
                if (mi == idx) {
                    if (g_sel_menu != mi) { g_sel_item = -1; g_sel_sub = -1; }
                    g_sel_menu = (m->Flags & MENUENABLED) ? mi : -1;
                    break;
                }
            }
            if (old_m != g_sel_menu || old_i != g_sel_item || old_s != g_sel_sub) intuition_redraw_all();
            return;
        }
        dx = px + pw - 2;
        dd_top = py + 2 + (g_sel_menu > 0 ? g_sel_menu * 19 : 0);
    } else {
        if (g_menu_win) {
            LONG mrx = 0, mry = 0, mrw = 0, mrh = 0;
            if (win_chrome_get_rect(g_menu_win, TB_DOCK_MENUBAR, &mrx, &mry, &mrw, &mrh)) {
                bar_y0 = g_menu_win->TopEdge + mry;
                bh = bar_y0 + mrh;
            }
        }
        if (my >= bar_y0 && my < bh) {
            int mi = 0;
            for (struct Menu *m = g_open_menu_strip; m; m = m->NextMenu, mi++) {
                if (mx >= m->LeftEdge && mx < m->LeftEdge + m->Width) {
                    g_sel_menu = (m->Flags & MENUENABLED) ? mi : -1;
                    g_sel_item = -1; g_sel_sub = -1;
                    break;
                }
            }
            if (old_m != g_sel_menu || old_i != g_sel_item || old_s != g_sel_sub) intuition_redraw_all();
            return;
        }
        dd_top = bh;
    }

    if (g_sel_menu >= 0) {
        struct Menu *m = g_open_menu_strip;
        for (int i = 0; i < g_sel_menu && m; i++) m = m->NextMenu;
        if (m && (m->Flags & MENUENABLED)) {
            LONG maxw = 140, totalh = 4;
            for (struct MenuItem *it = m->FirstItem; it; it = it->NextItem) {
                if (it->mi_Label == NM_BARLABEL) { totalh += 7; continue; }
                if (it->mi_Label) {
                    WORD tw = TextLength(rp, it->mi_Label, (ULONG)wb_strlen(it->mi_Label));
                    if (tw + 62 > maxw) maxw = tw + 62;
                }
                totalh += 18;
            }
            if (!g_menu_popup) {
                dx = m->LeftEdge;
            } else {
                LONG pw = 128, ph = 24;
                mm_calc_popup_hdr(rp, g_open_menu_strip, &pw, &ph);
                if (dx + maxw > scr->Width - 2) {
                    LONG px = g_menu_pop_x;
                    if (px + pw > scr->Width - 4) px = scr->Width - pw - 4;
                    if (px < 2) px = 2;
                    dx = px - maxw + 2;
                }
            }
            if (dx + maxw > scr->Width - 2) dx = scr->Width - maxw - 2;
            if (dx < 2) dx = 2;
            if (dd_top + totalh > scr->Height - 2) dd_top = scr->Height - totalh - 2;
            if (dd_top < 20) dd_top = 20;
            LONG y = dd_top + 2;
            int ii = 0, hit_item = -1, hit_sub = -1;
            for (struct MenuItem *it = m->FirstItem; it; it = it->NextItem, ii++) {
                LONG h = (it->mi_Label == NM_BARLABEL) ? 7 : 18;
                if (it->SubItem && ii == g_sel_item && (it->Flags & ITEMENABLED)) {
                    LONG smw = calc_submenu_width(rp, it->SubItem);
                    LONG smx = dx + maxw - 2, smy = y;
                    if (smx + smw > scr->Width) smx = dx - smw + 2;
                    if (mx >= smx && mx < smx + smw && my >= smy + 2) {
                        LONG sy = smy + 2;
                        int sidx = 0;
                        for (struct MenuItem *si = it->SubItem; si; si = si->NextItem, sidx++) {
                            LONG sh = (si->mi_Label == NM_BARLABEL) ? 7 : 18;
                            if (my >= sy && my < sy + sh && si->mi_Label != NM_BARLABEL) {
                                hit_item = ii; hit_sub = sidx;
                                break;
                            }
                            sy += sh;
                        }
                        if (hit_sub >= 0) break;
                    }
                }
                if (mx >= dx && mx < dx + maxw && my >= y && my < y + h && it->mi_Label != NM_BARLABEL) {
                    hit_item = ii; hit_sub = -1; break;
                }
                y += h;
            }
            g_sel_item = hit_item; g_sel_sub = hit_sub;
        }
    }
    if (old_m != g_sel_menu || old_i != g_sel_item || old_s != g_sel_sub) {
        intuition_redraw_all();
    }
}

static void finish_menu_pick(void) {
    UWORD code = MENUNULL;
    struct Menu *picked_strip = g_open_menu_strip;
    struct Window *target_win = g_menu_win ? g_menu_win : g_active_win;
    if (g_sel_menu >= 0 && g_sel_item >= 0) {
        struct Menu *cm = picked_strip;
        for (int i = 0; i < g_sel_menu && cm; i++) cm = cm->NextMenu;
        if (cm && (cm->Flags & MENUENABLED)) {
            code = FULLMENUNUM(g_sel_menu, g_sel_item, g_sel_sub >= 0 ? g_sel_sub : NOSUB);
            struct MenuItem *it = ItemAddress(picked_strip, code);
            if (!it || !(it->Flags & ITEMENABLED) || it->mi_Label == NM_BARLABEL) {
                code = MENUNULL;
            } else {
                g_last_sel_menu = g_sel_menu;
                if (it->Flags & CHECKIT) {
                    if (it->Flags & MENUTOGGLE) {
                        it->Flags ^= CHECKED;
                    } else if (it->MutualExclude) {
                        struct MenuItem *list = (g_sel_sub >= 0) ? ItemAddress(picked_strip, FULLMENUNUM(g_sel_menu, g_sel_item, NOSUB))->SubItem : cm->FirstItem;
                        int idx = 0;
                        for (struct MenuItem *o = list; o; o = o->NextItem, idx++) {
                            if (it->MutualExclude & (1UL << idx)) o->Flags &= ~CHECKED;
                        }
                        it->Flags |= CHECKED;
                    }
                }
            }
        }
    }
    g_menu_open = FALSE; g_menu_popup = FALSE; g_menu_win = NULL; g_sel_menu = -1; g_sel_item = -1; g_sel_sub = -1;
    intuition_redraw_all();
    if (code != MENUNULL) {
        if (target_win && target_win->MenuStrip == picked_strip) {
            intuition_post_msg(target_win, IDCMP_MENUPICK, code, g_cur_key_qual, NULL);
        } else if (g_default_menu_cb) {
            g_default_menu_cb(code);
        }
    }
}

static void update_slider_val(struct Window *win, struct Gadget *g, LONG mx) {
    gt_gadget_ext_t *ex = gt_find_ext(g);
    if (!ex) return;
    LONG sx = (!win->CustomScroll && (win->Flags & WFLG_HSCROLL)) ? win->ScrollX : 0;
    LONG sy = (!win->CustomScroll && (win->Flags & WFLG_VSCROLL)) ? win->ScrollY : 0;
    LONG gx = 0, gy = 0, gw = 0, gh = 0;
    gadget_calc_rect(win, g, sx, sy, &gx, &gy, &gw, &gh);
    LONG range = (ex->gt_Max > ex->gt_Min) ? (ex->gt_Max - ex->gt_Min) : 1;
    LONG rel = mx - gx;
    if (rel < 0) rel = 0;
    if (rel > gw) rel = gw;
    ex->gt_Value = ex->gt_Min + (rel * range) / (gw ? gw : 1);
}

static BOOL hit_gadget(struct Window *win, LONG mx, LONG my) {
    if (win->FirstRequest != NULL) {
        struct Requester *req = (struct Requester *)win->FirstRequest;
        for (struct Gadget *g = req->ReqGadget; g; g = g->NextGadget) {
            if (g->Flags & GFLG_DISABLED) continue;
            LONG gx = 0, gy = 0, gw = 0, gh = 0;
            req_gadget_rect(win, req, g, &gx, &gy, &gw, &gh);
            if (gw <= 0 || gh <= 0) continue;
            if (mx >= gx && mx < gx + gw && my >= gy && my < gy + gh) {
                if (g->Activation & GACT_TOGGLESELECT) {
                    g->Flags ^= GFLG_SELECTED;
                } else {
                    g->Flags |= GFLG_SELECTED;
                }
                draw_requester(win, req);
                if ((g->Activation & GACT_IMMEDIATE) || !(g->Activation & GACT_RELVERIFY)) {
                    intuition_post_msg(win, IDCMP_GADGETDOWN, g->GadgetID, g_cur_key_qual, g);
                }
                if (!(g->Activation & GACT_RELVERIFY)) {
                    if (g->Activation & GACT_ENDGADGET) EndRequest(req, win);
                } else {
                    g_active_gad = g;
                    g_active_gad_win = win;
                    g_active_gad_req = req;
                }
                return TRUE;
            }
        }
        return TRUE; /* Modal requester absorbs clicks on its window */
    }
    BOOL auto_scr = (!win->CustomScroll && (win->Flags & (WFLG_VSCROLL | WFLG_HSCROLL))) ? TRUE : FALSE;
    LONG sx = (!win->CustomScroll && (win->Flags & WFLG_HSCROLL)) ? win->ScrollX : 0;
    LONG sy = (!win->CustomScroll && (win->Flags & WFLG_VSCROLL)) ? win->ScrollY : 0;
    if (auto_scr) {
        LONG ix0 = win->LeftEdge + win->BorderLeft;
        LONG iy0 = win->TopEdge + win->BorderTop;
        LONG ix1 = win->LeftEdge + win->Width - win->BorderRight - 1;
        LONG iy1 = win->TopEdge + win->Height - win->BorderBottom - 1;
        if (mx < ix0 || mx > ix1 || my < iy0 || my > iy1) return FALSE;
    }
    for (struct Gadget *g = win->FirstGadget; g; g = g->NextGadget) {
        if (g->Flags & GFLG_DISABLED) continue;
        LONG gx = 0, gy = 0, gw = 0, gh = 0;
        gadget_calc_rect(win, g, sx, sy, &gx, &gy, &gw, &gh);
        if (gw <= 0 || gh <= 0) continue;
        if (mx >= gx && mx < gx + gw && my >= gy && my < gy + gh) {
            gt_gadget_ext_t *ex = gt_find_ext(g);
            if (!ex) {
                if ((g->GadgetType & 7U) == GTYP_STRGADGET) {
                    struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
                    BOOL was_same = (win->ActiveStrGadget == g);
                    win->ActiveStrGadget = g;
                    if (si && si->Buffer) {
                        int npos = str_x_to_pos(win->RPort, si->Buffer, mx - (gx + 5));
                        if ((g_cur_key_qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) && was_same) {
                            if (g_str_sel_win != win || g_str_sel_gad != g || g_str_sel_anchor < 0)
                                g_str_sel_anchor = si->BufferPos;
                            g_str_sel_win = win; g_str_sel_gad = g;
                        } else {
                            g_str_sel_win = win; g_str_sel_gad = g;
                            g_str_sel_anchor = npos;
                        }
                        si->BufferPos = (WORD)npos;
                        g_str_drag_gx = gx + 5;
                        g_drag_mode = DRAG_STR_SEL;
                        g_drag_win = win;
                    } else {
                        str_sel_clear();
                    }
                    intuition_redraw_window(win);
                    gfx_present();
                    if (g->Activation & GACT_IMMEDIATE)
                        intuition_post_msg(win, IDCMP_GADGETDOWN, g->GadgetID, g_cur_key_qual, g);
                    return TRUE;
                }
                if (g->Activation & GACT_TOGGLESELECT) {
                    g->Flags ^= GFLG_SELECTED;
                    intuition_redraw_window(win);
                    gfx_present();
                    if (g->Activation & GACT_IMMEDIATE)
                        intuition_post_msg(win, IDCMP_GADGETDOWN, g->GadgetID, g_cur_key_qual, g);
                    if (g->Activation & GACT_RELVERIFY)
                        intuition_post_msg(win, IDCMP_GADGETUP, g->GadgetID, g_cur_key_qual, g);
                    return TRUE;
                }
                g_active_gad = g; g_active_gad_win = win;
                g->Flags |= GFLG_SELECTED;
                intuition_redraw_window(win);
                gfx_present();
                if ((g->Activation & GACT_IMMEDIATE) || !(g->Activation & GACT_RELVERIFY))
                    intuition_post_msg(win, IDCMP_GADGETDOWN, g->GadgetID, g_cur_key_qual, g);
                return TRUE;
            }
            if (ex->gt_Kind == CHECKBOX_KIND) {
                ex->gt_Value = !ex->gt_Value;
                intuition_redraw_window(win);
                gfx_present();
                intuition_post_msg(win, IDCMP_GADGETUP, g->GadgetID, g_cur_key_qual, g);
            } else if (ex->gt_Kind == CYCLE_KIND && ex->gt_Labels) {
                int cnt = 0; while (ex->gt_Labels[cnt]) cnt++;
                if (cnt > 0) ex->gt_Value = (ex->gt_Value + 1) % cnt;
                intuition_redraw_window(win);
                gfx_present();
                intuition_post_msg(win, IDCMP_GADGETUP, g->GadgetID, g_cur_key_qual, g);
            } else if (ex->gt_Kind == STRING_KIND || ex->gt_Kind == INTEGER_KIND) {
                struct StringInfo *si = (struct StringInfo *)g->SpecialInfo;
                BOOL was_same = (win->ActiveStrGadget == g);
                win->ActiveStrGadget = g;
                if (si && si->Buffer) {
                    int npos = str_x_to_pos(win->RPort, si->Buffer, mx - (gx + 5));
                    if ((g_cur_key_qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) && was_same) {
                        if (g_str_sel_win != win || g_str_sel_gad != g || g_str_sel_anchor < 0)
                            g_str_sel_anchor = si->BufferPos;
                        g_str_sel_win = win; g_str_sel_gad = g;
                    } else {
                        g_str_sel_win = win; g_str_sel_gad = g;
                        g_str_sel_anchor = npos;
                    }
                    si->BufferPos = (WORD)npos;
                    g_str_drag_gx = gx + 5;
                    g_drag_mode = DRAG_STR_SEL;
                    g_drag_win = win;
                } else {
                    str_sel_clear();
                }
                intuition_redraw_window(win);
                gfx_present();
            } else if (ex->gt_Kind == SLIDER_KIND || ex->gt_Kind == SCROLLER_KIND) {
                g_active_gad = g; g_active_gad_win = win;
                g_drag_mode = DRAG_GAD_SLIDER;
                g_drag_win = win;
                update_slider_val(win, g, mx);
                intuition_redraw_window(win);
                gfx_present();
                intuition_post_msg(win, IDCMP_GADGETUP, g->GadgetID, (UWORD)ex->gt_Value, g);
            } else if (ex->gt_Kind == LISTVIEW_KIND) {
                int row_h = (int)((win->WScreen->sc_TextFont ? win->WScreen->sc_TextFont->tf_YSize : 8) + 5);
                if (row_h < 14) row_h = 14;
                int vis = (int)(gh - 4) / row_h;
                if (vis < 1) vis = 1;
                if (mx >= gx + gw - 14) {
                    /* Scrollbar click */
                    int max_top = ex->gt_ListCount > vis ? (ex->gt_ListCount - vis) : 0;
                    if (max_top > 0) {
                        LONG rel = my - gy - 2;
                        int nt = (int)((rel * max_top) / (gh > 6 ? gh - 6 : 1));
                        if (nt < 0) nt = 0;
                        if (nt > max_top) nt = max_top;
                        ex->gt_ListTop = nt;
                        intuition_redraw_window(win);
                        gfx_present();
                    }
                } else {
                    int idx = ex->gt_ListTop + (int)((my - gy - 2) / row_h);
                    if (idx >= 0 && idx < ex->gt_ListCount) {
                        ex->gt_Value = idx;
                        intuition_redraw_window(win);
                        gfx_present();
                        intuition_post_msg(win, IDCMP_GADGETUP, g->GadgetID, (UWORD)idx, g);
                    }
                }
            } else if (ex->gt_Kind == MX_KIND && ex->gt_Labels) {
                int row_h = (int)((win->WScreen->sc_TextFont ? win->WScreen->sc_TextFont->tf_YSize : 8) + 6);
                if (row_h < 16) row_h = 16;
                int cnt = 0; while (ex->gt_Labels[cnt]) cnt++;
                int idx = (int)((my - gy) / row_h);
                if (idx >= 0 && idx < cnt) {
                    ex->gt_Value = idx;
                    intuition_redraw_window(win);
                    gfx_present();
                    intuition_post_msg(win, IDCMP_GADGETUP, g->GadgetID, (UWORD)idx, g);
                }
            } else if (ex->gt_Kind == PALETTE_KIND) {
                int ncolors = (ex->gt_Max > 0) ? (int)ex->gt_Max : 8;
                int rows = (ncolors <= 4) ? 1 : 2;
                int cols = (ncolors + rows - 1) / rows;
                int c = (int)((mx - gx - 2) * cols / (gw - 4));
                int r = (int)((my - gy - 2) * rows / (gh - 4));
                int pen = r * cols + c;
                if (c >= 0 && c < cols && r >= 0 && r < rows && pen < ncolors) {
                    ex->gt_Value = pen;
                    intuition_redraw_window(win);
                    gfx_present();
                    intuition_post_msg(win, IDCMP_GADGETUP, g->GadgetID, (UWORD)ex->gt_Value, g);
                }
            } else {
                g_active_gad = g; g_active_gad_win = win;
                g->Flags |= GFLG_SELECTED;
                intuition_redraw_window(win);
                gfx_present();
                intuition_post_msg(win, IDCMP_GADGETDOWN, g->GadgetID, g_cur_key_qual, g);
            }
            return TRUE;
        }
    }
    return FALSE;
}

static void handle_mouse_button(BOOL new_lmb, BOOL new_rmb, UWORD qual) {
    struct Screen *scr = g_wb_screen;
    if (!scr) return;
    if (g_blanked) { intuition_reset_idle(); intuition_redraw_all(); g_lmb = new_lmb; g_rmb = new_rmb; return; }
    intuition_reset_idle();

    /* Right mouse button opens MagicMenu popup at mouse pointer (or classic top bar menu) */
    if (new_rmb && !g_rmb) {
        if (g_menu_open) {
            finish_menu_pick();
            g_rmb = new_rmb; g_lmb = new_lmb;
            return;
        }
        if (g_active_win && (g_active_win->Flags & WFLG_RMBTRAP)) {
            LONG ix0 = g_active_win->LeftEdge + g_active_win->BorderLeft;
            LONG iy0 = g_active_win->TopEdge + g_active_win->BorderTop;
            LONG ix1 = g_active_win->LeftEdge + g_active_win->Width - g_active_win->BorderRight;
            LONG iy1 = g_active_win->TopEdge + g_active_win->Height - g_active_win->BorderBottom;
            if (g_mx >= ix0 && g_mx < ix1 && g_my >= iy0 && g_my < iy1) {
                g_rmb_trapped = TRUE;
                intuition_post_msg(g_active_win, IDCMP_MOUSEBUTTONS, MENUDOWN, qual, NULL);
                g_rmb = new_rmb; g_lmb = new_lmb;
                return;
            }
        }
        if (g_desktop_rmb_cb && g_my >= scr->BarHeight) {
            BOOL over_win = FALSE;
            for (struct Window *cw = scr->FirstWindow; cw; cw = cw->NextWindow) {
                if (cw->IsIconified || (cw->Flags & WFLG_BACKDROP)) continue;
                if (g_mx >= cw->LeftEdge && g_mx < cw->LeftEdge + cw->Width &&
                    g_my >= cw->TopEdge  && g_my < cw->TopEdge  + cw->Height) {
                    over_win = TRUE;
                    break;
                }
            }
            if (!over_win && g_desktop_rmb_cb(g_mx, g_my, qual)) {
                g_rmb = new_rmb; g_lmb = new_lmb;
                return;
            }
        }
        g_rmb_down_x = g_mx;
        g_rmb_down_y = g_my;
        struct Menu *strip = (g_active_win && g_active_win->MenuStrip) ? g_active_win->MenuStrip : g_default_menu;
        if (strip) {
            int init_m = 0;
            if (g_mm_remember_last && g_last_sel_menu >= 0) {
                int cnt = 0;
                for (struct Menu *m = strip; m; m = m->NextMenu) cnt++;
                if (g_last_sel_menu < cnt) init_m = g_last_sel_menu;
            }
            g_menu_open = TRUE;
            g_menu_win = (g_active_win && g_active_win->WinMenuEnabled && g_active_win->MenuStrip == strip) ? g_active_win : NULL;
            g_menu_popup = (g_mm_enabled && g_mm_active_cx && !g_menu_win && g_my >= scr->BarHeight);
            g_menu_pop_x = g_mx - 6;
            g_menu_pop_y = g_my - 6;
            g_open_menu_strip = strip;
            g_sel_menu = init_m; g_sel_item = -1; g_sel_sub = -1;
            update_menu_hover(scr, g_mx, g_my);
            intuition_redraw_all();
        }
        g_rmb_down_ms = wb_millis();
        g_rmb = new_rmb; g_lmb = new_lmb;
        return;
    }
    if (!new_rmb && g_rmb && g_rmb_trapped) {
        g_rmb_trapped = FALSE;
        if (g_active_win) intuition_post_msg(g_active_win, IDCMP_MOUSEBUTTONS, MENUUP, qual, NULL);
        g_rmb = new_rmb; g_lmb = new_lmb;
        return;
    }
    if (!new_rmb && g_rmb && g_menu_open) {
        if (g_sel_item >= 0 || !g_mm_sticky) {
            finish_menu_pick();
        } else {
            ULONG held = wb_millis() - g_rmb_down_ms;
            LONG dx = g_mx - g_rmb_down_x, dy = g_my - g_rmb_down_y;
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            if (held >= 450U || dx >= 14 || dy >= 14) {
                finish_menu_pick();
            }
        }
        g_rmb = new_rmb; g_lmb = new_lmb;
        return;
    }

    /* Left mouse button click */
    if (new_lmb && !g_lmb) {
        if (g_menu_open) {
            update_menu_hover(scr, g_mx, g_my);
            finish_menu_pick();
            g_lmb = new_lmb; return;
        }
        /* Screen bar click */
        if (g_my < scr->BarHeight) {
            ULONG now_b = wb_millis();
            BOOL dbl_b = ((now_b - g_last_lmb_ms) <= (ULONG)g_dblclick_ms &&
                          (g_mx - g_last_lmb_x) > -8 && (g_mx - g_last_lmb_x) < 8 &&
                          (g_my - g_last_lmb_y) > -8 && (g_my - g_last_lmb_y) < 8);
            struct Menu *strip = (g_active_win && g_active_win->MenuStrip && !g_active_win->WinMenuEnabled)
                ? g_active_win->MenuStrip : g_default_menu;
            if (g_mx >= scr->Width - 24) {
                if (scr->FirstWindow) { WindowToBack(scr->FirstWindow); intuition_redraw_all(); }
            } else if (g_tray_click_cb && g_tray_click_cb(g_mx, g_my, dbl_b)) {
                g_last_lmb_ms = now_b; g_last_lmb_x = g_mx; g_last_lmb_y = g_my;
            } else if (strip) {
                g_menu_open = TRUE;
                g_menu_win = NULL;
                g_open_menu_strip = strip;
                g_sel_menu = 0; g_sel_item = -1; g_sel_sub = -1;
                update_menu_hover(scr, g_mx, g_my);
                intuition_redraw_all();
            }
            g_lmb = new_lmb; return;
        }

        ULONG now = wb_millis();
        BOOL dbl = ((now - g_last_lmb_ms) <= (ULONG)g_dblclick_ms &&
                    (g_mx - g_last_lmb_x) > -8 && (g_mx - g_last_lmb_x) < 8 &&
                    (g_my - g_last_lmb_y) > -8 && (g_my - g_last_lmb_y) < 8);
        LONG click_x = g_mx, click_y = g_my;

        /* Hit-test windows front-to-back: normal windows before backdrop */
        struct Window *hit = NULL;
        for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
            if (w->IsIconified || (w->Flags & WFLG_BACKDROP)) continue;
            if (g_mx >= w->LeftEdge && g_mx < w->LeftEdge + w->Width &&
                g_my >= w->TopEdge  && g_my < w->TopEdge  + w->Height) { hit = w; break; }
        }
        if (!hit) {
            for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
                if (w->IsIconified || !(w->Flags & WFLG_BACKDROP)) continue;
                if (g_mx >= w->LeftEdge && g_mx < w->LeftEdge + w->Width &&
                    g_my >= w->TopEdge  && g_my < w->TopEdge  + w->Height) { hit = w; break; }
            }
        }
        if (hit) {
            BOOL was_active = (hit == g_active_win);
            BOOL ctf_qual_ok = (g_ctf_qual_mask == 0) || ((qual & g_ctf_qual_mask) != 0);
            BOOL bring_front = !g_clicktofront_active ||
                               ((dbl || g_ctf_single_click) && ctf_qual_ok) ||
                               (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT));
            if (g_clicktofront_active && g_ctf_shift_back && dbl &&
                (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) &&
                !(hit->Flags & WFLG_BACKDROP)) {
                WindowToBack(hit);
            } else if (!was_active) set_active_win_internal(hit, bring_front);
            else if (bring_front && !(hit->Flags & WFLG_BACKDROP) && dbl) WindowToFront(hit);
            LONG lx = g_mx - hit->LeftEdge, ly = g_my - hit->TopEdge;
            LONG bl_l = hit->BaseBorderLeft ? hit->BaseBorderLeft : hit->BorderLeft;
            LONG bl_r = hit->BaseBorderRight ? hit->BaseBorderRight : hit->BorderRight;
            LONG bl_b = hit->BaseBorderBottom ? hit->BaseBorderBottom : hit->BorderBottom;
            LONG th = hit->BaseBorderTop ? hit->BaseBorderTop : (hit->BorderTop ? hit->BorderTop : 20);

            if (!(hit->Flags & WFLG_BORDERLESS) && ly < th) {
                LONG rx = hit->Width - 21;
                if ((hit->Flags & WFLG_CLOSEGADGET) && lx < 22) {
                    if (hit->OnClose) hit->OnClose(hit);
                    else if (hit->OnEvent || hit->UserPort) intuition_post_msg(hit, IDCMP_CLOSEWINDOW, 0, qual, NULL);
                    else CloseWindow(hit);
                    g_lmb = new_lmb; return;
                }
                if (hit->Flags & WFLG_DEPTHGADGET) {
                    if (lx >= rx && lx < rx + 20) {
                        if (was_active && hit->NextWindow) WindowToBack(hit);
                        else WindowToFront(hit);
                        intuition_redraw_all();
                        g_lmb = new_lmb; return;
                    }
                    rx -= 20;
                }
                if (hit->Flags & WFLG_HASZOOM) {
                    if (lx >= rx && lx < rx + 20) {
                        ZipWindow(hit);
                        intuition_redraw_all();
                        g_lmb = new_lmb; return;
                    }
                    rx -= 20;
                }
                if (hit->Flags & WFLG_ICONIFY) {
                    if (lx >= rx && lx < rx + 20) {
                        IconifyWindow(hit);
                        g_lmb = new_lmb; return;
                    }
                }
                /* Titlebar drag! */
                if (hit->Flags & WFLG_DRAGBAR) {
                    WindowToFront(hit);
                    g_drag_mode = DRAG_WIN_MOVE;
                    g_drag_win = hit;
                    g_drag_ox = g_mx; g_drag_oy = g_my;
                    g_drag_orig_x = hit->LeftEdge; g_drag_orig_y = hit->TopEdge;
                    if (!scr->OpaqueDrag) {
                        restore_pointer_under();
                        gfx_draw_rect_xor(hit->LeftEdge, hit->TopEdge, hit->Width, hit->Height);
                        intuition_draw_pointer(g_busy);
                        gfx_present();
                    } else {
                        intuition_redraw_all();
                    }
                    g_lmb = new_lmb; return;
                }
            }
            /* Bottom-right size gadget */
            if (!(hit->Flags & WFLG_BORDERLESS) && (hit->Flags & WFLG_SIZEGADGET) &&
                lx >= hit->Width - bl_r && ly >= hit->Height - bl_b) {
                g_drag_mode = DRAG_WIN_SIZE;
                g_drag_win = hit;
                g_drag_ox = g_mx; g_drag_oy = g_my;
                g_drag_orig_w = hit->Width; g_drag_orig_h = hit->Height;
                if (!scr->OpaqueDrag) {
                    restore_pointer_under();
                    gfx_draw_rect_xor(hit->LeftEdge, hit->TopEdge, hit->Width, hit->Height);
                    intuition_draw_pointer(g_busy);
                    gfx_present();
                } else {
                    intuition_redraw_all();
                }
                g_lmb = new_lmb; return;
            }
            /* VScroll bar */
            if (!(hit->Flags & WFLG_BORDERLESS) && (hit->Flags & WFLG_VSCROLL) &&
                lx >= hit->Width - bl_r && ly >= th && ly < hit->Height - bl_b) {
                LONG bh = hit->Height - th - bl_b;
                LONG rel = ly - th;
                ULONG body = hit->VScrollInfo.VertBody ? hit->VScrollInfo.VertBody : MAXBODY;
                LONG step_arr = (LONG)(body / 6U); if (step_arr < 2048) step_arr = 2048;
                LONG step_pg  = (LONG)((body * 3U) / 4U); if (step_pg < 4096) step_pg = 4096;
                if (rel >= bh - 28 && rel < bh - 14) {
                    LONG p = (LONG)hit->VScrollInfo.VertPot - step_arr;
                    hit->VScrollInfo.VertPot = (UWORD)(p < 0 ? 0 : p);
                } else if (rel >= bh - 14) {
                    LONG p = (LONG)hit->VScrollInfo.VertPot + step_arr;
                    hit->VScrollInfo.VertPot = (UWORD)(p > (LONG)MAXPOT ? MAXPOT : p);
                } else if (bh > 32) {
                    LONG track_h = bh - 28;
                    LONG inner = track_h - 4;
                    LONG kh = (LONG)((ULONG)inner * body / MAXBODY);
                    if (kh < 14) kh = 14;
                    if (kh > inner) kh = inner;
                    LONG travel = inner - kh;
                    LONG ky_rel = 2 + (travel > 0 ? (LONG)((ULONG)travel * hit->VScrollInfo.VertPot / MAXPOT) : 0);
                    if (rel < ky_rel) {
                        LONG p = (LONG)hit->VScrollInfo.VertPot - step_pg;
                        hit->VScrollInfo.VertPot = (UWORD)(p < 0 ? 0 : p);
                    } else if (rel >= ky_rel + kh) {
                        LONG p = (LONG)hit->VScrollInfo.VertPot + step_pg;
                        hit->VScrollInfo.VertPot = (UWORD)(p > (LONG)MAXPOT ? MAXPOT : p);
                    } else {
                        g_drag_mode = DRAG_VSCROLL;
                        g_drag_win = hit;
                        g_scroll_grab_off = rel - ky_rel;
                    }
                }
                intuition_sync_auto_scroll(hit);
                intuition_post_msg(hit, IDCMP_MOUSEMOVE, 0, qual, NULL);
                intuition_redraw_all();
                g_lmb = new_lmb; return;
            }
            /* HScroll bar */
            if (!(hit->Flags & WFLG_BORDERLESS) && (hit->Flags & WFLG_HSCROLL) &&
                ly >= hit->Height - bl_b && lx >= bl_l && lx < hit->Width - bl_r) {
                LONG bw = hit->Width - bl_l - bl_r;
                LONG rel = lx - bl_l;
                ULONG body = hit->HScrollInfo.HorizBody ? hit->HScrollInfo.HorizBody : MAXBODY;
                LONG step_arr = (LONG)(body / 6U); if (step_arr < 2048) step_arr = 2048;
                LONG step_pg  = (LONG)((body * 3U) / 4U); if (step_pg < 4096) step_pg = 4096;
                if (rel >= bw - 28 && rel < bw - 14) {
                    LONG p = (LONG)hit->HScrollInfo.HorizPot - step_arr;
                    hit->HScrollInfo.HorizPot = (UWORD)(p < 0 ? 0 : p);
                } else if (rel >= bw - 14) {
                    LONG p = (LONG)hit->HScrollInfo.HorizPot + step_arr;
                    hit->HScrollInfo.HorizPot = (UWORD)(p > (LONG)MAXPOT ? MAXPOT : p);
                } else if (bw > 32) {
                    LONG track_w = bw - 28;
                    LONG inner = track_w - 4;
                    LONG kw = (LONG)((ULONG)inner * body / MAXBODY);
                    if (kw < 14) kw = 14;
                    if (kw > inner) kw = inner;
                    LONG travel = inner - kw;
                    LONG kx_rel = 2 + (travel > 0 ? (LONG)((ULONG)travel * hit->HScrollInfo.HorizPot / MAXPOT) : 0);
                    if (rel < kx_rel) {
                        LONG p = (LONG)hit->HScrollInfo.HorizPot - step_pg;
                        hit->HScrollInfo.HorizPot = (UWORD)(p < 0 ? 0 : p);
                    } else if (rel >= kx_rel + kw) {
                        LONG p = (LONG)hit->HScrollInfo.HorizPot + step_pg;
                        hit->HScrollInfo.HorizPot = (UWORD)(p > (LONG)MAXPOT ? MAXPOT : p);
                    } else {
                        g_drag_mode = DRAG_HSCROLL;
                        g_drag_win = hit;
                        g_scroll_grab_off = rel - kx_rel;
                    }
                }
                intuition_sync_auto_scroll(hit);
                intuition_post_msg(hit, IDCMP_MOUSEMOVE, 0, qual, NULL);
                intuition_redraw_all();
                g_lmb = new_lmb; return;
            }

            /* Window-attached menu bar & docked 4-edge toolbars */
            if (win_chrome_handle_click(hit, g_mx, g_my, qual)) { g_lmb = new_lmb; return; }

            if (hit_gadget(hit, g_mx, g_my)) { g_lmb = new_lmb; return; }
            hit->ActiveStrGadget = NULL;
            UWORD code = dbl ? (UWORD)(SELECTDOWN | 0x8000U) : SELECTDOWN;
#ifdef PFS3_FREESTANDING
            {
                extern BOOL wb_cx_is_active(const char *name);
                if (dbl && wb_cx_is_active("ClickToFront")) {
                    WindowToFront(hit);
                    intuition_redraw_all();
                }
            }
#endif
            intuition_post_msg(hit, IDCMP_MOUSEBUTTONS, code, qual, NULL);
            if (!was_active) intuition_redraw_all();
        } else if (g_desktop_click_cb) {
            g_desktop_click_cb(g_mx, g_my, SELECTDOWN, dbl, qual);
            g_drag_mode = DRAG_DESKTOP;
        }
        g_last_lmb_ms = dbl ? 0 : wb_millis();
        g_last_lmb_x = click_x;
        g_last_lmb_y = click_y;
    }

    /* Left mouse button released */
    if (!new_lmb && g_lmb) {
        if (win_chrome_handle_release(g_mx, g_my, qual)) { g_lmb = new_lmb; g_rmb = new_rmb; return; }
        if (g_active_gad && g_active_gad_win) {
            struct Gadget *ag = g_active_gad;
            struct Window *aw = g_active_gad_win;
            struct Requester *ar = g_active_gad_req;
            g_active_gad = NULL; g_active_gad_win = NULL; g_active_gad_req = NULL;
            if (ar != NULL) {
                if (!(ag->Activation & GACT_TOGGLESELECT)) ag->Flags &= ~GFLG_SELECTED;
                LONG gx = 0, gy = 0, gw = 0, gh = 0;
                req_gadget_rect(aw, ar, ag, &gx, &gy, &gw, &gh);
                BOOL inside = (g_mx >= gx && g_mx < gx + gw && g_my >= gy && g_my < gy + gh);
                draw_requester(aw, ar);
                if (inside) {
                    intuition_post_msg(aw, IDCMP_GADGETUP, ag->GadgetID, qual, ag);
                    if (ag->Activation & GACT_ENDGADGET) EndRequest(ar, aw);
                }
            } else {
                gt_gadget_ext_t *aex = gt_find_ext(ag);
                if (aex && (aex->gt_Kind == SLIDER_KIND || aex->gt_Kind == SCROLLER_KIND)) {
                    intuition_post_msg(aw, IDCMP_GADGETUP, ag->GadgetID, (UWORD)aex->gt_Value, ag);
                } else {
                    if (!(ag->Activation & GACT_TOGGLESELECT)) ag->Flags &= ~GFLG_SELECTED;
                    LONG sx = (!aw->CustomScroll && (aw->Flags & WFLG_HSCROLL)) ? aw->ScrollX : 0;
                    LONG sy = (!aw->CustomScroll && (aw->Flags & WFLG_VSCROLL)) ? aw->ScrollY : 0;
                    LONG gx = 0, gy = 0, gw = 0, gh = 0;
                    gadget_calc_rect(aw, ag, sx, sy, &gx, &gy, &gw, &gh);
                    BOOL inside = (g_mx >= gx && g_mx < gx + gw && g_my >= gy && g_my < gy + gh);
                    if (aw->OnRedraw) {
                        intuition_redraw_window(aw);
                        gfx_present();
                    } else {
                        RefreshGList(ag, aw, NULL, 1);
                    }
                    if (inside) {
                        intuition_post_msg(aw, IDCMP_GADGETUP, ag->GadgetID, qual, ag);
                    }
                }
            }
        } else if (g_drag_mode == DRAG_WIN_MOVE && g_drag_win) {
            if (!scr->OpaqueDrag) {
                LONG nx = g_drag_orig_x + (g_mx - g_drag_ox);
                LONG ny = g_drag_orig_y + (g_my - g_drag_oy);
                MoveWindow(g_drag_win, nx - g_drag_win->LeftEdge, ny - g_drag_win->TopEdge);
            }
            if (g_win_snap_cb) g_win_snap_cb(g_drag_win, qual);
            intuition_post_msg(g_drag_win, IDCMP_CHANGEWINDOW, 0, qual, NULL);
            intuition_redraw_all();
        } else if (g_drag_mode == DRAG_WIN_SIZE && g_drag_win) {
            if (!scr->OpaqueDrag) {
                LONG nw = g_drag_orig_w + (g_mx - g_drag_ox);
                LONG nh = g_drag_orig_h + (g_my - g_drag_oy);
                SizeWindow(g_drag_win, nw - g_drag_win->Width, nh - g_drag_win->Height);
            }
            intuition_post_msg(g_drag_win, IDCMP_NEWSIZE, 0, qual, NULL);
            intuition_redraw_all();
        } else if (g_drag_mode == DRAG_DESKTOP && g_desktop_drag_up_cb) {
            g_desktop_drag_up_cb(g_mx, g_my);
        } else if (g_active_win) {
            intuition_post_msg(g_active_win, IDCMP_MOUSEBUTTONS, SELECTUP, qual, NULL);
        }
        g_drag_mode = DRAG_NONE;
        g_drag_win = NULL;
    }
    g_lmb = new_lmb; g_rmb = new_rmb;
}

static BOOL is_str_gadget(const struct Gadget *g, BOOL *out_is_int) {
    if (!g) return FALSE;
    gt_gadget_ext_t *ex = gt_find_ext(g);
    if (ex) {
        if (out_is_int) *out_is_int = (ex->gt_Kind == INTEGER_KIND);
        return (ex->gt_Kind == STRING_KIND || ex->gt_Kind == INTEGER_KIND);
    }
    if ((g->GadgetType & 7U) == GTYP_STRGADGET) {
        if (out_is_int) *out_is_int = ((g->Activation & GACT_LONGINT) != 0);
        return TRUE;
    }
    return FALSE;
}

static struct Gadget *next_string_gadget(struct Window *win, struct Gadget *cur) {
    struct Gadget *first = NULL;
    BOOL seen = FALSE;
    for (struct Gadget *g = win->FirstGadget; g; g = g->NextGadget) {
        if (is_str_gadget(g, NULL) && !(g->Flags & GFLG_DISABLED)) {
            if (!first) first = g;
            if (seen) return g;
            if (g == cur) seen = TRUE;
        }
    }
    return first;
}

static void handle_key_event(UWORD rawkey, UBYTE ascii, UWORD amiga_qual, BOOL is_up) {
    if (is_up) return;
    if (g_blanked) { intuition_reset_idle(); intuition_redraw_all(); return; }
    intuition_reset_idle();

    /* Amiga+M cycles front screen to back; Amiga+N brings Workbench to front */
    if (amiga_qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) {
        if (rawkey == 0x37 || ascii == 'm' || ascii == 'M') {
            if (g_front_screen && g_front_screen->NextScreen) {
                ScreenToBack(g_front_screen);
                intuition_redraw_all();
                gfx_present();
                return;
            }
        } else if (rawkey == 0x36 || ascii == 'n' || ascii == 'N') {
            if (g_front_screen && g_front_screen != g_wb_screen) {
                WBenchToFront();
                intuition_redraw_all();
                gfx_present();
                return;
            }
        }
    }

    /* MagicMenu keyboard navigation when menu is open */
    if (g_menu_open && g_open_menu_strip && g_mm_keyboard_nav) {
        if (rawkey == 0x45 || ascii == 27) { /* ESC */
            g_sel_item = -1; g_sel_sub = -1;
            finish_menu_pick();
            return;
        }
        if (rawkey == 0x44 || ascii == '\r' || ascii == '\n') { /* Enter */
            finish_menu_pick();
            return;
        }
        int mcnt = 0;
        for (struct Menu *m = g_open_menu_strip; m; m = m->NextMenu) mcnt++;
        if (rawkey == 0x4D || rawkey == 0x4C) { /* Down / Up */
            struct Menu *cm = g_open_menu_strip;
            for (int i = 0; i < g_sel_menu && cm; i++) cm = cm->NextMenu;
            if (g_sel_item < 0 && g_menu_popup && mcnt > 0) {
                g_sel_menu = (rawkey == 0x4D) ? ((g_sel_menu + 1) % mcnt) : ((g_sel_menu + mcnt - 1) % mcnt);
            } else if (cm) {
                int icnt = 0;
                for (struct MenuItem *it = cm->FirstItem; it; it = it->NextItem) icnt++;
                if (icnt > 0) {
                    if (g_sel_item < 0) g_sel_item = (rawkey == 0x4D) ? 0 : (icnt - 1);
                    else g_sel_item = (rawkey == 0x4D) ? ((g_sel_item + 1) % icnt) : ((g_sel_item + icnt - 1) % icnt);
                }
            }
            intuition_redraw_all();
            return;
        }
        if (rawkey == 0x4E || rawkey == 0x4F) { /* Right / Left */
            if (rawkey == 0x4E && g_sel_item < 0) {
                g_sel_item = 0;
            } else if (rawkey == 0x4F && g_sel_item >= 0) {
                g_sel_item = -1; g_sel_sub = -1;
            } else if (mcnt > 0) {
                g_sel_menu = (rawkey == 0x4E) ? ((g_sel_menu + 1) % mcnt) : ((g_sel_menu + mcnt - 1) % mcnt);
                g_sel_item = -1; g_sel_sub = -1;
            }
            intuition_redraw_all();
            return;
        }
    }

    /* Right-Amiga or Left-Alt menu shortcut! */
    struct Menu *kstrip = (g_active_win && g_active_win->MenuStrip) ? g_active_win->MenuStrip : g_default_menu;
    if ((amiga_qual & (IEQUALIFIER_RCOMMAND | IEQUALIFIER_LALT)) && ascii && kstrip) {
        UBYTE uc = (ascii >= 'a' && ascii <= 'z') ? (UBYTE)(ascii - 32) : ascii;
        int mi = 0;
        for (struct Menu *m = kstrip; m; m = m->NextMenu, mi++) {
            if (!(m->Flags & MENUENABLED)) continue;
            int ii = 0;
            for (struct MenuItem *it = m->FirstItem; it; it = it->NextItem, ii++) {
                if ((it->Flags & COMMSEQ) && (it->Flags & ITEMENABLED) && it->Command) {
                    UBYTE ic = (it->Command >= 'a' && it->Command <= 'z') ? (UBYTE)(it->Command - 32) : it->Command;
                    if (ic == uc) {
                        UWORD code = FULLMENUNUM(mi, ii, NOSUB);
                        if (g_active_win && g_active_win->MenuStrip == kstrip) {
                            intuition_post_msg(g_active_win, IDCMP_MENUPICK, code, amiga_qual, NULL);
                        } else if (g_default_menu_cb) {
                            g_default_menu_cb(code);
                        }
                        return;
                    }
                }
            }
        }
    }

    if (!g_active_win) return;
    /* Active string/integer gadget editing (full cursor, delete, tab, LongInt sync) */
    struct Gadget *sg = g_active_win->ActiveStrGadget;
    BOOL sg_is_int = FALSE;
    if (sg && is_str_gadget(sg, &sg_is_int)) {
        gt_gadget_ext_t *sg_ex = gt_find_ext(sg);
        struct StringInfo *si = (struct StringInfo *)sg->SpecialInfo;
        if (si && si->Buffer) {
            int len = (int)wb_strlen(si->Buffer);
            int pos = si->BufferPos;
            BOOL is_shift = (amiga_qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
            BOOL is_ctrl_cmd = (amiga_qual & (IEQUALIFIER_CONTROL | IEQUALIFIER_RCOMMAND | IEQUALIFIER_LCOMMAND)) != 0;
            if (pos < 0) pos = 0;
            if (pos > len) pos = len;
            if (g_str_sel_win != g_active_win || g_str_sel_gad != sg) str_sel_clear();

            if (rawkey == 0x4F) { /* Left arrow */
                if (is_shift) {
                    if (g_str_sel_anchor < 0) { g_str_sel_win = g_active_win; g_str_sel_gad = sg; g_str_sel_anchor = pos; }
                    if (pos > 0) pos--;
                } else {
                    int s0 = 0, s1 = 0;
                    if (str_sel_get_range(g_active_win, sg, si, &s0, &s1)) { pos = s0; str_sel_clear(); }
                    else if (pos > 0) pos--;
                }
                si->BufferPos = (WORD)pos;
            } else if (rawkey == 0x4E) { /* Right arrow */
                if (is_shift) {
                    if (g_str_sel_anchor < 0) { g_str_sel_win = g_active_win; g_str_sel_gad = sg; g_str_sel_anchor = pos; }
                    if (pos < len) pos++;
                } else {
                    int s0 = 0, s1 = 0;
                    if (str_sel_get_range(g_active_win, sg, si, &s0, &s1)) { pos = s1; str_sel_clear(); }
                    else if (pos < len) pos++;
                }
                si->BufferPos = (WORD)pos;
            } else if (rawkey == 0x70 || (rawkey == 0x4C && is_shift)) { /* Home / Shift+Up */
                if (is_shift) {
                    if (g_str_sel_anchor < 0) { g_str_sel_win = g_active_win; g_str_sel_gad = sg; g_str_sel_anchor = pos; }
                } else str_sel_clear();
                pos = 0; si->BufferPos = 0;
            } else if (rawkey == 0x71 || (rawkey == 0x4D && is_shift)) { /* End / Shift+Down */
                if (is_shift) {
                    if (g_str_sel_anchor < 0) { g_str_sel_win = g_active_win; g_str_sel_gad = sg; g_str_sel_anchor = pos; }
                } else str_sel_clear();
                pos = len; si->BufferPos = (WORD)len;
            } else if (is_ctrl_cmd && (ascii == 'a' || ascii == 'A' || ascii == 1)) {
                g_str_sel_win = g_active_win; g_str_sel_gad = sg;
                g_str_sel_anchor = 0;
                si->BufferPos = (WORD)len;
            } else if (is_ctrl_cmd && (ascii == 'c' || ascii == 'C' || ascii == 3)) {
                extern ULONG sys_clip_write_ex(int unit, ULONG offset, const void *data, ULONG len, ULONG flags, const char *source_app);
                int s0 = 0, s1 = 0;
                if (str_sel_get_range(g_active_win, sg, si, &s0, &s1) && s1 > s0) {
                    (void)sys_clip_write_ex(0, 0, si->Buffer + s0, (ULONG)(s1 - s0), 0U, "Intuition");
                }
            } else if (is_ctrl_cmd && (ascii == 'x' || ascii == 'X' || ascii == 24)) {
                extern ULONG sys_clip_write_ex(int unit, ULONG offset, const void *data, ULONG len, ULONG flags, const char *source_app);
                int s0 = 0, s1 = 0;
                if (str_sel_get_range(g_active_win, sg, si, &s0, &s1) && s1 > s0) {
                    (void)sys_clip_write_ex(0, 0, si->Buffer + s0, (ULONG)(s1 - s0), 0U, "Intuition");
                    str_sel_delete_range(g_active_win, sg, si, &pos, &len);
                } else if (amiga_qual & IEQUALIFIER_RCOMMAND) {
                    si->Buffer[0] = 0; si->BufferPos = 0; si->NumChars = 0; str_sel_clear();
                }
            } else if (is_ctrl_cmd && (ascii == 'v' || ascii == 'V' || ascii == 22)) {
                extern ULONG sys_clip_read(int unit, ULONG offset, void *data, ULONG len);
                char pbuf[256];
                ULONG got = sys_clip_read(0, 0, pbuf, sizeof(pbuf) - 1U);
                if (got > 0) {
                    str_sel_delete_range(g_active_win, sg, si, &pos, &len);
                    for (ULONG i = 0; i < got && len < si->MaxChars - 1; i++) {
                        unsigned char ch = (unsigned char)pbuf[i];
                        if (ch < 32 || ch >= 127) continue;
                        if (sg_is_int && !((ch >= '0' && ch <= '9') || (ch == '-' && pos == 0))) continue;
                        wb_memmove(si->Buffer + pos + 1, si->Buffer + pos, (size_t)(len - pos + 1));
                        si->Buffer[pos++] = (char)ch;
                        len++;
                    }
                    si->BufferPos = (WORD)pos; si->NumChars = (WORD)len;
                }
            } else if (ascii == '\t' || rawkey == 0x42) {
                str_sel_clear();
                g_active_win->ActiveStrGadget = next_string_gadget(g_active_win, sg);
                intuition_post_msg(g_active_win, IDCMP_GADGETUP, sg->GadgetID, amiga_qual, sg);
            } else if (rawkey == 0x46) { /* Delete forward */
                int s0 = 0, s1 = 0;
                if (str_sel_get_range(g_active_win, sg, si, &s0, &s1)) {
                    str_sel_delete_range(g_active_win, sg, si, &pos, &len);
                } else if (pos < len) {
                    wb_memmove(si->Buffer + pos, si->Buffer + pos + 1, (size_t)(len - pos));
                    len--; si->NumChars = (WORD)len;
                }
            } else if (ascii == '\b' || ascii == 127 || rawkey == 0x41) {
                int s0 = 0, s1 = 0;
                if (str_sel_get_range(g_active_win, sg, si, &s0, &s1)) {
                    str_sel_delete_range(g_active_win, sg, si, &pos, &len);
                } else if (pos > 0) {
                    wb_memmove(si->Buffer + pos - 1, si->Buffer + pos, (size_t)(len - pos + 1));
                    pos--; len--;
                    si->BufferPos = (WORD)pos; si->NumChars = (WORD)len;
                }
            } else if (ascii == '\n' || ascii == '\r' || rawkey == 0x44) {
                str_sel_clear();
                if (sg_is_int) {
                    si->LongInt = wb_atoi(si->Buffer);
                    if (sg_ex) sg_ex->gt_Value = si->LongInt;
                }
                g_active_win->ActiveStrGadget = NULL;
                intuition_redraw_window(g_active_win);
                gfx_present();
                intuition_post_msg(g_active_win, IDCMP_GADGETUP, sg->GadgetID, amiga_qual, sg);
                return;
            } else if (ascii >= 32 && ascii < 127) {
                str_sel_delete_range(g_active_win, sg, si, &pos, &len);
                if (len < si->MaxChars - 1) {
                    if (sg_is_int && !((ascii >= '0' && ascii <= '9') || (ascii == '-' && pos == 0))) return;
                    wb_memmove(si->Buffer + pos + 1, si->Buffer + pos, (size_t)(len - pos + 1));
                    si->Buffer[pos++] = (char)ascii;
                    len++;
                    si->BufferPos = (WORD)pos; si->NumChars = (WORD)len;
                }
            }
            if (sg_is_int) {
                si->LongInt = wb_atoi(si->Buffer);
                if (sg_ex) sg_ex->gt_Value = si->LongInt;
            }
            intuition_redraw_window(g_active_win);
            gfx_present();
            return;
        }
    }
    if (ascii && rawkey != 0x46) intuition_post_msg(g_active_win, IDCMP_VANILLAKEY, ascii, amiga_qual, NULL);
    else intuition_post_msg(g_active_win, IDCMP_RAWKEY, rawkey, amiga_qual, NULL);
}

void intuition_poll_input(void) {
#ifdef PFS3_FREESTANDING
    struct Screen *scr = active_screen();
    if (!scr) return;
    BOOL moved = FALSE;
    int events = 0;
    while (events < 32 && pv_r32(KPV_HID_BASE + 0x00) != 0) {
        events++;
        ULONG type = pv_r32(KPV_HID_BASE + 0x04);
        ULONG key  = pv_r32(KPV_HID_BASE + 0x08);
        ULONG mxy  = pv_r32(KPV_HID_BASE + 0x0C);
        ULONG btns = pv_r32(KPV_HID_BASE + 0x10);
        if (type == 3) { /* MOUSE_MOVE */
            WORD dx = (WORD)(mxy & 0xFFFFU);
            WORD dy = (WORD)(mxy >> 16);
            UBYTE eff_btns = g_button_swap ? (UBYTE)(((btns & 1U) << 1) | ((btns & 2U) >> 1) | (btns & ~3U)) : (UBYTE)btns;
            struct InputEvent ie; wb_memset(&ie, 0, sizeof(ie));
            ie.ie_Class = IECLASS_RAWMOUSE;
            ie.ie_X = dx; ie.ie_Y = dy;
            ie.ie_Code = (eff_btns & 1) ? SELECTDOWN : ((eff_btns & 2) ? MENUDOWN : 0);
            ie.ie_Qualifier = (UWORD)(g_cur_key_qual |
                                      ((eff_btns & 1) ? IEQUALIFIER_LEFTBUTTON : 0) |
                                      ((eff_btns & 2) ? IEQUALIFIER_RBUTTON : 0));
            ie.ie_TimeMs = wb_millis();
            if (!cx_process_input(&ie)) {
                dx = ie.ie_X; dy = ie.ie_Y;
                if (dx || dy) {
                    intuition_reset_idle();
                    LONG adx = (dx < 0) ? -dx : dx;
                    LONG ady = (dy < 0) ? -dy : dy;
                    LONG mul = g_mouse_speed;
                    if (g_mouse_accel_thresh > 0 && g_mouse_accel_mult > 1 &&
                        (adx >= g_mouse_accel_thresh || ady >= g_mouse_accel_thresh)) {
                        mul *= g_mouse_accel_mult;
                    }
                    LONG nx = g_mx + (LONG)dx * mul;
                    LONG ny = g_my + (LONG)dy * mul;
                    if (nx < 0) nx = 0;
                    if (ny < 0) ny = 0;
                    if (nx >= scr->Width) nx = scr->Width - 1;
                    if (ny >= scr->Height) ny = scr->Height - 1;
                    g_mx = nx; g_my = ny;
                    moved = TRUE;
                }
                BOOL nl = (eff_btns & 1U) != 0, nr = (eff_btns & 2U) != 0;
                if (g_front_screen && g_front_screen != g_wb_screen && g_custom_scr_input_cb) {
                    if (moved) g_custom_scr_input_cb(g_front_screen, 4U, g_mx, g_my, 0U, ie.ie_Qualifier);
                    if (nl != g_lmb) g_custom_scr_input_cb(g_front_screen, nl ? 2U : 3U, g_mx, g_my, nl ? SELECTDOWN : SELECTUP, ie.ie_Qualifier);
                    if (nr != g_rmb) g_custom_scr_input_cb(g_front_screen, nr ? 2U : 3U, g_mx, g_my, nr ? MENUDOWN : MENUUP, ie.ie_Qualifier);
                    g_lmb = nl; g_rmb = nr; moved = FALSE;
                } else {
                    if (nl != g_lmb || nr != g_rmb) handle_mouse_button(nl, nr, ie.ie_Qualifier);
                }
            }
        } else if (type == 5) { /* MOUSE_ABS (USB Tablet seamless pointer) */
            UWORD ax = (UWORD)(mxy & 0xFFFFU);
            UWORD ay = (UWORD)(mxy >> 16);
            ULONG pw = pv_r32(KPV_FB_BASE + 0x00);
            ULONG ph = pv_r32(KPV_FB_BASE + 0x04);
            ULONG vx = pv_r32(KPV_FB_BASE + 0x44);
            ULONG vy = pv_r32(KPV_FB_BASE + 0x48);
            ULONG vw = pv_r32(KPV_FB_BASE + 0x4C);
            ULONG vh = pv_r32(KPV_FB_BASE + 0x50);
            LONG nx, ny;
            if (pw > 0 && ph > 0 && vw > 0 && vh > 0) {
                LONG px = (LONG)(((ULONG)ax * pw) / 32768U);
                LONG py = (LONG)(((ULONG)ay * ph) / 32768U);
                nx = ((px - (LONG)vx) * (LONG)scr->Width) / (LONG)vw;
                ny = ((py - (LONG)vy) * (LONG)scr->Height) / (LONG)vh;
            } else {
                nx = (LONG)(((ULONG)ax * (ULONG)scr->Width) / 32768U);
                ny = (LONG)(((ULONG)ay * (ULONG)scr->Height) / 32768U);
            }
            if (nx < 0) nx = 0;
            if (ny < 0) ny = 0;
            if (nx >= scr->Width) nx = scr->Width - 1;
            if (ny >= scr->Height) ny = scr->Height - 1;
            UBYTE eff_btns = g_button_swap ? (UBYTE)(((btns & 1U) << 1) | ((btns & 2U) >> 1) | (btns & ~3U)) : (UBYTE)btns;
            struct InputEvent ie; wb_memset(&ie, 0, sizeof(ie));
            ie.ie_Class = IECLASS_RAWMOUSE;
            ie.ie_X = (WORD)(nx - g_mx); ie.ie_Y = (WORD)(ny - g_my);
            ie.ie_Code = (eff_btns & 1) ? SELECTDOWN : ((eff_btns & 2) ? MENUDOWN : 0);
            ie.ie_Qualifier = (UWORD)(g_cur_key_qual |
                                      ((eff_btns & 1) ? IEQUALIFIER_LEFTBUTTON : 0) |
                                      ((eff_btns & 2) ? IEQUALIFIER_RBUTTON : 0));
            ie.ie_TimeMs = wb_millis();
            if (!cx_process_input(&ie)) {
                if (nx != g_mx || ny != g_my) {
                    intuition_reset_idle();
                    g_mx = nx; g_my = ny;
                    moved = TRUE;
                }
                BOOL nl = (eff_btns & 1U) != 0, nr = (eff_btns & 2U) != 0;
                if (g_front_screen && g_front_screen != g_wb_screen && g_custom_scr_input_cb) {
                    if (moved) g_custom_scr_input_cb(g_front_screen, 4U, g_mx, g_my, 0U, ie.ie_Qualifier);
                    if (nl != g_lmb) g_custom_scr_input_cb(g_front_screen, nl ? 2U : 3U, g_mx, g_my, nl ? SELECTDOWN : SELECTUP, ie.ie_Qualifier);
                    if (nr != g_rmb) g_custom_scr_input_cb(g_front_screen, nr ? 2U : 3U, g_mx, g_my, nr ? MENUDOWN : MENUUP, ie.ie_Qualifier);
                    g_lmb = nl; g_rmb = nr; moved = FALSE;
                } else {
                    if (nl != g_lmb || nr != g_rmb) handle_mouse_button(nl, nr, ie.ie_Qualifier);
                }
            }
        } else if (type == 1 || type == 2) { /* KEY_DOWN / KEY_UP */
            UBYTE rk = (UBYTE)(key & 0xFFU);
            UBYTE asc = (UBYTE)((key >> 8) & 0xFFU);
            UBYTE mod = (UBYTE)((key >> 16) & 0xFFU);
            UWORD aqual = hid_mod_to_amiga_qual(mod);
            g_cur_key_qual = aqual;
            struct InputEvent ie; wb_memset(&ie, 0, sizeof(ie));
            ie.ie_Class = IECLASS_RAWKEY;
            ie.ie_Code = (UWORD)(rk | (type == 2 ? 0x80U : 0));
            ie.ie_Qualifier = aqual;
            ie.ie_TimeMs = wb_millis();
            if (!cx_process_input(&ie)) {
                if (g_front_screen && g_front_screen != g_wb_screen && g_custom_scr_input_cb) {
                    if (type == 1 && (aqual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) &&
                        (rk == 0x37 || asc == 'm' || asc == 'M' || rk == 0x36 || asc == 'n' || asc == 'N')) {
                        handle_key_event(rk, asc, aqual, FALSE);
                    } else {
                        ULONG kcode = (ULONG)asc | ((ULONG)rk << 8) | (type == 2 ? 0x8000U : 0U);
                        g_custom_scr_input_cb(g_front_screen, (type == 1) ? 5U : 9U, g_mx, g_my, kcode, aqual);
                    }
                } else {
                    handle_key_event(ie.ie_Code & 0x7FU, asc, ie.ie_Qualifier, type == 2);
                }
            }
        }
    }
    if (moved) {
        if (g_menu_open) {
            int pm = g_sel_menu, pi = g_sel_item, ps = g_sel_sub;
            update_menu_hover(scr, g_mx, g_my);
            if (pm == g_sel_menu && pi == g_sel_item && ps == g_sel_sub) {
                restore_pointer_under();
                intuition_draw_pointer(g_busy);
                gfx_present();
            }
        } else if (g_drag_mode == DRAG_GAD_SLIDER && g_active_gad && g_drag_win) {
            gt_gadget_ext_t *sex = gt_find_ext(g_active_gad);
            update_slider_val(g_drag_win, g_active_gad, g_mx);
            intuition_redraw_window(g_drag_win);
            gfx_present();
            intuition_post_msg(g_drag_win, IDCMP_GADGETUP, g_active_gad->GadgetID, (UWORD)(sex ? sex->gt_Value : 0), g_active_gad);
        } else if (g_drag_mode == DRAG_VSCROLL && g_drag_win) {
            LONG th = g_drag_win->BaseBorderTop ? g_drag_win->BaseBorderTop : (g_drag_win->BorderTop ? g_drag_win->BorderTop : 20);
            LONG bl_b = g_drag_win->BaseBorderBottom ? g_drag_win->BaseBorderBottom : g_drag_win->BorderBottom;
            LONG bh = g_drag_win->Height - th - bl_b;
            if (bh > 32) {
                ULONG body = g_drag_win->VScrollInfo.VertBody ? g_drag_win->VScrollInfo.VertBody : MAXBODY;
                LONG inner = bh - 28 - 4;
                LONG kh = (LONG)((ULONG)inner * body / MAXBODY);
                if (kh < 14) kh = 14;
                if (kh > inner) kh = inner;
                LONG travel = inner - kh;
                LONG rel = g_my - (g_drag_win->TopEdge + th);
                LONG p = (travel > 0) ? (((rel - 2 - g_scroll_grab_off) * (LONG)MAXPOT) / travel) : 0;
                g_drag_win->VScrollInfo.VertPot = (UWORD)(p < 0 ? 0 : (p > (LONG)MAXPOT ? MAXPOT : p));
                intuition_sync_auto_scroll(g_drag_win);
                intuition_post_msg(g_drag_win, IDCMP_MOUSEMOVE, 0, g_cur_key_qual, NULL);
                intuition_redraw_window(g_drag_win);
                gfx_present();
            }
        } else if (g_drag_mode == DRAG_HSCROLL && g_drag_win) {
            LONG bl_l = g_drag_win->BaseBorderLeft ? g_drag_win->BaseBorderLeft : g_drag_win->BorderLeft;
            LONG bl_r = g_drag_win->BaseBorderRight ? g_drag_win->BaseBorderRight : g_drag_win->BorderRight;
            LONG bw = g_drag_win->Width - bl_l - bl_r;
            if (bw > 32) {
                ULONG body = g_drag_win->HScrollInfo.HorizBody ? g_drag_win->HScrollInfo.HorizBody : MAXBODY;
                LONG inner = bw - 28 - 4;
                LONG kw = (LONG)((ULONG)inner * body / MAXBODY);
                if (kw < 14) kw = 14;
                if (kw > inner) kw = inner;
                LONG travel = inner - kw;
                LONG rel = g_mx - (g_drag_win->LeftEdge + bl_l);
                LONG p = (travel > 0) ? (((rel - 2 - g_scroll_grab_off) * (LONG)MAXPOT) / travel) : 0;
                g_drag_win->HScrollInfo.HorizPot = (UWORD)(p < 0 ? 0 : (p > (LONG)MAXPOT ? MAXPOT : p));
                intuition_sync_auto_scroll(g_drag_win);
                intuition_post_msg(g_drag_win, IDCMP_MOUSEMOVE, 0, g_cur_key_qual, NULL);
                intuition_redraw_window(g_drag_win);
                gfx_present();
            }
        } else if (g_drag_mode == DRAG_WIN_MOVE && g_drag_win) {
            LONG nx = g_drag_orig_x + (g_mx - g_drag_ox);
            LONG ny = g_drag_orig_y + (g_my - g_drag_oy);
            if (!scr->OpaqueDrag) {
                intuition_request_redraw();
                intuition_flush_redraw(FALSE);
                restore_pointer_under();
                gfx_draw_rect_xor(nx, ny, g_drag_win->Width, g_drag_win->Height);
                intuition_draw_pointer(g_busy);
                gfx_present();
            } else {
                MoveWindow(g_drag_win, nx - g_drag_win->LeftEdge, ny - g_drag_win->TopEdge);
                intuition_request_redraw();
                intuition_flush_redraw(FALSE);
            }
        } else if (g_drag_mode == DRAG_WIN_SIZE && g_drag_win) {
            LONG nw = g_drag_orig_w + (g_mx - g_drag_ox);
            LONG nh = g_drag_orig_h + (g_my - g_drag_oy);
            if (nw < g_drag_win->MinWidth) nw = g_drag_win->MinWidth;
            if (nh < g_drag_win->MinHeight) nh = g_drag_win->MinHeight;
            if (!scr->OpaqueDrag) {
                intuition_request_redraw();
                intuition_flush_redraw(FALSE);
                restore_pointer_under();
                gfx_draw_rect_xor(g_drag_win->LeftEdge, g_drag_win->TopEdge, nw, nh);
                intuition_draw_pointer(g_busy);
                gfx_present();
            } else {
                SizeWindow(g_drag_win, nw - g_drag_win->Width, nh - g_drag_win->Height);
                intuition_request_redraw();
                intuition_flush_redraw(FALSE);
            }
        } else if (g_drag_mode == DRAG_STR_SEL && g_drag_win && g_str_sel_win == g_drag_win && g_str_sel_gad) {
            struct StringInfo *si = (struct StringInfo *)g_str_sel_gad->SpecialInfo;
            if (si && si->Buffer) {
                int npos = str_x_to_pos(g_drag_win->RPort, si->Buffer, g_mx - g_str_drag_gx);
                if (npos != si->BufferPos) {
                    si->BufferPos = (WORD)npos;
                    intuition_redraw_window(g_drag_win);
                }
            }
            restore_pointer_under();
            intuition_draw_pointer(g_busy);
            gfx_present();
        } else if (g_drag_mode == DRAG_DESKTOP && g_desktop_drag_move_cb) {
            g_desktop_drag_move_cb(g_mx, g_my);
        } else {
            (void)win_chrome_handle_hover(g_mx, g_my);
            if (g_active_win && (g_active_win->Flags & WFLG_REPORTMOUSE)) {
                UWORD mqual = (UWORD)(g_cur_key_qual |
                                      (g_lmb ? IEQUALIFIER_LEFTBUTTON : 0) |
                                      (g_rmb ? IEQUALIFIER_RBUTTON : 0));
                intuition_post_msg(g_active_win, IDCMP_MOUSEMOVE, 0, mqual, NULL);
            }
            restore_pointer_under();
            intuition_draw_pointer(g_busy);
            gfx_present();
        }
    }
#endif
}

static BOOL  g_redraw_pending = FALSE;
static ULONG g_last_full_redraw_ms = 0;
static ULONG g_redraws_coalesced = 0;

void intuition_request_redraw(void) {
    if (g_redraw_pending) g_redraws_coalesced++;
    g_redraw_pending = TRUE;
}

void intuition_flush_redraw(BOOL force) {
    if (!g_redraw_pending) return;
    ULONG now = wb_millis();
    if (!force && (ULONG)(now - g_last_full_redraw_ms) < 16U) return;
    g_redraw_pending = FALSE;
    intuition_redraw_all();
    g_last_full_redraw_ms = wb_millis();
}

ULONG intuition_coalesced_count(void) {
    return g_redraws_coalesced;
}

static ULONG g_last_tick_ms = 0;
static ULONG g_last_fast_tick_ms = 0;
void intuition_process_tick(void) {
    struct Screen *scr = active_screen();
    if (g_menu_open || !scr) return;
    ULONG now = wb_millis();

    /* Fast cadence (33 ms / ~30 Hz): service window OnTick & coalesced NeedsRedraw */
    BOOL did_fast = FALSE;
    if ((ULONG)(now - g_last_fast_tick_ms) >= 33U && !g_blanked) {
        g_last_fast_tick_ms = now;
        BOOL need = FALSE;
        for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
            if (!w->IsIconified && w->OnTick) { w->OnTick(w); }
            if (w->NeedsRedraw) need = TRUE;
        }
        if (need) {
            restore_pointer_under();
            for (struct Window *w = scr->FirstWindow; w; w = w->NextWindow) {
                if (!w->IsIconified && w->NeedsRedraw) redraw_window_raw(w);
            }
            intuition_draw_pointer(g_busy);
            gfx_present();
            did_fast = TRUE;
        }
    }

    if ((ULONG)(now - g_last_tick_ms) < 500U) return;
    /* Emit IECLASS_TIMER to commodities.library brokers (Blanker, etc.) */
    struct InputEvent tie; wb_memset(&tie, 0, sizeof(tie));
    tie.ie_Class = IECLASS_TIMER;
    tie.ie_TimeMs = now;
    (void)cx_process_input(&tie);
#ifdef PFS3_FREESTANDING
    {
        extern BOOL wb_blanker_should_blank(ULONG idle_ms);
        if (!g_blanked && wb_blanker_should_blank(intuition_idle_ms())) {
            intuition_set_screen_blanked(TRUE);
        }
    }
#endif
    if (g_blanked) {
        if (g_blanker_cb) {
            struct RastPort brp = scr->RastPort;
            brp.Layer = NULL; brp.HasClip = FALSE; brp.OriginX = 0; brp.OriginY = 0;
            restore_pointer_under();
            g_blanker_cb(scr, &brp, TRUE);
            gfx_present();
        }
        g_last_tick_ms = wb_millis();
        return;
    }
    if (g_active_win && (g_active_win->IDCMPFlags & IDCMP_INTUITICKS)) {
        intuition_post_msg(g_active_win, IDCMP_INTUITICKS, 0, g_cur_key_qual, NULL);
    }
    if (!did_fast) {
        /* Update clock/RAM bar every second */
        static ULONG last_sec = 0;
        ULONG cur_sec = wb_unix_time();
        if (cur_sec != last_sec) {
            last_sec = cur_sec;
            BOOL ptr_in_bar = (g_my < (LONG)(scr->BarHeight ? scr->BarHeight : 20) + 4);
            if (ptr_in_bar) restore_pointer_under();
            draw_screen_bar(scr);
            if (ptr_in_bar) intuition_draw_pointer(g_busy);
            gfx_present();
        }
    }
    g_last_tick_ms = wb_millis();
}

struct Screen *LockPubScreen(const char *name) {
    if (!name || !name[0]) return g_wb_screen;
    for (int i = 0; i < MAX_PUB_SCREENS; i++) {
        if (g_pub_screens[i].scr && pub_str_eq(g_pub_screens[i].name, name)) {
            return g_pub_screens[i].scr;
        }
    }
    if (g_wb_screen && pub_str_eq(name, "Workbench")) return g_wb_screen;
    return NULL;
}

void UnlockPubScreen(const char *name, struct Screen *scr) {
    (void)name; (void)scr;
}

APTR GetScreenDrawInfo(struct Screen *scr) {
    if (!scr) return NULL;
    struct DrawInfo *di = (struct DrawInfo *)wb_zalloc(sizeof(struct DrawInfo));
    if (di) {
        di->dri_Version = 2;
        di->dri_NumPens = 12;
        di->dri_Pens = g_dri_pens;
        di->dri_Font = scr->sc_TextFont ? scr->sc_TextFont : g_default_font;
        di->dri_Depth = 8;
    }
    return di;
}

void FreeScreenDrawInfo(struct Screen *scr, APTR dri) {
    (void)scr;
    if (dri) wb_free(dri);
}

ULONG SetGadgetAttrsA(struct Gadget *gad, struct Window *win, APTR req, const struct TagItem *tags) {
    if (!gad || !tags) return 0;
    if (boopsi_is_object((CONST_APTR)gad)) {
        return SetAttrsA((APTR)gad, tags);
    }
    GT_SetGadgetAttrsA(gad, win, req, tags);
    return 1;
}

BOOL intuition_has_userport_windows(void) {
    struct Screen *s = active_screen();
    int guard = 0;
    while (s && guard++ < 64) {
        for (struct Window *w = s->FirstWindow; w; w = w->NextWindow) {
            if (w->UserPort) return TRUE;
        }
        s = s->NextScreen;
    }
    return FALSE;
}

void intuition_close_sig_window(ULONG sigSet) {
#ifdef PFS3_FREESTANDING
    if (!sigSet) return;
    if (g_active_win && g_active_win->UserPort &&
        (sigSet & (1UL << g_active_win->UserPort->mp_SigBit))) {
        intuition_post_msg(g_active_win, IDCMP_CLOSEWINDOW, 0, 0, NULL);
        return;
    }
    struct Screen *s = active_screen();
    int guard = 0;
    while (s && guard++ < 64) {
        for (struct Window *w = s->FirstWindow; w; w = w->NextWindow) {
            if (w->UserPort && (sigSet & (1UL << w->UserPort->mp_SigBit))) {
                intuition_post_msg(w, IDCMP_CLOSEWINDOW, 0, 0, NULL);
                return;
            }
        }
        s = s->NextScreen;
    }
    if (g_active_win && g_active_win->OnEvent) {
        intuition_post_msg(g_active_win, IDCMP_CLOSEWINDOW, 0, 0, NULL);
    }
#else
    (void)sigSet;
#endif
}

void intuition_close_port_window(struct MsgPort *mp) {
#ifdef PFS3_FREESTANDING
    if (!mp) return;
    if (g_active_win && g_active_win->UserPort == mp) {
        intuition_post_msg(g_active_win, IDCMP_CLOSEWINDOW, 0, 0, NULL);
        return;
    }
    struct Screen *s = active_screen();
    int guard = 0;
    while (s && guard++ < 64) {
        for (struct Window *w = s->FirstWindow; w; w = w->NextWindow) {
            if (w->UserPort == mp) {
                intuition_post_msg(w, IDCMP_CLOSEWINDOW, 0, 0, NULL);
                return;
            }
        }
        s = s->NextScreen;
    }
#else
    (void)mp;
#endif
}

BOOL ModifyIDCMP(struct Window *win, ULONG flags) {
    if (!win) return FALSE;
    win->IDCMPFlags = flags;
#ifdef PFS3_FREESTANDING
    if (flags != 0 && !win->UserPort) {
        win->UserPort = exec_create_port(NULL, 0);
    } else if (flags == 0 && win->UserPort) {
        StripIntuiMessages(win->UserPort, win);
        exec_delete_port(win->UserPort);
        win->UserPort = NULL;
    }
#endif
    return TRUE;
}

struct Screen *OpenScreen(const struct NewScreen *ns) {
    const struct TagItem *ext = NULL;
    if (ns && (ns->Type & 0x0040U /* NS_EXTENDED */)) {
        ext = *(const struct TagItem * const *)((const uint8_t *)ns + sizeof(struct NewScreen));
    }
    return OpenScreenTagList(ns, ext);
}

struct Window *OpenWindow(const struct NewWindow *nw) {
    const struct TagItem *ext = NULL;
    if (nw && (nw->Flags & 0x00040000U /* WFLG_NW_EXTENDED */)) {
        ext = *(const struct TagItem * const *)((const uint8_t *)nw + sizeof(struct NewWindow));
    }
    return OpenWindowTagList(nw, ext);
}

BOOL intuition_is_internal_rp(const struct RastPort *rp) {
    if (!rp) return FALSE;
    struct Screen *s = g_front_screen ? g_front_screen : g_wb_screen;
    for (int guard = 0; s && guard < 64; s = s->NextScreen, guard++) {
        if (rp == &s->RastPort) return TRUE;
        for (struct Window *w = s->FirstWindow; w; w = w->NextWindow) {
            if (rp == w->RPort) return TRUE;
            if (w->WLayer && rp == w->WLayer->rp) return TRUE;
        }
    }
    return FALSE;
}

/* ==================== Additional NDK 3.1/3.2 Intuition APIs ==================== */
UWORD AddGList(struct Window *win, struct Gadget *gad, ULONG pos, LONG numGad, APTR requester) {
    (void)requester;
    if (!win || !gad) return 0;
    struct Gadget *tail = gad;
    LONG added = 1;
    while (tail->NextGadget && (numGad < 0 || added < numGad)) { tail = tail->NextGadget; added++; }
    if (pos == 0 || !win->FirstGadget) {
        tail->NextGadget = win->FirstGadget;
        win->FirstGadget = gad;
        return 0;
    }
    struct Gadget *p = win->FirstGadget;
    UWORD idx = 1;
    while (p->NextGadget && (ULONG)idx < pos) { p = p->NextGadget; idx++; }
    tail->NextGadget = p->NextGadget;
    p->NextGadget = gad;
    return idx;
}

UWORD AddGadget(struct Window *win, struct Gadget *gad, ULONG pos) {
    return AddGList(win, gad, pos, 1, NULL);
}

UWORD RemoveGList(struct Window *win, struct Gadget *gad, LONG numGad) {
    if (!win || !gad || !win->FirstGadget) return (UWORD)-1;
    UWORD idx = 0;
    struct Gadget *prev = NULL, *cur = win->FirstGadget;
    while (cur && cur != gad) { prev = cur; cur = cur->NextGadget; idx++; }
    if (!cur) return (UWORD)-1;
    struct Gadget *end = cur;
    LONG n = 1;
    while (end && (numGad < 0 || n < numGad)) { end = end->NextGadget; n++; }
    struct Gadget *after = end ? end->NextGadget : NULL;
    if (prev) prev->NextGadget = after;
    else win->FirstGadget = after;
    if (end) end->NextGadget = NULL;
    return idx;
}

UWORD RemoveGadget(struct Window *win, struct Gadget *gad) {
    return RemoveGList(win, gad, 1);
}

void RefreshGadgets(struct Gadget *gad, struct Window *win, APTR req) {
    RefreshGList(gad, win, req, -1);
}

void OnGadget(struct Gadget *gad, struct Window *win, APTR req) {
    (void)req;
    if (gad) { gad->Flags &= ~GFLG_DISABLED; if (win) intuition_redraw_window(win); }
}

void OffGadget(struct Gadget *gad, struct Window *win, APTR req) {
    (void)req;
    if (gad) { gad->Flags |= GFLG_DISABLED; if (win) intuition_redraw_window(win); }
}

BOOL ActivateGadget(struct Gadget *gad, struct Window *win, APTR req) {
    (void)req;
    if (!gad || !win || (gad->Flags & GFLG_DISABLED)) return FALSE;
    if (is_str_gadget(gad, NULL)) {
        win->ActiveStrGadget = gad;
        intuition_redraw_window(win);
        return TRUE;
    }
    return FALSE;
}

void NewModifyProp(struct Gadget *gad, struct Window *win, APTR req, ULONG flags,
                   ULONG hpot, ULONG vpot, ULONG hbody, ULONG vbody, LONG numGad) {
    (void)req; (void)numGad;
    if (!gad || !gad->SpecialInfo) return;
    struct PropInfo *pi = (struct PropInfo *)gad->SpecialInfo;
    pi->Flags = (UWORD)flags;
    pi->HorizPot = (UWORD)hpot;
    pi->VertPot = (UWORD)vpot;
    pi->HorizBody = (UWORD)hbody;
    pi->VertBody = (UWORD)vbody;
    if (win) intuition_redraw_window(win);
}

void ModifyProp(struct Gadget *gad, struct Window *win, APTR req, ULONG flags,
                ULONG hpot, ULONG vpot, ULONG hbody, ULONG vbody) {
    NewModifyProp(gad, win, req, flags, hpot, vpot, hbody, vbody, 1);
}

BOOL WindowLimits(struct Window *win, LONG minw, LONG minh, ULONG maxw, ULONG maxh) {
    if (!win) return FALSE;
    if (minw > 0) win->MinWidth = (WORD)minw;
    if (minh > 0) win->MinHeight = (WORD)minh;
    if (maxw > 0) win->MaxWidth = (UWORD)maxw;
    if (maxh > 0) win->MaxHeight = (UWORD)maxh;
    return TRUE;
}

void MoveWindowInFrontOf(struct Window *win, struct Window *behindWin) {
    if (!win || !behindWin || win == behindWin || !win->WScreen) return;
    struct Screen *scr = win->WScreen;
    if (scr->FirstWindow == win) scr->FirstWindow = win->NextWindow;
    else {
        for (struct Window *p = scr->FirstWindow; p; p = p->NextWindow) {
            if (p->NextWindow == win) { p->NextWindow = win->NextWindow; break; }
        }
    }
    if (scr->FirstWindow == behindWin) { win->NextWindow = behindWin; scr->FirstWindow = win; }
    else {
        for (struct Window *p = scr->FirstWindow; p; p = p->NextWindow) {
            if (p->NextWindow == behindWin) { win->NextWindow = behindWin; p->NextWindow = win; break; }
        }
    }
    if (win->WLayer) UpfrontLayer(0, win->WLayer);
}

void ReportMouse(LONG flag, struct Window *win) {
    if (!win) return;
    if (flag) win->Flags |= WFLG_REPORTMOUSE;
    else win->Flags &= ~WFLG_REPORTMOUSE;
}

void SetPointer(struct Window *win, UWORD *ptr, LONG height, LONG width, LONG xOffset, LONG yOffset) {
    if (!win) return;
    win->Pointer   = ptr;
    win->PtrHeight = (BYTE)height;
    win->PtrWidth  = (BYTE)width;
    win->XOffset   = (BYTE)xOffset;
    win->YOffset   = (BYTE)yOffset;
}

void ClearPointer(struct Window *win) {
    SetPointer(win, NULL, 0, 0, 0, 0);
    g_busy = FALSE;
}

void SetWindowPointerA(struct Window *win, const struct TagItem *tags) {
    const struct TagItem *t = tags;
    int guard = 0;
    while (t && guard++ < 64) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == (TAG_USER + 99U + 0x33U)) { /* WA_BusyPointer */
            g_busy = t->ti_Data ? TRUE : FALSE;
        } else if (t->ti_Tag == (TAG_USER + 99U + 0x31U) && win) { /* WA_Pointer */
            win->Pointer = (UWORD *)(uintptr_t)t->ti_Data;
        }
        t++;
    }
}
void ScreenToBack(struct Screen *scr) {
    if (!scr) return;
    screen_append(scr);
    sync_bases_now();
    intuition_redraw_all();
    gfx_present();
}
BOOL WBenchToFront(void) {
    if (g_wb_screen) ScreenToFront(g_wb_screen);
    else intuition_redraw_all();
    return TRUE;
}
BOOL WBenchToBack(void) {
    if (g_wb_screen) ScreenToBack(g_wb_screen);
    return TRUE;
}
ULONG OpenWorkBench(void) { return (ULONG)(uintptr_t)g_wb_screen; }
BOOL CloseWorkBench(void) { return TRUE; }

void DrawImage(struct RastPort *rp, struct Image *img, LONG leftOffset, LONG topOffset) {
    if (!rp || !img) return;
    for (struct Image *cur = img; cur; cur = cur->NextImage) {
        if (cur->Width <= 0 || cur->Height <= 0 || !cur->ImageData) continue;
        LONG dx = leftOffset + cur->LeftEdge;
        LONG dy = topOffset + cur->TopEdge;
        LONG w = (LONG)cur->Width;
        LONG h = (LONG)cur->Height;
        if (cur->Depth == 32) {
            gfx_blit_argb_alpha(rp, dx, dy, w, h, (const ULONG *)cur->ImageData, w);
            gfx_invalidate_rect(rp->OriginX + dx, rp->OriginY + dy, w, h);
            continue;
        }
        LONG depth = (LONG)cur->Depth;
        if (depth < 0) continue;
        if (depth > 8) depth = 8;
        UBYTE mask = (UBYTE)(cur->PlanePick | cur->PlaneOnOff);
        LONG max_bit = 0;
        while (max_bit < 8 && (mask >> max_bit)) max_bit++;
        if (max_bit == 0) max_bit = 1;
        ULONG pal_cnt = 1UL << max_bit;
        ULONG pal[256];
        for (ULONG p = 0; p < pal_cnt; p++) pal[p] = gfx_pen_to_argb(rp, p);

        LONG row_words = (w + 15) >> 4;
        LONG plane_words = row_words * h;
        ULONG sbuf[512];
        ULONG px_cnt = (ULONG)w * (ULONG)h;
        ULONG *buf = (px_cnt <= 512U) ? sbuf : (ULONG *)wb_malloc(px_cnt * sizeof(ULONG));
        if (!buf) continue;
        const UWORD *src = (const UWORD *)cur->ImageData;
        for (LONG y = 0; y < h; y++) {
            LONG row_base = y * row_words;
            ULONG *dst_row = buf + y * w;
            for (LONG x = 0; x < w; x++) {
                ULONG pen = 0;
                LONG p_idx = 0;
                UWORD bit_mask = (UWORD)(1U << (15 - (x & 15)));
                LONG word_off = row_base + (x >> 4);
                for (LONG bit = 0; bit < max_bit; bit++) {
                    if (cur->PlanePick & (1U << bit)) {
                        if (p_idx < depth) {
                            if (src[p_idx * plane_words + word_off] & bit_mask) {
                                pen |= (1UL << bit);
                            }
                            p_idx++;
                        }
                    } else if (cur->PlaneOnOff & (1U << bit)) {
                        pen |= (1UL << bit);
                    }
                }
                dst_row[x] = pal[pen];
            }
        }
        gfx_blit_argb_opaque(rp, dx, dy, w, h, buf, w);
        gfx_invalidate_rect(rp->OriginX + dx, rp->OriginY + dy, w, h);
        if (buf != sbuf) wb_free(buf);
    }
}

#if defined(__m68k__)
#include <stddef.h>
_Static_assert(offsetof(struct Window, WScreen) == 46, "NDK Window.WScreen");
_Static_assert(offsetof(struct Window, RPort) == 50, "NDK Window.RPort");
_Static_assert(offsetof(struct Window, BorderLeft) == 54, "NDK Window.BorderLeft");
_Static_assert(offsetof(struct Window, FirstGadget) == 62, "NDK Window.FirstGadget");
_Static_assert(offsetof(struct Window, IDCMPFlags) == 82, "NDK Window.IDCMPFlags");
_Static_assert(offsetof(struct Window, UserPort) == 86, "NDK Window.UserPort");
_Static_assert(offsetof(struct Window, UserData) == 120, "NDK Window.UserData");
_Static_assert(offsetof(struct Window, WLayer) == 124, "NDK Window.WLayer");
_Static_assert(offsetof(struct Window, IFont) == 128, "NDK Window.IFont");
_Static_assert(offsetof(struct Screen, Font) == 40, "NDK Screen.Font");
_Static_assert(offsetof(struct Screen, ViewPort) == 44, "NDK Screen.ViewPort");
_Static_assert(offsetof(struct Screen, RastPort) == 84, "NDK Screen.RastPort");
_Static_assert(offsetof(struct Screen, BitMap) == 184, "NDK Screen.BitMap");
_Static_assert(offsetof(struct Screen, LayerInfo) == 224, "NDK Screen.LayerInfo");
_Static_assert(sizeof(struct RastPort) == 100, "NDK sizeof(RastPort)");
_Static_assert(sizeof(struct Gadget) == 44, "NDK sizeof(Gadget)");
_Static_assert(sizeof(struct Image) == 20, "NDK sizeof(Image)");
_Static_assert(sizeof(struct StringInfo) == 36, "NDK sizeof(StringInfo)");
_Static_assert(offsetof(struct StringInfo, LongInt) == 28, "NDK StringInfo.LongInt");
_Static_assert(sizeof(struct Menu) == 30, "NDK sizeof(Menu)");
_Static_assert(sizeof(struct DrawInfo) == 50, "NDK sizeof(DrawInfo)");
_Static_assert(sizeof(struct ViewPort) == 40, "NDK sizeof(ViewPort)");
_Static_assert(offsetof(struct FileRequester, fr_File) == 4, "NDK FileRequester.fr_File");
_Static_assert(offsetof(struct FileRequester, fr_Drawer) == 8, "NDK FileRequester.fr_Drawer");
_Static_assert(offsetof(struct FileRequester, fr_Pattern) == 52, "NDK FileRequester.fr_Pattern");
_Static_assert(offsetof(struct FontRequester, fo_Attr) == 8, "NDK FontRequester.fo_Attr");
_Static_assert(offsetof(struct FontRequester, fo_DrawMode) == 18, "NDK FontRequester.fo_DrawMode");
_Static_assert(offsetof(struct ScreenModeRequester, sm_DisplayID) == 0, "NDK ScreenModeRequester.sm_DisplayID");
#endif

void DrawImageState(struct RastPort *rp, struct Image *img, LONG leftOffset, LONG topOffset, ULONG state, struct DrawInfo *dri) {
    (void)state; (void)dri;
    DrawImage(rp, img, leftOffset, topOffset);
}

void DrawBorder(struct RastPort *rp, const struct Border *b, LONG leftOffset, LONG topOffset) {
    if (!rp) return;
    for (; b; b = b->NextBorder) {
        if (!b->XY || b->Count < 2) continue;
        ULONG col = gfx_pen_to_argb(rp, b->FrontPen);
        LONG bx = leftOffset + b->LeftEdge, by = topOffset + b->TopEdge;
        for (int i = 0; i + 1 < b->Count; i++) {
            gfx_draw_line_argb(rp, bx + b->XY[i*2], by + b->XY[i*2+1],
                               bx + b->XY[(i+1)*2], by + b->XY[(i+1)*2+1], col);
        }
    }
}

void PrintIText(struct RastPort *rp, const struct IntuiText *it, LONG left, LONG top) {
    if (!rp) return;
    for (; it; it = it->NextText) {
        if (!it->IText) continue;
        ULONG fg = gfx_pen_to_argb(rp, it->FrontPen);
        ULONG bg = gfx_pen_to_argb(rp, it->BackPen);
        gfx_draw_text_argb(rp, left + it->LeftEdge, top + it->TopEdge + (rp->TxBaseline ? rp->TxBaseline : 8),
                           it->IText, -1, fg, bg, (it->DrawMode & JAM2) != 0);
    }
}

LONG IntuiTextLength(const struct IntuiText *it) {
    if (!it || !it->IText) return 0;
    struct RastPort *rp = g_wb_screen ? &g_wb_screen->RastPort : NULL;
    return (LONG)TextLength(rp, it->IText, (ULONG)wb_strlen(it->IText));
}

void CurrentTime(ULONG *seconds, ULONG *micros) {
    ULONG ep = wb_unix_time();
    if (seconds) *seconds = ep > 252460800U ? (ep - 252460800U) : 0U;
    if (micros) *micros = (wb_millis() % 1000U) * 1000U;
}

BOOL DoubleClick(ULONG ss, ULONG sm, ULONG cs, ULONG cm) {
    if (cs < ss) return FALSE;
    ULONG dms = (cs - ss) * 1000U;
    if (cm >= sm) dms += (cm - sm) / 1000U;
    else dms -= (sm - cm) / 1000U;
    return dms <= (ULONG)g_dblclick_ms;
}

ULONG LockIBase(ULONG dontknow) { (void)dontknow; return ++g_ib_lock; }
void UnlockIBase(ULONG ibLock) { (void)ibLock; if (g_ib_lock > 0) g_ib_lock--; }

typedef struct {
    req_state_t rs;
    ULONG magic;
    char body_buf[512];
    struct Gadget gads[4];
    struct IntuiText gtxt[4];
} easy_req_ctx_t;

void intuition_free_easy_req(struct Window *win) {
    if (!win || win->OnRedraw != req_draw || !win->UserData) return;
    easy_req_ctx_t *ctx = (easy_req_ctx_t *)win->UserData;
    if (ctx->magic != 0x45525143UL) return;
    ctx->magic = 0;
    win->UserData = NULL;
    CloseWindow(win);
    for (int i = 0; i < ctx->rs.nbtns; i++) gt_free_ext(&ctx->gads[i]);
    wb_free(ctx);
}

struct Window *BuildEasyRequestArgs(struct Window *parent, const struct EasyStruct *es, ULONG idcmp, const APTR args) {
    (void)parent; (void)idcmp;
    struct Screen *scr = active_screen();
    if (!es || !scr) return NULL;
    easy_req_ctx_t *ctx = (easy_req_ctx_t *)wb_zalloc(sizeof(easy_req_ctx_t));
    if (!ctx) return NULL;
    ctx->magic = 0x45525143UL;
    format_easy_body(ctx->body_buf, sizeof(ctx->body_buf), es->es_TextFormat ? es->es_TextFormat : "", args);
    ctx->rs.body = ctx->body_buf;
    const char *gf = es->es_GadgetFormat ? es->es_GadgetFormat : "OK";
    while (*gf && ctx->rs.nbtns < 4) {
        const char *bar = wb_strchr(gf, '|');
        size_t l = bar ? (size_t)(bar - gf) : wb_strlen(gf);
        if (l > 23) l = 23;
        wb_memcpy(ctx->rs.btns[ctx->rs.nbtns], gf, l);
        ctx->rs.btns[ctx->rs.nbtns][l] = 0;
        ctx->rs.nbtns++;
        if (!bar) break;
        gf = bar + 1;
    }
    int lines = 1;
    for (const char *p = ctx->rs.body; *p; p++) if (*p == '\n') lines++;
    WORD w = 380, h = (WORD)(68 + lines * 14);
    if (h < 108) h = 108;
    for (int i = 0; i < ctx->rs.nbtns; i++) {
        ctx->gtxt[i].IText = ctx->rs.btns[i];
        ctx->gads[i].LeftEdge = (WORD)(16 + i * ((w - 32) / ctx->rs.nbtns));
        ctx->gads[i].TopEdge = (WORD)(h - 32);
        ctx->gads[i].Width = (WORD)(((w - 32) / ctx->rs.nbtns) - 10);
        ctx->gads[i].Height = 20;
        ctx->gads[i].GadgetText = &ctx->gtxt[i];
        gt_gadget_ext_t *gex = gt_ensure_ext(&ctx->gads[i]);
        if (gex) gex->gt_Kind = BUTTON_KIND;
        ctx->gads[i].GadgetID = (UWORD)((i == ctx->rs.nbtns - 1) ? 0 : (i + 1));
        if (i + 1 < ctx->rs.nbtns) ctx->gads[i].NextGadget = &ctx->gads[i + 1];
    }
    struct TagItem tags[] = {
        { WA_CustomScreen, (IPTR)(uintptr_t)scr },
        { WA_Left, (ULONG)((scr->Width - w) / 2) },
        { WA_Top,  (ULONG)((scr->Height - h) / 2) },
        { WA_Width, (ULONG)w }, { WA_Height, (ULONG)h },
        { WA_Title, (ULONG)(uintptr_t)(es->es_Title ? es->es_Title : "AmI x64 v0.7 Request") },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (ULONG)(uintptr_t)(ctx->rs.nbtns ? &ctx->gads[0] : NULL) },
        { WA_UserData, (ULONG)(uintptr_t)ctx },
        { TAG_DONE, 0 }
    };
    struct Window *rw = OpenWindowTagList(NULL, tags);
    if (!rw) {
        for (int i = 0; i < ctx->rs.nbtns; i++) gt_free_ext(&ctx->gads[i]);
        wb_free(ctx);
        return NULL;
    }
    rw->OnRedraw = req_draw; rw->OnEvent = req_ev; rw->OnClose = req_close;
    ActivateWindow(rw);
    intuition_redraw_all();
    return rw;
}

LONG SysReqHandler(struct Window *win, ULONG *idcmpPtr, BOOL waitInput) {
    (void)idcmpPtr;
    if (!win || !win->UserData) return -1;
    easy_req_ctx_t *ctx = (easy_req_ctx_t *)win->UserData;
    if (waitInput && !ctx->rs.done) {
        intuition_poll_input();
        intuition_process_tick();
    }
    if (ctx->rs.done) return ctx->rs.result;
    return -2;
}

BOOL ResetMenuStrip(struct Window *win, struct Menu *menu) {
    return SetMenuStrip(win, menu);
}

void ShowWindow(struct Window *win) { UniconifyWindow(win); }
void HideWindow(struct Window *win) { IconifyWindow(win); }
void TimedDisplayBeep(ULONG level) { (void)level; DisplayBeep(NULL); }

static void sync_bases_now(void) {
#ifdef PFS3_FREESTANDING
    ULONG sec = 0, usec = 0;
    CurrentTime(&sec, &usec);
    struct Screen *fs = active_screen();
    exec_sync_lib_bases(g_active_win, fs, fs,
                        (WORD)g_mx, (WORD)g_my, sec, usec, g_default_font,
                        fs ? fs->Width : (WORD)1024, fs ? fs->Height : (WORD)768);
#endif
}

APTR ViewAddress(void) {
    struct Screen *s = active_screen();
    return s ? (APTR)&s->ViewPort : NULL;
}

struct ViewPort *ViewPortAddress(struct Window *win) {
    return (win && win->WScreen) ? &win->WScreen->ViewPort : NULL;
}

BOOL GetScreenData(APTR buffer, UWORD size, UWORD type, struct Screen *screen) {
    struct Screen *s = ((type == 0x000FU /* CUSTOMSCREEN */) && screen) ? screen : g_wb_screen;
    if (!buffer || !s || size == 0) return FALSE;
    size_t n = size < sizeof(struct Screen) ? (size_t)size : sizeof(struct Screen);
    wb_memcpy(buffer, s, n);
    return TRUE;
}

struct Screen *GetDefaultPubScreen(STRPTR nameBuffer) {
    if (nameBuffer) wb_strcpy(nameBuffer, "Workbench");
    return g_wb_screen;
}

ULONG DoGadgetMethodA(struct Gadget *gad, struct Window *win, APTR req, APTR message) {
    (void)win; (void)req;
    if (!gad || !message) return 0;
    if ((gad->GadgetType & 7U) == GTYP_CUSTOMGADGET) {
        return DoMethodA((Object *)gad, (Msg)message);
    }
    return 0;
}

APTR AllocRemember(struct Remember **key, ULONG size, ULONG flags) {
    (void)flags;
    if (!key || size == 0) return NULL;
    struct Remember *node = (struct Remember *)wb_zalloc(sizeof(struct Remember));
    if (!node) return NULL;
    node->Memory = (UBYTE *)wb_zalloc(size);
    if (!node->Memory) { wb_free(node); return NULL; }
    node->RememberSize = size;
    node->NextRemember = *key;
    *key = node;
    return node->Memory;
}

void FreeRemember(struct Remember **key, BOOL reallyForget) {
    if (!key) return;
    struct Remember *n = *key;
    while (n) {
        struct Remember *nx = n->NextRemember;
        if (reallyForget && n->Memory) wb_free(n->Memory);
        wb_free(n);
        n = nx;
    }
    *key = NULL;
}


