/* Clean-room MUI 3.8 / MUI 5 Preferences (SYS:Prefs/MUI, MUI:MUI) and
 * Public Screen Inspector (MUI:PSI).
 * Built using muimaster.library v20.68060 widgets and non-blocking CallHook
 * notifications so windows stay live on the Workbench desktop. */

#include "wb_port.h"
#include "libraries/mui_clean.h"
#include "workbench_apps.h"
#include "graphics/displayinfo.h"
#include "intuition/intuition.h"

#ifdef PFS3_FREESTANDING
#include "k68_kernel.h"
#endif

static const char *const g_theme_names[] = {
    "Classic (MUI 3.8)",
    "MagicWB",
    "Modern",
    "High Contrast",
    NULL
};

static const char *const g_theme_short[] = {
    "Classic", "MagicWB", "Modern", "Contrast"
};

static const char *const g_frame_styles[] = {
    "Classic 3D Bevel",
    "Thin / Flat Modern",
    NULL
};

static const char *const g_pen_names[MPEN_COUNT] = {
    "SHINE", "HALFSHINE", "BACKGROUND", "HALFSHADOW", "SHADOW",
    "TEXT", "FILL", "MARK", "MARKTEXT"
};

static const char *const g_pref_tabs[] = {
    "Theme", "Spacing", "Pens", "Classes", "System", NULL
};

typedef struct mui_prefs_ui {
    APTR app;
    APTR win;
    APTR cyc_theme;
    APTR cyc_frame;
    APTR chk_border;
    APTR chk_bubble;
    APTR sld_sh, sld_sv, sld_ph, sld_pv, sld_wm;
    APTR pen_cf[MPEN_COUNT];
    APTR pen_txt[MPEN_COUNT];
    APTR lv_classes, lst_classes;
    APTR lst_apps;
    APTR lst_screens;
    APTR preview_gauge;
    APTR preview_lbl;
    APTR txt_status;
    mui_prefs_t orig;
    mui_prefs_t cur;
    char pen_hex[MPEN_COUNT][24];
    struct Hook h_theme;
    struct Hook h_frame;
    struct Hook h_border;
    struct Hook h_bubble;
    struct Hook h_spacing;
    struct Hook h_reset_pens;
    struct Hook h_save;
    struct Hook h_use;
    struct Hook h_test;
    struct Hook h_defaults;
    struct Hook h_cancel;
} mui_prefs_ui_t;

static mui_prefs_ui_t *g_muip = NULL;

static void notify_hook(APTR src, Tag attr, ULONG val, struct Hook *h, IPTR param) {
    struct MUIP_Notify mn;
    wb_memset(&mn, 0, sizeof(mn));
    mn.MethodID = MUIM_Notify;
    mn.TrigAttr = attr;
    mn.TrigVal = val;
    mn.DestObj = src;
    mn.FollowParams = 3;
    mn.p0 = MUIM_CallHook;
    mn.p1 = (ULONG)(uintptr_t)h;
    mn.p2 = (ULONG)param;
    boopsi_do_method(src, (Msg)&mn);
}

static void add_child(APTR grp, APTR child) {
    if (!grp || !child) return;
    struct opMember om = { OM_ADDMEMBER, child };
    boopsi_do_method(grp, (Msg)&om);
}

static void set_no_notify(APTR o, Tag attr, IPTR val) {
    if (!o) return;
    struct TagItem t[3] = {
        { MUIA_NoNotify, 1 }, { attr, val }, { TAG_DONE, 0 }
    };
    boopsi_set_attrs_ex(o, t, NULL, 0);
}

static ULONG argb_to_32(ULONG ch) {
    ch &= 0xFFU;
    return ch * 0x01010101U;
}

static APTR make_btn(const char *label) {
    IPTR p[2] = { (IPTR)(uintptr_t)label, 0 };
    return MUI_MakeObjectA(MUIO_Button, p);
}

static APTR make_chk(const char *label, ULONG checked) {
    IPTR p[2] = { (IPTR)(uintptr_t)label, 0 };
    APTR o = MUI_MakeObjectA(MUIO_Checkmark, p);
    if (o) mui_set(o, MUIA_Selected, checked ? 1U : 0U);
    return o;
}

static APTR make_label(const char *label) {
    return mui_new_obj(MUIC_Text,
        MUIA_Text_Contents, (IPTR)(uintptr_t)label,
        MUIA_Text_PreParse, (IPTR)(uintptr_t)"\33r",
        MUIA_FrameVisible, (IPTR)0,
        MUIA_FillArea, (IPTR)0,
        TAG_DONE);
}

static void muip_sync_widgets(mui_prefs_ui_t *st) {
    set_no_notify(st->cyc_theme, MUIA_Cycle_Active, st->cur.theme);
    set_no_notify(st->cyc_frame, MUIA_Cycle_Active, st->cur.frame_style ? 1U : 0U);
    set_no_notify(st->chk_border, MUIA_Selected, st->cur.active_border ? 1U : 0U);
    set_no_notify(st->chk_bubble, MUIA_Selected, st->cur.show_bubble_help ? 1U : 0U);
    set_no_notify(st->sld_sh, MUIA_Numeric_Value, (IPTR)st->cur.group_spacing_h);
    set_no_notify(st->sld_sv, MUIA_Numeric_Value, (IPTR)st->cur.group_spacing_v);
    set_no_notify(st->sld_ph, MUIA_Numeric_Value, (IPTR)st->cur.inner_pad_h);
    set_no_notify(st->sld_pv, MUIA_Numeric_Value, (IPTR)st->cur.inner_pad_v);
    set_no_notify(st->sld_wm, MUIA_Numeric_Value, (IPTR)st->cur.win_margin);
    for (int i = 0; i < MPEN_COUNT; i++) {
        ULONG c = st->cur.pens[i];
        ULONG rgb[3] = { argb_to_32(c >> 16), argb_to_32(c >> 8), argb_to_32(c) };
        if (st->pen_cf[i]) mui_set(st->pen_cf[i], MUIA_Colorfield_RGB, (IPTR)(uintptr_t)rgb);
        wb_snprintf(st->pen_hex[i], sizeof(st->pen_hex[i]), "%s #%06lX",
                    g_pen_names[i], (unsigned long)(c & 0xFFFFFFU));
        if (st->pen_txt[i]) mui_set(st->pen_txt[i], MUIA_Text_Contents, (IPTR)(uintptr_t)st->pen_hex[i]);
    }
    if (st->preview_gauge) {
        mui_set(st->preview_gauge, MUIA_Gauge_Current, (IPTR)(40 + (st->cur.theme * 15)));
    }
    if (st->preview_lbl) {
        static char pbuf[80];
        wb_snprintf(pbuf, sizeof(pbuf), "\33c\33bTheme: %s | Spacing %ldx%ld",
                    g_theme_short[st->cur.theme & 3U],
                    (long)st->cur.group_spacing_h, (long)st->cur.group_spacing_v);
        mui_set(st->preview_lbl, MUIA_Text_Contents, (IPTR)(uintptr_t)pbuf);
    }
}

static void muip_apply_live(mui_prefs_ui_t *st, const char *msg) {
    mui_prefs_set(&st->cur);
    muip_sync_widgets(st);
    if (st->txt_status && msg) mui_set(st->txt_status, MUIA_Text_Contents, (IPTR)(uintptr_t)msg);
    if (st->win) {
        APTR root = NULL;
        mui_get(st->win, MUIA_Window_RootObject, (IPTR *)&root);
        if (root) MUI_Redraw(root, 0x815U /* MADF_DRAWOBJECT */);
    }
    intuition_redraw_all();
}

static void muip_populate_lists(mui_prefs_ui_t *st) {
    if (st->lst_classes) {
        ULONG clr = MUIM_List_Clear;
        boopsi_do_method(st->lst_classes, &clr);
        const char *names[160];
        int n = mui_list_classes(names, 160);
        for (int i = 0; i < n; i++) {
            struct MUIP_List_InsertSingle ins = { MUIM_List_InsertSingle, (APTR)(uintptr_t)names[i], MUIV_List_Insert_Bottom };
            boopsi_do_method(st->lst_classes, (Msg)&ins);
        }
    }
    if (st->lst_apps) {
        ULONG clr = MUIM_List_Clear;
        boopsi_do_method(st->lst_apps, &clr);
        int ac = mui_active_app_count();
        for (int i = 0; i < ac; i++) {
            const char *nm = mui_active_app_name(i);
            if (nm) {
                struct MUIP_List_InsertSingle ins = { MUIM_List_InsertSingle, (APTR)(uintptr_t)nm, MUIV_List_Insert_Bottom };
                boopsi_do_method(st->lst_apps, (Msg)&ins);
            }
        }
    }
    if (st->lst_screens) {
        ULONG clr = MUIM_List_Clear;
        boopsi_do_method(st->lst_screens, &clr);
        static char sbuf[96];
        struct Screen *scr = LockPubScreen("Workbench");
        if (scr) {
            wb_snprintf(sbuf, sizeof(sbuf), "Workbench  %ux%u  %u-bit  (Default)",
                        (unsigned)scr->Width, (unsigned)scr->Height,
                        (unsigned)(scr->sc_BitMapPtr ? scr->sc_BitMapPtr->Depth : 32));
            UnlockPubScreen(NULL, scr);
        } else {
            wb_strcpy(sbuf, "Workbench  1024x768  32-bit  (Default)");
        }
        struct MUIP_List_InsertSingle ins = { MUIM_List_InsertSingle, sbuf, MUIV_List_Insert_Bottom };
        boopsi_do_method(st->lst_screens, (Msg)&ins);
    }
}

static ULONG muip_hk_theme(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj;
    mui_prefs_ui_t *st = g_muip;
    if (!st) return 0;
    int t = (int)(uintptr_t)param;
    if (t < 0 || t > 3) t = 0;
    ULONG sh = (ULONG)st->cur.group_spacing_h, sv = (ULONG)st->cur.group_spacing_v;
    mui_prefs_defaults(&st->cur, t);
    if (t == MUI_THEME_CLASSIC || t == MUI_THEME_MAGICWB) { (void)sh; (void)sv; }
    muip_apply_live(st, "Theme preview updated (Save or Use to persist).");
    return 0;
}

static ULONG muip_hk_frame(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj;
    if (!g_muip) return 0;
    g_muip->cur.frame_style = ((ULONG)(uintptr_t)param) ? 1U : 0U;
    muip_apply_live(g_muip, "Frame style updated.");
    return 0;
}

static ULONG muip_hk_border(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj;
    if (!g_muip) return 0;
    g_muip->cur.active_border = ((ULONG)(uintptr_t)param) ? 1U : 0U;
    muip_apply_live(g_muip, "Active focus border toggled.");
    return 0;
}

static ULONG muip_hk_bubble(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj;
    if (!g_muip) return 0;
    g_muip->cur.show_bubble_help = ((ULONG)(uintptr_t)param) ? 1U : 0U;
    muip_apply_live(g_muip, "Bubble help toggled.");
    return 0;
}

static ULONG muip_hk_spacing(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj; (void)param;
    mui_prefs_ui_t *st = g_muip;
    if (!st) return 0;
    IPTR v = 0;
    if (st->sld_sh) { mui_get(st->sld_sh, MUIA_Numeric_Value, &v); st->cur.group_spacing_h = (LONG)v; }
    if (st->sld_sv) { mui_get(st->sld_sv, MUIA_Numeric_Value, &v); st->cur.group_spacing_v = (LONG)v; }
    if (st->sld_ph) { mui_get(st->sld_ph, MUIA_Numeric_Value, &v); st->cur.inner_pad_h = (LONG)v; }
    if (st->sld_pv) { mui_get(st->sld_pv, MUIA_Numeric_Value, &v); st->cur.inner_pad_v = (LONG)v; }
    if (st->sld_wm) { mui_get(st->sld_wm, MUIA_Numeric_Value, &v); st->cur.win_margin = (LONG)v; }
    muip_apply_live(st, "Layout spacing updated.");
    return 0;
}

static ULONG muip_hk_reset_pens(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj; (void)param;
    if (!g_muip) return 0;
    mui_prefs_t tmp;
    mui_prefs_defaults(&tmp, (int)g_muip->cur.theme);
    wb_memcpy(g_muip->cur.pens, tmp.pens, sizeof(tmp.pens));
    muip_apply_live(g_muip, "Pens reset to active theme defaults.");
    return 0;
}

static ULONG muip_hk_action(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj;
    mui_prefs_ui_t *st = g_muip;
    if (!st) return 0;
    ULONG act = (ULONG)(uintptr_t)param;
    if (act == 1) { /* Save */
        mui_prefs_save(&st->cur, TRUE);
        st->orig = st->cur;
        muip_apply_live(st, "Saved to ENVARC:MUI/Global.prefs & ENV:MUI/Global.prefs.");
        mui_set(st->win, MUIA_Window_Open, 0);
    } else if (act == 2) { /* Use */
        mui_prefs_save(&st->cur, FALSE);
        st->orig = st->cur;
        muip_apply_live(st, "Applied to ENV:MUI/Global.prefs.");
        mui_set(st->win, MUIA_Window_Open, 0);
    } else if (act == 3) { /* Test */
        muip_apply_live(st, "Live preview active (not saved).");
    } else if (act == 4) { /* Defaults */
        mui_prefs_defaults(&st->cur, MUI_THEME_CLASSIC);
        muip_apply_live(st, "Reset to Classic (MUI 3.8) defaults.");
    } else if (act == 5) { /* Cancel / Close */
        st->cur = st->orig;
        mui_prefs_set(&st->orig);
        mui_set(st->win, MUIA_Window_Open, 0);
        intuition_redraw_all();
    }
    return 0;
}

static APTR make_slider_row(const char *lbl, LONG mn, LONG mx, LONG val, APTR *out_sld) {
    APTR row = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
    APTR sld = mui_new_obj(MUIC_Slider,
        MUIA_Numeric_Min, (IPTR)mn,
        MUIA_Numeric_Max, (IPTR)mx,
        MUIA_Numeric_Value, (IPTR)val,
        MUIA_Slider_Horiz, (IPTR)1,
        MUIA_Weight, (IPTR)100,
        TAG_DONE);
    add_child(row, mui_new_obj(MUIC_Text,
        MUIA_Text_Contents, (IPTR)(uintptr_t)lbl,
        MUIA_Text_PreParse, (IPTR)(uintptr_t)"\33r",
        MUIA_FixWidth, (IPTR)132,
        MUIA_FrameVisible, (IPTR)0,
        MUIA_FillArea, (IPTR)0,
        TAG_DONE));
    add_child(row, sld);
    if (out_sld) *out_sld = sld;
    return row;
}

void wb_app_prefs_mui(void) {
    mui_init();
    if (!g_muip) {
        mui_prefs_ui_t *st = (mui_prefs_ui_t *)wb_zalloc(sizeof(mui_prefs_ui_t));
        if (!st) return;
        g_muip = st;
        mui_prefs_get(&st->cur);
        st->orig = st->cur;

        st->h_theme.h_Entry = muip_hk_theme;
        st->h_frame.h_Entry = muip_hk_frame;
        st->h_border.h_Entry = muip_hk_border;
        st->h_bubble.h_Entry = muip_hk_bubble;
        st->h_spacing.h_Entry = muip_hk_spacing;
        st->h_reset_pens.h_Entry = muip_hk_reset_pens;
        st->h_save.h_Entry = muip_hk_action;
        st->h_use.h_Entry = muip_hk_action;
        st->h_test.h_Entry = muip_hk_action;
        st->h_defaults.h_Entry = muip_hk_action;
        st->h_cancel.h_Entry = muip_hk_action;

        /* Tab 1: Theme & Style + Live Preview */
        APTR p_theme = mui_new_obj(MUIC_Group, TAG_DONE);
        APTR t_row1 = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
        st->cyc_theme = mui_new_obj(MUIC_Cycle,
            MUIA_Cycle_Entries, (IPTR)(uintptr_t)g_theme_names,
            MUIA_Cycle_Active, (IPTR)st->cur.theme,
            TAG_DONE);
        add_child(t_row1, make_label("Theme Preset:"));
        add_child(t_row1, st->cyc_theme);
        add_child(p_theme, t_row1);

        APTR t_row2 = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
        st->cyc_frame = mui_new_obj(MUIC_Cycle,
            MUIA_Cycle_Entries, (IPTR)(uintptr_t)g_frame_styles,
            MUIA_Cycle_Active, (IPTR)(st->cur.frame_style ? 1U : 0U),
            TAG_DONE);
        add_child(t_row2, make_label("Frame Style:"));
        add_child(t_row2, st->cyc_frame);
        add_child(p_theme, t_row2);

        APTR t_row3 = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
        st->chk_border = make_chk("Active border", st->cur.active_border);
        add_child(t_row3, st->chk_border);
        add_child(t_row3, mui_new_obj(MUIC_Text, MUIA_Text_Contents, (IPTR)(uintptr_t)"Highlight focus border",
            MUIA_FrameVisible, (IPTR)0, MUIA_FillArea, (IPTR)0, TAG_DONE));
        st->chk_bubble = make_chk("Bubble help", st->cur.show_bubble_help);
        add_child(t_row3, st->chk_bubble);
        add_child(t_row3, mui_new_obj(MUIC_Text, MUIA_Text_Contents, (IPTR)(uintptr_t)"Show bubble help",
            MUIA_FrameVisible, (IPTR)0, MUIA_FillArea, (IPTR)0, TAG_DONE));
        add_child(p_theme, t_row3);

        APTR prev_box = mui_new_obj(MUIC_Group,
            MUIA_Frame, (IPTR)MUIV_Frame_Group,
            MUIA_FrameTitle, (IPTR)(uintptr_t)"Live Preview",
            TAG_DONE);
        st->preview_lbl = mui_new_obj(MUIC_Text,
            MUIA_Text_Contents, (IPTR)(uintptr_t)"\33c\33bTheme Preview",
            MUIA_Frame, (IPTR)MUIV_Frame_Text,
            TAG_DONE);
        st->preview_gauge = mui_new_obj(MUIC_Gauge,
            MUIA_Gauge_Horiz, (IPTR)1,
            MUIA_Gauge_Max, (IPTR)100,
            MUIA_Gauge_Current, (IPTR)60,
            MUIA_Gauge_InfoText, (IPTR)(uintptr_t)"%ld%% MUI 3.8/5 Ready",
            TAG_DONE);
        APTR prev_row = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
        add_child(prev_row, make_btn("Sample"));
        add_child(prev_row, mui_new_obj(MUIC_String, MUIA_String_Contents, (IPTR)(uintptr_t)"Hello MUI 5", TAG_DONE));
        add_child(prev_box, st->preview_lbl);
        add_child(prev_box, st->preview_gauge);
        add_child(prev_box, prev_row);
        add_child(p_theme, prev_box);

        /* Tab 2: Spacing & Layout */
        APTR p_space = mui_new_obj(MUIC_Group,
            MUIA_Frame, (IPTR)MUIV_Frame_Group,
            MUIA_FrameTitle, (IPTR)(uintptr_t)"Group & Window Spacing (px)",
            TAG_DONE);
        add_child(p_space, make_slider_row("Horiz Spacing:", 2, 16, st->cur.group_spacing_h, &st->sld_sh));
        add_child(p_space, make_slider_row("Vert Spacing:",  2, 16, st->cur.group_spacing_v, &st->sld_sv));
        add_child(p_space, make_slider_row("Inner Pad H:",   1, 12, st->cur.inner_pad_h, &st->sld_ph));
        add_child(p_space, make_slider_row("Inner Pad V:",   1, 12, st->cur.inner_pad_v, &st->sld_pv));
        add_child(p_space, make_slider_row("Window Margin:", 2, 20, st->cur.win_margin, &st->sld_wm));

        /* Tab 3: Pens & Colors */
        APTR p_pens = mui_new_obj(MUIC_Group, TAG_DONE);
        APTR pen_grid = mui_new_obj(MUIC_Group,
            MUIA_Group_Columns, (IPTR)2,
            MUIA_Frame, (IPTR)MUIV_Frame_Group,
            MUIA_FrameTitle, (IPTR)(uintptr_t)"MUI Pens (MPEN_0..MPEN_8)",
            TAG_DONE);
        for (int i = 0; i < MPEN_COUNT; i++) {
            APTR pr = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
            ULONG c = st->cur.pens[i];
            st->pen_cf[i] = mui_new_obj(MUIC_Colorfield,
                MUIA_Colorfield_Red, (IPTR)argb_to_32(c >> 16),
                MUIA_Colorfield_Green, (IPTR)argb_to_32(c >> 8),
                MUIA_Colorfield_Blue, (IPTR)argb_to_32(c),
                MUIA_FixWidth, (IPTR)28,
                MUIA_FixHeight, (IPTR)14,
                TAG_DONE);
            st->pen_txt[i] = mui_new_obj(MUIC_Text,
                MUIA_Text_Contents, (IPTR)(uintptr_t)g_pen_names[i],
                MUIA_FrameVisible, (IPTR)0,
                MUIA_FillArea, (IPTR)0,
                TAG_DONE);
            add_child(pr, st->pen_cf[i]);
            add_child(pr, st->pen_txt[i]);
            add_child(pen_grid, pr);
        }
        APTR btn_rp = make_btn("Reset Theme Pens");
        add_child(p_pens, pen_grid);
        add_child(p_pens, btn_rp);

        /* Tab 4: Fonts & Classes */
        APTR p_cls = mui_new_obj(MUIC_Group, TAG_DONE);
        static char fbuf[96];
        wb_snprintf(fbuf, sizeof(fbuf), "Normal: %s   |   Fixed: %s",
                    st->cur.font_normal, st->cur.font_fixed);
        add_child(p_cls, mui_new_obj(MUIC_Text,
            MUIA_Text_Contents, (IPTR)(uintptr_t)fbuf,
            MUIA_Frame, (IPTR)MUIV_Frame_Text,
            TAG_DONE));
        st->lst_classes = mui_new_obj(MUIC_List, MUIA_Frame, (IPTR)MUIV_Frame_ReadList, TAG_DONE);
        st->lv_classes = mui_new_obj(MUIC_Listview,
            MUIA_Listview_List, (IPTR)(uintptr_t)st->lst_classes,
            TAG_DONE);
        add_child(p_cls, st->lv_classes);

        /* Tab 5: System & Apps */
        APTR p_sys = mui_new_obj(MUIC_Group, TAG_DONE);
        static char vbuf[96];
        const char *dummy[160];
        int ccnt = mui_list_classes(dummy, 160);
        wb_snprintf(vbuf, sizeof(vbuf), "\33c\33bmuimaster.library 20.68060 (MUI 3.8/5) — %d classes", ccnt);
        add_child(p_sys, mui_new_obj(MUIC_Text,
            MUIA_Text_Contents, (IPTR)(uintptr_t)vbuf,
            MUIA_Frame, (IPTR)MUIV_Frame_Text,
            TAG_DONE));
        st->lst_apps = mui_new_obj(MUIC_List, MUIA_Frame, (IPTR)MUIV_Frame_ReadList, TAG_DONE);
        add_child(p_sys, mui_new_obj(MUIC_Listview,
            MUIA_Listview_List, (IPTR)(uintptr_t)st->lst_apps,
            TAG_DONE));
        st->lst_screens = mui_new_obj(MUIC_List, MUIA_Frame, (IPTR)MUIV_Frame_ReadList, TAG_DONE);
        add_child(p_sys, mui_new_obj(MUIC_Listview,
            MUIA_Listview_List, (IPTR)(uintptr_t)st->lst_screens,
            TAG_DONE));

        APTR reg = mui_new_obj(MUIC_Register,
            MUIA_Register_Titles, (IPTR)(uintptr_t)g_pref_tabs,
            TAG_DONE);
        add_child(reg, p_theme);
        add_child(reg, p_space);
        add_child(reg, p_pens);
        add_child(reg, p_cls);
        add_child(reg, p_sys);

        APTR btn_save = make_btn("Save");
        APTR btn_use = make_btn("Use");
        APTR btn_test = make_btn("Test");
        APTR btn_def = make_btn("Defaults");
        APTR btn_cancel = make_btn("Cancel");
        APTR bbar = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
        add_child(bbar, btn_save);
        add_child(bbar, btn_use);
        add_child(bbar, btn_test);
        add_child(bbar, btn_def);
        add_child(bbar, btn_cancel);

        st->txt_status = mui_new_obj(MUIC_Text,
            MUIA_Text_Contents, (IPTR)(uintptr_t)"MUI 3.8/5 ready (ENVARC:MUI/Global.prefs).",
            MUIA_Frame, (IPTR)MUIV_Frame_Text,
            TAG_DONE);

        APTR root = mui_new_obj(MUIC_Group, TAG_DONE);
        add_child(root, reg);
        add_child(root, st->txt_status);
        add_child(root, bbar);

        st->win = mui_new_obj(MUIC_Window,
            MUIA_Window_Title, (IPTR)(uintptr_t)"MUI Preferences — muimaster 20.68060",
            MUIA_Window_ID, (IPTR)MAKE_ID('M','U','I','P'),
            MUIA_Window_LeftEdge, (IPTR)140,
            MUIA_Window_TopEdge, (IPTR)70,
            MUIA_Window_Width, (IPTR)560,
            MUIA_Window_Height, (IPTR)380,
            MUIA_Window_RootObject, (IPTR)(uintptr_t)root,
            TAG_DONE);
        st->app = mui_new_obj(MUIC_Application,
            MUIA_Application_Title, (IPTR)(uintptr_t)"MUI Preferences",
            MUIA_Application_Version, (IPTR)(uintptr_t)"$VER: MUI 20.60 (24.12.2026)",
            MUIA_Application_Base, (IPTR)(uintptr_t)"MUIPREFS",
            MUIA_Application_Description, (IPTR)(uintptr_t)"Clean-room MUI 3.8/5 Preferences",
            MUIA_Application_Window, (IPTR)(uintptr_t)st->win,
            TAG_DONE);

        notify_hook(st->cyc_theme, MUIA_Cycle_Active, MUIV_EveryTime, &st->h_theme, MUIV_TriggerValue);
        notify_hook(st->cyc_frame, MUIA_Cycle_Active, MUIV_EveryTime, &st->h_frame, MUIV_TriggerValue);
        notify_hook(st->chk_border, MUIA_Selected, MUIV_EveryTime, &st->h_border, MUIV_TriggerValue);
        notify_hook(st->chk_bubble, MUIA_Selected, MUIV_EveryTime, &st->h_bubble, MUIV_TriggerValue);
        notify_hook(st->sld_sh, MUIA_Numeric_Value, MUIV_EveryTime, &st->h_spacing, 0);
        notify_hook(st->sld_sv, MUIA_Numeric_Value, MUIV_EveryTime, &st->h_spacing, 0);
        notify_hook(st->sld_ph, MUIA_Numeric_Value, MUIV_EveryTime, &st->h_spacing, 0);
        notify_hook(st->sld_pv, MUIA_Numeric_Value, MUIV_EveryTime, &st->h_spacing, 0);
        notify_hook(st->sld_wm, MUIA_Numeric_Value, MUIV_EveryTime, &st->h_spacing, 0);
        notify_hook(btn_rp, MUIA_Pressed, 0, &st->h_reset_pens, 0);
        notify_hook(btn_save, MUIA_Pressed, 0, &st->h_save, 1);
        notify_hook(btn_use, MUIA_Pressed, 0, &st->h_use, 2);
        notify_hook(btn_test, MUIA_Pressed, 0, &st->h_test, 3);
        notify_hook(btn_def, MUIA_Pressed, 0, &st->h_defaults, 4);
        notify_hook(btn_cancel, MUIA_Pressed, 0, &st->h_cancel, 5);
        notify_hook(st->win, MUIA_Window_CloseRequest, 1, &st->h_cancel, 5);
    }
    mui_prefs_get(&g_muip->cur);
    g_muip->orig = g_muip->cur;
    muip_sync_widgets(g_muip);
    muip_populate_lists(g_muip);
    mui_set(g_muip->win, MUIA_Window_Open, 1);
    intuition_redraw_all();
}

/* ==================== MUI PSI (Public Screen Inspector) ==================== */
typedef struct mui_psi_ui {
    APTR app, win, lst, info;
    struct Hook h_refresh, h_close;
    char rows[4][96];
} mui_psi_ui_t;

static mui_psi_ui_t *g_psi = NULL;

static void psi_fill(mui_psi_ui_t *st) {
    if (!st || !st->lst) return;
    ULONG clr = MUIM_List_Clear;
    boopsi_do_method(st->lst, &clr);
    struct Screen *scr = LockPubScreen("Workbench");
    ULONG w = 1024, h = 768, d = 32;
    if (scr) {
        w = scr->Width; h = scr->Height; d = scr->sc_BitMapPtr ? scr->sc_BitMapPtr->Depth : 32;
        UnlockPubScreen(NULL, scr);
    }
    wb_snprintf(st->rows[0], sizeof(st->rows[0]), "Workbench   %lux%lu   %lu-bit   [Default, Public]",
                (unsigned long)w, (unsigned long)h, (unsigned long)d);
    wb_snprintf(st->rows[1], sizeof(st->rows[1]), "Font: %s / %u   ModeID: 0x%08lX",
                g_wb_prefs.scr_font_name[0] ? g_wb_prefs.scr_font_name : "topaz.font",
                (unsigned)(g_wb_prefs.scr_font_size ? g_wb_prefs.scr_font_size : 8),
                (unsigned long)g_wb_prefs.mode_id);
    wb_snprintf(st->rows[2], sizeof(st->rows[2]), "Active MUI Apps: %d   ARexx Ports ready",
                mui_active_app_count());
    for (int i = 0; i < 3; i++) {
        struct MUIP_List_InsertSingle ins = { MUIM_List_InsertSingle, st->rows[i], MUIV_List_Insert_Bottom };
        boopsi_do_method(st->lst, (Msg)&ins);
    }
}

static ULONG psi_hk_refresh(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj; (void)param;
    psi_fill(g_psi);
    return 0;
}

static ULONG psi_hk_close(struct Hook *h, APTR obj, APTR param) {
    (void)h; (void)obj; (void)param;
    if (g_psi && g_psi->win) mui_set(g_psi->win, MUIA_Window_Open, 0);
    return 0;
}

void wb_app_mui_psi(void) {
    mui_init();
    if (!g_psi) {
        mui_psi_ui_t *st = (mui_psi_ui_t *)wb_zalloc(sizeof(mui_psi_ui_t));
        if (!st) return;
        g_psi = st;
        st->h_refresh.h_Entry = psi_hk_refresh;
        st->h_close.h_Entry = psi_hk_close;
        st->lst = mui_new_obj(MUIC_List, MUIA_Frame, (IPTR)MUIV_Frame_ReadList, TAG_DONE);
        APTR lv = mui_new_obj(MUIC_Listview, MUIA_Listview_List, (IPTR)(uintptr_t)st->lst, TAG_DONE);
        st->info = mui_new_obj(MUIC_Text,
            MUIA_Text_Contents, (IPTR)(uintptr_t)"\33c\33bPublic Screen Inspector (MUI:PSI)",
            MUIA_Frame, (IPTR)MUIV_Frame_Text,
            TAG_DONE);
        APTR br = make_btn("Refresh");
        APTR bc = make_btn("Close");
        APTR bar = mui_new_obj(MUIC_Group, MUIA_Group_Horiz, (IPTR)1, TAG_DONE);
        add_child(bar, br);
        add_child(bar, bc);
        APTR root = mui_new_obj(MUIC_Group, TAG_DONE);
        add_child(root, st->info);
        add_child(root, lv);
        add_child(root, bar);
        st->win = mui_new_obj(MUIC_Window,
            MUIA_Window_Title, (IPTR)(uintptr_t)"PSI — Public Screen Inspector",
            MUIA_Window_ID, (IPTR)MAKE_ID('P','S','I','1'),
            MUIA_Window_LeftEdge, (IPTR)220,
            MUIA_Window_TopEdge, (IPTR)130,
            MUIA_Window_Width, (IPTR)460,
            MUIA_Window_Height, (IPTR)230,
            MUIA_Window_RootObject, (IPTR)(uintptr_t)root,
            TAG_DONE);
        st->app = mui_new_obj(MUIC_Application,
            MUIA_Application_Title, (IPTR)(uintptr_t)"PSI",
            MUIA_Application_Base, (IPTR)(uintptr_t)"MUIPSI",
            MUIA_Application_Window, (IPTR)(uintptr_t)st->win,
            TAG_DONE);
        notify_hook(br, MUIA_Pressed, 0, &st->h_refresh, 0);
        notify_hook(bc, MUIA_Pressed, 0, &st->h_close, 0);
        notify_hook(st->win, MUIA_Window_CloseRequest, 1, &st->h_close, 0);
    }
    psi_fill(g_psi);
    mui_set(g_psi->win, MUIA_Window_Open, 1);
    intuition_redraw_all();
}

#ifdef PFS3_FREESTANDING
static void mp_tok(const char **pp, char *out, size_t cap) {
    const char *p = *pp;
    while (*p == ' ' || *p == '\t') p++;
    size_t i = 0;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && i + 1 < cap) out[i++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && i + 1 < cap) out[i++] = *p++;
    }
    out[i] = '\0';
    *pp = p;
}

int cmd_mui(const char *args) {
    mui_init();
    const char *p = args ? args : "";
    char op[32], a1[32], a2[32];
    mp_tok(&p, op, sizeof(op));
    if (!op[0]) {
        if (wb_desktop_is_running()) { wb_app_prefs_mui(); return 0; }
        wb_strcpy(op, "SHOW");
    }
    if (wb_stricmp(op, "SHOW") == 0) {
        mui_prefs_t mp;
        mui_prefs_get(&mp);
        const char *dummy[160];
        int n = mui_list_classes(dummy, 160);
        kcon_printf("MUI: muimaster.library 20.68060 (MUI 3.8/5)\n");
        kcon_printf("  Theme=%s  FrameStyle=%s  BubbleHelp=%s  ActiveBorder=%s\n",
                    g_theme_short[mp.theme & 3U],
                    mp.frame_style ? "Flat" : "Classic3D",
                    mp.show_bubble_help ? "ON" : "OFF",
                    mp.active_border ? "ON" : "OFF");
        kcon_printf("  Spacing=%ldx%ld  Padding=%ldx%ld  Margin=%ld  Classes=%d\n",
                    (long)mp.group_spacing_h, (long)mp.group_spacing_v,
                    (long)mp.inner_pad_h, (long)mp.inner_pad_v,
                    (long)mp.win_margin, n);
        return 0;
    }
    if (wb_stricmp(op, "THEME") == 0) {
        mp_tok(&p, a1, sizeof(a1));
        mp_tok(&p, a2, sizeof(a2));
        int t = -1;
        if (wb_stricmp(a1, "CLASSIC") == 0) t = MUI_THEME_CLASSIC;
        else if (wb_stricmp(a1, "MAGICWB") == 0) t = MUI_THEME_MAGICWB;
        else if (wb_stricmp(a1, "MODERN") == 0) t = MUI_THEME_MODERN;
        else if (wb_stricmp(a1, "CONTRAST") == 0) t = MUI_THEME_CONTRAST;
        if (t < 0) { kcon_puts("Usage: MUIPrefs THEME CLASSIC|MAGICWB|MODERN|CONTRAST [SAVE]\n"); return 10; }
        mui_prefs_t mp;
        mui_prefs_defaults(&mp, t);
        mui_prefs_set(&mp);
        if (wb_stricmp(a2, "SAVE") == 0) mui_prefs_save(&mp, TRUE);
        kcon_printf("MUIPrefs: theme set to %s%s\n", g_theme_short[t],
                    (wb_stricmp(a2, "SAVE") == 0) ? " (saved)" : "");
        return 0;
    }
    if (wb_stricmp(op, "SPACING") == 0) {
        mp_tok(&p, a1, sizeof(a1));
        mp_tok(&p, a2, sizeof(a2));
        char a3[16];
        mp_tok(&p, a3, sizeof(a3));
        if (!a1[0] || !a2[0]) { kcon_puts("Usage: MUIPrefs SPACING <h> <v> [SAVE]\n"); return 10; }
        mui_prefs_t mp;
        mui_prefs_get(&mp);
        mp.group_spacing_h = wb_atoi(a1);
        mp.group_spacing_v = wb_atoi(a2);
        mui_prefs_set(&mp);
        if (wb_stricmp(a3, "SAVE") == 0) mui_prefs_save(&mp, TRUE);
        kcon_printf("MUIPrefs: spacing=%ldx%ld\n", (long)mp.group_spacing_h, (long)mp.group_spacing_v);
        return 0;
    }
    if (wb_stricmp(op, "SAVE") == 0) {
        mui_prefs_t mp;
        mui_prefs_get(&mp);
        mui_prefs_save(&mp, TRUE);
        kcon_puts("MUIPrefs: saved to ENVARC:MUI/Global.prefs\n");
        return 0;
    }
    if (wb_stricmp(op, "RESET") == 0) {
        mui_prefs_t mp;
        mui_prefs_defaults(&mp, MUI_THEME_CLASSIC);
        mui_prefs_set(&mp);
        mui_prefs_save(&mp, TRUE);
        kcon_puts("MUIPrefs: reset to Classic (MUI 3.8) defaults\n");
        return 0;
    }
    if (wb_stricmp(op, "CLASSES") == 0) {
        const char *names[160];
        int n = mui_list_classes(names, 160);
        kcon_printf("Registered MUI classes (%d):\n", n);
        for (int i = 0; i < n; i++) {
            kcon_printf("  %s\n", names[i] ? names[i] : "(null)");
        }
        return 0;
    }
    if (wb_stricmp(op, "APPS") == 0) {
        int ac = mui_active_app_count();
        kcon_printf("Active MUI applications (%d):\n", ac);
        for (int i = 0; i < ac; i++) {
            kcon_printf("  %s\n", mui_active_app_name(i));
        }
        return 0;
    }
    kcon_puts("Usage: MUIPrefs [SHOW | THEME CLASSIC|MAGICWB|MODERN|CONTRAST [SAVE] | SPACING <h> <v> [SAVE] | SAVE | RESET | CLASSES | APPS]\n");
    return 10;
}

int cmd_psi(const char *args) {
    mui_init();
    const char *p = args ? args : "";
    char op[32];
    mp_tok(&p, op, sizeof(op));
    if (!op[0] && wb_desktop_is_running()) { wb_app_mui_psi(); return 0; }
    struct Screen *scr = LockPubScreen("Workbench");
    if (scr) {
        kcon_printf("Public screens:\n  Workbench  %ux%u  %u-bit  (Default)\n",
                    (unsigned)scr->Width, (unsigned)scr->Height,
                    (unsigned)(scr->sc_BitMapPtr ? scr->sc_BitMapPtr->Depth : 32));
        UnlockPubScreen(NULL, scr);
    } else {
        kcon_puts("Public screens:\n  Workbench  (default)\n");
    }
    return 0;
}
#endif
