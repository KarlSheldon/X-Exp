#define _GNU_SOURCE
#include "aw_common.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>
#include "aw_fast_ascii.h"

/* Growable HTML string builder */
typedef struct aw_sb {
    char  *buf;
    size_t len;
    size_t cap;
} aw_sb_t;

static bool sb_init(aw_sb_t *sb, size_t init_cap) {
    sb->cap = init_cap ? init_cap : 1024U;
    sb->buf = (char *)malloc(sb->cap);
    sb->len = 0;
    if (!sb->buf) { sb->cap = 0; return false; }
    sb->buf[0] = 0;
    return true;
}

static void sb_reserve(aw_sb_t *sb, size_t extra) {
    if (!sb->buf) return;
    if (sb->len + extra + 1U <= sb->cap) return;
    if (sb->cap >= 2U * 1024U * 1024U) return;
    size_t nc = sb->cap * 2U;
    while (nc < sb->len + extra + 1U && nc < 2U * 1024U * 1024U) nc *= 2U;
    char *nb = (char *)realloc(sb->buf, nc);
    if (!nb) return;
    sb->buf = nb;
    sb->cap = nc;
}

static void sb_putc(aw_sb_t *sb, char c) {
    if (!sb->buf || sb->len + 2U >= 2U * 1024U * 1024U) return;
    sb_reserve(sb, 1U);
    if (sb->len + 1U < sb->cap) {
        sb->buf[sb->len++] = c;
        sb->buf[sb->len] = 0;
    }
}

static void sb_puts(aw_sb_t *sb, const char *s) {
    if (!s || !sb->buf) return;
    size_t sl = strlen(s);
    sb_reserve(sb, sl);
    if (sb->len + sl < sb->cap) {
        memcpy(sb->buf + sb->len, s, sl);
        sb->len += sl;
        sb->buf[sb->len] = 0;
    }
}

static void sb_put_esc(aw_sb_t *sb, const char *s, size_t len) {
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '&') sb_puts(sb, "&amp;");
        else if (c == '<') sb_puts(sb, "&lt;");
        else if (c == '>') sb_puts(sb, "&gt;");
        else if (c == '"') sb_puts(sb, "&quot;");
        else sb_putc(sb, (char)c);
    }
}

static void sb_put_esc_str(aw_sb_t *sb, const char *s) {
    if (s) sb_put_esc(sb, s, strlen(s));
}

static char *sb_finish(aw_sb_t *sb) {
    if (!sb->buf) return NULL;
    char *shrunk = (char *)realloc(sb->buf, sb->len + 1U);
    return shrunk ? shrunk : sb->buf;
}

/* Shared card/table CSS inspired by AmigaWork/AmigaDrive/src/web.c */
static const char k_aw_doc_css[] =
    "body{background:#0f172a;color:#e2e8f0;margin:14px;font-size:14px;line-height:20px;}"
    "h1{color:#60a5fa;border-bottom:2px solid #2563eb;padding-bottom:6px;font-size:22px;}"
    "h2{color:#93c5fd;margin-top:12px;font-size:18px;}"
    "h3{color:#bfdbfe;margin-top:10px;font-size:15px;}"
    ".card{background:#1e293b;border:1px solid #334155;border-radius:6px;padding:12px;margin:8px 0;}"
    "pre{background:#020617;border:1px solid #1e293b;border-radius:4px;padding:10px;color:#86efac;}"
    "blockquote{border-left:3px solid #3b82f6;padding-left:12px;color:#cbd5e1;margin:6px 0;}"
    "table{width:100%;background:#1e293b;border:1px solid #334155;margin:8px 0;}"
    "th{background:#334155;color:#f8fafc;padding:6px;font-weight:bold;}"
    "td{padding:6px;color:#e2e8f0;border-top:1px solid #293548;}"
    "a{color:#60a5fa;}"
    ".ok{color:#4ade80;}"
    ".err{color:#f87171;}";

static void sb_doc_head(aw_sb_t *sb, const char *title) {
    sb_puts(sb, "<!DOCTYPE html><html><head><title>");
    sb_put_esc_str(sb, title ? title : "AmigaWeb");
    sb_puts(sb, "</title><style>");
    sb_puts(sb, k_aw_doc_css);
    sb_puts(sb, "</style></head><body>");
}

/* ==================== 1. Markdown -> HTML ==================== */
static void md_emit_inline(aw_sb_t *sb, const char *s, size_t len) {
    size_t i = 0;
    while (i < len) {
        if (s[i] == '[') {
            const char *cb = (const char *)memchr(s + i + 1, ']', len - i - 1);
            if (cb && (size_t)(cb - s + 1) < len && cb[1] == '(') {
                const char *cp = (const char *)memchr(cb + 2, ')', len - (size_t)(cb + 2 - s));
                if (cp) {
                    sb_puts(sb, "<a href=\"");
                    sb_put_esc(sb, cb + 2, (size_t)(cp - (cb + 2)));
                    sb_puts(sb, "\">");
                    sb_put_esc(sb, s + i + 1, (size_t)(cb - (s + i + 1)));
                    sb_puts(sb, "</a>");
                    i = (size_t)(cp + 1 - s);
                    continue;
                }
            }
        }
        if (s[i] == '*' && i + 1 < len && s[i + 1] == '*') {
            const char *end = NULL;
            for (size_t k = i + 2; k + 1 < len; k++) {
                if (s[k] == '*' && s[k + 1] == '*') { end = s + k; break; }
            }
            if (end) {
                sb_puts(sb, "<b>");
                sb_put_esc(sb, s + i + 2, (size_t)(end - (s + i + 2)));
                sb_puts(sb, "</b>");
                i = (size_t)(end + 2 - s);
                continue;
            }
        }
        if (s[i] == '`') {
            const char *end = (const char *)memchr(s + i + 1, '`', len - i - 1);
            if (end) {
                sb_puts(sb, "<code>");
                sb_put_esc(sb, s + i + 1, (size_t)(end - (s + i + 1)));
                sb_puts(sb, "</code>");
                i = (size_t)(end + 1 - s);
                continue;
            }
        }
        sb_put_esc(sb, s + i, 1);
        i++;
    }
}

char *aw_markdown_to_html(const char *md, size_t len, const char *title) {
    aw_sb_t sb;
    if (!sb_init(&sb, len * 2U + 1024U)) return NULL;
    sb_doc_head(&sb, title ? title : "Markdown");
    bool in_code = false, in_table = false, header_done = false;
    size_t pos = 0;
    while (pos < len) {
        const char *nl = (const char *)memchr(md + pos, '\n', len - pos);
        size_t l_len = nl ? (size_t)(nl - (md + pos)) : (len - pos);
        const char *ln = md + pos;
        pos = nl ? (size_t)(nl + 1 - md) : len;
        if (l_len > 0 && ln[l_len - 1] == '\r') l_len--;

        if (l_len >= 3 && memcmp(ln, "```", 3) == 0) {
            if (in_table) { sb_puts(&sb, "</table>"); in_table = false; }
            if (!in_code) { sb_puts(&sb, "<pre>"); in_code = true; }
            else { sb_puts(&sb, "</pre>"); in_code = false; }
            continue;
        }
        if (in_code) {
            sb_put_esc(&sb, ln, l_len);
            sb_putc(&sb, '\n');
            continue;
        }
        if (l_len == 0) {
            if (in_table) { sb_puts(&sb, "</table>"); in_table = false; header_done = false; }
            continue;
        }
        /* Horizontal rule */
        if (l_len >= 3 && (memcmp(ln, "---", 3) == 0 || memcmp(ln, "***", 3) == 0)) {
            bool all_rule = true;
            for (size_t k = 0; k < l_len; k++) {
                if (ln[k] != ln[0] && ln[k] != ' ') { all_rule = false; break; }
            }
            if (all_rule) { sb_puts(&sb, "<hr>"); continue; }
        }
        /* Pipe tables */
        if (ln[0] == '|') {
            bool is_sep = true;
            for (size_t k = 0; k < l_len; k++) {
                if (ln[k] != '|' && ln[k] != '-' && ln[k] != ':' && ln[k] != ' ') { is_sep = false; break; }
            }
            if (is_sep) { header_done = true; continue; }
            if (!in_table) { sb_puts(&sb, "<table>"); in_table = true; header_done = false; }
            sb_puts(&sb, "<tr>");
            const char *ctag = header_done ? "td" : "th";
            size_t i = 1;
            while (i < l_len) {
                const char *bar = (const char *)memchr(ln + i, '|', l_len - i);
                size_t cl = bar ? (size_t)(bar - (ln + i)) : (l_len - i);
                while (cl > 0 && ln[i] == ' ') { i++; cl--; }
                while (cl > 0 && ln[i + cl - 1] == ' ') cl--;
                if (cl > 0 || bar) {
                    sb_puts(&sb, "<"); sb_puts(&sb, ctag); sb_puts(&sb, ">");
                    md_emit_inline(&sb, ln + i, cl);
                    sb_puts(&sb, "</"); sb_puts(&sb, ctag); sb_puts(&sb, ">");
                }
                if (!bar) break;
                i = (size_t)(bar + 1 - ln);
            }
            sb_puts(&sb, "</tr>");
            continue;
        }
        if (in_table) { sb_puts(&sb, "</table>"); in_table = false; header_done = false; }

        /* Headings */
        if (ln[0] == '#') {
            int lvl = 0;
            while (lvl < 6 && (size_t)lvl < l_len && ln[lvl] == '#') lvl++;
            if ((size_t)lvl < l_len && ln[lvl] == ' ') {
                char ht[8];
                snprintf(ht, sizeof(ht), "<h%d>", lvl > 3 ? 3 : lvl);
                sb_puts(&sb, ht);
                md_emit_inline(&sb, ln + lvl + 1, l_len - (size_t)(lvl + 1));
                snprintf(ht, sizeof(ht), "</h%d>", lvl > 3 ? 3 : lvl);
                sb_puts(&sb, ht);
                continue;
            }
        }
        if (ln[0] == '>' && (l_len == 1 || ln[1] == ' ')) {
            sb_puts(&sb, "<blockquote>");
            md_emit_inline(&sb, ln + (l_len > 1 ? 2 : 1), l_len - (l_len > 1 ? 2 : 1));
            sb_puts(&sb, "</blockquote>");
            continue;
        }
        if (l_len >= 2 && (ln[0] == '-' || ln[0] == '*') && ln[1] == ' ') {
            sb_puts(&sb, "<li>");
            md_emit_inline(&sb, ln + 2, l_len - 2);
            sb_puts(&sb, "</li>");
            continue;
        }
        if (l_len >= 3 && isdigit((unsigned char)ln[0]) && ln[1] == '.' && ln[2] == ' ') {
            sb_puts(&sb, "<li>");
            md_emit_inline(&sb, ln + 3, l_len - 3);
            sb_puts(&sb, "</li>");
            continue;
        }
        sb_puts(&sb, "<p>");
        md_emit_inline(&sb, ln, l_len);
        sb_puts(&sb, "</p>");
    }
    if (in_code) sb_puts(&sb, "</pre>");
    if (in_table) sb_puts(&sb, "</table>");
    sb_puts(&sb, "</body></html>");
    return sb_finish(&sb);
}

/* ==================== 2. JSON Validator & Pretty HTML ==================== */
typedef struct aw_jp {
    const char *s;
    size_t len, pos;
    int depth, max_depth, keys, arrays;
} aw_jp_t;

static void jp_ws(aw_jp_t *j) {
    while (j->pos < j->len && isspace((unsigned char)j->s[j->pos])) j->pos++;
}
static bool jp_str(aw_jp_t *j) {
    if (j->pos >= j->len || j->s[j->pos] != '"') return false;
    j->pos++;
    while (j->pos < j->len) {
        char c = j->s[j->pos++];
        if (c == '\\') { if (j->pos >= j->len) return false; j->pos++; }
        else if (c == '"') return true;
        else if ((unsigned char)c < 0x20U) return false;
    }
    return false;
}
static bool jp_val(aw_jp_t *j) {
    jp_ws(j);
    if (j->pos >= j->len || j->depth > 64) return false;
    char c = j->s[j->pos];
    if (c == '"') return jp_str(j);
    if (c == '{') {
        j->pos++; j->depth++;
        if (j->depth > j->max_depth) j->max_depth = j->depth;
        jp_ws(j);
        if (j->pos < j->len && j->s[j->pos] == '}') { j->pos++; j->depth--; return true; }
        for (;;) {
            jp_ws(j);
            if (!jp_str(j)) return false;
            j->keys++;
            jp_ws(j);
            if (j->pos >= j->len || j->s[j->pos] != ':') return false;
            j->pos++;
            if (!jp_val(j)) return false;
            jp_ws(j);
            if (j->pos < j->len && j->s[j->pos] == ',') { j->pos++; continue; }
            if (j->pos < j->len && j->s[j->pos] == '}') { j->pos++; j->depth--; return true; }
            return false;
        }
    }
    if (c == '[') {
        j->pos++; j->depth++; j->arrays++;
        if (j->depth > j->max_depth) j->max_depth = j->depth;
        jp_ws(j);
        if (j->pos < j->len && j->s[j->pos] == ']') { j->pos++; j->depth--; return true; }
        for (;;) {
            if (!jp_val(j)) return false;
            jp_ws(j);
            if (j->pos < j->len && j->s[j->pos] == ',') { j->pos++; continue; }
            if (j->pos < j->len && j->s[j->pos] == ']') { j->pos++; j->depth--; return true; }
            return false;
        }
    }
    if (c == '-' || isdigit((unsigned char)c)) {
        if (c == '-') j->pos++;
        if (j->pos >= j->len || !isdigit((unsigned char)j->s[j->pos])) return false;
        while (j->pos < j->len && isdigit((unsigned char)j->s[j->pos])) j->pos++;
        if (j->pos < j->len && j->s[j->pos] == '.') {
            j->pos++;
            while (j->pos < j->len && isdigit((unsigned char)j->s[j->pos])) j->pos++;
        }
        if (j->pos < j->len && (j->s[j->pos] == 'e' || j->s[j->pos] == 'E')) {
            j->pos++;
            if (j->pos < j->len && (j->s[j->pos] == '+' || j->s[j->pos] == '-')) j->pos++;
            while (j->pos < j->len && isdigit((unsigned char)j->s[j->pos])) j->pos++;
        }
        return true;
    }
    if (j->len - j->pos >= 4 && memcmp(j->s + j->pos, "true", 4) == 0) { j->pos += 4; return true; }
    if (j->len - j->pos >= 5 && memcmp(j->s + j->pos, "false", 5) == 0) { j->pos += 5; return true; }
    if (j->len - j->pos >= 4 && memcmp(j->s + j->pos, "null", 4) == 0) { j->pos += 4; return true; }
    return false;
}

char *aw_json_to_html(const char *json, size_t len, const char *title) {
    aw_jp_t jp = { json, len, 0, 0, 0, 0, 0 };
    bool ok = jp_val(&jp);
    if (ok) { jp_ws(&jp); ok = (jp.pos == jp.len); }

    aw_sb_t sb;
    if (!sb_init(&sb, len * 2U + 1024U)) return NULL;
    sb_doc_head(&sb, title ? title : "JSON Viewer");
    sb_puts(&sb, "<h1>JSON Document</h1><div class=\"card\"><p class=\"");
    sb_puts(&sb, ok ? "ok" : "err");
    char meta[192];
    snprintf(meta, sizeof(meta), "\">Status: %s | Bytes: %lu | Keys: %d | Arrays: %d | Max depth: %d</p></div><pre>",
             ok ? "VALID JSON" : "INVALID JSON", (unsigned long)len, jp.keys, jp.arrays, jp.max_depth);
    sb_puts(&sb, meta);

    int indent = 0;
    bool in_str = false, esc = false;
    for (size_t i = 0; i < len && sb.len < 131072U; i++) {
        char c = json[i];
        if (in_str) {
            sb_put_esc(&sb, &c, 1);
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') in_str = false;
            continue;
        }
        if (isspace((unsigned char)c)) continue;
        if (c == '"') { in_str = true; sb_put_esc(&sb, &c, 1); }
        else if (c == '{' || c == '[') {
            sb_putc(&sb, c); sb_putc(&sb, '\n'); indent++;
            for (int k = 0; k < indent * 2 && k < 32; k++) sb_putc(&sb, ' ');
        } else if (c == '}' || c == ']') {
            if (indent > 0) indent--;
            sb_putc(&sb, '\n');
            for (int k = 0; k < indent * 2 && k < 32; k++) sb_putc(&sb, ' ');
            sb_putc(&sb, c);
        } else if (c == ',') {
            sb_putc(&sb, c); sb_putc(&sb, '\n');
            for (int k = 0; k < indent * 2 && k < 32; k++) sb_putc(&sb, ' ');
        } else if (c == ':') {
            sb_puts(&sb, ": ");
        } else {
            sb_put_esc(&sb, &c, 1);
        }
    }
    sb_puts(&sb, "</pre></body></html>");
    return sb_finish(&sb);
}

/* ==================== 3. CSV / TSV Table HTML ==================== */
char *aw_csv_to_html(const char *csv, size_t len, char delim, const char *title) {
    aw_sb_t sb;
    if (!sb_init(&sb, len * 2U + 1024U)) return NULL;
    sb_doc_head(&sb, title ? title : "Table Viewer");
    sb_puts(&sb, "<h1>Table Viewer</h1><table>");
    size_t i = 0;
    int row = 0;
    while (i < len && row < 64) {
        sb_puts(&sb, "<tr>");
        const char *tag = (row == 0) ? "th" : "td";
        int col = 0;
        while (i <= len && col < 12) {
            sb_puts(&sb, "<"); sb_puts(&sb, tag); sb_puts(&sb, ">");
            if (i < len && csv[i] == '"') {
                i++;
                while (i < len) {
                    if (csv[i] == '"') {
                        if (i + 1 < len && csv[i + 1] == '"') { sb_putc(&sb, '"'); i += 2; continue; }
                        i++; break;
                    }
                    sb_put_esc(&sb, csv + i, 1);
                    i++;
                }
                while (i < len && csv[i] != delim && csv[i] != '\n' && csv[i] != '\r') i++;
            } else {
                while (i < len && csv[i] != delim && csv[i] != '\n' && csv[i] != '\r') {
                    sb_put_esc(&sb, csv + i, 1);
                    i++;
                }
            }
            sb_puts(&sb, "</"); sb_puts(&sb, tag); sb_puts(&sb, ">");
            col++;
            if (i >= len || csv[i] == '\n' || csv[i] == '\r') break;
            if (csv[i] == delim) i++;
        }
        sb_puts(&sb, "</tr>");
        while (i < len && csv[i] != '\n') i++;
        if (i < len && csv[i] == '\n') i++;
        row++;
    }
    sb_puts(&sb, "</table></body></html>");
    return sb_finish(&sb);
}

/* ==================== 4. PDF Viewer HTML (with DataType Raster) ==================== */
char *aw_pdf_to_html(aw_app_t *app, const uint8_t *pdf, size_t len, const char *url) {
    int pages = 0;
    char pdf_ver[16] = "1.x";
    if (len >= 8 && memcmp(pdf, "%PDF-", 5) == 0) {
        size_t vl = 0;
        while (5 + vl < len && vl + 1 < sizeof(pdf_ver) && pdf[5 + vl] != '\r' && pdf[5 + vl] != '\n') {
            pdf_ver[vl] = (char)pdf[5 + vl]; vl++;
        }
        pdf_ver[vl] = 0;
    }
    for (size_t i = 0; i + 10 < len; i++) {
        if (memcmp(pdf + i, "/Type /Page", 11) == 0 || memcmp(pdf + i, "/Type/Page", 10) == 0) {
            if (i + 12 >= len || pdf[i + 11] != 's') pages++;
        }
    }
    if (pages < 1) pages = 1;

    /* Try rendering page 1 through Kickstart PDF DataType and insert into shared LRU cache */
    bool has_img = false;
    if (app) {
        const char *tp = "/tmp/aw_pdf_tmp.pdf";
        FILE *fp = fopen(tp, "wb");
        if (fp) { fwrite(pdf, 1, len, fp); fclose(fp); }
        amiga_dt_info_t info;
        uint32_t cap = 640U * 400U * 4U;
        uint32_t *buf = (uint32_t *)malloc(cap);
        if (buf && amiga_dt_decode_argb(tp, &info, buf, cap) == 0 && info.w > 0 && info.h > 0) {
            uint32_t *shrunk = (uint32_t *)realloc(buf, (size_t)info.w * (size_t)info.h * 4U);
            if (aw_img_cache_put(app, url, shrunk ? shrunk : buf, (int)info.w, (int)info.h) >= 0) {
                has_img = true;
            }
        } else {
            free(buf);
        }
        unlink(tp);
    }

    aw_sb_t sb;
    if (!sb_init(&sb, 2048U)) return NULL;
    sb_doc_head(&sb, url ? url : "PDF Document");
    char hdr[256];
    snprintf(hdr, sizeof(hdr),
             "<h1>PDF Document</h1><div class=\"card\"><p>Version: PDF %s | Pages: %d | Size: %lu bytes</p></div>",
             pdf_ver, pages, (unsigned long)len);
    sb_puts(&sb, hdr);
    if (has_img && url) {
        sb_puts(&sb, "<img src=\"");
        sb_put_esc_str(&sb, url);
        sb_puts(&sb, "\">");
    }
    /* Extract printable literal strings inside parentheses as text preview */
    sb_puts(&sb, "<pre>");
    size_t emitted = 0;
    for (size_t i = 0; i < len && emitted < 2048U; i++) {
        if (pdf[i] == '(' && i + 2 < len) {
            size_t j = i + 1, run = 0;
            char tmp[128];
            while (j < len && pdf[j] != ')' && run + 1 < sizeof(tmp)) {
                unsigned char c = pdf[j++];
                if (c == '\\' && j < len) c = pdf[j++];
                if (c >= 32 && c < 127) tmp[run++] = (char)c;
            }
            if (j < len && pdf[j] == ')' && run >= 3) {
                tmp[run] = 0;
                sb_put_esc(&sb, tmp, run);
                sb_putc(&sb, '\n');
                emitted += run + 1;
                i = j;
            }
        }
    }
    sb_puts(&sb, "</pre></body></html>");
    return sb_finish(&sb);
}

/* ==================== 5. FTP Directory Listing -> HTML ==================== */
char *aw_ftp_listing_to_html(const char *base_url, const char *listing, size_t len) {
    aw_sb_t sb;
    if (!sb_init(&sb, len * 2U + 1024U)) return NULL;
    sb_doc_head(&sb, base_url ? base_url : "FTP Index");
    sb_puts(&sb, "<h1>FTP Directory: ");
    sb_put_esc_str(&sb, base_url ? base_url : "ftp://");
    sb_puts(&sb, "</h1><table><tr><th>Name</th><th>Type</th><th>Size</th></tr>");
    sb_puts(&sb, "<tr><td><a href=\"../\">..</a></td><td>dir</td><td>-</td></tr>");

    size_t pos = 0;
    while (pos < len) {
        const char *nl = (const char *)memchr(listing + pos, '\n', len - pos);
        size_t ll = nl ? (size_t)(nl - (listing + pos)) : (len - pos);
        const char *ln = listing + pos;
        pos = nl ? (size_t)(nl + 1 - listing) : len;
        if (ll > 0 && ln[ll - 1] == '\r') ll--;
        if (ll == 0) continue;

        char row[512];
        size_t cp = ll < sizeof(row) - 1 ? ll : sizeof(row) - 1;
        memcpy(row, ln, cp);
        row[cp] = 0;

        bool is_dir = (row[0] == 'd');
        const char *name = row;
        char size_str[24] = "-";
        /* Parse UNIX LIST line: perms links user group size mon day time name */
        if ((row[0] == '-' || row[0] == 'd' || row[0] == 'l') && strchr(row, ' ')) {
            int fields = 0;
            char *p = row;
            while (*p && fields < 8) {
                while (*p == ' ' || *p == '\t') p++;
                char *tok = p;
                while (*p && *p != ' ' && *p != '\t') p++;
                fields++;
                if (fields == 5) {
                    size_t sl = (size_t)(p - tok);
                    if (sl >= sizeof(size_str)) sl = sizeof(size_str) - 1;
                    memcpy(size_str, tok, sl);
                    size_str[sl] = 0;
                }
            }
            while (*p == ' ' || *p == '\t') p++;
            if (*p) name = p;
        }
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        sb_puts(&sb, "<tr><td><a href=\"");
        sb_put_esc_str(&sb, name);
        if (is_dir) sb_putc(&sb, '/');
        sb_puts(&sb, "\">");
        sb_put_esc_str(&sb, name);
        if (is_dir) sb_putc(&sb, '/');
        sb_puts(&sb, "</a></td><td>");
        sb_puts(&sb, is_dir ? "dir" : "file");
        sb_puts(&sb, "</td><td>");
        sb_put_esc_str(&sb, is_dir ? "-" : size_str);
        sb_puts(&sb, "</td></tr>");
    }
    sb_puts(&sb, "</table></body></html>");
    return sb_finish(&sb);
}

/* ==================== 6. Local / GDRIVE: Directory Browser -> HTML ==================== */
char *aw_dir_to_html(const char *display_url, const char *posix_dir) {
    aw_sb_t sb;
    if (!sb_init(&sb, 4096U)) return NULL;
    sb_doc_head(&sb, display_url ? display_url : posix_dir);
    sb_puts(&sb, "<h1>Directory: ");
    sb_put_esc_str(&sb, display_url ? display_url : posix_dir);
    sb_puts(&sb, "</h1><table><tr><th>Name</th><th>Type</th><th>Size</th></tr>");
    DIR *dp = opendir(posix_dir);
    if (!dp) {
        sb_puts(&sb, "</table><div class=\"card\"><p class=\"err\">Cannot open directory.</p></div></body></html>");
        return sb_finish(&sb);
    }
    struct dirent *de;
    int count = 0;
    while ((de = readdir(dp)) != NULL && count < 128) {
        if (strcmp(de->d_name, ".") == 0) continue;
        char full[640];
        snprintf(full, sizeof(full), "%s/%s", posix_dir, de->d_name);
        struct stat st;
        bool is_dir = false;
        unsigned long sz = 0;
        if (stat(full, &st) == 0) {
            is_dir = S_ISDIR(st.st_mode);
            sz = (unsigned long)st.st_size;
        }
        char href[640];
        size_t dl = strlen(display_url ? display_url : "");
        bool need_sl = (dl > 0 && display_url[dl - 1] != '/' && display_url[dl - 1] != ':');
        snprintf(href, sizeof(href), "%s%s%s%s",
                 display_url ? display_url : "", need_sl ? "/" : "", de->d_name, is_dir ? "/" : "");
        sb_puts(&sb, "<tr><td><a href=\"");
        sb_put_esc_str(&sb, href);
        sb_puts(&sb, "\">");
        sb_put_esc_str(&sb, de->d_name);
        if (is_dir) sb_putc(&sb, '/');
        sb_puts(&sb, "</a></td><td>");
        sb_puts(&sb, is_dir ? "dir" : "file");
        sb_puts(&sb, "</td><td>");
        if (is_dir) sb_puts(&sb, "-");
        else {
            char nb[32];
            snprintf(nb, sizeof(nb), "%lu B", sz);
            sb_puts(&sb, nb);
        }
        sb_puts(&sb, "</td></tr>");
        count++;
    }
    closedir(dp);
    sb_puts(&sb, "</table></body></html>");
    return sb_finish(&sb);
}

/* ==================== 7. Kickstart DataTypes v47.3 HTML Wrapper ==================== */
char *aw_dt_to_html(const char *display_url, const char *dt_name, const char *text) {
    aw_sb_t sb;
    if (!sb_init(&sb, 4096U)) return NULL;
    sb_doc_head(&sb, display_url ? display_url : "DataType");
    sb_puts(&sb, "<h1>DataType: ");
    sb_put_esc_str(&sb, dt_name && dt_name[0] ? dt_name : "unknown");
    sb_puts(&sb, "</h1><div class=\"card\"><p>");
    sb_put_esc_str(&sb, display_url ? display_url : "");
    sb_puts(&sb, "</p></div><pre>");
    sb_put_esc_str(&sb, text && text[0] ? text : "(no text content)");
    sb_puts(&sb, "</pre></body></html>");
    return sb_finish(&sb);
}

/* ==================== 8. about:memory, about:plugins & about:apps ==================== */
char *aw_about_page_html(aw_app_t *app, const char *page) {
    aw_sb_t sb;
    if (!sb_init(&sb, 4096U)) return NULL;
    if (page && strcasecmp(page, "memory") == 0) {
        aw_mem_stats_t ms;
        aw_collect_mem_stats(app, &ms);
        sb_doc_head(&sb, "about:memory");
        sb_puts(&sb, "<h1>AmigaWeb 2.1 Memory &amp; Speed Inspector</h1><div class=\"card\"><table>");
        sb_puts(&sb, "<tr><th>Metric</th><th>Current</th><th>Notes</th></tr>");
        char row[320];
        snprintf(row, sizeof(row), "<tr><td>aw_app_t struct</td><td>%lu B</td><td>Baseline: 8,353,032 B | Frame: %ums | Blit: %ums</td></tr>",
                 (unsigned long)ms.app_struct_bytes, (unsigned)ms.last_render_ms, (unsigned)ms.last_blit_ms);
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>Dynamic profile</td><td>%s</td><td>nodes=%d boxes=%d rules=%d js=%lu MiB | search=%s</td></tr>",
                 (app && app->low_mem) ? "LOW-MEM" : ((app && app->high_mem) ? "HIGH-MEM" : "STANDARD"),
                 app ? app->max_nodes : AW_MAX_NODES_DEF,
                 app ? app->max_boxes : AW_MAX_BOXES_DEF,
                 app ? app->max_rules : AW_MAX_RULES_DEF,
                 app ? (unsigned long)(app->js_mem_limit >> 20) : 16UL,
                 aw_search_engine_name(app ? app->search_engine : 0));
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>Doc slab arenas</td><td>%lu B</td><td>%d nodes, %d CSS rules</td></tr>",
                 (unsigned long)ms.arena_doc_bytes, ms.total_nodes, ms.total_rules);
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>Layout slab arenas</td><td>%lu B</td><td>%d boxes, %d inactive shed</td></tr>",
                 (unsigned long)ms.arena_layout_bytes, ms.total_boxes, ms.inactive_shed);
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>Shared LRU image cache</td><td>%lu / %lu B</td><td>%d/%d slots (hits=%u, evict=%u)</td></tr>",
                 (unsigned long)ms.img_cache_bytes, (unsigned long)(app ? app->img_cache_budget : AW_IMG_CACHE_DEF),
                 ms.img_slots_used, AW_IMG_CACHE_SLOTS, ms.img_hits, ms.img_evictions);
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>Bounded HTTP / RAD cache</td><td>%lu / %lu B</td><td>%d/%d slots (hits=%u, rad_hits=%u, miss=%u, ev=%u)</td></tr>",
                 (unsigned long)ms.http_cache_bytes, (unsigned long)(app ? app->http_cache_budget : AW_HTTP_CACHE_DEF),
                 ms.http_slots_used, AW_HTTP_CACHE_SLOTS, ms.http_hits, ms.rad_hits, ms.http_misses, ms.http_evictions);
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>FreeType glyph cache</td><td>%lu / 262144 B</td><td>ASCII direct + 2-way 512 slots UTF-8 | hits=%u, misses=%u (no hinting)</td></tr>",
                 (unsigned long)ms.glyph_cache_bytes, ms.glyph_hits, ms.glyph_misses);
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>TLS CA bundle</td><td>%s</td><td>22-root ca-fast.crt (~31 KiB) w/ full 121-root fallback</td></tr>",
                 (app && app->use_full_ca) ? "full ca-certificates.crt" : "ca-fast.crt");
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>glibc heap / mmap</td><td>%lu B / %lu B free / %lu B mmap</td><td>malloc_trim(0) returns pages to kernel</td></tr>",
                 (unsigned long)ms.heap_used, (unsigned long)ms.heap_free, (unsigned long)ms.mmap_bytes);
        sb_puts(&sb, row);
        snprintf(row, sizeof(row), "<tr><td>68060 / HighMem / RAD:</td><td>Exec %lu KiB | HMEM %u/%u MiB</td><td>RAD drives=%u | cache=%s</td></tr>",
                 (unsigned long)(ms.exec_free_bytes / 1024U),
                 (unsigned)ms.hmem_free_mib, (unsigned)ms.hmem_total_mib,
                 (unsigned)ms.rad_count, (app && app->rad_cache_dir[0]) ? app->rad_cache_dir : "RAM-only");
        sb_puts(&sb, row);
        sb_puts(&sb, "</table></div><p><a href=\"about:plugins\">about:plugins</a> | <a href=\"about:apps\">about:apps</a></p></body></html>");
        return sb_finish(&sb);
    }

    if (page && strcasecmp(page, "plugins") == 0) {
        sb_doc_head(&sb, "about:plugins");
        sb_puts(&sb, "<h1>AmigaWeb 2.1 Plugins, DataTypes &amp; Volumes</h1>");
        sb_puts(&sb, "<h2>AMPL OS Plugins (SYS:Plugins/)</h2><table><tr><th>Plugin</th><th>Kind</th><th>Command</th><th>Version</th></tr>");
        DIR *dp = opendir("/sys/Plugins");
        int pcnt = 0;
        if (dp) {
            struct dirent *de;
            while ((de = readdir(dp)) != NULL && pcnt < 32) {
                if (!strstr(de->d_name, ".plugin")) continue;
                char pp[300];
                snprintf(pp, sizeof(pp), "/sys/Plugins/%s", de->d_name);
                FILE *fp = fopen(pp, "r");
                if (!fp) continue;
                char name[48] = "", kind[24] = "", cmd[32] = "", ver[16] = "";
                char ln[160];
                while (fgets(ln, sizeof(ln), fp)) {
                    size_t ll = strlen(ln);
                    while (ll > 0 && (ln[ll - 1] == '\n' || ln[ll - 1] == '\r')) ln[--ll] = 0;
                    if (strncmp(ln, "NAME=", 5) == 0) snprintf(name, sizeof(name), "%.*s", (int)sizeof(name) - 1, ln + 5);
                    else if (strncmp(ln, "KIND=", 5) == 0) snprintf(kind, sizeof(kind), "%.*s", (int)sizeof(kind) - 1, ln + 5);
                    else if (strncmp(ln, "CMD=", 4) == 0) snprintf(cmd, sizeof(cmd), "%.*s", (int)sizeof(cmd) - 1, ln + 4);
                    else if (strncmp(ln, "VERSION=", 8) == 0) snprintf(ver, sizeof(ver), "%.*s", (int)sizeof(ver) - 1, ln + 8);
                }
                fclose(fp);
                char row[512];
                snprintf(row, sizeof(row), "<tr><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>",
                         name[0] ? name : de->d_name, kind[0] ? kind : "DOS", cmd[0] ? cmd : "-", ver[0] ? ver : "1.0");
                sb_puts(&sb, row);
                pcnt++;
            }
            closedir(dp);
        }
        if (pcnt == 0) sb_puts(&sb, "<tr><td colspan=\"4\">No .plugin manifests found</td></tr>");
        sb_puts(&sb, "</table><h2>Kickstart DataTypes v47.3 (58 Types)</h2><div class=\"card\">");
        sb_puts(&sb, "<p>Web + Document formats decoded natively via SYS_AMIGA_LVO op 25: DOCX/XLSX/PPTX/RTF, SQLite 3, YAML/TOML, WOFF/WOFF2, MHTML, ZIP/LHA/7z/TAR/GZ/BZ2/XZ/RAR.</p>");
        sb_puts(&sb, "<p>Audio codecs (MP3/MP2/FLAC) pre-size PCM and subframe buffers to cut peak kernel heap up to 45x.</p></div>");
        sb_puts(&sb, "<h2>System Accelerators &amp; Cloud Mounts</h2><div class=\"card\">");
        char sysrow[288];
        snprintf(sysrow, sizeof(sysrow), "<p>HighMem: %u/%u MiB free | RAD: %u mounted | TLS CA: %s | GDRIVE: /mnt/gdrive | Downloads: %s</p>",
                 app ? (unsigned)app->hmem_free_mib : 0U,
                 app ? (unsigned)app->hmem_total_mib : 0U,
                 app ? (unsigned)app->rad_count : 0U,
                 (app && app->use_full_ca) ? "full" : "fast",
                 (app && app->downloads_dir_amiga[0]) ? app->downloads_dir_amiga : "SYS:Downloads");
        sb_puts(&sb, sysrow);
        sb_puts(&sb, "<p><a href=\"about:memory\">about:memory</a> | <a href=\"about:apps\">about:apps</a> | <a href=\"SYS:Samples/Web/sample.sqlite\">sample.sqlite</a></p></div></body></html>");
        return sb_finish(&sb);
    }

    sb_doc_head(&sb, "about:apps");
    sb_puts(&sb, "<h1>AmigaWork Suite &amp; Web Apps</h1>");
    sb_puts(&sb, "<table><tr><th>Application</th><th>Binary / Scheme</th><th>Role</th></tr>");
    sb_puts(&sb, "<tr><td>AmigaWeb 2.1</td><td>/usr/bin/amigaweb</td><td>toolbar.library v47.1 menus &amp; docked icon toolbar, find bar, scrollbar drag, TLS 1.3</td></tr>");
    sb_puts(&sb, "<tr><td>AmigaWebIRC</td><td>irc:// / ircs://</td><td>IRC client with mbedTLS 3.6.2 &amp; Workbench GUI</td></tr>");
    sb_puts(&sb, "<tr><td>AmiTelnet</td><td>telnet://</td><td>Telnet client with IAC, NAWS, ANSI &amp; Workbench GUI</td></tr>");
    sb_puts(&sb, "<tr><td>AmigaFTP60</td><td>ftp://</td><td>C++17 FTP client/server with dual-pane Workbench GUI</td></tr>");
    sb_puts(&sb, "<tr><td>AmiJS</td><td>/usr/bin/amijs</td><td>MuJS 1.3.12 low-RAM JS engine (--js-engine mujs)</td></tr>");
    sb_puts(&sb, "<tr><td>AmiWork</td><td>github://owner/repo</td><td>GitHub snapshot fetcher, safe ZIP extractor &amp; Workbench GUI</td></tr>");
    sb_puts(&sb, "<tr><td>AmigaMarkdown</td><td>/usr/bin/amigamarkdown</td><td>Markdown viewer, HTML converter &amp; Workbench GUI</td></tr>");
    sb_puts(&sb, "<tr><td>AmigaJSON</td><td>/usr/bin/amigajson</td><td>JSON validator, formatter &amp; Workbench GUI</td></tr>");
    sb_puts(&sb, "<tr><td>AmigaPDF</td><td>/usr/bin/amigapdf</td><td>PDF info, text extractor &amp; Workbench GUI</td></tr>");
    sb_puts(&sb, "</table><h2>Sample Web &amp; Document Files</h2><div class=\"card\">");
    sb_puts(&sb, "<p><a href=\"https://www.google.com/\">Google</a> | ");
    sb_puts(&sb, "<a href=\"https://aminet.net/\">Aminet</a> | ");
    sb_puts(&sb, "<a href=\"SYS:Samples/Web/sample.md\">sample.md</a> | ");
    sb_puts(&sb, "<a href=\"SYS:Samples/Web/sample.json\">sample.json</a> | ");
    sb_puts(&sb, "<a href=\"SYS:Samples/Web/sample.sqlite\">sample.sqlite</a> | ");
    sb_puts(&sb, "<a href=\"SYS:Samples/Web/sample.docx\">sample.docx</a> | ");
    sb_puts(&sb, "<a href=\"GDRIVE:\">GDRIVE:</a> | ");
    sb_puts(&sb, "<a href=\"about:plugins\">about:plugins</a> | ");
    sb_puts(&sb, "<a href=\"about:memory\">about:memory</a></p></div></body></html>");
    return sb_finish(&sb);
}
