#include "fw.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Dynamic Byte Buffer ==================== */
typedef struct ExBuf {
    uint8_t *data;
    size_t   len;
    size_t   cap;
} ExBuf;

static int eb_reserve(ExBuf *b, size_t add)
{
    size_t ncap;
    uint8_t *nd;
    if (b->len + add <= b->cap) return 1;
    ncap = b->cap ? b->cap : 4096;
    while (ncap < b->len + add) ncap *= 2;
    nd = (uint8_t *)realloc(b->data, ncap);
    if (!nd) return 0;
    b->data = nd;
    b->cap = ncap;
    return 1;
}

static void eb_bytes(ExBuf *b, const void *src, size_t n)
{
    if (n == 0 || !eb_reserve(b, n)) return;
    memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void eb_u8(ExBuf *b, uint8_t v)
{
    eb_bytes(b, &v, 1);
}

static void eb_str(ExBuf *b, const char *s)
{
    if (s && *s) eb_bytes(b, s, strlen(s));
}

static void eb_printf(ExBuf *b, const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n < sizeof(tmp)) {
        eb_bytes(b, tmp, (size_t)n);
    } else {
        char *big = (char *)malloc((size_t)n + 1);
        if (!big) return;
        va_start(ap, fmt);
        vsnprintf(big, (size_t)n + 1, fmt, ap);
        va_end(ap);
        eb_bytes(b, big, (size_t)n);
        free(big);
    }
}

static void eb_free(ExBuf *b)
{
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static int write_buf_to_file(const char *path, const ExBuf *b, char *err, size_t errcap)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        return 0;
    }
    if (b->len > 0 && fwrite(b->data, 1, b->len, fp) != b->len) {
        if (err && errcap) snprintf(err, errcap, "Write error on %s", path);
        fclose(fp);
        return 0;
    }
    fclose(fp);
    return 1;
}

static int ends_with_ext_ci(const char *path, const char *ext)
{
    size_t pl, el;
    if (!path || !ext) return 0;
    pl = strlen(path);
    el = strlen(ext);
    if (pl < el) return 0;
    return fw_strcasecmp(path + pl - el, ext) == 0;
}

/* ==================== PDF 1.4 Writer ==================== */
/* Base-14 Type 1 font table (objects 4..15) */
static const char *const k_pdf_base14[12] = {
    "Times-Roman", "Times-Bold", "Times-Italic", "Times-BoldItalic",
    "Helvetica",   "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique",
    "Courier",     "Courier-Bold", "Courier-Oblique", "Courier-BoldOblique"
};

static int pdf_font_index(int font_id, uint8_t flags)
{
    const char *nm = fw_fonts_name(font_id);
    FwFontInfo fi;
    int fam = 0; /* Times */
    int style = 0;
    if (fw_fonts_get_info(font_id, &fi) && fi.is_fixed) {
        fam = 8; /* Courier */
    } else if (nm && (strstr(nm, "Sans") || strstr(nm, "sans") || strstr(nm, "Helvetica") ||
                      strstr(nm, "Loma") || strstr(nm, "Xen") || strstr(nm, "xen"))) {
        fam = 4; /* Helvetica */
    } else if (nm && (strstr(nm, "Mono") || strstr(nm, "Courier") || strstr(nm, "Topaz") ||
                      strstr(nm, "Pearl") || strstr(nm, "pearl"))) {
        fam = 8; /* Courier */
    }
    if (flags & FW_STYLE_BOLD)   style |= 1;
    if (flags & FW_STYLE_ITALIC) style |= 2;
    return fam + style;
}

static void pdf_append_escaped(ExBuf *b, const char *s, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '(' || c == ')' || c == '\\') {
            eb_u8(b, '\\');
            eb_u8(b, c);
        } else if (c >= 32 && c <= 126) {
            eb_u8(b, c);
        } else if (c == '\t') {
            eb_u8(b, ' ');
        } else {
            eb_printf(b, "\\%03o", (unsigned)c);
        }
    }
}

static void pdf_set_rgb(ExBuf *b, uint32_t argb, int stroke)
{
    double r = ((argb >> 16) & 0xFFU) / 255.0;
    double g = ((argb >> 8)  & 0xFFU) / 255.0;
    double bl = (argb        & 0xFFU) / 255.0;
    eb_printf(b, "%.3f %.3f %.3f %s\n", r, g, bl, stroke ? "RG" : "rg");
}

static void pdf_push_obj(ExBuf *pdf, size_t **offs, int *cnt, int *cap, const char *body, size_t body_len)
{
    int id;
    if (*cnt >= *cap) {
        int ncap = *cap ? *cap * 2 : 64;
        size_t *no = (size_t *)realloc(*offs, (size_t)ncap * sizeof(size_t));
        if (!no) return;
        *offs = no;
        *cap = ncap;
    }
    id = ++(*cnt);
    (*offs)[id - 1] = pdf->len;
    eb_printf(pdf, "%d 0 obj\n", id);
    eb_bytes(pdf, body, body_len);
    eb_str(pdf, "\nendobj\n");
}

static void pdf_emit_text_line(ExBuf *cs, const FwDocument *doc, const FwLayoutLine *ln,
                               int pg, int32_t ph_dp)
{
    const FwParagraph *par = &doc->secs[ln->sec_idx].paras[ln->para_idx];
    int page_num = pg + doc->setup.first_page_num;
    int32_t line_tw = fw_measure_text_dp(doc, par, ln->start_col, ln->end_col, page_num);
    int32_t cur_x_dp = ln->x_dp;
    int32_t base_y_dp = ln->y_dp + ln->ascent_dp;
    int k = ln->start_col;
    char prev_ch = 0;

    if (par->fmt.table_flags & FW_TBL_ROW) {
        int ncols = par->fmt.tab_count > 0 ? (int)par->fmt.tab_count : 1;
        int col_i, cstart = 0;
        double ry = (ph_dp - ln->y_dp - ln->height_dp) / 10.0;
        double rh = ln->height_dp / 10.0;
        double rx0 = ln->x_dp / 10.0;
        double rw = ((par->fmt.tab_count > 0) ? par->fmt.tabs[ncols - 1].pos_dp : ln->width_dp) / 10.0;
        eb_str(cs, "q\n");
        if (par->fmt.table_flags & FW_TBL_HEADER) eb_str(cs, "0.863 0.902 0.949 rg\n");
        else if (par->fmt.table_flags & FW_TBL_ALT) eb_str(cs, "0.957 0.969 0.984 rg\n");
        else eb_str(cs, "1 1 1 rg\n");
        eb_printf(cs, "%.2f %.2f %.2f %.2f re f\n", rx0, ry, rw, rh);
        eb_printf(cs, "0.55 0.62 0.70 RG 0.5 w %.2f %.2f %.2f %.2f re S\n", rx0, ry, rw, rh);
        for (col_i = 0; col_i < ncols; col_i++) {
            int cend = cstart;
            int32_t cx0_dp = (col_i == 0) ? 0 : par->fmt.tabs[col_i - 1].pos_dp;
            int32_t cx1_dp = (col_i < par->fmt.tab_count) ? par->fmt.tabs[col_i].pos_dp : ln->width_dp;
            int32_t tw_dp, tx_dp;
            const FwTextAttr *a;
            while (cend < par->len && par->text[cend] != '\t') cend++;
            a = (cstart < par->len) ? &doc->attrs.items[par->attr_ids[cstart]] : &doc->attrs.items[0];
            if (col_i > 0) {
                eb_printf(cs, "0.72 0.77 0.82 RG 0.4 w %.2f %.2f m %.2f %.2f l S\n",
                          (ln->x_dp + cx0_dp) / 10.0, ry, (ln->x_dp + cx0_dp) / 10.0, ry + rh);
            }
            if (cend > cstart) {
                int fidx = pdf_font_index((int)a->font_id, a->style_flags);
                int pt = (a->size_pt >= 6 && a->size_pt <= 96) ? (int)a->size_pt : 9;
                tw_dp = fw_measure_text_dp(doc, par, cstart, cend, page_num);
                if (col_i < par->fmt.tab_count && par->fmt.tabs[col_i].align == FW_TAB_RIGHT)
                    tx_dp = ln->x_dp + cx1_dp - tw_dp - 40;
                else
                    tx_dp = ln->x_dp + cx0_dp + 40;
                if (tx_dp < ln->x_dp + cx0_dp + 20) tx_dp = ln->x_dp + cx0_dp + 20;
                eb_str(cs, "BT\n");
                pdf_set_rgb(cs, fw_color_argb(a->color_idx), 0);
                eb_printf(cs, "/F%d %d Tf 1 0 0 1 %.2f %.2f Tm (", fidx, pt, tx_dp / 10.0, (ph_dp - base_y_dp) / 10.0);
                pdf_append_escaped(cs, par->text + cstart, cend - cstart);
                eb_str(cs, ") Tj\nET\n");
            }
            cstart = (cend < par->len) ? cend + 1 : par->len;
        }
        eb_str(cs, "Q\n");
        return;
    }

    if (par->fmt.align == FW_ALIGN_CENTER && ln->width_dp > line_tw) cur_x_dp += (ln->width_dp - line_tw) / 2;
    else if (par->fmt.align == FW_ALIGN_RIGHT && ln->width_dp > line_tw) cur_x_dp += ln->width_dp - line_tw;

    while (k < ln->end_col) {
        const FwTextAttr *a = &doc->attrs.items[par->attr_ids[k]];
        int32_t start_x_dp = cur_x_dp;
        int sz_pt = (a->size_pt >= 6 && a->size_pt <= 96) ? (int)a->size_pt : 12;
        int eff_pt = sz_pt;
        int32_t dy_dp = 0;
        int wp = (a->width_pct >= 50 && a->width_pct <= 200) ? (int)a->width_pct : 100;
        int fidx = pdf_font_index((int)a->font_id, a->style_flags);
        uint32_t col = fw_color_argb(a->color_idx);
        char run[1024];
        int rlen = 0;

        if (a->position == FW_POS_SUPER) { eff_pt = (sz_pt * 7) / 10; dy_dp = -(sz_pt * 35) / 10; }
        else if (a->position == FW_POS_SUB) { eff_pt = (sz_pt * 7) / 10; dy_dp = (sz_pt * 18) / 10; }
        if (eff_pt < 4) eff_pt = 4;

        if (par->text[k] == '\t') {
            int32_t rel = cur_x_dp - ln->x_dp;
            int32_t nxt = fw_layout_next_tab_dp(doc, par, ln->end_col, k, rel);
            cur_x_dp = ln->x_dp + nxt;
            prev_ch = 0;
            k++;
            continue;
        }

        if (par->text[k] == ' ' && ln->space_count > 0 && ln->extra_space_dp > 0) {
            cur_x_dp += fw_measure_char_dp(a, ' ') + (ln->extra_space_dp / ln->space_count);
            prev_ch = ' ';
            k++;
            continue;
        }

        /* Collect contiguous run sharing attribute ID */
        {
            uint8_t aid0 = par->attr_ids[k];
            while (k < ln->end_col && par->attr_ids[k] == aid0 && par->text[k] != '\t') {
                if (par->text[k] == ' ' && ln->space_count > 0 && ln->extra_space_dp > 0) break;
                if (par->text[k] == FW_FIELD_START) {
                    char exp[96];
                    int j = k + 1;
                    const char *ep;
                    while (j < ln->end_col && par->text[j] != FW_FIELD_END) j++;
                    if (j < ln->end_col) j++;
                    fw_doc_expand_text(doc, page_num, par->text + k, j - k, exp, sizeof(exp));
                    for (ep = exp; *ep && rlen < (int)sizeof(run) - 1; ep++) {
                        char ch = *ep;
                        if ((a->case_mode == FW_CASE_ALLCAPS || a->case_mode == FW_CASE_SMALLCAPS) && islower((unsigned char)ch)) {
                            ch = (char)toupper((unsigned char)ch);
                        }
                        if (prev_ch) cur_x_dp += fw_fonts_kern_dp(a, prev_ch, ch);
                        cur_x_dp += fw_measure_char_dp(a, ch);
                        run[rlen++] = ch;
                        prev_ch = ch;
                    }
                    k = j;
                } else {
                    char ch = par->text[k];
                    if ((a->case_mode == FW_CASE_ALLCAPS || a->case_mode == FW_CASE_SMALLCAPS) && islower((unsigned char)ch)) {
                        ch = (char)toupper((unsigned char)ch);
                    }
                    if (prev_ch && k > ln->start_col && par->attr_ids[k] == par->attr_ids[k - 1]) {
                        cur_x_dp += fw_fonts_kern_dp(a, prev_ch, ch);
                    }
                    cur_x_dp += fw_measure_char_dp(a, par->text[k]);
                    if (rlen < (int)sizeof(run) - 1) run[rlen++] = ch;
                    prev_ch = par->text[k];
                    k++;
                }
            }
        }

        if (rlen > 0) {
            double tx = start_x_dp / 10.0;
            double ty = (ph_dp - (base_y_dp + dy_dp)) / 10.0;
            double run_w = (cur_x_dp - start_x_dp) / 10.0;
            eb_str(cs, "BT\n");
            pdf_set_rgb(cs, col, 0);
            eb_printf(cs, "/F%d %d Tf\n", fidx, eff_pt);
            if (wp != 100) eb_printf(cs, "%d Tz\n", wp);
            eb_printf(cs, "1 0 0 1 %.2f %.2f Tm (", tx, ty);
            pdf_append_escaped(cs, run, rlen);
            eb_str(cs, ") Tj\nET\n");
            if (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER | FW_STYLE_STRIKE)) {
                double lw = sz_pt >= 18 ? 1.0 : 0.6;
                pdf_set_rgb(cs, col, 1);
                eb_printf(cs, "%.2f w\n", lw);
                if (a->style_flags & FW_STYLE_UNDERLINE) {
                    eb_printf(cs, "%.2f %.2f m %.2f %.2f l S\n", tx, ty - 1.4, tx + run_w, ty - 1.4);
                }
                if (a->style_flags & FW_STYLE_DBLUNDER) {
                    eb_printf(cs, "%.2f %.2f m %.2f %.2f l S\n", tx, ty - 1.2, tx + run_w, ty - 1.2);
                    eb_printf(cs, "%.2f %.2f m %.2f %.2f l S\n", tx, ty - 3.0, tx + run_w, ty - 3.0);
                }
                if (a->style_flags & FW_STYLE_STRIKE) {
                    double sy = ty + (eff_pt * 0.28);
                    eb_printf(cs, "%.2f %.2f m %.2f %.2f l S\n", tx, sy, tx + run_w, sy);
                }
            }
        }
    }
}

int fw_export_pdf(const FwDocument *doc, const FwLayout *lay, const char *path, char *err, size_t errcap)
{
    const FwPageSetup *s = &doc->setup;
    int32_t pw_dp = s->landscape ? s->page_h : s->page_w;
    int32_t ph_dp = s->landscape ? s->page_w : s->page_h;
    int pages = (lay && lay->page_count > 0) ? lay->page_count : 1;
    ExBuf pdf;
    size_t *offs = NULL;
    int obj_cnt = 0, obj_cap = 0;
    int *img_obj_ids = NULL;
    int *page_obj_ids = NULL;
    int i, pg, ok = 0;
    size_t xref_off;
    char tmp[1024];

    if (!doc || !path) return 0;
    memset(&pdf, 0, sizeof(pdf));
    img_obj_ids = (int *)calloc((size_t)(doc->gfx_count > 0 ? doc->gfx_count : 1), sizeof(int));
    page_obj_ids = (int *)calloc((size_t)pages, sizeof(int));
    if (!img_obj_ids || !page_obj_ids) {
        free(img_obj_ids); free(page_obj_ids);
        if (err && errcap) snprintf(err, errcap, "Out of memory");
        return 0;
    }

    eb_str(&pdf, "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");

    /* Object 1: Catalog, Object 2: Pages (placeholder, patched via pre-reserved offsets) */
    offs = (size_t *)calloc(64, sizeof(size_t));
    obj_cap = 64;
    obj_cnt = 2; /* reserve 1=Catalog, 2=Pages */

    /* Object 3: Info */
    {
        ExBuf info;
        memset(&info, 0, sizeof(info));
        eb_str(&info, "<< /Title (");
        pdf_append_escaped(&info, doc->filename, (int)strlen(doc->filename));
        eb_str(&info, ") /Creator (AiWriter " FW_VERSION " Amiga 68060) /Producer (AiWriter Native PDF 1.4) >>");
        pdf_push_obj(&pdf, &offs, &obj_cnt, &obj_cap, (const char *)info.data, info.len);
        eb_free(&info);
    }

    /* Objects 4..15: Base-14 Type 1 fonts */
    for (i = 0; i < 12; i++) {
        int n = snprintf(tmp, sizeof(tmp), "<< /Type /Font /Subtype /Type1 /BaseFont /%s /Encoding /WinAnsiEncoding >>", k_pdf_base14[i]);
        pdf_push_obj(&pdf, &offs, &obj_cnt, &obj_cap, tmp, (size_t)n);
    }

    /* Image XObjects for embedded ILBM graphics */
    for (i = 0; i < doc->gfx_count; i++) {
        const FwGraphic *g = &doc->gfx[i];
        if (g->type == FW_GFX_ILBM && g->argb && g->img_w > 0 && g->img_h > 0) {
            int sx0 = g->crop_l > 0 ? g->crop_l : 0;
            int sy0 = g->crop_t > 0 ? g->crop_t : 0;
            int sw = g->img_w - sx0 - (g->crop_r > 0 ? g->crop_r : 0);
            int sh = g->img_h - sy0 - (g->crop_b > 0 ? g->crop_b : 0);
            ExBuf img;
            size_t raw_len;
            int y, x;
            if (sw < 1) { sx0 = 0; sw = g->img_w; }
            if (sh < 1) { sy0 = 0; sh = g->img_h; }
            raw_len = (size_t)sw * (size_t)sh * 3U;
            memset(&img, 0, sizeof(img));
            eb_printf(&img, "<< /Type /XObject /Subtype /Image /Width %d /Height %d "
                            "/ColorSpace /DeviceRGB /BitsPerComponent 8 /Length %lu >>\nstream\n",
                      sw, sh, (unsigned long)raw_len);
            if (eb_reserve(&img, raw_len + 16)) {
                for (y = 0; y < sh; y++) {
                    const uint32_t *row = g->argb + (size_t)(sy0 + y) * (size_t)g->img_w;
                    for (x = 0; x < sw; x++) {
                        uint32_t px = row[sx0 + x];
                        img.data[img.len++] = (uint8_t)((px >> 16) & 0xFFU);
                        img.data[img.len++] = (uint8_t)((px >> 8)  & 0xFFU);
                        img.data[img.len++] = (uint8_t)(px         & 0xFFU);
                    }
                }
            }
            eb_str(&img, "\nendstream");
            pdf_push_obj(&pdf, &offs, &obj_cnt, &obj_cap, (const char *)img.data, img.len);
            img_obj_ids[i] = obj_cnt;
            eb_free(&img);
        }
    }

    /* Emit page content streams & Page objects */
    for (pg = 0; pg < pages; pg++) {
        ExBuf cs, cobj, pdict, xobj_res;
        int cs_id, has_xobj = 0;
        memset(&cs, 0, sizeof(cs));
        memset(&cobj, 0, sizeof(cobj));
        memset(&pdict, 0, sizeof(pdict));
        memset(&xobj_res, 0, sizeof(xobj_res));

        /* White page background */
        eb_printf(&cs, "q\n1 1 1 rg 0 0 %.2f %.2f re f\nQ\n", pw_dp / 10.0, ph_dp / 10.0);

        /* Graphics */
        for (i = 0; i < doc->gfx_count; i++) {
            const FwGraphic *g = &doc->gfx[i];
            double gx, gy, gw, gh;
            if (g->page_idx >= 0 && g->page_idx != pg) continue;
            if (g->page_idx == -1 && (pg % 2 == 0)) continue;
            if (g->page_idx == -2 && (pg % 2 == 1)) continue;
            gx = g->x / 10.0;
            gw = g->w / 10.0;
            gh = g->h / 10.0;
            gy = (ph_dp - g->y - g->h) / 10.0;

            if (g->type == FW_GFX_ILBM && img_obj_ids[i] > 0) {
                eb_printf(&cs, "q\n%.2f 0 0 %.2f %.2f %.2f cm\n/Im%d Do\nQ\n", gw, gh, gx, gy, i);
                eb_printf(&xobj_res, "/Im%d %d 0 R ", i, img_obj_ids[i]);
                has_xobj = 1;
            } else {
                double lw = (double)(g->line_width ? g->line_width : 1);
                eb_str(&cs, "q\n");
                eb_printf(&cs, "%.2f w\n", lw);
                pdf_set_rgb(&cs, fw_color_argb(g->stroke_color), 1);
                pdf_set_rgb(&cs, fw_color_argb(g->fill_color), 0);
                if (g->type == FW_GFX_LINE || g->type == FW_GFX_ORTHOLINE) {
                    double x0 = g->x / 10.0;
                    double y0 = (ph_dp - g->y) / 10.0;
                    double x1 = (g->x + g->w) / 10.0;
                    double y1 = (ph_dp - g->y - g->h) / 10.0;
                    eb_printf(&cs, "%.2f %.2f m %.2f %.2f l S\n", x0, y0, x1, y1);
                    if (g->arrow_end) {
                        eb_printf(&cs, "%.2f %.2f m %.2f %.2f l %.2f %.2f l S\n",
                                  x1 - 7.0, y1 + 4.0, x1, y1, x1 - 7.0, y1 - 4.0);
                    }
                } else if (g->type == FW_GFX_BOX || g->type == FW_GFX_ROUND_BOX) {
                    eb_printf(&cs, "%.2f %.2f %.2f %.2f re %s\n", gx, gy, gw, gh, g->filled ? "B" : "S");
                } else if (g->type == FW_GFX_OVAL) {
                    double cx = gx + gw * 0.5, cy = gy + gh * 0.5;
                    double rx = gw * 0.5, ry = gh * 0.5;
                    double kx = rx * 0.55228475, ky = ry * 0.55228475;
                    eb_printf(&cs,
                        "%.2f %.2f m "
                        "%.2f %.2f %.2f %.2f %.2f %.2f c "
                        "%.2f %.2f %.2f %.2f %.2f %.2f c "
                        "%.2f %.2f %.2f %.2f %.2f %.2f c "
                        "%.2f %.2f %.2f %.2f %.2f %.2f c %s\n",
                        cx + rx, cy,
                        cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry,
                        cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy,
                        cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry,
                        cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy,
                        g->filled ? "B" : "S");
                }
                eb_str(&cs, "Q\n");
            }
        }

        /* Text lines */
        if (lay) {
            for (i = 0; i < lay->line_count; i++) {
                const FwLayoutLine *ln = &lay->lines[i];
                if (ln->sec_idx == FW_SEC_BODY && ln->page_idx != pg) continue;
                if (ln->sec_idx == FW_SEC_LMASTER && (pg % 2 == 0)) continue;
                if (ln->sec_idx == FW_SEC_RMASTER && (pg % 2 == 1)) continue;
                if (ln->sec_idx >= FW_SEC_COUNT) continue;
                pdf_emit_text_line(&cs, doc, ln, pg, ph_dp);
            }
        }

        eb_printf(&cobj, "<< /Length %lu >>\nstream\n", (unsigned long)cs.len);
        eb_bytes(&cobj, cs.data, cs.len);
        eb_str(&cobj, "endstream");
        pdf_push_obj(&pdf, &offs, &obj_cnt, &obj_cap, (const char *)cobj.data, cobj.len);
        cs_id = obj_cnt;

        eb_printf(&pdict, "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.2f %.2f] /Contents %d 0 R "
                          "/Resources << /Font << ",
                  pw_dp / 10.0, ph_dp / 10.0, cs_id);
        for (i = 0; i < 12; i++) eb_printf(&pdict, "/F%d %d 0 R ", i, 4 + i);
        eb_str(&pdict, ">> ");
        if (has_xobj) {
            eb_str(&pdict, "/XObject << ");
            eb_bytes(&pdict, xobj_res.data, xobj_res.len);
            eb_str(&pdict, ">> ");
        }
        eb_str(&pdict, ">> >>");
        pdf_push_obj(&pdf, &offs, &obj_cnt, &obj_cap, (const char *)pdict.data, pdict.len);
        page_obj_ids[pg] = obj_cnt;

        eb_free(&cs); eb_free(&cobj); eb_free(&pdict); eb_free(&xobj_res);
    }

    /* Now write reserved Object 1 (Catalog) and Object 2 (Pages) at end with patched offsets */
    offs[0] = pdf.len;
    eb_str(&pdf, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");

    offs[1] = pdf.len;
    eb_printf(&pdf, "2 0 obj\n<< /Type /Pages /Count %d /Kids [ ", pages);
    for (pg = 0; pg < pages; pg++) eb_printf(&pdf, "%d 0 R ", page_obj_ids[pg]);
    eb_str(&pdf, "] >>\nendobj\n");

    /* Cross-reference table */
    xref_off = pdf.len;
    eb_printf(&pdf, "xref\n0 %d\n0000000000 65535 f \n", obj_cnt + 1);
    for (i = 0; i < obj_cnt; i++) {
        eb_printf(&pdf, "%010lu 00000 n \n", (unsigned long)offs[i]);
    }
    eb_printf(&pdf, "trailer\n<< /Size %d /Root 1 0 R /Info 3 0 R >>\nstartxref\n%lu\n%%%%EOF\n",
              obj_cnt + 1, (unsigned long)xref_off);

    ok = write_buf_to_file(path, &pdf, err, errcap);
    eb_free(&pdf);
    free(offs);
    free(img_obj_ids);
    free(page_obj_ids);
    return ok;
}

/* ==================== Word .docx (OOXML) Writer ==================== */
static void xml_append_escaped(ExBuf *b, const char *s, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '&') eb_str(b, "&amp;");
        else if (c == '<') eb_str(b, "&lt;");
        else if (c == '>') eb_str(b, "&gt;");
        else if (c == '"') eb_str(b, "&quot;");
        else if (c == '\'') eb_str(b, "&apos;");
        else if (c >= 32 && c <= 126) eb_u8(b, c);
        else if (c >= 160) {
            /* Encode Latin-1 as UTF-8 */
            eb_u8(b, (uint8_t)(0xC0U | (c >> 6)));
            eb_u8(b, (uint8_t)(0x80U | (c & 0x3FU)));
        }
    }
}

static void docx_emit_rpr(ExBuf *b, const FwTextAttr *a)
{
    const char *fn = fw_fonts_name((int)a->font_id);
    int sz_half = ((a->size_pt >= 6 && a->size_pt <= 96) ? (int)a->size_pt : 12) * 2;
    uint32_t col = fw_color_argb(a->color_idx);
    eb_str(b, "<w:rPr><w:rFonts w:ascii=\"");
    xml_append_escaped(b, fn, (int)strlen(fn));
    eb_str(b, "\" w:hAnsi=\"");
    xml_append_escaped(b, fn, (int)strlen(fn));
    eb_str(b, "\" w:cs=\"");
    xml_append_escaped(b, fn, (int)strlen(fn));
    eb_printf(b, "\"/><w:sz w:val=\"%d\"/><w:szCs w:val=\"%d\"/>", sz_half, sz_half);
    if (a->style_flags & FW_STYLE_BOLD)   eb_str(b, "<w:b/>");
    if (a->style_flags & FW_STYLE_ITALIC) eb_str(b, "<w:i/>");
    if (a->style_flags & FW_STYLE_DBLUNDER) eb_str(b, "<w:u w:val=\"double\"/>");
    else if (a->style_flags & FW_STYLE_UNDERLINE) eb_str(b, "<w:u w:val=\"single\"/>");
    if (a->style_flags & FW_STYLE_STRIKE) eb_str(b, "<w:strike/>");
    if (a->position == FW_POS_SUPER) eb_str(b, "<w:vertAlign w:val=\"superscript\"/>");
    else if (a->position == FW_POS_SUB) eb_str(b, "<w:vertAlign w:val=\"subscript\"/>");
    if (a->case_mode == FW_CASE_ALLCAPS) eb_str(b, "<w:caps/>");
    else if (a->case_mode == FW_CASE_SMALLCAPS) eb_str(b, "<w:smallCaps/>");
    if (a->width_pct && a->width_pct != 100) eb_printf(b, "<w:w w:val=\"%d\"/>", (int)a->width_pct);
    if (a->color_idx != FW_COL_BLACK) {
        eb_printf(b, "<w:color w:val=\"%02X%02X%02X\"/>",
                  (unsigned)((col >> 16) & 0xFFU),
                  (unsigned)((col >> 8)  & 0xFFU),
                  (unsigned)(col         & 0xFFU));
    }
    eb_str(b, "</w:rPr>");
}

static void docx_emit_para(ExBuf *b, const FwDocument *doc, const FwParagraph *par, int allow_page_field)
{
    int i = 0;
    const char *jc = "left";
    int32_t line_tw = 240;
    const char *line_rule = "auto";
    if (par->fmt.align == FW_ALIGN_CENTER) jc = "center";
    else if (par->fmt.align == FW_ALIGN_RIGHT) jc = "right";
    else if (par->fmt.align == FW_ALIGN_FULL) jc = "both";

    if (par->fmt.spacing == FW_SPACE_15) line_tw = 360;
    else if (par->fmt.spacing == FW_SPACE_DOUBLE) line_tw = 480;
    else if (par->fmt.spacing == FW_SPACE_VAR) {
        int lpt = (par->len > 0) ? (int)doc->attrs.items[par->attr_ids[0]].leading_pt : 0;
        line_tw = (lpt > 0 ? lpt : 14) * 20;
        line_rule = "exact";
    }

    eb_str(b, "<w:p><w:pPr>");
    eb_printf(b, "<w:jc w:val=\"%s\"/>", jc);
    eb_printf(b, "<w:spacing w:line=\"%d\" w:lineRule=\"%s\" w:after=\"0\"/>", (int)line_tw, line_rule);
    if (par->fmt.left_margin != 0 || par->fmt.first_indent != 0) {
        eb_printf(b, "<w:ind w:left=\"%d\"", (int)(par->fmt.left_margin * 2));
        if (par->fmt.first_indent > 0) eb_printf(b, " w:firstLine=\"%d\"", (int)(par->fmt.first_indent * 2));
        else if (par->fmt.first_indent < 0) eb_printf(b, " w:hanging=\"%d\"", (int)(-par->fmt.first_indent * 2));
        eb_str(b, "/>");
    }
    if (par->fmt.page_break_before) eb_str(b, "<w:pageBreakBefore/>");
    if (par->fmt.tab_count > 0) {
        int t;
        eb_str(b, "<w:tabs>");
        for (t = 0; t < par->fmt.tab_count && t < FW_MAX_TABS; t++) {
            const char *tv = par->fmt.tabs[t].align == FW_TAB_RIGHT ? "right" :
                             (par->fmt.tabs[t].align == FW_TAB_CENTER ? "center" :
                             (par->fmt.tabs[t].align == FW_TAB_DECIMAL ? "decimal" : "left"));
            eb_printf(b, "<w:tab w:val=\"%s\" w:pos=\"%d\"/>", tv, (int)(par->fmt.tabs[t].pos_dp * 2));
        }
        eb_str(b, "</w:tabs>");
    }
    eb_str(b, "</w:pPr>");

    while (i < par->len) {
        const FwTextAttr *a = &doc->attrs.items[par->attr_ids[i]];
        uint8_t aid0 = par->attr_ids[i];
        if (par->text[i] == '\t') {
            eb_str(b, "<w:r>");
            docx_emit_rpr(b, a);
            eb_str(b, "<w:tab/></w:r>");
            i++;
            continue;
        }
        if (par->text[i] == FW_FIELD_START) {
            char spec[64];
            int sl = 0, j = i + 1;
            while (j < par->len && par->text[j] != FW_FIELD_END && sl < 63) spec[sl++] = par->text[j++];
            spec[sl] = '\0';
            if (j < par->len) j++;
            if (allow_page_field && fw_strcasecmp(spec, "PAGE") == 0) {
                eb_str(b, "<w:r>");
                docx_emit_rpr(b, a);
                eb_str(b, "<w:fldChar w:fldCharType=\"begin\"/></w:r><w:r>");
                docx_emit_rpr(b, a);
                eb_str(b, "<w:instrText xml:space=\"preserve\"> PAGE </w:instrText></w:r><w:r>");
                docx_emit_rpr(b, a);
                eb_str(b, "<w:fldChar w:fldCharType=\"end\"/></w:r>");
            } else {
                char exp[96];
                fw_doc_expand_text(doc, 1, par->text + i, j - i, exp, sizeof(exp));
                eb_str(b, "<w:r>");
                docx_emit_rpr(b, a);
                eb_str(b, "<w:t xml:space=\"preserve\">");
                xml_append_escaped(b, exp, (int)strlen(exp));
                eb_str(b, "</w:t></w:r>");
            }
            i = j;
            continue;
        }
        eb_str(b, "<w:r>");
        docx_emit_rpr(b, a);
        eb_str(b, "<w:t xml:space=\"preserve\">");
        while (i < par->len && par->attr_ids[i] == aid0 && par->text[i] != '\t' && par->text[i] != FW_FIELD_START) {
            xml_append_escaped(b, &par->text[i], 1);
            i++;
        }
        eb_str(b, "</w:t></w:r>");
    }
    eb_str(b, "</w:p>");
}

int fw_export_docx(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    static const char *const k_content_types =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
        "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
        "<Override PartName=\"/word/header1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.header+xml\"/>"
        "<Override PartName=\"/word/footer1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footer+xml\"/>"
        "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
        "<Override PartName=\"/docProps/app.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>"
        "</Types>";

    static const char *const k_root_rels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
        "<Relationship Id=\"rId3\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties\" Target=\"docProps/app.xml\"/>"
        "</Relationships>";

    static const char *const k_doc_rels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/header\" Target=\"header1.xml\"/>"
        "<Relationship Id=\"rId3\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/footer\" Target=\"footer1.xml\"/>"
        "</Relationships>";

    static const char *const k_app_xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">"
        "<Application>AiWriter " FW_VERSION " (Amiga 68060)</Application>"
        "</Properties>";

    static const char *const k_styles_xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
        "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\">"
        "<w:name w:val=\"Normal\"/><w:qFormat/>"
        "<w:rPr><w:rFonts w:ascii=\"Liberation Serif\" w:hAnsi=\"Liberation Serif\"/><w:sz w:val=\"24\"/></w:rPr>"
        "</w:style></w:styles>";

    FwZipWriter zw;
    ExBuf core, hdr, ftr, body;
    const FwPageSetup *s = &doc->setup;
    int32_t pw_dp = s->landscape ? s->page_h : s->page_w;
    int32_t ph_dp = s->landscape ? s->page_w : s->page_h;
    int p;

    if (!doc || !path) return 0;
    fw_zipw_init(&zw);
    memset(&core, 0, sizeof(core));
    memset(&hdr, 0, sizeof(hdr));
    memset(&ftr, 0, sizeof(ftr));
    memset(&body, 0, sizeof(body));

    eb_str(&core, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
                  "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
                  "xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>");
    xml_append_escaped(&core, doc->filename, (int)strlen(doc->filename));
    eb_str(&core, "</dc:title><dc:creator>AiWriter " FW_VERSION "</dc:creator></cp:coreProperties>");

    eb_str(&hdr, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
                 "<w:hdr xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">");
    for (p = 0; p < doc->secs[FW_SEC_HEADER].count; p++) {
        docx_emit_para(&hdr, doc, &doc->secs[FW_SEC_HEADER].paras[p], 1);
    }
    eb_str(&hdr, "</w:hdr>");

    eb_str(&ftr, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
                 "<w:ftr xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">");
    for (p = 0; p < doc->secs[FW_SEC_FOOTER].count; p++) {
        docx_emit_para(&ftr, doc, &doc->secs[FW_SEC_FOOTER].paras[p], 1);
    }
    eb_str(&ftr, "</w:ftr>");

    eb_str(&body, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
                  "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
                  "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><w:body>");
    p = 0;
    while (p < doc->secs[FW_SEC_BODY].count) {
        const FwParagraph *par = &doc->secs[FW_SEC_BODY].paras[p];
        if (par->fmt.table_flags & FW_TBL_ROW) {
            int ncols = par->fmt.tab_count > 0 ? (int)par->fmt.tab_count : 1;
            int ci;
            eb_str(&body, "<w:tbl><w:tblPr><w:tblBorders>"
                          "<w:top w:val=\"single\" w:sz=\"4\" w:color=\"8898AA\"/>"
                          "<w:left w:val=\"single\" w:sz=\"4\" w:color=\"8898AA\"/>"
                          "<w:bottom w:val=\"single\" w:sz=\"4\" w:color=\"8898AA\"/>"
                          "<w:right w:val=\"single\" w:sz=\"4\" w:color=\"8898AA\"/>"
                          "<w:insideH w:val=\"single\" w:sz=\"4\" w:color=\"B8C4D0\"/>"
                          "<w:insideV w:val=\"single\" w:sz=\"4\" w:color=\"B8C4D0\"/>"
                          "</w:tblBorders></w:tblPr><w:tblGrid>");
            for (ci = 0; ci < ncols; ci++) {
                int32_t x0 = (ci == 0) ? 0 : par->fmt.tabs[ci - 1].pos_dp;
                int32_t x1 = (ci < par->fmt.tab_count) ? par->fmt.tabs[ci].pos_dp : (x0 + 720);
                eb_printf(&body, "<w:gridCol w:w=\"%d\"/>", (int)((x1 - x0) * 2));
            }
            eb_str(&body, "</w:tblGrid>");
            while (p < doc->secs[FW_SEC_BODY].count &&
                   (doc->secs[FW_SEC_BODY].paras[p].fmt.table_flags & FW_TBL_ROW)) {
                const FwParagraph *rp = &doc->secs[FW_SEC_BODY].paras[p];
                int cstart = 0, col_i = 0;
                int is_hdr = (rp->fmt.table_flags & FW_TBL_HEADER) != 0;
                int is_alt = (rp->fmt.table_flags & FW_TBL_ALT) != 0;
                eb_str(&body, "<w:tr>");
                while (cstart <= rp->len) {
                    int cend = cstart;
                    int32_t x0 = (col_i == 0) ? 0 : (col_i - 1 < rp->fmt.tab_count ? rp->fmt.tabs[col_i - 1].pos_dp : 0);
                    int32_t x1 = (col_i < rp->fmt.tab_count) ? rp->fmt.tabs[col_i].pos_dp : (x0 + 720);
                    int is_r = (col_i < rp->fmt.tab_count && rp->fmt.tabs[col_i].align == FW_TAB_RIGHT);
                    while (cend < rp->len && rp->text[cend] != '\t') cend++;
                    eb_printf(&body, "<w:tc><w:tcPr><w:tcW w:w=\"%d\" w:type=\"dxa\"/>", (int)((x1 - x0) * 2));
                    if (is_hdr) eb_str(&body, "<w:shd w:val=\"clear\" w:fill=\"DCE6F2\"/>");
                    else if (is_alt) eb_str(&body, "<w:shd w:val=\"clear\" w:fill=\"F4F7FB\"/>");
                    eb_printf(&body, "</w:tcPr><w:p><w:pPr><w:jc w:val=\"%s\"/></w:pPr>", is_r ? "right" : "left");
                    if (cend > cstart) {
                        eb_str(&body, "<w:r>");
                        docx_emit_rpr(&body, &doc->attrs.items[rp->attr_ids[cstart]]);
                        eb_str(&body, "<w:t xml:space=\"preserve\">");
                        xml_append_escaped(&body, rp->text + cstart, cend - cstart);
                        eb_str(&body, "</w:t></w:r>");
                    }
                    eb_str(&body, "</w:p></w:tc>");
                    if (cend >= rp->len) break;
                    cstart = cend + 1;
                    col_i++;
                }
                eb_str(&body, "</w:tr>");
                p++;
            }
            eb_str(&body, "</w:tbl>");
        } else {
            docx_emit_para(&body, doc, par, 0);
            p++;
        }
    }
    eb_printf(&body, "<w:sectPr>"
                     "<w:headerReference w:type=\"default\" r:id=\"rId2\"/>"
                     "<w:footerReference w:type=\"default\" r:id=\"rId3\"/>"
                     "<w:pgSz w:w=\"%d\" w:h=\"%d\"%s/>"
                     "<w:pgMar w:top=\"%d\" w:right=\"%d\" w:bottom=\"%d\" w:left=\"%d\" w:header=\"%d\" w:footer=\"%d\" w:gutter=\"0\"/>",
              (int)(pw_dp * 2), (int)(ph_dp * 2),
              s->landscape ? " w:orient=\"landscape\"" : "",
              (int)(s->margin_top * 2), (int)(s->margin_right * 2),
              (int)(s->margin_bottom * 2), (int)(s->margin_left * 2),
              (int)(s->header_h * 2), (int)(s->footer_h * 2));
    if (s->columns > 1) {
        eb_printf(&body, "<w:cols w:num=\"%d\" w:space=\"%d\"/>", (int)s->columns, (int)(s->col_gap * 2));
    }
    eb_str(&body, "</w:sectPr></w:body></w:document>");

    fw_zipw_add(&zw, "[Content_Types].xml",          k_content_types, strlen(k_content_types));
    fw_zipw_add(&zw, "_rels/.rels",                  k_root_rels,     strlen(k_root_rels));
    fw_zipw_add(&zw, "docProps/core.xml",            core.data,       core.len);
    fw_zipw_add(&zw, "docProps/app.xml",             k_app_xml,       strlen(k_app_xml));
    fw_zipw_add(&zw, "word/_rels/document.xml.rels", k_doc_rels,      strlen(k_doc_rels));
    fw_zipw_add(&zw, "word/styles.xml",              k_styles_xml,    strlen(k_styles_xml));
    fw_zipw_add(&zw, "word/header1.xml",             hdr.data,        hdr.len);
    fw_zipw_add(&zw, "word/footer1.xml",             ftr.data,        ftr.len);
    fw_zipw_add(&zw, "word/document.xml",            body.data,       body.len);

    eb_free(&core); eb_free(&hdr); eb_free(&ftr); eb_free(&body);
    return fw_zipw_finish(&zw, path, err, errcap);
}

/* ==================== Enhanced Rich Text Format (.rtf) Writer ==================== */
static void rtf_emit_escaped(FILE *fp, const char *s, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\\' || c == '{' || c == '}') { fputc('\\', fp); fputc((char)c, fp); }
        else if (c >= 32 && c <= 126) fputc((char)c, fp);
        else fprintf(fp, "\\'%02x", (unsigned)c);
    }
}

static void rtf_emit_para(FILE *fp, const FwDocument *doc, const FwParagraph *par, int is_hdr_ftr)
{
    int i = 0, t;
    const char *al = "\\ql";
    if (par->fmt.align == FW_ALIGN_CENTER) al = "\\qc";
    else if (par->fmt.align == FW_ALIGN_RIGHT) al = "\\qr";
    else if (par->fmt.align == FW_ALIGN_FULL) al = "\\qj";

    fprintf(fp, "\\pard%s", al);
    if (par->fmt.left_margin != 0) fprintf(fp, "\\li%d", (int)(par->fmt.left_margin * 2));
    if (par->fmt.first_indent != 0) fprintf(fp, "\\fi%d", (int)(par->fmt.first_indent * 2));
    if (par->fmt.spacing == FW_SPACE_15) fputs("\\sl360\\slmult1", fp);
    else if (par->fmt.spacing == FW_SPACE_DOUBLE) fputs("\\sl480\\slmult1", fp);
    else if (par->fmt.spacing == FW_SPACE_VAR) {
        int lpt = (par->len > 0) ? (int)doc->attrs.items[par->attr_ids[0]].leading_pt : 0;
        fprintf(fp, "\\sl-%d\\slmult0", (lpt > 0 ? lpt : 14) * 20);
    }
    if (!is_hdr_ftr && par->fmt.page_break_before) fputs("\\pagebb", fp);
    for (t = 0; t < par->fmt.tab_count && t < FW_MAX_TABS; t++) {
        if (par->fmt.tabs[t].align == FW_TAB_RIGHT) fputs("\\tqr", fp);
        else if (par->fmt.tabs[t].align == FW_TAB_CENTER) fputs("\\tqc", fp);
        else if (par->fmt.tabs[t].align == FW_TAB_DECIMAL) fputs("\\tqdec", fp);
        fprintf(fp, "\\tx%d", (int)(par->fmt.tabs[t].pos_dp * 2));
    }
    fputc(' ', fp);

    while (i < par->len) {
        const FwTextAttr *a = &doc->attrs.items[par->attr_ids[i]];
        uint8_t aid0 = par->attr_ids[i];
        int j = i;
        fprintf(fp, "{\\f%d\\fs%d\\cf%d", (int)a->font_id, (int)a->size_pt * 2, (int)(a->color_idx + 1));
        if (a->style_flags & FW_STYLE_BOLD) fputs("\\b", fp);
        if (a->style_flags & FW_STYLE_ITALIC) fputs("\\i", fp);
        if (a->style_flags & FW_STYLE_DBLUNDER) fputs("\\uldb", fp);
        else if (a->style_flags & FW_STYLE_UNDERLINE) fputs("\\ul", fp);
        if (a->style_flags & FW_STYLE_STRIKE) fputs("\\strike", fp);
        if (a->position == FW_POS_SUPER) fputs("\\super", fp);
        else if (a->position == FW_POS_SUB) fputs("\\sub", fp);
        if (a->case_mode == FW_CASE_ALLCAPS) fputs("\\caps", fp);
        else if (a->case_mode == FW_CASE_SMALLCAPS) fputs("\\scaps", fp);
        if (a->width_pct && a->width_pct != 100) fprintf(fp, "\\charscalex%d", (int)a->width_pct);
        fputc(' ', fp);
        while (j < par->len && par->attr_ids[j] == aid0) {
            char c = par->text[j];
            if (c == '\t') fputs("\\tab ", fp);
            else if (c == FW_FIELD_START) {
                char spec[64], exp[96];
                int sl = 0, k = j + 1;
                while (k < par->len && par->text[k] != FW_FIELD_END && sl < 63) spec[sl++] = par->text[k++];
                spec[sl] = '\0';
                if (k < par->len) k++;
                if (is_hdr_ftr && fw_strcasecmp(spec, "PAGE") == 0) {
                    fputs("\\chpgn ", fp);
                } else {
                    fw_doc_expand_text(doc, 1, par->text + j, k - j, exp, sizeof(exp));
                    rtf_emit_escaped(fp, exp, (int)strlen(exp));
                }
                j = k - 1;
            } else {
                rtf_emit_escaped(fp, &c, 1);
            }
            j++;
        }
        fputs("}", fp);
        i = j;
    }
    fputs("\\par\n", fp);
}

int fw_export_rtf(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp = fopen(path, "w");
    const FwPageSetup *s = &doc->setup;
    int32_t pw_dp = s->landscape ? s->page_h : s->page_w;
    int32_t ph_dp = s->landscape ? s->page_w : s->page_h;
    int fi, fcnt, ci, p;

    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        return 0;
    }

    fcnt = fw_fonts_count();
    fprintf(fp, "{\\rtf1\\ansi\\deff0{\\fonttbl");
    for (fi = 0; fi < fcnt; fi++) {
        FwFontInfo info;
        const char *fam = "\\froman";
        const char *nm = fw_fonts_name(fi);
        if (fw_fonts_get_info(fi, &info) && info.is_fixed) fam = "\\fmodern";
        else if (strstr(nm, "Sans") || strstr(nm, "sans") || strstr(nm, "Helv") || strstr(nm, "Loma")) fam = "\\fswiss";
        else if (strstr(nm, "Mono") || strstr(nm, "Courier") || strstr(nm, "Topaz")) fam = "\\fmodern";
        fprintf(fp, "{\\f%d%s %s;}", fi, fam, nm);
    }
    fprintf(fp, "}\n{\\colortbl ;");
    for (ci = 0; ci < FW_COL_COUNT; ci++) {
        uint32_t c = fw_color_argb(ci);
        fprintf(fp, "\\red%u\\green%u\\blue%u;",
                (unsigned)((c >> 16) & 0xFFU),
                (unsigned)((c >> 8)  & 0xFFU),
                (unsigned)(c         & 0xFFU));
    }
    fprintf(fp, "}\n");

    fprintf(fp, "\\paperw%d\\paperh%d\\margl%d\\margr%d\\margt%d\\margb%d",
            (int)(pw_dp * 2), (int)(ph_dp * 2),
            (int)(s->margin_left * 2), (int)(s->margin_right * 2),
            (int)(s->margin_top * 2), (int)(s->margin_bottom * 2));
    if (s->landscape) fputs("\\landscape", fp);
    if (s->columns > 1) fprintf(fp, "\\cols%d\\colsx%d", (int)s->columns, (int)(s->col_gap * 2));
    fputc('\n', fp);

    if (doc->secs[FW_SEC_HEADER].count > 0 && doc->secs[FW_SEC_HEADER].paras[0].len > 0) {
        fputs("{\\header ", fp);
        for (p = 0; p < doc->secs[FW_SEC_HEADER].count; p++) {
            rtf_emit_para(fp, doc, &doc->secs[FW_SEC_HEADER].paras[p], 1);
        }
        fputs("}\n", fp);
    }
    if (doc->secs[FW_SEC_FOOTER].count > 0 && doc->secs[FW_SEC_FOOTER].paras[0].len > 0) {
        fputs("{\\footer ", fp);
        for (p = 0; p < doc->secs[FW_SEC_FOOTER].count; p++) {
            rtf_emit_para(fp, doc, &doc->secs[FW_SEC_FOOTER].paras[p], 1);
        }
        fputs("}\n", fp);
    }

    for (p = 0; p < doc->secs[FW_SEC_BODY].count; p++) {
        const FwParagraph *par = &doc->secs[FW_SEC_BODY].paras[p];
        if (par->fmt.table_flags & FW_TBL_ROW) {
            int ncols = par->fmt.tab_count > 0 ? (int)par->fmt.tab_count : 1;
            int ci2, cstart = 0;
            fputs("\\trowd\\trgaph60", fp);
            for (ci2 = 0; ci2 < ncols; ci2++) {
                int32_t x1 = (ci2 < par->fmt.tab_count) ? par->fmt.tabs[ci2].pos_dp : ((ci2 + 1) * 1440);
                fprintf(fp, "\\cellx%d", (int)(x1 * 2));
            }
            fputs("\\pard\\intbl ", fp);
            while (cstart <= par->len) {
                int cend = cstart;
                while (cend < par->len && par->text[cend] != '\t') cend++;
                if (cend > cstart) {
                    const FwTextAttr *a = &doc->attrs.items[par->attr_ids[cstart]];
                    fprintf(fp, "{\\f%d\\fs%d\\cf%d%s ",
                            (int)a->font_id, (int)a->size_pt * 2, (int)(a->color_idx + 1),
                            (a->style_flags & FW_STYLE_BOLD) ? "\\b" : "");
                    rtf_emit_escaped(fp, par->text + cstart, cend - cstart);
                    fputs("}", fp);
                }
                fputs("\\cell ", fp);
                if (cend >= par->len) break;
                cstart = cend + 1;
            }
            fputs("\\row\n", fp);
        } else {
            rtf_emit_para(fp, doc, par, 0);
        }
    }
    fputs("}\n", fp);
    fclose(fp);
    return 1;
}

/* ==================== Unified Extension-Aware Saver ==================== */
int fw_save_document_auto(FwDocument *doc, const FwLayout *lay, const char *path,
                          const FwPrefs *prefs, char *err, size_t errcap)
{
    int ok;
    if (!doc || !path || !path[0]) return 0;
    if (ends_with_ext_ci(path, ".docx")) {
        ok = fw_export_docx(doc, path, err, errcap);
        if (ok) { fw_strlcpy(doc->filename, path, sizeof(doc->filename)); doc->modified = 0; }
        return ok;
    }
    if (ends_with_ext_ci(path, ".odt")) {
        ok = fw_export_odt(doc, path, err, errcap);
        if (ok) { fw_strlcpy(doc->filename, path, sizeof(doc->filename)); doc->modified = 0; }
        return ok;
    }
    if (ends_with_ext_ci(path, ".rtf")) {
        ok = fw_export_rtf(doc, path, err, errcap);
        if (ok) { fw_strlcpy(doc->filename, path, sizeof(doc->filename)); doc->modified = 0; }
        return ok;
    }
    if (ends_with_ext_ci(path, ".html") || ends_with_ext_ci(path, ".htm")) {
        ok = fw_export_html(doc, path, err, errcap);
        if (ok) { fw_strlcpy(doc->filename, path, sizeof(doc->filename)); doc->modified = 0; }
        return ok;
    }
    if (ends_with_ext_ci(path, ".md") || ends_with_ext_ci(path, ".markdown")) {
        ok = fw_export_markdown(doc, path, err, errcap);
        if (ok) { fw_strlcpy(doc->filename, path, sizeof(doc->filename)); doc->modified = 0; }
        return ok;
    }
    if (ends_with_ext_ci(path, ".guide")) {
        ok = fw_export_amigaguide(doc, path, err, errcap);
        if (ok) { fw_strlcpy(doc->filename, path, sizeof(doc->filename)); doc->modified = 0; }
        return ok;
    }
    if (ends_with_ext_ci(path, ".csv")) {
        return fw_export_csv(doc, path, err, errcap);
    }
    if (ends_with_ext_ci(path, ".ps")) {
        return fw_export_ps(doc, lay, path, err, errcap);
    }
    if (ends_with_ext_ci(path, ".pdf")) {
        return fw_export_pdf(doc, lay, path, err, errcap);
    }
    if (ends_with_ext_ci(path, ".ftxt")) {
        return fw_export_ftxt(doc, path, err, errcap);
    }
    if (ends_with_ext_ci(path, ".txt")) {
        return fw_export_ascii(doc, path, prefs ? prefs->ascii_wrap_cols : 72, err, errcap);
    }
    return fw_save_swrt(doc, path, prefs, err, errcap);
}
