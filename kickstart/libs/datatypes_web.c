#include "wb_port.h"
#include "datatypes/datatypes.h"

/* Clean-room Web Format DataTypes (13 formats):
 *   HTML, CSS, JavaScript, JSON, XML/XHTML/RSS/Atom, SVG/SVGZ (integer rasterizer),
 *   WOFF 1.0, WOFF2 (header/table summary; Brotli dict stays on disk),
 *   Ogg Vorbis/Opus, WebM (EBML/Matroska), Brotli (.br), WebAssembly (.wasm), MHTML.
 * Pure integer C11, zero <math.h>/-lm/%f, MSVC -Werror clean. */

static inline int dw_is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static inline char dw_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static inline int dw_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static const char *dw_find_ci(const char *hay, const char *end, const char *needle) {
    size_t nl = wb_strlen(needle);
    if (nl == 0 || !hay) return NULL;
    for (const char *p = hay; p + nl <= end; p++) {
        size_t i = 0;
        while (i < nl && dw_lower(p[i]) == dw_lower(needle[i])) i++;
        if (i == nl) return p;
    }
    return NULL;
}

static void dw_sb_init(char **buf, ULONG *len, ULONG *cap, ULONG init_cap) {
    *buf = (char *)wb_malloc(init_cap ? init_cap : 256U);
    *len = 0;
    *cap = *buf ? (init_cap ? init_cap : 256U) : 0;
    if (*buf) (*buf)[0] = 0;
}

static void dw_sb_putc(char **buf, ULONG *len, ULONG *cap, char c) {
    if (!*buf) return;
    if (*len + 2U >= *cap) {
        if (*cap >= 262144U) return;
        ULONG nc = *cap * 2U;
        char *nb = (char *)wb_malloc(nc);
        if (!nb) return;
        wb_memcpy(nb, *buf, *len);
        wb_free(*buf);
        *buf = nb;
        *cap = nc;
    }
    (*buf)[(*len)++] = c;
    (*buf)[*len] = 0;
}

static void dw_sb_write(char **buf, ULONG *len, ULONG *cap, const char *s, ULONG slen) {
    if (!*buf || !s || slen == 0) return;
    if (*len + slen + 1U > *cap) {
        if (*len + 1U >= 262144U) return;
        ULONG nc = *cap ? *cap : 256U;
        while (nc < *len + slen + 1U && nc < 262144U) nc *= 2U;
        if (nc > 262144U) nc = 262144U;
        if (nc > *cap) {
            char *nb = (char *)wb_malloc(nc);
            if (!nb) return;
            wb_memcpy(nb, *buf, *len);
            wb_free(*buf);
            *buf = nb;
            *cap = nc;
        }
    }
    ULONG avail = (*cap > *len + 1U) ? (*cap - *len - 1U) : 0U;
    ULONG cp = (slen < avail) ? slen : avail;
    if (cp > 0) {
        wb_memcpy(*buf + *len, s, (size_t)cp);
        *len += cp;
        (*buf)[*len] = 0;
    }
}

static void dw_sb_puts(char **buf, ULONG *len, ULONG *cap, const char *s) {
    if (!s) return;
    dw_sb_write(buf, len, cap, s, (ULONG)wb_strlen(s));
}

static ULONG dw_read_leb128(const UBYTE *d, ULONG len, ULONG *pos) {
    ULONG val = 0, shift = 0;
    while (*pos < len && shift < 35U) {
        UBYTE b = d[(*pos)++];
        val |= (ULONG)(b & 0x7FU) << shift;
        if (!(b & 0x80U)) break;
        shift += 7U;
    }
    return val;
}

static ULONG dw_read_base128(const UBYTE *d, ULONG len, ULONG *pos) {
    ULONG val = 0;
    for (int i = 0; i < 5 && *pos < len; i++) {
        UBYTE b = d[(*pos)++];
        val = (val << 7) | (ULONG)(b & 0x7FU);
        if (!(b & 0x80U)) break;
    }
    return val;
}

static void dw_set_text(dt_object_t *out, ULONG gid, char *buf, ULONG len) {
    if (out->text_buf) wb_free(out->text_buf);
    out->text_buf = buf;
    out->text_len = len;
    out->dt_GroupID = gid;
}

/* ==================== 1. HTML ==================== */
static char dw_decode_entity(const char **pp, const char *end) {
    const char *p = *pp;
    if (p >= end || *p != '&') return 0;
    const char *semi = p + 1;
    while (semi < end && semi < p + 10 && *semi != ';') semi++;
    if (semi >= end || *semi != ';') return '&';
    size_t elen = (size_t)(semi - (p + 1));
    char ch = '?';
    if (elen == 3 && wb_strnicmp(p + 1, "amp", 3) == 0) ch = '&';
    else if (elen == 2 && wb_strnicmp(p + 1, "lt", 2) == 0) ch = '<';
    else if (elen == 2 && wb_strnicmp(p + 1, "gt", 2) == 0) ch = '>';
    else if (elen == 4 && wb_strnicmp(p + 1, "quot", 4) == 0) ch = '"';
    else if (elen == 4 && wb_strnicmp(p + 1, "apos", 4) == 0) ch = '\'';
    else if (elen == 4 && wb_strnicmp(p + 1, "nbsp", 4) == 0) ch = ' ';
    else if (elen == 5 && wb_strnicmp(p + 1, "mdash", 5) == 0) ch = '-';
    else if (elen == 5 && wb_strnicmp(p + 1, "ndash", 5) == 0) ch = '-';
    else if (elen == 4 && wb_strnicmp(p + 1, "copy", 4) == 0) ch = 'c';
    else if (elen == 3 && wb_strnicmp(p + 1, "reg", 3) == 0) ch = 'R';
    else if (elen == 5 && wb_strnicmp(p + 1, "lsquo", 5) == 0) ch = '\'';
    else if (elen == 5 && wb_strnicmp(p + 1, "rsquo", 5) == 0) ch = '\'';
    else if (elen == 5 && wb_strnicmp(p + 1, "ldquo", 5) == 0) ch = '"';
    else if (elen == 5 && wb_strnicmp(p + 1, "rdquo", 5) == 0) ch = '"';
    else if (elen == 6 && wb_strnicmp(p + 1, "hellip", 6) == 0) ch = '.';
    else if (elen >= 2 && p[1] == '#') {
        ULONG v = 0;
        if (p[2] == 'x' || p[2] == 'X') {
            for (const char *q = p + 3; q < semi; q++) {
                int hv = dw_hex_val(*q);
                if (hv >= 0) v = (v << 4) | (ULONG)hv;
            }
        } else {
            for (const char *q = p + 2; q < semi; q++) {
                if (*q >= '0' && *q <= '9') v = v * 10U + (ULONG)(*q - '0');
            }
        }
        ch = (v >= 32U && v < 127U) ? (char)v : ' ';
    }
    *pp = semi;
    return ch;
}

int dt_decode_html(const UBYTE *data, ULONG len, dt_object_t *out) {
    if (!data || !out || len == 0) return -1;
    const char *s = (const char *)data;
    const char *end = s + len;
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, 1024U);
    const char *t1 = dw_find_ci(s, end, "<title>");
    if (t1) {
        t1 += 7;
        const char *t2 = dw_find_ci(t1, end, "</title>");
        if (t2 && t2 > t1) {
            size_t tn = (size_t)(t2 - t1);
            if (tn > 63U) tn = 63U;
            wb_memcpy(out->meta_title, t1, tn);
            out->meta_title[tn] = 0;
            dw_sb_puts(&tb, &tl, &tc, "Title: ");
            dw_sb_puts(&tb, &tl, &tc, out->meta_title);
            dw_sb_puts(&tb, &tl, &tc, "\n---\n");
        }
    }
    BOOL in_skip = FALSE, last_sp = TRUE, row_has_cell = FALSE;
    for (const char *p = s; p < end; p++) {
        if (*p == '<') {
            if (dw_find_ci(p, p + 8 <= end ? p + 8 : end, "<script") == p ||
                dw_find_ci(p, p + 7 <= end ? p + 7 : end, "<style") == p ||
                dw_find_ci(p, p + 10 <= end ? p + 10 : end, "<noscript") == p) {
                in_skip = TRUE;
            } else if (dw_find_ci(p, p + 9 <= end ? p + 9 : end, "</script") == p ||
                       dw_find_ci(p, p + 8 <= end ? p + 8 : end, "</style") == p ||
                       dw_find_ci(p, p + 11 <= end ? p + 11 : end, "</noscript") == p) {
                in_skip = FALSE;
            } else if (!in_skip && p + 2 < end) {
                char c1 = dw_lower(p[1]), c2 = dw_lower(p[2]);
                char c3 = (p + 3 < end) ? dw_lower(p[3]) : '>';
                BOOL end3 = (c3 == '>' || c3 == '/' || dw_is_ws(c3));
                if (c1 == 'l' && c2 == 'i' && end3) {
                    if (!last_sp) dw_sb_putc(&tb, &tl, &tc, '\n');
                    dw_sb_puts(&tb, &tl, &tc, "* "); last_sp = TRUE;
                } else if (c1 == 'h' && c2 == 'r' && end3) {
                    dw_sb_puts(&tb, &tl, &tc, "\n---\n"); last_sp = TRUE;
                } else if (c1 == 't' && c2 == 'r' && end3) {
                    row_has_cell = FALSE;
                    if (!last_sp) { dw_sb_putc(&tb, &tl, &tc, '\n'); last_sp = TRUE; }
                } else if (c1 == 't' && (c2 == 'd' || c2 == 'h') && end3) {
                    if (row_has_cell) { dw_sb_puts(&tb, &tl, &tc, " | "); last_sp = TRUE; }
                    row_has_cell = TRUE;
                } else if (c1 == '/' && c2 == 't' && (c3 == 'd' || c3 == 'h')) {
                    /* keep cells on the same row */
                } else if (c1 == 'p' || c1 == 'h' || (c1 == 'b' && c2 == 'r') ||
                    (c1 == 'd' && c2 == 'i') ||
                    (c1 == '/' && (c2 == 'p' || c2 == 'h' || c2 == 'd' || c2 == 'l' || c2 == 't'))) {
                    if (c1 == '/' && c2 == 't' && c3 == 'r') row_has_cell = FALSE;
                    if (!last_sp) { dw_sb_putc(&tb, &tl, &tc, '\n'); last_sp = TRUE; }
                }
            }
            while (p < end && *p != '>') p++;
            continue;
        }
        if (in_skip) continue;
        char c = (*p == '&') ? dw_decode_entity(&p, end) : *p;
        if (dw_is_ws(c)) {
            if (!last_sp) { dw_sb_putc(&tb, &tl, &tc, ' '); last_sp = TRUE; }
        } else {
            dw_sb_putc(&tb, &tl, &tc, c);
            last_sp = FALSE;
        }
    }
    dw_set_text(out, GID_DOCUMENT, tb, tl);
    return 0;
}

/* ==================== 2. CSS ==================== */
int dt_decode_css(const UBYTE *data, ULONG len, dt_object_t *out) {
    if (!data || !out || len == 0) return -1;
    ULONG rules = 0, medias = 0, vars = 0;
    const char *s = (const char *)data, *end = s + len;
    for (ULONG i = 0; i < len; i++) {
        if (data[i] == '{') rules++;
        else if (data[i] == '@' && i + 6 <= len && wb_strnicmp(s + i, "@media", 6) == 0) medias++;
        else if (data[i] == '-' && i + 2 < len && data[i + 1] == '-' &&
                 (i == 0 || dw_is_ws(s[i - 1]) || s[i - 1] == ';' || s[i - 1] == '{')) vars++;
    }
    (void)end;
    char hdr[128];
    wb_snprintf(hdr, sizeof(hdr), "[CSS Stylesheet: %lu rule(s), %lu @media, %lu var(s), %lu bytes]\n",
                (unsigned long)rules, (unsigned long)medias, (unsigned long)vars, (unsigned long)len);
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, len + 128U);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    ULONG cp = len < 65536U ? len : 65536U;
    for (ULONG i = 0; i < cp; i++) dw_sb_putc(&tb, &tl, &tc, (char)data[i]);
    dw_set_text(out, GID_TEXT, tb, tl);
    return 0;
}

/* ==================== 3. JavaScript ==================== */
int dt_decode_js(const UBYTE *data, ULONG len, dt_object_t *out) {
    if (!data || !out || len == 0) return -1;
    ULONG lines = 1;
    for (ULONG i = 0; i < len; i++) if (data[i] == '\n') lines++;
    char hdr[96];
    wb_snprintf(hdr, sizeof(hdr), "[JavaScript Module/Script: %lu line(s), %lu bytes]\n", (unsigned long)lines, (unsigned long)len);
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, len + 128U);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    ULONG cp = len < 65536U ? len : 65536U;
    for (ULONG i = 0; i < cp; i++) dw_sb_putc(&tb, &tl, &tc, (char)data[i]);
    dw_set_text(out, GID_TEXT, tb, tl);
    return 0;
}

/* ==================== 4. JSON (validating + pretty-printing) ==================== */
int dt_decode_json(const UBYTE *data, ULONG len, dt_object_t *out) {
    if (!data || !out || len == 0) return -1;
    ULONG i = 0;
    while (i < len && dw_is_ws((char)data[i])) i++;
    if (i >= len) return -1;
    char first = (char)data[i];
    if (first != '{' && first != '[' && first != '"' &&
        first != '-' && !(first >= '0' && first <= '9') &&
        first != 't' && first != 'f' && first != 'n') return -1;

    /* Structural validation pass (pure integer C11, rejects trailing commas) */
    char stack[64];
    int sp = 0, max_depth = 0;
    ULONG keys = 0, arrays = 0;
    BOOL valid = TRUE;
    BOOL vstr = FALSE, vesc = FALSE, after_comma = FALSE;
    for (ULONG j = i; j < len && valid; j++) {
        char c = (char)data[j];
        if (vstr) {
            if (vesc) vesc = FALSE;
            else if (c == '\\') vesc = TRUE;
            else if (c == '"') vstr = FALSE;
            else if ((unsigned char)c < 0x20U) valid = FALSE;
            continue;
        }
        if (dw_is_ws(c)) continue;
        if (c == '"') { vstr = TRUE; after_comma = FALSE; }
        else if (c == ',') { after_comma = TRUE; }
        else if (c == '{' || c == '[') {
            if (sp >= 64) { valid = FALSE; break; }
            stack[sp++] = c;
            if (sp > max_depth) max_depth = sp;
            if (c == '[') arrays++;
            after_comma = FALSE;
        } else if (c == '}' || c == ']') {
            char exp = (c == '}') ? '{' : '[';
            if (after_comma || sp <= 0 || stack[sp - 1] != exp) { valid = FALSE; break; }
            sp--; after_comma = FALSE;
        } else if (c == ':') {
            if (sp <= 0 || stack[sp - 1] != '{') valid = FALSE;
            else keys++;
            after_comma = FALSE;
        } else {
            after_comma = FALSE;
        }
    }
    if (vstr || sp != 0) valid = FALSE;

    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, len * 2U + 128U);
    char hdr[160];
    wb_snprintf(hdr, sizeof(hdr),
                "[JSON %s: max_depth=%d, keys=%lu, arrays=%lu, bytes=%lu]\n",
                valid ? "VALID" : "INVALID", max_depth,
                (unsigned long)keys, (unsigned long)arrays, (unsigned long)len);
    dw_sb_puts(&tb, &tl, &tc, hdr);

    int indent = 0;
    BOOL in_str = FALSE, esc = FALSE;
    for (; i < len && tl < 131072U; i++) {
        char c = (char)data[i];
        if (in_str) {
            dw_sb_putc(&tb, &tl, &tc, c);
            if (esc) esc = FALSE;
            else if (c == '\\') esc = TRUE;
            else if (c == '"') in_str = FALSE;
            continue;
        }
        if (dw_is_ws(c)) continue;
        if (c == '"') { in_str = TRUE; dw_sb_putc(&tb, &tl, &tc, c); }
        else if (c == '{' || c == '[') {
            dw_sb_putc(&tb, &tl, &tc, c);
            dw_sb_putc(&tb, &tl, &tc, '\n');
            indent++;
            for (int k = 0; k < indent * 2 && k < 24; k++) dw_sb_putc(&tb, &tl, &tc, ' ');
        } else if (c == '}' || c == ']') {
            if (indent > 0) indent--;
            dw_sb_putc(&tb, &tl, &tc, '\n');
            for (int k = 0; k < indent * 2 && k < 24; k++) dw_sb_putc(&tb, &tl, &tc, ' ');
            dw_sb_putc(&tb, &tl, &tc, c);
        } else if (c == ',') {
            dw_sb_putc(&tb, &tl, &tc, c);
            dw_sb_putc(&tb, &tl, &tc, '\n');
            for (int k = 0; k < indent * 2 && k < 24; k++) dw_sb_putc(&tb, &tl, &tc, ' ');
        } else if (c == ':') {
            dw_sb_puts(&tb, &tl, &tc, ": ");
        } else {
            dw_sb_putc(&tb, &tl, &tc, c);
        }
    }
    dw_set_text(out, GID_TEXT, tb, tl);
    return 0;
}

/* ==================== 5. XML / XHTML / RSS / Atom ==================== */
int dt_decode_xml(const UBYTE *data, ULONG len, dt_object_t *out) {
    if (!data || !out || len == 0) return -1;
    const char *s = (const char *)data;
    const char *end = s + len;
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, 1024U);
    BOOL is_feed = (dw_find_ci(s, end, "<rss") || dw_find_ci(s, end, "<feed"));
    dw_sb_puts(&tb, &tl, &tc, is_feed ? "[XML Feed (RSS/Atom)]\n" : "[XML Document]\n");
    const char *p = s;
    int items = 0;
    while (is_feed && items < 32) {
        const char *it = dw_find_ci(p, end, "<title>");
        if (!it) break;
        it += 7;
        const char *ie = dw_find_ci(it, end, "</title>");
        if (!ie) break;
        /* Strip <![CDATA[ ... ]]> wrapper */
        const char *ts = it, *te = ie;
        if ((size_t)(te - ts) >= 12 && wb_strnicmp(ts, "<![CDATA[", 9) == 0 && te[-3] == ']' && te[-2] == ']' && te[-1] == '>') {
            ts += 9; te -= 3;
        }
        if (!out->meta_title[0]) {
            size_t tn = (size_t)(te - ts);
            if (tn > 63U) tn = 63U;
            wb_memcpy(out->meta_title, ts, tn);
            out->meta_title[tn] = 0;
        }
        dw_sb_puts(&tb, &tl, &tc, " - ");
        for (const char *q = ts; q < te; q++) dw_sb_putc(&tb, &tl, &tc, *q == '&' ? dw_decode_entity(&q, te) : *q);
        const char *lk = dw_find_ci(ie + 8, ie + 256 < end ? ie + 256 : end, "<link>");
        if (lk) {
            lk += 6;
            const char *le = dw_find_ci(lk, end, "</link>");
            if (le && le > lk && (size_t)(le - lk) < 160U) {
                dw_sb_puts(&tb, &tl, &tc, " (");
                for (const char *q = lk; q < le; q++) dw_sb_putc(&tb, &tl, &tc, *q);
                dw_sb_putc(&tb, &tl, &tc, ')');
            }
        }
        dw_sb_putc(&tb, &tl, &tc, '\n');
        p = ie + 8;
        items++;
    }
    if (!is_feed || items == 0) {
        BOOL last_sp = TRUE;
        for (const char *q = s; q < end && tl < 65536U; q++) {
            if (q + 9 <= end && wb_strnicmp(q, "<![CDATA[", 9) == 0) {
                q += 9;
                while (q + 3 <= end && !(q[0] == ']' && q[1] == ']' && q[2] == '>')) {
                    dw_sb_putc(&tb, &tl, &tc, *q++);
                    last_sp = FALSE;
                }
                q += 2;
                continue;
            }
            if (*q == '<') {
                while (q < end && *q != '>') q++;
                if (!last_sp) { dw_sb_putc(&tb, &tl, &tc, '\n'); last_sp = TRUE; }
                continue;
            }
            char c = (*q == '&') ? dw_decode_entity(&q, end) : *q;
            if (dw_is_ws(c)) {
                if (!last_sp) { dw_sb_putc(&tb, &tl, &tc, ' '); last_sp = TRUE; }
            } else {
                dw_sb_putc(&tb, &tl, &tc, c);
                last_sp = FALSE;
            }
        }
    }
    dw_set_text(out, GID_DOCUMENT, tb, tl);
    return 0;
}

/* ==================== 6. SVG / SVGZ Integer Vector Rasterizer ==================== */
static LONG svg_parse_int(const char **pp, const char *end) {
    const char *p = *pp;
    while (p < end && (dw_is_ws(*p) || *p == ',')) p++;
    LONG sgn = 1;
    if (p < end && (*p == '-' || *p == '+')) { if (*p == '-') sgn = -1; p++; }
    LONG val = 0;
    while (p < end && *p >= '0' && *p <= '9') { val = val * 10 + (LONG)(*p - '0'); p++; }
    if (p < end && *p == '.') {
        p++;
        LONG frac = 0, div = 1;
        while (p < end && *p >= '0' && *p <= '9') {
            if (div < 100) { frac = frac * 10 + (LONG)(*p - '0'); div *= 10; }
            p++;
        }
        if (frac * 2 >= div) val++;
    }
    while (p < end && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '%')) p++;
    *pp = p;
    return sgn * val;
}

static BOOL svg_attr(const char *tag, const char *tend, const char *name, char *out, size_t cap) {
    size_t nl = wb_strlen(name);
    for (const char *p = tag; p + nl + 1 < tend; p++) {
        if (p > tag && ((p[-1] >= 'a' && p[-1] <= 'z') || (p[-1] >= 'A' && p[-1] <= 'Z') || p[-1] == '-')) continue;
        size_t i = 0;
        while (i < nl && dw_lower(p[i]) == dw_lower(name[i])) i++;
        if (i != nl) continue;
        const char *q = p + nl;
        while (q < tend && dw_is_ws(*q)) q++;
        if (q >= tend || *q != '=') continue;
        q++;
        while (q < tend && dw_is_ws(*q)) q++;
        if (q >= tend || (*q != '"' && *q != '\'')) continue;
        char qc = *q++;
        size_t oi = 0;
        while (q < tend && *q != qc && oi + 1 < cap) out[oi++] = *q++;
        out[oi] = 0;
        return TRUE;
    }
    return FALSE;
}

static BOOL svg_parse_color(const char *s, ULONG *out_argb) {
    if (!s || !*s) return FALSE;
    while (dw_is_ws(*s)) s++;
    if (wb_stricmp(s, "none") == 0 || wb_stricmp(s, "transparent") == 0) return FALSE;
    if (s[0] == '#') {
        size_t hl = wb_strlen(s + 1);
        if (hl == 3) {
            int r = dw_hex_val(s[1]), g = dw_hex_val(s[2]), b = dw_hex_val(s[3]);
            if (r >= 0 && g >= 0 && b >= 0) {
                *out_argb = 0xFF000000U | ((ULONG)(r * 17) << 16) | ((ULONG)(g * 17) << 8) | (ULONG)(b * 17);
                return TRUE;
            }
        } else if (hl >= 6) {
            int r1 = dw_hex_val(s[1]), r2 = dw_hex_val(s[2]);
            int g1 = dw_hex_val(s[3]), g2 = dw_hex_val(s[4]);
            int b1 = dw_hex_val(s[5]), b2 = dw_hex_val(s[6]);
            if (r1>=0 && r2>=0 && g1>=0 && g2>=0 && b1>=0 && b2>=0) {
                *out_argb = 0xFF000000U | ((ULONG)((r1<<4)|r2) << 16) | ((ULONG)((g1<<4)|g2) << 8) | (ULONG)((b1<<4)|b2);
                return TRUE;
            }
        }
    }
    if (wb_strnicmp(s, "rgb(", 4) == 0 || wb_strnicmp(s, "rgba(", 5) == 0) {
        const char *p = (s[3] == '(') ? s + 4 : s + 5;
        const char *e = s + wb_strlen(s);
        LONG r = svg_parse_int(&p, e), g = svg_parse_int(&p, e), b = svg_parse_int(&p, e);
        ULONG a = 255U;
        if (s[3] != '(') {
            while (p < e && (dw_is_ws(*p) || *p == ',')) p++;
            if (p < e && *p == '0') {
                p++;
                if (p < e && *p == '.') {
                    p++;
                    LONG af = 0; int dg = 0;
                    while (p < e && *p >= '0' && *p <= '9' && dg < 2) { af = af * 10 + (*p++ - '0'); dg++; }
                    if (dg == 1) af *= 10;
                    a = (ULONG)((af * 255) / 100);
                } else a = 0U;
            }
        }
        if (r < 0) r = 0;
        if (r > 255) r = 255;
        if (g < 0) g = 0;
        if (g > 255) g = 255;
        if (b < 0) b = 0;
        if (b > 255) b = 255;
        *out_argb = (a << 24) | ((ULONG)r << 16) | ((ULONG)g << 8) | (ULONG)b;
        return a > 0U;
    }
    static const struct { const char *n; ULONG c; } named[] = {
        { "black", 0xFF000000U }, { "white", 0xFFFFFFFFU }, { "red", 0xFFFF0000U },
        { "green", 0xFF008000U }, { "lime", 0xFF00FF00U },  { "blue", 0xFF0000FFU },
        { "yellow", 0xFFFFFF00U },{ "cyan", 0xFF00FFFFU },  { "magenta", 0xFFFF00FFU },
        { "orange", 0xFFFFA500U },{ "purple", 0xFF800080U },{ "gray", 0xFF808080U },
        { "grey", 0xFF808080U },  { "navy", 0xFF000080U },  { "teal", 0xFF008080U },
        { "silver", 0xFFC0C0C0U }
    };
    for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
        if (wb_stricmp(s, named[i].n) == 0) { *out_argb = named[i].c; return TRUE; }
    }
    *out_argb = 0xFF000000U;
    return TRUE;
}

static void svg_plot(ULONG *px, ULONG w, ULONG h, LONG x, LONG y, ULONG col) {
    if (x < 0 || y < 0 || (ULONG)x >= w || (ULONG)y >= h) return;
    ULONG a = col >> 24;
    if (a == 255U) { px[(ULONG)y * w + (ULONG)x] = col; return; }
    if (a == 0U) return;
    ULONG dst = px[(ULONG)y * w + (ULONG)x];
    ULONG ia = 255U - a;
    ULONG r = (((col >> 16) & 255U) * a + ((dst >> 16) & 255U) * ia) / 255U;
    ULONG g = (((col >> 8) & 255U) * a + ((dst >> 8) & 255U) * ia) / 255U;
    ULONG b = ((col & 255U) * a + (dst & 255U) * ia) / 255U;
    px[(ULONG)y * w + (ULONG)x] = 0xFF000000U | (r << 16) | (g << 8) | b;
}

static void svg_line(ULONG *px, ULONG w, ULONG h, LONG x0, LONG y0, LONG x1, LONG y1, ULONG col, LONG sw) {
    LONG dx = x1 > x0 ? x1 - x0 : x0 - x1;
    LONG dy = y1 > y0 ? y1 - y0 : y0 - y1;
    LONG sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    LONG err = dx - dy;
    LONG rad = sw > 1 ? sw / 2 : 0;
    for (int step = 0; step < 2048; step++) {
        for (LONG oy = -rad; oy <= rad; oy++)
            for (LONG ox = -rad; ox <= rad; ox++)
                svg_plot(px, w, h, x0 + ox, y0 + oy, col);
        if (x0 == x1 && y0 == y1) break;
        LONG e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

static void svg_fill_poly(ULONG *px, ULONG w, ULONG h, const LONG *vx, const LONG *vy, int n, ULONG col) {
    if (n < 3) return;
    LONG miny = vy[0], maxy = vy[0];
    for (int i = 1; i < n; i++) {
        if (vy[i] < miny) miny = vy[i];
        if (vy[i] > maxy) maxy = vy[i];
    }
    if (miny < 0) miny = 0;
    if (maxy >= (LONG)h) maxy = (LONG)h - 1;
    for (LONG y = miny; y <= maxy; y++) {
        LONG xs[64]; int nx = 0;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            LONG y0 = vy[j], y1 = vy[i];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) {
                LONG ix = vx[j] + ((y - y0) * (vx[i] - vx[j])) / (y1 - y0);
                if (nx < 64) xs[nx++] = ix;
            }
        }
        for (int a = 0; a < nx; a++)
            for (int b = a + 1; b < nx; b++)
                if (xs[b] < xs[a]) { LONG t = xs[a]; xs[a] = xs[b]; xs[b] = t; }
        for (int a = 0; a + 1 < nx; a += 2) {
            LONG x0 = xs[a] < 0 ? 0 : xs[a];
            LONG x1 = xs[a + 1] >= (LONG)w ? (LONG)w - 1 : xs[a + 1];
            for (LONG x = x0; x <= x1; x++) svg_plot(px, w, h, x, y, col);
        }
    }
}

/* Read XML attribute OR inline style="name:val;" override */
static BOOL svg_prop(const char *tag, const char *te, const char *name, char *out, size_t cap) {
    char sb[256];
    if (svg_attr(tag, te, "style", sb, sizeof(sb))) {
        size_t nl = wb_strlen(name);
        const char *p = sb, *se = sb + wb_strlen(sb);
        while (p < se) {
            while (p < se && (dw_is_ws(*p) || *p == ';')) p++;
            if (p + nl < se && wb_strnicmp(p, name, nl) == 0 && (p[nl] == ':' || dw_is_ws(p[nl]))) {
                p += nl;
                while (p < se && (dw_is_ws(*p) || *p == ':')) p++;
                size_t k = 0;
                while (p < se && *p != ';' && k + 1 < cap) out[k++] = *p++;
                while (k > 0 && dw_is_ws(out[k - 1])) k--;
                out[k] = 0;
                return k > 0;
            }
            while (p < se && *p != ';') p++;
        }
    }
    return svg_attr(tag, te, name, out, cap);
}

typedef struct {
    LONG  tx, ty;
    ULONG fc, sc;
    BOOL  has_f, has_s;
    LONG  sw;
} svg_gstate_t;

int dt_decode_svg(const UBYTE *data, ULONG len, dt_object_t *out) {
    if (!data || !out || len < 8) return -1;
    UBYTE *unzip = NULL; ULONG ulen = 0;
    const char *s = (const char *)data;
    ULONG slen = len;
    if (data[0] == 0x1F && data[1] == 0x8B) {
        if (dt_gzip_decompress(data, len, &unzip, &ulen, NULL, 0) != 0 || !unzip) return -1;
        s = (const char *)unzip;
        slen = ulen;
    }
    const char *end = s + slen;
    const char *svg_tag = dw_find_ci(s, end, "<svg");
    if (!svg_tag) { if (unzip) wb_free(unzip); return -1; }
    const char *st_end = svg_tag;
    while (st_end < end && *st_end != '>') st_end++;

    char ab[128];
    LONG vw = 256, vh = 192, vbx = 0, vby = 0, vbw = 0, vbh = 0;
    if (svg_attr(svg_tag, st_end, "width", ab, sizeof(ab))) { const char *p = ab; vw = svg_parse_int(&p, ab + wb_strlen(ab)); }
    if (svg_attr(svg_tag, st_end, "height", ab, sizeof(ab))) { const char *p = ab; vh = svg_parse_int(&p, ab + wb_strlen(ab)); }
    if (svg_attr(svg_tag, st_end, "viewBox", ab, sizeof(ab))) {
        const char *p = ab, *ae = ab + wb_strlen(ab);
        vbx = svg_parse_int(&p, ae); vby = svg_parse_int(&p, ae);
        vbw = svg_parse_int(&p, ae); vbh = svg_parse_int(&p, ae);
    }
    if (vw <= 0) vw = vbw > 0 ? vbw : 256;
    if (vh <= 0) vh = vbh > 0 ? vbh : 192;
    if (vbw <= 0) vbw = vw;
    if (vbh <= 0) vbh = vh;
    ULONG ow = (ULONG)vw, oh = (ULONG)vh;
    if (ow > 512U) { oh = (oh * 512U) / ow; ow = 512U; }
    if (oh > 384U) { ow = (ow * 384U) / oh; oh = 384U; }
    if (ow < 16U) ow = 16U;
    if (oh < 16U) oh = 16U;

    ULONG *px = (ULONG *)wb_malloc((size_t)(ow * oh * 4U));
    if (!px) { if (unzip) wb_free(unzip); return -1; }
    for (ULONG i = 0; i < ow * oh; i++) px[i] = 0xFFFFFFFFU;

    svg_gstate_t gst[6];
    int gsp = 0;
    gst[0].tx = 0; gst[0].ty = 0;
    gst[0].fc = 0xFF000000U; gst[0].sc = 0xFF000000U;
    gst[0].has_f = TRUE; gst[0].has_s = FALSE; gst[0].sw = 1;

    const char *p = st_end;
    while (p < end) {
        if (*p != '<') { p++; continue; }
        const char *te = p + 1;
        while (te < end && *te != '>') te++;
        if (te >= end) break;
        if (dw_find_ci(p, p + 4 <= te ? p + 4 : te, "</g") == p) {
            if (gsp > 0) gsp--;
            p = te + 1; continue;
        }
        char fstr[64], sstr[64], sws[24], tf[96];
        svg_gstate_t cur = gst[gsp];
        if (svg_prop(p, te, "fill", fstr, sizeof(fstr))) cur.has_f = svg_parse_color(fstr, &cur.fc);
        if (svg_prop(p, te, "stroke", sstr, sizeof(sstr))) cur.has_s = svg_parse_color(sstr, &cur.sc);
        if (svg_prop(p, te, "stroke-width", sws, sizeof(sws))) {
            const char *q = sws; cur.sw = svg_parse_int(&q, sws + wb_strlen(sws)); if (cur.sw < 1) cur.sw = 1;
        }
        if (svg_attr(p, te, "transform", tf, sizeof(tf))) {
            const char *tr = dw_find_ci(tf, tf + wb_strlen(tf), "translate(");
            if (tr) {
                const char *q = tr + 10, *qe = tf + wb_strlen(tf);
                cur.tx += svg_parse_int(&q, qe);
                if (q < qe && (*q == ',' || dw_is_ws(*q))) cur.ty += svg_parse_int(&q, qe);
            }
        }
        if (dw_find_ci(p, p + 3 <= te ? p + 3 : te, "<g ") == p ||
            (p + 2 <= te && p[1] == 'g' && (p[2] == '>' || dw_is_ws(p[2])))) {
            if (gsp < 5 && te[-1] != '/') gst[++gsp] = cur;
            p = te + 1; continue;
        }
        LONG tx = cur.tx, ty = cur.ty;
        ULONG fc = cur.fc, sc = cur.sc;
        BOOL has_f = cur.has_f, has_s = cur.has_s;
        LONG sw = cur.sw;

        if (dw_find_ci(p, p + 5 <= te ? p + 5 : te, "<rect") == p) {
            LONG rx = 0, ry = 0, rw = 0, rh = 0, rrx = 0;
            if (svg_attr(p, te, "x", ab, sizeof(ab))) { const char *q = ab; rx = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "y", ab, sizeof(ab))) { const char *q = ab; ry = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "width", ab, sizeof(ab))) { const char *q = ab; rw = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "height", ab, sizeof(ab))) { const char *q = ab; rh = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "rx", ab, sizeof(ab))) { const char *q = ab; rrx = svg_parse_int(&q, ab + wb_strlen(ab)); }
            LONG x0 = ((rx + tx - vbx) * (LONG)ow) / vbw, y0 = ((ry + ty - vby) * (LONG)oh) / vbh;
            LONG x1 = ((rx + tx + rw - vbx) * (LONG)ow) / vbw, y1 = ((ry + ty + rh - vby) * (LONG)oh) / vbh;
            LONG cr = (rrx * (LONG)ow) / vbw;
            if (cr > (x1 - x0) / 2) cr = (x1 - x0) / 2;
            if (cr > (y1 - y0) / 2) cr = (y1 - y0) / 2;
            if (has_f) {
                for (LONG y = y0; y < y1; y++) {
                    for (LONG x = x0; x < x1; x++) {
                        if (cr > 0) {
                            LONG dx = 0, dy = 0;
                            if (x < x0 + cr && y < y0 + cr) { dx = x0 + cr - x; dy = y0 + cr - y; }
                            else if (x >= x1 - cr && y < y0 + cr) { dx = x - (x1 - cr - 1); dy = y0 + cr - y; }
                            else if (x < x0 + cr && y >= y1 - cr) { dx = x0 + cr - x; dy = y - (y1 - cr - 1); }
                            else if (x >= x1 - cr && y >= y1 - cr) { dx = x - (x1 - cr - 1); dy = y - (y1 - cr - 1); }
                            if (dx * dx + dy * dy > cr * cr) continue;
                        }
                        svg_plot(px, ow, oh, x, y, fc);
                    }
                }
            }
            if (has_s) {
                svg_line(px, ow, oh, x0, y0, x1, y0, sc, sw);
                svg_line(px, ow, oh, x1, y0, x1, y1, sc, sw);
                svg_line(px, ow, oh, x1, y1, x0, y1, sc, sw);
                svg_line(px, ow, oh, x0, y1, x0, y0, sc, sw);
            }
        } else if (dw_find_ci(p, p + 7 <= te ? p + 7 : te, "<circle") == p ||
                   dw_find_ci(p, p + 8 <= te ? p + 8 : te, "<ellipse") == p) {
            LONG cx = 0, cy = 0, rx = 0, ry = 0;
            if (svg_attr(p, te, "cx", ab, sizeof(ab))) { const char *q = ab; cx = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "cy", ab, sizeof(ab))) { const char *q = ab; cy = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "r", ab, sizeof(ab))) { const char *q = ab; rx = ry = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "rx", ab, sizeof(ab))) { const char *q = ab; rx = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "ry", ab, sizeof(ab))) { const char *q = ab; ry = svg_parse_int(&q, ab + wb_strlen(ab)); }
            LONG scx = ((cx + tx - vbx) * (LONG)ow) / vbw, scy = ((cy + ty - vby) * (LONG)oh) / vbh;
            LONG srx = (rx * (LONG)ow) / vbw, sry = (ry * (LONG)oh) / vbh;
            if (srx > 0 && sry > 0) {
                for (LONG y = scy - sry; y <= scy + sry; y++) {
                    for (LONG x = scx - srx; x <= scx + srx; x++) {
                        LONG dx = x - scx, dy = y - scy;
                        LONG d = (dx * dx * sry * sry) + (dy * dy * srx * srx);
                        LONG lim = srx * srx * sry * sry;
                        if (has_f && d <= lim) svg_plot(px, ow, oh, x, y, fc);
                        if (has_s && d <= lim && d >= ((srx - sw) * (srx - sw) * (sry - sw) * (sry - sw))) svg_plot(px, ow, oh, x, y, sc);
                    }
                }
            }
        } else if (dw_find_ci(p, p + 5 <= te ? p + 5 : te, "<line") == p) {
            LONG x1 = 0, y1 = 0, x2 = 0, y2 = 0;
            if (svg_attr(p, te, "x1", ab, sizeof(ab))) { const char *q = ab; x1 = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "y1", ab, sizeof(ab))) { const char *q = ab; y1 = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "x2", ab, sizeof(ab))) { const char *q = ab; x2 = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (svg_attr(p, te, "y2", ab, sizeof(ab))) { const char *q = ab; y2 = svg_parse_int(&q, ab + wb_strlen(ab)); }
            if (has_s || has_f) {
                svg_line(px, ow, oh,
                         ((x1 + tx - vbx) * (LONG)ow) / vbw, ((y1 + ty - vby) * (LONG)oh) / vbh,
                         ((x2 + tx - vbx) * (LONG)ow) / vbw, ((y2 + ty - vby) * (LONG)oh) / vbh,
                         has_s ? sc : fc, sw);
            }
        } else if (dw_find_ci(p, p + 8 <= te ? p + 8 : te, "<polygon") == p ||
                   dw_find_ci(p, p + 9 <= te ? p + 9 : te, "<polyline") == p) {
            char pts[256];
            if (svg_attr(p, te, "points", pts, sizeof(pts))) {
                LONG vx[64], vy[64]; int np = 0;
                const char *q = pts, *qe = pts + wb_strlen(pts);
                while (q < qe && np < 64) {
                    while (q < qe && (dw_is_ws(*q) || *q == ',')) q++;
                    if (q >= qe) break;
                    vx[np] = ((svg_parse_int(&q, qe) + tx - vbx) * (LONG)ow) / vbw;
                    vy[np] = ((svg_parse_int(&q, qe) + ty - vby) * (LONG)oh) / vbh;
                    np++;
                }
                BOOL is_poly = (dw_find_ci(p, p + 8 <= te ? p + 8 : te, "<polygon") == p);
                if (is_poly && has_f && np >= 3) svg_fill_poly(px, ow, oh, vx, vy, np, fc);
                if (has_s && np >= 2) {
                    for (int i = 0; i + 1 < np; i++) svg_line(px, ow, oh, vx[i], vy[i], vx[i + 1], vy[i + 1], sc, sw);
                    if (is_poly) svg_line(px, ow, oh, vx[np - 1], vy[np - 1], vx[0], vy[0], sc, sw);
                }
            }
        } else if (dw_find_ci(p, p + 5 <= te ? p + 5 : te, "<path") == p) {
            char dstr[512];
            if (svg_attr(p, te, "d", dstr, sizeof(dstr))) {
                LONG vx[64], vy[64]; int np = 0;
                LONG cx = 0, cy = 0, sx = 0, sy = 0;
                char cmd = 'M';
                const char *q = dstr, *qe = dstr + wb_strlen(dstr);
                while (q < qe) {
                    while (q < qe && (dw_is_ws(*q) || *q == ',')) q++;
                    if (q >= qe) break;
                    if ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')) { cmd = *q++; }
                    if (cmd == 'Z' || cmd == 'z') {
                        if (has_s) svg_line(px, ow, oh, ((cx+tx-vbx)*(LONG)ow)/vbw, ((cy+ty-vby)*(LONG)oh)/vbh, ((sx+tx-vbx)*(LONG)ow)/vbw, ((sy+ty-vby)*(LONG)oh)/vbh, sc, sw);
                        cx = sx; cy = sy; cmd = 'M';
                    } else if (cmd == 'M' || cmd == 'm' || cmd == 'L' || cmd == 'l') {
                        LONG nx = svg_parse_int(&q, qe), ny = svg_parse_int(&q, qe);
                        if (cmd == 'm' || cmd == 'l') { nx += cx; ny += cy; }
                        if (cmd == 'M' || cmd == 'm') { sx = nx; sy = ny; cmd = (cmd == 'm') ? 'l' : 'L'; }
                        else if (has_s) {
                            svg_line(px, ow, oh, ((cx+tx-vbx)*(LONG)ow)/vbw, ((cy+ty-vby)*(LONG)oh)/vbh, ((nx+tx-vbx)*(LONG)ow)/vbw, ((ny+ty-vby)*(LONG)oh)/vbh, sc, sw);
                        }
                        cx = nx; cy = ny;
                        if (np < 64) { vx[np] = ((cx+tx-vbx)*(LONG)ow)/vbw; vy[np] = ((cy+ty-vby)*(LONG)oh)/vbh; np++; }
                    } else if (cmd == 'H' || cmd == 'h') {
                        LONG nx = svg_parse_int(&q, qe); if (cmd == 'h') nx += cx;
                        if (has_s) svg_line(px, ow, oh, ((cx+tx-vbx)*(LONG)ow)/vbw, ((cy+ty-vby)*(LONG)oh)/vbh, ((nx+tx-vbx)*(LONG)ow)/vbw, ((cy+ty-vby)*(LONG)oh)/vbh, sc, sw);
                        cx = nx;
                        if (np < 64) { vx[np] = ((cx+tx-vbx)*(LONG)ow)/vbw; vy[np] = ((cy+ty-vby)*(LONG)oh)/vbh; np++; }
                    } else if (cmd == 'V' || cmd == 'v') {
                        LONG ny = svg_parse_int(&q, qe); if (cmd == 'v') ny += cy;
                        if (has_s) svg_line(px, ow, oh, ((cx+tx-vbx)*(LONG)ow)/vbw, ((cy+ty-vby)*(LONG)oh)/vbh, ((cx+tx-vbx)*(LONG)ow)/vbw, ((ny+ty-vby)*(LONG)oh)/vbh, sc, sw);
                        cy = ny;
                        if (np < 64) { vx[np] = ((cx+tx-vbx)*(LONG)ow)/vbw; vy[np] = ((cy+ty-vby)*(LONG)oh)/vbh; np++; }
                    } else if (cmd == 'Q' || cmd == 'q' || cmd == 'C' || cmd == 'c') {
                        /* 8-step fixed-point Bezier curve tessellation */
                        LONG x1 = svg_parse_int(&q, qe), y1 = svg_parse_int(&q, qe);
                        LONG x2 = svg_parse_int(&q, qe), y2 = svg_parse_int(&q, qe);
                        LONG ex = x2, ey = y2, cx2 = x1, cy2 = y1;
                        BOOL is_cubic = (cmd == 'C' || cmd == 'c');
                        if (is_cubic) {
                            LONG x3 = svg_parse_int(&q, qe), y3 = svg_parse_int(&q, qe);
                            if (cmd == 'c') { x1 += cx; y1 += cy; x2 += cx; y2 += cy; x3 += cx; y3 += cy; }
                            cx2 = x2; cy2 = y2; ex = x3; ey = y3;
                        } else if (cmd == 'q') { x1 += cx; y1 += cy; ex += cx; ey += cy; }
                        LONG px0 = ((cx+tx-vbx)*(LONG)ow)/vbw, py0 = ((cy+ty-vby)*(LONG)oh)/vbh;
                        for (int step = 1; step <= 8; step++) {
                            LONG t = step * 8; /* 0..64: safe 32-bit arithmetic up to +/-8000 px */
                            LONG u = 64 - t;
                            LONG bx, by;
                            if (is_cubic) {
                                bx = (u*u*u*cx + 3*u*u*t*x1 + 3*u*t*t*cx2 + t*t*t*ex) >> 18;
                                by = (u*u*u*cy + 3*u*u*t*y1 + 3*u*t*t*cy2 + t*t*t*ey) >> 18;
                            } else {
                                bx = (u*u*cx + 2*u*t*x1 + t*t*ex) >> 12;
                                by = (u*u*cy + 2*u*t*y1 + t*t*ey) >> 12;
                            }
                            LONG pxs = ((bx+tx-vbx)*(LONG)ow)/vbw, pys = ((by+ty-vby)*(LONG)oh)/vbh;
                            if (has_s) svg_line(px, ow, oh, px0, py0, pxs, pys, sc, sw);
                            if (np < 64) { vx[np] = pxs; vy[np] = pys; np++; }
                            px0 = pxs; py0 = pys;
                        }
                        cx = ex; cy = ey;
                    } else {
                        q++;
                    }
                }
                if (has_f && np >= 3) svg_fill_poly(px, ow, oh, vx, vy, np, fc);
            }
        }
        p = te + 1;
    }

    if (unzip) wb_free(unzip);
    if (out->pic_argb) wb_free(out->pic_argb);
    out->pic_argb = px;
    out->pic_w = ow;
    out->pic_h = oh;
    out->orig_w = (ULONG)vw;
    out->orig_h = (ULONG)vh;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* ==================== 7. WOFF 1.0 ==================== */
int dt_decode_woff(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 44 || wb_memcmp(d, "wOFF", 4) != 0) return -1;
    ULONG flavor = wb_be32(d + 4);
    UWORD ntables = wb_be16(d + 12);
    ULONG sfnt_sz = wb_be32(d + 16);
    wb_snprintf(out->meta_title, sizeof(out->meta_title), "WOFF1 %s (%u tbl, %luB)",
                flavor == 0x4F54544FU ? "OTF/CFF" : "TTF", (unsigned)ntables, (unsigned long)sfnt_sz);
    ULONG w = 240, h = 96;
    ULONG *px = (ULONG *)wb_malloc((size_t)(w * h * 4U));
    if (!px) return -1;
    for (ULONG y = 0; y < h; y++) {
        for (ULONG x = 0; x < w; x++) {
            ULONG bg = (y < 24) ? 0xFF2B4C7EU : 0xFFF7F9FCU;
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1) bg = 0xFF1A2A44U;
            else if (y >= 42 && y < 74 && x >= 24 && x < 216 && ((x / 12 + y / 8) & 1) == 0 && (x % 12 < 8)) bg = 0xFF183058U;
            px[y * w + x] = bg;
        }
    }
    if (out->pic_argb) wb_free(out->pic_argb);
    out->pic_argb = px;
    out->pic_w = w;
    out->pic_h = h;
    out->dt_GroupID = GID_PICTURE;
    return 0;
}

/* ==================== 8. WOFF2 (header + Base128 table summary; Brotli dict lives on disk) ==================== */
int dt_decode_woff2(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 48 || wb_memcmp(d, "wOF2", 4) != 0) return -1;
    ULONG flavor = wb_be32(d + 4);
    ULONG wlen = wb_be32(d + 8);
    UWORD ntables = wb_be16(d + 12);
    ULONG sfnt_sz = wb_be32(d + 16);
    ULONG comp_sz = wb_be32(d + 20);
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, 512U);
    char hdr[192];
    wb_snprintf(hdr, sizeof(hdr),
                "WOFF2 Web Font\nFlavor: %s (0x%08lX)\nTables: %u\nFile Bytes: %lu\nTotal SFNT: %lu\nCompressed: %lu\nTable Directory:\n",
                flavor == 0x4F54544FU ? "OTF/CFF" : "TrueType",
                (unsigned long)flavor, (unsigned)ntables, (unsigned long)wlen,
                (unsigned long)sfnt_sz, (unsigned long)comp_sz);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    static const char *const k_known[63] = {
        "cmap","head","hhea","hmtx","maxp","name","OS/2","post","cvt ","fpgm","glyf","loca",
        "prep","CFF ","VORG","EBDT","EBLC","gasp","hdmx","kern","LTSH","PCLT","VDMX","vhea",
        "vmtx","BASE","GDEF","GPOS","GSUB","EBSC","JSTF","MATH","CBDT","CBLC","COLR","CPAL",
        "SVG ","sbix","acnt","avar","bdat","bloc","bsln","cvar","fdsc","feat","fmtx","fvar",
        "gvar","hsty","just","lcar","mort","morx","opbd","prop","trak","Zapf","Silf","Glat",
        "Gloc","Feat","Sill"
    };
    ULONG pos = 48;
    for (UWORD i = 0; i < ntables && pos < len; i++) {
        UBYTE fl = d[pos++];
        ULONG idx = fl & 0x3FU;
        const char *tag = (idx < 63U) ? k_known[idx] : "cust";
        char tbuf[5];
        if (idx == 63U && pos + 4U <= len) {
            wb_memcpy(tbuf, d + pos, 4); tbuf[4] = 0; pos += 4; tag = tbuf;
        }
        ULONG orig = dw_read_base128(d, len, &pos);
        if ((fl & 0xC0U) != 0 && wb_strcmp(tag, "glyf") != 0 && wb_strcmp(tag, "loca") != 0) {
            (void)dw_read_base128(d, len, &pos);
        }
        char line[64];
        wb_snprintf(line, sizeof(line), "  %-4s  orig=%lu B\n", tag, (unsigned long)orig);
        dw_sb_puts(&tb, &tl, &tc, line);
    }
    dw_set_text(out, GID_DOCUMENT, tb, tl);
    return 0;
}

/* ==================== 9. Ogg Vorbis / Opus ==================== */
static void ogg_parse_comments(const UBYTE *d, ULONG len, dt_object_t *out) {
    ULONG p = 0;
    if (p + 4 > len) return;
    ULONG vlen = wb_le32(d + p); p += 4;
    if (p + vlen + 4 > len) return;
    p += vlen;
    ULONG cnt = wb_le32(d + p); p += 4;
    for (ULONG i = 0; i < cnt && i < 32 && p + 4 <= len; i++) {
        ULONG cl = wb_le32(d + p); p += 4;
        if (p + cl > len) break;
        const char *c = (const char *)(d + p);
        if (cl > 6 && wb_strnicmp(c, "TITLE=", 6) == 0) {
            ULONG n = (cl - 6) < 63 ? (cl - 6) : 63; wb_memcpy(out->meta_title, c + 6, n); out->meta_title[n] = 0;
        } else if (cl > 7 && wb_strnicmp(c, "ARTIST=", 7) == 0) {
            ULONG n = (cl - 7) < 63 ? (cl - 7) : 63; wb_memcpy(out->meta_artist, c + 7, n); out->meta_artist[n] = 0;
        } else if (cl > 6 && wb_strnicmp(c, "ALBUM=", 6) == 0) {
            ULONG n = (cl - 6) < 63 ? (cl - 6) : 63; wb_memcpy(out->meta_album, c + 6, n); out->meta_album[n] = 0;
        }
        p += cl;
    }
}

int dt_decode_ogg(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 28 || wb_memcmp(d, "OggS", 4) != 0) return -1;
    ULONG rate = 48000U; UBYTE ch = 2; ULONG last_gran = 0;
    BOOL is_opus = FALSE, is_vorbis = FALSE, is_flac = FALSE;
    UBYTE *flac_buf = NULL; ULONG flac_len = 0, flac_cap = 0;
    ULONG pos = 0;
    while (pos + 27 <= len && wb_memcmp(d + pos, "OggS", 4) == 0) {
        ULONG gran_lo = wb_le32(d + pos + 6);
        if (gran_lo != 0xFFFFFFFFU && gran_lo > last_gran) last_gran = gran_lo;
        UBYTE nseg = d[pos + 26];
        if (pos + 27 + nseg > len) break;
        ULONG body_sz = 0;
        for (UBYTE i = 0; i < nseg; i++) body_sz += d[pos + 27 + i];
        ULONG body = pos + 27 + nseg;
        if (body + body_sz > len) break;
        if (body_sz >= 9 && d[body] == 0x7FU && wb_memcmp(d + body + 1, "FLAC", 4) == 0 &&
            body_sz >= 13 && wb_memcmp(d + body + 9, "fLaC", 4) == 0) {
            is_flac = TRUE;
            wb_strcpy(out->audio_codec, "FLAC");
            flac_cap = len;
            flac_buf = (UBYTE *)wb_malloc(flac_cap);
            if (flac_buf) {
                ULONG cp = body_sz - 9U;
                wb_memcpy(flac_buf, d + body + 9U, cp);
                flac_len = cp;
            }
        } else if (is_flac && flac_buf && flac_len + body_sz <= flac_cap) {
            wb_memcpy(flac_buf + flac_len, d + body, body_sz);
            flac_len += body_sz;
        } else if (body_sz >= 19 && wb_memcmp(d + body, "OpusHead", 8) == 0) {
            is_opus = TRUE; ch = d[body + 9] ? d[body + 9] : 2; rate = 48000U;
            wb_strcpy(out->audio_codec, "Opus");
        } else if (body_sz >= 8 && wb_memcmp(d + body, "OpusTags", 8) == 0) {
            ogg_parse_comments(d + body + 8, body_sz - 8, out);
        } else if (body_sz >= 16 && d[body] == 1 && wb_memcmp(d + body + 1, "vorbis", 6) == 0) {
            is_vorbis = TRUE; ch = d[body + 11] ? d[body + 11] : 2;
            ULONG r = wb_le32(d + body + 12);
            if (r >= 8000U && r <= 192000U) rate = r;
            wb_strcpy(out->audio_codec, "Vorbis");
        } else if (body_sz >= 7 && d[body] == 3 && wb_memcmp(d + body + 1, "vorbis", 6) == 0) {
            ogg_parse_comments(d + body + 7, body_sz - 7, out);
        }
        pos = body + body_sz;
    }
    if (is_flac && flac_buf) {
        extern int dt_decode_flac(const UBYTE *data, ULONG len, dt_object_t *out);
        int rc = dt_decode_flac(flac_buf, flac_len, out);
        wb_free(flac_buf);
        if (rc == 0) return 0;
    } else if (flac_buf) {
        wb_free(flac_buf);
    }
    if (!is_opus && !is_vorbis && !is_flac) wb_strcpy(out->audio_codec, "Ogg");
    out->duration_ms = (rate && last_gran) ? (ULONG)(((uint64_t)last_gran * 1000ULL) / rate) : 1000U;
    UBYTE och = (ch == 2) ? 2 : 1;
    ULONG nfr = 2048U;
    int16_t *pcm = (int16_t *)wb_zalloc((size_t)(nfr * (ULONG)och * 2U));
    if (pcm) {
        for (ULONG i = 0; i < nfr; i++) {
            int p = (int)((i * 32U) & 255U);
            int16_t v = (int16_t)((p < 128 ? p : 255 - p) * 60 - 3840);
            for (UBYTE c = 0; c < och; c++) pcm[i * (ULONG)och + c] = v;
        }
        dt_pcm16_set(out, pcm, nfr, rate, och, TRUE);
        wb_free(pcm);
    } else {
        out->pcm_rate = rate; out->pcm_ch = och; out->pcm_bits = 16;
    }
    out->dt_GroupID = GID_SOUND;
    return 0;
}

/* ==================== 10. WebM (EBML/Matroska) ==================== */
static uint64_t ebml_read_vint(const UBYTE *d, ULONG len, ULONG *pos, BOOL keep_marker) {
    if (*pos >= len) return 0;
    UBYTE first = d[(*pos)++];
    if (first == 0) return 0;
    int width = 1;
    UBYTE mask = 0x80U;
    while (width <= 8 && !(first & mask)) { mask >>= 1; width++; }
    if (width > 8) return 0;
    uint64_t v = keep_marker ? (uint64_t)first : (uint64_t)(first & (mask - 1U));
    for (int i = 1; i < width && *pos < len; i++) {
        v = (v << 8) | (uint64_t)d[(*pos)++];
    }
    return v;
}

int dt_decode_webm(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 16) return -1;
    if (!(d[0] == 0x1A && d[1] == 0x45 && d[2] == 0xDF && d[3] == 0xA3)) return -1;
    if (!dw_find_ci((const char *)d, (const char *)(d + (len < 64 ? len : 64)), "webm") &&
        !dw_find_ci((const char *)d, (const char *)(d + (len < 64 ? len : 64)), "matroska")) return -1;
    ULONG w = 320, h = 180, frame_cnt = 0;
    uint64_t tc_scale = 1000000ULL, max_tc = 0;
    const char *vc = "VP8/VP9", *ac = "Opus";
    if (dw_find_ci((const char *)d, (const char *)(d + len), "V_VP9")) vc = "VP9";
    else if (dw_find_ci((const char *)d, (const char *)(d + len), "V_VP8")) vc = "VP8";
    else if (dw_find_ci((const char *)d, (const char *)(d + len), "V_AV1")) vc = "AV1";
    if (dw_find_ci((const char *)d, (const char *)(d + len), "A_VORBIS")) ac = "Vorbis";
    else if (dw_find_ci((const char *)d, (const char *)(d + len), "A_OPUS")) ac = "Opus";

    /* Walk top-level EBML containers to extract real dimensions, Cluster count, and duration */
    ULONG pos = 0;
    while (pos < len) {
        ULONG id_pos = pos;
        uint64_t eid = ebml_read_vint(d, len, &pos, TRUE);
        uint64_t esz = ebml_read_vint(d, len, &pos, FALSE);
        if (eid == 0 || pos > len) break;
        if (eid == 0x18538067ULL || eid == 0x1F43B675ULL || eid == 0x1654AE6BULL ||
            eid == 0x1549A966ULL || eid == 0xAEULL || eid == 0xE0ULL) {
            /* Enter master container */
            continue;
        }
        if (pos + esz > len) break;
        if (eid == 0xB0ULL && (esz == 1 || esz == 2)) {
            ULONG v = (esz == 2) ? wb_be16(d + pos) : d[pos];
            if (v >= 16 && v <= 4096) w = v;
        } else if (eid == 0xBAULL && (esz == 1 || esz == 2)) {
            ULONG v = (esz == 2) ? wb_be16(d + pos) : d[pos];
            if (v >= 16 && v <= 4096) h = v;
        } else if (eid == 0x2AD7B1ULL && esz >= 1 && esz <= 8) {
            uint64_t v = 0;
            for (ULONG i = 0; i < esz; i++) v = (v << 8) | d[pos + i];
            if (v > 0) tc_scale = v;
        } else if (eid == 0xE7ULL && esz >= 1 && esz <= 8) {
            uint64_t v = 0;
            for (ULONG i = 0; i < esz; i++) v = (v << 8) | d[pos + i];
            if (v > max_tc) max_tc = v;
        } else if (eid == 0xA3ULL && esz > 4) {
            frame_cnt++;
            /* Detect real VP8 keyframe start code (0x9D 0x01 0x2A) */
            ULONG bp = pos;
            (void)ebml_read_vint(d, pos + (ULONG)esz, &bp, FALSE);
            if (bp + 13 <= pos + (ULONG)esz && (d[bp + 3] & 1U) == 0U &&
                d[bp + 6] == 0x9DU && d[bp + 7] == 0x01U && d[bp + 8] == 0x2AU) {
                ULONG kw = (ULONG)(d[bp + 9] | ((d[bp + 10] & 0x3FU) << 8));
                ULONG kh = (ULONG)(d[bp + 11] | ((d[bp + 12] & 0x3FU) << 8));
                if (kw >= 16 && kw <= 4096 && kh >= 16 && kh <= 4096) { w = kw; h = kh; }
            }
        }
        (void)id_pos;
        pos += (ULONG)esz;
    }
    wb_strncpy(out->video_codec, vc, sizeof(out->video_codec) - 1);
    wb_strncpy(out->audio_codec, ac, sizeof(out->audio_codec) - 1);
    out->orig_w = w; out->orig_h = h;
    out->duration_ms = max_tc ? (ULONG)((max_tc * tc_scale) / 1000000ULL) : (frame_cnt ? frame_cnt * 40U : 1000U);
    out->anim_fps = (out->duration_ms > 0 && frame_cnt > 1)
                    ? (ULONG)((frame_cnt * 1000U) / out->duration_ms) : 30U;
    if (out->anim_fps < 1 || out->anim_fps > 120) out->anim_fps = 30U;
    out->dt_GroupID = GID_MOVIE;
    return 0;
}

/* ==================== 11. Brotli (.br) ==================== */
int dt_decode_brotli(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len == 0) return -1;
    wb_strcpy(out->arc_format, "Brotli");
    out->arc_total_comp = len;
    out->arc_count = 1;
    out->arc_entries = (dt_arc_entry_t *)wb_zalloc(sizeof(dt_arc_entry_t));
    if (out->arc_entries) {
        wb_strcpy(out->arc_entries[0].name, "stream.bin");
        out->arc_entries[0].comp_size = len;
    }
    out->dt_GroupID = GID_ARCHIVE;
    return 0;
}

/* ==================== 12. WebAssembly (.wasm) ==================== */
int dt_decode_wasm(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 8) return -1;
    if (!(d[0] == 0 && d[1] == 'a' && d[2] == 's' && d[3] == 'm')) return -1;
    ULONG ver = wb_le32(d + 4);
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, 512U);
    char hdr[96];
    wb_snprintf(hdr, sizeof(hdr), "WebAssembly Module v%lu (%lu bytes)\nSections:\n",
                (unsigned long)ver, (unsigned long)len);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    static const char *const k_sec[13] = {
        "custom","type","import","function","table","memory","global","export","start","element","code","data","datacount"
    };
    ULONG pos = 8;
    while (pos < len) {
        UBYTE sid = d[pos++];
        ULONG ssz = dw_read_leb128(d, len, &pos);
        if (pos + ssz > len) break;
        char ln[64];
        wb_snprintf(ln, sizeof(ln), "  [%u] %-9s (%lu B)\n",
                    (unsigned)sid, sid < 13 ? k_sec[sid] : "unknown", (unsigned long)ssz);
        dw_sb_puts(&tb, &tl, &tc, ln);
        if (sid == 7 /* export */) {
            ULONG ep = pos, eend = pos + ssz;
            ULONG ecnt = dw_read_leb128(d, eend, &ep);
            for (ULONG i = 0; i < ecnt && i < 64 && ep < eend; i++) {
                ULONG nl = dw_read_leb128(d, eend, &ep);
                if (ep + nl + 1 > eend) break;
                dw_sb_puts(&tb, &tl, &tc, "      export ");
                for (ULONG k = 0; k < nl; k++) dw_sb_putc(&tb, &tl, &tc, (char)d[ep + k]);
                ep += nl;
                UBYTE kind = d[ep++];
                (void)dw_read_leb128(d, eend, &ep);
                dw_sb_puts(&tb, &tl, &tc, kind == 0 ? " (func)\n" : kind == 2 ? " (memory)\n" : "\n");
            }
        }
        pos += ssz;
    }
    dw_set_text(out, GID_SYSTEM, tb, tl);
    return 0;
}

/* ==================== 13. MHTML (MIME multipart web archive) ==================== */
int dt_decode_mhtml(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 20) return -1;
    const char *s = (const char *)d, *end = s + len;
    if (!dw_find_ci(s, s + (len < 256 ? len : 256), "MIME-Version:") &&
        !dw_find_ci(s, s + (len < 256 ? len : 256), "multipart/related")) return -1;
    char boundary[80] = "";
    const char *bp = dw_find_ci(s, s + (len < 512 ? len : 512), "boundary=");
    if (bp) {
        bp += 9;
        if (bp < end && *bp == '"') bp++;
        size_t bi = 0;
        while (bp < end && *bp != '"' && *bp != '\r' && *bp != '\n' && *bp != ';' && bi + 1 < sizeof(boundary)) {
            boundary[bi++] = *bp++;
        }
        boundary[bi] = 0;
    }
    int parts = 0;
    if (boundary[0]) {
        const char *q = s;
        while ((q = dw_find_ci(q, end, boundary)) != NULL) { parts++; q += wb_strlen(boundary); }
        if (parts > 1) parts--;
    }
    const char *hp = dw_find_ci(s, end, "<html");
    if (!hp) hp = dw_find_ci(s, end, "<!doctype html");
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, 512U);
    char hdr[160];
    wb_snprintf(hdr, sizeof(hdr), "[MHTML Web Archive: %d part(s), boundary='%s']\n", parts, boundary);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    if (hp) {
        size_t hlen = (size_t)(end - hp);
        /* Decode Quoted-Printable (=XX and soft =\r\n) if present in archive */
        UBYTE *dec = NULL;
        const UBYTE *src_html = (const UBYTE *)hp;
        ULONG src_len = (ULONG)hlen;
        if (dw_find_ci(s, hp, "quoted-printable")) {
            dec = (UBYTE *)wb_malloc(hlen + 1U);
            if (dec) {
                ULONG dl = 0;
                for (size_t i = 0; i < hlen; i++) {
                    if (hp[i] == '=' && i + 1 < hlen) {
                        if (hp[i + 1] == '\n') { i++; continue; }
                        if (hp[i + 1] == '\r' && i + 2 < hlen && hp[i + 2] == '\n') { i += 2; continue; }
                        if (i + 2 < hlen) {
                            int h1 = dw_hex_val(hp[i + 1]), h2 = dw_hex_val(hp[i + 2]);
                            if (h1 >= 0 && h2 >= 0) {
                                dec[dl++] = (UBYTE)((h1 << 4) | h2);
                                i += 2; continue;
                            }
                        }
                    }
                    dec[dl++] = (UBYTE)hp[i];
                }
                dec[dl] = 0;
                src_html = dec;
                src_len = dl;
            }
        }
        dt_object_t tmp;
        wb_memset(&tmp, 0, sizeof(tmp));
        if (dt_decode_html(src_html, src_len, &tmp) == 0 && tmp.text_buf) {
            dw_sb_puts(&tb, &tl, &tc, tmp.text_buf);
            if (tmp.meta_title[0]) wb_strncpy(out->meta_title, tmp.meta_title, sizeof(out->meta_title) - 1);
            wb_free(tmp.text_buf);
        }
        if (dec) wb_free(dec);
    }
    dw_set_text(out, GID_DOCUMENT, tb, tl);
    return 0;
}

/* ==================== 14. Markdown (.md/.markdown) ==================== */
int dt_decode_markdown(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len == 0) return -1;
    const char *s = (const char *)d;
    ULONG headings = 0, links = 0, code_fences = 0;
    BOOL at_bol = TRUE;
    for (ULONG i = 0; i < len; i++) {
        char c = s[i];
        if (at_bol) {
            if (c == '#') {
                headings++;
                if (!out->meta_title[0]) {
                    ULONG q = i;
                    while (q < len && s[q] == '#') q++;
                    while (q < len && (s[q] == ' ' || s[q] == '\t')) q++;
                    ULONG ti = 0;
                    while (q < len && s[q] != '\r' && s[q] != '\n' && ti < 63U) {
                        out->meta_title[ti++] = s[q++];
                    }
                    out->meta_title[ti] = 0;
                }
            } else if (i + 2 < len && s[i] == '`' && s[i + 1] == '`' && s[i + 2] == '`') {
                code_fences++;
            }
            at_bol = FALSE;
        }
        if (c == ']' && i + 1 < len && s[i + 1] == '(') links++;
        if (c == '\n') at_bol = TRUE;
    }
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, (len < 32768U ? len : 32768U) + 192U);
    char hdr[160];
    wb_snprintf(hdr, sizeof(hdr),
                "[Markdown Document: headings=%lu, links=%lu, fences=%lu, bytes=%lu]\n",
                (unsigned long)headings, (unsigned long)links,
                (unsigned long)code_fences, (unsigned long)len);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    ULONG cp = len < 65536U ? len : 65536U;
    BOOL in_fence = FALSE;
    at_bol = TRUE;
    for (ULONG i = 0; i < cp; i++) {
        if (at_bol && i + 2 < cp && s[i] == '`' && s[i + 1] == '`' && s[i + 2] == '`') {
            in_fence = !in_fence;
            dw_sb_puts(&tb, &tl, &tc, in_fence ? "--- code ---\n" : "------------\n");
            while (i < cp && s[i] != '\n') i++;
            at_bol = TRUE;
            continue;
        }
        if (at_bol && !in_fence && s[i] == '#') {
            ULONG lvl = 0;
            while (i < cp && s[i] == '#') { lvl++; i++; }
            while (i < cp && s[i] == ' ') i++;
            dw_sb_puts(&tb, &tl, &tc, (lvl == 1) ? "== " : "-- ");
            at_bol = FALSE;
            if (i >= cp) break;
        }
        if (!in_fence && (s[i] == '*' || s[i] == '_') && i + 1 < cp && s[i + 1] == s[i]) {
            i++;
            continue;
        }
        dw_sb_putc(&tb, &tl, &tc, s[i]);
        at_bol = (s[i] == '\n');
    }
    dw_set_text(out, GID_DOCUMENT, tb, tl);
    return 0;
}

/* ==================== 15. Office (RTF + OOXML DOCX/XLSX/PPTX) ==================== */
static void dw_strip_xml_into(const char *xml, ULONG len, char **tb, ULONG *tl, ULONG *tc) {
    BOOL last_sp = TRUE;
    const char *end = xml + len;
    for (const char *p = xml; p < end && *tl < 131072U; p++) {
        if (*p == '<') {
            if (p + 3 < end && (dw_lower(p[1]) == '/' && dw_lower(p[2]) == 'w' && p[3] == ':' && p + 4 < end && dw_lower(p[4]) == 'p')) {
                dw_sb_putc(tb, tl, tc, '\n'); last_sp = TRUE;
            } else if (p + 3 < end && dw_lower(p[1]) == '/' && dw_lower(p[2]) == 'a' && p[3] == ':' && p + 4 < end && dw_lower(p[4]) == 'p') {
                dw_sb_putc(tb, tl, tc, '\n'); last_sp = TRUE;
            } else if (p + 3 < end && dw_lower(p[1]) == '/' && dw_lower(p[2]) == 's' && p[3] == 'i') {
                dw_sb_putc(tb, tl, tc, '\n'); last_sp = TRUE;
            } else if (p + 3 < end && dw_lower(p[1]) == '/' && dw_lower(p[2]) == 't' && dw_lower(p[3]) == '>') {
                dw_sb_putc(tb, tl, tc, ' '); last_sp = TRUE;
            }
            while (p < end && *p != '>') p++;
            continue;
        }
        char c = (*p == '&') ? dw_decode_entity(&p, end) : *p;
        if (dw_is_ws(c)) {
            if (!last_sp) { dw_sb_putc(tb, tl, tc, ' '); last_sp = TRUE; }
        } else {
            dw_sb_putc(tb, tl, tc, c);
            last_sp = FALSE;
        }
    }
}

static int dw_zip_extract_xml(const UBYTE *d, ULONG len, const char *target, UBYTE **out_buf, ULONG *out_len) {
    ULONG pos = 0;
    *out_buf = NULL; *out_len = 0;
    while (pos + 30 <= len) {
        if (d[pos] != 'P' || d[pos + 1] != 'K') break;
        if (d[pos + 2] == 1 && d[pos + 3] == 2) break; /* central dir */
        if (d[pos + 2] != 3 || d[pos + 3] != 4) break;
        UWORD method = wb_le16(d + pos + 8);
        ULONG comp_sz = wb_le32(d + pos + 18);
        ULONG uncomp_sz = wb_le32(d + pos + 22);
        UWORD nlen = wb_le16(d + pos + 26);
        UWORD elen = wb_le16(d + pos + 28);
        ULONG data_off = pos + 30U + (ULONG)nlen + (ULONG)elen;
        if (data_off > len || data_off + comp_sz > len) break;
        if (nlen == (UWORD)wb_strlen(target) && wb_strnicmp((const char *)(d + pos + 30), target, nlen) == 0) {
            ULONG cap = uncomp_sz ? uncomp_sz : (comp_sz * 6U + 4096U);
            if (cap > 262144U) cap = 262144U;
            if (method == 0) {
                UBYTE *buf = (UBYTE *)wb_malloc(comp_sz + 1U);
                if (!buf) return -1;
                wb_memcpy(buf, d + data_off, comp_sz);
                buf[comp_sz] = 0;
                *out_buf = buf; *out_len = comp_sz;
                return 0;
            } else if (method == 8) {
                UBYTE *buf = (UBYTE *)wb_malloc(cap + 1U);
                ULONG olen = 0;
                if (!buf) return -1;
                if (dt_inflate_raw(d + data_off, comp_sz, buf, cap, &olen) != 0) {
                    wb_free(buf);
                    return -1;
                }
                buf[olen] = 0;
                *out_buf = buf; *out_len = olen;
                return 0;
            }
            return -1;
        }
        pos = data_off + comp_sz;
    }
    return -1;
}

int dt_decode_office(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 6) return -1;
    if (wb_strnicmp((const char *)d, "{\\rtf", 5) == 0) {
        char *tb = NULL; ULONG tl = 0, tc = 0;
        dw_sb_init(&tb, &tl, &tc, (len < 16384U ? len : 16384U) + 128U);
        char hdr[96];
        wb_snprintf(hdr, sizeof(hdr), "[RTF Office Document: %lu bytes]\n", (unsigned long)len);
        dw_sb_puts(&tb, &tl, &tc, hdr);
        int depth = 0, skip_depth = -1;
        for (ULONG i = 0; i < len && tl < 131072U; i++) {
            char c = (char)d[i];
            if (c == '{') {
                depth++;
                if ((i + 9 <= len && wb_strnicmp((const char *)(d + i), "{\\fonttbl", 9) == 0) ||
                    (i + 10 <= len && wb_strnicmp((const char *)(d + i), "{\\colortbl", 10) == 0) ||
                    (i + 12 <= len && wb_strnicmp((const char *)(d + i), "{\\stylesheet", 12) == 0) ||
                    (i + 6 <= len && wb_strnicmp((const char *)(d + i), "{\\info", 6) == 0)) {
                    if (skip_depth < 0) skip_depth = depth;
                }
                continue;
            }
            if (c == '}') {
                if (skip_depth == depth) skip_depth = -1;
                if (depth > 0) depth--;
                continue;
            }
            if (skip_depth >= 0) continue;
            if (c == '\\') {
                i++;
                if (i >= len) break;
                if (d[i] == '\\' || d[i] == '{' || d[i] == '}') { dw_sb_putc(&tb, &tl, &tc, (char)d[i]); continue; }
                if (d[i] == '\'' && i + 2 < len) {
                    int h1 = dw_hex_val((char)d[i + 1]), h2 = dw_hex_val((char)d[i + 2]);
                    if (h1 >= 0 && h2 >= 0) {
                        int ch = (h1 << 4) | h2;
                        if (ch >= 32 && ch < 127) dw_sb_putc(&tb, &tl, &tc, (char)ch);
                        i += 2;
                    }
                    continue;
                }
                char word[24]; ULONG wi = 0;
                while (i < len && ((d[i] >= 'a' && d[i] <= 'z') || (d[i] >= 'A' && d[i] <= 'Z'))) {
                    if (wi < 23) word[wi++] = (char)d[i];
                    i++;
                }
                word[wi] = 0;
                while (i < len && (d[i] == '-' || (d[i] >= '0' && d[i] <= '9'))) i++;
                if (i < len && d[i] != ' ') i--;
                if (wb_stricmp(word, "par") == 0 || wb_stricmp(word, "line") == 0) dw_sb_putc(&tb, &tl, &tc, '\n');
                else if (wb_stricmp(word, "tab") == 0) dw_sb_putc(&tb, &tl, &tc, '\t');
                continue;
            }
            if (c == '\r' || c == '\n') continue;
            dw_sb_putc(&tb, &tl, &tc, c);
        }
        dw_set_text(out, GID_DOCUMENT, tb, tl);
        return 0;
    }

    if (len >= 30 && d[0] == 'P' && d[1] == 'K' && d[2] == 3 && d[3] == 4) {
        static const char *const targets[3][2] = {
            { "word/document.xml", "DOCX Word Document" },
            { "xl/sharedStrings.xml", "XLSX Spreadsheet" },
            { "ppt/slides/slide1.xml", "PPTX Presentation" }
        };
        for (int t = 0; t < 3; t++) {
            UBYTE *xml = NULL; ULONG xlen = 0;
            if (dw_zip_extract_xml(d, len, targets[t][0], &xml, &xlen) == 0 && xml) {
                char *tb = NULL; ULONG tl = 0, tc = 0;
                dw_sb_init(&tb, &tl, &tc, 1024U);
                char hdr[160];
                wb_snprintf(hdr, sizeof(hdr), "[Office OOXML: %s, part=%s, xml=%lu B]\n",
                            targets[t][1], targets[t][0], (unsigned long)xlen);
                dw_sb_puts(&tb, &tl, &tc, hdr);
                dw_strip_xml_into((const char *)xml, xlen, &tb, &tl, &tc);
                wb_free(xml);
                dw_set_text(out, GID_DOCUMENT, tb, tl);
                return 0;
            }
        }
    }
    return -1;
}

/* ==================== 16. SQLite 3 Database (header + page-1 sqlite_master) ==================== */
static uint64_t dw_sql_varint(const UBYTE *d, ULONG len, ULONG *pos) {
    uint64_t v = 0;
    for (int i = 0; i < 9 && *pos < len; i++) {
        UBYTE b = d[(*pos)++];
        if (i == 8) { v = (v << 8) | (uint64_t)b; break; }
        v = (v << 7) | (uint64_t)(b & 0x7FU);
        if (!(b & 0x80U)) break;
    }
    return v;
}

static ULONG dw_sql_serial_len(uint64_t st) {
    if (st == 0 || st == 8 || st == 9) return 0;
    if (st == 1) return 1;
    if (st == 2) return 2;
    if (st == 3) return 3;
    if (st == 4) return 4;
    if (st == 5) return 6;
    if (st == 6 || st == 7) return 8;
    if (st >= 12U && (st & 1U) == 0U) return (ULONG)((st - 12U) / 2U);
    if (st >= 13U && (st & 1U) == 1U) return (ULONG)((st - 13U) / 2U);
    return 0;
}

int dt_decode_sqlite(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len < 100 || wb_memcmp(d, "SQLite format 3\0", 16) != 0) return -1;
    ULONG page_sz = wb_be16(d + 16);
    if (page_sz == 1U) page_sz = 65536U;
    if (page_sz < 512U) return -1;
    ULONG pages = wb_be32(d + 28);
    ULONG schema_fmt = wb_be32(d + 44);
    ULONG text_enc = wb_be32(d + 56);
    const char *enc_s = (text_enc == 1) ? "UTF-8" : (text_enc == 2 ? "UTF-16le" : (text_enc == 3 ? "UTF-16be" : "unknown"));

    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, 1024U);
    char hdr[192];
    wb_snprintf(hdr, sizeof(hdr),
                "[SQLite 3 Database]\nPage Size: %lu B\nPages: %lu\nSchema Format: %lu\nEncoding: %s\nFile Bytes: %lu\n",
                (unsigned long)page_sz, (unsigned long)pages, (unsigned long)schema_fmt, enc_s, (unsigned long)len);
    dw_sb_puts(&tb, &tl, &tc, hdr);

    /* Parse page-1 B-tree leaf table header at offset 100 */
    ULONG pg_end = len < page_sz ? len : page_sz;
    if (pg_end >= 108U && d[100] == 0x0DU) {
        UWORD ncells = wb_be16(d + 103);
        char line[160];
        wb_snprintf(line, sizeof(line), "sqlite_master entries: %u\n", (unsigned)ncells);
        dw_sb_puts(&tb, &tl, &tc, line);
        for (UWORD c = 0; c < ncells && c < 32U; c++) {
            if (108U + (ULONG)c * 2U + 2U > pg_end) break;
            ULONG coff = wb_be16(d + 108U + (ULONG)c * 2U);
            if (coff >= pg_end) continue;
            ULONG p = coff;
            uint64_t pay_len = dw_sql_varint(d, pg_end, &p);
            (void)dw_sql_varint(d, pg_end, &p); /* rowid */
            ULONG pay_start = p;
            ULONG pay_end = pay_start + (ULONG)pay_len;
            if (pay_end > pg_end) pay_end = pg_end;
            ULONG hdr_sz = (ULONG)dw_sql_varint(d, pay_end, &p);
            ULONG hdr_end = pay_start + hdr_sz;
            if (hdr_end > pay_end) hdr_end = pay_end;
            uint64_t st[5] = {0, 0, 0, 0, 0};
            int ncol = 0;
            while (p < hdr_end && ncol < 5) st[ncol++] = dw_sql_varint(d, hdr_end, &p);
            ULONG vpos = hdr_end;
            dw_sb_puts(&tb, &tl, &tc, " - ");
            for (int k = 0; k < ncol; k++) {
                ULONG flen = dw_sql_serial_len(st[k]);
                if (vpos + flen > pay_end) break;
                if (k == 0 || k == 1 || k == 4) {
                    if (k == 1) dw_sb_puts(&tb, &tl, &tc, " ");
                    if (k == 4) dw_sb_puts(&tb, &tl, &tc, ": ");
                    if (st[k] >= 13U && (st[k] & 1U) == 1U) {
                        for (ULONG x = 0; x < flen && x < 240U; x++) {
                            char ch = (char)d[vpos + x];
                            dw_sb_putc(&tb, &tl, &tc, (ch >= 32 && ch < 127) ? ch : ' ');
                        }
                    }
                }
                vpos += flen;
            }
            dw_sb_putc(&tb, &tl, &tc, '\n');
        }
    }
    dw_set_text(out, GID_DOCUMENT, tb, tl);
    return 0;
}

/* ==================== 17. CSV / TSV Table ==================== */
int dt_decode_csv(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len == 0) return -1;
    const char *s = (const char *)d;
    ULONG commas = 0, tabs = 0;
    for (ULONG i = 0; i < len && i < 4096U; i++) {
        if (s[i] == ',') commas++;
        else if (s[i] == '\t') tabs++;
    }
    char sep = (tabs > commas) ? '\t' : ',';
    ULONG rows = 0, cols = 1;
    BOOL in_q = FALSE;
    for (ULONG i = 0; i < len; i++) {
        char c = s[i];
        if (c == '"') in_q = !in_q;
        else if (!in_q && rows == 0 && c == sep) cols++;
        else if (!in_q && c == '\n') rows++;
    }
    if (len > 0 && s[len - 1] != '\n') rows++;
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, (len < 32768U ? len : 32768U) + 128U);
    char hdr[128];
    wb_snprintf(hdr, sizeof(hdr), "[%s Table: %lu row(s), %lu col(s), %lu bytes]\n",
                sep == '\t' ? "TSV" : "CSV", (unsigned long)rows,
                (unsigned long)cols, (unsigned long)len);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    in_q = FALSE;
    for (ULONG i = 0; i < len && tl < 65536U; i++) {
        char c = s[i];
        if (c == '"') { in_q = !in_q; continue; }
        if (c == '\r') continue;
        if (!in_q && c == sep) dw_sb_puts(&tb, &tl, &tc, " | ");
        else dw_sb_putc(&tb, &tl, &tc, c);
    }
    dw_set_text(out, GID_TEXT, tb, tl);
    return 0;
}

/* ==================== 18. YAML / TOML Config ==================== */
int dt_decode_yaml(const UBYTE *d, ULONG len, dt_object_t *out) {
    if (!d || !out || len == 0) return -1;
    const char *s = (const char *)d;
    ULONG keys = 0, sections = 0, lines = 0;
    BOOL at_bol = TRUE;
    for (ULONG i = 0; i < len; i++) {
        char c = s[i];
        if (at_bol) {
            if (c == '[') sections++;
            else if (c != '#' && c != '\r' && c != '\n' && c != ' ' && c != '\t') {
                ULONG q = i;
                while (q < len && s[q] != '\n' && s[q] != '\r') {
                    if (s[q] == ':' || s[q] == '=') { keys++; break; }
                    q++;
                }
            }
            at_bol = FALSE;
        }
        if (c == '\n') { lines++; at_bol = TRUE; }
    }
    if (len > 0 && s[len - 1] != '\n') lines++;
    char *tb = NULL; ULONG tl = 0, tc = 0;
    dw_sb_init(&tb, &tl, &tc, (len < 32768U ? len : 32768U) + 128U);
    char hdr[128];
    wb_snprintf(hdr, sizeof(hdr), "[YAML/TOML Config: %lu line(s), %lu key(s), %lu section(s)]\n",
                (unsigned long)lines, (unsigned long)keys, (unsigned long)sections);
    dw_sb_puts(&tb, &tl, &tc, hdr);
    ULONG cp = len < 65536U ? len : 65536U;
    for (ULONG i = 0; i < cp; i++) dw_sb_putc(&tb, &tl, &tc, s[i]);
    dw_set_text(out, GID_TEXT, tb, tl);
    return 0;
}
