/* Clean-room MicroEMACS 3.10 / Amiga MEmacs 4.0 commands, keymap, file picker, ARexx & self-test */
#define _GNU_SOURCE
#include "me.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static int is_word_ch(int c) {
    return isalnum((unsigned char)c) || c == '_' || c == '$';
}

/* ==================== Motion Commands ==================== */
static int cmd_fwd_char(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    int n = arg < 0 ? -arg : arg;
    for (int i = 0; i < n; i++) {
        if (w->dot_col < w->dot_line->len) w->dot_col++;
        else if (w->dot_line->next) { w->dot_line = w->dot_line->next; w->dot_row++; w->dot_col = 0; }
        else break;
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_back_char(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    int n = arg < 0 ? -arg : arg;
    for (int i = 0; i < n; i++) {
        if (w->dot_col > 0) w->dot_col--;
        else if (w->dot_line->prev) { w->dot_line = w->dot_line->prev; w->dot_row--; w->dot_col = w->dot_line->len; }
        else break;
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_next_line(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    int n = arg < 0 ? -arg : arg;
    for (int i = 0; i < n && w->dot_line->next; i++) {
        w->dot_line = w->dot_line->next;
        w->dot_row++;
    }
    if (w->dot_col > w->dot_line->len) w->dot_col = w->dot_line->len;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_prev_line(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    int n = arg < 0 ? -arg : arg;
    for (int i = 0; i < n && w->dot_line->prev; i++) {
        w->dot_line = w->dot_line->prev;
        w->dot_row--;
    }
    if (w->dot_col > w->dot_line->len) w->dot_col = w->dot_line->len;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_bol(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    w->dot_col = 0;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_eol(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    w->dot_col = w->dot_line->len;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_fwd_word(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    for (int i = 0; i < arg; i++) {
        while (w->dot_col < w->dot_line->len && is_word_ch(w->dot_line->text[w->dot_col])) w->dot_col++;
        while (1) {
            if (w->dot_col < w->dot_line->len) {
                if (is_word_ch(w->dot_line->text[w->dot_col])) break;
                w->dot_col++;
            } else if (w->dot_line->next) {
                w->dot_line = w->dot_line->next; w->dot_row++; w->dot_col = 0;
            } else break;
        }
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_back_word(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    for (int i = 0; i < arg; i++) {
        while (1) {
            if (w->dot_col > 0) {
                w->dot_col--;
                if (is_word_ch(w->dot_line->text[w->dot_col])) break;
            } else if (w->dot_line->prev) {
                w->dot_line = w->dot_line->prev; w->dot_row--; w->dot_col = w->dot_line->len;
            } else break;
        }
        while (w->dot_col > 0 && is_word_ch(w->dot_line->text[w->dot_col - 1])) w->dot_col--;
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_goto_bop(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    while (w->dot_line->prev && w->dot_line->len == 0) { w->dot_line = w->dot_line->prev; w->dot_row--; }
    while (w->dot_line->prev && w->dot_line->prev->len > 0) { w->dot_line = w->dot_line->prev; w->dot_row--; }
    w->dot_col = 0;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_goto_eop(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    while (w->dot_line->next && w->dot_line->len == 0) { w->dot_line = w->dot_line->next; w->dot_row++; }
    while (w->dot_line->next && w->dot_line->next->len > 0) { w->dot_line = w->dot_line->next; w->dot_row++; }
    w->dot_col = w->dot_line->len;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_next_page(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    int step = (w->vis_rows > 2 ? w->vis_rows - 2 : 16) * (arg > 0 ? arg : 1);
    cmd_next_line(ed, step);
    w->top_row += step;
    if (w->top_row > w->buf->line_count - 1) w->top_row = w->buf->line_count - 1;
    if (w->top_row < 0) w->top_row = 0;
    return 0;
}

static int cmd_prev_page(me_ed_t *ed, int arg) {
    me_win_t *w = me_cur_win(ed);
    int step = (w->vis_rows > 2 ? w->vis_rows - 2 : 16) * (arg > 0 ? arg : 1);
    cmd_prev_line(ed, step);
    w->top_row -= step;
    if (w->top_row < 0) w->top_row = 0;
    return 0;
}

static int cmd_bof(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    w->dot_line = w->buf->head;
    w->dot_row = 0;
    w->dot_col = 0;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_eof(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    w->dot_line = w->buf->tail;
    w->dot_row = w->buf->line_count - 1;
    w->dot_col = w->dot_line->len;
    me_win_sync_to_buf(w);
    return 0;
}

static void goto_row_internal(me_ed_t *ed, int row1) {
    me_win_t *w = me_cur_win(ed);
    int r = row1 - 1;
    if (r < 0) r = 0;
    if (r >= w->buf->line_count) r = w->buf->line_count - 1;
    w->dot_row = r;
    w->dot_line = me_buf_line_at(w->buf, r);
    w->dot_col = 0;
    me_win_sync_to_buf(w);
    me_win_ensure_visible(w);
}

int cmd_goto_line(me_ed_t *ed, int arg) {
    if (ed->arg_set && arg > 0) {
        goto_row_internal(ed, arg);
        me_set_status(ed, "Line %d", arg);
        return 0;
    }
    me_start_prompt(ed, ME_PROMPT_GOTO_LINE, "Goto line: ", "");
    return 0;
}

int cmd_match_fence(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    if (!w->dot_line || w->dot_col >= w->dot_line->len) return -1;
    char ch = w->dot_line->text[w->dot_col];
    char match = 0;
    int dir = 0;
    if (ch == '(') { match = ')'; dir = 1; }
    else if (ch == ')') { match = '('; dir = -1; }
    else if (ch == '[') { match = ']'; dir = 1; }
    else if (ch == ']') { match = '['; dir = -1; }
    else if (ch == '{') { match = '}'; dir = 1; }
    else if (ch == '}') { match = '{'; dir = -1; }
    else { me_set_status(ed, "Cursor not on fence ( ) [ ] { }"); return -1; }

    int depth = 1;
    me_line_t *ln = w->dot_line;
    int r = w->dot_row;
    int c = w->dot_col + dir;
    while (ln) {
        while (c >= 0 && c < ln->len) {
            if (ln->text[c] == ch) depth++;
            else if (ln->text[c] == match) {
                depth--;
                if (depth == 0) {
                    w->dot_line = ln; w->dot_row = r; w->dot_col = c;
                    me_win_sync_to_buf(w);
                    me_set_status(ed, "Matched '%c' at line %d col %d", match, r + 1, c + 1);
                    return 0;
                }
            }
            c += dir;
        }
        if (dir > 0) { ln = ln->next; r++; c = 0; }
        else { ln = ln->prev; r--; c = ln ? ln->len - 1 : -1; }
    }
    me_set_status(ed, "No matching '%c'", match);
    return -1;
}

static int cmd_buf_pos(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    me_buf_t *b = w->buf;
    long total = 0, pos = 0;
    int r = 0;
    for (me_line_t *ln = b->head; ln; ln = ln->next, r++) {
        if (r < w->dot_row) pos += ln->len + 1;
        else if (r == w->dot_row) pos += w->dot_col;
        total += ln->len + (ln->next ? 1 : 0);
    }
    int ch = (w->dot_col < w->dot_line->len) ? (unsigned char)w->dot_line->text[w->dot_col] : '\n';
    me_set_status(ed, "Line %d/%d Col %d Char %ld/%ld (%d%%) [0x%02x]",
                  w->dot_row + 1, b->line_count, w->dot_col + 1, pos, total,
                  total > 0 ? (int)((pos * 100) / total) : 100, ch);
    return 0;
}

/* ==================== Editing Commands ==================== */
static int ensure_writable(me_ed_t *ed) {
    me_buf_t *b = me_cur_buf(ed);
    if (!b || b->readonly || (b->modes & MD_VIEW)) {
        me_set_status(ed, "Buffer is read-only");
        return 0;
    }
    return 1;
}

static void insert_char_raw(me_ed_t *ed, char ch) {
    if (!ensure_writable(ed)) return;
    me_win_t *w = me_cur_win(ed);
    me_buf_t *b = w->buf;
    if ((b->modes & MD_OVER) && w->dot_col < w->dot_line->len) {
        w->dot_line->text[w->dot_col++] = ch;
    } else {
        me_line_insert_bytes(w->dot_line, w->dot_col, &ch, 1);
        w->dot_col++;
    }
    b->modified = 1;
    if ((b->modes & MD_WRAP) && w->dot_col >= ed->fillcol && ch == ' ') {
        me_line_t *nl = me_line_split(b, w->dot_line, w->dot_col);
        if (nl) { w->dot_line = nl; w->dot_row++; w->dot_col = 0; }
    }
    me_win_sync_to_buf(w);
}

static int cmd_newline(me_ed_t *ed, int arg) {
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    for (int i = 0; i < (arg > 0 ? arg : 1); i++) {
        me_line_t *nl = me_line_split(w->buf, w->dot_line, w->dot_col);
        if (!nl) return -1;
        w->dot_line = nl;
        w->dot_row++;
        w->dot_col = 0;
    }
    w->buf->modified = 1;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_newline_indent(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    int ind = 0;
    while (ind < w->dot_line->len && (w->dot_line->text[ind] == ' ' || w->dot_line->text[ind] == '\t')) ind++;
    char ibuf[64];
    int il = ind < 63 ? ind : 63;
    memcpy(ibuf, w->dot_line->text, (size_t)il);
    if ((w->buf->modes & MD_CMODE) && w->dot_col > 0 && w->dot_line->text[w->dot_col - 1] == '{') {
        for (int k = 0; k < ed->tabsize && il < 63; k++) ibuf[il++] = ' ';
    }
    me_line_t *nl = me_line_split(w->buf, w->dot_line, w->dot_col);
    if (!nl) return -1;
    w->dot_line = nl;
    w->dot_row++;
    w->dot_col = 0;
    if (il > 0) { me_line_insert_bytes(nl, 0, ibuf, il); w->dot_col = il; }
    w->buf->modified = 1;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_open_line(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    me_line_split(w->buf, w->dot_line, w->dot_col);
    w->buf->modified = 1;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_tab(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    int sp = ed->tabsize - (w->dot_col % ed->tabsize);
    if (sp <= 0) sp = ed->tabsize;
    for (int i = 0; i < sp; i++) insert_char_raw(ed, ' ');
    return 0;
}

static int cmd_del_fwd(me_ed_t *ed, int arg) {
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    int n = arg > 0 ? arg : 1;
    for (int i = 0; i < n; i++) {
        if (w->dot_col < w->dot_line->len) {
            me_line_delete_bytes(w->dot_line, w->dot_col, 1);
            w->buf->modified = 1;
        } else if (w->dot_line->next) {
            me_line_join_next(w->buf, w->dot_line);
            w->buf->modified = 1;
        } else break;
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_del_back(me_ed_t *ed, int arg) {
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    int n = arg > 0 ? arg : 1;
    for (int i = 0; i < n; i++) {
        if (w->dot_col > 0) {
            w->dot_col--;
            me_line_delete_bytes(w->dot_line, w->dot_col, 1);
            w->buf->modified = 1;
        } else if (w->dot_line->prev) {
            me_line_t *prev = w->dot_line->prev;
            w->dot_col = prev->len;
            w->dot_line = prev;
            w->dot_row--;
            me_line_join_next(w->buf, prev);
            w->buf->modified = 1;
        } else break;
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_del_fwd_word(me_ed_t *ed, int arg) {
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    me_win_sync_to_buf(w);
    int sr = w->dot_row, sc = w->dot_col;
    cmd_fwd_word(ed, arg > 0 ? arg : 1);
    int er = w->dot_row, ec = w->dot_col;
    w->buf->mark_row = sr; w->buf->mark_col = sc; w->buf->mark_set = 1;
    w->buf->dot_row = er; w->buf->dot_col = ec;
    me_region_delete(w->buf, ed, 1);
    me_win_sync_from_buf(w);
    return 0;
}

static int cmd_del_back_word(me_ed_t *ed, int arg) {
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    me_win_sync_to_buf(w);
    int sr = w->dot_row, sc = w->dot_col;
    cmd_back_word(ed, arg > 0 ? arg : 1);
    int er = w->dot_row, ec = w->dot_col;
    w->buf->mark_row = sr; w->buf->mark_col = sc; w->buf->mark_set = 1;
    w->buf->dot_row = er; w->buf->dot_col = ec;
    me_region_delete(w->buf, ed, 1);
    me_win_sync_from_buf(w);
    return 0;
}

static int cmd_transpose(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    if (w->dot_line->len < 2 || w->dot_col < 1) return 0;
    me_undo_save(w->buf);
    int p = (w->dot_col >= w->dot_line->len) ? w->dot_line->len - 1 : w->dot_col;
    char t = w->dot_line->text[p - 1];
    w->dot_line->text[p - 1] = w->dot_line->text[p];
    w->dot_line->text[p] = t;
    if (w->dot_col < w->dot_line->len) w->dot_col++;
    w->buf->modified = 1;
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_del_blank_lines(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    while (w->dot_line->next && w->dot_line->next->len == 0) {
        me_line_join_next(w->buf, w->dot_line);
        w->buf->modified = 1;
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int case_word(me_ed_t *ed, int mode) { /* 0=upper, 1=lower, 2=cap */
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    while (w->dot_col < w->dot_line->len && !is_word_ch(w->dot_line->text[w->dot_col])) w->dot_col++;
    int first = 1;
    while (w->dot_col < w->dot_line->len && is_word_ch(w->dot_line->text[w->dot_col])) {
        unsigned char c = (unsigned char)w->dot_line->text[w->dot_col];
        if (mode == 0) c = (unsigned char)toupper(c);
        else if (mode == 1) c = (unsigned char)tolower(c);
        else c = (unsigned char)(first ? toupper(c) : tolower(c));
        w->dot_line->text[w->dot_col++] = (char)c;
        first = 0;
        w->buf->modified = 1;
    }
    me_win_sync_to_buf(w);
    return 0;
}

static int cmd_upper_word(me_ed_t *ed, int arg) { (void)arg; return case_word(ed, 0); }
static int cmd_lower_word(me_ed_t *ed, int arg) { (void)arg; return case_word(ed, 1); }
static int cmd_cap_word(me_ed_t *ed, int arg)   { (void)arg; return case_word(ed, 2); }

static int case_region(me_ed_t *ed, int upper) {
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_win_sync_to_buf(w);
    int r1, c1, r2, c2;
    if (me_region_bounds(w->buf, &r1, &c1, &r2, &c2) != 0) {
        me_set_status(ed, "No mark set");
        return -1;
    }
    me_undo_save(w->buf);
    me_line_t *ln = me_buf_line_at(w->buf, r1);
    for (int r = r1; r <= r2 && ln; r++, ln = ln->next) {
        int s = (r == r1) ? c1 : 0;
        int e = (r == r2) ? c2 : ln->len;
        if (e > ln->len) e = ln->len;
        for (int c = s; c < e; c++) {
            ln->text[c] = upper ? (char)toupper((unsigned char)ln->text[c]) : (char)tolower((unsigned char)ln->text[c]);
        }
    }
    w->buf->modified = 1;
    return 0;
}

static int cmd_case_upper(me_ed_t *ed, int arg) { (void)arg; return case_region(ed, 1); }
static int cmd_case_lower(me_ed_t *ed, int arg) { (void)arg; return case_region(ed, 0); }

int cmd_fill_paragraph(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_buf_t *b = w->buf;
    if (w->dot_line->len == 0) return 0;
    me_undo_save(b);
    me_line_t *st = w->dot_line;
    int sr = w->dot_row;
    while (st->prev && st->prev->len > 0) { st = st->prev; sr--; }
    me_line_t *en = w->dot_line;
    int er = w->dot_row;
    while (en->next && en->next->len > 0) { en = en->next; er++; }

    size_t cap = 256, plen = 0;
    char *flat = (char *)malloc(cap);
    if (!flat) return -1;
    for (me_line_t *ln = st; ln; ln = ln->next) {
        for (int i = 0; i < ln->len; i++) {
            char c = ln->text[i];
            if (c == '\t') c = ' ';
            if (c == ' ' && (plen == 0 || flat[plen - 1] == ' ')) continue;
            if (plen + 4 >= cap) { cap *= 2; char *nf = (char *)realloc(flat, cap); if (!nf) { free(flat); return -1; } flat = nf; }
            flat[plen++] = c;
        }
        if (ln == en) break;
        if (plen > 0 && flat[plen - 1] != ' ') flat[plen++] = ' ';
    }
    while (plen > 0 && flat[plen - 1] == ' ') plen--;
    flat[plen] = '\0';

    /* Replace lines st..en with wrapped lines */
    int fc = ed->fillcol > 10 ? ed->fillcol : MEMACS_DEFAULT_FILL;
    w->buf->mark_row = sr; w->buf->mark_col = 0; w->buf->mark_set = 1;
    w->buf->dot_row = er; w->buf->dot_col = en->len;
    me_region_delete(b, NULL, 0);

    size_t p = 0;
    while (p < plen) {
        size_t take = plen - p;
        if ((int)take > fc) {
            size_t brk = p + (size_t)fc;
            while (brk > p && flat[brk] != ' ') brk--;
            if (brk == p) {
                brk = p + (size_t)fc;
                while (brk < plen && flat[brk] != ' ') brk++;
            }
            take = brk - p;
        }
        me_line_insert_bytes(b->dot_line, b->dot_col, flat + p, (int)take);
        b->dot_col += (int)take;
        p += take;
        while (p < plen && flat[p] == ' ') p++;
        if (p < plen) {
            me_line_t *nl = me_line_split(b, b->dot_line, b->dot_col);
            b->dot_line = nl; b->dot_row++; b->dot_col = 0;
        }
    }
    free(flat);
    b->modified = 1;
    me_win_sync_from_buf(w);
    me_set_status(ed, "Filled paragraph (col %d)", fc);
    return 0;
}

static int cmd_trim_line(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    while (w->dot_line->len > 0 && (w->dot_line->text[w->dot_line->len - 1] == ' ' || w->dot_line->text[w->dot_line->len - 1] == '\t')) {
        w->dot_line->text[--w->dot_line->len] = '\0';
        w->buf->modified = 1;
    }
    if (w->dot_col > w->dot_line->len) w->dot_col = w->dot_line->len;
    me_win_sync_to_buf(w);
    me_set_status(ed, "Trimmed trailing whitespace");
    return 0;
}

static int cmd_detab_line(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    me_line_t *ln = w->dot_line;
    for (int i = 0; i < ln->len; i++) {
        if (ln->text[i] == '\t') {
            int sp = ed->tabsize - (i % ed->tabsize);
            me_line_delete_bytes(ln, i, 1);
            for (int k = 0; k < sp; k++) me_line_insert_bytes(ln, i + k, " ", 1);
            w->buf->modified = 1;
        }
    }
    me_set_status(ed, "Detabbed line");
    return 0;
}

static int cmp_str_ptr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int cmd_sort_region(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_win_sync_to_buf(w);
    int r1, c1, r2, c2;
    if (me_region_bounds(w->buf, &r1, &c1, &r2, &c2) != 0) {
        r1 = 0; r2 = w->buf->line_count - 1;
    }
    int n = r2 - r1 + 1;
    if (n <= 1) return 0;
    me_undo_save(w->buf);
    char **arr = (char **)malloc((size_t)n * sizeof(char *));
    if (!arr) return -1;
    me_line_t *ln = me_buf_line_at(w->buf, r1);
    for (int i = 0; i < n && ln; i++, ln = ln->next) arr[i] = strdup(ln->text);
    qsort(arr, (size_t)n, sizeof(char *), cmp_str_ptr);
    ln = me_buf_line_at(w->buf, r1);
    for (int i = 0; i < n && ln; i++, ln = ln->next) {
        int l = (int)strlen(arr[i]);
        me_line_ensure(ln, l);
        memcpy(ln->text, arr[i], (size_t)l + 1U);
        ln->len = l;
        free(arr[i]);
    }
    free(arr);
    w->buf->modified = 1;
    me_set_status(ed, "Sorted %d lines", n);
    return 0;
}

/* ==================== Region / Kill / Yank / Undo ==================== */
int cmd_set_mark(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    w->mark_line = w->dot_line;
    w->mark_row = w->dot_row;
    w->mark_col = w->dot_col;
    w->mark_set = 1;
    me_win_sync_to_buf(w);
    me_set_status(ed, "Mark set");
    return 0;
}

static int cmd_swap_dot_mark(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    if (!w->mark_set) { me_set_status(ed, "No mark set"); return -1; }
    me_line_t *tl = w->dot_line; int tr = w->dot_row, tc = w->dot_col;
    w->dot_row = w->mark_row; w->dot_col = w->mark_col;
    w->dot_line = me_buf_line_at(w->buf, w->dot_row);
    w->mark_line = tl; w->mark_row = tr; w->mark_col = tc;
    me_win_sync_to_buf(w);
    return 0;
}

int cmd_select_all(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    w->mark_row = 0; w->mark_col = 0; w->mark_line = w->buf->head; w->mark_set = 1;
    w->dot_row = w->buf->line_count - 1; w->dot_line = w->buf->tail; w->dot_col = w->dot_line->len;
    me_win_sync_to_buf(w);
    me_set_status(ed, "Selected all (%d lines)", w->buf->line_count);
    return 0;
}

int cmd_kill_line(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    int append = ed->last_was_kill;
    if (!append) me_undo_save(w->buf);
    if (w->dot_col < w->dot_line->len) {
        int n = w->dot_line->len - w->dot_col;
        me_kill_push(ed, w->dot_line->text + w->dot_col, n, append);
        me_line_delete_bytes(w->dot_line, w->dot_col, n);
        w->buf->modified = 1;
    } else if (w->dot_line->next) {
        me_kill_push(ed, "\n", 1, append);
        me_line_join_next(w->buf, w->dot_line);
        w->buf->modified = 1;
    }
    me_win_sync_to_buf(w);
    return 0;
}

int cmd_kill_region(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    me_win_t *w = me_cur_win(ed);
    me_win_sync_to_buf(w);
    if (!w->buf->mark_set) { me_set_status(ed, "No mark set"); return -1; }
    me_undo_save(w->buf);
    me_region_delete(w->buf, ed, 1);
    me_win_sync_from_buf(w);
    me_set_status(ed, "Region killed");
    return 0;
}

int cmd_copy_region(me_ed_t *ed, int arg) {
    (void)arg;
    me_win_t *w = me_cur_win(ed);
    me_win_sync_to_buf(w);
    int len = 0;
    char *txt = me_region_extract(w->buf, &len);
    if (!txt) { me_set_status(ed, "No mark set"); return -1; }
    me_kill_push(ed, txt, len, 0);
    free(txt);
    w->mark_set = 0;
    me_win_sync_to_buf(w);
    me_set_status(ed, "Copied %d bytes to kill ring", len);
    ed->last_was_kill = 0;
    return 0;
}

int cmd_yank(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ensure_writable(ed)) return -1;
    const char *k = me_kill_get(ed, 0);
    if (!k) { me_set_status(ed, "Kill ring is empty"); return -1; }
    me_win_t *w = me_cur_win(ed);
    me_undo_save(w->buf);
    me_win_sync_to_buf(w);
    ed->yank_start_row = w->buf->dot_row;
    ed->yank_start_col = w->buf->dot_col;
    me_insert_text_at_dot(w->buf, k, (int)strlen(k));
    ed->yank_end_row = w->buf->dot_row;
    ed->yank_end_col = w->buf->dot_col;
    ed->yank_idx = 0;
    ed->last_was_kill = 0;
    ed->last_was_yank = 1;
    me_win_sync_from_buf(w);
    return 0;
}

static int cmd_yank_pop(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ed->last_was_yank || ed->kill_count < 2) { me_set_status(ed, "Previous command was not yank"); return -1; }
    me_win_t *w = me_cur_win(ed);
    w->buf->mark_row = ed->yank_start_row; w->buf->mark_col = ed->yank_start_col; w->buf->mark_set = 1;
    w->buf->dot_row = ed->yank_end_row; w->buf->dot_col = ed->yank_end_col;
    me_region_delete(w->buf, NULL, 0);
    ed->yank_idx = (ed->yank_idx + 1) % ed->kill_count;
    const char *k = me_kill_get(ed, ed->yank_idx);
    if (k) {
        ed->yank_start_row = w->buf->dot_row;
        ed->yank_start_col = w->buf->dot_col;
        me_insert_text_at_dot(w->buf, k, (int)strlen(k));
        ed->yank_end_row = w->buf->dot_row;
        ed->yank_end_col = w->buf->dot_col;
    }
    ed->last_was_kill = 0;
    ed->last_was_yank = 1;
    me_win_sync_from_buf(w);
    return 0;
}

int cmd_undo(me_ed_t *ed, int arg) { (void)arg; return me_buf_undo(ed); }
int cmd_redo(me_ed_t *ed, int arg) { (void)arg; return me_buf_redo(ed); }

/* ==================== Files & Buffers ==================== */
int cmd_open_file_direct(me_ed_t *ed, const char *path) {
    if (!path || !path[0]) return -1;
    char rp[MEMACS_MAX_PATH];
    me_resolve_path(path, rp, sizeof(rp));
    me_buf_t *ex = me_buf_find_by_file(ed, rp);
    if (ex) {
        me_win_switch_buf(ed, ex);
        me_set_status(ed, "Switched to %s", ex->name);
        return 0;
    }
    const char *bn = me_basename(rp);
    me_buf_t *b = me_buf_create(ed, bn);
    if (!b) { me_set_status(ed, "Too many buffers"); return -1; }
    int rc = me_buf_read_file(b, rp);
    me_win_switch_buf(ed, b);
    if (rc == 0) me_set_status(ed, "Read %s (%d lines)", rp, b->line_count);
    else me_set_status(ed, "(New file) %s", rp);
    return 0;
}

int cmd_new_buf(me_ed_t *ed, int arg) {
    (void)arg;
    char nm[32];
    for (int i = 1; i < 99; i++) {
        snprintf(nm, sizeof(nm), "untitled-%d", i);
        if (!me_buf_find(ed, nm)) break;
    }
    me_buf_t *b = me_buf_create(ed, nm);
    if (b) { me_win_switch_buf(ed, b); me_set_status(ed, "New buffer %s", nm); }
    return b ? 0 : -1;
}

int cmd_find_file(me_ed_t *ed, int arg) {
    (void)arg;
    me_start_prompt(ed, ME_PROMPT_FIND_FILE, "Find file: ", "");
    return 0;
}

static int cmd_read_file(me_ed_t *ed, int arg) {
    (void)arg;
    me_start_prompt(ed, ME_PROMPT_READ_FILE, "Read file: ", "");
    return 0;
}

int cmd_insert_file(me_ed_t *ed, int arg) {
    (void)arg;
    me_start_prompt(ed, ME_PROMPT_INSERT_FILE, "Insert file: ", "");
    return 0;
}

int cmd_save_file(me_ed_t *ed, int arg) {
    (void)arg;
    me_buf_t *b = me_cur_buf(ed);
    if (!b) return -1;
    if (!b->filename[0]) {
        me_start_prompt(ed, ME_PROMPT_WRITE_FILE, "Write file: ", "");
        return 0;
    }
    int rc = me_buf_save_file(b, NULL);
    if (rc == 0) me_set_status(ed, "Wrote %s (%d lines)", b->filename, b->line_count);
    else me_set_status(ed, "Save failed: %s", b->filename);
    return rc;
}

int cmd_write_file(me_ed_t *ed, int arg) {
    (void)arg;
    me_buf_t *b = me_cur_buf(ed);
    me_start_prompt(ed, ME_PROMPT_WRITE_FILE, "Write file: ", b ? b->filename : "");
    return 0;
}

static int cmd_save_some(me_ed_t *ed, int arg) {
    (void)arg;
    int saved = 0;
    for (int i = 0; i < ed->nbufs; i++) {
        if (ed->bufs[i]->modified && ed->bufs[i]->filename[0]) {
            if (me_buf_save_file(ed->bufs[i], NULL) == 0) saved++;
        }
    }
    me_set_status(ed, "Saved %d modified buffer(s)", saved);
    return 0;
}

int cmd_revert_buffer(me_ed_t *ed, int arg) {
    (void)arg;
    me_buf_t *b = me_cur_buf(ed);
    if (!b || !b->filename[0]) { me_set_status(ed, "Buffer has no file"); return -1; }
    int rc = me_buf_read_file(b, b->filename);
    me_win_sync_from_buf(me_cur_win(ed));
    me_set_status(ed, rc == 0 ? "Reverted %s" : "Revert failed", b->filename);
    return rc;
}

int cmd_select_buffer(me_ed_t *ed, int arg) {
    (void)arg;
    me_start_prompt(ed, ME_PROMPT_SWITCH_BUF, "Switch to buffer: ", "");
    return 0;
}

int cmd_next_buffer(me_ed_t *ed, int arg) {
    (void)arg;
    if (ed->nbufs <= 1) return 0;
    me_buf_t *cur = me_cur_buf(ed);
    int idx = 0;
    for (int i = 0; i < ed->nbufs; i++) if (ed->bufs[i] == cur) { idx = i; break; }
    idx = (idx + 1) % ed->nbufs;
    me_win_switch_buf(ed, ed->bufs[idx]);
    me_set_status(ed, "Buffer: %s", ed->bufs[idx]->name);
    return 0;
}

int cmd_kill_buffer(me_ed_t *ed, int arg) {
    (void)arg;
    me_buf_t *b = me_cur_buf(ed);
    if (ed->nbufs <= 1) { me_set_status(ed, "Cannot kill last buffer"); return -1; }
    me_start_prompt(ed, ME_PROMPT_KILL_BUF, "Kill buffer: ", b ? b->name : "");
    return 0;
}

int cmd_list_buffers(me_ed_t *ed, int arg) {
    (void)arg;
    me_buf_t *lb = me_buf_create(ed, "*Buffer List*");
    if (!lb) return -1;
    char out[4096];
    int pos = snprintf(out, sizeof(out), "MC  Lines  Buffer               File\n--  -----  ------               ----\n");
    for (int i = 0; i < ed->nbufs && pos < (int)sizeof(out) - 128; i++) {
        me_buf_t *b = ed->bufs[i];
        pos += snprintf(out + pos, sizeof(out) - (size_t)pos, "%c%c  %5d  %-20s %s\n",
                        b->modified ? '*' : ' ',
                        b->readonly ? '%' : ' ',
                        b->line_count, b->name,
                        b->filename[0] ? b->filename : "(none)");
    }
    me_buf_load_from_mem(lb, out, pos);
    lb->modified = 0;
    lb->lang = ME_LANG_NONE;
    me_win_switch_buf(ed, lb);
    me_set_status(ed, "%d buffer(s)", ed->nbufs);
    return 0;
}

static int cmd_name_buffer(me_ed_t *ed, int arg) { (void)arg; me_start_prompt(ed, ME_PROMPT_NAME_BUF, "New buffer name: ", ""); return 0; }
static int cmd_change_fname(me_ed_t *ed, int arg) { (void)arg; me_start_prompt(ed, ME_PROMPT_CH_FNAME, "New file name: ", ""); return 0; }
static int cmd_unmark(me_ed_t *ed, int arg) { (void)arg; me_cur_buf(ed)->modified = 0; me_set_status(ed, "Buffer unmarked"); return 0; }

int cmd_quit(me_ed_t *ed, int arg) {
    (void)arg;
    int dirty = 0;
    for (int i = 0; i < ed->nbufs; i++) if (ed->bufs[i]->modified) dirty++;
    if (dirty && !ed->quit_confirm) {
        ed->quit_confirm = 1;
        me_set_status(ed, "%d modified buffer(s)! Press C-x C-c again to quit without saving.", dirty);
        return 0;
    }
    ed->running = 0;
    return 0;
}

/* ==================== Windows ==================== */
int cmd_split_win(me_ed_t *ed, int arg)  { (void)arg; return me_win_split(ed); }
int cmd_only_win(me_ed_t *ed, int arg)   { (void)arg; return me_win_only(ed); }
int cmd_other_win(me_ed_t *ed, int arg)  { (void)arg; return me_win_next(ed); }
static int cmd_prev_win(me_ed_t *ed, int arg) { (void)arg; return me_win_prev(ed); }
int cmd_delete_win(me_ed_t *ed, int arg) { (void)arg; return me_win_delete(ed); }

/* ==================== Search / Replace / Macros / Modes / Tools ==================== */
int cmd_search_fwd(me_ed_t *ed, int arg) { (void)arg; me_start_prompt(ed, ME_PROMPT_SEARCH_FWD, "Search forward: ", ed->search_pat); return 0; }
int cmd_search_rev(me_ed_t *ed, int arg) { (void)arg; me_start_prompt(ed, ME_PROMPT_SEARCH_REV, "Search reverse: ", ed->search_pat); return 0; }

int cmd_hunt_fwd(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ed->search_pat[0]) return cmd_search_fwd(ed, 1);
    cmd_fwd_char(ed, 1);
    int ml = 0;
    if (me_search(ed, ed->search_pat, 1, &ml) == 0) me_set_status(ed, "Found '%s'", ed->search_pat);
    else { cmd_back_char(ed, 1); me_set_status(ed, "Not found: %s", ed->search_pat); }
    return 0;
}

static int cmd_hunt_rev(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ed->search_pat[0]) return cmd_search_rev(ed, 1);
    int ml = 0;
    if (me_search(ed, ed->search_pat, -1, &ml) == 0) me_set_status(ed, "Found '%s'", ed->search_pat);
    else me_set_status(ed, "Not found: %s", ed->search_pat);
    return 0;
}

int cmd_replace_string(me_ed_t *ed, int arg) { (void)arg; me_start_prompt(ed, ME_PROMPT_REPL_OLD, "Replace string: ", ed->search_pat); return 0; }
int cmd_query_replace(me_ed_t *ed, int arg)  { (void)arg; me_start_prompt(ed, ME_PROMPT_QREPL_OLD, "Query replace: ", ed->search_pat); return 0; }
int cmd_exec_named(me_ed_t *ed, int arg)     { (void)arg; me_start_prompt(ed, ME_PROMPT_EXEC_CMD, "M-x ", ""); return 0; }

int cmd_begin_macro(me_ed_t *ed, int arg) {
    (void)arg;
    if (ed->macro_rec) { me_set_status(ed, "Already recording macro"); return -1; }
    ed->macro_rec = 1;
    ed->macro_len = 0;
    me_set_status(ed, "Defining kbd macro... (C-x ) to finish)");
    return 0;
}

int cmd_end_macro(me_ed_t *ed, int arg) {
    (void)arg;
    if (!ed->macro_rec) { me_set_status(ed, "Not defining a macro"); return -1; }
    ed->macro_rec = 0;
    me_set_status(ed, "Macro defined (%d key(s))", ed->macro_len);
    return 0;
}

int cmd_exec_macro(me_ed_t *ed, int arg) {
    if (ed->macro_playing || ed->macro_len <= 0) {
        me_set_status(ed, ed->macro_len <= 0 ? "No macro defined" : "Recursive macro blocked");
        return -1;
    }
    int n = arg > 0 ? arg : 1;
    ed->macro_playing = 1;
    for (int r = 0; r < n; r++) {
        for (int i = 0; i < ed->macro_len; i++) me_handle_key(ed, ed->macro_keys[i]);
    }
    ed->macro_playing = 0;
    me_set_status(ed, "Executed macro %d time(s)", n);
    return 0;
}

static void toggle_mode_bit(me_ed_t *ed, uint32_t bit, const char *label) {
    me_buf_t *b = me_cur_buf(ed);
    b->modes ^= bit;
    me_set_status(ed, "%s mode %s", label, (b->modes & bit) ? "ON" : "OFF");
}

int cmd_toggle_syntax(me_ed_t *ed, int arg)  { (void)arg; ed->show_syntax = !ed->show_syntax; me_set_status(ed, "Syntax highlight %s", ed->show_syntax ? "ON" : "OFF"); return 0; }
int cmd_toggle_linenum(me_ed_t *ed, int arg) { (void)arg; ed->show_linenum = !ed->show_linenum; me_set_status(ed, "Line numbers %s", ed->show_linenum ? "ON" : "OFF"); return 0; }
static int cmd_toggle_wrap(me_ed_t *ed, int arg)  { (void)arg; toggle_mode_bit(ed, MD_WRAP, "WRAP"); return 0; }
static int cmd_toggle_cmode(me_ed_t *ed, int arg) { (void)arg; toggle_mode_bit(ed, MD_CMODE, "CMODE"); return 0; }
static int cmd_toggle_exact(me_ed_t *ed, int arg) { (void)arg; toggle_mode_bit(ed, MD_EXACT, "EXACT"); return 0; }
static int cmd_toggle_over(me_ed_t *ed, int arg)  { (void)arg; toggle_mode_bit(ed, MD_OVER, "OVER"); return 0; }
static int cmd_toggle_magic(me_ed_t *ed, int arg) { (void)arg; toggle_mode_bit(ed, MD_MAGIC, "MAGIC (regex)"); return 0; }
static int cmd_toggle_view(me_ed_t *ed, int arg)  { (void)arg; toggle_mode_bit(ed, MD_VIEW, "VIEW"); return 0; }

int cmd_cycle_theme(me_ed_t *ed, int arg) {
    (void)arg;
    ed->theme = (ed->theme + 1) % 4;
    me_set_status(ed, "Theme: %s", g_me_themes[ed->theme].name);
    return 0;
}

int cmd_count_words(me_ed_t *ed, int arg) {
    (void)arg;
    me_buf_t *b = me_cur_buf(ed);
    long lines = 0, words = 0, chars = 0;
    for (me_line_t *ln = b->head; ln; ln = ln->next) {
        lines++;
        chars += ln->len + (ln->next ? 1 : 0);
        int inw = 0;
        for (int i = 0; i < ln->len; i++) {
            if (isspace((unsigned char)ln->text[i])) inw = 0;
            else if (!inw) { inw = 1; words++; }
        }
    }
    me_set_status(ed, "Buffer '%s': %ld lines, %ld words, %ld chars", b->name, lines, words, chars);
    return 0;
}

int cmd_shell_cmd(me_ed_t *ed, int arg) {
    (void)arg;
    me_start_prompt(ed, ME_PROMPT_SHELL_CMD, "Shell command: ", "");
    return 0;
}

static int run_shell_to_buf(me_ed_t *ed, const char *cmdline) {
    if (!cmdline || !cmdline[0]) return -1;
    FILE *p = popen(cmdline, "r");
    if (!p) { me_set_status(ed, "popen failed"); return -1; }
    size_t cap = 4096, len = 0;
    char *out = (char *)malloc(cap);
    if (!out) { pclose(p); return -1; }
    while (!feof(p) && len < 262144) {
        if (len + 1024 > cap) { cap *= 2; char *no = (char *)realloc(out, cap); if (!no) break; out = no; }
        size_t nr = fread(out + len, 1, 1024, p);
        len += nr;
        if (nr == 0) break;
    }
    int rc = pclose(p);
    out[len] = '\0';
    me_buf_t *ob = me_buf_create(ed, "*Shell Output*");
    if (ob) {
        me_buf_load_from_mem(ob, out, (int)len);
        ob->modified = 0;
        ob->lang = ME_LANG_NONE;
        me_win_switch_buf(ed, ob);
    }
    free(out);
    me_set_status(ed, "Shell '%s' exited (%d)", cmdline, rc);
    return rc;
}

static int cmd_apropos(me_ed_t *ed, int arg) { (void)arg; me_start_prompt(ed, ME_PROMPT_APROPOS, "Apropos: ", ""); return 0; }

int cmd_describe_bindings(me_ed_t *ed, int arg) {
    (void)arg;
    me_buf_t *hb = me_buf_create(ed, "*Key Bindings*");
    if (!hb) return -1;
    char out[8192];
    int pos = snprintf(out, sizeof(out),
                       "=== %s Key Bindings & Commands (%d) ===\n"
                       "%-26s %-12s %s\n"
                       "%-26s %-12s %s\n",
                       MEMACS_VERSION, g_me_cmd_count,
                       "Command", "Binding", "Description",
                       "-------", "-------", "-----------");
    for (int i = 0; i < g_me_cmd_count && pos < (int)sizeof(out) - 128; i++) {
        pos += snprintf(out + pos, sizeof(out) - (size_t)pos, "%-26s %-12s %s\n",
                        g_me_cmds[i].name,
                        g_me_cmds[i].binding ? g_me_cmds[i].binding : "-",
                        g_me_cmds[i].desc);
    }
    me_buf_load_from_mem(hb, out, pos);
    hb->modified = 0;
    hb->lang = ME_LANG_NONE;
    me_win_switch_buf(ed, hb);
    me_set_status(ed, "Showing %d MicroEMACS commands", g_me_cmd_count);
    return 0;
}

int cmd_quick_guide(me_ed_t *ed, int arg) { (void)arg; ed->overlay = (ed->overlay == 2) ? 0 : 2; return 0; }
int cmd_about(me_ed_t *ed, int arg)       { (void)arg; ed->overlay = (ed->overlay == 1) ? 0 : 1; return 0; }

/* ==================== Command Registry ==================== */
const me_cmd_t g_me_cmds[] = {
    { "forward-char",           "C-f / Right", "Move cursor forward one character",  cmd_fwd_char },
    { "backward-char",          "C-b / Left",  "Move cursor backward one character", cmd_back_char },
    { "next-line",              "C-n / Down",  "Move cursor to next line",           cmd_next_line },
    { "previous-line",          "C-p / Up",    "Move cursor to previous line",       cmd_prev_line },
    { "beginning-of-line",      "C-a / Home",  "Move cursor to start of line",       cmd_bol },
    { "end-of-line",            "C-e / End",   "Move cursor to end of line",         cmd_eol },
    { "forward-word",           "M-f",         "Move cursor forward one word",       cmd_fwd_word },
    { "backward-word",          "M-b",         "Move cursor backward one word",      cmd_back_word },
    { "goto-bop",               "M-p",         "Move to beginning of paragraph",     cmd_goto_bop },
    { "goto-eop",               "M-n",         "Move to end of paragraph",           cmd_goto_eop },
    { "next-page",              "C-v / PgDn",  "Scroll forward one page",            cmd_next_page },
    { "previous-page",          "M-v / PgUp",  "Scroll backward one page",           cmd_prev_page },
    { "beginning-of-file",      "M-<",         "Jump to start of buffer",            cmd_bof },
    { "end-of-file",            "M->",         "Jump to end of buffer",              cmd_eof },
    { "goto-line",              "M-g",         "Jump to specified line number",      cmd_goto_line },
    { "match-fence",            "M-]",         "Jump to matching ( ) [ ] { }",       cmd_match_fence },
    { "buffer-position",        "C-x =",       "Show line, column and byte info",    cmd_buf_pos },
    { "newline",                "Return",      "Insert newline",                     cmd_newline },
    { "newline-and-indent",     "C-j",         "Insert newline and auto-indent",     cmd_newline_indent },
    { "open-line",              "C-o",         "Open blank line after cursor",       cmd_open_line },
    { "handle-tab",             "Tab",         "Insert soft tab stop",               cmd_tab },
    { "delete-next-char",       "C-d / Del",   "Delete character at cursor",         cmd_del_fwd },
    { "delete-previous-char",   "C-h / BS",    "Delete character before cursor",     cmd_del_back },
    { "delete-next-word",       "M-d",         "Kill word after cursor",             cmd_del_fwd_word },
    { "delete-previous-word",   "M-BS",        "Kill word before cursor",            cmd_del_back_word },
    { "delete-blank-lines",     "C-x C-o",     "Collapse blank lines after cursor",  cmd_del_blank_lines },
    { "transpose-characters",   "C-t",         "Swap two characters",                cmd_transpose },
    { "upper-word",             "M-u",         "Uppercase word",                     cmd_upper_word },
    { "lower-word",             "M-l",         "Lowercase word",                     cmd_lower_word },
    { "capitalize-word",        "M-c",         "Capitalize word",                    cmd_cap_word },
    { "case-region-upper",      "C-x C-u",     "Uppercase active region",            cmd_case_upper },
    { "case-region-lower",      "C-x C-l",     "Lowercase active region",            cmd_case_lower },
    { "fill-paragraph",         "M-q",         "Word-wrap paragraph to fill column", cmd_fill_paragraph },
    { "trim-line",              "M-x",         "Trim trailing whitespace",           cmd_trim_line },
    { "detab-line",             "M-x",         "Expand tabs to spaces on line",      cmd_detab_line },
    { "sort-region",            "M-x",         "Sort lines in region (or buffer)",   cmd_sort_region },
    { "set-mark",               "C-Spc / M-.", "Set selection mark at cursor",       cmd_set_mark },
    { "exchange-point-and-mark","C-x C-x",     "Swap cursor and mark",               cmd_swap_dot_mark },
    { "select-all",             "M-x",         "Select entire buffer",               cmd_select_all },
    { "kill-to-end-of-line",    "C-k",         "Kill text to end of line",           cmd_kill_line },
    { "kill-region",            "C-w",         "Cut region to kill ring",            cmd_kill_region },
    { "copy-region",            "M-w",         "Copy region to kill ring",           cmd_copy_region },
    { "yank",                   "C-y",         "Paste from kill ring",               cmd_yank },
    { "yank-pop",               "M-y",         "Cycle previous kill ring entry",     cmd_yank_pop },
    { "undo",                   "C-_",         "Undo last buffer change",            cmd_undo },
    { "redo",                   "M-x",         "Redo undone buffer change",          cmd_redo },
    { "new-buffer",             "M-x",         "Create new untitled buffer",         cmd_new_buf },
    { "find-file",              "C-x C-f",     "Open file into buffer",              cmd_find_file },
    { "read-file",              "C-x C-r",     "Replace current buffer from file",   cmd_read_file },
    { "insert-file",            "C-x C-i",     "Insert file at cursor",              cmd_insert_file },
    { "save-file",              "C-x C-s",     "Save current buffer to disk",        cmd_save_file },
    { "write-file",             "C-x C-w",     "Save buffer under new filename",     cmd_write_file },
    { "save-some-buffers",      "C-x s",       "Save all modified file buffers",     cmd_save_some },
    { "revert-buffer",          "M-x",         "Reload buffer from disk",            cmd_revert_buffer },
    { "select-buffer",          "C-x b",       "Switch to named buffer",             cmd_select_buffer },
    { "next-buffer",            "C-x x",       "Cycle to next open buffer",          cmd_next_buffer },
    { "kill-buffer",            "C-x k",       "Close a buffer",                     cmd_kill_buffer },
    { "list-buffers",           "C-x C-b",     "Display *Buffer List*",              cmd_list_buffers },
    { "name-buffer",            "M-x",         "Rename current buffer",              cmd_name_buffer },
    { "change-file-name",       "M-x",         "Change buffer file path",            cmd_change_fname },
    { "unmark-buffer",          "M-x",         "Clear modified flag",                cmd_unmark },
    { "exit-emacs",             "C-x C-c",     "Exit MicroEMACS",                    cmd_quit },
    { "split-current-window",   "C-x 2",       "Split window horizontally",          cmd_split_win },
    { "delete-other-windows",   "C-x 1",       "Close all other split windows",      cmd_only_win },
    { "next-window",            "C-x o",       "Switch to next split window",        cmd_other_win },
    { "previous-window",        "C-x p",       "Switch to previous split window",    cmd_prev_win },
    { "delete-window",          "C-x 0",       "Close active split window",          cmd_delete_win },
    { "search-forward",         "C-s",         "Incremental/prompt forward search",  cmd_search_fwd },
    { "search-reverse",         "C-r",         "Reverse search",                     cmd_search_rev },
    { "hunt-forward",           "M-s",         "Repeat last forward search",         cmd_hunt_fwd },
    { "hunt-backward",          "M-r",         "Repeat last reverse search",         cmd_hunt_rev },
    { "replace-string",         "M-R",         "Replace all occurrences in buffer",  cmd_replace_string },
    { "query-replace",          "M-%",         "Interactive query replace",          cmd_query_replace },
    { "begin-macro",            "C-x (",       "Start recording keyboard macro",     cmd_begin_macro },
    { "end-macro",              "C-x )",       "Stop recording keyboard macro",      cmd_end_macro },
    { "execute-macro",          "C-x e",       "Replay keyboard macro",              cmd_exec_macro },
    { "execute-named-command",  "M-x",         "Run named command by prompt",        cmd_exec_named },
    { "toggle-syntax",          "M-x",         "Toggle syntax highlighting",         cmd_toggle_syntax },
    { "toggle-line-numbers",    "M-x",         "Toggle line number gutter",          cmd_toggle_linenum },
    { "toggle-wrap",            "M-x",         "Toggle auto-wrap mode (WRAP)",       cmd_toggle_wrap },
    { "toggle-cmode",           "M-x",         "Toggle C auto-indent mode (CMODE)",  cmd_toggle_cmode },
    { "toggle-exact",           "M-x",         "Toggle case-sensitive search",       cmd_toggle_exact },
    { "toggle-over",            "M-x",         "Toggle overwrite mode (OVER)",       cmd_toggle_over },
    { "toggle-magic",           "M-x",         "Toggle POSIX regex search (MAGIC)",  cmd_toggle_magic },
    { "toggle-view",            "M-x",         "Toggle read-only mode (VIEW)",       cmd_toggle_view },
    { "count-words",            "M-x",         "Count lines, words and characters",  cmd_count_words },
    { "shell-command",          "C-x !",       "Run shell command -> *Shell Output*",cmd_shell_cmd },
    { "apropos",                "M-x",         "Search command names",               cmd_apropos },
    { "cycle-theme",            "F9",          "Cycle editor color theme",           cmd_cycle_theme },
    { "describe-bindings",      "Help / F1",   "Show all key bindings & commands",   cmd_describe_bindings },
    { "quick-guide",            "M-x",         "Toggle quick reference card",        cmd_quick_guide },
    { "about-memacs",           "M-x",         "Show version and credits",           cmd_about },
};

const int g_me_cmd_count = (int)(sizeof(g_me_cmds) / sizeof(g_me_cmds[0]));

const me_cmd_t *me_find_cmd(const char *name) {
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < g_me_cmd_count; i++) {
        if (strcasecmp(g_me_cmds[i].name, name) == 0) return &g_me_cmds[i];
    }
    return NULL;
}

int me_exec_cmd_name(me_ed_t *ed, const char *name, int arg) {
    const me_cmd_t *c = me_find_cmd(name);
    if (!c) { me_set_status(ed, "Unknown command: %s", name ? name : ""); return -1; }
    return c->fn(ed, arg);
}

/* ==================== Minibuffer Prompt & File Picker ==================== */
void me_start_prompt(me_ed_t *ed, int kind, const char *label, const char *initial) {
    ed->prompt_kind = kind;
    me_strlcpy(ed->prompt_label, label, sizeof(ed->prompt_label));
    me_strlcpy(ed->prompt_buf, initial ? initial : "", sizeof(ed->prompt_buf));
    ed->prompt_pos = (int)strlen(ed->prompt_buf);
    ed->prefix = ME_PFX_NONE;
}

static void start_qreplace_step(me_ed_t *ed) {
    int ml = 0;
    if (me_search(ed, ed->qrepl_old, 1, &ml) == 0) {
        ed->qrepl_active = 1;
        ed->qrepl_match_len = ml;
        me_set_status(ed, "Replace '%s' -> '%s'? [y=yes, n=no, !=all, q=quit]", ed->qrepl_old, ed->qrepl_new);
    } else {
        ed->qrepl_active = 0;
        me_set_status(ed, "Query replace done (%d replaced)", ed->qrepl_count);
    }
}

static void apply_prompt_submit(me_ed_t *ed) {
    int kind = ed->prompt_kind;
    char val[MEMACS_MAX_PROMPT];
    me_strlcpy(val, ed->prompt_buf, sizeof(val));
    ed->prompt_kind = ME_PROMPT_NONE;

    switch (kind) {
        case ME_PROMPT_FIND_FILE: if (val[0]) cmd_open_file_direct(ed, val); break;
        case ME_PROMPT_READ_FILE:
            if (val[0]) { me_buf_read_file(me_cur_buf(ed), val); me_win_sync_from_buf(me_cur_win(ed)); me_set_status(ed, "Read %s", val); }
            break;
        case ME_PROMPT_INSERT_FILE:
            if (val[0]) { me_buf_insert_file(me_cur_buf(ed), val); me_win_sync_from_buf(me_cur_win(ed)); me_set_status(ed, "Inserted %s", val); }
            break;
        case ME_PROMPT_WRITE_FILE:
            if (val[0]) {
                int rc = me_buf_save_file(me_cur_buf(ed), val);
                me_set_status(ed, rc == 0 ? "Wrote %s" : "Write failed: %s", val);
            }
            break;
        case ME_PROMPT_SWITCH_BUF:
            if (val[0]) {
                me_buf_t *b = me_buf_create(ed, val);
                if (b) { me_win_switch_buf(ed, b); me_set_status(ed, "Buffer: %s", b->name); }
            }
            break;
        case ME_PROMPT_KILL_BUF:
            if (val[0]) {
                me_buf_t *b = me_buf_find(ed, val);
                if (b && me_buf_kill(ed, b) == 0) me_set_status(ed, "Killed %s", val);
                else me_set_status(ed, "Cannot kill buffer '%s'", val);
            }
            break;
        case ME_PROMPT_NAME_BUF:
            if (val[0]) { me_strlcpy(me_cur_buf(ed)->name, val, sizeof(me_cur_buf(ed)->name)); me_set_status(ed, "Renamed to %s", val); }
            break;
        case ME_PROMPT_CH_FNAME:
            if (val[0]) { me_resolve_path(val, me_cur_buf(ed)->filename, sizeof(me_cur_buf(ed)->filename)); me_cur_buf(ed)->lang = me_buf_detect_lang(val); }
            break;
        case ME_PROMPT_GOTO_LINE:
            if (val[0]) { goto_row_internal(ed, atoi(val)); me_set_status(ed, "Line %d", atoi(val)); }
            break;
        case ME_PROMPT_SEARCH_FWD:
            if (val[0]) {
                me_strlcpy(ed->search_pat, val, sizeof(ed->search_pat));
                ed->last_search_dir = 1;
                int ml = 0;
                if (me_search(ed, val, 1, &ml) == 0) me_set_status(ed, "Found '%s'", val);
                else me_set_status(ed, "Not found: %s", val);
            }
            break;
        case ME_PROMPT_SEARCH_REV:
            if (val[0]) {
                me_strlcpy(ed->search_pat, val, sizeof(ed->search_pat));
                ed->last_search_dir = -1;
                int ml = 0;
                if (me_search(ed, val, -1, &ml) == 0) me_set_status(ed, "Found '%s'", val);
                else me_set_status(ed, "Not found: %s", val);
            }
            break;
        case ME_PROMPT_REPL_OLD:
            if (val[0]) {
                me_strlcpy(ed->prompt_aux, val, sizeof(ed->prompt_aux));
                me_strlcpy(ed->search_pat, val, sizeof(ed->search_pat));
                me_start_prompt(ed, ME_PROMPT_REPL_NEW, "With: ", ed->replace_pat);
            }
            break;
        case ME_PROMPT_REPL_NEW: {
            me_strlcpy(ed->replace_pat, val, sizeof(ed->replace_pat));
            int n = me_replace_all(ed, ed->prompt_aux, val);
            me_set_status(ed, "Replaced %d occurrence(s)", n);
            break;
        }
        case ME_PROMPT_QREPL_OLD:
            if (val[0]) {
                me_strlcpy(ed->qrepl_old, val, sizeof(ed->qrepl_old));
                me_strlcpy(ed->search_pat, val, sizeof(ed->search_pat));
                me_start_prompt(ed, ME_PROMPT_QREPL_NEW, "Query replace with: ", ed->replace_pat);
            }
            break;
        case ME_PROMPT_QREPL_NEW:
            me_strlcpy(ed->qrepl_new, val, sizeof(ed->qrepl_new));
            me_strlcpy(ed->replace_pat, val, sizeof(ed->replace_pat));
            ed->qrepl_count = 0;
            start_qreplace_step(ed);
            break;
        case ME_PROMPT_EXEC_CMD:
            if (val[0]) me_exec_cmd_name(ed, val, ed->arg_set ? ed->arg : 1);
            break;
        case ME_PROMPT_SHELL_CMD:
            if (val[0]) run_shell_to_buf(ed, val);
            break;
        case ME_PROMPT_APROPOS: {
            me_buf_t *ab = me_buf_create(ed, "*Apropos*");
            if (ab) {
                char out[4096];
                int pos = snprintf(out, sizeof(out), "Apropos '%s':\n", val);
                for (int i = 0; i < g_me_cmd_count && pos < (int)sizeof(out) - 120; i++) {
                    if (!val[0] || strcasestr(g_me_cmds[i].name, val) || strcasestr(g_me_cmds[i].desc, val)) {
                        pos += snprintf(out + pos, sizeof(out) - (size_t)pos, "  %-26s %-10s %s\n",
                                        g_me_cmds[i].name, g_me_cmds[i].binding, g_me_cmds[i].desc);
                    }
                }
                me_buf_load_from_mem(ab, out, pos);
                ab->modified = 0;
                me_win_switch_buf(ed, ab);
            }
            break;
        }
        default: break;
    }
}

static void prompt_tab_complete(me_ed_t *ed) {
    if (ed->prompt_kind == ME_PROMPT_EXEC_CMD) {
        for (int i = 0; i < g_me_cmd_count; i++) {
            if (strncasecmp(g_me_cmds[i].name, ed->prompt_buf, strlen(ed->prompt_buf)) == 0) {
                me_strlcpy(ed->prompt_buf, g_me_cmds[i].name, sizeof(ed->prompt_buf));
                ed->prompt_pos = (int)strlen(ed->prompt_buf);
                return;
            }
        }
    } else if (ed->prompt_kind == ME_PROMPT_SWITCH_BUF || ed->prompt_kind == ME_PROMPT_KILL_BUF) {
        for (int i = 0; i < ed->nbufs; i++) {
            if (strncasecmp(ed->bufs[i]->name, ed->prompt_buf, strlen(ed->prompt_buf)) == 0) {
                me_strlcpy(ed->prompt_buf, ed->bufs[i]->name, sizeof(ed->prompt_buf));
                ed->prompt_pos = (int)strlen(ed->prompt_buf);
                return;
            }
        }
    }
}

static int cmp_picker(const void *a, const void *b) {
    const me_picker_ent_t *ea = (const me_picker_ent_t *)a;
    const me_picker_ent_t *eb = (const me_picker_ent_t *)b;
    if (ea->is_dir != eb->is_dir) return eb->is_dir - ea->is_dir;
    return strcasecmp(ea->name, eb->name);
}

void me_picker_refresh(me_ed_t *ed) {
    ed->picker_count = 0;
    ed->picker_sel = 0;
    ed->picker_scroll = 0;
    DIR *d = opendir(ed->picker_dir);
    if (!d) return;
    if (strcmp(ed->picker_dir, "/") != 0 && ed->picker_count < ME_PICKER_MAX) {
        me_strlcpy(ed->picker_ents[ed->picker_count].name, "..", sizeof(ed->picker_ents[0].name));
        ed->picker_ents[ed->picker_count].is_dir = 1;
        ed->picker_ents[ed->picker_count].size = 0;
        ed->picker_count++;
    }
    struct dirent *de;
    while ((de = readdir(d)) != NULL && ed->picker_count < ME_PICKER_MAX) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char fp[MEMACS_MAX_PATH + 96];
        snprintf(fp, sizeof(fp), "%s/%s", ed->picker_dir, de->d_name);
        struct stat st;
        int is_d = 0;
        uint32_t sz = 0;
        if (stat(fp, &st) == 0) { is_d = S_ISDIR(st.st_mode); sz = (uint32_t)st.st_size; }
        me_strlcpy(ed->picker_ents[ed->picker_count].name, de->d_name, sizeof(ed->picker_ents[0].name));
        ed->picker_ents[ed->picker_count].is_dir = is_d;
        ed->picker_ents[ed->picker_count].size = sz;
        ed->picker_count++;
    }
    closedir(d);
    if (ed->picker_count > 1) qsort(ed->picker_ents, (size_t)ed->picker_count, sizeof(me_picker_ent_t), cmp_picker);
}

void me_open_picker(me_ed_t *ed, int mode, const char *dir) {
    ed->picker_active = 1;
    ed->picker_mode = mode;
    if (dir && dir[0]) me_resolve_path(dir, ed->picker_dir, sizeof(ed->picker_dir));
    me_picker_refresh(ed);
}

void me_picker_activate(me_ed_t *ed) {
    if (!ed->picker_active || ed->picker_sel < 0 || ed->picker_sel >= ed->picker_count) return;
    me_picker_ent_t *e = &ed->picker_ents[ed->picker_sel];
    char next[MEMACS_MAX_PATH];
    if (strcmp(e->name, "..") == 0) {
        me_strlcpy(next, ed->picker_dir, sizeof(next));
        char *sl = strrchr(next, '/');
        if (sl && sl != next) *sl = '\0';
        else strcpy(next, "/");
        me_strlcpy(ed->picker_dir, next, sizeof(ed->picker_dir));
        me_picker_refresh(ed);
        return;
    }
    if (strcmp(ed->picker_dir, "/") == 0) snprintf(next, sizeof(next), "/%s", e->name);
    else snprintf(next, sizeof(next), "%s/%s", ed->picker_dir, e->name);
    if (e->is_dir) {
        me_strlcpy(ed->picker_dir, next, sizeof(ed->picker_dir));
        me_picker_refresh(ed);
    } else {
        ed->picker_active = 0;
        if (ed->picker_mode == 1) {
            me_buf_insert_file(me_cur_buf(ed), next);
            me_win_sync_from_buf(me_cur_win(ed));
            me_set_status(ed, "Inserted %s", next);
        } else if (ed->picker_mode == 2) {
            me_buf_save_file(me_cur_buf(ed), next);
            me_set_status(ed, "Wrote %s", next);
        } else {
            cmd_open_file_direct(ed, next);
        }
    }
}

/* ==================== Key Dispatcher ==================== */
void me_handle_key(me_ed_t *ed, int key) {
    if (!ed) return;
    if (ed->macro_rec && !ed->macro_playing && ed->macro_len < MEMACS_MAX_MACRO) {
        /* Exclude C-x ) terminator from recorded macro */
        if (!(ed->prefix == ME_PFX_CTRLX && key == ')')) {
            ed->macro_keys[ed->macro_len++] = key;
        }
    }

    if (key == ME_KEY_CTRL('g')) {
        ed->prefix = ME_PFX_NONE;
        ed->arg = 1; ed->arg_set = 0;
        ed->prompt_kind = ME_PROMPT_NONE;
        ed->qrepl_active = 0;
        ed->picker_active = 0;
        ed->overlay = 0;
        ed->quit_confirm = 0;
        me_set_status(ed, "Aborted");
        return;
    }

    if (ed->overlay) {
        if (key == ME_KEY_ESC || key == 'q' || key == 'Q' || key == ME_KEY_RET || key == ' ') ed->overlay = 0;
        return;
    }

    if (ed->picker_active) {
        if (key == ME_KEY_ESC) ed->picker_active = 0;
        else if (key == ME_KEY_UP || key == ME_KEY_CTRL('p')) { if (ed->picker_sel > 0) ed->picker_sel--; }
        else if (key == ME_KEY_DOWN || key == ME_KEY_CTRL('n')) { if (ed->picker_sel + 1 < ed->picker_count) ed->picker_sel++; }
        else if (key == ME_KEY_RET) me_picker_activate(ed);
        else if (key == ME_KEY_TAB) { ed->picker_active = 0; cmd_find_file(ed, 1); }
        return;
    }

    if (ed->qrepl_active) {
        me_win_t *w = me_cur_win(ed);
        if (key == 'y' || key == 'Y' || key == ' ') {
            me_undo_save(w->buf);
            me_line_delete_bytes(w->dot_line, w->dot_col, ed->qrepl_match_len);
            if (ed->qrepl_new[0]) me_line_insert_bytes(w->dot_line, w->dot_col, ed->qrepl_new, (int)strlen(ed->qrepl_new));
            w->dot_col += (int)strlen(ed->qrepl_new);
            w->buf->modified = 1;
            ed->qrepl_count++;
            me_win_sync_to_buf(w);
            start_qreplace_step(ed);
        } else if (key == 'n' || key == 'N') {
            cmd_fwd_char(ed, 1);
            start_qreplace_step(ed);
        } else if (key == '!') {
            int n = me_replace_all(ed, ed->qrepl_old, ed->qrepl_new);
            ed->qrepl_count += n;
            ed->qrepl_active = 0;
            me_set_status(ed, "Query replace done (%d replaced)", ed->qrepl_count);
        } else if (key == 'q' || key == 'Q' || key == '.' || key == ME_KEY_ESC) {
            ed->qrepl_active = 0;
            me_set_status(ed, "Query replace stopped (%d replaced)", ed->qrepl_count);
        }
        return;
    }

    if (ed->prompt_kind != ME_PROMPT_NONE) {
        if (key == ME_KEY_ESC) { ed->prompt_kind = ME_PROMPT_NONE; me_set_status(ed, "Cancelled"); }
        else if (key == ME_KEY_RET || key == '\n') apply_prompt_submit(ed);
        else if (key == ME_KEY_TAB) prompt_tab_complete(ed);
        else if (key == ME_KEY_BS || key == 127) {
            if (ed->prompt_pos > 0) { ed->prompt_buf[--ed->prompt_pos] = '\0'; }
        } else if (key >= 32 && key < 127 && ed->prompt_pos < MEMACS_MAX_PROMPT - 1) {
            ed->prompt_buf[ed->prompt_pos++] = (char)key;
            ed->prompt_buf[ed->prompt_pos] = '\0';
        }
        return;
    }

    if (ed->prefix == ME_PFX_QUOTE) {
        ed->prefix = ME_PFX_NONE;
        if (key >= 0 && key < 128) insert_char_raw(ed, (char)key);
        return;
    }

    if (key != ME_KEY_CTRL('c')) ed->quit_confirm = 0;
    int arg = ed->arg_set ? ed->arg : 1;

    if (ed->prefix == ME_PFX_CTRLX) {
        ed->prefix = ME_PFX_NONE; ed->arg = 1; ed->arg_set = 0;
        switch (key) {
            case ME_KEY_CTRL('f'): cmd_find_file(ed, arg); break;
            case ME_KEY_CTRL('r'): cmd_read_file(ed, arg); break;
            case ME_KEY_CTRL('i'): cmd_insert_file(ed, arg); break;
            case ME_KEY_CTRL('s'): cmd_save_file(ed, arg); break;
            case ME_KEY_CTRL('w'): cmd_write_file(ed, arg); break;
            case 's': case 'S':    cmd_save_some(ed, arg); break;
            case ME_KEY_CTRL('c'): cmd_quit(ed, arg); break;
            case 'b': case 'B':    cmd_select_buffer(ed, arg); break;
            case ME_KEY_CTRL('b'): cmd_list_buffers(ed, arg); break;
            case 'x': case 'X':    cmd_next_buffer(ed, arg); break;
            case 'k': case 'K':    cmd_kill_buffer(ed, arg); break;
            case '2':              cmd_split_win(ed, arg); break;
            case '1':              cmd_only_win(ed, arg); break;
            case '0':              cmd_delete_win(ed, arg); break;
            case 'o': case 'O':    cmd_other_win(ed, arg); break;
            case 'p': case 'P':    cmd_prev_win(ed, arg); break;
            case '(':              cmd_begin_macro(ed, arg); break;
            case ')':              cmd_end_macro(ed, arg); break;
            case 'e': case 'E':    cmd_exec_macro(ed, arg); break;
            case '!':              cmd_shell_cmd(ed, arg); break;
            case '=':              cmd_buf_pos(ed, arg); break;
            case ME_KEY_CTRL('o'): cmd_del_blank_lines(ed, arg); break;
            case ME_KEY_CTRL('u'): cmd_case_upper(ed, arg); break;
            case ME_KEY_CTRL('l'): cmd_case_lower(ed, arg); break;
            case ME_KEY_CTRL('x'): cmd_swap_dot_mark(ed, arg); break;
            case 'u':              cmd_undo(ed, arg); break;
            default: me_set_status(ed, "Unbound C-x sequence"); break;
        }
        ed->last_was_kill = 0;
        ed->last_was_yank = 0;
        return;
    }

    if (ed->prefix == ME_PFX_META || (key & 0x2000)) {
        int mk = (key & 0x2000) ? (key & 0xFF) : key;
        ed->prefix = ME_PFX_NONE;
        if (mk >= '0' && mk <= '9') {
            ed->arg = ed->arg_set ? (ed->arg * 10 + (mk - '0')) : (mk - '0');
            ed->arg_set = 1;
            me_set_status(ed, "Arg: %d", ed->arg);
            return;
        }
        ed->arg = 1; ed->arg_set = 0;
        int is_yank_pop = 0;
        switch (mk) {
            case 'f': case 'F': cmd_fwd_word(ed, arg); break;
            case 'b': case 'B': cmd_back_word(ed, arg); break;
            case 'd': case 'D': cmd_del_fwd_word(ed, arg); break;
            case ME_KEY_BS: case 127: cmd_del_back_word(ed, arg); break;
            case 'v': case 'V': cmd_prev_page(ed, arg); break;
            case '<':           cmd_bof(ed, arg); break;
            case '>':           cmd_eof(ed, arg); break;
            case 'g': case 'G': cmd_goto_line(ed, arg); break;
            case 'p': case 'P': cmd_goto_bop(ed, arg); break;
            case 'n': case 'N': cmd_goto_eop(ed, arg); break;
            case ']':           cmd_match_fence(ed, arg); break;
            case 'w': case 'W': cmd_copy_region(ed, arg); break;
            case 'y': case 'Y': cmd_yank_pop(ed, arg); is_yank_pop = 1; break;
            case 'u': case 'U': cmd_upper_word(ed, arg); break;
            case 'l': case 'L': cmd_lower_word(ed, arg); break;
            case 'c': case 'C': cmd_cap_word(ed, arg); break;
            case 'q': case 'Q': cmd_fill_paragraph(ed, arg); break;
            case 'x': case 'X': cmd_exec_named(ed, arg); break;
            case 's': case 'S': cmd_hunt_fwd(ed, arg); break;
            case 'r':           cmd_hunt_rev(ed, arg); break;
            case 'R':           cmd_replace_string(ed, arg); break;
            case '%':           cmd_query_replace(ed, arg); break;
            case '.':           cmd_set_mark(ed, arg); break;
            default: me_set_status(ed, "Unbound M-%c", (mk >= 32 && mk < 127) ? mk : '?'); break;
        }
        ed->last_was_kill = 0;
        if (!is_yank_pop) ed->last_was_yank = 0;
        return;
    }

    int is_kill = 0, is_yank = 0;
    if (key == ME_KEY_CTRL('x')) { ed->prefix = ME_PFX_CTRLX; me_set_status(ed, "C-x-"); return; }
    if (key == ME_KEY_ESC)       { ed->prefix = ME_PFX_META;  me_set_status(ed, "M-"); return; }
    if (key == ME_KEY_CTRL('q')) { ed->prefix = ME_PFX_QUOTE; me_set_status(ed, "C-q-"); return; }
    if (key == ME_KEY_CTRL('u')) {
        ed->arg = ed->arg_set ? (ed->arg * 4) : 4;
        ed->arg_set = 1;
        me_set_status(ed, "C-u %d", ed->arg);
        return;
    }

    ed->arg = 1; ed->arg_set = 0;
    switch (key) {
        case ME_KEY_CTRL('f'): case ME_KEY_RIGHT: cmd_fwd_char(ed, arg); break;
        case ME_KEY_CTRL('b'): case ME_KEY_LEFT:  cmd_back_char(ed, arg); break;
        case ME_KEY_CTRL('n'): case ME_KEY_DOWN:  cmd_next_line(ed, arg); break;
        case ME_KEY_CTRL('p'): case ME_KEY_UP:    cmd_prev_line(ed, arg); break;
        case ME_KEY_CTRL('a'): case ME_KEY_HOME:  cmd_bol(ed, arg); break;
        case ME_KEY_CTRL('e'): case ME_KEY_END:   cmd_eol(ed, arg); break;
        case ME_KEY_CTRL('v'): case ME_KEY_PGDN:  cmd_next_page(ed, arg); break;
        case ME_KEY_PGUP:                         cmd_prev_page(ed, arg); break;
        case ME_KEY_CTRL('d'): case ME_KEY_DEL:   cmd_del_fwd(ed, arg); break;
        case ME_KEY_BS: case 127:                 cmd_del_back(ed, arg); break;
        case ME_KEY_CTRL('k'):                    cmd_kill_line(ed, arg); is_kill = 1; break;
        case ME_KEY_CTRL('w'):                    cmd_kill_region(ed, arg); break;
        case ME_KEY_CTRL('y'):                    cmd_yank(ed, arg); is_yank = 1; break;
        case ME_KEY_CTRL('o'):                    cmd_open_line(ed, arg); break;
        case ME_KEY_CTRL('t'):                    cmd_transpose(ed, arg); break;
        case ME_KEY_CTRL('j'):                    cmd_newline_indent(ed, arg); break;
        case ME_KEY_RET:                          cmd_newline(ed, arg); break;
        case ME_KEY_TAB:                          cmd_tab(ed, arg); break;
        case ME_KEY_CTRL('s'):                    cmd_search_fwd(ed, arg); break;
        case ME_KEY_CTRL('r'):                    cmd_search_rev(ed, arg); break;
        case 0:                                   cmd_set_mark(ed, arg); break; /* C-Space */
        case 31:                                  cmd_undo(ed, arg); break;     /* C-_ */
        case ME_KEY_F(1):                         cmd_describe_bindings(ed, 1); break;
        case ME_KEY_F(2):                         cmd_save_file(ed, 1); break;
        case ME_KEY_F(3):                         cmd_hunt_fwd(ed, 1); break;
        case ME_KEY_F(9):                         cmd_cycle_theme(ed, 1); break;
        case ME_KEY_F(10):                        cmd_quit(ed, 1); break;
        default:
            if (key >= 32 && key < 127) {
                if (arg == 1) {
                    me_undo_save(me_cur_buf(ed));
                } else {
                    me_undo_save(me_cur_buf(ed));
                }
                for (int i = 0; i < arg; i++) insert_char_raw(ed, (char)key);
            }
            break;
    }
    if (!is_kill) ed->last_was_kill = 0;
    if (!is_yank) ed->last_was_yank = 0;
}

/* ==================== ARexx Command Interface ==================== */
int me_handle_rexx_cmd(me_ed_t *ed, const char *cmd, char *res_out, size_t res_cap) {
    if (!ed || !cmd || !res_out || res_cap == 0) return 10;
    while (*cmd == ' ' || *cmd == '\t') cmd++;
    char verb[32];
    size_t vi = 0;
    while (*cmd && !isspace((unsigned char)*cmd) && vi + 1 < sizeof(verb)) {
        verb[vi++] = (char)toupper((unsigned char)*cmd++);
    }
    verb[vi] = '\0';
    while (*cmd == ' ' || *cmd == '\t') cmd++;

    if (strcmp(verb, "VERSION") == 0) {
        me_strlcpy(res_out, MEMACS_VERSION, res_cap);
        return 0;
    } else if (strcmp(verb, "QUIT") == 0) {
        ed->running = 0;
        me_strlcpy(res_out, "BYE", res_cap);
        return 0;
    } else if (strcmp(verb, "OPEN") == 0) {
        int rc = cmd_open_file_direct(ed, cmd);
        me_strlcpy(res_out, rc == 0 ? "OK" : "ERR", res_cap);
        return rc == 0 ? 0 : 10;
    } else if (strcmp(verb, "NEW") == 0) {
        me_buf_t *b = me_buf_create(ed, cmd[0] ? cmd : "untitled");
        if (b) me_win_switch_buf(ed, b);
        me_strlcpy(res_out, b ? b->name : "ERR", res_cap);
        return b ? 0 : 10;
    } else if (strcmp(verb, "SAVE") == 0) {
        int rc = me_buf_save_file(me_cur_buf(ed), cmd[0] ? cmd : NULL);
        me_strlcpy(res_out, rc == 0 ? "OK" : "ERR", res_cap);
        return rc == 0 ? 0 : 10;
    } else if (strcmp(verb, "INSERT") == 0) {
        me_buf_t *b = me_cur_buf(ed);
        me_undo_save(b);
        me_insert_text_at_dot(b, cmd, (int)strlen(cmd));
        me_win_sync_from_buf(me_cur_win(ed));
        me_strlcpy(res_out, "OK", res_cap);
        return 0;
    } else if (strcmp(verb, "GOTO") == 0) {
        goto_row_internal(ed, atoi(cmd));
        snprintf(res_out, res_cap, "%d", me_cur_win(ed)->dot_row + 1);
        return 0;
    } else if (strcmp(verb, "SEARCH") == 0) {
        int ml = 0;
        me_strlcpy(ed->search_pat, cmd, sizeof(ed->search_pat));
        int rc = me_search(ed, cmd, 1, &ml);
        snprintf(res_out, res_cap, "%d:%d", me_cur_win(ed)->dot_row + 1, me_cur_win(ed)->dot_col + 1);
        return rc == 0 ? 0 : 5;
    } else if (strcmp(verb, "REPLACE") == 0) {
        char o[128] = {0}, nw[128] = {0};
        if (sscanf(cmd, "%127s %127s", o, nw) >= 1) {
            int n = me_replace_all(ed, o, nw);
            snprintf(res_out, res_cap, "%d", n);
            return 0;
        }
        me_strlcpy(res_out, "ERR", res_cap);
        return 10;
    } else if (strcmp(verb, "COMMAND") == 0) {
        int rc = me_exec_cmd_name(ed, cmd, 1);
        me_strlcpy(res_out, ed->status_msg, res_cap);
        return rc == 0 ? 0 : 10;
    } else if (strcmp(verb, "BUFFER") == 0) {
        me_buf_t *b = me_buf_find(ed, cmd);
        if (b) { me_win_switch_buf(ed, b); me_strlcpy(res_out, b->name, res_cap); return 0; }
        me_strlcpy(res_out, "ERR", res_cap);
        return 10;
    } else if (strcmp(verb, "SPLIT") == 0) {
        me_win_split(ed); snprintf(res_out, res_cap, "%d", ed->nwins); return 0;
    } else if (strcmp(verb, "ONLY") == 0) {
        me_win_only(ed); me_strlcpy(res_out, "1", res_cap); return 0;
    } else if (strcmp(verb, "OTHER") == 0) {
        me_win_next(ed); snprintf(res_out, res_cap, "%d", ed->cur_win); return 0;
    } else if (strcmp(verb, "THEME") == 0) {
        ed->theme = atoi(cmd) & 3;
        me_strlcpy(res_out, g_me_themes[ed->theme].name, res_cap);
        return 0;
    } else if (strcmp(verb, "GETLINE") == 0) {
        me_strlcpy(res_out, me_cur_win(ed)->dot_line->text, res_cap);
        return 0;
    } else if (strcmp(verb, "GETINFO") == 0) {
        me_win_t *w = me_cur_win(ed);
        snprintf(res_out, res_cap, "buf=%s lines=%d line=%d col=%d wins=%d bufs=%d mod=%d",
                 w->buf->name, w->buf->line_count, w->dot_row + 1, w->dot_col + 1,
                 ed->nwins, ed->nbufs, w->buf->modified);
        return 0;
    }
    me_strlcpy(res_out, "ERR unknown", res_cap);
    return 10;
}

/* ==================== Built-in Self-Test (--self-test) ==================== */
int me_run_self_test(void) {
    int fails = 0;
    me_ed_t ed;
    me_ed_init(&ed);

    /* 1. Basic insert / newline / motion */
    const char *txt = "alpha beta\ngamma delta\n";
    for (const char *p = txt; *p; p++) me_handle_key(&ed, *p == '\n' ? ME_KEY_RET : *p);
    if (me_cur_buf(&ed)->line_count != 3) { printf("FAIL: line_count=%d\n", me_cur_buf(&ed)->line_count); fails++; }

    /* 2. Beginning-of-file + forward-word + kill-line + yank */
    me_handle_key(&ed, ME_KEY_META('<'));
    cmd_kill_line(&ed, 1);
    cmd_yank(&ed, 1);
    if (strcmp(me_cur_win(&ed)->dot_line->text, "alpha beta") != 0) {
        printf("FAIL: kill/yank='%s'\n", me_cur_win(&ed)->dot_line->text); fails++;
    }

    /* 3. Undo / Redo */
    me_handle_key(&ed, ME_KEY_META('<'));
    cmd_kill_line(&ed, 1);
    if (me_cur_win(&ed)->dot_line->len != 0) { printf("FAIL: kill did not clear\n"); fails++; }
    if (me_buf_undo(&ed) != 0 || strcmp(me_cur_win(&ed)->dot_line->text, "alpha beta") != 0) {
        printf("FAIL: undo='%s'\n", me_cur_win(&ed)->dot_line->text); fails++;
    }
    if (me_buf_redo(&ed) != 0 || me_cur_win(&ed)->dot_line->len != 0) {
        printf("FAIL: redo failed\n"); fails++;
    }
    me_buf_undo(&ed);

    /* 4. Literal & Regex search + Replace */
    me_handle_key(&ed, ME_KEY_META('<'));
    int ml = 0;
    if (me_search(&ed, "gamma", 1, &ml) != 0 || me_cur_win(&ed)->dot_row != 1) {
        printf("FAIL: literal search\n"); fails++;
    }
    me_cur_buf(&ed)->modes |= MD_MAGIC;
    me_handle_key(&ed, ME_KEY_META('<'));
    if (me_search(&ed, "g[a-z]+", 1, &ml) != 0 || ml != 5) {
        printf("FAIL: regex search ml=%d\n", ml); fails++;
    }
    me_cur_buf(&ed)->modes &= ~MD_MAGIC;
    me_handle_key(&ed, ME_KEY_META('<'));
    if (me_replace_all(&ed, "alpha", "omega") != 1) {
        printf("FAIL: replace_all\n"); fails++;
    }

    /* 5. Fence matching */
    me_buf_t *fb = me_buf_create(&ed, "*fence*");
    me_buf_load_from_mem(fb, "foo(a + (b * c))", 16);
    me_win_switch_buf(&ed, fb);
    me_cur_win(&ed)->dot_col = 3;
    if (cmd_match_fence(&ed, 1) != 0 || me_cur_win(&ed)->dot_col != 15) {
        printf("FAIL: match-fence col=%d\n", me_cur_win(&ed)->dot_col); fails++;
    }

    /* 6. Split windows & multi-buffer */
    if (me_win_split(&ed) != 0 || ed.nwins != 2) { printf("FAIL: split\n"); fails++; }
    me_win_next(&ed);
    me_win_switch_buf(&ed, ed.bufs[0]);
    if (me_win_only(&ed) != 0 || ed.nwins != 1) { printf("FAIL: only\n"); fails++; }

    /* 7. Fill paragraph */
    me_buf_t *pb = me_buf_create(&ed, "*para*");
    me_buf_load_from_mem(pb, "one two three four five six seven eight nine ten eleven twelve", 62);
    me_win_switch_buf(&ed, pb);
    ed.fillcol = 24;
    cmd_fill_paragraph(&ed, 1);
    if (pb->line_count < 3) { printf("FAIL: fill_paragraph lines=%d\n", pb->line_count); fails++; }

    /* 8. Keyboard macro */
    me_buf_t *mb = me_buf_create(&ed, "*macro*");
    me_win_switch_buf(&ed, mb);
    cmd_begin_macro(&ed, 1);
    me_handle_key(&ed, 'X');
    me_handle_key(&ed, 'Y');
    cmd_end_macro(&ed, 1);
    cmd_exec_macro(&ed, 2);
    if (strcmp(me_cur_win(&ed)->dot_line->text, "XYXYXY") != 0) {
        printf("FAIL: macro='%s'\n", me_cur_win(&ed)->dot_line->text); fails++;
    }

    /* 9. File save / reload round-trip */
    const char *tp = "/tmp/memacs_selftest.txt";
    if (me_buf_save_file(mb, tp) != 0) { printf("FAIL: save\n"); fails++; }
    me_buf_t *rb = me_buf_create(&ed, "*reload*");
    if (me_buf_read_file(rb, tp) != 0 || strcmp(rb->head->text, "XYXYXY") != 0) {
        printf("FAIL: reload\n"); fails++;
    }
    remove(tp);

    /* 10. Amiga path translation */
    char outp[128];
    me_resolve_path("SYS:Samples/readme.txt", outp, sizeof(outp));
    if (strcmp(outp, "/sys/Samples/readme.txt") != 0) {
        printf("FAIL: resolve_path='%s'\n", outp); fails++;
    }

    /* 11. Command count check */
    if (g_me_cmd_count < 70) { printf("FAIL: cmd_count=%d\n", g_me_cmd_count); fails++; }

    me_ed_free(&ed);
    if (fails == 0) {
        printf("[MEMACS-SELFTEST] PASS (11/11 suites, %d commands)\n", g_me_cmd_count);
        return 0;
    }
    printf("[MEMACS-SELFTEST] FAIL (%d errors)\n", fails);
    return 1;
}
