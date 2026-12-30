#include "amigabasic.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ab_has_extension(const char *path)
{
    const char *base = path;
    const char *s1, *s2, *co;
    if (!path) return 0;
    s1 = strrchr(path, '/');
    s2 = strrchr(path, '\\');
    co = strrchr(path, ':');
    if (s1 && s1 + 1 > base) base = s1 + 1;
    if (s2 && s2 + 1 > base) base = s2 + 1;
    if (co && co + 1 > base) base = co + 1;
    return strchr(base, '.') != NULL;
}

static int is_abs_path(const char *p)
{
    if (!p || !*p) return 0;
    return (p[0] == '/' || p[0] == '\\' || strchr(p, ':') != NULL);
}

void ab_resolve_path(const AbState *st, const char *in, char *out, size_t cap, int auto_bas)
{
    char joined[512];
    if (!in || !out || cap == 0) return;
    if (is_abs_path(in) || !st || st->current_dir[0] == '\0') {
        snprintf(joined, sizeof(joined), "%.511s", in);
    } else {
        size_t dl = strlen(st->current_dir);
        char last = st->current_dir[dl - 1];
        if (last == ':' || last == '/' || last == '\\')
            snprintf(joined, sizeof(joined), "%.255s%.255s", st->current_dir, in);
        else
            snprintf(joined, sizeof(joined), "%.254s/%.255s", st->current_dir, in);
    }
    if (auto_bas && !ab_has_extension(joined)) {
        if (ab_sys_file_exists(joined)) snprintf(out, cap, "%.511s", joined);
        else snprintf(out, cap, "%.507s.bas", joined);
    } else {
        snprintf(out, cap, "%.511s", joined);
    }
}

void ab_subs_clear(AbState *st)
{
    AbSubDef *s = st->subs;
    while (s) {
        AbSubDef *nx = s->next;
        int i;
        free(s->name);
        for (i = 0; i < s->num_params; ++i) free(s->params[i]);
        free(s);
        s = nx;
    }
    st->subs = NULL;
}

AbSubDef *ab_sub_find(const AbState *st, const char *name)
{
    AbSubDef *s = st->subs;
    while (s) {
        if (ab_str_icmp(s->name, name) == 0) return s;
        s = s->next;
    }
    return NULL;
}

static void parse_line_prefix(AbSrcLine *ln)
{
    const char *p = ab_skip_ws(ln->text);
    ln->lineno = 0;
    free(ln->label);
    ln->label = NULL;
    ln->body_off = (size_t)(p - ln->text);

    if (isdigit((unsigned char)*p)) {
        uint32_t v = 0;
        const char *q = p;
        while (isdigit((unsigned char)*q)) { v = v * 10U + (uint32_t)(*q - '0'); q++; }
        if (*q == ' ' || *q == '\t' || *q == '\0' || *q == ':') {
            ln->lineno = v;
            ln->body_off = (size_t)(ab_skip_ws(q) - ln->text);
            return;
        }
    }
    if (isalpha((unsigned char)*p)) {
        const char *q = p;
        while (isalnum((unsigned char)*q) || *q == '_') q++;
        if (*q == ':' && q > p) {
            /* Distinguish labels from keywords like ELSE: or RETURN: */
            char cand[64];
            size_t cl = (size_t)(q - p);
            if (cl < sizeof(cand)) {
                size_t k;
                for (k = 0; k < cl; ++k) cand[k] = (char)toupper((unsigned char)p[k]);
                cand[cl] = '\0';
                if (strcmp(cand, "ELSE") != 0 && strcmp(cand, "END") != 0 &&
                    strcmp(cand, "RETURN") != 0 && strcmp(cand, "CLS") != 0 &&
                    strcmp(cand, "BEEP") != 0 && strcmp(cand, "STOP") != 0 &&
                    strcmp(cand, "WEND") != 0 && strcmp(cand, "LOOP") != 0 &&
                    strcmp(cand, "DO") != 0 && strcmp(cand, "NEXT") != 0 &&
                    strcmp(cand, "RESUME") != 0 && strcmp(cand, "EXIT") != 0 &&
                    strcmp(cand, "PRINT") != 0 && strcmp(cand, "AREAFILL") != 0 &&
                    strcmp(cand, "TRON") != 0 && strcmp(cand, "TROFF") != 0) {
                    ln->label = ab_strdup(cand);
                    ln->body_off = (size_t)(ab_skip_ws(q + 1) - ln->text);
                }
            }
        }
    }
}

void ab_prog_clear(AbState *st)
{
    size_t i;
    for (i = 0; i < st->line_count; ++i) {
        free(st->lines[i].text);
        free(st->lines[i].label);
    }
    free(st->lines);
    st->lines = NULL;
    st->line_count = 0;
    st->line_cap = 0;
    st->current_file[0] = '\0';
    st->dirty = 0;
    ab_subs_clear(st);
}

static int ensure_cap(AbState *st)
{
    if (st->line_count == st->line_cap) {
        size_t nc = st->line_cap ? st->line_cap * 2 : 64;
        AbSrcLine *nl = (AbSrcLine *)realloc(st->lines, nc * sizeof(AbSrcLine));
        if (!nl) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
        st->lines = nl;
        st->line_cap = nc;
    }
    return 0;
}

int ab_prog_append_line(AbState *st, const char *text)
{
    return ab_prog_insert_line(st, st->line_count, text);
}

int ab_prog_insert_line(AbState *st, size_t idx, const char *text)
{
    if (ensure_cap(st) < 0) return -1;
    if (idx > st->line_count) idx = st->line_count;
    if (idx < st->line_count) {
        memmove(&st->lines[idx + 1], &st->lines[idx], (st->line_count - idx) * sizeof(AbSrcLine));
    }
    memset(&st->lines[idx], 0, sizeof(AbSrcLine));
    st->lines[idx].text = ab_strdup(text ? text : "");
    parse_line_prefix(&st->lines[idx]);
    st->line_count++;
    st->dirty = 1;
    return 0;
}

int ab_prog_set_line_at(AbState *st, size_t idx, const char *text)
{
    if (idx >= st->line_count) return ab_prog_append_line(st, text);
    free(st->lines[idx].text);
    st->lines[idx].text = ab_strdup(text ? text : "");
    parse_line_prefix(&st->lines[idx]);
    st->dirty = 1;
    return 0;
}

int ab_prog_delete_line_at(AbState *st, size_t idx)
{
    if (idx >= st->line_count) return 0;
    free(st->lines[idx].text);
    free(st->lines[idx].label);
    if (idx + 1 < st->line_count) {
        memmove(&st->lines[idx], &st->lines[idx + 1], (st->line_count - idx - 1) * sizeof(AbSrcLine));
    }
    st->line_count--;
    st->dirty = 1;
    return 1;
}

int ab_prog_set_numbered_line(AbState *st, uint32_t lineno, const char *text)
{
    size_t i;
    char full[AB_MAX_LINE_LEN + 32];
    const char *t = ab_skip_ws(text);
    for (i = 0; i < st->line_count; ++i) {
        if (st->lines[i].lineno == lineno) {
            if (*t == '\0') return ab_prog_delete_line_at(st, i);
            snprintf(full, sizeof(full), "%lu %s", (unsigned long)lineno, t);
            return ab_prog_set_line_at(st, i, full);
        }
        if (st->lines[i].lineno > lineno) {
            if (*t == '\0') return 0;
            snprintf(full, sizeof(full), "%lu %s", (unsigned long)lineno, t);
            return ab_prog_insert_line(st, i, full);
        }
    }
    if (*t == '\0') return 0;
    snprintf(full, sizeof(full), "%lu %s", (unsigned long)lineno, t);
    return ab_prog_append_line(st, full);
}

static int load_recursive(AbState *st, const char *path, int depth)
{
    FILE *fp;
    char buf[AB_MAX_LINE_LEN + 64];
    if (depth > 8) { ab_raise_error(st, AB_ERR_OUT_OF_MEMORY); return -1; }
    fp = fopen(path, "r");
    if (!fp) return -1;
    while (fgets(buf, sizeof(buf), fp)) {
        size_t len = strlen(buf);
        const char *p;
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
        /* Check HiSoft $INCLUDE: "file" / REM $INCLUDE: "file" */
        p = ab_skip_ws(buf);
        if (ab_is_kw(p, "REM", &p)) p = ab_skip_ws(p);
        else if (*p == '\'') p = ab_skip_ws(p + 1);
        if (ab_str_nicmp(p, "$INCLUDE", 8) == 0) {
            const char *q = ab_skip_ws(p + 8);
            char *inc = NULL;
            uint16_t il = 0;
            if (*q == ':') q = ab_skip_ws(q + 1);
            if (ab_parse_string_lit(q, &inc, &il, &q) && inc) {
                char inc_path[512];
                ab_resolve_path(st, inc, inc_path, sizeof(inc_path), 1);
                load_recursive(st, inc_path, depth + 1);
                free(inc);
                continue;
            }
        }
        if (ab_prog_append_line(st, buf) < 0) { fclose(fp); return -1; }
    }
    fclose(fp);
    return 0;
}

int ab_prog_load(AbState *st, const char *path, int merge)
{
    char res[512];
    if (!path || !*path) { ab_raise_error(st, AB_ERR_BAD_FILE_NAME); return -1; }
    ab_resolve_path(st, path, res, sizeof(res), 1);
    if (!ab_sys_file_exists(res) && !ab_has_extension(path)) {
        ab_resolve_path(st, path, res, sizeof(res), 0);
    }
    if (!ab_sys_file_exists(res)) { ab_raise_error(st, AB_ERR_FILE_NOT_FOUND); return -1; }
    if (!merge) {
        ab_files_close_all(st);
        ab_prog_clear(st);
        ab_vars_clear_all(st, 0);
        ab_fns_clear(st);
    }
    if (load_recursive(st, res, 0) < 0) {
        if (!st->err_trapped) ab_raise_error(st, AB_ERR_FILE_NOT_FOUND);
        return -1;
    }
    if (!merge) {
        snprintf(st->current_file, sizeof(st->current_file), "%.511s", res);
        st->dirty = 0;
    }
    ab_prog_scan_structure(st);
    return 0;
}

int ab_prog_save(AbState *st, const char *path)
{
    char res[512];
    FILE *fp;
    size_t i;
    const char *name = (path && *path) ? path : st->current_file;
    if (!name || !*name) { ab_raise_error(st, AB_ERR_BAD_FILE_NAME); return -1; }
    ab_resolve_path(st, name, res, sizeof(res), 1);
    fp = fopen(res, "w");
    if (!fp) { ab_raise_error(st, AB_ERR_DISK_IO); return -1; }
    for (i = 0; i < st->line_count; ++i) {
        fprintf(fp, "%s\n", st->lines[i].text ? st->lines[i].text : "");
    }
    fclose(fp);
    snprintf(st->current_file, sizeof(st->current_file), "%.511s", res);
    st->dirty = 0;
    return 0;
}

int ab_prog_list(AbState *st, const char *start_lbl, const char *end_lbl)
{
    size_t i;
    int show = (start_lbl == NULL || *start_lbl == '\0');
    for (i = 0; i < st->line_count; ++i) {
        char buf[AB_MAX_LINE_LEN + 16];
        if (!show) {
            if ((st->lines[i].label && ab_str_icmp(st->lines[i].label, start_lbl) == 0) ||
                (st->lines[i].lineno > 0 && st->lines[i].lineno == (uint32_t)strtoul(start_lbl, NULL, 10))) {
                show = 1;
            }
        }
        if (show) {
            snprintf(buf, sizeof(buf), "%s\n", st->lines[i].text ? st->lines[i].text : "");
            ab_print_text(st, buf);
            if (end_lbl && *end_lbl) {
                if ((st->lines[i].label && ab_str_icmp(st->lines[i].label, end_lbl) == 0) ||
                    (st->lines[i].lineno > 0 && st->lines[i].lineno == (uint32_t)strtoul(end_lbl, NULL, 10))) {
                    break;
                }
            }
        }
    }
    return 0;
}

/* Scans all lines to index SUB/FUNCTION bodies and ensure labels/linenos are parsed */
void ab_prog_scan_structure(AbState *st)
{
    size_t i;
    AbSubDef *cur = NULL;
    ab_subs_clear(st);

    for (i = 0; i < st->line_count; ++i) {
        const char *p = st->lines[i].text + st->lines[i].body_off;
        const char *after = NULL;
        p = ab_skip_ws(p);
        if (ab_is_kw(p, "SUB", &after) || ab_is_kw(p, "FUNCTION", &after)) {
            int is_func = ab_peek_kw(p, "FUNCTION");
            char sname[64];
            AbType stype = AB_TYPE_NONE;
            AbSubDef *def;
            if (!ab_parse_ident(after, sname, sizeof(sname), &stype, &after)) continue;
            def = (AbSubDef *)calloc(1, sizeof(AbSubDef));
            if (!def) continue;
            def->name = ab_strdup(sname);
            def->is_func = is_func;
            def->ret_type = stype == AB_TYPE_NONE ? ab_default_type_for(st, sname) : stype;
            def->start_line = (int)i;
            def->end_line = (int)i;
            after = ab_skip_ws(after);
            if (*after == '(') {
                after++;
                after = ab_skip_ws(after);
                if (*after != ')') {
                    while (*after && def->num_params < AB_MAX_PARAMS) {
                        char pn[64];
                        AbType pt = AB_TYPE_NONE;
                        if (ab_is_kw(after, "BYVAL", &after) || ab_is_kw(after, "BYREF", &after)) {}
                        if (!ab_parse_ident(after, pn, sizeof(pn), &pt, &after)) break;
                        after = ab_skip_ws(after);
                        if (*after == '(' && *ab_skip_ws(after + 1) == ')') {
                            after = ab_skip_ws(after + 1) + 1;
                        }
                        if (ab_is_kw(after, "AS", &after)) {
                            if (ab_is_kw(after, "INTEGER", &after)) pt = AB_TYPE_INT;
                            else if (ab_is_kw(after, "LONG", &after)) pt = AB_TYPE_LNG;
                            else if (ab_is_kw(after, "SINGLE", &after)) pt = AB_TYPE_SNG;
                            else if (ab_is_kw(after, "DOUBLE", &after)) pt = AB_TYPE_DBL;
                            else if (ab_is_kw(after, "STRING", &after)) pt = AB_TYPE_STR;
                        }
                        def->params[def->num_params] = ab_strdup(pn);
                        def->param_types[def->num_params] = pt == AB_TYPE_NONE ? ab_default_type_for(st, pn) : pt;
                        def->num_params++;
                        after = ab_skip_ws(after);
                        if (*after == ',') { after++; continue; }
                        if (*after == ')') { after++; break; }
                        break;
                    }
                } else {
                    after++;
                }
            }
            if (ab_is_kw(after, "STATIC", &after)) def->is_static = 1;
            def->next = st->subs;
            st->subs = def;
            cur = def;
        } else if (cur && ab_is_kw(p, "END", &after)) {
            if ((cur->is_func && ab_peek_kw(after, "FUNCTION")) ||
                (!cur->is_func && ab_peek_kw(after, "SUB"))) {
                cur->end_line = (int)i;
                cur = NULL;
            }
        }
    }
}

int ab_prog_find_target(const AbState *st, const char *target)
{
    size_t i;
    uint32_t ln = 0;
    int is_num = 1;
    const char *p = target;
    if (!target || !*target) return -1;
    while (*p) { if (!isdigit((unsigned char)*p)) { is_num = 0; break; } p++; }
    if (is_num) ln = (uint32_t)strtoul(target, NULL, 10);

    for (i = 0; i < st->line_count; ++i) {
        if (is_num && st->lines[i].lineno == ln) return (int)i;
        if (st->lines[i].label && ab_str_icmp(st->lines[i].label, target) == 0) return (int)i;
    }
    return -1;
}
