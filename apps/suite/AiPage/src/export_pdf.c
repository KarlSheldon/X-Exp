#include "ap.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Spec-compliant PDF 1.4 writer for AiPage 2.0:
 *   - AP_PDF_WHOLE_DOC: exports all pages (including Odd/Even template overlays)
 *   - AP_PDF_CUR_PAGE:  exports the active sheet / page
 *   - AP_PDF_SELECTION: exports the currently selected box cropped to its bounding box
 * Supports vector frames, fills, borders, rules, ovals (Bezier), Base-14 Type 1 fonts
 * (Times/Helvetica/Courier regular/bold/italic/bold-italic) with word-wrap & alignment,
 * and 24-bit RGB Image XObjects for embedded graphic boxes.
 */

typedef struct PdfStr {
    char  *data;
    size_t len;
    size_t cap;
} PdfStr;

static void pstr_free(PdfStr *s) { free(s->data); s->data = NULL; s->len = s->cap = 0; }

static int pstr_reserve(PdfStr *s, size_t extra)
{
    if (s->len + extra + 1 <= s->cap) return 1;
    size_t ncap = s->cap ? s->cap * 2 : 4096;
    while (ncap < s->len + extra + 1) ncap *= 2;
    char *nd = (char *)realloc(s->data, ncap);
    if (!nd) return 0;
    s->data = nd;
    s->cap = ncap;
    return 1;
}

static int pstr_append(PdfStr *s, const void *buf, size_t n)
{
    if (!pstr_reserve(s, n)) return 0;
    memcpy(s->data + s->len, buf, n);
    s->len += n;
    s->data[s->len] = '\0';
    return 1;
}

static int pstr_printf(PdfStr *s, const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n <= 0) return 1;
    if ((size_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
    return pstr_append(s, tmp, (size_t)n);
}

static void pdf_rgb(uint8_t col, double *r, double *g, double *b)
{
    uint32_t c = ap_color_argb(col);
    *r = ((c >> 16) & 0xFFU) / 255.0;
    *g = ((c >> 8)  & 0xFFU) / 255.0;
    *b = (c         & 0xFFU) / 255.0;
}

/* Map font_id + bold/italic to PDF Base-14 font resource /F1../F12 */
static const char *pdf_font_ref(const ApTextAttr *a)
{
    int bold = (a->style_flags & FW_STYLE_BOLD) ? 1 : 0;
    int ital = (a->style_flags & FW_STYLE_ITALIC) ? 1 : 0;
    const char *nm = fw_fonts_name(a->font_id);
    int is_mono = (a->font_id == AP_FONT_TOPAZ || a->font_id == AP_FONT_COURIER ||
                   strstr(nm, "Courier") || strstr(nm, "Topaz"));
    int is_sans = (a->font_id == AP_FONT_SOFTSANS || strstr(nm, "Sans") ||
                   strstr(nm, "Helv") || strstr(nm, "Loma"));
    if (is_mono) {
        if (bold && ital) return "/F12";
        if (bold) return "/F10";
        if (ital) return "/F11";
        return "/F9";
    }
    if (is_sans) {
        if (bold && ital) return "/F8";
        if (bold) return "/F6";
        if (ital) return "/F7";
        return "/F5";
    }
    if (bold && ital) return "/F4";
    if (bold) return "/F2";
    if (ital) return "/F3";
    return "/F1";
}

static void pdf_escape_append(PdfStr *s, const char *txt, int len)
{
    int i;
    pstr_append(s, "(", 1);
    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)txt[i];
        if (ch == '(' || ch == ')' || ch == '\\') {
            char esc[2] = { '\\', (char)ch };
            pstr_append(s, esc, 2);
        } else if (ch >= 32 && ch < 127) {
            pstr_append(s, &txt[i], 1);
        } else {
            pstr_append(s, " ", 1);
        }
    }
    pstr_append(s, ")", 1);
}

typedef struct PdfImgRec {
    const ApBox *box;
    int          obj_id;
    int          res_idx;
} PdfImgRec;

static void emit_box_pdf(PdfStr *cs, const ApBox *b, double ox_pt, double oy_pt,
                         double page_h_pt, int page_num,
                         PdfImgRec *imgs, int *img_cnt, int max_imgs)
{
    double x = (b->x / 10.0) - ox_pt;
    double y_top = (b->y / 10.0) - oy_pt;
    double w = b->w / 10.0;
    double h = b->h / 10.0;
    double y_bot = page_h_pt - (y_top + h);
    double r, g, bl;

    pstr_printf(cs, "q\n");

    if (b->type == AP_BOX_LINE) {
        double x1 = x, y1 = page_h_pt - y_top;
        double x2 = x + w, y2 = page_h_pt - (y_top + h);
        double lw = b->border_w > 0 ? b->border_w / 10.0 : 1.0;
        pdf_rgb(b->border_col, &r, &g, &bl);
        pstr_printf(cs, "%.3f %.3f %.3f RG %.2f w %.2f %.2f m %.2f %.2f l S\n",
                    r, g, bl, lw, x1, y1, x2, y2);
        pstr_printf(cs, "Q\n");
        return;
    }

    if (b->type == AP_BOX_OVAL) {
        /* Cubic Bezier approximation of ellipse */
        double cx = x + w * 0.5, cy = y_bot + h * 0.5;
        double rx = w * 0.5, ry = h * 0.5;
        double kx = rx * 0.55228475, ky = ry * 0.55228475;
        if (b->fill_col != AP_COL_NONE) {
            pdf_rgb(b->fill_col, &r, &g, &bl);
            pstr_printf(cs, "%.3f %.3f %.3f rg\n", r, g, bl);
        }
        if (b->border_w > 0) {
            pdf_rgb(b->border_col, &r, &g, &bl);
            pstr_printf(cs, "%.3f %.3f %.3f RG %.2f w\n", r, g, bl, b->border_w / 10.0);
        }
        pstr_printf(cs, "%.2f %.2f m\n", cx + rx, cy);
        pstr_printf(cs, "%.2f %.2f %.2f %.2f %.2f %.2f c\n", cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry);
        pstr_printf(cs, "%.2f %.2f %.2f %.2f %.2f %.2f c\n", cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy);
        pstr_printf(cs, "%.2f %.2f %.2f %.2f %.2f %.2f c\n", cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry);
        pstr_printf(cs, "%.2f %.2f %.2f %.2f %.2f %.2f c\n", cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy);
        if (b->fill_col != AP_COL_NONE && b->border_w > 0) pstr_printf(cs, "B\n");
        else if (b->fill_col != AP_COL_NONE) pstr_printf(cs, "f\n");
        else if (b->border_w > 0) pstr_printf(cs, "S\n");
        pstr_printf(cs, "Q\n");
        return;
    }

    /* Fill & border rectangle for TEXT, GRAPHIC, RECT */
    if (b->fill_col != AP_COL_NONE) {
        pdf_rgb(b->fill_col, &r, &g, &bl);
        pstr_printf(cs, "%.3f %.3f %.3f rg %.2f %.2f %.2f %.2f re f\n", r, g, bl, x, y_bot, w, h);
    }

    if (b->type == AP_BOX_GRAPHIC && b->argb && b->img_w > 0 && b->img_h > 0 && *img_cnt < max_imgs) {
        int idx = (*img_cnt)++;
        imgs[idx].box = b;
        imgs[idx].res_idx = idx + 1;
        /* Aspect-preserving placement inside box */
        double iw = w, ih = h, ix = x, iy = y_bot;
        if (b->scale_mode == AP_IMG_FIT) {
            double sx = w / (double)b->img_w;
            double sy = h / (double)b->img_h;
            double sc = sx < sy ? sx : sy;
            iw = b->img_w * sc;
            ih = b->img_h * sc;
            ix = x + (w - iw) * 0.5;
            iy = y_bot + (h - ih) * 0.5;
        }
        pstr_printf(cs, "q %.2f 0 0 %.2f %.2f %.2f cm /Im%d Do Q\n", iw, ih, ix, iy, imgs[idx].res_idx);
    }

    if (b->type == AP_BOX_TEXT && b->text && b->text_len > 0) {
        double pad = b->pad_dp / 10.0;
        double inner_w = w - 2.0 * pad;
        double sz = b->attr.size_pt > 0 ? (double)b->attr.size_pt : 11.0;
        double lead = b->leading_dp > 0 ? (b->leading_dp / 10.0) : (sz * 1.25);
        double cur_y = y_bot + h - pad - sz * 0.85;
        const char *fref = pdf_font_ref(&b->attr);
        /* Expand %P page number token into a temporary buffer */
        char expbuf[4096];
        int elen = 0, i;
        for (i = 0; i < b->text_len && elen < (int)sizeof(expbuf) - 16; i++) {
            if (b->text[i] == '%' && i + 1 < b->text_len && b->text[i + 1] == 'P') {
                elen += snprintf(expbuf + elen, sizeof(expbuf) - (size_t)elen, "%d", page_num);
                i++;
            } else {
                expbuf[elen++] = b->text[i];
            }
        }
        expbuf[elen] = '\0';

        /* Clip to box interior */
        pstr_printf(cs, "%.2f %.2f %.2f %.2f re W n\n", x + 1.0, y_bot + 1.0, w - 2.0, h - 2.0);
        pdf_rgb(b->attr.color, &r, &g, &bl);
        pstr_printf(cs, "%.3f %.3f %.3f rg\n", r, g, bl);

        /* Greedy word wrap matching font average advance (~0.52 * sz) */
        int pos = 0;
        double char_w = sz * 0.50;
        if (char_w < 2.0) char_w = 2.0;
        int max_chars = inner_w > 10.0 ? (int)(inner_w / char_w) : 1;
        if (max_chars < 1) max_chars = 1;

        while (pos < elen && cur_y >= y_bot + pad * 0.5) {
            int line_start = pos;
            int line_end = pos;
            int last_sp = -1;
            while (line_end < elen && expbuf[line_end] != '\n') {
                if (expbuf[line_end] == ' ') last_sp = line_end;
                if (line_end - line_start >= max_chars && last_sp > line_start) {
                    line_end = last_sp;
                    break;
                }
                line_end++;
            }
            int llen = line_end - line_start;
            double est_w = llen * char_w;
            double tx = x + pad;
            if (b->align == AP_ALIGN_CENTER) tx = x + (w - est_w) * 0.5;
            else if (b->align == AP_ALIGN_RIGHT) tx = x + w - pad - est_w;
            if (tx < x + pad) tx = x + pad;

            if (llen > 0) {
                pstr_printf(cs, "BT %s %.1f Tf %.2f %.2f Td ", fref, sz, tx, cur_y);
                pdf_escape_append(cs, expbuf + line_start, llen);
                pstr_printf(cs, " Tj ET\n");
                if (b->attr.style_flags & FW_STYLE_UNDERLINE) {
                    pstr_printf(cs, "%.3f %.3f %.3f RG 0.7 w %.2f %.2f m %.2f %.2f l S\n",
                                r, g, bl, tx, cur_y - 1.5, tx + est_w, cur_y - 1.5);
                }
            }
            cur_y -= lead;
            pos = line_end;
            if (pos < elen && (expbuf[pos] == '\n' || expbuf[pos] == ' ')) pos++;
        }
    }

    if (b->border_w > 0) {
        pdf_rgb(b->border_col, &r, &g, &bl);
        pstr_printf(cs, "%.3f %.3f %.3f RG %.2f w %.2f %.2f %.2f %.2f re S\n",
                    r, g, bl, b->border_w / 10.0, x, y_bot, w, h);
    }

    pstr_printf(cs, "Q\n");
}

int ap_export_pdf(const ApDocument *doc, const char *path, int scope, char *err, size_t errcap)
{
    static const char *const k_base14[12] = {
        "Times-Roman", "Times-Bold", "Times-Italic", "Times-BoldItalic",
        "Helvetica", "Helvetica-Bold", "Helvetica-Oblique", "Helvetica-BoldOblique",
        "Courier", "Courier-Bold", "Courier-Oblique", "Courier-BoldOblique"
    };
    FILE *fp;
    int first_pg = 0, last_pg = 0, p, i;
    int total_pages;
    const ApBox *sel_box = NULL;

    if (!doc || !path) return 0;
    if (scope == AP_PDF_SELECTION) {
        const ApPage *apg = ap_doc_active_page_c(doc);
        if (apg && doc->sel_box_id) {
            for (i = 0; i < apg->box_count; i++) {
                if (apg->boxes[i].id == doc->sel_box_id) {
                    sel_box = &apg->boxes[i];
                    break;
                }
            }
        }
        if (!sel_box) {
            if (err) fw_strlcpy(err, "No box selected for Selection PDF export", errcap);
            return 0;
        }
        first_pg = last_pg = doc->cur_page;
    } else if (scope == AP_PDF_CUR_PAGE) {
        first_pg = last_pg = doc->cur_page;
    } else {
        first_pg = 0;
        last_pg = doc->page_count - 1;
    }
    total_pages = last_pg - first_pg + 1;

    /* Pre-build content streams and collect image XObjects */
    PdfStr *streams = (PdfStr *)calloc((size_t)total_pages, sizeof(PdfStr));
    double *pw_arr  = (double *)calloc((size_t)total_pages, sizeof(double));
    double *ph_arr  = (double *)calloc((size_t)total_pages, sizeof(double));
    PdfImgRec imgs[128];
    int img_cnt = 0;
    int *page_img_start = (int *)calloc((size_t)total_pages, sizeof(int));
    int *page_img_end   = (int *)calloc((size_t)total_pages, sizeof(int));
    if (!streams || !pw_arr || !ph_arr || !page_img_start || !page_img_end) {
        free(streams); free(pw_arr); free(ph_arr); free(page_img_start); free(page_img_end);
        if (err) fw_strlcpy(err, "Out of memory building PDF", errcap);
        return 0;
    }

    for (p = 0; p < total_pages; p++) {
        int pg_idx = first_pg + p;
        const ApPage *pg = &doc->pages[pg_idx];
        page_img_start[p] = img_cnt;

        if (scope == AP_PDF_SELECTION && sel_box) {
            double pad_pt = 12.0;
            pw_arr[p] = (sel_box->w > 0 ? sel_box->w / 10.0 : 100.0) + pad_pt * 2.0;
            ph_arr[p] = (sel_box->h > 0 ? sel_box->h / 10.0 : 100.0) + pad_pt * 2.0;
            emit_box_pdf(&streams[p], sel_box, sel_box->x / 10.0 - pad_pt,
                         sel_box->y / 10.0 - pad_pt, ph_arr[p], pg_idx + 1,
                         imgs, &img_cnt, 128);
        } else {
            pw_arr[p] = pg->width_dp / 10.0;
            ph_arr[p] = pg->height_dp / 10.0;
            if (pg->show_template) {
                const ApPage *tmpl = ((pg_idx + 1) & 1) ? &doc->tmpl_odd : &doc->tmpl_even;
                for (i = 0; i < tmpl->box_count; i++) {
                    emit_box_pdf(&streams[p], &tmpl->boxes[i], 0.0, 0.0, ph_arr[p],
                                 pg_idx + 1, imgs, &img_cnt, 128);
                }
            }
            for (i = 0; i < pg->box_count; i++) {
                emit_box_pdf(&streams[p], &pg->boxes[i], 0.0, 0.0, ph_arr[p],
                             pg_idx + 1, imgs, &img_cnt, 128);
            }
        }
        page_img_end[p] = img_cnt;
    }

    /* Object numbering:
     * 1: Catalog
     * 2: Pages
     * 3..14: 12 Base-14 Font objects
     * 15..(15 + img_cnt - 1): Image XObjects
     * Next total_pages * 2: Page + Content stream pairs
     */
    int first_img_obj = 15;
    int first_pg_obj  = first_img_obj + img_cnt;
    int total_objs    = first_pg_obj + total_pages * 2 - 1;
    long *offsets     = (long *)calloc((size_t)(total_objs + 1), sizeof(long));

    fp = fopen(path, "wb");
    if (!fp || !offsets) {
        if (fp) fclose(fp);
        free(offsets);
        for (p = 0; p < total_pages; p++) pstr_free(&streams[p]);
        free(streams); free(pw_arr); free(ph_arr); free(page_img_start); free(page_img_end);
        if (err) snprintf(err, errcap, "Cannot write PDF '%s'", path);
        return 0;
    }

    fprintf(fp, "%%PDF-1.4\n%%\xE2\xE3\xCF\xD3\n");

    /* Obj 1: Catalog */
    offsets[1] = ftell(fp);
    fprintf(fp, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");

    /* Obj 2: Pages */
    offsets[2] = ftell(fp);
    fprintf(fp, "2 0 obj\n<< /Type /Pages /Count %d /Kids [", total_pages);
    for (p = 0; p < total_pages; p++) fprintf(fp, " %d 0 R", first_pg_obj + p * 2);
    fprintf(fp, " ] >>\nendobj\n");

    /* Objs 3..14: Base-14 Fonts */
    for (i = 0; i < 12; i++) {
        offsets[3 + i] = ftell(fp);
        fprintf(fp, "%d 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /%s /Encoding /WinAnsiEncoding >>\nendobj\n",
                3 + i, k_base14[i]);
    }

    /* Image XObjects (24-bit RGB) */
    for (i = 0; i < img_cnt; i++) {
        const ApBox *b = imgs[i].box;
        size_t rgb_len = (size_t)b->img_w * (size_t)b->img_h * 3U;
        uint8_t *rgb = (uint8_t *)malloc(rgb_len);
        int px_i, total_px = b->img_w * b->img_h;
        imgs[i].obj_id = first_img_obj + i;
        offsets[imgs[i].obj_id] = ftell(fp);
        fprintf(fp, "%d 0 obj\n<< /Type /XObject /Subtype /Image /Width %d /Height %d "
                    "/ColorSpace /DeviceRGB /BitsPerComponent 8 /Length %lu >>\nstream\n",
                imgs[i].obj_id, b->img_w, b->img_h, (unsigned long)rgb_len);
        if (rgb) {
            for (px_i = 0; px_i < total_px; px_i++) {
                uint32_t c = b->argb[px_i];
                rgb[px_i * 3 + 0] = (uint8_t)((c >> 16) & 0xFFU);
                rgb[px_i * 3 + 1] = (uint8_t)((c >> 8)  & 0xFFU);
                rgb[px_i * 3 + 2] = (uint8_t)(c         & 0xFFU);
            }
            fwrite(rgb, 1, rgb_len, fp);
            free(rgb);
        }
        fprintf(fp, "\nendstream\nendobj\n");
    }

    /* Page + Content Stream objects */
    for (p = 0; p < total_pages; p++) {
        int pg_obj = first_pg_obj + p * 2;
        int cs_obj = pg_obj + 1;
        offsets[pg_obj] = ftell(fp);
        fprintf(fp, "%d 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.2f %.2f] "
                    "/Contents %d 0 R /Resources << /Font << ",
                pg_obj, pw_arr[p], ph_arr[p], cs_obj);
        for (i = 0; i < 12; i++) fprintf(fp, "/F%d %d 0 R ", i + 1, 3 + i);
        fprintf(fp, ">> ");
        if (page_img_end[p] > page_img_start[p]) {
            fprintf(fp, "/XObject << ");
            for (i = page_img_start[p]; i < page_img_end[p]; i++) {
                fprintf(fp, "/Im%d %d 0 R ", imgs[i].res_idx, imgs[i].obj_id);
            }
            fprintf(fp, ">> ");
        }
        fprintf(fp, ">> >>\nendobj\n");

        offsets[cs_obj] = ftell(fp);
        fprintf(fp, "%d 0 obj\n<< /Length %lu >>\nstream\n", cs_obj, (unsigned long)streams[p].len);
        if (streams[p].len > 0) fwrite(streams[p].data, 1, streams[p].len, fp);
        fprintf(fp, "\nendstream\nendobj\n");
    }

    /* xref table */
    long xref_pos = ftell(fp);
    fprintf(fp, "xref\n0 %d\n0000000000 65535 f \n", total_objs + 1);
    for (i = 1; i <= total_objs; i++) {
        fprintf(fp, "%010ld 00000 n \n", offsets[i]);
    }
    fprintf(fp, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n",
            total_objs + 1, xref_pos);

    fclose(fp);
    free(offsets);
    for (p = 0; p < total_pages; p++) pstr_free(&streams[p]);
    free(streams); free(pw_arr); free(ph_arr); free(page_img_start); free(page_img_end);
    return 1;
}
