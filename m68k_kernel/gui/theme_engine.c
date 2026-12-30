/* Clean-room 13-Theme Preset Engine for AmI x64 v0.7.
 * Strictly portable C11 (zero __attribute__, zero VLAs, zero 64-bit div/mod).
 * Links into .text on m68k (0 B .extrom cost) and into host tests.
 */
#include "wb_port.h"
#include "intuition/intuition.h"

typedef struct theme_spec {
    const char *slug;
    const char *name;
    int   style;
    UBYTE bevel;
    UBYTE glyph;
    UBYTE spacing;
    UBYTE flags;        /* bit0=grad, bit1=prop3d, bit2=lbl3d, bit3=look3d */
    UBYTE chrome_style;
    UBYTE button_style;
    int   desktop_pattern;
    ULONG palette[8];
    ULONG title_active_top;
    ULONG title_active_bot;
    ULONG title_inactive;
    ULONG title_text_active;
    ULONG title_text_inactive;
    ULONG menu_bg;
    ULONG menu_fg;
    ULONG menu_hi_bg;
    ULONG menu_hi_fg;
    ULONG desktop_bg;
    ULONG desktop_pat_c1;
} theme_spec_t;

#define TF_GRAD  0x01U
#define TF_PROP  0x02U
#define TF_LBL   0x04U
#define TF_3D    0x08U

static const theme_spec_t g_themes[THEME_COUNT] = {
    /* 0: Workbench 1.3 (classic Amiga blue/white/orange/black) */
    { "wb13", "Workbench 1.3", 0, 0, 1, 0, 0,
      CHROME_AMIGA, 1, 0,
      { 0xFF0055AAU, 0xFFFFFFFFU, 0xFF000022U, 0xFFFF8800U,
        0xFF0055AAU, 0xFF2277CCU, 0xFFDD6600U, 0xFFFFFFFFU },
      0xFFFFFFFFU, 0xFFFFFFFFU, 0xFF0055AAU, 0xFF0055AAU, 0xFFFFFFFFU,
      0xFFFFFFFFU, 0xFF0055AAU, 0xFFFF8800U, 0xFF000022U,
      0xFF0055AAU, 0xFF0055AAU },

    /* 1: Workbench 2.0 (classic 4-color grey/white/black/blue) */
    { "wb20", "Workbench 2.0", 0, 2, 0, 0, TF_3D,
      CHROME_AMIGA, 0, 0,
      { 0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF6688BBU,
        0xFF888888U, 0xFFCCCCCCU, 0xFF446699U, 0xFF000000U },
      0xFF6688BBU, 0xFF6688BBU, 0xFFAAAAAAU, 0xFFFFFFFFU, 0xFF000000U,
      0xFFFFFFFFU, 0xFF000000U, 0xFF6688BBU, 0xFFFFFFFFU,
      0xFFAAAAAAU, 0xFFAAAAAAU },

    /* 2: Workbench 3.1 / 3.2 (default refined OS 3.2 look) */
    { "wb31", "Workbench 3.1/3.2", 1, 2, 0, 1, TF_GRAD | TF_PROP | TF_3D,
      CHROME_AMIGA, 0, 1,
      { 0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF6688BBU,
        0xFF7B7B7BU, 0xFFD0D0D0U, 0xFF4B70A8U, 0xFF1A2028U },
      0xFF7E9ECDU, 0xFF5375A8U, 0xFFAAAAAAU, 0xFFFFFFFFU, 0xFF222222U,
      0xFFF2F2F2U, 0xFF000000U, 0xFF5A7FB4U, 0xFFFFFFFFU,
      0xFFAAAAAAU, 0xFF9EA2A8U },

    /* 3: Workbench 4 (AmigaOS 4 glossy sapphire/silver) */
    { "wb4", "Workbench 4", 1, 2, 0, 2, TF_GRAD | TF_PROP | TF_LBL | TF_3D,
      CHROME_WB4, 0, 2,
      { 0xFFC8CCD4U, 0xFF101824U, 0xFFF4F6F9U, 0xFF2C62B8U,
        0xFF8C96A6U, 0xFFE4E8EEU, 0xFF1A428AU, 0xFF121C2AU },
      0xFF4B84D8U, 0xFF1C4692U, 0xFFB8C0CCU, 0xFFFFFFFFU, 0xFF3A4454U,
      0xFFE8ECF2U, 0xFF101824U, 0xFF2C62B8U, 0xFFFFFFFFU,
      0xFF3F5B82U, 0xFF344C6EU },

    /* 4: Mac OS 7 (System 7 Platinum pinstripes & monochrome crispness) */
    { "mac7", "Mac OS 7", 0, 0, 1, 1, 0,
      CHROME_MAC7, 1, 1,
      { 0xFFDDDDDDU, 0xFF000000U, 0xFFFFFFFFU, 0xFF333333U,
        0xFF999999U, 0xFFEEEEEEU, 0xFF000000U, 0xFF000000U },
      0xFFFFFFFFU, 0xFFE8E8E8U, 0xFFFFFFFFU, 0xFF000000U, 0xFF777777U,
      0xFFFFFFFFU, 0xFF000000U, 0xFF000000U, 0xFFFFFFFFU,
      0xFFCCCCCCU, 0xFF999999U },

    /* 5: Mac OS X Aqua (pinstripe silver, glossy gel blue, traffic lights) */
    { "aqua", "Mac OS X Aqua", 1, 2, 0, 2, TF_GRAD | TF_PROP | TF_3D,
      CHROME_MAC_AQUA, 2, 1,
      { 0xFFEBEBEBU, 0xFF181818U, 0xFFFFFFFFU, 0xFF2E7CE8U,
        0xFFA8B0BCU, 0xFFF5F5F5U, 0xFF1B5FB8U, 0xFF222222U },
      0xFFF2F2F2U, 0xFFD2D4D8U, 0xFFECECECU, 0xFF181818U, 0xFF7A7A7AU,
      0xFFF6F6F6U, 0xFF181818U, 0xFF2E7CE8U, 0xFFFFFFFFU,
      0xFF3B6EA5U, 0xFF2A578AU },

    /* 6: Mac OS Current (Sequoia/Sonoma light flat frosted chrome) */
    { "macos", "Mac OS Current", 2, 0, 1, 3, TF_GRAD,
      CHROME_MAC_CUR, 3, 0,
      { 0xFFF5F5F7U, 0xFF1D1D1FU, 0xFFFFFFFFU, 0xFF007AFFU,
        0xFFD2D2D7U, 0xFFFBFBFDU, 0xFF0051B3U, 0xFF1D1D1FU },
      0xFFF8F8FAU, 0xFFECECEFU, 0xFFF5F5F7U, 0xFF1D1D1FU, 0xFF86868BU,
      0xFFFAFAFCU, 0xFF1D1D1FU, 0xFF007AFFU, 0xFFFFFFFFU,
      0xFF2C5D8AU, 0xFF3C74A4U },

    /* 7: Windows 95 (classic teal desktop, silver 3D chrome, navy titlebar) */
    { "win95", "Windows 95", 0, 1, 1, 0, TF_3D,
      CHROME_WIN95, 4, 0,
      { 0xFFC0C0C0U, 0xFF000000U, 0xFFFFFFFFU, 0xFF000080U,
        0xFF808080U, 0xFFDFDFDFU, 0xFF1084D0U, 0xFF000000U },
      0xFF000080U, 0xFF000080U, 0xFF808080U, 0xFFFFFFFFU, 0xFFC0C0C0U,
      0xFFC0C0C0U, 0xFF000000U, 0xFF000080U, 0xFFFFFFFFU,
      0xFF008080U, 0xFF008080U },

    /* 8: Windows XP (Luna beige, royal blue gradient, red close button) */
    { "winxp", "Windows XP", 1, 2, 0, 1, TF_GRAD | TF_PROP | TF_3D,
      CHROME_WINXP, 5, 0,
      { 0xFFECE9D8U, 0xFF000000U, 0xFFFFFFFFU, 0xFF0055E5U,
        0xFFACA899U, 0xFFF5F4EAU, 0xFF2F71CDU, 0xFF000000U },
      0xFF3C8CF8U, 0xFF0054E3U, 0xFF7A96DFU, 0xFFFFFFFFU, 0xFFD8E4F8U,
      0xFFECE9D8U, 0xFF000000U, 0xFF316AC5U, 0xFFFFFFFFU,
      0xFF3A6EA5U, 0xFF5A9BD4U },

    /* 9: Windows 11 (Fluent light Mica chrome, crisp 1px hairlines) */
    { "win11", "Windows 11", 2, 0, 1, 3, 0,
      CHROME_WIN11, 3, 0,
      { 0xFFF3F3F3U, 0xFF1B1B1BU, 0xFFFFFFFFU, 0xFF0067C0U,
        0xFFD6D6D6U, 0xFFFAFAFAU, 0xFF004E96U, 0xFF1B1B1BU },
      0xFFF3F3F3U, 0xFFF3F3F3U, 0xFFF8F8F8U, 0xFF1B1B1BU, 0xFF707070U,
      0xFFF9F9F9U, 0xFF1B1B1BU, 0xFF0067C0U, 0xFFFFFFFFU,
      0xFF1F5D99U, 0xFF4287C7U },

    /* 10: BeOS R5 (yellow left tab titlebar, light grey body) */
    { "beos", "BeOS", 0, 2, 1, 1, TF_3D,
      CHROME_BEOS, 6, 0,
      { 0xFFDCDCDCU, 0xFF000000U, 0xFFF4F4F4U, 0xFFFFCB00U,
        0xFF969696U, 0xFFEBEBEBU, 0xFF336699U, 0xFF000000U },
      0xFFFFD84AU, 0xFFFFB900U, 0xFFDCDCDCU, 0xFF000000U, 0xFF555555U,
      0xFFE8E8E8U, 0xFF000000U, 0xFF999999U, 0xFF000000U,
      0xFF336699U, 0xFF336699U },

    /* 11: NeXT PC / NeXTSTEP (architectural greyscale, pure black titlebar) */
    { "next", "NeXT PC", 0, 2, 1, 0, TF_3D,
      CHROME_NEXT, 7, 0,
      { 0xFFAAAAAAU, 0xFF000000U, 0xFFDDDDDDU, 0xFF000000U,
        0xFF555555U, 0xFFCCCCCCU, 0xFF333333U, 0xFF000000U },
      0xFF111111U, 0xFF000000U, 0xFFAAAAAAU, 0xFFFFFFFFU, 0xFF000000U,
      0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF000000U,
      0xFF555555U, 0xFF555555U },

    /* 12: GEM (Atari ST / Digital Research green desktop, bold double frames) */
    { "gem", "GEM", 0, 0, 1, 0, 0,
      CHROME_GEM, 8, 1,
      { 0xFFFFFFFFU, 0xFF000000U, 0xFFFFFFFFU, 0xFF000000U,
        0xFF888888U, 0xFFE8E8E8U, 0xFF000000U, 0xFF000000U },
      0xFFFFFFFFU, 0xFFFFFFFFU, 0xFFFFFFFFU, 0xFF000000U, 0xFF555555U,
      0xFFFFFFFFU, 0xFF000000U, 0xFF000000U, 0xFFFFFFFFU,
      0xFF55AA55U, 0xFF338833U },
};

static int g_active_theme_id = THEME_WB31;

int theme_count(void) {
    return THEME_COUNT;
}

const char *theme_get_name(int id) {
    if (id < 0 || id >= THEME_COUNT) return g_themes[THEME_WB31].name;
    return g_themes[id].name;
}

const char *theme_get_slug(int id) {
    if (id < 0 || id >= THEME_COUNT) return g_themes[THEME_WB31].slug;
    return g_themes[id].slug;
}

int theme_find_by_name(const char *name) {
    if (!name || !name[0]) return -1;
    /* Allow numeric ID "0".."12" */
    if (name[0] >= '0' && name[0] <= '9') {
        int v = wb_atoi(name);
        if (v >= 0 && v < THEME_COUNT) return v;
    }
    for (int i = 0; i < THEME_COUNT; i++) {
        if (wb_stricmp(name, g_themes[i].slug) == 0 ||
            wb_stricmp(name, g_themes[i].name) == 0) {
            return i;
        }
    }
    /* Friendly aliases */
    if (wb_stricmp(name, "wb1.3") == 0 || wb_stricmp(name, "1.3") == 0) return THEME_WB13;
    if (wb_stricmp(name, "wb2") == 0 || wb_stricmp(name, "wb2.0") == 0 || wb_stricmp(name, "2.0") == 0) return THEME_WB20;
    if (wb_stricmp(name, "wb3") == 0 || wb_stricmp(name, "wb3.1") == 0 || wb_stricmp(name, "wb3.2") == 0) return THEME_WB31;
    if (wb_stricmp(name, "wb4.0") == 0 || wb_stricmp(name, "os4") == 0 || wb_stricmp(name, "amigaos4") == 0) return THEME_WB4;
    if (wb_stricmp(name, "mac") == 0 || wb_stricmp(name, "macosx") == 0) return THEME_MAC_AQUA;
    if (wb_stricmp(name, "system7") == 0 || wb_stricmp(name, "macos7") == 0) return THEME_MAC7;
    if (wb_stricmp(name, "sequoia") == 0 || wb_stricmp(name, "sonoma") == 0 || wb_stricmp(name, "current") == 0) return THEME_MAC_CURRENT;
    if (wb_stricmp(name, "windows95") == 0 || wb_stricmp(name, "w95") == 0) return THEME_WIN95;
    if (wb_stricmp(name, "windowsxp") == 0 || wb_stricmp(name, "xp") == 0 || wb_stricmp(name, "luna") == 0) return THEME_WINXP;
    if (wb_stricmp(name, "windows11") == 0 || wb_stricmp(name, "w11") == 0 || wb_stricmp(name, "fluent") == 0) return THEME_WIN11;
    if (wb_stricmp(name, "be") == 0 || wb_stricmp(name, "haiku") == 0) return THEME_BEOS;
    if (wb_stricmp(name, "nextpc") == 0 || wb_stricmp(name, "nextstep") == 0) return THEME_NEXT;
    if (wb_stricmp(name, "atari") == 0 || wb_stricmp(name, "tos") == 0) return THEME_GEM;
    return -1;
}

BOOL theme_build_preset(int id, rx_theme_t *out) {
    if (!out) return FALSE;
    if (id < 0 || id >= THEME_COUNT) id = THEME_WB31;
    const theme_spec_t *s = &g_themes[id];
    wb_memset(out, 0, sizeof(*out));
    out->style          = s->style;
    out->bevel          = s->bevel;
    out->glyph          = s->glyph;
    out->spacing        = s->spacing;
    out->title_gradient = (s->flags & TF_GRAD) ? TRUE : FALSE;
    out->prop_3d        = (s->flags & TF_PROP) ? TRUE : FALSE;
    out->label_3d       = (s->flags & TF_LBL)  ? TRUE : FALSE;
    out->look_3d        = (s->flags & TF_3D)   ? TRUE : FALSE;
    out->simple_refresh = FALSE;
    out->wb_borderless  = (id == THEME_MAC_CURRENT || id == THEME_WIN11) ? TRUE : FALSE;
    out->win_pattern    = 0;
    out->pat_c0         = s->palette[0];
    out->pat_c1         = s->desktop_pat_c1;
    for (int i = 0; i < 8; i++) out->palette[i] = s->palette[i];
    out->theme_id            = id;
    out->chrome_style        = s->chrome_style;
    out->button_style        = s->button_style;
    out->has_ext_colors      = 1;
    out->title_active_top    = s->title_active_top;
    out->title_active_bot    = s->title_active_bot;
    out->title_inactive      = s->title_inactive;
    out->title_text_active   = s->title_text_active;
    out->title_text_inactive = s->title_text_inactive;
    out->menu_bg             = s->menu_bg;
    out->menu_fg             = s->menu_fg;
    out->menu_hi_bg          = s->menu_hi_bg;
    out->menu_hi_fg          = s->menu_hi_fg;
    out->desktop_bg          = s->desktop_bg;
    out->desktop_pat_c1      = s->desktop_pat_c1;
    out->desktop_pattern     = s->desktop_pattern;
    wb_strncpy(out->name, s->name, sizeof(out->name) - 1);
    return TRUE;
}

int theme_get_active_id(void) {
    return g_active_theme_id;
}

void theme_set_active_id(int id) {
    if (id < 0 || id >= THEME_COUNT) id = THEME_WB31;
    g_active_theme_id = id;
    rx_theme_t th;
    if (theme_build_preset(id, &th)) {
        rx_set_theme(&th);
    }
}

/* ==================== 13-Theme Chrome Renderers (.text, 0 B .extrom) ==================== */
#include "graphics/gfx.h"
#include "graphics/rastport.h"

static void te_fill_circle(struct RastPort *rp, LONG cx, LONG cy, LONG r, ULONG col) {
    for (LONG dy = -r; dy <= r; dy++) {
        for (LONG dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r * r) {
                gfx_fill_rect_argb(rp, cx + dx, cy + dy, 1, 1, col);
            }
        }
    }
}

static void te_draw_rect_outline(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, ULONG col) {
    if (w <= 0 || h <= 0) return;
    gfx_fill_rect_argb(rp, x, y, w, 1, col);
    gfx_fill_rect_argb(rp, x, y + h - 1, w, 1, col);
    gfx_fill_rect_argb(rp, x, y, 1, h, col);
    gfx_fill_rect_argb(rp, x + w - 1, y, 1, h, col);
}

static void te_draw_bevel_box(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, BOOL sunken, ULONG hi, ULONG sh) {
    gfx_fill_rect_argb(rp, x, y, w, 1, sunken ? sh : hi);
    gfx_fill_rect_argb(rp, x, y, 1, h, sunken ? sh : hi);
    gfx_fill_rect_argb(rp, x, y + h - 1, w, 1, sunken ? hi : sh);
    gfx_fill_rect_argb(rp, x + w - 1, y, 1, h, sunken ? hi : sh);
}

static void te_draw_glyph_x(struct RastPort *rp, LONG x, LONG y, LONG sz, ULONG col) {
    for (LONG i = 0; i < sz; i++) {
        gfx_fill_rect_argb(rp, x + i, y + i, 1, 1, col);
        gfx_fill_rect_argb(rp, x + sz - 1 - i, y + i, 1, 1, col);
    }
}

/* Returns TRUE when custom chrome fully rendered titlebar & frame */
BOOL theme_draw_window_chrome(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h,
                              LONG th_px, LONG bl_l, LONG bl_r, LONG bl_b,
                              BOOL act, const char *title, ULONG flags) {
    rx_theme_t th;
    rx_get_theme(&th);
    if (!th.has_ext_colors) return FALSE;
    UBYTE cs = th.chrome_style;
    if (cs == CHROME_AMIGA) return FALSE; /* use standard Amiga renderer with updated palette */

    ULONG body_bg = th.palette[0];
    ULONG hi = gfx_argb_shade(body_bg, 52);
    ULONG sh = gfx_argb_shade(body_bg, -66);
    ULONG tb_top = act ? th.title_active_top : th.title_inactive;
    ULONG tb_bot = act ? th.title_active_bot : th.title_inactive;
    ULONG tb_fg  = act ? th.title_text_active : th.title_text_inactive;
    LONG tx0 = x + 8, tx1 = x + w - 8;
    BOOL center_title = FALSE;

    /* Borders */
    gfx_fill_rect_argb(rp, x, y + th_px, bl_l, h - th_px, body_bg);
    gfx_fill_rect_argb(rp, x + w - bl_r, y + th_px, bl_r, h - th_px, body_bg);
    gfx_fill_rect_argb(rp, x, y + h - bl_b, w, bl_b, body_bg);

    if (cs == CHROME_BEOS) {
        /* Signature yellow partial-width left tab titlebar */
        LONG tab_w = 180;
        if (title) {
            LONG tw = (LONG)wb_strlen(title) * 8 + 46;
            if (tw > tab_w) tab_w = tw;
        }
        if (tab_w > w - 2) tab_w = w - 2;
        if (tab_w < 84) tab_w = (w > 84) ? 84 : w;
        /* Clear area to right of tab lightly or leave backdrop? Draw subtle top border line */
        gfx_fill_rect_argb(rp, x, y, w, th_px, th.desktop_bg ? th.desktop_bg : 0xFF336699U);
        gfx_fill_gradient_v_argb(rp, x + 1, y + 1, tab_w - 2, th_px - 1, tb_top, tb_bot);
        gfx_fill_rect_argb(rp, x, y, tab_w, 1, 0xFF222222U);
        gfx_fill_rect_argb(rp, x, y, 1, th_px, 0xFF222222U);
        gfx_fill_rect_argb(rp, x + tab_w - 1, y, 1, th_px, 0xFF222222U);
        /* Close box on left of tab, zoom box on right of tab */
        if (flags & WFLG_CLOSEGADGET) {
            gfx_fill_rect_argb(rp, x + 5, y + 5, 10, 10, act ? 0xFFFFE57FU : 0xFFE0E0E0U);
            te_draw_rect_outline(rp, x + 5, y + 5, 10, 10, 0xFF333333U);
        }
        if (flags & (WFLG_HASZOOM | WFLG_DEPTHGADGET)) {
            LONG zx = x + tab_w - 16;
            gfx_fill_rect_argb(rp, zx, y + 5, 11, 10, act ? 0xFFFFE57FU : 0xFFE0E0E0U);
            te_draw_rect_outline(rp, zx, y + 5, 11, 10, 0xFF333333U);
            te_draw_rect_outline(rp, zx + 2, y + 7, 5, 4, 0xFF333333U);
        }
        te_draw_rect_outline(rp, x, y + th_px - 1, w, h - th_px + 1, 0xFF222222U);
        te_draw_bevel_box(rp, x + 1, y + th_px, w - 2, h - th_px - 1, FALSE, 0xFFFFFFFFU, 0xFF888888U);
        tx0 = x + 22;
        tx1 = x + tab_w - 22;
    } else if (cs == CHROME_MAC7) {
        gfx_fill_rect_argb(rp, x + 1, y + 1, w - 2, th_px - 1, tb_top);
        if (act) {
            for (LONG sy = y + 4; sy < y + th_px - 4; sy += 2) {
                gfx_fill_rect_argb(rp, x + 6, sy, w - 12, 1, 0xFF333333U);
            }
        }
        gfx_fill_rect_argb(rp, x, y + th_px - 1, w, 1, 0xFF000000U);
        te_draw_rect_outline(rp, x, y, w, h, 0xFF000000U);
        if (flags & WFLG_CLOSEGADGET) {
            gfx_fill_rect_argb(rp, x + 7, y + 4, 12, 12, 0xFFFFFFFFU);
            te_draw_rect_outline(rp, x + 7, y + 4, 12, 12, 0xFF000000U);
        }
        if (flags & (WFLG_HASZOOM | WFLG_DEPTHGADGET)) {
            LONG zx = x + w - 19;
            gfx_fill_rect_argb(rp, zx, y + 4, 12, 12, 0xFFFFFFFFU);
            te_draw_rect_outline(rp, zx, y + 4, 12, 12, 0xFF000000U);
            te_draw_rect_outline(rp, zx + 2, y + 6, 6, 6, 0xFF000000U);
        }
        tx0 = x + 28; tx1 = x + w - 28;
        center_title = TRUE;
    } else if (cs == CHROME_MAC_AQUA || cs == CHROME_MAC_CUR) {
        gfx_fill_gradient_v_argb(rp, x + 1, y + 1, w - 2, th_px - 1, tb_top, tb_bot);
        if (cs == CHROME_MAC_AQUA && act) {
            for (LONG sy = y + 2; sy < y + th_px - 1; sy += 2) {
                gfx_fill_rect_argb(rp, x + 1, sy, w - 2, 1, 0xFFE4E6EAU);
            }
        }
        gfx_fill_rect_argb(rp, x, y + th_px - 1, w, 1, (cs == CHROME_MAC_AQUA) ? 0xFFA0A4AAU : 0xFFD0D0D5U);
        te_draw_rect_outline(rp, x, y, w, h, (cs == CHROME_MAC_AQUA) ? 0xFF8A8E96U : 0xFFC5C5CAU);
        /* Red / Yellow / Green traffic light circles on left */
        LONG cy = y + th_px / 2;
        ULONG c_r = act ? ((cs == CHROME_MAC_AQUA) ? 0xFFE84C3DU : 0xFFFF5F57U) : 0xFFCCCCCCU;
        ULONG c_y = act ? ((cs == CHROME_MAC_AQUA) ? 0xFFF4B400U : 0xFFFEBC2EU) : 0xFFCCCCCCU;
        ULONG c_g = act ? ((cs == CHROME_MAC_AQUA) ? 0xFF34C759U : 0xFF28C840U) : 0xFFCCCCCCU;
        te_fill_circle(rp, x + 14, cy, 5, c_r);
        te_fill_circle(rp, x + 30, cy, 5, c_y);
        te_fill_circle(rp, x + 46, cy, 5, c_g);
        if (cs == CHROME_MAC_AQUA && act) {
            gfx_fill_rect_argb(rp, x + 12, cy - 3, 3, 2, 0xFFFFD0CCU);
            gfx_fill_rect_argb(rp, x + 28, cy - 3, 3, 2, 0xFFFFF0B3U);
            gfx_fill_rect_argb(rp, x + 44, cy - 3, 3, 2, 0xFFC8F7D0U);
        }
        tx0 = x + 60; tx1 = x + w - 16;
        center_title = TRUE;
    } else if (cs == CHROME_WIN95 || cs == CHROME_WINXP || cs == CHROME_WIN11) {
        if (tb_top != tb_bot) gfx_fill_gradient_v_argb(rp, x + 2, y + 2, w - 4, th_px - 2, tb_top, tb_bot);
        else gfx_fill_rect_argb(rp, x + 2, y + 2, w - 4, th_px - 2, tb_top);
        if (cs == CHROME_WIN95) {
            te_draw_bevel_box(rp, x, y, w, h, FALSE, 0xFFFFFFFFU, 0xFF404040U);
            te_draw_bevel_box(rp, x + 1, y + 1, w - 2, h - 2, FALSE, 0xFFDFDFDFU, 0xFF808080U);
        } else if (cs == CHROME_WINXP) {
            te_draw_rect_outline(rp, x, y, w, h, act ? 0xFF003CCCU : 0xFF7A96DFU);
            te_draw_rect_outline(rp, x + 1, y + 1, w - 2, h - 2, act ? 0xFF2874F0U : 0xFF9FB4E8U);
        } else { /* WIN11 */
            gfx_fill_rect_argb(rp, x, y + th_px - 1, w, 1, 0xFFDCDCDCU);
            te_draw_rect_outline(rp, x, y, w, h, act ? 0xFF0067C0U : 0xFFC8C8C8U);
        }
        /* Right-aligned _ [] X controls */
        LONG bx = x + w - 20;
        LONG by = y + 3;
        LONG bh = (th_px > 8) ? (th_px - 6) : 12;
        if (flags & WFLG_CLOSEGADGET) {
            if (cs == CHROME_WINXP) {
                gfx_fill_rect_argb(rp, bx, by, 16, bh, act ? 0xFFE04338U : 0xFF9AA8CEU);
                te_draw_rect_outline(rp, bx, by, 16, bh, 0xFFFFFFFFU);
                te_draw_glyph_x(rp, bx + 5, by + (bh - 6) / 2, 7, 0xFFFFFFFFU);
            } else if (cs == CHROME_WIN95) {
                gfx_fill_rect_argb(rp, bx, by, 16, bh, 0xFFC0C0C0U);
                te_draw_bevel_box(rp, bx, by, 16, bh, FALSE, 0xFFFFFFFFU, 0xFF404040U);
                te_draw_glyph_x(rp, bx + 5, by + (bh - 6) / 2, 7, 0xFF000000U);
            } else {
                te_draw_glyph_x(rp, bx + 4, by + (bh - 6) / 2, 7, 0xFF303030U);
            }
            bx -= 19;
        }
        if (flags & (WFLG_HASZOOM | WFLG_DEPTHGADGET)) {
            if (cs == CHROME_WIN95) {
                gfx_fill_rect_argb(rp, bx, by, 16, bh, 0xFFC0C0C0U);
                te_draw_bevel_box(rp, bx, by, 16, bh, FALSE, 0xFFFFFFFFU, 0xFF404040U);
            } else if (cs == CHROME_WINXP) {
                gfx_fill_rect_argb(rp, bx, by, 16, bh, act ? 0xFF2874F0U : 0xFF9AA8CEU);
                te_draw_rect_outline(rp, bx, by, 16, bh, 0xFFFFFFFFU);
            }
            te_draw_rect_outline(rp, bx + 4, by + (bh - 7) / 2, 8, 7, (cs == CHROME_WINXP) ? 0xFFFFFFFFU : 0xFF101010U);
            bx -= 19;
        }
        if (flags & WFLG_ICONIFY) {
            if (cs == CHROME_WIN95) {
                gfx_fill_rect_argb(rp, bx, by, 16, bh, 0xFFC0C0C0U);
                te_draw_bevel_box(rp, bx, by, 16, bh, FALSE, 0xFFFFFFFFU, 0xFF404040U);
            } else if (cs == CHROME_WINXP) {
                gfx_fill_rect_argb(rp, bx, by, 16, bh, act ? 0xFF2874F0U : 0xFF9AA8CEU);
                te_draw_rect_outline(rp, bx, by, 16, bh, 0xFFFFFFFFU);
            }
            gfx_fill_rect_argb(rp, bx + 4, by + bh - 4, 8, 2, (cs == CHROME_WINXP) ? 0xFFFFFFFFU : 0xFF101010U);
            bx -= 19;
        }
        tx0 = x + 8; tx1 = bx + 14;
    } else if (cs == CHROME_NEXT) {
        gfx_fill_rect_argb(rp, x + 1, y + 1, w - 2, th_px - 1, tb_top);
        te_draw_rect_outline(rp, x, y, w, h, 0xFF000000U);
        gfx_fill_rect_argb(rp, x, y + th_px - 1, w, 1, 0xFF000000U);
        if (flags & WFLG_ICONIFY) {
            gfx_fill_rect_argb(rp, x + 4, y + 3, 14, th_px - 6, 0xFFAAAAAAU);
            te_draw_bevel_box(rp, x + 4, y + 3, 14, th_px - 6, FALSE, 0xFFDDDDDDU, 0xFF333333U);
        }
        if (flags & WFLG_CLOSEGADGET) {
            LONG cx = x + w - 18;
            gfx_fill_rect_argb(rp, cx, y + 3, 14, th_px - 6, 0xFFAAAAAAU);
            te_draw_bevel_box(rp, cx, y + 3, 14, th_px - 6, FALSE, 0xFFDDDDDDU, 0xFF333333U);
            te_draw_glyph_x(rp, cx + 4, y + (th_px - 6) / 2, 6, 0xFF000000U);
        }
        tx0 = x + 24; tx1 = x + w - 24;
        center_title = TRUE;
    } else if (cs == CHROME_GEM) {
        gfx_fill_rect_argb(rp, x + 1, y + 1, w - 2, th_px - 1, 0xFFFFFFFFU);
        if (act) {
            for (LONG py = y + 3; py < y + th_px - 3; py += 2) {
                for (LONG px = x + 22; px < x + w - 22; px += 4) {
                    gfx_fill_rect_argb(rp, px, py, 1, 1, 0xFF000000U);
                }
            }
        }
        te_draw_rect_outline(rp, x, y, w, h, 0xFF000000U);
        te_draw_rect_outline(rp, x + 2, y + 2, w - 4, h - 4, 0xFF000000U);
        gfx_fill_rect_argb(rp, x, y + th_px - 1, w, 1, 0xFF000000U);
        if (flags & WFLG_CLOSEGADGET) {
            gfx_fill_rect_argb(rp, x + 3, y + 3, 15, th_px - 6, 0xFFFFFFFFU);
            te_draw_rect_outline(rp, x + 3, y + 3, 15, th_px - 6, 0xFF000000U);
            te_draw_rect_outline(rp, x + 6, y + 6, 9, th_px - 12, 0xFF000000U);
        }
        if (flags & (WFLG_HASZOOM | WFLG_DEPTHGADGET)) {
            LONG zx = x + w - 18;
            gfx_fill_rect_argb(rp, zx, y + 3, 15, th_px - 6, 0xFFFFFFFFU);
            te_draw_rect_outline(rp, zx, y + 3, 15, th_px - 6, 0xFF000000U);
            gfx_fill_rect_argb(rp, zx + 4, y + 6, 7, 2, 0xFF000000U);
        }
        tx0 = x + 24; tx1 = x + w - 24;
        center_title = TRUE;
    } else {
        /* CHROME_WB4 (glossy sapphire OS4 titlebar) */
        gfx_fill_gradient_v_argb(rp, x + 1, y + 1, w - 2, th_px - 1, tb_top, tb_bot);
        if (act) {
            gfx_fill_rect_argb(rp, x + 2, y + 2, w - 4, (th_px > 6 ? (th_px - 4) / 3 : 2), 0xFF5A92E4U);
        }
        te_draw_bevel_box(rp, x, y, w, h, FALSE, hi, sh);
        gfx_fill_rect_argb(rp, x, y + th_px - 1, w, 1, 0xFF142E60U);
        if (flags & WFLG_CLOSEGADGET) {
            te_draw_bevel_box(rp, x + 3, y + 3, 15, th_px - 6, FALSE, 0xFF9AC0F8U, 0xFF12306AU);
            gfx_fill_rect_argb(rp, x + 8, y + (th_px - 4) / 2, 5, 4, 0xFFFFFFFFU);
        }
        if (flags & (WFLG_DEPTHGADGET | WFLG_HASZOOM)) {
            LONG rx = x + w - 18;
            te_draw_bevel_box(rp, rx, y + 3, 15, th_px - 6, FALSE, 0xFF9AC0F8U, 0xFF12306AU);
            te_draw_rect_outline(rp, rx + 4, y + 6, 7, 6, 0xFFFFFFFFU);
        }
        tx0 = x + 24; tx1 = x + w - 26;
    }

    if (title && title[0] && tx1 > tx0 + 8) {
        LONG len = (LONG)wb_strlen(title);
        LONG approx_w = len * 8;
        LONG tx = center_title ? (tx0 + ((tx1 - tx0) - approx_w) / 2) : tx0;
        if (tx < tx0) tx = tx0;
        if (cs == CHROME_MAC7 || cs == CHROME_GEM) {
            LONG box_w = approx_w + 10;
            if (box_w > tx1 - tx0) box_w = tx1 - tx0;
            gfx_fill_rect_argb(rp, tx - 4, y + 2, box_w, th_px - 4, 0xFFFFFFFFU);
        }
        LONG ty = y + (th_px + (LONG)rp->TxBaseline) / 2;
        if (ty > y + th_px - 3) ty = y + th_px - 3;
        struct Rectangle oc = rp->ClipBounds;
        BOOL ohc = rp->HasClip;
        rp->HasClip = TRUE;
        rp->ClipBounds.MinX = (WORD)tx0;
        rp->ClipBounds.MinY = (WORD)(y + 1);
        rp->ClipBounds.MaxX = (WORD)tx1;
        rp->ClipBounds.MaxY = (WORD)(y + th_px - 2);
        gfx_draw_text_argb(rp, tx, ty, title, len, tb_fg, 0, FALSE);
        rp->HasClip = ohc;
        rp->ClipBounds = oc;
    }
    (void)sh;
    return TRUE;
}

void theme_draw_preview(struct RastPort *rp, LONG px, LONG py, LONG pw, LONG ph, int theme_id) {
    rx_theme_t saved, tmp;
    rx_get_theme(&saved);
    if (!theme_build_preset(theme_id, &tmp)) return;
    rx_set_theme(&tmp);
    /* Mini desktop backdrop */
    gfx_fill_rect_argb(rp, px, py, pw, ph, tmp.desktop_bg);
    if (tmp.desktop_pattern > 0 && tmp.desktop_pat_c1 != tmp.desktop_bg) {
        for (LONG gy = py; gy < py + ph; gy += 6) {
            for (LONG gx = px + ((gy & 4) ? 3 : 0); gx < px + pw; gx += 6) {
                gfx_fill_rect_argb(rp, gx, gy, 1, 1, tmp.desktop_pat_c1);
            }
        }
    }
    /* Mini screen menu bar */
    gfx_fill_rect_argb(rp, px, py, pw, 14, tmp.menu_bg);
    gfx_draw_text_argb(rp, px + 6, py + 11, tmp.name, (LONG)wb_strlen(tmp.name), tmp.menu_fg, 0, FALSE);
    /* Mini window */
    LONG wx = px + 14, wy = py + 24, ww = pw - 28, wh = ph - 36;
    if (ww > 80 && wh > 60) {
        gfx_fill_rect_argb(rp, wx, wy, ww, wh, tmp.palette[0]);
        if (!theme_draw_window_chrome(rp, wx, wy, ww, wh, 18, 4, 4, 4, TRUE,
                                      tmp.name, WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_HASZOOM | WFLG_ICONIFY)) {
            gfx_fill_rect_argb(rp, wx, wy, ww, 18, tmp.title_active_top);
            te_draw_bevel_box(rp, wx, wy, ww, wh, FALSE, 0xFFFFFFFFU, 0xFF000000U);
            gfx_draw_text_argb(rp, wx + 8, wy + 13, tmp.name, (LONG)wb_strlen(tmp.name), tmp.title_text_active, 0, FALSE);
        }
        /* Mini buttons */
        LONG bx = wx + 12, by = wy + 30;
        gfx_fill_rect_argb(rp, bx, by, 68, 20, tmp.palette[3]);
        gfx_draw_text_argb(rp, bx + 16, by + 14, "OK", 2,
                           (gfx_argb_luma(tmp.palette[3]) >= 145) ? 0xFF000000U : 0xFFFFFFFFU, 0, FALSE);
        gfx_fill_rect_argb(rp, bx + 78, by, 68, 20, gfx_argb_shade(tmp.palette[0], 18));
        te_draw_bevel_box(rp, bx + 78, by, 68, 20, FALSE, 0xFFFFFFFFU, 0xFF505050U);
        gfx_draw_text_argb(rp, bx + 90, by + 14, "Cancel", 6, tmp.palette[1], 0, FALSE);
        gfx_fill_rect_argb(rp, bx, by + 30, ww - 24, 18, 0xFFFFFFFFU);
        te_draw_rect_outline(rp, bx, by + 30, ww - 24, 18, 0xFF555555U);
        gfx_draw_text_argb(rp, bx + 6, by + 43, "Sample text field", 17, 0xFF000000U, 0, FALSE);
    }
    rx_set_theme(&saved);
}
