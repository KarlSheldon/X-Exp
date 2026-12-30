#include "wb_port.h"
#include "k68_kernel.h"
#include "workbench_apps.h"
#include "workbench/workbench.h"
#include "libraries/diskfont.h"
#include "libraries/gadtools.h"
#include "libraries/asl.h"
#include "libraries/printer_pdf.h"
#include "datatypes/datatypes.h"
#include "intuition/intuition.h"
#include "graphics/displayinfo.h"
#include "libraries/keymap.h"

/* Clean-room Workbench 3.1/3.2 Tools:
 *   Calculator, IconEdit, TextEdit/MEmacs, ShowConfig, KeyShow,
 *   FontViewer (live 4-engine showcase: Bitmap/Intellifont/TTF/OTF!),
 *   PrintFiles, CMD, GraphicDump, InitPrinter, PrepCard, Lacer */

/* ==================== Calculator ==================== */
typedef struct calc_st {
    double acc;
    char op;
    BOOL new_num;
    char disp[32];
    struct Gadget *glist;
} calc_st_t;

static double calc_parse_double(const char *s) {
    if (!s) return 0.0;
    BOOL neg = FALSE;
    if (*s == '-') { neg = TRUE; s++; }
    else if (*s == '+') s++;
    double v = 0.0, frac = 0.1;
    BOOL dot = FALSE;
    while (*s) {
        if (*s == '.' && !dot) { dot = TRUE; s++; continue; }
        if (*s < '0' || *s > '9') break;
        if (!dot) v = v * 10.0 + (double)(*s - '0');
        else { v += (double)(*s - '0') * frac; frac *= 0.1; }
        s++;
    }
    return neg ? -v : v;
}

static void calc_fmt_double(double v, char *out, size_t sz) {
    if (v != v) { wb_strncpy(out, "ERR", sz - 1); return; }
    BOOL neg = (v < 0.0);
    if (neg) v = -v;
    if (v >= 1e12) { wb_strncpy(out, "OVERFLOW", sz - 1); return; }
    long long iv = (long long)v;
    double rem = v - (double)iv;
    long long fv = (long long)(rem * 1000000.0 + 0.5);
    if (fv >= 1000000LL) { iv++; fv -= 1000000LL; }
    if (fv == 0) {
        wb_snprintf(out, sz, "%s%lld", neg && iv != 0 ? "-" : "", iv);
    } else {
        char fbuf[16];
        wb_snprintf(fbuf, sizeof(fbuf), "%06lld", fv);
        int fl = (int)wb_strlen(fbuf);
        while (fl > 0 && fbuf[fl - 1] == '0') fbuf[--fl] = 0;
        wb_snprintf(out, sz, "%s%lld.%s", neg ? "-" : "", iv, fbuf);
    }
}

static void calc_draw(struct Window *w, struct RastPort *rp) {
    calc_st_t *cs = (calc_st_t *)w->UserData;
    gfx_fill_rect_argb(rp, 10, 8, 180, 26, 0xFF0E2A1CU);
    gfx_draw_bevel(rp, 10, 8, 180, 26, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    if (cs) {
        WORD tw = TextLength(rp, cs->disp, (ULONG)wb_strlen(cs->disp));
        gfx_draw_text_argb(rp, 182 - tw, 25, cs->disp, -1, 0xFF77FF99U, 0, FALSE);
    }
}

static void calc_key(calc_st_t *cs, char k) {
    if (k >= '0' && k <= '9') {
        if (cs->new_num || wb_strcmp(cs->disp, "0") == 0) { cs->disp[0] = k; cs->disp[1] = 0; cs->new_num = FALSE; }
        else { size_t l = wb_strlen(cs->disp); if (l < 16) { cs->disp[l] = k; cs->disp[l + 1] = 0; } }
    } else if (k == '.') {
        if (cs->new_num) { wb_strcpy(cs->disp, "0."); cs->new_num = FALSE; }
        else if (!wb_strchr(cs->disp, '.')) { size_t l = wb_strlen(cs->disp); if (l < 16) { cs->disp[l] = '.'; cs->disp[l + 1] = 0; } }
    } else if (k == 'n') { /* +/- */
        if (wb_strcmp(cs->disp, "0") != 0 && wb_strcmp(cs->disp, "ERR") != 0) {
            if (cs->disp[0] == '-') { size_t l = wb_strlen(cs->disp); wb_memcpy(cs->disp, cs->disp + 1, l); }
            else { size_t l = wb_strlen(cs->disp); if (l < 16) { for (int i = (int)l; i >= 0; i--) cs->disp[i + 1] = cs->disp[i]; cs->disp[0] = '-'; } }
        }
    } else if (k == 'b' || k == '\b' || k == 127) {
        if (!cs->new_num) {
            size_t l = wb_strlen(cs->disp);
            if (l <= 1 || (l == 2 && cs->disp[0] == '-')) { wb_strcpy(cs->disp, "0"); cs->new_num = TRUE; }
            else cs->disp[l - 1] = 0;
        }
    } else if (k == 'c') { /* Clear entry */
        wb_strcpy(cs->disp, "0"); cs->new_num = TRUE;
    } else if (k == 'A' || k == 'C') { /* Clear all */
        cs->acc = 0.0; cs->op = 0; cs->new_num = TRUE; wb_strcpy(cs->disp, "0");
    } else if (k == '+' || k == '-' || k == '*' || k == '/' || k == '=' || k == '\r' || k == '\n') {
        double v = calc_parse_double(cs->disp);
        BOOL err = FALSE;
        if (cs->op == 0) cs->acc = v;
        else if (cs->op == '+') cs->acc += v;
        else if (cs->op == '-') cs->acc -= v;
        else if (cs->op == '*') cs->acc *= v;
        else if (cs->op == '/') { if (v == 0.0) err = TRUE; else cs->acc /= v; }
        if (err) { wb_strcpy(cs->disp, "DIV/0"); cs->acc = 0.0; cs->op = 0; }
        else { calc_fmt_double(cs->acc, cs->disp, sizeof(cs->disp)); cs->op = (k == '=' || k == '\r' || k == '\n') ? 0 : k; }
        cs->new_num = TRUE;
    }
}

static const char *const g_calc_lbls[20] = {
    "CA","C","BS","/", "7","8","9","*", "4","5","6","-", "1","2","3","+", "+/-","0",".","="
};
static const char g_calc_keys[20] = {
    'A','c','b','/', '7','8','9','*', '4','5','6','-', '1','2','3','+', 'n','0','.','='
};

static void calc_close(struct Window *w) {
    calc_st_t *cs = (calc_st_t *)w->UserData;
    struct Gadget *gl = cs ? cs->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (cs) wb_free(cs);
}
static void calc_ev(struct Window *w, struct IntuiMessage *m) {
    calc_st_t *cs = (calc_st_t *)w->UserData;
    if (!cs) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { calc_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (g && g->GadgetID >= 1 && g->GadgetID <= 20) {
            calc_key(cs, g_calc_keys[g->GadgetID - 1]);
            intuition_redraw_window(w);
        }
    } else if (m->Class == IDCMP_VANILLAKEY) {
        calc_key(cs, (char)m->Code);
        intuition_redraw_window(w);
    }
}

void wb_app_calculator(void) {
    calc_st_t *cs = (calc_st_t *)wb_zalloc(sizeof(calc_st_t));
    if (!cs) return;
    wb_strcpy(cs->disp, "0"); cs->new_num = TRUE;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    for (int i = 0; i < 20; i++) {
        int r = i / 4, c = i % 4;
        struct NewGadget ng = { (WORD)(14 + c * 46), (WORD)(62 + r * 28), 42, 24, (STRPTR)g_calc_lbls[i], NULL, (UWORD)(i + 1), 0, NULL, NULL };
        g = CreateGadgetA(BUTTON_KIND, g, &ng, NULL);
    }
    cs->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 760 }, { WA_Top, 232 }, { WA_Width, 228 }, { WA_Height, 236 },
        { WA_Title, (IPTR)"Calculator" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)cs }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = calc_draw; w->OnEvent = calc_ev; w->OnClose = calc_close; }
    else { FreeGadgets(glist); wb_free(cs); }
    intuition_redraw_all();
}

/* ==================== FontViewer (Interactive Browser & 4-Engine Showcase) ==================== */
static const struct { const char *label; const char *font; UWORD sz; ULONG col; } g_fv_samples[4] = {
    { "1. Amiga Bitmap (diamond.font Hunk / topaz.font):", "diamond.font",    18,  0xFF0055AAU },
    { "2. Intellifont (CGTimes.otag / CGI2 Bezier):",     "CGTimes.otag",    20,  0xFF883300U },
    { "3. TrueType (DejaVuSans.ttf / SFNT glyf):",       "DejaVuSans.ttf",  20,  0xFF003366U },
    { "4. OpenType CFF (Loma.otf / Type 2 CharStr):",     "Loma.otf",        20,  0xFF226622U },
};

typedef struct fv_state {
    struct TextFont *hdr_tf;
    struct TextFont *samples[4];
    struct TextFont *bold_tf;
    struct AvailFontsHeader *afh;
    int map[96];
    const char *names[96];
    int n_names;
    int sel;
    UWORD sz;
    BOOL bold, italic, under;
    BOOL showcase_mode;
    struct TextFont *cur_tf;
    struct Gadget *glist;
    struct Gadget *g_list;
    struct Gadget *g_list_prev;
} fv_state_t;

static UBYTE fv_style(const fv_state_t *fs) {
    return (UBYTE)((fs->bold ? FSF_BOLD : 0) | (fs->italic ? FSF_ITALIC : 0) | (fs->under ? FSF_UNDERLINED : 0));
}

static void fv_reload_cur(fv_state_t *fs) {
    if (fs->cur_tf) { CloseFont(fs->cur_tf); fs->cur_tf = NULL; }
    if (!fs->afh || fs->sel < 0 || fs->sel >= fs->n_names) return;
    struct TextAttr ta = { fs->afh->afh_Entries[fs->map[fs->sel]].af_Attr.ta_Name, fs->sz, fv_style(fs), 0 };
    fs->cur_tf = OpenDiskFont(&ta);
}

static const char *fv_kind_name(UBYTE k) {
    if (k == FONTKIND_INTELLIFONT) return "Intellifont CGI2";
    if (k == FONTKIND_TRUETYPE)    return "TrueType SFNT";
    if (k == FONTKIND_OPENTYPE)    return "OpenType CFF/WOFF";
    if (k == FONTKIND_BDF_PSF)     return "BDF/PSF Bitmap";
    return "Amiga Bitmap";
}

static void fontviewer_draw(struct Window *w, struct RastPort *rp) {
    fv_state_t *fs = (fv_state_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    gfx_fill_rect_argb(rp, 0, 0, iw, ih, 0xFFEEEEEEU);
    gfx_fill_rect_argb(rp, 0, 0, iw, 24, 0xFF2B4C7EU);
    if (fs && fs->hdr_tf) SetFont(rp, fs->hdr_tf);
    gfx_draw_text_argb(rp, 10, 16,
        (fs && fs->showcase_mode) ? "FontViewer - All-Engine Showcase" : "FontViewer - Universal Font Inspector",
        -1, 0xFFFFFFFFU, 0, FALSE);
    if (!fs) return;

    if (fs->showcase_mode) {
        LONG y = 70;
        for (int i = 0; i < 4; i++) {
            gfx_fill_rect_argb(rp, 10, y - 12, iw - 20, 48, (i & 1) ? 0xFFF4F6F9U : 0xFFFAFAF5U);
            gfx_draw_bevel(rp, 10, y - 12, iw - 20, 48, TRUE, 0xFFFFFFFFU, 0xFFCCCCCCU);
            if (fs->hdr_tf) SetFont(rp, fs->hdr_tf);
            gfx_draw_text_argb(rp, 18, y + 1, g_fv_samples[i].label, -1, 0xFF444444U, 0, FALSE);
            if (fs->samples[i]) {
                SetFont(rp, fs->samples[i]);
                gfx_draw_text_argb(rp, 18, y + 27, "Amiga 68060 OS 3.2 - AaBbCc 0123 \xC2\xA3\xC2\xA9 \xC3\xA9\xC3\xBC\xC3\xB1",
                                   -1, g_fv_samples[i].col, 0, FALSE);
            }
            y += 54;
        }
        if (fs->bold_tf) {
            SetFont(rp, fs->bold_tf);
            gfx_draw_text_argb(rp, 18, y + 12, "DejaVuSerif Bold: AmI x64 Rom v.07 / PFS3 / glibc 2.39", -1, 0xFF111111U, 0, FALSE);
        }
        return;
    }

    /* Inspector pane to the right of ListView */
    LONG px = 202, pw = iw - 212;
    if (pw < 120) pw = 120;
    gfx_fill_rect_argb(rp, px, 56, pw, ih - 64, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, px, 56, pw, ih - 64, TRUE, 0xFFFFFFFFU, 0xFF666666U);
    if (fs->cur_tf) {
        BOOL old_clip = rp->HasClip;
        struct Rectangle old_bounds = rp->ClipBounds;
        LONG cx0 = rp->OriginX + px + 2;
        LONG cy0 = rp->OriginY + 58;
        LONG cx1 = rp->OriginX + px + pw - 3;
        LONG cy1 = rp->OriginY + ih - 10;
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

            struct TextFont *tf = fs->cur_tf;
            if (fs->hdr_tf) SetFont(rp, fs->hdr_tf);
            char meta[160];
            wb_snprintf(meta, sizeof(meta), "Family: %s  (%s)",
                        tf->tf_FamilyName[0] ? tf->tf_FamilyName : tf->tf_FontName, fv_kind_name(tf->tf_FontKind));
            gfx_draw_text_argb(rp, px + 8, 72, meta, -1, 0xFF003388U, 0, FALSE);
            wb_snprintf(meta, sizeof(meta), "%upx X:%u BL:%u Glyphs:%u UPEM:%u %s",
                        (unsigned)tf->tf_YSize, (unsigned)tf->tf_XSize, (unsigned)tf->tf_Baseline,
                        (unsigned)tf->tf_NumGlyphs, (unsigned)tf->tf_Upem,
                        (tf->tf_Flags & FPF_PROPORTIONAL) ? "Prop" : "Mono");
            gfx_draw_text_argb(rp, px + 8, 86, meta, -1, 0xFF333333U, 0, FALSE);

            SetFont(rp, tf);
            SetSoftStyle(rp, fv_style(fs), FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED);
            LONG sy = 98 + (LONG)tf->tf_Baseline;
            gfx_draw_text_argb(rp, px + 8, sy, "The quick brown fox jumps", -1, 0xFF000000U, 0, FALSE);
            sy += (LONG)tf->tf_YSize + 4;
            gfx_draw_text_argb(rp, px + 8, sy, "AV To 0123456789 \xC2\xA3\xC2\xA9\xC2\xAE \xC3\xA9\xC3\xBC\xC3\xB1", -1, 0xFF113366U, 0, FALSE);
            SetSoftStyle(rp, 0, FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED);

            /* Compact ISO-8859-1 character map grid */
            if (fs->hdr_tf) SetFont(rp, fs->hdr_tf);
            LONG cy = sy + 18;
            if (cy + 80 < ih - 12) {
                gfx_draw_text_argb(rp, px + 8, cy, "ISO-8859-1 Map (0x20..0x7E, 0xA0..0xFF):", -1, 0xFF666666U, 0, FALSE);
                cy += 14;
                SetFont(rp, fs->hdr_tf);
                char row[72];
                for (int r = 0; r < 6 && cy + r * 12 < ih - 16; r++) {
                    int base = (r < 3) ? (0x20 + r * 32) : (0xA0 + (r - 3) * 32);
                    int k = 0;
                    for (int c = 0; c < 32; c++) {
                        int cp = base + c;
                        if (cp == 0x7F) row[k++] = ' ';
                        else if (cp < 0x80) row[k++] = (char)cp;
                        else {
                            row[k++] = (char)(0xC0 | ((cp >> 6) & 0x03));
                            row[k++] = (char)(0x80 | (cp & 0x3F));
                        }
                    }
                    row[k] = 0;
                    gfx_draw_text_argb(rp, px + 8, cy + r * 12, row, k, 0xFF222222U, 0, FALSE);
                }
            }
        }
        rp->HasClip = old_clip;
        rp->ClipBounds = old_bounds;
    }
}

static void fontviewer_event(struct Window *w, struct IntuiMessage *m) {
    fv_state_t *fs = (fv_state_t *)w->UserData;
    if (!fs) return;
    if (m->Class == IDCMP_CLOSEWINDOW) {
        if (w->OnClose) w->OnClose(w);
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { fs->sel = (int)gt_get_val(g); fv_reload_cur(fs); intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { fs->sz = (UWORD)gt_get_val(g); fv_reload_cur(fs); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) { fs->bold = (BOOL)gt_get_val(g); fv_reload_cur(fs); intuition_redraw_window(w); }
        else if (g->GadgetID == 4) { fs->italic = (BOOL)gt_get_val(g); fv_reload_cur(fs); intuition_redraw_window(w); }
        else if (g->GadgetID == 5) { fs->under = (BOOL)gt_get_val(g); fv_reload_cur(fs); intuition_redraw_window(w); }
        else if (g->GadgetID == 6) {
            fs->showcase_mode = !fs->showcase_mode;
            if (fs->g_list_prev) fs->g_list_prev->NextGadget = fs->showcase_mode ? NULL : fs->g_list;
            intuition_redraw_window(w);
        }
    }
}

static void fontviewer_close(struct Window *w) {
    fv_state_t *fs = (fv_state_t *)w->UserData;
    struct Gadget *gl = fs ? fs->glist : NULL;
    if (fs && fs->g_list_prev) fs->g_list_prev->NextGadget = fs->g_list;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (fs) {
        if (fs->hdr_tf) CloseFont(fs->hdr_tf);
        if (fs->cur_tf) CloseFont(fs->cur_tf);
        for (int i = 0; i < 4; i++) if (fs->samples[i]) CloseFont(fs->samples[i]);
        if (fs->bold_tf) CloseFont(fs->bold_tf);
        if (fs->afh) wb_free(fs->afh);
        wb_free(fs);
    }
}

void wb_app_fontviewer(void) {
    fv_state_t *fs = (fv_state_t *)wb_zalloc(sizeof(fv_state_t));
    if (!fs) return;
    fs->hdr_tf = font_builtin_topaz(8);
    fs->sz = 18;
    for (int i = 0; i < 4; i++) {
        struct TextAttr ta = { (STRPTR)g_fv_samples[i].font, g_fv_samples[i].sz, 0, 0 };
        fs->samples[i] = OpenDiskFont(&ta);
    }
    struct TextAttr bta = { (STRPTR)"DejaVuSerif.ttf", 16, FSF_BOLD, 0 };
    fs->bold_tf = OpenDiskFont(&bta);

    LONG cap = 4096;
    fs->afh = (struct AvailFontsHeader *)wb_zalloc((size_t)cap);
    if (fs->afh) {
        LONG def = AvailFonts(fs->afh, cap, AFF_DISK | AFF_MEMORY | AFF_TYPE);
        if (def > 0) {
            LONG ncap = cap + def + 64;
            struct AvailFontsHeader *big = (struct AvailFontsHeader *)wb_zalloc((size_t)ncap);
            if (big) { wb_free(fs->afh); fs->afh = big; (void)AvailFonts(fs->afh, ncap, AFF_DISK | AFF_MEMORY | AFF_TYPE); }
        }
        int nf = (int)fs->afh->afh_NumEntries;
        fs->n_names = 0;
        for (int i = 0; i < nf && fs->n_names < 95; i++) {
            const char *nm = fs->afh->afh_Entries[i].af_Attr.ta_Name;
            if (!nm) continue;
            BOOL dup = FALSE;
            for (int j = 0; j < fs->n_names; j++) {
                if (wb_stricmp(fs->names[j], nm) == 0) { dup = TRUE; break; }
            }
            if (dup) continue;
            int ins = fs->n_names;
            while (ins > 0 && wb_stricmp(fs->names[ins - 1], nm) > 0) {
                fs->names[ins] = fs->names[ins - 1];
                fs->map[ins] = fs->map[ins - 1];
                ins--;
            }
            fs->names[ins] = nm;
            fs->map[ins] = i;
            fs->n_names++;
        }
        fs->names[fs->n_names] = NULL;
    }
    fv_reload_cur(fs);

    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget ngm = { 10, 48, 128, 22, (STRPTR)"Showcase/Inspect", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &ngm, NULL);
    struct NewGadget ngs = { 210, 50, 120, 18, (STRPTR)"Size", NULL, 2, 0, NULL, NULL };
    struct TagItem st[] = { { GTSL_Min, 8 }, { GTSL_Max, 48 }, { GTSL_Level, fs->sz }, { TAG_DONE, 0 } };
    g = CreateGadgetA(SLIDER_KIND, g, &ngs, st);
    struct NewGadget ngb = { 344, 50, 18, 18, (STRPTR)"Bold", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(CHECKBOX_KIND, g, &ngb, NULL);
    struct NewGadget ngi = { 408, 50, 18, 18, (STRPTR)"Ital", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(CHECKBOX_KIND, g, &ngi, NULL);
    struct NewGadget ngu = { 470, 50, 18, 18, (STRPTR)"Under", NULL, 5, 0, NULL, NULL };
    g = fs->g_list_prev = CreateGadgetA(CHECKBOX_KIND, g, &ngu, NULL);
    struct NewGadget ngl = { 10, 76, 188, 240, NULL, NULL, 1, 0, NULL, NULL };
    struct TagItem lt[] = { { GTLV_Labels, (ULONG)(uintptr_t)fs->names }, { GTLV_Selected, 0 }, { TAG_DONE, 0 } };
    fs->g_list = CreateGadgetA(LISTVIEW_KIND, g, &ngl, lt);
    fs->glist = glist;

    struct TagItem wt[] = {
        { WA_Left, 76 }, { WA_Top, 130 }, { WA_Width, 592 }, { WA_Height, 360 },
        { WA_Title, (ULONG)(uintptr_t)"FontViewer - Bitmap / Hunk / Intellifont / TTF / OTF / WOFF" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_HASZOOM | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { WA_UserData, (ULONG)(uintptr_t)fs },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->OnRedraw = fontviewer_draw;
        w->OnEvent = fontviewer_event;
        w->OnClose = fontviewer_close;
    } else {
        FreeGadgets(glist);
        if (fs->hdr_tf) CloseFont(fs->hdr_tf);
        if (fs->cur_tf) CloseFont(fs->cur_tf);
        for (int i = 0; i < 4; i++) if (fs->samples[i]) CloseFont(fs->samples[i]);
        if (fs->bold_tf) CloseFont(fs->bold_tf);
        if (fs->afh) wb_free(fs->afh);
        wb_free(fs);
    }
    intuition_redraw_all();
}

/* ==================== ShowConfig ==================== */
static void showcfg_draw(struct Window *w, struct RastPort *rp) {
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    gfx_fill_rect_argb(rp, 0, 0, iw, ih, 0xFFEEEEEEU);
    ULONG mid = 0, mw = 0, mh = 0, mf = 0; UBYTE md = 32; WORD ox = 0, oy = 0;
    gfx_get_active_mode(&mid, &mw, &mh, &md, &mf, &ox, &oy);
    char lines[14][96];
    wb_snprintf(lines[0], 96, "PROCESSOR:  MC68060 + 68060FPU + 68060MMU (PCR=68060)");
    wb_snprintf(lines[1], 96, "DISPLAY:    %s %ux%ux%ubpp ID=0x%08X F=0x%X",
                gfx_active_monitor_name(), (unsigned)mw, (unsigned)mh, (unsigned)md, (unsigned)mid, (unsigned)mf);
    wb_snprintf(lines[2], 96, "KICKSTART:  v40.68 Clean-Room (Dual ROM 512K + 512K Ext)");
    wb_snprintf(lines[3], 96, "WORKBENCH:  v47.10 (OS 3.1/3.2 Intuition/BOOPSI/GlowIcons)");
    wb_snprintf(lines[4], 96, "EXEC POOL:  %u KiB free / %u KiB total", (unsigned)(exec_avail_mem(MEMF_ANY)/1024), (unsigned)(exec_avail_mem(MEMF_TOTAL)/1024));
    wb_snprintf(lines[5], 96, "POSIX RAM:  %u MiB free / %u MiB total", (unsigned)((mmu68_free_frames()*4096U)/(1024*1024)), (unsigned)((mmu68_total_frames()*4096U)/(1024*1024)));
    wb_snprintf(lines[6], 96, "DISKS:      %d block dev(s), %d mounted volume(s)", k68_blk_count(), vfs_mount_count());
    wb_snprintf(lines[7], 96, "KEYMAP:     %s | FONTS: Bitmap/Intellifont/TTF/OTF", keymap_current_name());
    wb_snprintf(lines[8], 96, "TOOLCHAIN:  glibc 2.39 + GCC 13.3.0 + Bash 5.2 + Make 4.4");
    wb_snprintf(lines[9], 96, "PLUGINS:    %d AMPL plugin(s) | ARexx REXX port online", plugins_count());
    int mc = gfx_monitor_count();
    char mlist[96] = "MONITORS:   ";
    for (int i = 0; i < mc && wb_strlen(mlist) < 82; i++) {
        const struct MonitorSpec *ms = gfx_get_monitor(i);
        if (!ms) continue;
        size_t cl = wb_strlen(mlist);
        wb_snprintf(mlist + cl, sizeof(mlist) - cl, "%s%s", i ? "," : "", ms->ms_Name);
    }
    wb_snprintf(lines[10], 96, "%s (%d)", mlist, mc);
    wb_snprintf(lines[11], 96, "OVERSCAN:   X=%d Y=%d | BORDER: #%06X", (int)ox, (int)oy, (unsigned)(g_wb_prefs.border_color & 0xFFFFFFU));
    wb_snprintf(lines[12], 96, "RTG/BOARD:  PicassoIV (Z3 Manuf 2167 / Prod 24, 16 MiB RTG)");
    wb_snprintf(lines[13], 96, "AUDIO/AHI:  ahi.device v6.6 (intelhda.audio AHIsub, 32ch)");
    LONG y = 20;
    for (int i = 0; i < 14; i++) {
        gfx_draw_text_argb(rp, 12, y, lines[i], -1, i < 4 || i >= 12 ? 0xFF003388U : 0xFF000000U, 0, FALSE);
        y += 16;
    }
}
void wb_app_showconfig(void) {
    struct TagItem wt[] = {
        { WA_Left, 150 }, { WA_Top, 115 }, { WA_Width, 530 }, { WA_Height, 272 },
        { WA_Title, (IPTR)"ShowConfig" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->OnRedraw = showcfg_draw;
        intuition_set_scroll(w, 500, 260, 0, 0);
    }
    intuition_redraw_all();
}

/* ==================== TextEdit / MEmacs / EditPad ==================== */
#define ED_MAX_BUF 16384
typedef struct ed_st {
    char *text;
    int   len;
    int   scroll_x, scroll_y;
    int   content_w, content_h;
    char  path[160];
    char  status[64];
    struct Gadget *glist;
} ed_st_t;
static void ed_update_scroll(struct Window *w, ed_st_t *es) {
    if (!w || !es || !es->text) return;
    int lines = 1, maxc = 0, curc = 0;
    for (const char *p = es->text; *p; p++) {
        if (*p == '\n') { lines++; if (curc > maxc) maxc = curc; curc = 0; }
        else curc++;
    }
    if (curc > maxc) maxc = curc;
    es->content_w = maxc * 8 + 24;
    es->content_h = lines * 14 + 60;
    intuition_set_scroll(w, es->content_w, es->content_h, es->scroll_x, es->scroll_y);
    es->scroll_x = (int)w->ScrollX;
    es->scroll_y = (int)w->ScrollY;
}
static void ed_load_file(ed_st_t *es, const char *p) {
    if (!es || !es->text || !p || !p[0]) return;
    wb_strncpy(es->path, p, 159);
    UBYTE *buf = NULL; ULONG bl = 0;
    if (wb_file_read_all(es->path, &buf, &bl) == 0 && buf) {
        if (bl >= ED_MAX_BUF) bl = ED_MAX_BUF - 1;
        wb_memcpy(es->text, buf, bl); es->text[bl] = 0; es->len = (int)bl;
        wb_free(buf);
        wb_snprintf(es->status, sizeof(es->status), "Loaded %u B", (unsigned)bl);
    } else {
        if (buf) wb_free(buf);
        wb_snprintf(es->status, sizeof(es->status), "New buffer (%s)", es->path);
    }
}
static void ed_draw(struct Window *w, struct RastPort *rp) {
    ed_st_t *es = (ed_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    gfx_fill_rect_argb(rp, 0, 0, iw, 28, 0xFFBBBBBCU);
    gfx_fill_rect_argb(rp, 0, 28, iw, ih - 46, 0xFFFFFFFAU);
    gfx_fill_rect_argb(rp, 0, ih - 18, iw, 18, 0xFF2B4C7EU);
    if (!es || !es->text) return;
    BOOL oc = rp->HasClip; struct Rectangle ob = rp->ClipBounds;
    rp->HasClip = TRUE;
    rp->ClipBounds.MinX = (WORD)(rp->OriginX + 0); rp->ClipBounds.MinY = (WORD)(rp->OriginY + 28);
    rp->ClipBounds.MaxX = (WORD)(rp->OriginX + iw - 1); rp->ClipBounds.MaxY = (WORD)(rp->OriginY + ih - 19);
    LONG py = 42 - es->scroll_y;
    const char *p = es->text;
    while (*p && py < ih - 10) {
        const char *nl = wb_strchr(p, '\n');
        int l = nl ? (int)(nl - p) : (int)wb_strlen(p);
        if (py >= 24) gfx_draw_text_argb(rp, 6 - es->scroll_x, py, p, l, 0xFF101010U, 0, FALSE);
        py += 14;
        if (!nl) break;
        p = nl + 1;
    }
    rp->HasClip = oc; rp->ClipBounds = ob;
    char sb[96]; wb_snprintf(sb, sizeof(sb), "%s  |  %d/%d B  |  %s", es->path, es->len, ED_MAX_BUF - 1, es->status);
    gfx_draw_text_argb(rp, 6, ih - 5, sb, -1, 0xFFFFFFFFU, 0, FALSE);
}
static void ed_close(struct Window *w) {
    ed_st_t *es = (ed_st_t *)w->UserData; struct Gadget *gl = es ? es->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (es) { if (es->text) wb_free(es->text); wb_free(es); }
}
static void ed_ev(struct Window *w, struct IntuiMessage *m) {
    ed_st_t *es = (ed_st_t *)w->UserData;
    if (!es) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ed_close(w); return; }
    if (m->Class == IDCMP_NEWSIZE) { ed_update_scroll(w, es); intuition_redraw_window(w); return; }
    if (m->Class == IDCMP_MOUSEMOVE) {
        LONG iw = w->Width - w->BorderLeft - w->BorderRight;
        LONG ih = w->Height - w->BorderTop - w->BorderBottom;
        LONG max_x = (es->content_w > iw) ? (es->content_w - iw) : 0;
        LONG max_y = (es->content_h > ih) ? (es->content_h - ih) : 0;
        es->scroll_x = (max_x > 0) ? (int)(((ULONG)w->HScrollInfo.HorizPot * (ULONG)max_x) / MAXPOT) : 0;
        es->scroll_y = (max_y > 0) ? (int)(((ULONG)w->VScrollInfo.VertPot * (ULONG)max_y) / MAXPOT) : 0;
        intuition_redraw_window(w);
        return;
    }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { /* Open */
            struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, NULL);
            if (fr) {
                if (AslRequest(fr, NULL) && fr->fr_File[0]) {
                    char fp[160]; wb_snprintf(fp, sizeof(fp), "%s/%s", fr->fr_Drawer, fr->fr_File);
                    ed_load_file(es, fp);
                    es->scroll_x = 0; es->scroll_y = 0;
                    ed_update_scroll(w, es);
                }
                FreeAslRequest(fr);
            }
            intuition_redraw_window(w);
        } else if (g->GadgetID == 2) { /* Save */
            int rc = wb_file_write_all(es->path, es->text, (uint32_t)es->len);
            wb_snprintf(es->status, sizeof(es->status), rc == 0 ? "Saved %d B" : "Save failed", es->len);
            intuition_redraw_window(w);
        } else if (g->GadgetID == 3) { /* Print */
            wb_file_write_all(es->path, es->text, (uint32_t)es->len);
            wb_app_printfiles(es->path);
        } else if (g->GadgetID == 4) { ed_close(w); }
    } else if (m->Class == IDCMP_VANILLAKEY && es->text) {
        char c = (char)m->Code;
        if (c == '\b' || c == 127) { if (es->len > 0) es->text[--es->len] = 0; }
        else if ((c == '\n' || c == '\r' || (c >= 32 && c < 127)) && es->len < ED_MAX_BUF - 2) {
            es->text[es->len++] = (c == '\r') ? '\n' : c; es->text[es->len] = 0;
        }
        wb_strcpy(es->status, "Modified");
        ed_update_scroll(w, es);
        intuition_redraw_window(w);
    }
}
void wb_app_textedit(const char *path) {
    ed_st_t *es = (ed_st_t *)wb_zalloc(sizeof(ed_st_t));
    if (!es) return;
    es->text = (char *)wb_zalloc(ED_MAX_BUF);
    if (!es->text) { wb_free(es); return; }
    ed_load_file(es, path && path[0] ? path : "SYS:Samples/readme.txt");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 10, 22, 68, 20, (STRPTR)"Open", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    struct NewGadget n2 = { 84, 22, 68, 20, (STRPTR)"Save", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 158, 22, 68, 20, (STRPTR)"Print", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 232, 22, 68, 20, (STRPTR)"Close", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    es->glist = glist;
    char ttl[180]; wb_snprintf(ttl, sizeof(ttl), "TextEdit - %s", es->path);
    struct TagItem wt[] = {
        { WA_Left, 150 }, { WA_Top, 90 }, { WA_Width, 500 }, { WA_Height, 300 },
        { WA_Title, (IPTR)ttl },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_HASZOOM | WFLG_ICONIFY | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)es }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        w->CustomScroll = TRUE;
        w->OnRedraw = ed_draw; w->OnEvent = ed_ev; w->OnClose = ed_close;
        ed_update_scroll(w, es);
    } else { FreeGadgets(glist); wb_free(es->text); wb_free(es); }
    intuition_redraw_all();
}

/* ==================== IconEdit ==================== */
typedef struct ie_st {
    ULONG grid[16 * 16];
    ULONG color;
    char  path[128];
    char  status[48];
    struct Gadget *glist;
} ie_st_t;
static void ie_load_info(ie_st_t *ie, const char *path) {
    struct DiskObject *dob = GetDiskObject(path);
    if (!dob || !dob->do_ARGBNormal || !dob->do_ImgW || !dob->do_ImgH) {
        if (dob) FreeDiskObject(dob);
        wb_strcpy(ie->status, "No .info; blank 16x16");
        return;
    }
    for (int y = 0; y < 16; y++) {
        int sy = (y * dob->do_ImgH) / 16;
        for (int x = 0; x < 16; x++) {
            int sx = (x * dob->do_ImgW) / 16;
            ULONG px = dob->do_ARGBNormal[sy * dob->do_ImgW + sx];
            ie->grid[y * 16 + x] = ((px >> 24) < 64) ? 0xFFCCCCCCU : (px | 0xFF000000U);
        }
    }
    FreeDiskObject(dob);
    wb_strcpy(ie->status, "Loaded .info");
}
static void ie_save_info(ie_st_t *ie) {
    struct DiskObject *dob = GetDiskObjectNew(ie->path[0] ? ie->path : "RAM:Custom");
    if (!dob) return;
    int w = dob->do_ImgW ? dob->do_ImgW : 32;
    int h = dob->do_ImgH ? dob->do_ImgH : 32;
    if (!dob->do_ARGBNormal) dob->do_ARGBNormal = (ULONG *)wb_zalloc((size_t)w * (size_t)h * 4U);
    if (dob->do_ARGBNormal) {
        dob->do_ImgW = (WORD)w; dob->do_ImgH = (WORD)h; dob->do_HasGlow = TRUE;
        for (int y = 0; y < h; y++) {
            int gy = (y * 16) / h;
            for (int x = 0; x < w; x++) {
                int gx = (x * 16) / w;
                dob->do_ARGBNormal[y * w + x] = ie->grid[gy * 16 + gx];
            }
        }
        PutDiskObject(ie->path[0] ? ie->path : "RAM:Custom", dob);
        wb_strcpy(ie->status, "Saved .info!");
    }
    FreeDiskObject(dob);
}
static void ie_draw(struct Window *w, struct RastPort *rp) {
    ie_st_t *ie = (ie_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    if (!ie) return;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            gfx_fill_rect_argb(rp, 12 + x * 12, 12 + y * 12, 11, 11, ie->grid[y * 16 + x]);
        }
    }
    gfx_draw_bevel(rp, 10, 10, 196, 196, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    for (int i = 0; i < 8; i++) {
        LONG px = 220 + (i % 4) * 32, py = 12 + (i / 4) * 28;
        ULONG col = g_wb_prefs.palette[i];
        gfx_fill_rect_argb(rp, px, py, 26, 22, col);
        gfx_draw_bevel(rp, px, py, 26, 22, (col == ie->color), 0xFFFFFFFFU, 0xFF000000U);
    }
    gfx_fill_rect_argb(rp, 220, 76, 40, 20, ie->color);
    gfx_draw_bevel(rp, 220, 76, 40, 20, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    gfx_draw_text_argb(rp, 266, 90, "Brush", -1, 0xFF000000U, 0, FALSE);
    gfx_draw_text_argb(rp, 220, 198, ie->status, -1, 0xFF002255U, 0, FALSE);
}
static void ie_close(struct Window *w) {
    ie_st_t *ie = (ie_st_t *)w->UserData; struct Gadget *gl = ie ? ie->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (ie) wb_free(ie);
}
static void ie_ev(struct Window *w, struct IntuiMessage *m) {
    ie_st_t *ie = (ie_st_t *)w->UserData;
    if (!ie) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ie_close(w); return; }
    if (m->Class == IDCMP_MOUSEBUTTONS && (m->Code & 0x7FFFU) == SELECTDOWN) {
        LONG ix = m->MouseX - w->BorderLeft, iy = m->MouseY - w->BorderTop;
        int gx = (int)(ix - 12) / 12, gy = (int)(iy - 12) / 12;
        if (ix >= 12 && iy >= 12 && gx >= 0 && gx < 16 && gy >= 0 && gy < 16) {
            ie->grid[gy * 16 + gx] = ie->color;
            intuition_redraw_window(w);
        } else if (ix >= 220 && ix < 220 + 4 * 32 && iy >= 12 && iy < 12 + 2 * 28) {
            int idx = (int)((iy - 12) / 28) * 4 + (int)((ix - 220) / 32);
            if (idx >= 0 && idx < 8) { ie->color = g_wb_prefs.palette[idx]; intuition_redraw_window(w); }
        }
    } else if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) { for (int i = 0; i < 256; i++) ie->grid[i] = 0xFFCCCCCCU; wb_strcpy(ie->status, "Cleared"); intuition_redraw_window(w); }
        else if (g->GadgetID == 2) { ie_load_info(ie, ie->path); intuition_redraw_window(w); }
        else if (g->GadgetID == 3) { ie_save_info(ie); intuition_redraw_window(w); }
    }
}
void wb_app_iconedit(const char *path) {
    ie_st_t *ie = (ie_st_t *)wb_zalloc(sizeof(ie_st_t));
    if (!ie) return;
    wb_strncpy(ie->path, (path && path[0]) ? path : "RAM:Custom", 127);
    for (int i = 0; i < 256; i++) ie->grid[i] = 0xFFCCCCCCU;
    ie->color = g_wb_prefs.palette[3];
    if (path && path[0]) ie_load_info(ie, path); else wb_strcpy(ie->status, "Click grid/palette");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 224, 124, 128, 22, (STRPTR)"Clear", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    struct NewGadget n2 = { 224, 150, 128, 22, (STRPTR)"Load .info", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 224, 176, 128, 22, (STRPTR)"Save .info", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    ie->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 130 }, { WA_Width, 390 }, { WA_Height, 256 },
        { WA_Title, (IPTR)"IconEdit" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)ie }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ie_draw; w->OnEvent = ie_ev; w->OnClose = ie_close; }
    else { FreeGadgets(glist); wb_free(ie); }
    intuition_redraw_all();
}

/* ==================== KeyShow ==================== */
typedef struct ks_st {
    BOOL shift, caps, alt;
    UWORD last_rk;
    struct Gadget *glist;
} ks_st_t;
static const UBYTE g_ks_r0[13] = { 0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C };
static const UBYTE g_ks_r1[12] = { 0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B };
static const UBYTE g_ks_r2[11] = { 0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2A };
static const UBYTE g_ks_r3[10] = { 0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3A };
static void keyshow_draw(struct Window *w, struct RastPort *rp) {
    ks_st_t *ks = (ks_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    UWORD qual = 0;
    if (ks && ks->shift) qual |= 0x0001U;
    if (ks && ks->caps)  qual |= 0x0004U;
    if (ks && ks->alt)   qual |= 0x0010U;
    const struct KeyMap *km = AskKeyMapDefault();
    const UBYTE *rows[4] = { g_ks_r0, g_ks_r1, g_ks_r2, g_ks_r3 };
    const int lens[4]    = { 13, 12, 11, 10 };
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < lens[r]; c++) {
            UWORD rk = rows[r][c];
            LONG kx = 12 + r * 12 + c * 30, ky = 10 + r * 26;
            BOOL hi = (ks && ks->last_rk == rk);
            gfx_fill_rect_argb(rp, kx, ky, 26, 22, hi ? 0xFF6688BBU : 0xFFDDDDDDU);
            gfx_draw_bevel(rp, kx, ky, 26, 22, hi, 0xFFFFFFFFU, 0xFF000000U);
            char ch[6] = "";
            WORD n = MapRawKey(rk, qual, ch, 4, km);
            if (n > 0 && (UBYTE)ch[0] >= 32) {
                gfx_draw_text_argb(rp, kx + 9, ky + 15, ch, 1, hi ? 0xFFFFFFFFU : 0xFF000000U, 0, FALSE);
            }
        }
    }
    char info[80];
    wb_snprintf(info, sizeof(info), "KeyMap: %s  |  Last RawKey: 0x%02X", keymap_current_name(), ks ? ks->last_rk : 0U);
    gfx_draw_text_argb(rp, 12, 160, info, -1, 0xFF002255U, 0, FALSE);
}
static void keyshow_close(struct Window *w) {
    ks_st_t *ks = (ks_st_t *)w->UserData; struct Gadget *gl = ks ? ks->glist : NULL;
    w->UserData = NULL; CloseWindow(w); if (gl) FreeGadgets(gl); if (ks) wb_free(ks);
}
static void keyshow_ev(struct Window *w, struct IntuiMessage *m) {
    ks_st_t *ks = (ks_st_t *)w->UserData;
    if (!ks) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { keyshow_close(w); return; }
    if (m->Class == IDCMP_RAWKEY) { ks->last_rk = (UWORD)(m->Code & 0x7FU); intuition_redraw_window(w); }
    else if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        if (g->GadgetID == 1) ks->shift = (gt_get_val(g) != 0);
        else if (g->GadgetID == 2) ks->caps = (gt_get_val(g) != 0);
        else if (g->GadgetID == 3) ks->alt = (gt_get_val(g) != 0);
        intuition_redraw_window(w);
    }
}
void wb_app_keyshow(void) {
    ks_st_t *ks = (ks_st_t *)wb_zalloc(sizeof(ks_st_t));
    if (!ks) return;
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 16, 134, 18, 18, (STRPTR)"Shift", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n1, NULL);
    struct NewGadget n2 = { 100, 134, 18, 18, (STRPTR)"Caps", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(CHECKBOX_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 184, 134, 18, 18, (STRPTR)"Alt", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(CHECKBOX_KIND, g, &n3, NULL);
    ks->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 200 }, { WA_Top, 180 }, { WA_Width, 448 }, { WA_Height, 206 },
        { WA_Title, (IPTR)"KeyShow" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ICONIFY | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)ks }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = keyshow_draw; w->OnEvent = keyshow_ev; w->OnClose = keyshow_close; }
    else { FreeGadgets(glist); wb_free(ks); }
    intuition_redraw_all();
}

static void info_tool_req(const char *ttl, const char *msg) {
    struct EasyStruct es = { sizeof(es), 0, (STRPTR)ttl, (STRPTR)msg, (STRPTR)"OK" };
    EasyRequestArgs(NULL, &es, NULL, NULL);
}
static const char *prn_basename(const char *path) {
    if (!path) return "";
    const char *b = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == ':' || *p == '\\') b = p + 1;
    }
    return b[0] ? b : path;
}

static void prn_ensure_dir(const char *path) {
#ifdef PFS3_FREESTANDING
    char dir[160];
    int last = -1;
    for (int i = 0; path[i] && i < 158; i++) {
        dir[i] = path[i];
        if (path[i] == '/') last = i;
    }
    if (last > 0) {
        dir[last] = '\0';
        vfs_mkdir(dir);
    }
#else
    (void)path;
#endif
}

static const char *const g_req_drivers[11] = {
    "Graphics PDF 1.4",
    "Generic ESC/P2",
    "PostScript Level 2",
    "Raw Text / USB",
    "Epson ESC/P2",
    "Epson ESC/P-R",
    "HP PCL 3 / GUI",
    "HP PCL 5c / PJL",
    "Canon BJ/BJC/PIXMA",
    "Canon AirPrint PWG",
    NULL
};
static const char *const g_req_transports[6] = {
    "File / Spool",
    "USB Printer",
    "WiFi IPP/2.0",
    "WiFi Raw 9100",
    "WiFi Canon BJNP",
    NULL
};
static const char *const g_prev_colors[4]  = { "Colour (Auto)", "Mono Gray", "Mono 1-bit", NULL };
static const char *const g_prev_dithers[4] = { "Bayer 4x4", "Threshold 50%", "Halftone", NULL };
static const char *const g_prev_papers[4]  = { "A4 (210x297mm)", "US Letter", "Fanfold", NULL };
static const char *const g_prev_orients[3] = { "Portrait", "Landscape", NULL };
static const char *const g_prev_quals[3]   = { "Draft (150 DPI)", "High (300 DPI)", NULL };
static const char *const g_prev_margins[5] = { "18pt", "36pt", "54pt", "72pt", NULL };
static const char *const g_prev_copies[6]  = { "1", "2", "3", "4", "5", NULL };
static const uint8_t     g_prev_mvals[4]   = { 18, 36, 54, 72 };

typedef struct prnprev_st {
    char               pdf_path[160];
    char               src_path[160];
    char               job_title[128];
    char               title_buf[192];
    char               err_msg[128];
    char               result_msg[256];
    char               port_str[12];
    ULONG             *src_argb;
    uint32_t           src_w, src_h;
    ULONG             *prev_argb;
    uint32_t           prev_w, prev_h;
    char              *prev_text;
    uint32_t           prev_text_len;
    prn_preview_info_t info;
    k68_prn_prefs_t    prefs;
    BOOL               has_preview;
    BOOL               is_testpage;
    BOOL               printed;
    BOOL               print_failed;
    struct Gadget     *glist;
    struct Gadget     *g_drv, *g_trn, *g_out, *g_port, *g_uri;
    struct Gadget     *g_col, *g_dit, *g_pap, *g_ori, *g_qua, *g_mar, *g_cpy, *g_prev;
} prnprev_st_t;

static struct Window *g_prnprev_win = NULL;

static int prnprev_margin_idx(uint8_t pt) {
    if (pt <= 24) return 0;
    if (pt <= 45) return 1;
    if (pt <= 63) return 2;
    return 3;
}

static void prnprev_fill_pdl_opts(const prnprev_st_t *ps, prn_pdl_opts_t *out) {
    wb_memset(out, 0, sizeof(*out));
    out->driver_mode = ps->prefs.driver_mode;
    out->paper_size  = ps->prefs.paper_size;
    out->orientation = ps->prefs.orientation;
    out->quality     = ps->prefs.quality;
    out->color_mode  = ps->prefs.color_mode;
    out->dither_mode = ps->prefs.dither_mode;
    out->margin_pt   = ps->prefs.margin_pt ? ps->prefs.margin_pt : 36;
    out->copies      = ps->prefs.copies ? ps->prefs.copies : 1;
    out->title       = ps->job_title[0] ? ps->job_title : prn_basename(ps->src_path);
}

static void prnprev_free_media(prnprev_st_t *ps) {
    if (!ps) return;
    if (ps->prev_argb) { wb_free(ps->prev_argb); ps->prev_argb = NULL; }
    if (ps->prev_text) { wb_free(ps->prev_text); ps->prev_text = NULL; }
    ps->prev_w = ps->prev_h = 0;
    ps->prev_text_len = 0;
}

static void prnprev_free_all(prnprev_st_t *ps) {
    if (!ps) return;
    prnprev_free_media(ps);
    if (ps->src_argb) { wb_free(ps->src_argb); ps->src_argb = NULL; }
    if (ps->glist) { FreeGadgets(ps->glist); ps->glist = NULL; }
    wb_free(ps);
}

static void prnprev_sync_strings(prnprev_st_t *ps) {
    if (ps->g_out && ps->g_out->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)ps->g_out->SpecialInfo;
        if (si->Buffer) {
            if (ps->prefs.transport >= PRN_TRANS_WIFI_IPP) {
                wb_strncpy(ps->prefs.net_host, si->Buffer, sizeof(ps->prefs.net_host) - 1);
                ps->prefs.net_host[sizeof(ps->prefs.net_host) - 1] = '\0';
            } else if (si->Buffer[0]) {
                wb_strncpy(ps->prefs.output_path, si->Buffer, sizeof(ps->prefs.output_path) - 1);
                ps->prefs.output_path[sizeof(ps->prefs.output_path) - 1] = '\0';
            }
        }
    }
    if (ps->g_port && ps->g_port->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)ps->g_port->SpecialInfo;
        if (si->Buffer && si->Buffer[0]) {
            int p = wb_atoi(si->Buffer);
            if (p > 0 && p < 65536) ps->prefs.net_port = (uint16_t)p;
        }
    }
    if (ps->g_uri && ps->g_uri->SpecialInfo) {
        struct StringInfo *si = (struct StringInfo *)ps->g_uri->SpecialInfo;
        if (si->Buffer && si->Buffer[0]) {
            wb_strncpy(ps->prefs.ipp_path, si->Buffer, sizeof(ps->prefs.ipp_path) - 1);
            ps->prefs.ipp_path[sizeof(ps->prefs.ipp_path) - 1] = '\0';
        }
    }
}

static void prnprev_refresh_gadgets(prnprev_st_t *ps, struct Window *w) {
    const char *out_or_host = (ps->prefs.transport >= PRN_TRANS_WIFI_IPP)
                              ? ps->prefs.net_host : ps->prefs.output_path;
    wb_snprintf(ps->port_str, sizeof(ps->port_str), "%u",
                (unsigned)(ps->prefs.net_port ? ps->prefs.net_port : PRN_PORT_IPP));
    if (ps->g_drv)  { struct TagItem t[] = { { GTCY_Active, ps->prefs.driver_mode <= PRN_DRV_MAX ? ps->prefs.driver_mode : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_drv, w, NULL, t); }
    if (ps->g_trn)  { struct TagItem t[] = { { GTCY_Active, ps->prefs.transport <= PRN_TRANS_MAX ? ps->prefs.transport : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_trn, w, NULL, t); }
    if (ps->g_out)  { struct TagItem t[] = { { GTST_String, (ULONG)(uintptr_t)out_or_host }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_out, w, NULL, t); }
    if (ps->g_port) { struct TagItem t[] = { { GTST_String, (ULONG)(uintptr_t)ps->port_str }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_port, w, NULL, t); }
    if (ps->g_uri)  { struct TagItem t[] = { { GTST_String, (ULONG)(uintptr_t)ps->prefs.ipp_path }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_uri, w, NULL, t); }
    if (ps->g_col)  { struct TagItem t[] = { { GTCY_Active, ps->prefs.color_mode <= 2 ? ps->prefs.color_mode : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_col, w, NULL, t); }
    if (ps->g_dit)  { struct TagItem t[] = { { GTCY_Active, ps->prefs.dither_mode <= 2 ? ps->prefs.dither_mode : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_dit, w, NULL, t); }
    if (ps->g_pap)  { struct TagItem t[] = { { GTCY_Active, ps->prefs.paper_size <= 2 ? ps->prefs.paper_size : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_pap, w, NULL, t); }
    if (ps->g_ori)  { struct TagItem t[] = { { GTCY_Active, ps->prefs.orientation ? 1 : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_ori, w, NULL, t); }
    if (ps->g_qua)  { struct TagItem t[] = { { GTCY_Active, ps->prefs.quality ? 1 : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_qua, w, NULL, t); }
    if (ps->g_mar)  { struct TagItem t[] = { { GTCY_Active, (ULONG)prnprev_margin_idx(ps->prefs.margin_pt) }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_mar, w, NULL, t); }
    if (ps->g_cpy)  { struct TagItem t[] = { { GTCY_Active, (ps->prefs.copies >= 1 && ps->prefs.copies <= 5) ? (ULONG)(ps->prefs.copies - 1) : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_cpy, w, NULL, t); }
    if (ps->g_prev) { struct TagItem t[] = { { GTCB_Checked, ps->prefs.preview ? 1 : 0 }, { TAG_DONE, 0 } }; GT_SetGadgetAttrsA(ps->g_prev, w, NULL, t); }
}

static void prnprev_render_live(prnprev_st_t *ps) {
    prnprev_free_media(ps);
    wb_memset(&ps->info, 0, sizeof(ps->info));
    ps->has_preview = FALSE;
    ps->err_msg[0] = '\0';

    prn_pdl_opts_t po;
    prnprev_fill_pdl_opts(ps, &po);

    int rc = -1;
    if (ps->src_argb && ps->src_w && ps->src_h) {
        rc = prn_vendor_render_preview(NULL, NULL, 0, ps->src_argb, ps->src_w, ps->src_h,
                                       &po, &ps->info,
                                       &ps->prev_argb, &ps->prev_w, &ps->prev_h,
                                       &ps->prev_text, &ps->prev_text_len);
    } else if (ps->src_path[0]) {
        rc = prn_vendor_render_preview(ps->src_path, NULL, 0, NULL, 0, 0,
                                       &po, &ps->info,
                                       &ps->prev_argb, &ps->prev_w, &ps->prev_h,
                                       &ps->prev_text, &ps->prev_text_len);
    } else if (ps->pdf_path[0]) {
        rc = prn_vendor_render_preview(ps->pdf_path, NULL, 0, NULL, 0, 0,
                                       &po, &ps->info,
                                       &ps->prev_argb, &ps->prev_w, &ps->prev_h,
                                       &ps->prev_text, &ps->prev_text_len);
    }
    if (rc != 0) {
        wb_snprintf(ps->err_msg, sizeof(ps->err_msg), "No preview source loaded.");
        return;
    }
    ps->has_preview = TRUE;
}

static void prnprev_draw(struct Window *w, struct RastPort *rp) {
    prnprev_st_t *ps = (prnprev_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    if (iw < 200 || ih < 120) return;

    intuition_draw_window_bg(w, rp);

    /* Left Pane: Live WYSIWYG Print Preview */
    LONG lp_x = 8, lp_y = 8, lp_w = 276, lp_h = 376;
    gfx_fill_rect_argb(rp, lp_x, lp_y, lp_w, 20, 0xFF2B4C7EU);
    char phdr[64];
    wb_snprintf(phdr, sizeof(phdr), "Preview - %s",
                ps ? prn_vendor_driver_name(ps->prefs.driver_mode) : "Printer");
    gfx_draw_text_argb(rp, lp_x + 6, lp_y + 14, phdr, (int)((lp_w - 12) / 8), 0xFFFFFFFFU, 0, FALSE);

    LONG cy = lp_y + 20, ch = lp_h - 40;
    gfx_fill_rect_argb(rp, lp_x, cy, lp_w, ch, 0xFF5A626AU);
    gfx_draw_bevel(rp, lp_x, lp_y, lp_w, lp_h, TRUE, 0xFFFFFFFFU, 0xFF333333U);

    /* Aspect-accurate drop-shadowed paper sheet */
    LONG pw = (ps && ps->info.page_w_pt) ? (LONG)ps->info.page_w_pt : (ps && ps->prefs.orientation ? 842 : 595);
    LONG ph = (ps && ps->info.page_h_pt) ? (LONG)ps->info.page_h_pt : (ps && ps->prefs.orientation ? 595 : 842);
    LONG avail_w = lp_w - 28, avail_h = ch - 24;
    LONG sw = avail_w;
    LONG sh = (sw * ph) / pw;
    if (sh > avail_h) { sh = avail_h; sw = (sh * pw) / ph; }
    if (sw < 24) sw = 24;
    if (sh < 24) sh = 24;
    LONG sx = lp_x + (lp_w - sw) / 2;
    LONG sy = cy + (ch - sh) / 2;

    gfx_fill_rect_argb(rp, sx + 4, sy + 4, sw, sh, 0xFF343A40U);
    gfx_fill_rect_argb(rp, sx, sy, sw, sh, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, sx, sy, sw, sh, FALSE, 0xFF222222U, 0xFF222222U);

    if (ps && ps->has_preview) {
        LONG mpt = ps->prefs.margin_pt ? (LONG)ps->prefs.margin_pt : 36;
        LONG mp = (mpt * sw) / pw;
        if (mp < 4) mp = 4;
        LONG bx = sx + mp, by = sy + mp;
        LONG bw = sw - mp * 2, bh = sh - mp * 2;
        if (bw < 10) bw = 10;
        if (bh < 10) bh = 10;

        if (ps->prev_argb && ps->prev_w && ps->prev_h) {
            LONG dw = bw;
            LONG dh = (dw * (LONG)ps->prev_h) / (LONG)ps->prev_w;
            if (dh > bh) { dh = bh; dw = (dh * (LONG)ps->prev_w) / (LONG)ps->prev_h; }
            if (dw < 4) dw = 4;
            if (dh < 4) dh = 4;
            LONG dx = bx + (bw - dw) / 2;
            LONG dy = by + (bh - dh) / 2;
            gfx_blit_argb_scaled(rp, dx, dy, dw, dh, ps->prev_argb, (LONG)ps->prev_w, (LONG)ps->prev_h);
        } else if (ps->prev_text) {
            ULONG banner_col = ps->info.is_mono ? 0xFF333333U : 0xFF2B4C7EU;
            gfx_fill_rect_argb(rp, bx, by, bw, 14, banner_col);
            const char *hdr = ps->info.title[0] ? ps->info.title : "Document";
            gfx_draw_text_argb(rp, bx + 3, by + 11, hdr, (int)((bw - 6) / 8), 0xFFFFFFFFU, 0, FALSE);
            LONG ty = by + 24;
            const char *p = ps->prev_text;
            int max_chars = (int)((bw - 4) / 8);
            if (max_chars < 6) max_chars = 6;
            while (*p && ty < by + bh - 12) {
                const char *nl = wb_strchr(p, '\n');
                int l = nl ? (int)(nl - p) : (int)wb_strlen(p);
                int show = l > max_chars ? max_chars : l;
                if (show > 0) gfx_draw_text_argb(rp, bx + 2, ty, p, show, 0xFF181818U, 0, FALSE);
                ty += 10;
                if (!nl) break;
                p = nl + 1;
            }
            char pg[32];
            wb_snprintf(pg, sizeof(pg), "Page 1/%u", (unsigned)(ps->info.pages ? ps->info.pages : 1));
            gfx_draw_line_argb(rp, bx, by + bh - 10, bx + bw - 1, by + bh - 10, 0xFFAAAAAAU);
            gfx_draw_text_argb(rp, bx + 2, by + bh - 1, pg, -1, 0xFF555555U, 0, FALSE);
        }
    } else if (ps) {
        const char *em = ps->err_msg[0] ? ps->err_msg : "No preview loaded.";
        gfx_draw_text_argb(rp, sx + 8, sy + sh / 2, em, (int)((sw - 16) / 8), 0xFFAA2222U, 0, FALSE);
    }

    /* Desk caption strip */
    gfx_fill_rect_argb(rp, lp_x + 1, lp_y + lp_h - 20, lp_w - 2, 19, 0xFFDDDDDFU);
    if (ps) {
        char cap[64];
        const char *cm = ps->info.is_mono ? (ps->info.bpc == 1U ? "1-bit" : "Gray8") : "Colour";
        wb_snprintf(cap, sizeof(cap), "%ux%upt %udpi %s x%u",
                    (unsigned)pw, (unsigned)ph, (unsigned)(ps->info.dpi ? ps->info.dpi : 300),
                    cm, (unsigned)(ps->prefs.copies ? ps->prefs.copies : 1));
        gfx_draw_text_argb(rp, lp_x + 6, lp_y + lp_h - 7, cap, (int)((lp_w - 12) / 8), 0xFF102850U, 0, FALSE);
    }

    /* Right Pane: Output Settings Group Bevel */
    gfx_draw_bevel(rp, 292, 8, 320, 376, TRUE, 0xFFFFFFFFU, 0xFF333333U);
    gfx_fill_rect_argb(rp, 302, 2, 134, 13, 0xFFBBBBBCU);
    gfx_draw_text_argb(rp, 306, 12, "Output Settings", -1, 0xFF102850U, 0, FALSE);

    /* Bottom Status Bar */
    ULONG bar_col = (ps && ps->print_failed) ? 0xFF8B2525U :
                    (ps && ps->printed)      ? 0xFF23663AU : 0xFF2B4C7EU;
    gfx_fill_rect_argb(rp, 0, ih - 22, iw, 22, bar_col);
    char sb[192];
    if (ps && ps->printed && ps->result_msg[0]) {
        wb_snprintf(sb, sizeof(sb), "PRINTED | %s", ps->result_msg);
    } else if (ps && ps->print_failed && ps->result_msg[0]) {
        wb_snprintf(sb, sizeof(sb), "ERROR | %s", ps->result_msg);
    } else if (ps) {
        const char *tgt = (ps->prefs.transport >= PRN_TRANS_WIFI_IPP)
                          ? (ps->prefs.net_host[0] ? ps->prefs.net_host : "(no host)")
                          : (ps->prefs.transport == PRN_TRANS_USB ? "USB" :
                             (ps->prefs.output_path[0] ? prn_basename(ps->prefs.output_path) : "spool"));
        wb_snprintf(sb, sizeof(sb), "READY (Click Print) | %s | %s | %s",
                    prn_vendor_driver_name(ps->prefs.driver_mode),
                    prn_vendor_transport_name(ps->prefs.transport), tgt);
    } else {
        wb_strcpy(sb, "Print Preview & Output Settings");
    }
    gfx_draw_text_argb(rp, 8, ih - 7, sb, (int)((iw - 16) / 8), 0xFFFFFFFFU, 0, FALSE);
}

static void prnprev_close(struct Window *w) {
    prnprev_st_t *ps = (prnprev_st_t *)w->UserData;
    w->UserData = NULL;
    if (w == g_prnprev_win) g_prnprev_win = NULL;
    CloseWindow(w);
    prnprev_free_all(ps);
}

static void prnprev_execute_print(prnprev_st_t *ps, struct Window *w) {
    prnprev_sync_strings(ps);
    prn_set_prefs(&ps->prefs);
    char used[160] = "", msg[256] = "";
    int rc = -1;
    if (ps->is_testpage) {
        rc = prn_print_test_page((ps->prefs.transport == PRN_TRANS_FILE && ps->prefs.driver_mode == PRN_DRV_PDF)
                                 ? ps->prefs.output_path : NULL,
                                 &ps->prefs, used, sizeof(used), NULL, msg, sizeof(msg));
    } else if (ps->src_argb && ps->src_w && ps->src_h) {
        rc = prn_graphic_dump_ex((const uint32_t *)ps->src_argb, ps->src_w, ps->src_h,
                                 (ps->prefs.transport == PRN_TRANS_FILE && ps->prefs.driver_mode == PRN_DRV_PDF)
                                 ? ps->prefs.output_path : NULL,
                                 &ps->prefs, used, sizeof(used), NULL, msg, sizeof(msg));
    } else {
        const char *sp = ps->src_path[0] ? ps->src_path : ps->pdf_path;
        rc = prn_write_job_ex(sp, NULL, 0,
                              (ps->prefs.transport == PRN_TRANS_FILE && ps->prefs.driver_mode == PRN_DRV_PDF)
                              ? ps->prefs.output_path : NULL,
                              &ps->prefs, used, sizeof(used), NULL, msg, sizeof(msg));
    }
    if (used[0]) wb_strncpy(ps->pdf_path, used, sizeof(ps->pdf_path) - 1);
    wb_strncpy(ps->result_msg, msg, sizeof(ps->result_msg) - 1);
    ps->result_msg[sizeof(ps->result_msg) - 1] = '\0';
    ps->printed = (rc == 0);
    ps->print_failed = (rc != 0);
    if (msg[0]) wb_desktop_set_status(msg);
    if (rc != 0) info_tool_req("Print Failed", msg[0] ? msg : "Printer transport returned an error.");
    intuition_redraw_window(w);
}

static void prnprev_export_pdf(prnprev_st_t *ps) {
    struct TagItem tags[] = {
        { ASLFR_TitleText, (ULONG)(uintptr_t)"Export Print Preview as PDF" },
        { ASLFR_InitialDrawer, (ULONG)(uintptr_t)"/tmp/PrintSpool" },
        { ASLFR_InitialFile, (ULONG)(uintptr_t)"preview_export.pdf" },
        { ASLFR_DoSaveMode, 1 },
        { TAG_DONE, 0 }
    };
    struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, tags);
    if (!fr) return;
    if (AslRequest(fr, NULL) && fr->fr_File[0]) {
        char dst[160];
        if (fr->fr_Drawer[0]) wb_snprintf(dst, sizeof(dst), "%s/%s", fr->fr_Drawer, fr->fr_File);
        else wb_strncpy(dst, fr->fr_File, sizeof(dst) - 1);
        dst[sizeof(dst) - 1] = '\0';
        prn_ensure_dir(dst);

        prn_pdf_opts_t po;
        wb_memset(&po, 0, sizeof(po));
        po.paper_size  = ps->prefs.paper_size;
        po.orientation = ps->prefs.orientation;
        po.quality     = ps->prefs.quality;
        po.color_mode  = ps->prefs.color_mode;
        po.dither_mode = ps->prefs.dither_mode;
        po.margin_pt   = ps->prefs.margin_pt ? ps->prefs.margin_pt : 36;
        po.copies      = ps->prefs.copies ? ps->prefs.copies : 1;
        po.title       = ps->job_title[0] ? ps->job_title : prn_basename(dst);

        int rc = -1;
        if (ps->src_argb && ps->src_w && ps->src_h) {
            uint8_t *pdf = NULL; uint32_t plen = 0;
            if (prn_pdf_build_image(ps->src_argb, ps->src_w, ps->src_h, &po, &pdf, &plen, NULL) == 0 && pdf) {
                rc = wb_file_write_all(dst, pdf, plen);
                wb_free(pdf);
            }
        } else if (ps->src_path[0]) {
            rc = prn_pdf_print_file(ps->src_path, NULL, 0, dst, &po, NULL);
        } else if (ps->prev_argb && ps->prev_w && ps->prev_h) {
            uint8_t *pdf = NULL; uint32_t plen = 0;
            if (prn_pdf_build_image(ps->prev_argb, ps->prev_w, ps->prev_h, &po, &pdf, &plen, NULL) == 0 && pdf) {
                rc = wb_file_write_all(dst, pdf, plen);
                wb_free(pdf);
            }
        } else if (ps->prev_text) {
            uint8_t *pdf = NULL; uint32_t plen = 0;
            if (prn_pdf_build_text(ps->prev_text, ps->prev_text_len, &po, &pdf, &plen, NULL) == 0 && pdf) {
                rc = wb_file_write_all(dst, pdf, plen);
                wb_free(pdf);
            }
        }
        if (rc == 0) {
            char sm[200];
            wb_snprintf(sm, sizeof(sm), "Exported PDF preview to %s", dst);
            wb_desktop_set_status(sm);
            info_tool_req("Save PDF", sm);
        } else {
            info_tool_req("Save PDF", "Failed to export PDF file.");
        }
    }
    FreeAslRequest(fr);
}

static void prnprev_ev(struct Window *w, struct IntuiMessage *m) {
    prnprev_st_t *ps = (prnprev_st_t *)w->UserData;
    if (!ps) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { prnprev_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        switch (g->GadgetID) {
            case 1: /* Driver */
                ps->prefs.driver_mode = (uint8_t)(gt_get_val(g) <= PRN_DRV_MAX ? gt_get_val(g) : 0);
                prnprev_render_live(ps);
                intuition_redraw_window(w);
                break;
            case 2: /* Transport */
                prnprev_sync_strings(ps);
                ps->prefs.transport = (uint8_t)(gt_get_val(g) <= PRN_TRANS_MAX ? gt_get_val(g) : 0);
                if (ps->prefs.transport == PRN_TRANS_WIFI_IPP) ps->prefs.net_port = PRN_PORT_IPP;
                else if (ps->prefs.transport == PRN_TRANS_WIFI_RAW9100) ps->prefs.net_port = PRN_PORT_RAW9100;
                else if (ps->prefs.transport == PRN_TRANS_WIFI_BJNP) ps->prefs.net_port = PRN_PORT_BJNP;
                prnprev_refresh_gadgets(ps, w);
                intuition_redraw_window(w);
                break;
            case 3: /* Output / Host */
            case 5: /* Port */
            case 8: /* IPP URI */
                prnprev_sync_strings(ps);
                intuition_redraw_window(w);
                break;
            case 4: { /* ... File Picker / Host Hint */
                if (ps->prefs.transport >= PRN_TRANS_WIFI_IPP) {
                    info_tool_req("WiFi Printer Host", "Enter IPv4/hostname in Output, then click Probe.");
                    break;
                }
                struct TagItem tags[] = {
                    { ASLFR_TitleText, (ULONG)(uintptr_t)"Select Output File" },
                    { ASLFR_InitialDrawer, (ULONG)(uintptr_t)"/tmp/PrintSpool" },
                    { ASLFR_InitialFile, (ULONG)(uintptr_t)"output.pdf" },
                    { ASLFR_DoSaveMode, 1 },
                    { TAG_DONE, 0 }
                };
                struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, tags);
                if (fr) {
                    if (AslRequest(fr, NULL) && fr->fr_File[0]) {
                        if (fr->fr_Drawer[0]) wb_snprintf(ps->prefs.output_path, sizeof(ps->prefs.output_path), "%s/%s", fr->fr_Drawer, fr->fr_File);
                        else wb_strncpy(ps->prefs.output_path, fr->fr_File, sizeof(ps->prefs.output_path) - 1);
                        prnprev_refresh_gadgets(ps, w);
                        intuition_redraw_window(w);
                    }
                    FreeAslRequest(fr);
                }
                break;
            }
            case 6: { /* Discover */
                prnprev_sync_strings(ps);
                prn_discovered_t devs[6];
                int n = prn_discover_all(ps->prefs.net_host, devs, 6);
                char msg[384];
                if (n <= 0) {
                    wb_strncpy(msg, "No USB or WiFi printers discovered.", sizeof(msg) - 1);
                } else {
                    int off = wb_snprintf(msg, sizeof(msg), "Found %d printer(s):\n", n);
                    for (int i = 0; i < n && off < (int)sizeof(msg) - 64; i++) {
                        off += wb_snprintf(msg + off, sizeof(msg) - (size_t)off, "- %s %s %s (%s)\n",
                                           prn_vendor_transport_name(devs[i].transport),
                                           prn_vendor_name(devs[i].vendor),
                                           devs[i].model[0] ? devs[i].model : devs[i].host,
                                           prn_vendor_driver_name(devs[i].rec_driver));
                    }
                    ps->prefs.driver_mode = devs[0].rec_driver;
                    ps->prefs.transport = devs[0].transport;
                    if (devs[0].port) ps->prefs.net_port = devs[0].port;
                    if (devs[0].transport >= PRN_TRANS_WIFI_IPP && devs[0].host[0])
                        wb_strncpy(ps->prefs.net_host, devs[0].host, sizeof(ps->prefs.net_host) - 1);
                    if (devs[0].uri_path[0])
                        wb_strncpy(ps->prefs.ipp_path, devs[0].uri_path, sizeof(ps->prefs.ipp_path) - 1);
                    prnprev_refresh_gadgets(ps, w);
                    prnprev_render_live(ps);
                    intuition_redraw_window(w);
                }
                info_tool_req("Discover Printers", msg);
                break;
            }
            case 7: { /* Probe */
                prnprev_sync_strings(ps);
                char msg[256];
                if (ps->prefs.transport == PRN_TRANS_USB) {
                    prn_discovered_t udev;
                    if (prn_usb_query_device(&udev) == 0) {
                        wb_snprintf(msg, sizeof(msg), "%s vid=%04X pid=%04X rec=%s\n%s",
                                    prn_vendor_name(udev.vendor), (unsigned)udev.usb_vid, (unsigned)udev.usb_pid,
                                    prn_vendor_driver_name(udev.rec_driver), udev.model[0] ? udev.model : udev.raw_id);
                        ps->prefs.driver_mode = udev.rec_driver;
                        prnprev_refresh_gadgets(ps, w);
                        prnprev_render_live(ps);
                        intuition_redraw_window(w);
                    } else wb_strcpy(msg, "No USB printer responded.");
                } else if (ps->prefs.net_host[0]) {
                    if (ps->prefs.transport == PRN_TRANS_WIFI_BJNP) {
                        prn_discovered_t bdev;
                        if (prn_wifi_bjnp_query(ps->prefs.net_host, ps->prefs.net_port, &bdev) == 0)
                            wb_snprintf(msg, sizeof(msg), "Canon BJNP OK: %s (%s:%u)", bdev.model, bdev.host, (unsigned)bdev.port);
                        else
                            wb_snprintf(msg, sizeof(msg), "Canon BJNP probe failed: %s:%u", ps->prefs.net_host, (unsigned)ps->prefs.net_port);
                    } else {
                        prn_ipp_status_t ist;
                        if (prn_wifi_ipp_query(ps->prefs.net_host, ps->prefs.net_port, ps->prefs.ipp_path, &ist) == 0)
                            wb_snprintf(msg, sizeof(msg), "IPP OK: %s (state=%u)\n%s",
                                        ist.make_model[0] ? ist.make_model : ist.printer_name,
                                        (unsigned)ist.printer_state, ist.doc_formats);
                        else
                            wb_snprintf(msg, sizeof(msg), "No IPP response from %s:%u%s",
                                        ps->prefs.net_host, (unsigned)ps->prefs.net_port, ps->prefs.ipp_path);
                    }
                } else {
                    wb_strcpy(msg, "Select USB or enter a WiFi host IP in Output.");
                }
                info_tool_req("Printer Probe", msg);
                break;
            }
            case 9:  ps->prefs.color_mode  = (uint8_t)(gt_get_val(g) % 3U); prnprev_render_live(ps); intuition_redraw_window(w); break;
            case 10: ps->prefs.dither_mode = (uint8_t)(gt_get_val(g) % 3U); prnprev_render_live(ps); intuition_redraw_window(w); break;
            case 11: ps->prefs.paper_size  = (uint8_t)(gt_get_val(g) % 3U); prnprev_render_live(ps); intuition_redraw_window(w); break;
            case 12: ps->prefs.orientation = (uint8_t)(gt_get_val(g) & 1U); prnprev_render_live(ps); intuition_redraw_window(w); break;
            case 13: ps->prefs.quality     = (uint8_t)(gt_get_val(g) & 1U); prnprev_render_live(ps); intuition_redraw_window(w); break;
            case 14: ps->prefs.margin_pt   = g_prev_mvals[gt_get_val(g) & 3U]; prnprev_render_live(ps); intuition_redraw_window(w); break;
            case 15: ps->prefs.copies      = (uint8_t)((gt_get_val(g) % 5U) + 1U); intuition_redraw_window(w); break;
            case 16: ps->prefs.preview     = gt_get_val(g) ? 1 : 0; break;
            case 17: /* Save Defaults */
                prnprev_sync_strings(ps);
                prn_set_prefs(&ps->prefs);
                prn_save_prefs_iff(&ps->prefs);
                wb_desktop_set_status("Saved Printer Output Settings to ENVARC:Sys/printer.prefs");
                break;
            case 18: /* Reset */
                prn_reset_default_prefs(&ps->prefs);
                prnprev_refresh_gadgets(ps, w);
                prnprev_render_live(ps);
                intuition_redraw_window(w);
                break;
            case 19: /* Printer Prefs */
                wb_app_prefs_printer();
                break;
            case 20: /* Print */
                prnprev_execute_print(ps, w);
                break;
            case 21: /* Save PDF... */
                prnprev_export_pdf(ps);
                break;
            case 22: /* Refresh */
                prnprev_sync_strings(ps);
                prnprev_render_live(ps);
                intuition_redraw_window(w);
                break;
            case 23: /* Cancel */
                prnprev_close(w);
                return;
            default: break;
        }
    }
}

void wb_app_print_requester(const char *src_path, const ULONG *src_argb, ULONG src_w, ULONG src_h,
                            const char *job_title, const void *prefs_override,
                            BOOL is_testpage, BOOL already_printed) {
    if (g_prnprev_win) {
        prnprev_close(g_prnprev_win);
    }
    prnprev_st_t *ps = (prnprev_st_t *)wb_zalloc(sizeof(prnprev_st_t));
    if (!ps) return;

    if (prefs_override) ps->prefs = *(const k68_prn_prefs_t *)prefs_override;
    else prn_get_prefs(&ps->prefs);
    char target_note[160] = "";
    if (!prefs_override && !already_printed) {
        prn_discovered_t udev;
        wb_memset(&udev, 0, sizeof(udev));
        if (ps->prefs.transport == PRN_TRANS_FILE && !ps->prefs.net_host[0] &&
            prn_usb_query_device(&udev) == 0) {
            ps->prefs.transport   = PRN_TRANS_USB;
            ps->prefs.driver_mode = udev.rec_driver;
        }
    }
    (void)prn_resolve_effective_target(&ps->prefs, target_note, sizeof(target_note));
    ps->is_testpage = is_testpage;
    ps->printed = already_printed;

    if (src_path && src_path[0]) wb_strncpy(ps->src_path, src_path, sizeof(ps->src_path) - 1);
    if (job_title && job_title[0]) wb_strncpy(ps->job_title, job_title, sizeof(ps->job_title) - 1);
    else if (ps->src_path[0]) wb_strncpy(ps->job_title, prn_basename(ps->src_path), sizeof(ps->job_title) - 1);
    else wb_strcpy(ps->job_title, is_testpage ? "Printer Test Page" : "Document");

    if (src_argb && src_w > 0 && src_h > 0 && src_w <= 4096 && src_h <= 4096) {
        size_t bytes = (size_t)src_w * (size_t)src_h * sizeof(ULONG);
        ps->src_argb = (ULONG *)wb_malloc(bytes);
        if (ps->src_argb) {
            wb_memcpy(ps->src_argb, src_argb, bytes);
            ps->src_w = (uint32_t)src_w;
            ps->src_h = (uint32_t)src_h;
        }
    } else if (is_testpage) {
        ULONG *tpx = NULL; uint32_t tw = 0, th = 0;
        if (prn_pdf_build_testpage_argb(&tpx, &tw, &th) == 0 && tpx) {
            ps->src_argb = tpx;
            ps->src_w = tw;
            ps->src_h = th;
        }
    } else if (!ps->src_path[0]) {
        prn_get_last_source(ps->src_path, sizeof(ps->src_path), NULL);
        prn_get_last_job(ps->pdf_path, sizeof(ps->pdf_path), NULL);
    }

    if (already_printed) {
        wb_snprintf(ps->result_msg, sizeof(ps->result_msg), "%s via %s",
                    prn_vendor_driver_name(ps->prefs.driver_mode),
                    prn_vendor_transport_name(ps->prefs.transport));
    } else if (target_note[0]) {
        wb_strncpy(ps->result_msg, target_note, sizeof(ps->result_msg) - 1);
        ps->result_msg[sizeof(ps->result_msg) - 1] = '\0';
    }

    prnprev_render_live(ps);

    const char *out_or_host = (ps->prefs.transport >= PRN_TRANS_WIFI_IPP)
                              ? ps->prefs.net_host : ps->prefs.output_path;
    wb_snprintf(ps->port_str, sizeof(ps->port_str), "%u",
                (unsigned)(ps->prefs.net_port ? ps->prefs.net_port : PRN_PORT_IPP));
    wb_snprintf(ps->title_buf, sizeof(ps->title_buf), "Print Preview & Output - %s", ps->job_title);

    struct Gadget *glist = NULL, *g = CreateContext(&glist);

    /* Right Pane: Output Settings (window coords, labels left of x=382, controls x=382..606) */
    struct NewGadget n1 = { 382, 44, 224, 20, (STRPTR)"Driver:", NULL, 1, 0, NULL, NULL };
    struct TagItem t1[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_req_drivers }, { GTCY_Active, ps->prefs.driver_mode <= PRN_DRV_MAX ? ps->prefs.driver_mode : 0 }, { TAG_DONE, 0 } };
    ps->g_drv = g = CreateGadgetA(CYCLE_KIND, g, &n1, t1);

    struct NewGadget n2 = { 382, 70, 224, 20, (STRPTR)"Transp:", NULL, 2, 0, NULL, NULL };
    struct TagItem t2[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_req_transports }, { GTCY_Active, ps->prefs.transport <= PRN_TRANS_MAX ? ps->prefs.transport : 0 }, { TAG_DONE, 0 } };
    ps->g_trn = g = CreateGadgetA(CYCLE_KIND, g, &n2, t2);

    struct NewGadget n3 = { 382, 96, 190, 20, (STRPTR)"Output:", NULL, 3, 0, NULL, NULL };
    struct TagItem t3[] = { { GTST_String, (ULONG)(uintptr_t)out_or_host }, { GTST_MaxChars, 127 }, { TAG_DONE, 0 } };
    ps->g_out = g = CreateGadgetA(STRING_KIND, g, &n3, t3);

    struct NewGadget n4 = { 576, 96, 30, 20, (STRPTR)"...", NULL, 4, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);

    struct NewGadget n5 = { 382, 122, 72, 20, (STRPTR)"Port:", NULL, 5, 0, NULL, NULL };
    struct TagItem t5[] = { { GTST_String, (ULONG)(uintptr_t)ps->port_str }, { GTST_MaxChars, 6 }, { TAG_DONE, 0 } };
    ps->g_port = g = CreateGadgetA(STRING_KIND, g, &n5, t5);

    struct NewGadget n6 = { 460, 122, 74, 20, (STRPTR)"Discover", NULL, 6, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n6, NULL);

    struct NewGadget n7 = { 538, 122, 68, 20, (STRPTR)"Probe", NULL, 7, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n7, NULL);

    struct NewGadget n8 = { 382, 148, 224, 20, (STRPTR)"IPP URI:", NULL, 8, 0, NULL, NULL };
    struct TagItem t8[] = { { GTST_String, (ULONG)(uintptr_t)ps->prefs.ipp_path }, { GTST_MaxChars, 63 }, { TAG_DONE, 0 } };
    ps->g_uri = g = CreateGadgetA(STRING_KIND, g, &n8, t8);

    struct NewGadget n9 = { 382, 178, 224, 20, (STRPTR)"Color:", NULL, 9, 0, NULL, NULL };
    struct TagItem t9[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prev_colors }, { GTCY_Active, ps->prefs.color_mode <= 2 ? ps->prefs.color_mode : 0 }, { TAG_DONE, 0 } };
    ps->g_col = g = CreateGadgetA(CYCLE_KIND, g, &n9, t9);

    struct NewGadget n10 = { 382, 204, 224, 20, (STRPTR)"Dither:", NULL, 10, 0, NULL, NULL };
    struct TagItem t10[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prev_dithers }, { GTCY_Active, ps->prefs.dither_mode <= 2 ? ps->prefs.dither_mode : 0 }, { TAG_DONE, 0 } };
    ps->g_dit = g = CreateGadgetA(CYCLE_KIND, g, &n10, t10);

    struct NewGadget n11 = { 382, 230, 224, 20, (STRPTR)"Paper:", NULL, 11, 0, NULL, NULL };
    struct TagItem t11[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prev_papers }, { GTCY_Active, ps->prefs.paper_size <= 2 ? ps->prefs.paper_size : 0 }, { TAG_DONE, 0 } };
    ps->g_pap = g = CreateGadgetA(CYCLE_KIND, g, &n11, t11);

    struct NewGadget n12 = { 382, 256, 224, 20, (STRPTR)"Orient:", NULL, 12, 0, NULL, NULL };
    struct TagItem t12[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prev_orients }, { GTCY_Active, ps->prefs.orientation ? 1 : 0 }, { TAG_DONE, 0 } };
    ps->g_ori = g = CreateGadgetA(CYCLE_KIND, g, &n12, t12);

    struct NewGadget n13 = { 382, 282, 224, 20, (STRPTR)"Quality:", NULL, 13, 0, NULL, NULL };
    struct TagItem t13[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prev_quals }, { GTCY_Active, ps->prefs.quality ? 1 : 0 }, { TAG_DONE, 0 } };
    ps->g_qua = g = CreateGadgetA(CYCLE_KIND, g, &n13, t13);

    struct NewGadget n14 = { 382, 308, 92, 20, (STRPTR)"Margin:", NULL, 14, 0, NULL, NULL };
    struct TagItem t14[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prev_margins }, { GTCY_Active, (ULONG)prnprev_margin_idx(ps->prefs.margin_pt) }, { TAG_DONE, 0 } };
    ps->g_mar = g = CreateGadgetA(CYCLE_KIND, g, &n14, t14);

    struct NewGadget n15 = { 544, 308, 62, 20, (STRPTR)"Copies:", NULL, 15, 0, NULL, NULL };
    struct TagItem t15[] = { { GTCY_Labels, (ULONG)(uintptr_t)g_prev_copies }, { GTCY_Active, (ps->prefs.copies >= 1 && ps->prefs.copies <= 5) ? (ULONG)(ps->prefs.copies - 1) : 0 }, { TAG_DONE, 0 } };
    ps->g_cpy = g = CreateGadgetA(CYCLE_KIND, g, &n15, t15);

    struct NewGadget n16 = { 382, 336, 20, 18, (STRPTR)"Preview before print", NULL, 16, 0, NULL, NULL };
    struct TagItem t16[] = { { GTCB_Checked, ps->prefs.preview ? 1 : 0 }, { TAG_DONE, 0 } };
    ps->g_prev = g = CreateGadgetA(CHECKBOX_KIND, g, &n16, t16);

    struct NewGadget n17 = { 304, 362, 112, 20, (STRPTR)"Save Defaults", NULL, 17, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n17, NULL);

    struct NewGadget n18 = { 422, 362, 76, 20, (STRPTR)"Reset", NULL, 18, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n18, NULL);

    struct NewGadget n19 = { 504, 362, 102, 20, (STRPTR)"Printer Prefs", NULL, 19, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n19, NULL);

    /* Bottom Action Row */
    struct NewGadget nb1 = { 12, 412, 110, 24, (STRPTR)"Print", NULL, 20, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb1, NULL);

    struct NewGadget nb2 = { 132, 412, 104, 24, (STRPTR)"Save PDF...", NULL, 21, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb2, NULL);

    struct NewGadget nb3 = { 246, 412, 86, 24, (STRPTR)"Refresh", NULL, 22, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &nb3, NULL);

    struct NewGadget nb4 = { 516, 412, 100, 24, (STRPTR)"Cancel", NULL, 23, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &nb4, NULL);

    ps->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 148 }, { WA_Top, 54 }, { WA_Width, 642 }, { WA_Height, 486 },
        { WA_Title, (ULONG)(uintptr_t)ps->title_buf },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL },
        { WA_Gadgets, (ULONG)(uintptr_t)glist }, { WA_UserData, (ULONG)(uintptr_t)ps },
        { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) {
        g_prnprev_win = w;
        w->OnRedraw = prnprev_draw;
        w->OnEvent = prnprev_ev;
        w->OnClose = prnprev_close;
    } else {
        prnprev_free_all(ps);
    }
    intuition_redraw_all();
}

void wb_app_print_preview(const char *pdf_path, const char *src_path,
                          const ULONG *src_argb, ULONG src_w, ULONG src_h) {
    char pbuf[160] = "";
    k68_prn_prefs_t pf;
    prn_get_prefs(&pf);
    const char *use_src = (src_path && src_path[0]) ? src_path :
                          (pdf_path && pdf_path[0]) ? pdf_path : NULL;
    if (!use_src && !(src_argb && src_w && src_h)) {
        prn_get_last_source(pbuf, sizeof(pbuf), &pf);
        use_src = pbuf;
    }
    wb_app_print_requester(use_src, src_argb, src_w, src_h,
                           use_src ? prn_basename(use_src) : "Last Job",
                           &pf, FALSE, TRUE);
}

void wb_app_printfiles(const char *p) {
    char chosen[160] = "";
    if (p && p[0]) {
        wb_strncpy(chosen, p, sizeof(chosen) - 1);
    } else {
        struct TagItem tags[] = {
            { ASLFR_TitleText, (ULONG)(uintptr_t)"Select File to Print" },
            { ASLFR_InitialDrawer, (ULONG)(uintptr_t)"SYS:Samples" },
            { ASLFR_InitialFile, (ULONG)(uintptr_t)"boing.ilbm" },
            { TAG_DONE, 0 }
        };
        struct FileRequester *fr = (struct FileRequester *)AllocAslRequest(ASL_FileRequest, tags);
        if (!fr) return;
        BOOL ok = AslRequest(fr, NULL);
        if (ok && fr->fr_File[0]) {
            if (fr->fr_Drawer[0]) wb_snprintf(chosen, sizeof(chosen), "%s/%s", fr->fr_Drawer, fr->fr_File);
            else wb_strncpy(chosen, fr->fr_File, sizeof(chosen) - 1);
        }
        FreeAslRequest(fr);
        if (!chosen[0]) return;
    }
    /* Always show Print Preview & Output Settings requester BEFORE printing */
    wb_app_print_requester(chosen, NULL, 0, 0, prn_basename(chosen), NULL, FALSE, FALSE);
}
/* ==================== Persistent Status/Toggle Utility Windows ==================== */
typedef struct tool_stat_st {
    int kind; /* 0=CMD, 1=InitPrinter, 2=PrepCard, 3=Lacer, 4=KModCtl */
    char lines[16][88];
    int nlines;
    struct Gadget *glist;
} tool_stat_st_t;

static void ts_populate(tool_stat_st_t *st, BOOL do_action) {
    st->nlines = 0;
    if (st->kind == 0) { /* CMD */
        bool redir = do_action ? prn_toggle_cmd_redirect() : FALSE;
        uint32_t tb = 0, jb = 0;
        prn_get_stats(&tb, &jb, NULL);
        if (!do_action) {
            redir = prn_toggle_cmd_redirect();
            redir = prn_toggle_cmd_redirect();
        }
        wb_snprintf(st->lines[st->nlines++], 88, "Parallel/Printer CMD Capture Monitor");
        wb_snprintf(st->lines[st->nlines++], 88, "Mode: %s", redir ? "Capture-to-file ONLY" : "Spooler + PV_PRN");
        wb_snprintf(st->lines[st->nlines++], 88, "Queued Jobs: %u  |  Spooler Bytes: %u", jb, tb);
        wb_snprintf(st->lines[st->nlines++], 88, "Click Toggle to redirect parallel output.");
    } else if (st->kind == 1) { /* InitPrinter */
        char msg[128];
        if (do_action) prn_reset(msg, sizeof(msg));
        else wb_strcpy(msg, "Printer ready. Click Reset to send init sequence.");
        wb_snprintf(st->lines[st->nlines++], 88, "Printer Initialization & Reset Tool");
        wb_snprintf(st->lines[st->nlines++], 88, "Status: %s", msg);
        uint32_t tb = 0, jb = 0;
        prn_get_stats(&tb, &jb, NULL);
        wb_snprintf(st->lines[st->nlines++], 88, "Active Jobs: %u  |  Buffer Bytes: %u", jb, tb);
    } else if (st->kind == 2) { /* PrepCard */
        int n = k68_blk_count();
        wb_snprintf(st->lines[st->nlines++], 88, "PCMCIA / Removable Storage Manager");
        wb_snprintf(st->lines[st->nlines++], 88, "Removable PCMCIA cards: 0 present");
        wb_snprintf(st->lines[st->nlines++], 88, "Discovered block device(s): %d", n);
        for (int i = 0; i < n && st->nlines < 14; i++) {
            k68_disk_t *dk = k68_blk_get(i);
            if (!dk) continue;
            wb_snprintf(st->lines[st->nlines++], 88, "  [%d] %s  (%s)", i, dk->name, dk->model);
        }
    } else if (st->kind == 3) { /* Lacer */
        ULONG mid = 0, mw = 0, mh = 0, mf = 0; UBYTE md = 32; WORD ox = 0, oy = 0;
        gfx_get_active_mode(&mid, &mw, &mh, &md, &mf, &ox, &oy);
        ULONG want = GFX_MF_INTERLACE | GFX_MF_SCANLINES;
        if (do_action) {
            if ((mf & want) == 0) mf |= want; else mf &= ~want;
            wb_reconfigure_screen(mid, mw, mh, md, mf, ox, oy);
        }
        BOOL on = (mf & want) != 0;
        wb_snprintf(st->lines[st->nlines++], 88, "Display Interlace / Scanline Controller");
        wb_snprintf(st->lines[st->nlines++], 88, "Mode: %s (%ux%u %u-bit)", gfx_active_monitor_name(), (unsigned)mw, (unsigned)mh, (unsigned)md);
        wb_snprintf(st->lines[st->nlines++], 88, "Interlace + Scanlines: %s  (flags=0x%X)", on ? "ON" : "OFF (Progressive)", (unsigned)mf);
    } else if (st->kind == 4) { /* KModCtl */
#ifdef PFS3_FREESTANDING
        uint32_t cnt = pv_r32(KPV_SYS_BASE + 0x18);
        wb_snprintf(st->lines[st->nlines++], 88, "Loaded x86_64 Microkernel .kmod Drivers (%u):", cnt);
        char info[88];
        for (uint32_t i = 0; i < cnt && st->nlines < 15; i++) {
            wb_memset(info, 0, sizeof(info));
            pv_w32(KPV_SYS_BASE + 0x24, i);
            pv_w32(KPV_SYS_BASE + 0x28, (uint32_t)(uintptr_t)info);
            pv_w32(KPV_SYS_BASE + 0x20, 3);
            wb_snprintf(st->lines[st->nlines++], 88, "  [%u] %s", i, info);
        }
#else
        wb_snprintf(st->lines[st->nlines++], 88, "Loaded x86_64 Microkernel .kmod Drivers (host sim):");
        wb_snprintf(st->lines[st->nlines++], 88, "  [0] sample_drv.kmod   (ready)");
        wb_snprintf(st->lines[st->nlines++], 88, "  [1] gfx_rtg.kmod      (active)");
        wb_snprintf(st->lines[st->nlines++], 88, "  [2] printer_spool.kmod (active)");
#endif
    }
}

static void ts_close(struct Window *w) {
    tool_stat_st_t *st = (tool_stat_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL; CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void ts_draw(struct Window *w, struct RastPort *rp) {
    tool_stat_st_t *st = (tool_stat_st_t *)w->UserData;
    LONG iw = w->Width - w->BorderLeft - w->BorderRight;
    LONG ih = w->Height - w->BorderTop - w->BorderBottom;
    intuition_draw_window_bg(w, rp);
    if (!st) return;
    gfx_fill_rect_argb(rp, 10, 10, iw - 20, ih - 50, 0xFF606060U);
    gfx_fill_rect_argb(rp, 11, 11, iw - 22, ih - 52, 0xFFFFFFFFU);
    for (int i = 0; i < st->nlines; i++) {
        gfx_draw_text_argb(rp, 16, 26 + i * 15, st->lines[i], -1, (i == 0 ? 0xFF003388U : 0xFF000000U), 0, FALSE);
    }
}
static void ts_ev(struct Window *w, struct IntuiMessage *m) {
    tool_stat_st_t *st = (tool_stat_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { ts_close(w); return; }
    if (m->Class == IDCMP_GADGETUP && m->IAddress) {
        UWORD gid = ((struct Gadget *)m->IAddress)->GadgetID;
        if (gid == 1) { ts_populate(st, TRUE); intuition_redraw_window(w); }
        else if (gid == 2) { ts_populate(st, FALSE); intuition_redraw_window(w); }
        else if (gid == 3) { ts_close(w); }
    }
}
static void ts_open(int kind, const char *title, const char *act_label, LONG ww, LONG wh) {
    tool_stat_st_t *st = (tool_stat_st_t *)wb_zalloc(sizeof(tool_stat_st_t));
    if (!st) return;
    st->kind = kind;
    ts_populate(st, FALSE);
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    LONG by = wh - 56;
    if (act_label) {
        struct NewGadget n1 = { 12, (WORD)by, 110, 22, (STRPTR)act_label, NULL, 1, 0, NULL, NULL };
        g = CreateGadgetA(BUTTON_KIND, g, &n1, NULL);
    }
    struct NewGadget n2 = { (WORD)(act_label ? 132 : 12), (WORD)by, 90, 22, (STRPTR)"Refresh", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { (WORD)(ww - 116), (WORD)by, 90, 22, (STRPTR)"Close", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 210 + kind * 18 }, { WA_Top, 130 + kind * 16 },
        { WA_Width, (ULONG)ww }, { WA_Height, (ULONG)wh },
        { WA_Title, (IPTR)title },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_SIZEGADGET },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = ts_draw; w->OnEvent = ts_ev; w->OnClose = ts_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

void wb_app_cmd(void) { ts_open(0, "CMD - Printer Redirect", "Toggle", 440, 170); }
void wb_app_graphicdump(void) {
    ULONG w = 0, h = 0;
    const ULONG *px = gfx_get_screen_pixels(&w, &h);
    /* Always show Print Preview & Output Settings requester BEFORE printing */
    wb_app_print_requester(NULL, px, w, h, "Screen GraphicDump", NULL, FALSE, FALSE);
}
void wb_app_initprinter(void) { ts_open(1, "InitPrinter", "Reset Printer", 440, 160); }
void wb_app_prepcard(void) { ts_open(2, "PrepCard - Storage", NULL, 460, 240); }
void wb_app_lacer(void) { ts_open(3, "Lacer - Scanlines", "Toggle Lacer", 440, 160); }
void wb_app_kmodctl(void) { ts_open(4, "KModCtl - Kernel Drivers", NULL, 520, 290); }

void wb_app_colors(void) { wb_app_prefs_palette(); }

/* ==================== HDBackup (SYS:Tools/HDBackup) ==================== */
typedef struct hdb_st {
    struct Gadget *glist, *g_src, *g_dst;
    char status[128];
    char detail[128];
} hdb_st_t;

static void hdb_close(struct Window *w) {
    hdb_st_t *st = (hdb_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void hdb_draw(struct Window *w, struct RastPort *rp) {
    hdb_st_t *st = (hdb_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    gfx_fill_rect_argb(rp, 12, 92, w->Width - 40, 74, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 12, 92, w->Width - 40, 74, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    if (!st) return;
    gfx_draw_text_argb(rp, 18 - w->ScrollX, 114 - w->ScrollY, st->status, -1, 0xFF002255U, 0, FALSE);
    if (st->detail[0])
        gfx_draw_text_argb(rp, 18 - w->ScrollX, 134 - w->ScrollY, st->detail, -1, 0xFF000000U, 0, FALSE);
}
static void hdb_ev(struct Window *w, struct IntuiMessage *m) {
    hdb_st_t *st = (hdb_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { hdb_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        const char *src = ((struct StringInfo *)st->g_src->SpecialInfo)->Buffer;
        const char *dst = ((struct StringInfo *)st->g_dst->SpecialInfo)->Buffer;
        if (g->GadgetID == 1) {
            char cmd[224];
            wb_snprintf(cmd, sizeof(cmd), "Tar cf %s %s", dst, src);
            int rc = dos_run_command_line(cmd);
            fs_stat_t fst;
            if (rc == 0 && vfs_stat(dst, &fst) == 0) {
                wb_snprintf(st->status, sizeof(st->status), "Backup OK: %s", dst);
                wb_snprintf(st->detail, sizeof(st->detail), "Source: %s  |  Archive size: %u bytes", src, (unsigned)fst.size);
            } else {
                wb_snprintf(st->status, sizeof(st->status), "Backup finished (rc=%d)", rc);
                wb_snprintf(st->detail, sizeof(st->detail), "Check source path '%s' and target '%s'.", src, dst);
            }
            intuition_redraw_window(w);
        } else if (g->GadgetID == 2) {
            fs_stat_t fst;
            if (vfs_stat(dst, &fst) == 0 && fst.size > 0) {
                char cmd[192];
                wb_snprintf(cmd, sizeof(cmd), "Tar tf %s", dst);
                int rc = dos_run_command_line(cmd);
                wb_snprintf(st->status, sizeof(st->status), rc == 0 ? "Verify OK: %s" : "Verify returned rc=%d", dst, rc);
                wb_snprintf(st->detail, sizeof(st->detail), "Archive size: %u bytes", (unsigned)fst.size);
            } else {
                wb_snprintf(st->status, sizeof(st->status), "Archive not found: %s", dst);
                wb_strcpy(st->detail, "Run Backup first to create the archive.");
            }
            intuition_redraw_window(w);
        } else if (g->GadgetID == 3) hdb_close(w);
    }
}
void wb_app_hdbackup(void) {
    hdb_st_t *st = (hdb_st_t *)wb_zalloc(sizeof(hdb_st_t));
    if (!st) return;
    wb_strcpy(st->status, "Ready to back up drawer/volume to TAR archive.");
    wb_strcpy(st->detail, "Select Source and Archive paths, then click Backup.");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 82, 26, 300, 22, (STRPTR)"Source:", NULL, 10, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)"SYS:S" }, { GTST_MaxChars, 95 }, { TAG_DONE, 0 } };
    st->g_src = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 82, 54, 300, 22, (STRPTR)"Archive:", NULL, 11, 0, NULL, NULL };
    struct TagItem t2[] = { { GTST_String, (IPTR)"RAM:backup.tar" }, { GTST_MaxChars, 95 }, { TAG_DONE, 0 } };
    st->g_dst = g = CreateGadgetA(STRING_KIND, g, &n2, t2);
    struct NewGadget n3 = { 14, 182, 92, 22, (STRPTR)"Backup", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 116, 182, 92, 22, (STRPTR)"Verify", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 296, 182, 86, 22, (STRPTR)"Close", NULL, 3, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 240 }, { WA_Top, 160 }, { WA_Width, 420 }, { WA_Height, 230 },
        { WA_Title, (IPTR)"HDBackup - Hard Disk Backup" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = hdb_draw; w->OnEvent = hdb_ev; w->OnClose = hdb_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}

/* ==================== DiskImage (SYS:Tools/DiskImage) ==================== */
typedef struct dimg_st {
    struct Gadget *glist, *g_img;
    char status[128];
    char detail[128];
} dimg_st_t;

static void dimg_close(struct Window *w) {
    dimg_st_t *st = (dimg_st_t *)w->UserData;
    struct Gadget *gl = st ? st->glist : NULL;
    w->UserData = NULL;
    CloseWindow(w);
    if (gl) FreeGadgets(gl);
    if (st) wb_free(st);
}
static void dimg_draw(struct Window *w, struct RastPort *rp) {
    dimg_st_t *st = (dimg_st_t *)w->UserData;
    intuition_draw_window_bg(w, rp);
    gfx_fill_rect_argb(rp, 12, 68, w->Width - 40, 108, 0xFFFFFFFFU);
    gfx_draw_bevel(rp, 12, 68, w->Width - 40, 108, TRUE, 0xFFFFFFFFU, 0xFF000000U);
    if (!st) return;
    gfx_draw_text_argb(rp, 18 - w->ScrollX, 92 - w->ScrollY, st->status, -1, 0xFF002255U, 0, FALSE);
    if (st->detail[0])
        gfx_draw_text_argb(rp, 18 - w->ScrollX, 114 - w->ScrollY, st->detail, -1, 0xFF000000U, 0, FALSE);
    gfx_draw_text_argb(rp, 18 - w->ScrollX, 144 - w->ScrollY, "Supported: ADF, ADZ, HDF, ISO, BIN/CUE, IMG (trackfile.device v2.4)", -1, 0xFF444444U, 0, FALSE);
}
static void dimg_ev(struct Window *w, struct IntuiMessage *m) {
    dimg_st_t *st = (dimg_st_t *)w->UserData;
    if (!st) return;
    if (m->Class == IDCMP_CLOSEWINDOW) { dimg_close(w); return; }
    if (m->Class == IDCMP_GADGETUP) {
        struct Gadget *g = (struct Gadget *)m->IAddress;
        if (!g) return;
        const char *img = ((struct StringInfo *)st->g_img->SpecialInfo)->Buffer;
        char cmd[224];
        if (g->GadgetID == 1) {
            wb_snprintf(cmd, sizeof(cmd), "MountImage %s", img);
            int rc = dos_run_command_line(cmd);
            wb_snprintf(st->status, sizeof(st->status), rc == 0 ? "Mounted: %s" : "MountImage failed (rc=%d)", img, rc);
            wb_strcpy(st->detail, rc == 0 ? "Check AmI x64 v0.7 desktop or AmI x64 Shell 'Info' for volume." : "Verify image path exists.");
            wb_desktop_refresh_volumes();
            intuition_redraw_window(w);
        } else if (g->GadgetID == 2) {
            wb_snprintf(cmd, sizeof(cmd), "Unmount %s", img);
            int rc = dos_run_command_line(cmd);
            wb_snprintf(st->status, sizeof(st->status), rc == 0 ? "Unmounted: %s" : "Unmount returned rc=%d", img, rc);
            wb_strcpy(st->detail, "Image released from virtual drive unit.");
            wb_desktop_refresh_volumes();
            intuition_redraw_window(w);
        } else if (g->GadgetID == 3) {
            int rc = dos_run_command_line("DAControl INFO");
            wb_snprintf(st->status, sizeof(st->status), "DAControl INFO completed (rc=%d)", rc);
            wb_strcpy(st->detail, "Active virtual units printed to AmI x64 Shell.");
            intuition_redraw_window(w);
        } else if (g->GadgetID == 4) dimg_close(w);
    }
}
void wb_app_diskimage(void) {
    dimg_st_t *st = (dimg_st_t *)wb_zalloc(sizeof(dimg_st_t));
    if (!st) return;
    wb_strcpy(st->status, "Mount ADF/HDF/ISO/IMG disk images via trackfile.device.");
    wb_strcpy(st->detail, "Click Mount to attach, Eject to unmount, or Info for status.");
    struct Gadget *glist = NULL, *g = CreateContext(&glist);
    struct NewGadget n1 = { 72, 28, 350, 22, (STRPTR)"Image:", NULL, 10, 0, NULL, NULL };
    struct TagItem t1[] = { { GTST_String, (IPTR)"SYS:Samples/floppy_demo.adf" }, { GTST_MaxChars, 127 }, { TAG_DONE, 0 } };
    st->g_img = g = CreateGadgetA(STRING_KIND, g, &n1, t1);
    struct NewGadget n2 = { 14, 192, 82, 22, (STRPTR)"Mount", NULL, 1, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n2, NULL);
    struct NewGadget n3 = { 104, 192, 114, 22, (STRPTR)"Eject/Unmount", NULL, 2, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n3, NULL);
    struct NewGadget n4 = { 226, 192, 68, 22, (STRPTR)"Info", NULL, 3, 0, NULL, NULL };
    g = CreateGadgetA(BUTTON_KIND, g, &n4, NULL);
    struct NewGadget n5 = { 340, 192, 82, 22, (STRPTR)"Close", NULL, 4, 0, NULL, NULL };
    CreateGadgetA(BUTTON_KIND, g, &n5, NULL);
    st->glist = glist;
    struct TagItem wt[] = {
        { WA_Left, 220 }, { WA_Top, 150 }, { WA_Width, 460 }, { WA_Height, 240 },
        { WA_Title, (IPTR)"DiskImage - ADF/HDF/ISO Mount Tool" },
        { WA_Flags, WFLG_DRAGBAR | WFLG_CLOSEGADGET | WFLG_DEPTHGADGET | WFLG_SIZEGADGET | WFLG_VSCROLL | WFLG_HSCROLL | WFLG_ACTIVATE },
        { WA_Gadgets, (IPTR)glist }, { WA_UserData, (IPTR)st }, { TAG_DONE, 0 }
    };
    struct Window *w = OpenWindowTagList(NULL, wt);
    if (w) { w->OnRedraw = dimg_draw; w->OnEvent = dimg_ev; w->OnClose = dimg_close; }
    else { FreeGadgets(glist); wb_free(st); }
    intuition_redraw_all();
}
