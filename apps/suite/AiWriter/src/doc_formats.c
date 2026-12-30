#include "fw.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Dynamic String Buffer ==================== */
typedef struct DfBuf {
    char  *data;
    size_t len;
    size_t cap;
} DfBuf;

static int dfb_reserve(DfBuf *b, size_t add)
{
    size_t nc;
    char *nd;
    if (b->len + add + 1 <= b->cap) return 1;
    nc = b->cap ? b->cap : 4096;
    while (nc < b->len + add + 1) nc *= 2;
    nd = (char *)realloc(b->data, nc);
    if (!nd) return 0;
    b->data = nd;
    b->cap = nc;
    return 1;
}

static void dfb_bytes(DfBuf *b, const char *s, size_t n)
{
    if (!s || n == 0 || !dfb_reserve(b, n)) return;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void dfb_ch(DfBuf *b, char c) { dfb_bytes(b, &c, 1); }
static void dfb_str(DfBuf *b, const char *s) { if (s) dfb_bytes(b, s, strlen(s)); }

static void dfb_printf(DfBuf *b, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n < sizeof(tmp)) {
        dfb_bytes(b, tmp, (size_t)n);
    } else {
        char *big = (char *)malloc((size_t)n + 1);
        if (!big) return;
        va_start(ap, fmt);
        vsnprintf(big, (size_t)n + 1, fmt, ap);
        va_end(ap);
        dfb_bytes(b, big, (size_t)n);
        free(big);
    }
}

static void dfb_free(DfBuf *b)
{
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static uint8_t *read_entire_file(const char *path, size_t *out_len, size_t max_len)
{
    FILE *fp;
    long sz;
    uint8_t *buf;
    if (!path || !out_len) return NULL;
    *out_len = 0;
    fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0 || (size_t)sz > max_len) { fclose(fp); return NULL; }
    buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    buf[sz] = '\0';
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

static int write_entire_file(const char *path, const void *buf, size_t len, char *err, size_t errcap)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        return 0;
    }
    if (len > 0 && fwrite(buf, 1, len, fp) != len) {
        if (err && errcap) snprintf(err, errcap, "Write error on %s", path);
        fclose(fp);
        return 0;
    }
    fclose(fp);
    return 1;
}

/* ==================== Shared Text & Color Helpers ==================== */
static void append_uni_cp(char *out, size_t out_cap, size_t *oi, uint32_t cp)
{
    if (*oi + 1 >= out_cap) return;
    if (cp == 0) return;
    if (cp == 0x2018 || cp == 0x2019) out[(*oi)++] = '\'';
    else if (cp == 0x201C || cp == 0x201D) out[(*oi)++] = '"';
    else if (cp == 0x2013 || cp == 0x2014 || cp == 0x2212) out[(*oi)++] = '-';
    else if (cp == 0x2022) out[(*oi)++] = '*';
    else if (cp == 0x00A0) out[(*oi)++] = ' ';
    else if (cp == 0x2026) {
        int k;
        for (k = 0; k < 3 && *oi + 1 < out_cap; k++) out[(*oi)++] = '.';
    } else if (cp < 128) out[(*oi)++] = (char)cp;
    else if (cp <= 0xFF) out[(*oi)++] = (char)cp;
    else if (cp == 0x20AC) out[(*oi)++] = 'E';
    else out[(*oi)++] = '?';
}

int fw_utf8_to_latin1(const char *in, size_t in_len, char *out, size_t out_cap)
{
    size_t i = 0, o = 0;
    if (!in || !out || out_cap == 0) return 0;
    while (i < in_len && o + 1 < out_cap) {
        unsigned char c = (unsigned char)in[i];
        if (c < 0x80) {
            out[o++] = (char)c;
            i++;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < in_len) {
            uint32_t cp = ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(in[i + 1] & 0x3F);
            append_uni_cp(out, out_cap, &o, cp);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < in_len) {
            uint32_t cp = ((uint32_t)(c & 0x0F) << 12) |
                          ((uint32_t)(in[i + 1] & 0x3F) << 6) |
                          (uint32_t)(in[i + 2] & 0x3F);
            append_uni_cp(out, out_cap, &o, cp);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < in_len) {
            if (o + 1 < out_cap) out[o++] = '?';
            i += 4;
        } else {
            out[o++] = (char)c;
            i++;
        }
    }
    out[o] = '\0';
    return (int)o;
}

int fw_decode_xml_entities(const char *in, size_t in_len, char *out, size_t out_cap)
{
    char *tmp;
    size_t i = 0, o = 0;
    int r;
    if (!in || !out || out_cap == 0) return 0;
    tmp = (char *)malloc(in_len + 16);
    if (!tmp) { out[0] = '\0'; return 0; }
    while (i < in_len) {
        if (in[i] == '&') {
            size_t semi = i + 1;
            while (semi < in_len && semi < i + 12 && in[semi] != ';') semi++;
            if (semi < in_len && in[semi] == ';') {
                size_t elen = semi - i - 1;
                const char *ent = in + i + 1;
                if (elen == 3 && fw_strncasecmp(ent, "amp", 3) == 0) tmp[o++] = '&';
                else if (elen == 2 && fw_strncasecmp(ent, "lt", 2) == 0) tmp[o++] = '<';
                else if (elen == 2 && fw_strncasecmp(ent, "gt", 2) == 0) tmp[o++] = '>';
                else if (elen == 4 && fw_strncasecmp(ent, "quot", 4) == 0) tmp[o++] = '"';
                else if (elen == 4 && fw_strncasecmp(ent, "apos", 4) == 0) tmp[o++] = '\'';
                else if (elen == 4 && fw_strncasecmp(ent, "nbsp", 4) == 0) tmp[o++] = ' ';
                else if (elen == 5 && fw_strncasecmp(ent, "pound", 5) == 0) tmp[o++] = (char)0xA3;
                else if (elen == 5 && fw_strncasecmp(ent, "mdash", 5) == 0) tmp[o++] = '-';
                else if (elen == 5 && fw_strncasecmp(ent, "ndash", 5) == 0) tmp[o++] = '-';
                else if (elen == 4 && fw_strncasecmp(ent, "copy", 4) == 0) tmp[o++] = (char)0xA9;
                else if (elen == 4 && fw_strncasecmp(ent, "bull", 4) == 0) tmp[o++] = '*';
                else if (elen == 6 && fw_strncasecmp(ent, "hellip", 6) == 0) {
                    tmp[o++] = '.'; tmp[o++] = '.'; tmp[o++] = '.';
                } else if (elen >= 2 && ent[0] == '#') {
                    unsigned long cp = 0;
                    if (ent[1] == 'x' || ent[1] == 'X') cp = strtoul(ent + 2, NULL, 16);
                    else cp = strtoul(ent + 1, NULL, 10);
                    append_uni_cp(tmp, in_len + 16, &o, (uint32_t)cp);
                } else {
                    memcpy(tmp + o, in + i, semi - i + 1);
                    o += semi - i + 1;
                }
                i = semi + 1;
                continue;
            }
        }
        tmp[o++] = in[i++];
    }
    r = fw_utf8_to_latin1(tmp, o, out, out_cap);
    free(tmp);
    return r;
}

uint8_t fw_nearest_color_idx(uint8_t r, uint8_t g, uint8_t b)
{
    int best = 0;
    int32_t best_d = 0x7FFFFFFF;
    int i;
    for (i = 0; i < FW_COL_COUNT; i++) {
        uint32_t c = fw_color_argb(i);
        int dr = (int)r - (int)((c >> 16) & 0xFFU);
        int dg = (int)g - (int)((c >> 8) & 0xFFU);
        int db = (int)b - (int)(c & 0xFFU);
        int32_t d = dr * dr + dg * dg + db * db;
        if (d < best_d) { best_d = d; best = i; }
    }
    return (uint8_t)best;
}

static uint8_t parse_hex_color(const char *s)
{
    unsigned long v;
    if (!s || !*s) return FW_COL_BLACK;
    if (*s == '#') s++;
    if (fw_strcasecmp(s, "auto") == 0) return FW_COL_BLACK;
    if (fw_strcasecmp(s, "red") == 0) return FW_COL_RED;
    if (fw_strcasecmp(s, "blue") == 0) return FW_COL_BLUE;
    if (fw_strcasecmp(s, "green") == 0) return FW_COL_GREEN;
    if (fw_strcasecmp(s, "purple") == 0) return FW_COL_PURPLE;
    if (fw_strcasecmp(s, "orange") == 0) return FW_COL_ORANGE;
    if (fw_strcasecmp(s, "grey") == 0 || fw_strcasecmp(s, "gray") == 0) return FW_COL_GREY;
    if (fw_strcasecmp(s, "white") == 0) return FW_COL_WHITE;
    if (fw_strcasecmp(s, "black") == 0) return FW_COL_BLACK;
    v = strtoul(s, NULL, 16);
    if (strlen(s) == 3) {
        uint8_t r = (uint8_t)(((v >> 8) & 0xFU) * 17U);
        uint8_t g = (uint8_t)(((v >> 4) & 0xFU) * 17U);
        uint8_t b = (uint8_t)((v & 0xFU) * 17U);
        return fw_nearest_color_idx(r, g, b);
    }
    return fw_nearest_color_idx((uint8_t)((v >> 16) & 0xFFU),
                                (uint8_t)((v >> 8) & 0xFFU),
                                (uint8_t)(v & 0xFFU));
}

static int find_font_matching(const char *name)
{
    int id;
    if (!name || !*name) return -1;
    id = fw_fonts_find_by_name(name);
    if (id >= 0) return id;
    if (strstr(name, "Sans") || strstr(name, "sans") || strstr(name, "Helv") || strstr(name, "Arial"))
        return FW_FONT_SOFTSANS;
    if (strstr(name, "Mono") || strstr(name, "Courier") || strstr(name, "Consolas") || strstr(name, "Topaz"))
        return FW_FONT_COURIER;
    if (strstr(name, "Serif") || strstr(name, "Times") || strstr(name, "Georgia"))
        return FW_FONT_SOFTSERIF;
    return -1;
}

static void xml_escape_dfb(DfBuf *b, const char *s, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '&') dfb_str(b, "&amp;");
        else if (c == '<') dfb_str(b, "&lt;");
        else if (c == '>') dfb_str(b, "&gt;");
        else if (c == '"') dfb_str(b, "&quot;");
        else if (c == '\'') dfb_str(b, "&apos;");
        else if (c >= 32 && c <= 126) dfb_ch(b, (char)c);
        else if (c >= 160) {
            dfb_ch(b, (char)(0xC0U | (c >> 6)));
            dfb_ch(b, (char)(0x80U | (c & 0x3FU)));
        }
    }
}

static int xml_get_attr(const char *tag, size_t tag_len, const char *attr_name, char *out, size_t out_cap)
{
    size_t alen = strlen(attr_name);
    size_t i = 0;
    if (!out || out_cap == 0) return 0;
    out[0] = '\0';
    while (i + alen + 1 < tag_len) {
        while (i < tag_len && !isspace((unsigned char)tag[i])) i++;
        while (i < tag_len && isspace((unsigned char)tag[i])) i++;
        if (i + alen >= tag_len) break;
        if (fw_strncasecmp(tag + i, attr_name, alen) == 0 &&
            (tag[i + alen] == '=' || isspace((unsigned char)tag[i + alen]))) {
            size_t j = i + alen;
            char q = 0;
            size_t o = 0;
            while (j < tag_len && isspace((unsigned char)tag[j])) j++;
            if (j >= tag_len || tag[j] != '=') { i = j; continue; }
            j++;
            while (j < tag_len && isspace((unsigned char)tag[j])) j++;
            if (j < tag_len && (tag[j] == '"' || tag[j] == '\'')) {
                q = tag[j++];
                while (j < tag_len && tag[j] != q && o + 1 < out_cap) out[o++] = tag[j++];
            } else {
                while (j < tag_len && !isspace((unsigned char)tag[j]) && tag[j] != '>' && tag[j] != '/' && o + 1 < out_cap) {
                    out[o++] = tag[j++];
                }
            }
            out[o] = '\0';
            return 1;
        }
        i++;
    }
    return 0;
}

/* ==================== Shared Table Grid ==================== */
void fw_table_init(FwTableGrid *g)
{
    memset(g, 0, sizeof(*g));
}

void fw_table_free(FwTableGrid *g)
{
    int i;
    if (!g) return;
    if (g->cells) {
        for (i = 0; i < g->row_cap * FW_TABLE_MAX_COLS; i++) free(g->cells[i]);
        free(g->cells);
    }
    memset(g, 0, sizeof(*g));
}

int fw_table_set_cell(FwTableGrid *g, int row, int col, const char *text)
{
    if (!g || row < 0 || row >= FW_TABLE_MAX_ROWS || col < 0 || col >= FW_TABLE_MAX_COLS) return 0;
    if (row >= g->row_cap) {
        int ncap = g->row_cap ? g->row_cap * 2 : 16;
        char **nc;
        while (ncap <= row) ncap *= 2;
        if (ncap > FW_TABLE_MAX_ROWS) ncap = FW_TABLE_MAX_ROWS;
        nc = (char **)realloc(g->cells, (size_t)ncap * FW_TABLE_MAX_COLS * sizeof(char *));
        if (!nc) return 0;
        memset(nc + (size_t)g->row_cap * FW_TABLE_MAX_COLS, 0,
               (size_t)(ncap - g->row_cap) * FW_TABLE_MAX_COLS * sizeof(char *));
        g->cells = nc;
        g->row_cap = ncap;
    }
    {
        char **slot = &g->cells[row * FW_TABLE_MAX_COLS + col];
        free(*slot);
        *slot = fw_strdup(text ? text : "");
    }
    if (row + 1 > g->rows) g->rows = row + 1;
    if (col + 1 > g->cols) g->cols = col + 1;
    return 1;
}

const char *fw_table_get_cell(const FwTableGrid *g, int row, int col)
{
    const char *s;
    if (!g || !g->cells || row < 0 || row >= g->rows || col < 0 || col >= FW_TABLE_MAX_COLS) return "";
    s = g->cells[row * FW_TABLE_MAX_COLS + col];
    return s ? s : "";
}

static int cell_is_numeric(const char *s)
{
    int digits = 0;
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;
    if (*s == '-' || *s == '+' || *s == '(') s++;
    if ((unsigned char)*s == 0xA3 || *s == '$' || *s == 'E') {
        if (*s == 'E' && !isdigit((unsigned char)s[1])) return 0;
        if (*s != 'E') s++;
    }
    while (*s) {
        if (isdigit((unsigned char)*s)) digits++;
        else if (*s == ',' || *s == '.' || *s == '%' || *s == ')' || *s == ' ') {
            /* allowed */
        } else return 0;
        s++;
    }
    return digits > 0;
}

int fw_table_insert_grid(FwDocument *doc, const FwTableGrid *g)
{
    int32_t content_w, col_w[FW_TABLE_MAX_COLS], col_right[FW_TABLE_MAX_COLS];
    uint8_t col_align[FW_TABLE_MAX_COLS];
    int32_t sum_w = 0, min_w = 420;
    int r, c, ncols;
    FwTextAttr hdr_attr, body_attr;
    uint8_t hdr_aid, body_aid;
    FwSection *sec;
    int insert_pos;

    if (!doc || !g || g->rows <= 0 || g->cols <= 0) return 0;
    ncols = g->cols < FW_TABLE_MAX_COLS ? g->cols : FW_TABLE_MAX_COLS;
    content_w = (doc->setup.landscape ? doc->setup.page_h : doc->setup.page_w)
                - doc->setup.margin_left - doc->setup.margin_right;
    if (content_w < 1440) content_w = 5040;
    if (ncols * min_w > content_w) min_w = content_w / ncols;

    fw_default_attr(&hdr_attr);
    hdr_attr.font_id = FW_FONT_SOFTSANS;
    hdr_attr.size_pt = 9;
    hdr_attr.style_flags = FW_STYLE_BOLD;
    hdr_attr.color_idx = FW_COL_BLUE;

    fw_default_attr(&body_attr);
    body_attr.font_id = FW_FONT_SOFTSANS;
    body_attr.size_pt = 9;
    body_attr.color_idx = FW_COL_BLACK;

    /* Measure max width and detect numeric columns */
    for (c = 0; c < ncols; c++) {
        int32_t max_dp = 0;
        int num_cnt = 0, data_cnt = 0;
        for (r = 0; r < g->rows; r++) {
            const char *txt = fw_table_get_cell(g, r, c);
            const FwTextAttr *a = (r == 0) ? &hdr_attr : &body_attr;
            int32_t w = 80;
            const char *p;
            for (p = txt; *p; p++) w += fw_measure_char_dp(a, *p);
            if (w > max_dp) max_dp = w;
            if (r > 0 && txt[0]) {
                data_cnt++;
                if (cell_is_numeric(txt)) num_cnt++;
            }
        }
        if (max_dp < min_w) max_dp = min_w;
        col_w[c] = max_dp;
        sum_w += max_dp;
        col_align[c] = (data_cnt > 0 && num_cnt * 10 >= data_cnt * 6) ? FW_TAB_RIGHT : FW_TAB_LEFT;
    }

    if (sum_w > content_w && sum_w > 0) {
        int32_t acc = 0;
        for (c = 0; c < ncols; c++) {
            col_w[c] = (int32_t)(((int64_t)col_w[c] * content_w) / sum_w);
            if (col_w[c] < min_w) col_w[c] = min_w;
            acc += col_w[c];
        }
        sum_w = acc;
    }
    if (sum_w < content_w && ncols > 0) {
        int32_t extra = (content_w - sum_w) / ncols;
        for (c = 0; c < ncols; c++) col_w[c] += extra;
    }
    {
        int32_t acc = 0;
        for (c = 0; c < ncols; c++) {
            acc += col_w[c];
            col_right[c] = acc;
        }
    }

    fw_doc_push_undo(doc);
    hdr_aid = (uint8_t)fw_attr_intern(&doc->attrs, &hdr_attr);
    body_aid = (uint8_t)fw_attr_intern(&doc->attrs, &body_attr);
    sec = &doc->secs[doc->active_sec];

    if (doc->cur_para < 0) doc->cur_para = 0;
    if (doc->cur_para >= sec->count) doc->cur_para = sec->count - 1;
    insert_pos = doc->cur_para;
    if (sec->paras[insert_pos].len > 0) insert_pos++;

    for (r = 0; r < g->rows; r++) {
        FwParaFmt pf;
        FwParagraph *par;
        uint8_t aid = (r == 0) ? hdr_aid : body_aid;
        fw_default_para_fmt(&pf, &doc->setup);
        pf.align = FW_ALIGN_LEFT;
        pf.spacing = FW_SPACE_SINGLE;
        pf.table_flags = FW_TBL_ROW;
        if (r == 0) pf.table_flags |= FW_TBL_HEADER;
        else if ((r % 2) == 0) pf.table_flags |= FW_TBL_ALT;
        if (r == g->rows - 1) pf.table_flags |= FW_TBL_LAST;
        pf.tab_count = (uint8_t)ncols;
        for (c = 0; c < ncols; c++) {
            pf.tabs[c].pos_dp = col_right[c];
            pf.tabs[c].align = col_align[c];
        }
        if (r == 0 && insert_pos < sec->count && sec->paras[insert_pos].len == 0) {
            par = &sec->paras[insert_pos];
            par->fmt = pf;
        } else {
            par = fw_sec_add_para(sec, insert_pos, &pf);
            if (!par) break;
        }
        for (c = 0; c < ncols; c++) {
            const char *txt = fw_table_get_cell(g, r, c);
            int len = (int)strlen(txt);
            if (len > 0) {
                uint8_t *aids = (uint8_t *)malloc((size_t)len);
                if (aids) {
                    memset(aids, aid, (size_t)len);
                    fw_para_insert_bytes(par, par->len, txt, aids, len);
                    free(aids);
                }
            }
            if (c + 1 < ncols) {
                char tab = '\t';
                fw_para_insert_bytes(par, par->len, &tab, &aid, 1);
            }
        }
        insert_pos++;
    }
    /* Append a clean trailing normal paragraph for easy typing below the table */
    {
        FwParaFmt npf;
        fw_default_para_fmt(&npf, &doc->setup);
        fw_sec_add_para(sec, insert_pos, &npf);
        doc->cur_para = insert_pos;
        doc->cur_col = 0;
    }
    doc->sel_active = 0;
    doc->modified = 1;
    return 1;
}

static FwParagraph *append_new_para(FwDocument *doc, int sec_idx, const FwParaFmt *fmt, int *first_used)
{
    FwSection *sec = &doc->secs[sec_idx];
    if (!*first_used && sec->count == 1 && sec->paras[0].len == 0) {
        *first_used = 1;
        if (fmt) sec->paras[0].fmt = *fmt;
        return &sec->paras[0];
    }
    *first_used = 1;
    return fw_sec_add_para(sec, sec->count, fmt);
}

static void para_push_ch(FwDocument *doc, FwParagraph *par, char ch, const FwTextAttr *attr)
{
    uint8_t aid;
    if (!par || ch == 0 || ch == '\r') return;
    aid = (uint8_t)fw_attr_intern(&doc->attrs, attr);
    fw_para_insert_bytes(par, par->len, &ch, &aid, 1);
}

static void para_push_str(FwDocument *doc, FwParagraph *par, const char *s, const FwTextAttr *attr)
{
    uint8_t aid;
    int len;
    if (!par || !s || !*s) return;
    len = (int)strlen(s);
    aid = (uint8_t)fw_attr_intern(&doc->attrs, attr);
    {
        uint8_t *aids = (uint8_t *)malloc((size_t)len);
        if (aids) {
            memset(aids, aid, (size_t)len);
            fw_para_insert_bytes(par, par->len, s, aids, len);
            free(aids);
        } else {
            int i;
            for (i = 0; i < len; i++) fw_para_insert_bytes(par, par->len, &s[i], &aid, 1);
        }
    }
}

/* ==================== RTF Loader ==================== */
typedef struct RtfState {
    FwTextAttr attr;
    FwParaFmt  fmt;
    int        skip;
    int        in_hdr;
    int        in_ftr;
} RtfState;

int fw_import_rtf_mem(FwDocument *doc, const uint8_t *buf, size_t sz, char *err, size_t errcap)
{
    size_t i = 0;
    RtfState *stk;
    int depth = 0, max_depth = 32;
    int font_map[32];
    uint8_t col_map[32];
    int col_cnt = 1;
    int in_fonttbl = 0, in_colortbl = 0, ft_depth = -1, ct_depth = -1;
    int cur_cr = -1, cur_cg = -1, cur_cb = -1, cur_fid = -1;
    int first_used[FW_SEC_COUNT];
    FwParagraph *cur_par = NULL;
    int cur_sec = FW_SEC_BODY;
    int in_table = 0, tbl_row = 0, tbl_col = 0;
    FwTableGrid grid;
    DfBuf cell_buf;

    if (!doc || !buf || sz == 0) {
        if (err && errcap) snprintf(err, errcap, "Empty RTF buffer");
        return 0;
    }
    stk = (RtfState *)calloc((size_t)max_depth, sizeof(RtfState));
    if (!stk) return 0;

    fw_doc_clear(doc);
    fw_table_init(&grid);
    memset(&cell_buf, 0, sizeof(cell_buf));
    memset(first_used, 0, sizeof(first_used));
    for (i = 0; i < 32; i++) { font_map[i] = 0; col_map[i] = 0; }
    col_map[0] = FW_COL_BLACK;

    fw_default_attr(&stk[0].attr);
    fw_default_para_fmt(&stk[0].fmt, &doc->setup);
    cur_par = &doc->secs[FW_SEC_BODY].paras[0];

    i = 0;
    while (i < sz) {
        char c = (char)buf[i];
        if (c == '{') {
            if (depth + 1 < max_depth) {
                stk[depth + 1] = stk[depth];
                depth++;
            }
            i++;
            /* Check destination marker {\* */
            if (i + 1 < sz && buf[i] == '\\' && buf[i + 1] == '*') {
                stk[depth].skip = 1;
                i += 2;
            }
            continue;
        }
        if (c == '}') {
            if (in_fonttbl && depth == ft_depth) { in_fonttbl = 0; ft_depth = -1; }
            if (in_colortbl && depth == ct_depth) { in_colortbl = 0; ct_depth = -1; }
            if (depth > 0) depth--;
            cur_sec = stk[depth].in_hdr ? FW_SEC_HEADER : (stk[depth].in_ftr ? FW_SEC_FOOTER : FW_SEC_BODY);
            i++;
            continue;
        }
        if (c == '\\') {
            char word[40];
            int wl = 0, has_param = 0, neg = 0;
            int32_t param = 0;
            i++;
            if (i >= sz) break;
            if (buf[i] == '\\' || buf[i] == '{' || buf[i] == '}') {
                if (!stk[depth].skip && !in_fonttbl && !in_colortbl) {
                    if (in_table) dfb_ch(&cell_buf, (char)buf[i]);
                    else para_push_ch(doc, cur_par, (char)buf[i], &stk[depth].attr);
                }
                i++;
                continue;
            }
            if (buf[i] == '\'' && i + 2 < sz) {
                char hx[3];
                hx[0] = (char)buf[i + 1];
                hx[1] = (char)buf[i + 2];
                hx[2] = '\0';
                if (!stk[depth].skip && !in_fonttbl && !in_colortbl) {
                    char ch = (char)strtoul(hx, NULL, 16);
                    if (in_table) dfb_ch(&cell_buf, ch);
                    else para_push_ch(doc, cur_par, ch, &stk[depth].attr);
                }
                i += 3;
                continue;
            }
            if (buf[i] == '~') {
                if (!stk[depth].skip && !in_fonttbl && !in_colortbl) {
                    if (in_table) dfb_ch(&cell_buf, ' ');
                    else para_push_ch(doc, cur_par, ' ', &stk[depth].attr);
                }
                i++;
                continue;
            }
            while (i < sz && isalpha((unsigned char)buf[i]) && wl < 39) {
                word[wl++] = (char)buf[i++];
            }
            word[wl] = '\0';
            if (i < sz && buf[i] == '-') { neg = 1; i++; }
            while (i < sz && isdigit((unsigned char)buf[i])) {
                has_param = 1;
                param = param * 10 + (int32_t)(buf[i++] - '0');
            }
            if (neg) param = -param;
            if (i < sz && buf[i] == ' ') i++;

            if (wl == 0) continue;
            if (strcmp(word, "fonttbl") == 0) { in_fonttbl = 1; ft_depth = depth; stk[depth].skip = 1; continue; }
            if (strcmp(word, "colortbl") == 0) { in_colortbl = 1; ct_depth = depth; cur_cr = cur_cg = cur_cb = -1; stk[depth].skip = 1; continue; }
            if (strcmp(word, "stylesheet") == 0 || strcmp(word, "info") == 0 ||
                strcmp(word, "pict") == 0 || strcmp(word, "object") == 0 ||
                strcmp(word, "generator") == 0) {
                stk[depth].skip = 1;
                continue;
            }
            if (in_colortbl) {
                if (strcmp(word, "red") == 0) cur_cr = (int)param;
                else if (strcmp(word, "green") == 0) cur_cg = (int)param;
                else if (strcmp(word, "blue") == 0) cur_cb = (int)param;
                continue;
            }
            if (in_fonttbl) {
                if (strcmp(word, "f") == 0 && has_param && param >= 0 && param < 32) cur_fid = (int)param;
                continue;
            }
            if (stk[depth].skip) continue;

            if (strcmp(word, "header") == 0) {
                stk[depth].in_hdr = 1; cur_sec = FW_SEC_HEADER;
                cur_par = append_new_para(doc, FW_SEC_HEADER, &stk[depth].fmt, &first_used[FW_SEC_HEADER]);
            } else if (strcmp(word, "footer") == 0) {
                stk[depth].in_ftr = 1; cur_sec = FW_SEC_FOOTER;
                cur_par = append_new_para(doc, FW_SEC_FOOTER, &stk[depth].fmt, &first_used[FW_SEC_FOOTER]);
            } else if (strcmp(word, "paperw") == 0 && has_param) doc->setup.page_w = param / 2;
            else if (strcmp(word, "paperh") == 0 && has_param) doc->setup.page_h = param / 2;
            else if (strcmp(word, "margl") == 0 && has_param) doc->setup.margin_left = param / 2;
            else if (strcmp(word, "margr") == 0 && has_param) doc->setup.margin_right = param / 2;
            else if (strcmp(word, "margt") == 0 && has_param) doc->setup.margin_top = param / 2;
            else if (strcmp(word, "margb") == 0 && has_param) doc->setup.margin_bottom = param / 2;
            else if (strcmp(word, "landscape") == 0) doc->setup.landscape = 1;
            else if (strcmp(word, "trowd") == 0) { in_table = 1; tbl_col = 0; cell_buf.len = 0; }
            else if (strcmp(word, "cell") == 0 && in_table) {
                while (cell_buf.len > 0 && isspace((unsigned char)cell_buf.data[cell_buf.len - 1])) {
                    cell_buf.data[--cell_buf.len] = '\0';
                }
                fw_table_set_cell(&grid, tbl_row, tbl_col++, cell_buf.data ? cell_buf.data : "");
                cell_buf.len = 0;
                if (cell_buf.data) cell_buf.data[0] = '\0';
            } else if (strcmp(word, "row") == 0 && in_table) {
                tbl_row++;
                tbl_col = 0;
                cell_buf.len = 0;
                /* If next non-space token isn't \trowd or \intbl, flush table */
                {
                    size_t peek = i;
                    while (peek < sz && isspace((unsigned char)buf[peek])) peek++;
                    if (peek + 6 > sz || (strncmp((const char *)(buf + peek), "\\trowd", 6) != 0 &&
                                          strncmp((const char *)(buf + peek), "\\intbl", 6) != 0)) {
                        doc->cur_para = doc->secs[cur_sec].count - 1;
                        doc->cur_col = doc->secs[cur_sec].paras[doc->cur_para].len;
                        fw_table_insert_grid(doc, &grid);
                        fw_table_free(&grid);
                        fw_table_init(&grid);
                        in_table = 0; tbl_row = 0; tbl_col = 0;
                        cur_par = &doc->secs[cur_sec].paras[doc->secs[cur_sec].count - 1];
                        first_used[cur_sec] = 1;
                    }
                }
            } else if (strcmp(word, "pard") == 0) {
                fw_default_para_fmt(&stk[depth].fmt, &doc->setup);
                if (cur_par && cur_par->len == 0) cur_par->fmt = stk[depth].fmt;
            } else if (strcmp(word, "ql") == 0) { stk[depth].fmt.align = FW_ALIGN_LEFT; if (cur_par) cur_par->fmt.align = FW_ALIGN_LEFT; }
            else if (strcmp(word, "qc") == 0) { stk[depth].fmt.align = FW_ALIGN_CENTER; if (cur_par) cur_par->fmt.align = FW_ALIGN_CENTER; }
            else if (strcmp(word, "qr") == 0) { stk[depth].fmt.align = FW_ALIGN_RIGHT; if (cur_par) cur_par->fmt.align = FW_ALIGN_RIGHT; }
            else if (strcmp(word, "qj") == 0) { stk[depth].fmt.align = FW_ALIGN_FULL; if (cur_par) cur_par->fmt.align = FW_ALIGN_FULL; }
            else if (strcmp(word, "li") == 0 && has_param) { stk[depth].fmt.left_margin = param / 2; if (cur_par) cur_par->fmt.left_margin = param / 2; }
            else if (strcmp(word, "fi") == 0 && has_param) { stk[depth].fmt.first_indent = param / 2; if (cur_par) cur_par->fmt.first_indent = param / 2; }
            else if (strcmp(word, "pagebb") == 0) { stk[depth].fmt.page_break_before = 1; if (cur_par) cur_par->fmt.page_break_before = 1; }
            else if (strcmp(word, "sl") == 0 && has_param) {
                if (param >= 450) stk[depth].fmt.spacing = FW_SPACE_DOUBLE;
                else if (param >= 320) stk[depth].fmt.spacing = FW_SPACE_15;
                else stk[depth].fmt.spacing = FW_SPACE_SINGLE;
                if (cur_par) cur_par->fmt.spacing = stk[depth].fmt.spacing;
            } else if (strcmp(word, "tx") == 0 && has_param && stk[depth].fmt.tab_count < FW_MAX_TABS) {
                stk[depth].fmt.tabs[stk[depth].fmt.tab_count++].pos_dp = param / 2;
                if (cur_par) cur_par->fmt = stk[depth].fmt;
            } else if (strcmp(word, "b") == 0) {
                if (has_param && param == 0) stk[depth].attr.style_flags &= (uint8_t)~FW_STYLE_BOLD;
                else stk[depth].attr.style_flags |= FW_STYLE_BOLD;
            } else if (strcmp(word, "i") == 0) {
                if (has_param && param == 0) stk[depth].attr.style_flags &= (uint8_t)~FW_STYLE_ITALIC;
                else stk[depth].attr.style_flags |= FW_STYLE_ITALIC;
            } else if (strcmp(word, "ul") == 0) {
                if (has_param && param == 0) stk[depth].attr.style_flags &= (uint8_t)~FW_STYLE_UNDERLINE;
                else stk[depth].attr.style_flags |= FW_STYLE_UNDERLINE;
            } else if (strcmp(word, "uldb") == 0) {
                stk[depth].attr.style_flags |= FW_STYLE_DBLUNDER;
            } else if (strcmp(word, "ulnone") == 0) {
                stk[depth].attr.style_flags &= (uint8_t)~(FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER);
            } else if (strcmp(word, "strike") == 0) {
                if (has_param && param == 0) stk[depth].attr.style_flags &= (uint8_t)~FW_STYLE_STRIKE;
                else stk[depth].attr.style_flags |= FW_STYLE_STRIKE;
            } else if (strcmp(word, "super") == 0) stk[depth].attr.position = FW_POS_SUPER;
            else if (strcmp(word, "sub") == 0) stk[depth].attr.position = FW_POS_SUB;
            else if (strcmp(word, "nosupersub") == 0) stk[depth].attr.position = FW_POS_NORMAL;
            else if (strcmp(word, "caps") == 0) stk[depth].attr.case_mode = (has_param && param == 0) ? FW_CASE_NORMAL : FW_CASE_ALLCAPS;
            else if (strcmp(word, "scaps") == 0) stk[depth].attr.case_mode = (has_param && param == 0) ? FW_CASE_NORMAL : FW_CASE_SMALLCAPS;
            else if (strcmp(word, "plain") == 0) fw_default_attr(&stk[depth].attr);
            else if (strcmp(word, "fs") == 0 && has_param) {
                int pt = (int)(param / 2);
                if (pt < 6) pt = 6;
                if (pt > 96) pt = 96;
                stk[depth].attr.size_pt = (uint8_t)pt;
            } else if (strcmp(word, "f") == 0 && has_param && param >= 0 && param < 32) {
                stk[depth].attr.font_id = (uint8_t)font_map[param];
            } else if (strcmp(word, "cf") == 0 && has_param && param >= 0 && param < col_cnt) {
                stk[depth].attr.color_idx = col_map[param];
            } else if (strcmp(word, "charscalex") == 0 && has_param) {
                int wp = (int)param;
                if (wp < 50) wp = 50;
                if (wp > 200) wp = 200;
                stk[depth].attr.width_pct = (uint8_t)wp;
            } else if (strcmp(word, "u") == 0 && has_param) {
                char ubuf[8];
                size_t oi = 0;
                append_uni_cp(ubuf, sizeof(ubuf), &oi, (uint32_t)(param < 0 ? param + 65536 : param));
                ubuf[oi] = '\0';
                if (in_table) dfb_str(&cell_buf, ubuf);
                else para_push_str(doc, cur_par, ubuf, &stk[depth].attr);
                /* skip single fallback char */
                if (i < sz && buf[i] == '?') i++;
            } else if (strcmp(word, "tab") == 0) {
                if (in_table) dfb_ch(&cell_buf, ' ');
                else para_push_ch(doc, cur_par, '\t', &stk[depth].attr);
            } else if (strcmp(word, "par") == 0 || strcmp(word, "line") == 0) {
                if (!in_table) {
                    if (cur_par && cur_par->len == 0 && !first_used[cur_sec]) {
                        first_used[cur_sec] = 1;
                    }
                    cur_par = fw_sec_add_para(&doc->secs[cur_sec], doc->secs[cur_sec].count, &stk[depth].fmt);
                }
            }
            continue;
        }
        if (c == '\r' || c == '\n') { i++; continue; }
        if (in_colortbl) {
            if (c == ';' && col_cnt < 32) {
                if (cur_cr >= 0 || cur_cg >= 0 || cur_cb >= 0) {
                    col_map[col_cnt] = fw_nearest_color_idx(
                        (uint8_t)(cur_cr >= 0 ? cur_cr : 0),
                        (uint8_t)(cur_cg >= 0 ? cur_cg : 0),
                        (uint8_t)(cur_cb >= 0 ? cur_cb : 0));
                }
                col_cnt++;
                cur_cr = cur_cg = cur_cb = -1;
            }
            i++;
            continue;
        }
        if (in_fonttbl) {
            if (cur_fid >= 0 && cur_fid < 32) {
                char fn[64];
                int fl = 0;
                while (i < sz && buf[i] != ';' && buf[i] != '}' && fl < 63) fn[fl++] = (char)buf[i++];
                fn[fl] = '\0';
                {
                    int m = find_font_matching(fn);
                    font_map[cur_fid] = m >= 0 ? m : 0;
                }
                cur_fid = -1;
            }
            i++;
            continue;
        }
        if (!stk[depth].skip) {
            if (in_table) dfb_ch(&cell_buf, c);
            else {
                if (!first_used[cur_sec]) first_used[cur_sec] = 1;
                para_push_ch(doc, cur_par, c, &stk[depth].attr);
            }
        }
        i++;
    }
    if (grid.rows > 0) {
        doc->cur_para = doc->secs[cur_sec].count - 1;
        doc->cur_col = doc->secs[cur_sec].paras[doc->cur_para].len;
        fw_table_insert_grid(doc, &grid);
    }
    fw_table_free(&grid);
    dfb_free(&cell_buf);
    free(stk);
    doc->active_sec = FW_SEC_BODY;
    doc->cur_para = 0;
    doc->cur_col = 0;
    doc->modified = 0;
    return 1;
}

int fw_import_rtf(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t sz = 0;
    uint8_t *buf = read_entire_file(path, &sz, 16 * 1024 * 1024);
    int ok;
    if (!buf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open RTF %s", path);
        return 0;
    }
    ok = fw_import_rtf_mem(doc, buf, sz, err, errcap);
    free(buf);
    if (ok) fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    return ok;
}

/* ==================== DOCX Loader ==================== */
static void parse_docx_xml_into(FwDocument *doc, const uint8_t *xml, size_t xlen, int sec_idx)
{
    FwTextAttr attr;
    FwParaFmt pfmt;
    FwParagraph *cur_par = &doc->secs[sec_idx].paras[0];
    int first_used = 0;
    int in_tbl = 0, tbl_row = 0, tbl_col = 0, in_tc = 0, in_t = 0;
    FwTableGrid grid;
    DfBuf cell_buf;
    size_t i = 0;

    fw_default_attr(&attr);
    fw_default_para_fmt(&pfmt, &doc->setup);
    fw_table_init(&grid);
    memset(&cell_buf, 0, sizeof(cell_buf));

    while (i < xlen) {
        if (xml[i] == '<') {
            size_t end = i + 1;
            int is_close = 0, self_close = 0;
            char name[48];
            int nl = 0;
            const char *tag;
            size_t tlen, np;
            char val[64];

            while (end < xlen && xml[end] != '>') end++;
            if (end >= xlen) break;
            tag = (const char *)(xml + i + 1);
            tlen = end - i - 1;
            if (tlen > 0 && tag[0] == '/') { is_close = 1; tag++; tlen--; }
            if (tlen > 0 && tag[tlen - 1] == '/') { self_close = 1; tlen--; }
            np = 0;
            while (np < tlen && !isspace((unsigned char)tag[np]) && nl < 47) name[nl++] = tag[np++];
            name[nl] = '\0';

            if (!is_close) {
                if (strcmp(name, "w:tbl") == 0) {
                    in_tbl = 1; tbl_row = 0; tbl_col = 0;
                    fw_table_free(&grid); fw_table_init(&grid);
                } else if (strcmp(name, "w:tr") == 0 && in_tbl) {
                    tbl_col = 0;
                } else if (strcmp(name, "w:tc") == 0 && in_tbl) {
                    in_tc = 1; cell_buf.len = 0;
                    if (cell_buf.data) cell_buf.data[0] = '\0';
                } else if (strcmp(name, "w:p") == 0) {
                    if (!in_tbl) {
                        fw_default_para_fmt(&pfmt, &doc->setup);
                        cur_par = append_new_para(doc, sec_idx, &pfmt, &first_used);
                    } else if (in_tc && cell_buf.len > 0) {
                        dfb_ch(&cell_buf, ' ');
                    }
                } else if (strcmp(name, "w:r") == 0) {
                    fw_default_attr(&attr);
                } else if (strcmp(name, "w:t") == 0 && !self_close) {
                    in_t = 1;
                } else if (strcmp(name, "w:tab") == 0) {
                    if (!in_tbl) para_push_ch(doc, cur_par, '\t', &attr);
                    else dfb_ch(&cell_buf, ' ');
                } else if (strcmp(name, "w:br") == 0) {
                    if (!in_tbl) cur_par = fw_sec_add_para(&doc->secs[sec_idx], doc->secs[sec_idx].count, &pfmt);
                } else if (strcmp(name, "w:b") == 0) {
                    if (!xml_get_attr(tag, tlen, "w:val", val, sizeof(val)) || strcmp(val, "0") != 0)
                        attr.style_flags |= FW_STYLE_BOLD;
                } else if (strcmp(name, "w:i") == 0) {
                    if (!xml_get_attr(tag, tlen, "w:val", val, sizeof(val)) || strcmp(val, "0") != 0)
                        attr.style_flags |= FW_STYLE_ITALIC;
                } else if (strcmp(name, "w:u") == 0) {
                    if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val)) && strcmp(val, "double") == 0)
                        attr.style_flags |= FW_STYLE_DBLUNDER;
                    else if (strcmp(val, "none") != 0)
                        attr.style_flags |= FW_STYLE_UNDERLINE;
                } else if (strcmp(name, "w:strike") == 0) {
                    attr.style_flags |= FW_STYLE_STRIKE;
                } else if (strcmp(name, "w:caps") == 0) {
                    attr.case_mode = FW_CASE_ALLCAPS;
                } else if (strcmp(name, "w:smallCaps") == 0) {
                    attr.case_mode = FW_CASE_SMALLCAPS;
                } else if (strcmp(name, "w:vertAlign") == 0) {
                    if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val))) {
                        if (strcmp(val, "superscript") == 0) attr.position = FW_POS_SUPER;
                        else if (strcmp(val, "subscript") == 0) attr.position = FW_POS_SUB;
                    }
                } else if (strcmp(name, "w:sz") == 0) {
                    if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val))) {
                        int pt = atoi(val) / 2;
                        if (pt >= 6 && pt <= 96) attr.size_pt = (uint8_t)pt;
                    }
                } else if (strcmp(name, "w:w") == 0) {
                    if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val))) {
                        int wp = atoi(val);
                        if (wp >= 50 && wp <= 200) attr.width_pct = (uint8_t)wp;
                    }
                } else if (strcmp(name, "w:color") == 0) {
                    if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val))) {
                        attr.color_idx = parse_hex_color(val);
                    }
                } else if (strcmp(name, "w:rFonts") == 0) {
                    if (xml_get_attr(tag, tlen, "w:ascii", val, sizeof(val))) {
                        int m = find_font_matching(val);
                        if (m >= 0) attr.font_id = (uint8_t)m;
                    }
                } else if (strcmp(name, "w:jc") == 0) {
                    if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val))) {
                        if (strcmp(val, "center") == 0) pfmt.align = FW_ALIGN_CENTER;
                        else if (strcmp(val, "right") == 0) pfmt.align = FW_ALIGN_RIGHT;
                        else if (strcmp(val, "both") == 0) pfmt.align = FW_ALIGN_FULL;
                        else pfmt.align = FW_ALIGN_LEFT;
                        if (cur_par && !in_tbl) cur_par->fmt.align = pfmt.align;
                    }
                } else if (strcmp(name, "w:spacing") == 0) {
                    if (xml_get_attr(tag, tlen, "w:line", val, sizeof(val))) {
                        int lv = atoi(val);
                        if (lv >= 450) pfmt.spacing = FW_SPACE_DOUBLE;
                        else if (lv >= 320) pfmt.spacing = FW_SPACE_15;
                        else pfmt.spacing = FW_SPACE_SINGLE;
                        if (cur_par && !in_tbl) cur_par->fmt.spacing = pfmt.spacing;
                    }
                } else if (strcmp(name, "w:ind") == 0) {
                    if (xml_get_attr(tag, tlen, "w:left", val, sizeof(val))) {
                        pfmt.left_margin = atoi(val) / 2;
                        if (cur_par && !in_tbl) cur_par->fmt.left_margin = pfmt.left_margin;
                    }
                    if (xml_get_attr(tag, tlen, "w:firstLine", val, sizeof(val))) {
                        pfmt.first_indent = atoi(val) / 2;
                        if (cur_par && !in_tbl) cur_par->fmt.first_indent = pfmt.first_indent;
                    }
                } else if (strcmp(name, "w:pageBreakBefore") == 0) {
                    pfmt.page_break_before = 1;
                    if (cur_par && !in_tbl) cur_par->fmt.page_break_before = 1;
                } else if (strcmp(name, "w:tab") == 0 && in_t == 0) {
                    /* handled above */
                } else if (strcmp(name, "w:pStyle") == 0) {
                    if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val))) {
                        if (fw_strncasecmp(val, "Heading", 7) == 0 && val[7] >= '1' && val[7] <= '4') {
                            int lv = val[7] - '0';
                            pfmt.outline_level = (uint8_t)lv;
                            if (cur_par && !in_tbl) cur_par->fmt.outline_level = (uint8_t)lv;
                        }
                    }
                } else if (strcmp(name, "w:pgSz") == 0) {
                    if (xml_get_attr(tag, tlen, "w:w", val, sizeof(val))) doc->setup.page_w = atoi(val) / 2;
                    if (xml_get_attr(tag, tlen, "w:h", val, sizeof(val))) doc->setup.page_h = atoi(val) / 2;
                    if (xml_get_attr(tag, tlen, "w:orient", val, sizeof(val)) && strcmp(val, "landscape") == 0) {
                        int32_t t = doc->setup.page_w;
                        doc->setup.page_w = doc->setup.page_h;
                        doc->setup.page_h = t;
                        doc->setup.landscape = 1;
                    }
                } else if (strcmp(name, "w:pgMar") == 0) {
                    if (xml_get_attr(tag, tlen, "w:left", val, sizeof(val))) doc->setup.margin_left = atoi(val) / 2;
                    if (xml_get_attr(tag, tlen, "w:right", val, sizeof(val))) doc->setup.margin_right = atoi(val) / 2;
                    if (xml_get_attr(tag, tlen, "w:top", val, sizeof(val))) doc->setup.margin_top = atoi(val) / 2;
                    if (xml_get_attr(tag, tlen, "w:bottom", val, sizeof(val))) doc->setup.margin_bottom = atoi(val) / 2;
                } else if (strcmp(name, "w:cols") == 0) {
                    if (xml_get_attr(tag, tlen, "w:num", val, sizeof(val))) {
                        int cn = atoi(val);
                        if (cn >= 1 && cn <= 4) doc->setup.columns = (uint8_t)cn;
                    }
                }
                if (strcmp(name, "w:tab") == 0 && xml_get_attr(tag, tlen, "w:pos", val, sizeof(val))) {
                    if (pfmt.tab_count < FW_MAX_TABS) {
                        int ti = pfmt.tab_count++;
                        pfmt.tabs[ti].pos_dp = atoi(val) / 2;
                        if (xml_get_attr(tag, tlen, "w:val", val, sizeof(val))) {
                            if (strcmp(val, "right") == 0) pfmt.tabs[ti].align = FW_TAB_RIGHT;
                            else if (strcmp(val, "center") == 0) pfmt.tabs[ti].align = FW_TAB_CENTER;
                            else if (strcmp(val, "decimal") == 0) pfmt.tabs[ti].align = FW_TAB_DECIMAL;
                        }
                        if (cur_par && !in_tbl) cur_par->fmt = pfmt;
                    }
                }
            } else {
                if (strcmp(name, "w:t") == 0) {
                    in_t = 0;
                } else if (strcmp(name, "w:tc") == 0 && in_tbl) {
                    fw_table_set_cell(&grid, tbl_row, tbl_col++, cell_buf.data ? cell_buf.data : "");
                    in_tc = 0;
                } else if (strcmp(name, "w:tr") == 0 && in_tbl) {
                    tbl_row++;
                } else if (strcmp(name, "w:tbl") == 0 && in_tbl) {
                    if (grid.rows > 0) {
                        doc->active_sec = sec_idx;
                        doc->cur_para = doc->secs[sec_idx].count - 1;
                        doc->cur_col = doc->secs[sec_idx].paras[doc->cur_para].len;
                        fw_table_insert_grid(doc, &grid);
                        cur_par = &doc->secs[sec_idx].paras[doc->secs[sec_idx].count - 1];
                        first_used = 1;
                    }
                    fw_table_free(&grid); fw_table_init(&grid);
                    in_tbl = 0;
                }
            }
            i = end + 1;
        } else {
            size_t start = i;
            while (i < xlen && xml[i] != '<') i++;
            if (in_t && i > start) {
                char *dec = (char *)malloc((i - start) + 16);
                if (dec) {
                    fw_decode_xml_entities((const char *)(xml + start), i - start, dec, (i - start) + 16);
                    if (in_tbl && in_tc) dfb_str(&cell_buf, dec);
                    else if (!in_tbl) para_push_str(doc, cur_par, dec, &attr);
                    free(dec);
                }
            }
        }
    }
    fw_table_free(&grid);
    dfb_free(&cell_buf);
}

int fw_import_docx(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t zlen = 0, xlen = 0;
    uint8_t *zbuf = read_entire_file(path, &zlen, 32 * 1024 * 1024);
    uint8_t *xml = NULL;
    if (!zbuf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open DOCX %s", path);
        return 0;
    }
    if (!fw_zip_read_entry(zbuf, zlen, "word/document.xml", &xml, &xlen) || !xml) {
        free(zbuf);
        if (err && errcap) snprintf(err, errcap, "Invalid DOCX archive");
        return 0;
    }
    fw_doc_clear(doc);
    parse_docx_xml_into(doc, xml, xlen, FW_SEC_BODY);
    free(xml);
    if (fw_zip_read_entry(zbuf, zlen, "word/header1.xml", &xml, &xlen) && xml) {
        parse_docx_xml_into(doc, xml, xlen, FW_SEC_HEADER);
        free(xml);
    }
    if (fw_zip_read_entry(zbuf, zlen, "word/footer1.xml", &xml, &xlen) && xml) {
        parse_docx_xml_into(doc, xml, xlen, FW_SEC_FOOTER);
        free(xml);
    }
    free(zbuf);
    doc->active_sec = FW_SEC_BODY;
    doc->cur_para = 0;
    doc->cur_col = 0;
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    doc->modified = 0;
    return 1;
}

/* ==================== ODT Exporter & Loader ==================== */
static void odt_emit_para(DfBuf *b, const FwDocument *doc, const FwParagraph *par, int is_heading)
{
    int i = 0;
    if (is_heading) dfb_printf(b, "<text:h text:outline-level=\"%d\" text:style-name=\"P%d\">",
                               (int)par->fmt.outline_level, (int)par->fmt.align);
    else dfb_printf(b, "<text:p text:style-name=\"P%d\">", (int)par->fmt.align);
    while (i < par->len) {
        uint8_t aid = par->attr_ids[i];
        const FwTextAttr *a = &doc->attrs.items[aid];
        int j = i;
        if (par->text[i] == '\t') {
            dfb_str(b, "<text:tab/>");
            i++;
            continue;
        }
        dfb_printf(b, "<text:span text:style-name=\"T%u\">", (unsigned)aid);
        while (j < par->len && par->attr_ids[j] == aid && par->text[j] != '\t') {
            if (par->text[j] == FW_FIELD_START) {
                char exp[96];
                int k = j + 1;
                while (k < par->len && par->text[k] != FW_FIELD_END) k++;
                if (k < par->len) k++;
                fw_doc_expand_text(doc, 1, par->text + j, k - j, exp, sizeof(exp));
                xml_escape_dfb(b, exp, (int)strlen(exp));
                j = k;
            } else {
                xml_escape_dfb(b, &par->text[j], 1);
                j++;
            }
        }
        (void)a;
        dfb_str(b, "</text:span>");
        i = j;
    }
    dfb_str(b, is_heading ? "</text:h>\n" : "</text:p>\n");
}

int fw_export_odt(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    static const char *const k_mimetype = "application/vnd.oasis.opendocument.text";
    static const char *const k_manifest =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.2\">"
        "<manifest:file-entry manifest:full-path=\"/\" manifest:media-type=\"application/vnd.oasis.opendocument.text\"/>"
        "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/>"
        "<manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/>"
        "<manifest:file-entry manifest:full-path=\"meta.xml\" manifest:media-type=\"text/xml\"/>"
        "</manifest:manifest>";
    static const char *const k_meta =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<office:document-meta xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
        "xmlns:meta=\"urn:oasis:names:tc:opendocument:xmlns:meta:1.0\" office:version=\"1.2\">"
        "<office:meta><meta:generator>AiWriter " FW_VERSION " (Amiga 68060)</meta:generator></office:meta>"
        "</office:document-meta>";
    static const char *const k_styles =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<office:document-styles xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
        "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" office:version=\"1.2\">"
        "<office:styles><style:style style:name=\"Standard\" style:family=\"paragraph\"/></office:styles>"
        "</office:document-styles>";

    FwZipWriter zw;
    DfBuf content;
    const FwSection *sec;
    int i, p = 0;

    if (!doc || !path) return 0;
    memset(&content, 0, sizeof(content));
    fw_zipw_init(&zw);

    dfb_str(&content,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<office:document-content "
        "xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
        "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
        "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" "
        "xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\" "
        "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" "
        "office:version=\"1.2\"><office:automatic-styles>");

    /* Paragraph alignment styles P0..P3 */
    dfb_str(&content,
        "<style:style style:name=\"P0\" style:family=\"paragraph\"><style:paragraph-properties fo:text-align=\"start\"/></style:style>"
        "<style:style style:name=\"P1\" style:family=\"paragraph\"><style:paragraph-properties fo:text-align=\"center\"/></style:style>"
        "<style:style style:name=\"P2\" style:family=\"paragraph\"><style:paragraph-properties fo:text-align=\"end\"/></style:style>"
        "<style:style style:name=\"P3\" style:family=\"paragraph\"><style:paragraph-properties fo:text-align=\"justify\"/></style:style>");

    for (i = 0; i < doc->attrs.count; i++) {
        const FwTextAttr *a = &doc->attrs.items[i];
        uint32_t c = fw_color_argb(a->color_idx);
        dfb_printf(&content,
            "<style:style style:name=\"T%d\" style:family=\"text\"><style:text-properties "
            "fo:font-size=\"%dpt\" fo:color=\"#%02X%02X%02X\"",
            i, (int)a->size_pt,
            (unsigned)((c >> 16) & 0xFFU), (unsigned)((c >> 8) & 0xFFU), (unsigned)(c & 0xFFU));
        if (a->style_flags & FW_STYLE_BOLD) dfb_str(&content, " fo:font-weight=\"bold\"");
        if (a->style_flags & FW_STYLE_ITALIC) dfb_str(&content, " fo:font-style=\"italic\"");
        if (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER))
            dfb_str(&content, " style:text-underline-style=\"solid\"");
        if (a->style_flags & FW_STYLE_STRIKE)
            dfb_str(&content, " style:text-line-through-style=\"solid\"");
        dfb_str(&content, "/></style:style>");
    }

    dfb_str(&content, "</office:automatic-styles><office:body><office:text>\n");
    sec = &doc->secs[FW_SEC_BODY];
    while (p < sec->count) {
        if (sec->paras[p].fmt.table_flags & FW_TBL_ROW) {
            dfb_str(&content, "<table:table>\n");
            while (p < sec->count && (sec->paras[p].fmt.table_flags & FW_TBL_ROW)) {
                const FwParagraph *par = &sec->paras[p];
                int cstart = 0;
                dfb_str(&content, "<table:table-row>");
                while (cstart <= par->len) {
                    int cend = cstart;
                    while (cend < par->len && par->text[cend] != '\t') cend++;
                    dfb_str(&content, "<table:table-cell><text:p>");
                    if (cend > cstart) xml_escape_dfb(&content, par->text + cstart, cend - cstart);
                    dfb_str(&content, "</text:p></table:table-cell>");
                    if (cend >= par->len) break;
                    cstart = cend + 1;
                }
                dfb_str(&content, "</table:table-row>\n");
                p++;
            }
            dfb_str(&content, "</table:table>\n");
        } else {
            odt_emit_para(&content, doc, &sec->paras[p], sec->paras[p].fmt.outline_level > 0);
            p++;
        }
    }
    dfb_str(&content, "</office:text></office:body></office:document-content>\n");

    fw_zipw_add(&zw, "mimetype", k_mimetype, strlen(k_mimetype));
    fw_zipw_add(&zw, "META-INF/manifest.xml", k_manifest, strlen(k_manifest));
    fw_zipw_add(&zw, "meta.xml", k_meta, strlen(k_meta));
    fw_zipw_add(&zw, "styles.xml", k_styles, strlen(k_styles));
    fw_zipw_add(&zw, "content.xml", content.data, content.len);
    dfb_free(&content);
    return fw_zipw_finish(&zw, path, err, errcap);
}

typedef struct OdtStyle {
    char name[32];
    int  is_para;
    FwTextAttr attr;
    uint8_t align;
} OdtStyle;

static const OdtStyle *odt_find_style(const OdtStyle *styles, int cnt, const char *name)
{
    int i;
    for (i = 0; i < cnt; i++) {
        if (strcmp(styles[i].name, name) == 0) return &styles[i];
    }
    return NULL;
}

int fw_import_odt(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t zlen = 0, xlen = 0, i = 0;
    uint8_t *zbuf = read_entire_file(path, &zlen, 32 * 1024 * 1024);
    uint8_t *xml = NULL;
    OdtStyle *styles = NULL;
    int scnt = 0, max_styles = 64, cur_style = -1;
    int in_body = 0, in_p = 0, in_tbl = 0, in_tc = 0;
    int tbl_row = 0, tbl_col = 0, tbl_repeat = 1;
    FwTextAttr cur_attr, base_attr;
    FwParaFmt cur_pfmt;
    FwParagraph *cur_par = NULL;
    int first_used = 0;
    FwTableGrid grid;
    DfBuf cell_buf;

    if (!zbuf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open ODT %s", path);
        return 0;
    }
    if (!fw_zip_read_entry(zbuf, zlen, "content.xml", &xml, &xlen) || !xml) {
        free(zbuf);
        if (err && errcap) snprintf(err, errcap, "Invalid ODT archive");
        return 0;
    }
    free(zbuf);
    styles = (OdtStyle *)calloc((size_t)max_styles, sizeof(OdtStyle));
    if (!styles) { free(xml); return 0; }

    fw_doc_clear(doc);
    fw_default_attr(&base_attr);
    cur_attr = base_attr;
    fw_default_para_fmt(&cur_pfmt, &doc->setup);
    cur_par = &doc->secs[FW_SEC_BODY].paras[0];
    fw_table_init(&grid);
    memset(&cell_buf, 0, sizeof(cell_buf));

    while (i < xlen) {
        if (xml[i] == '<') {
            size_t end = i + 1;
            int is_close = 0, self_close = 0;
            const char *tag;
            size_t tlen, np;
            char name[48], val[64];
            int nl = 0;

            while (end < xlen && xml[end] != '>') end++;
            if (end >= xlen) break;
            tag = (const char *)(xml + i + 1);
            tlen = end - i - 1;
            if (tlen > 0 && tag[0] == '/') { is_close = 1; tag++; tlen--; }
            if (tlen > 0 && tag[tlen - 1] == '/') { self_close = 1; tlen--; }
            np = 0;
            while (np < tlen && !isspace((unsigned char)tag[np]) && nl < 47) name[nl++] = tag[np++];
            name[nl] = '\0';

            if (!is_close) {
                if (strcmp(name, "style:style") == 0 && !in_body && scnt < max_styles) {
                    cur_style = scnt++;
                    fw_default_attr(&styles[cur_style].attr);
                    styles[cur_style].align = FW_ALIGN_LEFT;
                    if (xml_get_attr(tag, tlen, "style:name", val, sizeof(val)))
                        fw_strlcpy(styles[cur_style].name, val, sizeof(styles[cur_style].name));
                    if (xml_get_attr(tag, tlen, "style:family", val, sizeof(val)) && strcmp(val, "paragraph") == 0)
                        styles[cur_style].is_para = 1;
                } else if (strcmp(name, "style:paragraph-properties") == 0 && cur_style >= 0) {
                    if (xml_get_attr(tag, tlen, "fo:text-align", val, sizeof(val))) {
                        if (strcmp(val, "center") == 0) styles[cur_style].align = FW_ALIGN_CENTER;
                        else if (strcmp(val, "end") == 0 || strcmp(val, "right") == 0) styles[cur_style].align = FW_ALIGN_RIGHT;
                        else if (strcmp(val, "justify") == 0) styles[cur_style].align = FW_ALIGN_FULL;
                    }
                } else if (strcmp(name, "style:text-properties") == 0 && cur_style >= 0) {
                    if (xml_get_attr(tag, tlen, "fo:font-weight", val, sizeof(val)) && strcmp(val, "bold") == 0)
                        styles[cur_style].attr.style_flags |= FW_STYLE_BOLD;
                    if (xml_get_attr(tag, tlen, "fo:font-style", val, sizeof(val)) && strcmp(val, "italic") == 0)
                        styles[cur_style].attr.style_flags |= FW_STYLE_ITALIC;
                    if (xml_get_attr(tag, tlen, "style:text-underline-style", val, sizeof(val)) && strcmp(val, "none") != 0)
                        styles[cur_style].attr.style_flags |= FW_STYLE_UNDERLINE;
                    if (xml_get_attr(tag, tlen, "style:text-line-through-style", val, sizeof(val)) && strcmp(val, "none") != 0)
                        styles[cur_style].attr.style_flags |= FW_STYLE_STRIKE;
                    if (xml_get_attr(tag, tlen, "fo:font-size", val, sizeof(val))) {
                        int pt = atoi(val);
                        if (pt >= 6 && pt <= 96) styles[cur_style].attr.size_pt = (uint8_t)pt;
                    }
                    if (xml_get_attr(tag, tlen, "fo:color", val, sizeof(val)))
                        styles[cur_style].attr.color_idx = parse_hex_color(val);
                } else if (strcmp(name, "office:text") == 0) {
                    in_body = 1;
                } else if (strcmp(name, "table:table") == 0 && in_body) {
                    in_tbl = 1; tbl_row = 0; tbl_col = 0;
                    fw_table_free(&grid); fw_table_init(&grid);
                } else if (strcmp(name, "table:table-row") == 0 && in_tbl) {
                    tbl_col = 0;
                } else if (strcmp(name, "table:table-cell") == 0 && in_tbl) {
                    in_tc = 1; cell_buf.len = 0;
                    if (cell_buf.data) cell_buf.data[0] = '\0';
                    tbl_repeat = 1;
                    if (xml_get_attr(tag, tlen, "table:number-columns-repeated", val, sizeof(val))) {
                        tbl_repeat = atoi(val);
                        if (tbl_repeat < 1) tbl_repeat = 1;
                        if (tbl_repeat > FW_TABLE_MAX_COLS) tbl_repeat = FW_TABLE_MAX_COLS;
                    }
                } else if ((strcmp(name, "text:p") == 0 || strcmp(name, "text:h") == 0) && in_body) {
                    in_p = 1;
                    if (!in_tbl) {
                        fw_default_para_fmt(&cur_pfmt, &doc->setup);
                        cur_attr = base_attr;
                        if (strcmp(name, "text:h") == 0 && xml_get_attr(tag, tlen, "text:outline-level", val, sizeof(val))) {
                            int lv = atoi(val);
                            if (lv >= 1 && lv <= 4) cur_pfmt.outline_level = (uint8_t)lv;
                        }
                        if (xml_get_attr(tag, tlen, "text:style-name", val, sizeof(val))) {
                            const OdtStyle *st = odt_find_style(styles, scnt, val);
                            if (st) cur_pfmt.align = st->align;
                        }
                        cur_par = append_new_para(doc, FW_SEC_BODY, &cur_pfmt, &first_used);
                    }
                } else if (strcmp(name, "text:span") == 0 && in_body) {
                    if (xml_get_attr(tag, tlen, "text:style-name", val, sizeof(val))) {
                        const OdtStyle *st = odt_find_style(styles, scnt, val);
                        if (st) cur_attr = st->attr;
                    }
                } else if (strcmp(name, "text:tab") == 0 && in_p && !in_tbl) {
                    para_push_ch(doc, cur_par, '\t', &cur_attr);
                } else if (strcmp(name, "text:s") == 0 && in_p) {
                    if (in_tbl) dfb_ch(&cell_buf, ' ');
                    else para_push_ch(doc, cur_par, ' ', &cur_attr);
                }
            } else {
                if (strcmp(name, "style:style") == 0) cur_style = -1;
                else if (strcmp(name, "text:span") == 0) cur_attr = base_attr;
                else if (strcmp(name, "text:p") == 0 || strcmp(name, "text:h") == 0) in_p = 0;
                else if (strcmp(name, "table:table-cell") == 0 && in_tbl) {
                    int rep;
                    for (rep = 0; rep < tbl_repeat && tbl_col < FW_TABLE_MAX_COLS; rep++) {
                        if (tbl_repeat > 1 && !(cell_buf.data && cell_buf.len > 0)) { tbl_col++; continue; }
                        fw_table_set_cell(&grid, tbl_row, tbl_col++, cell_buf.data ? cell_buf.data : "");
                    }
                    in_tc = 0;
                } else if (strcmp(name, "table:table-row") == 0 && in_tbl) {
                    tbl_row++;
                } else if (strcmp(name, "table:table") == 0 && in_tbl) {
                    if (grid.rows > 0) {
                        doc->cur_para = doc->secs[FW_SEC_BODY].count - 1;
                        doc->cur_col = doc->secs[FW_SEC_BODY].paras[doc->cur_para].len;
                        fw_table_insert_grid(doc, &grid);
                        cur_par = &doc->secs[FW_SEC_BODY].paras[doc->secs[FW_SEC_BODY].count - 1];
                        first_used = 1;
                    }
                    fw_table_free(&grid); fw_table_init(&grid);
                    in_tbl = 0;
                }
            }
            if (self_close && strcmp(name, "table:table-cell") == 0 && in_tbl) {
                tbl_col += tbl_repeat;
                in_tc = 0;
            }
            i = end + 1;
        } else {
            size_t start = i;
            while (i < xlen && xml[i] != '<') i++;
            if (in_p && i > start) {
                char *dec = (char *)malloc((i - start) + 16);
                if (dec) {
                    fw_decode_xml_entities((const char *)(xml + start), i - start, dec, (i - start) + 16);
                    if (in_tbl && in_tc) dfb_str(&cell_buf, dec);
                    else if (!in_tbl) para_push_str(doc, cur_par, dec, &cur_attr);
                    free(dec);
                }
            }
        }
    }
    fw_table_free(&grid);
    dfb_free(&cell_buf);
    free(styles);
    free(xml);
    doc->active_sec = FW_SEC_BODY;
    doc->cur_para = 0;
    doc->cur_col = 0;
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    doc->modified = 0;
    return 1;
}

/* ==================== HTML5 Exporter & Loader ==================== */
int fw_export_html(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    DfBuf h;
    const FwSection *sec;
    int p = 0, ok;
    if (!doc || !path) return 0;
    memset(&h, 0, sizeof(h));
    dfb_str(&h,
        "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"UTF-8\">\n<title>");
    xml_escape_dfb(&h, doc->filename, (int)strlen(doc->filename));
    dfb_str(&h,
        "</title>\n<style>"
        "body{font-family:Georgia,serif;max-width:760px;margin:24px auto;padding:0 16px;color:#111;line-height:1.4;}"
        "table{border-collapse:collapse;width:100%;margin:12px 0;font-family:sans-serif;font-size:10pt;}"
        "th,td{border:1px solid #8898AA;padding:4px 8px;}"
        "th{background:#DCE6F2;color:#1C4E9A;text-align:left;}"
        "tr.alt td{background:#F4F7FB;}"
        "</style>\n</head>\n<body>\n");

    sec = &doc->secs[FW_SEC_BODY];
    while (p < sec->count) {
        if (sec->paras[p].fmt.table_flags & FW_TBL_ROW) {
            int row_i = 0;
            dfb_str(&h, "<table>\n");
            while (p < sec->count && (sec->paras[p].fmt.table_flags & FW_TBL_ROW)) {
                const FwParagraph *par = &sec->paras[p];
                int cstart = 0, col_i = 0;
                int is_hdr = (par->fmt.table_flags & FW_TBL_HEADER) != 0;
                dfb_str(&h, (par->fmt.table_flags & FW_TBL_ALT) ? "<tr class=\"alt\">" : "<tr>");
                while (cstart <= par->len) {
                    int cend = cstart;
                    const char *tag = is_hdr ? "th" : "td";
                    const char *al = (col_i < par->fmt.tab_count && par->fmt.tabs[col_i].align == FW_TAB_RIGHT)
                                     ? " style=\"text-align:right\"" : "";
                    while (cend < par->len && par->text[cend] != '\t') cend++;
                    dfb_printf(&h, "<%s%s>", tag, al);
                    if (cend > cstart) xml_escape_dfb(&h, par->text + cstart, cend - cstart);
                    dfb_printf(&h, "</%s>", tag);
                    if (cend >= par->len) break;
                    cstart = cend + 1;
                    col_i++;
                }
                dfb_str(&h, "</tr>\n");
                row_i++;
                p++;
            }
            (void)row_i;
            dfb_str(&h, "</table>\n");
        } else {
            const FwParagraph *par = &sec->paras[p];
            int lv = par->fmt.outline_level;
            const char *al = par->fmt.align == FW_ALIGN_CENTER ? "center" :
                             (par->fmt.align == FW_ALIGN_RIGHT ? "right" :
                             (par->fmt.align == FW_ALIGN_FULL ? "justify" : "left"));
            int i = 0;
            if (lv >= 1 && lv <= 4) dfb_printf(&h, "<h%d style=\"text-align:%s\">", lv, al);
            else dfb_printf(&h, "<p style=\"text-align:%s\">", al);
            while (i < par->len) {
                uint8_t aid = par->attr_ids[i];
                const FwTextAttr *a = &doc->attrs.items[aid];
                uint32_t col = fw_color_argb(a->color_idx);
                int j = i;
                dfb_printf(&h, "<span style=\"font-size:%dpt;color:#%02X%02X%02X\">",
                           (int)a->size_pt,
                           (unsigned)((col >> 16) & 0xFFU),
                           (unsigned)((col >> 8) & 0xFFU),
                           (unsigned)(col & 0xFFU));
                if (a->style_flags & FW_STYLE_BOLD) dfb_str(&h, "<b>");
                if (a->style_flags & FW_STYLE_ITALIC) dfb_str(&h, "<i>");
                if (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER)) dfb_str(&h, "<u>");
                if (a->style_flags & FW_STYLE_STRIKE) dfb_str(&h, "<s>");
                if (a->position == FW_POS_SUPER) dfb_str(&h, "<sup>");
                else if (a->position == FW_POS_SUB) dfb_str(&h, "<sub>");
                while (j < par->len && par->attr_ids[j] == aid) {
                    if (par->text[j] == FW_FIELD_START) {
                        char exp[96];
                        int k = j + 1;
                        while (k < par->len && par->text[k] != FW_FIELD_END) k++;
                        if (k < par->len) k++;
                        fw_doc_expand_text(doc, 1, par->text + j, k - j, exp, sizeof(exp));
                        xml_escape_dfb(&h, exp, (int)strlen(exp));
                        j = k;
                    } else if (par->text[j] == '\t') {
                        dfb_str(&h, "&emsp;");
                        j++;
                    } else {
                        xml_escape_dfb(&h, &par->text[j], 1);
                        j++;
                    }
                }
                if (a->position == FW_POS_SUB) dfb_str(&h, "</sub>");
                else if (a->position == FW_POS_SUPER) dfb_str(&h, "</sup>");
                if (a->style_flags & FW_STYLE_STRIKE) dfb_str(&h, "</s>");
                if (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER)) dfb_str(&h, "</u>");
                if (a->style_flags & FW_STYLE_ITALIC) dfb_str(&h, "</i>");
                if (a->style_flags & FW_STYLE_BOLD) dfb_str(&h, "</b>");
                dfb_str(&h, "</span>");
                i = j;
            }
            if (lv >= 1 && lv <= 4) dfb_printf(&h, "</h%d>\n", lv);
            else dfb_str(&h, "</p>\n");
            p++;
        }
    }
    dfb_str(&h, "</body>\n</html>\n");
    ok = write_entire_file(path, h.data, h.len, err, errcap);
    dfb_free(&h);
    return ok;
}

static void apply_inline_css(const char *css, FwTextAttr *attr, FwParaFmt *pfmt)
{
    const char *p;
    if (!css) return;
    if (attr) {
        if ((p = strstr(css, "font-weight")) != NULL) {
            if (strstr(p, "bold")) attr->style_flags |= FW_STYLE_BOLD;
        }
        if ((p = strstr(css, "font-style")) != NULL) {
            if (strstr(p, "italic")) attr->style_flags |= FW_STYLE_ITALIC;
        }
        if ((p = strstr(css, "text-decoration")) != NULL) {
            if (strstr(p, "underline")) attr->style_flags |= FW_STYLE_UNDERLINE;
            if (strstr(p, "line-through")) attr->style_flags |= FW_STYLE_STRIKE;
        }
        if ((p = strstr(css, "color:")) != NULL || (p = strstr(css, "color :")) != NULL) {
            char cbuf[32];
            int ci = 0;
            p = strchr(p, ':');
            if (p) {
                p++;
                while (*p == ' ') p++;
                while (*p && *p != ';' && *p != '"' && ci < 31) cbuf[ci++] = *p++;
                cbuf[ci] = '\0';
                attr->color_idx = parse_hex_color(cbuf);
            }
        }
        if ((p = strstr(css, "font-size")) != NULL) {
            p = strchr(p, ':');
            if (p) {
                int pt = atoi(p + 1);
                if (pt >= 6 && pt <= 96) attr->size_pt = (uint8_t)pt;
            }
        }
    }
    if (pfmt) {
        if ((p = strstr(css, "text-align")) != NULL) {
            if (strstr(p, "center")) pfmt->align = FW_ALIGN_CENTER;
            else if (strstr(p, "right") || strstr(p, "end")) pfmt->align = FW_ALIGN_RIGHT;
            else if (strstr(p, "justify")) pfmt->align = FW_ALIGN_FULL;
            else pfmt->align = FW_ALIGN_LEFT;
        }
    }
}

int fw_import_html_mem(FwDocument *doc, const uint8_t *buf, size_t sz, char *err, size_t errcap)
{
    size_t i = 0;
    FwTextAttr attr_stk[16];
    int adepth = 0;
    FwParaFmt pfmt;
    FwParagraph *cur_par = NULL;
    int first_used = 0;
    int skip_tag = 0, in_tbl = 0, in_tc = 0, tbl_row = 0, tbl_col = 0;
    FwTableGrid grid;
    DfBuf cell_buf;
    int last_was_space = 1;

    if (!doc || !buf || sz == 0) {
        if (err && errcap) snprintf(err, errcap, "Empty HTML buffer");
        return 0;
    }
    fw_doc_clear(doc);
    fw_default_attr(&attr_stk[0]);
    fw_default_para_fmt(&pfmt, &doc->setup);
    cur_par = &doc->secs[FW_SEC_BODY].paras[0];
    fw_table_init(&grid);
    memset(&cell_buf, 0, sizeof(cell_buf));

    while (i < sz) {
        if (buf[i] == '<') {
            size_t end = i + 1;
            int is_close = 0;
            const char *tag;
            size_t tlen, np;
            char name[32], style[160];
            int nl = 0;

            if (i + 3 < sz && memcmp(buf + i, "<!--", 4) == 0) {
                const char *ce = strstr((const char *)(buf + i + 4), "-->");
                i = ce ? (size_t)((const uint8_t *)ce - buf) + 3 : sz;
                continue;
            }
            while (end < sz && buf[end] != '>') end++;
            if (end >= sz) break;
            tag = (const char *)(buf + i + 1);
            tlen = end - i - 1;
            if (tlen > 0 && tag[0] == '/') { is_close = 1; tag++; tlen--; }
            if (tlen > 0 && tag[tlen - 1] == '/') tlen--;
            np = 0;
            while (np < tlen && !isspace((unsigned char)tag[np]) && nl < 31) name[nl++] = (char)tolower((unsigned char)tag[np++]);
            name[nl] = '\0';

            if (!is_close) {
                if (strcmp(name, "head") == 0 || strcmp(name, "script") == 0 || strcmp(name, "style") == 0) {
                    skip_tag++;
                } else if (!skip_tag) {
                    if (strcmp(name, "table") == 0) {
                        in_tbl = 1; tbl_row = 0; tbl_col = 0;
                        fw_table_free(&grid); fw_table_init(&grid);
                    } else if (strcmp(name, "tr") == 0 && in_tbl) {
                        tbl_col = 0;
                    } else if ((strcmp(name, "td") == 0 || strcmp(name, "th") == 0) && in_tbl) {
                        in_tc = 1; cell_buf.len = 0;
                        if (cell_buf.data) cell_buf.data[0] = '\0';
                    } else if (strcmp(name, "p") == 0 || strcmp(name, "div") == 0 || strcmp(name, "li") == 0 ||
                               (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && name[2] == '\0')) {
                        if (!in_tbl) {
                            fw_default_para_fmt(&pfmt, &doc->setup);
                            if (xml_get_attr(tag, tlen, "style", style, sizeof(style)))
                                apply_inline_css(style, NULL, &pfmt);
                            if (name[0] == 'h' && name[1] >= '1' && name[1] <= '4') {
                                pfmt.outline_level = (uint8_t)(name[1] - '0');
                                if (adepth + 1 < 16) { attr_stk[adepth + 1] = attr_stk[adepth]; adepth++; }
                                attr_stk[adepth].style_flags |= FW_STYLE_BOLD;
                                attr_stk[adepth].size_pt = (uint8_t)(22 - (name[1] - '1') * 3);
                                attr_stk[adepth].font_id = FW_FONT_SOFTSANS;
                            }
                            cur_par = append_new_para(doc, FW_SEC_BODY, &pfmt, &first_used);
                            if (strcmp(name, "li") == 0) para_push_str(doc, cur_par, "* ", &attr_stk[adepth]);
                            last_was_space = 1;
                        }
                    } else if (strcmp(name, "br") == 0) {
                        if (!in_tbl) cur_par = fw_sec_add_para(&doc->secs[FW_SEC_BODY], doc->secs[FW_SEC_BODY].count, &pfmt);
                        else dfb_ch(&cell_buf, ' ');
                        last_was_space = 1;
                    } else if (strcmp(name, "b") == 0 || strcmp(name, "strong") == 0 ||
                               strcmp(name, "i") == 0 || strcmp(name, "em") == 0 ||
                               strcmp(name, "u") == 0 || strcmp(name, "s") == 0 ||
                               strcmp(name, "sup") == 0 || strcmp(name, "sub") == 0 ||
                               strcmp(name, "span") == 0 || strcmp(name, "code") == 0) {
                        if (adepth + 1 < 16) {
                            attr_stk[adepth + 1] = attr_stk[adepth];
                            adepth++;
                        }
                        if (strcmp(name, "b") == 0 || strcmp(name, "strong") == 0) attr_stk[adepth].style_flags |= FW_STYLE_BOLD;
                        else if (strcmp(name, "i") == 0 || strcmp(name, "em") == 0) attr_stk[adepth].style_flags |= FW_STYLE_ITALIC;
                        else if (strcmp(name, "u") == 0) attr_stk[adepth].style_flags |= FW_STYLE_UNDERLINE;
                        else if (strcmp(name, "s") == 0) attr_stk[adepth].style_flags |= FW_STYLE_STRIKE;
                        else if (strcmp(name, "sup") == 0) attr_stk[adepth].position = FW_POS_SUPER;
                        else if (strcmp(name, "sub") == 0) attr_stk[adepth].position = FW_POS_SUB;
                        else if (strcmp(name, "code") == 0) attr_stk[adepth].font_id = FW_FONT_COURIER;
                        if (xml_get_attr(tag, tlen, "style", style, sizeof(style)))
                            apply_inline_css(style, &attr_stk[adepth], NULL);
                    }
                }
            } else {
                if (strcmp(name, "head") == 0 || strcmp(name, "script") == 0 || strcmp(name, "style") == 0) {
                    if (skip_tag > 0) skip_tag--;
                } else if (!skip_tag) {
                    if ((strcmp(name, "td") == 0 || strcmp(name, "th") == 0) && in_tbl) {
                        fw_table_set_cell(&grid, tbl_row, tbl_col++, cell_buf.data ? cell_buf.data : "");
                        in_tc = 0;
                    } else if (strcmp(name, "tr") == 0 && in_tbl) {
                        tbl_row++;
                    } else if (strcmp(name, "table") == 0 && in_tbl) {
                        if (grid.rows > 0) {
                            doc->cur_para = doc->secs[FW_SEC_BODY].count - 1;
                            doc->cur_col = doc->secs[FW_SEC_BODY].paras[doc->cur_para].len;
                            fw_table_insert_grid(doc, &grid);
                            cur_par = &doc->secs[FW_SEC_BODY].paras[doc->secs[FW_SEC_BODY].count - 1];
                            first_used = 1;
                        }
                        fw_table_free(&grid); fw_table_init(&grid);
                        in_tbl = 0;
                    } else if (strcmp(name, "b") == 0 || strcmp(name, "strong") == 0 ||
                               strcmp(name, "i") == 0 || strcmp(name, "em") == 0 ||
                               strcmp(name, "u") == 0 || strcmp(name, "s") == 0 ||
                               strcmp(name, "sup") == 0 || strcmp(name, "sub") == 0 ||
                               strcmp(name, "span") == 0 || strcmp(name, "code") == 0 ||
                               (name[0] == 'h' && name[1] >= '1' && name[1] <= '4' && name[2] == '\0')) {
                        if (adepth > 0) adepth--;
                    }
                }
            }
            i = end + 1;
        } else {
            size_t start = i;
            while (i < sz && buf[i] != '<') i++;
            if (!skip_tag && i > start) {
                char *dec = (char *)malloc((i - start) + 16);
                if (dec) {
                    size_t k;
                    fw_decode_xml_entities((const char *)(buf + start), i - start, dec, (i - start) + 16);
                    for (k = 0; dec[k]; k++) {
                        unsigned char c = (unsigned char)dec[k];
                        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                            if (!last_was_space) {
                                if (in_tbl && in_tc) dfb_ch(&cell_buf, ' ');
                                else if (!in_tbl) para_push_ch(doc, cur_par, ' ', &attr_stk[adepth]);
                                last_was_space = 1;
                            }
                        } else {
                            if (in_tbl && in_tc) dfb_ch(&cell_buf, (char)c);
                            else if (!in_tbl) {
                                if (!first_used) first_used = 1;
                                para_push_ch(doc, cur_par, (char)c, &attr_stk[adepth]);
                            }
                            last_was_space = 0;
                        }
                    }
                    free(dec);
                }
            }
        }
    }
    fw_table_free(&grid);
    dfb_free(&cell_buf);
    doc->active_sec = FW_SEC_BODY;
    doc->cur_para = 0;
    doc->cur_col = 0;
    doc->modified = 0;
    return 1;
}

int fw_import_html(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t sz = 0;
    uint8_t *buf = read_entire_file(path, &sz, 16 * 1024 * 1024);
    int ok;
    if (!buf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open HTML %s", path);
        return 0;
    }
    ok = fw_import_html_mem(doc, buf, sz, err, errcap);
    free(buf);
    if (ok) fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    return ok;
}

/* ==================== Markdown Exporter & Loader ==================== */
int fw_export_markdown(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    DfBuf m;
    const FwSection *sec;
    int p = 0, ok;
    if (!doc || !path) return 0;
    memset(&m, 0, sizeof(m));
    sec = &doc->secs[FW_SEC_BODY];
    while (p < sec->count) {
        if (sec->paras[p].fmt.table_flags & FW_TBL_ROW) {
            int row_i = 0;
            while (p < sec->count && (sec->paras[p].fmt.table_flags & FW_TBL_ROW)) {
                const FwParagraph *par = &sec->paras[p];
                int cstart = 0, col_i = 0, ncols = 0;
                dfb_str(&m, "|");
                while (cstart <= par->len) {
                    int cend = cstart;
                    while (cend < par->len && par->text[cend] != '\t') cend++;
                    dfb_ch(&m, ' ');
                    if (cend > cstart) dfb_bytes(&m, par->text + cstart, (size_t)(cend - cstart));
                    dfb_str(&m, " |");
                    ncols++;
                    if (cend >= par->len) break;
                    cstart = cend + 1;
                    col_i++;
                }
                (void)col_i;
                dfb_ch(&m, '\n');
                if (row_i == 0) {
                    int k;
                    dfb_str(&m, "|");
                    for (k = 0; k < ncols; k++) {
                        if (k < par->fmt.tab_count && par->fmt.tabs[k].align == FW_TAB_RIGHT) dfb_str(&m, " ---: |");
                        else dfb_str(&m, " --- |");
                    }
                    dfb_ch(&m, '\n');
                }
                row_i++;
                p++;
            }
            dfb_ch(&m, '\n');
        } else {
            const FwParagraph *par = &sec->paras[p];
            int lv = par->fmt.outline_level;
            int i = 0, k;
            if (lv >= 1 && lv <= 4) {
                for (k = 0; k < lv; k++) dfb_ch(&m, '#');
                dfb_ch(&m, ' ');
            }
            while (i < par->len) {
                uint8_t aid = par->attr_ids[i];
                const FwTextAttr *a = &doc->attrs.items[aid];
                int j = i;
                int b = (a->style_flags & FW_STYLE_BOLD) && lv == 0;
                int it = (a->style_flags & FW_STYLE_ITALIC) != 0;
                int st = (a->style_flags & FW_STYLE_STRIKE) != 0;
                if (b) dfb_str(&m, "**");
                if (it) dfb_ch(&m, '*');
                if (st) dfb_str(&m, "~~");
                while (j < par->len && par->attr_ids[j] == aid) {
                    if (par->text[j] == FW_FIELD_START) {
                        char exp[96];
                        int ek = j + 1;
                        while (ek < par->len && par->text[ek] != FW_FIELD_END) ek++;
                        if (ek < par->len) ek++;
                        fw_doc_expand_text(doc, 1, par->text + j, ek - j, exp, sizeof(exp));
                        dfb_str(&m, exp);
                        j = ek;
                    } else {
                        dfb_ch(&m, par->text[j++]);
                    }
                }
                if (st) dfb_str(&m, "~~");
                if (it) dfb_ch(&m, '*');
                if (b) dfb_str(&m, "**");
                i = j;
            }
            dfb_str(&m, "\n\n");
            p++;
        }
    }
    ok = write_entire_file(path, m.data, m.len, err, errcap);
    dfb_free(&m);
    return ok;
}

static void md_emit_inline(FwDocument *doc, FwParagraph *par, const char *s, const FwTextAttr *base)
{
    FwTextAttr a = *base;
    int bold = 0, ital = 0, strike = 0, code = 0;
    while (*s) {
        if (!code && s[0] == '*' && s[1] == '*') {
            bold = !bold;
            if (bold) a.style_flags |= FW_STYLE_BOLD; else a.style_flags &= (uint8_t)~FW_STYLE_BOLD;
            s += 2;
        } else if (!code && s[0] == '~' && s[1] == '~') {
            strike = !strike;
            if (strike) a.style_flags |= FW_STYLE_STRIKE; else a.style_flags &= (uint8_t)~FW_STYLE_STRIKE;
            s += 2;
        } else if (!code && s[0] == '*') {
            ital = !ital;
            if (ital) a.style_flags |= FW_STYLE_ITALIC; else a.style_flags &= (uint8_t)~FW_STYLE_ITALIC;
            s++;
        } else if (s[0] == '`') {
            code = !code;
            a.font_id = code ? FW_FONT_COURIER : base->font_id;
            s++;
        } else {
            para_push_ch(doc, par, *s++, &a);
        }
    }
}

static int md_is_separator_row(const char *line)
{
    int saw_dash = 0;
    while (*line) {
        if (*line == '-') saw_dash = 1;
        else if (*line != '|' && *line != ':' && *line != ' ' && *line != '\t') return 0;
        line++;
    }
    return saw_dash;
}

int fw_import_markdown_mem(FwDocument *doc, const uint8_t *buf, size_t sz, char *err, size_t errcap)
{
    size_t pos = 0;
    int first_used = 0, in_tbl = 0, tbl_row = 0;
    FwTableGrid grid;
    char *line = NULL;
    size_t lcap = 4096;

    if (!doc || !buf || sz == 0) {
        if (err && errcap) snprintf(err, errcap, "Empty Markdown buffer");
        return 0;
    }
    line = (char *)malloc(lcap);
    if (!line) return 0;
    fw_doc_clear(doc);
    fw_table_init(&grid);

    if (sz >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF) pos = 3;

    while (pos <= sz) {
        size_t start = pos, llen;
        char *l;
        while (pos < sz && buf[pos] != '\n') pos++;
        llen = pos - start;
        if (llen > 0 && buf[start + llen - 1] == '\r') llen--;
        if (llen + 1 > lcap) {
            char *nl = (char *)realloc(line, llen + 64);
            if (!nl) break;
            line = nl; lcap = llen + 64;
        }
        if (llen > 0) memcpy(line, buf + start, llen);
        line[llen] = '\0';
        if (pos < sz) pos++;
        l = line;

        if (l[0] == '|' && strchr(l + 1, '|')) {
            if (!md_is_separator_row(l)) {
                int col = 0;
                char *p = l + 1;
                in_tbl = 1;
                while (*p && col < FW_TABLE_MAX_COLS) {
                    char *bar = strchr(p, '|');
                    char cell[256];
                    size_t clen;
                    if (bar) clen = (size_t)(bar - p);
                    else clen = strlen(p);
                    if (clen >= sizeof(cell)) clen = sizeof(cell) - 1;
                    memcpy(cell, p, clen);
                    cell[clen] = '\0';
                    while (clen > 0 && isspace((unsigned char)cell[clen - 1])) cell[--clen] = '\0';
                    {
                        char *cs = cell;
                        while (*cs && isspace((unsigned char)*cs)) cs++;
                        fw_table_set_cell(&grid, tbl_row, col++, cs);
                    }
                    if (!bar) break;
                    p = bar + 1;
                    if (!*p) break;
                }
                tbl_row++;
            }
            if (pos < sz) continue;
        }
        if (in_tbl) {
            doc->cur_para = doc->secs[FW_SEC_BODY].count - 1;
            doc->cur_col = doc->secs[FW_SEC_BODY].paras[doc->cur_para].len;
            fw_table_insert_grid(doc, &grid);
            fw_table_free(&grid); fw_table_init(&grid);
            in_tbl = 0; tbl_row = 0; first_used = 1;
        }
        if (!*l) {
            if (pos >= sz) break;
            continue;
        }
        {
            FwParaFmt pf;
            FwTextAttr attr;
            FwParagraph *par;
            fw_default_para_fmt(&pf, &doc->setup);
            fw_default_attr(&attr);
            if (l[0] == '#') {
                int lv = 0;
                while (*l == '#' && lv < 4) { lv++; l++; }
                while (*l == ' ') l++;
                pf.outline_level = (uint8_t)lv;
                attr.font_id = FW_FONT_SOFTSANS;
                attr.style_flags = FW_STYLE_BOLD;
                attr.size_pt = (uint8_t)(22 - (lv - 1) * 3);
            } else if (strcmp(l, "---") == 0 || strcmp(l, "***") == 0) {
                l = "________________________________________";
                attr.color_idx = FW_COL_GREY;
            }
            par = append_new_para(doc, FW_SEC_BODY, &pf, &first_used);
            md_emit_inline(doc, par, l, &attr);
        }
        if (pos >= sz) break;
    }
    if (grid.rows > 0) {
        doc->cur_para = doc->secs[FW_SEC_BODY].count - 1;
        doc->cur_col = doc->secs[FW_SEC_BODY].paras[doc->cur_para].len;
        fw_table_insert_grid(doc, &grid);
    }
    fw_table_free(&grid);
    free(line);
    doc->active_sec = FW_SEC_BODY;
    doc->cur_para = 0;
    doc->cur_col = 0;
    doc->modified = 0;
    return 1;
}

int fw_import_markdown(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t sz = 0;
    uint8_t *buf = read_entire_file(path, &sz, 16 * 1024 * 1024);
    int ok;
    if (!buf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open Markdown %s", path);
        return 0;
    }
    ok = fw_import_markdown_mem(doc, buf, sz, err, errcap);
    free(buf);
    if (ok) fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    return ok;
}

/* ==================== AmigaGuide Exporter & Loader ==================== */
int fw_export_amigaguide(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    DfBuf g;
    const FwSection *sec;
    int p, ok;
    if (!doc || !path) return 0;
    memset(&g, 0, sizeof(g));
    dfb_str(&g, "@database AiWriter.guide\n@master AiWriter.guide\n\n@node Main \"");
    dfb_str(&g, doc->filename);
    dfb_str(&g, "\"\n");
    sec = &doc->secs[FW_SEC_BODY];
    for (p = 0; p < sec->count; p++) {
        const FwParagraph *par = &sec->paras[p];
        int i = 0;
        while (i < par->len) {
            uint8_t aid = par->attr_ids[i];
            const FwTextAttr *a = &doc->attrs.items[aid];
            int j = i;
            if (a->style_flags & FW_STYLE_BOLD) dfb_str(&g, "@{b}");
            if (a->style_flags & FW_STYLE_ITALIC) dfb_str(&g, "@{i}");
            if (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER)) dfb_str(&g, "@{u}");
            while (j < par->len && par->attr_ids[j] == aid) dfb_ch(&g, par->text[j++]);
            if (a->style_flags & (FW_STYLE_UNDERLINE | FW_STYLE_DBLUNDER)) dfb_str(&g, "@{uu}");
            if (a->style_flags & FW_STYLE_ITALIC) dfb_str(&g, "@{ui}");
            if (a->style_flags & FW_STYLE_BOLD) dfb_str(&g, "@{ub}");
            i = j;
        }
        dfb_ch(&g, '\n');
    }
    dfb_str(&g, "@endnode\n");
    ok = write_entire_file(path, g.data, g.len, err, errcap);
    dfb_free(&g);
    return ok;
}

int fw_import_amigaguide(FwDocument *doc, const char *path, char *err, size_t errcap)
{
    size_t sz = 0, pos = 0;
    uint8_t *buf = read_entire_file(path, &sz, 16 * 1024 * 1024);
    FwTextAttr attr, base_attr;
    int first_used = 0;

    if (!buf) {
        if (err && errcap) snprintf(err, errcap, "Cannot open AmigaGuide %s", path);
        return 0;
    }
    fw_doc_clear(doc);
    fw_default_attr(&base_attr);
    attr = base_attr;

    while (pos < sz) {
        size_t start = pos, llen;
        char line[1024];
        FwParaFmt pf;
        FwParagraph *par;
        const char *p;
        while (pos < sz && buf[pos] != '\n') pos++;
        llen = pos - start;
        if (llen > 0 && buf[start + llen - 1] == '\r') llen--;
        if (llen >= sizeof(line)) llen = sizeof(line) - 1;
        if (llen > 0) memcpy(line, buf + start, llen);
        line[llen] = '\0';
        if (pos < sz) pos++;

        if (fw_strncasecmp(line, "@database", 9) == 0 ||
            fw_strncasecmp(line, "@master", 7) == 0 ||
            fw_strncasecmp(line, "@endnode", 8) == 0 ||
            fw_strncasecmp(line, "@remark", 7) == 0 ||
            fw_strncasecmp(line, "@$VER:", 6) == 0 ||
            fw_strncasecmp(line, "@font", 5) == 0 ||
            fw_strncasecmp(line, "@wordwrap", 9) == 0) {
            continue;
        }
        fw_default_para_fmt(&pf, &doc->setup);
        if (fw_strncasecmp(line, "@node ", 6) == 0) {
            const char *q = strchr(line + 6, '"');
            char title[128];
            FwTextAttr ha = base_attr;
            ha.font_id = FW_FONT_SOFTSANS;
            ha.size_pt = 16;
            ha.style_flags = FW_STYLE_BOLD;
            ha.color_idx = FW_COL_BLUE;
            pf.outline_level = 1;
            if (q) {
                const char *q2 = strchr(q + 1, '"');
                size_t tl = q2 ? (size_t)(q2 - q - 1) : strlen(q + 1);
                if (tl >= sizeof(title)) tl = sizeof(title) - 1;
                memcpy(title, q + 1, tl); title[tl] = '\0';
            } else {
                fw_strlcpy(title, line + 6, sizeof(title));
            }
            par = append_new_para(doc, FW_SEC_BODY, &pf, &first_used);
            para_push_str(doc, par, title, &ha);
            continue;
        }
        par = append_new_para(doc, FW_SEC_BODY, &pf, &first_used);
        p = line;
        while (*p) {
            if (p[0] == '@' && p[1] == '{') {
                const char *cl = strchr(p + 2, '}');
                if (cl) {
                    size_t tl = (size_t)(cl - p - 2);
                    char cmd[128];
                    if (tl >= sizeof(cmd)) tl = sizeof(cmd) - 1;
                    memcpy(cmd, p + 2, tl); cmd[tl] = '\0';
                    if (fw_strcasecmp(cmd, "b") == 0) attr.style_flags |= FW_STYLE_BOLD;
                    else if (fw_strcasecmp(cmd, "ub") == 0) attr.style_flags &= (uint8_t)~FW_STYLE_BOLD;
                    else if (fw_strcasecmp(cmd, "i") == 0) attr.style_flags |= FW_STYLE_ITALIC;
                    else if (fw_strcasecmp(cmd, "ui") == 0) attr.style_flags &= (uint8_t)~FW_STYLE_ITALIC;
                    else if (fw_strcasecmp(cmd, "u") == 0) attr.style_flags |= FW_STYLE_UNDERLINE;
                    else if (fw_strcasecmp(cmd, "uu") == 0) attr.style_flags &= (uint8_t)~FW_STYLE_UNDERLINE;
                    else if (cmd[0] == '"') {
                        const char *q2 = strchr(cmd + 1, '"');
                        if (q2) {
                            FwTextAttr la = attr;
                            char lbl[96];
                            size_t ll = (size_t)(q2 - cmd - 1);
                            if (ll >= sizeof(lbl)) ll = sizeof(lbl) - 1;
                            memcpy(lbl, cmd + 1, ll); lbl[ll] = '\0';
                            la.color_idx = FW_COL_BLUE;
                            la.style_flags |= FW_STYLE_UNDERLINE;
                            para_push_str(doc, par, lbl, &la);
                        }
                    }
                    p = cl + 1;
                    continue;
                }
            }
            para_push_ch(doc, par, *p++, &attr);
        }
    }
    free(buf);
    doc->active_sec = FW_SEC_BODY;
    doc->cur_para = 0;
    doc->cur_col = 0;
    fw_strlcpy(doc->filename, path, sizeof(doc->filename));
    doc->modified = 0;
    return 1;
}

/* ==================== CSV Table Exporter ==================== */
int fw_export_csv(const FwDocument *doc, const char *path, char *err, size_t errcap)
{
    FILE *fp;
    const FwSection *sec;
    int p, wrote = 0;
    if (!doc || !path) return 0;
    fp = fopen(path, "w");
    if (!fp) {
        if (err && errcap) snprintf(err, errcap, "Cannot write %s", path);
        return 0;
    }
    sec = &doc->secs[FW_SEC_BODY];
    for (p = 0; p < sec->count; p++) {
        const FwParagraph *par = &sec->paras[p];
        if ((par->fmt.table_flags & FW_TBL_ROW) || (par->text && strchr(par->text, '\t'))) {
            int cstart = 0, first = 1;
            while (cstart <= par->len) {
                int cend = cstart, need_q = 0, k;
                while (cend < par->len && par->text[cend] != '\t') cend++;
                if (!first) fputc(',', fp);
                first = 0;
                for (k = cstart; k < cend; k++) {
                    if (par->text[k] == ',' || par->text[k] == '"' || par->text[k] == '\n') { need_q = 1; break; }
                }
                if (need_q) fputc('"', fp);
                for (k = cstart; k < cend; k++) {
                    if (par->text[k] == '"') fputc('"', fp);
                    fputc(par->text[k], fp);
                }
                if (need_q) fputc('"', fp);
                if (cend >= par->len) break;
                cstart = cend + 1;
            }
            fputc('\n', fp);
            wrote = 1;
        }
    }
    if (!wrote) {
        for (p = 0; p < sec->count; p++) {
            fprintf(fp, "\"%s\"\n", sec->paras[p].text ? sec->paras[p].text : "");
        }
    }
    fclose(fp);
    return 1;
}
