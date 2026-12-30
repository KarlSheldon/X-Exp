#include "wb_port.h"
#include "datatypes/datatypes.h"
#include "libraries/printer_pdf.h"

/* Clean-room ISO 32000-1 / PDF 1.4 Graphics Printer Engine
 * Freestanding-safe (zero libc float/%f, zero VLAs, zero POSIX deps). */

#define PDF_MAX_PAGES  64
#define PDF_MAX_OBJS   (8 + PDF_MAX_PAGES * 2)
#define PDF_MARGIN_PT  36U
#define PDF_FOOTER_PT  18U

typedef struct pdf_buf {
    uint8_t *data;
    uint32_t len;
    uint32_t cap;
    int      oom;
} pdf_buf_t;

static void pb_init(pdf_buf_t *b, uint32_t initial) {
    b->cap = (initial < 256U) ? 256U : initial;
    b->data = (uint8_t *)wb_malloc(b->cap);
    b->len = 0;
    b->oom = b->data ? 0 : 1;
}

static void pb_free(pdf_buf_t *b) {
    if (b->data) wb_free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static int pb_reserve(pdf_buf_t *b, uint32_t extra) {
    if (b->oom) return -1;
    if (extra > 0x3FFFFFFFU || b->len > 0x3FFFFFFFU - extra) {
        b->oom = 1;
        return -1;
    }
    uint32_t need = b->len + extra;
    if (need <= b->cap) return 0;
    uint32_t ncap = b->cap ? b->cap : 256U;
    while (ncap < need) {
        if (ncap >= 0x20000000U) { ncap = need; break; }
        ncap <<= 1;
    }
    uint8_t *nd = (uint8_t *)wb_malloc(ncap);
    if (!nd) { b->oom = 1; return -1; }
    if (b->data && b->len > 0) wb_memcpy(nd, b->data, b->len);
    if (b->data) wb_free(b->data);
    b->data = nd;
    b->cap = ncap;
    return 0;
}

static void pb_bytes(pdf_buf_t *b, const void *src, uint32_t n) {
    if (n == 0 || pb_reserve(b, n) != 0) return;
    wb_memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void pb_str(pdf_buf_t *b, const char *s) {
    if (!s) return;
    pb_bytes(b, s, (uint32_t)wb_strlen(s));
}

static void pb_escaped(pdf_buf_t *b, const char *s, uint32_t max_chars) {
    if (!s) return;
    for (uint32_t i = 0; s[i] && i < max_chars; i++) {
        uint8_t c = (uint8_t)s[i];
        if (c == '(' || c == ')' || c == '\\') {
            uint8_t esc[2] = { '\\', c };
            pb_bytes(b, esc, 2);
        } else if (c >= 32U && c < 127U) {
            pb_bytes(b, &c, 1);
        } else if (c == '\t') {
            pb_str(b, "    ");
        } else {
            uint8_t sp = ' ';
            pb_bytes(b, &sp, 1);
        }
    }
}

static void pb_printf(pdf_buf_t *b, const char *fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = wb_vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) {
        if ((uint32_t)n >= sizeof(tmp)) n = (int)sizeof(tmp) - 1;
        pb_bytes(b, tmp, (uint32_t)n);
    }
}

static void fmt_pt100(char *out, size_t sz, uint32_t val100) {
    wb_snprintf(out, sz, "%u.%02u", (unsigned)(val100 / 100U), (unsigned)(val100 % 100U));
}

static const char *pdf_basename(const char *path) {
    if (!path || !path[0]) return "Document";
    const char *base = path;
    for (const char *p = path; *p; p++) {
        if (*p == '/' || *p == '\\' || *p == ':') base = p + 1;
    }
    return base[0] ? base : path;
}

static void get_page_dims(const prn_pdf_opts_t *opts, uint32_t *out_w, uint32_t *out_h) {
    uint32_t w = 595U, h = 842U; /* A4 default */
    if (opts && (opts->paper_size == PRN_PDF_PAPER_LETTER || opts->paper_size == PRN_PDF_PAPER_FANFOLD)) {
        w = 612U;
        h = 792U;
    }
    if (opts && opts->orientation == PRN_PDF_ORIENT_LANDSCAPE) {
        uint32_t t = w; w = h; h = t;
    }
    *out_w = w;
    *out_h = h;
}

const char *prn_pdf_color_label(uint8_t is_mono, uint8_t bpc) {
    if (!is_mono) return "Colour RGB24";
    return (bpc == 1) ? "Mono 1-bit" : "Mono Gray8";
}

/* ==================== PDF 1.4 /RunLengthDecode (PackBits) ==================== */
static int pdf_rle_encode(const uint8_t *src, uint32_t len, uint8_t **out_buf, uint32_t *out_len) {
    pdf_buf_t b;
    pb_init(&b, len / 2U + 64U);
    uint32_t i = 0;
    while (i < len && !b.oom) {
        /* Detect repeat run of length >= 3 (or == 2 when followed by end) */
        uint32_t run = 1;
        while (i + run < len && run < 128U && src[i + run] == src[i]) run++;
        if (run >= 3U) {
            uint8_t hdr[2] = { (uint8_t)(257U - run), src[i] };
            pb_bytes(&b, hdr, 2);
            i += run;
            continue;
        }
        /* Literal run until next repeat run of >= 3 */
        uint32_t lit_start = i;
        uint32_t lit_len = 0;
        while (i < len && lit_len < 128U) {
            uint32_t rr = 1;
            while (i + rr < len && rr < 3U && src[i + rr] == src[i]) rr++;
            if (rr >= 3U) break;
            i++;
            lit_len++;
        }
        uint8_t cnt = (uint8_t)(lit_len - 1U);
        pb_bytes(&b, &cnt, 1);
        pb_bytes(&b, src + lit_start, lit_len);
    }
    uint8_t eod = 128U;
    pb_bytes(&b, &eod, 1);
    if (b.oom) { pb_free(&b); return -1; }
    *out_buf = b.data;
    *out_len = b.len;
    return 0;
}

static int pdf_rle_decode(const uint8_t *src, uint32_t len, uint8_t *dst, uint32_t dcap, uint32_t *out_len) {
    uint32_t sp = 0, dp = 0;
    while (sp < len) {
        uint8_t ctrl = src[sp++];
        if (ctrl == 128U) break;
        if (ctrl < 128U) {
            uint32_t cnt = (uint32_t)ctrl + 1U;
            if (sp + cnt > len || dp + cnt > dcap) return -1;
            wb_memcpy(dst + dp, src + sp, cnt);
            sp += cnt;
            dp += cnt;
        } else {
            uint32_t cnt = 257U - (uint32_t)ctrl;
            if (sp >= len || dp + cnt > dcap) return -1;
            uint8_t v = src[sp++];
            wb_memset(dst + dp, v, cnt);
            dp += cnt;
        }
    }
    if (out_len) *out_len = dp;
    return 0;
}

/* ==================== Colour / Mono Classification ==================== */
static void classify_argb(const ULONG *argb, uint32_t w, uint32_t h, uint8_t color_mode,
                          uint8_t *out_is_mono, uint8_t *out_bpc, uint8_t *out_dither) {
    if (color_mode == PRN_PDF_COLOR_FORCE_RGB) {
        *out_is_mono = 0; *out_bpc = 8; *out_dither = 0; return;
    }
    if (color_mode == PRN_PDF_COLOR_GRAY8) {
        *out_is_mono = 1; *out_bpc = 8; *out_dither = 0; return;
    }
    if (color_mode == PRN_PDF_COLOR_MONO1) {
        *out_is_mono = 1; *out_bpc = 1; *out_dither = 1; return;
    }
    /* AUTO: inspect pixels for chroma and binary B&W */
    int any_color = 0;
    int any_midgray = 0;
    uint32_t total = w * h;
    for (uint32_t i = 0; i < total; i++) {
        uint32_t px = argb[i];
        uint8_t r = (uint8_t)((px >> 16) & 0xFFU);
        uint8_t g = (uint8_t)((px >> 8) & 0xFFU);
        uint8_t b = (uint8_t)(px & 0xFFU);
        if (r != g || g != b) { any_color = 1; break; }
        if (r != 0U && r != 255U) any_midgray = 1;
    }
    if (any_color) {
        *out_is_mono = 0; *out_bpc = 8; *out_dither = 0;
    } else if (!any_midgray) {
        *out_is_mono = 1; *out_bpc = 1; *out_dither = 0;
    } else {
        *out_is_mono = 1; *out_bpc = 8; *out_dither = 0;
    }
}

static uint32_t emit_pdf_trailer(pdf_buf_t *pb, uint32_t *offs, int nobj) {
    uint32_t xref_off = pb->len;
    pb_printf(pb, "xref\n0 %d\n", nobj + 1);
    pb_str(pb, "0000000000 65535 f \n");
    for (int i = 1; i <= nobj; i++) {
        pb_printf(pb, "%010u 00000 n \n", (unsigned)offs[i]);
    }
    pb_printf(pb, "trailer\n<< /Size %d /Root 1 0 R /Info 2 0 R >>\nstartxref\n%u\n%%%%EOF\n",
              nobj + 1, (unsigned)xref_off);
    return pb->len;
}

static void emit_pdf_header(pdf_buf_t *pb) {
    static const uint8_t hdr[] = { '%','P','D','F','-','1','.','4','\n','%',0xE2,0xE3,0xCF,0xD3,'\n' };
    pb_bytes(pb, hdr, (uint32_t)sizeof(hdr));
}

/* Pack ARGB image pixels into RGB24 / Gray8 / Mono1 PDF raster bytes */
static void pack_argb_raster(const ULONG *argb, uint32_t w, uint32_t h,
                             uint8_t is_mono, uint8_t bpc, uint8_t do_dither,
                             uint8_t dither_mode, uint32_t row_bytes, uint8_t *dst) {
    static const uint8_t bayer4[4][4] = {
        {   8, 136,  40, 168 },
        { 200,  72, 232, 104 },
        {  56, 184,  24, 152 },
        { 248, 120, 216,  88 }
    };
    static const uint8_t halftone4[4][4] = {
        { 216, 136, 152, 232 },
        { 120,  24,  40, 168 },
        { 104,  56,   8, 184 },
        { 248, 200,  72,  88 }
    };

    if (!is_mono) {
        uint8_t *dp = dst;
        uint32_t total = w * h;
        for (uint32_t i = 0; i < total; i++) {
            uint32_t px = argb[i];
            *dp++ = (uint8_t)((px >> 16) & 0xFFU);
            *dp++ = (uint8_t)((px >> 8) & 0xFFU);
            *dp++ = (uint8_t)(px & 0xFFU);
        }
    } else if (bpc == 8) {
        uint8_t *dp = dst;
        uint32_t total = w * h;
        for (uint32_t i = 0; i < total; i++) {
            uint32_t px = argb[i];
            uint32_t r = (px >> 16) & 0xFFU;
            uint32_t g = (px >> 8) & 0xFFU;
            uint32_t b = px & 0xFFU;
            *dp++ = (uint8_t)((77U * r + 150U * g + 29U * b + 128U) >> 8);
        }
    } else {
        wb_memset(dst, 0, (size_t)row_bytes * h);
        for (uint32_t y = 0; y < h; y++) {
            uint8_t *drow = dst + y * row_bytes;
            const ULONG *srow = argb + y * w;
            for (uint32_t x = 0; x < w; x++) {
                uint32_t px = srow[x];
                uint32_t r = (px >> 16) & 0xFFU;
                uint32_t g = (px >> 8) & 0xFFU;
                uint32_t b = px & 0xFFU;
                uint32_t lum = (77U * r + 150U * g + 29U * b + 128U) >> 8;
                uint32_t thr = 128U;
                if (do_dither) {
                    if (dither_mode == PRN_PDF_DITHER_THRESHOLD) thr = 128U;
                    else if (dither_mode == PRN_PDF_DITHER_HALFTONE) thr = halftone4[y & 3U][x & 3U];
                    else thr = bayer4[y & 3U][x & 3U];
                }
                if (lum >= thr) drow[x >> 3] |= (uint8_t)(0x80U >> (x & 7U));
            }
        }
    }
}

/* ==================== Build Graphics Raster PDF ==================== */
int prn_pdf_build_image(const ULONG *argb, uint32_t w, uint32_t h,
                        const prn_pdf_opts_t *opts,
                        uint8_t **out_pdf, uint32_t *out_len,
                        prn_pdf_result_t *res) {
    if (!argb || w == 0 || h == 0 || w > 4096U || h > 4096U || !out_pdf || !out_len) return -1;
    uint32_t pw = 595U, ph = 842U;
    uint8_t cmode = opts ? opts->color_mode : PRN_PDF_COLOR_AUTO_RGB;
    uint8_t dither_mode = opts ? opts->dither_mode : PRN_PDF_DITHER_ORDERED;
    uint32_t margin_pt = (opts && opts->margin_pt > 0) ? (uint32_t)opts->margin_pt : PDF_MARGIN_PT;
    if (margin_pt < 12U) margin_pt = 12U;
    if (margin_pt > 90U) margin_pt = 90U;
    uint16_t copies = (opts && opts->copies > 0) ? (uint16_t)opts->copies : 1U;
    if (copies < 1U) copies = 1U;
    if (copies > 5U) copies = 5U;
    const char *raw_title = (opts && opts->title && opts->title[0]) ? opts->title : "AmigaOS68k Graphics";
    get_page_dims(opts, &pw, &ph);

    uint8_t is_mono = 0, bpc = 8, do_dither = 0;
    classify_argb(argb, w, h, cmode, &is_mono, &bpc, &do_dither);

    uint32_t row_bytes = 0;
    if (!is_mono) row_bytes = w * 3U;
    else if (bpc == 8) row_bytes = w;
    else row_bytes = (w + 7U) >> 3;

    uint32_t raw_sz = row_bytes * h;
    uint8_t *raw = NULL;
    uint8_t *comp = NULL;
    uint8_t *stream_data = NULL;
    uint32_t stream_len = raw_sz;
    uint8_t compressed = 0;

    if (raw_sz <= 1048576U) {
        raw = (uint8_t *)wb_malloc(raw_sz);
        if (!raw) return -1;
        pack_argb_raster(argb, w, h, is_mono, bpc, do_dither, dither_mode, row_bytes, raw);
        if (pdf_rle_encode(raw, raw_sz, &comp, &stream_len) == 0 && comp && stream_len < (raw_sz * 9U) / 10U) {
            stream_data = comp;
            compressed = 1;
            wb_free(raw);
            raw = NULL;
        } else {
            if (comp) { wb_free(comp); comp = NULL; }
            stream_data = raw;
            stream_len = raw_sz;
        }
    }

    /* Aspect-preserving fit inside margins (in hundredths of a point) */
    uint32_t avail_w100 = (pw - 2U * margin_pt) * 100U;
    uint32_t avail_h100 = (ph - 2U * margin_pt - PDF_FOOTER_PT) * 100U;
    uint32_t draw_w100 = avail_w100;
    uint32_t draw_h100 = (uint32_t)(((uint64_t)avail_w100 * h) / w);
    if (draw_h100 > avail_h100) {
        draw_h100 = avail_h100;
        draw_w100 = (uint32_t)(((uint64_t)avail_h100 * w) / h);
    }
    uint32_t ox100 = margin_pt * 100U + (avail_w100 - draw_w100) / 2U;
    uint32_t oy100 = (margin_pt + PDF_FOOTER_PT) * 100U + (avail_h100 - draw_h100) / 2U;

    char dw_s[24], dh_s[24], ox_s[24], oy_s[24];
    fmt_pt100(dw_s, sizeof(dw_s), draw_w100);
    fmt_pt100(dh_s, sizeof(dh_s), draw_h100);
    fmt_pt100(ox_s, sizeof(ox_s), ox100);
    fmt_pt100(oy_s, sizeof(oy_s), oy100);

    pdf_buf_t content;
    pb_init(&content, 512U);
    if (is_mono) {
        pb_printf(&content, "q 1 g 0 0 %u %u re f Q\n", (unsigned)pw, (unsigned)ph);
    } else {
        pb_printf(&content, "q 1 1 1 rg 0 0 %u %u re f Q\n", (unsigned)pw, (unsigned)ph);
    }
    pb_printf(&content, "q %s 0 0 %s %s %s cm /Im0 Do Q\n", dw_s, dh_s, ox_s, oy_s);
    if (is_mono) {
        pb_printf(&content, "q 0.5 w 0.35 G %s %s %s %s re S Q\n", ox_s, oy_s, dw_s, dh_s);
        pb_printf(&content, "BT /F1 8 Tf 0.25 g %u 20 Td (", (unsigned)margin_pt);
    } else {
        pb_printf(&content, "q 0.5 w 0.35 0.38 0.42 RG %s %s %s %s re S Q\n", ox_s, oy_s, dw_s, dh_s);
        pb_printf(&content, "BT /F1 8 Tf 0.17 0.30 0.49 rg %u 20 Td (", (unsigned)margin_pt);
    }
    char caption[192];
    wb_snprintf(caption, sizeof(caption), "%s | %ux%u | %s | AmigaOS68k",
                pdf_basename(raw_title), (unsigned)w, (unsigned)h, prn_pdf_color_label(is_mono, bpc));
    pb_escaped(&content, caption, 160U);
    pb_str(&content, ") Tj ET\n");

    pdf_buf_t pb;
    pb_init(&pb, stream_len + content.len + 1024U + (uint32_t)copies * 256U);
    uint32_t offs[16];
    wb_memset(offs, 0, sizeof(offs));
    emit_pdf_header(&pb);

    offs[1] = pb.len;
    pb_str(&pb, "1 0 obj\n<< /Type /Catalog /Pages 3 0 R >>\nendobj\n");

    offs[2] = pb.len;
    pb_str(&pb, "2 0 obj\n<< /Producer (AmigaOS68k Graphics PDF Printer 1.0) /Creator (printer.device 40.2) /Title (");
    pb_escaped(&pb, pdf_basename(raw_title), 80U);
    pb_str(&pb, ") >>\nendobj\n");

    /* Pages object references Page 1 at 4 0 R, plus optional extra copies at 8.. */
    offs[3] = pb.len;
    pb_str(&pb, "3 0 obj\n<< /Type /Pages /Kids [4 0 R");
    for (uint16_t c = 1; c < copies; c++) {
        pb_printf(&pb, " %u 0 R", (unsigned)(7U + c));
    }
    pb_printf(&pb, "] /Count %u >>\nendobj\n", (unsigned)copies);

    offs[4] = pb.len;
    pb_printf(&pb,
              "4 0 obj\n<< /Type /Page /Parent 3 0 R /MediaBox [0 0 %u %u] "
              "/Resources << /XObject << /Im0 5 0 R >> /Font << /F1 6 0 R >> >> "
              "/Contents 7 0 R >>\nendobj\n",
              (unsigned)pw, (unsigned)ph);

    offs[5] = pb.len;
    pb_printf(&pb,
              "5 0 obj\n<< /Type /XObject /Subtype /Image /Width %u /Height %u "
              "/ColorSpace %s /BitsPerComponent %u%s /Length %u >>\nstream\n",
              (unsigned)w, (unsigned)h,
              is_mono ? "/DeviceGray" : "/DeviceRGB",
              (unsigned)bpc,
              compressed ? " /Filter /RunLengthDecode" : "",
              (unsigned)stream_len);
    if (stream_data) {
        pb_bytes(&pb, stream_data, stream_len);
    } else if (pb_reserve(&pb, raw_sz) == 0) {
        pack_argb_raster(argb, w, h, is_mono, bpc, do_dither, dither_mode, row_bytes, pb.data + pb.len);
        pb.len += raw_sz;
    }
    pb_str(&pb, "\nendstream\nendobj\n");

    offs[6] = pb.len;
    pb_str(&pb, "6 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n");

    offs[7] = pb.len;
    pb_printf(&pb, "7 0 obj\n<< /Length %u >>\nstream\n", (unsigned)content.len);
    pb_bytes(&pb, content.data, content.len);
    pb_str(&pb, "endstream\nendobj\n");

    for (uint16_t c = 1; c < copies; c++) {
        uint32_t oid = 7U + c;
        offs[oid] = pb.len;
        pb_printf(&pb,
                  "%u 0 obj\n<< /Type /Page /Parent 3 0 R /MediaBox [0 0 %u %u] "
                  "/Resources << /XObject << /Im0 5 0 R >> /Font << /F1 6 0 R >> >> "
                  "/Contents 7 0 R >>\nendobj\n",
                  (unsigned)oid, (unsigned)pw, (unsigned)ph);
    }

    emit_pdf_trailer(&pb, offs, 7 + (int)(copies - 1U));

    pb_free(&content);
    if (comp) wb_free(comp);
    if (raw) wb_free(raw);

    if (pb.oom) { pb_free(&pb); return -1; }
    *out_pdf = pb.data;
    *out_len = pb.len;
    if (res) {
        wb_memset(res, 0, sizeof(*res));
        res->pdf_bytes = pb.len;
        res->page_w_pt = pw;
        res->page_h_pt = ph;
        res->img_w = w;
        res->img_h = h;
        res->is_mono = is_mono;
        res->bpc = bpc;
        res->is_text = 0;
        res->compressed = compressed;
        res->pages = copies;
        wb_strncpy(res->title, pdf_basename(raw_title), sizeof(res->title) - 1);
    }
    return 0;
}

/* ==================== Build Multi-Page Text PDF ==================== */
int prn_pdf_build_text(const char *text, uint32_t len,
                       const prn_pdf_opts_t *opts,
                       uint8_t **out_pdf, uint32_t *out_len,
                       prn_pdf_result_t *res) {
    if (!text || !out_pdf || !out_len) return -1;
    uint32_t pw = 595U, ph = 842U;
    uint8_t cmode = opts ? opts->color_mode : PRN_PDF_COLOR_AUTO_RGB;
    uint8_t is_mono = (cmode == PRN_PDF_COLOR_GRAY8 || cmode == PRN_PDF_COLOR_MONO1) ? 1U : 0U;
    uint8_t bpc = (cmode == PRN_PDF_COLOR_MONO1) ? 1U : 8U;
    uint8_t landscape = (opts && opts->orientation == PRN_PDF_ORIENT_LANDSCAPE) ? 1U : 0U;
    const char *raw_title = (opts && opts->title && opts->title[0]) ? opts->title : "Text Document";
    get_page_dims(opts, &pw, &ph);

    uint32_t max_cols = landscape ? 116U : 86U;
    uint32_t lines_per_page = landscape ? 38U : 56U;

    /* Wrap text into fixed array of lines (up to PDF_MAX_PAGES * lines_per_page) */
    uint32_t max_lines = PDF_MAX_PAGES * lines_per_page;
    char *line_store = (char *)wb_zalloc(max_lines * 120U);
    if (!line_store) return -1;

    uint32_t nlines = 0;
    uint32_t pos = 0;
    while (pos < len && nlines < max_lines) {
        char *dst = line_store + (size_t)nlines * 120U;
        uint32_t col = 0;
        while (pos < len) {
            char c = text[pos];
            if (c == '\r') { pos++; continue; }
            if (c == '\n') { pos++; break; }
            if (c == '\t') {
                uint32_t sp = 4U - (col & 3U);
                if (col + sp > max_cols) break;
                while (sp--) dst[col++] = ' ';
                pos++;
                continue;
            }
            if (col >= max_cols) break;
            dst[col++] = (c >= 32 && c < 127) ? c : ' ';
            pos++;
        }
        dst[col] = '\0';
        nlines++;
    }
    if (nlines == 0) nlines = 1;

    uint16_t npages = (uint16_t)((nlines + lines_per_page - 1U) / lines_per_page);
    if (npages > PDF_MAX_PAGES) npages = PDF_MAX_PAGES;

    pdf_buf_t pb;
    pb_init(&pb, 2048U + len * 2U);
    uint32_t offs[PDF_MAX_OBJS];
    wb_memset(offs, 0, sizeof(offs));
    emit_pdf_header(&pb);

    offs[1] = pb.len;
    pb_str(&pb, "1 0 obj\n<< /Type /Catalog /Pages 3 0 R >>\nendobj\n");

    offs[2] = pb.len;
    pb_str(&pb, "2 0 obj\n<< /Producer (AmigaOS68k Graphics PDF Printer 1.0) /Creator (printer.device 40.2) /Title (");
    pb_escaped(&pb, pdf_basename(raw_title), 80U);
    pb_str(&pb, ") >>\nendobj\n");

    offs[3] = pb.len;
    pb_str(&pb, "3 0 obj\n<< /Type /Pages /Kids [");
    for (uint16_t p = 0; p < npages; p++) {
        if (p > 0) pb_str(&pb, " ");
        pb_printf(&pb, "%u 0 R", (unsigned)(6U + p * 2U));
    }
    pb_printf(&pb, "] /Count %u >>\nendobj\n", (unsigned)npages);

    offs[4] = pb.len;
    pb_str(&pb, "4 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Courier >>\nendobj\n");

    offs[5] = pb.len;
    pb_str(&pb, "5 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>\nendobj\n");

    pdf_buf_t content;
    for (uint16_t p = 0; p < npages; p++) {
        uint32_t page_obj = 6U + (uint32_t)p * 2U;
        uint32_t cont_obj = page_obj + 1U;
        pb_init(&content, 2048U);

        /* White background */
        if (is_mono) pb_printf(&content, "q 1 g 0 0 %u %u re f Q\n", (unsigned)pw, (unsigned)ph);
        else         pb_printf(&content, "q 1 1 1 rg 0 0 %u %u re f Q\n", (unsigned)pw, (unsigned)ph);

        uint32_t text_top = ph - 48U;
        if (p == 0) {
            uint32_t ban_y = ph - 66U;
            if (is_mono) pb_printf(&content, "q 0.18 g 36 %u %u 28 re f Q\n", (unsigned)ban_y, (unsigned)(pw - 72U));
            else         pb_printf(&content, "q 0.17 0.30 0.49 rg 36 %u %u 28 re f Q\n", (unsigned)ban_y, (unsigned)(pw - 72U));
            pb_printf(&content, "BT /F2 12 Tf %s 46 %u Td (", is_mono ? "1 g" : "1 1 1 rg", (unsigned)(ban_y + 10U));
            pb_escaped(&content, pdf_basename(raw_title), 72U);
            pb_str(&content, ") Tj ET\n");
            text_top = ban_y - 22U;
        }

        /* Body lines in /Courier 10pt, 12pt leading */
        pb_printf(&content, "BT /F1 10 Tf %s 36 %u Td\n", is_mono ? "0 g" : "0.06 0.08 0.12 rg", (unsigned)text_top);
        uint32_t first = (uint32_t)p * lines_per_page;
        for (uint32_t row = 0; row < lines_per_page && (first + row) < nlines; row++) {
            const char *ln = line_store + (size_t)(first + row) * 120U;
            if (row > 0) pb_str(&content, "0 -12 Td\n");
            pb_str(&content, "(");
            pb_escaped(&content, ln, 118U);
            pb_str(&content, ") Tj\n");
        }
        pb_str(&content, "ET\n");

        /* Footer */
        if (is_mono) pb_printf(&content, "BT /F1 8 Tf 0.30 g 36 22 Td (");
        else         pb_printf(&content, "BT /F1 8 Tf 0.17 0.30 0.49 rg 36 22 Td (");
        char ftr[128];
        wb_snprintf(ftr, sizeof(ftr), "Page %u / %u | %s | AmigaOS68k printer.device",
                    (unsigned)(p + 1U), (unsigned)npages, prn_pdf_color_label(is_mono, bpc));
        pb_escaped(&content, ftr, 120U);
        pb_str(&content, ") Tj ET\n");

        offs[page_obj] = pb.len;
        pb_printf(&pb,
                  "%u 0 obj\n<< /Type /Page /Parent 3 0 R /MediaBox [0 0 %u %u] "
                  "/Resources << /Font << /F1 4 0 R /F2 5 0 R >> >> /Contents %u 0 R >>\nendobj\n",
                  (unsigned)page_obj, (unsigned)pw, (unsigned)ph, (unsigned)cont_obj);

        offs[cont_obj] = pb.len;
        pb_printf(&pb, "%u 0 obj\n<< /Length %u >>\nstream\n", (unsigned)cont_obj, (unsigned)content.len);
        pb_bytes(&pb, content.data, content.len);
        pb_str(&pb, "endstream\nendobj\n");
        pb_free(&content);
    }

    wb_free(line_store);
    emit_pdf_trailer(&pb, offs, 5 + (int)npages * 2);

    if (pb.oom) { pb_free(&pb); return -1; }
    *out_pdf = pb.data;
    *out_len = pb.len;
    if (res) {
        wb_memset(res, 0, sizeof(*res));
        res->pdf_bytes = pb.len;
        res->page_w_pt = pw;
        res->page_h_pt = ph;
        res->is_mono = is_mono;
        res->bpc = bpc;
        res->is_text = 1;
        res->compressed = 0;
        res->pages = npages;
        wb_strncpy(res->title, pdf_basename(raw_title), sizeof(res->title) - 1);
    }
    return 0;
}

/* ==================== Netpbm P6/P5 Helper ==================== */
static int pnm_next_uint(const uint8_t *d, uint32_t len, uint32_t *pos, uint32_t *out) {
    while (*pos < len) {
        uint8_t c = d[*pos];
        if (c == '#') {
            while (*pos < len && d[*pos] != '\n') (*pos)++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { (*pos)++; continue; }
        break;
    }
    if (*pos >= len || d[*pos] < '0' || d[*pos] > '9') return -1;
    uint32_t v = 0;
    while (*pos < len && d[*pos] >= '0' && d[*pos] <= '9') {
        v = v * 10U + (uint32_t)(d[*pos] - '0');
        (*pos)++;
    }
    *out = v;
    return 0;
}

static int try_decode_pnm(const uint8_t *d, uint32_t len, ULONG **out_argb, uint32_t *out_w, uint32_t *out_h) {
    if (!d || len < 9 || d[0] != 'P' || (d[1] != '6' && d[1] != '5')) return -1;
    if (d[2] != '\n' && d[2] != ' ' && d[2] != '\t' && d[2] != '\r') return -1;
    int is_rgb = (d[1] == '6');
    uint32_t pos = 2, w = 0, h = 0, maxv = 0;
    if (pnm_next_uint(d, len, &pos, &w) != 0 ||
        pnm_next_uint(d, len, &pos, &h) != 0 ||
        pnm_next_uint(d, len, &pos, &maxv) != 0) return -1;
    if (w == 0 || h == 0 || w > 2048U || h > 2048U || maxv == 0 || maxv > 255U) return -1;
    if (pos >= len || (d[pos] != '\n' && d[pos] != ' ' && d[pos] != '\r' && d[pos] != '\t')) return -1;
    pos++;
    uint32_t need = w * h * (is_rgb ? 3U : 1U);
    if (pos + need > len) return -1;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;
    const uint8_t *sp = d + pos;
    uint32_t total = w * h;
    for (uint32_t i = 0; i < total; i++) {
        if (is_rgb) {
            px[i] = 0xFF000000U | ((ULONG)sp[i * 3U] << 16) | ((ULONG)sp[i * 3U + 1U] << 8) | sp[i * 3U + 2U];
        } else {
            ULONG g = sp[i];
            px[i] = 0xFF000000U | (g << 16) | (g << 8) | g;
        }
    }
    *out_argb = px;
    *out_w = w;
    *out_h = h;
    return 0;
}

/* ==================== High-Level Print File to Named PDF ==================== */
int prn_pdf_print_file(const char *src_path, const uint8_t *raw_data, uint32_t raw_len,
                       const char *out_pdf_path, const prn_pdf_opts_t *opts,
                       prn_pdf_result_t *res) {
    if (!out_pdf_path || !out_pdf_path[0]) return -1;
    uint8_t *owned = NULL;
    const uint8_t *data = raw_data;
    uint32_t len = raw_len;
    if (!data) {
        if (!src_path || !src_path[0]) return -1;
        if (wb_file_read_all(src_path, &owned, &len) != 0) return -1;
        data = owned;
    }

    prn_pdf_opts_t local_opts;
    if (opts) local_opts = *opts;
    else { wb_memset(&local_opts, 0, sizeof(local_opts)); local_opts.quality = 1; }
    if (!local_opts.title || !local_opts.title[0]) local_opts.title = pdf_basename(src_path);

    uint8_t *pdf = NULL;
    uint32_t pdf_len = 0;
    int rc = -1;

    ULONG *pnm_px = NULL;
    uint32_t pnm_w = 0, pnm_h = 0;
    if (try_decode_pnm(data, len, &pnm_px, &pnm_w, &pnm_h) == 0) {
        rc = prn_pdf_build_image(pnm_px, pnm_w, pnm_h, &local_opts, &pdf, &pdf_len, res);
        wb_free(pnm_px);
    } else {
        dt_object_t *dto = dt_open_memory(src_path ? src_path : "document", data, len);
        if (dto) {
            if ((dto->dt_GroupID == GID_PICTURE || dto->dt_GroupID == GID_ANIMATION) &&
                dto->pic_argb && dto->pic_w && dto->pic_h) {
                rc = prn_pdf_build_image(dto->pic_argb, dto->pic_w, dto->pic_h, &local_opts, &pdf, &pdf_len, res);
            } else if (dto->text_buf) {
                rc = prn_pdf_build_text(dto->text_buf, dto->text_len, &local_opts, &pdf, &pdf_len, res);
            }
            DisposeDTObject(dto);
        } else {
            rc = prn_pdf_build_text((const char *)data, len, &local_opts, &pdf, &pdf_len, res);
        }
    }

    if (owned) wb_free(owned);
    if (rc != 0 || !pdf) return -1;

    int wrc = wb_file_write_all(out_pdf_path, pdf, pdf_len);
    wb_free(pdf);
    return wrc;
}

/* ==================== PDF Inspector & Preview Decoder ==================== */
static const uint8_t *find_tok(const uint8_t *hay, uint32_t hlen, const char *needle) {
    uint32_t nlen = (uint32_t)wb_strlen(needle);
    if (nlen == 0 || hlen < nlen) return NULL;
    for (uint32_t i = 0; i <= hlen - nlen; i++) {
        if (hay[i] == (uint8_t)needle[0] && wb_memcmp(hay + i, needle, nlen) == 0) {
            return hay + i;
        }
    }
    return NULL;
}

static uint32_t parse_uint_after(const uint8_t *p, const uint8_t *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    uint32_t v = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        v = v * 10U + (uint32_t)(*p - '0');
        p++;
    }
    return v;
}

int prn_pdf_inspect(const uint8_t *pdf, uint32_t len, prn_pdf_result_t *out_info) {
    if (!pdf || len < 16 || wb_memcmp(pdf, "%PDF-", 5) != 0) return -1;
    if (!out_info) return 0;
    wb_memset(out_info, 0, sizeof(*out_info));
    out_info->pdf_bytes = len;
    out_info->page_w_pt = 595U;
    out_info->page_h_pt = 842U;
    out_info->pages = 1;
    out_info->bpc = 8;

    const uint8_t *end = pdf + len;
    const uint8_t *mb = find_tok(pdf, len, "/MediaBox [");
    if (mb) {
        const uint8_t *p = mb + 11;
        (void)parse_uint_after(p, end);
        while (p < end && *p == ' ') p++;
        while (p < end && *p >= '0' && *p <= '9') p++;
        while (p < end && *p == ' ') p++;
        while (p < end && *p >= '0' && *p <= '9') p++;
        while (p < end && *p == ' ') p++;
        uint32_t pw = parse_uint_after(p, end);
        while (p < end && *p >= '0' && *p <= '9') p++;
        uint32_t ph = parse_uint_after(p, end);
        if (pw > 0 && ph > 0) { out_info->page_w_pt = pw; out_info->page_h_pt = ph; }
    }
    const uint8_t *cnt = find_tok(pdf, len, "/Count ");
    if (cnt) {
        uint32_t c = parse_uint_after(cnt + 7, end);
        if (c > 0 && c < 10000U) out_info->pages = (uint16_t)c;
    }
    const uint8_t *ttl = find_tok(pdf, len, "/Title (");
    if (ttl) {
        const uint8_t *p = ttl + 8;
        uint32_t o = 0;
        while (p < end && *p != ')' && o + 1U < sizeof(out_info->title)) {
            if (*p == '\\' && p + 1 < end) p++;
            out_info->title[o++] = (char)*p++;
        }
        out_info->title[o] = '\0';
    }
    const uint8_t *img = find_tok(pdf, len, "/Subtype /Image");
    if (img) {
        uint32_t rem = (uint32_t)(end - img);
        if (rem > 512U) rem = 512U;
        out_info->is_text = 0;
        const uint8_t *pw = find_tok(img, rem, "/Width ");
        const uint8_t *ph = find_tok(img, rem, "/Height ");
        const uint8_t *bpc = find_tok(img, rem, "/BitsPerComponent ");
        if (pw) out_info->img_w = parse_uint_after(pw + 7, end);
        if (ph) out_info->img_h = parse_uint_after(ph + 8, end);
        if (bpc) out_info->bpc = (uint8_t)parse_uint_after(bpc + 18, end);
        out_info->is_mono = find_tok(img, rem, "/DeviceGray") ? 1U : 0U;
        out_info->compressed = find_tok(img, rem, "/RunLengthDecode") ? 1U : 0U;
    } else {
        out_info->is_text = 1;
        out_info->is_mono = find_tok(pdf, len, "0 g ") ? 1U : 0U;
        out_info->bpc = 8;
    }
    return 0;
}

int prn_pdf_decode_preview(const uint8_t *pdf, uint32_t len,
                           prn_pdf_result_t *out_info,
                           ULONG **out_argb, uint32_t *out_w, uint32_t *out_h,
                           char **out_text, uint32_t *out_text_len) {
    if (out_argb) *out_argb = NULL;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (out_text) *out_text = NULL;
    if (out_text_len) *out_text_len = 0;

    prn_pdf_result_t info;
    if (prn_pdf_inspect(pdf, len, &info) != 0) return -1;
    if (out_info) *out_info = info;

    const uint8_t *end = pdf + len;
    if (!info.is_text && info.img_w > 0 && info.img_h > 0 &&
        info.img_w <= 2048U && info.img_h <= 2048U && out_argb) {
        const uint8_t *img = find_tok(pdf, len, "/Subtype /Image");
        if (!img) return -1;
        uint32_t hdr_rem = (uint32_t)(end - img);
        if (hdr_rem > 512U) hdr_rem = 512U;
        const uint8_t *lp = find_tok(img, hdr_rem, "/Length ");
        const uint8_t *sp = find_tok(img, hdr_rem, "stream");
        if (!lp || !sp) return -1;
        uint32_t slen = parse_uint_after(lp + 8, end);
        sp += 6;
        if (sp < end && *sp == '\r') sp++;
        if (sp < end && *sp == '\n') sp++;
        if (slen == 0 || sp + slen > end) return -1;

        uint32_t row_bytes = info.is_mono
            ? ((info.bpc == 1) ? ((info.img_w + 7U) >> 3) : info.img_w)
            : (info.img_w * 3U);
        uint32_t raw_sz = row_bytes * info.img_h;
        uint8_t *raw = NULL;
        const uint8_t *pix = sp;
        if (info.compressed) {
            raw = (uint8_t *)wb_malloc(raw_sz);
            if (!raw) return -1;
            uint32_t dec_len = 0;
            if (pdf_rle_decode(sp, slen, raw, raw_sz, &dec_len) != 0 || dec_len < raw_sz) {
                wb_free(raw);
                return -1;
            }
            pix = raw;
        } else if (slen < raw_sz) {
            return -1;
        }

        ULONG *argb = (ULONG *)wb_malloc((size_t)info.img_w * (size_t)info.img_h * 4U);
        if (!argb) { if (raw) wb_free(raw); return -1; }
        uint32_t total = info.img_w * info.img_h;
        if (!info.is_mono) {
            for (uint32_t i = 0; i < total; i++) {
                argb[i] = 0xFF000000U | ((ULONG)pix[i * 3U] << 16) |
                          ((ULONG)pix[i * 3U + 1U] << 8) | pix[i * 3U + 2U];
            }
        } else if (info.bpc == 8) {
            for (uint32_t i = 0; i < total; i++) {
                ULONG g = pix[i];
                argb[i] = 0xFF000000U | (g << 16) | (g << 8) | g;
            }
        } else {
            for (uint32_t y = 0; y < info.img_h; y++) {
                const uint8_t *srow = pix + y * row_bytes;
                ULONG *drow = argb + y * info.img_w;
                for (uint32_t x = 0; x < info.img_w; x++) {
                    int bit = (srow[x >> 3] & (0x80U >> (x & 7U))) != 0;
                    drow[x] = bit ? 0xFFFFFFFFU : 0xFF000000U;
                }
            }
        }
        if (raw) wb_free(raw);
        *out_argb = argb;
        if (out_w) *out_w = info.img_w;
        if (out_h) *out_h = info.img_h;
        return 0;
    }

    if (out_text) {
        pdf_buf_t tb;
        pb_init(&tb, 1024U);
        const uint8_t *cur = pdf;
        while (cur < end && tb.len < 65536U) {
            const uint8_t *st = find_tok(cur, (uint32_t)(end - cur), "stream");
            if (!st) break;
            st += 6;
            if (st < end && *st == '\r') st++;
            if (st < end && *st == '\n') st++;
            const uint8_t *es = find_tok(st, (uint32_t)(end - st), "endstream");
            if (!es) break;
            const uint8_t *p = st;
            while (p < es) {
                if (*p == '(') {
                    p++;
                    uint32_t start_len = tb.len;
                    while (p < es && *p != ')') {
                        uint8_t c = *p++;
                        if (c == '\\' && p < es) c = *p++;
                        if (c >= 32U && c < 127U) pb_bytes(&tb, &c, 1);
                    }
                    if (p < es && *p == ')') p++;
                    /* Skip footer/empty? Keep if followed by Tj */
                    while (p < es && (*p == ' ' || *p == '\t')) p++;
                    if (p + 2 <= es && p[0] == 'T' && p[1] == 'j') {
                        uint8_t nl = '\n';
                        pb_bytes(&tb, &nl, 1);
                        p += 2;
                    } else {
                        tb.len = start_len;
                    }
                } else {
                    p++;
                }
            }
            cur = es + 9;
        }
        uint8_t z = 0;
        pb_bytes(&tb, &z, 1);
        if (tb.oom) { pb_free(&tb); return -1; }
        *out_text = (char *)tb.data;
        if (out_text_len) *out_text_len = tb.len - 1U;
    }
    return 0;
}

/* ==================== Calibration Test Page Generator ==================== */
static void tp_rect(ULONG *px, uint32_t w, uint32_t h, int x0, int y0, int x1, int y1, ULONG col) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)w) x1 = (int)w;
    if (y1 > (int)h) y1 = (int)h;
    for (int y = y0; y < y1; y++) {
        ULONG *row = px + (uint32_t)y * w;
        for (int x = x0; x < x1; x++) row[x] = col;
    }
}

static void tp_border(ULONG *px, uint32_t w, uint32_t h, int x0, int y0, int x1, int y1, int t, ULONG col) {
    tp_rect(px, w, h, x0, y0, x1, y0 + t, col);
    tp_rect(px, w, h, x0, y1 - t, x1, y1, col);
    tp_rect(px, w, h, x0, y0, x0 + t, y1, col);
    tp_rect(px, w, h, x1 - t, y0, x1, y1, col);
}

static void tp_line(ULONG *px, uint32_t w, uint32_t h, int x0, int y0, int x1, int y1, ULONG col) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        if (x0 >= 0 && x0 < (int)w && y0 >= 0 && y0 < (int)h) px[(uint32_t)y0 * w + (uint32_t)x0] = col;
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

int prn_pdf_build_testpage_argb(ULONG **out_argb, uint32_t *out_w, uint32_t *out_h) {
    const uint32_t w = 320U, h = 240U;
    if (!out_argb || !out_w || !out_h) return -1;
    ULONG *px = (ULONG *)wb_malloc((size_t)w * (size_t)h * 4U);
    if (!px) return -1;

    /* White paper + outer registration frame */
    tp_rect(px, w, h, 0, 0, (int)w, (int)h, 0xFFFFFFFFU);
    tp_border(px, w, h, 4, 4, (int)w - 4, (int)h - 4, 2, 0xFF101820U);

    /* Header bar */
    tp_rect(px, w, h, 10, 10, (int)w - 10, 34, 0xFF2B4C7EU);
    tp_rect(px, w, h, 16, 16, 30, 28, 0xFFE84030U);
    tp_rect(px, w, h, 34, 16, 48, 28, 0xFF40B858U);
    tp_rect(px, w, h, 52, 16, 66, 28, 0xFF2288EEU);
    tp_rect(px, w, h, 70, 16, 84, 28, 0xFFFFD020U);

    /* RGB + CMY colour calibration bars */
    static const ULONG bars[8] = {
        0xFFE6302AU, 0xFF2AB84AU, 0xFF2266E6U, 0xFF00C0D8U,
        0xFFD828B8U, 0xFFF2C818U, 0xFF202020U, 0xFF888888U
    };
    for (int i = 0; i < 8; i++) {
        int bx = 12 + i * 37;
        tp_rect(px, w, h, bx, 44, bx + 35, 92, bars[i]);
        tp_border(px, w, h, bx, 44, bx + 35, 92, 1, 0xFF000000U);
    }

    /* 16-step grayscale ramp */
    for (int i = 0; i < 16; i++) {
        ULONG g = (ULONG)(i * 255 / 15);
        ULONG c = 0xFF000000U | (g << 16) | (g << 8) | g;
        int gx = 12 + i * 18;
        tp_rect(px, w, h, gx, 102, gx + 18, 134, c);
    }
    tp_border(px, w, h, 12, 102, 300, 134, 1, 0xFF000000U);

    /* Fine 1-bit checkerboard (left) */
    for (int y = 146; y < 218; y++) {
        for (int x = 12; x < 104; x++) {
            int chk = (((x - 12) / 4) + ((y - 146) / 4)) & 1;
            px[(uint32_t)y * w + (uint32_t)x] = chk ? 0xFF000000U : 0xFFFFFFFFU;
        }
    }
    tp_border(px, w, h, 12, 146, 104, 218, 1, 0xFF000000U);

    /* Diagonal resolution fan (center) */
    tp_border(px, w, h, 114, 146, 206, 218, 1, 0xFF000000U);
    for (int i = 0; i <= 8; i++) {
        int x1 = 114 + i * 11;
        tp_line(px, w, h, 114, 217, x1, 146, 0xFF101010U);
        tp_line(px, w, h, 205, 146, x1, 217, 0xFF505050U);
    }

    /* Concentric target rings (right) */
    tp_border(px, w, h, 216, 146, 308, 218, 1, 0xFF000000U);
    int cx = 262, cy = 182;
    for (int y = 147; y < 217; y++) {
        for (int x = 217; x < 307; x++) {
            int dx = x - cx, dy = y - cy;
            int d2 = dx * dx + dy * dy;
            if ((d2 >= 784 && d2 <= 900) || (d2 >= 361 && d2 <= 441) || (d2 >= 100 && d2 <= 144) || d2 <= 16) {
                px[(uint32_t)y * w + (uint32_t)x] = 0xFF000000U;
            }
        }
    }
    tp_line(px, w, h, cx - 36, cy, cx + 36, cy, 0xFFCC2020U);
    tp_line(px, w, h, cx, cy - 32, cx, cy + 32, 0xFF2050CCU);

    /* Bottom corner registration ticks */
    tp_rect(px, w, h, 12, 224, 308, 228, 0xFF2B4C7EU);

    *out_argb = px;
    *out_w = w;
    *out_h = h;
    return 0;
}

int prn_pdf_print_testpage(const char *out_pdf_path, const prn_pdf_opts_t *opts,
                           prn_pdf_result_t *res) {
    if (!out_pdf_path || !out_pdf_path[0]) return -1;
    ULONG *px = NULL;
    uint32_t w = 0, h = 0;
    if (prn_pdf_build_testpage_argb(&px, &w, &h) != 0) return -1;

    prn_pdf_opts_t local_opts;
    if (opts) local_opts = *opts;
    else { wb_memset(&local_opts, 0, sizeof(local_opts)); local_opts.quality = 1; }
    if (!local_opts.title || !local_opts.title[0]) local_opts.title = "Printer Test Page";

    uint8_t *pdf = NULL;
    uint32_t pdf_len = 0;
    int rc = prn_pdf_build_image(px, w, h, &local_opts, &pdf, &pdf_len, res);
    wb_free(px);
    if (rc != 0 || !pdf) return -1;
    int wrc = wb_file_write_all(out_pdf_path, pdf, pdf_len);
    wb_free(pdf);
    return wrc;
}
