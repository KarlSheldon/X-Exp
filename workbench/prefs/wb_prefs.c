#include "wb_port.h"
#include "k68_kernel.h"
#include "workbench_apps.h"
#include "wb_prefs_iff.h"
#include "libraries/asl.h"
#include "libraries/diskfont.h"
#include "libraries/gadtools.h"
#include "libraries/iffparse.h"
#include "libraries/locale.h"
#include "intuition/intuition.h"
#include "utility/date.h"
#include "graphics/displayinfo.h"
#include "libraries/keymap.h"
#include "datatypes/datatypes.h"
#include "rtg/rtg_api.h"
#include "devices/ahi_api.h"
#include "gdrive_ipc.h"
#include "k68_net.h"

extern void gdrive_vfs_get_status(gdrive_ipc_status_t *out);

/* Clean-room AmigaOS 3.2 / NDK 3.2R4 Preferences Editors (ENV:/ENVARC:Sys/<name>.prefs FORM PREF + PRHD):
 *   Font, Palette, ScreenMode, WBPattern, Pointer, Time, Input, Locale,
 *   IControl, Printer, PrinterGfx, PrinterPS, Overscan, Sound, Serial, ASL, Workbench, ReAction */

static void ensure_pref_dirs(const char *path) {
    (void)wb_pref_ensure_parent_dir(path);
}

static void save_pref_iff(const char *path, ULONG chunk_id, const void *data, ULONG sz) {
    ensure_pref_dirs(path);
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return;
    if (InitIFFasFile(iff, path, TRUE) && OpenIFF(iff, IFFF_WRITE) == 0) {
        if (PushChunk(iff, MAKE_ID('P','R','E','F'), ID_FORM, IFFSIZE_UNKNOWN) == 0) {
            (void)wb_pref_write_prhd(iff, 0, 0, 0);
            if (PushChunk(iff, 0, (LONG)chunk_id, (LONG)sz) == 0) {
                WriteChunkBytes(iff, data, (LONG)sz);
                PopChunk(iff);
            }
            PopChunk(iff);
        }
        CloseIFF(iff);
    }
    FreeIFF(iff);
}

static BOOL load_pref_iff_path(const char *path, ULONG chunk_id, void *out, ULONG min_sz, ULONG max_sz) {
    BOOL ok = FALSE;
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return FALSE;
    if (InitIFFasFile(iff, path, FALSE) && OpenIFF(iff, IFFF_READ) == 0) {
        if (StopChunk(iff, MAKE_ID('P','R','E','F'), (LONG)chunk_id) == 0 &&
            ParseIFF(iff, IFFPARSE_SCAN) == 0) {
            LONG got = ReadChunkBytes(iff, out, (LONG)max_sz);
            if (got >= (LONG)min_sz) ok = TRUE;
        }
        CloseIFF(iff);
    }
    FreeIFF(iff);
    return ok;
}

static BOOL load_pref_iff(const char *rel, ULONG chunk_id, void *out, ULONG min_sz, ULONG max_sz) {
    char p[96];
    wb_snprintf(p, sizeof(p), "ENV:Sys/%s", rel);
    if (load_pref_iff_path(p, chunk_id, out, min_sz, max_sz)) return TRUE;
    wb_snprintf(p, sizeof(p), "ENVARC:Sys/%s", rel);
    return load_pref_iff_path(p, chunk_id, out, min_sz, max_sz);
}

static const char *pref_pick_path(const char *rel, char out[96]) {
    wb_snprintf(out, 96, "ENV:Sys/%s", rel);
#ifdef PFS3_FREESTANDING
    fs_stat_t st;
    if (vfs_stat(out, &st) == 0 && st.size > 0) return out;
#endif
    wb_snprintf(out, 96, "ENVARC:Sys/%s", rel);
    return out;
}

static void pref_load_pair(const char *rel, int (*fn)(const char *, wb_prefs_state_t *)) {
    char p[96];
    wb_snprintf(p, sizeof(p), "ENV:Sys/%s", rel);
    if (fn(p, &g_wb_prefs) == 0) return;
    wb_snprintf(p, sizeof(p), "ENVARC:Sys/%s", rel);
    (void)fn(p, &g_wb_prefs);
}

static void pref_save_pair(const char *rel, BOOL save_perm, int (*fn)(const char *, const wb_prefs_state_t *)) {
    char p[96];
    wb_snprintf(p, sizeof(p), "ENV:Sys/%s", rel);
    (void)fn(p, &g_wb_prefs);
    if (save_perm) {
        wb_snprintf(p, sizeof(p), "ENVARC:Sys/%s", rel);
        (void)fn(p, &g_wb_prefs);
    }
}

static const char *prn_drv_id_to_name(uint8_t d) {
    static const char *const names[] = {
        "generic_pdf", "epson_esc2", "postscript", "raw_text",
        "epson_inkjet", "epson_laser", "hp_pcl3", "hp_pcl5",
        "canon_esc", "canon_bj"
    };
    return (d < 10) ? names[d] : "generic";
}

static void pref_save_printer_pair(BOOL save_perm, const k68_prn_prefs_t *pp) {
    char p[96];
    if (!pp) return;
    wb_strncpy(g_wb_prefs.prn_driver_name, prn_drv_id_to_name(pp->driver_mode), 31);
    g_wb_prefs.prn_driver_name[31] = '\0';
    g_wb_prefs.prn_port = pp->transport;
    wb_strncpy(g_wb_prefs.prn_device_name,
               (pp->transport == PRN_TRANS_USB) ? "usbprinter.device" :
               (pp->transport >= PRN_TRANS_WIFI_IPP) ? "bsdsocket.library" : "parallel.device", 31);
    wb_snprintf(p, sizeof(p), "ENV:Sys/printer.prefs");
    (void)wb_pref_save_printer_ex(p, &g_wb_prefs, pp->paper_size, pp->quality,
                                  5, 75, pp, (ULONG)sizeof(*pp));
    if (save_perm) {
        wb_snprintf(p, sizeof(p), "ENVARC:Sys/printer.prefs");
        (void)wb_pref_save_printer_ex(p, &g_wb_prefs, pp->paper_size, pp->quality,
                                      5, 75, pp, (ULONG)sizeof(*pp));
    }
}

void wb_prefs_apply_all(void) {
    pref_load_pair("font.prefs", wb_pref_load_font);
    pref_load_pair("palette.prefs", wb_pref_load_palette);
    pref_load_pair("overscan.prefs", wb_pref_load_overscan);
    if (g_wb_prefs.border_color) gfx_set_border_color(g_wb_prefs.border_color);

    pref_load_pair("screenmode.prefs", wb_pref_load_screenmode);
    if (g_wb_prefs.scr_w >= 320U && g_wb_prefs.scr_h >= 200U &&
        g_wb_prefs.scr_w <= 1920U && g_wb_prefs.scr_h <= 1080U) {
        gfx_set_display_mode(g_wb_prefs.mode_id, g_wb_prefs.scr_w, g_wb_prefs.scr_h,
                             g_wb_prefs.scr_depth ? g_wb_prefs.scr_depth : 32,
                             g_wb_prefs.scr_flags, g_wb_prefs.oscan_x, g_wb_prefs.oscan_y);
    }

    pref_load_pair("wbpattern.prefs", wb_pref_load_wbpattern);
    pref_load_pair("pointer.prefs", wb_pref_load_pointer);

    pref_load_pair("input.prefs", wb_pref_load_input);
    if (g_wb_prefs.inp_keymap[0]) keymap_load_by_name(g_wb_prefs.inp_keymap);

    pref_load_pair("locale.prefs", wb_pref_load_locale);
    if (g_wb_prefs.locale_name[0]) locale_set_default(g_wb_prefs.locale_name);

    pref_load_pair("icontrol.prefs", wb_pref_load_icontrol);
    pref_load_pair("workbench.prefs", wb_pref_load_workbench);
    wb_desktop_set_show_pc_vols(g_wb_prefs.wb_show_pc_vols);

    pref_load_pair("sound.prefs", wb_pref_load_sound);
    pref_load_pair("serial.prefs", wb_pref_load_serial);

    {
        k68_prn_prefs_t pp;
        char path[96];
        ULONG got = 0;
        UBYTE psize = 0, qual = 0;
        prn_reset_default_prefs(&pp);
        pref_pick_path("printer.prefs", path);
        if (wb_pref_load_printer_ex(path, &g_wb_prefs, &psize, &qual, &pp, (ULONG)sizeof(pp), &got) == 0 && got >= 4) {
            prn_set_prefs(&pp);
        }
    }
    pref_load_pair("printergfx.prefs", wb_pref_load_printergfx);
    pref_load_pair("printerps.prefs", wb_pref_load_printerps);
    pref_load_pair("asl.prefs", wb_pref_load_asl);
    pref_load_pair("reaction.prefs", wb_pref_load_reaction);
    g_wb_prefs.theme_id = THEME_WB31;
    pref_load_pair("theme.prefs", wb_pref_load_theme);
    if (g_wb_prefs.theme_id >= 0 && g_wb_prefs.theme_id < theme_count()) {
        rx_theme_t th;
        if (theme_build_preset(g_wb_prefs.theme_id, &th)) {
            theme_set_active_id(g_wb_prefs.theme_id);
            rx_set_theme(&th);
            for (int i = 0; i < 8; i++) g_wb_prefs.palette[i] = th.palette[i];
            g_wb_prefs.wb_pattern = th.desktop_pattern;
            g_wb_prefs.wb_pat_c0 = th.desktop_bg;
            g_wb_prefs.wb_pat_c1 = th.desktop_pat_c1;
            g_wb_prefs.reaction_style = th.style;
            g_wb_prefs.reac_bevel = th.bevel;
            g_wb_prefs.reac_glyph = th.glyph;
            g_wb_prefs.reac_spacing = th.spacing;
            g_wb_prefs.title_gradient = th.title_gradient;
            g_wb_prefs.reac_3d_prop = th.prop_3d;
            g_wb_prefs.reac_3d_label = th.label_3d;
            g_wb_prefs.reac_3d_look = th.look_3d;
        }
    }

    g_wb_prefs.iconset_id = 3;
    wb_strcpy(g_wb_prefs.iconset_slug, "os32");
    g_wb_prefs.iconset_override = TRUE;
    pref_load_pair("iconset.prefs", wb_pref_load_iconset);
    pref_load_pair("menu.prefs", wb_pref_load_menu);
    {
        extern void iconset_init_from_prefs(void);
        iconset_init_from_prefs();
    }

    (void)ahi_load_prefs();

#ifdef PFS3_FREESTANDING
    {
        UBYTE *obuf = NULL; ULONG olen = 0;
        if (wb_file_read_all("ENVARC:Sys/rtc_offset", &obuf, &olen) == 0 && obuf && olen > 0) {
            char tmp[32]; ULONG cp = olen < 31 ? olen : 31;
            wb_memcpy(tmp, obuf, cp); tmp[cp] = 0;
            k68_rtc_set_offset((int64_t)k68_strtol(tmp, NULL, 10));
        }
        if (obuf) wb_free(obuf);
    }
#endif
}

static void save_font_prefs_disk(const char *path) {
    (void)wb_pref_save_font(path, &g_wb_prefs);
}

/* ==================== Font Prefs (Icon / System / Screen Fonts) ==================== */
typedef struct fp_ui_state {
    char  orig_icon_name[64];
    UWORD orig_icon_size;
    UBYTE orig_icon_style;
    BOOL  orig_icon_aa, orig_icon_sh;
    char  orig_sys_name[64];
    UWORD orig_sys_size;
    BOOL  orig_sys_aa, orig_sys_sh;
    char  orig_scr_name[64];
    UWORD orig_scr_size;
    BOOL  orig_menu_aa, orig_menu_sh;
    struct Gadget *glist;
    struct TextFont *hdr_tf;
    struct TextFont *pv_tf[3];
} fp_ui_state_t;

static void fp_reload_previews(fp_ui_state_t *st) {
    for (int i = 0; i < 3; i++) {
        if (st->pv_tf[i]) { CloseFont(st->pv_tf[i]); st->pv_tf[i] = NULL; }
    }
    struct TextAttr ta0 = { g_wb_prefs.icon_font_name, g_wb_prefs.icon_font_size, g_wb_prefs.icon_font_style, 0 };
    struct TextAttr ta1 = { g_wb_prefs.sys_font_name,  g_wb_prefs.sys_font_size,  0, 0 };
    struct TextAttr ta2 = { g_wb_prefs.scr_font_name,  g_wb_prefs.scr_font_size,  0, 0 };
    st->pv_tf[0] = OpenDiskFont(&ta0);
    st->pv_tf[1] = OpenDiskFont(&ta1);
    st->pv_tf[2] = OpenDiskFont(&ta2);
}

static void fp_cleanup_close(struct Window *w) {
    fp_ui_state_t *st = (fp_ui_state_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) {
        if (st->hdr_tf) CloseFont(st->hdr_tf);
        for (int i = 0; i < 3; i++) if (st->pv_tf[i]) CloseFont(st->pv_tf[i]);
        wb_free(st);
    }
}

static void fp_revert(fp_ui_state_t *st) {
    if (!st) return;
    wb_strncpy(g_wb_prefs.icon_font_name, st->orig_icon_name, 63);
    g_wb_prefs.icon_font_size = st->orig_icon_size;
    g_wb_prefs.icon_font_style = st->orig_icon_style;
    g_wb_prefs.icon_font_aa = st->orig_icon_aa;
    g_wb_prefs.icon_font_shadow = st->orig_icon_sh;
    wb_strncpy(g_wb_prefs.sys_font_name, st->orig_sys_name, 63);
    g_wb_prefs.sys_font_size = st->orig_sys_size;
    g_wb_prefs.sys_font_aa = st->orig_sys_aa;
    g_wb_prefs.sys_font_shadow = st->orig_sys_sh;
    wb_strncpy(g_wb_prefs.scr_font_name, st->orig_scr_name, 63);
    g_wb_prefs.scr_font_size = st->orig_scr_size;
    g_wb_prefs.menu_font_aa = st->orig_menu_aa;
    g_wb_prefs.menu_font_shadow = st->orig_menu_sh;
    wb_desktop_apply_prefs();
    wb_desktop_redraw_all();
}

static void font_prefs_ev(struct Window *w, struct IntuiMessage *m) {
    fp_ui_state_t *st = (fp_ui_state_t *)w->UserData;
    if (m->Class == IDCMP_CLOSEWINDOW) { fp_revert(st); fp_cleanup_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g || !st) return;
        if (g->GadgetID >= 1 && g->GadgetID <= 3) {
            struct FontRequester *fo = (struct FontRequester *)AllocAslRequest(ASL_FontRequest, NULL);
            if (fo) {
                if (g->GadgetID == 1) {
                    wb_strncpy(fo->fo_Name, g_wb_prefs.icon_font_name, sizeof(fo->fo_Name) - 1);
                    fo->fo_Attr.ta_YSize = g_wb_prefs.icon_font_size;
                    fo->fo_Attr.ta_Style = g_wb_prefs.icon_font_style;
                } else if (g->GadgetID == 2) {
                    wb_strncpy(fo->fo_Name, g_wb_prefs.sys_font_name, sizeof(fo->fo_Name) - 1);
                    fo->fo_Attr.ta_YSize = g_wb_prefs.sys_font_size;
                } else {
                    wb_strncpy(fo->fo_Name, g_wb_prefs.scr_font_name, sizeof(fo->fo_Name) - 1);
                    fo->fo_Attr.ta_YSize = g_wb_prefs.scr_font_size;
                }
                if (AslRequest(fo, NULL)) {
                    if (g->GadgetID == 1) {
                        wb_strncpy(g_wb_prefs.icon_font_name, fo->fo_Name, 63);
                        g_wb_prefs.icon_font_size = fo->fo_Attr.ta_YSize;
                        g_wb_prefs.icon_font_style = fo->fo_Attr.ta_Style;
                    } else if (g->GadgetID == 2) {
                        wb_strncpy(g_wb_prefs.sys_font_name, fo->fo_Name, 63);
                        g_wb_prefs.sys_font_size = fo->fo_Attr.ta_YSize;
                    } else {
                        wb_strncpy(g_wb_prefs.scr_font_name, fo->fo_Name, 63);
                        g_wb_prefs.scr_font_size = fo->fo_Attr.ta_YSize;
                    }
                    fp_reload_previews(st);
                    wb_desktop_apply_prefs();
                    wb_desktop_redraw_all();
                }
                FreeAslRequest(fo);
            }
        } else if (g->GadgetID >= 10 && g->GadgetID <= 15) {
            BOOL v = gt_get_val(g) ? TRUE : FALSE;
            if (g->GadgetID == 10) g_wb_prefs.icon_font_aa = v;
            else if (g->GadgetID == 11) g_wb_prefs.icon_font_shadow = v;
            else if (g->GadgetID == 12) g_wb_prefs.sys_font_aa = v;
            else if (g->GadgetID == 13) g_wb_prefs.sys_font_shadow = v;
            else if (g->GadgetID == 14) g_wb_prefs.menu_font_aa = v;
            else if (g->GadgetID == 15) g_wb_prefs.menu_font_shadow = v;
            wb_desktop_apply_prefs();
            wb_desktop_redraw_all();
        } else if (g->GadgetID == 4) { /* Save */
            save_font_prefs_disk("ENV:Sys/font.prefs");
            save_font_prefs_disk("ENVARC:Sys/font.prefs");
            fp_cleanup_close(w);
        } else if (g->GadgetID == 5) { /* Use */
            save_font_prefs_disk("ENV:Sys/font.prefs");
            fp_cleanup_close(w);
        } else if (g->GadgetID == 6) { /* Cancel */
            fp_revert(st);
            fp_cleanup_close(w);
        }
    }
}

static void font_prefs_draw(struct Window *w, struct RastPort *rp) {
    fp_ui_state_t *st = (fp_ui_state_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    ULONG hdr = intuition_theme_accent_argb(rp);
    const char *lbls[3] = { "Icon Text:", "Workbench / System Text:", "Menu / Screen Title Text:" };
    const char *names[3] = { g_wb_prefs.icon_font_name, g_wb_prefs.sys_font_name, g_wb_prefs.scr_font_name };
    UWORD sizes[3] = { g_wb_prefs.icon_font_size, g_wb_prefs.sys_font_size, g_wb_prefs.scr_font_size };
    BOOL aas[3] = { g_wb_prefs.icon_font_aa, g_wb_prefs.sys_font_aa, g_wb_prefs.menu_font_aa };
    BOOL shs[3] = { g_wb_prefs.icon_font_shadow, g_wb_prefs.sys_font_shadow, g_wb_prefs.menu_font_shadow };
    BOOL old_aa = TRUE, old_sh = FALSE; ULONG old_sc = 0;
    gfx_get_text_fx(&old_aa, &old_sh, &old_sc);
    for (int i = 0; i < 3; i++) {
        LONG y = 10 + i * 68;
        if (st && st->hdr_tf) SetFont(rp, st->hdr_tf);
        gfx_set_text_fx(TRUE, FALSE, 0);
        char b[112];
        wb_snprintf(b, sizeof(b), "%s %s %upx", lbls[i], names[i], (unsigned)sizes[i]);
        gfx_draw_text_argb(rp, 12, y + 8, b, -1, hdr, 0, FALSE);
        gfx_fill_rect_argb(rp, 12, y + 14, 296, 32, (i == 0) ? 0xFF6688BBU : 0xFFFFFFFFU);
        gfx_draw_bevel(rp, 12, y + 14, 296, 32, TRUE, 0xFFFFFFFFU, 0xFF444444U);
        if (st && st->pv_tf[i]) {
            SetFont(rp, st->pv_tf[i]);
            gfx_set_text_fx(aas[i], shs[i], (i == 0) ? 0x99000000U : 0x66000000U);
            gfx_draw_text_argb(rp, 20, y + 36, "AaBbCc 0123 \xC3\xA9\xC3\xBC\xC3\xB1", -1,
                               (i == 0) ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);
        }
    }
    gfx_set_text_fx(old_aa, old_sh, old_sc);
}

void wb_app_prefs_font(void) {
    fp_ui_state_t *st = (fp_ui_state_t *)wb_zalloc(sizeof(fp_ui_state_t));
    if (!st) return;
    wb_strncpy(st->orig_icon_name, g_wb_prefs.icon_font_name, 63);
    st->orig_icon_size = g_wb_prefs.icon_font_size;
    st->orig_icon_style = g_wb_prefs.icon_font_style;
    st->orig_icon_aa = g_wb_prefs.icon_font_aa;
    st->orig_icon_sh = g_wb_prefs.icon_font_shadow;
    wb_strncpy(st->orig_sys_name, g_wb_prefs.sys_font_name, 63);
    st->orig_sys_size = g_wb_prefs.sys_font_size;
    st->orig_sys_aa = g_wb_prefs.sys_font_aa;
    st->orig_sys_sh = g_wb_prefs.sys_font_shadow;
    wb_strncpy(st->orig_scr_name, g_wb_prefs.scr_font_name, 63);
    st->orig_scr_size = g_wb_prefs.scr_font_size;
    st->orig_menu_aa = g_wb_prefs.menu_font_aa;
    st->orig_menu_sh = g_wb_prefs.menu_font_shadow;
    st->hdr_tf = font_builtin_topaz(8);
    fp_reload_previews(st);

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ng1 = { 322, 46, 128, 22, (STRPTR)"Select Icon...", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ng1, NULL);
    struct NewGadget na1 = { 322, 72, 18, 16, (STRPTR)"AA", NULL, 10, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ta1[] = { { GTCB_Checked, g_wb_prefs.icon_font_aa ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &na1, ta1);
    struct NewGadget ns1 = { 378, 72, 18, 16, (STRPTR)"Shadow", NULL, 11, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ts1[] = { { GTCB_Checked, g_wb_prefs.icon_font_shadow ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &ns1, ts1);

    struct NewGadget ng2 = { 322, 114, 128, 22, (STRPTR)"Select Sys...", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ng2, NULL);
    struct NewGadget na2 = { 322, 140, 18, 16, (STRPTR)"AA", NULL, 12, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ta2[] = { { GTCB_Checked, g_wb_prefs.sys_font_aa ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &na2, ta2);
    struct NewGadget ns2 = { 378, 140, 18, 16, (STRPTR)"Shadow", NULL, 13, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ts2[] = { { GTCB_Checked, g_wb_prefs.sys_font_shadow ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &ns2, ts2);

    struct NewGadget ng3 = { 322, 182, 128, 22, (STRPTR)"Select Menu...", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ng3, NULL);
    struct NewGadget na3 = { 322, 208, 18, 16, (STRPTR)"AA", NULL, 14, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ta3[] = { { GTCB_Checked, g_wb_prefs.menu_font_aa ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &na3, ta3);
    struct NewGadget ns3 = { 378, 208, 18, 16, (STRPTR)"Shadow", NULL, 15, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ts3[] = { { GTCB_Checked, g_wb_prefs.menu_font_shadow ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &ns3, ts3);

    struct NewGadget ngs = { 16, 246, 90, 22, (STRPTR)"Save", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngs, NULL);
    struct NewGadget ngu = { 190, 246, 90, 22, (STRPTR)"Use", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngu, NULL);
    struct NewGadget ngc = { 364, 246, 90, 22, (STRPTR)"Cancel", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngc, NULL);
    st->glist = glist;

    struct TagItem wt[] = {
        { WA_Left, 230 }, { WA_Top, 140 }, { WA_Width, 480 }, { WA_Height, 300 },
        { WA_Title, (ULONG)(uintptr_t)"Font Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { WA_UserData, (ULONG)(uintptr_t)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->OnRedraw = font_prefs_draw;
        w->OnEvent = font_prefs_ev;
        w->OnClose = fp_cleanup_close;
    } else {
        FreeGadgets(glist);
        if (st->hdr_tf) CloseFont(st->hdr_tf);
        for (int i = 0; i < 3; i++) if (st->pv_tf[i]) CloseFont(st->pv_tf[i]);
        wb_free(st);
    }
    intuition_redraw_all();
}

/* ==================== Palette Prefs ==================== */
static const char *const g_pal_names[5] = { "AmigaOS 3.1", "MagicWB 8-Col", "AmigaOS 3.2", "Retro OS 1.3", NULL };
static const ULONG g_pal_presets[4][8] = {
    { 0xFFAAAAAAU, 0xFF000000U, 0xFFFFFFFFU, 0xFF6688BBU, 0xFFEE4444U, 0xFF44AA44U, 0xFFEEAA22U, 0xFF777777U },
    { 0xFF959595U, 0xFF000000U, 0xFFFFFFFFU, 0xFF3B67A2U, 0xFF7B7B7BU, 0xFFAFAFAFU, 0xFFAA907CU, 0xFFFFA997U },
    { 0xFFB4B6BAU, 0xFF10141AU, 0xFFFFFFFFU, 0xFF2E69B5U, 0xFFD9413BU, 0xFF3AA65DU, 0xFFF0B429U, 0xFF6E737BU },
    { 0xFF0055AAU, 0xFFFFFFFFU, 0xFF000022U, 0xFFFF8800U, 0xFFDD2222U, 0xFF22BB22U, 0xFFFFCC00U, 0xFF6699CCU },
};

typedef struct pal_st {
    ULONG edit[8], orig[8];
    int   orig_preset, preset, sel_pen;
    struct Gadget *glist, *g_r, *g_g, *g_b, *g_cyc;
} pal_st_t;

static void pal_sync_sliders(pal_st_t *st, struct Window *w) {
    ULONG c = st->edit[st->sel_pen & 7];
    if (st->g_r) { struct TagItem t[] = { { GTSL_Level, (c >> 16) & 0xFFU }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(st->g_r, w, NULL, t); }
    if (st->g_g) { struct TagItem t[] = { { GTSL_Level, (c >> 8) & 0xFFU },  { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(st->g_g, w, NULL, t); }
    if (st->g_b) { struct TagItem t[] = { { GTSL_Level, c & 0xFFU },         { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(st->g_b, w, NULL, t); }
}
static void pal_apply(const ULONG pal[8], int preset) {
    g_wb_prefs.palette_preset = preset;
    for (int i = 0; i < 8; i++) g_wb_prefs.palette[i] = pal[i];
    g_wb_prefs.wb_pat_c0 = pal[0];
    g_wb_prefs.wb_pat_c1 = gfx_argb_shade(pal[0], gfx_argb_luma(pal[0]) < 110 ? 22 : -18);
    wb_desktop_apply_prefs();
    wb_desktop_redraw_all();
}
static void pal_close(struct Window *w) {
    pal_st_t *st = (pal_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void pal_draw(struct Window *w, struct RastPort *rp) {
    pal_st_t *st = (pal_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    for (int i = 0; i < 8; i++) {
        LONG sx = 14 + i * 30;
        gfx_fill_rect_argb(rp, sx, 10, 26, 24, st->edit[i]);
        gfx_draw_bevel(rp, sx, 10, 26, 24, (i == st->sel_pen), 0xFFFFFFFFU, 0xFF000000U);
        if (i == st->sel_pen) gfx_draw_bevel(rp, sx - 2, 8, 30, 28, FALSE, 0xFFFFFF00U, 0xFF222222U);
    }
    ULONG c = st->edit[st->sel_pen & 7];
    gfx_fill_rect_argb(rp, 264, 10, 108, 48, c);
    gfx_draw_bevel(rp, 264, 10, 108, 48, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    char b[64];
    wb_snprintf(b, sizeof(b), "Pen %d: R=%u G=%u B=%u (#%06X)", st->sel_pen,
                (unsigned)((c >> 16) & 0xFFU), (unsigned)((c >> 8) & 0xFFU),
                (unsigned)(c & 0xFFU), (unsigned)(c & 0xFFFFFFU));
    gfx_draw_text_argb(rp, 14, 162, b, -1, intuition_theme_text_argb(rp), 0, FALSE);
}
static void pal_ev(struct Window *w, struct IntuiMessage *m) {
    pal_st_t *st = (pal_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { pal_apply(st->orig, st->orig_preset); pal_close(w); return; }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft, iy = m->MouseY - w->BorderTop;
        if (iy >= 8 && iy < 38 && ix >= 14 && ix < 14 + 8 * 30) {
            st->sel_pen = (int)((ix - 14) / 30);
            pal_sync_sliders(st, w);
            intuition_redraw_window(w);
        }
    } else if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        ULONG c = st->edit[st->sel_pen & 7];
        ULONG r = (c >> 16) & 0xFFU, gr = (c >> 8) & 0xFFU, b = c & 0xFFU;
        if (g->GadgetID == 1) {
            st->preset = (int)(gt_get_val(g) & 3U);
            for (int i = 0; i < 8; i++) st->edit[i] = g_pal_presets[st->preset][i];
            pal_sync_sliders(st, w);
            pal_apply(st->edit, st->preset);
        } else if (g->GadgetID == 2) { r = gt_get_val(g) & 0xFFU; st->edit[st->sel_pen & 7] = 0xFF000000U | (r << 16) | (gr << 8) | b; pal_apply(st->edit, st->preset); }
        else if (g->GadgetID == 3) { gr = gt_get_val(g) & 0xFFU; st->edit[st->sel_pen & 7] = 0xFF000000U | (r << 16) | (gr << 8) | b; pal_apply(st->edit, st->preset); }
        else if (g->GadgetID == 4) { b = gt_get_val(g) & 0xFFU; st->edit[st->sel_pen & 7] = 0xFF000000U | (r << 16) | (gr << 8) | b; pal_apply(st->edit, st->preset); }
        else if (g->GadgetID == 5 || g->GadgetID == 6) {
            BOOL sv = (g->GadgetID == 5);
            pal_apply(st->edit, st->preset);
            pref_save_pair("palette.prefs", sv, wb_pref_save_palette);
            pal_close(w); return;
        } else if (g->GadgetID == 7) { pal_apply(st->orig, st->orig_preset); pal_close(w); return; }
        intuition_redraw_window(w);
    }
}
void wb_app_prefs_palette(void) {
    pal_st_t *st = (pal_st_t *)wb_zalloc(sizeof(pal_st_t));
    if (!st) return;
    st->orig_preset = st->preset = g_wb_prefs.palette_preset;
    for (int i = 0; i < 8; i++) st->orig[i] = st->edit[i] = g_wb_prefs.palette[i];
    ULONG c = st->edit[0];
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngc = { 14, 62, 236, 22, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem ct[] = { { GTCY_Labels, (IPTR)g_pal_names }, { GTCY_Active, (IPTR)st->preset }, { TAG_DONE, 0 } };
    st->g_cyc = g = CreateGadgetA(CYCLE_KIND, g, &ngc, ct);
    struct NewGadget ngr = { 46, 94, 326, 18, (STRPTR)"R:", NULL, 2, 0, NULL, NULL };
    struct TagItem tr[] = { { GTSL_Min, 0 }, { GTSL_Max, 255 }, { GTSL_Level, (c >> 16) & 0xFFU }, { TAG_DONE, 0 } };
    st->g_r = g = CreateGadgetA(SLIDER_KIND, g, &ngr, tr);
    struct NewGadget ngg = { 46, 118, 326, 18, (STRPTR)"G:", NULL, 3, 0, NULL, NULL };
    struct TagItem tg[] = { { GTSL_Min, 0 }, { GTSL_Max, 255 }, { GTSL_Level, (c >> 8) & 0xFFU }, { TAG_DONE, 0 } };
    st->g_g = g = CreateGadgetA(SLIDER_KIND, g, &ngg, tg);
    struct NewGadget ngb = { 46, 142, 326, 18, (STRPTR)"B:", NULL, 4, 0, NULL, NULL };
    struct TagItem tb[] = { { GTSL_Min, 0 }, { GTSL_Max, 255 }, { GTSL_Level, c & 0xFFU }, { TAG_DONE, 0 } };
    st->g_b = g = CreateGadgetA(SLIDER_KIND, g, &ngb, tb);
    struct NewGadget ngs = { 14, 192, 90, 22, (STRPTR)"Save", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngs, NULL);
    struct NewGadget ngu = { 148, 192, 90, 22, (STRPTR)"Use", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngu, NULL);
    struct NewGadget ngcl = { 282, 192, 90, 22, (STRPTR)"Cancel", NULL, 7, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngcl, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 280 }, { WA_Top, 160 }, { WA_Width, 406 }, { WA_Height, 244 },
        { WA_Title, (IPTR)"Palette Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = pal_draw; w->OnEvent = pal_ev; w->OnClose = pal_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== WBPattern Prefs ==================== */
static const char *const g_pat_names[6] = { "Solid", "Amiga Grid", "Classic Dither", "Linen", "Stripes", NULL };
static const char *const g_pat_place[3] = { "Workbench", "Windows", NULL };
typedef struct pat_st {
    int orig_wb, orig_win, wb_pat, win_pat, place;
    struct Gadget *glist, *g_pat;
} pat_st_t;
static void pat_close(struct Window *w) {
    pat_st_t *st = (pat_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void pat_draw(struct Window *w, struct RastPort *rp) {
    pat_st_t *st = (pat_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    int pid = st->place ? st->win_pat : st->wb_pat;
    gfx_draw_pattern_rect(rp, 204, 14, 100, 62, pid, g_wb_prefs.wb_pat_c0, gfx_argb_shade(g_wb_prefs.wb_pat_c0, gfx_argb_luma(g_wb_prefs.wb_pat_c0) < 110 ? 22 : -18));
    gfx_draw_bevel(rp, 204, 14, 100, 62, TRUE, 0xFFFFFFFFU, 0xFF000000U);
}
static void pat_ev(struct Window *w, struct IntuiMessage *m) {
    pat_st_t *st = (pat_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) {
        g_wb_prefs.wb_pattern = st->orig_wb; g_wb_prefs.win_pattern = st->orig_win;
        wb_desktop_apply_prefs(); wb_desktop_redraw_all(); pat_close(w); return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) {
            st->place = (int)(gt_get_val(g) & 1U);
            struct TagItem t[] = { { GTCY_Active, (IPTR)(st->place ? st->win_pat : st->wb_pat) }, { TAG_DONE, 0 } };
            GT_SetGadgetAttrsA(st->g_pat, w, NULL, t);
            intuition_redraw_window(w);
        } else if (g->GadgetID == 2) {
            if (st->place) st->win_pat = (int)(gt_get_val(g) % 5U);
            else st->wb_pat = (int)(gt_get_val(g) % 5U);
            g_wb_prefs.wb_pattern = st->wb_pat; g_wb_prefs.win_pattern = st->win_pat;
            wb_desktop_apply_prefs(); wb_desktop_redraw_all();
            intuition_redraw_window(w);
        } else if (g->GadgetID == 3 || g->GadgetID == 4) {
            BOOL sv = (g->GadgetID == 3);
            g_wb_prefs.wb_pattern = st->wb_pat; g_wb_prefs.win_pattern = st->win_pat;
            pref_save_pair("wbpattern.prefs", sv, wb_pref_save_wbpattern);
            wb_desktop_apply_prefs(); wb_desktop_redraw_all(); pat_close(w);
        } else if (g->GadgetID == 5) {
            g_wb_prefs.wb_pattern = st->orig_wb; g_wb_prefs.win_pattern = st->orig_win;
            wb_desktop_apply_prefs(); wb_desktop_redraw_all(); pat_close(w);
        }
    }
}
void wb_app_prefs_wbpattern(void) {
    pat_st_t *st = (pat_st_t *)wb_zalloc(sizeof(pat_st_t));
    if (!st) return;
    st->orig_wb = st->wb_pat = g_wb_prefs.wb_pattern;
    st->orig_win = st->win_pat = g_wb_prefs.win_pattern;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 30, 174, 22, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_pat_place }, { GTCY_Active, 0 }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 62, 174, 22, NULL, NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)g_pat_names }, { GTCY_Active, (IPTR)st->wb_pat }, { TAG_DONE, 0 } };
    st->g_pat = g = CreateGadgetA(CYCLE_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 108, 86, 22, (STRPTR)"Save", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 116, 108, 86, 22, (STRPTR)"Use", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 216, 108, 86, 22, (STRPTR)"Cancel", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 200 }, { WA_Width, 334 }, { WA_Height, 158 },
        { WA_Title, (IPTR)"WBPattern Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = pat_draw; w->OnEvent = pat_ev; w->OnClose = pat_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

typedef struct sm_pref_st {
    ULONG ids[64];
    char  labels[64][44];
    const char *page_ptrs[11];
    UWORD w[64], h[64], max_d[64];
    ULONG flags[64];
    int   count, page_off, sel;
    ULONG orig_id, orig_w, orig_h, orig_flags;
    UBYTE orig_d, edit_d;
    ULONG edit_flags;
    WORD  orig_ox, orig_oy;
    struct Gadget *glist, *g_list, *g_dep, *g_43, *g_scan, *g_lace;
} sm_pref_st_t;

static const UWORD g_sm_depths[5] = { 2, 4, 8, 16, 32 };
static const char *const g_sm_depth_lbls[6] = { "2-bit (4 col)", "4-bit (16 col)", "8-bit (256 col)", "16-bit (HiColor)", "32-bit (TrueColor)", NULL };

static int sm_depth_idx(UBYTE d) {
    if (d <= 2) return 0;
    if (d <= 4) return 1;
    if (d <= 8) return 2;
    if (d <= 16) return 3;
    return 4;
}

static void sm_pref_fill_page(sm_pref_st_t *st) {
    int np = 0;
    for (int i = st->page_off; i < st->count && np < 10; i++) st->page_ptrs[np++] = st->labels[i];
    st->page_ptrs[np] = NULL;
}

static void sm_pref_sync_gadgets(sm_pref_st_t *st, struct Window *w) {
    if (st->g_list) {
        sm_pref_fill_page(st);
        int local_sel = (st->sel >= st->page_off && st->sel < st->page_off + 10) ? (st->sel - st->page_off) : 0;
        struct TagItem t[] = { { GTLV_Labels, (IPTR)st->page_ptrs }, { GTLV_Selected, (IPTR)local_sel }, { TAG_DONE, 0 } };
        GT_SetGadgetAttrsA(st->g_list, w, NULL, t);
    }
    if (st->g_dep) { struct TagItem t[] = { { GTCY_Active, (IPTR)sm_depth_idx(st->edit_d) }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(st->g_dep, w, NULL, t); }
    if (st->g_43)  { struct TagItem t[] = { { GTCB_Checked, (st->edit_flags & GFX_MF_ASPECT_4_3) ? 1U : 0U }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(st->g_43, w, NULL, t); }
    if (st->g_scan){ struct TagItem t[] = { { GTCB_Checked, (st->edit_flags & GFX_MF_SCANLINES) ? 1U : 0U }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(st->g_scan, w, NULL, t); }
    if (st->g_lace){ struct TagItem t[] = { { GTCB_Checked, (st->edit_flags & GFX_MF_INTERLACE) ? 1U : 0U }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(st->g_lace, w, NULL, t); }
}

static void save_sm_prefs(const char *path) {
    (void)wb_pref_save_screenmode(path, &g_wb_prefs);
}

static void sm_pref_close(struct Window *w) {
    sm_pref_st_t *st = (sm_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void sm_pref_draw(struct Window *w, struct RastPort *rp) {
    sm_pref_st_t *st = (sm_pref_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    gfx_draw_text_argb(rp, 12, 12, "Display Modes (RTG / VESA / PAL / NTSC / ...):", -1, 0xFF102850U, 0, FALSE);
    if (st && st->count > 0) {
        char pg[48];
        int hi = st->page_off + 10; if (hi > st->count) hi = st->count;
        wb_snprintf(pg, sizeof(pg), "%d-%d of %d", st->page_off + 1, hi, st->count);
        gfx_draw_text_argb(rp, 286, 152, pg, -1, 0xFF222222U, 0, FALSE);
        gfx_fill_rect_argb(rp, 12, 162, iw - 24, 54, 0xFFFFFFFFU);
        gfx_draw_bevel(rp, 12, 162, iw - 24, 54, TRUE, 0xFFFFFFFFU, 0xFF333333U);
        ULONG id = st->ids[st->sel];
        DisplayInfoHandle dh = FindDisplayInfo(id);
        struct MonitorInfo mi; wb_memset(&mi, 0, sizeof(mi));
        GetDisplayInfoData(dh, (UBYTE *)&mi, sizeof(mi), DTAG_MNTR, id);
        const struct MonitorSpec *ms = mi.Mspc;
        char b1[96], b2[96];
        wb_snprintf(b1, sizeof(b1), "Monitor: %s (%s)  %skHz / %sHz",
                    ms ? ms->ms_Name : "?", ms ? ms->ms_Chipset : "?",
                    ms ? ms->ms_HScanKHz : "?", ms ? ms->ms_VScanHz : "?");
        wb_snprintf(b2, sizeof(b2), "ID: 0x%08X  %ux%u  MaxDepth: %ubpp  Flags: 0x%X",
                    (unsigned)id, (unsigned)st->w[st->sel], (unsigned)st->h[st->sel],
                    (unsigned)st->max_d[st->sel], (unsigned)st->edit_flags);
        gfx_draw_text_argb(rp, 20, 180, b1, -1, 0xFF002255U, 0, FALSE);
        gfx_draw_text_argb(rp, 20, 202, b2, -1, 0xFF000000U, 0, FALSE);
    }
}

static void sm_test_revert_and_close(struct Window *tw);

typedef struct sm_test_st {
    ULONG prev_id, prev_w, prev_h, prev_flags;
    UBYTE prev_d;
    WORD  prev_ox, prev_oy;
    ULONG test_id, test_w, test_h, test_flags;
    UBYTE test_d;
    char  label[48];
    ULONG deadline_ms;
    BOOL  closed;
    struct Gadget *glist;
} sm_test_st_t;

static void sm_test_close_only(struct Window *tw) {
    sm_test_st_t *ts = (sm_test_st_t *)tw->UserData;
    struct Gadget *gl = ts ? ts->glist : NULL;
    if (ts) ts->closed = TRUE;
    tw->UserData = NULL;
    CloseWindow(tw);
    if (gl) FreeGadgets(gl);
    if (ts) wb_free(ts);
}

static void sm_test_revert_and_close(struct Window *tw) {
    sm_test_st_t *ts = (sm_test_st_t *)tw->UserData;
    if (!ts || ts->closed) return;
    ULONG pid = ts->prev_id, pw = ts->prev_w, ph = ts->prev_h, pfl = ts->prev_flags;
    UBYTE pd = ts->prev_d;
    WORD  pox = ts->prev_ox, poy = ts->prev_oy;
    sm_test_close_only(tw);
    wb_reconfigure_screen(pid, pw, ph, pd, pfl, pox, poy);
}

static void sm_test_draw(struct Window *tw, struct RastPort *rp) {
    sm_test_st_t *ts = (sm_test_st_t *)tw->UserData;
    intuition_draw_window_bg(tw, rp);
    if (!ts) return;
    ULONG now = wb_millis();
    LONG rem_ms = (ts->deadline_ms > now) ? (LONG)(ts->deadline_ms - now) : 0;
    if (rem_ms > 5000) rem_ms = 5000;
    char line1[80], line2[64];
    wb_snprintf(line1, sizeof(line1), "Testing: %ux%u (%ubpp)",
                (unsigned)ts->test_w, (unsigned)ts->test_h, (unsigned)ts->test_d);
    wb_snprintf(line2, sizeof(line2), "Reverting in %d.%d s...",
                (int)(rem_ms / 1000), (int)((rem_ms % 1000) / 100));
    gfx_draw_text_argb(rp, 14, 18, line1, -1, 0xFF002255U, 0, FALSE);
    gfx_draw_text_argb(rp, 14, 36, ts->label[0] ? ts->label : "ScreenMode Test", -1, 0xFF222222U, 0, FALSE);
    gfx_draw_text_argb(rp, 14, 56, line2, -1, 0xFFAA2222U, 0, FALSE);
    LONG bw = 272;
    gfx_fill_rect_argb(rp, 14, 66, bw, 12, 0xFFDDDDDDU);
    gfx_draw_bevel(rp, 14, 66, bw, 12, TRUE, 0xFFFFFFFFU, 0xFF333333U);
    LONG fw = (bw - 4) * rem_ms / 5000;
    if (fw > 0) gfx_fill_rect_argb(rp, 16, 68, fw, 8, (rem_ms < 1500) ? 0xFFCC3333U : 0xFF3377CCU);
}

static void sm_test_tick(struct Window *tw) {
    sm_test_st_t *ts = (sm_test_st_t *)tw->UserData;
    if (!ts || ts->closed) return;
    ULONG now = wb_millis();
    if (now >= ts->deadline_ms) {
        sm_test_revert_and_close(tw);
        return;
    }
    intuition_redraw_window(tw);
}

static void sm_test_ev(struct Window *tw, struct IntuiMessage *m) {
    sm_test_st_t *ts = (sm_test_st_t *)tw->UserData;
    if (!ts || ts->closed) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { sm_test_revert_and_close(tw); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        if (gid == 1) { /* Keep */
            save_sm_prefs("ENV:Sys/screenmode.prefs");
            sm_test_close_only(tw);
        } else if (gid == 2) { /* Revert */
            sm_test_revert_and_close(tw);
        }
    }
}

static void sm_open_test_window(const sm_pref_st_t *st) {
    if (!st || st->count <= 0) return;
    sm_test_st_t *ts = (sm_test_st_t *)wb_zalloc(sizeof(sm_test_st_t));
    if (!ts) return;
    gfx_get_active_mode(&ts->prev_id, &ts->prev_w, &ts->prev_h, &ts->prev_d,
                        &ts->prev_flags, &ts->prev_ox, &ts->prev_oy);
    ts->test_id = st->ids[st->sel];
    ts->test_w = st->w[st->sel];
    ts->test_h = st->h[st->sel];
    ts->test_d = st->edit_d ? st->edit_d : 32;
    ts->test_flags = st->edit_flags;
    wb_strncpy(ts->label, st->labels[st->sel], sizeof(ts->label) - 1);
    wb_reconfigure_screen(ts->test_id, ts->test_w, ts->test_h, ts->test_d, ts->test_flags,
                          g_wb_prefs.oscan_x, g_wb_prefs.oscan_y);
    ts->deadline_ms = wb_millis() + 5000U;

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngk = { 14, 90, 120, 24, (STRPTR)"Keep", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngk, NULL);
    struct NewGadget ngr = { 166, 90, 120, 24, (STRPTR)"Revert", NULL, 2, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngr, NULL);
    ts->glist = glist;

    struct Screen *scr = intuition_get_wb_screen();
    LONG sw = scr ? scr->Width : 800;
    LONG sh = scr ? scr->Height : 600;
    WORD wx = (sw > 316) ? (WORD)((sw - 310) / 2) : 8;
    WORD wy = (sh > 160) ? (WORD)((sh - 148) / 2) : 24;
    struct TagItem wt[] = {
        { WA_Left, (IPTR)wx }, { WA_Top, (IPTR)wy }, { WA_Width, 310 }, { WA_Height, 148 },
        { WA_Title, (IPTR)"ScreenMode Test (5s)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)ts }, { TAG_DONE, 0 }
    };
    struct Window *tw = OpenWindowTagList(NULL, wt);
    if (tw) {
        tw->OnRedraw = sm_test_draw;
        tw->OnEvent = sm_test_ev;
        tw->OnClose = sm_test_revert_and_close;
        tw->OnTick = sm_test_tick;
    } else {
        FreeGadgets(glist);
        wb_reconfigure_screen(ts->prev_id, ts->prev_w, ts->prev_h, ts->prev_d,
                              ts->prev_flags, ts->prev_ox, ts->prev_oy);
        wb_free(ts);
    }
    intuition_redraw_all();
}

static void sm_pref_ev(struct Window *w, struct IntuiMessage *m) {
    sm_pref_st_t *st = (sm_pref_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { sm_pref_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
            case 1: { /* ListView */
                int pick = st->page_off + (int)gt_get_val(g);
                if (pick >= 0 && pick < st->count) {
                    st->sel = pick;
                    st->edit_d = st->max_d[pick];
                    st->edit_flags = st->flags[pick];
                    sm_pref_sync_gadgets(st, w);
                    intuition_redraw_window(w);
                }
                break;
            }
            case 2: /* Prev Page */
                if (st->page_off >= 10) {
                    st->page_off -= 10;
                    st->sel = st->page_off;
                    st->edit_d = st->max_d[st->sel];
                    st->edit_flags = st->flags[st->sel];
                    sm_pref_sync_gadgets(st, w);
                    intuition_redraw_window(w);
                }
                break;
            case 3: /* Next Page */
                if (st->page_off + 10 < st->count) {
                    st->page_off += 10;
                    st->sel = st->page_off;
                    st->edit_d = st->max_d[st->sel];
                    st->edit_flags = st->flags[st->sel];
                    sm_pref_sync_gadgets(st, w);
                    intuition_redraw_window(w);
                }
                break;
            case 4: st->edit_d = (UBYTE)g_sm_depths[gt_get_val(g) % 5U]; break;
            case 5: if (gt_get_val(g)) st->edit_flags |= GFX_MF_ASPECT_4_3; else st->edit_flags &= ~GFX_MF_ASPECT_4_3; break;
            case 6: if (gt_get_val(g)) st->edit_flags |= GFX_MF_SCANLINES; else st->edit_flags &= ~GFX_MF_SCANLINES; break;
            case 7: if (gt_get_val(g)) st->edit_flags |= GFX_MF_INTERLACE; else st->edit_flags &= ~GFX_MF_INTERLACE; break;
            case 11: /* Test (5-second auto-revert timeout) */
                sm_open_test_window(st);
                break;
            case 8: /* Save */
            case 9: { /* Use */
                ULONG mid = st->ids[st->sel], mw = st->w[st->sel], mh = st->h[st->sel];
                UBYTE md = st->edit_d;
                ULONG mf = st->edit_flags;
                BOOL save = (g->GadgetID == 8);
                sm_pref_close(w);
                wb_reconfigure_screen(mid, mw, mh, md, mf, g_wb_prefs.oscan_x, g_wb_prefs.oscan_y);
                save_sm_prefs("ENV:Sys/screenmode.prefs");
                if (save) save_sm_prefs("ENVARC:Sys/screenmode.prefs");
                return;
            }
            case 10: { /* Cancel */
                ULONG oid = st->orig_id, ow = st->orig_w, oh = st->orig_h, ofl = st->orig_flags;
                UBYTE od = st->orig_d; WORD oox = st->orig_ox, ooy = st->orig_oy;
                sm_pref_close(w);
                wb_reconfigure_screen(oid, ow, oh, od, ofl, oox, ooy);
                return;
            }
            default: break;
        }
    }
}

void wb_app_prefs_screenmode(void) {
    sm_pref_st_t *st = (sm_pref_st_t *)wb_zalloc(sizeof(sm_pref_st_t));
    if (!st) return;
    gfx_get_active_mode(&st->orig_id, &st->orig_w, &st->orig_h, &st->orig_d, &st->orig_flags, &st->orig_ox, &st->orig_oy);
    ULONG id = NextDisplayInfo(INVALID_ID);
    while (id != INVALID_ID && st->count < 64) {
        DisplayInfoHandle dh = FindDisplayInfo(id);
        struct NameInfo ni; struct DimensionInfo di;
        wb_memset(&ni, 0, sizeof(ni)); wb_memset(&di, 0, sizeof(di));
        GetDisplayInfoData(dh, (UBYTE *)&ni, sizeof(ni), DTAG_NAME, id);
        GetDisplayInfoData(dh, (UBYTE *)&di, sizeof(di), DTAG_DIMS, id);
        st->ids[st->count] = id;
        st->w[st->count] = (UWORD)(di.Nominal.MaxX - di.Nominal.MinX + 1);
        st->h[st->count] = (UWORD)(di.Nominal.MaxY - di.Nominal.MinY + 1);
        st->max_d[st->count] = di.MaxDepth;
        st->flags[st->count] = gfx_get_mode_flags(id);
        wb_snprintf(st->labels[st->count], sizeof(st->labels[st->count]), "%s (%ux%u)",
                    (const char *)ni.Name, (unsigned)st->w[st->count], (unsigned)st->h[st->count]);
        if (id == st->orig_id) st->sel = st->count;
        st->count++;
        id = NextDisplayInfo(id);
    }
    if (st->sel >= 10) st->page_off = (st->sel / 10) * 10;
    st->edit_d = st->orig_d ? st->orig_d : 32;
    st->edit_flags = st->orig_flags;
    sm_pref_fill_page(st);

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngl = { 16, 40, 444, 120, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem lt[] = { { GTLV_Labels, (IPTR)st->page_ptrs }, { GTLV_Selected, (IPTR)(st->sel - st->page_off) }, { TAG_DONE, 0 } };
    st->g_list = g = CreateGadgetA(LISTVIEW_KIND, g, &ngl, lt);
    struct NewGadget ngp = { 16, 164, 96, 20, (STRPTR)"Prev Page", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngp, NULL);
    struct NewGadget ngn = { 120, 164, 96, 20, (STRPTR)"Next Page", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngn, NULL);
    struct NewGadget ngd = { 76, 250, 168, 20, (STRPTR)"Depth", NULL, 4, 0, NULL, NULL };
    struct TagItem dt[] = { { GTCY_Labels, (IPTR)g_sm_depth_lbls }, { GTCY_Active, (IPTR)sm_depth_idx(st->edit_d) }, { TAG_DONE, 0 } };
    st->g_dep = g = CreateGadgetA(CYCLE_KIND, g, &ngd, dt);
    struct NewGadget ng43 = { 260, 250, 18, 18, (STRPTR)"4:3", NULL, 5, 0, NULL, NULL };
    struct TagItem t43[] = { { GTCB_Checked, (st->edit_flags & GFX_MF_ASPECT_4_3) ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_43 = g = CreateGadgetA(CHECKBOX_KIND, g, &ng43, t43);
    struct NewGadget ngsc = { 318, 250, 18, 18, (STRPTR)"Scan", NULL, 6, 0, NULL, NULL };
    struct TagItem tsc[] = { { GTCB_Checked, (st->edit_flags & GFX_MF_SCANLINES) ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_scan = g = CreateGadgetA(CHECKBOX_KIND, g, &ngsc, tsc);
    struct NewGadget nglc = { 382, 250, 18, 18, (STRPTR)"Lace", NULL, 7, 0, NULL, NULL };
    struct TagItem tlc[] = { { GTCB_Checked, (st->edit_flags & GFX_MF_INTERLACE) ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_lace = g = CreateGadgetA(CHECKBOX_KIND, g, &nglc, tlc);
    struct NewGadget ngsv = { 16, 286, 86, 22, (STRPTR)"Save", NULL, 8, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngsv, NULL);
    struct NewGadget ngt = { 134, 286, 86, 22, (STRPTR)"Test (5s)", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngt, NULL);
    struct NewGadget ngu = { 252, 286, 86, 22, (STRPTR)"Use", NULL, 9, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngu, NULL);
    struct NewGadget ngc = { 370, 286, 86, 22, (STRPTR)"Cancel", NULL, 10, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &ngc, NULL);
    st->glist = glist;

    struct Screen *scr = intuition_get_wb_screen();
    WORD wx = (scr && scr->Width > 492) ? (WORD)((scr->Width - 476) / 2) : 16;
    WORD wy = (scr && scr->Height > 340) ? (WORD)((scr->Height - 324) / 2) : 24;
    struct TagItem wt[] = {
        { WA_Left, (IPTR)wx }, { WA_Top, (IPTR)wy }, { WA_Width, 490 }, { WA_Height, 336 },
        { WA_Title, (IPTR)"ScreenMode Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = sm_pref_draw; w->OnEvent = sm_pref_ev; w->OnClose = sm_pref_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}
/* ==================== Pointer Prefs ==================== */
static const char *const g_ptr_names[4] = { "AmigaOS 3.1 Arrow", "AmigaOS 3.2 Modern", "Classic OS 1.3", NULL };
typedef struct ptr_st { int orig, cur; struct Gadget *glist; } ptr_st_t;
static void ptr_close(struct Window *w) {
    ptr_st_t *st = (ptr_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void ptr_draw(struct Window *w, struct RastPort *rp) {
    ptr_st_t *st = (ptr_st_t *)w->UserData;
    int preset = st ? (st->cur % 3) : 0;
    intuition_draw_window_bg(w, rp);
    gfx_fill_rect_argb(rp, 224, 14, 56, 48, 0xFF6688BBU);
    gfx_draw_bevel(rp, 224, 14, 56, 48, TRUE, 0xFFFFFFFFU, 0xFF000000U);

    /* Crisp 11x16 arrow bitmap: '.'=transparent, 'B'=outline, 'F'=fill, 'A'=accent/tip */
    static const char *const k_arrow[16] = {
        "B..........",
        "BB.........",
        "BAB........",
        "BAAB.......",
        "BAFOB......",
        "BAFFOB.....",
        "BAFFFOB....",
        "BAFFFFOB...",
        "BAFFFFFOB..",
        "BAFFFFFFOB.",
        "BAFFFBBBBB.",
        "BABFFOB....",
        "BB.BFFOB...",
        "B..BFFOB...",
        "....BFFOB..",
        "....BBBB..."
    };
    ULONG c_out  = 0xFF000000U;
    ULONG c_fill = (preset == 2) ? 0xFFFF8800U : ((preset == 1) ? 0xFF1F2937U : 0xFFEE3333U);
    ULONG c_acc  = (preset == 2) ? 0xFF000000U : ((preset == 1) ? 0xFFFFFFFFU : 0xFFFFFFFFU);
    ULONG c_edge = (preset == 1) ? 0xFFFFFFFFU : 0xFF000000U;

    const LONG ox = 240, oy = 21, sc = 2;
    for (int r = 0; r < 16; r++) {
        for (int c = 0; c < 11; c++) {
            char ch = k_arrow[r][c];
            if (ch == '.') continue;
            ULONG col = c_out;
            if (ch == 'B') col = c_edge;
            else if (ch == 'A') col = c_acc;
            else if (ch == 'F') col = c_fill;
            else if (ch == 'O') col = c_fill;
            gfx_fill_rect_argb(rp, ox + c * sc, oy + r * sc, sc, sc, col);
        }
    }
}
static void ptr_ev(struct Window *w, struct IntuiMessage *m) {
    ptr_st_t *st = (ptr_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { g_wb_prefs.pointer_preset = st->orig; wb_desktop_apply_prefs(); ptr_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { st->cur = (int)(gt_get_val(g) % 3U); g_wb_prefs.pointer_preset = st->cur; wb_desktop_apply_prefs(); intuition_redraw_window(w); }
        else if (g->GadgetID == 2 || g->GadgetID == 3) {
            BOOL sv = (g->GadgetID == 2);
            g_wb_prefs.pointer_preset = st->cur;
            pref_save_pair("pointer.prefs", sv, wb_pref_save_pointer);
            ptr_close(w);
        } else if (g->GadgetID == 4) { g_wb_prefs.pointer_preset = st->orig; wb_desktop_apply_prefs(); ptr_close(w); }
    }
}
void wb_app_prefs_pointer(void) {
    ptr_st_t *st = (ptr_st_t *)wb_zalloc(sizeof(ptr_st_t));
    if (!st) return;
    st->orig = st->cur = g_wb_prefs.pointer_preset % 3;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 36, 198, 22, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_ptr_names }, { GTCY_Active, (IPTR)st->cur }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 86, 80, 22, (STRPTR)"Save", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 108, 86, 80, 22, (STRPTR)"Use", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 200, 86, 80, 22, (STRPTR)"Cancel", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 200 }, { WA_Width, 310 }, { WA_Height, 138 },
        { WA_Title, (IPTR)"Pointer Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ptr_draw; w->OnEvent = ptr_ev; w->OnClose = ptr_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Time Prefs ==================== */
typedef struct time_st {
    struct Gadget *glist, *g_yr, *g_mo, *g_dy, *g_hr, *g_mn;
    char msg[64];
} time_st_t;
static void time_close(struct Window *w) {
    time_st_t *st = (time_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void time_draw(struct Window *w, struct RastPort *rp) {
    time_st_t *st = (time_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    struct ClockData cd; ULONG ep = wb_unix_time();
    Amiga2Date(ep > 252460800U ? ep - 252460800U : 0, &cd);
    char b[64]; wb_snprintf(b, sizeof(b), "Current: %04u-%02u-%02u %02u:%02u:%02u UTC", cd.year, cd.month, cd.mday, cd.hour, cd.min, cd.sec);
    gfx_draw_text_argb(rp, 14, 16, b, -1, 0xFF002255U, 0, FALSE);
    if (st && st->msg[0]) gfx_draw_text_argb(rp, 14, 96, st->msg, -1, 0xFF225522U, 0, FALSE);
}
static void time_ev(struct Window *w, struct IntuiMessage *m) {
    time_st_t *st = (time_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { time_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 6 || g->GadgetID == 7) {
            struct ClockData cd; wb_memset(&cd, 0, sizeof(cd));
            cd.year  = (UWORD)wb_atoi(((struct StringInfo *)st->g_yr->SpecialInfo)->Buffer);
            cd.month = (UWORD)wb_atoi(((struct StringInfo *)st->g_mo->SpecialInfo)->Buffer);
            cd.mday  = (UWORD)wb_atoi(((struct StringInfo *)st->g_dy->SpecialInfo)->Buffer);
            cd.hour  = (UWORD)wb_atoi(((struct StringInfo *)st->g_hr->SpecialInfo)->Buffer);
            cd.min   = (UWORD)wb_atoi(((struct StringInfo *)st->g_mn->SpecialInfo)->Buffer);
            if (cd.year < 1978) cd.year = 2026;
            if (cd.month < 1 || cd.month > 12) cd.month = 1;
            if (cd.mday < 1 || cd.mday > 31) cd.mday = 1;
            ULONG target_unix = Date2Amiga(&cd) + 252460800U;
#ifdef PFS3_FREESTANDING
            int64_t hw = (int64_t)wb_unix_time() - k68_rtc_get_offset();
            int64_t delta = (int64_t)target_unix - hw;
            k68_rtc_set_offset(delta);
            if (g->GadgetID == 6) {
                char ob[32]; wb_snprintf(ob, sizeof(ob), "%lld\n", (long long)delta);
                ensure_pref_dirs("ENVARC:Sys/rtc_offset");
                wb_file_write_all("ENVARC:Sys/rtc_offset", ob, (uint32_t)wb_strlen(ob));
            }
#else
            (void)target_unix;
#endif
            wb_strcpy(st->msg, g->GadgetID == 6 ? "Saved RTC offset." : "Applied RTC offset.");
            intuition_redraw_window(w);
        } else if (g->GadgetID == 8) time_close(w);
    }
}
void wb_app_prefs_time(void) {
    time_st_t *st = (time_st_t *)wb_zalloc(sizeof(time_st_t));
    if (!st) return;
    struct ClockData cd; ULONG ep = wb_unix_time();
    Amiga2Date(ep > 252460800U ? ep - 252460800U : 0, &cd);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 48, 46, 56, 20, (STRPTR)"Y:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTIN_Number, cd.year }, { GTIN_MaxChars, 6 }, { TAG_DONE, 0 } };
    st->g_yr = g = CreateGadgetA(INTEGER_KIND, g, &n1, t1);
    struct NewGadget n2 = { 132, 46, 40, 20, (STRPTR)"M:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTIN_Number, cd.month }, { GTIN_MaxChars, 4 }, { TAG_DONE, 0 } };
    st->g_mo = g = CreateGadgetA(INTEGER_KIND, g, &n2, t2);
    struct NewGadget n3 = { 200, 46, 40, 20, (STRPTR)"D:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTIN_Number, cd.mday }, { GTIN_MaxChars, 4 }, { TAG_DONE, 0 } };
    st->g_dy = g = CreateGadgetA(INTEGER_KIND, g, &n3, t3);
    struct NewGadget n4 = { 48, 72, 48, 20, (STRPTR)"H:", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTIN_Number, cd.hour }, { GTIN_MaxChars, 4 }, { TAG_DONE, 0 } };
    st->g_hr = g = CreateGadgetA(INTEGER_KIND, g, &n4, t4);
    struct NewGadget n5 = { 132, 72, 48, 20, (STRPTR)"m:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTIN_Number, cd.min }, { GTIN_MaxChars, 4 }, { TAG_DONE, 0 } };
    st->g_mn = g = CreateGadgetA(INTEGER_KIND, g, &n5, t5);
    struct NewGadget n6 = { 14, 126, 86, 22, (STRPTR)"Save", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    struct NewGadget n7 = { 114, 126, 86, 22, (STRPTR)"Use", NULL, 7, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n7, NULL);
    struct NewGadget n8 = { 214, 126, 86, 22, (STRPTR)"Cancel", NULL, 8, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n8, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 290 }, { WA_Top, 190 }, { WA_Width, 330 }, { WA_Height, 178 },
        { WA_Title, (IPTR)"Time Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = time_draw; w->OnEvent = time_ev; w->OnClose = time_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Input Prefs ==================== */
typedef struct inp_st {
    char km_names[12][20];
    const char *km_ptrs[13];
    int km_cnt, km_sel;
    int speed, dbl_ms, rpt_delay, rpt_rate;
    BOOL accel;
    struct Gadget *glist;
} inp_st_t;
static void inp_close(struct Window *w) {
    inp_st_t *st = (inp_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void inp_draw(struct Window *w, struct RastPort *rp) {
    inp_st_t *st = (inp_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[96];
    wb_snprintf(b, sizeof(b), "Speed: %dx  DblClk: %d ms  Rpt: %d/%d ms", st->speed, st->dbl_ms, st->rpt_delay, st->rpt_rate);
    gfx_draw_text_argb(rp, 14, 142, b, -1, 0xFF002255U, 0, FALSE);
}
static void inp_ev(struct Window *w, struct IntuiMessage *m) {
    inp_st_t *st = (inp_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { inp_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) st->km_sel = (int)(gt_get_val(g) % (ULONG)(st->km_cnt ? st->km_cnt : 1));
        else if (g->GadgetID == 2) { st->speed = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) { st->dbl_ms = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 7) { st->rpt_delay = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 8) { st->accel = (gt_get_val(g) != 0); }
        else if (g->GadgetID == 4 || g->GadgetID == 5) {
            BOOL sv = (g->GadgetID == 4);
            const char *km = st->km_names[st->km_sel];
            g_wb_prefs.mouse_speed = st->speed; g_wb_prefs.dblclick_ms = st->dbl_ms;
            g_wb_prefs.inp_rpt_delay_ms = st->rpt_delay; g_wb_prefs.inp_rpt_rate_ms = st->rpt_rate;
            g_wb_prefs.inp_mouse_accel = st->accel;
            wb_strncpy(g_wb_prefs.inp_keymap, km, 31);
            keymap_load_by_name(km);
            wb_desktop_apply_prefs();
            pref_save_pair("input.prefs", sv, wb_pref_save_input);
            inp_close(w);
        } else if (g->GadgetID == 6) inp_close(w);
    }
}
void wb_app_prefs_input(void) {
    inp_st_t *st = (inp_st_t *)wb_zalloc(sizeof(inp_st_t));
    if (!st) return;
    st->speed = g_wb_prefs.mouse_speed ? g_wb_prefs.mouse_speed : 1;
    st->dbl_ms = g_wb_prefs.dblclick_ms ? g_wb_prefs.dblclick_ms : 400;
    st->rpt_delay = g_wb_prefs.inp_rpt_delay_ms ? g_wb_prefs.inp_rpt_delay_ms : 500;
    st->rpt_rate = g_wb_prefs.inp_rpt_rate_ms ? g_wb_prefs.inp_rpt_rate_ms : 40;
    st->accel = g_wb_prefs.inp_mouse_accel;
    wb_strcpy(st->km_names[st->km_cnt++], "usa1");
    wb_dirent_t ents[16];
    int n = wb_dir_list("KEYMAPS:", ents, 16);
    for (int i = 0; i < n && st->km_cnt < 12; i++) {
        if (ents[i].is_dir || wb_strstr(ents[i].name, ".info")) continue;
        if (wb_stricmp(ents[i].name, "usa1") == 0) continue;
        wb_strncpy(st->km_names[st->km_cnt++], ents[i].name, 19);
    }
    for (int i = 0; i < st->km_cnt; i++) {
        st->km_ptrs[i] = st->km_names[i];
        if (wb_stricmp(st->km_names[i], keymap_current_name()) == 0) st->km_sel = i;
    }
    st->km_ptrs[st->km_cnt] = NULL;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 92, 32, 224, 22, (STRPTR)"KeyMap:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)st->km_ptrs }, { GTCY_Active, (IPTR)st->km_sel }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n2 = { 92, 60, 224, 18, (STRPTR)"Speed:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTSL_Min, 1 }, { GTSL_Max, 4 }, { GTSL_Level, (IPTR)st->speed }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n2, t2);
    struct NewGadget n3 = { 92, 84, 224, 18, (STRPTR)"DblClk:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTSL_Min, 150 }, { GTSL_Max, 900 }, { GTSL_Level, (IPTR)st->dbl_ms }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n3, t3);
    struct NewGadget n7 = { 92, 108, 224, 18, (STRPTR)"RptDly:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTSL_Min, 100 }, { GTSL_Max, 1200 }, { GTSL_Level, (IPTR)st->rpt_delay }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n7, t7);
    struct NewGadget n8 = { 92, 130, 18, 18, (STRPTR)"Mouse Acceleration", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTCB_Checked, st->accel ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n8, t8);
    struct NewGadget n4 = { 14, 168, 90, 22, (STRPTR)"Save", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 120, 168, 90, 22, (STRPTR)"Use", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 226, 168, 90, 22, (STRPTR)"Cancel", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 280 }, { WA_Top, 175 }, { WA_Width, 344 }, { WA_Height, 220 },
        { WA_Title, (IPTR)"Input Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = inp_draw; w->OnEvent = inp_ev; w->OnClose = inp_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Locale Prefs (LCLE 860B) ==================== */
static const char *const g_locales[7] = { "english_USA", "english_GB", "deutsch", "francais", "espanol", "italiano", NULL };
static const char *const g_loc_countries[7] = { "United States", "United Kingdom", "Germany", "France", "Spain", "Italy", NULL };
static const char *const g_loc_langs[7] = { "english", "english", "deutsch", "francais", "espanol", "italiano", NULL };
static const char *const g_loc_meas[4] = { "ISO (Metric)", "American", "Imperial", NULL };
static const char *const g_loc_tfmt[3] = { "24-hour", "12-hour AM/PM", NULL };
typedef struct loc_st { int sel, meas, tfmt, gmt_hr; struct Gadget *glist; } loc_st_t;
static void loc_close(struct Window *w) {
    loc_st_t *st = (loc_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void loc_draw(struct Window *w, struct RastPort *rp) {
    loc_st_t *st = (loc_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[80];
    wb_snprintf(b, sizeof(b), "Country: %s  (GMT %s%d:00)",
                g_loc_countries[st->sel % 6],
                st->gmt_hr >= 0 ? "+" : "", st->gmt_hr);
    gfx_draw_text_argb(rp, 14, 128, b, -1, 0xFF002255U, 0, FALSE);
}
static void loc_ev(struct Window *w, struct IntuiMessage *m) {
    loc_st_t *st = (loc_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { loc_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { st->sel = (int)(gt_get_val(g) % 6U); intuition_redraw_window(w); }
        else if (g->GadgetID == 5) { st->meas = (int)(gt_get_val(g) % 3U); }
        else if (g->GadgetID == 6) { st->tfmt = (int)(gt_get_val(g) & 1U); }
        else if (g->GadgetID == 7) { st->gmt_hr = (int)gt_get_val(g) - 12; intuition_redraw_window(w); }
        else if (g->GadgetID == 2 || g->GadgetID == 3) {
            BOOL sv = (g->GadgetID == 2);
            wb_strncpy(g_wb_prefs.locale_name, g_locales[st->sel], 31);
            wb_strncpy(g_wb_prefs.loc_country, g_loc_countries[st->sel], 31);
            wb_strncpy(g_wb_prefs.loc_lang, g_loc_langs[st->sel], 31);
            g_wb_prefs.loc_measuring_sys = (UBYTE)st->meas;
            g_wb_prefs.loc_time_fmt = (UBYTE)st->tfmt;
            g_wb_prefs.loc_gmt_offset_min = (LONG)(st->gmt_hr * 60);
            locale_set_default(g_wb_prefs.locale_name);
            pref_save_pair("locale.prefs", sv, wb_pref_save_locale);
            loc_close(w);
        } else if (g->GadgetID == 4) loc_close(w);
    }
}
void wb_app_prefs_locale(void) {
    loc_st_t *st = (loc_st_t *)wb_zalloc(sizeof(loc_st_t));
    if (!st) return;
    for (int i = 0; i < 6; i++) if (wb_stricmp(g_locales[i], g_wb_prefs.locale_name) == 0) st->sel = i;
    st->meas = g_wb_prefs.loc_measuring_sys % 3;
    st->tfmt = g_wb_prefs.loc_time_fmt & 1;
    st->gmt_hr = (int)(g_wb_prefs.loc_gmt_offset_min / 60);
    if (st->gmt_hr < -12) st->gmt_hr = -12;
    if (st->gmt_hr > 12) st->gmt_hr = 12;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 96, 30, 210, 22, (STRPTR)"Locale:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_locales }, { GTCY_Active, (IPTR)st->sel }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n5 = { 96, 56, 210, 22, (STRPTR)"Units:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTCY_Labels, (IPTR)g_loc_meas }, { GTCY_Active, (IPTR)st->meas }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n5, t5);
    struct NewGadget n6 = { 96, 82, 210, 22, (STRPTR)"Clock:", NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (IPTR)g_loc_tfmt }, { GTCY_Active, (IPTR)st->tfmt }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n6, t6);
    struct NewGadget n7 = { 96, 108, 210, 18, (STRPTR)"GMT:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTSL_Min, 0 }, { GTSL_Max, 24 }, { GTSL_Level, (IPTR)(st->gmt_hr + 12) }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n7, t7);
    struct NewGadget n2 = { 14, 158, 88, 22, (STRPTR)"Save", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 116, 158, 88, 22, (STRPTR)"Use", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 218, 158, 88, 22, (STRPTR)"Cancel", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 396 }, { WA_Top, 280 }, { WA_Width, 360 }, { WA_Height, 210 },
        { WA_Title, (IPTR)"Locale Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = loc_draw; w->OnEvent = loc_ev; w->OnClose = loc_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== IControl Prefs (ICTL 38B) ==================== */
typedef struct ic_st {
    UWORD timeout;
    BOOL  opaque, coerce_col, snap_front, promote;
    char  wb_front[4], f2b[4], req_t[4], req_f[4];
    struct Gadget *glist, *g_wbf, *g_f2b, *g_rt, *g_rf;
} ic_st_t;
static void ic_close(struct Window *w) {
    ic_st_t *st = (ic_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void ic_draw(struct Window *w, struct RastPort *rp) {
    ic_st_t *st = (ic_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[64];
    wb_snprintf(b, sizeof(b), "Verify Timeout: %u ticks  |  MetaDrag: LAmiga", (unsigned)st->timeout);
    gfx_draw_text_argb(rp, 14, 152, b, -1, 0xFF002255U, 0, FALSE);
}
static void ic_ev(struct Window *w, struct IntuiMessage *m) {
    ic_st_t *st = (ic_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ic_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
        case 1: st->opaque = (gt_get_val(g) != 0); break;
        case 2: st->coerce_col = (gt_get_val(g) != 0); break;
        case 3: st->snap_front = (gt_get_val(g) != 0); break;
        case 4: st->promote = (gt_get_val(g) != 0); break;
        case 5: st->timeout = (UWORD)gt_get_val(g); intuition_redraw_window(w); break;
        case 10:
        case 11: {
            BOOL sv = (g->GadgetID == 10);
            g_wb_prefs.opaque_drag = st->opaque;
            g_wb_prefs.ic_timeout = st->timeout ? st->timeout : 50;
            g_wb_prefs.ic_flags = (st->coerce_col ? 0x01U : 0U) | (st->snap_front ? 0x08U : 0U) | (st->promote ? 0x40U : 0U) | 0x04U;
            if (st->g_wbf && st->g_wbf->SpecialInfo) {
                const char *s = (const char *)((struct StringInfo *)st->g_wbf->SpecialInfo)->Buffer;
                if (s && s[0]) g_wb_prefs.ic_wb_to_front = (UBYTE)s[0];
            }
            if (st->g_f2b && st->g_f2b->SpecialInfo) {
                const char *s = (const char *)((struct StringInfo *)st->g_f2b->SpecialInfo)->Buffer;
                if (s && s[0]) g_wb_prefs.ic_front_to_back = (UBYTE)s[0];
            }
            if (st->g_rt && st->g_rt->SpecialInfo) {
                const char *s = (const char *)((struct StringInfo *)st->g_rt->SpecialInfo)->Buffer;
                if (s && s[0]) g_wb_prefs.ic_req_true = (UBYTE)s[0];
            }
            if (st->g_rf && st->g_rf->SpecialInfo) {
                const char *s = (const char *)((struct StringInfo *)st->g_rf->SpecialInfo)->Buffer;
                if (s && s[0]) g_wb_prefs.ic_req_false = (UBYTE)s[0];
            }
            pref_save_pair("icontrol.prefs", sv, wb_pref_save_icontrol);
            wb_desktop_apply_prefs();
            wb_desktop_redraw_all();
            ic_close(w);
            break;
        }
        case 12: ic_close(w); break;
        default: break;
        }
    }
}
void wb_app_prefs_icontrol(void) {
    ic_st_t *st = (ic_st_t *)wb_zalloc(sizeof(ic_st_t));
    if (!st) return;
    st->timeout = g_wb_prefs.ic_timeout ? g_wb_prefs.ic_timeout : 50;
    st->opaque = g_wb_prefs.opaque_drag;
    st->coerce_col = (g_wb_prefs.ic_flags & 0x01U) != 0;
    st->snap_front = (g_wb_prefs.ic_flags & 0x08U) != 0;
    st->promote = (g_wb_prefs.ic_flags & 0x40U) != 0;
    st->wb_front[0] = (char)(g_wb_prefs.ic_wb_to_front ? g_wb_prefs.ic_wb_to_front : 'N');
    st->f2b[0] = (char)(g_wb_prefs.ic_front_to_back ? g_wb_prefs.ic_front_to_back : 'M');
    st->req_t[0] = (char)(g_wb_prefs.ic_req_true ? g_wb_prefs.ic_req_true : 'V');
    st->req_f[0] = (char)(g_wb_prefs.ic_req_false ? g_wb_prefs.ic_req_false : 'B');
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 28, 18, 18, (STRPTR)"Opaque Window Drag", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, st->opaque ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 50, 18, 18, (STRPTR)"Coerce Screen Colors", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->coerce_col ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 72, 18, 18, (STRPTR)"Snap Menus to Front", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->snap_front ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 16, 94, 18, 18, (STRPTR)"Mode Promotion (RTG)", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, st->promote ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);
    struct NewGadget n6 = { 268, 28, 36, 20, (STRPTR)"WB2F:", NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTST_String, (IPTR)st->wb_front }, { GTST_MaxChars, 1 }, { TAG_DONE, 0 } };
    st->g_wbf = g = CreateGadgetA(STRING_KIND, g, &n6, t6);
    struct NewGadget n7 = { 268, 52, 36, 20, (STRPTR)"F2Bk:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTST_String, (IPTR)st->f2b }, { GTST_MaxChars, 1 }, { TAG_DONE, 0 } };
    st->g_f2b = g = CreateGadgetA(STRING_KIND, g, &n7, t7);
    struct NewGadget n8 = { 268, 76, 36, 20, (STRPTR)"ReqY:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTST_String, (IPTR)st->req_t }, { GTST_MaxChars, 1 }, { TAG_DONE, 0 } };
    st->g_rt = g = CreateGadgetA(STRING_KIND, g, &n8, t8);
    struct NewGadget n9 = { 268, 100, 36, 20, (STRPTR)"ReqN:", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTST_String, (IPTR)st->req_f }, { GTST_MaxChars, 1 }, { TAG_DONE, 0 } };
    st->g_rf = g = CreateGadgetA(STRING_KIND, g, &n9, t9);
    struct NewGadget n5 = { 96, 130, 208, 18, (STRPTR)"Timeout:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTSL_Min, 5 }, { GTSL_Max, 100 }, { GTSL_Level, (IPTR)st->timeout }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n5, t5);
    struct NewGadget n10 = { 14, 184, 88, 22, (STRPTR)"Save", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n10, NULL);
    struct NewGadget n11 = { 116, 184, 88, 22, (STRPTR)"Use", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n11, NULL);
    struct NewGadget n12 = { 218, 184, 88, 22, (STRPTR)"Cancel", NULL, 12, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n12, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 24 }, { WA_Top, 42 }, { WA_Width, 336 }, { WA_Height, 236 },
        { WA_Title, (IPTR)"IControl Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ic_draw; w->OnEvent = ic_ev; w->OnClose = ic_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Workbench Prefs (WBNC 50B + WBTF) ==================== */
typedef struct wbpr_st {
    BOOL  backdrop, clock_bar, show_pc, borderless, newicons, coloricons;
    char  stack_s[16], maxn_s[12], title_fmt[96];
    struct Gadget *glist, *g_stack, *g_maxn, *g_tfmt;
} wbpr_st_t;
static void wbpr_close(struct Window *w) {
    wbpr_st_t *st = (wbpr_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void wbpr_draw(struct Window *w, struct RastPort *rp) {
    wbpr_st_t *st = (wbpr_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    (void)st;
}
static void wbpr_ev(struct Window *w, struct IntuiMessage *m) {
    wbpr_st_t *st = (wbpr_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { wbpr_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
        case 1: st->backdrop = (gt_get_val(g) != 0); break;
        case 2: st->clock_bar = (gt_get_val(g) != 0); break;
        case 3: st->show_pc = (gt_get_val(g) != 0); break;
        case 4: st->borderless = (gt_get_val(g) != 0); break;
        case 5: st->newicons = (gt_get_val(g) != 0); break;
        case 6: st->coloricons = (gt_get_val(g) != 0); break;
        case 10:
        case 11: {
            BOOL sv = (g->GadgetID == 10);
            g_wb_prefs.backdrop = st->backdrop;
            g_wb_prefs.show_clock_in_bar = st->clock_bar;
            g_wb_prefs.wb_show_pc_vols = st->show_pc;
            g_wb_prefs.wb_borderless = st->borderless;
            g_wb_prefs.wb_newicons = st->newicons;
            g_wb_prefs.wb_coloricons = st->coloricons;
            if (st->g_stack && st->g_stack->SpecialInfo) {
                int v = wb_atoi((const char *)((struct StringInfo *)st->g_stack->SpecialInfo)->Buffer);
                if (v >= 4096) g_wb_prefs.wb_default_stack = (ULONG)v;
            }
            if (st->g_maxn && st->g_maxn->SpecialInfo) {
                int v = wb_atoi((const char *)((struct StringInfo *)st->g_maxn->SpecialInfo)->Buffer);
                if (v >= 16 && v <= 107) g_wb_prefs.wb_max_name_len = (UWORD)v;
            }
            if (st->g_tfmt && st->g_tfmt->SpecialInfo) {
                const char *s = (const char *)((struct StringInfo *)st->g_tfmt->SpecialInfo)->Buffer;
                if (s && s[0]) wb_strncpy(g_wb_prefs.wb_title_fmt, s, sizeof(g_wb_prefs.wb_title_fmt) - 1);
            }
            wb_desktop_set_show_pc_vols(g_wb_prefs.wb_show_pc_vols);
            pref_save_pair("workbench.prefs", sv, wb_pref_save_workbench);
            wb_desktop_apply_prefs();
            wb_desktop_redraw_all();
            wbpr_close(w);
            break;
        }
        case 12: wbpr_close(w); break;
        default: break;
        }
    }
}
void wb_app_prefs_workbench(void) {
    wbpr_st_t *st = (wbpr_st_t *)wb_zalloc(sizeof(wbpr_st_t));
    if (!st) return;
    st->backdrop = g_wb_prefs.backdrop;
    st->clock_bar = g_wb_prefs.show_clock_in_bar;
    st->show_pc = g_wb_prefs.wb_show_pc_vols;
    st->borderless = g_wb_prefs.wb_borderless;
    st->newicons = g_wb_prefs.wb_newicons;
    st->coloricons = g_wb_prefs.wb_coloricons;
    wb_snprintf(st->stack_s, sizeof(st->stack_s), "%u", (unsigned)(g_wb_prefs.wb_default_stack ? g_wb_prefs.wb_default_stack : 8192U));
    wb_snprintf(st->maxn_s, sizeof(st->maxn_s), "%u", (unsigned)(g_wb_prefs.wb_max_name_len ? g_wb_prefs.wb_max_name_len : 30U));
    wb_strncpy(st->title_fmt, g_wb_prefs.wb_title_fmt[0] ? g_wb_prefs.wb_title_fmt : "%v% (%e %p%)", sizeof(st->title_fmt) - 1);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 28, 18, 18, (STRPTR)"Backdrop Desktop", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, st->backdrop ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 50, 18, 18, (STRPTR)"Show Clock in Bar", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->clock_bar ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 72, 18, 18, (STRPTR)"Show PC Volumes", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->show_pc ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 196, 28, 18, 18, (STRPTR)"Borderless Icons", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, st->borderless ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);
    struct NewGadget n5 = { 196, 50, 18, 18, (STRPTR)"NewIcons Support", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTCB_Checked, st->newicons ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n5, t5);
    struct NewGadget n6 = { 196, 72, 18, 18, (STRPTR)"ColorIcon Glow", NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTCB_Checked, st->coloricons ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n6, t6);
    struct NewGadget n7 = { 96, 102, 86, 20, (STRPTR)"DefStack:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTST_String, (IPTR)st->stack_s }, { GTST_MaxChars, 10 }, { TAG_DONE, 0 } };
    st->g_stack = g = CreateGadgetA(STRING_KIND, g, &n7, t7);
    struct NewGadget n8 = { 278, 102, 64, 20, (STRPTR)"MaxName:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTST_String, (IPTR)st->maxn_s }, { GTST_MaxChars, 4 }, { TAG_DONE, 0 } };
    st->g_maxn = g = CreateGadgetA(STRING_KIND, g, &n8, t8);
    struct NewGadget n9 = { 96, 128, 246, 20, (STRPTR)"TitleFmt:", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTST_String, (IPTR)st->title_fmt }, { GTST_MaxChars, 90 }, { TAG_DONE, 0 } };
    st->g_tfmt = g = CreateGadgetA(STRING_KIND, g, &n9, t9);
    struct NewGadget n10 = { 14, 162, 92, 22, (STRPTR)"Save", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n10, NULL);
    struct NewGadget n11 = { 134, 162, 92, 22, (STRPTR)"Use", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n11, NULL);
    struct NewGadget n12 = { 254, 162, 92, 22, (STRPTR)"Cancel", NULL, 12, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n12, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 384 }, { WA_Top, 42 }, { WA_Width, 376 }, { WA_Height, 214 },
        { WA_Title, (IPTR)"AmI x64 v0.7 Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = wbpr_draw; w->OnEvent = wbpr_ev; w->OnClose = wbpr_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}
static void pref_msg(const char *t, const char *m) {
    struct EasyStruct es = { sizeof(es), 0, (STRPTR)t, (STRPTR)m, (STRPTR)"OK" };
    EasyRequestArgs(NULL, &es, NULL, NULL);
}
static const char *const g_prn_drivers[11] = {
    "Graphics PDF (Default)",
    "Generic ESC/P2",
    "PostScript PS",
    "Raw Text / USB",
    "Epson ESC/P2 (USB/WiFi)",
    "Epson ESC/P-R (WiFi)",
    "HP PCL 3 / GUI",
    "HP PCL 5c / PJL",
    "Canon BJ/BJC/PIXMA",
    "Canon AirPrint PWG",
    NULL
};
static const char *const g_prn_transports[6] = {
    "File / Spool",
    "USB Printer",
    "WiFi IPP/2.0",
    "WiFi Raw 9100",
    "WiFi Canon BJNP",
    NULL
};
static const char *const g_prn_colors[4]  = { "Colour (Auto RGB/Mono)", "Mono (8-bit Gray)", "Mono (1-bit B&W)", NULL };
static const char *const g_prn_dithers[4] = { "Ordered (Bayer 4x4)", "Threshold (50%)", "Halftone (Cluster)", NULL };
static const char *const g_prn_papers[4]  = { "A4 (210x297mm)", "US Letter", "Fanfold", NULL };
static const char *const g_prn_orients[3] = { "Portrait", "Landscape", NULL };
static const char *const g_prn_quals[3]   = { "Draft (150 DPI)", "Letter / High", NULL };
static const char *const g_prn_margins[5] = { "0.25\" (18pt)", "0.50\" (36pt)", "0.75\" (54pt)", "1.00\" (72pt)", NULL };
static const char *const g_prn_copies[6]  = { "1", "2", "3", "4", "5", NULL };
static const uint8_t g_margin_vals[4] = { 18, 36, 54, 72 };

static k68_prn_prefs_t g_prn_edit;
static char            g_prn_port_str[12] = "631";
static struct Window  *g_prn_win = NULL;
static struct Gadget  *g_prn_g_drv = NULL, *g_prn_g_trn = NULL, *g_prn_g_port = NULL;
static struct Gadget  *g_prn_g_path = NULL, *g_prn_g_uri = NULL, *g_prn_g_prev = NULL;
static struct Gadget  *g_prn_g_col = NULL, *g_prn_g_dit = NULL, *g_prn_g_pap = NULL;
static struct Gadget  *g_prn_g_ori = NULL, *g_prn_g_qua = NULL, *g_prn_g_mar = NULL, *g_prn_g_cpy = NULL;

static int prn_margin_idx(uint8_t pt) {
    if (pt <= 24) return 0;
    if (pt <= 45) return 1;
    if (pt <= 63) return 2;
    return 3;
}

static void prn_sync_strings_from_gadgets(void) {
    if (g_prn_g_path && g_prn_g_path->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)g_prn_g_path->SpecialInfo;
        if (si->Buffer) {
            if (g_prn_edit.transport >= PRN_TRANS_WIFI_IPP) {
                wb_strncpy(g_prn_edit.net_host, si->Buffer, sizeof(g_prn_edit.net_host) - 1);
                g_prn_edit.net_host[sizeof(g_prn_edit.net_host) - 1] = '\0';
            } else if (si->Buffer[0]) {
                wb_strncpy(g_prn_edit.output_path, si->Buffer, sizeof(g_prn_edit.output_path) - 1);
                g_prn_edit.output_path[sizeof(g_prn_edit.output_path) - 1] = '\0';
            }
        }
    }
    if (g_prn_g_port && g_prn_g_port->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)g_prn_g_port->SpecialInfo;
        if (si->Buffer && si->Buffer[0]) {
            int p = wb_atoi(si->Buffer);
            if (p > 0 && p < 65536) g_prn_edit.net_port = (uint16_t)p;
        }
    }
    if (g_prn_g_uri && g_prn_g_uri->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)g_prn_g_uri->SpecialInfo;
        if (si->Buffer && si->Buffer[0]) {
            wb_strncpy(g_prn_edit.ipp_path, si->Buffer, sizeof(g_prn_edit.ipp_path) - 1);
            g_prn_edit.ipp_path[sizeof(g_prn_edit.ipp_path) - 1] = '\0';
        }
    }
}

static void prn_refresh_all_gadgets(struct Window *w) {
    const char *path_or_host = (g_prn_edit.transport >= PRN_TRANS_WIFI_IPP)
                               ? g_prn_edit.net_host : g_prn_edit.output_path;
    wb_snprintf(g_prn_port_str, sizeof(g_prn_port_str), "%u",
                (unsigned)(g_prn_edit.net_port ? g_prn_edit.net_port : PRN_PORT_IPP));
    if (g_prn_g_drv) { struct TagItem t[] = { { GTCY_Active, g_prn_edit.driver_mode <= PRN_DRV_MAX ? g_prn_edit.driver_mode : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_drv, w, NULL, t); }
    if (g_prn_g_trn) { struct TagItem t[] = { { GTCY_Active, g_prn_edit.transport <= PRN_TRANS_MAX ? g_prn_edit.transport : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_trn, w, NULL, t); }
    if (g_prn_g_port) { struct TagItem t[] = { { GTST_String, (ULONG)(uintptr_t)g_prn_port_str }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_port, w, NULL, t); }
    if (g_prn_g_path) { struct TagItem t[] = { { GTST_String, (ULONG)(uintptr_t)path_or_host }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_path, w, NULL, t); }
    if (g_prn_g_uri) { struct TagItem t[] = { { GTST_String, (ULONG)(uintptr_t)g_prn_edit.ipp_path }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_uri, w, NULL, t); }
    if (g_prn_g_prev) { struct TagItem t[] = { { GTCB_Checked, g_prn_edit.preview ? 1 : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_prev, w, NULL, t); }
    if (g_prn_g_col) { struct TagItem t[] = { { GTCY_Active, g_prn_edit.color_mode <= 2 ? g_prn_edit.color_mode : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_col, w, NULL, t); }
    if (g_prn_g_dit) { struct TagItem t[] = { { GTCY_Active, g_prn_edit.dither_mode <= 2 ? g_prn_edit.dither_mode : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_dit, w, NULL, t); }
    if (g_prn_g_pap) { struct TagItem t[] = { { GTCY_Active, g_prn_edit.paper_size <= 2 ? g_prn_edit.paper_size : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_pap, w, NULL, t); }
    if (g_prn_g_ori) { struct TagItem t[] = { { GTCY_Active, g_prn_edit.orientation ? 1 : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_ori, w, NULL, t); }
    if (g_prn_g_qua) { struct TagItem t[] = { { GTCY_Active, g_prn_edit.quality ? 1 : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_qua, w, NULL, t); }
    if (g_prn_g_mar) { struct TagItem t[] = { { GTCY_Active, (ULONG)prn_margin_idx(g_prn_edit.margin_pt) }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_mar, w, NULL, t); }
    if (g_prn_g_cpy) { struct TagItem t[] = { { GTCY_Active, (g_prn_edit.copies >= 1 && g_prn_edit.copies <= 5) ? (ULONG)(g_prn_edit.copies - 1) : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(g_prn_g_cpy, w, NULL, t); }
    intuition_redraw_all();
}

static void prn_pref_close(struct Window *w) {
    if (w == g_prn_win) g_prn_win = NULL;
    CloseWindow(w);
}

static void prn_pref_draw(struct Window *w, struct RastPort *rp) {
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);

    /* Group 1: Driver & Connection */
    gfx_draw_bevel(rp, 8, 10, iw - 16, 126, TRUE, 0xFFFFFFFFU, 0xFF333333U);
    gfx_fill_rect_argb(rp, 16, 4, 168, 13, gfx_pen_to_argb(rp, 0));
    gfx_draw_text_argb(rp, 20, 14, "Driver & Connection", -1, 0xFF102850U, 0, FALSE);

    /* Group 2: Graphics & Page Setup */
    gfx_draw_bevel(rp, 8, 148, iw - 16, 152, TRUE, 0xFFFFFFFFU, 0xFF333333U);
    gfx_fill_rect_argb(rp, 16, 142, 178, 13, gfx_pen_to_argb(rp, 0));
    gfx_draw_text_argb(rp, 20, 152, "Graphics & Page Setup", -1, 0xFF102850U, 0, FALSE);

    /* Status bar */
    uint32_t tb = 0, jb = 0; bool redir = false;
    prn_get_stats(&tb, &jb, &redir);
    gfx_fill_rect_argb(rp, 8, ih - 26, iw - 16, 20, 0xFF2B4C7EU);
    char sb[160];
    wb_snprintf(sb, sizeof(sb), "%s | %s | jobs=%u | %u B",
                prn_vendor_driver_name(g_prn_edit.driver_mode),
                prn_vendor_transport_name(g_prn_edit.transport), jb, tb);
    gfx_draw_text_argb(rp, 14, ih - 12, sb, -1, 0xFFFFFFFFU, 0, FALSE);
}

static void prn_pref_ev(struct Window *w, struct IntuiMessage *m) {
    if (m->Class == IDCMP_CLOSEWINDOW) { prn_pref_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
            case 1: g_prn_edit.driver_mode = (uint8_t)gt_get_val(g); intuition_redraw_all(); break;
            case 17: {
                prn_sync_strings_from_gadgets();
                g_prn_edit.transport = (uint8_t)gt_get_val(g);
                if (g_prn_edit.transport == PRN_TRANS_WIFI_IPP) g_prn_edit.net_port = PRN_PORT_IPP;
                else if (g_prn_edit.transport == PRN_TRANS_WIFI_RAW9100) g_prn_edit.net_port = PRN_PORT_RAW9100;
                else if (g_prn_edit.transport == PRN_TRANS_WIFI_BJNP) g_prn_edit.net_port = PRN_PORT_BJNP;
                prn_refresh_all_gadgets(w);
                break;
            }
            case 18:
            case 20:
            case 2: prn_sync_strings_from_gadgets(); break;
            case 3: {
                if (g_prn_edit.transport >= PRN_TRANS_WIFI_IPP) {
                    prn_sync_strings_from_gadgets();
                    pref_msg("WiFi Printer Host", "Enter printer IPv4/hostname in Out/Host, then click Probe.");
                    break;
                }
                struct TagItem tags[] = {
                    { ASLFR_TitleText, (ULONG)(uintptr_t)"Select PDF Output File" },
                    { ASLFR_InitialDrawer, (ULONG)(uintptr_t)"/tmp/PrintSpool" },
                    { ASLFR_InitialFile, (ULONG)(uintptr_t)"output.pdf" },
                    { ASLFR_DoSaveMode, 1 },
                    { TAG_DONE, 0 }
                };
                struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, tags);
                if (fr) {
                    if (AslRequest(fr, NULL) && fr->fr_File[0]) {
                        if (fr->fr_Drawer[0]) wb_snprintf(g_prn_edit.output_path, sizeof(g_prn_edit.output_path), "%s/%s", fr->fr_Drawer, fr->fr_File);
                        else wb_strncpy(g_prn_edit.output_path, fr->fr_File, sizeof(g_prn_edit.output_path) - 1);
                        prn_refresh_all_gadgets(w);
                    }
                    FreeAslRequest(fr);
                }
                break;
            }
            case 19: { /* Probe */
                prn_sync_strings_from_gadgets();
                if (g_prn_edit.transport == PRN_TRANS_USB) {
                    prn_discovered_t udev;
                    char msg[256];
                    if (prn_usb_query_device(&udev) == 0) {
                        wb_snprintf(msg, sizeof(msg), "%s vid=%04X pid=%04X rec=%s\n%s",
                                    prn_vendor_name(udev.vendor), (unsigned)udev.usb_vid, (unsigned)udev.usb_pid,
                                    prn_vendor_driver_name(udev.rec_driver), udev.model[0] ? udev.model : udev.raw_id);
                        g_prn_edit.driver_mode = udev.rec_driver;
                        prn_refresh_all_gadgets(w);
                    } else {
                        wb_strncpy(msg, "No USB printer responded.", sizeof(msg) - 1);
                    }
                    pref_msg("USB Probe", msg);
                } else if (g_prn_edit.net_host[0]) {
                    prn_ipp_status_t ist;
                    char msg[256];
                    if (g_prn_edit.transport == PRN_TRANS_WIFI_BJNP) {
                        prn_discovered_t bdev;
                        if (prn_wifi_bjnp_query(g_prn_edit.net_host, g_prn_edit.net_port, &bdev) == 0) {
                            wb_snprintf(msg, sizeof(msg), "Canon BJNP OK: %s (%s:%u)", bdev.model, bdev.host, (unsigned)bdev.port);
                        } else wb_snprintf(msg, sizeof(msg), "Canon BJNP probe failed: %s:%u", g_prn_edit.net_host, (unsigned)g_prn_edit.net_port);
                    } else if (prn_wifi_ipp_query(g_prn_edit.net_host, g_prn_edit.net_port, g_prn_edit.ipp_path, &ist) == 0) {
                        wb_snprintf(msg, sizeof(msg), "IPP OK: %s (state=%u)\n%s",
                                    ist.make_model[0] ? ist.make_model : ist.printer_name,
                                    (unsigned)ist.printer_state, ist.doc_formats);
                    } else {
                        wb_snprintf(msg, sizeof(msg), "No IPP response from %s:%u%s",
                                    g_prn_edit.net_host, (unsigned)g_prn_edit.net_port, g_prn_edit.ipp_path);
                    }
                    pref_msg("WiFi Probe", msg);
                } else {
                    pref_msg("Printer Probe", "Select USB or enter a WiFi printer IP in Out/Host.");
                }
                break;
            }
            case 21: { /* Discover */
                prn_sync_strings_from_gadgets();
                prn_discovered_t devs[6];
                int n = prn_discover_all(g_prn_edit.net_host, devs, 6);
                char msg[384];
                if (n <= 0) {
                    wb_strncpy(msg, "No USB or WiFi printers discovered.", sizeof(msg) - 1);
                } else {
                    int off = wb_snprintf(msg, sizeof(msg), "Found %d printer(s):\n", n);
                    for (int i = 0; i < n && off < (int)sizeof(msg) - 64; i++) {
                        off += wb_snprintf(msg + off, sizeof(msg) - (size_t)off,
                                           "- %s %s %s (%s)\n",
                                           prn_vendor_transport_name(devs[i].transport),
                                           prn_vendor_name(devs[i].vendor),
                                           devs[i].model[0] ? devs[i].model : devs[i].host,
                                           prn_vendor_driver_name(devs[i].rec_driver));
                    }
                    g_prn_edit.driver_mode = devs[0].rec_driver;
                    g_prn_edit.transport = devs[0].transport;
                    if (devs[0].port) g_prn_edit.net_port = devs[0].port;
                    if (devs[0].transport >= PRN_TRANS_WIFI_IPP && devs[0].host[0]) {
                        wb_strncpy(g_prn_edit.net_host, devs[0].host, sizeof(g_prn_edit.net_host) - 1);
                    }
                    if (devs[0].uri_path[0]) wb_strncpy(g_prn_edit.ipp_path, devs[0].uri_path, sizeof(g_prn_edit.ipp_path) - 1);
                    prn_refresh_all_gadgets(w);
                }
                pref_msg("Discover Printers", msg);
                break;
            }
            case 4: g_prn_edit.preview = gt_get_val(g) ? 1 : 0; break;
            case 5: g_prn_edit.color_mode = (uint8_t)gt_get_val(g); break;
            case 6: g_prn_edit.dither_mode = (uint8_t)gt_get_val(g); break;
            case 7: g_prn_edit.paper_size = (uint8_t)gt_get_val(g); break;
            case 8: g_prn_edit.orientation = (uint8_t)gt_get_val(g); break;
            case 9: g_prn_edit.quality = (uint8_t)gt_get_val(g); break;
            case 10: g_prn_edit.margin_pt = g_margin_vals[gt_get_val(g) & 3]; break;
            case 11: g_prn_edit.copies = (uint8_t)((gt_get_val(g) % 5) + 1); break;
            case 12: { /* Test Page — always open Preview & Output Settings before printing */
                prn_sync_strings_from_gadgets();
                prn_set_prefs(&g_prn_edit);
                wb_app_print_requester(NULL, NULL, 0, 0, "Printer Test Page", &g_prn_edit, TRUE, FALSE);
                break;
            }
            case 13: /* Save */
                prn_sync_strings_from_gadgets();
                prn_set_prefs(&g_prn_edit);
                pref_save_printer_pair(TRUE, &g_prn_edit);
                wb_desktop_set_status("Saved Printer Preferences to ENVARC:Sys/printer.prefs");
                prn_pref_close(w);
                break;
            case 14: /* Use */
                prn_sync_strings_from_gadgets();
                prn_set_prefs(&g_prn_edit);
                pref_save_printer_pair(FALSE, &g_prn_edit);
                wb_desktop_set_status("Applied Printer Preferences for session.");
                prn_pref_close(w);
                break;
            case 15: /* Reset */
                prn_reset_default_prefs(&g_prn_edit);
                prn_refresh_all_gadgets(w);
                break;
            case 16: /* Cancel */
                prn_pref_close(w);
                break;
            default: break;
        }
    }
}

void wb_app_prefs_printer(void) {
    if (g_prn_win) {
        WindowToFront(g_prn_win);
        intuition_redraw_all();
        return;
    }
    prn_get_prefs(&g_prn_edit);
    wb_snprintf(g_prn_port_str, sizeof(g_prn_port_str), "%u",
                (unsigned)(g_prn_edit.net_port ? g_prn_edit.net_port : PRN_PORT_IPP));
    const char *path_or_host = (g_prn_edit.transport >= PRN_TRANS_WIFI_IPP)
                               ? g_prn_edit.net_host : g_prn_edit.output_path;

    struct Gadget *glist = NULL, *g = CreateContext(&glist);

    /* Group 1: Driver & Connection */
    struct NewGadget n1 = { 108, 42, 380, 20, (STRPTR)"Driver:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_drivers }, { GTCY_Active, g_prn_edit.driver_mode <= PRN_DRV_MAX ? g_prn_edit.driver_mode : 0 }, { TAG_DONE, 0 } };
    g_prn_g_drv = g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);

    struct NewGadget n17 = { 108, 68, 228, 20, (STRPTR)"Transport:", NULL, 17, 0, NULL, NULL };
    struct TagItem t17[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_transports }, { GTCY_Active, g_prn_edit.transport <= PRN_TRANS_MAX ? g_prn_edit.transport : 0 }, { TAG_DONE, 0 } };
    g_prn_g_trn = g = CreateGadgetA(CYCLE_KIND, g, &n17, t17);

    struct NewGadget n18 = { 404, 68, 84, 20, (STRPTR)"Port:", NULL, 18, 0, NULL, NULL };
    struct TagItem t18[] = { { GTST_String, (ULONG)(uintptr_t)g_prn_port_str }, { GTST_MaxChars, 6 }, { TAG_DONE, 0 } };
    g_prn_g_port = g = CreateGadgetA(STRING_KIND, g, &n18, t18);

    struct NewGadget n2 = { 108, 94, 294, 20, (STRPTR)"Out/Host:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTST_String, (ULONG)(uintptr_t)path_or_host }, { GTST_MaxChars, 127 }, { TAG_DONE, 0 } };
    g_prn_g_path = g = CreateGadgetA(STRING_KIND, g, &n2, t2);

    struct NewGadget n3 = { 406, 94, 30, 20, (STRPTR)"...", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);

    struct NewGadget n19 = { 440, 94, 48, 20, (STRPTR)"Probe", NULL, 19, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n19, NULL);

    struct NewGadget n20 = { 108, 120, 210, 20, (STRPTR)"IPP URI:", NULL, 20, 0, NULL, NULL };
    struct TagItem t20[] = { { GTST_String, (ULONG)(uintptr_t)g_prn_edit.ipp_path }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    g_prn_g_uri = g = CreateGadgetA(STRING_KIND, g, &n20, t20);

    struct NewGadget n4 = { 336, 121, 20, 18, (STRPTR)"Show Preview", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, g_prn_edit.preview ? 1 : 0 }, { TAG_DONE, 0 } };
    g_prn_g_prev = g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);

    /* Group 2: Graphics & Page Setup */
    struct NewGadget n5 = { 108, 180, 380, 20, (STRPTR)"Color:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_colors }, { GTCY_Active, g_prn_edit.color_mode <= 2 ? g_prn_edit.color_mode : 0 }, { TAG_DONE, 0 } };
    g_prn_g_col = g = CreateGadgetA(CYCLE_KIND, g, &n5, t5);

    struct NewGadget n6 = { 108, 206, 380, 20, (STRPTR)"Dither:", NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_dithers }, { GTCY_Active, g_prn_edit.dither_mode <= 2 ? g_prn_edit.dither_mode : 0 }, { TAG_DONE, 0 } };
    g_prn_g_dit = g = CreateGadgetA(CYCLE_KIND, g, &n6, t6);

    struct NewGadget n7 = { 108, 232, 164, 20, (STRPTR)"Paper:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_papers }, { GTCY_Active, g_prn_edit.paper_size <= 2 ? g_prn_edit.paper_size : 0 }, { TAG_DONE, 0 } };
    g_prn_g_pap = g = CreateGadgetA(CYCLE_KIND, g, &n7, t7);

    struct NewGadget n8 = { 344, 232, 144, 20, (STRPTR)"Orient:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_orients }, { GTCY_Active, g_prn_edit.orientation ? 1 : 0 }, { TAG_DONE, 0 } };
    g_prn_g_ori = g = CreateGadgetA(CYCLE_KIND, g, &n8, t8);

    struct NewGadget n9 = { 108, 258, 164, 20, (STRPTR)"Quality:", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_quals }, { GTCY_Active, g_prn_edit.quality ? 1 : 0 }, { TAG_DONE, 0 } };
    g_prn_g_qua = g = CreateGadgetA(CYCLE_KIND, g, &n9, t9);

    struct NewGadget n10 = { 344, 258, 144, 20, (STRPTR)"Margin:", NULL, 10, 0, NULL, NULL };
    struct TagItem t10[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_margins }, { GTCY_Active, (ULONG)prn_margin_idx(g_prn_edit.margin_pt) }, { TAG_DONE, 0 } };
    g_prn_g_mar = g = CreateGadgetA(CYCLE_KIND, g, &n10, t10);

    struct NewGadget n11 = { 108, 284, 110, 20, (STRPTR)"Copies:", NULL, 11, 0, NULL, NULL };
    struct TagItem t11[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prn_copies }, { GTCY_Active, (g_prn_edit.copies >= 1 && g_prn_edit.copies <= 5) ? (ULONG)(g_prn_edit.copies - 1) : 0 }, { TAG_DONE, 0 } };
    g_prn_g_cpy = g = CreateGadgetA(CYCLE_KIND, g, &n11, t11);

    /* Action Buttons */
    struct NewGadget nb0 = { 14, 328, 78, 22, (STRPTR)"Discover", NULL, 21, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb0, NULL);
    struct NewGadget nb1 = { 98, 328, 82, 22, (STRPTR)"Test Page", NULL, 12, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb1, NULL);
    struct NewGadget nb2 = { 186, 328, 68, 22, (STRPTR)"Save", NULL, 13, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb2, NULL);
    struct NewGadget nb3 = { 260, 328, 68, 22, (STRPTR)"Use", NULL, 14, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb3, NULL);
    struct NewGadget nb4 = { 334, 328, 72, 22, (STRPTR)"Reset", NULL, 15, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb4, NULL);
    struct NewGadget nb5 = { 412, 328, 82, 22, (STRPTR)"Cancel", NULL, 16, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &nb5, NULL);

    struct TagItem wt[] = {
        { WA_Left, 210 }, { WA_Top, 68 }, { WA_Width, 530 }, { WA_Height, 412 },
        { WA_Title, (ULONG)(uintptr_t)"Printer Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        g_prn_win = w;
        w->OnRedraw = prn_pref_draw;
        w->OnEvent = prn_pref_ev;
        w->OnClose = prn_pref_close;
    }
    intuition_redraw_all();
}
/* ==================== PrinterGfx Prefs (PGFX 38B) ==================== */
static const char *const g_pg_aspects[3] = { "Horizontal", "Vertical", NULL };
static const char *const g_pg_shades[4]  = { "B&W", "Greyscale", "Colour", NULL };
static const char *const g_pg_images[3]  = { "Positive", "Negative", NULL };
static const char *const g_pg_dithers[4] = { "Ordered", "Halftone", "Floyd-Steinberg", NULL };
static const char *const g_pg_dims[6]    = { "Ignore", "Bounded", "Absolute", "Pixels", "Multiply", NULL };
typedef struct pgfx_st {
    int aspect, shade, image, dith, dims, thresh, density;
    BOOL center, int_scale, antialias;
    struct Gadget *glist;
} pgfx_st_t;
static void pgfx_close(struct Window *w) {
    pgfx_st_t *st = (pgfx_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void pgfx_draw(struct Window *w, struct RastPort *rp) {
    pgfx_st_t *st = (pgfx_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[80];
    wb_snprintf(b, sizeof(b), "Threshold: %d / 15   |   Print Density: %d / 7", st->thresh, st->density);
    gfx_draw_text_argb(rp, 16, 126, b, -1, 0xFF002255U, 0, FALSE);
}
static void pgfx_ev(struct Window *w, struct IntuiMessage *m) {
    pgfx_st_t *st = (pgfx_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { pgfx_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
        case 1: st->aspect = (int)(gt_get_val(g) & 1U); break;
        case 2: st->shade = (int)(gt_get_val(g) % 3U); break;
        case 3: st->image = (int)(gt_get_val(g) & 1U); break;
        case 4: st->dith = (int)(gt_get_val(g) % 3U); break;
        case 5: st->dims = (int)(gt_get_val(g) % 5U); break;
        case 6: st->thresh = (int)gt_get_val(g); intuition_redraw_window(w); break;
        case 7: st->density = (int)gt_get_val(g); intuition_redraw_window(w); break;
        case 8: st->center = (gt_get_val(g) != 0); break;
        case 9: st->int_scale = (gt_get_val(g) != 0); break;
        case 10: st->antialias = (gt_get_val(g) != 0); break;
        case 11:
        case 12: {
            BOOL sv = (g->GadgetID == 11);
            g_wb_prefs.pg_aspect = (UWORD)st->aspect;
            g_wb_prefs.pg_shade = (UWORD)st->shade;
            g_wb_prefs.pg_image = (UWORD)st->image;
            g_wb_prefs.pg_dithering = (UWORD)st->dith;
            g_wb_prefs.pg_dimensions = (UBYTE)st->dims;
            g_wb_prefs.pg_threshold = (WORD)st->thresh;
            g_wb_prefs.pg_density = (UBYTE)st->density;
            g_wb_prefs.pg_graphic_flags = (UWORD)((st->center ? 1U : 0U) | (st->int_scale ? 2U : 0U) | (st->antialias ? 4U : 0U));
            pref_save_pair("printergfx.prefs", sv, wb_pref_save_printergfx);
            wb_desktop_set_status(sv ? "Saved PrinterGfx to ENVARC:Sys/printergfx.prefs" : "Applied PrinterGfx preferences.");
            pgfx_close(w);
            break;
        }
        case 13: pgfx_close(w); break;
        default: break;
        }
    }
}
void wb_app_prefs_printer_gfx(void) {
    pgfx_st_t *st = (pgfx_st_t *)wb_zalloc(sizeof(pgfx_st_t));
    if (!st) return;
    st->aspect = g_wb_prefs.pg_aspect & 1;
    st->shade = g_wb_prefs.pg_shade % 3;
    st->image = g_wb_prefs.pg_image & 1;
    st->dith = g_wb_prefs.pg_dithering % 3;
    st->dims = g_wb_prefs.pg_dimensions % 5;
    st->thresh = (g_wb_prefs.pg_threshold >= 1 && g_wb_prefs.pg_threshold <= 15) ? g_wb_prefs.pg_threshold : 8;
    st->density = (g_wb_prefs.pg_density >= 1 && g_wb_prefs.pg_density <= 7) ? g_wb_prefs.pg_density : 4;
    st->center = (g_wb_prefs.pg_graphic_flags & 1U) != 0;
    st->int_scale = (g_wb_prefs.pg_graphic_flags & 2U) != 0;
    st->antialias = (g_wb_prefs.pg_graphic_flags & 4U) != 0;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 80, 30, 134, 20, (STRPTR)"Aspect:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_pg_aspects }, { GTCY_Active, (IPTR)st->aspect }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n2 = { 286, 30, 144, 20, (STRPTR)"Shade:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)g_pg_shades }, { GTCY_Active, (IPTR)st->shade }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n2, t2);
    struct NewGadget n3 = { 80, 56, 134, 20, (STRPTR)"Image:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCY_Labels, (IPTR)g_pg_images }, { GTCY_Active, (IPTR)st->image }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n3, t3);
    struct NewGadget n4 = { 286, 56, 144, 20, (STRPTR)"Dither:", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTCY_Labels, (IPTR)g_pg_dithers }, { GTCY_Active, (IPTR)st->dith }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n4, t4);
    struct NewGadget n5 = { 80, 82, 134, 20, (STRPTR)"Dims:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTCY_Labels, (IPTR)g_pg_dims }, { GTCY_Active, (IPTR)st->dims }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n5, t5);
    struct NewGadget n6 = { 298, 83, 132, 18, (STRPTR)"Thresh:", NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTSL_Min, 1 }, { GTSL_Max, 15 }, { GTSL_Level, (IPTR)st->thresh }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n6, t6);
    struct NewGadget n7 = { 80, 109, 134, 18, (STRPTR)"Density:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTSL_Min, 1 }, { GTSL_Max, 7 }, { GTSL_Level, (IPTR)st->density }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n7, t7);
    struct NewGadget n8 = { 16, 154, 18, 18, (STRPTR)"Center", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTCB_Checked, st->center ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n8, t8);
    struct NewGadget n9 = { 150, 154, 18, 18, (STRPTR)"IntScale", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTCB_Checked, st->int_scale ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n9, t9);
    struct NewGadget n10 = { 294, 154, 18, 18, (STRPTR)"Anti-Alias", NULL, 10, 0, NULL, NULL };
    struct TagItem t10[] = { { GTCB_Checked, st->antialias ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n10, t10);
    struct NewGadget n11 = { 16, 192, 118, 22, (STRPTR)"Save", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n11, NULL);
    struct NewGadget n12 = { 164, 192, 118, 22, (STRPTR)"Use", NULL, 12, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n12, NULL);
    struct NewGadget n13 = { 312, 192, 118, 22, (STRPTR)"Cancel", NULL, 13, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n13, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 24 }, { WA_Top, 294 }, { WA_Width, 456 }, { WA_Height, 256 },
        { WA_Title, (IPTR)"PrinterGfx Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = pgfx_draw; w->OnEvent = pgfx_ev; w->OnClose = pgfx_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

typedef struct oscan_st {
    WORD ox, oy, orig_ox, orig_oy;
    ULONG bc, orig_bc;
    struct Gadget *glist, *g_ox, *g_oy, *g_bc;
} oscan_st_t;
static const char *const g_border_names[5] = { "CRT Black", "Amiga Blue", "WB Grey", "Amber", NULL };
static const ULONG g_border_cols[4] = { 0xFF0A0C10U, 0xFF0055AAU, 0xFF777777U, 0xFFCC7700U };
static int oscan_bc_idx(ULONG c) {
    for (int i = 0; i < 4; i++) if (g_border_cols[i] == c) return i;
    return 0;
}
static void save_oscan_prefs(const char *path) {
    (void)wb_pref_save_overscan(path, &g_wb_prefs);
}
static void oscan_close(struct Window *w) {
    oscan_st_t *st = (oscan_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void oscan_draw(struct Window *w, struct RastPort *rp) {
    oscan_st_t *st = (oscan_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[96];
    wb_snprintf(b, sizeof(b), "Margin X: %d px   Margin Y: %d px", (int)st->ox, (int)st->oy);
    gfx_draw_text_argb(rp, 16, 128, b, -1, 0xFF102850U, 0, FALSE);
}
static void oscan_ev(struct Window *w, struct IntuiMessage *m) {
    oscan_st_t *st = (oscan_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { oscan_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { st->ox = (WORD)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { st->oy = (WORD)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) { st->bc = g_border_cols[gt_get_val(g) & 3U]; }
        else if (g->GadgetID == 4 || g->GadgetID == 5) {
            WORD ox = st->ox, oy = st->oy; ULONG bc = st->bc; BOOL sv = (g->GadgetID == 4);
            oscan_close(w);
            g_wb_prefs.oscan_x = ox; g_wb_prefs.oscan_y = oy; g_wb_prefs.border_color = bc;
            ULONG fl = g_wb_prefs.scr_flags;
            if (ox > 0 || oy > 0) fl |= GFX_MF_OVERSCAN; else fl &= ~GFX_MF_OVERSCAN;
            wb_reconfigure_screen(g_wb_prefs.mode_id, g_wb_prefs.scr_w, g_wb_prefs.scr_h, g_wb_prefs.scr_depth, fl, ox, oy);
            save_oscan_prefs("ENV:Sys/overscan.prefs");
            if (sv) save_oscan_prefs("ENVARC:Sys/overscan.prefs");
        } else if (g->GadgetID == 6) {
            oscan_close(w);
        }
    }
}
void wb_app_prefs_overscan(void) {
    oscan_st_t *st = (oscan_st_t *)wb_zalloc(sizeof(oscan_st_t));
    if (!st) return;
    st->ox = st->orig_ox = g_wb_prefs.oscan_x;
    st->oy = st->orig_oy = g_wb_prefs.oscan_y;
    st->bc = st->orig_bc = g_wb_prefs.border_color;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 104, 34, 210, 20, (STRPTR)"Border X:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTSL_Min, 0 }, { GTSL_Max, 64 }, { GTSL_Level, (IPTR)st->ox }, { TAG_DONE, 0 } };
    st->g_ox = g = CreateGadgetA(SLIDER_KIND, g, &n1, t1);
    struct NewGadget n2 = { 104, 62, 210, 20, (STRPTR)"Border Y:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTSL_Min, 0 }, { GTSL_Max, 64 }, { GTSL_Level, (IPTR)st->oy }, { TAG_DONE, 0 } };
    st->g_oy = g = CreateGadgetA(SLIDER_KIND, g, &n2, t2);
    struct NewGadget n3 = { 104, 90, 210, 22, (STRPTR)"Color:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCY_Labels, (IPTR)g_border_names }, { GTCY_Active, (IPTR)oscan_bc_idx(st->bc) }, { TAG_DONE, 0 } };
    st->g_bc = g = CreateGadgetA(CYCLE_KIND, g, &n3, t3);
    struct NewGadget n4 = { 16, 158, 90, 22, (STRPTR)"Save", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 126, 158, 90, 22, (STRPTR)"Use", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 236, 158, 90, 22, (STRPTR)"Cancel", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 280 }, { WA_Top, 180 }, { WA_Width, 356 }, { WA_Height, 210 },
        { WA_Title, (IPTR)"Overscan Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = oscan_draw; w->OnEvent = oscan_ev; w->OnClose = oscan_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Sound Prefs (SOND 284B) ==================== */
static const char *const g_snd_types[3] = { "System Beep", "Sample File", NULL };
typedef struct snd_st {
    int freq, dur, vol, type;
    BOOL flash, beep;
    struct Gadget *glist;
} snd_st_t;
static void snd_close(struct Window *w) {
    snd_st_t *st = (snd_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void snd_draw(struct Window *w, struct RastPort *rp) {
    snd_st_t *st = (snd_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[80];
    wb_snprintf(b, sizeof(b), "%d Hz | %d ms | Vol %d/64", st->freq, st->dur, st->vol);
    gfx_draw_text_argb(rp, 14, 138, b, -1, 0xFF002255U, 0, FALSE);
}
static void snd_play_beep(int freq, int dur_ms) {
    const ULONG rate = 11025U;
    ULONG len = (rate * (ULONG)(dur_ms > 20 ? dur_ms : 120)) / 1000U;
    if (len > 8192U) len = 8192U;
    UBYTE *pcm = (UBYTE *)wb_malloc(len);
    if (!pcm) return;
    ULONG phase = 0, step = ((ULONG)(freq > 100 ? freq : 880) * 65536U) / rate;
    for (ULONG i = 0; i < len; i++) {
        phase += step;
        pcm[i] = (phase & 0x8000U) ? 196 : 60;
    }
    dt_object_t dto; wb_memset(&dto, 0, sizeof(dto));
    dto.dt_GroupID = GID_SOUND; dto.pcm_samples = pcm; dto.pcm_len = len; dto.pcm_rate = rate; dto.pcm_bits = 8;
    dt_play_sound(&dto);
    wb_free(pcm);
}
static void snd_ev(struct Window *w, struct IntuiMessage *m) {
    snd_st_t *st = (snd_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { snd_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { st->freq = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { st->dur = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 7) { st->vol = (int)gt_get_val(g); intuition_redraw_window(w); }
        else if (g->GadgetID == 8) { st->type = (int)(gt_get_val(g) & 1U); }
        else if (g->GadgetID == 9) { st->flash = (gt_get_val(g) != 0); }
        else if (g->GadgetID == 10) { st->beep = (gt_get_val(g) != 0); }
        else if (g->GadgetID == 3) { snd_play_beep(st->freq, st->dur); }
        else if (g->GadgetID == 4 || g->GadgetID == 5) {
            BOOL sv = (g->GadgetID == 4);
            g_wb_prefs.beep_freq_hz = st->freq; g_wb_prefs.beep_ms = st->dur;
            g_wb_prefs.snd_volume = (UWORD)st->vol;
            g_wb_prefs.snd_audio_type = (UWORD)st->type;
            g_wb_prefs.snd_display_flash = st->flash;
            g_wb_prefs.snd_audio_beep = st->beep;
            pref_save_pair("sound.prefs", sv, wb_pref_save_sound);
            snd_close(w);
        } else if (g->GadgetID == 6) snd_close(w);
    }
}
void wb_app_prefs_sound(void) {
    snd_st_t *st = (snd_st_t *)wb_zalloc(sizeof(snd_st_t));
    if (!st) return;
    st->freq = g_wb_prefs.beep_freq_hz ? g_wb_prefs.beep_freq_hz : 880;
    st->dur  = g_wb_prefs.beep_ms ? g_wb_prefs.beep_ms : 120;
    st->vol  = g_wb_prefs.snd_volume <= 64 ? (int)g_wb_prefs.snd_volume : 48;
    st->type = g_wb_prefs.snd_audio_type & 1;
    st->flash = g_wb_prefs.snd_display_flash;
    st->beep = g_wb_prefs.snd_audio_beep;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n9 = { 16, 28, 18, 18, (STRPTR)"Display Flash", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTCB_Checked, st->flash ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n9, t9);
    struct NewGadget n10 = { 168, 28, 18, 18, (STRPTR)"Audio Beep", NULL, 10, 0, NULL, NULL };
    struct TagItem t10[] = { { GTCB_Checked, st->beep ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n10, t10);
    struct NewGadget n8 = { 80, 54, 244, 20, (STRPTR)"Type:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTCY_Labels, (IPTR)g_snd_types }, { GTCY_Active, (IPTR)st->type }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n8, t8);
    struct NewGadget n1 = { 80, 78, 244, 18, (STRPTR)"Pitch:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTSL_Min, 220 }, { GTSL_Max, 1760 }, { GTSL_Level, (IPTR)st->freq }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n1, t1);
    struct NewGadget n2 = { 80, 100, 244, 18, (STRPTR)"Dur:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTSL_Min, 40 }, { GTSL_Max, 500 }, { GTSL_Level, (IPTR)st->dur }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n2, t2);
    struct NewGadget n7 = { 80, 122, 244, 18, (STRPTR)"Vol:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTSL_Min, 0 }, { GTSL_Max, 64 }, { GTSL_Level, (IPTR)st->vol }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n7, t7);
    struct NewGadget n3 = { 14, 168, 72, 22, (STRPTR)"Test", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 94, 168, 72, 22, (STRPTR)"Save", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 174, 168, 72, 22, (STRPTR)"Use", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 254, 168, 72, 22, (STRPTR)"Cancel", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 24 }, { WA_Top, 42 }, { WA_Width, 356 }, { WA_Height, 224 },
        { WA_Title, (IPTR)"Sound Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = snd_draw; w->OnEvent = snd_ev; w->OnClose = snd_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Serial Prefs (SERL 34B) ==================== */
static const char *const g_baud_lbls[6]   = { "9600", "19200", "38400", "57600", "115200", NULL };
static const int g_baud_vals[5]           = { 9600, 19200, 38400, 57600, 115200 };
static const char *const g_ser_bits[3]    = { "7", "8", NULL };
static const char *const g_ser_parity[4]  = { "None", "Even", "Odd", NULL };
static const char *const g_ser_stop[3]    = { "1", "2", NULL };
static const char *const g_ser_hshk[4]    = { "XON/XOFF", "RTS/CTS", "None", NULL };
static const char *const g_ser_bufs[5]    = { "512", "1024", "4096", "16384", NULL };
static const ULONG g_ser_buf_vals[4]      = { 512U, 1024U, 4096U, 16384U };
typedef struct ser_st { int sel, bits, parity, stop, hshk, buf_i; struct Gadget *glist; } ser_st_t;
static void ser_close(struct Window *w) {
    ser_st_t *st = (ser_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void ser_draw(struct Window *w, struct RastPort *rp) {
    ser_st_t *st = (ser_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[80];
    wb_snprintf(b, sizeof(b), "COM1: %d %s%c%s  (%s)  Buf %u B",
                g_baud_vals[st->sel % 5], g_ser_bits[st->bits & 1],
                st->parity == 1 ? 'E' : (st->parity == 2 ? 'O' : 'N'),
                g_ser_stop[st->stop & 1], g_ser_hshk[st->hshk % 3],
                (unsigned)g_ser_buf_vals[st->buf_i & 3]);
    gfx_draw_text_argb(rp, 16, 114, b, -1, 0xFF002255U, 0, FALSE);
}
static void ser_ev(struct Window *w, struct IntuiMessage *m) {
    ser_st_t *st = (ser_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ser_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
        case 1: st->sel = (int)(gt_get_val(g) % 5U); intuition_redraw_window(w); break;
        case 5: st->bits = (int)(gt_get_val(g) & 1U); intuition_redraw_window(w); break;
        case 6: st->parity = (int)(gt_get_val(g) % 3U); intuition_redraw_window(w); break;
        case 7: st->stop = (int)(gt_get_val(g) & 1U); intuition_redraw_window(w); break;
        case 8: st->hshk = (int)(gt_get_val(g) % 3U); intuition_redraw_window(w); break;
        case 9: st->buf_i = (int)(gt_get_val(g) & 3U); intuition_redraw_window(w); break;
        case 2:
        case 3: {
            BOOL sv = (g->GadgetID == 2);
            g_wb_prefs.serial_baud = g_baud_vals[st->sel % 5];
            g_wb_prefs.ser_bits = (UBYTE)(st->bits ? 8 : 7);
            g_wb_prefs.ser_parity = (UBYTE)(st->parity % 3);
            g_wb_prefs.ser_stop = (UBYTE)(st->stop ? 2 : 1);
            g_wb_prefs.ser_handshake = (UBYTE)(st->hshk % 3);
            g_wb_prefs.ser_buf_size = g_ser_buf_vals[st->buf_i & 3];
            pref_save_pair("serial.prefs", sv, wb_pref_save_serial);
            ser_close(w);
            break;
        }
        case 4: ser_close(w); break;
        default: break;
        }
    }
}
void wb_app_prefs_serial(void) {
    ser_st_t *st = (ser_st_t *)wb_zalloc(sizeof(ser_st_t));
    if (!st) return;
    st->sel = 4;
    for (int i = 0; i < 5; i++) if (g_baud_vals[i] == g_wb_prefs.serial_baud) st->sel = i;
    st->bits = (g_wb_prefs.ser_bits == 7) ? 0 : 1;
    st->parity = g_wb_prefs.ser_parity % 3;
    st->stop = (g_wb_prefs.ser_stop == 2) ? 1 : 0;
    st->hshk = g_wb_prefs.ser_handshake % 3;
    st->buf_i = 2;
    for (int i = 0; i < 4; i++) if (g_ser_buf_vals[i] == g_wb_prefs.ser_buf_size) st->buf_i = i;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 84, 30, 118, 20, (STRPTR)"Baud:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_baud_lbls }, { GTCY_Active, (IPTR)st->sel }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n5 = { 256, 30, 76, 20, (STRPTR)"Bits:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTCY_Labels, (IPTR)g_ser_bits }, { GTCY_Active, (IPTR)st->bits }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n5, t5);
    struct NewGadget n6 = { 84, 58, 118, 20, (STRPTR)"Parity:", NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (IPTR)g_ser_parity }, { GTCY_Active, (IPTR)st->parity }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n6, t6);
    struct NewGadget n7 = { 256, 58, 76, 20, (STRPTR)"Stop:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTCY_Labels, (IPTR)g_ser_stop }, { GTCY_Active, (IPTR)st->stop }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n7, t7);
    struct NewGadget n8 = { 84, 86, 118, 20, (STRPTR)"Handshk:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTCY_Labels, (IPTR)g_ser_hshk }, { GTCY_Active, (IPTR)st->hshk }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n8, t8);
    struct NewGadget n9 = { 256, 86, 76, 20, (STRPTR)"Buf:", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTCY_Labels, (IPTR)g_ser_bufs }, { GTCY_Active, (IPTR)st->buf_i }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n9, t9);
    struct NewGadget n2 = { 16, 168, 94, 22, (STRPTR)"Save", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 126, 168, 94, 22, (STRPTR)"Use", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 236, 168, 94, 22, (STRPTR)"Cancel", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 396 }, { WA_Top, 42 }, { WA_Width, 360 }, { WA_Height, 224 },
        { WA_Title, (IPTR)"Serial Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ser_draw; w->OnEvent = ser_ev; w->OnClose = ser_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== PrinterPS Prefs (PSPD 124B) ==================== */
static const char *const g_ps_modes[3]   = { "PostScript", "PassThrough", NULL };
static const char *const g_ps_dpis[4]    = { "150", "300", "600", NULL };
static const int g_ps_dpi_vals[3]        = { 150, 300, 600 };
static const char *const g_ps_papers[4]  = { "A4", "US Letter", "Legal", NULL };
static const char *const g_ps_orients[3] = { "Portrait", "Landscape", NULL };
static const char *const g_ps_fonts[5]   = { "Courier", "Times", "Helvetica", "Palatino", NULL };
static const char *const g_ps_shades[4]  = { "B&W", "Grey", "Color", NULL };
typedef struct prnps_st {
    int mode, dpi_i, paper, orient, font, shade, scale, margin;
    struct Gadget *glist;
} prnps_st_t;
static void prnps_close(struct Window *w) {
    prnps_st_t *st = (prnps_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void prnps_draw(struct Window *w, struct RastPort *rp) {
    prnps_st_t *st = (prnps_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    char b[80];
    wb_snprintf(b, sizeof(b), "Scale: %d%%  |  Margin: %d pt  |  %s DPI", st->scale, st->margin, g_ps_dpis[st->dpi_i % 3]);
    gfx_draw_text_argb(rp, 16, 152, b, -1, 0xFF002255U, 0, FALSE);
}
static void prnps_ev(struct Window *w, struct IntuiMessage *m) {
    prnps_st_t *st = (prnps_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { prnps_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
        case 8: st->mode = (int)(gt_get_val(g) & 1U); break;
        case 1: st->dpi_i = (int)(gt_get_val(g) % 3U); intuition_redraw_window(w); break;
        case 2: st->paper = (int)(gt_get_val(g) % 3U); break;
        case 9: st->orient = (int)(gt_get_val(g) & 1U); break;
        case 10: st->font = (int)(gt_get_val(g) % 4U); break;
        case 11: st->shade = (int)(gt_get_val(g) % 3U); break;
        case 3: st->scale = (int)gt_get_val(g); intuition_redraw_window(w); break;
        case 4: st->margin = (int)gt_get_val(g); intuition_redraw_window(w); break;
        case 5:
        case 6: {
            BOOL sv = (g->GadgetID == 5);
            g_wb_prefs.ps_driver_mode = (UBYTE)st->mode;
            g_wb_prefs.ps_dpi = g_ps_dpi_vals[st->dpi_i % 3];
            g_wb_prefs.ps_paper = st->paper;
            g_wb_prefs.ps_orientation = (UBYTE)st->orient;
            g_wb_prefs.ps_font = (UBYTE)st->font;
            g_wb_prefs.ps_shading = (UBYTE)st->shade;
            g_wb_prefs.ps_scale = st->scale;
            g_wb_prefs.ps_margin = st->margin;
            pref_save_pair("printerps.prefs", sv, wb_pref_save_printerps);
            prnps_close(w);
            break;
        }
        case 7: prnps_close(w); break;
        default: break;
        }
    }
}
void wb_app_prefs_printer_ps(void) {
    prnps_st_t *st = (prnps_st_t *)wb_zalloc(sizeof(prnps_st_t));
    if (!st) return;
    st->mode = g_wb_prefs.ps_driver_mode & 1;
    st->dpi_i = (g_wb_prefs.ps_dpi == 150) ? 0 : ((g_wb_prefs.ps_dpi == 600) ? 2 : 1);
    st->paper = g_wb_prefs.ps_paper % 3;
    st->orient = g_wb_prefs.ps_orientation & 1;
    st->font = g_wb_prefs.ps_font % 4;
    st->shade = g_wb_prefs.ps_shading % 3;
    st->scale = g_wb_prefs.ps_scale ? g_wb_prefs.ps_scale : 100;
    st->margin = g_wb_prefs.ps_margin ? g_wb_prefs.ps_margin : 36;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n8 = { 84, 30, 114, 20, (STRPTR)"Mode:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTCY_Labels, (IPTR)g_ps_modes }, { GTCY_Active, (IPTR)st->mode }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n8, t8);
    struct NewGadget n1 = { 250, 30, 86, 20, (STRPTR)"DPI:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_ps_dpis }, { GTCY_Active, (IPTR)st->dpi_i }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n2 = { 84, 56, 114, 20, (STRPTR)"Paper:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)g_ps_papers }, { GTCY_Active, (IPTR)st->paper }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n2, t2);
    struct NewGadget n9 = { 250, 56, 86, 20, (STRPTR)"Orient:", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTCY_Labels, (IPTR)g_ps_orients }, { GTCY_Active, (IPTR)st->orient }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n9, t9);
    struct NewGadget n10 = { 84, 82, 114, 20, (STRPTR)"Font:", NULL, 10, 0, NULL, NULL };
    struct TagItem t10[] = { { GTCY_Labels, (IPTR)g_ps_fonts }, { GTCY_Active, (IPTR)st->font }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n10, t10);
    struct NewGadget n11 = { 250, 82, 86, 20, (STRPTR)"Shade:", NULL, 11, 0, NULL, NULL };
    struct TagItem t11[] = { { GTCY_Labels, (IPTR)g_ps_shades }, { GTCY_Active, (IPTR)st->shade }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n11, t11);
    struct NewGadget n3 = { 84, 108, 252, 18, (STRPTR)"Scale:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTSL_Min, 25 }, { GTSL_Max, 200 }, { GTSL_Level, (IPTR)st->scale }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n3, t3);
    struct NewGadget n4 = { 84, 130, 252, 18, (STRPTR)"Margin:", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTSL_Min, 0 }, { GTSL_Max, 72 }, { GTSL_Level, (IPTR)st->margin }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n4, t4);
    struct NewGadget n5 = { 16, 184, 96, 22, (STRPTR)"Save", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 128, 184, 96, 22, (STRPTR)"Use", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    struct NewGadget n7 = { 240, 184, 96, 22, (STRPTR)"Cancel", NULL, 7, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n7, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 280 }, { WA_Top, 160 }, { WA_Width, 360 }, { WA_Height, 240 },
        { WA_Title, (IPTR)"PrinterPS Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = prnps_draw; w->OnEvent = prnps_ev; w->OnClose = prnps_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== ASL Prefs (ASL  26B) ==================== */
static const char *const g_asl_sort[4]    = { "Name", "Date", "Size", NULL };
static const char *const g_asl_order[3]   = { "Ascending", "Descending", NULL };
static const char *const g_asl_drawers[4] = { "Mixed", "Drawers First", "Drawers Last", NULL };
typedef struct asl_st { int sort, order, drawers; BOOL hid; struct Gadget *glist; } asl_st_t;
static void asl_close(struct Window *w) {
    asl_st_t *st = (asl_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void asl_draw(struct Window *w, struct RastPort *rp) {
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
}
static void asl_ev(struct Window *w, struct IntuiMessage *m) {
    asl_st_t *st = (asl_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { asl_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) st->sort = (int)(gt_get_val(g) % 3U);
        else if (g->GadgetID == 7) st->order = (int)(gt_get_val(g) & 1U);
        else if (g->GadgetID == 2) st->drawers = (int)(gt_get_val(g) % 3U);
        else if (g->GadgetID == 3) st->hid = (gt_get_val(g) != 0);
        else if (g->GadgetID == 4 || g->GadgetID == 5) {
            BOOL sv = (g->GadgetID == 4);
            g_wb_prefs.asl_sort = st->sort;
            g_wb_prefs.asl_sort_order = (UBYTE)st->order;
            g_wb_prefs.asl_sort_drawers_mode = (UBYTE)st->drawers;
            g_wb_prefs.asl_drawers_first = (st->drawers == 1);
            g_wb_prefs.asl_show_hidden = st->hid;
            pref_save_pair("asl.prefs", sv, wb_pref_save_asl);
            asl_close(w);
        } else if (g->GadgetID == 6) asl_close(w);
    }
}
void wb_app_prefs_asl(void) {
    asl_st_t *st = (asl_st_t *)wb_zalloc(sizeof(asl_st_t));
    if (!st) return;
    st->sort = g_wb_prefs.asl_sort % 3;
    st->order = g_wb_prefs.asl_sort_order & 1;
    st->drawers = g_wb_prefs.asl_sort_drawers_mode % 3;
    st->hid = g_wb_prefs.asl_show_hidden;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 96, 30, 224, 20, (STRPTR)"Sort By:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_asl_sort }, { GTCY_Active, (IPTR)st->sort }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n7 = { 96, 56, 224, 20, (STRPTR)"Order:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTCY_Labels, (IPTR)g_asl_order }, { GTCY_Active, (IPTR)st->order }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n7, t7);
    struct NewGadget n2 = { 96, 82, 224, 20, (STRPTR)"Drawers:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)g_asl_drawers }, { GTCY_Active, (IPTR)st->drawers }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n2, t2);
    struct NewGadget n3 = { 96, 108, 18, 18, (STRPTR)"Show Hidden Files", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->hid ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 16, 144, 96, 22, (STRPTR)"Save", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 128, 144, 96, 22, (STRPTR)"Use", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 240, 144, 96, 22, (STRPTR)"Cancel", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 24 }, { WA_Top, 280 }, { WA_Width, 356 }, { WA_Height, 200 },
        { WA_Title, (IPTR)"ASL Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = asl_draw; w->OnEvent = asl_ev; w->OnClose = asl_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== ReAction Prefs (RACT 546B) ==================== */
static const char *const g_reac_styles[4] = { "Classic 3.1", "Bevel 3.2", "Modern Flat", NULL };
static const char *const g_reac_bevels[4] = { "Thin", "Thick", "Standard", NULL };
static const char *const g_reac_glyphs[3] = { "Standard", "Simple", NULL };
typedef struct reac_st {
    int orig_style, orig_bevel, orig_glyph, orig_spacing;
    BOOL orig_grad, orig_prop3d, orig_label3d, orig_look3d, orig_simple_ref;
    int style, bevel, glyph, spacing;
    BOOL grad, prop3d, label3d, look3d, simple_ref;
    struct Gadget *glist;
} reac_st_t;
static void reac_apply_to_prefs(const reac_st_t *st, BOOL revert) {
    g_wb_prefs.reaction_style      = revert ? st->orig_style      : st->style;
    g_wb_prefs.reac_bevel          = (UWORD)(revert ? st->orig_bevel   : st->bevel);
    g_wb_prefs.reac_glyph          = (UWORD)(revert ? st->orig_glyph   : st->glyph);
    g_wb_prefs.reac_spacing        = (UWORD)(revert ? st->orig_spacing : st->spacing);
    g_wb_prefs.title_gradient      = revert ? st->orig_grad       : st->grad;
    g_wb_prefs.reac_3d_prop        = revert ? st->orig_prop3d     : st->prop3d;
    g_wb_prefs.reac_3d_label       = revert ? st->orig_label3d    : st->label3d;
    g_wb_prefs.reac_3d_look        = revert ? st->orig_look3d     : st->look3d;
    g_wb_prefs.reac_simple_refresh = revert ? st->orig_simple_ref : st->simple_ref;
    wb_desktop_apply_prefs();
    wb_desktop_redraw_all();
}
static void reac_close(struct Window *w) {
    reac_st_t *st = (reac_st_t *)w->UserData; struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (st) wb_free(st);
}
static void reac_draw(struct Window *w, struct RastPort *rp) {
    intuition_draw_window_bg(w, rp);
}
static void reac_ev(struct Window *w, struct IntuiMessage *m) {
    reac_st_t *st = (reac_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { reac_apply_to_prefs(st, TRUE); reac_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
        case 1: st->style = (int)(gt_get_val(g) % 3U); reac_apply_to_prefs(st, FALSE); break;
        case 6: st->bevel = (int)(gt_get_val(g) % 3U); reac_apply_to_prefs(st, FALSE); break;
        case 7: st->glyph = (int)(gt_get_val(g) & 1U); reac_apply_to_prefs(st, FALSE); break;
        case 8: st->spacing = (int)gt_get_val(g); reac_apply_to_prefs(st, FALSE); break;
        case 2: st->grad = (gt_get_val(g) != 0); reac_apply_to_prefs(st, FALSE); break;
        case 9: st->prop3d = (gt_get_val(g) != 0); reac_apply_to_prefs(st, FALSE); break;
        case 10: st->label3d = (gt_get_val(g) != 0); reac_apply_to_prefs(st, FALSE); break;
        case 11: st->look3d = (gt_get_val(g) != 0); reac_apply_to_prefs(st, FALSE); break;
        case 12: st->simple_ref = (gt_get_val(g) != 0); reac_apply_to_prefs(st, FALSE); break;
        case 3:
        case 4: {
            BOOL sv = (g->GadgetID == 3);
            reac_apply_to_prefs(st, FALSE);
            pref_save_pair("reaction.prefs", sv, wb_pref_save_reaction);
            reac_close(w);
            break;
        }
        case 5: reac_apply_to_prefs(st, TRUE); reac_close(w); break;
        default: break;
        }
    }
}
void wb_app_prefs_reaction(void) {
    reac_st_t *st = (reac_st_t *)wb_zalloc(sizeof(reac_st_t));
    if (!st) return;
    st->orig_style = st->style = g_wb_prefs.reaction_style % 3;
    st->orig_bevel = st->bevel = g_wb_prefs.reac_bevel % 3;
    st->orig_glyph = st->glyph = g_wb_prefs.reac_glyph & 1;
    st->orig_spacing = st->spacing = g_wb_prefs.reac_spacing <= 8 ? (int)g_wb_prefs.reac_spacing : 2;
    st->orig_grad = st->grad = g_wb_prefs.title_gradient;
    st->orig_prop3d = st->prop3d = g_wb_prefs.reac_3d_prop;
    st->orig_label3d = st->label3d = g_wb_prefs.reac_3d_label;
    st->orig_look3d = st->look3d = g_wb_prefs.reac_3d_look;
    st->orig_simple_ref = st->simple_ref = g_wb_prefs.reac_simple_refresh;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 84, 30, 118, 20, (STRPTR)"Style:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_reac_styles }, { GTCY_Active, (IPTR)st->style }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n6 = { 256, 30, 78, 20, (STRPTR)"Bevel:", NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (IPTR)g_reac_bevels }, { GTCY_Active, (IPTR)st->bevel }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n6, t6);
    struct NewGadget n7 = { 84, 56, 118, 20, (STRPTR)"Glyph:", NULL, 7, 0, NULL, NULL };
    struct TagItem t7[] = { { GTCY_Labels, (IPTR)g_reac_glyphs }, { GTCY_Active, (IPTR)st->glyph }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n7, t7);
    struct NewGadget n8 = { 256, 57, 78, 18, (STRPTR)"Space:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTSL_Min, 0 }, { GTSL_Max, 8 }, { GTSL_Level, (IPTR)st->spacing }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n8, t8);
    struct NewGadget n2 = { 16, 84, 18, 18, (STRPTR)"Title Gradient", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->grad ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n9 = { 186, 84, 18, 18, (STRPTR)"3D Prop", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTCB_Checked, st->prop3d ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n9, t9);
    struct NewGadget n10 = { 16, 106, 18, 18, (STRPTR)"3D Label", NULL, 10, 0, NULL, NULL };
    struct TagItem t10[] = { { GTCB_Checked, st->label3d ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n10, t10);
    struct NewGadget n11 = { 186, 106, 18, 18, (STRPTR)"3D Look", NULL, 11, 0, NULL, NULL };
    struct TagItem t11[] = { { GTCB_Checked, st->look3d ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n11, t11);
    struct NewGadget n12 = { 16, 128, 18, 18, (STRPTR)"Simple Refresh", NULL, 12, 0, NULL, NULL };
    struct TagItem t12[] = { { GTCB_Checked, st->simple_ref ? 1U : 0U }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n12, t12);
    struct NewGadget n3 = { 16, 164, 96, 22, (STRPTR)"Save", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 128, 164, 96, 22, (STRPTR)"Use", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 240, 164, 96, 22, (STRPTR)"Cancel", NULL, 5, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 300 }, { WA_Top, 175 }, { WA_Width, 360 }, { WA_Height, 220 },
        { WA_Title, (IPTR)"ReAction Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = reac_draw; w->OnEvent = reac_ev; w->OnClose = reac_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== 13-Theme Engine Preferences (SYS:Prefs/Themes) ==================== */
int wb_apply_theme_id(int theme_id, BOOL save_env, BOOL save_envarc) {
    rx_theme_t th;
    if (theme_id < 0 || theme_id >= theme_count()) return -1;
    if (!theme_build_preset(theme_id, &th)) return -1;
    g_wb_prefs.theme_id = theme_id;
    g_wb_prefs.reaction_style = th.style;
    g_wb_prefs.reac_bevel = th.bevel;
    g_wb_prefs.reac_glyph = th.glyph;
    g_wb_prefs.reac_spacing = th.spacing;
    g_wb_prefs.title_gradient = th.title_gradient;
    g_wb_prefs.reac_3d_prop = th.prop_3d;
    g_wb_prefs.reac_3d_label = th.label_3d;
    g_wb_prefs.reac_3d_look = th.look_3d;
    g_wb_prefs.wb_pattern = th.desktop_pattern;
    g_wb_prefs.wb_pat_c0 = th.desktop_bg;
    g_wb_prefs.wb_pat_c1 = th.desktop_pat_c1;
    for (int i = 0; i < 8; i++) g_wb_prefs.palette[i] = th.palette[i];
    theme_set_active_id(theme_id);
    rx_set_theme(&th);
    if (save_env || save_envarc) {
        pref_save_pair("theme.prefs", save_envarc, wb_pref_save_theme);
    }
    wb_desktop_apply_prefs();
    intuition_redraw_all();
    return 0;
}

typedef struct theme_pref_st {
    int orig_id;
    int sel_id;
    struct Gadget *glist;
} theme_pref_st_t;

static void theme_pref_close(struct Window *w) {
    theme_pref_st_t *st = (theme_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void theme_pref_draw(struct Window *w, struct RastPort *rp) {
    theme_pref_st_t *st = (theme_pref_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    gfx_draw_text_argb(rp, 12, 20, "Select Theme (13 Presets):", -1, intuition_theme_text_argb(rp), 0, FALSE);
    /* Left theme list box (x=12, y=28, w=196, h=212) */
    gfx_fill_rect_argb(rp, 12, 28, 196, 212, 0xFF606060U);
    gfx_fill_rect_argb(rp, 13, 29, 194, 210, 0xFFFFFFFFU);
    int cnt = theme_count();
    for (int i = 0; i < cnt && i < 13; i++) {
        LONG ry = 31 + i * 16;
        BOOL sel = (i == st->sel_id);
        if (sel) gfx_fill_rect_argb(rp, 14, ry, 192, 15, intuition_theme_accent_argb(rp));
        const char *nm = theme_get_name(i);
        gfx_draw_text_argb(rp, 18, ry + 11, nm, -1, sel ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);
    }
    /* Right live preview box (x=220, y=28, w=iw-232, h=180) */
    LONG pw = iw - 232;
    if (pw < 160) pw = 160;
    gfx_fill_rect_argb(rp, 218, 26, pw + 4, 184, 0xFF404040U);
    theme_draw_preview(rp, 220, 28, pw, 180, st->sel_id);
    /* Metadata line */
    char info[96];
    rx_theme_t pth;
    theme_build_preset(st->sel_id, &pth);
    wb_snprintf(info, sizeof(info), "Preset: %s (%s)  |  Chrome #%d  |  Active: %s",
                pth.name, theme_get_slug(st->sel_id), (int)pth.chrome_style,
                theme_get_name(theme_get_active_id()));
    gfx_draw_text_argb(rp, 220, 226, info, -1, intuition_theme_text_argb(rp), 0, FALSE);
}

static void theme_pref_ev(struct Window *w, struct IntuiMessage *m) {
    theme_pref_st_t *st = (theme_pref_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) {
        (void)wb_apply_theme_id(st->orig_id, FALSE, FALSE);
        theme_pref_close(w);
        return;
    }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft, iy = m->MouseY - w->BorderTop;
        if (ix >= 14 && ix < 206 && iy >= 31 && iy < 31 + 13 * 16) {
            int row = (int)((iy - 31) / 16);
            if (row >= 0 && row < theme_count()) {
                st->sel_id = row;
                (void)wb_apply_theme_id(st->sel_id, FALSE, FALSE);
                intuition_redraw_all();
            }
        }
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { /* Save */
            (void)wb_apply_theme_id(st->sel_id, TRUE, TRUE);
            theme_pref_close(w);
        } else if (g->GadgetID == 2) { /* Use */
            (void)wb_apply_theme_id(st->sel_id, TRUE, FALSE);
            theme_pref_close(w);
        } else if (g->GadgetID == 3) { /* Cancel */
            (void)wb_apply_theme_id(st->orig_id, FALSE, FALSE);
            theme_pref_close(w);
        }
    }
}

void wb_app_prefs_themes(void) {
    theme_pref_st_t *st = (theme_pref_st_t *)wb_zalloc(sizeof(theme_pref_st_t));
    if (!st) return;
    st->orig_id = st->sel_id = theme_get_active_id();
    if (st->sel_id < 0 || st->sel_id >= theme_count()) st->sel_id = THEME_WB31;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 12,  254, 120, 24, (STRPTR)"Save",   NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    struct NewGadget n2 = { 196, 254, 120, 24, (STRPTR)"Use",    NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 380, 254, 120, 24, (STRPTR)"Cancel", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 110 }, { WA_Width, 580 }, { WA_Height, 314 },
        { WA_Title, (IPTR)"Themes Preferences (AmI x64 v0.7)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = theme_pref_draw; w->OnEvent = theme_pref_ev; w->OnClose = theme_pref_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== AHI v6.6 Preferences ==================== */
static const char *const g_ahi_units[6] = { "Music Unit", "Unit 0", "Unit 1", "Unit 2", "Unit 3", NULL };
static const char *const g_ahi_freqs[6] = { "8000 Hz", "11025 Hz", "22050 Hz", "44100 Hz", "48000 Hz", NULL };
static const ULONG g_ahi_freq_vals[5] = { 8000UL, 11025UL, 22050UL, 44100UL, 48000UL };

typedef struct ahi_pref_st {
    int unit;
    int mode_idx;
    int mode_cnt;
    ULONG mode_ids[16];
    char mode_names[16][48];
    char mode_drvs[16][24];
    ULONG mode_bits[16];
    ULONG mode_mch[16];
    BOOL mode_st[16];
    BOOL mode_hf[16];
    int freq_idx;
    int channels;
    int vol_pct;
    struct Gadget *glist;
} ahi_pref_st_t;

static int ahi_freq_to_idx(ULONG f) {
    int best = 3;
    ULONG bdiff = 0xFFFFFFFFUL;
    for (int i = 0; i < 5; i++) {
        ULONG d = (f > g_ahi_freq_vals[i]) ? (f - g_ahi_freq_vals[i]) : (g_ahi_freq_vals[i] - f);
        if (d < bdiff) { bdiff = d; best = i; }
    }
    return best;
}
static void ahi_load_unit_into_st(ahi_pref_st_t *st, int u) {
    struct AHIUnitPrefs up;
    ahi_get_unit_prefs(u, &up);
    st->unit = u;
    st->freq_idx = ahi_freq_to_idx(up.ahiup_Frequency ? up.ahiup_Frequency : 44100UL);
    st->channels = (up.ahiup_Channels >= 1 && up.ahiup_Channels <= 32) ? (int)up.ahiup_Channels : 16;
    LONG vp = (LONG)((up.ahiup_OutputVolume * 100L) / 0x10000L);
    if (vp < 0) vp = 0;
    if (vp > 100) vp = 100;
    st->vol_pct = (int)vp;
    st->mode_idx = 0;
    for (int i = 0; i < st->mode_cnt; i++) {
        if (st->mode_ids[i] == up.ahiup_AudioMode) { st->mode_idx = i; break; }
    }
}
static void ahi_sync_gadgets(ahi_pref_st_t *st, struct Window *w) {
    if (!w || !st) return;
    struct TagItem t3[] = { { GTCY_Active, (IPTR)st->freq_idx }, { TAG_DONE, 0 } };
    struct TagItem t4[] = { { GTSL_Level, (IPTR)st->channels }, { TAG_DONE, 0 } };
    struct TagItem t5[] = { { GTSL_Level, (IPTR)st->vol_pct }, { TAG_DONE, 0 } };
    for (struct Gadget *g = w->FirstGadget; g; g = g->NextGadget) {
        if (g->GadgetID == 3) GT_SetGadgetAttrsA(g, w, NULL, t3);
        else if (g->GadgetID == 4) GT_SetGadgetAttrsA(g, w, NULL, t4);
        else if (g->GadgetID == 5) GT_SetGadgetAttrsA(g, w, NULL, t5);
    }
}
static void ahi_pref_close(struct Window *w) {
    ahi_pref_st_t *st = (ahi_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void ahi_pref_draw(struct Window *w, struct RastPort *rp) {
    ahi_pref_st_t *st = (ahi_pref_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    /* Mode list box in inner coords (y=30..128) */
    gfx_fill_rect_argb(rp, 10, 30, iw - 20, 96, 0xFF99999AU);
    gfx_fill_rect_argb(rp, 12, 32, iw - 24, 92, 0xFFFFFFFFU);
    int rows = st->mode_cnt < 6 ? st->mode_cnt : 6;
    for (int i = 0; i < rows; i++) {
        LONG ry = 33 + i * 15;
        BOOL sel = (i == st->mode_idx);
        if (sel) gfx_fill_rect_argb(rp, 13, ry, iw - 26, 14, 0xFF0055AAU);
        char row[96];
        wb_snprintf(row, sizeof(row), "0x%08X  %-26s %2ubit %s%s",
                    (unsigned)st->mode_ids[i], st->mode_names[i], (unsigned)st->mode_bits[i],
                    st->mode_st[i] ? "ST" : "MO", st->mode_hf[i] ? " HiFi" : "");
        gfx_draw_text_argb(rp, 16, ry + 11, row, -1, sel ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);
    }
    /* Selected mode details */
    int mi = (st->mode_idx >= 0 && st->mode_idx < st->mode_cnt) ? st->mode_idx : 0;
    char info[96];
    if (st->mode_cnt > 0) {
        wb_snprintf(info, sizeof(info), "Drv: %s.audio | Max %u ch | %u Hz | %u ch | Vol %d%%",
                    st->mode_drvs[mi], (unsigned)st->mode_mch[mi],
                    (unsigned)g_ahi_freq_vals[st->freq_idx], st->channels, st->vol_pct);
    } else {
        wb_strcpy(info, "No AHI audio modes registered");
    }
    gfx_draw_text_argb(rp, 12, 142, info, -1, 0xFF002255U, 0, FALSE);
    gfx_draw_text_argb(rp, 12, 224, "Driver: DEVS:AHI/intelhda.audio  |  ahi.device v6.6", -1, 0xFF333333U, 0, FALSE);
}
static void ahi_pref_ev(struct Window *w, struct IntuiMessage *m) {
    ahi_pref_st_t *st = (ahi_pref_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ahi_pref_close(w); return; }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft, iy = m->MouseY - w->BorderTop;
        if (ix >= 12 && ix < w->Width - w->BorderLeft - w->BorderRight - 12 && iy >= 33 && iy < 33 + 6 * 15) {
            int row = (int)((iy - 33) / 15);
            if (row >= 0 && row < st->mode_cnt) {
                st->mode_idx = row;
                intuition_redraw_window(w);
            }
        }
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) {
            ahi_load_unit_into_st(st, (int)(gt_get_val(g) % 5U));
            ahi_sync_gadgets(st, w);
            intuition_redraw_window(w);
        } else if (g->GadgetID == 3) {
            st->freq_idx = (int)(gt_get_val(g) % 5U);
            intuition_redraw_window(w);
        } else if (g->GadgetID == 4) {
            st->channels = (int)gt_get_val(g);
            if (st->channels < 1) st->channels = 1;
            if (st->channels > 32) st->channels = 32;
            intuition_redraw_window(w);
        } else if (g->GadgetID == 5) {
            st->vol_pct = (int)gt_get_val(g);
            if (st->vol_pct < 0) st->vol_pct = 0;
            if (st->vol_pct > 100) st->vol_pct = 100;
            intuition_redraw_window(w);
        } else if (g->GadgetID == 6) {
            ULONG mid = st->mode_cnt > 0 ? st->mode_ids[st->mode_idx] : 0x001E0001UL;
            Fixed vol = (Fixed)(((ULONG)st->vol_pct * 0x10000UL) / 100UL);
            ahi_play_test_chord(mid, g_ahi_freq_vals[st->freq_idx], vol);
        } else if (g->GadgetID == 7 || g->GadgetID == 8) {
            BOOL save_arc = (g->GadgetID == 7);
            struct AHIUnitPrefs up;
            ahi_get_unit_prefs(st->unit, &up);
            up.ahiup_Unit = (UBYTE)st->unit;
            up.ahiup_Channels = (UWORD)st->channels;
            up.ahiup_AudioMode = st->mode_cnt > 0 ? st->mode_ids[st->mode_idx] : 0x001E0001UL;
            up.ahiup_Frequency = g_ahi_freq_vals[st->freq_idx];
            up.ahiup_OutputVolume = (Fixed)(((ULONG)st->vol_pct * 0x10000UL) / 100UL);
            ahi_set_unit_prefs(st->unit, &up);
            (void)ahi_save_prefs(save_arc);
            ahi_pref_close(w);
        } else if (g->GadgetID == 9) {
            ahi_pref_close(w);
        }
    }
}
void wb_app_prefs_ahi(void) {
    (void)ahi_load_prefs();
    ahi_pref_st_t *st = (ahi_pref_st_t *)wb_zalloc(sizeof(ahi_pref_st_t));
    if (!st) return;
    int mc = ahi_mode_count();
    if (mc > 16) mc = 16;
    for (int i = 0; i < mc; i++) {
        if (ahi_mode_get_by_index(i, &st->mode_ids[st->mode_cnt], st->mode_names[st->mode_cnt],
                                  st->mode_drvs[st->mode_cnt], &st->mode_bits[st->mode_cnt],
                                  &st->mode_mch[st->mode_cnt], &st->mode_st[st->mode_cnt],
                                  &st->mode_hf[st->mode_cnt])) {
            st->mode_cnt++;
        }
    }
    ahi_load_unit_into_st(st, 0);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 66, 22, 160, 20, (STRPTR)"Unit:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_ahi_units }, { GTCY_Active, (IPTR)st->unit }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);
    struct NewGadget n3 = { 66, 168, 130, 20, (STRPTR)"Freq:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTCY_Labels, (IPTR)g_ahi_freqs }, { GTCY_Active, (IPTR)st->freq_idx }, { TAG_DONE, 0 } };
    g = CreateGadgetA(CYCLE_KIND, g, &n3, t3);
    struct NewGadget n4 = { 268, 169, 174, 18, (STRPTR)"Ch:", NULL, 4, 0, NULL, NULL };
    struct TagItem t4[] = { { GTSL_Min, 1 }, { GTSL_Max, 32 }, { GTSL_Level, (IPTR)st->channels }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n4, t4);
    struct NewGadget n5 = { 66, 198, 376, 18, (STRPTR)"Vol:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTSL_Min, 0 }, { GTSL_Max, 100 }, { GTSL_Level, (IPTR)st->vol_pct }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &n5, t5);
    struct NewGadget n6 = { 16, 254, 132, 22, (STRPTR)"Play Test Sound", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    struct NewGadget n7 = { 180, 254, 80, 22, (STRPTR)"Save", NULL, 7, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n7, NULL);
    struct NewGadget n8 = { 270, 254, 80, 22, (STRPTR)"Use", NULL, 8, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n8, NULL);
    struct NewGadget n9 = { 360, 254, 84, 22, (STRPTR)"Cancel", NULL, 9, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n9, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 110 }, { WA_Width, 478 }, { WA_Height, 306 },
        { WA_Title, (IPTR)"AHI Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ahi_pref_draw; w->OnEvent = ahi_pref_ev; w->OnClose = ahi_pref_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Picasso96Mode Preferences ==================== */
#define P96M_MAX_MODES 64
#define P96M_PAGE_ROWS 8
typedef struct p96m_st {
    int count;
    int sel;
    int page;
    ULONG ids[P96M_MAX_MODES];
    char names[P96M_MAX_MODES][40];
    UWORD ws[P96M_MAX_MODES], hs[P96M_MAX_MODES];
    UBYTE depths[P96M_MAX_MODES], pfmts[P96M_MAX_MODES];
    ULONG eflags[P96M_MAX_MODES];
    char board_name[32];
    char chip_name[32];
    ULONG vram_total, vram_free;
    struct Gadget *glist;
} p96m_st_t;

static void p96m_close(struct Window *w) {
    p96m_st_t *st = (p96m_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void p96m_draw(struct Window *w, struct RastPort *rp) {
    p96m_st_t *st = (p96m_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    /* Board summary box */
    gfx_fill_rect_argb(rp, 10, 6, iw - 20, 38, 0xFFE6ECF5U);
    char hdr1[96], hdr2[96];
    wb_snprintf(hdr1, sizeof(hdr1), "Board 0: %s (%s)  %u MiB VRAM  Z3 2167/24",
                st->board_name, st->chip_name, (unsigned)(st->vram_total / (1024U * 1024U)));
    wb_snprintf(hdr2, sizeof(hdr2), "Formats: CLUT, R5G6B5PC, R8G8B8, A8R8G8B8, YUV422  (Free: %u MiB)",
                (unsigned)(st->vram_free / (1024U * 1024U)));
    gfx_draw_text_argb(rp, 16, 20, hdr1, -1, 0xFF002266U, 0, FALSE);
    gfx_draw_text_argb(rp, 16, 36, hdr2, -1, 0xFF223344U, 0, FALSE);
    /* Mode list box (inner y=50..186) */
    gfx_fill_rect_argb(rp, 10, 50, iw - 20, 136, 0xFF88888AU);
    gfx_fill_rect_argb(rp, 12, 52, iw - 24, 132, 0xFFFFFFFFU);
    int start = st->page * P96M_PAGE_ROWS;
    for (int r = 0; r < P96M_PAGE_ROWS; r++) {
        int idx = start + r;
        if (idx >= st->count) break;
        LONG ry = 54 + r * 16;
        BOOL sel = (idx == st->sel);
        if (sel) gfx_fill_rect_argb(rp, 13, ry, iw - 26, 15, 0xFF0055AAU);
        char line[96];
        wb_snprintf(line, sizeof(line), "0x%08X  %-24s %4ux%-4u %2ub  %s",
                    (unsigned)st->ids[idx], st->names[idx],
                    (unsigned)st->ws[idx], (unsigned)st->hs[idx], (unsigned)st->depths[idx],
                    rtg_rgbformat_name((RGBFTYPE)st->pfmts[idx]));
        gfx_draw_text_argb(rp, 16, ry + 11, line, -1, sel ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);
    }
    int pages = (st->count + P96M_PAGE_ROWS - 1) / P96M_PAGE_ROWS;
    if (pages < 1) pages = 1;
    if (st->count > 0 && st->sel < st->count) {
        ULONG bpp = rtg_rgbfb_bpp((RGBFTYPE)st->pfmts[st->sel]);
        ULONG bpr = (ULONG)st->ws[st->sel] * bpp;
        char det[96];
        wb_snprintf(det, sizeof(det), "%ux%u %ubpp Row=%uB 50MHz %s",
                    (unsigned)st->ws[st->sel], (unsigned)st->hs[st->sel],
                    (unsigned)st->depths[st->sel], (unsigned)bpr,
                    rtg_rgbformat_name((RGBFTYPE)st->pfmts[st->sel]));
        gfx_draw_text_argb(rp, 148, 210, det, -1, 0xFF002255U, 0, FALSE);
    }
    char pgl[88];
    wb_snprintf(pgl, sizeof(pgl), "Page %d/%d (%d RTG modes) | CyberGraphX v41 + Picasso96API v2",
                st->page + 1, pages, st->count);
    gfx_draw_text_argb(rp, 12, 232, pgl, -1, 0xFF333333U, 0, FALSE);
}
static void p96m_ev(struct Window *w, struct IntuiMessage *m) {
    p96m_st_t *st = (p96m_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { p96m_close(w); return; }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft, iy = m->MouseY - w->BorderTop;
        if (ix >= 12 && ix < w->Width - w->BorderLeft - w->BorderRight - 12 && iy >= 54 && iy < 54 + P96M_PAGE_ROWS * 16) {
            int idx = st->page * P96M_PAGE_ROWS + (int)((iy - 54) / 16);
            if (idx >= 0 && idx < st->count) { st->sel = idx; intuition_redraw_window(w); }
        }
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        int pages = (st->count + P96M_PAGE_ROWS - 1) / P96M_PAGE_ROWS;
        if (pages < 1) pages = 1;
        if (g->GadgetID == 1) { if (st->page > 0) st->page--; intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { if (st->page + 1 < pages) st->page++; intuition_redraw_window(w); }
        else if (g->GadgetID == 3 || g->GadgetID == 4 || g->GadgetID == 5) {
            if (st->count > 0 && st->sel < st->count) {
                int i = st->sel;
                if (g->GadgetID == 4 || g->GadgetID == 5) {
                    g_wb_prefs.mode_id = st->ids[i];
                    g_wb_prefs.scr_w = st->ws[i];
                    g_wb_prefs.scr_h = st->hs[i];
                    g_wb_prefs.scr_flags = st->eflags[i];
                    g_wb_prefs.scr_depth = st->depths[i] ? st->depths[i] : 32;
                    save_sm_prefs("ENV:Sys/screenmode.prefs");
                    if (g->GadgetID == 4) save_sm_prefs("ENVARC:Sys/screenmode.prefs");
                }
                wb_reconfigure_screen(st->ids[i], st->ws[i], st->hs[i], st->depths[i],
                                      st->eflags[i], g_wb_prefs.oscan_x, g_wb_prefs.oscan_y);
            }
            if (g->GadgetID == 4 || g->GadgetID == 5) p96m_close(w);
        } else if (g->GadgetID == 6) {
            p96m_close(w);
        }
    }
}
void wb_app_prefs_picasso96mode(void) {
    rtg_seed_picasso_modes();
    p96m_st_t *st = (p96m_st_t *)wb_zalloc(sizeof(p96m_st_t));
    if (!st) return;
    const char *bn = NULL, *cn = NULL;
    struct TagItem bt[] = {
        { P96BD_BoardName, (IPTR)&bn },
        { P96BD_ChipName, (IPTR)&cn },
        { P96BD_TotalMemory, (IPTR)&st->vram_total },
        { P96BD_FreeMemory, (IPTR)&st->vram_free },
        { TAG_DONE, 0 }
    };
    (void)P96_GetBoardDataTagList(0, bt);
    wb_strncpy(st->board_name, bn ? bn : "PicassoIV", 31);
    wb_strncpy(st->chip_name, cn ? cn : "GD5446/RTG-GOP", 31);
    if (!st->vram_total) st->vram_total = PICASSOIV_VRAM_SIZE;
    int mc = gfx_mode_count();
    for (int i = 0; i < mc && st->count < P96M_MAX_MODES; i++) {
        ULONG id = 0, pf_f = 0, ef = 0;
        UWORD mw = 0, mh = 0;
        UBYTE md = 0, pfmt = 0;
        char nm[DISPLAYNAMELEN], mn[32];
        if (gfx_mode_get_by_index(i, &id, nm, &mw, &mh, &md, &pfmt, &pf_f, &ef, mn) &&
            (id & 0xFFFF0000UL) >= 0x50000000UL) {
            int k = st->count++;
            st->ids[k] = id;
            wb_strncpy(st->names[k], nm, 39);
            st->ws[k] = mw; st->hs[k] = mh; st->depths[k] = md; st->pfmts[k] = pfmt; st->eflags[k] = ef;
            if (id == g_wb_prefs.mode_id) { st->sel = k; st->page = k / P96M_PAGE_ROWS; }
        }
    }
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 212, 60, 20, (STRPTR)"Prev", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    struct NewGadget n2 = { 82, 212, 60, 20, (STRPTR)"Next", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 16, 274, 108, 22, (STRPTR)"Apply Mode", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 172, 274, 92, 22, (STRPTR)"Save", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 274, 274, 92, 22, (STRPTR)"Use", NULL, 5, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    struct NewGadget n6 = { 376, 274, 98, 22, (STRPTR)"Cancel", NULL, 6, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n6, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 92 }, { WA_Width, 506 }, { WA_Height, 328 },
        { WA_Title, (IPTR)"Picasso96Mode Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = p96m_draw; w->OnEvent = p96m_ev; w->OnClose = p96m_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== MIDI Preferences (USB-MIDI / CAMD v40.1) ==================== */
#include "devices/midi_api.h"

typedef struct midip_st {
    struct Gadget *glist;
    struct Gadget *g_thru, *g_loop, *g_sxthru, *g_in, *g_out;
    midi_prefs_t ed;
    char status[80];
} midip_st_t;

static void midip_sync_from_gads(midip_st_t *st) {
    if (!st) return;
    st->ed.thru_enable = st->g_thru && (st->g_thru->Flags & GFLG_SELECTED) ? 1U : 0U;
    st->ed.loopback_enable = st->g_loop && (st->g_loop->Flags & GFLG_SELECTED) ? 1U : 0U;
    st->ed.sysex_thru = st->g_sxthru && (st->g_sxthru->Flags & GFLG_SELECTED) ? 1U : 0U;
    if (st->g_in && st->g_in->SpecialInfo) st->ed.in_cable = (uint8_t)(((struct StringInfo *)st->g_in->SpecialInfo)->LongInt & 0x0FU);
    if (st->g_out && st->g_out->SpecialInfo) st->ed.out_cable = (uint8_t)(((struct StringInfo *)st->g_out->SpecialInfo)->LongInt & 0x0FU);
}

static void midip_draw(struct Window *w, struct RastPort *rp) {
    midip_st_t *st = (midip_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    gfx_draw_bevel(rp, 8, 8, iw - 16, 62, TRUE, 0xFFFFFFFFU, 0xFF555555U);
    gfx_draw_text_argb(rp, 16, 24, "USB-MIDI 1.0 / CAMD v40.1 / midi.device", -1, 0xFF003366U, 0, FALSE);
    if (st) {
        midi_stats_t ms;
        midi_get_stats(&ms);
        char l1[96], l2[96];
        const char *dev = ms.dev_info[0] ? ms.dev_info : "Virtual-USB-MIDI";
        const char *nm_p = wb_strstr(dev, "name=");
        if (nm_p) {
            char dnm[32];
            int k = 0;
            nm_p += 5;
            while (nm_p[k] && nm_p[k] != '|' && k < 31) { dnm[k] = nm_p[k]; k++; }
            dnm[k] = '\0';
            wb_snprintf(l1, sizeof(l1), "Backend: %s (%s)", dnm, ms.usb_hw ? "USB xHCI" : "Virtual");
        } else {
            wb_snprintf(l1, sizeof(l1), "Backend: %.38s", dev);
        }
        wb_snprintf(l2, sizeof(l2), "TX: %u pkts | RX: %u pkts | THRU: %u pkts (%s)",
                    (unsigned)ms.tx_packets, (unsigned)ms.rx_packets, (unsigned)ms.thru_packets,
                    ms.thru_on ? "ON" : "OFF");
        gfx_draw_text_argb(rp, 16, 42, l1, -1, 0xFF111111U, 0, FALSE);
        gfx_draw_text_argb(rp, 16, 58, l2, -1, 0xFF004422U, 0, FALSE);
        gfx_fill_rect_argb(rp, 8, ih - 24, iw - 16, 18, 0xFF2B4C7EU);
        gfx_draw_text_argb(rp, 14, ih - 11, st->status[0] ? st->status : "Ready.", -1, 0xFFFFFFFFU, 0, FALSE);
    }
}

static void midip_close(struct Window *w) {
    midip_st_t *st = (midip_st_t *)w->UserData;
    w->UserData = NULL;
    CloseWindow(w);
    if (st) { if (st->glist) FreeGadgets(st->glist); wb_free(st); }
}

static void midip_ev(struct Window *w, struct IntuiMessage *m) {
    midip_st_t *st = (midip_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { midip_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        midip_sync_from_gads(st);
        if (gid == 1 || gid == 2 || gid == 3) {
            midi_prefs_set(&st->ed);
            wb_strcpy(st->status, "Applied routing toggles live.");
            intuition_redraw_window(w);
        } else if (gid == 10) {
            midi_prefs_set(&st->ed);
            midi_send_test_note(st->ed.out_cable, 0U, 60U, 100U);
            wb_strcpy(st->status, "Sent Middle-C (Note 60) On/Off.");
            intuition_redraw_window(w);
        } else if (gid == 11) {
            midi_prefs_set(&st->ed);
            midi_send_test_sysex(st->ed.out_cable);
            wb_strcpy(st->status, "Sent 6-byte Universal Test SysEx.");
            intuition_redraw_window(w);
        } else if (gid == 20) {
            midi_prefs_set(&st->ed);
            midi_prefs_save(TRUE);
            wb_strcpy(st->status, "Saved ENV:/ENVARC:Sys/midi.prefs.");
            midip_close(w);
        } else if (gid == 21) {
            midi_prefs_set(&st->ed);
            midi_prefs_save(FALSE);
            midip_close(w);
        } else if (gid == 22) {
            midip_close(w);
        }
    }
}

void wb_app_prefs_midi(void) {
    midip_st_t *st = (midip_st_t *)wb_zalloc(sizeof(midip_st_t));
    if (!st) return;
    midi_prefs_get(&st->ed);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);

    struct NewGadget nt = { 18, 92, 20, 16, (STRPTR)"Enable Hardware MIDI THRU (IN -> OUT)", NULL, 1, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tt[] = { { GTCB_Checked, st->ed.thru_enable ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_thru = CreateGadgetA(CHECKBOX_KIND, g, &nt, tt);

    struct NewGadget nl = { 18, 118, 20, 16, (STRPTR)"Enable Soft Loopback (OUT -> IN)", NULL, 2, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem tl[] = { { GTCB_Checked, st->ed.loopback_enable ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_loop = CreateGadgetA(CHECKBOX_KIND, g, &nl, tl);

    struct NewGadget ns = { 18, 144, 20, 16, (STRPTR)"Forward SysEx on THRU", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem ts[] = { { GTCB_Checked, st->ed.sysex_thru ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_sxthru = CreateGadgetA(CHECKBOX_KIND, g, &ns, ts);

    struct NewGadget ni = { 106, 174, 64, 20, (STRPTR)"In Cable", NULL, 4, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem ti[] = { { GTIN_Number, st->ed.in_cable }, { GTIN_MaxChars, 2 }, { TAG_DONE, 0 } };
    g = st->g_in = CreateGadgetA(INTEGER_KIND, g, &ni, ti);

    struct NewGadget no = { 286, 174, 64, 20, (STRPTR)"Out Cable", NULL, 5, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem to[] = { { GTIN_Number, st->ed.out_cable }, { GTIN_MaxChars, 2 }, { TAG_DONE, 0 } };
    g = st->g_out = CreateGadgetA(INTEGER_KIND, g, &no, to);

    struct NewGadget bn = { 18, 210, 110, 22, (STRPTR)"Test Note", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bn, NULL);
    struct NewGadget bx = { 138, 210, 110, 22, (STRPTR)"Test SysEx", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bx, NULL);

    struct NewGadget bs = { 18, 244, 90, 22, (STRPTR)"Save", NULL, 20, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bs, NULL);
    struct NewGadget bu = { 174, 244, 90, 22, (STRPTR)"Use", NULL, 21, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bu, NULL);
    struct NewGadget bc = { 330, 244, 90, 22, (STRPTR)"Cancel", NULL, 22, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bc, NULL);

    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 110 }, { WA_Width, 458 }, { WA_Height, 328 },
        { WA_Title, (IPTR)"MIDI Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = midip_draw; w->OnEvent = midip_ev; w->OnClose = midip_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Scanner Preferences (Canon / HP / Epson USB+WiFi) ==================== */
#include "libraries/printer_vendors.h"
#include "libraries/scanner_vendors.h"

static const char *const g_scan_drv_lbls[] = {
    "Epson ESC/I (USB)", "Epson eSCL AirScan",
    "HP SCL (USB)", "HP eSCL AirScan",
    "Canon PIXMA (USB)", "Canon eSCL AirScan", NULL
};
static const char *const g_scan_tr_lbls[] = {
    "USB", "WiFi-eSCL", "WiFi-BJNP", "Virtual", NULL
};
static const char *const g_scan_mode_lbls[] = {
    "Colour", "Gray8", "B&W 1-bit", NULL
};
static const char *const g_scan_dpi_lbls[] = {
    "75", "150", "300", "600", NULL
};
static const char *const g_scan_fmt_lbls[] = {
    "PNG", "JPEG", "BMP", "ILBM", "GIF", "WebP", "TGA", "PNM", "QOI", "ICO", NULL
};
static const char *const g_scan_prn_lbls[] = {
    "PDF File", "Epson ESC/P2", "Epson ESC/P-R", "Epson PWG",
    "HP PCL3", "HP PCL5", "HP PWG", "Canon BJC", "Canon BJNP", "Canon PWG", NULL
};
static const char *const g_scan_prntr_lbls[] = {
    "File/PDF", "USB", "WiFi-IPP", "WiFi-RAW9100", "WiFi-BJNP", NULL
};
static const uint16_t g_scan_dpi_vals[4] = { 75U, 150U, 300U, 600U };

typedef struct scanp_st {
    struct Gadget *glist;
    struct Gadget *g_drv, *g_tr, *g_host, *g_port, *g_mode, *g_dpi, *g_fmt;
    struct Gadget *g_pdrv, *g_ptr, *g_phost, *g_pport, *g_prev;
    scan_prefs_t ed;
    char status[96];
} scanp_st_t;

static int scanp_dpi_idx(uint16_t dpi) {
    for (int i = 0; i < 4; i++) if (g_scan_dpi_vals[i] == dpi) return i;
    return 1;
}

static void scanp_sync(scanp_st_t *st) {
    if (!st) return;
    if (st->g_drv)  st->ed.driver_id = (uint8_t)(gt_get_val(st->g_drv) % (SCAN_DRV_MAX + 1U));
    if (st->g_tr)   st->ed.transport = (uint8_t)(gt_get_val(st->g_tr) % (SCAN_TRANS_MAX + 1U));
    if (st->g_host && st->g_host->SpecialInfo) {
        wb_strncpy(st->ed.net_host, ((struct StringInfo *)st->g_host->SpecialInfo)->Buffer, sizeof(st->ed.net_host) - 1);
        st->ed.net_host[sizeof(st->ed.net_host) - 1] = '\0';
    }
    if (st->g_port && st->g_port->SpecialInfo) {
        int pt = wb_atoi(((struct StringInfo *)st->g_port->SpecialInfo)->Buffer);
        if (pt > 0 && pt < 65536) st->ed.net_port = (uint16_t)pt;
    }
    if (st->g_mode) st->ed.color_mode = (uint8_t)(gt_get_val(st->g_mode) % 3U);
    if (st->g_dpi)  st->ed.dpi = g_scan_dpi_vals[gt_get_val(st->g_dpi) & 3U];
    if (st->g_fmt)  st->ed.out_format = (uint8_t)(gt_get_val(st->g_fmt) % DT_PIC_FMT_COUNT);
    if (st->g_pdrv) st->ed.copy_printer_drv = (uint8_t)(gt_get_val(st->g_pdrv) % (PRN_DRV_MAX + 1U));
    if (st->g_ptr)  st->ed.copy_printer_trans = (uint8_t)(gt_get_val(st->g_ptr) % (PRN_TRANS_MAX + 1U));
    if (st->g_phost && st->g_phost->SpecialInfo) {
        wb_strncpy(st->ed.copy_printer_host, ((struct StringInfo *)st->g_phost->SpecialInfo)->Buffer, sizeof(st->ed.copy_printer_host) - 1);
        st->ed.copy_printer_host[sizeof(st->ed.copy_printer_host) - 1] = '\0';
    }
    if (st->g_pport && st->g_pport->SpecialInfo) {
        int pt = wb_atoi(((struct StringInfo *)st->g_pport->SpecialInfo)->Buffer);
        if (pt > 0 && pt < 65536) st->ed.copy_printer_port = (uint16_t)pt;
    }
    if (st->g_prev) st->ed.preview_before_copy = gt_get_val(st->g_prev) ? 1U : 0U;
}

static void scanp_draw(struct Window *w, struct RastPort *rp) {
    scanp_st_t *st = (scanp_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    gfx_draw_bevel(rp, 8, 8, iw - 16, 52, TRUE, 0xFFFFFFFFU, 0xFF555555U);
    gfx_draw_text_argb(rp, 14, 22, "Canon / HP / Epson Scanners (scanner.device v40.1)", -1, 0xFF003366U, 0, FALSE);
    if (!st) return;
    char l1[96], l2[96];
    wb_snprintf(l1, sizeof(l1), "Active: %.22s | %s | %.18s:%u",
                scan_driver_name(st->ed.driver_id), scan_transport_name(st->ed.transport),
                st->ed.net_host[0] ? st->ed.net_host : "local", (unsigned)st->ed.net_port);
    wb_snprintf(l2, sizeof(l2), "Mode: %s | %u DPI | Out: %s | Copy: %.16s",
                scan_mode_name(st->ed.color_mode), (unsigned)st->ed.dpi,
                dt_pic_fmt_name(st->ed.out_format), prn_vendor_driver_name(st->ed.copy_printer_drv));
    gfx_draw_text_argb(rp, 14, 38, l1, -1, 0xFF111111U, 0, FALSE);
    gfx_draw_text_argb(rp, 14, 53, l2, -1, 0xFF004422U, 0, FALSE);
    gfx_fill_rect_argb(rp, 8, ih - 24, iw - 16, 18, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 14, ih - 11, st->status[0] ? st->status : "Ready.", -1, 0xFFFFFFFFU, 0, FALSE);
}

static void scanp_close(struct Window *w) {
    scanp_st_t *st = (scanp_st_t *)w->UserData;
    w->UserData = NULL;
    CloseWindow(w);
    if (st) { if (st->glist) FreeGadgets(st->glist); wb_free(st); }
}

static void scanp_ev(struct Window *w, struct IntuiMessage *m) {
    scanp_st_t *st = (scanp_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { scanp_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        scanp_sync(st);
        if (gid >= 1 && gid <= 12) {
            intuition_redraw_window(w);
        } else if (gid == 20) {
            scan_discovered_t devs[4];
            char probe[80];
            wb_snprintf(probe, sizeof(probe), "%s:%u", st->ed.net_host, (unsigned)st->ed.net_port);
            int n = scan_discover_all(st->ed.net_host[0] ? probe : NULL, st->ed.net_port, devs, 4);
            if (n > 0) {
                wb_snprintf(st->status, sizeof(st->status), "Found %d: %s %s (%s)",
                            n, devs[0].mfg, devs[0].model, devs[0].proto);
            } else {
                wb_strcpy(st->status, "No scanners responded.");
            }
            intuition_redraw_window(w);
        } else if (gid == 21) {
            scan_prefs_set(&st->ed);
            wb_app_scanner();
        } else if (gid == 30) {
            scan_prefs_set(&st->ed);
            (void)scan_prefs_save(TRUE);
            scanp_close(w);
        } else if (gid == 31) {
            scan_prefs_set(&st->ed);
            (void)scan_prefs_save(FALSE);
            scanp_close(w);
        } else if (gid == 32) {
            scanp_close(w);
        }
    }
}

void wb_app_prefs_scanner(void) {
    scanp_st_t *st = (scanp_st_t *)wb_zalloc(sizeof(scanp_st_t));
    if (!st) return;
    scan_prefs_get(&st->ed);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);

    struct NewGadget n1 = { 84, 90, 198, 20, (STRPTR)"Driver:", NULL, 1, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (IPTR)g_scan_drv_lbls }, { GTCY_Active, (IPTR)st->ed.driver_id }, { TAG_DONE, 0 } };
    g = st->g_drv = CreateGadgetA(CYCLE_KIND, g, &n1, t1);

    struct NewGadget n2 = { 346, 90, 152, 20, (STRPTR)"Trans:", NULL, 2, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (IPTR)g_scan_tr_lbls }, { GTCY_Active, (IPTR)st->ed.transport }, { TAG_DONE, 0 } };
    g = st->g_tr = CreateGadgetA(CYCLE_KIND, g, &n2, t2);

    struct NewGadget n3 = { 84, 118, 198, 20, (STRPTR)"Host:", NULL, 3, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t3[] = { { GTST_String, (IPTR)st->ed.net_host }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    g = st->g_host = CreateGadgetA(STRING_KIND, g, &n3, t3);

    struct NewGadget n4 = { 346, 118, 86, 20, (STRPTR)"Port:", NULL, 4, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t4[] = { { GTIN_Number, (IPTR)st->ed.net_port }, { GTIN_MaxChars, 6 }, { TAG_DONE, 0 } };
    g = st->g_port = CreateGadgetA(INTEGER_KIND, g, &n4, t4);

    struct NewGadget n5 = { 84, 146, 116, 20, (STRPTR)"Mode:", NULL, 5, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t5[] = { { GTCY_Labels, (IPTR)g_scan_mode_lbls }, { GTCY_Active, (IPTR)st->ed.color_mode }, { TAG_DONE, 0 } };
    g = st->g_mode = CreateGadgetA(CYCLE_KIND, g, &n5, t5);

    struct NewGadget n6 = { 250, 146, 78, 20, (STRPTR)"DPI:", NULL, 6, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (IPTR)g_scan_dpi_lbls }, { GTCY_Active, (IPTR)scanp_dpi_idx(st->ed.dpi) }, { TAG_DONE, 0 } };
    g = st->g_dpi = CreateGadgetA(CYCLE_KIND, g, &n6, t6);

    struct NewGadget n7 = { 398, 146, 100, 20, (STRPTR)"Format:", NULL, 7, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t7[] = { { GTCY_Labels, (IPTR)g_scan_fmt_lbls }, { GTCY_Active, (IPTR)st->ed.out_format }, { TAG_DONE, 0 } };
    g = st->g_fmt = CreateGadgetA(CYCLE_KIND, g, &n7, t7);

    struct NewGadget n8 = { 84, 174, 198, 20, (STRPTR)"CopyPrn:", NULL, 8, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t8[] = { { GTCY_Labels, (IPTR)g_scan_prn_lbls }, { GTCY_Active, (IPTR)st->ed.copy_printer_drv }, { TAG_DONE, 0 } };
    g = st->g_pdrv = CreateGadgetA(CYCLE_KIND, g, &n8, t8);

    struct NewGadget n9 = { 346, 174, 152, 20, (STRPTR)"PrnTr:", NULL, 9, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t9[] = { { GTCY_Labels, (IPTR)g_scan_prntr_lbls }, { GTCY_Active, (IPTR)st->ed.copy_printer_trans }, { TAG_DONE, 0 } };
    g = st->g_ptr = CreateGadgetA(CYCLE_KIND, g, &n9, t9);

    struct NewGadget n10 = { 84, 202, 198, 20, (STRPTR)"PrnHost:", NULL, 10, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t10[] = { { GTST_String, (IPTR)st->ed.copy_printer_host }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    g = st->g_phost = CreateGadgetA(STRING_KIND, g, &n10, t10);

    struct NewGadget n11 = { 346, 202, 86, 20, (STRPTR)"PrnPt:", NULL, 11, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t11[] = { { GTIN_Number, (IPTR)st->ed.copy_printer_port }, { GTIN_MaxChars, 6 }, { TAG_DONE, 0 } };
    g = st->g_pport = CreateGadgetA(INTEGER_KIND, g, &n11, t11);

    struct NewGadget n12 = { 18, 232, 20, 16, (STRPTR)"Preview Print Requester before Copy", NULL, 12, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t12[] = { { GTCB_Checked, st->ed.preview_before_copy ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_prev = CreateGadgetA(CHECKBOX_KIND, g, &n12, t12);

    struct NewGadget bdisc = { 18, 260, 112, 22, (STRPTR)"Discover", NULL, 20, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bdisc, NULL);
    struct NewGadget bopen = { 140, 260, 128, 22, (STRPTR)"Open Scanner", NULL, 21, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bopen, NULL);

    struct NewGadget bsave = { 18, 294, 92, 22, (STRPTR)"Save", NULL, 30, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bsave, NULL);
    struct NewGadget buse  = { 212, 294, 92, 22, (STRPTR)"Use", NULL, 31, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &buse, NULL);
    struct NewGadget bcan  = { 406, 294, 92, 22, (STRPTR)"Cancel", NULL, 32, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bcan, NULL);

    st->glist = glist;
    wb_strcpy(st->status, "ScannerPrefs ready (USB / WiFi-eSCL / WiFi-BJNP).");
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 72 }, { WA_Width, 530 }, { WA_Height, 392 },
        { WA_Title, (IPTR)"Scanner Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = scanp_draw; w->OnEvent = scanp_ev; w->OnClose = scanp_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Downloads Folder Preferences & Relocation ==================== */
wb_downloads_prefs_t g_downloads_prefs = {
    "SYS:Downloads", TRUE, TRUE, FALSE
};
static BOOL g_dl_prefs_loaded = FALSE;

static void dl_normalize_path(const char *in, char *out, size_t cap) {
    if (!out || cap < 4) return;
    if (!in || !in[0]) { wb_strncpy(out, "SYS:Downloads", cap - 1); out[cap - 1] = 0; return; }
    while (*in == ' ' || *in == '\t') in++;
    size_t n = 0;
    while (in[n] && n + 1 < cap) { out[n] = in[n]; n++; }
    out[n] = 0;
    while (n > 1 && (out[n - 1] == ' ' || out[n - 1] == '\t' || out[n - 1] == '/')) {
        if (out[n - 1] == '/' && n == 1) break;
        out[--n] = 0;
    }
    if (!out[0]) { wb_strncpy(out, "SYS:Downloads", cap - 1); out[cap - 1] = 0; }
}

void wb_downloads_prefs_load(void) {
    g_dl_prefs_loaded = TRUE;
    wb_downloads_prefs_t tmp;
    wb_memset(&tmp, 0, sizeof(tmp));
    BOOL ok = load_pref_iff("downloads.prefs", MAKE_ID('D','N','L','D'),
                            &tmp, (ULONG)sizeof(tmp), (ULONG)sizeof(tmp));
    if (ok && tmp.dir_amiga[0]) {
        dl_normalize_path(tmp.dir_amiga, g_downloads_prefs.dir_amiga, sizeof(g_downloads_prefs.dir_amiga));
        g_downloads_prefs.move_existing    = tmp.move_existing ? TRUE : FALSE;
        g_downloads_prefs.auto_create      = tmp.auto_create ? TRUE : FALSE;
        g_downloads_prefs.open_on_complete = tmp.open_on_complete ? TRUE : FALSE;
    } else {
        wb_strcpy(g_downloads_prefs.dir_amiga, "SYS:Downloads");
        g_downloads_prefs.move_existing = TRUE;
        g_downloads_prefs.auto_create = TRUE;
        g_downloads_prefs.open_on_complete = FALSE;
    }
}

int wb_downloads_prefs_save(BOOL permanent) {
    save_pref_iff("ENV:Sys/downloads.prefs", MAKE_ID('D','N','L','D'),
                  &g_downloads_prefs, (ULONG)sizeof(g_downloads_prefs));
    if (permanent) {
        save_pref_iff("ENVARC:Sys/downloads.prefs", MAKE_ID('D','N','L','D'),
                      &g_downloads_prefs, (ULONG)sizeof(g_downloads_prefs));
    }
    return 0;
}

const char *wb_downloads_get_dir(void) {
    if (!g_dl_prefs_loaded) wb_downloads_prefs_load();
    return g_downloads_prefs.dir_amiga[0] ? g_downloads_prefs.dir_amiga : "SYS:Downloads";
}

void wb_downloads_get_posix_dir(char *out, size_t cap) {
    if (!out || cap == 0) return;
    const char *ap = wb_downloads_get_dir();
#ifdef PFS3_FREESTANDING
    /* Map Amiga assigns (SYS:, RAM:, DH0:) cleanly to POSIX VFS paths */
    if (wb_strnicmp(ap, "SYS:", 4) == 0) {
        wb_snprintf(out, cap, "/sys%s%s", (ap[4] && ap[4] != '/') ? "/" : "", ap + 4);
    } else if (wb_strnicmp(ap, "RAM:", 4) == 0) {
        wb_snprintf(out, cap, "/tmp%s%s", (ap[4] && ap[4] != '/') ? "/" : "", ap + 4);
    } else if (wb_strnicmp(ap, "DH0:", 4) == 0) {
        wb_snprintf(out, cap, "/sys%s%s", (ap[4] && ap[4] != '/') ? "/" : "", ap + 4);
    } else if (wb_strnicmp(ap, "DH1:", 4) == 0) {
        wb_snprintf(out, cap, "/mnt/dh1%s%s", (ap[4] && ap[4] != '/') ? "/" : "", ap + 4);
    } else {
        wb_strncpy(out, ap, cap - 1);
        out[cap - 1] = 0;
    }
#else
    wb_strncpy(out, ap, cap - 1);
    out[cap - 1] = 0;
#endif
}

static int dl_ensure_dir(const char *path) {
#ifdef PFS3_FREESTANDING
    fs_stat_t st;
    if (vfs_stat(path, &st) == 0 && (st.mode & FS_MODE_IFMT) == FS_MODE_IFDIR) return 0;
    return vfs_mkdir(path);
#else
    (void)path;
    return 0;
#endif
}

static int dl_move_files(const char *old_dir, const char *new_dir) {
#ifdef PFS3_FREESTANDING
    if (wb_stricmp(old_dir, new_dir) == 0) return 0;
    fs_dirent_t *ents = (fs_dirent_t *)wb_zalloc(sizeof(fs_dirent_t) * 64U);
    if (!ents) return 0;
    int n = vfs_readdir(old_dir, ents, 64);
    int moved = 0;
    for (int i = 0; i < n; i++) {
        if (ents[i].is_dir) continue;
        if (ents[i].name[0] == '.' || wb_stricmp(ents[i].name, "README.txt") == 0) continue;
        char sf[256], df[256];
        wb_snprintf(sf, sizeof(sf), "%s/%s", old_dir, ents[i].name);
        wb_snprintf(df, sizeof(df), "%s/%s", new_dir, ents[i].name);
        UBYTE *buf = NULL; ULONG blen = 0;
        if (wb_file_read_all(sf, &buf, &blen) == 0 && buf) {
            if (vfs_write_all(df, buf, blen) == 0) {
                (void)vfs_unlink(sf);
                moved++;
            }
            wb_free(buf);
        }
    }
    wb_free(ents);
    return moved;
#else
    (void)old_dir; (void)new_dir;
    return 0;
#endif
}

int wb_downloads_relocate(const char *new_path, BOOL move_existing) {
    wb_downloads_prefs_load();
    char norm[160], oldp[160];
    wb_strncpy(oldp, g_downloads_prefs.dir_amiga, sizeof(oldp) - 1);
    oldp[sizeof(oldp) - 1] = 0;
    dl_normalize_path(new_path, norm, sizeof(norm));
    if (g_downloads_prefs.auto_create) (void)dl_ensure_dir(norm);
    if (move_existing && wb_stricmp(oldp, norm) != 0) {
        (void)dl_move_files(oldp, norm);
    }
    wb_strncpy(g_downloads_prefs.dir_amiga, norm, sizeof(g_downloads_prefs.dir_amiga) - 1);
    g_downloads_prefs.dir_amiga[sizeof(g_downloads_prefs.dir_amiga) - 1] = 0;
    (void)wb_downloads_prefs_save(TRUE);
    if (wb_desktop_is_running()) {
        wb_desktop_refresh_volumes();
        char msg[192];
        wb_snprintf(msg, sizeof(msg), "Downloads folder set to %s", norm);
        wb_desktop_set_status(msg);
    }
    return 0;
}

typedef struct dlp_st {
    char dir_buf[160];
    BOOL move_ex;
    BOOL auto_cr;
    BOOL open_oc;
    char status[128];
    struct Gadget *glist, *g_dir, *g_move, *g_auto, *g_open;
} dlp_st_t;

static void dlp_sync(dlp_st_t *st) {
    if (st->g_dir && st->g_dir->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)st->g_dir->SpecialInfo;
        if (si->Buffer) dl_normalize_path((const char *)si->Buffer, st->dir_buf, sizeof(st->dir_buf));
    }
    if (st->g_move) st->move_ex = gt_get_val(st->g_move) ? TRUE : FALSE;
    if (st->g_auto) st->auto_cr = gt_get_val(st->g_auto) ? TRUE : FALSE;
    if (st->g_open) st->open_oc = gt_get_val(st->g_open) ? TRUE : FALSE;
}

static void dlp_draw(struct Window *w, struct RastPort *rp) {
    dlp_st_t *st = (dlp_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    gfx_draw_bevel(rp, 8, 8, iw - 16, 42, TRUE, 0xFFFFFFFFU, 0xFF555555U);
    gfx_draw_text_argb(rp, 14, 22, "Desktop Downloads Folder Preferences", -1, 0xFF003366U, 0, FALSE);
    if (!st) return;
    char l1[160];
    wb_snprintf(l1, sizeof(l1), "Active: %s", wb_downloads_get_dir());
    gfx_draw_text_argb(rp, 14, 39, l1, -1, 0xFF004422U, 0, FALSE);
    gfx_fill_rect_argb(rp, 8, ih - 24, iw - 16, 18, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 14, ih - 11, st->status[0] ? st->status : "Ready.", -1, 0xFFFFFFFFU, 0, FALSE);
}

static void dlp_close(struct Window *w) {
    dlp_st_t *st = (dlp_st_t *)w->UserData;
    w->UserData = NULL;
    CloseWindow(w);
    if (st) { if (st->glist) FreeGadgets(st->glist); wb_free(st); }
}

static void dlp_ev(struct Window *w, struct IntuiMessage *m) {
    dlp_st_t *st = (dlp_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { dlp_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        dlp_sync(st);
        if (gid == 2) {
            struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, NULL);
            if (fr) {
                struct TagItem ft[] = {
                    { ASLFR_TitleText, (IPTR)"Choose Downloads Folder" },
                    { ASLFR_InitialDrawer, (IPTR)st->dir_buf },
                    { TAG_DONE, 0 }
                };
                if (AslRequest(fr, ft) && fr->fr_Drawer[0]) {
                    dl_normalize_path(fr->fr_Drawer, st->dir_buf, sizeof(st->dir_buf));
                    if (st->g_dir && st->g_dir->SpecialInfo) {
                        struct StringInfo *si = (struct StringInfo *)st->g_dir->SpecialInfo;
                        if (si->Buffer) wb_strncpy((char *)si->Buffer, st->dir_buf, 159);
                    }
                    wb_snprintf(st->status, sizeof(st->status), "Selected: %s", st->dir_buf);
                }
                FreeAslRequest(fr);
                intuition_redraw_window(w);
            }
        } else if (gid == 10) {
            wb_desktop_open_drawer(wb_downloads_get_dir());
        } else if (gid == 11) {
            wb_strcpy(st->dir_buf, "SYS:Downloads");
            if (st->g_dir && st->g_dir->SpecialInfo) {
                struct StringInfo *si = (struct StringInfo *)st->g_dir->SpecialInfo;
                if (si->Buffer) wb_strcpy((char *)si->Buffer, "SYS:Downloads");
            }
            wb_strcpy(st->status, "Reset path to default SYS:Downloads.");
            intuition_redraw_window(w);
        } else if (gid == 20 || gid == 21) {
            g_downloads_prefs.move_existing    = st->move_ex;
            g_downloads_prefs.auto_create      = st->auto_cr;
            g_downloads_prefs.open_on_complete = st->open_oc;
            (void)wb_downloads_relocate(st->dir_buf, st->move_ex);
            if (gid == 21) (void)wb_downloads_prefs_save(FALSE);
            dlp_close(w);
        } else if (gid == 22) {
            dlp_close(w);
        }
    }
}

void wb_app_prefs_downloads(void) {
    wb_downloads_prefs_load();
    dlp_st_t *st = (dlp_st_t *)wb_zalloc(sizeof(dlp_st_t));
    if (!st) return;
    wb_strncpy(st->dir_buf, g_downloads_prefs.dir_amiga, sizeof(st->dir_buf) - 1);
    st->move_ex = g_downloads_prefs.move_existing;
    st->auto_cr = g_downloads_prefs.auto_create;
    st->open_oc = g_downloads_prefs.open_on_complete;
    wb_strcpy(st->status, "Relocate desktop Downloads folder and persist in ENVARC:Sys.");

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 132, 68, 286, 20, (STRPTR)"Download Dir:", NULL, 1, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)st->dir_buf }, { GTST_MaxChars, 159 }, { TAG_DONE, 0 } };
    g = st->g_dir = CreateGadgetA(STRING_KIND, g, &n1, t1);

    struct NewGadget n2 = { 424, 68, 72, 20, (STRPTR)"Browse...", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);

    struct NewGadget n3 = { 20, 98, 20, 16, (STRPTR)"Move existing files on relocate", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->move_ex ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_move = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);

    struct NewGadget n4 = { 20, 120, 20, 16, (STRPTR)"Auto-create folder if missing", NULL, 4, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, st->auto_cr ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_auto = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);

    struct NewGadget n5 = { 20, 142, 20, 16, (STRPTR)"Open Downloads folder on complete", NULL, 5, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t5[] = { { GTCB_Checked, st->open_oc ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_open = CreateGadgetA(CHECKBOX_KIND, g, &n5, t5);

    struct NewGadget bo = { 18, 172, 118, 22, (STRPTR)"Open Folder", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bo, NULL);
    struct NewGadget br = { 146, 172, 122, 22, (STRPTR)"Reset Default", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &br, NULL);

    struct NewGadget bs = { 18, 206, 92, 22, (STRPTR)"Save", NULL, 20, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bs, NULL);
    struct NewGadget bu = { 208, 206, 92, 22, (STRPTR)"Use", NULL, 21, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bu, NULL);
    struct NewGadget bc = { 404, 206, 92, 22, (STRPTR)"Cancel", NULL, 22, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bc, NULL);

    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 200 }, { WA_Top, 110 }, { WA_Width, 526 }, { WA_Height, 282 },
        { WA_Title, (IPTR)"Downloads Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = dlp_draw; w->OnEvent = dlp_ev; w->OnClose = dlp_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

void wb_app_amigaweb(const char *url) {
#ifdef PFS3_FREESTANDING
    char args[280];
    if (url && url[0]) wb_snprintf(args, sizeof(args), "--url \"%s\"", url);
    else args[0] = '\0';
    wb_desktop_spawn_app("/usr/bin/amigaweb", args);
#else
    (void)url;
#endif
}

#ifdef PFS3_FREESTANDING
static void dl_tok(const char **pp, char *out, size_t cap) {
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
    out[i] = 0;
    *pp = p;
}

int cmd_downloadsprefs(const char *args) {
    wb_downloads_prefs_load();
    const char *p = args ? args : "";
    char op[32], arg1[160], arg2[32];
    dl_tok(&p, op, sizeof(op));
    if (!op[0]) {
        if (wb_desktop_is_running()) { wb_app_prefs_downloads(); return 0; }
        wb_strcpy(op, "SHOW");
    }
    if (wb_stricmp(op, "SHOW") == 0) {
        char px[192];
        wb_downloads_get_posix_dir(px, sizeof(px));
        kcon_printf("Downloads Folder: %s (POSIX: %s)\n", wb_downloads_get_dir(), px);
        kcon_printf("  MoveExisting=%s AutoCreate=%s OpenOnComplete=%s\n",
                    g_downloads_prefs.move_existing ? "ON" : "OFF",
                    g_downloads_prefs.auto_create ? "ON" : "OFF",
                    g_downloads_prefs.open_on_complete ? "ON" : "OFF");
        return 0;
    }
    if (wb_stricmp(op, "RESET") == 0) {
        (void)wb_downloads_relocate("SYS:Downloads", TRUE);
        kcon_puts("DownloadsPrefs: reset to SYS:Downloads\n");
        return 0;
    }
    if (wb_stricmp(op, "SET") == 0) {
        dl_tok(&p, arg1, sizeof(arg1));
        dl_tok(&p, arg2, sizeof(arg2));
        if (!arg1[0]) { kcon_puts("Usage: DownloadsPrefs SET <dir> [MOVE]\n"); return 10; }
        BOOL mv = (wb_stricmp(arg2, "MOVE") == 0);
        (void)wb_downloads_relocate(arg1, mv);
        kcon_printf("DownloadsPrefs: active folder set to %s (move=%s)\n",
                    wb_downloads_get_dir(), mv ? "ON" : "OFF");
        return 0;
    }
    kcon_puts("Usage: DownloadsPrefs [SHOW | SET <dir> [MOVE] | RESET]\n");
    return 10;
}

int cmd_downloads(const char *args) {
    (void)args;
    const char *d = wb_downloads_get_dir();
    if (wb_desktop_is_running()) {
        wb_desktop_open_drawer(d);
        kcon_printf("Downloads: opened %s\n", d);
    } else {
        kcon_printf("Downloads: %s\n", d);
    }
    return 0;
}

int cmd_amigaweb(const char *args) {
    return exec_any_binary("/usr/bin/amigaweb", (args && args[0]) ? args : "");
}
#endif

/* ==================== Memory Preferences (MemPrefs: High-Mem & RAD:) ==================== */
#ifdef PFS3_FREESTANDING
#include "k68_hmem.h"
#endif

static const uint32_t g_mp_fast_opts[] = { 0, 64, 128, 256, 512 };
static const uint32_t g_mp_rad_opts[]  = { 0, 64, 256, 512, 1024, 2048, 3072 };
static const char *const g_mp_fs_opts[] = { "PFS3", "FFS", "FAT32" };

typedef struct memp_st {
    struct Gadget *glist;
    int  fast_idx;
    int  rad_idx;
    int  fs_idx;
    char label[32];
    char status[128];
} memp_st_t;

static int mp_pick_fast_idx(uint32_t mib) {
    for (int i = 0; i < 5; i++) if (g_mp_fast_opts[i] == mib) return i;
    return 0;
}

static int mp_pick_rad_idx(uint32_t mib) {
    for (int i = 0; i < 7; i++) if (g_mp_rad_opts[i] == mib) return i;
    return 0;
}

static int mp_pick_fs_idx(const char *fs) {
    for (int i = 0; i < 3; i++) if (fs && wb_stricmp(g_mp_fs_opts[i], fs) == 0) return i;
    return 0;
}

static void memp_draw(struct Window *w, struct RastPort *rp) {
    memp_st_t *st = (memp_st_t *)w->UserData;
    if (!st) return;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    ULONG bg = gfx_pen_to_argb(rp, 0), fg = intuition_theme_text_argb(rp), hi = intuition_theme_accent_argb(rp), sh = 0xFFFFFFFFU, dk = 0xFF444444U;
    gfx_fill_rect_argb(rp, 8, 8, iw - 16, 66, 0xFFB8C0C8U);
    gfx_draw_line_argb(rp, 8, 8, iw - 9, 8, sh);
    gfx_draw_line_argb(rp, 8, 73, iw - 9, 73, dk);
    char l1[96], l2[96], l3[96];
#ifdef PFS3_FREESTANDING
    k68_hmem_info_t inf;
    k68_hmem_get_info(&inf);
    if (inf.present) {
        wb_snprintf(l1, sizeof(l1), "PC Pool: %lu MiB total / %lu MiB free",
                    (unsigned long)(inf.total_bytes >> 20), (unsigned long)(inf.free_bytes >> 20));
        wb_snprintf(l2, sizeof(l2), "Banks: %lu x 2032 MiB @ $%08lX (active=%lu)",
                    (unsigned long)inf.bank_count, (unsigned long)inf.win_base, (unsigned long)inf.bank_sel);
        wb_snprintf(l3, sizeof(l3), "Exec Fast RAM: %lu MiB | RAD drives: %lu | Extents: %lu",
                    (unsigned long)(inf.fast_bytes >> 20), (unsigned long)inf.rad_count, (unsigned long)inf.handles);
    } else {
        wb_strcpy(l1, "PC Pool: PV_HMEM not detected");
        l2[0] = '\0'; l3[0] = '\0';
    }
#else
    wb_strcpy(l1, "PC Pool: host preview mode");
    wb_strcpy(l2, "Banks: 4 x 2032 MiB @ $80000000");
    wb_strcpy(l3, "Exec Fast RAM: 0 MiB | RAD drives: 0");
#endif
    gfx_draw_text_argb(rp, 16, 24, l1, (int)wb_strlen(l1), hi, bg, FALSE);
    gfx_draw_text_argb(rp, 16, 42, l2, (int)wb_strlen(l2), fg, bg, FALSE);
    gfx_draw_text_argb(rp, 16, 60, l3, (int)wb_strlen(l3), fg, bg, FALSE);

    char b1[64], b2[64], b3[64];
    wb_snprintf(b1, sizeof(b1), "Exec Fast RAM: %lu MiB", (unsigned long)g_mp_fast_opts[st->fast_idx]);
    wb_snprintf(b2, sizeof(b2), "Auto-RAD Size: %lu MiB (%s)",
                (unsigned long)g_mp_rad_opts[st->rad_idx], g_mp_fs_opts[st->fs_idx]);
    wb_snprintf(b3, sizeof(b3), "RAD Label: %s", st->label);
    gfx_draw_text_argb(rp, 16, 99, b1, (int)wb_strlen(b1), fg, bg, FALSE);
    gfx_draw_text_argb(rp, 16, 127, b2, (int)wb_strlen(b2), fg, bg, FALSE);
    gfx_draw_text_argb(rp, 16, 155, b3, (int)wb_strlen(b3), fg, bg, FALSE);
    gfx_fill_rect_argb(rp, 8, ih - 24, iw - 16, 20, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 14, ih - 10, st->status, (int)wb_strlen(st->status), 0xFFFFFFFFU, 0, FALSE);
}

static void memp_close(struct Window *w) {
    memp_st_t *st = (memp_st_t *)w->UserData;
    CloseWindow(w);
    if (st) { if (st->glist) FreeGadgets(st->glist); wb_free(st); }
}

static void memp_ev(struct Window *w, struct IntuiMessage *m) {
    memp_st_t *st = (memp_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { memp_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        if (gid == 1) { st->fast_idx = (st->fast_idx + 1) % 5; }
        else if (gid == 2) { st->rad_idx = (st->rad_idx + 1) % 7; }
        else if (gid == 3) { st->fs_idx = (st->fs_idx + 1) % 3; }
#ifdef PFS3_FREESTANDING
        else if (gid == 10) { /* Apply Fast RAM */
            uint32_t target = g_mp_fast_opts[st->fast_idx];
            if (k68_hmem_fastram_mib() && target != k68_hmem_fastram_mib()) (void)k68_hmem_fastram_detach();
            int rc = (target == 0) ? k68_hmem_fastram_detach() : k68_hmem_fastram_attach(target);
            wb_snprintf(st->status, sizeof(st->status), "Fast RAM -> %lu MiB: %s",
                        (unsigned long)target, k68_hmem_strerror(rc));
        } else if (gid == 11) { /* Create RAD now */
            uint32_t mib = g_mp_rad_opts[st->rad_idx];
            if (mib == 0) wb_strcpy(st->status, "Select a non-zero RAD size first.");
            else {
                char dev[16];
                int rc = hmem_rad_create(mib, g_mp_fs_opts[st->fs_idx], st->label, dev, sizeof(dev));
                if (rc == 0) wb_snprintf(st->status, sizeof(st->status), "Mounted %s: (%lu MiB %s)", dev, (unsigned long)mib, g_mp_fs_opts[st->fs_idx]);
                else wb_snprintf(st->status, sizeof(st->status), "RAD failed: %s", k68_hmem_strerror(rc));
            }
        } else if (gid == 12) { /* Remove RAD */
            int rc = hmem_rad_remove("RAD");
            wb_strcpy(st->status, rc == 0 ? "Removed RAD: and freed PC pool memory." : "No RAD: mounted.");
        } else if (gid == 13) { /* Bank SelfTest */
            (void)k68_hmem_bank_selftest(4, st->status, sizeof(st->status));
        } else if (gid == 20) { /* Save */
            k68_hmem_prefs_t p;
            k68_hmem_prefs_defaults(&p);
            p.fastram_mib = g_mp_fast_opts[st->fast_idx];
            p.rad_mib = g_mp_rad_opts[st->rad_idx];
            wb_strncpy(p.rad_fs, g_mp_fs_opts[st->fs_idx], sizeof(p.rad_fs) - 1);
            wb_strncpy(p.rad_label, st->label, sizeof(p.rad_label) - 1);
            (void)k68_hmem_prefs_save(&p, NULL);
            memp_close(w);
            return;
        }
#endif
        else if (gid == 22) { memp_close(w); return; }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_memory(void) {
    memp_st_t *st = (memp_st_t *)wb_zalloc(sizeof(memp_st_t));
    if (!st) return;
    wb_strcpy(st->label, "BigRAM");
    wb_strcpy(st->status, "Extended PC Memory (>4 GiB) & RAD: manager ready.");
#ifdef PFS3_FREESTANDING
    k68_hmem_prefs_t p;
    (void)k68_hmem_prefs_load(&p, NULL);
    st->fast_idx = mp_pick_fast_idx(p.fastram_mib);
    st->rad_idx  = mp_pick_rad_idx(p.rad_mib);
    st->fs_idx   = mp_pick_fs_idx(p.rad_fs);
    if (p.rad_label[0]) wb_strncpy(st->label, p.rad_label, sizeof(st->label) - 1);
#endif
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1  = { 300, 102, 180, 22, (STRPTR)"Cycle FastRAM", NULL, 1, 0, NULL, NULL };
    struct NewGadget n2  = { 300, 130, 180, 22, (STRPTR)"Cycle RAD Size", NULL, 2, 0, NULL, NULL };
    struct NewGadget n3  = { 300, 158, 180, 22, (STRPTR)"Cycle RAD FS", NULL, 3, 0, NULL, NULL };
    struct NewGadget n10 = { 14,  192, 110, 24, (STRPTR)"Apply Fast", NULL, 10, 0, NULL, NULL };
    struct NewGadget n11 = { 130, 192, 110, 24, (STRPTR)"Create RAD", NULL, 11, 0, NULL, NULL };
    struct NewGadget n12 = { 246, 192, 110, 24, (STRPTR)"Remove RAD", NULL, 12, 0, NULL, NULL };
    struct NewGadget n13 = { 362, 192, 118, 24, (STRPTR)"Test Banks", NULL, 13, 0, NULL, NULL };
    struct NewGadget n20 = { 14,  228, 110, 24, (STRPTR)"Save", NULL, 20, 0, NULL, NULL };
    struct NewGadget n22 = { 370, 228, 110, 24, (STRPTR)"Close", NULL, 22, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n10, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n11, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n12, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n13, NULL);
    g = CreateGadgetA(BUTTON_KIND, g, &n20, NULL);
    CreateGadgetA(BUTTON_KIND, g, &n22, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 180 }, { WA_Top, 90 }, { WA_Width, 514 }, { WA_Height, 308 },
        { WA_Title, (IPTR)"Memory Preferences (High-Mem & RAD:)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = memp_draw; w->OnEvent = memp_ev; w->OnClose = memp_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

#ifdef PFS3_FREESTANDING
int cmd_memprefs(const char *args) {
    k68_hmem_prefs_t p;
    (void)k68_hmem_prefs_load(&p, NULL);
    const char *s = args ? args : "";
    char op[32], a1[32], a2[32], a3[32];
    dl_tok(&s, op, sizeof(op));
    if (!op[0]) {
        if (wb_desktop_is_running()) { wb_app_prefs_memory(); return 0; }
        wb_strcpy(op, "SHOW");
    }
    if (wb_stricmp(op, "SHOW") == 0) {
        kcon_printf("MemPrefs (ENVARC:Sys/highmem.prefs): FASTRAM=%lu MiB, RAD=%lu MiB (%s '%s')\n",
                    (unsigned long)p.fastram_mib, (unsigned long)p.rad_mib, p.rad_fs, p.rad_label);
        return 0;
    }
    if (wb_stricmp(op, "FASTRAM") == 0) {
        dl_tok(&s, a1, sizeof(a1));
        p.fastram_mib = (uint32_t)wb_atoi(a1);
        (void)k68_hmem_prefs_save(&p, NULL);
        kcon_printf("MemPrefs: FASTRAM_MIB=%lu saved\n", (unsigned long)p.fastram_mib);
        return 0;
    }
    if (wb_stricmp(op, "RAD") == 0) {
        dl_tok(&s, a1, sizeof(a1)); dl_tok(&s, a2, sizeof(a2)); dl_tok(&s, a3, sizeof(a3));
        p.rad_mib = (uint32_t)wb_atoi(a1);
        if (a2[0]) wb_strncpy(p.rad_fs, a2, sizeof(p.rad_fs) - 1);
        if (a3[0]) wb_strncpy(p.rad_label, a3, sizeof(p.rad_label) - 1);
        (void)k68_hmem_prefs_save(&p, NULL);
        kcon_printf("MemPrefs: RAD=%lu MiB %s '%s' saved\n", (unsigned long)p.rad_mib, p.rad_fs, p.rad_label);
        return 0;
    }
    if (wb_stricmp(op, "RESET") == 0) {
        k68_hmem_prefs_defaults(&p);
        (void)k68_hmem_prefs_save(&p, NULL);
        kcon_puts("MemPrefs: reset to defaults\n");
        return 0;
    }
    if (wb_stricmp(op, "SAVE") == 0) {
        (void)k68_hmem_prefs_save(&p, NULL);
        kcon_puts("MemPrefs: saved ENVARC:Sys/highmem.prefs\n");
        return 0;
    }
    kcon_puts("Usage: MemPrefs [SHOW | FASTRAM <MiB> | RAD <MiB> [FS] [LABEL] | SAVE | RESET]\n");
    return 10;
}
#endif

/* ==================== Google Drive Preferences (GDrivePrefs) ==================== */
#define GD_PREFS_INI "ENVARC:GDrive/config.ini"

typedef struct {
    char api_base[192];
    char upload_base[192];
    char token_url[192];
    char client_id[160];
    char client_secret[160];
    char refresh_token[256];
    char label[36];
    char cacert[192];
    BOOL auto_sync;
    int  insecure;
} gd_ini_t;

static void gd_trim(char *s) {
    size_t n = wb_strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i > 0) {
        size_t j = 0;
        while (s[i + j]) { s[j] = s[i + j]; j++; }
        s[j] = '\0';
    }
}

static void gd_ini_load(gd_ini_t *c) {
    wb_memset(c, 0, sizeof(*c));
    wb_strcpy(c->api_base, "https://www.googleapis.com/drive/v3");
    wb_strcpy(c->upload_base, "https://www.googleapis.com/upload/drive/v3");
    wb_strcpy(c->token_url, "https://oauth2.googleapis.com/token");
    wb_strcpy(c->label, "GoogleDrive");
    wb_strcpy(c->cacert, "/etc/ssl/certs/ca-certificates.crt");
    c->auto_sync = TRUE;
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(GD_PREFS_INI, &buf, &len) != 0 || !buf) return;
    char *s = (char *)buf;
    while (*s) {
        char line[512]; size_t k = 0;
        while (*s && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
        if (*s == '\n') s++;
        line[k] = '\0';
        gd_trim(line);
        if (!line[0] || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        char *eq = (char *)wb_strchr(line, '=');
        if (!eq) continue;
        *eq++ = '\0';
        gd_trim(line); gd_trim(eq);
        if (wb_strcmp(line, "api_base") == 0 && eq[0]) wb_strncpy(c->api_base, eq, sizeof(c->api_base) - 1);
        else if (wb_strcmp(line, "upload_base") == 0 && eq[0]) wb_strncpy(c->upload_base, eq, sizeof(c->upload_base) - 1);
        else if (wb_strcmp(line, "token_url") == 0 && eq[0]) wb_strncpy(c->token_url, eq, sizeof(c->token_url) - 1);
        else if (wb_strcmp(line, "client_id") == 0) wb_strncpy(c->client_id, eq, sizeof(c->client_id) - 1);
        else if (wb_strcmp(line, "client_secret") == 0) wb_strncpy(c->client_secret, eq, sizeof(c->client_secret) - 1);
        else if (wb_strcmp(line, "refresh_token") == 0) wb_strncpy(c->refresh_token, eq, sizeof(c->refresh_token) - 1);
        else if (wb_strcmp(line, "label") == 0 && eq[0]) wb_strncpy(c->label, eq, sizeof(c->label) - 1);
        else if (wb_strcmp(line, "cacert") == 0 && eq[0]) wb_strncpy(c->cacert, eq, sizeof(c->cacert) - 1);
        else if (wb_strcmp(line, "auto_sync") == 0) c->auto_sync = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "insecure") == 0) c->insecure = (wb_atoi(eq) != 0);
    }
    wb_free(buf);
}

static void gd_ini_save(const gd_ini_t *c) {
#ifdef PFS3_FREESTANDING
    (void)vfs_mkdir("/sys/Prefs/Env-Archive/GDrive");
#endif
    char out[1280];
    int n = wb_snprintf(out, sizeof(out),
                        "[gdrive]\n"
                        "api_base=%s\n"
                        "upload_base=%s\n"
                        "token_url=%s\n"
                        "client_id=%s\n"
                        "client_secret=%s\n"
                        "refresh_token=%s\n"
                        "label=%s\n"
                        "cacert=%s\n"
                        "auto_sync=%d\n"
                        "insecure=%d\n",
                        c->api_base, c->upload_base, c->token_url,
                        c->client_id, c->client_secret, c->refresh_token,
                        c->label, c->cacert, c->auto_sync ? 1 : 0, c->insecure ? 1 : 0);
    if (n > 0) (void)wb_file_write_all(GD_PREFS_INI, out, (ULONG)n);
}

typedef struct {
    struct Gadget *glist;
    struct Gadget *g_api;
    struct Gadget *g_lbl;
    struct Gadget *g_cid;
    struct Gadget *g_sec;
    struct Gadget *g_tok;
    struct Gadget *g_auto;
    gd_ini_t       cfg;
    char           status[128];
} gdp_st_t;

static void gdp_sync_from_ui(gdp_st_t *st) {
    if (st->g_api && st->g_api->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)st->g_api->SpecialInfo;
        if (si->Buffer) wb_strncpy(st->cfg.api_base, (const char *)si->Buffer, sizeof(st->cfg.api_base) - 1);
    }
    if (st->g_lbl && st->g_lbl->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)st->g_lbl->SpecialInfo;
        if (si->Buffer) wb_strncpy(st->cfg.label, (const char *)si->Buffer, sizeof(st->cfg.label) - 1);
    }
    if (st->g_cid && st->g_cid->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)st->g_cid->SpecialInfo;
        if (si->Buffer) wb_strncpy(st->cfg.client_id, (const char *)si->Buffer, sizeof(st->cfg.client_id) - 1);
    }
    if (st->g_sec && st->g_sec->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)st->g_sec->SpecialInfo;
        if (si->Buffer) wb_strncpy(st->cfg.client_secret, (const char *)si->Buffer, sizeof(st->cfg.client_secret) - 1);
    }
    if (st->g_tok && st->g_tok->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)st->g_tok->SpecialInfo;
        if (si->Buffer) wb_strncpy(st->cfg.refresh_token, (const char *)si->Buffer, sizeof(st->cfg.refresh_token) - 1);
    }
    if (st->g_auto) st->cfg.auto_sync = gt_get_val(st->g_auto) ? TRUE : FALSE;
}

static void gdp_draw(struct Window *w, struct RastPort *rp) {
    gdp_st_t *st = (gdp_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    gdrive_ipc_status_t gs;
    wb_memset(&gs, 0, sizeof(gs));
#ifdef PFS3_FREESTANDING
    gdrive_vfs_get_status(&gs);
#endif
    /* Header band (inner coords, clear of gadgets starting at inner y~54) */
    gfx_fill_rect_argb(rp, 8, 6, iw - 16, 40, 0xFF1F4E8CU);
    LONG sw = (iw - 16) / 3;
    gfx_fill_rect_argb(rp, 8, 43, sw, 3, 0xFF4285F4U);
    gfx_fill_rect_argb(rp, 8 + sw, 43, sw, 3, 0xFF34A853U);
    gfx_fill_rect_argb(rp, 8 + 2 * sw, 43, (iw - 16) - 2 * sw, 3, 0xFFFBBC05U);
    gfx_draw_text_argb(rp, 16, 22, gs.mounted ? "Google Drive  [Connected]" : "Google Drive  [Disconnected]",
                       -1, 0xFFFFFFFFU, 0, TRUE);
    char acct[128];
    if (gs.mounted) {
        wb_snprintf(acct, sizeof(acct), "%s | %u item(s) | %u pending",
                    gs.email[0] ? gs.email : "OAuth2", (unsigned)gs.node_cnt, (unsigned)gs.pending_ops);
    } else {
        wb_snprintf(acct, sizeof(acct), "Refresh Token: %s",
                    st->cfg.refresh_token[0] ? "configured (hidden)" : "not set");
    }
    gfx_draw_text_argb(rp, 16, 37, acct, -1, 0xFFDCEBFFU, 0, FALSE);

    /* Quota bar */
    uint64_t tot = ((uint64_t)gs.total_hi << 32) | (uint64_t)gs.total_lo;
    uint64_t used = ((uint64_t)gs.used_hi << 32) | (uint64_t)gs.used_lo;
    if (tot == 0) tot = 15ULL * 1024ULL * 1024ULL * 1024ULL;
    LONG bx = 12, by = 204, bw = iw - 24, bh = 16;
    gfx_fill_rect_argb(rp, bx, by, bw, bh, 0xFFCCCCCCU);
    gfx_draw_bevel(rp, bx, by, bw, bh, TRUE, 0xFFFFFFFFU, 0xFF555555U);
    LONG fill = (LONG)((used * (uint64_t)(bw - 4)) / tot);
    if (used > 0 && fill < 6) fill = 6;
    if (fill > bw - 4) fill = bw - 4;
    if (gs.mounted && fill > 0) gfx_fill_rect_argb(rp, bx + 2, by + 2, fill, bh - 4, 0xFF34A853U);
    char qtxt[96];
    wb_snprintf(qtxt, sizeof(qtxt), "Storage: %lu / %lu MiB used  (GDRIVE: / GD0: / /mnt/gdrive)",
                (unsigned long)(used >> 20), (unsigned long)(tot >> 20));
    gfx_draw_text_argb(rp, bx, by - 5, qtxt, -1, 0xFF000000U, 0, FALSE);

    /* Status line */
    gfx_fill_rect_argb(rp, 8, ih - 24, iw - 16, 18, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 14, ih - 11, st->status, -1, 0xFFFFFFFFU, 0, FALSE);
}

static void gdp_close(struct Window *w) {
    gdp_st_t *st = (gdp_st_t *)w->UserData;
    w->UserData = NULL;
    CloseWindow(w);
    if (st) { if (st->glist) FreeGadgets(st->glist); wb_free(st); }
}

static void gdp_ev(struct Window *w, struct IntuiMessage *m) {
    gdp_st_t *st = (gdp_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { gdp_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        gdp_sync_from_ui(st);
        if (gid == 10) { /* Mount */
            gd_ini_save(&st->cfg);
#ifdef PFS3_FREESTANDING
            int rc = cmd_mountgdrive("--mount");
            wb_snprintf(st->status, sizeof(st->status), rc == 0 ? "Mounted GDRIVE: successfully." : "Mount failed (check OAuth2/network).");
#endif
            intuition_redraw_all();
        } else if (gid == 11) { /* Sync Now */
#ifdef PFS3_FREESTANDING
            int rc = cmd_mountgdrive("--sync");
            wb_snprintf(st->status, sizeof(st->status), rc == 0 ? "Synced pending changes." : "Sync failed.");
#endif
            intuition_redraw_window(w);
        } else if (gid == 12) { /* Unmount */
#ifdef PFS3_FREESTANDING
            (void)cmd_mountgdrive("--unmount");
#endif
            wb_strcpy(st->status, "Unmounted GDRIVE:.");
            intuition_redraw_all();
        } else if (gid == 13) { /* Open GDRIVE: */
            wb_desktop_open_drawer("GDRIVE:");
        } else if (gid == 20) { /* Save */
            gd_ini_save(&st->cfg);
#ifdef PFS3_FREESTANDING
            gdrive_vfs_set_auto_sync(st->cfg.auto_sync ? true : false);
#endif
            wb_strcpy(st->status, "Saved ENVARC:GDrive/config.ini.");
            gdp_close(w);
        } else if (gid == 21) { /* Cancel */
            gdp_close(w);
        }
    }
}

void wb_app_prefs_gdrive(void) {
    gdp_st_t *st = (gdp_st_t *)wb_zalloc(sizeof(gdp_st_t));
    if (!st) return;
    gd_ini_load(&st->cfg);
    wb_strcpy(st->status, "Google Drive API v3 & OAuth2 (strict TLS via mbedTLS).");

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 128, 76, 368, 20, (STRPTR)"API Base:", NULL, 1, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)st->cfg.api_base }, { GTST_MaxChars, 190 }, { TAG_DONE, 0 } };
    g = st->g_api = CreateGadgetA(STRING_KIND, g, &n1, t1);

    struct NewGadget n2 = { 128, 102, 180, 20, (STRPTR)"Volume Label:", NULL, 2, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t2[] = { { GTST_String, (IPTR)st->cfg.label }, { GTST_MaxChars, 32 }, { TAG_DONE, 0 } };
    g = st->g_lbl = CreateGadgetA(STRING_KIND, g, &n2, t2);

    struct NewGadget n3 = { 326, 104, 20, 16, (STRPTR)"Auto-Sync on write", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->cfg.auto_sync ? 1U : 0U }, { TAG_DONE, 0 } };
    g = st->g_auto = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);

    struct NewGadget n4 = { 128, 128, 368, 20, (STRPTR)"Client ID:", NULL, 4, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t4[] = { { GTST_String, (IPTR)st->cfg.client_id }, { GTST_MaxChars, 158 }, { TAG_DONE, 0 } };
    g = st->g_cid = CreateGadgetA(STRING_KIND, g, &n4, t4);

    struct NewGadget n5 = { 128, 154, 368, 20, (STRPTR)"Client Secret:", NULL, 5, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t5[] = { { GTST_String, (IPTR)st->cfg.client_secret }, { GTST_MaxChars, 158 }, { TAG_DONE, 0 } };
    g = st->g_sec = CreateGadgetA(STRING_KIND, g, &n5, t5);

    struct NewGadget n6 = { 128, 180, 368, 20, (STRPTR)"Refresh Token:", NULL, 6, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t6[] = { { GTST_String, (IPTR)st->cfg.refresh_token }, { GTST_MaxChars, 254 }, { TAG_DONE, 0 } };
    g = st->g_tok = CreateGadgetA(STRING_KIND, g, &n6, t6);

    struct NewGadget bm = { 18, 258, 108, 22, (STRPTR)"Mount", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bm, NULL);
    struct NewGadget bs = { 134, 258, 114, 22, (STRPTR)"Sync Now", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bs, NULL);
    struct NewGadget bu = { 256, 258, 108, 22, (STRPTR)"Unmount", NULL, 12, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bu, NULL);
    struct NewGadget bo = { 372, 258, 124, 22, (STRPTR)"Open GDRIVE:", NULL, 13, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bo, NULL);

    struct NewGadget bsv = { 18, 290, 110, 22, (STRPTR)"Save", NULL, 20, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bsv, NULL);
    struct NewGadget bcn = { 386, 290, 110, 22, (STRPTR)"Cancel", NULL, 21, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bcn, NULL);

    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 280 }, { WA_Top, 180 }, { WA_Width, 528 }, { WA_Height, 368 },
        { WA_Title, (IPTR)"Google Drive Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_GADGETUP | IDCMP_MOUSEBUTTONS },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = gdp_draw; w->OnEvent = gdp_ev; w->OnClose = gdp_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

#ifdef PFS3_FREESTANDING
int cmd_mountgdrive(const char *args) {
    const char *p = args ? args : "";
    while (*p == ' ' || *p == '\t') p++;
    if (!p[0] || wb_stricmp(p, "MOUNT") == 0) return exec_any_binary("/usr/sbin/gdrived", "--mount");
    if (wb_stricmp(p, "SYNC") == 0) return exec_any_binary("/usr/sbin/gdrived", "--sync");
    if (wb_stricmp(p, "UNMOUNT") == 0) return exec_any_binary("/usr/sbin/gdrived", "--unmount");
    if (wb_stricmp(p, "STATUS") == 0) return exec_any_binary("/usr/sbin/gdrived", "--status");
    if (wb_stricmp(p, "DEVICEAUTH") == 0) return exec_any_binary("/usr/sbin/gdrived", "--device-auth");
    /* If caller passed raw --flags without an explicit action flag, add --mount */
    if (p[0] == '-' && !wb_strstr(p, "--mount") && !wb_strstr(p, "--sync") &&
        !wb_strstr(p, "--unmount") && !wb_strstr(p, "--status") &&
        !wb_strstr(p, "--device-auth") && !wb_strstr(p, "--fetch")) {
        char buf[512];
        wb_snprintf(buf, sizeof(buf), "--mount %s", p);
        return exec_any_binary("/usr/sbin/gdrived", buf);
    }
    return exec_any_binary("/usr/sbin/gdrived", p);
}

int cmd_gdriveprefs(const char *args) {
    const char *p = args ? args : "";
    char op[32];
    dl_tok(&p, op, sizeof(op));
    if (!op[0]) {
        if (wb_desktop_is_running()) { wb_app_prefs_gdrive(); return 0; }
        wb_strcpy(op, "SHOW");
    }
    if (wb_stricmp(op, "OPEN") == 0) {
        if (wb_desktop_is_running()) {
            wb_desktop_open_drawer("GDRIVE:");
            return 0;
        }
        return 0;
    }
    if (wb_stricmp(op, "SHOW") == 0 || wb_stricmp(op, "STATUS") == 0) {
        gdrive_ipc_status_t gs;
        gdrive_vfs_get_status(&gs);
        kcon_printf("GDRIVE: %s (label='%s', nodes=%u, pending=%u, auto_sync=%s)\n",
                    gs.mounted ? "MOUNTED" : "DISCONNECTED",
                    gs.label[0] ? gs.label : "GoogleDrive",
                    (unsigned)gs.node_cnt, (unsigned)gs.pending_ops,
                    gs.auto_sync ? "ON" : "OFF");
        return 0;
    }
    if (wb_stricmp(op, "MOUNT") == 0) return cmd_mountgdrive("--mount");
    if (wb_stricmp(op, "SYNC") == 0) return cmd_mountgdrive("--sync");
    if (wb_stricmp(op, "UNMOUNT") == 0) return cmd_mountgdrive("--unmount");
    kcon_puts("Usage: GDrivePrefs [SHOW | STATUS | MOUNT | SYNC | UNMOUNT | OPEN]\n");
    return 10;
}

void wb_app_bp7ide(const char *file) {
    char args[280];
    if (file && file[0]) wb_snprintf(args, sizeof(args), "\"%s\"", file);
    else args[0] = '\0';
    wb_desktop_spawn_app("/usr/bin/bp", args);
}

int cmd_bp7ide(const char *args) {
    return exec_any_binary("/usr/bin/bp", (args && args[0]) ? args : "");
}

int cmd_bpc(const char *args) {
    return exec_any_binary("/usr/bin/bpc", (args && args[0]) ? args : "");
}

int cmd_tpc(const char *args) {
    return exec_any_binary("/usr/bin/tpc", (args && args[0]) ? args : "");
}

int cmd_fpc(const char *args) {
    return exec_any_binary("/usr/bin/fpc", (args && args[0]) ? args : "");
}

static void wb_launch_aw_app(const char *bin, const char *arg) {
    char args[280];
    if (arg && arg[0]) wb_snprintf(args, sizeof(args), "\"%s\"", arg);
    else args[0] = '\0';
    wb_desktop_spawn_app(bin, args);
}

void wb_app_amigawebirc(const char *arg)   { wb_launch_aw_app("/usr/bin/amigawebirc", arg); }
void wb_app_amitelnet(const char *arg)     { wb_launch_aw_app("/usr/bin/amitelnet", arg); }
void wb_app_amigaftp60(const char *arg)    { wb_launch_aw_app("/usr/bin/amigaftp60", arg); }
void wb_app_amijs(const char *arg)         { wb_launch_aw_app("/usr/bin/amijs", arg); }
void wb_app_amiwork(const char *arg)       { wb_launch_aw_app("/usr/bin/amiwork", arg); }
void wb_app_amigamarkdown(const char *f)   { wb_launch_aw_app("/usr/bin/amigamarkdown", f); }
void wb_app_amigajson(const char *f)       { wb_launch_aw_app("/usr/bin/amigajson", f); }
void wb_app_amigapdf(const char *f)        { wb_launch_aw_app("/usr/bin/amigapdf", f); }
void wb_app_amidock(const char *arg)       { wb_launch_aw_app("/usr/bin/amidock", arg); }
void wb_app_sysspeed(const char *arg)      { wb_launch_aw_app("/usr/bin/sysspeed", arg); }
void wb_app_aminetsearch(const char *arg)  { wb_launch_aw_app("/usr/bin/aminetsearch", arg); }
void wb_app_aixdev(const char *arg)        { wb_launch_aw_app("/usr/bin/aixdev", arg); }
void wb_app_aixasm(const char *arg)        { wb_launch_aw_app("/usr/bin/aixasm", arg); }
void wb_app_aipyide(const char *arg)       { wb_launch_aw_app("/usr/bin/aipyide", arg); }
void wb_app_airustide(const char *arg)     { wb_launch_aw_app("/usr/bin/airustide", arg); }
void wb_app_aixhelp(const char *arg)       { wb_launch_aw_app("/usr/bin/aixhelp", arg); }
void wb_app_boingball(const char *arg)     { wb_launch_aw_app("/usr/bin/boingball", arg); }
void wb_app_bobsdemo(const char *arg)      { wb_launch_aw_app("/usr/bin/bobsdemo", arg); }
void wb_app_pascalsprites(const char *arg) { wb_launch_aw_app("/usr/bin/pascalsprites", arg); }
void wb_app_memacs(const char *arg)        { wb_launch_aw_app("/usr/bin/memacs", arg); }
void wb_app_wbmenuprefs(const char *arg)   { wb_launch_aw_app("/usr/bin/wbmenuedit", arg); }
void wb_app_github(const char *arg)        { wb_launch_aw_app("/usr/bin/amigithub", arg); }
void wb_app_mesa3ddemo(const char *arg)    { wb_launch_aw_app("/usr/bin/mesa3ddemo", arg); }
void wb_app_aixopus(const char *arg)       { wb_launch_aw_app("/usr/bin/aixopus", arg); }
void wb_app_aerion(const char *arg)        { wb_desktop_spawn_app("/usr/bin/aerion", (arg && arg[0]) ? arg : ""); }
void wb_app_clipmanager(const char *arg)   { wb_desktop_spawn_app("/usr/bin/clipman", (arg && arg[0]) ? arg : ""); }
void wb_app_clipprefs(const char *arg)     { wb_desktop_spawn_app("/usr/bin/clipprefs", (arg && arg[0]) ? arg : ""); }
void wb_app_aiwriter(const char *arg)  { wb_desktop_spawn_app("/sys/Apps/AiWriter/AiWriter", (arg && arg[0]) ? arg : ""); }
void wb_app_amigabasic(const char *arg)    { wb_desktop_spawn_app("/sys/Development/AmigaBasic/AmigaBasic", (arg && arg[0]) ? arg : ""); }
void wb_app_aisheet(const char *arg)       { wb_desktop_spawn_app("/sys/Apps/AiSheet/AiSheet", (arg && arg[0]) ? arg : ""); }
void wb_app_aipage(const char *arg)        { wb_desktop_spawn_app("/sys/Apps/AiPage/AiPage", (arg && arg[0]) ? arg : ""); }
void wb_app_abasic(const char *arg)        { wb_desktop_spawn_app("/sys/Development/Ai-Basic/ABasiC", (arg && arg[0]) ? arg : ""); }
void wb_app_amigimp(const char *arg)       { wb_desktop_spawn_app("/sys/Apps/AmiGimp/AmiGimp", (arg && arg[0]) ? arg : ""); }

int cmd_amigawebirc(const char *args)   { return exec_any_binary("/usr/bin/amigawebirc", (args && args[0]) ? args : ""); }
int cmd_amitelnet(const char *args)     { return exec_any_binary("/usr/bin/amitelnet", (args && args[0]) ? args : ""); }
int cmd_amigaftp60(const char *args)    { return exec_any_binary("/usr/bin/amigaftp60", (args && args[0]) ? args : ""); }
int cmd_amijs(const char *args)         { return exec_any_binary("/usr/bin/amijs", (args && args[0]) ? args : ""); }
int cmd_amiwork(const char *args)       { return exec_any_binary("/usr/bin/amiwork", (args && args[0]) ? args : ""); }
int cmd_amigamarkdown(const char *args) { return exec_any_binary("/usr/bin/amigamarkdown", (args && args[0]) ? args : ""); }
int cmd_amigajson(const char *args)     { return exec_any_binary("/usr/bin/amigajson", (args && args[0]) ? args : ""); }
int cmd_amigapdf(const char *args)      { return exec_any_binary("/usr/bin/amigapdf", (args && args[0]) ? args : ""); }
int cmd_amidock(const char *args)       { return exec_any_binary("/usr/bin/amidock", (args && args[0]) ? args : ""); }
int cmd_sysspeed(const char *args)      { return exec_any_binary("/usr/bin/sysspeed", (args && args[0]) ? args : ""); }
int cmd_aminetsearch(const char *args)  { return exec_any_binary("/usr/bin/aminetsearch", (args && args[0]) ? args : ""); }
int cmd_aixdev(const char *args)        { return exec_any_binary("/usr/bin/aixdev", (args && args[0]) ? args : ""); }
int cmd_aixasm(const char *args)        { return exec_any_binary("/usr/bin/aixasm", (args && args[0]) ? args : ""); }
int cmd_aixhelp(const char *args)       { return exec_any_binary("/usr/bin/aixhelp", (args && args[0]) ? args : ""); }
int cmd_boingball(const char *args)     { return exec_any_binary("/usr/bin/boingball", (args && args[0]) ? args : ""); }
int cmd_bobsdemo(const char *args)      { return exec_any_binary("/usr/bin/bobsdemo", (args && args[0]) ? args : ""); }
int cmd_pascalsprites(const char *args) { return exec_any_binary("/usr/bin/pascalsprites", (args && args[0]) ? args : ""); }
int cmd_memacs(const char *args)        { return exec_any_binary("/usr/bin/memacs", (args && args[0]) ? args : ""); }
int cmd_wbmenuprefs(const char *args)   { return exec_any_binary("/usr/bin/wbmenuedit", (args && args[0]) ? args : ""); }
int cmd_github(const char *args)        { return exec_any_binary("/usr/bin/amigithub", (args && args[0]) ? args : ""); }
int cmd_mesa3ddemo(const char *args)    { return exec_any_binary("/usr/bin/mesa3ddemo", (args && args[0]) ? args : ""); }
int cmd_aixopus(const char *args)       { return exec_any_binary("/usr/bin/aixopus", (args && args[0]) ? args : ""); }
int cmd_aerion(const char *args)        { return exec_any_binary("/usr/bin/aerion", (args && args[0]) ? args : ""); }
int cmd_clipman(const char *args)       { return exec_any_binary("/usr/bin/clipman", (args && args[0]) ? args : ""); }
int cmd_clipprefs(const char *args)     { return exec_any_binary("/usr/bin/clipprefs", (args && args[0]) ? args : ""); }
int cmd_aiwriter(const char *args)  { return exec_any_binary("/sys/Apps/AiWriter/AiWriter", (args && args[0]) ? args : ""); }
int cmd_amigabasic(const char *args)    { return exec_any_binary("/sys/Development/AmigaBasic/AmigaBasic", (args && args[0]) ? args : ""); }
int cmd_aisheet(const char *args)       { return exec_any_binary("/sys/Apps/AiSheet/AiSheet", (args && args[0]) ? args : ""); }
int cmd_aipage(const char *args)        { return exec_any_binary("/sys/Apps/AiPage/AiPage", (args && args[0]) ? args : ""); }
int cmd_abasic(const char *args)        { return exec_any_binary("/sys/Development/Ai-Basic/ABasiC", (args && args[0]) ? args : ""); }
int cmd_amigimp(const char *args)       { return exec_any_binary("/sys/Apps/AmiGimp/AmiGimp", (args && args[0]) ? args : ""); }
int cmd_aixpacker(const char *args)     { return exec_any_binary("/usr/bin/AiXPacker", (args && args[0]) ? args : ""); }
int cmd_lha_cli(const char *args)       { return exec_any_binary("/usr/bin/lha", (args && args[0]) ? args : ""); }
int cmd_lhz_cli(const char *args)       { return exec_any_binary("/usr/bin/lhz", (args && args[0]) ? args : ""); }
int cmd_lzh_cli(const char *args)       { return exec_any_binary("/usr/bin/lzh", (args && args[0]) ? args : ""); }
int cmd_zip_cli(const char *args)       { return exec_any_binary("/usr/bin/zip", (args && args[0]) ? args : ""); }
int cmd_unzip_cli(const char *args)     { return exec_any_binary("/usr/bin/unzip", (args && args[0]) ? args : ""); }
int cmd_7zip_cli(const char *args)      { return exec_any_binary("/usr/bin/7zip", (args && args[0]) ? args : ""); }
int cmd_rar_cli(const char *args)       { return exec_any_binary("/usr/bin/rar", (args && args[0]) ? args : ""); }
int cmd_unrar_cli(const char *args)     { return exec_any_binary("/usr/bin/unrar", (args && args[0]) ? args : ""); }
int cmd_dms_cli(const char *args)       { return exec_any_binary("/usr/bin/dms", (args && args[0]) ? args : ""); }
int cmd_powerpacker_cli(const char *args) { return exec_any_binary("/usr/bin/powerpacker", (args && args[0]) ? args : ""); }
int cmd_xpk_cli(const char *args)       { return exec_any_binary("/usr/bin/xpk", (args && args[0]) ? args : ""); }
#else
void wb_app_amigawebirc(const char *arg)   { (void)arg; }
void wb_app_amitelnet(const char *arg)     { (void)arg; }
void wb_app_amigaftp60(const char *arg)    { (void)arg; }
void wb_app_amijs(const char *arg)         { (void)arg; }
void wb_app_amiwork(const char *arg)       { (void)arg; }
void wb_app_amigamarkdown(const char *f)   { (void)f; }
void wb_app_amigajson(const char *f)       { (void)f; }
void wb_app_amigapdf(const char *f)        { (void)f; }
void wb_app_amidock(const char *arg)       { (void)arg; }
void wb_app_sysspeed(const char *arg)      { (void)arg; }
void wb_app_aminetsearch(const char *arg)  { (void)arg; }
void wb_app_aixdev(const char *arg)        { (void)arg; }
void wb_app_aixasm(const char *arg)        { (void)arg; }
void wb_app_aipyide(const char *arg)       { (void)arg; }
void wb_app_airustide(const char *arg)     { (void)arg; }
void wb_app_aixhelp(const char *arg)       { (void)arg; }
void wb_app_boingball(const char *arg)     { (void)arg; }
void wb_app_bobsdemo(const char *arg)      { (void)arg; }
void wb_app_pascalsprites(const char *arg) { (void)arg; }
void wb_app_memacs(const char *arg)        { (void)arg; }
void wb_app_wbmenuprefs(const char *arg)   { (void)arg; }
void wb_app_github(const char *arg)        { (void)arg; }
void wb_app_mesa3ddemo(const char *arg)    { (void)arg; }
void wb_app_aixopus(const char *arg)       { (void)arg; }
void wb_app_aerion(const char *arg)        { (void)arg; }
void wb_app_clipmanager(const char *arg)   { (void)arg; }
void wb_app_clipprefs(const char *arg)     { (void)arg; }
void wb_app_aiwriter(const char *arg)  { (void)arg; }
void wb_app_amigabasic(const char *arg)    { (void)arg; }
void wb_app_aisheet(const char *arg)       { (void)arg; }
void wb_app_aipage(const char *arg)        { (void)arg; }
void wb_app_abasic(const char *arg)        { (void)arg; }
void wb_app_amigimp(const char *arg)       { (void)arg; }
#endif

/* ==================== AmigaOS 3.2 Prefs CLI (FROM/K, EDIT/S, USE/S, SAVE/S) ==================== */
static void pref_cli_tok(const char **pp, char *out, size_t cap) {
    const char *p = *pp;
    size_t i = 0;
    while (*p == ' ' || *p == '\t') p++;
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

typedef struct pref_cli_desc {
    const char *name;
    const char *file;
    int (*load_fn)(const char *, wb_prefs_state_t *);
    int (*save_fn)(const char *, const wb_prefs_state_t *);
    void (*open_gui)(void);
} pref_cli_desc_t;

void wb_pref_save_iconset_pair(BOOL save_envarc) {
    pref_save_pair("iconset.prefs", save_envarc, wb_pref_save_iconset);
}

/* ==================== MagicMenu Preferences (SYS:Prefs/Menu) ==================== */
static const char *const g_mm_style_lbls[5] = { "OS 3.1 Flat", "MagicMenu 3D", "Classic Retro", "Modern Shadow", NULL };
static const char *const g_mm_hi_lbls[4]    = { "Accent Bar", "Invert Colors", "3D Raised", NULL };

typedef struct mm_pref_st {
    BOOL orig_en, orig_sticky, orig_shadow, orig_rem, orig_kbd;
    UBYTE orig_style, orig_hi, orig_op;
    struct Gadget *glist, *g_en, *g_sticky, *g_shadow, *g_rem, *g_kbd, *g_style, *g_hi, *g_op;
} mm_pref_st_t;

static void mm_apply_now(void) {
    intuition_set_magicmenu_opts(g_wb_prefs.mm_enabled, g_wb_prefs.mm_sticky,
                                 g_wb_prefs.mm_style, g_wb_prefs.mm_drop_shadow,
                                 g_wb_prefs.mm_remember_last, g_wb_prefs.mm_keyboard_nav,
                                 g_wb_prefs.mm_highlight_style, g_wb_prefs.mm_opacity_pct);
}

static void mm_pref_revert(const mm_pref_st_t *st) {
    if (!st) return;
    g_wb_prefs.mm_enabled = st->orig_en;
    g_wb_prefs.mm_sticky = st->orig_sticky;
    g_wb_prefs.mm_style = st->orig_style;
    g_wb_prefs.mm_drop_shadow = st->orig_shadow;
    g_wb_prefs.mm_remember_last = st->orig_rem;
    g_wb_prefs.mm_keyboard_nav = st->orig_kbd;
    g_wb_prefs.mm_highlight_style = st->orig_hi;
    g_wb_prefs.mm_opacity_pct = st->orig_op;
    mm_apply_now();
}

static void mm_pref_close(struct Window *w) {
    mm_pref_st_t *st = (mm_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void mm_pref_draw(struct Window *w, struct RastPort *rp) {
    mm_pref_st_t *st = (mm_pref_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    gfx_draw_text_argb(rp, 14, 16, "MagicMenu Pop-Up Menu Settings (Right-Click Anywhere):", -1,
                       intuition_theme_accent_argb(rp), 0, FALSE);
    char opb[40];
    wb_snprintf(opb, sizeof(opb), "Menu Opacity: %u%%", (unsigned)g_wb_prefs.mm_opacity_pct);
    gfx_draw_text_argb(rp, 14, 210, opb, -1, intuition_theme_text_argb(rp), 0, FALSE);
    /* Mini live preview */
    LONG px = 304, py = 42, pw = 128, ph = 84;
    if (g_wb_prefs.mm_drop_shadow)
        gfx_fill_rect_argb(rp, px + (g_wb_prefs.mm_style == 3 ? 4 : 2), py + (g_wb_prefs.mm_style == 3 ? 4 : 2),
                           pw, ph, 0xFF222222U);
    ULONG pbg = (g_wb_prefs.mm_style == 2) ? 0xFFFFFFFFU : 0xFFCCCCCCU;
    ULONG pfg = (g_wb_prefs.mm_style == 2) ? 0xFF002266U : 0xFF000000U;
    ULONG acc = intuition_theme_accent_argb(rp);
    gfx_fill_rect_argb(rp, px, py, pw, ph, pbg);
    gfx_draw_bevel(rp, px, py, pw, ph, FALSE, 0xFFFFFFFFU, 0xFF333333U);
    gfx_draw_text_argb(rp, px + 10, py + 18, "Workbench", -1, pfg, 0, FALSE);
    ULONG hbg = (g_wb_prefs.mm_highlight_style == 1) ? pfg : acc;
    ULONG hfg = (g_wb_prefs.mm_highlight_style == 1) ? pbg : 0xFFFFFFFFU;
    gfx_fill_rect_argb(rp, px + 2, py + 25, pw - 4, 18, hbg);
    if (g_wb_prefs.mm_highlight_style == 2) gfx_draw_bevel(rp, px + 2, py + 25, pw - 4, 18, FALSE, 0xFFFFFFFFU, 0xFF222222U);
    gfx_draw_text_argb(rp, px + 10, py + 38, "Window        >", -1, hfg, 0, FALSE);
    gfx_draw_text_argb(rp, px + 10, py + 58, "Icons", -1, pfg, 0, FALSE);
    gfx_draw_text_argb(rp, px + 10, py + 76, "Tools", -1, pfg, 0, FALSE);
}

static void mm_pref_ev(struct Window *w, struct IntuiMessage *m) {
    mm_pref_st_t *st = (mm_pref_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { mm_pref_revert(st); mm_pref_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        UWORD gid = g->GadgetID;
        if (gid == 1) g_wb_prefs.mm_enabled = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 2) g_wb_prefs.mm_sticky = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 3) g_wb_prefs.mm_drop_shadow = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 4) g_wb_prefs.mm_remember_last = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 5) g_wb_prefs.mm_keyboard_nav = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 6) g_wb_prefs.mm_style = (UBYTE)(gt_get_val(g) % 4U);
        else if (gid == 7) g_wb_prefs.mm_highlight_style = (UBYTE)(gt_get_val(g) % 3U);
        else if (gid == 8) {
            LONG v = (LONG)gt_get_val(g);
            if (v < 50) v = 50;
            if (v > 100) v = 100;
            g_wb_prefs.mm_opacity_pct = (UBYTE)v;
        } else if (gid == 10) { /* Save */
            mm_apply_now();
            pref_save_pair("menu.prefs", TRUE, wb_pref_save_menu);
            mm_pref_close(w);
            return;
        } else if (gid == 11) { /* Use */
            mm_apply_now();
            pref_save_pair("menu.prefs", FALSE, wb_pref_save_menu);
            mm_pref_close(w);
            return;
        } else if (gid == 12) { /* Cancel */
            mm_pref_revert(st);
            mm_pref_close(w);
            return;
        } else if (gid == 13) { /* Edit Menus... */
            wb_app_wbmenuprefs(NULL);
            return;
        }
        mm_apply_now();
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_menu(void) {
    mm_pref_st_t *st = (mm_pref_st_t *)wb_zalloc(sizeof(mm_pref_st_t));
    if (!st) return;
    st->orig_en = g_wb_prefs.mm_enabled;
    st->orig_sticky = g_wb_prefs.mm_sticky;
    st->orig_shadow = g_wb_prefs.mm_drop_shadow;
    st->orig_rem = g_wb_prefs.mm_remember_last;
    st->orig_kbd = g_wb_prefs.mm_keyboard_nav;
    st->orig_style = g_wb_prefs.mm_style;
    st->orig_hi = g_wb_prefs.mm_highlight_style;
    st->orig_op = g_wb_prefs.mm_opacity_pct ? g_wb_prefs.mm_opacity_pct : 96;

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 48, 18, 16, (STRPTR)"Pop-up menu at pointer", NULL, 1, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, g_wb_prefs.mm_enabled ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_en = g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 70, 18, 16, (STRPTR)"Sticky click-to-select", NULL, 2, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, g_wb_prefs.mm_sticky ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_sticky = g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 92, 18, 16, (STRPTR)"Drop shadow under menus", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, g_wb_prefs.mm_drop_shadow ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_shadow = g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 16, 114, 18, 16, (STRPTR)"Remember last menu", NULL, 4, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, g_wb_prefs.mm_remember_last ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_rem = g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);
    struct NewGadget n5 = { 16, 136, 18, 16, (STRPTR)"Keyboard navigation", NULL, 5, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t5[] = { { GTCB_Checked, g_wb_prefs.mm_keyboard_nav ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_kbd = g = CreateGadgetA(CHECKBOX_KIND, g, &n5, t5);

    struct NewGadget n6 = { 108, 162, 174, 22, (STRPTR)"Look:", NULL, 6, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t6[] = { { GTCY_Labels, (IPTR)g_mm_style_lbls }, { GTCY_Active, (IPTR)(g_wb_prefs.mm_style % 4U) }, { TAG_DONE, 0 } };
    st->g_style = g = CreateGadgetA(CYCLE_KIND, g, &n6, t6);
    struct NewGadget n7 = { 108, 190, 174, 22, (STRPTR)"Highlight:", NULL, 7, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem t7[] = { { GTCY_Labels, (IPTR)g_mm_hi_lbls }, { GTCY_Active, (IPTR)(g_wb_prefs.mm_highlight_style % 3U) }, { TAG_DONE, 0 } };
    st->g_hi = g = CreateGadgetA(CYCLE_KIND, g, &n7, t7);
    struct NewGadget n8 = { 150, 222, 180, 16, NULL, NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTSL_Min, 50 }, { GTSL_Max, 100 }, { GTSL_Level, (IPTR)st->orig_op }, { TAG_DONE, 0 } };
    st->g_op = g = CreateGadgetA(SLIDER_KIND, g, &n8, t8);

    struct NewGadget be = { 304, 152, 128, 22, (STRPTR)"Edit Menus...", NULL, 13, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &be, NULL);

    struct NewGadget bs = { 16, 256, 92, 22, (STRPTR)"Save", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bs, NULL);
    struct NewGadget bu = { 182, 256, 92, 22, (STRPTR)"Use", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bu, NULL);
    struct NewGadget bc = { 348, 256, 92, 22, (STRPTR)"Cancel", NULL, 12, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bc, NULL);
    st->glist = glist;

    struct TagItem wt[] = {
        { WA_Left, 248 }, { WA_Top, 148 }, { WA_Width, 462 }, { WA_Height, 308 },
        { WA_Title, (IPTR)"Menu Preferences (MagicMenu)" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = mm_pref_draw; w->OnEvent = mm_pref_ev; w->OnClose = mm_pref_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== USB Preferences (SYS:Prefs/USB) ==================== */
#define USB_PREFS_INI "ENVARC:Sys/usb.ini"
typedef struct usb_pref_st {
    BOOL auto_mount_msc;
    BOOL enable_hid;
    BOOL enable_midi;
    BOOL enable_scanner;
    BOOL enable_printer;
    int  poll_ms;
    char status[112];
    struct Gadget *glist, *g_msc, *g_hid, *g_midi, *g_scan, *g_prn, *g_poll;
} usb_pref_st_t;

static void usb_ini_load(usb_pref_st_t *st) {
    st->auto_mount_msc = TRUE;
    st->enable_hid = TRUE;
    st->enable_midi = TRUE;
    st->enable_scanner = TRUE;
    st->enable_printer = TRUE;
    st->poll_ms = 10;
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(USB_PREFS_INI, &buf, &len) != 0 || !buf) return;
    char *s = (char *)buf;
    while (*s) {
        char line[128]; size_t k = 0;
        while (*s && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
        if (*s == '\n') s++;
        line[k] = 0;
        char *eq = (char *)wb_strchr(line, '=');
        if (!eq) continue;
        *eq++ = 0;
        if (wb_strcmp(line, "auto_mount_msc") == 0) st->auto_mount_msc = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "enable_hid") == 0) st->enable_hid = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "enable_midi") == 0) st->enable_midi = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "enable_scanner") == 0) st->enable_scanner = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "enable_printer") == 0) st->enable_printer = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "poll_ms") == 0) { int v = wb_atoi(eq); if (v >= 2 && v <= 100) st->poll_ms = v; }
    }
    wb_free(buf);
}

static void usb_ini_save(const usb_pref_st_t *st) {
    char out[256];
    int n = wb_snprintf(out, sizeof(out),
                        "[usb]\nauto_mount_msc=%d\nenable_hid=%d\nenable_midi=%d\nenable_scanner=%d\nenable_printer=%d\npoll_ms=%d\n",
                        st->auto_mount_msc ? 1 : 0, st->enable_hid ? 1 : 0, st->enable_midi ? 1 : 0,
                        st->enable_scanner ? 1 : 0, st->enable_printer ? 1 : 0, st->poll_ms);
    if (n > 0) (void)wb_file_write_all(USB_PREFS_INI, out, (ULONG)n);
}

static void usb_pref_close(struct Window *w) {
    usb_pref_st_t *st = (usb_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void usb_pref_draw(struct Window *w, struct RastPort *rp) {
    usb_pref_st_t *st = (usb_pref_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    gfx_fill_rect_argb(rp, 10, 8, 434, 34, 0xFF1F4E8CU);
    gfx_draw_text_argb(rp, 18, 22, "USB Subsystem (xHCI Multi-Controller + BOT MSC/HID/MIDI)", -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 18, 36, "Active classes: HID Keyboard/Mouse, Mass Storage, Printer, MIDI, Scanner", -1, 0xFFDCEBFFU, 0, FALSE);

    gfx_fill_rect_argb(rp, 12, 50, 430, 86, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 12, 50, 430, 86, TRUE, 0xFFFFFFFFU, 0xFF333333U);
    gfx_draw_text_argb(rp, 20, 66,  "Controller: xHCI PCI (USB 3.x / 2.0 / 1.1, up to 8 host ctls)", -1, 0xFF002255U, 0, FALSE);
    gfx_draw_text_argb(rp, 20, 84,  "USB HID:    Boot keyboard + mouse / absolute tablet ready", -1, 0xFF222222U, 0, FALSE);
    gfx_draw_text_argb(rp, 20, 102, "USB MSC:    BOT Bulk-Only Storage (READ10/16, multi-LUN)", -1, 0xFF222222U, 0, FALSE);
    gfx_draw_text_argb(rp, 20, 120, "Peripherals: USB Printer, USB-MIDI, Canon/HP/Epson Scanner", -1, 0xFF222222U, 0, FALSE);

    char pl[48];
    wb_snprintf(pl, sizeof(pl), "HID Poll Interval: %d ms", st->poll_ms);
    gfx_draw_text_argb(rp, 210, 182, pl, -1, intuition_theme_text_argb(rp), 0, FALSE);

    gfx_fill_rect_argb(rp, 10, 250, 434, 18, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 16, 263, st->status, -1, 0xFFFFFFFFU, 0, FALSE);
}

static void usb_pref_ev(struct Window *w, struct IntuiMessage *m) {
    usb_pref_st_t *st = (usb_pref_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { usb_pref_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        UWORD gid = g->GadgetID;
        if (gid == 1) st->auto_mount_msc = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 2) st->enable_hid = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 3) st->enable_midi = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 4) st->enable_scanner = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 5) st->enable_printer = gt_get_val(g) ? TRUE : FALSE;
        else if (gid == 6) {
            int v = (int)gt_get_val(g);
            if (v < 2) v = 2;
            if (v > 100) v = 100;
            st->poll_ms = v;
        } else if (gid == 10) { /* Rescan Drives */
#ifdef PFS3_FREESTANDING
            vfs_rescan_and_mount();
            wb_desktop_refresh_volumes();
#endif
            wb_strcpy(st->status, "Rescanned USB storage & refreshed Workbench volumes.");
        } else if (gid == 11) { /* Save */
            usb_ini_save(st);
            usb_pref_close(w);
            return;
        } else if (gid == 12) { /* Cancel */
            usb_pref_close(w);
            return;
        }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_usb(void) {
    usb_pref_st_t *st = (usb_pref_st_t *)wb_zalloc(sizeof(usb_pref_st_t));
    if (!st) return;
    usb_ini_load(st);
    wb_strcpy(st->status, "USB prefs saved to ENVARC:Sys/usb.ini");

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 152, 18, 16, (STRPTR)"Auto-mount USB drives", NULL, 1, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t1[] = { { GTCB_Checked, st->auto_mount_msc ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_msc = g = CreateGadgetA(CHECKBOX_KIND, g, &n1, t1);
    struct NewGadget n2 = { 16, 174, 18, 16, (STRPTR)"Enable USB HID", NULL, 2, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t2[] = { { GTCB_Checked, st->enable_hid ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_hid = g = CreateGadgetA(CHECKBOX_KIND, g, &n2, t2);
    struct NewGadget n3 = { 16, 196, 18, 16, (STRPTR)"Enable USB MIDI", NULL, 3, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t3[] = { { GTCB_Checked, st->enable_midi ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_midi = g = CreateGadgetA(CHECKBOX_KIND, g, &n3, t3);
    struct NewGadget n4 = { 210, 152, 18, 16, (STRPTR)"Enable USB Scanner", NULL, 4, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t4[] = { { GTCB_Checked, st->enable_scanner ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_scan = g = CreateGadgetA(CHECKBOX_KIND, g, &n4, t4);
    struct NewGadget n5 = { 210, 174, 18, 16, (STRPTR)"Enable USB Printer", NULL, 5, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem t5[] = { { GTCB_Checked, st->enable_printer ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_prn = g = CreateGadgetA(CHECKBOX_KIND, g, &n5, t5);
    struct NewGadget n6 = { 210, 206, 224, 16, NULL, NULL, 6, 0, NULL, NULL };
    struct TagItem t6[] = { { GTSL_Min, 2 }, { GTSL_Max, 100 }, { GTSL_Level, (IPTR)st->poll_ms }, { TAG_DONE, 0 } };
    st->g_poll = g = CreateGadgetA(SLIDER_KIND, g, &n6, t6);

    struct NewGadget br = { 16, 232, 128, 22, (STRPTR)"Rescan Drives", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &br, NULL);
    struct NewGadget bs = { 188, 232, 112, 22, (STRPTR)"Save", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bs, NULL);
    struct NewGadget bc = { 324, 232, 112, 22, (STRPTR)"Cancel", NULL, 12, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bc, NULL);
    st->glist = glist;

    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 160 }, { WA_Width, 466 }, { WA_Height, 304 },
        { WA_Title, (IPTR)"USB Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = usb_pref_draw; w->OnEvent = usb_pref_ev; w->OnClose = usb_pref_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== Network & WiFi Preferences (SYS:Prefs/Network) ==================== */
#define NET_PREFS_INI "ENVARC:Sys/network.ini"
#define WIFI_UI_MAX_ROWS 18
static const char *const g_wifi_sec_lbls[6] = { "Auto", "WPA2-PSK", "WPA1-PSK", "WPA/WPA2", "Open", NULL };

typedef struct net_pref_st {
    BOOL use_dhcp;
    char ip[24], mask[24], gw[24], dns[24];
    char wifi_ssid[64], wifi_psk[64];
    int  wifi_sec;       /* 0=Auto, 1=WPA2-PSK, 2=WPA1-PSK, 3=WPA/WPA2, 4=Open */
    BOOL wifi_auto;
    char status[160];
#ifdef PFS3_FREESTANDING
    k68_wifi_status_t wst;
    k68_wifi_ap_t     aps[16];
#endif
    int  ap_count;
    int  row_count;
    int  row_sel;
    int  row_is_ap[WIFI_UI_MAX_ROWS];
    char row_ssid[WIFI_UI_MAX_ROWS][33];
    int  row_sec[WIFI_UI_MAX_ROWS];
    char row_text[WIFI_UI_MAX_ROWS][80];
    const char *row_ptrs[WIFI_UI_MAX_ROWS + 1];
    struct Gadget *glist, *g_dhcp, *g_ip, *g_mask, *g_gw, *g_dns;
    struct Gadget *g_list, *g_ssid, *g_psk, *g_sec, *g_wauto;
} net_pref_st_t;

static void net_ip_fmt(ULONG be, char *out, size_t cap) {
    wb_snprintf(out, cap, "%u.%u.%u.%u",
                (unsigned)((be >> 24) & 0xFFU), (unsigned)((be >> 16) & 0xFFU),
                (unsigned)((be >> 8) & 0xFFU), (unsigned)(be & 0xFFU));
}

static void net_wifi_rebuild_rows(net_pref_st_t *st, BOOL refresh_list) {
    st->row_count = 0;
#ifdef PFS3_FREESTANDING
    k68_wifi_get_status(0, &st->wst);
    st->ap_count = st->wst.ap_count;
    if (st->ap_count > 16) st->ap_count = 16;
    for (int i = 0; i < st->ap_count && st->row_count < WIFI_UI_MAX_ROWS; i++) {
        if (k68_wifi_get_ap(i, &st->aps[i]) != 0) continue;
        int r = st->row_count++;
        st->row_is_ap[r] = 1;
        wb_strncpy(st->row_ssid[r], st->aps[i].ssid, 32);
        st->row_ssid[r][32] = '\0';
        int auto_sec = 0;
        if (st->aps[i].has_wpa2 && st->aps[i].has_wpa1) auto_sec = 3;
        else if (st->aps[i].has_wpa2) auto_sec = 1;
        else if (st->aps[i].has_wpa1) auto_sec = 2;
        else if (!st->aps[i].has_wep && !st->aps[i].has_wpa3) auto_sec = 4;
        st->row_sec[r] = auto_sec;
        BOOL is_saved = (st->wifi_ssid[0] && wb_strcmp(st->wifi_ssid, st->aps[i].ssid) == 0);
        wb_snprintf(st->row_text[r], sizeof(st->row_text[r]),
                    "%3u%%  Ch%2u  %-11s  %s%s",
                    (unsigned)st->aps[i].quality_pct, (unsigned)st->aps[i].channel,
                    st->aps[i].sec_label,
                    st->aps[i].hidden ? "<hidden>" : st->aps[i].ssid,
                    is_saved ? " [Saved]" : "");
        st->row_ptrs[r] = st->row_text[r];
    }
#endif
    /* Include saved SSID from ENVARC:Sys/network.ini if not already in scanned list */
    if (st->wifi_ssid[0] && st->row_count < WIFI_UI_MAX_ROWS) {
        BOOL found = FALSE;
        for (int i = 0; i < st->row_count; i++) {
            if (wb_strcmp(st->row_ssid[i], st->wifi_ssid) == 0) { found = TRUE; break; }
        }
        if (!found) {
            int r = st->row_count++;
            st->row_is_ap[r] = 0;
            wb_strncpy(st->row_ssid[r], st->wifi_ssid, 32);
            st->row_ssid[r][32] = '\0';
            st->row_sec[r] = st->wifi_sec;
            wb_snprintf(st->row_text[r], sizeof(st->row_text[r]),
                        "[Saved]    %-11s  %s",
                        g_wifi_sec_lbls[st->wifi_sec % 5], st->wifi_ssid);
            st->row_ptrs[r] = st->row_text[r];
        }
    }
    if (st->row_count == 0) {
        st->row_is_ap[0] = 0;
        st->row_ssid[0][0] = '\0';
        st->row_sec[0] = 0;
        wb_strcpy(st->row_text[0], "(No Wi-Fi networks found - click Search Wi-Fi)");
        st->row_ptrs[0] = st->row_text[0];
        st->row_count = 1;
    }
    st->row_ptrs[st->row_count] = NULL;
    if (st->row_sel >= st->row_count) st->row_sel = 0;
    if (refresh_list && st->g_list) {
        struct TagItem lt[] = {
            { GTLV_Labels, (IPTR)st->row_ptrs },
            { GTLV_Selected, (IPTR)st->row_sel },
            { TAG_DONE, 0 }
        };
        GT_SetGadgetAttrsA(st->g_list, NULL, NULL, lt);
    }
}

static void net_ini_load(net_pref_st_t *st) {
    st->use_dhcp = TRUE;
    wb_strcpy(st->ip, "192.168.1.50");
    wb_strcpy(st->mask, "255.255.255.0");
    wb_strcpy(st->gw, "192.168.1.1");
    wb_strcpy(st->dns, "8.8.8.8");
    st->wifi_ssid[0] = 0;
    st->wifi_psk[0] = 0;
    st->wifi_sec = 0; /* Default to Auto-discover */
    st->wifi_auto = TRUE;
    UBYTE *buf = NULL; ULONG len = 0;
    if (wb_file_read_all(NET_PREFS_INI, &buf, &len) != 0 || !buf) return;
    char *s = (char *)buf;
    while (*s) {
        char line[160]; size_t k = 0;
        while (*s && *s != '\n' && k + 1 < sizeof(line)) line[k++] = *s++;
        if (*s == '\n') s++;
        line[k] = 0;
        char *eq = (char *)wb_strchr(line, '=');
        if (!eq) continue;
        *eq++ = 0;
        if (wb_strcmp(line, "dhcp") == 0) st->use_dhcp = (wb_atoi(eq) != 0);
        else if (wb_strcmp(line, "ip") == 0 && eq[0]) wb_strncpy(st->ip, eq, sizeof(st->ip) - 1);
        else if (wb_strcmp(line, "mask") == 0 && eq[0]) wb_strncpy(st->mask, eq, sizeof(st->mask) - 1);
        else if (wb_strcmp(line, "gw") == 0 && eq[0]) wb_strncpy(st->gw, eq, sizeof(st->gw) - 1);
        else if (wb_strcmp(line, "dns") == 0 && eq[0]) wb_strncpy(st->dns, eq, sizeof(st->dns) - 1);
        else if (wb_strcmp(line, "wifi_ssid") == 0) wb_strncpy(st->wifi_ssid, eq, sizeof(st->wifi_ssid) - 1);
        else if (wb_strcmp(line, "wifi_psk") == 0) wb_strncpy(st->wifi_psk, eq, sizeof(st->wifi_psk) - 1);
        else if (wb_strcmp(line, "wifi_sec") == 0) st->wifi_sec = wb_atoi(eq) % 5;
        else if (wb_strcmp(line, "wifi_auto") == 0) st->wifi_auto = (wb_atoi(eq) != 0);
    }
    wb_free(buf);
}

static void net_ini_save(const net_pref_st_t *st) {
    char out[512];
    int n = wb_snprintf(out, sizeof(out),
                        "[network]\ndhcp=%d\nip=%s\nmask=%s\ngw=%s\ndns=%s\n"
                        "[wifi]\nwifi_ssid=%s\nwifi_psk=%s\nwifi_sec=%d\nwifi_auto=%d\n",
                        st->use_dhcp ? 1 : 0, st->ip, st->mask, st->gw, st->dns,
                        st->wifi_ssid, st->wifi_psk, st->wifi_sec, st->wifi_auto ? 1 : 0);
    if (n > 0) (void)wb_file_write_all(NET_PREFS_INI, out, (ULONG)n);
}

static void net_sync_from_ui(net_pref_st_t *st) {
    if (st->g_dhcp) st->use_dhcp = gt_get_val(st->g_dhcp) ? TRUE : FALSE;
    if (st->g_ip && st->g_ip->SpecialInfo) wb_strncpy(st->ip, ((struct StringInfo *)st->g_ip->SpecialInfo)->Buffer, sizeof(st->ip) - 1);
    if (st->g_mask && st->g_mask->SpecialInfo) wb_strncpy(st->mask, ((struct StringInfo *)st->g_mask->SpecialInfo)->Buffer, sizeof(st->mask) - 1);
    if (st->g_gw && st->g_gw->SpecialInfo) wb_strncpy(st->gw, ((struct StringInfo *)st->g_gw->SpecialInfo)->Buffer, sizeof(st->gw) - 1);
    if (st->g_dns && st->g_dns->SpecialInfo) wb_strncpy(st->dns, ((struct StringInfo *)st->g_dns->SpecialInfo)->Buffer, sizeof(st->dns) - 1);
    if (st->g_ssid && st->g_ssid->SpecialInfo) wb_strncpy(st->wifi_ssid, ((struct StringInfo *)st->g_ssid->SpecialInfo)->Buffer, sizeof(st->wifi_ssid) - 1);
    if (st->g_psk && st->g_psk->SpecialInfo) wb_strncpy(st->wifi_psk, ((struct StringInfo *)st->g_psk->SpecialInfo)->Buffer, sizeof(st->wifi_psk) - 1);
    if (st->g_sec) st->wifi_sec = (int)(gt_get_val(st->g_sec) % 5U);
    if (st->g_wauto) st->wifi_auto = gt_get_val(st->g_wauto) ? TRUE : FALSE;
}

static void net_pref_close(struct Window *w) {
    net_pref_st_t *st = (net_pref_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}

static void net_pref_draw(struct Window *w, struct RastPort *rp) {
    net_pref_st_t *st = (net_pref_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    k68_net_info_t ni;
    wb_memset(&ni, 0, sizeof(ni));
#ifdef PFS3_FREESTANDING
    net_get_info(&ni);
    k68_wifi_get_status(0, &st->wst);
#endif
    char sip[24], sgw[24], sdns[24];
    net_ip_fmt(ni.ip_be, sip, sizeof(sip));
    net_ip_fmt(ni.gw_be, sgw, sizeof(sgw));
    net_ip_fmt(ni.dns_be, sdns, sizeof(sdns));

    gfx_fill_rect_argb(rp, 10, 6, 528, 52, ni.link_up ? 0xFF1F6A45U : 0xFF1F4E8CU);
    char hdr[128], sub[128], wln[128];
    wb_snprintf(hdr, sizeof(hdr), "Wired NIC: %s | MAC %02X:%02X:%02X:%02X:%02X:%02X",
                ni.present ? (ni.link_up ? "Link UP" : "No Link") : "Not Detected",
                ni.mac[0], ni.mac[1], ni.mac[2], ni.mac[3], ni.mac[4], ni.mac[5]);
    wb_snprintf(sub, sizeof(sub), "IP %s  GW %s  DNS %s  (RX:%u TX:%u)",
                sip, sgw, sdns, (unsigned)ni.rx_pkts, (unsigned)ni.tx_pkts);
#ifdef PFS3_FREESTANDING
    if (st->wst.present) {
        if (st->wst.connected) {
            wb_snprintf(wln, sizeof(wln), "Wi-Fi: CONNECTED to %s (Ch %u, %u%%) | %s",
                        st->wst.ssid, (unsigned)st->wst.channel, (unsigned)st->wst.quality_pct, st->wst.name);
        } else {
            wb_snprintf(wln, sizeof(wln), "Wi-Fi: %s | FW:%s | RF-Kill:%s",
                        st->wst.name, st->wst.fw_loaded ? "OK" : "missing",
                        st->wst.rfkill_hw ? "ON" : "OFF");
        }
    } else {
        wb_strcpy(wln, "Wi-Fi: No adapter detected (WPA1/WPA2 auto-discovery ready)");
    }
#else
    wb_strcpy(wln, "Wi-Fi: Host preview (no hardware radio)");
#endif
    gfx_draw_text_argb(rp, 18, 20, hdr, -1, 0xFFFFFFFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 18, 35, sub, -1, 0xFFDCEBFFU, 0, FALSE);
    gfx_draw_text_argb(rp, 18, 50, wln, -1, 0xFFFFEFA8U, 0, FALSE);

    gfx_draw_text_argb(rp, 14, 158, "Wi-Fi Networks (auto-discovers WPA/WPA2):", -1, 0xFF1F4E8CU, 0, FALSE);

    gfx_fill_rect_argb(rp, 10, 398, 528, 22, 0xFF2B4C7EU);
    gfx_draw_text_argb(rp, 16, 413, st->status, -1, 0xFFFFFFFFU, 0, FALSE);
}

static void net_pref_ev(struct Window *w, struct IntuiMessage *m) {
    net_pref_st_t *st = (net_pref_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { net_pref_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        net_sync_from_ui(st);
        if (gid == 15) { /* SSID ListView selection */
            int sel = (int)gt_get_val(st->g_list);
            if (sel >= 0 && sel < st->row_count) {
                st->row_sel = sel;
                if (st->row_ssid[sel][0]) {
                    wb_strncpy(st->wifi_ssid, st->row_ssid[sel], sizeof(st->wifi_ssid) - 1);
                    st->wifi_ssid[sizeof(st->wifi_ssid) - 1] = '\0';
                    st->wifi_sec = st->row_sec[sel] % 5;
                    if (st->g_ssid) {
                        struct TagItem ts[] = { { GTST_String, (IPTR)st->wifi_ssid }, { TAG_DONE, 0 } };
                        GT_SetGadgetAttrsA(st->g_ssid, w, NULL, ts);
                    }
                    if (st->g_sec) {
                        struct TagItem tc[] = { { GTCY_Active, (IPTR)st->wifi_sec }, { TAG_DONE, 0 } };
                        GT_SetGadgetAttrsA(st->g_sec, w, NULL, tc);
                    }
#ifdef PFS3_FREESTANDING
                    if (st->row_is_ap[sel] && sel < st->ap_count) {
                        wb_snprintf(st->status, sizeof(st->status),
                                    "Selected '%s' (%s, Ch %u, %u%%, %s)",
                                    st->aps[sel].ssid, st->aps[sel].sec_label,
                                    (unsigned)st->aps[sel].channel, (unsigned)st->aps[sel].quality_pct,
                                    st->aps[sel].bssid);
                    } else
#endif
                    {
                        wb_snprintf(st->status, sizeof(st->status),
                                    "Selected saved SSID '%s' (%s).",
                                    st->wifi_ssid, g_wifi_sec_lbls[st->wifi_sec % 5]);
                    }
                }
            }
        } else if (gid == 14) { /* Search Wi-Fi */
#ifdef PFS3_FREESTANDING
            int rc = k68_wifi_scan(0);
            net_wifi_rebuild_rows(st, TRUE);
            if (rc >= 0) {
                wb_snprintf(st->status, sizeof(st->status), "Found %d Wi-Fi network(s). Click one to select.", st->ap_count);
            } else {
                wb_strncpy(st->status, st->wst.msg[0] ? st->wst.msg : "Wi-Fi scan failed.", sizeof(st->status) - 1);
            }
#else
            net_wifi_rebuild_rows(st, TRUE);
            wb_strcpy(st->status, "Search Wi-Fi (host preview: no hardware radio).");
#endif
        } else if (gid == 10) { /* Apply / DHCP */
            net_ini_save(st);
#ifdef PFS3_FREESTANDING
            if (st->use_dhcp) {
                int rc = net_dhcp_acquire(2500);
                wb_strcpy(st->status, rc == 0 ? "DHCP lease acquired." : "DHCP failed (no wired link/server).");
            } else {
                uint32_t ip = bsd_inet_addr(st->ip);
                uint32_t mk = bsd_inet_addr(st->mask);
                uint32_t gw = bsd_inet_addr(st->gw);
                uint32_t dn = bsd_inet_addr(st->dns);
                net_set_static(ip, mk, gw, dn);
                wb_strcpy(st->status, "Applied static IPv4 settings.");
            }
#else
            wb_strcpy(st->status, "Saved settings (host preview).");
#endif
        } else if (gid == 11) { /* Connect WiFi (with auto-discovery) */
            net_ini_save(st);
#ifdef PFS3_FREESTANDING
            int rc = k68_wifi_connect(0, st->wifi_ssid, st->wifi_psk, st->wifi_sec);
            net_wifi_rebuild_rows(st, TRUE);
            if (rc == 0) {
                wb_strncpy(st->status, st->wst.msg[0] ? st->wst.msg : "Wi-Fi connected.", sizeof(st->status) - 1);
            } else {
                wb_strncpy(st->status, st->wst.msg[0] ? st->wst.msg : "Wi-Fi connect failed.", sizeof(st->status) - 1);
            }
#else
            wb_strcpy(st->status, "Saved Wi-Fi profile (host preview).");
#endif
        } else if (gid == 16) { /* Disconnect WiFi */
#ifdef PFS3_FREESTANDING
            (void)k68_wifi_disconnect(0);
            net_wifi_rebuild_rows(st, TRUE);
            wb_strncpy(st->status, st->wst.msg[0] ? st->wst.msg : "Wi-Fi disconnected.", sizeof(st->status) - 1);
#else
            wb_strcpy(st->status, "Disconnected (host preview).");
#endif
        } else if (gid == 12) { /* Save */
            net_ini_save(st);
            net_pref_close(w);
            return;
        } else if (gid == 13) { /* Cancel */
            net_pref_close(w);
            return;
        }
        intuition_redraw_window(w);
    }
}

void wb_app_prefs_network(void) {
    net_pref_st_t *st = (net_pref_st_t *)wb_zalloc(sizeof(net_pref_st_t));
    if (!st) return;
    net_ini_load(st);
    net_wifi_rebuild_rows(st, FALSE);
#ifdef PFS3_FREESTANDING
    if (st->wst.msg[0]) wb_strncpy(st->status, st->wst.msg, sizeof(st->status) - 1);
    else wb_strcpy(st->status, "Click Search Wi-Fi to scan nearby networks.");
#else
    wb_strcpy(st->status, "Network & Wi-Fi settings saved to ENVARC:Sys/network.ini");
#endif

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget nd = { 16, 86, 18, 16, (STRPTR)"Use DHCP (wired)", NULL, 1, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem td[] = { { GTCB_Checked, st->use_dhcp ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_dhcp = g = CreateGadgetA(CHECKBOX_KIND, g, &nd, td);

    struct NewGadget ni = { 92, 110, 168, 20, (STRPTR)"IP Addr:", NULL, 2, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem ti[] = { { GTST_String, (IPTR)st->ip }, { GTST_MaxChars, 22 }, { TAG_DONE, 0 } };
    st->g_ip = g = CreateGadgetA(STRING_KIND, g, &ni, ti);
    struct NewGadget nm = { 356, 110, 176, 20, (STRPTR)"Netmask:", NULL, 3, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tm[] = { { GTST_String, (IPTR)st->mask }, { GTST_MaxChars, 22 }, { TAG_DONE, 0 } };
    st->g_mask = g = CreateGadgetA(STRING_KIND, g, &nm, tm);
    struct NewGadget ng = { 92, 136, 168, 20, (STRPTR)"Gateway:", NULL, 4, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tg[] = { { GTST_String, (IPTR)st->gw }, { GTST_MaxChars, 22 }, { TAG_DONE, 0 } };
    st->g_gw = g = CreateGadgetA(STRING_KIND, g, &ng, tg);
    struct NewGadget nns = { 356, 136, 176, 20, (STRPTR)"DNS:", NULL, 5, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tns[] = { { GTST_String, (IPTR)st->dns }, { GTST_MaxChars, 22 }, { TAG_DONE, 0 } };
    st->g_dns = g = CreateGadgetA(STRING_KIND, g, &nns, tns);

    struct NewGadget bsc = { 418, 164, 114, 22, (STRPTR)"Search Wi-Fi", NULL, 14, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bsc, NULL);

    struct NewGadget nlv = { 14, 192, 518, 118, NULL, NULL, 15, 0, NULL, NULL };
    struct TagItem tlv[] = { { GTLV_Labels, (IPTR)st->row_ptrs }, { GTLV_Selected, (IPTR)st->row_sel }, { TAG_DONE, 0 } };
    st->g_list = g = CreateGadgetA(LISTVIEW_KIND, g, &nlv, tlv);

    struct NewGadget ns = { 92, 320, 220, 20, (STRPTR)"WiFi SSID:", NULL, 6, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem ts[] = { { GTST_String, (IPTR)st->wifi_ssid }, { GTST_MaxChars, 32 }, { TAG_DONE, 0 } };
    st->g_ssid = g = CreateGadgetA(STRING_KIND, g, &ns, ts);
    struct NewGadget nsc = { 386, 320, 146, 20, (STRPTR)"Sec:", NULL, 7, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tsc[] = { { GTCY_Labels, (IPTR)g_wifi_sec_lbls }, { GTCY_Active, (IPTR)(st->wifi_sec % 5) }, { TAG_DONE, 0 } };
    st->g_sec = g = CreateGadgetA(CYCLE_KIND, g, &nsc, tsc);
    struct NewGadget np = { 92, 348, 220, 20, (STRPTR)"Password:", NULL, 8, PLACETEXT_LEFT, NULL, NULL };
    struct TagItem tp[] = { { GTST_String, (IPTR)st->wifi_psk }, { GTST_MaxChars, 64 }, { TAG_DONE, 0 } };
    st->g_psk = g = CreateGadgetA(STRING_KIND, g, &np, tp);
    struct NewGadget nwa = { 334, 350, 18, 16, (STRPTR)"Auto-Connect", NULL, 9, PLACETEXT_RIGHT, NULL, NULL };
    struct TagItem twa[] = { { GTCB_Checked, st->wifi_auto ? 1U : 0U }, { TAG_DONE, 0 } };
    st->g_wauto = g = CreateGadgetA(CHECKBOX_KIND, g, &nwa, twa);

    struct NewGadget ba = { 14, 384, 108, 24, (STRPTR)"Apply / DHCP", NULL, 10, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ba, NULL);
    struct NewGadget bw = { 130, 384, 108, 24, (STRPTR)"Connect WiFi", NULL, 11, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bw, NULL);
    struct NewGadget bd = { 246, 384, 96, 24, (STRPTR)"Disconnect", NULL, 16, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bd, NULL);
    struct NewGadget bsv = { 350, 384, 88, 24, (STRPTR)"Save", NULL, 12, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &bsv, NULL);
    struct NewGadget bcn = { 446, 384, 86, 24, (STRPTR)"Cancel", NULL, 13, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &bcn, NULL);
    st->glist = glist;

    struct TagItem wt[] = {
        { WA_Left, 200 }, { WA_Top, 92 }, { WA_Width, 558 }, { WA_Height, 456 },
        { WA_Title, (IPTR)"Network & Wi-Fi Preferences" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = net_pref_draw; w->OnEvent = net_pref_ev; w->OnClose = net_pref_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

static const pref_cli_desc_t g_pref_cli_table[] = {
    { "font",       "font.prefs",       wb_pref_load_font,       wb_pref_save_font,       wb_app_prefs_font },
    { "menu",       "menu.prefs",       wb_pref_load_menu,       wb_pref_save_menu,       wb_app_prefs_menu },
    { "usb",        "usb.prefs",        NULL,                    NULL,                    wb_app_prefs_usb },
    { "network",    "network.prefs",    NULL,                    NULL,                    wb_app_prefs_network },
    { "wifi",        "network.prefs",    NULL,                    NULL,                    wb_app_prefs_network },
    { "bluetooth",   "bluetooth.prefs",  NULL,                    NULL,                    wb_app_prefs_bluetooth },
    { "joypad",      "joypad.prefs",     NULL,                    NULL,                    wb_app_prefs_joypad },
    { "controller",  "joypad.prefs",     NULL,                    NULL,                    wb_app_prefs_joypad },
    { "shares",      "shares.prefs",     NULL,                    NULL,                    wb_app_prefs_shares },
    { "netannounce", "shares.prefs",     NULL,                    NULL,                    wb_app_prefs_shares },
    { "devicesetup", "devicesetup.prefs",NULL,                    NULL,                    wb_app_prefs_devicesetup },
    { "x86apps",     "x86apps.prefs",    NULL,                    NULL,                    wb_app_prefs_x86apps },
    { "x64apps",     "x86apps.prefs",    NULL,                    NULL,                    wb_app_prefs_x86apps },
    { "mesa3d",      "mesa3d.prefs",     NULL,                    NULL,                    wb_app_prefs_mesa3d },
    { "opengl",      "mesa3d.prefs",     NULL,                    NULL,                    wb_app_prefs_mesa3d },
    { "vulkan",      "mesa3d.prefs",     NULL,                    NULL,                    wb_app_prefs_mesa3d },
    { "warp3d",      "mesa3d.prefs",     NULL,                    NULL,                    wb_app_prefs_mesa3d },
    { "x11",         "x11wayland.prefs", NULL,                    NULL,                    wb_app_prefs_x11wayland },
    { "xorg",        "x11wayland.prefs", NULL,                    NULL,                    wb_app_prefs_x11wayland },
    { "xaix",        "x11wayland.prefs", NULL,                    NULL,                    wb_app_prefs_x11wayland },
    { "wayland",     "x11wayland.prefs", NULL,                    NULL,                    wb_app_prefs_x11wayland },
    { "x11wayland",  "x11wayland.prefs", NULL,                    NULL,                    wb_app_prefs_x11wayland },
    { "displaygfx",  "x11wayland.prefs", NULL,                    NULL,                    wb_app_prefs_x11wayland },
    { "gles",        "mesa3d.prefs",     NULL,                    NULL,                    wb_app_prefs_mesa3d },
    { "webgl",       "mesa3d.prefs",     NULL,                    NULL,                    wb_app_prefs_mesa3d },
    { "internet",      "internet.ini",   NULL,                    NULL,                    wb_app_prefs_internet },
    { "internetprefs", "internet.ini",   NULL,                    NULL,                    wb_app_prefs_internet },
    { "browser",       "internet.ini",   NULL,                    NULL,                    wb_app_prefs_internet },
    { "useragent",     "internet.ini",   NULL,                    NULL,                    wb_app_prefs_internet },
    { "palette",    "palette.prefs",    wb_pref_load_palette,    wb_pref_save_palette,    wb_app_prefs_palette },
    { "wbpattern",  "wbpattern.prefs",  wb_pref_load_wbpattern,  wb_pref_save_wbpattern,  wb_app_prefs_wbpattern },
    { "screenmode", "screenmode.prefs", wb_pref_load_screenmode, wb_pref_save_screenmode, wb_app_prefs_screenmode },
    { "overscan",   "overscan.prefs",   wb_pref_load_overscan,   wb_pref_save_overscan,   wb_app_prefs_overscan },
    { "pointer",    "pointer.prefs",    wb_pref_load_pointer,    wb_pref_save_pointer,    wb_app_prefs_pointer },
    { "input",      "input.prefs",      wb_pref_load_input,      wb_pref_save_input,      wb_app_prefs_input },
    { "locale",     "locale.prefs",     wb_pref_load_locale,     wb_pref_save_locale,     wb_app_prefs_locale },
    { "icontrol",   "icontrol.prefs",   wb_pref_load_icontrol,   wb_pref_save_icontrol,   wb_app_prefs_icontrol },
    { "workbench",  "workbench.prefs",  wb_pref_load_workbench,  wb_pref_save_workbench,  wb_app_prefs_workbench },
    { "printergfx", "printergfx.prefs", wb_pref_load_printergfx, wb_pref_save_printergfx, wb_app_prefs_printer_gfx },
    { "printerps",  "printerps.prefs",  wb_pref_load_printerps,  wb_pref_save_printerps,  wb_app_prefs_printer_ps },
    { "sound",      "sound.prefs",      wb_pref_load_sound,      wb_pref_save_sound,      wb_app_prefs_sound },
    { "serial",     "serial.prefs",     wb_pref_load_serial,     wb_pref_save_serial,     wb_app_prefs_serial },
    { "asl",        "asl.prefs",        wb_pref_load_asl,        wb_pref_save_asl,        wb_app_prefs_asl },
    { "reaction",   "reaction.prefs",   wb_pref_load_reaction,   wb_pref_save_reaction,   wb_app_prefs_reaction },
    { "themes",     "theme.prefs",      wb_pref_load_theme,      wb_pref_save_theme,      wb_app_prefs_themes },
    { "iconsets",   "iconset.prefs",    wb_pref_load_iconset,    wb_pref_save_iconset,    wb_app_prefs_iconsets },
    { "printer",    "printer.prefs",    NULL,                    NULL,                    wb_app_prefs_printer },
    { NULL, NULL, NULL, NULL, NULL }
};

int wb_prefs_cli(const char *pref_name, const char *args) {
    const pref_cli_desc_t *d = NULL;
    char from_path[160];
    BOOL do_use = FALSE, do_save = FALSE, do_edit = FALSE;
    const char *p = args ? args : "";
    char tok[160];
    int i;

    if (!pref_name || !pref_name[0]) return 10;
    for (i = 0; g_pref_cli_table[i].name; i++) {
        if (wb_stricmp(g_pref_cli_table[i].name, pref_name) == 0) {
            d = &g_pref_cli_table[i];
            break;
        }
    }
    if (!d) return 10;

    from_path[0] = '\0';
    while (*p) {
        pref_cli_tok(&p, tok, sizeof(tok));
        if (!tok[0]) break;
        if (wb_stricmp(tok, "FROM") == 0) {
            pref_cli_tok(&p, from_path, sizeof(from_path));
        } else if (wb_stricmp(tok, "USE") == 0) {
            do_use = TRUE;
        } else if (wb_stricmp(tok, "SAVE") == 0) {
            do_save = TRUE;
        } else if (wb_stricmp(tok, "EDIT") == 0) {
            do_edit = TRUE;
        } else if (!from_path[0]) {
            wb_strncpy(from_path, tok, sizeof(from_path) - 1);
            from_path[sizeof(from_path) - 1] = '\0';
        }
    }

    if (!do_use && !do_save && !do_edit && !from_path[0]) {
        do_edit = TRUE;
    }

    if (do_edit && !do_use && !do_save && !from_path[0]) {
        if (wb_desktop_is_running() && d->open_gui) {
            d->open_gui();
            return 0;
        }
    }

    /* Load FROM file or ENVARC:Sys/<file> */
    {
        char src[160];
        if (from_path[0]) wb_strncpy(src, from_path, sizeof(src) - 1);
        else wb_snprintf(src, sizeof(src), "ENVARC:Sys/%s", d->file);
        src[sizeof(src) - 1] = '\0';

        if (wb_stricmp(d->name, "printer") == 0) {
            k68_prn_prefs_t pp;
            ULONG got = 0;
            UBYTE psize = 0, qual = 0;
            prn_get_prefs(&pp);
            (void)wb_pref_load_printer_ex(src, &g_wb_prefs, &psize, &qual, &pp, (ULONG)sizeof(pp), &got);
            prn_set_prefs(&pp);
            if (do_use || do_save) pref_save_printer_pair(do_save, &pp);
        } else {
            int lrc = d->load_fn ? d->load_fn(src, &g_wb_prefs) : -1;
            if (lrc != 0 && !from_path[0]) {
                wb_snprintf(src, sizeof(src), "ENV:Sys/%s", d->file);
                if (d->load_fn) lrc = d->load_fn(src, &g_wb_prefs);
            }
            if (lrc != 0) {
#ifdef PFS3_FREESTANDING
                kcon_printf("%s: cannot read '%s'\n", d->name, src);
#endif
                return 5;
            }
            if (do_use || do_save) {
                if (d->save_fn) pref_save_pair(d->file, do_save, d->save_fn);
            }
        }
    }

    /* Apply active settings live */
    if (wb_stricmp(d->name, "input") == 0 && g_wb_prefs.inp_keymap[0]) {
        keymap_load_by_name(g_wb_prefs.inp_keymap);
    } else if (wb_stricmp(d->name, "locale") == 0 && g_wb_prefs.locale_name[0]) {
        locale_set_default(g_wb_prefs.locale_name);
    } else if (wb_stricmp(d->name, "workbench") == 0) {
        wb_desktop_set_show_pc_vols(g_wb_prefs.wb_show_pc_vols);
    } else if (wb_stricmp(d->name, "overscan") == 0 && g_wb_prefs.border_color) {
        gfx_set_border_color(g_wb_prefs.border_color);
    } else if (wb_stricmp(d->name, "palette") == 0) {
        g_wb_prefs.wb_pat_c0 = g_wb_prefs.palette[0];
        g_wb_prefs.wb_pat_c1 = gfx_argb_shade(g_wb_prefs.palette[0], gfx_argb_luma(g_wb_prefs.palette[0]) < 110 ? 22 : -18);
    } else if (wb_stricmp(d->name, "screenmode") == 0) {
        gfx_set_display_mode(g_wb_prefs.mode_id, g_wb_prefs.scr_w, g_wb_prefs.scr_h,
                             g_wb_prefs.scr_depth ? g_wb_prefs.scr_depth : 32,
                             g_wb_prefs.scr_flags, g_wb_prefs.oscan_x, g_wb_prefs.oscan_y);
    }
    if (wb_desktop_is_running()) {
        wb_desktop_apply_prefs();
        wb_desktop_redraw_all();
    }

#ifdef PFS3_FREESTANDING
    kcon_printf("%s: %s%s%s OK (ENV:Sys/%s)\n", d->name,
                do_save ? "SAVE" : (do_use ? "USE" : "LOAD"),
                from_path[0] ? " FROM " : "",
                from_path[0] ? from_path : "",
                d->file);
#endif
    if (do_edit && wb_desktop_is_running() && d->open_gui) d->open_gui();
    return 0;
}
