/* Clean-room AmigaOS FlexCat catalog & source description generator.
 * Supports .cd/.ct parsing, EA IFF-85 FORM CTLG .catalog output, NEWCTFILE,
 * and .sd template generation (compatible with AmigaSDK-gcc flexcat .sd templates).
 * Pure C11, zero VLAs, zero compiler extensions, MSVC-compatible. */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FC_VER_STR "FlexCat 2.18 (AmigaOS68k Clean-Room)"

typedef struct {
    char     id_name[96];
    uint32_t id_num;
    int      min_len;
    int      max_len;
    char    *def_str;
    char    *trans_str;
} fc_entry_t;

typedef struct {
    fc_entry_t *items;
    size_t      count;
    size_t      cap;
    int         version;
    int         codeset;
    char        language[64];
    char        ver_str[128];
} fc_cat_t;

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

static int ci_starts(const char *s, const char *pfx) {
    while (*pfx) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*pfx)) return 0;
        s++; pfx++;
    }
    return 1;
}

static char *fc_strdup(const char *s) {
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1U);
    if (p) memcpy(p, s, n + 1U);
    return p;
}

static void fc_put_be32(FILE *fp, uint32_t v) {
    uint8_t b[4];
    b[0] = (uint8_t)((v >> 24) & 0xFFU);
    b[1] = (uint8_t)((v >> 16) & 0xFFU);
    b[2] = (uint8_t)((v >> 8) & 0xFFU);
    b[3] = (uint8_t)(v & 0xFFU);
    fwrite(b, 1, 4, fp);
}

static char *read_text_file(const char *path, size_t *out_sz) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long lsz = ftell(fp);
    if (lsz < 0) { fclose(fp); return NULL; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    size_t sz = (size_t)lsz;
    char *buf = (char *)malloc(sz + 1U);
    if (!buf) { fclose(fp); return NULL; }
    if (sz > 0 && fread(buf, 1, sz, fp) != sz) { free(buf); fclose(fp); return NULL; }
    buf[sz] = '\0';
    fclose(fp);
    if (out_sz) *out_sz = sz;
    return buf;
}

static void fc_unescape(const char *src, char *dst, size_t dcap) {
    size_t di = 0;
    for (size_t si = 0; src[si] && di + 1U < dcap; ) {
        if (src[si] == '\\' && src[si + 1]) {
            char c = src[si + 1];
            si += 2;
            if (c == 'n') dst[di++] = '\n';
            else if (c == 'r') dst[di++] = '\r';
            else if (c == 't') dst[di++] = '\t';
            else if (c == '0') dst[di++] = '\0';
            else if (c == '\\' || c == '"' || c == '\'') dst[di++] = c;
            else if (c == 'x' && isxdigit((unsigned char)src[si])) {
                unsigned val = 0;
                int k = 0;
                while (k < 2 && isxdigit((unsigned char)src[si])) {
                    char h = src[si++];
                    val <<= 4;
                    if (h >= '0' && h <= '9') val |= (unsigned)(h - '0');
                    else if (h >= 'a' && h <= 'f') val |= (unsigned)(h - 'a' + 10);
                    else val |= (unsigned)(h - 'A' + 10);
                    k++;
                }
                dst[di++] = (char)(val & 0xFFU);
            } else {
                dst[di++] = c;
            }
        } else {
            dst[di++] = src[si++];
        }
    }
    dst[di] = '\0';
}

static void fc_escape_c(const char *src, FILE *out) {
    fputc('"', out);
    for (size_t i = 0; src[i]; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\\') fputs("\\\\", out);
        else if (c == '"') fputs("\\\"", out);
        else if (c == '\n') fputs("\\n", out);
        else if (c == '\r') fputs("\\r", out);
        else if (c == '\t') fputs("\\t", out);
        else if (c >= 32 && c < 127) fputc((int)c, out);
        else fprintf(out, "\\x%02x", (unsigned)c);
    }
    fputc('"', out);
}

static char *trim_line_end(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
    return s;
}

static int parse_cd_file(const char *path, fc_cat_t *cat) {
    size_t sz = 0;
    char *txt = read_text_file(path, &sz);
    if (!txt) return -1;
    cat->version = 1;
    cat->codeset = 0;
    strcpy(cat->language, "english");
    cat->ver_str[0] = '\0';

    uint32_t next_id = 0;
    char *p = txt;
    while (*p) {
        char *line = p;
        char *nl = strchr(p, '\n');
        if (nl) { *nl = '\0'; p = nl + 1; } else { p += strlen(p); }
        trim_line_end(line);
        if (!line[0] || line[0] == ';') continue;
        if (line[0] == '#') {
            if (ci_starts(line, "## version") || ci_starts(line, "##version")) {
                const char *v = line + 9;
                while (*v && !isdigit((unsigned char)*v)) v++;
                if (*v) cat->version = atoi(v);
                strncpy(cat->ver_str, line + 2, sizeof(cat->ver_str) - 1);
            } else if (ci_starts(line, "## language") || ci_starts(line, "##language")) {
                const char *v = line + 2;
                while (*v == ' ' || *v == '\t') v++;
                if (ci_starts(v, "language")) v += 8;
                while (*v == ' ' || *v == '\t') v++;
                if (*v) { strncpy(cat->language, v, sizeof(cat->language) - 1); cat->language[sizeof(cat->language) - 1] = '\0'; }
            } else if (ci_starts(line, "## codeset") || ci_starts(line, "##codeset")) {
                const char *v = line + 9;
                while (*v && !isdigit((unsigned char)*v)) v++;
                if (*v) cat->codeset = atoi(v);
            }
            continue;
        }
        /* Entry header: MSG_NAME (id/min/max) */
        const char *lp = strchr(line, '(');
        if (!lp) continue;
        char name[96];
        size_t nl_len = (size_t)(lp - line);
        while (nl_len > 0 && (line[nl_len - 1] == ' ' || line[nl_len - 1] == '\t')) nl_len--;
        if (nl_len == 0 || nl_len >= sizeof(name)) continue;
        memcpy(name, line, nl_len);
        name[nl_len] = '\0';

        uint32_t id = next_id;
        int minl = -1, maxl = -1;
        const char *spec = lp + 1;
        while (*spec == ' ' || *spec == '\t') spec++;
        if (isdigit((unsigned char)*spec) || (*spec == '+' && isdigit((unsigned char)spec[1]))) {
            id = (uint32_t)strtoul(spec, NULL, 0);
        }
        const char *sl1 = strchr(spec, '/');
        if (sl1) {
            if (isdigit((unsigned char)sl1[1])) minl = atoi(sl1 + 1);
            const char *sl2 = strchr(sl1 + 1, '/');
            if (sl2 && isdigit((unsigned char)sl2[1])) maxl = atoi(sl2 + 1);
        }
        next_id = id + 1U;

        /* Read string line(s) with trailing backslash continuation */
        char raw[4096];
        raw[0] = '\0';
        size_t rlen = 0;
        while (*p) {
            char *sl = p;
            char *snl = strchr(p, '\n');
            if (snl) { *snl = '\0'; p = snl + 1; } else { p += strlen(p); }
            trim_line_end(sl);
            if (sl[0] == ';') continue;
            size_t sln = strlen(sl);
            int cont = 0;
            if (sln > 0 && sl[sln - 1] == '\\') {
                cont = 1;
                sl[--sln] = '\0';
            }
            if (rlen + sln + 1U < sizeof(raw)) {
                memcpy(raw + rlen, sl, sln);
                rlen += sln;
                raw[rlen] = '\0';
            }
            if (!cont) break;
        }
        char unesc[4096];
        fc_unescape(raw, unesc, sizeof(unesc));
        if (cat->count == cat->cap) {
            size_t nc = cat->cap ? cat->cap * 2U : 32U;
            fc_entry_t *ni = (fc_entry_t *)realloc(cat->items, nc * sizeof(fc_entry_t));
            if (!ni) { free(txt); return -1; }
            cat->items = ni;
            cat->cap = nc;
        }
        fc_entry_t *e = &cat->items[cat->count++];
        memset(e, 0, sizeof(*e));
        strncpy(e->id_name, name, sizeof(e->id_name) - 1);
        e->id_num = id;
        e->min_len = minl;
        e->max_len = maxl;
        e->def_str = fc_strdup(unesc);
    }
    free(txt);
    return 0;
}

static int parse_ct_file(const char *path, fc_cat_t *cat) {
    char *txt = read_text_file(path, NULL);
    if (!txt) return -1;
    char *p = txt;
    while (*p) {
        char *line = p;
        char *nl = strchr(p, '\n');
        if (nl) { *nl = '\0'; p = nl + 1; } else { p += strlen(p); }
        trim_line_end(line);
        if (!line[0] || line[0] == ';') continue;
        if (line[0] == '#') {
            if (ci_starts(line, "## version") || ci_starts(line, "##version")) {
                const char *v = line + 9;
                while (*v && !isdigit((unsigned char)*v)) v++;
                if (*v) cat->version = atoi(v);
                strncpy(cat->ver_str, line + 2, sizeof(cat->ver_str) - 1);
            } else if (ci_starts(line, "## language") || ci_starts(line, "##language")) {
                const char *v = line + 2;
                while (*v == ' ' || *v == '\t') v++;
                if (ci_starts(v, "language")) v += 8;
                while (*v == ' ' || *v == '\t') v++;
                if (*v) { strncpy(cat->language, v, sizeof(cat->language) - 1); cat->language[sizeof(cat->language) - 1] = '\0'; }
            } else if (ci_starts(line, "## codeset") || ci_starts(line, "##codeset")) {
                const char *v = line + 9;
                while (*v && !isdigit((unsigned char)*v)) v++;
                if (*v) cat->codeset = atoi(v);
            }
            continue;
        }
        char name[96];
        size_t i = 0;
        while (line[i] && line[i] != ' ' && line[i] != '\t' && i + 1U < sizeof(name)) {
            name[i] = line[i]; i++;
        }
        name[i] = '\0';
        char raw[4096];
        raw[0] = '\0';
        size_t rlen = 0;
        while (*p) {
            char *sl = p;
            char *snl = strchr(p, '\n');
            if (snl) { *snl = '\0'; p = snl + 1; } else { p += strlen(p); }
            trim_line_end(sl);
            if (sl[0] == ';') continue;
            size_t sln = strlen(sl);
            int cont = 0;
            if (sln > 0 && sl[sln - 1] == '\\') { cont = 1; sl[--sln] = '\0'; }
            if (rlen + sln + 1U < sizeof(raw)) {
                memcpy(raw + rlen, sl, sln); rlen += sln; raw[rlen] = '\0';
            }
            if (!cont) break;
        }
        char unesc[4096];
        fc_unescape(raw, unesc, sizeof(unesc));
        for (size_t k = 0; k < cat->count; k++) {
            if (strcmp(cat->items[k].id_name, name) == 0) {
                free(cat->items[k].trans_str);
                cat->items[k].trans_str = fc_strdup(unesc);
                break;
            }
        }
    }
    free(txt);
    return 0;
}

static int write_iff_catalog(const char *path, const fc_cat_t *cat, const char *base_name) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;

    char fver[160];
    snprintf(fver, sizeof(fver), "$VER: %s.catalog %d.0 (20.12.2026)", base_name, cat->version);
    uint32_t fver_len = (uint32_t)(strlen(fver) + 1U);
    uint32_t lang_len = (uint32_t)(strlen(cat->language) + 1U);
    uint32_t cset_len = 4U;

    uint32_t strs_len = 0;
    for (size_t i = 0; i < cat->count; i++) {
        const char *s = cat->items[i].trans_str ? cat->items[i].trans_str : cat->items[i].def_str;
        uint32_t sl = (uint32_t)(strlen(s) + 1U);
        uint32_t pad = (sl + 3U) & ~3U;
        strs_len += 8U + pad;
    }

    uint32_t form_sz = 4U; /* "CTLG" */
    form_sz += 8U + ((fver_len + 1U) & ~1U);
    form_sz += 8U + ((lang_len + 1U) & ~1U);
    form_sz += 8U + cset_len;
    form_sz += 8U + strs_len;

    fwrite("FORM", 1, 4, fp);
    fc_put_be32(fp, form_sz);
    fwrite("CTLG", 1, 4, fp);

    fwrite("FVER", 1, 4, fp);
    fc_put_be32(fp, fver_len);
    fwrite(fver, 1, fver_len, fp);
    if (fver_len & 1U) fputc(0, fp);

    fwrite("LANG", 1, 4, fp);
    fc_put_be32(fp, lang_len);
    fwrite(cat->language, 1, lang_len, fp);
    if (lang_len & 1U) fputc(0, fp);

    fwrite("CSET", 1, 4, fp);
    fc_put_be32(fp, cset_len);
    fc_put_be32(fp, (uint32_t)cat->codeset);

    fwrite("STRS", 1, 4, fp);
    fc_put_be32(fp, strs_len);
    for (size_t i = 0; i < cat->count; i++) {
        const char *s = cat->items[i].trans_str ? cat->items[i].trans_str : cat->items[i].def_str;
        uint32_t sl = (uint32_t)(strlen(s) + 1U);
        uint32_t pad = (sl + 3U) & ~3U;
        fc_put_be32(fp, cat->items[i].id_num);
        fc_put_be32(fp, sl);
        fwrite(s, 1, sl, fp);
        for (uint32_t z = sl; z < pad; z++) fputc(0, fp);
    }

    fclose(fp);
    return 0;
}

static int write_new_ct(const char *path, const fc_cat_t *cat) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    fprintf(fp, "## version $VER: XX.catalog %d.0 (20.12.2026)\n", cat->version);
    fprintf(fp, "## codeset %d\n", cat->codeset);
    fprintf(fp, "## language X\n;\n");
    for (size_t i = 0; i < cat->count; i++) {
        fprintf(fp, "%s\n\n; %s\n", cat->items[i].id_name, cat->items[i].def_str);
    }
    fclose(fp);
    return 0;
}

static void emit_sd_line(FILE *out, const char *line, const fc_cat_t *cat,
                         const char *base_name, const char *cd_file,
                         size_t idx, int is_last, int stringtype_c) {
    const fc_entry_t *e = (idx < cat->count) ? &cat->items[idx] : NULL;
    for (size_t i = 0; line[i]; i++) {
        if (line[i] == '\\' && line[i + 1] == 'n') {
            fputc('\n', out); i++; continue;
        }
        if (line[i] == '%' && line[i + 1]) {
            char c = line[++i];
            if (c == '%') fputc('%', out);
            else if (c == 'b') fputs(base_name, out);
            else if (c == 'v') fprintf(out, "%d", cat->version);
            else if (c == 'n') fprintf(out, "%lu", (unsigned long)cat->count);
            else if (c == 'l') {
                if (stringtype_c) fc_escape_c(cat->language, out);
                else fputs(cat->language, out);
            } else if (c == 'f' && line[i + 1]) {
                char c2 = line[++i];
                if (c2 == 'v') fputs(FC_VER_STR, out);
                else if (c2 == '0') fputs(cd_file, out);
            } else if (c == 'i' && e) fputs(e->id_name, out);
            else if (c == 'd' && e) fprintf(out, "%u", (unsigned)e->id_num);
            else if (c == 'e' && e) fprintf(out, "%lu", (unsigned long)idx);
            else if (c == 's' && e) {
                const char *s = e->def_str;
                if (stringtype_c) fc_escape_c(s, out);
                else fputs(s, out);
            } else if (c == '(') {
                const char *end = strchr(line + i + 1, ')');
                if (end) {
                    if (!is_last) fwrite(line + i + 1, 1, (size_t)(end - (line + i + 1)), out);
                    i = (size_t)(end - line);
                }
            }
            continue;
        }
        fputc(line[i], out);
    }
    fputc('\n', out);
}

static int line_is_per_entry(const char *line) {
    for (size_t i = 0; line[i]; i++) {
        if (line[i] == '%' && line[i + 1]) {
            char c = line[i + 1];
            if (c == 'i' || c == 'd' || c == 'e' || c == 's' || c == '(') return 1;
            if (c == '%' || c == 'f') i++;
        }
    }
    return 0;
}

static int render_sd(const char *sd_path, const char *out_path, const fc_cat_t *cat,
                     const char *base_name, const char *cd_file) {
    char *tmpl = read_text_file(sd_path, NULL);
    if (!tmpl) return -1;
    FILE *out = fopen(out_path, "wb");
    if (!out) { free(tmpl); return -1; }
    int stringtype_c = 1;
    char *p = tmpl;
    while (*p) {
        char *line = p;
        char *nl = strchr(p, '\n');
        if (nl) { *nl = '\0'; p = nl + 1; } else { p += strlen(p); }
        trim_line_end(line);
        if (line[0] == '#' && line[1] == '#') {
            if (ci_starts(line, "##stringtype")) {
                if (strstr(line, "C") || strstr(line, "c")) stringtype_c = 1;
                else stringtype_c = 0;
            }
            continue;
        }
        if (line_is_per_entry(line)) {
            for (size_t k = 0; k < cat->count; k++) {
                emit_sd_line(out, line, cat, base_name, cd_file, k, (k + 1U == cat->count), stringtype_c);
            }
        } else {
            emit_sd_line(out, line, cat, base_name, cd_file, 0, 1, stringtype_c);
        }
    }
    fclose(out);
    free(tmpl);
    return 0;
}

static void extract_base(const char *path, char *out, size_t cap) {
    const char *bn = path;
    for (const char *s = path; *s; s++) {
        if (*s == '/' || *s == '\\' || *s == ':') bn = s + 1;
    }
    strncpy(out, bn, cap - 1U);
    out[cap - 1U] = '\0';
    char *dot = strrchr(out, '.');
    if (dot) *dot = '\0';
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "%s\nUsage: FlexCat <file.cd> [file.ct] [CATALOG=out.catalog] "
                        "[NEWCTFILE=out.ct] [CODE=out.c,tmpl.sd] [HEADER=out.h,tmpl.sd] "
                        "[out.h=C_h.sd] [out.c=C_c.sd]\n", FC_VER_STR);
        return 1;
    }
    const char *cd_path = NULL;
    const char *ct_path = NULL;
    const char *cat_out = NULL;
    const char *newct_out = NULL;
    const char *code_out = NULL, *code_sd = NULL;
    const char *hdr_out = NULL, *hdr_sd = NULL;
    const char *gen_sd = NULL;
    char code_buf[512], hdr_buf[512];
    int verbose = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (ci_eq(a, "VERBOSE") || strcmp(a, "-v") == 0) {
            verbose = 1;
        } else if (ci_starts(a, "CATALOG=")) {
            cat_out = a + 8;
        } else if (ci_starts(a, "NEWCTFILE=")) {
            newct_out = a + 10;
        } else if (ci_starts(a, "SD=")) {
            gen_sd = a + 3;
        } else if (ci_starts(a, "CFILE=")) {
            code_out = a + 6;
        } else if (ci_starts(a, "HFILE=")) {
            hdr_out = a + 6;
        } else if (ci_starts(a, "CODE=")) {
            strncpy(code_buf, a + 5, sizeof(code_buf) - 1U);
            code_buf[sizeof(code_buf) - 1U] = '\0';
            char *cm = strchr(code_buf, ',');
            if (cm) { *cm = '\0'; code_sd = cm + 1; }
            code_out = code_buf;
        } else if (ci_starts(a, "HEADER=")) {
            strncpy(hdr_buf, a + 7, sizeof(hdr_buf) - 1U);
            hdr_buf[sizeof(hdr_buf) - 1U] = '\0';
            char *cm = strchr(hdr_buf, ',');
            if (cm) { *cm = '\0'; hdr_sd = cm + 1; }
            hdr_out = hdr_buf;
        } else if (strchr(a, '=')) {
            /* Standard Amiga FlexCat syntax: output.h=C_h.sd */
            static char pairs[4][512];
            static int pidx = 0;
            if (pidx < 4) {
                strncpy(pairs[pidx], a, sizeof(pairs[pidx]) - 1U);
                pairs[pidx][sizeof(pairs[pidx]) - 1U] = '\0';
                char *eq = strchr(pairs[pidx], '=');
                *eq = '\0';
                if (strstr(pairs[pidx], ".h") || strstr(pairs[pidx], ".H")) {
                    hdr_out = pairs[pidx]; hdr_sd = eq + 1;
                } else {
                    code_out = pairs[pidx]; code_sd = eq + 1;
                }
                pidx++;
            }
        } else if (!cd_path) {
            cd_path = a;
        } else if (!ct_path) {
            ct_path = a;
        }
    }
    if (!cd_path) {
        fprintf(stderr, "FlexCat: missing .cd file\n");
        return 1;
    }

    fc_cat_t cat;
    memset(&cat, 0, sizeof(cat));
    if (parse_cd_file(cd_path, &cat) != 0) {
        fprintf(stderr, "FlexCat: cannot read .cd file '%s'\n", cd_path);
        return 1;
    }
    if (ct_path && parse_ct_file(ct_path, &cat) != 0) {
        fprintf(stderr, "FlexCat: cannot read .ct file '%s'\n", ct_path);
        return 1;
    }

    char base[96];
    extract_base(cd_path, base, sizeof(base));
    if (verbose) {
        printf("%s: %s (%lu strings, lang=%s, ver=%d)\n",
               FC_VER_STR, cd_path, (unsigned long)cat.count, cat.language, cat.version);
    }

    int rc = 0;
    if (cat_out && write_iff_catalog(cat_out, &cat, base) != 0) {
        fprintf(stderr, "FlexCat: failed writing catalog '%s'\n", cat_out);
        rc = 1;
    }
    if (newct_out && write_new_ct(newct_out, &cat) != 0) {
        fprintf(stderr, "FlexCat: failed writing new .ct '%s'\n", newct_out);
        rc = 1;
    }
    if (hdr_out && (hdr_sd || gen_sd)) {
        if (render_sd(hdr_sd ? hdr_sd : gen_sd, hdr_out, &cat, base, cd_path) != 0) {
            fprintf(stderr, "FlexCat: failed rendering header '%s'\n", hdr_out);
            rc = 1;
        }
    }
    if (code_out && (code_sd || gen_sd)) {
        if (render_sd(code_sd ? code_sd : gen_sd, code_out, &cat, base, cd_path) != 0) {
            fprintf(stderr, "FlexCat: failed rendering source '%s'\n", code_out);
            rc = 1;
        }
    }
    for (size_t i = 0; i < cat.count; i++) {
        free(cat.items[i].def_str);
        free(cat.items[i].trans_str);
    }
    free(cat.items);
    return rc;
}
