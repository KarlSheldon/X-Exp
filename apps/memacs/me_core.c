/* Clean-room MicroEMACS 3.10 / Amiga MEmacs 4.0 core buffer, window, undo, search & syntax engine */
#define _POSIX_C_SOURCE 200809L
#include "me.h"
#include <ctype.h>
#include <errno.h>
#include <regex.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void me_strlcpy(char *dst, const char *src, size_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

int me_resolve_path(const char *in, char *out, size_t cap) {
    if (!in || !out || cap == 0) return -1;
    while (*in == ' ' || *in == '\t') in++;
    static const struct { const char *pfx; const char *dst; } map[] = {
        { "SYS:",   "/sys/" },
        { "RAM:",   "/ram/" },
        { "T:",     "/tmp/" },
        { "S:",     "/sys/S/" },
        { "C:",     "/sys/C/" },
        { "LIBS:",  "/sys/Libs/" },
        { "DEVS:",  "/sys/Devs/" },
        { "REXX:",  "/sys/REXX/" },
        { "DH0:",   "/sys/" },
        { "ENV:",   "/ram/Env/" },
        { "ENVARC:","/sys/Prefs/Env-Archive/" },
        { NULL, NULL }
    };
    for (int i = 0; map[i].pfx; i++) {
        size_t pl = strlen(map[i].pfx);
        if (strncasecmp(in, map[i].pfx, pl) == 0) {
            const char *rest = in + pl;
            while (*rest == '/') rest++;
            snprintf(out, cap, "%s%s", map[i].dst, rest);
            return 0;
        }
    }
    me_strlcpy(out, in, cap);
    return 0;
}

const char *me_basename(const char *path) {
    if (!path || !path[0]) return "untitled";
    const char *s = strrchr(path, '/');
    const char *c = strrchr(path, ':');
    const char *p = s > c ? s : c;
    return (p && p[1]) ? (p + 1) : path;
}

/* ==================== Line Primitives ==================== */
me_line_t *me_line_new(const char *s, int len) {
    me_line_t *ln = (me_line_t *)calloc(1, sizeof(me_line_t));
    if (!ln) return NULL;
    if (len < 0) len = s ? (int)strlen(s) : 0;
    int cap = (len + 16) & ~15;
    if (cap < 16) cap = 16;
    ln->text = (char *)malloc((size_t)cap);
    if (!ln->text) { free(ln); return NULL; }
    if (s && len > 0) memcpy(ln->text, s, (size_t)len);
    ln->text[len] = '\0';
    ln->len = len;
    ln->cap = cap;
    return ln;
}

void me_line_free(me_line_t *ln) {
    if (!ln) return;
    free(ln->text);
    free(ln);
}

int me_line_ensure(me_line_t *ln, int need) {
    if (!ln) return -1;
    if (need + 1 <= ln->cap) return 0;
    int ncap = ln->cap;
    while (ncap < need + 1) ncap = ncap < 4096 ? ncap * 2 : ncap + 1024;
    char *nt = (char *)realloc(ln->text, (size_t)ncap);
    if (!nt) return -1;
    ln->text = nt;
    ln->cap = ncap;
    return 0;
}

int me_line_insert_bytes(me_line_t *ln, int col, const char *s, int n) {
    if (!ln || !s || n <= 0) return 0;
    if (col < 0) col = 0;
    if (col > ln->len) col = ln->len;
    if (me_line_ensure(ln, ln->len + n) != 0) return -1;
    memmove(ln->text + col + n, ln->text + col, (size_t)(ln->len - col + 1));
    memcpy(ln->text + col, s, (size_t)n);
    ln->len += n;
    return 0;
}

int me_line_delete_bytes(me_line_t *ln, int col, int n) {
    if (!ln || n <= 0) return 0;
    if (col < 0) col = 0;
    if (col >= ln->len) return 0;
    if (col + n > ln->len) n = ln->len - col;
    memmove(ln->text + col, ln->text + col + n, (size_t)(ln->len - (col + n) + 1));
    ln->len -= n;
    return n;
}

me_line_t *me_line_split(me_buf_t *b, me_line_t *ln, int col) {
    if (!b || !ln) return NULL;
    if (col < 0) col = 0;
    if (col > ln->len) col = ln->len;
    me_line_t *nl = me_line_new(ln->text + col, ln->len - col);
    if (!nl) return NULL;
    ln->len = col;
    ln->text[col] = '\0';
    nl->prev = ln;
    nl->next = ln->next;
    if (ln->next) ln->next->prev = nl;
    else b->tail = nl;
    ln->next = nl;
    b->line_count++;
    return nl;
}

int me_line_join_next(me_buf_t *b, me_line_t *ln) {
    if (!b || !ln || !ln->next) return -1;
    me_line_t *nx = ln->next;
    if (nx->len > 0) {
        if (me_line_insert_bytes(ln, ln->len, nx->text, nx->len) != 0) return -1;
    }
    ln->next = nx->next;
    if (nx->next) nx->next->prev = ln;
    else b->tail = ln;
    if (b->mark_line == nx) {
        b->mark_line = ln;
        b->mark_row--;
        b->mark_col = ln->len - nx->len + b->mark_col;
    }
    me_line_free(nx);
    b->line_count--;
    return 0;
}

me_line_t *me_buf_line_at(me_buf_t *b, int row) {
    if (!b || !b->head) return NULL;
    if (row <= 0) return b->head;
    if (row >= b->line_count - 1) return b->tail;
    me_line_t *cur;
    if (row < b->line_count / 2) {
        cur = b->head;
        for (int i = 0; i < row && cur->next; i++) cur = cur->next;
    } else {
        cur = b->tail;
        for (int i = b->line_count - 1; i > row && cur->prev; i--) cur = cur->prev;
    }
    return cur;
}

int me_buf_row_of(me_buf_t *b, me_line_t *target) {
    if (!b || !target) return 0;
    int r = 0;
    for (me_line_t *ln = b->head; ln; ln = ln->next, r++) {
        if (ln == target) return r;
    }
    return 0;
}

void me_buf_clear(me_buf_t *b) {
    if (!b) return;
    me_line_t *ln = b->head;
    while (ln) {
        me_line_t *nx = ln->next;
        me_line_free(ln);
        ln = nx;
    }
    me_line_t *empty = me_line_new("", 0);
    b->head = b->tail = empty;
    b->line_count = empty ? 1 : 0;
    b->dot_line = empty;
    b->dot_row = 0;
    b->dot_col = 0;
    b->mark_line = NULL;
    b->mark_row = 0;
    b->mark_col = 0;
    b->mark_set = 0;
    b->top_row = 0;
    b->left_col = 0;
}

int me_buf_detect_lang(const char *filename) {
    if (!filename || !filename[0]) return ME_LANG_NONE;
    const char *dot = strrchr(filename, '.');
    if (!dot) {
        const char *bn = me_basename(filename);
        if (strcasecmp(bn, "Makefile") == 0 || strcasecmp(bn, "SMakefile") == 0 ||
            strcasecmp(bn, "Startup-Sequence") == 0) return ME_LANG_SHELL;
        return ME_LANG_NONE;
    }
    if (!strcasecmp(dot, ".c") || !strcasecmp(dot, ".h") || !strcasecmp(dot, ".cpp") ||
        !strcasecmp(dot, ".cc") || !strcasecmp(dot, ".hpp") || !strcasecmp(dot, ".cxx") ||
        !strcasecmp(dot, ".js") || !strcasecmp(dot, ".json")) return ME_LANG_C;
    if (!strcasecmp(dot, ".s") || !strcasecmp(dot, ".asm") || !strcasecmp(dot, ".i")) return ME_LANG_ASM;
    if (!strcasecmp(dot, ".pas") || !strcasecmp(dot, ".pp") || !strcasecmp(dot, ".inc")) return ME_LANG_PASCAL;
    if (!strcasecmp(dot, ".rexx") || !strcasecmp(dot, ".rx") || !strcasecmp(dot, ".arexx")) return ME_LANG_AREXX;
    if (!strcasecmp(dot, ".sh") || !strcasecmp(dot, ".mk") || !strcasecmp(dot, ".py") ||
        !strcasecmp(dot, ".bat")) return ME_LANG_SHELL;
    if (!strcasecmp(dot, ".md") || !strcasecmp(dot, ".guide") || !strcasecmp(dot, ".txt")) return ME_LANG_MARKDOWN;
    return ME_LANG_NONE;
}

char *me_buf_flatten(me_buf_t *b, int *out_len) {
    if (!b) return NULL;
    size_t total = 0;
    for (me_line_t *ln = b->head; ln; ln = ln->next) {
        total += (size_t)ln->len + (ln->next ? 1U : 0U);
    }
    char *out = (char *)malloc(total + 1U);
    if (!out) return NULL;
    size_t pos = 0;
    for (me_line_t *ln = b->head; ln; ln = ln->next) {
        if (ln->len > 0) {
            memcpy(out + pos, ln->text, (size_t)ln->len);
            pos += (size_t)ln->len;
        }
        if (ln->next) out[pos++] = '\n';
    }
    out[pos] = '\0';
    if (out_len) *out_len = (int)pos;
    return out;
}

void me_buf_load_from_mem(me_buf_t *b, const char *data, int len) {
    if (!b) return;
    me_line_t *ln = b->head;
    while (ln) {
        me_line_t *nx = ln->next;
        me_line_free(ln);
        ln = nx;
    }
    b->head = b->tail = NULL;
    b->line_count = 0;
    if (!data || len < 0) len = 0;
    int i = 0;
    while (i <= len) {
        int start = i;
        while (i < len && data[i] != '\n') i++;
        int ll = i - start;
        if (ll > 0 && data[start + ll - 1] == '\r') ll--;
        me_line_t *nl = me_line_new(data + start, ll);
        if (!nl) break;
        if (!b->head) { b->head = b->tail = nl; }
        else { nl->prev = b->tail; b->tail->next = nl; b->tail = nl; }
        b->line_count++;
        if (i >= len) break;
        i++; /* skip '\n' */
    }
    if (!b->head) {
        me_line_t *empty = me_line_new("", 0);
        b->head = b->tail = empty;
        b->line_count = empty ? 1 : 0;
    }
    b->dot_line = b->head;
    b->dot_row = 0;
    b->dot_col = 0;
    b->mark_line = NULL;
    b->mark_row = 0;
    b->mark_col = 0;
    b->mark_set = 0;
}

/* ==================== Undo / Redo ==================== */
static void free_undo_stack(me_undo_ent_t *st, int *top, int *cnt) {
    for (int i = 0; i < MEMACS_MAX_UNDO; i++) {
        free(st[i].data);
        st[i].data = NULL;
    }
    *top = 0;
    *cnt = 0;
}

void me_undo_clear(me_buf_t *b) {
    if (!b) return;
    free_undo_stack(b->undo, &b->undo_top, &b->undo_count);
    free_undo_stack(b->redo, &b->redo_top, &b->redo_count);
}

static void push_stack(me_undo_ent_t *st, int *top, int *cnt, me_buf_t *b) {
    int len = 0;
    char *flat = me_buf_flatten(b, &len);
    if (!flat) return;
    if (len > 262144) { free(flat); return; } /* cap per-snapshot size at 256 KiB */
    free(st[*top].data);
    st[*top].data = flat;
    st[*top].len = len;
    st[*top].dot_row = b->dot_row;
    st[*top].dot_col = b->dot_col;
    *top = (*top + 1) % MEMACS_MAX_UNDO;
    if (*cnt < MEMACS_MAX_UNDO) (*cnt)++;
}

void me_undo_save(me_buf_t *b) {
    if (!b) return;
    push_stack(b->undo, &b->undo_top, &b->undo_count, b);
    free_undo_stack(b->redo, &b->redo_top, &b->redo_count);
}

static int apply_stack_pop(me_ed_t *ed, me_buf_t *b,
                           me_undo_ent_t *src, int *src_top, int *src_cnt,
                           me_undo_ent_t *dst, int *dst_top, int *dst_cnt) {
    if (*src_cnt <= 0) return -1;
    push_stack(dst, dst_top, dst_cnt, b);
    *src_top = (*src_top + MEMACS_MAX_UNDO - 1) % MEMACS_MAX_UNDO;
    (*src_cnt)--;
    me_undo_ent_t e = src[*src_top];
    src[*src_top].data = NULL;
    me_buf_load_from_mem(b, e.data, e.len);
    free(e.data);
    b->dot_row = e.dot_row;
    if (b->dot_row >= b->line_count) b->dot_row = b->line_count - 1;
    if (b->dot_row < 0) b->dot_row = 0;
    b->dot_line = me_buf_line_at(b, b->dot_row);
    b->dot_col = e.dot_col;
    if (b->dot_line && b->dot_col > b->dot_line->len) b->dot_col = b->dot_line->len;
    if (b->dot_col < 0) b->dot_col = 0;
    b->modified = 1;
    for (int i = 0; i < ed->nwins; i++) {
        if (ed->wins[i].buf == b) me_win_sync_from_buf(&ed->wins[i]);
    }
    return 0;
}

int me_buf_undo(me_ed_t *ed) {
    me_buf_t *b = me_cur_buf(ed);
    if (!b) return -1;
    me_win_sync_to_buf(me_cur_win(ed));
    if (apply_stack_pop(ed, b, b->undo, &b->undo_top, &b->undo_count,
                        b->redo, &b->redo_top, &b->redo_count) != 0) {
        me_set_status(ed, "No further undo information");
        return -1;
    }
    me_set_status(ed, "Undo!");
    return 0;
}

int me_buf_redo(me_ed_t *ed) {
    me_buf_t *b = me_cur_buf(ed);
    if (!b) return -1;
    me_win_sync_to_buf(me_cur_win(ed));
    if (apply_stack_pop(ed, b, b->redo, &b->redo_top, &b->redo_count,
                        b->undo, &b->undo_top, &b->undo_count) != 0) {
        me_set_status(ed, "No further redo information");
        return -1;
    }
    me_set_status(ed, "Redo!");
    return 0;
}

/* ==================== Buffer Management ==================== */
me_buf_t *me_buf_find(me_ed_t *ed, const char *name) {
    if (!ed || !name) return NULL;
    for (int i = 0; i < ed->nbufs; i++) {
        if (strcasecmp(ed->bufs[i]->name, name) == 0) return ed->bufs[i];
    }
    return NULL;
}

me_buf_t *me_buf_find_by_file(me_ed_t *ed, const char *path) {
    if (!ed || !path || !path[0]) return NULL;
    char rp[MEMACS_MAX_PATH];
    me_resolve_path(path, rp, sizeof(rp));
    for (int i = 0; i < ed->nbufs; i++) {
        if (ed->bufs[i]->filename[0] && strcmp(ed->bufs[i]->filename, rp) == 0) return ed->bufs[i];
    }
    return NULL;
}

me_buf_t *me_buf_create(me_ed_t *ed, const char *name) {
    me_buf_t *ex = me_buf_find(ed, name);
    if (ex) return ex;
    if (ed->nbufs >= MEMACS_MAX_BUFS) return NULL;
    me_buf_t *b = (me_buf_t *)calloc(1, sizeof(me_buf_t));
    if (!b) return NULL;
    me_strlcpy(b->name, name && name[0] ? name : "untitled", sizeof(b->name));
    b->head = b->tail = me_line_new("", 0);
    b->line_count = b->head ? 1 : 0;
    b->dot_line = b->head;
    b->modes = MD_SYNTAX | MD_LINENUM;
    ed->bufs[ed->nbufs++] = b;
    return b;
}

int me_buf_read_file(me_buf_t *b, const char *path) {
    if (!b || !path || !path[0]) return -1;
    char rp[MEMACS_MAX_PATH];
    me_resolve_path(path, rp, sizeof(rp));
    FILE *f = fopen(rp, "rb");
    if (!f) {
        me_strlcpy(b->filename, rp, sizeof(b->filename));
        b->lang = me_buf_detect_lang(rp);
        if (b->lang == ME_LANG_C) b->modes |= MD_CMODE;
        return -ENOENT;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) sz = 0;
    if (sz > 4 * 1024 * 1024) sz = 4 * 1024 * 1024;
    fseek(f, 0, SEEK_SET);
    char *data = (char *)malloc((size_t)sz + 1U);
    if (!data) { fclose(f); return -ENOMEM; }
    size_t nr = (sz > 0) ? fread(data, 1, (size_t)sz, f) : 0;
    fclose(f);
    data[nr] = '\0';
    me_buf_load_from_mem(b, data, (int)nr);
    free(data);
    me_undo_clear(b);
    me_strlcpy(b->filename, rp, sizeof(b->filename));
    b->modified = 0;
    b->lang = me_buf_detect_lang(rp);
    if (b->lang == ME_LANG_C) b->modes |= MD_CMODE;
    return 0;
}

int me_buf_save_file(me_buf_t *b, const char *path) {
    if (!b) return -1;
    const char *use = (path && path[0]) ? path : b->filename;
    if (!use || !use[0]) return -EINVAL;
    char rp[MEMACS_MAX_PATH];
    me_resolve_path(use, rp, sizeof(rp));
    int len = 0;
    char *flat = me_buf_flatten(b, &len);
    if (!flat) return -ENOMEM;
    FILE *f = fopen(rp, "wb");
    if (!f) { free(flat); return -EIO; }
    size_t nw = (len > 0) ? fwrite(flat, 1, (size_t)len, f) : 0;
    if (fclose(f) != 0 || (int)nw != len) { free(flat); return -EIO; }
    free(flat);
    me_strlcpy(b->filename, rp, sizeof(b->filename));
    b->lang = me_buf_detect_lang(rp);
    b->modified = 0;
    return 0;
}

int me_buf_insert_file(me_buf_t *b, const char *path) {
    if (!b || !path || !path[0]) return -1;
    char rp[MEMACS_MAX_PATH];
    me_resolve_path(path, rp, sizeof(rp));
    FILE *f = fopen(rp, "rb");
    if (!f) return -ENOENT;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) sz = 0;
    if (sz > 1024 * 1024) sz = 1024 * 1024;
    fseek(f, 0, SEEK_SET);
    char *data = (char *)malloc((size_t)sz + 1U);
    if (!data) { fclose(f); return -ENOMEM; }
    size_t nr = (sz > 0) ? fread(data, 1, (size_t)sz, f) : 0;
    fclose(f);
    data[nr] = '\0';
    me_undo_save(b);
    me_insert_text_at_dot(b, data, (int)nr);
    free(data);
    b->modified = 1;
    return 0;
}

int me_buf_kill(me_ed_t *ed, me_buf_t *b) {
    if (!ed || !b || ed->nbufs <= 1) return -1;
    int idx = -1;
    for (int i = 0; i < ed->nbufs; i++) {
        if (ed->bufs[i] == b) { idx = i; break; }
    }
    if (idx < 0) return -1;
    me_buf_t *alt = ed->bufs[(idx == 0) ? 1 : 0];
    for (int i = 0; i < ed->nwins; i++) {
        if (ed->wins[i].buf == b) {
            ed->wins[i].buf = alt;
            me_win_sync_from_buf(&ed->wins[i]);
        }
    }
    me_undo_clear(b);
    me_line_t *ln = b->head;
    while (ln) {
        me_line_t *nx = ln->next;
        me_line_free(ln);
        ln = nx;
    }
    free(b);
    for (int i = idx; i < ed->nbufs - 1; i++) ed->bufs[i] = ed->bufs[i + 1];
    ed->nbufs--;
    return 0;
}

/* ==================== Editor / Window Lifecycle ==================== */
void me_set_status(me_ed_t *ed, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ed->status_msg, sizeof(ed->status_msg), fmt, ap);
    va_end(ap);
}

void me_win_sync_to_buf(me_win_t *w) {
    if (!w || !w->buf) return;
    w->buf->dot_line = w->dot_line;
    w->buf->dot_row = w->dot_row;
    w->buf->dot_col = w->dot_col;
    w->buf->mark_line = w->mark_line;
    w->buf->mark_row = w->mark_row;
    w->buf->mark_col = w->mark_col;
    w->buf->mark_set = w->mark_set;
    w->buf->top_row = w->top_row;
    w->buf->left_col = w->left_col;
}

void me_win_sync_from_buf(me_win_t *w) {
    if (!w || !w->buf) return;
    w->dot_line = w->buf->dot_line ? w->buf->dot_line : w->buf->head;
    w->dot_row = w->buf->dot_row;
    w->dot_col = w->buf->dot_col;
    if (w->dot_row >= w->buf->line_count) {
        w->dot_row = w->buf->line_count - 1;
        w->dot_line = w->buf->tail;
    }
    if (w->dot_line && w->dot_col > w->dot_line->len) w->dot_col = w->dot_line->len;
    w->mark_line = w->buf->mark_line;
    w->mark_row = w->buf->mark_row;
    w->mark_col = w->buf->mark_col;
    w->mark_set = w->buf->mark_set;
    w->top_row = w->buf->top_row;
    w->left_col = w->buf->left_col;
}

me_win_t *me_cur_win(me_ed_t *ed) {
    return &ed->wins[ed->cur_win];
}

me_buf_t *me_cur_buf(me_ed_t *ed) {
    return ed->wins[ed->cur_win].buf;
}

void me_ed_init(me_ed_t *ed) {
    memset(ed, 0, sizeof(*ed));
    ed->fillcol = MEMACS_DEFAULT_FILL;
    ed->tabsize = MEMACS_DEFAULT_TAB;
    ed->last_search_dir = 1;
    ed->show_linenum = 1;
    ed->show_syntax = 1;
    ed->theme = 0;
    ed->running = 1;
    me_strlcpy(ed->picker_dir, "/sys/Samples", sizeof(ed->picker_dir));
    me_buf_t *b = me_buf_create(ed, "*scratch*");
    ed->wins[0].buf = b;
    ed->wins[0].vis_rows = 24;
    ed->wins[0].vis_cols = 80;
    ed->nwins = 1;
    ed->cur_win = 0;
    me_win_sync_from_buf(&ed->wins[0]);
    me_set_status(ed, "%s ready  (C-x C-f Open, C-x C-s Save, M-x Command, C-x C-c Quit)", MEMACS_VERSION);
}

void me_ed_free(me_ed_t *ed) {
    for (int i = 0; i < ed->nbufs; i++) {
        me_buf_t *b = ed->bufs[i];
        me_undo_clear(b);
        me_line_t *ln = b->head;
        while (ln) {
            me_line_t *nx = ln->next;
            me_line_free(ln);
            ln = nx;
        }
        free(b);
    }
    for (int i = 0; i < MEMACS_MAX_KILL; i++) free(ed->kill_ring[i]);
}

int me_win_switch_buf(me_ed_t *ed, me_buf_t *b) {
    if (!ed || !b) return -1;
    me_win_t *w = me_cur_win(ed);
    me_win_sync_to_buf(w);
    w->buf = b;
    me_win_sync_from_buf(w);
    return 0;
}

int me_win_split(me_ed_t *ed) {
    if (ed->nwins >= MEMACS_MAX_WINS) {
        me_set_status(ed, "Too many windows (max %d)", MEMACS_MAX_WINS);
        return -1;
    }
    me_win_t *cur = me_cur_win(ed);
    me_win_sync_to_buf(cur);
    for (int i = ed->nwins; i > ed->cur_win + 1; i--) ed->wins[i] = ed->wins[i - 1];
    ed->wins[ed->cur_win + 1] = *cur;
    ed->nwins++;
    me_set_status(ed, "Window split (%d windows)", ed->nwins);
    return 0;
}

int me_win_only(me_ed_t *ed) {
    if (ed->nwins <= 1) return 0;
    me_win_t keep = *me_cur_win(ed);
    me_win_sync_to_buf(&keep);
    ed->wins[0] = keep;
    ed->nwins = 1;
    ed->cur_win = 0;
    me_set_status(ed, "Only window");
    return 0;
}

int me_win_delete(me_ed_t *ed) {
    if (ed->nwins <= 1) {
        me_set_status(ed, "Cannot delete only window");
        return -1;
    }
    me_win_sync_to_buf(me_cur_win(ed));
    for (int i = ed->cur_win; i < ed->nwins - 1; i++) ed->wins[i] = ed->wins[i + 1];
    ed->nwins--;
    if (ed->cur_win >= ed->nwins) ed->cur_win = ed->nwins - 1;
    me_win_sync_from_buf(me_cur_win(ed));
    me_set_status(ed, "Window closed (%d remaining)", ed->nwins);
    return 0;
}

int me_win_next(me_ed_t *ed) {
    if (ed->nwins <= 1) return 0;
    me_win_sync_to_buf(me_cur_win(ed));
    ed->cur_win = (ed->cur_win + 1) % ed->nwins;
    me_win_sync_from_buf(me_cur_win(ed));
    return 0;
}

int me_win_prev(me_ed_t *ed) {
    if (ed->nwins <= 1) return 0;
    me_win_sync_to_buf(me_cur_win(ed));
    ed->cur_win = (ed->cur_win + ed->nwins - 1) % ed->nwins;
    me_win_sync_from_buf(me_cur_win(ed));
    return 0;
}

void me_win_ensure_visible(me_win_t *w) {
    if (!w || !w->buf) return;
    int vr = w->vis_rows > 0 ? w->vis_rows : 20;
    int vc = w->vis_cols > 0 ? w->vis_cols : 80;
    if (w->dot_row < w->top_row) w->top_row = w->dot_row;
    if (w->dot_row >= w->top_row + vr) w->top_row = w->dot_row - vr + 1;
    if (w->top_row < 0) w->top_row = 0;
    if (w->dot_col < w->left_col) w->left_col = w->dot_col;
    if (w->dot_col >= w->left_col + vc - 1) w->left_col = w->dot_col - vc + 2;
    if (w->left_col < 0) w->left_col = 0;
}

/* ==================== Kill Ring & Region ==================== */
void me_kill_clear_last(me_ed_t *ed) {
    ed->last_was_kill = 0;
}

void me_kill_push(me_ed_t *ed, const char *text, int len, int append) {
    if (!ed || !text || len <= 0) return;
    if (append && ed->last_was_kill && ed->kill_count > 0) {
        int idx = (ed->kill_head + MEMACS_MAX_KILL - 1) % MEMACS_MAX_KILL;
        size_t old_len = ed->kill_ring[idx] ? strlen(ed->kill_ring[idx]) : 0;
        char *nb = (char *)realloc(ed->kill_ring[idx], old_len + (size_t)len + 1U);
        if (nb) {
            memcpy(nb + old_len, text, (size_t)len);
            nb[old_len + (size_t)len] = '\0';
            ed->kill_ring[idx] = nb;
        }
    } else {
        char *nb = (char *)malloc((size_t)len + 1U);
        if (!nb) return;
        memcpy(nb, text, (size_t)len);
        nb[len] = '\0';
        free(ed->kill_ring[ed->kill_head]);
        ed->kill_ring[ed->kill_head] = nb;
        ed->kill_head = (ed->kill_head + 1) % MEMACS_MAX_KILL;
        if (ed->kill_count < MEMACS_MAX_KILL) ed->kill_count++;
    }
    ed->last_was_kill = 1;
}

const char *me_kill_get(me_ed_t *ed, int offset) {
    if (!ed || ed->kill_count <= 0) return NULL;
    offset %= ed->kill_count;
    int idx = (ed->kill_head + MEMACS_MAX_KILL - 1 - offset) % MEMACS_MAX_KILL;
    return ed->kill_ring[idx];
}

int me_region_bounds(me_buf_t *b, int *r1, int *c1, int *r2, int *c2) {
    if (!b || !b->mark_set) return -1;
    int ar = b->dot_row, ac = b->dot_col;
    int br = b->mark_row, bc = b->mark_col;
    if (br < ar || (br == ar && bc < ac)) {
        *r1 = br; *c1 = bc; *r2 = ar; *c2 = ac;
    } else {
        *r1 = ar; *c1 = ac; *r2 = br; *c2 = bc;
    }
    return 0;
}

char *me_region_extract(me_buf_t *b, int *out_len) {
    int r1, c1, r2, c2;
    if (me_region_bounds(b, &r1, &c1, &r2, &c2) != 0) return NULL;
    size_t cap = 64, pos = 0;
    char *out = (char *)malloc(cap);
    if (!out) return NULL;
    me_line_t *ln = me_buf_line_at(b, r1);
    for (int r = r1; r <= r2 && ln; r++, ln = ln->next) {
        int s = (r == r1) ? c1 : 0;
        int e = (r == r2) ? c2 : ln->len;
        if (s < 0) s = 0;
        if (s > ln->len) s = ln->len;
        if (e < s) e = s;
        if (e > ln->len) e = ln->len;
        int chunk = e - s;
        int nl = (r < r2) ? 1 : 0;
        while (pos + (size_t)chunk + (size_t)nl + 1U > cap) {
            cap *= 2;
            char *no = (char *)realloc(out, cap);
            if (!no) { free(out); return NULL; }
            out = no;
        }
        if (chunk > 0) { memcpy(out + pos, ln->text + s, (size_t)chunk); pos += (size_t)chunk; }
        if (nl) out[pos++] = '\n';
    }
    out[pos] = '\0';
    if (out_len) *out_len = (int)pos;
    return out;
}

int me_region_delete(me_buf_t *b, me_ed_t *ed, int push_kill) {
    int r1, c1, r2, c2;
    if (me_region_bounds(b, &r1, &c1, &r2, &c2) != 0) return -1;
    if (push_kill && ed) {
        int len = 0;
        char *txt = me_region_extract(b, &len);
        if (txt) {
            if (len > 0) me_kill_push(ed, txt, len, 0);
            free(txt);
        }
    }
    me_line_t *l1 = me_buf_line_at(b, r1);
    if (!l1) return -1;
    if (c1 > l1->len) c1 = l1->len;
    if (r1 == r2) {
        me_line_delete_bytes(l1, c1, c2 - c1);
    } else {
        me_line_t *l2 = me_buf_line_at(b, r2);
        if (!l2) return -1;
        if (c2 > l2->len) c2 = l2->len;
        /* Keep prefix of l1 + suffix of l2 */
        l1->len = c1;
        l1->text[c1] = '\0';
        if (l2->len - c2 > 0) {
            me_line_insert_bytes(l1, c1, l2->text + c2, l2->len - c2);
        }
        me_line_t *cur = l1->next;
        while (cur && cur != l2->next) {
            me_line_t *nx = cur->next;
            me_line_free(cur);
            b->line_count--;
            if (cur == l2) {
                l1->next = nx;
                if (nx) nx->prev = l1;
                else b->tail = l1;
                break;
            }
            cur = nx;
        }
    }
    b->dot_line = l1;
    b->dot_row = r1;
    b->dot_col = c1;
    b->mark_set = 0;
    b->modified = 1;
    return 0;
}

int me_insert_text_at_dot(me_buf_t *b, const char *text, int len) {
    if (!b || !text || len <= 0) return 0;
    int i = 0;
    while (i < len) {
        int s = i;
        while (i < len && text[i] != '\n') i++;
        int seg = i - s;
        if (seg > 0 && text[s + seg - 1] == '\r') seg--;
        if (seg > 0) {
            me_line_insert_bytes(b->dot_line, b->dot_col, text + s, seg);
            b->dot_col += seg;
        }
        if (i < len && text[i] == '\n') {
            me_line_t *nl = me_line_split(b, b->dot_line, b->dot_col);
            if (!nl) return -1;
            b->dot_line = nl;
            b->dot_row++;
            b->dot_col = 0;
            i++;
        }
    }
    b->modified = 1;
    return 0;
}

/* ==================== Search & Replace (Literal + POSIX Regex) ==================== */
static int match_substr(const char *hay, int hlen, const char *ndl, int exact, int *pos_out, int *len_out, int start) {
    int nl = (int)strlen(ndl);
    if (nl <= 0 || start > hlen) return 0;
    for (int i = start; i + nl <= hlen; i++) {
        int ok = 1;
        for (int j = 0; j < nl; j++) {
            unsigned char a = (unsigned char)hay[i + j];
            unsigned char b = (unsigned char)ndl[j];
            if (!exact) { a = (unsigned char)tolower(a); b = (unsigned char)tolower(b); }
            if (a != b) { ok = 0; break; }
        }
        if (ok) { *pos_out = i; *len_out = nl; return 1; }
    }
    return 0;
}

static int match_substr_rev(const char *hay, int hlen, const char *ndl, int exact, int *pos_out, int *len_out, int max_end) {
    int nl = (int)strlen(ndl);
    if (nl <= 0) return 0;
    int last = max_end - nl;
    if (last > hlen - nl) last = hlen - nl;
    for (int i = last; i >= 0; i--) {
        int ok = 1;
        for (int j = 0; j < nl; j++) {
            unsigned char a = (unsigned char)hay[i + j];
            unsigned char b = (unsigned char)ndl[j];
            if (!exact) { a = (unsigned char)tolower(a); b = (unsigned char)tolower(b); }
            if (a != b) { ok = 0; break; }
        }
        if (ok) { *pos_out = i; *len_out = nl; return 1; }
    }
    return 0;
}

int me_search(me_ed_t *ed, const char *pat, int dir, int *match_len_out) {
    me_win_t *w = me_cur_win(ed);
    me_buf_t *b = w->buf;
    if (!pat || !pat[0] || !b) return -1;
    int exact = (b->modes & MD_EXACT) != 0;
    int magic = (b->modes & MD_MAGIC) != 0;
    regex_t re;
    int re_ok = 0;
    if (magic) {
        int flags = REG_EXTENDED | (exact ? 0 : REG_ICASE);
        if (regcomp(&re, pat, flags) == 0) re_ok = 1;
        else magic = 0;
    }

    int found = 0, fr = 0, fc = 0, fl = 0;
    if (dir >= 0) {
        int r = w->dot_row;
        int start = w->dot_col;
        for (me_line_t *ln = w->dot_line; ln; ln = ln->next, r++, start = 0) {
            if (re_ok) {
                regmatch_t m;
                if (start <= ln->len && regexec(&re, ln->text + start, 1, &m, start ? REG_NOTBOL : 0) == 0) {
                    found = 1; fr = r; fc = start + (int)m.rm_so; fl = (int)(m.rm_eo - m.rm_so); break;
                }
            } else {
                if (match_substr(ln->text, ln->len, pat, exact, &fc, &fl, start)) {
                    found = 1; fr = r; break;
                }
            }
        }
    } else {
        int r = w->dot_row;
        int end = w->dot_col;
        for (me_line_t *ln = w->dot_line; ln; ln = ln->prev, r--, end = ln ? ln->len : 0) {
            if (re_ok) {
                int best_c = -1, best_l = 0, off = 0;
                regmatch_t m;
                while (off < end && regexec(&re, ln->text + off, 1, &m, off ? REG_NOTBOL : 0) == 0) {
                    int mc = off + (int)m.rm_so;
                    int ml = (int)(m.rm_eo - m.rm_so);
                    if (mc + ml <= end && ml > 0) { best_c = mc; best_l = ml; off = mc + 1; }
                    else break;
                }
                if (best_c >= 0) { found = 1; fr = r; fc = best_c; fl = best_l; break; }
            } else {
                if (match_substr_rev(ln->text, ln->len, pat, exact, &fc, &fl, end)) {
                    found = 1; fr = r; break;
                }
            }
            if (!ln->prev) break;
        }
    }
    if (re_ok) regfree(&re);
    if (!found) return -1;
    w->dot_row = fr;
    w->dot_col = fc;
    w->dot_line = me_buf_line_at(b, fr);
    me_win_sync_to_buf(w);
    if (match_len_out) *match_len_out = fl;
    return 0;
}

int me_replace_all(me_ed_t *ed, const char *oldp, const char *newp) {
    me_win_t *w = me_cur_win(ed);
    me_buf_t *b = w->buf;
    if (!oldp || !oldp[0] || !b || b->readonly || (b->modes & MD_VIEW)) return 0;
    me_undo_save(b);
    int newlen = newp ? (int)strlen(newp) : 0;
    int count = 0;
    int mlen = 0;
    while (me_search(ed, oldp, 1, &mlen) == 0) {
        me_line_delete_bytes(w->dot_line, w->dot_col, mlen);
        if (newlen > 0) me_line_insert_bytes(w->dot_line, w->dot_col, newp, newlen);
        w->dot_col += newlen;
        me_win_sync_to_buf(w);
        b->modified = 1;
        count++;
        if (mlen == 0 && newlen == 0) break;
        if (count > 50000) break;
    }
    return count;
}

/* ==================== Syntax Highlighter ==================== */
static int is_kw_in(const char *w, int wl, const char *const *list) {
    for (int i = 0; list[i]; i++) {
        if ((int)strlen(list[i]) == wl && strncasecmp(list[i], w, (size_t)wl) == 0) return 1;
    }
    return 0;
}

static int is_kw_exact(const char *w, int wl, const char *const *list) {
    for (int i = 0; list[i]; i++) {
        if ((int)strlen(list[i]) == wl && strncmp(list[i], w, (size_t)wl) == 0) return 1;
    }
    return 0;
}

void me_syntax_highlight_line(const me_buf_t *b, const char *s, int len, uint8_t *toks, int *in_block_cmt) {
    static const char *const c_kw[] = {
        "if","else","for","while","do","switch","case","default","break","continue",
        "return","goto","sizeof","typedef","struct","union","enum","const","volatile",
        "static","extern","inline","register","auto","restrict","class","public","private",
        "protected","virtual","template","namespace","new","delete","true","false","NULL",
        "nullptr", NULL
    };
    static const char *const c_ty[] = {
        "void","char","short","int","long","float","double","signed","unsigned","bool",
        "size_t","ssize_t","uint8_t","uint16_t","uint32_t","uint64_t","int8_t","int16_t",
        "int32_t","int64_t","LONG","ULONG","WORD","UWORD","BYTE","UBYTE","STRPTR","APTR","BOOL", NULL
    };
    static const char *const asm_kw[] = {
        "move","moveq","movem","lea","pea","add","addq","adda","sub","subq","suba",
        "mul","mulu","muls","div","divu","divs","and","or","eor","not","neg","clr",
        "cmp","cmpi","cmpm","tst","bra","bsr","jmp","jsr","rts","rte","rtr","beq",
        "bne","blt","ble","bgt","bge","bhi","bls","bcc","bcs","dbra","dbf","btst",
        "bset","bclr","bchg","lsl","lsr","asl","asr","rol","ror","swap","ext","extb",
        "link","unlk","nop","trap","dc","ds","dcb","equ","section","xref","xdef",
        "include","incbin","macro","endm","ifd","ifnd","else","endc", NULL
    };
    static const char *const pas_kw[] = {
        "program","unit","interface","implementation","uses","const","type","var",
        "procedure","function","begin","end","if","then","else","case","of","for",
        "to","downto","do","while","repeat","until","with","record","array","set",
        "object","class","nil","true","false","and","or","not","xor","div","mod","shl","shr", NULL
    };
    static const char *const rexx_kw[] = {
        "say","if","then","else","do","end","while","until","forever","call","return",
        "exit","parse","arg","pull","push","queue","address","signal","options","numeric",
        "select","when","otherwise","leave","iterate","drop","procedure","expose","interpret", NULL
    };
    static const char *const sh_kw[] = {
        "if","then","elif","else","fi","for","while","do","done","case","esac","in",
        "function","return","exit","export","local","echo","printf","set","unset",
        "def","class","import","from","return","pass","yield","lambda","try","except","with", NULL
    };

    memset(toks, ME_TOK_NORMAL, (size_t)len);
    if (!b || b->lang == ME_LANG_NONE || len <= 0) return;
    int i = 0;
    if (b->lang == ME_LANG_C) {
        if (in_block_cmt && *in_block_cmt) {
            while (i < len) {
                toks[i] = ME_TOK_COMMENT;
                if (s[i] == '*' && i + 1 < len && s[i + 1] == '/') {
                    toks[i + 1] = ME_TOK_COMMENT;
                    i += 2;
                    *in_block_cmt = 0;
                    break;
                }
                i++;
            }
            if (in_block_cmt && *in_block_cmt) return;
        }
        /* Preprocessor line */
        int lead = i;
        while (lead < len && (s[lead] == ' ' || s[lead] == '\t')) lead++;
        if (lead < len && s[lead] == '#') {
            for (int k = lead; k < len; k++) toks[k] = ME_TOK_PREPROC;
            return;
        }
    } else if (b->lang == ME_LANG_MARKDOWN) {
        if (s[0] == '#') {
            memset(toks, ME_TOK_KEYWORD, (size_t)len);
            return;
        }
        if (s[0] == '>' || s[0] == '-' || s[0] == '*') {
            toks[0] = ME_TOK_PREPROC;
        }
        return;
    }

    while (i < len) {
        unsigned char c = (unsigned char)s[i];
        if (b->lang == ME_LANG_C && c == '/' && i + 1 < len && s[i + 1] == '/') {
            memset(toks + i, ME_TOK_COMMENT, (size_t)(len - i));
            return;
        }
        if (b->lang == ME_LANG_C && c == '/' && i + 1 < len && s[i + 1] == '*') {
            toks[i++] = ME_TOK_COMMENT;
            toks[i++] = ME_TOK_COMMENT;
            while (i < len) {
                toks[i] = ME_TOK_COMMENT;
                if (s[i] == '*' && i + 1 < len && s[i + 1] == '/') {
                    toks[i + 1] = ME_TOK_COMMENT;
                    i += 2;
                    break;
                }
                i++;
            }
            if (i >= len && in_block_cmt) {
                /* check if closed right at end */
                if (!(len >= 2 && s[len - 2] == '*' && s[len - 1] == '/')) *in_block_cmt = 1;
            }
            continue;
        }
        if (b->lang == ME_LANG_AREXX && c == '/' && i + 1 < len && s[i + 1] == '*') {
            toks[i++] = ME_TOK_COMMENT; toks[i++] = ME_TOK_COMMENT;
            while (i < len) {
                toks[i] = ME_TOK_COMMENT;
                if (s[i] == '*' && i + 1 < len && s[i + 1] == '/') { toks[i + 1] = ME_TOK_COMMENT; i += 2; break; }
                i++;
            }
            continue;
        }
        if ((b->lang == ME_LANG_ASM || b->lang == ME_LANG_SHELL) && (c == ';' || (b->lang == ME_LANG_SHELL && c == '#'))) {
            memset(toks + i, ME_TOK_COMMENT, (size_t)(len - i));
            return;
        }
        if (b->lang == ME_LANG_PASCAL && c == '{') {
            while (i < len) {
                toks[i] = ME_TOK_COMMENT;
                if (s[i] == '}') { i++; break; }
                i++;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            char q = (char)c;
            toks[i++] = ME_TOK_STRING;
            while (i < len) {
                toks[i] = ME_TOK_STRING;
                if (s[i] == '\\' && i + 1 < len) { toks[i + 1] = ME_TOK_STRING; i += 2; continue; }
                if (s[i] == q) { i++; break; }
                i++;
            }
            continue;
        }
        if (isdigit(c) || (b->lang == ME_LANG_ASM && c == '$')) {
            int st = i++;
            while (i < len && (isalnum((unsigned char)s[i]) || s[i] == '_' || s[i] == '.')) i++;
            memset(toks + st, ME_TOK_NUMBER, (size_t)(i - st));
            continue;
        }
        if (isalpha(c) || c == '_') {
            int st = i++;
            while (i < len && (isalnum((unsigned char)s[i]) || s[i] == '_' || (b->lang == ME_LANG_ASM && s[i] == '.'))) i++;
            int wl = i - st;
            uint8_t cls = ME_TOK_NORMAL;
            if (b->lang == ME_LANG_C) {
                if (is_kw_exact(s + st, wl, c_kw)) cls = ME_TOK_KEYWORD;
                else if (is_kw_exact(s + st, wl, c_ty)) cls = ME_TOK_TYPE;
            } else if (b->lang == ME_LANG_ASM) {
                if (is_kw_in(s + st, wl, asm_kw)) cls = ME_TOK_KEYWORD;
            } else if (b->lang == ME_LANG_PASCAL) {
                if (is_kw_in(s + st, wl, pas_kw)) cls = ME_TOK_KEYWORD;
            } else if (b->lang == ME_LANG_AREXX) {
                if (is_kw_in(s + st, wl, rexx_kw)) cls = ME_TOK_KEYWORD;
            } else if (b->lang == ME_LANG_SHELL) {
                if (is_kw_exact(s + st, wl, sh_kw)) cls = ME_TOK_KEYWORD;
            }
            if (cls != ME_TOK_NORMAL) memset(toks + st, cls, (size_t)wl);
            continue;
        }
        i++;
    }
}
