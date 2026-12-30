#include "abasic.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ab_has_extension(const char *path)
{
    const char *base;
    const char *slash1, *slash2, *colon;
    if (!path) return 0;
    slash1 = strrchr(path, '/');
    slash2 = strrchr(path, '\\');
    colon = strrchr(path, ':');
    base = path;
    if (slash1 && slash1 + 1 > base) base = slash1 + 1;
    if (slash2 && slash2 + 1 > base) base = slash2 + 1;
    if (colon && colon + 1 > base) base = colon + 1;
    return strchr(base, '.') != NULL;
}

static int is_abs_path(const char *p)
{
    if (!p || !*p) return 0;
    if (p[0] == '/' || p[0] == '\\') return 1;
    if (strchr(p, ':') != NULL) return 1; /* AmigaDOS volume/assign/drive */
    return 0;
}

void ab_prog_resolve_path(const AbState *st, const char *input, char *out,
                          size_t cap, int auto_bas_ext)
{
    char joined[512];
    if (!input || !out || cap == 0) return;

    if (is_abs_path(input) || !st || st->current_dir[0] == '\0') {
        snprintf(joined, sizeof(joined), "%s", input);
    } else {
        size_t dlen = strlen(st->current_dir);
        char last = st->current_dir[dlen - 1];
        if (last == ':' || last == '/' || last == '\\') {
            snprintf(joined, sizeof(joined), "%.255s%.255s", st->current_dir, input);
        } else {
            snprintf(joined, sizeof(joined), "%.254s/%.255s", st->current_dir, input);
        }
    }

    if (auto_bas_ext && !ab_has_extension(joined)) {
        if (ab_sys_file_exists(joined)) {
            snprintf(out, cap, "%s", joined);
        } else {
            snprintf(out, cap, "%s.bas", joined);
        }
    } else {
        snprintf(out, cap, "%s", joined);
    }
}

void ab_prog_clear(AbState *st)
{
    size_t i;
    for (i = 0; i < st->line_count; ++i) {
        free(st->lines[i].text);
    }
    free(st->lines);
    st->lines = NULL;
    st->line_count = 0;
    st->line_cap = 0;
    st->current_file[0] = '\0';
    st->dirty = 0;
    st->resume_line_idx = -1;
    st->data_started = 0;
    st->data_line_idx = 0;
    st->data_off = 0;
    st->paused = 0;
}

int ab_prog_find_line(const AbState *st, uint32_t lineno)
{
    size_t lo = 0, hi = st->line_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (st->lines[mid].lineno == lineno) return (int)mid;
        if (st->lines[mid].lineno < lineno) lo = mid + 1;
        else hi = mid;
    }
    return -1;
}

static size_t find_insert_pos(const AbState *st, uint32_t lineno)
{
    size_t lo = 0, hi = st->line_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (st->lines[mid].lineno < lineno) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

int ab_prog_delete_line(AbState *st, uint32_t lineno)
{
    int idx = ab_prog_find_line(st, lineno);
    if (idx < 0) return 0;
    free(st->lines[idx].text);
    if ((size_t)idx + 1 < st->line_count) {
        memmove(&st->lines[idx], &st->lines[idx + 1],
                (st->line_count - (size_t)idx - 1) * sizeof(AbLine));
    }
    st->line_count--;
    st->dirty = 1;
    return 1;
}

int ab_prog_delete_range(AbState *st, uint32_t start, uint32_t end)
{
    size_t i = 0, w = 0;
    int removed = 0;
    for (i = 0; i < st->line_count; ++i) {
        if (st->lines[i].lineno >= start && st->lines[i].lineno <= end) {
            free(st->lines[i].text);
            removed++;
        } else {
            st->lines[w++] = st->lines[i];
        }
    }
    st->line_count = w;
    if (removed) st->dirty = 1;
    return removed;
}

int ab_prog_set_line(AbState *st, uint32_t lineno, const char *text)
{
    const char *trimmed;
    int idx;
    size_t pos;
    if (lineno == 0 || lineno > 65535UL) {
        ab_raise_error(st, ERR_BAD_LINE_NUM);
        return -1;
    }
    if (!text) text = "";
    trimmed = ab_skip_ws(text);
    /* Empty line deletes existing line */
    if (*trimmed == '\0') {
        ab_prog_delete_line(st, lineno);
        return 0;
    }
    if (strlen(trimmed) > ABASIC_MAX_LINE_LEN) {
        ab_raise_error(st, ERR_LINE_TOO_LONG);
        return -1;
    }
    idx = ab_prog_find_line(st, lineno);
    if (idx >= 0) {
        char *copy = ab_strdup(trimmed);
        if (!copy) {
            ab_raise_error(st, ERR_OUT_OF_MEMORY);
            return -1;
        }
        free(st->lines[idx].text);
        st->lines[idx].text = copy;
        st->dirty = 1;
        return 0;
    }

    if (st->line_count == st->line_cap) {
        size_t new_cap = st->line_cap ? st->line_cap * 2 : 64;
        AbLine *nl = (AbLine *)realloc(st->lines, new_cap * sizeof(AbLine));
        if (!nl) {
            ab_raise_error(st, ERR_OUT_OF_MEMORY);
            return -1;
        }
        st->lines = nl;
        st->line_cap = new_cap;
    }
    pos = find_insert_pos(st, lineno);
    if (pos < st->line_count) {
        memmove(&st->lines[pos + 1], &st->lines[pos],
                (st->line_count - pos) * sizeof(AbLine));
    }
    st->lines[pos].lineno = lineno;
    st->lines[pos].text = ab_strdup(trimmed);
    st->lines[pos].breakpoint = 0;
    st->lines[pos].trace_flag = 0;
    if (!st->lines[pos].text) {
        ab_raise_error(st, ERR_OUT_OF_MEMORY);
        return -1;
    }
    st->line_count++;
    st->dirty = 1;
    return 0;
}

int ab_prog_load(AbState *st, const char *filename, int merge, int auto_ext)
{
    char resolved[512];
    FILE *fp;
    char linebuf[ABASIC_MAX_LINE_LEN + 64];
    uint32_t auto_ln = 10;
    if (!filename || !*filename) {
        ab_raise_error(st, ERR_BAD_FILE_NAME);
        return -1;
    }
    ab_prog_resolve_path(st, filename, resolved, sizeof(resolved), auto_ext);
    fp = fopen(resolved, "r");
    if (!fp && auto_ext && !ab_has_extension(filename)) {
        /* Try literal name too */
        ab_prog_resolve_path(st, filename, resolved, sizeof(resolved), 0);
        fp = fopen(resolved, "r");
    }
    if (!fp) {
        ab_raise_error(st, ERR_FILE_NOT_FOUND);
        return -1;
    }
    if (!merge) {
        ab_files_close_all(st);
        ab_prog_clear(st);
        ab_vars_clear(st, 0);
        ab_fns_clear(st);
    }
    while (fgets(linebuf, sizeof(linebuf), fp)) {
        size_t len = strlen(linebuf);
        const char *p, *after;
        uint32_t lno = 0;
        while (len > 0 && (linebuf[len - 1] == '\n' || linebuf[len - 1] == '\r')) {
            linebuf[--len] = '\0';
        }
        p = ab_skip_ws(linebuf);
        if (*p == '\0') continue;
        if (ab_parse_line_number(p, &lno, &after)) {
            if (*after == ' ' || *after == '\t') after++;
            if (ab_prog_set_line(st, lno, after) < 0) {
                fclose(fp);
                return -1;
            }
            if (lno >= auto_ln) auto_ln = lno + 10;
        } else {
            /* Unnumbered lines accepted gracefully with automatic line numbers */
            if (auto_ln > 65535UL) {
                fclose(fp);
                ab_raise_error(st, ERR_PROG_TOO_LARGE);
                return -1;
            }
            if (ab_prog_set_line(st, auto_ln, p) < 0) {
                fclose(fp);
                return -1;
            }
            auto_ln += 10;
        }
    }
    fclose(fp);
    if (!merge) {
        snprintf(st->current_file, sizeof(st->current_file), "%s", resolved);
        st->dirty = 0;
    }
    return 0;
}

int ab_prog_save(AbState *st, const char *filename, int allow_overwrite,
                 int auto_ext)
{
    char resolved[512];
    FILE *fp;
    size_t i;
    const char *name = filename && *filename ? filename : st->current_file;
    if (!name || !*name) {
        ab_raise_error(st, ERR_BAD_FILE_NAME);
        return -1;
    }
    if (auto_ext && !ab_has_extension(name)) {
        char with_ext[512];
        snprintf(with_ext, sizeof(with_ext), "%.507s.bas", name);
        ab_prog_resolve_path(st, with_ext, resolved, sizeof(resolved), 0);
    } else {
        ab_prog_resolve_path(st, name, resolved, sizeof(resolved), 0);
    }
    if (!allow_overwrite && ab_sys_file_exists(resolved)) {
        ab_raise_error(st, ERR_FILE_EXISTS);
        return -1;
    }
    fp = fopen(resolved, "w");
    if (!fp) {
        ab_raise_error(st, ERR_DISK_IO);
        return -1;
    }
    for (i = 0; i < st->line_count; ++i) {
        fprintf(fp, "%lu %s\n", (unsigned long)st->lines[i].lineno,
                st->lines[i].text ? st->lines[i].text : "");
    }
    fclose(fp);
    snprintf(st->current_file, sizeof(st->current_file), "%s", resolved);
    st->dirty = 0;
    return 0;
}

int ab_prog_list(AbState *st, uint32_t start, uint32_t end, int file_num)
{
    size_t i;
    char buf[ABASIC_MAX_LINE_LEN + 32];
    for (i = 0; i < st->line_count; ++i) {
        uint32_t ln = st->lines[i].lineno;
        if (ln < start || ln > end) continue;
        snprintf(buf, sizeof(buf), "%lu %s\n", (unsigned long)ln,
                 st->lines[i].text ? st->lines[i].text : "");
        if (file_num > 0) {
            ab_file_write_str(st, file_num, buf, strlen(buf));
        } else {
            ab_print_text(st, buf);
        }
    }
    return 0;
}

/* Helper to map old line number to new line number during RENUMBER */
typedef struct RenumMap {
    uint32_t old_ln;
    uint32_t new_ln;
} RenumMap;

static uint32_t lookup_renum(const RenumMap *map, size_t n, uint32_t old_ln)
{
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (map[mid].old_ln == old_ln) return map[mid].new_ln;
        if (map[mid].old_ln < old_ln) lo = mid + 1;
        else hi = mid;
    }
    return old_ln;
}

static char *rewrite_line_refs(const char *text, const RenumMap *map, size_t n)
{
    char out[ABASIC_MAX_LINE_LEN * 2];
    size_t op = 0;
    const char *p = text;
    int in_quote = 0;
    int expect_ln = 0;      /* next integer is a line ref */
    int expect_list = 0;    /* ON expr GOTO/GOSUB comma-separated list */

    while (*p && op + 16 < sizeof(out)) {
        if (in_quote) {
            if (*p == '"') in_quote = 0;
            out[op++] = *p++;
            continue;
        }
        if (*p == '"') {
            in_quote = 1;
            out[op++] = *p++;
            continue;
        }
        if (*p == '\'') {
            while (*p && op + 1 < sizeof(out)) out[op++] = *p++;
            break;
        }
        if (expect_ln || expect_list) {
            if (*p == ' ' || *p == '\t') {
                out[op++] = *p++;
                continue;
            }
            if (isdigit((unsigned char)*p)) {
                uint32_t old_ln = 0, new_ln;
                const char *q = p;
                char nbuf[16];
                while (isdigit((unsigned char)*q)) {
                    old_ln = old_ln * 10UL + (uint32_t)(*q - '0');
                    q++;
                }
                new_ln = lookup_renum(map, n, old_ln);
                snprintf(nbuf, sizeof(nbuf), "%lu", (unsigned long)new_ln);
                memcpy(out + op, nbuf, strlen(nbuf));
                op += strlen(nbuf);
                p = q;
                expect_ln = 0;
                continue;
            }
            if (expect_list && *p == ',') {
                out[op++] = *p++;
                continue;
            }
            expect_ln = 0;
            expect_list = 0;
        }
        if (isalpha((unsigned char)*p)) {
            const char *q = p;
            char kw[32];
            size_t kl = 0;
            while (isalnum((unsigned char)*q) || *q == '_') {
                if (kl + 1 < sizeof(kw)) kw[kl++] = (char)toupper((unsigned char)*q);
                q++;
            }
            kw[kl] = '\0';
            if (strcmp(kw, "REM") == 0) {
                while (*p && op + 1 < sizeof(out)) out[op++] = *p++;
                break;
            }
            memcpy(out + op, p, (size_t)(q - p));
            op += (size_t)(q - p);
            p = q;
            if (strcmp(kw, "GOTO") == 0 || strcmp(kw, "GOSUB") == 0) {
                expect_list = 1;
            } else if (strcmp(kw, "THEN") == 0 || strcmp(kw, "ELSE") == 0 ||
                       strcmp(kw, "RESTORE") == 0 || strcmp(kw, "RESUME") == 0 ||
                       strcmp(kw, "RUN") == 0) {
                expect_ln = 1;
            }
            continue;
        }
        out[op++] = *p++;
    }
    out[op] = '\0';
    return ab_strdup(out);
}

int ab_prog_renumber(AbState *st, uint32_t new_start, uint32_t old_start,
                     uint32_t step)
{
    size_t i;
    RenumMap *map;
    uint32_t cur;
    if (step == 0 || new_start == 0) {
        ab_raise_error(st, ERR_ILLEGAL_FUNC);
        return -1;
    }
    if (st->line_count == 0) return 0;
    map = (RenumMap *)malloc(st->line_count * sizeof(RenumMap));
    if (!map) {
        ab_raise_error(st, ERR_OUT_OF_MEMORY);
        return -1;
    }
    cur = new_start;
    for (i = 0; i < st->line_count; ++i) {
        map[i].old_ln = st->lines[i].lineno;
        if (st->lines[i].lineno < old_start) {
            map[i].new_ln = st->lines[i].lineno;
            if (map[i].new_ln >= cur) cur = map[i].new_ln + step;
        } else {
            if (cur > 65535UL) {
                free(map);
                ab_raise_error(st, ERR_BAD_LINE_NUM);
                return -1;
            }
            map[i].new_ln = cur;
            cur += step;
        }
    }
    for (i = 0; i < st->line_count; ++i) {
        char *rewritten = rewrite_line_refs(st->lines[i].text, map, st->line_count);
        if (rewritten) {
            free(st->lines[i].text);
            st->lines[i].text = rewritten;
        }
        st->lines[i].lineno = map[i].new_ln;
    }
    free(map);
    st->dirty = 1;
    return 0;
}
