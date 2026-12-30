#include "ap.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Microsoft Word (.docx OOXML) and Enhanced RTF (.rtf) exporters for AiPage 2.0 */

typedef struct XmlBuf {
    char  *data;
    size_t len;
    size_t cap;
} XmlBuf;

static void xbuf_free(XmlBuf *x) { free(x->data); x->data = NULL; x->len = x->cap = 0; }

static int xbuf_reserve(XmlBuf *x, size_t extra)
{
    if (x->len + extra + 1 <= x->cap) return 1;
    size_t ncap = x->cap ? x->cap * 2 : 4096;
    while (ncap < x->len + extra + 1) ncap *= 2;
    char *nd = (char *)realloc(x->data, ncap);
    if (!nd) return 0;
    x->data = nd;
    x->cap = ncap;
    return 1;
}

static int xbuf_add(XmlBuf *x, const char *s, size_t n)
{
    if (!xbuf_reserve(x, n)) return 0;
    memcpy(x->data + x->len, s, n);
    x->len += n;
    x->data[x->len] = '\0';
    return 1;
}

static int xbuf_str(XmlBuf *x, const char *s) { return xbuf_add(x, s, strlen(s)); }

static int xbuf_printf(XmlBuf *x, const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n <= 0) return 1;
    if ((size_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
    return xbuf_add(x, tmp, (size_t)n);
}

static void xbuf_escape(XmlBuf *x, const char *s, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '&') xbuf_str(x, "&amp;");
        else if (c == '<') xbuf_str(x, "&lt;");
        else if (c == '>') xbuf_str(x, "&gt;");
        else if (c == '"') xbuf_str(x, "&quot;");
        else if (c >= 32 || c == '\t') xbuf_add(x, (const char *)&s[i], 1);
    }
}

static const char *docx_align_str(uint8_t a)
{
    if (a == AP_ALIGN_CENTER)  return "center";
    if (a == AP_ALIGN_RIGHT)   return "right";
    if (a == AP_ALIGN_JUSTIFY) return "both";
    return "left";
}

int ap_export_docx(const ApDocument *doc, const char *path, char *err, size_t errcap)
{
    FwZipWriter zw;
    XmlBuf body;
    int p, i;
    int ok;

    static const char *k_content_types =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
        "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
        "</Types>\n";

    static const char *k_rels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
        "</Relationships>\n";

    static const char *k_doc_rels =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
        "</Relationships>\n";

    static const char *k_styles =
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
        "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/></w:style>"
        "<w:style w:type=\"paragraph\" w:styleId=\"Heading1\"><w:name w:val=\"heading 1\"/>"
        "<w:rPr><w:b/><w:sz w:val=\"44\"/></w:rPr></w:style>"
        "<w:style w:type=\"paragraph\" w:styleId=\"Heading2\"><w:name w:val=\"heading 2\"/>"
        "<w:rPr><w:b/><w:sz w:val=\"30\"/></w:rPr></w:style>"
        "</w:styles>\n";

    if (!doc || !path) return 0;
    memset(&body, 0, sizeof(body));
    xbuf_str(&body,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
        "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">\n"
        "<w:body>\n");

    for (p = 0; p < doc->page_count; p++) {
        const ApPage *pg = &doc->pages[p];
        if (p > 0) {
            xbuf_str(&body, "<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>\n");
        }
        for (i = 0; i < pg->box_count; i++) {
            const ApBox *b = &pg->boxes[i];
            if (b->type == AP_BOX_TEXT && b->text && b->text_len > 0) {
                uint32_t col = ap_color_argb(b->attr.color);
                char hexcol[8];
                const char *fname = fw_fonts_name(b->attr.font_id);
                int half_pt = (b->attr.size_pt > 0 ? b->attr.size_pt : 11) * 2;
                int pos = 0;
                snprintf(hexcol, sizeof(hexcol), "%02X%02X%02X",
                         (unsigned)((col >> 16) & 0xFFU),
                         (unsigned)((col >> 8)  & 0xFFU),
                         (unsigned)(col         & 0xFFU));
                /* Emit each paragraph line inside the text block */
                while (pos <= b->text_len) {
                    int end = pos;
                    while (end < b->text_len && b->text[end] != '\n') end++;
                    xbuf_str(&body, "<w:p><w:pPr>");
                    if (b->style_tag == 1) xbuf_str(&body, "<w:pStyle w:val=\"Heading1\"/>");
                    else if (b->style_tag == 2) xbuf_str(&body, "<w:pStyle w:val=\"Heading2\"/>");
                    xbuf_printf(&body, "<w:jc w:val=\"%s\"/>", docx_align_str(b->align));
                    if (b->fill_col != AP_COL_NONE && b->fill_col != AP_COL_WHITE) {
                        uint32_t fc = ap_color_argb(b->fill_col);
                        xbuf_printf(&body, "<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"%02X%02X%02X\"/>",
                                    (unsigned)((fc >> 16) & 0xFFU),
                                    (unsigned)((fc >> 8)  & 0xFFU),
                                    (unsigned)(fc         & 0xFFU));
                    }
                    xbuf_str(&body, "</w:pPr><w:r><w:rPr>");
                    xbuf_printf(&body, "<w:rFonts w:ascii=\"%s\" w:hAnsi=\"%s\"/>", fname, fname);
                    if (b->attr.style_flags & FW_STYLE_BOLD) xbuf_str(&body, "<w:b/>");
                    if (b->attr.style_flags & FW_STYLE_ITALIC) xbuf_str(&body, "<w:i/>");
                    if (b->attr.style_flags & FW_STYLE_UNDERLINE) xbuf_str(&body, "<w:u w:val=\"single\"/>");
                    if (b->attr.style_flags & FW_STYLE_STRIKE) xbuf_str(&body, "<w:strike/>");
                    xbuf_printf(&body, "<w:color w:val=\"%s\"/><w:sz w:val=\"%d\"/>", hexcol, half_pt);
                    xbuf_str(&body, "</w:rPr><w:t xml:space=\"preserve\">");
                    xbuf_escape(&body, b->text + pos, end - pos);
                    xbuf_str(&body, "</w:t></w:r></w:p>\n");
                    if (end >= b->text_len) break;
                    pos = end + 1;
                }
            } else if (b->type == AP_BOX_GRAPHIC) {
                xbuf_str(&body, "<w:p><w:pPr><w:jc w:val=\"center\"/></w:pPr><w:r><w:rPr><w:i/></w:rPr><w:t>[Graphic Frame");
                if (b->caption[0]) {
                    xbuf_str(&body, ": ");
                    xbuf_escape(&body, b->caption, (int)strlen(b->caption));
                }
                if (b->img_w > 0 && b->img_h > 0) {
                    xbuf_printf(&body, " (%dx%d)", b->img_w, b->img_h);
                }
                xbuf_str(&body, "]</w:t></w:r></w:p>\n");
            }
        }
    }

    /* Section page size in twips (1 pt = 20 twips, 1 dp = 2 twips) */
    {
        const ApPage *pg0 = &doc->pages[0];
        xbuf_printf(&body,
            "<w:sectPr><w:pgSz w:w=\"%ld\" w:h=\"%ld\"/>"
            "<w:pgMar w:top=\"%ld\" w:right=\"%ld\" w:bottom=\"%ld\" w:left=\"%ld\"/>"
            "</w:sectPr>\n",
            (long)(pg0->width_dp * 2), (long)(pg0->height_dp * 2),
            (long)(pg0->margin_t * 2), (long)(pg0->margin_r * 2),
            (long)(pg0->margin_b * 2), (long)(pg0->margin_l * 2));
    }
    xbuf_str(&body, "</w:body>\n</w:document>\n");

    fw_zipw_init(&zw);
    fw_zipw_add(&zw, "[Content_Types].xml", k_content_types, strlen(k_content_types));
    fw_zipw_add(&zw, "_rels/.rels", k_rels, strlen(k_rels));
    fw_zipw_add(&zw, "word/_rels/document.xml.rels", k_doc_rels, strlen(k_doc_rels));
    fw_zipw_add(&zw, "word/styles.xml", k_styles, strlen(k_styles));
    fw_zipw_add(&zw, "word/document.xml", body.data, body.len);
    ok = fw_zipw_finish(&zw, path, err, errcap);
    xbuf_free(&body);
    return ok;
}

int ap_export_rtf(const ApDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp;
    int p, i, c;
    if (!doc || !path) return 0;
    fp = fopen(path, "wb");
    if (!fp) {
        if (err) snprintf(err, errcap, "Cannot write RTF '%s'", path);
        return 0;
    }
    fprintf(fp, "{\\rtf1\\ansi\\deff0\n");
    fprintf(fp, "{\\fonttbl{\\f0\\froman Times New Roman;}{\\f1\\fswiss Helvetica;}{\\f2\\fmodern Courier New;}}\n");
    fprintf(fp, "{\\colortbl;");
    for (c = 0; c < AP_COL_COUNT; c++) {
        uint32_t argb = ap_color_argb((uint8_t)c);
        fprintf(fp, "\\red%u\\green%u\\blue%u;",
                (unsigned)((argb >> 16) & 0xFFU),
                (unsigned)((argb >> 8)  & 0xFFU),
                (unsigned)(argb         & 0xFFU));
    }
    fprintf(fp, "}\n");

    for (p = 0; p < doc->page_count; p++) {
        const ApPage *pg = &doc->pages[p];
        if (p > 0) fprintf(fp, "\\page\n");
        for (i = 0; i < pg->box_count; i++) {
            const ApBox *b = &pg->boxes[i];
            if (b->type == AP_BOX_TEXT && b->text && b->text_len > 0) {
                int fidx = (b->attr.font_id == AP_FONT_SOFTSANS) ? 1 :
                           (b->attr.font_id == AP_FONT_COURIER || b->attr.font_id == AP_FONT_TOPAZ) ? 2 : 0;
                const char *al = (b->align == AP_ALIGN_CENTER) ? "\\qc" :
                                 (b->align == AP_ALIGN_RIGHT) ? "\\qr" :
                                 (b->align == AP_ALIGN_JUSTIFY) ? "\\qj" : "\\ql";
                int j;
                fprintf(fp, "\\pard%s\\f%d\\fs%d\\cf%d%s%s%s ",
                        al, fidx, (b->attr.size_pt > 0 ? b->attr.size_pt : 11) * 2,
                        (b->attr.color < AP_COL_COUNT ? b->attr.color + 1 : 1),
                        (b->attr.style_flags & FW_STYLE_BOLD) ? "\\b" : "",
                        (b->attr.style_flags & FW_STYLE_ITALIC) ? "\\i" : "",
                        (b->attr.style_flags & FW_STYLE_UNDERLINE) ? "\\ul" : "");
                for (j = 0; j < b->text_len; j++) {
                    char ch = b->text[j];
                    if (ch == '\\' || ch == '{' || ch == '}') fprintf(fp, "\\%c", ch);
                    else if (ch == '\n') fprintf(fp, "\\par\n");
                    else fputc(ch, fp);
                }
                fprintf(fp, "\\par\n");
            }
        }
    }
    fprintf(fp, "}\n");
    fclose(fp);
    return 1;
}
