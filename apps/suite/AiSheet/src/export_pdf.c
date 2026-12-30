#include "aisheet.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct PdfBuf {
    char  *data;
    size_t len;
    size_t cap;
} PdfBuf;

static void pb_append(PdfBuf *b, const void *src, size_t n)
{
    if (n == 0) return;
    if (b->len + n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 4096;
        while (nc < b->len + n + 1) nc *= 2;
        char *nd = (char *)realloc(b->data, nc);
        if (!nd) return;
        b->data = nd;
        b->cap = nc;
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void pb_puts(PdfBuf *b, const char *s)
{
    if (s) pb_append(b, s, strlen(s));
}

static void pb_pdf_str(PdfBuf *b, const char *s)
{
    pb_puts(b, "(");
    if (s) {
        for (; *s; s++) {
            unsigned char ch = (unsigned char)*s;
            if (ch == '(' || ch == ')' || ch == '\\') {
                char e[2] = { '\\', (char)ch };
                pb_append(b, e, 2);
            } else if (ch >= 32 && ch < 127) {
                pb_append(b, s, 1);
            } else if (ch == 0xA3) {
                pb_puts(b, "\\243"); /* Pound sterling in WinAnsi/PDFDocEncoding */
            }
        }
    }
    pb_puts(b, ")");
}

static void argb_to_pdf_rgb(uint32_t argb, double *r, double *g, double *b)
{
    *r = ((argb >> 16) & 0xFF) / 255.0;
    *g = ((argb >> 8) & 0xFF) / 255.0;
    *b = (argb & 0xFF) / 255.0;
}

int as_export_pdf(const AsWorkbook *wb, int sheet_idx, const char *path, int selection_only)
{
    if (!wb || sheet_idx < 0 || sheet_idx >= wb->sheet_count || !path) return 0;
    const AsSheet *sh = wb->sheets[sheet_idx];

    uint32_t c0 = 0, r0 = 0, c1 = sh->max_col, r1 = sh->max_row;
    if (selection_only) {
        as_sheet_selection_norm(sh, &c0, &r0, &c1, &r1);
    } else if (sh->cell_count == 0) {
        c1 = 5; r1 = 10;
    }
    if (c1 - c0 > 40) c1 = c0 + 40;
    if (r1 - r0 > 120) r1 = r0 + 120;

    /* A4 Landscape: 842 x 595 pt */
    const double page_w = 842.0, page_h = 595.0;
    const double margin = 36.0;
    const double usable_w = page_w - 2.0 * margin;
    const double usable_h = page_h - 2.0 * margin - 26.0;

    /* Compute total table pixel width/height and scale to fit cleanly */
    double total_w = 0.0, total_h = 0.0;
    for (uint32_t c = c0; c <= c1; c++) total_w += (double)as_sheet_col_width(sh, c);
    for (uint32_t r = r0; r <= r1; r++) total_h += (double)as_sheet_row_height(sh, r);
    if (total_w < 1.0) total_w = 100.0;
    if (total_h < 1.0) total_h = 40.0;

    double scale = 1.0;
    if (total_w > usable_w) scale = usable_w / total_w;
    if (total_h * scale > usable_h) scale = usable_h / total_h;
    if (scale > 1.0) scale = 1.0;

    /* Build content stream */
    PdfBuf stream = {0};
    char line[512];

    /* Header banner */
    snprintf(line, sizeof(line), "0.10 0.22 0.42 rg BT /F2 12 Tf %.2f %.2f Td ", margin, page_h - margin - 12.0);
    pb_puts(&stream, line);
    char hdr[160];
    snprintf(hdr, sizeof(hdr), "AiSheet 1.0 - %s%s", sh->name, selection_only ? " (Selection)" : "");
    pb_pdf_str(&stream, hdr);
    pb_puts(&stream, " Tj ET\n");

    double top_y = page_h - margin - 26.0;

    /* Draw cells */
    double cy = top_y;
    for (uint32_t r = r0; r <= r1; r++) {
        double rh = (double)as_sheet_row_height(sh, r) * scale;
        double cx = margin;
        for (uint32_t c = c0; c <= c1; c++) {
            double cw = (double)as_sheet_col_width(sh, c) * scale;
            const AsCell *cell = as_sheet_get(sh, c, r);

            /* Background fill */
            if (cell && (cell->style.bg_argb >> 24) > 0) {
                double cr, cg, cb;
                argb_to_pdf_rgb(cell->style.bg_argb, &cr, &cg, &cb);
                snprintf(line, sizeof(line), "%.3f %.3f %.3f rg %.2f %.2f %.2f %.2f re f\n",
                         cr, cg, cb, cx, cy - rh, cw, rh);
                pb_puts(&stream, line);
            }

            /* Gridline or explicit border */
            if (wb->show_grid || (cell && cell->style.border)) {
                double lw = (cell && cell->style.border) ? 0.8 : 0.3;
                double gr = (cell && cell->style.border) ? 0.15 : 0.78;
                snprintf(line, sizeof(line), "%.2f w %.2f %.2f %.2f RG %.2f %.2f %.2f %.2f re S\n",
                         lw, gr, gr, gr, cx, cy - rh, cw, rh);
                pb_puts(&stream, line);
            }

            /* Cell text */
            if (cell && cell->type != AS_CELL_EMPTY) {
                char txt[512];
                as_sheet_format_cell(wb, cell, txt, sizeof(txt));
                if (txt[0]) {
                    double cr, cg, cb;
                    argb_to_pdf_rgb(cell->style.fg_argb, &cr, &cg, &cb);
                    double fsz = (double)cell->style.font_size * scale * 0.85;
                    if (fsz < 5.0) fsz = 5.0;
                    const char *fn = (cell->style.flags & AS_STYLE_BOLD) ? "/F2" :
                                     ((cell->style.flags & AS_STYLE_ITALIC) ? "/F3" : "/F1");
                    double est_w = (double)strlen(txt) * fsz * 0.52;
                    int align = cell->style.align;
                    if (align == AS_ALIGN_AUTO) {
                        align = (cell->type == AS_CELL_NUMBER || (cell->type == AS_CELL_FORMULA && !cell->is_str_res))
                                ? AS_ALIGN_RIGHT : AS_ALIGN_LEFT;
                    }
                    double tx = cx + 3.0;
                    if (align == AS_ALIGN_RIGHT) tx = cx + cw - est_w - 3.0;
                    else if (align == AS_ALIGN_CENTER) tx = cx + (cw - est_w) * 0.5;
                    if (tx < cx + 2.0) tx = cx + 2.0;
                    double ty = cy - rh + (rh - fsz) * 0.35;

                    snprintf(line, sizeof(line), "q %.2f %.2f %.2f %.2f re W n %.3f %.3f %.3f rg BT %s %.2f Tf %.2f %.2f Td ",
                             cx + 1.0, cy - rh + 1.0, cw - 2.0, rh - 2.0,
                             cr, cg, cb, fn, fsz, tx, ty);
                    pb_puts(&stream, line);
                    pb_pdf_str(&stream, txt);
                    pb_puts(&stream, " Tj ET Q\n");
                }
            }
            cx += cw;
        }
        cy -= rh;
    }

    /* Count embedded images to allocate XObjects */
    int img_indices[32];
    int n_imgs = 0;
    if (!selection_only) {
        for (int i = 0; i < sh->obj_count; i++) {
            const AsObject *o = &sh->objects[i];
            double ox = margin + (double)o->x * scale;
            double oy = top_y - (double)(o->y + o->h) * scale;
            double ow = (double)o->w * scale;
            double oh = (double)o->h * scale;

            if (o->type == AS_OBJ_IMAGE && o->argb && o->img_w > 0 && o->img_h > 0 && n_imgs < 32) {
                img_indices[n_imgs] = i;
                snprintf(line, sizeof(line), "q %.2f 0 0 %.2f %.2f %.2f cm /Im%d Do Q\n",
                         ow, oh, ox, oy, n_imgs + 1);
                pb_puts(&stream, line);
                n_imgs++;
            } else if (o->type == AS_OBJ_TEXTBLOCK) {
                if (o->has_bg) {
                    double r, g, b; argb_to_pdf_rgb(o->bg_argb, &r, &g, &b);
                    snprintf(line, sizeof(line), "%.3f %.3f %.3f rg %.2f %.2f %.2f %.2f re f\n",
                             r, g, b, ox, oy, ow, oh);
                    pb_puts(&stream, line);
                }
                if (o->has_border) {
                    double r, g, b; argb_to_pdf_rgb(o->border_argb, &r, &g, &b);
                    snprintf(line, sizeof(line), "0.8 w %.3f %.3f %.3f RG %.2f %.2f %.2f %.2f re S\n",
                             r, g, b, ox, oy, ow, oh);
                    pb_puts(&stream, line);
                }
                if (o->text && o->text[0]) {
                    double r, g, b; argb_to_pdf_rgb(o->fg_argb, &r, &g, &b);
                    double fsz = (double)o->font_size * scale * 0.85;
                    if (fsz < 6.0) fsz = 6.0;
                    snprintf(line, sizeof(line), "q %.2f %.2f %.2f %.2f re W n %.3f %.3f %.3f rg BT /F1 %.2f Tf %.2f %.2f Td ",
                             ox + 2.0, oy + 2.0, ow - 4.0, oh - 4.0, r, g, b, fsz, ox + 4.0, oy + oh - fsz - 4.0);
                    pb_puts(&stream, line);
                    pb_pdf_str(&stream, o->text);
                    pb_puts(&stream, " Tj ET Q\n");
                }
            } else if (o->type == AS_OBJ_CHART) {
                /* Render vector bar chart into PDF */
                snprintf(line, sizeof(line), "0.97 0.98 1.00 rg %.2f %.2f %.2f %.2f re f 0.25 0.35 0.55 RG 0.8 w %.2f %.2f %.2f %.2f re S\n",
                         ox, oy, ow, oh, ox, oy, ow, oh);
                pb_puts(&stream, line);
                snprintf(line, sizeof(line), "0.10 0.20 0.40 rg BT /F2 9 Tf %.2f %.2f Td ", ox + 6.0, oy + oh - 13.0);
                pb_puts(&stream, line);
                pb_pdf_str(&stream, o->chart_title);
                pb_puts(&stream, " Tj ET\n");

                double vals[32]; int nv = 0; double vmax = 1.0;
                for (uint32_t rr = o->r0; rr <= o->r1 && nv < 32; rr++) {
                    for (uint32_t cc = o->c0; cc <= o->c1 && nv < 32; cc++) {
                        const AsCell *cl = as_sheet_get(sh, cc, rr);
                        if (cl && (cl->type == AS_CELL_NUMBER || (cl->type == AS_CELL_FORMULA && !cl->is_str_res))) {
                            vals[nv] = cl->num_val;
                            if (fabs(vals[nv]) > vmax) vmax = fabs(vals[nv]);
                            nv++;
                        }
                    }
                }
                if (nv > 0) {
                    double bw = (ow - 24.0) / (double)nv;
                    for (int k = 0; k < nv; k++) {
                        double bh = ((vals[k] > 0 ? vals[k] : 0) / vmax) * (oh - 34.0);
                        snprintf(line, sizeof(line), "0.18 0.48 0.78 rg %.2f %.2f %.2f %.2f re f\n",
                                 ox + 12.0 + k * bw + 2.0, oy + 10.0, bw - 4.0, bh);
                        pb_puts(&stream, line);
                    }
                }
            }
        }
    }

    /* Assemble complete PDF 1.4 file with exact xref */
    PdfBuf pdf = {0};
    size_t xref[64];
    int nobj = 0;

    pb_puts(&pdf, "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");

    /* Obj 1: Catalog */
    xref[++nobj] = pdf.len;
    pb_puts(&pdf, "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");

    /* Obj 2: Pages */
    xref[++nobj] = pdf.len;
    pb_puts(&pdf, "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");

    /* Obj 3: Page */
    xref[++nobj] = pdf.len;
    pb_puts(&pdf, "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 842 595] "
                  "/Resources << /Font << /F1 4 0 R /F2 5 0 R /F3 6 0 R >> ");
    if (n_imgs > 0) {
        pb_puts(&pdf, "/XObject << ");
        for (int k = 0; k < n_imgs; k++) {
            snprintf(line, sizeof(line), "/Im%d %d 0 R ", k + 1, 8 + k);
            pb_puts(&pdf, line);
        }
        pb_puts(&pdf, ">> ");
    }
    pb_puts(&pdf, ">> /Contents 7 0 R >>\nendobj\n");

    /* Obj 4, 5, 6: Base-14 Fonts */
    xref[++nobj] = pdf.len;
    pb_puts(&pdf, "4 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>\nendobj\n");
    xref[++nobj] = pdf.len;
    pb_puts(&pdf, "5 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>\nendobj\n");
    xref[++nobj] = pdf.len;
    pb_puts(&pdf, "6 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Oblique /Encoding /WinAnsiEncoding >>\nendobj\n");

    /* Obj 7: Page Content Stream */
    xref[++nobj] = pdf.len;
    snprintf(line, sizeof(line), "7 0 obj\n<< /Length %lu >>\nstream\n", (unsigned long)stream.len);
    pb_puts(&pdf, line);
    pb_append(&pdf, stream.data, stream.len);
    pb_puts(&pdf, "\nendstream\nendobj\n");

    /* Obj 8..: 24-bit RGB Image XObjects */
    for (int k = 0; k < n_imgs; k++) {
        const AsObject *o = &sh->objects[img_indices[k]];
        size_t rgb_len = (size_t)o->img_w * (size_t)o->img_h * 3U;
        xref[++nobj] = pdf.len;
        snprintf(line, sizeof(line),
            "%d 0 obj\n<< /Type /XObject /Subtype /Image /Width %d /Height %d "
            "/ColorSpace /DeviceRGB /BitsPerComponent 8 /Length %lu >>\nstream\n",
            nobj, o->img_w, o->img_h, (unsigned long)rgb_len);
        pb_puts(&pdf, line);
        uint8_t *rgb = (uint8_t *)malloc(rgb_len);
        if (rgb) {
            for (int p = 0; p < o->img_w * o->img_h; p++) {
                uint32_t px = o->argb[p];
                rgb[p * 3 + 0] = (uint8_t)((px >> 16) & 0xFF);
                rgb[p * 3 + 1] = (uint8_t)((px >> 8) & 0xFF);
                rgb[p * 3 + 2] = (uint8_t)(px & 0xFF);
            }
            pb_append(&pdf, rgb, rgb_len);
            free(rgb);
        }
        pb_puts(&pdf, "\nendstream\nendobj\n");
    }

    /* Cross-reference table */
    size_t xref_off = pdf.len;
    snprintf(line, sizeof(line), "xref\n0 %d\n0000000000 65535 f \n", nobj + 1);
    pb_puts(&pdf, line);
    for (int i = 1; i <= nobj; i++) {
        snprintf(line, sizeof(line), "%010lu 00000 n \n", (unsigned long)xref[i]);
        pb_puts(&pdf, line);
    }
    snprintf(line, sizeof(line), "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%lu\n%%%%EOF\n",
             nobj + 1, (unsigned long)xref_off);
    pb_puts(&pdf, line);

    FILE *f = fopen(path, "wb");
    int ok = 0;
    if (f) {
        ok = (fwrite(pdf.data, 1, pdf.len, f) == pdf.len);
        fclose(f);
    }
    free(stream.data);
    free(pdf.data);
    return ok;
}
