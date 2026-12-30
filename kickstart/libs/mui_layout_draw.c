/* Clean-room MUI 3.8 / MUI 5 Themes/Prefs, Text Engine, Frames/Vector Images,
 * Area.mui, and Group.mui dynamic weighted layout solver.
 * Strictly portable C11 (GCC m68k freestanding + host Clang/GCC + Windows MSVC). */

#include "libraries/mui_clean.h"

#define ID_PREF MAKE_ID('P','R','E','F')
#define ID_MUIP MAKE_ID('M','U','I','P')

#ifndef FSF_UNDERLINED
#define FSF_UNDERLINED 0x01U
#define FSF_BOLD       0x02U
#define FSF_ITALIC     0x04U
#endif

static mui_prefs_t g_mui_prefs;
static BOOL g_mui_prefs_init = FALSE;

void mui_prefs_defaults(mui_prefs_t *p, int theme) {
    if (!p) return;
    wb_memset(p, 0, sizeof(*p));
    p->version = 1U;
    p->theme = (ULONG)((theme >= 0 && theme <= 3) ? theme : MUI_THEME_CLASSIC);
    p->group_spacing_h = 6;
    p->group_spacing_v = 4;
    p->inner_pad_h = 4;
    p->inner_pad_v = 3;
    p->win_margin = 8;
    p->show_bubble_help = 1;
    p->active_border = 1;
    wb_strcpy(p->font_normal, "topaz.font/8");
    wb_strcpy(p->font_fixed, "topaz.font/8");

    if (p->theme == MUI_THEME_MAGICWB) {
        p->frame_style = 0;
        p->pens[MPEN_SHINE]      = 0xFFEFEFEFU;
        p->pens[MPEN_HALFSHINE]  = 0xFFC2C6CCU;
        p->pens[MPEN_BACKGROUND] = 0xFFAEAEAEU;
        p->pens[MPEN_HALFSHADOW] = 0xFF7A7E84U;
        p->pens[MPEN_SHADOW]     = 0xFF1A1A1AU;
        p->pens[MPEN_TEXT]       = 0xFF111111U;
        p->pens[MPEN_FILL]       = 0xFF648BB2U;
        p->pens[MPEN_MARK]       = 0xFF3E6C9EU;
        p->pens[MPEN_MARKTEXT]   = 0xFFFFFFFFU;
    } else if (p->theme == MUI_THEME_MODERN) {
        p->frame_style = 1;
        p->group_spacing_h = 8;
        p->group_spacing_v = 6;
        p->inner_pad_h = 6;
        p->inner_pad_v = 4;
        p->pens[MPEN_SHINE]      = 0xFFF4F7FAU;
        p->pens[MPEN_HALFSHINE]  = 0xFFDCE3ECU;
        p->pens[MPEN_BACKGROUND] = 0xFFC9D2DDU;
        p->pens[MPEN_HALFSHADOW] = 0xFF8B98A9U;
        p->pens[MPEN_SHADOW]     = 0xFF283444U;
        p->pens[MPEN_TEXT]       = 0xFF141E2AU;
        p->pens[MPEN_FILL]       = 0xFF3A7BD5U;
        p->pens[MPEN_MARK]       = 0xFF2B6CB0U;
        p->pens[MPEN_MARKTEXT]   = 0xFFFFFFFFU;
    } else if (p->theme == MUI_THEME_CONTRAST) {
        p->frame_style = 1;
        p->pens[MPEN_SHINE]      = 0xFFFFFFFFU;
        p->pens[MPEN_HALFSHINE]  = 0xFFDDDDDDU;
        p->pens[MPEN_BACKGROUND] = 0xFF181818U;
        p->pens[MPEN_HALFSHADOW] = 0xFF666666U;
        p->pens[MPEN_SHADOW]     = 0xFF000000U;
        p->pens[MPEN_TEXT]       = 0xFFFFFFFFU;
        p->pens[MPEN_FILL]       = 0xFFFFB000U;
        p->pens[MPEN_MARK]       = 0xFF0088FFU;
        p->pens[MPEN_MARKTEXT]   = 0xFFFFFFFFU;
    } else { /* MUI_THEME_CLASSIC (MUI 3.8) */
        p->frame_style = 0;
        p->pens[MPEN_SHINE]      = 0xFFFFFFFFU;
        p->pens[MPEN_HALFSHINE]  = 0xFFC4C4C4U;
        p->pens[MPEN_BACKGROUND] = 0xFFAAAAAAU;
        p->pens[MPEN_HALFSHADOW] = 0xFF707070U;
        p->pens[MPEN_SHADOW]     = 0xFF000000U;
        p->pens[MPEN_TEXT]       = 0xFF000000U;
        p->pens[MPEN_FILL]       = 0xFF6688BBU;
        p->pens[MPEN_MARK]       = 0xFF446699U;
        p->pens[MPEN_MARKTEXT]   = 0xFFFFFFFFU;
    }
}

static void mui_ensure_prefs(void) {
    if (!g_mui_prefs_init) {
        g_mui_prefs_init = TRUE;
        mui_prefs_defaults(&g_mui_prefs, MUI_THEME_CLASSIC);
        (void)mui_prefs_load(&g_mui_prefs, FALSE);
    }
}

void mui_prefs_get(mui_prefs_t *out) {
    mui_ensure_prefs();
    if (out) *out = g_mui_prefs;
}

void mui_prefs_set(const mui_prefs_t *in) {
    if (!in) return;
    g_mui_prefs_init = TRUE;
    g_mui_prefs = *in;
}

static ULONG argb_shade(ULONG c, int delta);

void mui_sync_from_rx_theme(const rx_theme_t *th) {
    if (!th) return;
    mui_ensure_prefs();
    ULONG bg = th->palette[0];
    ULONG fg = th->palette[1];
    ULONG acc = th->palette[3];
    ULONG aluma = (((acc >> 16) & 0xFFU) * 3U + ((acc >> 8) & 0xFFU) * 6U + (acc & 0xFFU)) / 10U;
    g_mui_prefs.pens[MPEN_BACKGROUND] = bg;
    g_mui_prefs.pens[MPEN_TEXT]       = fg;
    g_mui_prefs.pens[MPEN_FILL]       = acc;
    g_mui_prefs.pens[MPEN_MARK]       = acc;
    g_mui_prefs.pens[MPEN_MARKTEXT]   = (aluma >= 145U) ? 0xFF000000U : 0xFFFFFFFFU;
    g_mui_prefs.pens[MPEN_SHINE]      = argb_shade(bg, 48);
    g_mui_prefs.pens[MPEN_HALFSHINE]  = argb_shade(bg, 22);
    g_mui_prefs.pens[MPEN_HALFSHADOW] = argb_shade(bg, -38);
    g_mui_prefs.pens[MPEN_SHADOW]     = argb_shade(bg, -80);
    g_mui_prefs.frame_style = (th->style >= 1) ? 1 : 0;
}

ULONG mui_pen_argb(int mpen) {
    mui_ensure_prefs();
    if (mpen < 0 || mpen >= MPEN_COUNT) mpen = MPEN_TEXT;
    return g_mui_prefs.pens[mpen];
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

ULONG mui_parse_penspec(const char *spec, ULONG fallback_argb) {
    if (!spec || !spec[0]) return fallback_argb;
    if (spec[0] == 'm' || spec[0] == 'M') {
        int idx = wb_atoi(spec + 1);
        if (idx >= 0 && idx < MPEN_COUNT) return mui_pen_argb(idx);
    } else if (spec[0] == 'r' || spec[0] == 'R') {
        /* Support "rRRGGBB" or "rRRRRRRRR,GGGGGGGG,BBBBBBBB" */
        if (wb_strchr(spec + 1, ',')) {
            unsigned long r = 0, g = 0, b = 0;
            const char *p = spec + 1;
            int hv;
            while ((hv = hex_val(*p)) >= 0) { r = (r << 4) | (unsigned long)hv; p++; }
            if (*p == ',') p++;
            while ((hv = hex_val(*p)) >= 0) { g = (g << 4) | (unsigned long)hv; p++; }
            if (*p == ',') p++;
            while ((hv = hex_val(*p)) >= 0) { b = (b << 4) | (unsigned long)hv; p++; }
            return 0xFF000000U | (((r >> 24) & 0xFFU) << 16) | (((g >> 24) & 0xFFU) << 8) | ((b >> 24) & 0xFFU);
        }
        unsigned long rgb = 0;
        for (int i = 0; i < 6; i++) {
            int hv = hex_val(spec[1 + i]);
            if (hv < 0) return fallback_argb;
            rgb = (rgb << 4) | (unsigned long)hv;
        }
        return 0xFF000000U | rgb;
    } else if (spec[0] == 'p' || spec[0] == 'P') {
        int p = wb_atoi(spec + 1);
        if (p == 0) return mui_pen_argb(MPEN_BACKGROUND);
        if (p == 1) return mui_pen_argb(MPEN_TEXT);
        if (p == 2) return mui_pen_argb(MPEN_SHINE);
        if (p == 3) return mui_pen_argb(MPEN_FILL);
    }
    return fallback_argb;
}

static int mui_prefs_save_path(const char *path, const mui_prefs_t *in) {
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return -1;
    (void)InitIFFasFile(iff, path, TRUE);
    if (OpenIFF(iff, IFFF_WRITE) != 0) { FreeIFF(iff); return -1; }
    int rc = -1;
    if (PushChunk(iff, ID_PREF, ID_FORM, IFFSIZE_UNKNOWN) == 0) {
        if (PushChunk(iff, ID_PREF, ID_MUIP, (LONG)sizeof(mui_prefs_t)) == 0) {
            if (WriteChunkBytes(iff, in, (LONG)sizeof(mui_prefs_t)) == (LONG)sizeof(mui_prefs_t)) {
                rc = 0;
            }
            PopChunk(iff);
        }
        PopChunk(iff);
    }
    CloseIFF(iff);
    FreeIFF(iff);
    return rc;
}

int mui_prefs_save(const mui_prefs_t *in, BOOL envarc) {
    mui_ensure_prefs();
    const mui_prefs_t *src = in ? in : &g_mui_prefs;
    if (in) g_mui_prefs = *in;
#ifdef PFS3_FREESTANDING
    (void)vfs_mkdir("ENV:MUI");
    int rc = mui_prefs_save_path("ENV:MUI/Global.prefs", src);
    if (envarc) {
        (void)vfs_mkdir("ENVARC:MUI");
        if (mui_prefs_save_path("ENVARC:MUI/Global.prefs", src) == 0) rc = 0;
    }
    return rc;
#else
    (void)envarc;
    return mui_prefs_save_path("mui_global.prefs", src);
#endif
}

static int mui_prefs_load_path(const char *path, mui_prefs_t *out) {
    if (!wb_file_exists(path)) return -1;
    struct IFFHandle *iff = AllocIFF();
    if (!iff) return -1;
    (void)InitIFFasFile(iff, path, FALSE);
    if (OpenIFF(iff, IFFF_READ) != 0) { FreeIFF(iff); return -1; }
    StopChunk(iff, ID_PREF, ID_MUIP);
    int rc = -1;
    if (ParseIFF(iff, IFFPARSE_SCAN) == 0) {
        mui_prefs_t tmp;
        wb_memset(&tmp, 0, sizeof(tmp));
        if (ReadChunkBytes(iff, &tmp, (LONG)sizeof(tmp)) >= (LONG)offsetof(mui_prefs_t, font_normal)) {
            if (tmp.version == 1U) {
                *out = tmp;
                rc = 0;
            }
        }
    }
    CloseIFF(iff);
    FreeIFF(iff);
    return rc;
}

int mui_prefs_load(mui_prefs_t *out, BOOL envarc) {
    if (!out) return -1;
#ifdef PFS3_FREESTANDING
    if (!envarc && mui_prefs_load_path("ENV:MUI/Global.prefs", out) == 0) {
        g_mui_prefs = *out;
        return 0;
    }
    if (mui_prefs_load_path("ENVARC:MUI/Global.prefs", out) == 0) {
        g_mui_prefs = *out;
        return 0;
    }
    return -1;
#else
    (void)envarc;
    if (mui_prefs_load_path("mui_global.prefs", out) == 0) {
        g_mui_prefs = *out;
        return 0;
    }
    return -1;
#endif
}

/* ==================== MUI Text Engine ==================== */
static int text_font_h(const struct RastPort *rp) {
    if (rp && rp->Font && rp->Font->tf_YSize > 0) return (int)rp->Font->tf_YSize;
    return 8;
}

static int text_font_base(const struct RastPort *rp) {
    if (rp && rp->Font && rp->Font->tf_Baseline > 0) return (int)rp->Font->tf_Baseline;
    return 7;
}

static LONG text_span_w(struct RastPort *rp, const char *s, int len) {
    if (len <= 0) return 0;
    if (rp && rp->Font) return TextLength(rp, s, (ULONG)len);
    return (LONG)(len * 8);
}

static char to_lower_ascii(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

/* Parse \33 escape sequence starting right after 0x1B. Returns chars consumed from s[pos+1..]. */
static int parse_mui_esc(const char *s, int *align, int *style, ULONG *color, BOOL *is_img, LONG *img_spec) {
    if (!s || !s[0]) return 0;
    char c = s[0];
    if (c == 'l') { if (align) *align = 0; return 1; }
    if (c == 'c') { if (align) *align = 1; return 1; }
    if (c == 'r') { if (align) *align = 2; return 1; }
    if (c == 'b') { if (style) *style |= (int)FSF_BOLD; return 1; }
    if (c == 'i') { if (style) *style |= (int)FSF_ITALIC; return 1; }
    if (c == 'u') { if (style) *style |= (int)FSF_UNDERLINED; return 1; }
    if (c == 'n') { if (style) *style = 0; if (color) *color = mui_pen_argb(MPEN_TEXT); return 1; }
    if (c >= '0' && c <= '8') {
        if (color) *color = mui_pen_argb((int)(c - '0'));
        return 1;
    }
    if (c == 'P' && s[1] == '[') {
        int end = 2;
        while (s[end] && s[end] != ']' && end < 40) end++;
        if (s[end] == ']') {
            char buf[40];
            int n = end - 2;
            if (n > 0 && n < 39) {
                wb_memcpy(buf, s + 2, (size_t)n);
                buf[n] = '\0';
                if (color) {
                    if (n == 6) {
                        char rbuf[8];
                        rbuf[0] = 'r'; wb_memcpy(rbuf + 1, buf, 7);
                        *color = mui_parse_penspec(rbuf, *color);
                    } else {
                        *color = mui_parse_penspec(buf, *color);
                    }
                }
            }
            return end + 1;
        }
    }
    if (c == 'I' && s[1] == '[') {
        int end = 2;
        while (s[end] && s[end] != ']' && end < 40) end++;
        if (s[end] == ']') {
            if (is_img) *is_img = TRUE;
            if (img_spec) {
                if (s[2] >= '0' && s[2] <= '9') *img_spec = wb_atoi(s + 2);
                else if (s[2] == '3' && s[3] == ':') *img_spec = wb_atoi(s + 4);
                else *img_spec = MUII_CheckMark;
            }
            return end + 1;
        }
    }
    return 1;
}

static void measure_line(struct RastPort *rp, const char *s, int len, LONG *out_w) {
    LONG w = 0;
    char seg[256];
    int sl = 0;
    for (int i = 0; i < len; ) {
        if ((UBYTE)s[i] == 0x1B) {
            if (sl > 0) { w += text_span_w(rp, seg, sl); sl = 0; }
            BOOL is_img = FALSE; LONG ispec = 0;
            i += 1 + parse_mui_esc(s + i + 1, NULL, NULL, NULL, &is_img, &ispec);
            if (is_img) w += 12;
        } else {
            if (sl < 255) seg[sl++] = s[i];
            i++;
        }
    }
    if (sl > 0) w += text_span_w(rp, seg, sl);
    if (out_w) *out_w = w;
}

void mui_text_measure(struct RastPort *rp, const char *txt, const char *preparse, LONG *out_w, LONG *out_h) {
    if (!txt) txt = "";
    int fh = text_font_h(rp);
    int lines = 1;
    LONG maxw = 0;
    (void)preparse;
    const char *p = txt;
    while (*p) {
        const char *nl = wb_strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)wb_strlen(p);
        LONG lw = 0;
        measure_line(rp, p, len, &lw);
        if (lw > maxw) maxw = lw;
        if (!nl) break;
        lines++;
        p = nl + 1;
    }
    if (out_w) *out_w = maxw;
    if (out_h) *out_h = (LONG)(lines * (fh + 2));
}

void mui_text_draw(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, const char *txt,
                   const char *preparse, char hichar, LONG shorten, ULONG def_color) {
    if (!rp || !rp->BitMap || !txt || w <= 0 || h <= 0) return;
    int align = 0, style = 0;
    ULONG color = def_color ? def_color : mui_pen_argb(MPEN_TEXT);
    if (preparse) {
        for (int i = 0; preparse[i]; ) {
            if ((UBYTE)preparse[i] == 0x1B) {
                i += 1 + parse_mui_esc(preparse + i + 1, &align, &style, &color, NULL, NULL);
            } else i++;
        }
    }

    int fh = text_font_h(rp);
    int fb = text_font_base(rp);
    int lines = 1;
    for (const char *q = txt; *q; q++) if (*q == '\n') lines++;
    LONG total_h = (LONG)(lines * (fh + 2) - 2);
    LONG cy = y + (h > total_h ? (h - total_h) / 2 : 0);

    BOOL hi_done = (hichar == 0);
    const char *p = txt;
    for (int li = 0; li < lines; li++) {
        const char *nl = wb_strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)wb_strlen(p);
        int lalign = align, lstyle = style;
        ULONG lcolor = color;
        int scan_a = lalign, scan_s = lstyle;
        ULONG scan_c = lcolor;
        for (int k = 0; k < len; ) {
            if ((UBYTE)p[k] == 0x1B) {
                k += 1 + parse_mui_esc(p + k + 1, &scan_a, &scan_s, &scan_c, NULL, NULL);
                if (k <= 4) { lalign = scan_a; }
            } else break;
        }
        LONG lw = 0;
        measure_line(rp, p, len, &lw);
        char shortened[256];
        const char *draw_p = p;
        int draw_len = len;
        if (shorten > 0 && lw > w && len < 250 && !wb_strchr(p, 0x1B)) {
            int max_chars = (int)(w / 8);
            if (max_chars > 4 && max_chars < len) {
                wb_memcpy(shortened, p, (size_t)(max_chars - 3));
                shortened[max_chars - 3] = '.';
                shortened[max_chars - 2] = '.';
                shortened[max_chars - 1] = '.';
                shortened[max_chars] = '\0';
                draw_p = shortened;
                draw_len = max_chars;
                lw = text_span_w(rp, draw_p, draw_len);
            }
        }
        LONG cx = x;
        if (lalign == 1) cx = x + (w - lw) / 2;
        else if (lalign == 2) cx = x + w - lw;
        if (cx < x) cx = x;

        char seg[256];
        int sl = 0;
        ULONG old_style = rp->AlgoStyle;
        struct Rectangle old_clip = rp->ClipBounds;
        BOOL old_hclip = rp->HasClip;
        LONG ax0 = rp->OriginX + x, ay0 = rp->OriginY + y;
        LONG ax1 = ax0 + w - 1, ay1 = ay0 + h - 1;
        if (old_hclip) {
            if (ax0 < old_clip.MinX) ax0 = old_clip.MinX;
            if (ay0 < old_clip.MinY) ay0 = old_clip.MinY;
            if (ax1 > old_clip.MaxX) ax1 = old_clip.MaxX;
            if (ay1 > old_clip.MaxY) ay1 = old_clip.MaxY;
        }
        if (ax1 >= ax0 && ay1 >= ay0) {
            rp->HasClip = TRUE;
            rp->ClipBounds.MinX = (WORD)ax0;
            rp->ClipBounds.MinY = (WORD)ay0;
            rp->ClipBounds.MaxX = (WORD)ax1;
            rp->ClipBounds.MaxY = (WORD)ay1;
            for (int i = 0; i <= draw_len; i++) {
                BOOL flush = (i == draw_len) || ((UBYTE)draw_p[i] == 0x1B);
                if (flush && sl > 0) {
                    seg[sl] = '\0';
                    SetSoftStyle(rp, (ULONG)lstyle, 0xFFU);
                    gfx_draw_text_argb(rp, cx, cy + fb, seg, sl, lcolor, 0, FALSE);
                    if (!hi_done) {
                        for (int hi = 0; hi < sl; hi++) {
                            if (to_lower_ascii(seg[hi]) == to_lower_ascii(hichar)) {
                                LONG pre_w = text_span_w(rp, seg, hi);
                                LONG ch_w = text_span_w(rp, seg + hi, 1);
                                gfx_fill_rect_argb(rp, cx + pre_w, cy + fb + 1, ch_w > 1 ? ch_w : 6, 1, lcolor);
                                hi_done = TRUE;
                                break;
                            }
                        }
                    }
                    cx += text_span_w(rp, seg, sl);
                    sl = 0;
                }
                if (i == draw_len) break;
                if ((UBYTE)draw_p[i] == 0x1B) {
                    BOOL is_img = FALSE; LONG ispec = 0;
                    i += parse_mui_esc(draw_p + i + 1, &lalign, &lstyle, &lcolor, &is_img, &ispec);
                    if (is_img) {
                        mui_draw_mui_image(rp, cx, cy, 10, fh, ispec, FALSE);
                        cx += 12;
                    }
                } else {
                    if (sl < 255) seg[sl++] = draw_p[i];
                }
            }
            SetSoftStyle(rp, old_style, 0xFFU);
            rp->ClipBounds = old_clip;
            rp->HasClip = old_hclip;
        }
        cy += fh + 2;
        if (!nl) break;
        p = nl + 1;
        align = lalign; color = def_color ? def_color : mui_pen_argb(MPEN_TEXT);
    }
}

/* ==================== Frames, Backgrounds & Vector Images ==================== */
static ULONG argb_shade(ULONG c, int delta) {
    int r = (int)((c >> 16) & 0xFFU) + delta;
    int g = (int)((c >> 8) & 0xFFU) + delta;
    int b = (int)(c & 0xFFU) + delta;
    if (r < 0) { r = 0; } if (r > 255) { r = 255; }
    if (g < 0) { g = 0; } if (g > 255) { g = 255; }
    if (b < 0) { b = 0; } if (b > 255) { b = 255; }
    return 0xFF000000U | ((ULONG)r << 16) | ((ULONG)g << 8) | (ULONG)b;
}

void mui_frame_insets(LONG frame_type, const char *title, BYTE *al, BYTE *at, BYTE *sw, BYTE *sh) {
    mui_ensure_prefs();
    LONG ph = g_mui_prefs.inner_pad_h;
    LONG pv = g_mui_prefs.inner_pad_v;
    BYTE l = 0, t = 0, r = 0, b = 0;
    switch (frame_type) {
        case MUIV_Frame_None:
            break;
        case MUIV_Frame_Button:
            l = (BYTE)(2 + ph); r = (BYTE)(2 + ph); t = (BYTE)(2 + pv); b = (BYTE)(2 + pv);
            break;
        case MUIV_Frame_ImageButton:
            l = 2; r = 2; t = 2; b = 2;
            break;
        case MUIV_Frame_Text:
            l = 4; r = 4; t = 2; b = 2;
            break;
        case MUIV_Frame_String:
            l = 4; r = 4; t = 3; b = 3;
            break;
        case MUIV_Frame_ReadList:
        case MUIV_Frame_InputList:
        case MUIV_Frame_Virtual:
        case MUIV_Frame_Page:
        case MUIV_Frame_Window:
        case MUIV_Frame_Requester:
            l = 3; r = 3; t = 3; b = 3;
            break;
        case MUIV_Frame_Group:
            l = 4; r = 4;
            t = (title && title[0]) ? 16 : 4;
            b = 4;
            break;
        default:
            l = 2; r = 2; t = 2; b = 2;
            break;
    }
    if (al) *al = l;
    if (at) *at = t;
    if (sw) *sw = (BYTE)(l + r);
    if (sh) *sh = (BYTE)(t + b);
}

void mui_draw_bg(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, LONG bg_spec, BOOL selected, BOOL active) {
    if (!rp || !rp->BitMap || w <= 0 || h <= 0) return;
    ULONG col = mui_pen_argb(MPEN_BACKGROUND);
    if (bg_spec >= 1000000L || (bg_spec & 0xFF000000U) == 0xFF000000U) {
        col = (ULONG)bg_spec;
    } else {
        switch (bg_spec) {
            case MUII_WindowBack:
            case MUII_RequesterBack:
            case MUII_GroupBack:
            case MUII_PageBack:
            case MUII_RegisterBack:
            case MUII_BACKGROUND:
                col = mui_pen_argb(MPEN_BACKGROUND);
                break;
            case MUII_ButtonBack:
            case MUII_ImageButtonBack:
            case MUII_PopupBack:
                col = selected ? mui_pen_argb(MPEN_FILL) : argb_shade(mui_pen_argb(MPEN_HALFSHINE), -4);
                break;
            case MUII_ListBack:
            case MUII_ReadListBack:
            case MUII_StringBack:
                col = argb_shade(mui_pen_argb(MPEN_BACKGROUND), g_mui_prefs.theme == MUI_THEME_CONTRAST ? 12 : 24);
                break;
            case MUII_StringActiveBack:
                col = g_mui_prefs.theme == MUI_THEME_CONTRAST ? 0xFF282828U : 0xFFFFFFFFU;
                break;
            case MUII_TextBack:
                col = argb_shade(mui_pen_argb(MPEN_BACKGROUND), g_mui_prefs.theme == MUI_THEME_CONTRAST ? 10 : 10);
                break;
            case MUII_PropBack:
            case MUII_SliderBack:
            case MUII_GaugeEmpty:
                col = argb_shade(mui_pen_argb(MPEN_HALFSHADOW), -12);
                break;
            case MUII_GaugeFull:
            case MUII_SelectedBack:
            case MUII_FILL:
            case MUII_MARKBACKGROUND:
                col = mui_pen_argb(MPEN_FILL);
                break;
            case MUII_ListSelect:
            case MUII_ListSelCur:
                col = mui_pen_argb(MPEN_MARK);
                break;
            case MUII_ListTitle:
            case MUII_GroupTitle:
            case MUII_RegisterTitle:
            case MUII_SHINE:
                col = mui_pen_argb(MPEN_HALFSHINE);
                break;
            case MUII_SHADOW:
                col = mui_pen_argb(MPEN_SHADOW);
                break;
            default:
                col = mui_pen_argb(MPEN_BACKGROUND);
                break;
        }
    }
    if (selected && bg_spec != MUII_ButtonBack && bg_spec != MUII_ImageButtonBack) {
        col = mui_pen_argb(MPEN_FILL);
    }
    if (active && bg_spec == MUII_StringBack) {
        col = (g_mui_prefs.theme == MUI_THEME_CONTRAST) ? 0xFF282828U : 0xFFFFFFFFU;
    }
    gfx_fill_rect_argb(rp, x, y, w, h, col);
    if ((bg_spec == MUII_ButtonBack || bg_spec == MUII_ImageButtonBack) && !selected && h >= 10 && g_mui_prefs.frame_style != 2) {
        gfx_fill_rect_argb(rp, x + 1, y + 1, w - 2, 1, argb_shade(col, 24));
        gfx_fill_rect_argb(rp, x + 1, y + h - 2, w - 2, 1, argb_shade(col, -20));
    }
}

void mui_draw_frame(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, LONG frame_type,
                    const char *title, BOOL recessed, BOOL active) {
    if (!rp || !rp->BitMap || frame_type == MUIV_Frame_None || w < 4 || h < 4) return;
    mui_ensure_prefs();
    ULONG shine = mui_pen_argb(MPEN_SHINE);
    ULONG hshine = mui_pen_argb(MPEN_HALFSHINE);
    ULONG hshadow = mui_pen_argb(MPEN_HALFSHADOW);
    ULONG shadow = mui_pen_argb(MPEN_SHADOW);
    ULONG fill = mui_pen_argb(MPEN_FILL);

    if (frame_type == MUIV_Frame_Group) {
        LONG top_y = (title && title[0]) ? y + 7 : y;
        LONG gh = h - (top_y - y);
        if (gh >= 4) {
            gfx_draw_bevel(rp, x, top_y, w, gh, TRUE, shine, hshadow);
            if (g_mui_prefs.frame_style == 0 && w >= 6 && gh >= 6) {
                gfx_draw_bevel(rp, x + 1, top_y + 1, w - 2, gh - 2, FALSE, shine, hshadow);
            }
        }
        if (title && title[0]) {
            LONG tw = 0, th = 0;
            mui_text_measure(rp, title, NULL, &tw, &th);
            LONG th_box = (th > 14) ? th : 14;
            LONG tx = x + 10;
            if (tx + tw + 8 > x + w) tx = x + 4;
            gfx_fill_rect_argb(rp, tx - 3, y, tw + 6, th_box, mui_pen_argb(MPEN_BACKGROUND));
            mui_text_draw(rp, tx, y, tw + 4, th_box, title, NULL, 0, 0, mui_pen_argb(MPEN_TEXT));
        }
        return;
    }

    if (active && g_mui_prefs.active_border &&
        (frame_type == MUIV_Frame_String || frame_type == MUIV_Frame_Button)) {
        gfx_draw_bevel(rp, x, y, w, h, TRUE, fill, fill);
        if (w >= 4 && h >= 4) gfx_draw_bevel(rp, x + 1, y + 1, w - 2, h - 2, recessed, shine, shadow);
        return;
    }

    if (g_mui_prefs.frame_style == 1) {
        gfx_draw_bevel(rp, x, y, w, h, recessed, shine, hshadow);
    } else if (g_mui_prefs.frame_style == 2) {
        ULONG bc = recessed ? hshadow : argb_shade(hshadow, -16);
        gfx_draw_bevel(rp, x, y, w, h, FALSE, bc, bc);
    } else {
        /* Classic MUI 3.8 double-bevel */
        gfx_draw_bevel(rp, x, y, w, h, recessed, shine, shadow);
        if (w >= 6 && h >= 6 && (frame_type == MUIV_Frame_String || frame_type == MUIV_Frame_InputList ||
                                 frame_type == MUIV_Frame_ReadList || frame_type == MUIV_Frame_Button ||
                                 frame_type == MUIV_Frame_Gauge || frame_type == MUIV_Frame_Slider)) {
            gfx_draw_bevel(rp, x + 1, y + 1, w - 2, h - 2, recessed, hshine, hshadow);
        }
    }
}

void mui_draw_mui_image(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, LONG spec, BOOL selected) {
    if (!rp || !rp->BitMap || w < 4 || h < 4) return;
    ULONG fg = mui_pen_argb(selected ? MPEN_MARKTEXT : MPEN_TEXT);
    ULONG shine = mui_pen_argb(MPEN_SHINE);
    ULONG fill = mui_pen_argb(MPEN_FILL);
    LONG cx = x + w / 2, cy = y + h / 2;
    switch (spec) {
        case MUII_CheckMark:
            if (selected) {
                gfx_draw_line_argb(rp, x + 2, cy, cx - 1, y + h - 3, fill);
                gfx_draw_line_argb(rp, x + 3, cy, cx - 1, y + h - 4, fill);
                gfx_draw_line_argb(rp, cx - 1, y + h - 3, x + w - 3, y + 3, fill);
                gfx_draw_line_argb(rp, cx - 1, y + h - 4, x + w - 4, y + 3, fill);
            }
            break;
        case MUII_RadioButton:
            gfx_fill_rect_argb(rp, cx - 5, cy - 5, 10, 10, mui_pen_argb(MPEN_BACKGROUND));
            gfx_draw_bevel(rp, cx - 5, cy - 5, 10, 10, TRUE, shine, mui_pen_argb(MPEN_SHADOW));
            if (selected) gfx_fill_rect_argb(rp, cx - 3, cy - 3, 6, 6, fill);
            break;
        case MUII_Cycle:
            gfx_draw_line_argb(rp, cx - 3, cy - 2, cx + 2, cy - 2, fg);
            gfx_draw_line_argb(rp, cx - 3, cy - 2, cx - 3, cy + 2, fg);
            gfx_draw_line_argb(rp, cx - 3, cy + 2, cx + 1, cy + 2, fg);
            gfx_draw_line_argb(rp, cx + 2, cy - 2, cx + 2, cy + 1, fg);
            gfx_draw_line_argb(rp, cx + 1, cy + 1, cx + 4, cy + 1, fg);
            gfx_draw_line_argb(rp, cx + 2, cy + 2, cx + 3, cy + 2, fg);
            break;
        case MUII_ArrowUp:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx - i, cy - 2 + i, i * 2 + 1, 1, fg);
            break;
        case MUII_ArrowDown:
        case MUII_PopUp:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx - 3 + i, cy - 1 + i, (3 - i) * 2 + 1, 1, fg);
            break;
        case MUII_ArrowLeft:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx + 2 - i, cy - i, 1, i * 2 + 1, fg);
            break;
        case MUII_ArrowRight:
            for (int i = 0; i < 4; i++) gfx_fill_rect_argb(rp, cx - 2 + i, cy - 3 + i, 1, (3 - i) * 2 + 1, fg);
            break;
        case MUII_PopFile:
        case MUII_Disk:
            gfx_fill_rect_argb(rp, cx - 4, cy - 4, 8, 9, shine);
            gfx_draw_bevel(rp, cx - 4, cy - 4, 8, 9, FALSE, mui_pen_argb(MPEN_SHADOW), mui_pen_argb(MPEN_SHADOW));
            gfx_fill_rect_argb(rp, cx - 2, cy - 1, 4, 1, fg);
            gfx_fill_rect_argb(rp, cx - 2, cy + 1, 4, 1, fg);
            break;
        case MUII_PopDrawer:
        case MUII_Drawer:
            gfx_fill_rect_argb(rp, cx - 5, cy - 4, 4, 2, 0xFFDDA838U);
            gfx_fill_rect_argb(rp, cx - 5, cy - 2, 10, 6, 0xFFEBC055U);
            gfx_draw_bevel(rp, cx - 5, cy - 2, 10, 6, FALSE, shine, mui_pen_argb(MPEN_SHADOW));
            break;
        case MUII_PopFont:
            mui_text_draw(rp, x, y, w, h, "A", "\33c\33b", 0, 0, fg);
            break;
        case MUII_Close:
            gfx_draw_line_argb(rp, x + 3, y + 3, x + w - 4, y + h - 4, fg);
            gfx_draw_line_argb(rp, x + w - 4, y + 3, x + 3, y + h - 4, fg);
            break;
        default:
            mui_draw_bg(rp, x, y, w, h, spec, selected, FALSE);
            break;
    }
}

/* ==================== Area.mui ==================== */
void mui_area_init_priv(mui_area_priv_t *ap) {
    if (!ap) return;
    wb_memset(ap, 0, sizeof(*ap));
    ap->frame = MUIV_Frame_None;
    ap->bg = MUII_BACKGROUND;
    ap->input_mode = MUIV_InputMode_None;
    ap->weight = 100;
    ap->hweight = 100;
    ap->vweight = 100;
    ap->max_w = MUI_MAXMAX;
    ap->max_h = MUI_MAXMAX;
    ap->show_me = 1;
    ap->show_sel = 1;
    ap->fill_area = 1;
    ap->frame_visible = 1;
}

static struct IClass *g_cl_area = NULL;
static struct IClass *g_cl_group = NULL;

static void area_apply_tags(APTR obj, struct TagItem *tags, BOOL is_new) {
    struct MUI_AreaData *ad = mui_ad(obj);
    mui_area_priv_t *ap = mui_ap(obj);
    if (!ap) return;
    struct TagItem *p = tags, *ti;
    BOOL changed_sel = FALSE, changed_dis = FALSE, changed_show = FALSE;
    while ((ti = NextTagItem(&p)) != NULL) {
        IPTR v = ti->ti_Data;
        switch (ti->ti_Tag) {
            case MUIA_Frame:        ap->frame = (LONG)v; break;
            case MUIA_FrameTitle:
                if (v) wb_strncpy(ap->frame_title, (const char *)(uintptr_t)v, sizeof(ap->frame_title) - 1);
                else ap->frame_title[0] = '\0';
                break;
            case MUIA_FrameVisible: ap->frame_visible = v ? 1 : 0; break;
            case MUIA_Background:
                ap->bg = (LONG)v;
                if ((v & 0xFF000000U) == 0xFF000000U) ap->bg_argb = (ULONG)v;
                break;
            case MUIA_InputMode:    ap->input_mode = (LONG)v; break;
            case MUIA_Weight:       ap->weight = (LONG)(WORD)v; ap->hweight = ap->weight; ap->vweight = ap->weight; break;
            case MUIA_HorizWeight:  ap->hweight = (LONG)(WORD)v; break;
            case MUIA_VertWeight:   ap->vweight = (LONG)(WORD)v; break;
            case MUIA_FixWidth:     ap->fix_w = (LONG)v; break;
            case MUIA_FixHeight:    ap->fix_h = (LONG)v; break;
            case MUIA_MinWidth:     ap->min_w = (LONG)v; break;
            case MUIA_MinHeight:    ap->min_h = (LONG)v; break;
            case MUIA_MaxWidth:     ap->max_w = (LONG)v; break;
            case MUIA_MaxHeight:    ap->max_h = (LONG)v; break;
            case MUIA_InnerLeft:    ap->inner_l = (LONG)v; break;
            case MUIA_InnerRight:   ap->inner_r = (LONG)v; break;
            case MUIA_InnerTop:     ap->inner_t = (LONG)v; break;
            case MUIA_InnerBottom:  ap->inner_b = (LONG)v; break;
            case MUIA_ControlChar:  ap->control_char = (BYTE)v; break;
            case MUIA_CycleChain:   ap->cycle_chain = v ? 1 : 0; break;
            case MUIA_FillArea:     ap->fill_area = v ? 1 : 0; break;
            case MUIA_ShowSelState: ap->show_sel = v ? 1 : 0; break;
            case MUIA_Draggable:    ap->draggable = v ? 1 : 0; break;
            case MUIA_Dropable:     ap->dropable = v ? 1 : 0; break;
            case MUIA_Font:         ap->font_spec = (ULONG)v; break;
            case MUIA_ContextMenu:  ap->context_menu = (APTR)(uintptr_t)v; break;
            case MUIA_ShortHelp:
                if (v) wb_strncpy(ap->short_help, (const char *)(uintptr_t)v, sizeof(ap->short_help) - 1);
                else ap->short_help[0] = '\0';
                break;
            case MUIA_Selected:
                if (ap->selected != (v ? 1 : 0)) { ap->selected = v ? 1 : 0; changed_sel = TRUE; }
                break;
            case MUIA_Disabled:
                if (ap->disabled != (v ? 1 : 0)) { ap->disabled = v ? 1 : 0; changed_dis = TRUE; }
                break;
            case MUIA_ShowMe:
                if (ap->show_me != (v ? 1 : 0)) { ap->show_me = v ? 1 : 0; changed_show = TRUE; }
                break;
            default: break;
        }
    }
    mui_frame_insets(ap->frame, ap->frame_title, &ad->mad_addleft, &ad->mad_addtop, &ad->mad_subwidth, &ad->mad_subheight);
    if (ap->inner_l) ad->mad_addleft = (BYTE)ap->inner_l;
    if (ap->inner_t) ad->mad_addtop = (BYTE)ap->inner_t;
    if (ap->inner_l || ap->inner_r) ad->mad_subwidth = (BYTE)(ap->inner_l + ap->inner_r);
    if (ap->inner_t || ap->inner_b) ad->mad_subheight = (BYTE)(ap->inner_t + ap->inner_b);

    if (!is_new) {
        if (changed_sel) mui_notify_fire(obj, MUIA_Selected, ap->selected);
        if (changed_dis) mui_notify_fire(obj, MUIA_Disabled, ap->disabled);
        if (changed_show) mui_notify_fire(obj, MUIA_ShowMe, ap->show_me);
        if ((changed_sel || changed_dis) && ad->mad_RenderInfo && ad->mad_RenderInfo->mri_WindowObject) {
            mui_win_request_redraw(ad->mad_RenderInfo->mri_WindowObject, obj);
        }
    }
}

static IPTR area_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        struct MUI_AreaData *ad = mui_ad(o);
        mui_area_priv_t *ap = (mui_area_priv_t *)wb_zalloc(sizeof(mui_area_priv_t));
        if (!ap) { boopsi_do_super(cl, o, (Msg)&(ULONG){ OM_DISPOSE }); return 0; }
        mui_area_init_priv(ap);
        ad->priv7 = (IPTR)(uintptr_t)ap;
        ad->mad_MinMax.MaxWidth = MUI_MAXMAX;
        ad->mad_MinMax.MaxHeight = MUI_MAXMAX;
        area_apply_tags(o, ((struct opSet *)msg)->ops_AttrList, TRUE);
        return (IPTR)o;
    }
    if (mid == OM_DISPOSE) {
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = (mui_area_priv_t *)(uintptr_t)ad->priv7;
        if (ap) { wb_free(ap); ad->priv7 = 0; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        area_apply_tags(obj, ((struct opSet *)msg)->ops_AttrList, FALSE);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (!ap || !og->opg_Storage) return boopsi_do_super(cl, obj, msg);
        switch (og->opg_AttrID) {
            case MUIA_LeftEdge:     *og->opg_Storage = (IPTR)ad->mad_Box.Left; return 1;
            case MUIA_TopEdge:      *og->opg_Storage = (IPTR)ad->mad_Box.Top; return 1;
            case MUIA_Width:        *og->opg_Storage = (IPTR)ad->mad_Box.Width; return 1;
            case MUIA_Height:       *og->opg_Storage = (IPTR)ad->mad_Box.Height; return 1;
            case MUIA_RightEdge:    *og->opg_Storage = (IPTR)(ad->mad_Box.Left + ad->mad_Box.Width - 1); return 1;
            case MUIA_BottomEdge:   *og->opg_Storage = (IPTR)(ad->mad_Box.Top + ad->mad_Box.Height - 1); return 1;
            case MUIA_Selected:     *og->opg_Storage = (IPTR)ap->selected; return 1;
            case MUIA_Pressed:      *og->opg_Storage = (IPTR)ap->pressed; return 1;
            case MUIA_Disabled:     *og->opg_Storage = (IPTR)ap->disabled; return 1;
            case MUIA_ShowMe:       *og->opg_Storage = (IPTR)ap->show_me; return 1;
            case MUIA_Weight:       *og->opg_Storage = (IPTR)ap->weight; return 1;
            case MUIA_HorizWeight:  *og->opg_Storage = (IPTR)ap->hweight; return 1;
            case MUIA_VertWeight:   *og->opg_Storage = (IPTR)ap->vweight; return 1;
            case MUIA_CycleChain:   *og->opg_Storage = (IPTR)ap->cycle_chain; return 1;
            case MUIA_ShortHelp:    *og->opg_Storage = (IPTR)(uintptr_t)ap->short_help; return 1;
            case MUIA_ContextMenu:  *og->opg_Storage = (IPTR)(uintptr_t)ap->context_menu; return 1;
            case MUIA_ControlChar:  *og->opg_Storage = (IPTR)(UBYTE)ap->control_char; return 1;
            case MUIA_WindowObject: *og->opg_Storage = ad->mad_RenderInfo ? (IPTR)(uintptr_t)ad->mad_RenderInfo->mri_WindowObject : 0; return 1;
            case MUIA_Window:       *og->opg_Storage = (ad->mad_RenderInfo && ad->mad_RenderInfo->mri_Window) ? (IPTR)(uintptr_t)ad->mad_RenderInfo->mri_Window : 0; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Setup) {
        struct MUIP_Setup *ms = (struct MUIP_Setup *)msg;
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        ad->mad_RenderInfo = ms->RenderInfo;
        if (ms->RenderInfo && ms->RenderInfo->mri_Screen) {
            ad->mad_Font = ms->RenderInfo->mri_Screen->sc_TextFont;
        }
        if (ap) {
            ap->is_setup = 1;
            if (ap->cycle_chain && ms->RenderInfo && ms->RenderInfo->mri_WindowObject) {
                mui_win_register_cycle(ms->RenderInfo->mri_WindowObject, obj);
            }
        }
        return 1;
    }
    if (mid == MUIM_Cleanup) {
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (ap) ap->is_setup = 0;
        ad->mad_RenderInfo = NULL;
        return 1;
    }
    if (mid == MUIM_AskMinMax) {
        struct MUIP_AskMinMax *ma = (struct MUIP_AskMinMax *)msg;
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (ma->MinMaxInfo && ap) {
            ma->MinMaxInfo->MinWidth  = (WORD)(ma->MinMaxInfo->MinWidth + ad->mad_subwidth);
            ma->MinMaxInfo->MinHeight = (WORD)(ma->MinMaxInfo->MinHeight + ad->mad_subheight);
            ma->MinMaxInfo->DefWidth  = (WORD)(ma->MinMaxInfo->DefWidth + ad->mad_subwidth);
            ma->MinMaxInfo->DefHeight = (WORD)(ma->MinMaxInfo->DefHeight + ad->mad_subheight);
            if (ap->fix_w > 0) {
                ma->MinMaxInfo->MinWidth = (WORD)ap->fix_w;
                ma->MinMaxInfo->DefWidth = (WORD)ap->fix_w;
                ma->MinMaxInfo->MaxWidth = (WORD)ap->fix_w;
            }
            if (ap->fix_h > 0) {
                ma->MinMaxInfo->MinHeight = (WORD)ap->fix_h;
                ma->MinMaxInfo->DefHeight = (WORD)ap->fix_h;
                ma->MinMaxInfo->MaxHeight = (WORD)ap->fix_h;
            }
            if (ap->min_w > ma->MinMaxInfo->MinWidth) ma->MinMaxInfo->MinWidth = (WORD)ap->min_w;
            if (ap->min_h > ma->MinMaxInfo->MinHeight) ma->MinMaxInfo->MinHeight = (WORD)ap->min_h;
            if (ap->max_w > 0 && ap->max_w < ma->MinMaxInfo->MaxWidth) ma->MinMaxInfo->MaxWidth = (WORD)ap->max_w;
            if (ap->max_h > 0 && ap->max_h < ma->MinMaxInfo->MaxHeight) ma->MinMaxInfo->MaxHeight = (WORD)ap->max_h;
        }
        return 0;
    }
    if (mid == MUIM_Show) {
        mui_area_priv_t *ap = mui_ap(obj);
        if (ap) ap->is_shown = 1;
        return 1;
    }
    if (mid == MUIM_Hide) {
        mui_area_priv_t *ap = mui_ap(obj);
        if (ap) ap->is_shown = 0;
        return 1;
    }
    if (mid == MUIM_Draw) {
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (!ap || !ad->mad_RenderInfo || !ad->mad_RenderInfo->mri_RastPort) return 0;
        if (!ap->show_me) return 0;
        struct RastPort *rp = ad->mad_RenderInfo->mri_RastPort;
        LONG x = ad->mad_Box.Left, y = ad->mad_Box.Top;
        LONG w = ad->mad_Box.Width, h = ad->mad_Box.Height;
        BOOL sel = (ap->show_sel && (ap->selected || ap->pressed)) ? TRUE : FALSE;
        if (ap->fill_area) {
            mui_draw_bg(rp, x, y, w, h, ap->bg, sel, FALSE);
        }
        if (ap->frame != MUIV_Frame_None && ap->frame_visible) {
            mui_draw_frame(rp, x, y, w, h, ap->frame, ap->frame_title,
                           sel || ap->frame == MUIV_Frame_String || ap->frame == MUIV_Frame_InputList ||
                           ap->frame == MUIV_Frame_ReadList || ap->frame == MUIV_Frame_Gauge ||
                           ap->frame == MUIV_Frame_Slider || ap->frame == MUIV_Frame_Text,
                           FALSE);
        }
        if (ap->disabled && w > 4 && h > 4) {
            ULONG dim = mui_pen_argb(MPEN_HALFSHADOW);
            for (LONG dy = y + 2; dy < y + h - 2; dy += 2) {
                for (LONG dx = x + 2 + ((dy >> 1) & 1); dx < x + w - 2; dx += 4) {
                    gfx_fill_rect_argb(rp, dx, dy, 1, 1, dim);
                }
            }
        }
        return 0;
    }
    if (mid == MUIM_DrawBackground) {
        struct MUIP_DrawBackground *db = (struct MUIP_DrawBackground *)msg;
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (ad->mad_RenderInfo && ad->mad_RenderInfo->mri_RastPort && ap) {
            mui_draw_bg(ad->mad_RenderInfo->mri_RastPort, db->left, db->top, db->width, db->height, ap->bg, FALSE, FALSE);
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        struct MUIP_HandleInput *hi = (struct MUIP_HandleInput *)msg;
        struct MUI_AreaData *ad = mui_ad(obj);
        mui_area_priv_t *ap = mui_ap(obj);
        if (!ap || !ap->show_me || ap->disabled || ap->input_mode == MUIV_InputMode_None || !hi->imsg) return 0;
        if (hi->imsg->Class == IDCMP_MOUSEBUTTONS) {
            LONG mx = hi->imsg->MouseX, my = hi->imsg->MouseY;
            BOOL inside = (mx >= ad->mad_Box.Left && mx < ad->mad_Box.Left + ad->mad_Box.Width &&
                           my >= ad->mad_Box.Top && my < ad->mad_Box.Top + ad->mad_Box.Height);
            if (hi->imsg->Code == SELECTDOWN && inside) {
                if (ap->input_mode == MUIV_InputMode_Toggle) {
                    ap->selected = ap->selected ? 0 : 1;
                    mui_notify_fire(obj, MUIA_Selected, ap->selected);
                    mui_win_request_redraw(ad->mad_RenderInfo ? ad->mad_RenderInfo->mri_WindowObject : NULL, obj);
                } else if (ap->input_mode == MUIV_InputMode_Immediate) {
                    ap->pressed = 1; ap->selected = 1;
                    mui_notify_fire(obj, MUIA_Pressed, 1);
                    mui_notify_fire(obj, MUIA_Selected, 1);
                    mui_win_request_redraw(ad->mad_RenderInfo ? ad->mad_RenderInfo->mri_WindowObject : NULL, obj);
                } else {
                    ap->pressed = 1;
                    mui_notify_fire(obj, MUIA_Pressed, 1);
                    mui_win_request_redraw(ad->mad_RenderInfo ? ad->mad_RenderInfo->mri_WindowObject : NULL, obj);
                }
                return 1;
            } else if (hi->imsg->Code == SELECTUP && ap->pressed) {
                ap->pressed = 0;
                mui_notify_fire(obj, MUIA_Pressed, 0);
                if (ap->input_mode == MUIV_InputMode_Immediate) {
                    ap->selected = 0;
                    mui_notify_fire(obj, MUIA_Selected, 0);
                } else if (ap->input_mode == MUIV_InputMode_RelVerify && inside) {
                    mui_notify_fire(obj, MUIA_Selected, 1);
                }
                mui_win_request_redraw(ad->mad_RenderInfo ? ad->mad_RenderInfo->mri_WindowObject : NULL, obj);
                return 1;
            }
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ==================== Group.mui ==================== */
typedef struct mui_group_data {
    struct MinList children;
    LONG child_count;
    LONG horiz;
    LONG cols;
    LONG rows;
    LONG page_mode;
    LONG active_page;
    LONG same_width;
    LONG same_height;
    LONG spacing_h;
    LONG spacing_v;
    struct Hook *layout_hook;
    LONG in_change;
    LONG need_relayout;
} mui_group_data_t;

static void minlist_init(struct MinList *ml) {
    ml->mlh_Head = (struct MinNode *)&ml->mlh_Tail;
    ml->mlh_Tail = NULL;
    ml->mlh_TailPred = (struct MinNode *)&ml->mlh_Head;
}

static void group_add_child(APTR grp, mui_group_data_t *gd, APTR child, BOOL head) {
    if (!child || !boopsi_is_object(child)) return;
    struct MinNode *n = &_OBJECT(child)->o_Node;
    if (n->mln_Succ && n->mln_Pred) {
        n->mln_Pred->mln_Succ = n->mln_Succ;
        n->mln_Succ->mln_Pred = n->mln_Pred;
    }
    if (head) {
        struct MinNode *old = gd->children.mlh_Head;
        n->mln_Succ = old;
        n->mln_Pred = (struct MinNode *)&gd->children.mlh_Head;
        old->mln_Pred = n;
        gd->children.mlh_Head = n;
    } else {
        struct MinNode *prev = gd->children.mlh_TailPred;
        n->mln_Succ = (struct MinNode *)&gd->children.mlh_Tail;
        n->mln_Pred = prev;
        prev->mln_Succ = n;
        gd->children.mlh_TailPred = n;
    }
    gd->child_count++;
    mui_set_parent_recursive(child, grp, mui_nd(grp)->mnd_GlobalInfo);
}

static void group_ask_minmax(APTR grp, mui_group_data_t *gd, struct MUI_MinMax *mm) {
    mui_ensure_prefs();
    LONG sh = gd->spacing_h >= 0 ? gd->spacing_h : g_mui_prefs.group_spacing_h;
    LONG sv = gd->spacing_v >= 0 ? gd->spacing_v : g_mui_prefs.group_spacing_v;

    if (gd->layout_hook) {
        struct MUI_LayoutMsg lm;
        wb_memset(&lm, 0, sizeof(lm));
        lm.lm_Type = MUILM_MINMAX;
        lm.lm_Children = &gd->children;
        lm.lm_MinMax.MaxWidth = MUI_MAXMAX;
        lm.lm_MinMax.MaxHeight = MUI_MAXMAX;
        if (CallHookPkt(gd->layout_hook, grp, &lm) == 0 && lm.lm_MinMax.MinWidth > 0) {
            *mm = lm.lm_MinMax;
            return;
        }
    }

    APTR objs[MUI_MAX_CHILDREN];
    int nvis = 0;
    APTR cstate = gd->children.mlh_Head;
    APTR child;
    while ((child = NextObject(&cstate)) != NULL && nvis < MUI_MAX_CHILDREN) {
        mui_area_priv_t *cap = mui_ap(child);
        if (cap && !cap->show_me) continue;
        struct MUI_MinMax cm = { 0, 0, MUI_MAXMAX, MUI_MAXMAX, 0, 0 };
        struct MUIP_AskMinMax ma = { MUIM_AskMinMax, &cm };
        boopsi_do_method(child, (Msg)&ma);
        mui_ad(child)->mad_MinMax = cm;
        objs[nvis++] = child;
    }

    if (nvis == 0) { mm->MinWidth = 4; mm->MinHeight = 4; mm->DefWidth = 8; mm->DefHeight = 8; return; }

    if (gd->page_mode) {
        WORD mw = 0, mh = 0, dw = 0, dh = 0;
        for (int i = 0; i < nvis; i++) {
            struct MUI_MinMax *cm = &mui_ad(objs[i])->mad_MinMax;
            if (cm->MinWidth > mw) mw = cm->MinWidth;
            if (cm->MinHeight > mh) mh = cm->MinHeight;
            if (cm->DefWidth > dw) dw = cm->DefWidth;
            if (cm->DefHeight > dh) dh = cm->DefHeight;
        }
        mm->MinWidth = mw; mm->MinHeight = mh;
        mm->DefWidth = dw ? dw : mw; mm->DefHeight = dh ? dh : mh;
        mm->MaxWidth = MUI_MAXMAX; mm->MaxHeight = MUI_MAXMAX;
        return;
    }

    if (gd->cols > 0 || gd->rows > 0) {
        int cols = gd->cols > 0 ? (int)gd->cols : ((nvis + (int)gd->rows - 1) / (int)gd->rows);
        if (cols < 1) cols = 1;
        int rows = (nvis + cols - 1) / cols;
        WORD cw[32], rh[32];
        wb_memset(cw, 0, sizeof(cw));
        wb_memset(rh, 0, sizeof(rh));
        for (int i = 0; i < nvis; i++) {
            int c = i % cols, r = i / cols;
            struct MUI_MinMax *cm = &mui_ad(objs[i])->mad_MinMax;
            if (c < 32 && cm->MinWidth > cw[c]) cw[c] = cm->MinWidth;
            if (r < 32 && cm->MinHeight > rh[r]) rh[r] = cm->MinHeight;
        }
        LONG tw = 0, th = 0;
        for (int c = 0; c < cols && c < 32; c++) tw += cw[c];
        for (int r = 0; r < rows && r < 32; r++) th += rh[r];
        tw += sh * (cols - 1);
        th += sv * (rows - 1);
        mm->MinWidth = (WORD)tw; mm->MinHeight = (WORD)th;
        mm->DefWidth = (WORD)tw; mm->DefHeight = (WORD)th;
        mm->MaxWidth = MUI_MAXMAX; mm->MaxHeight = MUI_MAXMAX;
        return;
    }

    LONG sum_w = 0, max_w = 0, sum_h = 0, max_h = 0;
    LONG dsum_w = 0, dmax_w = 0, dsum_h = 0, dmax_h = 0;
    LONG max_min_w = 0, max_min_h = 0;
    LONG sum_max_w = 0, max_max_w = 0, sum_max_h = 0, max_max_h = 0;
    BOOL unb_w = FALSE, unb_h = FALSE;
    for (int i = 0; i < nvis; i++) {
        struct MUI_MinMax *cm = &mui_ad(objs[i])->mad_MinMax;
        sum_w += cm->MinWidth; if (cm->MinWidth > max_w) max_w = cm->MinWidth;
        sum_h += cm->MinHeight; if (cm->MinHeight > max_h) max_h = cm->MinHeight;
        dsum_w += cm->DefWidth ? cm->DefWidth : cm->MinWidth;
        dsum_h += cm->DefHeight ? cm->DefHeight : cm->MinHeight;
        if (cm->DefWidth > dmax_w) dmax_w = cm->DefWidth;
        if (cm->DefHeight > dmax_h) dmax_h = cm->DefHeight;
        if (cm->MinWidth > max_min_w) max_min_w = cm->MinWidth;
        if (cm->MinHeight > max_min_h) max_min_h = cm->MinHeight;
        LONG cmw = (cm->MaxWidth > 0) ? cm->MaxWidth : MUI_MAXMAX;
        LONG cmh = (cm->MaxHeight > 0) ? cm->MaxHeight : MUI_MAXMAX;
        if (cmw >= MUI_MAXMAX) unb_w = TRUE;
        else { sum_max_w += cmw; if (cmw > max_max_w) max_max_w = cmw; }
        if (cmh >= MUI_MAXMAX) unb_h = TRUE;
        else { sum_max_h += cmh; if (cmh > max_max_h) max_max_h = cmh; }
    }
    LONG mw_out, mh_out;
    if (gd->horiz) {
        if (gd->same_width) sum_w = max_min_w * nvis;
        mm->MinWidth = (WORD)(sum_w + sh * (nvis - 1));
        mm->MinHeight = (WORD)max_h;
        mm->DefWidth = (WORD)((dsum_w > sum_w ? dsum_w : sum_w) + sh * (nvis - 1));
        mm->DefHeight = (WORD)(dmax_h > max_h ? dmax_h : max_h);
        mw_out = unb_w ? MUI_MAXMAX : (sum_max_w + sh * (nvis - 1));
        mh_out = unb_h ? MUI_MAXMAX : max_max_h;
    } else {
        if (gd->same_height) sum_h = max_min_h * nvis;
        mm->MinWidth = (WORD)max_w;
        mm->MinHeight = (WORD)(sum_h + sv * (nvis - 1));
        mm->DefWidth = (WORD)(dmax_w > max_w ? dmax_w : max_w);
        mm->DefHeight = (WORD)((dsum_h > sum_h ? dsum_h : sum_h) + sv * (nvis - 1));
        mw_out = unb_w ? MUI_MAXMAX : max_max_w;
        mh_out = unb_h ? MUI_MAXMAX : (sum_max_h + sv * (nvis - 1));
    }
    if (mw_out < mm->MinWidth) mw_out = mm->MinWidth;
    if (mw_out > MUI_MAXMAX) mw_out = MUI_MAXMAX;
    if (mh_out < mm->MinHeight) mh_out = mm->MinHeight;
    if (mh_out > MUI_MAXMAX) mh_out = MUI_MAXMAX;
    mm->MaxWidth = (WORD)mw_out;
    mm->MaxHeight = (WORD)mh_out;
}

static void group_layout_children(APTR grp, mui_group_data_t *gd) {
    mui_ensure_prefs();
    struct MUI_AreaData *ad = mui_ad(grp);
    LONG ix = ad->mad_Box.Left + ad->mad_addleft;
    LONG iy = ad->mad_Box.Top + ad->mad_addtop;
    LONG iw = ad->mad_Box.Width - ad->mad_subwidth;
    LONG ih = ad->mad_Box.Height - ad->mad_subheight;
    if (iw < 0) iw = 0;
    if (ih < 0) ih = 0;
    LONG sh = gd->spacing_h >= 0 ? gd->spacing_h : g_mui_prefs.group_spacing_h;
    LONG sv = gd->spacing_v >= 0 ? gd->spacing_v : g_mui_prefs.group_spacing_v;

    if (gd->layout_hook) {
        struct MUI_LayoutMsg lm;
        wb_memset(&lm, 0, sizeof(lm));
        lm.lm_Type = MUILM_LAYOUT;
        lm.lm_Children = &gd->children;
        lm.lm_Layout.Width = iw;
        lm.lm_Layout.Height = ih;
        if (CallHookPkt(gd->layout_hook, grp, &lm) != 0) {
            return;
        }
    }

    APTR objs[MUI_MAX_CHILDREN];
    int nvis = 0;
    int all_idx = 0;
    APTR cstate = gd->children.mlh_Head;
    APTR child;
    while ((child = NextObject(&cstate)) != NULL) {
        if (gd->page_mode) {
            if (all_idx == gd->active_page) {
                MUI_Layout(child, ix, iy, iw, ih, 0);
            } else {
                struct MUI_AreaData *cad = mui_ad(child);
                cad->mad_Box.Left = 0; cad->mad_Box.Top = 0;
                cad->mad_Box.Width = 0; cad->mad_Box.Height = 0;
            }
            all_idx++;
            continue;
        }
        mui_area_priv_t *cap = mui_ap(child);
        if (cap && !cap->show_me) {
            mui_ad(child)->mad_Box.Width = 0;
            mui_ad(child)->mad_Box.Height = 0;
            continue;
        }
        if (nvis < MUI_MAX_CHILDREN) objs[nvis++] = child;
    }
    if (gd->page_mode || nvis == 0) return;

    if (gd->cols > 0 || gd->rows > 0) {
        int cols = gd->cols > 0 ? (int)gd->cols : ((nvis + (int)gd->rows - 1) / (int)gd->rows);
        if (cols < 1) cols = 1;
        int rows = (nvis + cols - 1) / cols;
        LONG cw[32], rh[32], cfix[32];
        LONG flex_c = 0, used_w = sh * (cols - 1);
        wb_memset(cw, 0, sizeof(cw)); wb_memset(rh, 0, sizeof(rh)); wb_memset(cfix, 0, sizeof(cfix));
        for (int i = 0; i < nvis; i++) {
            int c = i % cols, r = i / cols;
            struct MUI_MinMax *cm = &mui_ad(objs[i])->mad_MinMax;
            if (c < 32 && cm->MinWidth > cw[c]) cw[c] = cm->MinWidth;
            if (r < 32 && cm->MinHeight > rh[r]) rh[r] = cm->MinHeight;
            if (c < 32 && cm->MaxWidth > cm->MinWidth) cfix[c] = 1;
        }
        for (int c = 0; c < cols && c < 32; c++) { used_w += cw[c]; if (cfix[c]) flex_c++; }
        LONG extra_w = iw - used_w;
        if (extra_w > 0 && flex_c > 0) {
            LONG add = extra_w / flex_c;
            for (int c = 0; c < cols && c < 32; c++) if (cfix[c]) cw[c] += add;
        } else if (extra_w > 0 && cols > 0) {
            LONG add = extra_w / cols;
            for (int c = 0; c < cols && c < 32; c++) cw[c] += add;
        }
        LONG ry = iy;
        for (int r = 0; r < rows && r < 32; r++) {
            LONG cx = ix;
            for (int c = 0; c < cols && c < 32; c++) {
                int idx = r * cols + c;
                if (idx < nvis) {
                    MUI_Layout(objs[idx], cx, ry, cw[c], rh[r], 0);
                }
                cx += cw[c] + sh;
            }
            ry += rh[r] + sv;
        }
        return;
    }

    /* Weighted 1D linear layout (HGroup / VGroup) */
    LONG sizes[MUI_MAX_CHILDREN];
    LONG wts[MUI_MAX_CHILDREN];
    LONG total_avail = (gd->horiz ? iw : ih) - (gd->horiz ? sh : sv) * (nvis - 1);
    if (total_avail < 0) total_avail = 0;
    LONG min_sum = 0, w_sum = 0;
    LONG max_min = 0;
    for (int i = 0; i < nvis; i++) {
        struct MUI_MinMax *cm = &mui_ad(objs[i])->mad_MinMax;
        mui_area_priv_t *cap = mui_ap(objs[i]);
        LONG mn = gd->horiz ? cm->MinWidth : cm->MinHeight;
        LONG mx = gd->horiz ? cm->MaxWidth : cm->MaxHeight;
        if (mn > max_min) max_min = mn;
        sizes[i] = mn;
        wts[i] = (mx > mn) ? (cap ? (gd->horiz ? cap->hweight : cap->vweight) : 100) : 0;
        if (wts[i] < 0) wts[i] = 0;
        min_sum += mn;
        w_sum += wts[i];
    }
    if ((gd->horiz && gd->same_width) || (!gd->horiz && gd->same_height)) {
        LONG eq = total_avail / nvis;
        if (eq < 4) eq = max_min;
        for (int i = 0; i < nvis; i++) sizes[i] = eq;
    } else if (total_avail > min_sum && w_sum > 0) {
        LONG rem = total_avail - min_sum;
        BOOL capped[MUI_MAX_CHILDREN];
        for (int i = 0; i < nvis; i++) capped[i] = (wts[i] <= 0) ? TRUE : FALSE;
        for (int pass = 0; pass < nvis && rem > 0; pass++) {
            LONG active_w = 0;
            for (int i = 0; i < nvis; i++) if (!capped[i]) active_w += wts[i];
            if (active_w <= 0) break;
            LONG pass_rem = rem;
            BOOL any_capped = FALSE;
            int last_uncapped = -1;
            for (int i = 0; i < nvis; i++) {
                if (capped[i]) continue;
                LONG add = (pass_rem * wts[i]) / active_w;
                struct MUI_MinMax *cm = &mui_ad(objs[i])->mad_MinMax;
                LONG mx = gd->horiz ? cm->MaxWidth : cm->MaxHeight;
                if (mx > 0 && mx < MUI_MAXMAX && sizes[i] + add >= mx) {
                    add = (mx > sizes[i]) ? (mx - sizes[i]) : 0;
                    capped[i] = TRUE;
                    any_capped = TRUE;
                } else {
                    last_uncapped = i;
                }
                sizes[i] += add;
                rem -= add;
            }
            if (!any_capped) {
                if (rem > 0 && last_uncapped >= 0) {
                    struct MUI_MinMax *cm = &mui_ad(objs[last_uncapped])->mad_MinMax;
                    LONG mx = gd->horiz ? cm->MaxWidth : cm->MaxHeight;
                    LONG add = rem;
                    if (mx > 0 && mx < MUI_MAXMAX && sizes[last_uncapped] + add > mx) {
                        add = (mx > sizes[last_uncapped]) ? (mx - sizes[last_uncapped]) : 0;
                    }
                    if (add > 0) { sizes[last_uncapped] += add; rem -= add; }
                }
                break;
            }
        }
    }

    LONG pos = gd->horiz ? ix : iy;
    for (int i = 0; i < nvis; i++) {
        struct MUI_MinMax *cm = &mui_ad(objs[i])->mad_MinMax;
        if (gd->horiz) {
            LONG ch = ih;
            if (cm->MaxHeight > 0 && cm->MaxHeight < MUI_MAXMAX && ch > cm->MaxHeight) ch = cm->MaxHeight;
            if (ch < cm->MinHeight && cm->MinHeight <= ih) ch = cm->MinHeight;
            LONG cy = iy + (ih - ch) / 2;
            MUI_Layout(objs[i], pos, cy, sizes[i], ch, 0);
            pos += sizes[i] + sh;
        } else {
            LONG cw = iw;
            if (cm->MaxWidth > 0 && cm->MaxWidth < MUI_MAXMAX && cw > cm->MaxWidth) cw = cm->MaxWidth;
            if (cw < cm->MinWidth && cm->MinWidth <= iw) cw = cm->MinWidth;
            LONG cx = ix + (iw - cw) / 2;
            MUI_Layout(objs[i], cx, pos, cw, sizes[i], 0);
            pos += sizes[i] + sv;
        }
    }
}

static IPTR group_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        mui_group_data_t *gd = (mui_group_data_t *)INST_DATA(cl, o);
        minlist_init(&gd->children);
        gd->spacing_h = -1;
        gd->spacing_v = -1;
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case MUIA_Group_Child:
                    group_add_child(o, gd, (APTR)(uintptr_t)ti->ti_Data, FALSE);
                    break;
                case MUIA_Group_Horiz:        gd->horiz = ti->ti_Data ? 1 : 0; break;
                case MUIA_Group_Columns:      gd->cols = (LONG)ti->ti_Data; break;
                case MUIA_Group_Rows:         gd->rows = (LONG)ti->ti_Data; break;
                case MUIA_Group_PageMode:     gd->page_mode = ti->ti_Data ? 1 : 0; break;
                case MUIA_Group_ActivePage:   gd->active_page = (LONG)ti->ti_Data; break;
                case MUIA_Group_SameWidth:    gd->same_width = ti->ti_Data ? 1 : 0; break;
                case MUIA_Group_SameHeight:   gd->same_height = ti->ti_Data ? 1 : 0; break;
                case MUIA_Group_SameSize:     gd->same_width = gd->same_height = ti->ti_Data ? 1 : 0; break;
                case MUIA_Group_Spacing:      gd->spacing_h = gd->spacing_v = (LONG)ti->ti_Data; break;
                case MUIA_Group_HorizSpacing: gd->spacing_h = (LONG)ti->ti_Data; break;
                case MUIA_Group_VertSpacing:  gd->spacing_v = (LONG)ti->ti_Data; break;
                case MUIA_Group_LayoutHook:   gd->layout_hook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
                default: break;
            }
        }
        return (IPTR)o;
    }
    mui_group_data_t *gd = (mui_group_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        while (gd->children.mlh_Head && gd->children.mlh_Head->mln_Succ) {
            APTR child = BASEOBJECT(gd->children.mlh_Head);
            DisposeObject(child);
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        BOOL page_chg = FALSE;
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case MUIA_Group_Horiz:        gd->horiz = ti->ti_Data ? 1 : 0; break;
                case MUIA_Group_Columns:      gd->cols = (LONG)ti->ti_Data; break;
                case MUIA_Group_Rows:         gd->rows = (LONG)ti->ti_Data; break;
                case MUIA_Group_Spacing:      gd->spacing_h = gd->spacing_v = (LONG)ti->ti_Data; break;
                case MUIA_Group_HorizSpacing: gd->spacing_h = (LONG)ti->ti_Data; break;
                case MUIA_Group_VertSpacing:  gd->spacing_v = (LONG)ti->ti_Data; break;
                case MUIA_Group_ActivePage: {
                    LONG np = (LONG)ti->ti_Data;
                    if (np == MUIV_Group_ActivePage_First) np = 0;
                    else if (np == MUIV_Group_ActivePage_Last) np = gd->child_count > 0 ? gd->child_count - 1 : 0;
                    else if (np == MUIV_Group_ActivePage_Next) np = (gd->active_page + 1) % (gd->child_count ? gd->child_count : 1);
                    else if (np == MUIV_Group_ActivePage_Prev) np = (gd->active_page > 0 ? gd->active_page - 1 : (gd->child_count > 0 ? gd->child_count - 1 : 0));
                    if (np < 0) np = 0;
                    if (gd->child_count > 0 && np >= gd->child_count) np = gd->child_count - 1;
                    if (np != gd->active_page) { gd->active_page = np; page_chg = TRUE; }
                    break;
                }
                case MUIA_Group_Forward: {
                    APTR cs = gd->children.mlh_Head, ch;
                    while ((ch = NextObject(&cs)) != NULL) boopsi_do_method(ch, msg);
                    break;
                }
                default: break;
            }
        }
        IPTR r = boopsi_do_super(cl, obj, msg);
        if (page_chg) {
            mui_notify_fire(obj, MUIA_Group_ActivePage, (IPTR)gd->active_page);
            group_layout_children(obj, gd);
            if (mui_ad(obj)->mad_RenderInfo && mui_ad(obj)->mad_RenderInfo->mri_WindowObject) {
                mui_win_request_redraw(mui_ad(obj)->mad_RenderInfo->mri_WindowObject, obj);
            }
        }
        return r;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage) {
            if (og->opg_AttrID == MUIA_Group_ActivePage) { *og->opg_Storage = (IPTR)gd->active_page; return 1; }
            if (og->opg_AttrID == MUIA_Group_ChildCount) { *og->opg_Storage = (IPTR)gd->child_count; return 1; }
            if (og->opg_AttrID == MUIA_Group_ChildList)  { *og->opg_Storage = (IPTR)(uintptr_t)&gd->children; return 1; }
            if (og->opg_AttrID == MUIA_Group_Horiz)      { *og->opg_Storage = (IPTR)gd->horiz; return 1; }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_ADDMEMBER || mid == MUIM_Group_AddTail) {
        APTR ch = ((struct MUIP_Family_Obj *)msg)->obj;
        group_add_child(obj, gd, ch, FALSE);
        gd->need_relayout = 1;
        return 1;
    }
    if (mid == MUIM_Group_AddHead) {
        APTR ch = ((struct MUIP_Family_Obj *)msg)->obj;
        group_add_child(obj, gd, ch, TRUE);
        gd->need_relayout = 1;
        return 1;
    }
    if (mid == OM_REMMEMBER || mid == MUIM_Group_Remove) {
        APTR ch = ((struct MUIP_Family_Obj *)msg)->obj;
        if (ch && boopsi_is_object(ch)) {
            struct MinNode *n = &_OBJECT(ch)->o_Node;
            if (n->mln_Succ && n->mln_Pred) {
                n->mln_Pred->mln_Succ = n->mln_Succ;
                n->mln_Succ->mln_Pred = n->mln_Pred;
                n->mln_Succ = NULL; n->mln_Pred = NULL;
                if (gd->child_count > 0) gd->child_count--;
            }
            mui_nd(ch)->priv3 = 0;
            gd->need_relayout = 1;
        }
        return 1;
    }
    if (mid == MUIM_Group_InitChange) {
        gd->in_change++;
        return 1;
    }
    if (mid == MUIM_Group_ExitChange || mid == MUIM_Group_ExitChange2) {
        if (gd->in_change > 0) gd->in_change--;
        if (gd->in_change == 0 && gd->need_relayout) {
            gd->need_relayout = 0;
            if (mui_ad(obj)->mad_RenderInfo) {
                struct MUIP_Setup ms = { MUIM_Setup, mui_ad(obj)->mad_RenderInfo };
                boopsi_do_method(obj, (Msg)&ms);
            }
            struct MUI_MinMax mm = { 0, 0, MUI_MAXMAX, MUI_MAXMAX, 0, 0 };
            struct MUIP_AskMinMax ma = { MUIM_AskMinMax, &mm };
            boopsi_do_method(obj, (Msg)&ma);
            group_layout_children(obj, gd);
            if (mui_ad(obj)->mad_RenderInfo && mui_ad(obj)->mad_RenderInfo->mri_WindowObject) {
                mui_win_request_redraw(mui_ad(obj)->mad_RenderInfo->mri_WindowObject, obj);
            }
        }
        return 1;
    }
    if (mid == MUIM_Setup) {
        boopsi_do_super(cl, obj, msg);
        APTR cs = gd->children.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) boopsi_do_method(ch, msg);
        return 1;
    }
    if (mid == MUIM_Cleanup) {
        APTR cs = gd->children.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) boopsi_do_method(ch, msg);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Show) {
        boopsi_do_super(cl, obj, msg);
        APTR cs = gd->children.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) boopsi_do_method(ch, msg);
        return 1;
    }
    if (mid == MUIM_Hide) {
        APTR cs = gd->children.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) boopsi_do_method(ch, msg);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        struct MUIP_AskMinMax *ma = (struct MUIP_AskMinMax *)msg;
        group_ask_minmax(obj, gd, ma->MinMaxInfo);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Layout) {
        struct MUIP_Layout *ml = (struct MUIP_Layout *)msg;
        struct MUI_AreaData *ad = mui_ad(obj);
        ad->mad_Box.Left = (WORD)ml->left;
        ad->mad_Box.Top = (WORD)ml->top;
        ad->mad_Box.Width = (WORD)ml->width;
        ad->mad_Box.Height = (WORD)ml->height;
        group_layout_children(obj, gd);
        return 1;
    }
    if (mid == MUIM_Draw) {
        boopsi_do_super(cl, obj, msg);
        mui_area_priv_t *ap = mui_ap(obj);
        if (!ap || !ap->show_me) return 0;
        APTR cs = gd->children.mlh_Head, ch;
        int idx = 0;
        while ((ch = NextObject(&cs)) != NULL) {
            if (!gd->page_mode || idx == gd->active_page) {
                mui_area_priv_t *cap = mui_ap(ch);
                if (!cap || cap->show_me) boopsi_do_method(ch, msg);
            }
            idx++;
        }
        return 0;
    }
    if (mid == MUIM_HandleInput) {
        APTR cs = gd->children.mlh_Head, ch;
        int idx = 0;
        while ((ch = NextObject(&cs)) != NULL) {
            if (!gd->page_mode || idx == gd->active_page) {
                mui_area_priv_t *cap = mui_ap(ch);
                if (!cap || (cap->show_me && !cap->disabled)) {
                    if (boopsi_do_method(ch, msg)) return 1;
                }
            }
            idx++;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_FindUData) {
        ULONG ud = ((struct MUIP_FindUData *)msg)->udata;
        if (mui_nd(obj)->mnd_UserData == ud) return (IPTR)obj;
        APTR cs = gd->children.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) {
            IPTR r = boopsi_do_method(ch, msg);
            if (r) return r;
        }
        return 0;
    }
    if (mid == MUIM_Export || mid == MUIM_Import) {
        boopsi_do_super(cl, obj, msg);
        APTR cs = gd->children.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) boopsi_do_method(ch, msg);
        return 1;
    }
    if (mid == MUIM_FindObject) {
        APTR fm = ((struct MUIP_FindObject *)msg)->findme;
        if (obj == fm) return (IPTR)obj;
        APTR cs = gd->children.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) {
            IPTR r = boopsi_do_method(ch, msg);
            if (r) return r;
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

void mui_register_layout_classes(void) {
    if (g_cl_area) return;
    g_cl_area = MakeClass(MUIC_Area, MUIC_Notify, NULL, sizeof(struct MUI_AreaData), 0);
    if (g_cl_area) {
        boopsi_set_dispatcher(g_cl_area, area_dispatch);
        mui_register_class(g_cl_area);
    }
    g_cl_group = MakeClass(MUIC_Group, MUIC_Area, NULL, sizeof(mui_group_data_t), 0);
    if (g_cl_group) {
        boopsi_set_dispatcher(g_cl_group, group_dispatch);
        mui_register_class(g_cl_group);
    }
}
