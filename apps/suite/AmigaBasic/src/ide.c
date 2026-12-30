#include "ide.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct IdeColors {
    uint8_t bg_desktop;
    uint8_t bg_toolbar;
    uint8_t bg_editor;
    uint8_t bg_gutter;
    uint8_t bg_curline;
    uint8_t bg_errline;
    uint8_t bg_console;
    uint8_t bg_status;
    uint8_t bg_titlebar;
    uint8_t border;
    uint8_t fg_text;
    uint8_t fg_title;
    uint8_t fg_dim;
    uint8_t fg_kw;
    uint8_t fg_str;
    uint8_t fg_num;
    uint8_t fg_comment;
    uint8_t fg_label;
    uint8_t fg_bp;
    uint8_t bg_btn;
    uint8_t fg_btn;
    uint8_t bg_dlg;
} IdeColors;

static IdeColors get_theme(int theme)
{
    IdeColors c;
    if (theme == IDE_THEME_WB31) {
        c.bg_desktop  = 27; c.bg_toolbar  = 14; c.bg_editor   = 1;
        c.bg_gutter   = 27; c.bg_curline  = 14; c.bg_errline  = 25;
        c.bg_console  = 1;  c.bg_status   = 27; c.bg_titlebar = 29;
        c.border      = 2;  c.fg_text     = 2;  c.fg_title    = 1;
        c.fg_dim      = 28; c.fg_kw       = 29; c.fg_str      = 5;
        c.fg_num      = 3;  c.fg_comment  = 28; c.fg_label    = 8;
        c.fg_bp       = 4;  c.bg_btn      = 14; c.fg_btn      = 2;
        c.bg_dlg      = 27;
    } else if (theme == IDE_THEME_DARK) {
        c.bg_desktop  = 16; c.bg_toolbar  = 17; c.bg_editor   = 19;
        c.bg_gutter   = 16; c.bg_curline  = 17; c.bg_errline  = 4;
        c.bg_console  = 19; c.bg_status   = 17; c.bg_titlebar = 26;
        c.border      = 18; c.fg_text     = 20; c.fg_title    = 1;
        c.fg_dim      = 24; c.fg_kw       = 21; c.fg_str      = 22;
        c.fg_num      = 23; c.fg_comment  = 24; c.fg_label    = 9;
        c.fg_bp       = 25; c.bg_btn      = 18; c.fg_btn      = 20;
        c.bg_dlg      = 16;
    } else {
        /* Classic AmigaBASIC Blue */
        c.bg_desktop  = 30; c.bg_toolbar  = 29; c.bg_editor   = 0;
        c.bg_gutter   = 30; c.bg_curline  = 31; c.bg_errline  = 4;
        c.bg_console  = 30; c.bg_status   = 29; c.bg_titlebar = 1;
        c.border      = 1;  c.fg_text     = 1;  c.fg_title    = 29;
        c.fg_dim      = 14; c.fg_kw       = 7;  c.fg_str      = 13;
        c.fg_num      = 3;  c.fg_comment  = 14; c.fg_label    = 9;
        c.fg_bp       = 4;  c.bg_btn      = 29; c.fg_btn      = 1;
        c.bg_dlg      = 29;
    }
    return c;
}

static const char * const ide_keywords[] = {
    "SUB", "FUNCTION", "END", "EXIT", "CALL", "STATIC", "SHARED", "DECLARE",
    "CONST", "DIM", "REDIM", "ERASE", "COMMON", "OPTION", "BASE", "AS",
    "DEFINT", "DEFLNG", "DEFSNG", "DEFDBL", "DEFSTR", "DEF", "FN",
    "IF", "THEN", "ELSE", "ELSEIF", "SELECT", "CASE", "IS", "TO",
    "FOR", "NEXT", "STEP", "WHILE", "WEND", "DO", "LOOP", "UNTIL",
    "GOTO", "GOSUB", "RETURN", "ON", "ERROR", "RESUME", "STOP", "CONT",
    "PRINT", "LPRINT", "USING", "INPUT", "LINE", "READ", "DATA", "RESTORE",
    "LET", "SWAP", "REM", "CLS", "LOCATE", "COLOR", "PALETTE", "SCREEN",
    "WINDOW", "OPEN", "CLOSE", "OUTPUT", "APPEND", "RANDOM", "FIELD",
    "LSET", "RSET", "GET", "PUT", "WRITE", "KILL", "NAME", "FILES", "CHDIR",
    "PSET", "PRESET", "CIRCLE", "PAINT", "AREA", "AREAFILL", "PATTERN",
    "SCROLL", "OBJECT", "SOUND", "WAVE", "BEEP", "SAY", "LIBRARY",
    "POKE", "POKEW", "POKEL", "SYSTEM", "RUN", "NEW", "LOAD", "SAVE", "MERGE",
    "LIST", "TRON", "TROFF", "RANDOMIZE", "CLEAR", "HELP", "AND", "OR", "XOR",
    "NOT", "MOD", "EQV", "IMP", NULL
};

static int is_basic_kw(const char *word, size_t len)
{
    int i;
    char up[32];
    if (len == 0 || len >= sizeof(up)) return 0;
    for (i = 0; i < (int)len; ++i) up[i] = (char)toupper((unsigned char)word[i]);
    up[len] = '\0';
    for (i = 0; ide_keywords[i]; ++i) {
        if (strcmp(up, ide_keywords[i]) == 0) return 1;
    }
    return 0;
}

static void ide_out_hook(void *ctx, const char *text, size_t len)
{
    IdeState *ide = (IdeState *)ctx;
    ide_console_append(ide, text, len);
}

static void ide_layout(IdeState *ide)
{
    if (!ide || !ide->gfx) return;
    ide->toolbar_h = 18;
    ide->status_h = 14;
    ide->split_y = ide->toolbar_h + ((ide->gfx->height - ide->toolbar_h - ide->status_h) * 62) / 100;
}

void ide_init_state(IdeState *ide, AbState *st, GfxContext *g)
{
    memset(ide, 0, sizeof(*ide));
    ide->ab = st;
    ide->gfx = g;
    ide->running = 1;
    ide->theme = IDE_THEME_CLASSIC;
    ide->err_line = -1;
    ab_sys_getcwd(ide->dlg_dir, sizeof(ide->dlg_dir));
    gh_config_init(&ide->gh_cfg, "");
    gh_config_load(&ide->gh_cfg, "AmigaBasic_github.cfg");
    snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "Not connected");
    ide_layout(ide);
    if (st->line_count == 0) {
        ab_prog_append_line(st, "");
    }
    ide_sync_edit_buf_from_line(ide);
    ide_console_append(ide, "AmigaBasic 1.0 (Amiga 68060 RTG/AGA)\nOk\n", 40);
}

void ide_console_append(IdeState *ide, const char *text, size_t len)
{
    size_t i;
    if (!ide || !text) return;
    if (ide->console_count == 0) {
        ide->console_lines[0][0] = '\0';
        ide->console_count = 1;
    }
    for (i = 0; i < len; ++i) {
        char ch = text[i];
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (ide->console_count < IDE_CONSOLE_LINES) {
                ide->console_lines[ide->console_count][0] = '\0';
                ide->console_count++;
            } else {
                memmove(ide->console_lines[0], ide->console_lines[1],
                        (IDE_CONSOLE_LINES - 1) * sizeof(ide->console_lines[0]));
                ide->console_lines[IDE_CONSOLE_LINES - 1][0] = '\0';
            }
        } else {
            char *dst = ide->console_lines[ide->console_count - 1];
            size_t dl = strlen(dst);
            if (dl < sizeof(ide->console_lines[0]) - 2) {
                dst[dl] = ch;
                dst[dl + 1] = '\0';
            }
        }
    }
}

void ide_sync_edit_buf_from_line(IdeState *ide)
{
    if (!ide || !ide->ab) return;
    if (ide->ab->line_count == 0) {
        ide->edit_buf[0] = '\0';
        ide->cur_line = 0;
        ide->cur_col = 0;
        ide->edit_dirty = 0;
        return;
    }
    if (ide->cur_line < 0) ide->cur_line = 0;
    if (ide->cur_line >= (int)ide->ab->line_count) ide->cur_line = (int)ide->ab->line_count - 1;
    snprintf(ide->edit_buf, sizeof(ide->edit_buf), "%s",
             ide->ab->lines[ide->cur_line].text ? ide->ab->lines[ide->cur_line].text : "");
    {
        int len = (int)strlen(ide->edit_buf);
        if (ide->cur_col > len) ide->cur_col = len;
        if (ide->cur_col < 0) ide->cur_col = 0;
    }
    ide->edit_dirty = 0;
}

void ide_commit_edit_buf(IdeState *ide)
{
    if (!ide || !ide->ab || !ide->edit_dirty) return;
    if (ide->cur_line >= 0 && ide->cur_line < (int)ide->ab->line_count) {
        ab_prog_set_line_at(ide->ab, (size_t)ide->cur_line, ide->edit_buf);
    } else {
        ab_prog_append_line(ide->ab, ide->edit_buf);
    }
    ide->edit_dirty = 0;
}

static void dir_collect_cb(void *ctx, const char *name, int is_dir, uint32_t size)
{
    IdeState *ide = (IdeState *)ctx;
    if (ide->dir_count >= IDE_MAX_DIR_ITEMS) return;
    snprintf(ide->dir_items[ide->dir_count].name,
             sizeof(ide->dir_items[ide->dir_count].name), "%s", name);
    ide->dir_items[ide->dir_count].is_dir = is_dir;
    ide->dir_items[ide->dir_count].size = size;
    ide->dir_count++;
}

static void ide_open_dialog(IdeState *ide, IdeDialog dlg)
{
    ide_commit_edit_buf(ide);
    ide->dialog = dlg;
    ide->dlg_input[0] = '\0';
    ide->dlg_pos = 0;
    if (dlg == IDE_DLG_OPEN || dlg == IDE_DLG_SAVE) {
        ide->dir_count = 0;
        ide->dir_sel = 0;
        ab_sys_list_dir(ide->dlg_dir, dir_collect_cb, ide);
        if (dlg == IDE_DLG_SAVE && ide->ab->current_file[0]) {
            snprintf(ide->dlg_input, sizeof(ide->dlg_input), "%.255s", ide->ab->current_file);
            ide->dlg_pos = (int)strlen(ide->dlg_input);
        }
    } else if (dlg == IDE_DLG_FIND && ide->last_find[0]) {
        snprintf(ide->dlg_input, sizeof(ide->dlg_input), "%s", ide->last_find);
        ide->dlg_pos = (int)strlen(ide->dlg_input);
    }
}

static void draw_basic_line(GfxContext *g, int x, int y, const char *s, int max_chars,
                            int scroll_col, const IdeColors *c)
{
    int col = 0;
    const char *p = s ? s : "";
    int drawn = 0;
    int first_token = 1;

    while (*p && drawn < max_chars) {
        uint8_t fg = c->fg_text;
        const char *tok_start = p;
        size_t tok_len = 0;

        if (*p == '\'') {
            fg = c->fg_comment;
            tok_len = strlen(p);
        } else if (*p == '"') {
            fg = c->fg_str;
            p++;
            while (*p && *p != '"') p++;
            if (*p == '"') p++;
            tok_len = (size_t)(p - tok_start);
            p = tok_start;
        } else if (isdigit((unsigned char)*p) || (*p == '&' && p[1] && strchr("HhOoBb", p[1]))) {
            fg = c->fg_num;
            if (*p == '&') p += 2;
            while (isalnum((unsigned char)*p) || *p == '.') p++;
            tok_len = (size_t)(p - tok_start);
            p = tok_start;
        } else if (isalpha((unsigned char)*p) || *p == '_') {
            while (isalnum((unsigned char)*p) || *p == '_' || *p == '.' ||
                   *p == '$' || *p == '%' || *p == '&' || *p == '!' || *p == '#') p++;
            tok_len = (size_t)(p - tok_start);
            if (first_token && *p == ':') {
                tok_len++;
                fg = c->fg_label;
            } else if (ab_str_nicmp(tok_start, "REM", 3) == 0 && tok_len == 3) {
                fg = c->fg_comment;
                tok_len = strlen(tok_start);
            } else if (is_basic_kw(tok_start, tok_len)) {
                fg = c->fg_kw;
            }
            first_token = 0;
            p = tok_start;
        } else {
            tok_len = 1;
            if (!isspace((unsigned char)*p)) first_token = 0;
        }

        {
            size_t i;
            for (i = 0; i < tok_len; ++i) {
                if (col >= scroll_col && drawn < max_chars) {
                    gfx_draw_char_raw(g, x + drawn * 8, y, (unsigned char)tok_start[i], fg, 0, 0);
                    drawn++;
                }
                col++;
            }
        }
        p += tok_len;
    }
}

static void draw_toolbar(IdeState *ide, const IdeColors *c)
{
    static const char * const labels[] = {
        "New", "Open", "Save", "Run", "Step", "Stop", "Find", "Vars", "Out", "GitHub", "Help"
    };
    GfxContext *g = ide->gfx;
    int i, x = 4;
    gfx_fill_rect_raw(g, 0, 0, g->width, ide->toolbar_h, c->bg_toolbar);
    gfx_hline_raw(g, 0, ide->toolbar_h - 1, g->width, c->border);
    for (i = 0; i < 11; ++i) {
        int bw = (int)strlen(labels[i]) * 8 + 8;
        if (x + bw >= g->width - 2) break;
        gfx_fill_rect_raw(g, x, 2, bw, ide->toolbar_h - 5, c->bg_btn);
        gfx_rect_raw(g, x, 2, bw, ide->toolbar_h - 5, c->border);
        gfx_draw_text_raw(g, x + 4, 4, labels[i], c->fg_btn, 0, 0);
        x += bw + 3;
    }
}

static void ide_help_refresh(IdeState *ide)
{
    ide->help_count = help_filter((HelpCategory)ide->help_cat, ide->help_query,
                                  ide->help_matches, HELP_MAX_RESULTS);
    if (ide->help_sel >= ide->help_count) ide->help_sel = ide->help_count > 0 ? ide->help_count - 1 : 0;
    if (ide->help_sel < 0) ide->help_sel = 0;
    if (ide->help_scroll > ide->help_sel) ide->help_scroll = ide->help_sel;
    if (ide->help_scroll < 0) ide->help_scroll = 0;
}

static void ide_help_open(IdeState *ide, int use_cursor_word)
{
    char word[64];
    int idx = -1, i;
    ide_commit_edit_buf(ide);
    ide->help_cat = HELP_CAT_ALL;
    ide->help_query[0] = '\0';
    ide->help_sel = 0;
    ide->help_scroll = 0;
    if (use_cursor_word) {
        if (ide->focus_console) {
            help_extract_word_at(ide->cmd_buf, ide->cmd_pos, word, sizeof(word));
        } else {
            help_extract_word_at(ide->edit_buf, ide->cur_col, word, sizeof(word));
        }
        if (word[0]) {
            idx = help_find_topic(word);
            if (idx < 0) {
                snprintf(ide->help_query, sizeof(ide->help_query), "%.63s", word);
            }
        }
    }
    ide_help_refresh(ide);
    if (idx >= 0) {
        for (i = 0; i < ide->help_count; ++i) {
            if (ide->help_matches[i] == idx) {
                ide->help_sel = i;
                break;
            }
        }
        if (ide->help_sel > 3) ide->help_scroll = ide->help_sel - 3;
    }
    ide->dialog = IDE_DLG_HELP;
}

static int draw_wrapped_text(GfxContext *g, int x, int y, int max_cols, int max_y,
                             const char *text, uint8_t fg)
{
    const char *p = text ? text : "";
    char line[128];
    if (max_cols < 8) max_cols = 8;
    if (max_cols >= (int)sizeof(line)) max_cols = (int)sizeof(line) - 1;
    while (*p && y + 9 <= max_y) {
        int len = 0, last_sp = -1;
        while (p[len] && p[len] != '\n' && len < max_cols) {
            if (p[len] == ' ') last_sp = len;
            len++;
        }
        if (p[len] && p[len] != '\n' && last_sp > 0) len = last_sp;
        memcpy(line, p, (size_t)len);
        line[len] = '\0';
        gfx_draw_text_raw(g, x, y, line, fg, 0, 0);
        y += 10;
        p += len;
        if (*p == '\n') p++;
        else while (*p == ' ') p++;
    }
    return y;
}

static void help_dlg_geom(const GfxContext *g, int *dx, int *dy, int *dw, int *dh,
                          int *list_w, int *list_top, int *rows)
{
    *dw = g->width >= 600 ? 584 : g->width - 16;
    *dh = g->height >= 400 ? 380 : g->height - 24;
    if (*dw < 240) *dw = g->width - 8;
    if (*dh < 160) *dh = g->height - 8;
    *dx = (g->width - *dw) / 2;
    *dy = (g->height - *dh) / 2;
    *list_w = 164;
    *list_top = *dy + 36;
    *rows = (*dh - 54) / 10;
    if (*rows < 4) *rows = 4;
}

static void draw_dialog(IdeState *ide, const IdeColors *c)
{
    GfxContext *g = ide->gfx;
    int dw = g->width - 80;
    int dh = g->height - 80;
    int dx, dy, i;
    char title[80];

    if (ide->dialog == IDE_DLG_HELP) {
        int list_w, list_top, rows;
        help_dlg_geom(g, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
    } else {
        if (dw > 480) dw = 480;
        if (dh > 260) dh = 260;
        dx = (g->width - dw) / 2;
        dy = (g->height - dh) / 2;
    }

    gfx_fill_rect_raw(g, dx + 3, dy + 3, dw, dh, 2);
    gfx_fill_rect_raw(g, dx, dy, dw, dh, c->bg_dlg);
    gfx_rect_raw(g, dx, dy, dw, dh, c->border);
    gfx_fill_rect_raw(g, dx + 1, dy + 1, dw - 2, 12, c->bg_titlebar);

    switch (ide->dialog) {
    case IDE_DLG_OPEN:      snprintf(title, sizeof(title), "Open BASIC Program"); break;
    case IDE_DLG_SAVE:      snprintf(title, sizeof(title), "Save BASIC Program As"); break;
    case IDE_DLG_FIND:      snprintf(title, sizeof(title), "Find Text"); break;
    case IDE_DLG_VARS:      snprintf(title, sizeof(title), "Variables Watch"); break;
    case IDE_DLG_HELP:      snprintf(title, sizeof(title), "AmigaBasic Online Help (%d/%d)", ide->help_count, help_count()); break;
    case IDE_DLG_ABOUT:     snprintf(title, sizeof(title), "About AmigaBasic 1.0"); break;
    case IDE_DLG_GH_CFG:    snprintf(title, sizeof(title), "GitHub Configuration"); break;
    case IDE_DLG_GH_BROWSE: snprintf(title, sizeof(title), "GitHub Browse / Pull"); break;
    case IDE_DLG_GH_PUSH:   snprintf(title, sizeof(title), "GitHub Push / Commit"); break;
    default: title[0] = '\0'; break;
    }
    gfx_draw_text_raw(g, dx + 6, dy + 3, title, c->fg_title, 0, 0);

    if (ide->dialog == IDE_DLG_OPEN || ide->dialog == IDE_DLG_SAVE) {
        int rows = (dh - 56) / 10;
        gfx_draw_text_raw(g, dx + 8, dy + 18, "Name:", c->fg_text, 0, 0);
        gfx_fill_rect_raw(g, dx + 52, dy + 16, dw - 62, 12, c->bg_editor);
        gfx_rect_raw(g, dx + 52, dy + 16, dw - 62, 12, c->border);
        gfx_draw_text_raw(g, dx + 55, dy + 18, ide->dlg_input, c->fg_text, 0, 0);
        for (i = 0; i < rows && i < ide->dir_count; ++i) {
            int yy = dy + 34 + i * 10;
            char line[80];
            if (i == ide->dir_sel) gfx_fill_rect_raw(g, dx + 6, yy - 1, dw - 12, 10, c->bg_curline);
            snprintf(line, sizeof(line), "%s%s",
                     ide->dir_items[i].is_dir ? "[DIR] " : "      ",
                     ide->dir_items[i].name);
            gfx_draw_text_raw(g, dx + 8, yy, line, c->fg_text, 0, 0);
        }
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Enter: Confirm   Up/Dn: Select   Esc: Cancel", c->fg_dim, 0, 0);
    } else if (ide->dialog == IDE_DLG_FIND) {
        gfx_draw_text_raw(g, dx + 8, dy + 28, "Search:", c->fg_text, 0, 0);
        gfx_fill_rect_raw(g, dx + 68, dy + 26, dw - 80, 12, c->bg_editor);
        gfx_rect_raw(g, dx + 68, dy + 26, dw - 80, 12, c->border);
        gfx_draw_text_raw(g, dx + 71, dy + 28, ide->dlg_input, c->fg_text, 0, 0);
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Enter: Find   Esc: Cancel", c->fg_dim, 0, 0);
    } else if (ide->dialog == IDE_DLG_VARS) {
        AbVar *v = ide->ab->globals;
        int row = 0, maxr = (dh - 38) / 10;
        while (v && row < maxr) {
            char line[96];
            if (v->is_array) {
                snprintf(line, sizeof(line), "%s()  [%lu elems]", v->name, (unsigned long)v->total_elems);
            } else if (v->type == AB_TYPE_STR) {
                snprintf(line, sizeof(line), "%s = \"%.*s\"", v->name,
                         v->scalar.s.len > 30 ? 30 : v->scalar.s.len,
                         v->scalar.s.data ? v->scalar.s.data : "");
            } else if (v->type == AB_TYPE_INT) {
                snprintf(line, sizeof(line), "%s = %d", v->name, (int)v->scalar.i);
            } else if (v->type == AB_TYPE_LNG) {
                snprintf(line, sizeof(line), "%s = %ld", v->name, (long)v->scalar.l);
            } else if (v->type == AB_TYPE_SNG) {
                snprintf(line, sizeof(line), "%s = %g", v->name, (double)v->scalar.f);
            } else {
                snprintf(line, sizeof(line), "%s = %.10g", v->name, v->scalar.d);
            }
            gfx_draw_text_raw(g, dx + 10, dy + 18 + row * 10, line, c->fg_text, 0, 0);
            v = v->next;
            row++;
        }
        if (row == 0) gfx_draw_text_raw(g, dx + 10, dy + 22, "(no variables defined)", c->fg_dim, 0, 0);
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Press Esc or Enter to close", c->fg_dim, 0, 0);
    } else if (ide->dialog == IDE_DLG_HELP) {
        int list_w, list_top, rows, det_x, det_w, max_cols, max_y;
        char cat_lbl[32];
        help_dlg_geom(g, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
        det_x = dx + list_w + 14;
        det_w = dw - list_w - 22;
        max_cols = det_w / 8;
        max_y = dy + dh - 16;

        /* Category pill */
        snprintf(cat_lbl, sizeof(cat_lbl), "Cat: %s", help_category_short((HelpCategory)ide->help_cat));
        gfx_fill_rect_raw(g, dx + 6, dy + 16, 126, 14, c->bg_btn);
        gfx_rect_raw(g, dx + 6, dy + 16, 126, 14, c->border);
        gfx_draw_text_raw(g, dx + 11, dy + 19, cat_lbl, c->fg_kw, 0, 0);

        /* Search box */
        gfx_draw_text_raw(g, dx + 140, dy + 19, "Search:", c->fg_text, 0, 0);
        gfx_fill_rect_raw(g, dx + 198, dy + 16, dw - 206, 14, c->bg_editor);
        gfx_rect_raw(g, dx + 198, dy + 16, dw - 206, 14, c->border);
        gfx_draw_text_raw(g, dx + 202, dy + 19, ide->help_query, c->fg_text, 0, 0);

        /* Left scrollable topic list */
        gfx_fill_rect_raw(g, dx + 6, list_top - 2, list_w, dh - 52, c->bg_editor);
        gfx_rect_raw(g, dx + 6, list_top - 2, list_w, dh - 52, c->border);
        if (ide->help_sel < ide->help_scroll) ide->help_scroll = ide->help_sel;
        if (ide->help_sel >= ide->help_scroll + rows) ide->help_scroll = ide->help_sel - rows + 1;
        if (ide->help_scroll < 0) ide->help_scroll = 0;

        for (i = 0; i < rows && ide->help_scroll + i < ide->help_count; ++i) {
            int idx = ide->help_scroll + i;
            const HelpEntry *e = help_get(ide->help_matches[idx]);
            int yy = list_top + i * 10;
            char item[24];
            if (!e) continue;
            if (idx == ide->help_sel) {
                gfx_fill_rect_raw(g, dx + 7, yy - 1, list_w - 2, 10, c->bg_curline);
            }
            snprintf(item, sizeof(item), "%.19s", e->name);
            gfx_draw_text_raw(g, dx + 10, yy, item,
                              idx == ide->help_sel ? c->fg_kw : c->fg_text, 0, 0);
        }
        if (ide->help_count == 0) {
            gfx_draw_text_raw(g, dx + 12, list_top + 6, "(no matches)", c->fg_dim, 0, 0);
        }

        /* Right detail pane */
        gfx_fill_rect_raw(g, det_x - 4, list_top - 2, det_w + 6, dh - 52, c->bg_editor);
        gfx_rect_raw(g, det_x - 4, list_top - 2, det_w + 6, dh - 52, c->border);
        if (ide->help_count > 0 && ide->help_sel >= 0 && ide->help_sel < ide->help_count) {
            const HelpEntry *e = help_get(ide->help_matches[ide->help_sel]);
            if (e) {
                int y = list_top + 2;
                char hdr[96];
                snprintf(hdr, sizeof(hdr), "%s  [%s / %s]",
                         e->name, e->kind, help_category_short(e->cat));
                y = draw_wrapped_text(g, det_x, y, max_cols, max_y, hdr, c->fg_kw);
                y += 3;
                if (y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Syntax:", c->fg_dim, 0, 0);
                    y += 10;
                    y = draw_wrapped_text(g, det_x, y, max_cols, max_y, e->syntax, c->fg_num);
                    y += 3;
                }
                if (y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Description:", c->fg_dim, 0, 0);
                    y += 10;
                    y = draw_wrapped_text(g, det_x, y, max_cols, max_y, e->summary, c->fg_text);
                    y += 3;
                }
                if (e->details && e->details[0] && y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Notes:", c->fg_dim, 0, 0);
                    y += 10;
                    y = draw_wrapped_text(g, det_x, y, max_cols, max_y, e->details, c->fg_text);
                    y += 3;
                }
                if (e->example && e->example[0] && y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Example:", c->fg_dim, 0, 0);
                    y += 10;
                    draw_wrapped_text(g, det_x, y, max_cols, max_y, e->example, c->fg_str);
                }
            }
        }
        gfx_draw_text_raw(g, dx + 8, dy + dh - 13,
                          "Up/Dn/Pg:Nav  Tab/L/R:Cat  Type:Search  Enter:To Ok  Esc:Close",
                          c->fg_dim, 0, 0);
    } else if (ide->dialog == IDE_DLG_ABOUT) {
        gfx_draw_text_raw(g, dx + 12, dy + 26, "AmigaBasic 1.0 (MC68060 + FPU)", c->fg_kw, 0, 0);
        gfx_draw_text_raw(g, dx + 12, dy + 42, "Microsoft AmigaBASIC (1985) +", c->fg_text, 0, 0);
        gfx_draw_text_raw(g, dx + 12, dy + 54, "HiSoft BASIC Professional Extensions", c->fg_text, 0, 0);
        gfx_draw_text_raw(g, dx + 12, dy + 72, "RTG/AGA + AHI + Narrator + GitHub", c->fg_dim, 0, 0);
        gfx_draw_text_raw(g, dx + 12, dy + 86, "IEEE 754 68060-safe math engine", c->fg_dim, 0, 0);
        gfx_draw_text_raw(g, dx + 12, dy + 102, "Mode:", c->fg_dim, 0, 0);
        gfx_draw_text_raw(g, dx + 60, dy + 102, g->mode_desc, c->fg_num, 0, 0);
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Press Esc or Enter to close", c->fg_dim, 0, 0);
    } else if (ide->dialog == IDE_DLG_GH_CFG) {
        static const char * const flabels[4] = { "Repo (o/r):", "Branch:", "Path:", "Token(PAT):" };
        char masked[160];
        for (i = 0; i < 4; ++i) {
            int yy = dy + 28 + i * 28;
            const char *val = "";
            if (i == 0) val = ide->gh_cfg.repo;
            else if (i == 1) val = ide->gh_cfg.branch;
            else if (i == 2) val = ide->gh_cfg.remote_path;
            else {
                size_t tl = strlen(ide->gh_cfg.token), k;
                if (tl >= sizeof(masked)) tl = sizeof(masked) - 1;
                for (k = 0; k < tl; ++k) masked[k] = '*';
                masked[tl] = '\0';
                val = masked;
            }
            gfx_draw_text_raw(g, dx + 10, yy + 2, flabels[i], c->fg_text, 0, 0);
            gfx_fill_rect_raw(g, dx + 106, yy, dw - 118, 13, c->bg_editor);
            gfx_rect_raw(g, dx + 106, yy, dw - 118, 13,
                         i == ide->gh_field ? c->fg_kw : c->border);
            gfx_draw_text_raw(g, dx + 110, yy + 2, val, c->fg_text, 0, 0);
        }
        gfx_draw_text_raw(g, dx + 10, dy + 148, ide->gh_status_msg, c->fg_dim, 0, 0);
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Tab/Up/Dn: Field   Enter: Save   Esc: Cancel", c->fg_dim, 0, 0);
    } else if (ide->dialog == IDE_DLG_GH_BROWSE) {
        int rows = (dh - 50) / 10;
        char hdr[160];
        int total = ide->gh_count + (ide->gh_dir[0] ? 1 : 0);
        snprintf(hdr, sizeof(hdr), "%.30s @ %.12s / %.24s",
                 ide->gh_cfg.repo[0] ? ide->gh_cfg.repo : "(no repo)",
                 ide->gh_cfg.branch, ide->gh_dir);
        gfx_draw_text_raw(g, dx + 8, dy + 18, hdr, c->fg_kw, 0, 0);
        for (i = 0; i < rows && i < total; ++i) {
            int yy = dy + 32 + i * 10;
            char line[120];
            if (i == ide->gh_sel) gfx_fill_rect_raw(g, dx + 6, yy - 1, dw - 12, 10, c->bg_curline);
            if (ide->gh_dir[0] && i == 0) {
                snprintf(line, sizeof(line), "[DIR] ..");
            } else {
                int idx = ide->gh_dir[0] ? (i - 1) : i;
                snprintf(line, sizeof(line), "%s%s",
                         ide->gh_items[idx].is_dir ? "[DIR] " : "      ",
                         ide->gh_items[idx].name);
            }
            gfx_draw_text_raw(g, dx + 8, yy, line, c->fg_text, 0, 0);
        }
        if (total == 0) {
            gfx_draw_text_raw(g, dx + 10, dy + 40, "(empty or press C to Configure)", c->fg_dim, 0, 0);
        }
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Enter: Open/Pull  Up/Dn: Move  C: Cfg  Esc: Close", c->fg_dim, 0, 0);
    } else if (ide->dialog == IDE_DLG_GH_PUSH) {
        gfx_draw_text_raw(g, dx + 10, dy + 30, "Remote Path:", c->fg_text, 0, 0);
        gfx_fill_rect_raw(g, dx + 114, dy + 28, dw - 126, 13, c->bg_editor);
        gfx_rect_raw(g, dx + 114, dy + 28, dw - 126, 13,
                     ide->gh_field == 0 ? c->fg_kw : c->border);
        gfx_draw_text_raw(g, dx + 118, dy + 30, ide->gh_push_path, c->fg_text, 0, 0);

        gfx_draw_text_raw(g, dx + 10, dy + 60, "Commit Msg:", c->fg_text, 0, 0);
        gfx_fill_rect_raw(g, dx + 114, dy + 58, dw - 126, 13, c->bg_editor);
        gfx_rect_raw(g, dx + 114, dy + 58, dw - 126, 13,
                     ide->gh_field == 1 ? c->fg_kw : c->border);
        gfx_draw_text_raw(g, dx + 118, dy + 60, ide->gh_commit_msg, c->fg_text, 0, 0);

        gfx_draw_text_raw(g, dx + 10, dy + 94, ide->gh_status_msg, c->fg_dim, 0, 0);
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Tab: Field   Enter: Commit & Push   Esc: Cancel", c->fg_dim, 0, 0);
    }
}

void ide_render(IdeState *ide)
{
    GfxContext *g;
    IdeColors c;
    int ed_top, ed_h, ed_rows, gutter_w, max_cols;
    int con_top, con_h, con_rows, i;
    char status[160];

    if (!ide || !ide->gfx) return;
    g = ide->gfx;
    if (ide->show_gfx_out) return;

    c = get_theme(ide->theme);
    ide_layout(ide);
    draw_toolbar(ide, &c);

    /* Top List Window (program editor) */
    ed_top = ide->toolbar_h;
    ed_h = ide->split_y - ed_top;
    gfx_fill_rect_raw(g, 0, ed_top, g->width, 12, c.bg_titlebar);
    {
        char title[128];
        snprintf(title, sizeof(title), " List: %.110s%s",
                 ide->ab->current_file[0] ? ide->ab->current_file : "Untitled.bas",
                 ide->ab->dirty ? " *" : "");
        gfx_draw_text_raw(g, 4, ed_top + 2, title, c.fg_title, 0, 0);
    }

    gutter_w = 40;
    ed_top += 12;
    ed_h -= 12;
    ed_rows = ed_h / 10;
    if (ed_rows < 1) ed_rows = 1;
    max_cols = (g->width - gutter_w - 8) / 8;
    if (max_cols < 10) max_cols = 10;

    if (ide->cur_line < ide->scroll_row) ide->scroll_row = ide->cur_line;
    if (ide->cur_line >= ide->scroll_row + ed_rows) ide->scroll_row = ide->cur_line - ed_rows + 1;

    gfx_fill_rect_raw(g, 0, ed_top, gutter_w, ed_h, c.bg_gutter);
    gfx_fill_rect_raw(g, gutter_w, ed_top, g->width - gutter_w, ed_h, c.bg_editor);
    gfx_vline_raw(g, gutter_w - 1, ed_top, ed_h, c.border);

    for (i = 0; i < ed_rows; ++i) {
        int li = ide->scroll_row + i;
        int yy = ed_top + i * 10;
        if (li >= (int)ide->ab->line_count) break;
        if (li == ide->err_line) {
            gfx_fill_rect_raw(g, gutter_w, yy, g->width - gutter_w, 10, c.bg_errline);
        } else if (li == ide->cur_line && !ide->focus_console) {
            gfx_fill_rect_raw(g, gutter_w, yy, g->width - gutter_w, 10, c.bg_curline);
        }
        {
            char num[16];
            snprintf(num, sizeof(num), "%3d", li + 1);
            gfx_draw_text_raw(g, 10, yy + 1, num, c.fg_dim, 0, 0);
        }
        if (ide->ab->lines[li].breakpoint) {
            gfx_fill_rect_raw(g, 2, yy + 2, 6, 6, c.fg_bp);
        }
        {
            const char *txt = (li == ide->cur_line) ? ide->edit_buf :
                              (ide->ab->lines[li].text ? ide->ab->lines[li].text : "");
            if (ide->sel_active && !ide->focus_console) {
                int l0 = ide->sel_anchor_line, c0 = ide->sel_anchor_col;
                int l1 = ide->cur_line, c1 = ide->cur_col;
                if (l0 > l1 || (l0 == l1 && c0 > c1)) {
                    int tl = l0, tc = c0; l0 = l1; c0 = c1; l1 = tl; c1 = tc;
                }
                if (li >= l0 && li <= l1 && (l0 != l1 || c0 != c1)) {
                    int tlen = (int)strlen(txt);
                    int s0 = (li == l0) ? c0 : 0;
                    int s1 = (li == l1) ? c1 : tlen;
                    if (s0 < 0) s0 = 0;
                    if (s1 > tlen) s1 = tlen;
                    if (s1 > s0) {
                        int hx0 = gutter_w + 4 + (s0 - ide->scroll_col) * 8;
                        int hx1 = gutter_w + 4 + (s1 - ide->scroll_col) * 8;
                        if (hx0 < gutter_w) hx0 = gutter_w;
                        if (hx1 > g->width) hx1 = g->width;
                        if (hx1 > hx0) gfx_fill_rect_raw(g, hx0, yy, hx1 - hx0, 10, 3);
                    }
                }
            }
            draw_basic_line(g, gutter_w + 4, yy + 1, txt, max_cols, ide->scroll_col, &c);
        }
        if (li == ide->cur_line && !ide->focus_console && ide->dialog == IDE_DLG_NONE) {
            int cx = gutter_w + 4 + (ide->cur_col - ide->scroll_col) * 8;
            if (cx >= gutter_w && cx + 2 < g->width) {
                gfx_fill_rect_raw(g, cx, yy, 2, 10, c.fg_text);
            }
        }
    }

    /* Bottom Output / Immediate (Ok) Window */
    con_top = ide->split_y;
    gfx_fill_rect_raw(g, 0, con_top, g->width, 12, c.bg_titlebar);
    gfx_draw_text_raw(g, 4, con_top + 2, " Output / Immediate (Ok)", c.fg_title, 0, 0);
    con_top += 12;
    con_h = g->height - ide->status_h - con_top;
    gfx_fill_rect_raw(g, 0, con_top, g->width, con_h, c.bg_console);
    con_rows = (con_h - 12) / 9;
    if (con_rows < 1) con_rows = 1;
    {
        int start = ide->console_count - con_rows;
        if (start < 0) start = 0;
        for (i = 0; i < con_rows && start + i < ide->console_count; ++i) {
            gfx_draw_text_raw(g, 6, con_top + 2 + i * 9, ide->console_lines[start + i],
                              c.fg_text, 0, 0);
        }
    }
    /* Immediate input prompt */
    {
        int py = g->height - ide->status_h - 11;
        gfx_hline_raw(g, 0, py - 2, g->width, c.border);
        gfx_draw_text_raw(g, 6, py, "> ", c.fg_kw, 0, 0);
        gfx_draw_text_raw(g, 22, py, ide->cmd_buf, c.fg_text, 0, 0);
        if (ide->focus_console && ide->dialog == IDE_DLG_NONE) {
            int cx = 22 + ide->cmd_pos * 8;
            if (cx + 2 < g->width) gfx_fill_rect_raw(g, cx, py, 2, 9, c.fg_text);
        }
    }

    /* Status bar */
    {
        int sy = g->height - ide->status_h;
        gfx_fill_rect_raw(g, 0, sy, g->width, ide->status_h, c.bg_status);
        gfx_hline_raw(g, 0, sy, g->width, c.border);
        snprintf(status, sizeof(status), " %s | Ln %d Col %d | Lines %lu | %s",
                 g->mode_desc, ide->cur_line + 1, ide->cur_col + 1,
                 (unsigned long)ide->ab->line_count,
                 ide->focus_console ? "IMMEDIATE" : "EDITOR");
        gfx_draw_text_raw(g, 4, sy + 3, status, c.fg_btn, 0, 0);
    }

    if (ide->dialog != IDE_DLG_NONE) draw_dialog(ide, &c);
    gfx_mark_dirty(g, 1);
}

static void ide_backup_fb(IdeState *ide)
{
    size_t sz = (size_t)ide->gfx->width * (size_t)ide->gfx->height;
    if (!ide->ide_fb_backup) ide->ide_fb_backup = (uint8_t *)malloc(sz);
    if (ide->ide_fb_backup) memcpy(ide->ide_fb_backup, ide->gfx->fb, sz);
}

static void ide_restore_fb(IdeState *ide)
{
    size_t sz = (size_t)ide->gfx->width * (size_t)ide->gfx->height;
    if (ide->ide_fb_backup) {
        memcpy(ide->gfx->fb, ide->ide_fb_backup, sz);
    }
    gfx_init_palette(ide->gfx);
    gfx_plat_sync_palette(ide->gfx);
}

static void ide_run_current(IdeState *ide, int step_only)
{
    ide_commit_edit_buf(ide);
    ide->err_line = -1;
    ide_backup_fb(ide);
    ide->ab->out_fn = ide_out_hook;
    ide->ab->io_ctx = ide;
    ide->ab->gfx = ide->gfx;
    ide->ab->has_graphics_output = 0;

    if (step_only) {
        ab_step_program(ide->ab);
    } else {
        ab_run_program(ide->ab, NULL, 1);
    }
    if (ide->ab->last_err != 0) {
        ide->err_line = ide->ab->cur_line_idx;
        if (ide->err_line >= 0 && ide->err_line < (int)ide->ab->line_count) {
            ide->cur_line = ide->err_line;
            ide_sync_edit_buf_from_line(ide);
        }
    }
    if (ide->ab->has_graphics_output) {
        size_t sz = (size_t)ide->gfx->width * (size_t)ide->gfx->height;
        free(ide->out_fb_backup);
        ide->out_fb_backup = (uint8_t *)malloc(sz);
        if (ide->out_fb_backup) {
            memcpy(ide->out_fb_backup, ide->gfx->fb, sz);
            ide->out_w = ide->gfx->width;
            ide->out_h = ide->gfx->height;
            ide->has_out_backup = 1;
        }
        ide->show_gfx_out = 1;
        gfx_mark_dirty(ide->gfx, 1);
    } else {
        ide_restore_fb(ide);
        ide_console_append(ide, "Ok\n", 3);
    }
}

static void ide_toggle_output(IdeState *ide)
{
    if (ide->show_gfx_out) {
        ide->show_gfx_out = 0;
        ide_restore_fb(ide);
        ide_render(ide);
    } else if (ide->has_out_backup && ide->out_fb_backup &&
               ide->out_w == ide->gfx->width && ide->out_h == ide->gfx->height) {
        ide_backup_fb(ide);
        memcpy(ide->gfx->fb, ide->out_fb_backup, (size_t)ide->out_w * (size_t)ide->out_h);
        ide->show_gfx_out = 1;
        gfx_mark_dirty(ide->gfx, 1);
    }
}

static void ide_find_next(IdeState *ide, const char *needle)
{
    int i, n = (int)ide->ab->line_count;
    if (!needle || !*needle || n == 0) return;
    snprintf(ide->last_find, sizeof(ide->last_find), "%s", needle);
    for (i = 1; i <= n; ++i) {
        int li = (ide->cur_line + i) % n;
        const char *txt = ide->ab->lines[li].text ? ide->ab->lines[li].text : "";
        size_t tl = strlen(txt), nl = strlen(needle), j;
        for (j = 0; j + nl <= tl; ++j) {
            if (ab_str_nicmp(txt + j, needle, nl) == 0) {
                ide->cur_line = li;
                ide->cur_col = (int)j;
                ide_sync_edit_buf_from_line(ide);
                return;
            }
        }
    }
    ide_console_append(ide, "Not found\n", 10);
}

static void ide_do_action(IdeState *ide, int action_id)
{
    switch (action_id) {
    case 101: /* New */
        ab_prog_clear(ide->ab);
        ab_prog_append_line(ide->ab, "");
        ide->ab->current_file[0] = '\0';
        ide->ab->dirty = 0;
        ide->cur_line = 0; ide->cur_col = 0; ide->err_line = -1;
        ide_sync_edit_buf_from_line(ide);
        ide_console_append(ide, "New program\nOk\n", 15);
        break;
    case 102: { /* Open via unified file browser */
        extern int ab_plat_file_req(int is_save, const char *title, const char *init_file, char *out_path, size_t cap) __attribute__((weak));
        char chosen[256];
        if (ab_plat_file_req && ab_plat_file_req(0, "Open AmigaBasic Program", "", chosen, sizeof(chosen)) > 0) {
            if (ab_prog_load(ide->ab, chosen, 0) == 0) {
                ide->cur_line = 0; ide->cur_col = 0; ide->err_line = -1;
                ide->sel_active = 0;
                if (ide->ab->line_count == 0) ab_prog_append_line(ide->ab, "");
                ide_sync_edit_buf_from_line(ide);
                ide_console_append(ide, "Loaded.\n", 8);
            } else {
                ide_console_append(ide, "Load failed.\n", 13);
            }
        } else if (!ab_plat_file_req) {
            ide_open_dialog(ide, IDE_DLG_OPEN);
        }
        break;
    }
    case 103: /* Save */
        ide_commit_edit_buf(ide);
        if (ide->ab->current_file[0]) {
            if (ab_prog_save(ide->ab, ide->ab->current_file) == 0) {
                ide->ab->dirty = 0;
                ide_console_append(ide, "Saved.\n", 7);
            }
        } else {
            extern int ab_plat_file_req(int is_save, const char *title, const char *init_file, char *out_path, size_t cap) __attribute__((weak));
            char chosen[256];
            if (ab_plat_file_req && ab_plat_file_req(1, "Save AmigaBasic Program", "untitled.bas", chosen, sizeof(chosen)) > 0) {
                if (ab_prog_save(ide->ab, chosen) == 0) {
                    snprintf(ide->ab->current_file, sizeof(ide->ab->current_file), "%s", chosen);
                    ide->ab->dirty = 0;
                    ide_console_append(ide, "Saved.\n", 7);
                }
            } else if (!ab_plat_file_req) {
                ide_open_dialog(ide, IDE_DLG_SAVE);
            }
        }
        break;
    case 104: { /* Save As via unified file browser */
        extern int ab_plat_file_req(int is_save, const char *title, const char *init_file, char *out_path, size_t cap) __attribute__((weak));
        char chosen[256];
        ide_commit_edit_buf(ide);
        if (ab_plat_file_req && ab_plat_file_req(1, "Save AmigaBasic Program As", ide->ab->current_file[0] ? ide->ab->current_file : "untitled.bas", chosen, sizeof(chosen)) > 0) {
            if (ab_prog_save(ide->ab, chosen) == 0) {
                snprintf(ide->ab->current_file, sizeof(ide->ab->current_file), "%s", chosen);
                ide->ab->dirty = 0;
                ide_console_append(ide, "Saved.\n", 7);
            }
        } else if (!ab_plat_file_req) {
            ide_open_dialog(ide, IDE_DLG_SAVE);
        }
        break;
    }
    case 109: ide->running = 0; break;
    case 201: /* Cut selection or line */
        ide_commit_edit_buf(ide);
        if (ide->sel_active && ide->sel_anchor_line == ide->cur_line) {
            int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
            int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
            int l = (int)strlen(ide->edit_buf);
            if (s < 0) s = 0;
            if (e > l) e = l;
            if (e > s) {
                int n = e - s;
                if (n >= (int)sizeof(ide->clipboard)) n = (int)sizeof(ide->clipboard) - 1;
                memcpy(ide->clipboard, ide->edit_buf + s, (size_t)n);
                ide->clipboard[n] = '\0';
                memmove(ide->edit_buf + s, ide->edit_buf + e, (size_t)(l - e + 1));
                ide->cur_col = s;
                ide->sel_active = 0;
                ide->edit_dirty = 1;
                ide->ab->dirty = 1;
                break;
            }
        }
        snprintf(ide->clipboard, sizeof(ide->clipboard), "%s", ide->edit_buf);
        if (ide->ab->line_count > 1) ab_prog_delete_line_at(ide->ab, (size_t)ide->cur_line);
        else ab_prog_set_line_at(ide->ab, 0, "");
        ide->sel_active = 0;
        ide_sync_edit_buf_from_line(ide);
        break;
    case 202: /* Copy selection or line */
        if (ide->sel_active && ide->sel_anchor_line == ide->cur_line) {
            int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
            int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
            int l = (int)strlen(ide->edit_buf);
            if (s < 0) s = 0;
            if (e > l) e = l;
            if (e > s) {
                int n = e - s;
                if (n >= (int)sizeof(ide->clipboard)) n = (int)sizeof(ide->clipboard) - 1;
                memcpy(ide->clipboard, ide->edit_buf + s, (size_t)n);
                ide->clipboard[n] = '\0';
                break;
            }
        }
        snprintf(ide->clipboard, sizeof(ide->clipboard), "%s", ide->edit_buf);
        break;
    case 203: /* Paste */
        if (ide->clipboard[0]) {
            if (ide->sel_active && ide->sel_anchor_line == ide->cur_line) {
                int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
                int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
                int l = (int)strlen(ide->edit_buf);
                if (s < 0) s = 0;
                if (e > l) e = l;
                if (e > s) {
                    memmove(ide->edit_buf + s, ide->edit_buf + e, (size_t)(l - e + 1));
                    ide->cur_col = s;
                }
                ide->sel_active = 0;
            }
            int l = (int)strlen(ide->edit_buf);
            int pl = (int)strlen(ide->clipboard);
            if (l + pl < AB_MAX_LINE_LEN) {
                memmove(ide->edit_buf + ide->cur_col + pl, ide->edit_buf + ide->cur_col, (size_t)(l - ide->cur_col + 1));
                memcpy(ide->edit_buf + ide->cur_col, ide->clipboard, (size_t)pl);
                ide->cur_col += pl;
                ide->edit_dirty = 1;
                ide->ab->dirty = 1;
            } else {
                ab_prog_insert_line(ide->ab, (size_t)(ide->cur_line + 1), ide->clipboard);
                ide->cur_line++;
                ide_sync_edit_buf_from_line(ide);
            }
        }
        break;
    case 204: ide_open_dialog(ide, IDE_DLG_FIND); break;
    case 205: /* Clear line */
        ide->edit_buf[0] = '\0'; ide->cur_col = 0; ide->edit_dirty = 1;
        break;
    case 206: ide_find_next(ide, ide->last_find); break;
    case 301: ide_run_current(ide, 0); break;
    case 302: ide_run_current(ide, 1); break;
    case 303: ide->ab->running = 0; ide->ab->exit_requested = 1; break;
    case 304:
        if (ide->cur_line >= 0 && ide->cur_line < (int)ide->ab->line_count) {
            ide->ab->lines[ide->cur_line].breakpoint = !ide->ab->lines[ide->cur_line].breakpoint;
        }
        break;
    case 305: ide_open_dialog(ide, IDE_DLG_VARS); break;
    case 306: ide_toggle_output(ide); break;
    case 307: ab_cont_program(ide->ab); break;
    case 308:
        ide_commit_edit_buf(ide);
        if (ab_check_program(ide->ab) == 0) ide_console_append(ide, "Syntax OK\n", 10);
        break;
    case 401:
        ide_console_append(ide, "Display: ", 9);
        ide_console_append(ide, ide->gfx->mode_desc, strlen(ide->gfx->mode_desc));
        ide_console_append(ide, "\n", 1);
        break;
    case 402: ide->theme = (ide->theme + 1) % 3; break;
    case 501: ide_help_open(ide, 1); break;
    case 503: ide_help_open(ide, 0); break;
    case 502: ide_open_dialog(ide, IDE_DLG_ABOUT); break;
    case 601: /* GitHub Configure */
        ide_commit_edit_buf(ide);
        ide->gh_field = 0;
        ide->dialog = IDE_DLG_GH_CFG;
        break;
    case 602: { /* GitHub Browse / Pull */
        char err[160];
        ide_commit_edit_buf(ide);
        if (!ide->gh_cfg.repo[0]) {
            ide->gh_field = 0;
            ide->dialog = IDE_DLG_GH_CFG;
            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "Enter owner/repo first");
            break;
        }
        ide->gh_count = 0;
        ide->gh_sel = 0;
        if (gh_list_contents(&ide->gh_cfg, ide->gh_dir, "AmigaBasic-IDE/1.0",
                             ide->gh_items, GH_MAX_ITEMS, &ide->gh_count,
                             err, sizeof(err)) < 0) {
            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "%.150s", err);
            ide_console_append(ide, "GitHub: ", 8);
            ide_console_append(ide, err, strlen(err));
            ide_console_append(ide, "\n", 1);
        } else {
            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "%d items", ide->gh_count);
            ide->dialog = IDE_DLG_GH_BROWSE;
        }
        break;
    }
    case 603: /* GitHub Push / Commit */
        ide_commit_edit_buf(ide);
        if (!ide->gh_cfg.repo[0]) {
            ide->gh_field = 0;
            ide->dialog = IDE_DLG_GH_CFG;
            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "Enter owner/repo & token first");
            break;
        }
        if (ide->gh_cfg.remote_path[0]) {
            snprintf(ide->gh_push_path, sizeof(ide->gh_push_path), "%s", ide->gh_cfg.remote_path);
        } else if (ide->ab->current_file[0]) {
            snprintf(ide->gh_push_path, sizeof(ide->gh_push_path), "%.255s", ide->ab->current_file);
        } else {
            snprintf(ide->gh_push_path, sizeof(ide->gh_push_path), "program.bas");
        }
        snprintf(ide->gh_commit_msg, sizeof(ide->gh_commit_msg), "Update from AmigaBasic IDE");
        ide->gh_field = 0;
        ide->dialog = IDE_DLG_GH_PUSH;
        break;
    case 604: { /* GitHub Test Connection */
        char sum[160], err[160];
        if (gh_test_connection(&ide->gh_cfg, "AmigaBasic-IDE/1.0",
                               sum, sizeof(sum), err, sizeof(err)) == 0) {
            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "%.150s", sum);
            ide_console_append(ide, "GitHub OK: ", 11);
            ide_console_append(ide, sum, strlen(sum));
            ide_console_append(ide, "\n", 1);
        } else {
            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "%.150s", err);
            ide_console_append(ide, "GitHub Err: ", 12);
            ide_console_append(ide, err, strlen(err));
            ide_console_append(ide, "\n", 1);
        }
        break;
    }
    case 605: { /* GitHub Status */
        char mask[48], msg[512];
        gh_mask_token(ide->gh_cfg.token, mask, sizeof(mask));
        snprintf(msg, sizeof(msg), "GH repo=%s branch=%s token=%s status=%s\n",
                 ide->gh_cfg.repo[0] ? ide->gh_cfg.repo : "(none)",
                 ide->gh_cfg.branch, mask, ide->gh_status_msg);
        ide_console_append(ide, msg, strlen(msg));
        break;
    }
    default: break;
    }
}

static void gh_load_pulled_text(IdeState *ide, const char *text, const char *remote_path, const char *sha)
{
    const char *p = text ? text : "";
    ab_prog_clear(ide->ab);
    while (*p) {
        char line[AB_MAX_LINE_LEN + 1];
        size_t i = 0;
        while (*p && *p != '\n' && *p != '\r' && i + 1 < sizeof(line)) line[i++] = *p++;
        line[i] = '\0';
        if (*p == '\r') p++;
        if (*p == '\n') p++;
        ab_prog_append_line(ide->ab, line);
    }
    if (ide->ab->line_count == 0) ab_prog_append_line(ide->ab, "");
    snprintf(ide->ab->current_file, sizeof(ide->ab->current_file), "%.511s", remote_path);
    snprintf(ide->gh_cfg.remote_path, sizeof(ide->gh_cfg.remote_path), "%.255s", remote_path);
    if (sha) snprintf(ide->gh_cfg.last_sha, sizeof(ide->gh_cfg.last_sha), "%.63s", sha);
    ide->ab->dirty = 0;
    ide->cur_line = 0;
    ide->cur_col = 0;
    ide->err_line = -1;
    ide_sync_edit_buf_from_line(ide);
    gh_config_save(&ide->gh_cfg, "AmigaBasic_github.cfg");
}

static char *gh_serialize_program(const AbState *ab, size_t *out_len)
{
    size_t i, cap = 256, len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;
    buf[0] = '\0';
    for (i = 0; i < ab->line_count; ++i) {
        const char *txt = ab->lines[i].text ? ab->lines[i].text : "";
        size_t tl = strlen(txt);
        if (len + tl + 2 >= cap) {
            size_t ncap = (len + tl + 2) * 2;
            char *tmp = (char *)realloc(buf, ncap);
            if (!tmp) { free(buf); return NULL; }
            buf = tmp;
            cap = ncap;
        }
        memcpy(buf + len, txt, tl);
        len += tl;
        buf[len++] = '\n';
    }
    buf[len] = '\0';
    if (out_len) *out_len = len;
    return buf;
}

static int handle_dialog_key(IdeState *ide, int key)
{
    if (key == 27) { ide->dialog = IDE_DLG_NONE; return 1; }
    if (ide->dialog == IDE_DLG_VARS || ide->dialog == IDE_DLG_ABOUT) {
        if (key == '\r' || key == '\n' || key == ' ') ide->dialog = IDE_DLG_NONE;
        return 1;
    }
    if (ide->dialog == IDE_DLG_HELP) {
        int dx, dy, dw, dh, list_w, list_top, rows;
        help_dlg_geom(ide->gfx, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
        if (key == GFX_KEY_UP) {
            if (ide->help_sel > 0) ide->help_sel--;
            return 1;
        }
        if (key == GFX_KEY_DOWN) {
            if (ide->help_sel + 1 < ide->help_count) ide->help_sel++;
            return 1;
        }
        if (key == GFX_KEY_PGUP) {
            ide->help_sel -= rows;
            if (ide->help_sel < 0) ide->help_sel = 0;
            return 1;
        }
        if (key == GFX_KEY_PGDN) {
            ide->help_sel += rows;
            if (ide->help_sel >= ide->help_count) {
                ide->help_sel = ide->help_count > 0 ? ide->help_count - 1 : 0;
            }
            return 1;
        }
        if (key == GFX_KEY_HOME) { ide->help_sel = 0; ide->help_scroll = 0; return 1; }
        if (key == GFX_KEY_END) {
            ide->help_sel = ide->help_count > 0 ? ide->help_count - 1 : 0;
            return 1;
        }
        if (key == '\t' || key == GFX_KEY_RIGHT) {
            ide->help_cat = (ide->help_cat + 1) % HELP_CAT_COUNT;
            ide->help_sel = 0; ide->help_scroll = 0;
            ide_help_refresh(ide);
            return 1;
        }
        if (key == GFX_KEY_LEFT) {
            ide->help_cat = (ide->help_cat + HELP_CAT_COUNT - 1) % HELP_CAT_COUNT;
            ide->help_sel = 0; ide->help_scroll = 0;
            ide_help_refresh(ide);
            return 1;
        }
        if (key == '\b' || key == 127) {
            size_t l = strlen(ide->help_query);
            if (l > 0) {
                ide->help_query[l - 1] = '\0';
                ide->help_sel = 0; ide->help_scroll = 0;
                ide_help_refresh(ide);
            }
            return 1;
        }
        if (key == GFX_KEY_DELETE || key == 21) {
            ide->help_query[0] = '\0';
            ide->help_sel = 0; ide->help_scroll = 0;
            ide_help_refresh(ide);
            return 1;
        }
        if (key == '\r' || key == '\n') {
            if (ide->help_count > 0 && ide->help_sel >= 0 && ide->help_sel < ide->help_count) {
                const HelpEntry *e = help_get(ide->help_matches[ide->help_sel]);
                if (e) {
                    char buf[768];
                    help_format_entry(e, buf, sizeof(buf));
                    ide_console_append(ide, buf, strlen(buf));
                }
            }
            ide->dialog = IDE_DLG_NONE;
            return 1;
        }
        if (key >= 32 && key < 127) {
            size_t l = strlen(ide->help_query);
            if (l + 1 < sizeof(ide->help_query)) {
                ide->help_query[l] = (char)key;
                ide->help_query[l + 1] = '\0';
                ide->help_sel = 0; ide->help_scroll = 0;
                ide_help_refresh(ide);
            }
            return 1;
        }
        return 1;
    }
    if (ide->dialog == IDE_DLG_GH_CFG) {
        char *fbuf = NULL;
        size_t fcap = 0;
        if (key == '\t' || key == GFX_KEY_DOWN) { ide->gh_field = (ide->gh_field + 1) % 4; return 1; }
        if (key == GFX_KEY_UP) { ide->gh_field = (ide->gh_field + 3) % 4; return 1; }
        if (key == '\r' || key == '\n') {
            if (!ide->gh_cfg.branch[0]) snprintf(ide->gh_cfg.branch, sizeof(ide->gh_cfg.branch), "main");
            gh_config_save(&ide->gh_cfg, "AmigaBasic_github.cfg");
            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "Config saved");
            ide_console_append(ide, "GitHub config saved.\n", 21);
            ide->dialog = IDE_DLG_NONE;
            return 1;
        }
        if (ide->gh_field == 0) { fbuf = ide->gh_cfg.repo; fcap = sizeof(ide->gh_cfg.repo); }
        else if (ide->gh_field == 1) { fbuf = ide->gh_cfg.branch; fcap = sizeof(ide->gh_cfg.branch); }
        else if (ide->gh_field == 2) { fbuf = ide->gh_cfg.remote_path; fcap = sizeof(ide->gh_cfg.remote_path); }
        else { fbuf = ide->gh_cfg.token; fcap = sizeof(ide->gh_cfg.token); }
        if (key == '\b' || key == 127) {
            size_t l = strlen(fbuf);
            if (l > 0) fbuf[l - 1] = '\0';
        } else if (key >= 32 && key < 127) {
            size_t l = strlen(fbuf);
            if (l + 1 < fcap) { fbuf[l] = (char)key; fbuf[l + 1] = '\0'; }
        }
        return 1;
    }
    if (ide->dialog == IDE_DLG_GH_BROWSE) {
        int total = ide->gh_count + (ide->gh_dir[0] ? 1 : 0);
        if (key == 'c' || key == 'C') { ide->gh_field = 0; ide->dialog = IDE_DLG_GH_CFG; return 1; }
        if (key == GFX_KEY_UP && ide->gh_sel > 0) { ide->gh_sel--; return 1; }
        if (key == GFX_KEY_DOWN && ide->gh_sel + 1 < total) { ide->gh_sel++; return 1; }
        if ((key == '\r' || key == '\n') && total > 0) {
            char err[160];
            if (ide->gh_dir[0] && ide->gh_sel == 0) {
                char *sl = strrchr(ide->gh_dir, '/');
                if (sl) *sl = '\0';
                else ide->gh_dir[0] = '\0';
                ide->gh_sel = 0;
                gh_list_contents(&ide->gh_cfg, ide->gh_dir, "AmigaBasic-IDE/1.0",
                                 ide->gh_items, GH_MAX_ITEMS, &ide->gh_count, err, sizeof(err));
                return 1;
            }
            {
                int idx = ide->gh_dir[0] ? (ide->gh_sel - 1) : ide->gh_sel;
                if (idx >= 0 && idx < ide->gh_count) {
                    if (ide->gh_items[idx].is_dir) {
                        snprintf(ide->gh_dir, sizeof(ide->gh_dir), "%.255s", ide->gh_items[idx].path);
                        ide->gh_sel = 0;
                        gh_list_contents(&ide->gh_cfg, ide->gh_dir, "AmigaBasic-IDE/1.0",
                                         ide->gh_items, GH_MAX_ITEMS, &ide->gh_count, err, sizeof(err));
                    } else {
                        char *text = NULL, sha[64];
                        size_t tlen = 0;
                        if (gh_pull_file(&ide->gh_cfg, ide->gh_items[idx].path, "AmigaBasic-IDE/1.0",
                                         &text, &tlen, sha, sizeof(sha), err, sizeof(err)) == 0 && text) {
                            gh_load_pulled_text(ide, text, ide->gh_items[idx].path, sha);
                            free(text);
                            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg),
                                     "Pulled %.120s", ide->gh_items[idx].name);
                            ide_console_append(ide, "GitHub pulled: ", 15);
                            ide_console_append(ide, ide->gh_items[idx].path, strlen(ide->gh_items[idx].path));
                            ide_console_append(ide, "\n", 1);
                            ide->dialog = IDE_DLG_NONE;
                        } else {
                            snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "%.150s", err);
                            ide_console_append(ide, "GitHub Pull Err: ", 17);
                            ide_console_append(ide, err, strlen(err));
                            ide_console_append(ide, "\n", 1);
                        }
                    }
                }
            }
            return 1;
        }
        return 1;
    }
    if (ide->dialog == IDE_DLG_GH_PUSH) {
        char *fbuf = (ide->gh_field == 0) ? ide->gh_push_path : ide->gh_commit_msg;
        size_t fcap = (ide->gh_field == 0) ? sizeof(ide->gh_push_path) : sizeof(ide->gh_commit_msg);
        if (key == '\t' || key == GFX_KEY_UP || key == GFX_KEY_DOWN) {
            ide->gh_field = !ide->gh_field;
            return 1;
        }
        if (key == '\r' || key == '\n') {
            size_t plen = 0;
            char *src = gh_serialize_program(ide->ab, &plen);
            char new_sha[64], err[160];
            if (src && gh_push_file(&ide->gh_cfg, ide->gh_push_path, src, plen,
                                    ide->gh_commit_msg,
                                    strcmp(ide->gh_push_path, ide->gh_cfg.remote_path) == 0 ? ide->gh_cfg.last_sha : "",
                                    "AmigaBasic-IDE/1.0",
                                    new_sha, sizeof(new_sha), err, sizeof(err)) == 0) {
                snprintf(ide->gh_cfg.remote_path, sizeof(ide->gh_cfg.remote_path), "%.255s", ide->gh_push_path);
                if (new_sha[0]) snprintf(ide->gh_cfg.last_sha, sizeof(ide->gh_cfg.last_sha), "%.63s", new_sha);
                snprintf(ide->ab->current_file, sizeof(ide->ab->current_file), "%.511s", ide->gh_push_path);
                ide->ab->dirty = 0;
                gh_config_save(&ide->gh_cfg, "AmigaBasic_github.cfg");
                snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "Pushed OK");
                ide_console_append(ide, "GitHub pushed: ", 15);
                ide_console_append(ide, ide->gh_push_path, strlen(ide->gh_push_path));
                ide_console_append(ide, "\n", 1);
                ide->dialog = IDE_DLG_NONE;
            } else {
                snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "%.150s", err);
                ide_console_append(ide, "GitHub Push Err: ", 17);
                ide_console_append(ide, err, strlen(err));
                ide_console_append(ide, "\n", 1);
            }
            free(src);
            return 1;
        }
        if (key == '\b' || key == 127) {
            size_t l = strlen(fbuf);
            if (l > 0) fbuf[l - 1] = '\0';
        } else if (key >= 32 && key < 127) {
            size_t l = strlen(fbuf);
            if (l + 1 < fcap) { fbuf[l] = (char)key; fbuf[l + 1] = '\0'; }
        }
        return 1;
    }
    if (key == GFX_KEY_UP && ide->dir_sel > 0) { ide->dir_sel--; return 1; }
    if (key == GFX_KEY_DOWN && ide->dir_sel + 1 < ide->dir_count) { ide->dir_sel++; return 1; }
    if (key == '\b' || key == 127) {
        if (ide->dlg_pos > 0) ide->dlg_input[--ide->dlg_pos] = '\0';
        return 1;
    }
    if (key == '\r' || key == '\n') {
        if (ide->dialog == IDE_DLG_FIND) {
            ide_find_next(ide, ide->dlg_input);
        } else if (ide->dialog == IDE_DLG_OPEN) {
            const char *pick = ide->dlg_input[0] ? ide->dlg_input :
                               (ide->dir_sel < ide->dir_count ? ide->dir_items[ide->dir_sel].name : "");
            if (pick[0]) {
                char path[512];
                snprintf(path, sizeof(path), "%s/%s", ide->dlg_dir, pick);
                if (ab_prog_load(ide->ab, path, 0) == 0 || ab_prog_load(ide->ab, pick, 0) == 0) {
                    ide->cur_line = 0; ide->cur_col = 0; ide->err_line = -1;
                    if (ide->ab->line_count == 0) ab_prog_append_line(ide->ab, "");
                    ide_sync_edit_buf_from_line(ide);
                    ide_console_append(ide, "Loaded.\n", 8);
                } else {
                    ide_console_append(ide, "Load failed.\n", 13);
                }
            }
        } else if (ide->dialog == IDE_DLG_SAVE) {
            if (ide->dlg_input[0]) {
                if (ab_prog_save(ide->ab, ide->dlg_input) == 0) {
                    snprintf(ide->ab->current_file, sizeof(ide->ab->current_file), "%s", ide->dlg_input);
                    ide->ab->dirty = 0;
                    ide_console_append(ide, "Saved.\n", 7);
                }
            }
        }
        ide->dialog = IDE_DLG_NONE;
        return 1;
    }
    if (key >= 32 && key < 127 && ide->dlg_pos < (int)sizeof(ide->dlg_input) - 2) {
        ide->dlg_input[ide->dlg_pos++] = (char)key;
        ide->dlg_input[ide->dlg_pos] = '\0';
    }
    return 1;
}

int ide_handle_event(IdeState *ide, const GfxEvent *ev)
{
    if (!ide || !ev) return 0;
    if (ev->type == GFX_EVT_CLOSE) { ide->running = 0; return 1; }
    if (ev->type == GFX_EVT_MENU) { ide_do_action(ide, ev->menu_id); ide_render(ide); return 1; }

    if (ide->show_gfx_out) {
        if (ev->type == GFX_EVT_KEY || ev->type == GFX_EVT_MOUSE_DOWN) {
            ide_toggle_output(ide);
            return 1;
        }
        return 0;
    }

    if (ev->type == GFX_EVT_MOUSE_DOWN) {
        if (ide->dialog != IDE_DLG_NONE) {
            if (ide->dialog == IDE_DLG_HELP) {
                int dx, dy, dw, dh, list_w, list_top, rows;
                help_dlg_geom(ide->gfx, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
                if (ev->x >= dx + 6 && ev->x <= dx + 132 && ev->y >= dy + 16 && ev->y <= dy + 30) {
                    ide->help_cat = (ide->help_cat + 1) % HELP_CAT_COUNT;
                    ide->help_sel = 0; ide->help_scroll = 0;
                    ide_help_refresh(ide);
                    ide_render(ide);
                } else if (ev->x >= dx + 6 && ev->x < dx + 6 + list_w &&
                           ev->y >= list_top && ev->y < list_top + rows * 10) {
                    int row = (ev->y - list_top) / 10;
                    int idx = ide->help_scroll + row;
                    if (idx >= 0 && idx < ide->help_count) {
                        ide->help_sel = idx;
                        ide_render(ide);
                    }
                }
            }
            return 1;
        }
        if (ev->y < ide->toolbar_h) {
            static const int acts[11] = { 101, 102, 103, 301, 302, 303, 204, 305, 306, 602, 501 };
            static const char * const lbls[11] = { "New","Open","Save","Run","Step","Stop","Find","Vars","Out","GitHub","Help" };
            int i, x = 4;
            for (i = 0; i < 11; ++i) {
                int bw = (int)strlen(lbls[i]) * 8 + 8;
                if (ev->x >= x && ev->x < x + bw) { ide_do_action(ide, acts[i]); ide_render(ide); return 1; }
                x += bw + 3;
            }
        } else if (ev->y >= ide->split_y) {
            ide->focus_console = 1;
            ide->sel_dragging = 0;
            ide_render(ide);
        } else {
            int row = (ev->y - ide->toolbar_h - 12) / 10;
            int col = (ev->x - 10) / 8;
            if (col < 0) col = 0;
            ide_commit_edit_buf(ide);
            ide->focus_console = 0;
            if (row >= 0 && ide->ab->line_count > 0) {
                int target = ide->scroll_row + row;
                if (target >= (int)ide->ab->line_count) target = (int)ide->ab->line_count - 1;
                if (target < 0) target = 0;
                int line_len;
                if (ev->mods & GFX_MOD_SHIFT) {
                    if (!ide->sel_active) {
                        ide->sel_anchor_line = ide->cur_line;
                        ide->sel_anchor_col = ide->cur_col;
                        ide->sel_active = 1;
                    }
                } else {
                    ide->sel_active = 0;
                    ide->sel_anchor_line = target;
                    ide->sel_anchor_col = col;
                }
                ide->cur_line = target;
                ide_sync_edit_buf_from_line(ide);
                line_len = (int)strlen(ide->edit_buf);
                if (col > line_len) col = line_len;
                if (!(ev->mods & GFX_MOD_SHIFT)) ide->sel_anchor_col = col;
                ide->cur_col = col;
                ide->sel_dragging = 1;
            }
            ide_render(ide);
        }
        return 1;
    }
    if (ev->type == GFX_EVT_MOUSE_MOVE && ide->sel_dragging && !ide->focus_console && ide->dialog == IDE_DLG_NONE) {
        if (ev->y >= ide->toolbar_h && ev->y < ide->split_y && ide->ab->line_count > 0) {
            int row = (ev->y - ide->toolbar_h - 12) / 10;
            int col = (ev->x - 10) / 8;
            if (row < 0) row = 0;
            if (col < 0) col = 0;
            int target = ide->scroll_row + row;
            if (target >= (int)ide->ab->line_count) target = (int)ide->ab->line_count - 1;
            if (target != ide->cur_line) {
                ide_commit_edit_buf(ide);
                ide->cur_line = target;
                ide_sync_edit_buf_from_line(ide);
            }
            int line_len = (int)strlen(ide->edit_buf);
            if (col > line_len) col = line_len;
            ide->cur_col = col;
            ide->sel_active = (ide->cur_line != ide->sel_anchor_line || ide->cur_col != ide->sel_anchor_col);
            ide_render(ide);
        }
        return 1;
    }
    if (ev->type == GFX_EVT_MOUSE_UP && ide->sel_dragging) {
        ide->sel_dragging = 0;
        return 1;
    }

    if (ev->type != GFX_EVT_KEY) return 0;
    if (ide->dialog != IDE_DLG_NONE) { handle_dialog_key(ide, ev->key); ide_render(ide); return 1; }

    /* Global hotkeys */
    if (ev->key == GFX_KEY_F1 || ev->key == GFX_KEY_HELP) { ide_do_action(ide, 501); ide_render(ide); return 1; }
    if (ev->key == GFX_KEY_F5)  { ide_do_action(ide, 301); ide_render(ide); return 1; }
    if (ev->key == GFX_KEY_F6)  { ide_do_action(ide, 305); ide_render(ide); return 1; }
    if (ev->key == GFX_KEY_F8)  { ide_do_action(ide, 302); ide_render(ide); return 1; }
    if (ev->key == GFX_KEY_F10) { ide_do_action(ide, 306); ide_render(ide); return 1; }
    if (ev->key == '\t') { ide->focus_console = !ide->focus_console; ide_render(ide); return 1; }
    if (ev->mods & GFX_MOD_CTRL) {
        int ch = tolower(ev->key);
        if (ch == 'q' || ev->key == 17) { ide->running = 0; return 1; }
        if (ch == 'n' || ev->key == 14) { ide_do_action(ide, 101); ide_render(ide); return 1; }
        if (ch == 'o' || ev->key == 15) { ide_do_action(ide, 102); ide_render(ide); return 1; }
        if (ch == 's' || ev->key == 19) { ide_do_action(ide, 103); ide_render(ide); return 1; }
        if (ch == 'f' || ev->key == 6)  { ide_do_action(ide, 204); ide_render(ide); return 1; }
        if (ch == 'b' || ev->key == 2)  { ide_do_action(ide, 304); ide_render(ide); return 1; }
        if (ch == 'g' || ev->key == 7)  { ide_do_action(ide, 602); ide_render(ide); return 1; }
        if (ch == 'p' || ev->key == 16) { ide_do_action(ide, 603); ide_render(ide); return 1; }
        if (ch == 'k' || ev->key == 11) { ide_do_action(ide, 601); ide_render(ide); return 1; }
        if (ch == 'x' || ev->key == 24) { ide_do_action(ide, 201); ide_render(ide); return 1; }
        if (ch == 'c' || ev->key == 3)  { ide_do_action(ide, 202); ide_render(ide); return 1; }
        if (ch == 'v' || ev->key == 22) { ide_do_action(ide, 203); ide_render(ide); return 1; }
        if (ch == 't' || ev->key == 20) { ide_do_action(ide, 402); ide_render(ide); return 1; }
        if (ch == 'a' || ev->key == 1) {
            if (!ide->focus_console) {
                ide->sel_anchor_line = ide->cur_line;
                ide->sel_anchor_col = 0;
                ide->cur_col = (int)strlen(ide->edit_buf);
                ide->sel_active = (ide->cur_col > 0);
                ide_render(ide);
            }
            return 1;
        }
    }

    if (ide->focus_console) {
        if (ev->key == '\b' || ev->key == 127) {
            if (ide->cmd_pos > 0) ide->cmd_buf[--ide->cmd_pos] = '\0';
        } else if (ev->key == '\r' || ev->key == '\n') {
            ide_console_append(ide, "> ", 2);
            ide_console_append(ide, ide->cmd_buf, strlen(ide->cmd_buf));
            ide_console_append(ide, "\n", 1);
            ide->ab->out_fn = ide_out_hook;
            ide->ab->io_ctx = ide;
            ab_exec_immediate(ide->ab, ide->cmd_buf);
            ide->cmd_buf[0] = '\0';
            ide->cmd_pos = 0;
            ide_console_append(ide, "Ok\n", 3);
        } else if (ev->key >= 32 && ev->key < 127 && ide->cmd_pos < (int)sizeof(ide->cmd_buf) - 2) {
            ide->cmd_buf[ide->cmd_pos++] = (char)ev->key;
            ide->cmd_buf[ide->cmd_pos] = '\0';
        }
    } else {
        int len = (int)strlen(ide->edit_buf);
        int shift = (ev->mods & GFX_MOD_SHIFT) ? 1 : 0;
        if (ev->key == GFX_KEY_UP || ev->key == GFX_KEY_DOWN ||
            ev->key == GFX_KEY_LEFT || ev->key == GFX_KEY_RIGHT ||
            ev->key == GFX_KEY_HOME || ev->key == GFX_KEY_END) {
            if (shift) {
                if (!ide->sel_active) {
                    ide->sel_anchor_line = ide->cur_line;
                    ide->sel_anchor_col = ide->cur_col;
                    ide->sel_active = 1;
                }
            } else {
                ide->sel_active = 0;
            }
            if (ev->key == GFX_KEY_UP) {
                ide_commit_edit_buf(ide);
                if (ide->cur_line > 0) ide->cur_line--;
                ide_sync_edit_buf_from_line(ide);
                if (ide->cur_col > (int)strlen(ide->edit_buf)) ide->cur_col = (int)strlen(ide->edit_buf);
            } else if (ev->key == GFX_KEY_DOWN) {
                ide_commit_edit_buf(ide);
                if (ide->cur_line + 1 < (int)ide->ab->line_count) ide->cur_line++;
                ide_sync_edit_buf_from_line(ide);
                if (ide->cur_col > (int)strlen(ide->edit_buf)) ide->cur_col = (int)strlen(ide->edit_buf);
            } else if (ev->key == GFX_KEY_LEFT) {
                if (ide->cur_col > 0) ide->cur_col--;
                else if (ide->cur_line > 0) {
                    ide_commit_edit_buf(ide);
                    ide->cur_line--;
                    ide_sync_edit_buf_from_line(ide);
                    ide->cur_col = (int)strlen(ide->edit_buf);
                }
            } else if (ev->key == GFX_KEY_RIGHT) {
                if (ide->cur_col < len) ide->cur_col++;
                else if (ide->cur_line + 1 < (int)ide->ab->line_count) {
                    ide_commit_edit_buf(ide);
                    ide->cur_line++;
                    ide_sync_edit_buf_from_line(ide);
                    ide->cur_col = 0;
                }
            } else if (ev->key == GFX_KEY_HOME) {
                ide->cur_col = 0;
            } else if (ev->key == GFX_KEY_END) {
                ide->cur_col = len;
            }
            if (shift && ide->cur_line == ide->sel_anchor_line && ide->cur_col == ide->sel_anchor_col)
                ide->sel_active = 0;
        } else if (ev->key == '\b' || ev->key == 127) {
            if (ide->sel_active && ide->sel_anchor_line == ide->cur_line && ide->sel_anchor_col != ide->cur_col) {
                int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
                int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
                if (s < 0) s = 0;
                if (e > len) e = len;
                memmove(ide->edit_buf + s, ide->edit_buf + e, (size_t)(len - e + 1));
                ide->cur_col = s;
                ide->sel_active = 0;
                ide->edit_dirty = 1;
                ide->ab->dirty = 1;
            } else if (ide->cur_col > 0) {
                memmove(ide->edit_buf + ide->cur_col - 1, ide->edit_buf + ide->cur_col,
                        (size_t)(len - ide->cur_col + 1));
                ide->cur_col--;
                ide->sel_active = 0;
                ide->edit_dirty = 1;
                ide->ab->dirty = 1;
            } else if (ide->cur_line > 0) {
                ide_commit_edit_buf(ide);
                ide->cur_line--;
                ab_prog_delete_line_at(ide->ab, (size_t)(ide->cur_line + 1));
                ide->sel_active = 0;
                ide_sync_edit_buf_from_line(ide);
            }
        } else if (ev->key == '\r' || ev->key == '\n') {
            /* Auto-indent matching previous line leading spaces */
            char new_line[AB_MAX_LINE_LEN + 1];
            int indent = 0;
            ide->sel_active = 0;
            while (ide->edit_buf[indent] == ' ') indent++;
            if (indent > 32) indent = 32;
            memset(new_line, ' ', (size_t)indent);
            snprintf(new_line + indent, sizeof(new_line) - (size_t)indent, "%s", ide->edit_buf + ide->cur_col);
            ide->edit_buf[ide->cur_col] = '\0';
            ide->edit_dirty = 1;
            ide_commit_edit_buf(ide);
            ab_prog_insert_line(ide->ab, (size_t)(ide->cur_line + 1), new_line);
            ide->cur_line++;
            ide_sync_edit_buf_from_line(ide);
            ide->cur_col = indent;
            ide->ab->dirty = 1;
        } else if (ev->key >= 32 && ev->key < 127 && len < AB_MAX_LINE_LEN - 1) {
            if (ide->sel_active && ide->sel_anchor_line == ide->cur_line && ide->sel_anchor_col != ide->cur_col) {
                int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
                int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
                if (s < 0) s = 0;
                if (e > len) e = len;
                memmove(ide->edit_buf + s, ide->edit_buf + e, (size_t)(len - e + 1));
                ide->cur_col = s;
                len = (int)strlen(ide->edit_buf);
                ide->sel_active = 0;
            }
            memmove(ide->edit_buf + ide->cur_col + 1, ide->edit_buf + ide->cur_col,
                    (size_t)(len - ide->cur_col + 1));
            ide->edit_buf[ide->cur_col++] = (char)ev->key;
            ide->edit_dirty = 1;
            ide->ab->dirty = 1;
        }
    }
    ide_render(ide);
    return 1;
}

int ide_run(AbState *st, const AbRunOptions *opts)
{
    GfxContext *g;
    IdeState ide;
    char err[256];
    int w = (opts && opts->req_width > 0) ? opts->req_width : 640;
    int h = (opts && opts->req_height > 0) ? opts->req_height : 480;
    int d = (opts && opts->req_depth > 0) ? opts->req_depth : 8;
    int pref = opts ? opts->display_mode : GFX_DISPLAY_AUTO;

    g = gfx_create(w, h, d);
    if (!g) return 10;
    if (gfx_plat_open(g, pref, w, h, d, 1, "AmigaBasic 1.0 IDE", err, sizeof(err)) < 0) {
        fprintf(stderr, "AmigaBasic IDE: %s\n", err[0] ? err : "Failed to open display");
        gfx_destroy(g);
        return 10;
    }
    st->gfx = g;
    st->keep_gfx_open = 1;

    if (opts && opts->program_path && opts->program_path[0]) {
        ab_prog_load(st, opts->program_path, 0);
    }
    ide_init_state(&ide, st, g);
    ide_render(&ide);

    while (ide.running) {
        GfxEvent ev;
        if (gfx_plat_wait_event(g, &ev, 50)) {
            ide_handle_event(&ide, &ev);
        }
    }

    free(ide.ide_fb_backup);
    free(ide.out_fb_backup);
    gfx_plat_close(g);
    gfx_destroy(g);
    st->gfx = NULL;
    return 0;
}
