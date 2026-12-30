#include "ide.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct IdePaletteCols {
    uint8_t tb_bg, tb_btn, tb_hi, tb_txt;
    uint8_t ed_bg, ed_gutter, ed_ln, ed_txt, ed_cur;
    uint8_t kw, str, num, cmt, op;
    uint8_t bp, err_line;
    uint8_t con_bg, con_hdr, con_txt, con_prompt;
    uint8_t st_bg, st_txt;
    uint8_t dlg_bg, dlg_hdr, dlg_txt, dlg_hi;
} IdePaletteCols;

static IdePaletteCols get_theme_cols(int theme)
{
    IdePaletteCols c;
    if (theme == IDE_THEME_WB31) {
        c.tb_bg = 27; c.tb_btn = 15; c.tb_hi = 26; c.tb_txt = 1;
        c.ed_bg = 2; c.ed_gutter = 27; c.ed_ln = 28; c.ed_txt = 1; c.ed_cur = 10;
        c.kw = 29; c.str = 8; c.num = 4; c.cmt = 28; c.op = 1;
        c.bp = 4; c.err_line = 6;
        c.con_bg = 27; c.con_hdr = 29; c.con_txt = 1; c.con_prompt = 29;
        c.st_bg = 29; c.st_txt = 2;
        c.dlg_bg = 27; c.dlg_hdr = 29; c.dlg_txt = 1; c.dlg_hi = 10;
    } else if (theme == IDE_THEME_DARK) {
        c.tb_bg = 16; c.tb_btn = 17; c.tb_hi = 26; c.tb_txt = 20;
        c.ed_bg = 19; c.ed_gutter = 16; c.ed_ln = 24; c.ed_txt = 20; c.ed_cur = 17;
        c.kw = 21; c.str = 22; c.num = 23; c.cmt = 24; c.op = 20;
        c.bp = 25; c.err_line = 14;
        c.con_bg = 1; c.con_hdr = 16; c.con_txt = 20; c.con_prompt = 22;
        c.st_bg = 26; c.st_txt = 2;
        c.dlg_bg = 16; c.dlg_hdr = 26; c.dlg_txt = 20; c.dlg_hi = 17;
    } else {
        /* Classic ABasiC Blue */
        c.tb_bg = 2; c.tb_btn = 15; c.tb_hi = 5; c.tb_txt = 1;
        c.ed_bg = 29; c.ed_gutter = 30; c.ed_ln = 10; c.ed_txt = 2; c.ed_cur = 31;
        c.kw = 6; c.str = 7; c.num = 9; c.cmt = 10; c.op = 2;
        c.bp = 4; c.err_line = 14;
        c.con_bg = 30; c.con_hdr = 2; c.con_txt = 2; c.con_prompt = 6;
        c.st_bg = 2; c.st_txt = 1;
        c.dlg_bg = 27; c.dlg_hdr = 29; c.dlg_txt = 1; c.dlg_hi = 5;
    }
    return c;
}

typedef struct ToolbarBtn {
    const char *label;
    int id;
    int x, w;
} ToolbarBtn;

static const ToolbarBtn tb_defs[] = {
    {"New",    101, 0, 34},
    {"Open",   102, 0, 40},
    {"Save",   103, 0, 40},
    {"Run F5", 301, 0, 56},
    {"Step",   302, 0, 40},
    {"Stop",   303, 0, 40},
    {"Vars",   305, 0, 40},
    {"Out",    306, 0, 34},
    {"GitHub", 602, 0, 56},
    {"Mode",   401, 0, 40},
    {"Theme",  402, 0, 48},
    {"Help",   501, 0, 40},
    {NULL,     0,   0, 0}
};

static int is_basic_keyword(const char *w)
{
    static const char *const kws[] = {
        "ABS","AND","ANIMATE","APPEND","AREA","ASC","ASK","AT","ATN","AUDIO",
        "AUTO","BASE","BLOAD","BOX","BREAK","BSAVE","CDBL","CHAIN","CHDIR",
        "CHR$","CINT","CIRCLE","CLEAR","CLOSE","CLR","CMD","COMMON","CONT",
        "COS","CSNG","CURSOR","CVD","CVI","CVS","DATA","DEC","DEF","DELETE",
        "DIM","DIR","DIRECTORY","DRAW","DRAWMODE","EDIT","ELSE","END","EOF",
        "EQV","ERASE","ERL","ERR","ERR$","ERROR","EXECBASE","EXP","FIELD",
        "FIX","FN","FOLLOW","FONT","FOR","FRE","GET","GETKEY","GOSUB","GOTO",
        "GRAPHIC","GSHAPE","HELP","HEX$","IF","IMP","INPLAY","INPUT","INSTR",
        "INT","INVERSE","LEFT$","LEN","LET","LIBCALL","LINE","LINEPAT","LIST",
        "LOAD","LOC","LOCATE","LOF","LOG","LOG10","LSET","MAT","MERGE","MID$",
        "MKD$","MKI$","MKS$","MOD","MOUSE","NARRATE","NEW","NEXT","NOT","OCT$",
        "ON","OPEN","OPTION","OR","OUTLINE","PAINT","PATTERN","PEEK","PEEK_L",
        "PEEK_W","PENA","PENB","PENO","PERIOD","PI","PIXEL","POKE","POKE_L",
        "POKE_W","POS","PRINT","PUT","RANDOMIZE","READ","REM","RENAME",
        "RENUMBER","REPLACE","REPLACE$","RESTORE","RESUME","RETURN","RGB",
        "RGET","RIGHT$","RND","RPUT","RSET","RUN","SAVE","SCNCLR","SCRATCH",
        "SCREEN","SGN","SHELL","SIN","SLEEP","SOUND","SPACE$","SPC","SQR",
        "SSHAPE","STATUS","STEP","STOP","STR$","STRING$","SWAP","SYSTEM","TAB",
        "TAN","THEN","TO","TRACE","TRANSLATE$","TROFF","TRON","UNBREAK",
        "UNFOLLOW","UNTRACE","USING","VAL","VARPTR","VOLUME","WAVE","WEND",
        "WHILE","WIDTH","WINDOW","WRITE","XOR", NULL
    };
    int i;
    for (i = 0; kws[i]; ++i) {
        if (ab_str_icmp(w, kws[i]) == 0) return 1;
    }
    return 0;
}

static void draw_syntax_line(GfxContext *g, int x, int y, int max_x,
                             const char *text, const IdePaletteCols *c, uint8_t bg)
{
    const char *p = text;
    while (*p && x + 8 <= max_x) {
        if (*p == '\'') {
            while (*p && x + 8 <= max_x) {
                gfx_draw_char_raw(g, x, y, (unsigned char)*p++, c->cmt, bg, 1, 1);
                x += 8;
            }
            break;
        }
        if (*p == '"') {
            gfx_draw_char_raw(g, x, y, '"', c->str, bg, 1, 1);
            x += 8; p++;
            while (*p && *p != '"' && x + 8 <= max_x) {
                gfx_draw_char_raw(g, x, y, (unsigned char)*p++, c->str, bg, 1, 1);
                x += 8;
            }
            if (*p == '"' && x + 8 <= max_x) {
                gfx_draw_char_raw(g, x, y, '"', c->str, bg, 1, 1);
                x += 8; p++;
            }
            continue;
        }
        if (isdigit((unsigned char)*p) || (*p == '&' && strchr("HhOoBb", p[1]))) {
            uint8_t col = c->num;
            if (*p == '&') { gfx_draw_char_raw(g, x, y, (unsigned char)*p++, col, bg, 1, 1); x += 8; }
            while (*p && (isalnum((unsigned char)*p) || *p == '.') && x + 8 <= max_x) {
                gfx_draw_char_raw(g, x, y, (unsigned char)*p++, col, bg, 1, 1);
                x += 8;
            }
            continue;
        }
        if (isalpha((unsigned char)*p)) {
            char word[64];
            size_t wl = 0;
            const char *q = p;
            uint8_t col;
            while (isalnum((unsigned char)*q) || *q == '_' || *q == '$' || *q == '%' || *q == '!' || *q == '#') {
                if (wl + 1 < sizeof(word)) word[wl++] = *q;
                q++;
            }
            word[wl] = '\0';
            if (ab_str_icmp(word, "REM") == 0) {
                while (*p && x + 8 <= max_x) {
                    gfx_draw_char_raw(g, x, y, (unsigned char)*p++, c->cmt, bg, 1, 1);
                    x += 8;
                }
                break;
            }
            col = is_basic_keyword(word) ? c->kw : c->ed_txt;
            while (p < q && x + 8 <= max_x) {
                gfx_draw_char_raw(g, x, y, (unsigned char)*p++, col, bg, 1, 1);
                x += 8;
            }
            continue;
        }
        gfx_draw_char_raw(g, x, y, (unsigned char)*p++, c->op, bg, 1, 1);
        x += 8;
    }
}

void ide_console_append(IdeState *ide, const char *text, size_t len)
{
    size_t i;
    if (!ide || !text) return;
    if (ide->console_count == 0) ide->console_count = 1;
    for (i = 0; i < len; ++i) {
        char ch = text[i];
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (ide->console_count >= IDE_CONSOLE_LINES) {
                memmove(ide->console_lines[0], ide->console_lines[1],
                        (IDE_CONSOLE_LINES - 1) * sizeof(ide->console_lines[0]));
                ide->console_lines[IDE_CONSOLE_LINES - 1][0] = '\0';
            } else {
                ide->console_lines[ide->console_count][0] = '\0';
                ide->console_count++;
            }
        } else {
            char *cur = ide->console_lines[ide->console_count - 1];
            size_t cl = strlen(cur);
            if (cl + 1 < sizeof(ide->console_lines[0])) {
                cur[cl] = ch;
                cur[cl + 1] = '\0';
            }
        }
    }
}

static void ide_out_hook(void *ctx, const char *text, size_t len)
{
    IdeState *ide = (IdeState *)ctx;
    ide_console_append(ide, text, len);
}

static int ide_in_hook(void *ctx, const char *prompt, char *buf, size_t cap)
{
    IdeState *ide = (IdeState *)ctx;
    GfxEvent ev;
    size_t pos = 0;
    buf[0] = '\0';
    if (prompt && *prompt) ide_console_append(ide, prompt, strlen(prompt));
    ide_render(ide);
    for (;;) {
        if (gfx_plat_wait_event(ide->gfx, &ev, 50)) {
            if (ev.type == GFX_EVT_CLOSE) return -1;
            if (ev.type == GFX_EVT_KEY) {
                if (ev.key == 27 || ev.key == 3) return -1;
                if (ev.key == '\r' || ev.key == '\n') {
                    ide_console_append(ide, "\n", 1);
                    return (int)pos;
                }
                if (ev.key == '\b' && pos > 0) {
                    pos--;
                    buf[pos] = '\0';
                } else if (ev.key >= 32 && ev.key <= 126 && pos + 1 < cap) {
                    char ch = (char)ev.key;
                    buf[pos++] = ch;
                    buf[pos] = '\0';
                    ide_console_append(ide, &ch, 1);
                }
                ide_render(ide);
            }
        }
    }
}

void ide_sync_edit_buf_from_line(IdeState *ide)
{
    if (ide->cur_line >= 0 && (size_t)ide->cur_line < ide->ab->line_count) {
        snprintf(ide->edit_buf, sizeof(ide->edit_buf), "%s",
                 ide->ab->lines[ide->cur_line].text ? ide->ab->lines[ide->cur_line].text : "");
        if (ide->cur_col > (int)strlen(ide->edit_buf)) ide->cur_col = (int)strlen(ide->edit_buf);
        ide->is_new_line_input = 0;
    } else {
        ide->edit_buf[0] = '\0';
        ide->cur_col = 0;
        ide->is_new_line_input = 1;
    }
    ide->edit_dirty = 0;
}

void ide_commit_edit_buf(IdeState *ide)
{
    if (!ide->edit_dirty) return;
    if (ide->cur_line >= 0 && (size_t)ide->cur_line < ide->ab->line_count) {
        uint32_t ln = ide->ab->lines[ide->cur_line].lineno;
        if (ide->edit_buf[0] == '\0') {
            ab_prog_delete_line(ide->ab, ln);
            if (ide->cur_line >= (int)ide->ab->line_count && ide->cur_line > 0) {
                ide->cur_line--;
            }
        } else {
            ab_prog_set_line(ide->ab, ln, ide->edit_buf);
        }
    } else if (ide->edit_buf[0] != '\0') {
        uint32_t ln = 10;
        if (ide->ab->line_count > 0) {
            ln = ide->ab->lines[ide->ab->line_count - 1].lineno + 10;
        }
        ab_prog_set_line(ide->ab, ln, ide->edit_buf);
        ide->cur_line = (int)ide->ab->line_count - 1;
    }
    ide->edit_dirty = 0;
}

static void dir_cb(void *ctx, const char *name, int is_dir, uint32_t size)
{
    IdeState *ide = (IdeState *)ctx;
    if (ide->dir_count >= IDE_MAX_DIR_ITEMS) return;
    snprintf(ide->dir_items[ide->dir_count].name, 64, "%s", name);
    ide->dir_items[ide->dir_count].is_dir = is_dir;
    ide->dir_items[ide->dir_count].size = size;
    ide->dir_count++;
}

static void refresh_dir_listing(IdeState *ide)
{
    ide->dir_count = 0;
    ide->dir_sel = 0;
    ab_sys_list_dir(ide->dlg_dir, dir_cb, ide);
}

void ide_init_state(IdeState *ide, AbState *st, GfxContext *g)
{
    memset(ide, 0, sizeof(*ide));
    ide->ab = st;
    ide->gfx = g;
    ide->running = 1;
    ide->theme = IDE_THEME_CLASSIC;
    ide->toolbar_h = 18;
    ide->status_h = 13;
    ide->split_y = (g->height * 66) / 100;
    ide->next_auto_line = 10;
    snprintf(ide->dlg_dir, sizeof(ide->dlg_dir), "%.255s",
             st->current_dir[0] ? st->current_dir : ".");
    gh_config_init(&ide->gh_cfg, "");
    gh_config_load(&ide->gh_cfg, "ABasiC_github.cfg");
    snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "Not connected");
    ide_console_append(ide, "ABasiC 1.0 (Amiga 68060 RTG/AGA) - MetaComCo Rev-A\n", 51);
    ide_console_append(ide, "F5=Run  F6=Vars  F8=Step  F10=Output  Ctrl+G=GitHub  F1=Help\nReady\n", 68);
    ide_sync_edit_buf_from_line(ide);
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
                             const char *text, uint8_t fg, uint8_t bg)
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
        gfx_draw_text_raw(g, x, y, line, fg, bg, 0, 1);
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

static void draw_dialog(IdeState *ide, const IdePaletteCols *c)
{
    GfxContext *g = ide->gfx;
    int dw = g->width > 420 ? 400 : g->width - 20;
    int dh = g->height > 220 ? 190 : g->height - 30;
    int dx = (g->width - dw) / 2;
    int dy = (g->height - dh) / 2;
    char title_buf[80];
    const char *title = "Dialog";

    if (ide->dialog == IDE_DLG_HELP) {
        int list_w, list_top, rows;
        help_dlg_geom(g, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
    }

    switch (ide->dialog) {
    case IDE_DLG_OPEN:      title = "Open ABasiC Program"; break;
    case IDE_DLG_SAVE:      title = "Save ABasiC Program"; break;
    case IDE_DLG_FIND:      title = "Find Text"; break;
    case IDE_DLG_RENUM:     title = "Renumber (start,step)"; break;
    case IDE_DLG_VARS:      title = "Variable Watch"; break;
    case IDE_DLG_HELP:
        snprintf(title_buf, sizeof(title_buf), "ABasiC Online Help (%d/%d)", ide->help_count, help_count());
        title = title_buf;
        break;
    case IDE_DLG_ABOUT:     title = "About ABasiC 68060"; break;
    case IDE_DLG_GH_CFG:    title = "GitHub Configuration"; break;
    case IDE_DLG_GH_BROWSE: title = "GitHub Browse / Pull"; break;
    case IDE_DLG_GH_PUSH:   title = "GitHub Push / Commit"; break;
    default: return;
    }

    gfx_fill_rect_raw(g, dx + 3, dy + 3, dw, dh, 1); /* shadow */
    gfx_fill_rect_raw(g, dx, dy, dw, dh, c->dlg_bg);
    gfx_rect_raw(g, dx, dy, dw, dh, 2);
    gfx_fill_rect_raw(g, dx + 1, dy + 1, dw - 2, 13, c->dlg_hdr);
    gfx_draw_text_raw(g, dx + 6, dy + 3, title, 2, c->dlg_hdr, 0, 1);

    if (ide->dialog == IDE_DLG_OPEN || ide->dialog == IDE_DLG_SAVE) {
        int i, max_rows = (dh - 60) / 10;
        char info[80];
        snprintf(info, sizeof(info), "Dir: %.42s", ide->dlg_dir);
        gfx_draw_text_raw(g, dx + 8, dy + 20, info, c->dlg_txt, c->dlg_bg, 0, 1);
        for (i = 0; i < ide->dir_count && i < max_rows; ++i) {
            char row[64];
            uint8_t rbg = (i == ide->dir_sel) ? c->dlg_hi : c->dlg_bg;
            gfx_fill_rect_raw(g, dx + 8, dy + 32 + i * 10, dw - 16, 10, rbg);
            snprintf(row, sizeof(row), "%s%.36s",
                     ide->dir_items[i].is_dir ? "[DIR] " : "      ",
                     ide->dir_items[i].name);
            gfx_draw_text_raw(g, dx + 10, dy + 33 + i * 10, row, c->dlg_txt, rbg, 0, 1);
        }
        gfx_fill_rect_raw(g, dx + 8, dy + dh - 24, dw - 16, 14, 2);
        gfx_rect_raw(g, dx + 8, dy + dh - 24, dw - 16, 14, 1);
        gfx_draw_text_raw(g, dx + 12, dy + dh - 21, ide->dlg_input, 1, 2, 0, 1);
    } else if (ide->dialog == IDE_DLG_FIND || ide->dialog == IDE_DLG_RENUM) {
        gfx_draw_text_raw(g, dx + 12, dy + 36,
                          ide->dialog == IDE_DLG_FIND ? "Search string:" : "New start, step (e.g. 10,10):",
                          c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_fill_rect_raw(g, dx + 12, dy + 54, dw - 24, 16, 2);
        gfx_rect_raw(g, dx + 12, dy + 54, dw - 24, 16, 1);
        gfx_draw_text_raw(g, dx + 16, dy + 58, ide->dlg_input, 1, 2, 0, 1);
        gfx_draw_text_raw(g, dx + 12, dy + 84, "Press Return to confirm, Esc to cancel",
                          c->dlg_txt, c->dlg_bg, 0, 1);
    } else if (ide->dialog == IDE_DLG_VARS) {
        AbVar *v = ide->ab->vars;
        int y = dy + 22;
        int shown = 0;
        while (v && y + 10 < dy + dh - 14) {
            char line[64];
            if (v->is_array) {
                snprintf(line, sizeof(line), "%-14s ARRAY (%lu elems)",
                         v->name, (unsigned long)v->total_elems);
            } else if (v->type == AB_TYPE_STR) {
                snprintf(line, sizeof(line), "%-14s = \"%.24s\"",
                         v->name, v->scalar.s.hdr.data ? v->scalar.s.hdr.data : "");
            } else {
                AbValue val = ab_read_elem(v, &v->scalar);
                char nb[32];
                ab_format_number(ab_val_to_double(ide->ab, &val), v->type, nb, sizeof(nb));
                snprintf(line, sizeof(line), "%-14s = %s", v->name, nb);
            }
            gfx_draw_text_raw(g, dx + 10, y, line, c->dlg_txt, c->dlg_bg, 0, 1);
            y += 10;
            shown++;
            v = v->next;
        }
        if (!shown) {
            gfx_draw_text_raw(g, dx + 10, y, "(No variables defined yet)", c->dlg_txt, c->dlg_bg, 0, 1);
        }
        gfx_draw_text_raw(g, dx + 10, dy + dh - 14, "Esc/Return to close", c->dlg_txt, c->dlg_bg, 0, 1);
    } else if (ide->dialog == IDE_DLG_HELP) {
        int i, list_w, list_top, rows, det_x, det_w, max_cols, max_y;
        char cat_lbl[32];
        help_dlg_geom(g, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
        det_x = dx + list_w + 14;
        det_w = dw - list_w - 22;
        max_cols = det_w / 8;
        max_y = dy + dh - 16;

        /* Category pill */
        snprintf(cat_lbl, sizeof(cat_lbl), "Cat: %s", help_category_short((HelpCategory)ide->help_cat));
        gfx_fill_rect_raw(g, dx + 6, dy + 17, 126, 14, c->dlg_hi);
        gfx_rect_raw(g, dx + 6, dy + 17, 126, 14, 1);
        gfx_draw_text_raw(g, dx + 11, dy + 20, cat_lbl, c->dlg_txt, c->dlg_hi, 0, 1);

        /* Search box */
        gfx_draw_text_raw(g, dx + 140, dy + 20, "Search:", c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_fill_rect_raw(g, dx + 198, dy + 17, dw - 206, 14, 2);
        gfx_rect_raw(g, dx + 198, dy + 17, dw - 206, 14, 1);
        gfx_draw_text_raw(g, dx + 202, dy + 20, ide->help_query, 1, 2, 0, 1);

        /* Left scrollable topic list */
        gfx_fill_rect_raw(g, dx + 6, list_top - 2, list_w, dh - 52, c->ed_bg);
        gfx_rect_raw(g, dx + 6, list_top - 2, list_w, dh - 52, 1);
        if (ide->help_sel < ide->help_scroll) ide->help_scroll = ide->help_sel;
        if (ide->help_sel >= ide->help_scroll + rows) ide->help_scroll = ide->help_sel - rows + 1;
        if (ide->help_scroll < 0) ide->help_scroll = 0;

        for (i = 0; i < rows && ide->help_scroll + i < ide->help_count; ++i) {
            int idx = ide->help_scroll + i;
            const HelpEntry *e = help_get(ide->help_matches[idx]);
            int yy = list_top + i * 10;
            uint8_t rbg = (idx == ide->help_sel) ? c->dlg_hi : c->ed_bg;
            uint8_t rfg = (idx == ide->help_sel) ? c->dlg_txt : c->ed_txt;
            char item[24];
            if (!e) continue;
            if (idx == ide->help_sel) {
                gfx_fill_rect_raw(g, dx + 7, yy - 1, list_w - 2, 10, rbg);
            }
            snprintf(item, sizeof(item), "%.19s", e->name);
            gfx_draw_text_raw(g, dx + 10, yy, item, rfg, rbg, 0, 1);
        }
        if (ide->help_count == 0) {
            gfx_draw_text_raw(g, dx + 12, list_top + 6, "(no matches)", c->ed_ln, c->ed_bg, 0, 1);
        }

        /* Right detail pane */
        gfx_fill_rect_raw(g, det_x - 4, list_top - 2, det_w + 6, dh - 52, c->ed_bg);
        gfx_rect_raw(g, det_x - 4, list_top - 2, det_w + 6, dh - 52, 1);
        if (ide->help_count > 0 && ide->help_sel >= 0 && ide->help_sel < ide->help_count) {
            const HelpEntry *e = help_get(ide->help_matches[ide->help_sel]);
            if (e) {
                int y = list_top + 2;
                char hdr[96];
                snprintf(hdr, sizeof(hdr), "%s  [%s / %s]",
                         e->name, e->kind, help_category_short(e->cat));
                y = draw_wrapped_text(g, det_x, y, max_cols, max_y, hdr, c->kw, c->ed_bg);
                y += 3;
                if (y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Syntax:", c->ed_ln, c->ed_bg, 0, 1);
                    y += 10;
                    y = draw_wrapped_text(g, det_x, y, max_cols, max_y, e->syntax, c->num, c->ed_bg);
                    y += 3;
                }
                if (y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Description:", c->ed_ln, c->ed_bg, 0, 1);
                    y += 10;
                    y = draw_wrapped_text(g, det_x, y, max_cols, max_y, e->summary, c->ed_txt, c->ed_bg);
                    y += 3;
                }
                if (e->details && e->details[0] && y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Notes:", c->ed_ln, c->ed_bg, 0, 1);
                    y += 10;
                    y = draw_wrapped_text(g, det_x, y, max_cols, max_y, e->details, c->ed_txt, c->ed_bg);
                    y += 3;
                }
                if (e->example && e->example[0] && y + 10 <= max_y) {
                    gfx_draw_text_raw(g, det_x, y, "Example:", c->ed_ln, c->ed_bg, 0, 1);
                    y += 10;
                    draw_wrapped_text(g, det_x, y, max_cols, max_y, e->example, c->str, c->ed_bg);
                }
            }
        }
        gfx_draw_text_raw(g, dx + 8, dy + dh - 13,
                          "Up/Dn/Pg:Nav  Tab/L/R:Cat  Type:Search  Enter:To Con  Esc:Close",
                          c->dlg_txt, c->dlg_bg, 0, 1);
    } else if (ide->dialog == IDE_DLG_ABOUT) {
        char buf[96];
        snprintf(buf, sizeof(buf), "ABasiC v%s (%s)", ABASIC_VERSION, ABASIC_DATE);
        gfx_draw_text_raw(g, dx + 16, dy + 32, buf, c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_draw_text_raw(g, dx + 16, dy + 48, "MetaComCo Amiga ABasiC + Rev-A Errata", c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_draw_text_raw(g, dx + 16, dy + 64, "Target: Motorola 68060 + FPU (RTG/AGA)", c->dlg_txt, c->dlg_bg, 0, 1);
        snprintf(buf, sizeof(buf), "Display: %.64s", g->mode_desc);
        gfx_draw_text_raw(g, dx + 16, dy + 80, buf, c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_draw_text_raw(g, dx + 16, dy + 104, "GitHub: AmiSSL v5 + bsdsocket v4", c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_draw_text_raw(g, dx + 16, dy + dh - 18, "Press Esc or Return to close", c->dlg_txt, c->dlg_bg, 0, 1);
    } else if (ide->dialog == IDE_DLG_GH_CFG) {
        static const char *const flabels[4] = { "Repo (o/r):", "Branch:", "Path:", "Token(PAT):" };
        char masked[160];
        int i;
        for (i = 0; i < 4; ++i) {
            int yy = dy + 24 + i * 26;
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
            gfx_draw_text_raw(g, dx + 8, yy + 3, flabels[i], c->dlg_txt, c->dlg_bg, 0, 1);
            gfx_fill_rect_raw(g, dx + 104, yy, dw - 114, 14, 2);
            gfx_rect_raw(g, dx + 104, yy, dw - 114, 14, i == ide->gh_field ? c->kw : 1);
            gfx_draw_text_raw(g, dx + 108, yy + 3, val, 1, 2, 0, 1);
        }
        gfx_draw_text_raw(g, dx + 8, dy + 136, ide->gh_status_msg, c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Tab/Up/Dn: Field  Enter: Save  Esc: Cancel", c->dlg_txt, c->dlg_bg, 0, 1);
    } else if (ide->dialog == IDE_DLG_GH_BROWSE) {
        int i, max_rows = (dh - 50) / 10;
        int total = ide->gh_count + (ide->gh_dir[0] ? 1 : 0);
        char info[128];
        snprintf(info, sizeof(info), "%.24s @ %.10s / %.14s",
                 ide->gh_cfg.repo[0] ? ide->gh_cfg.repo : "(no repo)",
                 ide->gh_cfg.branch, ide->gh_dir);
        gfx_draw_text_raw(g, dx + 8, dy + 20, info, c->dlg_txt, c->dlg_bg, 0, 1);
        for (i = 0; i < total && i < max_rows; ++i) {
            char row[80];
            uint8_t rbg = (i == ide->gh_sel) ? c->dlg_hi : c->dlg_bg;
            gfx_fill_rect_raw(g, dx + 8, dy + 34 + i * 10, dw - 16, 10, rbg);
            if (ide->gh_dir[0] && i == 0) {
                snprintf(row, sizeof(row), "[DIR] ..");
            } else {
                int idx = ide->gh_dir[0] ? (i - 1) : i;
                snprintf(row, sizeof(row), "%s%.36s",
                         ide->gh_items[idx].is_dir ? "[DIR] " : "      ",
                         ide->gh_items[idx].name);
            }
            gfx_draw_text_raw(g, dx + 10, dy + 35 + i * 10, row, c->dlg_txt, rbg, 0, 1);
        }
        if (total == 0) {
            gfx_draw_text_raw(g, dx + 10, dy + 44, "(empty or press C to Configure)", c->dlg_txt, c->dlg_bg, 0, 1);
        }
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Enter: Open/Pull  C: Cfg  Esc: Close", c->dlg_txt, c->dlg_bg, 0, 1);
    } else if (ide->dialog == IDE_DLG_GH_PUSH) {
        gfx_draw_text_raw(g, dx + 8, dy + 30, "Remote Path:", c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_fill_rect_raw(g, dx + 112, dy + 27, dw - 122, 14, 2);
        gfx_rect_raw(g, dx + 112, dy + 27, dw - 122, 14, ide->gh_field == 0 ? c->kw : 1);
        gfx_draw_text_raw(g, dx + 116, dy + 30, ide->gh_push_path, 1, 2, 0, 1);

        gfx_draw_text_raw(g, dx + 8, dy + 60, "Commit Msg:", c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_fill_rect_raw(g, dx + 112, dy + 57, dw - 122, 14, 2);
        gfx_rect_raw(g, dx + 112, dy + 57, dw - 122, 14, ide->gh_field == 1 ? c->kw : 1);
        gfx_draw_text_raw(g, dx + 116, dy + 60, ide->gh_commit_msg, 1, 2, 0, 1);

        gfx_draw_text_raw(g, dx + 8, dy + 94, ide->gh_status_msg, c->dlg_txt, c->dlg_bg, 0, 1);
        gfx_draw_text_raw(g, dx + 8, dy + dh - 14, "Tab: Field  Enter: Push  Esc: Cancel", c->dlg_txt, c->dlg_bg, 0, 1);
    }
}

void ide_render(IdeState *ide)
{
    GfxContext *g = ide->gfx;
    IdePaletteCols c = get_theme_cols(ide->theme);
    int tx = 4, i;
    int ed_top = ide->toolbar_h;
    int ed_h = ide->split_y - ed_top;
    int line_h = 10;
    int vis_rows = ed_h / line_h;
    int gutter_w = 56;
    int con_top = ide->split_y + 12;
    int con_h = g->height - ide->status_h - con_top;
    int con_rows = (con_h - 14) / line_h;

    if (ide->show_gfx_out && ide->out_fb_backup && ide->out_w == g->width && ide->out_h == g->height) {
        memcpy(g->fb, ide->out_fb_backup, (size_t)g->width * (size_t)g->height);
        gfx_fill_rect_raw(g, 0, g->height - 12, g->width, 12, 1);
        gfx_draw_text_raw(g, 6, g->height - 10, "Graphics Output - Press F10 / Esc / Click to return to IDE", 6, 1, 0, 1);
        gfx_plat_present(g);
        return;
    }

    /* 1. Toolbar */
    gfx_fill_rect_raw(g, 0, 0, g->width, ide->toolbar_h, c.tb_bg);
    gfx_hline_raw(g, 0, ide->toolbar_h - 1, g->width, 1);
    for (i = 0; tb_defs[i].label; ++i) {
        if (tx + tb_defs[i].w > g->width - 2) break;
        gfx_fill_rect_raw(g, tx, 2, tb_defs[i].w, ide->toolbar_h - 4, c.tb_btn);
        gfx_rect_raw(g, tx, 2, tb_defs[i].w, ide->toolbar_h - 4, 1);
        gfx_draw_text_raw(g, tx + 3, 5, tb_defs[i].label, c.tb_txt, c.tb_btn, 0, 1);
        tx += tb_defs[i].w + 2;
    }

    /* 2. Editor pane */
    gfx_fill_rect_raw(g, 0, ed_top, gutter_w, ed_h, c.ed_gutter);
    gfx_fill_rect_raw(g, gutter_w, ed_top, g->width - gutter_w, ed_h, c.ed_bg);
    gfx_vline_raw(g, gutter_w - 1, ed_top, ed_h, 1);

    if (ide->cur_line < ide->scroll_row) ide->scroll_row = ide->cur_line;
    if (ide->cur_line >= ide->scroll_row + vis_rows) ide->scroll_row = ide->cur_line - vis_rows + 1;
    if (ide->scroll_row < 0) ide->scroll_row = 0;

    for (i = 0; i < vis_rows; ++i) {
        int li = ide->scroll_row + i;
        int y = ed_top + i * line_h + 1;
        uint8_t row_bg = c.ed_bg;
        if ((size_t)li < ide->ab->line_count) {
            AbLine *ln = &ide->ab->lines[li];
            char lnbuf[16];
            const char *txt = (li == ide->cur_line) ? ide->edit_buf : (ln->text ? ln->text : "");
            if (ide->ab->last_erl == ln->lineno && ide->ab->last_err != 0) row_bg = c.err_line;
            else if (li == ide->cur_line && !ide->focus_console) row_bg = c.ed_cur;
            if (row_bg != c.ed_bg) {
                gfx_fill_rect_raw(g, gutter_w, y - 1, g->width - gutter_w, line_h, row_bg);
            }
            if (ln->breakpoint) {
                gfx_fill_rect_raw(g, 3, y + 1, 6, 6, c.bp);
            }
            snprintf(lnbuf, sizeof(lnbuf), "%5lu", (unsigned long)ln->lineno);
            gfx_draw_text_raw(g, 10, y, lnbuf, c.ed_ln, c.ed_gutter, 0, 1);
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
                        int hx0 = gutter_w + 4 + s0 * 8;
                        int hx1 = gutter_w + 4 + s1 * 8;
                        if (hx0 < gutter_w) hx0 = gutter_w;
                        if (hx1 > g->width) hx1 = g->width;
                        if (hx1 > hx0) gfx_fill_rect_raw(g, hx0, y - 1, hx1 - hx0, line_h, 3);
                    }
                }
            }
            draw_syntax_line(g, gutter_w + 4, y, g->width - 4, txt, &c, row_bg);
            if (!ide->focus_console && li == ide->cur_line && ide->dialog == IDE_DLG_NONE) {
                int cx = gutter_w + 4 + ide->cur_col * 8;
                if (cx < g->width - 8) gfx_fill_rect_raw(g, cx, y, 2, 8, 6);
            }
        } else if (li == 0 && ide->ab->line_count == 0) {
            gfx_draw_text_raw(g, gutter_w + 4, y, ide->edit_buf, c.ed_txt, c.ed_bg, 0, 1);
            if (!ide->focus_console && ide->dialog == IDE_DLG_NONE) {
                gfx_fill_rect_raw(g, gutter_w + 4 + ide->cur_col * 8, y, 2, 8, 6);
            }
        }
    }

    /* 3. Split header bar */
    gfx_fill_rect_raw(g, 0, ide->split_y, g->width, 12, c.con_hdr);
    gfx_draw_text_raw(g, 6, ide->split_y + 2,
                      ide->focus_console ? "IMMEDIATE / CONSOLE [ACTIVE]" : "IMMEDIATE / CONSOLE (Tab to focus)",
                      c.con_hdr == 2 ? 1 : 2, c.con_hdr, 0, 1);

    /* 4. Console pane */
    gfx_fill_rect_raw(g, 0, con_top, g->width, con_h, c.con_bg);
    {
        int start = ide->console_count - con_rows;
        if (start < 0) start = 0;
        for (i = 0; i < con_rows && (start + i) < ide->console_count; ++i) {
            gfx_draw_text_raw(g, 4, con_top + 2 + i * line_h,
                              ide->console_lines[start + i], c.con_txt, c.con_bg, 0, 1);
        }
        /* Prompt input row */
        {
            int py = g->height - ide->status_h - 11;
            gfx_hline_raw(g, 0, py - 2, g->width, 1);
            gfx_draw_text_raw(g, 4, py, ">", c.con_prompt, c.con_bg, 0, 1);
            gfx_draw_text_raw(g, 14, py, ide->cmd_buf, c.con_txt, c.con_bg, 0, 1);
            if (ide->focus_console && ide->dialog == IDE_DLG_NONE) {
                int cx = 14 + ide->cmd_pos * 8;
                if (cx < g->width - 8) gfx_fill_rect_raw(g, cx, py, 2, 8, 6);
            }
        }
    }

    /* 5. Status bar */
    {
        int sy = g->height - ide->status_h;
        char status[160];
        const char *fn = ide->ab->current_file[0] ? ide->ab->current_file : "Untitled.bas";
        const char *slash = strrchr(fn, '/');
        if (slash) fn = slash + 1;
        gfx_fill_rect_raw(g, 0, sy, g->width, ide->status_h, c.st_bg);
        snprintf(status, sizeof(status), "%.28s%s | Ln:%d/%lu | 68060/FPU | %.24s | %s",
                 fn, ide->ab->dirty ? "*" : "",
                 ide->cur_line + 1, (unsigned long)ide->ab->line_count,
                 g->mode_desc,
                 ide->ab->paused ? "PAUSED" : "READY");
        gfx_draw_text_raw(g, 4, sy + 2, status, c.st_txt, c.st_bg, 0, 1);
    }

    if (ide->dialog != IDE_DLG_NONE) {
        draw_dialog(ide, &c);
    }

    gfx_plat_present(g);
}

static void run_from_ide(IdeState *ide, int step_only)
{
    ide_commit_edit_buf(ide);
    if (ide->ab->line_count == 0) {
        ide_console_append(ide, "No program in memory.\n", 22);
        return;
    }
    ide->ab->io_ctx = ide;
    ide->ab->out_fn = ide_out_hook;
    ide->ab->in_fn = ide_in_hook;
    ide->ab->has_graphics_output = 0;

    /* Save IDE screen buffer before program draws graphics */
    if (!ide->ide_fb_backup) {
        ide->ide_fb_backup = (uint8_t *)malloc((size_t)ide->gfx->width * (size_t)ide->gfx->height);
    }
    if (ide->ide_fb_backup) {
        memcpy(ide->ide_fb_backup, ide->gfx->fb, (size_t)ide->gfx->width * (size_t)ide->gfx->height);
    }

    /* Mark gfx non-IDE temporarily so BASIC graphics commands draw cleanly */
    ide->gfx->is_ide = 0;
    if (step_only) {
        ab_step_program(ide->ab);
    } else {
        ab_run_program(ide->ab, 0, 1);
    }
    ide->gfx->is_ide = 1;

    if (ide->ab->has_graphics_output) {
        free(ide->out_fb_backup);
        ide->out_fb_backup = (uint8_t *)malloc((size_t)ide->gfx->width * (size_t)ide->gfx->height);
        if (ide->out_fb_backup) {
            memcpy(ide->out_fb_backup, ide->gfx->fb, (size_t)ide->gfx->width * (size_t)ide->gfx->height);
            ide->out_w = ide->gfx->width;
            ide->out_h = ide->gfx->height;
            ide->has_out_backup = 1;
            ide->show_gfx_out = 1;
        }
    }
    if (ide->ide_fb_backup) {
        memcpy(ide->gfx->fb, ide->ide_fb_backup, (size_t)ide->gfx->width * (size_t)ide->gfx->height);
    }
}

static void dispatch_action(IdeState *ide, int id)
{
    switch (id) {
    case 101: /* New */
        ab_prog_clear(ide->ab);
        ab_vars_clear(ide->ab, 0);
        ide->cur_line = 0; ide->cur_col = 0; ide->scroll_row = 0;
        ide_sync_edit_buf_from_line(ide);
        ide_console_append(ide, "New program.\n", 13);
        break;
    case 102: { /* Open via unified file browser */
        extern int ab_plat_file_req(int is_save, const char *title, const char *init_file, char *out_path, size_t cap) __attribute__((weak));
        char chosen[256];
        if (ab_plat_file_req && ab_plat_file_req(0, "Open ABasiC Program", "", chosen, sizeof(chosen)) > 0) {
            if (ab_prog_load(ide->ab, chosen, 0, 1) == 0) {
                ide->cur_line = 0; ide->cur_col = 0; ide->scroll_row = 0;
                ide->sel_active = 0;
                ide_sync_edit_buf_from_line(ide);
                ide_console_append(ide, "Loaded.\n", 8);
            } else {
                ide_console_append(ide, "Load failed.\n", 13);
            }
        } else if (!ab_plat_file_req) {
            ide->dialog = IDE_DLG_OPEN;
            ide->dlg_input[0] = '\0'; ide->dlg_pos = 0;
            refresh_dir_listing(ide);
        }
        break;
    }
    case 103: /* Save */
        ide_commit_edit_buf(ide);
        if (ide->ab->current_file[0]) {
            ab_prog_save(ide->ab, ide->ab->current_file, 1, 1);
            ide_console_append(ide, "Saved.\n", 7);
        } else {
            extern int ab_plat_file_req(int is_save, const char *title, const char *init_file, char *out_path, size_t cap) __attribute__((weak));
            char chosen[256];
            if (ab_plat_file_req && ab_plat_file_req(1, "Save ABasiC Program", "untitled.bas", chosen, sizeof(chosen)) > 0) {
                ab_prog_save(ide->ab, chosen, 1, 1);
                ide_console_append(ide, "Saved.\n", 7);
            } else if (!ab_plat_file_req) {
                ide->dialog = IDE_DLG_SAVE;
                snprintf(ide->dlg_input, sizeof(ide->dlg_input), "untitled.bas");
                ide->dlg_pos = (int)strlen(ide->dlg_input);
                refresh_dir_listing(ide);
            }
        }
        break;
    case 104: { /* Save As */
        extern int ab_plat_file_req(int is_save, const char *title, const char *init_file, char *out_path, size_t cap) __attribute__((weak));
        char chosen[256];
        ide_commit_edit_buf(ide);
        if (ab_plat_file_req && ab_plat_file_req(1, "Save ABasiC Program As", ide->ab->current_file[0] ? ide->ab->current_file : "untitled.bas", chosen, sizeof(chosen)) > 0) {
            ab_prog_save(ide->ab, chosen, 1, 1);
            ide_console_append(ide, "Saved.\n", 7);
        } else if (!ab_plat_file_req) {
            ide->dialog = IDE_DLG_SAVE;
            snprintf(ide->dlg_input, sizeof(ide->dlg_input), "%.255s",
                     ide->ab->current_file[0] ? ide->ab->current_file : "untitled.bas");
            ide->dlg_pos = (int)strlen(ide->dlg_input);
            refresh_dir_listing(ide);
        }
        break;
    }
    case 109: /* Quit */
        ide->running = 0;
        break;
    case 201: /* Cut selection or line */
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
                break;
            }
        }
        snprintf(ide->clipboard, sizeof(ide->clipboard), "%s", ide->edit_buf);
        if ((size_t)ide->cur_line < ide->ab->line_count) {
            ab_prog_delete_line(ide->ab, ide->ab->lines[ide->cur_line].lineno);
            if (ide->cur_line >= (int)ide->ab->line_count && ide->cur_line > 0) ide->cur_line--;
            ide->sel_active = 0;
            ide_sync_edit_buf_from_line(ide);
        }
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
            if (l + pl < ABASIC_MAX_LINE_LEN) {
                memmove(ide->edit_buf + ide->cur_col + pl, ide->edit_buf + ide->cur_col, (size_t)(l - ide->cur_col + 1));
                memcpy(ide->edit_buf + ide->cur_col, ide->clipboard, (size_t)pl);
                ide->cur_col += pl;
                ide->edit_dirty = 1;
            } else {
                snprintf(ide->edit_buf, sizeof(ide->edit_buf), "%s", ide->clipboard);
                ide->edit_dirty = 1;
                ide_commit_edit_buf(ide);
            }
        }
        break;
    case 204: /* Find */
        ide->dialog = IDE_DLG_FIND;
        ide->dlg_input[0] = '\0'; ide->dlg_pos = 0;
        break;
    case 205: /* Renumber */
        ide->dialog = IDE_DLG_RENUM;
        snprintf(ide->dlg_input, sizeof(ide->dlg_input), "10,10");
        ide->dlg_pos = 5;
        break;
    case 301: /* Run */
        run_from_ide(ide, 0);
        break;
    case 302: /* Step */
        run_from_ide(ide, 1);
        break;
    case 303: /* Stop */
        ide->ab->running = 0;
        ide->ab->paused = 0;
        break;
    case 304: /* Breakpoint toggle */
        if ((size_t)ide->cur_line < ide->ab->line_count) {
            ide->ab->lines[ide->cur_line].breakpoint ^= 1;
        }
        break;
    case 305: /* Vars */
        ide->dialog = IDE_DLG_VARS;
        break;
    case 306: /* Toggle graphics output */
        if (ide->has_out_backup) ide->show_gfx_out ^= 1;
        else ide_console_append(ide, "(No graphics output yet)\n", 25);
        break;
    case 401: /* Toggle RTG/AGA display preference */
        ide->ab->display_pref = (ide->ab->display_pref == GFX_DISPLAY_AGA)
                                    ? GFX_DISPLAY_RTG : GFX_DISPLAY_AGA;
        {
            char msg[80];
            snprintf(msg, sizeof(msg), "Display preference set to %s.\n",
                     ide->ab->display_pref == GFX_DISPLAY_AGA ? "AGA" : "RTG");
            ide_console_append(ide, msg, strlen(msg));
        }
        break;
    case 402: /* Cycle theme */
        ide->theme = (ide->theme + 1) % 3;
        break;
    case 501: /* Context-sensitive Online Help */
        ide_help_open(ide, 1);
        break;
    case 503: /* Full Help Index */
        ide_help_open(ide, 0);
        break;
    case 502: /* About */
        ide->dialog = IDE_DLG_ABOUT;
        break;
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
        if (gh_list_contents(&ide->gh_cfg, ide->gh_dir, "ABasiC-IDE/1.0",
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
        snprintf(ide->gh_commit_msg, sizeof(ide->gh_commit_msg), "Update from ABasiC IDE");
        ide->gh_field = 0;
        ide->dialog = IDE_DLG_GH_PUSH;
        break;
    case 604: { /* GitHub Test Connection */
        char sum[160], err[160];
        if (gh_test_connection(&ide->gh_cfg, "ABasiC-IDE/1.0",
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
    }
}

static void gh_load_pulled_text(IdeState *ide, const char *text, const char *remote_path, const char *sha)
{
    const char *p = text ? text : "";
    uint32_t auto_ln = 10;
    ab_prog_clear(ide->ab);
    while (*p) {
        char line[ABASIC_MAX_LINE_LEN + 1];
        size_t i = 0;
        const char *q;
        while (*p && *p != '\n' && *p != '\r' && i + 1 < sizeof(line)) line[i++] = *p++;
        line[i] = '\0';
        if (*p == '\r') p++;
        if (*p == '\n') p++;
        q = line;
        while (*q == ' ' || *q == '\t') q++;
        if (!*q) continue;
        if (isdigit((unsigned char)*q)) {
            uint32_t ln = 0;
            while (isdigit((unsigned char)*q)) { ln = ln * 10U + (uint32_t)(*q - '0'); q++; }
            while (*q == ' ' || *q == '\t') q++;
            if (ln > 0) {
                ab_prog_set_line(ide->ab, ln, q);
                if (ln >= auto_ln) auto_ln = ln + 10;
            }
        } else {
            ab_prog_set_line(ide->ab, auto_ln, q);
            auto_ln += 10;
        }
    }
    snprintf(ide->ab->current_file, sizeof(ide->ab->current_file), "%.511s", remote_path);
    snprintf(ide->gh_cfg.remote_path, sizeof(ide->gh_cfg.remote_path), "%.255s", remote_path);
    if (sha) snprintf(ide->gh_cfg.last_sha, sizeof(ide->gh_cfg.last_sha), "%.63s", sha);
    ide->ab->dirty = 0;
    ide->cur_line = 0;
    ide->cur_col = 0;
    ide_sync_edit_buf_from_line(ide);
    gh_config_save(&ide->gh_cfg, "ABasiC_github.cfg");
}

static char *gh_serialize_program(const AbState *ab, size_t *out_len)
{
    size_t i, cap = 256, len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;
    buf[0] = '\0';
    for (i = 0; i < ab->line_count; ++i) {
        char prefix[32];
        const char *txt = ab->lines[i].text ? ab->lines[i].text : "";
        size_t pl = (size_t)snprintf(prefix, sizeof(prefix), "%lu ", (unsigned long)ab->lines[i].lineno);
        size_t tl = strlen(txt);
        if (len + pl + tl + 2 >= cap) {
            size_t ncap = (len + pl + tl + 2) * 2;
            char *tmp = (char *)realloc(buf, ncap);
            if (!tmp) { free(buf); return NULL; }
            buf = tmp;
            cap = ncap;
        }
        memcpy(buf + len, prefix, pl); len += pl;
        memcpy(buf + len, txt, tl); len += tl;
        buf[len++] = '\n';
    }
    buf[len] = '\0';
    if (out_len) *out_len = len;
    return buf;
}

int ide_handle_event(IdeState *ide, const GfxEvent *ev)
{
    if (!ev) return 0;
    if (ev->type == GFX_EVT_CLOSE) {
        ide->running = 0;
        return 1;
    }
    if (ev->type == GFX_EVT_MENU) {
        dispatch_action(ide, ev->menu_id);
        return 1;
    }

    if (ide->show_gfx_out) {
        if (ev->type == GFX_EVT_KEY || ev->type == GFX_EVT_MOUSE_DOWN) {
            ide->show_gfx_out = 0;
            return 1;
        }
        return 0;
    }

    if (ide->dialog != IDE_DLG_NONE) {
        if (ev->type == GFX_EVT_KEY) {
            if (ev->key == 27) {
                ide->dialog = IDE_DLG_NONE;
                return 1;
            }
            if (ide->dialog == IDE_DLG_VARS || ide->dialog == IDE_DLG_ABOUT) {
                if (ev->key == '\r' || ev->key == '\n' || ev->key == ' ') ide->dialog = IDE_DLG_NONE;
                return 1;
            }
            if (ide->dialog == IDE_DLG_HELP) {
                int dx, dy, dw, dh, list_w, list_top, rows;
                int k = ev->key;
                help_dlg_geom(ide->gfx, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
                if (k == GFX_KEY_UP) {
                    if (ide->help_sel > 0) ide->help_sel--;
                    return 1;
                }
                if (k == GFX_KEY_DOWN) {
                    if (ide->help_sel + 1 < ide->help_count) ide->help_sel++;
                    return 1;
                }
                if (k == GFX_KEY_PGUP) {
                    ide->help_sel -= rows;
                    if (ide->help_sel < 0) ide->help_sel = 0;
                    return 1;
                }
                if (k == GFX_KEY_PGDN) {
                    ide->help_sel += rows;
                    if (ide->help_sel >= ide->help_count) {
                        ide->help_sel = ide->help_count > 0 ? ide->help_count - 1 : 0;
                    }
                    return 1;
                }
                if (k == GFX_KEY_HOME) { ide->help_sel = 0; ide->help_scroll = 0; return 1; }
                if (k == GFX_KEY_END) {
                    ide->help_sel = ide->help_count > 0 ? ide->help_count - 1 : 0;
                    return 1;
                }
                if (k == '\t' || k == GFX_KEY_RIGHT) {
                    ide->help_cat = (ide->help_cat + 1) % HELP_CAT_COUNT;
                    ide->help_sel = 0; ide->help_scroll = 0;
                    ide_help_refresh(ide);
                    return 1;
                }
                if (k == GFX_KEY_LEFT) {
                    ide->help_cat = (ide->help_cat + HELP_CAT_COUNT - 1) % HELP_CAT_COUNT;
                    ide->help_sel = 0; ide->help_scroll = 0;
                    ide_help_refresh(ide);
                    return 1;
                }
                if (k == '\b' || k == 127) {
                    size_t l = strlen(ide->help_query);
                    if (l > 0) {
                        ide->help_query[l - 1] = '\0';
                        ide->help_sel = 0; ide->help_scroll = 0;
                        ide_help_refresh(ide);
                    }
                    return 1;
                }
                if (k == GFX_KEY_DELETE || k == 21) {
                    ide->help_query[0] = '\0';
                    ide->help_sel = 0; ide->help_scroll = 0;
                    ide_help_refresh(ide);
                    return 1;
                }
                if (k == '\r' || k == '\n') {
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
                if (k >= 32 && k <= 126) {
                    size_t l = strlen(ide->help_query);
                    if (l + 1 < sizeof(ide->help_query)) {
                        ide->help_query[l] = (char)k;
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
                if (ev->key == '\t' || ev->key == GFX_KEY_DOWN) { ide->gh_field = (ide->gh_field + 1) % 4; return 1; }
                if (ev->key == GFX_KEY_UP) { ide->gh_field = (ide->gh_field + 3) % 4; return 1; }
                if (ev->key == '\r' || ev->key == '\n') {
                    if (!ide->gh_cfg.branch[0]) snprintf(ide->gh_cfg.branch, sizeof(ide->gh_cfg.branch), "main");
                    gh_config_save(&ide->gh_cfg, "ABasiC_github.cfg");
                    snprintf(ide->gh_status_msg, sizeof(ide->gh_status_msg), "Config saved");
                    ide_console_append(ide, "GitHub config saved.\n", 21);
                    ide->dialog = IDE_DLG_NONE;
                    return 1;
                }
                if (ide->gh_field == 0) { fbuf = ide->gh_cfg.repo; fcap = sizeof(ide->gh_cfg.repo); }
                else if (ide->gh_field == 1) { fbuf = ide->gh_cfg.branch; fcap = sizeof(ide->gh_cfg.branch); }
                else if (ide->gh_field == 2) { fbuf = ide->gh_cfg.remote_path; fcap = sizeof(ide->gh_cfg.remote_path); }
                else { fbuf = ide->gh_cfg.token; fcap = sizeof(ide->gh_cfg.token); }
                if (ev->key == '\b' || ev->key == 127) {
                    size_t l = strlen(fbuf);
                    if (l > 0) fbuf[l - 1] = '\0';
                } else if (ev->key >= 32 && ev->key <= 126) {
                    size_t l = strlen(fbuf);
                    if (l + 1 < fcap) { fbuf[l] = (char)ev->key; fbuf[l + 1] = '\0'; }
                }
                return 1;
            }
            if (ide->dialog == IDE_DLG_GH_BROWSE) {
                int total = ide->gh_count + (ide->gh_dir[0] ? 1 : 0);
                if (ev->key == 'c' || ev->key == 'C') { ide->gh_field = 0; ide->dialog = IDE_DLG_GH_CFG; return 1; }
                if (ev->key == GFX_KEY_UP && ide->gh_sel > 0) { ide->gh_sel--; return 1; }
                if (ev->key == GFX_KEY_DOWN && ide->gh_sel + 1 < total) { ide->gh_sel++; return 1; }
                if ((ev->key == '\r' || ev->key == '\n') && total > 0) {
                    char err[160];
                    if (ide->gh_dir[0] && ide->gh_sel == 0) {
                        char *sl = strrchr(ide->gh_dir, '/');
                        if (sl) *sl = '\0';
                        else ide->gh_dir[0] = '\0';
                        ide->gh_sel = 0;
                        gh_list_contents(&ide->gh_cfg, ide->gh_dir, "ABasiC-IDE/1.0",
                                         ide->gh_items, GH_MAX_ITEMS, &ide->gh_count, err, sizeof(err));
                        return 1;
                    }
                    {
                        int idx = ide->gh_dir[0] ? (ide->gh_sel - 1) : ide->gh_sel;
                        if (idx >= 0 && idx < ide->gh_count) {
                            if (ide->gh_items[idx].is_dir) {
                                snprintf(ide->gh_dir, sizeof(ide->gh_dir), "%.255s", ide->gh_items[idx].path);
                                ide->gh_sel = 0;
                                gh_list_contents(&ide->gh_cfg, ide->gh_dir, "ABasiC-IDE/1.0",
                                                 ide->gh_items, GH_MAX_ITEMS, &ide->gh_count, err, sizeof(err));
                            } else {
                                char *text = NULL, sha[64];
                                size_t tlen = 0;
                                if (gh_pull_file(&ide->gh_cfg, ide->gh_items[idx].path, "ABasiC-IDE/1.0",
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
                if (ev->key == '\t' || ev->key == GFX_KEY_UP || ev->key == GFX_KEY_DOWN) {
                    ide->gh_field = !ide->gh_field;
                    return 1;
                }
                if (ev->key == '\r' || ev->key == '\n') {
                    size_t plen = 0;
                    char *src = gh_serialize_program(ide->ab, &plen);
                    char new_sha[64], err[160];
                    if (src && gh_push_file(&ide->gh_cfg, ide->gh_push_path, src, plen,
                                            ide->gh_commit_msg,
                                            strcmp(ide->gh_push_path, ide->gh_cfg.remote_path) == 0 ? ide->gh_cfg.last_sha : "",
                                            "ABasiC-IDE/1.0",
                                            new_sha, sizeof(new_sha), err, sizeof(err)) == 0) {
                        snprintf(ide->gh_cfg.remote_path, sizeof(ide->gh_cfg.remote_path), "%.255s", ide->gh_push_path);
                        if (new_sha[0]) snprintf(ide->gh_cfg.last_sha, sizeof(ide->gh_cfg.last_sha), "%.63s", new_sha);
                        snprintf(ide->ab->current_file, sizeof(ide->ab->current_file), "%.511s", ide->gh_push_path);
                        ide->ab->dirty = 0;
                        gh_config_save(&ide->gh_cfg, "ABasiC_github.cfg");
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
                if (ev->key == '\b' || ev->key == 127) {
                    size_t l = strlen(fbuf);
                    if (l > 0) fbuf[l - 1] = '\0';
                } else if (ev->key >= 32 && ev->key <= 126) {
                    size_t l = strlen(fbuf);
                    if (l + 1 < fcap) { fbuf[l] = (char)ev->key; fbuf[l + 1] = '\0'; }
                }
                return 1;
            }
            if (ev->key == GFX_KEY_UP && ide->dir_sel > 0) {
                ide->dir_sel--;
                if (!ide->dir_items[ide->dir_sel].is_dir) {
                    snprintf(ide->dlg_input, sizeof(ide->dlg_input), "%s", ide->dir_items[ide->dir_sel].name);
                    ide->dlg_pos = (int)strlen(ide->dlg_input);
                }
                return 1;
            }
            if (ev->key == GFX_KEY_DOWN && ide->dir_sel + 1 < ide->dir_count) {
                ide->dir_sel++;
                if (!ide->dir_items[ide->dir_sel].is_dir) {
                    snprintf(ide->dlg_input, sizeof(ide->dlg_input), "%s", ide->dir_items[ide->dir_sel].name);
                    ide->dlg_pos = (int)strlen(ide->dlg_input);
                }
                return 1;
            }
            if (ev->key == '\b' && ide->dlg_pos > 0) {
                ide->dlg_input[--ide->dlg_pos] = '\0';
                return 1;
            }
            if (ev->key >= 32 && ev->key <= 126 && ide->dlg_pos + 1 < (int)sizeof(ide->dlg_input)) {
                ide->dlg_input[ide->dlg_pos++] = (char)ev->key;
                ide->dlg_input[ide->dlg_pos] = '\0';
                return 1;
            }
            if (ev->key == '\r' || ev->key == '\n') {
                if (ide->dialog == IDE_DLG_OPEN) {
                    if (ide->dlg_input[0]) {
                        char path[512];
                        snprintf(path, sizeof(path), "%s/%s", ide->dlg_dir, ide->dlg_input);
                        if (ab_prog_load(ide->ab, ide->dlg_input, 0, 1) == 0 ||
                            ab_prog_load(ide->ab, path, 0, 1) == 0) {
                            ide->cur_line = 0; ide->cur_col = 0;
                            ide_sync_edit_buf_from_line(ide);
                            ide_console_append(ide, "Loaded.\n", 8);
                        }
                    }
                } else if (ide->dialog == IDE_DLG_SAVE) {
                    if (ide->dlg_input[0]) {
                        ab_prog_save(ide->ab, ide->dlg_input, 1, 1);
                        ide_console_append(ide, "Saved.\n", 7);
                    }
                } else if (ide->dialog == IDE_DLG_FIND && ide->dlg_input[0]) {
                    size_t i;
                    for (i = (size_t)ide->cur_line + 1; i < ide->ab->line_count; ++i) {
                        if (strstr(ide->ab->lines[i].text, ide->dlg_input)) {
                            ide->cur_line = (int)i;
                            ide_sync_edit_buf_from_line(ide);
                            break;
                        }
                    }
                } else if (ide->dialog == IDE_DLG_RENUM) {
                    uint32_t ns = 10, step = 10;
                    sscanf(ide->dlg_input, "%lu,%lu", (unsigned long *)&ns, (unsigned long *)&step);
                    ide_commit_edit_buf(ide);
                    ab_prog_renumber(ide->ab, ns, 0, step);
                    ide_sync_edit_buf_from_line(ide);
                    ide_console_append(ide, "Renumbered.\n", 12);
                }
                ide->dialog = IDE_DLG_NONE;
                return 1;
            }
        }
        return 0;
    }

    if (ev->type == GFX_EVT_MOUSE_DOWN && ev->button == 0) {
        if (ide->dialog != IDE_DLG_NONE) {
            if (ide->dialog == IDE_DLG_HELP) {
                int dx, dy, dw, dh, list_w, list_top, rows;
                help_dlg_geom(ide->gfx, &dx, &dy, &dw, &dh, &list_w, &list_top, &rows);
                if (ev->x >= dx + 6 && ev->x <= dx + 132 && ev->y >= dy + 17 && ev->y <= dy + 31) {
                    ide->help_cat = (ide->help_cat + 1) % HELP_CAT_COUNT;
                    ide->help_sel = 0; ide->help_scroll = 0;
                    ide_help_refresh(ide);
                } else if (ev->x >= dx + 6 && ev->x < dx + 6 + list_w &&
                           ev->y >= list_top && ev->y < list_top + rows * 10) {
                    int row = (ev->y - list_top) / 10;
                    int idx = ide->help_scroll + row;
                    if (idx >= 0 && idx < ide->help_count) {
                        ide->help_sel = idx;
                    }
                }
            }
            return 1;
        }
        if (ev->y < ide->toolbar_h) {
            int tx = 4, i;
            for (i = 0; tb_defs[i].label; ++i) {
                if (ev->x >= tx && ev->x < tx + tb_defs[i].w) {
                    dispatch_action(ide, tb_defs[i].id);
                    return 1;
                }
                tx += tb_defs[i].w + 2;
            }
        } else if (ev->y >= ide->split_y) {
            ide_commit_edit_buf(ide);
            ide->focus_console = 1;
            ide->sel_dragging = 0;
            return 1;
        } else {
            int row = (ev->y - ide->toolbar_h) / 10 + ide->scroll_row;
            ide_commit_edit_buf(ide);
            ide->focus_console = 0;
            if (row >= 0 && (size_t)row < ide->ab->line_count) {
                if (ev->x < 56) {
                    ide->cur_line = row;
                    ide->ab->lines[row].breakpoint ^= 1;
                    ide->sel_active = 0;
                } else {
                    int col = (ev->x - 60) / 8;
                    if (col < 0) col = 0;
                    if (ev->mods & GFX_MOD_SHIFT) {
                        if (!ide->sel_active) {
                            ide->sel_anchor_line = ide->cur_line;
                            ide->sel_anchor_col = ide->cur_col;
                            ide->sel_active = 1;
                        }
                    } else {
                        ide->sel_active = 0;
                        ide->sel_anchor_line = row;
                        ide->sel_anchor_col = col;
                    }
                    ide->cur_line = row;
                    ide_sync_edit_buf_from_line(ide);
                    {
                        int l = (int)strlen(ide->edit_buf);
                        if (col > l) col = l;
                    }
                    if (!(ev->mods & GFX_MOD_SHIFT)) ide->sel_anchor_col = col;
                    ide->cur_col = col;
                    ide->sel_dragging = 1;
                    return 1;
                }
                ide_sync_edit_buf_from_line(ide);
            }
            return 1;
        }
    }
    if (ev->type == GFX_EVT_MOUSE_MOVE && ide->sel_dragging && !ide->focus_console && ide->dialog == IDE_DLG_NONE) {
        if (ev->y >= ide->toolbar_h && ev->y < ide->split_y && ide->ab->line_count > 0) {
            int row = (ev->y - ide->toolbar_h) / 10 + ide->scroll_row;
            int col = (ev->x - 60) / 8;
            if (row < 0) row = 0;
            if (row >= (int)ide->ab->line_count) row = (int)ide->ab->line_count - 1;
            if (col < 0) col = 0;
            if (row != ide->cur_line) {
                ide_commit_edit_buf(ide);
                ide->cur_line = row;
                ide_sync_edit_buf_from_line(ide);
            }
            int l = (int)strlen(ide->edit_buf);
            if (col > l) col = l;
            ide->cur_col = col;
            ide->sel_active = (ide->cur_line != ide->sel_anchor_line || ide->cur_col != ide->sel_anchor_col);
            return 1;
        }
    }
    if (ev->type == GFX_EVT_MOUSE_UP && ide->sel_dragging) {
        ide->sel_dragging = 0;
        return 1;
    }

    if (ev->type == GFX_EVT_KEY) {
        int k = ev->key;
        if (k == GFX_KEY_F1 || k == GFX_KEY_HELP) { dispatch_action(ide, 501); return 1; }
        if (k == GFX_KEY_F2 || k == '\t') {
            ide_commit_edit_buf(ide);
            ide->focus_console ^= 1;
            return 1;
        }
        if (k == GFX_KEY_F5) { dispatch_action(ide, 301); return 1; }
        if (k == GFX_KEY_F6) { dispatch_action(ide, 305); return 1; }
        if (k == GFX_KEY_F8) { dispatch_action(ide, 302); return 1; }
        if (k == GFX_KEY_F9) { dispatch_action(ide, 304); return 1; }
        if (k == GFX_KEY_F10) { dispatch_action(ide, 306); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'q' || k == 'Q')) { ide->running = 0; return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'f' || k == 'F')) { dispatch_action(ide, 204); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 's' || k == 'S')) { dispatch_action(ide, 103); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'g' || k == 'G' || k == 7)) { dispatch_action(ide, 602); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'p' || k == 'P' || k == 16)) { dispatch_action(ide, 603); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'k' || k == 'K' || k == 11)) { dispatch_action(ide, 601); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'x' || k == 'X' || k == 24)) { dispatch_action(ide, 201); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'c' || k == 'C' || k == 3))  { dispatch_action(ide, 202); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'v' || k == 'V' || k == 22)) { dispatch_action(ide, 203); return 1; }
        if ((ev->mods & GFX_MOD_CTRL) && (k == 'a' || k == 'A' || k == 1)) {
            if (!ide->focus_console) {
                ide->sel_anchor_line = ide->cur_line;
                ide->sel_anchor_col = 0;
                ide->cur_col = (int)strlen(ide->edit_buf);
                ide->sel_active = (ide->cur_col > 0);
            }
            return 1;
        }

        if (ide->focus_console) {
            if (k == '\r' || k == '\n') {
                char echo[280];
                snprintf(echo, sizeof(echo), ">%s\n", ide->cmd_buf);
                ide_console_append(ide, echo, strlen(echo));
                ide->ab->io_ctx = ide;
                ide->ab->out_fn = ide_out_hook;
                ide->ab->in_fn = ide_in_hook;
                ab_exec_immediate(ide->ab, ide->cmd_buf);
                if (ide->ab->exit_requested) ide->running = 0;
                ide->cmd_buf[0] = '\0';
                ide->cmd_pos = 0;
                ide_sync_edit_buf_from_line(ide);
                return 1;
            }
            if (k == '\b' && ide->cmd_pos > 0) {
                ide->cmd_buf[--ide->cmd_pos] = '\0';
                return 1;
            }
            if (k >= 32 && k <= 126 && ide->cmd_pos + 1 < (int)sizeof(ide->cmd_buf)) {
                ide->cmd_buf[ide->cmd_pos++] = (char)k;
                ide->cmd_buf[ide->cmd_pos] = '\0';
                return 1;
            }
        } else {
            int len = (int)strlen(ide->edit_buf);
            int shift = (ev->mods & GFX_MOD_SHIFT) ? 1 : 0;
            if (k == GFX_KEY_UP || k == GFX_KEY_DOWN || k == GFX_KEY_LEFT ||
                k == GFX_KEY_RIGHT || k == GFX_KEY_HOME || k == GFX_KEY_END) {
                if (shift) {
                    if (!ide->sel_active) {
                        ide->sel_anchor_line = ide->cur_line;
                        ide->sel_anchor_col = ide->cur_col;
                        ide->sel_active = 1;
                    }
                } else {
                    ide->sel_active = 0;
                }
                if (k == GFX_KEY_UP && ide->cur_line > 0) {
                    ide_commit_edit_buf(ide);
                    ide->cur_line--;
                    ide_sync_edit_buf_from_line(ide);
                    if (ide->cur_col > (int)strlen(ide->edit_buf)) ide->cur_col = (int)strlen(ide->edit_buf);
                } else if (k == GFX_KEY_DOWN && ide->cur_line + 1 < (int)ide->ab->line_count) {
                    ide_commit_edit_buf(ide);
                    ide->cur_line++;
                    ide_sync_edit_buf_from_line(ide);
                    if (ide->cur_col > (int)strlen(ide->edit_buf)) ide->cur_col = (int)strlen(ide->edit_buf);
                } else if (k == GFX_KEY_LEFT) {
                    if (ide->cur_col > 0) ide->cur_col--;
                    else if (ide->cur_line > 0) {
                        ide_commit_edit_buf(ide);
                        ide->cur_line--;
                        ide_sync_edit_buf_from_line(ide);
                        ide->cur_col = (int)strlen(ide->edit_buf);
                    }
                } else if (k == GFX_KEY_RIGHT) {
                    if (ide->cur_col < len) ide->cur_col++;
                    else if (ide->cur_line + 1 < (int)ide->ab->line_count) {
                        ide_commit_edit_buf(ide);
                        ide->cur_line++;
                        ide_sync_edit_buf_from_line(ide);
                        ide->cur_col = 0;
                    }
                } else if (k == GFX_KEY_HOME) {
                    ide->cur_col = 0;
                } else if (k == GFX_KEY_END) {
                    ide->cur_col = len;
                }
                if (shift && ide->cur_line == ide->sel_anchor_line && ide->cur_col == ide->sel_anchor_col)
                    ide->sel_active = 0;
                return 1;
            }
            if (k == '\r' || k == '\n') {
                uint32_t new_ln = 10;
                ide->sel_active = 0;
                ide_commit_edit_buf(ide);
                if (ide->ab->line_count > 0) {
                    if ((size_t)ide->cur_line + 1 < ide->ab->line_count) {
                        uint32_t a = ide->ab->lines[ide->cur_line].lineno;
                        uint32_t b = ide->ab->lines[ide->cur_line + 1].lineno;
                        new_ln = (b > a + 1) ? (a + (b - a) / 2) : (b + 10);
                    } else {
                        new_ln = ide->ab->lines[ide->ab->line_count - 1].lineno + 10;
                    }
                }
                ab_prog_set_line(ide->ab, new_ln, "REM");
                ide->cur_line = ab_prog_find_line(ide->ab, new_ln);
                ide->cur_col = 0;
                ide_sync_edit_buf_from_line(ide);
                return 1;
            }
            if (k == '\b' || k == 127) {
                if (ide->sel_active && ide->sel_anchor_line == ide->cur_line && ide->sel_anchor_col != ide->cur_col) {
                    int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
                    int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
                    if (s < 0) s = 0;
                    if (e > len) e = len;
                    memmove(&ide->edit_buf[s], &ide->edit_buf[e], (size_t)(len - e + 1));
                    ide->cur_col = s;
                    ide->sel_active = 0;
                    ide->edit_dirty = 1;
                    return 1;
                }
                if (ide->cur_col > 0) {
                    memmove(&ide->edit_buf[ide->cur_col - 1], &ide->edit_buf[ide->cur_col],
                            (size_t)(len - ide->cur_col + 1));
                    ide->cur_col--;
                    ide->sel_active = 0;
                    ide->edit_dirty = 1;
                    return 1;
                }
            }
            if (k == GFX_KEY_DELETE) {
                if (ide->sel_active && ide->sel_anchor_line == ide->cur_line && ide->sel_anchor_col != ide->cur_col) {
                    int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
                    int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
                    if (s < 0) s = 0;
                    if (e > len) e = len;
                    memmove(&ide->edit_buf[s], &ide->edit_buf[e], (size_t)(len - e + 1));
                    ide->cur_col = s;
                    ide->sel_active = 0;
                    ide->edit_dirty = 1;
                    return 1;
                }
                if (ide->cur_col < len) {
                    memmove(&ide->edit_buf[ide->cur_col], &ide->edit_buf[ide->cur_col + 1],
                            (size_t)(len - ide->cur_col));
                    ide->edit_dirty = 1;
                    return 1;
                }
            }
            if (k >= 32 && k <= 126 && len + 1 < ABASIC_MAX_LINE_LEN) {
                if (ide->sel_active && ide->sel_anchor_line == ide->cur_line && ide->sel_anchor_col != ide->cur_col) {
                    int s = ide->sel_anchor_col < ide->cur_col ? ide->sel_anchor_col : ide->cur_col;
                    int e = ide->sel_anchor_col < ide->cur_col ? ide->cur_col : ide->sel_anchor_col;
                    if (s < 0) s = 0;
                    if (e > len) e = len;
                    memmove(&ide->edit_buf[s], &ide->edit_buf[e], (size_t)(len - e + 1));
                    ide->cur_col = s;
                    len = (int)strlen(ide->edit_buf);
                    ide->sel_active = 0;
                }
                memmove(&ide->edit_buf[ide->cur_col + 1], &ide->edit_buf[ide->cur_col],
                        (size_t)(len - ide->cur_col + 1));
                ide->edit_buf[ide->cur_col++] = (char)k;
                ide->edit_dirty = 1;
                return 1;
            }
        }
    }
    return 0;
}

int ide_run(AbState *st, const AbRunOptions *opts)
{
    int w = opts->req_width > 0 ? opts->req_width : (opts->display_mode == GFX_DISPLAY_AGA ? 640 : 640);
    int h = opts->req_height > 0 ? opts->req_height : (opts->display_mode == GFX_DISPLAY_AGA ? 256 : 480);
    int d = opts->req_depth > 0 ? opts->req_depth : (opts->display_mode == GFX_DISPLAY_AGA ? 8 : 32);
    GfxContext *g;
    IdeState ide;
    GfxEvent ev;

    if (opts->program_path && *opts->program_path) {
        ab_prog_load(st, opts->program_path, 0, 1);
    }

    g = gfx_create_context(w, h, d > 8 ? 8 : d);
    if (!g) {
        fprintf(stderr, "ABasiC: Out of memory initializing IDE framebuffer\n");
        return 10;
    }
    if (gfx_plat_open(g, opts->display_mode, w, h, d, 1,
                      "ABasiC 1.0 IDE (68060 RTG/AGA)",
                      st->gfx_error, sizeof(st->gfx_error)) < 0) {
        fprintf(stderr, "ABasiC: %s\n", st->gfx_error);
        gfx_destroy_context(g);
        return 10;
    }
    st->gfx = g;
    st->keep_gfx_open = 1;

    ide_init_state(&ide, st, g);
    ide_render(&ide);

    while (ide.running && !st->exit_requested) {
        if (gfx_plat_wait_event(g, &ev, 50)) {
            if (ide_handle_event(&ide, &ev)) {
                ide_render(&ide);
            }
        }
    }

    free(ide.ide_fb_backup);
    free(ide.out_fb_backup);
    gfx_plat_close(g);
    gfx_destroy_context(g);
    st->gfx = NULL;
    return 0;
}
