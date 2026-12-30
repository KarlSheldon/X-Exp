/* Clean-room Borland Pascal 7.0 / Free Pascal classic blue IDE (/usr/bin/bp, /usr/bin/fp).
 * Dual renderer sharing one 96x34 CP437 cell buffer:
 *   - Workbench GUI mode (default): amiga_wb_win_open / blit / poll_event (768x544 ARGB)
 *   - VT100 TUI mode (--tui or headless fallback): ANSI 16-color terminal escapes
 * Full BP7 10-menu bar: File Edit Search Run Compile Debug Tools Options Window Help,
 * dynamic memory-scaled editor buffers, editing/selection/clipboard/undo, breakpoints,
 * GCC compile backend (--use-gcc), and visual compile/link/run progress dialog.
 */
#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "amigaos68k/amiga_lvo.h"
#include "bp_font_cp437.h"

#define COLS 96
#define ROWS 34
#define CELL_W 8
#define CELL_H 16
#define WIN_W (COLS * CELL_W) /* 768 */
#define WIN_H (ROWS * CELL_H) /* 544 */

#define MAX_LINE_LEN 240
#define MAX_MSGS 512
#define MAX_BP 32
#define MAX_UNDO 16
#define MENU_COUNT 10

/* Classic CGA/VGA 16-color Borland Pascal palette */
static const uint32_t g_pal[16] = {
    0xFF000000U, /* 0 Black */
    0xFF0000AAU, /* 1 Borland Blue */
    0xFF00AA00U, /* 2 Green */
    0xFF00AAAAU, /* 3 Cyan */
    0xFFAA0000U, /* 4 Red (hotkeys!) */
    0xFFAA00AAU, /* 5 Magenta */
    0xFFAA5500U, /* 6 Brown */
    0xFFAAAAAAU, /* 7 LightGray (menus/status) */
    0xFF555555U, /* 8 DarkGray (shadows) */
    0xFF5555FFU, /* 9 LightBlue */
    0xFF55FF55U, /* 10 LightGreen */
    0xFF55FFFFU, /* 11 LightCyan */
    0xFFFF5555U, /* 12 LightRed */
    0xFFFF55FFU, /* 13 LightMagenta */
    0xFFFFFF55U, /* 14 Yellow */
    0xFFFFFFFFU  /* 15 White */
};

enum {
    C_BLK = 0, C_BLU = 1, C_GRN = 2, C_CYN = 3, C_RED = 4, C_MAG = 5,
    C_BRN = 6, C_LGY = 7, C_DGY = 8, C_LBL = 9, C_LGN = 10, C_LCY = 11,
    C_LRD = 12, C_LMG = 13, C_YEL = 14, C_WHT = 15
};

enum {
    DLG_NONE = 0,
    DLG_OPEN,
    DLG_SAVE_AS,
    DLG_FIND,
    DLG_REPLACE,
    DLG_GOTO,
    DLG_PARAMS,
    DLG_EVAL,
    DLG_INFO,
    DLG_OPTIONS,
    DLG_PROGRESS
};

typedef struct {
    uint8_t ch;
    uint8_t fg;
    uint8_t bg;
} cell_t;

typedef struct {
    int line;
    int col;
    char text[MAX_LINE_LEN];
    int kind; /* 0=replace line, 1=insert line, 2=delete line */
} undo_entry_t;

typedef struct {
    const char *label;
    const char *shortcut;
    int cmd_id;
} menu_item_t;

enum {
    CMD_NEW = 100, CMD_OPEN, CMD_SAVE, CMD_SAVE_AS, CMD_PRINT, CMD_CHDIR, CMD_SHELL, CMD_EXIT,
    CMD_UNDO, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_CLEAR, CMD_SEL_ALL, CMD_SHOW_CLIP,
    CMD_FIND, CMD_REPLACE, CMD_FIND_AGAIN, CMD_GOTO, CMD_FIND_ERR,
    CMD_RUN, CMD_STEP_OVER, CMD_TRACE_INTO, CMD_GOTO_CURSOR, CMD_PARAMS, CMD_RESET,
    CMD_COMPILE, CMD_MAKE, CMD_BUILD_ALL, CMD_COMPILE_GCC, CMD_TOGGLE_TARGET, CMD_TOGGLE_MODE, CMD_PRIMARY,
    CMD_EVAL, CMD_WATCHES, CMD_CALL_STACK, CMD_BPS, CMD_TOGGLE_BP, CMD_CLEAR_BPS,
    CMD_TOOL_MSGS, CMD_TOOL_GREP, CMD_TOOL_GCC_FILE, CMD_TOOL_CLEAN, CMD_TOOL_MEM,
    CMD_OPT_COMP, CMD_OPT_LINK, CMD_OPT_ENV, CMD_OPT_DIRS, CMD_OPT_SAVE, CMD_OPT_RESET,
    CMD_WIN_ZOOM, CMD_WIN_NEXT, CMD_WIN_PREV, CMD_WIN_TILE, CMD_WIN_CASCADE, CMD_WIN_CLOSE, CMD_WIN_REFRESH, CMD_WIN_LIST,
    CMD_HELP_CONTENTS, CMD_HELP_TOPIC, CMD_HELP_DIRECTIVES, CMD_HELP_KEYS, CMD_HELP_ABOUT
};

static const char *g_menus[MENU_COUNT] = {
    "File", "Edit", "Search", "Run", "Compile", "Debug", "Tools", "Options", "Window", "Help"
};
static const int g_menu_x[MENU_COUNT] = { 2, 8, 14, 22, 27, 36, 43, 50, 59, 67 };

static const menu_item_t g_menu_items[MENU_COUNT][9] = {
    { /* File */
        { "New",             "",         CMD_NEW },
        { "Open...",         "F3",       CMD_OPEN },
        { "Save",            "F2",       CMD_SAVE },
        { "Save as...",      "",         CMD_SAVE_AS },
        { "Print",           "",         CMD_PRINT },
        { "Change dir...",   "",         CMD_CHDIR },
        { "DOS shell",       "",         CMD_SHELL },
        { "Exit",            "Alt+X",    CMD_EXIT },
        { NULL, NULL, 0 }
    },
    { /* Edit */
        { "Undo",            "Alt+BkSp", CMD_UNDO },
        { "Cut",             "Shift+Del",CMD_CUT },
        { "Copy",            "Ctrl+Ins", CMD_COPY },
        { "Paste",           "Shift+Ins",CMD_PASTE },
        { "Clear",           "Ctrl+Del", CMD_CLEAR },
        { "Select all",      "",         CMD_SEL_ALL },
        { "Show clipboard",  "",         CMD_SHOW_CLIP },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    },
    { /* Search */
        { "Find...",         "Ctrl+QF",  CMD_FIND },
        { "Replace...",      "Ctrl+QA",  CMD_REPLACE },
        { "Search again",    "Ctrl+L",   CMD_FIND_AGAIN },
        { "Go to line...",   "Ctrl+J",   CMD_GOTO },
        { "Find error",      "",         CMD_FIND_ERR },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    },
    { /* Run */
        { "Run",             "Ctrl+F9",  CMD_RUN },
        { "Step over",       "F8",       CMD_STEP_OVER },
        { "Trace into",      "F7",       CMD_TRACE_INTO },
        { "Go to cursor",    "F4",       CMD_GOTO_CURSOR },
        { "Parameters...",   "",         CMD_PARAMS },
        { "Program reset",   "Ctrl+F2",  CMD_RESET },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    },
    { /* Compile */
        { "Compile",         "F9",       CMD_COMPILE },
        { "Make",            "Alt+F9",   CMD_MAKE },
        { "Build",           "",         CMD_BUILD_ALL },
        { "Compile via GCC", "Ctrl+G",   CMD_COMPILE_GCC },
        { "Target AMIGA/PSX","",         CMD_TOGGLE_TARGET },
        { "Mode TP7/OBJFPC", "",         CMD_TOGGLE_MODE },
        { "Primary file...", "",         CMD_PRIMARY },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    },
    { /* Debug */
        { "Evaluate/mod...", "Ctrl+F4",  CMD_EVAL },
        { "Watches",         "",         CMD_WATCHES },
        { "Call stack",      "Ctrl+F3",  CMD_CALL_STACK },
        { "Breakpoints...",  "",         CMD_BPS },
        { "Toggle breakpt",  "Ctrl+F8",  CMD_TOGGLE_BP },
        { "Clear breakpts",  "",         CMD_CLEAR_BPS },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    },
    { /* Tools */
        { "Messages",        "",         CMD_TOOL_MSGS },
        { "Grep search...",  "",         CMD_TOOL_GREP },
        { "GCC build file",  "",         CMD_TOOL_GCC_FILE },
        { "Clean /tmp out",  "",         CMD_TOOL_CLEAN },
        { "System memory",   "",         CMD_TOOL_MEM },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    },
    { /* Options */
        { "Compiler...",     "",         CMD_OPT_COMP },
        { "Linker...",       "",         CMD_OPT_LINK },
        { "Environment...",  "",         CMD_OPT_ENV },
        { "Directories...",  "",         CMD_OPT_DIRS },
        { "Save options",    "",         CMD_OPT_SAVE },
        { "Restore default", "",         CMD_OPT_RESET },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    },
    { /* Window */
        { "Zoom",            "F5",       CMD_WIN_ZOOM },
        { "Next",            "F6",       CMD_WIN_NEXT },
        { "Previous",        "Shift+F6", CMD_WIN_PREV },
        { "Tile",            "",         CMD_WIN_TILE },
        { "Cascade",         "",         CMD_WIN_CASCADE },
        { "Close",           "Alt+F3",   CMD_WIN_CLOSE },
        { "Refresh display", "",         CMD_WIN_REFRESH },
        { "List...",         "Alt+0",    CMD_WIN_LIST },
        { NULL, NULL, 0 }
    },
    { /* Help */
        { "Contents",        "F1",       CMD_HELP_CONTENTS },
        { "Topic search",    "Ctrl+F1",  CMD_HELP_TOPIC },
        { "Directives",      "",         CMD_HELP_DIRECTIVES },
        { "Keyboard keys",   "",         CMD_HELP_KEYS },
        { "About BP7/FPC",   "",         CMD_HELP_ABOUT },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 },
        { NULL, NULL, 0 }
    }
};

typedef struct {
    cell_t grid[ROWS][COLS];
    cell_t prev_grid[ROWS][COLS];
    bool prev_valid;
    uint32_t fb[WIN_W * WIN_H];
    char (*lines)[MAX_LINE_LEN];
    int max_lines;
    int line_cnt;
    int cur_line;
    int cur_col;
    int scroll_y;
    int scroll_x;
    int sel_start;   /* -1 if no selection */
    int sel_end;
    bool ctrl_k_prefix;
    bool ctrl_q_prefix;
    char *clip;
    undo_entry_t undo[MAX_UNDO];
    int undo_cnt;
    int bps[MAX_BP];
    int bp_cnt;

    char msgs[MAX_MSGS][128];
    int msg_cnt;
    int msg_scroll;
    int msg_sel;
    int active_pane; /* 0=editor, 1=messages */
    bool zoomed;
    int open_menu;   /* -1 none, 0..9 */
    int menu_sel;

    /* Modal dialog state */
    int dlg_kind;
    char dlg_title[48];
    char dlg_prompt[80];
    char dlg_input[256];
    char dlg_lines[10][80];
    int dlg_line_cnt;
    int prog_pct;
    char prog_stage[64];
    char prog_detail[80];
    uint32_t prog_t0;

    /* Project & compiler state */
    char file_path[256];
    char primary_file[256];
    char run_params[160];
    char out_bin[256];
    char find_text[128];
    char replace_text[128];
    bool is_fpc;
    bool mode_objfpc;
    bool target_posix;
    bool use_gcc;
    bool modified;
    bool running;
    bool dirty;
    bool tui_mode;
    int last_rc;
    int last_err_line;
    int wb_win;
    int hold_ms;
    bool auto_compile;
    bool auto_run;
    char mem_label[64];
} ide_t;

static const char *g_pas_kws[] = {
    "program", "unit", "interface", "implementation", "initialization", "finalization",
    "uses", "const", "type", "var", "out", "procedure", "function", "constructor",
    "destructor", "property", "read", "write", "begin", "end", "if", "then", "else",
    "case", "of", "for", "to", "downto", "do", "while", "repeat", "until", "with",
    "break", "continue", "exit", "and", "or", "xor", "not", "shl", "shr", "div",
    "mod", "in", "is", "as", "nil", "true", "false", "array", "record", "set",
    "file", "object", "class", "virtual", "override", "inherited", "forward",
    "external", "name", "inline", "asm", "public", "private", "protected", "string",
    "try", "except", "finally", "raise", "on", "generic", "specialize", "text",
    "writeln", "readln", "new", "dispose", "inc", "dec", "halt", "assign", "reset",
    "rewrite", "close", "length", "copy", "pos", "abs", "sqrt", "cos", "sin",
    NULL
};

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000ULL);
}

static bool is_kw(const char *w) {
    for (int i = 0; g_pas_kws[i]; i++) {
        if (strcasecmp(g_pas_kws[i], w) == 0) return true;
    }
    return false;
}

static int menu_item_count(int m) {
    if (m < 0 || m >= MENU_COUNT) return 0;
    int n = 0;
    while (n < 9 && g_menu_items[m][n].label) n++;
    return n;
}

static void put_ch(ide_t *st, int r, int c, uint8_t ch, uint8_t fg, uint8_t bg) {
    if (r < 0 || r >= ROWS || c < 0 || c >= COLS) return;
    st->grid[r][c].ch = ch;
    st->grid[r][c].fg = fg;
    st->grid[r][c].bg = bg;
}

static void put_str(ide_t *st, int r, int c, const char *s, uint8_t fg, uint8_t bg) {
    while (*s && c < COLS) {
        put_ch(st, r, c++, (uint8_t)*s++, fg, bg);
    }
}

static void fill_rect(ide_t *st, int r0, int c0, int r1, int c1, uint8_t ch, uint8_t fg, uint8_t bg) {
    for (int r = r0; r <= r1; r++) {
        for (int c = c0; c <= c1; c++) put_ch(st, r, c, ch, fg, bg);
    }
}

static void draw_box(ide_t *st, int r0, int c0, int r1, int c1, bool dbl, uint8_t fg, uint8_t bg, const char *title) {
    uint8_t tl = dbl ? BP_CH_DTL : BP_CH_STL;
    uint8_t tr = dbl ? BP_CH_DTR : BP_CH_STR;
    uint8_t bl = dbl ? BP_CH_DBL : BP_CH_SBL;
    uint8_t br = dbl ? BP_CH_DBR : BP_CH_SBR;
    uint8_t hz = dbl ? BP_CH_DH : BP_CH_SH;
    uint8_t vt = dbl ? BP_CH_DV : BP_CH_SV;
    put_ch(st, r0, c0, tl, fg, bg);
    put_ch(st, r0, c1, tr, fg, bg);
    put_ch(st, r1, c0, bl, fg, bg);
    put_ch(st, r1, c1, br, fg, bg);
    for (int c = c0 + 1; c < c1; c++) { put_ch(st, r0, c, hz, fg, bg); put_ch(st, r1, c, hz, fg, bg); }
    for (int r = r0 + 1; r < r1; r++) { put_ch(st, r, c0, vt, fg, bg); put_ch(st, r, c1, vt, fg, bg); }
    if (title && title[0]) {
        int tl_len = (int)strlen(title) + 2;
        int tc = c0 + (c1 - c0 + 1 - tl_len) / 2;
        if (tc > c0 + 1) {
            put_ch(st, r0, tc, ' ', fg, bg);
            put_str(st, r0, tc + 1, title, fg, bg);
            put_ch(st, r0, tc + tl_len - 1, ' ', fg, bg);
        }
    }
}

static void add_msg(ide_t *st, const char *line) {
    if (st->msg_cnt >= MAX_MSGS) {
        for (int i = 0; i < MAX_MSGS - 1; i++) memcpy(st->msgs[i], st->msgs[i + 1], 128);
        st->msg_cnt = MAX_MSGS - 1;
    }
    snprintf(st->msgs[st->msg_cnt], 128, "%s", line);
    st->msg_cnt++;
    st->msg_sel = st->msg_cnt - 1;
    if (st->msg_cnt > 8) st->msg_scroll = st->msg_cnt - 8;
}

static int ed_visible_rows(const ide_t *st) {
    return st->zoomed ? 30 : 20;
}

static void ensure_cursor_visible(ide_t *st) {
    if (st->cur_line < 0) st->cur_line = 0;
    if (st->cur_line >= st->line_cnt) st->cur_line = st->line_cnt > 0 ? st->line_cnt - 1 : 0;
    int len = (int)strlen(st->lines[st->cur_line]);
    if (st->cur_col < 0) st->cur_col = 0;
    if (st->cur_col > len) st->cur_col = len;
    int er = ed_visible_rows(st);
    if (st->cur_line < st->scroll_y) st->scroll_y = st->cur_line;
    if (st->cur_line >= st->scroll_y + er) st->scroll_y = st->cur_line - er + 1;
    if (st->scroll_y < 0) st->scroll_y = 0;
    int ed_w = COLS - 6;
    if (st->cur_col < st->scroll_x) st->scroll_x = st->cur_col;
    if (st->cur_col >= st->scroll_x + ed_w) st->scroll_x = st->cur_col - ed_w + 1;
    if (st->scroll_x < 0) st->scroll_x = 0;
}

static void push_undo(ide_t *st, int line, int col, int kind, const char *text) {
    if (st->undo_cnt >= MAX_UNDO) {
        memmove(&st->undo[0], &st->undo[1], sizeof(undo_entry_t) * (MAX_UNDO - 1));
        st->undo_cnt = MAX_UNDO - 1;
    }
    undo_entry_t *u = &st->undo[st->undo_cnt++];
    u->line = line;
    u->col = col;
    u->kind = kind;
    snprintf(u->text, MAX_LINE_LEN, "%s", text ? text : "");
}

static void do_undo(ide_t *st) {
    if (st->undo_cnt <= 0) {
        add_msg(st, "Undo buffer empty.");
        return;
    }
    undo_entry_t u = st->undo[--st->undo_cnt];
    if (u.kind == 0 && u.line >= 0 && u.line < st->line_cnt) {
        snprintf(st->lines[u.line], MAX_LINE_LEN, "%s", u.text);
    } else if (u.kind == 1 && u.line >= 0 && u.line < st->line_cnt && st->line_cnt > 1) {
        memmove(&st->lines[u.line], &st->lines[u.line + 1],
                (size_t)(st->line_cnt - u.line - 1) * MAX_LINE_LEN);
        st->line_cnt--;
    } else if (u.kind == 2 && st->line_cnt < st->max_lines) {
        int pos = u.line;
        if (pos < 0) pos = 0;
        if (pos > st->line_cnt) pos = st->line_cnt;
        memmove(&st->lines[pos + 1], &st->lines[pos],
                (size_t)(st->line_cnt - pos) * MAX_LINE_LEN);
        snprintf(st->lines[pos], MAX_LINE_LEN, "%s", u.text);
        st->line_cnt++;
    }
    st->cur_line = u.line;
    st->cur_col = u.col;
    ensure_cursor_visible(st);
    st->dirty = true;
}

static bool has_bp(const ide_t *st, int line) {
    for (int i = 0; i < st->bp_cnt; i++) if (st->bps[i] == line) return true;
    return false;
}

static void toggle_bp(ide_t *st, int line) {
    for (int i = 0; i < st->bp_cnt; i++) {
        if (st->bps[i] == line) {
            memmove(&st->bps[i], &st->bps[i + 1], (size_t)(st->bp_cnt - i - 1) * sizeof(int));
            st->bp_cnt--;
            char m[64];
            snprintf(m, sizeof(m), "Breakpoint removed at line %d.", line + 1);
            add_msg(st, m);
            return;
        }
    }
    if (st->bp_cnt < MAX_BP) {
        st->bps[st->bp_cnt++] = line;
        char m[64];
        snprintf(m, sizeof(m), "Breakpoint set at line %d.", line + 1);
        add_msg(st, m);
    }
}

static void new_file(ide_t *st) {
    snprintf(st->file_path, sizeof(st->file_path), "/tmp/NONAME00.PAS");
    snprintf(st->lines[0], MAX_LINE_LEN, "program Untitled;");
    snprintf(st->lines[1], MAX_LINE_LEN, "{$MODE %s}", st->mode_objfpc ? "OBJFPC" : "TP");
    snprintf(st->lines[2], MAX_LINE_LEN, "begin");
    snprintf(st->lines[3], MAX_LINE_LEN, "  WriteLn('Hello from Borland Pascal 7.0 on MC68060!');");
    snprintf(st->lines[4], MAX_LINE_LEN, "end.");
    st->line_cnt = 5;
    st->cur_line = 3;
    st->cur_col = 2;
    st->scroll_y = 0;
    st->scroll_x = 0;
    st->sel_start = -1;
    st->sel_end = -1;
    st->undo_cnt = 0;
    st->modified = false;
    add_msg(st, "Created new file /tmp/NONAME00.PAS");
}

static void load_file(ide_t *st, const char *path) {
    snprintf(st->file_path, sizeof(st->file_path), "%s", path);
    st->line_cnt = 0;
    st->cur_line = 0;
    st->cur_col = 0;
    st->scroll_y = 0;
    st->scroll_x = 0;
    st->sel_start = -1;
    st->sel_end = -1;
    st->undo_cnt = 0;
    FILE *fp = fopen(path, "r");
    if (!fp) {
        snprintf(st->lines[0], MAX_LINE_LEN, "program Hello;");
        snprintf(st->lines[1], MAX_LINE_LEN, "{$MODE %s}", st->mode_objfpc ? "OBJFPC" : "TP");
        snprintf(st->lines[2], MAX_LINE_LEN, "begin");
        snprintf(st->lines[3], MAX_LINE_LEN, "  WriteLn('Hello from Borland Pascal 7.0 on MC68060!');");
        snprintf(st->lines[4], MAX_LINE_LEN, "end.");
        st->line_cnt = 5;
        st->modified = false;
        return;
    }
    char buf[512];
    while (fgets(buf, sizeof(buf), fp) && st->line_cnt < st->max_lines) {
        size_t l = strlen(buf);
        while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = '\0';
        snprintf(st->lines[st->line_cnt++], MAX_LINE_LEN, "%.239s", buf);
    }
    fclose(fp);
    if (st->line_cnt == 0) { st->lines[0][0] = '\0'; st->line_cnt = 1; }
    st->modified = false;
}

static void save_file(ide_t *st) {
    if (!st->file_path[0]) snprintf(st->file_path, sizeof(st->file_path), "/tmp/NONAME00.PAS");
    FILE *fp = fopen(st->file_path, "w");
    if (!fp) {
        add_msg(st, "Error: Could not save file.");
        return;
    }
    for (int i = 0; i < st->line_cnt; i++) {
        fputs(st->lines[i], fp);
        fputc('\n', fp);
    }
    fclose(fp);
    st->modified = false;
    char m[128];
    snprintf(m, sizeof(m), "Saved %.80s (%d lines).", st->file_path, st->line_cnt);
    add_msg(st, m);
    st->dirty = true;
}

static void show_info_dialog(ide_t *st, const char *title, int count, const char *const *lines) {
    st->dlg_kind = DLG_INFO;
    snprintf(st->dlg_title, sizeof(st->dlg_title), "%s", title);
    st->dlg_line_cnt = 0;
    for (int i = 0; i < count && i < 10; i++) {
        snprintf(st->dlg_lines[st->dlg_line_cnt++], sizeof(st->dlg_lines[0]), "%s", lines[i]);
    }
    st->dirty = true;
}

static void show_prompt_dialog(ide_t *st, int kind, const char *title, const char *prompt, const char *init_val) {
    st->dlg_kind = kind;
    snprintf(st->dlg_title, sizeof(st->dlg_title), "%s", title);
    snprintf(st->dlg_prompt, sizeof(st->dlg_prompt), "%s", prompt);
    snprintf(st->dlg_input, sizeof(st->dlg_input), "%s", init_val ? init_val : "");
    st->dirty = true;
}

static void copy_selection(ide_t *st, bool cut) {
    int s = st->sel_start, e = st->sel_end;
    if (s < 0 || e < 0) { s = e = st->cur_line; }
    if (s > e) { int t = s; s = e; e = t; }
    if (s < 0) s = 0;
    if (e >= st->line_cnt) e = st->line_cnt - 1;
    size_t cap = (size_t)(e - s + 1) * (MAX_LINE_LEN + 2) + 1;
    char *nb = (char *)malloc(cap);
    if (!nb) return;
    nb[0] = '\0';
    for (int i = s; i <= e; i++) {
        strcat(nb, st->lines[i]);
        strcat(nb, "\n");
    }
    free(st->clip);
    st->clip = nb;
    if (cut) {
        for (int i = e; i >= s; i--) {
            push_undo(st, i, 0, 2, st->lines[i]);
            if (st->line_cnt > 1) {
                memmove(&st->lines[i], &st->lines[i + 1],
                        (size_t)(st->line_cnt - i - 1) * MAX_LINE_LEN);
                st->line_cnt--;
            } else {
                st->lines[0][0] = '\0';
            }
        }
        st->cur_line = s;
        st->cur_col = 0;
        st->sel_start = st->sel_end = -1;
        st->modified = true;
        ensure_cursor_visible(st);
    }
    char m[64];
    snprintf(m, sizeof(m), "%s %d line(s) to clipboard.", cut ? "Cut" : "Copied", e - s + 1);
    add_msg(st, m);
    st->dirty = true;
}

static void paste_clipboard(ide_t *st) {
    if (!st->clip || !st->clip[0]) {
        add_msg(st, "Clipboard is empty.");
        return;
    }
    const char *p = st->clip;
    int inserted = 0;
    while (*p && st->line_cnt < st->max_lines) {
        const char *nl = strchr(p, '\n');
        size_t ll = nl ? (size_t)(nl - p) : strlen(p);
        if (ll >= MAX_LINE_LEN) ll = MAX_LINE_LEN - 1;
        int at = st->cur_line + 1;
        if (at > st->line_cnt) at = st->line_cnt;
        memmove(&st->lines[at + 1], &st->lines[at], (size_t)(st->line_cnt - at) * MAX_LINE_LEN);
        memcpy(st->lines[at], p, ll);
        st->lines[at][ll] = '\0';
        push_undo(st, at, 0, 1, st->lines[at]);
        st->line_cnt++;
        st->cur_line = at;
        inserted++;
        if (!nl) break;
        p = nl + 1;
        if (!*p) break;
    }
    st->modified = true;
    ensure_cursor_visible(st);
    char m[64];
    snprintf(m, sizeof(m), "Pasted %d line(s).", inserted);
    add_msg(st, m);
    st->dirty = true;
}

static bool find_next(ide_t *st, const char *needle) {
    if (!needle || !needle[0]) return false;
    for (int step = 0; step < st->line_cnt; step++) {
        int li = (st->cur_line + step) % st->line_cnt;
        const char *start = (step == 0 && st->cur_col + 1 < (int)strlen(st->lines[li]))
                            ? st->lines[li] + st->cur_col + 1
                            : st->lines[li];
        if (step == 0 && st->cur_col + 1 >= (int)strlen(st->lines[li])) continue;
        const char *hit = strcasestr(start, needle);
        if (hit) {
            st->cur_line = li;
            st->cur_col = (int)(hit - st->lines[li]);
            st->active_pane = 0;
            ensure_cursor_visible(st);
            st->dirty = true;
            return true;
        }
    }
    add_msg(st, "Search string not found.");
    return false;
}

static bool jump_to_error_msg(ide_t *st, const char *msg) {
    if (!msg) return false;
    /* Match "(line,col)" or "file.pas:line:" */
    int ln = 0, col = 1;
    const char *lp = strchr(msg, '(');
    if (lp && sscanf(lp, "(%d,%d)", &ln, &col) >= 1 && ln > 0) {
        st->cur_line = ln - 1;
        st->cur_col = col > 0 ? col - 1 : 0;
        st->active_pane = 0;
        ensure_cursor_visible(st);
        st->dirty = true;
        return true;
    }
    const char *cl = strstr(msg, ".pas:");
    if (!cl) cl = strstr(msg, ".PAS:");
    if (!cl) cl = strstr(msg, ".c:");
    if (cl) {
        const char *num = strchr(cl, ':');
        if (num && sscanf(num + 1, "%d:%d", &ln, &col) >= 1 && ln > 0) {
            st->cur_line = ln - 1;
            st->cur_col = col > 0 ? col - 1 : 0;
            st->active_pane = 0;
            ensure_cursor_visible(st);
            st->dirty = true;
            return true;
        }
    }
    return false;
}

static void compose_screen(ide_t *st);
static void render_fb(ide_t *st);

static void present_progress(ide_t *st, int pct, const char *stage, const char *detail) {
    st->dlg_kind = DLG_PROGRESS;
    st->prog_pct = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
    snprintf(st->prog_stage, sizeof(st->prog_stage), "%s", stage ? stage : "");
    snprintf(st->prog_detail, sizeof(st->prog_detail), "%s", detail ? detail : "");
    printf("[BP-IDE-PROGRESS] %3d%% %s\n", st->prog_pct, st->prog_stage);
    fflush(stdout);
    if (st->wb_win >= 0) {
        compose_screen(st);
        render_fb(st);
        amiga_wb_win_blit(st->wb_win, st->fb, WIN_W, WIN_H);
    }
}

static void save_options_file(ide_t *st) {
    FILE *fp = fopen("/tmp/bp_ide.cfg", "w");
    if (!fp) { add_msg(st, "Error: Could not write /tmp/bp_ide.cfg"); return; }
    fprintf(fp, "MODE=%s\nTARGET=%s\nUSE_GCC=%d\nPRIMARY=%s\nPARAMS=%s\n",
            st->mode_objfpc ? "OBJFPC" : "TP",
            st->target_posix ? "POSIX" : "AMIGA",
            st->use_gcc ? 1 : 0,
            st->primary_file,
            st->run_params);
    fclose(fp);
    add_msg(st, "Saved IDE options to /tmp/bp_ide.cfg");
}

static void load_options_file(ide_t *st) {
    FILE *fp = fopen("/tmp/bp_ide.cfg", "r");
    if (!fp) return;
    char buf[256];
    while (fgets(buf, sizeof(buf), fp)) {
        size_t l = strlen(buf);
        while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = '\0';
        if (strncmp(buf, "MODE=", 5) == 0) st->mode_objfpc = (strcasecmp(buf + 5, "OBJFPC") == 0);
        else if (strncmp(buf, "TARGET=", 7) == 0) st->target_posix = (strcasecmp(buf + 7, "POSIX") == 0);
        else if (strncmp(buf, "USE_GCC=", 8) == 0) st->use_gcc = (atoi(buf + 8) != 0);
        else if (strncmp(buf, "PRIMARY=", 8) == 0) snprintf(st->primary_file, sizeof(st->primary_file), "%s", buf + 8);
        else if (strncmp(buf, "PARAMS=", 7) == 0) snprintf(st->run_params, sizeof(st->run_params), "%.159s", buf + 7);
    }
    fclose(fp);
}

static void do_compile_ext(ide_t *st, bool and_run, bool force_gcc) {
    save_file(st);
    const char *src = st->primary_file[0] ? st->primary_file : st->file_path;
    bool via_gcc = force_gcc || st->use_gcc;
    st->msg_cnt = 0;
    st->msg_scroll = 0;
    st->last_err_line = -1;
    st->prog_t0 = now_ms();
    snprintf(st->out_bin, sizeof(st->out_bin), "/tmp/bp_ide_out");

    const char *comp = st->is_fpc ? "/usr/bin/fpc" : "/usr/bin/bpc";
    char hdr[128];
    snprintf(hdr, sizeof(hdr), "Compiling: %.56s (%s / %s%s)",
             src,
             st->mode_objfpc ? "OBJFPC" : "TP",
             st->target_posix ? "POSIX" : "Amiga Hunk",
             via_gcc ? " via gcc" : "");
    add_msg(st, hdr);

    present_progress(st, 10, "Starting compiler...", src);

    char cmd[768];
    snprintf(cmd, sizeof(cmd), "%s %s %s %s \"%s\" -o \"%s\" 2>&1",
             comp,
             st->mode_objfpc ? "-Mobjfpc" : "-Mtp",
             st->target_posix ? "-Tposix" : "-Tamiga",
             via_gcc ? "--use-gcc" : "",
             src, st->out_bin);

    FILE *pp = popen(cmd, "r");
    int rc = -1;
    if (pp) {
        char buf[256];
        while (fgets(buf, sizeof(buf), pp)) {
            size_t l = strlen(buf);
            while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = '\0';
            if (l == 0) continue;
            if (strstr(buf, "[STAGE 1/4]")) present_progress(st, 22, "Stage 1/4: Parsing Pascal", buf + 12);
            else if (strstr(buf, "[STAGE 2/4]")) present_progress(st, 48, "Stage 2/4: Codegen MC68060", buf + 12);
            else if (strstr(buf, "[STAGE 3/4]")) present_progress(st, 72, "Stage 3/4: Assembling", buf + 12);
            else if (strstr(buf, "[STAGE 4/4]")) present_progress(st, 88, "Stage 4/4: Linking", buf + 12);
            else {
                add_msg(st, buf);
                if (st->last_err_line < 0 && (strstr(buf, "Error") || strstr(buf, "error:"))) {
                    int ln = 0;
                    const char *lp = strchr(buf, '(');
                    if (lp && sscanf(lp, "(%d", &ln) == 1 && ln > 0) st->last_err_line = ln - 1;
                }
            }
        }
        int status = pclose(pp);
        rc = (status != -1 && WIFEXITED(status)) ? WEXITSTATUS(status) : status;
    }
    st->last_rc = rc;
    uint32_t elapsed = now_ms() - st->prog_t0;
    if (rc == 0) {
        char ok_msg[128];
        snprintf(ok_msg, sizeof(ok_msg), "Compile successful: 0 error(s) in %ums%s.",
                 (unsigned)elapsed, via_gcc ? " [gcc]" : "");
        add_msg(st, ok_msg);
        present_progress(st, 100, "Compile successful!", ok_msg);
        if (and_run) {
            present_progress(st, 100, "Running program...", st->out_bin);
            add_msg(st, "--- Program Output ---");
            const char *run_path = st->out_bin;
            char pcmd[640];
            if (!st->target_posix) {
                snprintf(pcmd, sizeof(pcmd), "%s %s %s -Tposix \"%s\" -o /tmp/bp_ide_run >/dev/null 2>&1",
                         comp, st->mode_objfpc ? "-Mobjfpc" : "-Mtp",
                         via_gcc ? "--use-gcc" : "", src);
                if (system(pcmd) == 0) run_path = "/tmp/bp_ide_run";
            }
            char rcmd[512];
            snprintf(rcmd, sizeof(rcmd), "\"%s\" %s 2>&1", run_path, st->run_params);
            FILE *rp = popen(rcmd, "r");
            if (rp) {
                char buf[256];
                while (fgets(buf, sizeof(buf), rp)) {
                    size_t l = strlen(buf);
                    while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = '\0';
                    if (l > 0) add_msg(st, buf);
                }
                int rs = pclose(rp);
                int rrc = (rs != -1 && WIFEXITED(rs)) ? WEXITSTATUS(rs) : rs;
                if (rrc != 0) st->last_rc = rrc;
            }
        }
    } else {
        add_msg(st, "Compile FAILED (press Enter on error line to jump).");
        present_progress(st, 100, "Compile FAILED!", "Inspect Messages pane for errors.");
    }
    st->dlg_kind = DLG_NONE;
    st->active_pane = 1;
    st->zoomed = false;
    if (st->msg_cnt > 8) st->msg_scroll = st->msg_cnt - 8;
    st->dirty = true;
}

static void do_gcc_on_file(ide_t *st) {
    save_file(st);
    const char *p = st->file_path;
    size_t l = strlen(p);
    if (l >= 4 && (strcasecmp(p + l - 4, ".pas") == 0 || strcasecmp(p + l - 4, ".pp") == 0)) {
        do_compile_ext(st, false, true);
        return;
    }
    st->msg_cnt = 0;
    st->prog_t0 = now_ms();
    present_progress(st, 30, "Compiling C via GCC...", p);
    char cmd[640];
    snprintf(cmd, sizeof(cmd), "gcc -m68060 -O2 -Wall \"%s\" -o /tmp/bp_gcc_out 2>&1", p);
    FILE *pp = popen(cmd, "r");
    int rc = -1;
    if (pp) {
        char buf[256];
        while (fgets(buf, sizeof(buf), pp)) {
            size_t bl = strlen(buf);
            while (bl > 0 && (buf[bl - 1] == '\n' || buf[bl - 1] == '\r')) buf[--bl] = '\0';
            if (bl > 0) add_msg(st, buf);
        }
        int stt = pclose(pp);
        rc = (stt != -1 && WIFEXITED(stt)) ? WEXITSTATUS(stt) : stt;
    }
    st->last_rc = rc;
    st->dlg_kind = DLG_NONE;
    add_msg(st, rc == 0 ? "GCC build successful -> /tmp/bp_gcc_out" : "GCC build FAILED.");
    st->active_pane = 1;
    st->dirty = true;
}

static void render_pascal_line(ide_t *st, int row, int c_start, int max_w, int line_idx, const char *s, bool is_cur_line) {
    int n = (int)strlen(s);
    bool is_sel = (st->sel_start >= 0 && st->sel_end >= 0 &&
                   line_idx >= (st->sel_start < st->sel_end ? st->sel_start : st->sel_end) &&
                   line_idx <= (st->sel_start > st->sel_end ? st->sel_start : st->sel_end));
    uint8_t bg = is_cur_line ? C_CYN : (is_sel ? C_WHT : C_BLU);
    for (int k = 0; k < max_w; k++) put_ch(st, row, c_start + k, ' ', C_BLK, bg);

    int sx = st->scroll_x;
    int i = 0;
    while (i < n) {
        char ch = s[i];
        int scr_c = i - sx;
        if (ch == '{') {
            bool dir = (i + 1 < n && s[i + 1] == '$');
            uint8_t fg = (is_sel && !is_cur_line) ? C_BLU : (dir ? C_LGN : C_LGY);
            while (i < n) {
                char cc = s[i];
                scr_c = i - sx;
                if (scr_c >= 0 && scr_c < max_w) put_ch(st, row, c_start + scr_c, (uint8_t)cc, fg, bg);
                i++;
                if (cc == '}') break;
            }
            continue;
        }
        if (ch == '/' && i + 1 < n && s[i + 1] == '/') {
            uint8_t fg = (is_sel && !is_cur_line) ? C_BLU : C_LGY;
            while (i < n) {
                scr_c = i - sx;
                if (scr_c >= 0 && scr_c < max_w) put_ch(st, row, c_start + scr_c, (uint8_t)s[i], fg, bg);
                i++;
            }
            continue;
        }
        if (ch == '\'') {
            uint8_t fg = (is_sel && !is_cur_line) ? C_BLU : C_LCY;
            if (scr_c >= 0 && scr_c < max_w) put_ch(st, row, c_start + scr_c, '\'', fg, bg);
            i++;
            while (i < n) {
                char cc = s[i];
                scr_c = i - sx;
                if (scr_c >= 0 && scr_c < max_w) put_ch(st, row, c_start + scr_c, (uint8_t)cc, fg, bg);
                i++;
                if (cc == '\'') break;
            }
            continue;
        }
        if (isdigit((unsigned char)ch) || (ch == '$' && i + 1 < n && isxdigit((unsigned char)s[i + 1]))) {
            uint8_t fg = (is_cur_line || is_sel) ? C_BLK : C_YEL;
            if (scr_c >= 0 && scr_c < max_w) put_ch(st, row, c_start + scr_c, (uint8_t)s[i], fg, bg);
            i++;
            while (i < n && (isxdigit((unsigned char)s[i]) || s[i] == '.')) {
                scr_c = i - sx;
                if (scr_c >= 0 && scr_c < max_w) put_ch(st, row, c_start + scr_c, (uint8_t)s[i], fg, bg);
                i++;
            }
            continue;
        }
        if (isalpha((unsigned char)ch) || ch == '_') {
            char w[64]; int wi = 0, si = i;
            while (i < n && (isalnum((unsigned char)s[i]) || s[i] == '_')) {
                if (wi < 63) w[wi++] = s[i];
                i++;
            }
            w[wi] = '\0';
            uint8_t fg = (is_cur_line || is_sel) ? C_BLK : (is_kw(w) ? C_WHT : C_YEL);
            for (int k = si; k < i; k++) {
                scr_c = k - sx;
                if (scr_c >= 0 && scr_c < max_w) put_ch(st, row, c_start + scr_c, (uint8_t)s[k], fg, bg);
            }
            continue;
        }
        if (scr_c >= 0 && scr_c < max_w) {
            put_ch(st, row, c_start + scr_c, (uint8_t)ch, (is_cur_line || is_sel) ? C_BLK : C_WHT, bg);
        }
        i++;
    }
}

static void draw_dropdown_menu(ide_t *st, int m) {
    int cnt = menu_item_count(m);
    if (cnt <= 0) return;
    int width = 28;
    int x0 = g_menu_x[m] - 1;
    if (x0 + width >= COLS - 1) x0 = COLS - width - 2;
    int y0 = 1;
    int y1 = y0 + cnt + 1;
    fill_rect(st, y0, x0, y1, x0 + width, ' ', C_BLK, C_LGY);
    draw_box(st, y0, x0, y1, x0 + width, false, C_BLK, C_LGY, NULL);
    for (int i = 0; i < cnt; i++) {
        bool sel = (i == st->menu_sel);
        uint8_t bg = sel ? C_GRN : C_LGY;
        uint8_t fg = sel ? C_WHT : C_BLK;
        uint8_t hk = sel ? C_YEL : C_RED;
        fill_rect(st, y0 + 1 + i, x0 + 1, y0 + 1 + i, x0 + width - 1, ' ', fg, bg);
        const char *lbl = g_menu_items[m][i].label;
        put_ch(st, y0 + 1 + i, x0 + 2, (uint8_t)lbl[0], hk, bg);
        put_str(st, y0 + 1 + i, x0 + 3, lbl + 1, fg, bg);
        const char *sc = g_menu_items[m][i].shortcut;
        if (sc && sc[0]) {
            put_str(st, y0 + 1 + i, x0 + width - 1 - (int)strlen(sc), sc, fg, bg);
        }
    }
    for (int r = y0 + 1; r <= y1 + 1; r++) put_ch(st, r, x0 + width + 1, BP_CH_SHADE2, C_DGY, C_BLK);
    for (int c = x0 + 2; c <= x0 + width + 1; c++) put_ch(st, y1 + 1, c, BP_CH_SHADE2, C_DGY, C_BLK);
}

static void compose_screen(ide_t *st) {
    /* 1. Top menu bar (row 0) - All 10 BP7 Menus! */
    fill_rect(st, 0, 0, 0, COLS - 1, ' ', C_BLK, C_LGY);
    for (int i = 0; i < MENU_COUNT; i++) {
        bool sel = (st->open_menu == i);
        uint8_t mbg = sel ? C_GRN : C_LGY;
        put_ch(st, 0, g_menu_x[i] - 1, ' ', C_BLK, mbg);
        put_ch(st, 0, g_menu_x[i], (uint8_t)g_menus[i][0], sel ? C_YEL : C_RED, mbg);
        put_str(st, 0, g_menu_x[i] + 1, g_menus[i] + 1, C_BLK, mbg);
        put_ch(st, 0, g_menu_x[i] + (int)strlen(g_menus[i]), ' ', C_BLK, mbg);
    }
    char badge[32];
    snprintf(badge, sizeof(badge), "[%s:%s%s]",
             st->mode_objfpc ? "OBJ" : "TP7",
             st->target_posix ? "PSX" : "AMI",
             st->use_gcc ? "+G" : "");
    put_str(st, 0, COLS - (int)strlen(badge) - 1, badge, C_BLU, C_LGY);

    /* 2. Editor pane */
    int ed_bot = st->zoomed ? 32 : 22;
    int ed_rows = ed_visible_rows(st);
    fill_rect(st, 1, 0, ed_bot, COLS - 1, ' ', C_YEL, C_BLU);
    const char *bn = strrchr(st->file_path, '/');
    bn = bn ? bn + 1 : st->file_path;
    char title[64];
    snprintf(title, sizeof(title), "%.56s%s", bn[0] ? bn : "NONAME00.PAS", st->modified ? " *" : "");
    draw_box(st, 1, 0, ed_bot, COLS - 1, true, st->active_pane == 0 ? C_WHT : C_LGY, C_BLU, title);
    put_ch(st, 1, 2, '[', C_WHT, C_BLU);
    put_ch(st, 1, 3, BP_CH_BLOCK, C_LGN, C_BLU);
    put_ch(st, 1, 4, ']', C_WHT, C_BLU);
    put_str(st, 1, COLS - 7, st->zoomed ? "[^]" : " 1 ", C_WHT, C_BLU);

    /* Vertical scrollbar */
    put_ch(st, 2, COLS - 1, BP_CH_UP, C_BLU, C_CYN);
    for (int r = 3; r < ed_bot - 1; r++) put_ch(st, r, COLS - 1, BP_CH_SHADE1, C_BLU, C_CYN);
    int sb_span = ed_bot - 4;
    if (sb_span < 1) sb_span = 1;
    int thumb_r = 3 + (st->line_cnt > 1 ? (st->cur_line * sb_span) / st->line_cnt : 0);
    if (thumb_r >= ed_bot - 1) thumb_r = ed_bot - 2;
    put_ch(st, thumb_r, COLS - 1, BP_CH_BLOCK, C_WHT, C_CYN);
    put_ch(st, ed_bot - 1, COLS - 1, BP_CH_DN, C_BLU, C_CYN);

    char pos[48];
    snprintf(pos, sizeof(pos), " %d:%d/%d%s ", st->cur_line + 1, st->cur_col + 1, st->line_cnt,
             st->bp_cnt > 0 ? " BP" : "");
    put_str(st, ed_bot, 4, pos, C_WHT, C_BLU);

    for (int i = 0; i < ed_rows; i++) {
        int li = st->scroll_y + i;
        if (li >= st->line_cnt) break;
        if (has_bp(st, li)) put_ch(st, 2 + i, 1, 'o', C_LRD, C_RED);
        else if (st->last_err_line == li) put_ch(st, 2 + i, 1, '!', C_YEL, C_RED);
        render_pascal_line(st, 2 + i, 2, COLS - 4, li, st->lines[li], (st->active_pane == 0 && li == st->cur_line));
    }

    /* Visible block cursor in editor */
    if (st->active_pane == 0 && st->open_menu < 0 && st->dlg_kind == DLG_NONE) {
        int cr = 2 + (st->cur_line - st->scroll_y);
        int cc = 2 + (st->cur_col - st->scroll_x);
        if (cr >= 2 && cr < 2 + ed_rows && cc >= 2 && cc < COLS - 2) {
            uint8_t cur_ch = st->grid[cr][cc].ch;
            put_ch(st, cr, cc, cur_ch, C_WHT, C_RED);
        }
    }

    /* 3. Messages / Output pane (hidden when zoomed) */
    if (!st->zoomed) {
        fill_rect(st, 23, 0, 32, COLS - 1, ' ', C_WHT, C_BLU);
        draw_box(st, 23, 0, 32, COLS - 1, true, st->active_pane == 1 ? C_WHT : C_LGY, C_BLU, "Messages / Output");
        put_ch(st, 23, 2, '[', C_WHT, C_BLU);
        put_ch(st, 23, 3, BP_CH_BLOCK, C_LGN, C_BLU);
        put_ch(st, 23, 4, ']', C_WHT, C_BLU);
        for (int i = 0; i < 8; i++) {
            int mi = st->msg_scroll + i;
            if (mi >= st->msg_cnt) break;
            bool is_msel = (st->active_pane == 1 && mi == st->msg_sel);
            uint8_t fg = C_WHT, bg = is_msel ? C_CYN : C_BLU;
            if (is_msel) { fg = C_BLK; fill_rect(st, 24 + i, 2, 24 + i, COLS - 2, ' ', fg, bg); }
            else if (strstr(st->msgs[mi], "PASSED") || strstr(st->msgs[mi], "successful")) fg = C_LGN;
            else if (strstr(st->msgs[mi], "Error") || strstr(st->msgs[mi], "FAILED")) fg = C_LRD;
            else if (strstr(st->msgs[mi], "---")) fg = C_LCY;
            else if (strstr(st->msgs[mi], "Compiling:")) fg = C_YEL;
            char cut[COLS - 3];
            snprintf(cut, sizeof(cut), "%s", st->msgs[mi]);
            put_str(st, 24 + i, 2, cut, fg, bg);
        }
    }

    /* 4. Active Dropdown Menu */
    if (st->open_menu >= 0 && st->open_menu < MENU_COUNT) {
        draw_dropdown_menu(st, st->open_menu);
    }

    /* 5. Modal Dialogs (including Visual Compile Progress Bar!) */
    if (st->dlg_kind == DLG_PROGRESS) {
        int r0 = 11, c0 = 16, r1 = 20, c1 = 79;
        fill_rect(st, r0, c0, r1, c1, ' ', C_BLK, C_LGY);
        draw_box(st, r0, c0, r1, c1, true, C_BLK, C_LGY, "Compiling / Building");
        for (int r = r0 + 1; r <= r1 + 1; r++) put_ch(st, r, c1 + 1, BP_CH_SHADE2, C_DGY, C_BLK);
        for (int c = c0 + 2; c <= c1 + 1; c++) put_ch(st, r1 + 1, c, BP_CH_SHADE2, C_DGY, C_BLK);

        put_str(st, r0 + 2, c0 + 3, st->prog_stage, C_BLU, C_LGY);
        char det[60];
        snprintf(det, sizeof(det), "%.56s", st->prog_detail);
        put_str(st, r0 + 3, c0 + 3, det, C_BLK, C_LGY);

        int bw = 50;
        int filled = (st->prog_pct * bw) / 100;
        put_ch(st, r0 + 5, c0 + 3, '[', C_BLK, C_LGY);
        for (int i = 0; i < bw; i++) {
            put_ch(st, r0 + 5, c0 + 4 + i, i < filled ? BP_CH_BLOCK : BP_CH_SHADE1,
                   i < filled ? C_GRN : C_DGY, C_LGY);
        }
        put_ch(st, r0 + 5, c0 + 4 + bw, ']', C_BLK, C_LGY);
        char pcts[16];
        snprintf(pcts, sizeof(pcts), "%3d%%", st->prog_pct);
        put_str(st, r0 + 5, c0 + 56, pcts, C_RED, C_LGY);

        char stats[64];
        snprintf(stats, sizeof(stats), "Target: %s | Mode: %s | Backend: %s | %ums",
                 st->target_posix ? "POSIX" : "AMIGA",
                 st->mode_objfpc ? "OBJFPC" : "TP7",
                 st->use_gcc ? "GCC" : "AS/LD",
                 (unsigned)(now_ms() - st->prog_t0));
        put_str(st, r0 + 7, c0 + 3, stats, C_BLK, C_LGY);
    } else if (st->dlg_kind == DLG_INFO) {
        int h = st->dlg_line_cnt + 5;
        if (h < 7) h = 7;
        int r0 = (ROWS - h) / 2, r1 = r0 + h - 1;
        int c0 = 10, c1 = 85;
        fill_rect(st, r0, c0, r1, c1, ' ', C_BLK, C_LGY);
        draw_box(st, r0, c0, r1, c1, true, C_BLK, C_LGY, st->dlg_title);
        for (int r = r0 + 1; r <= r1 + 1; r++) put_ch(st, r, c1 + 1, BP_CH_SHADE2, C_DGY, C_BLK);
        for (int c = c0 + 2; c <= c1 + 1; c++) put_ch(st, r1 + 1, c, BP_CH_SHADE2, C_DGY, C_BLK);
        for (int i = 0; i < st->dlg_line_cnt; i++) {
            put_str(st, r0 + 2 + i, c0 + 3, st->dlg_lines[i], C_BLK, C_LGY);
        }
        put_str(st, r1 - 1, (c0 + c1) / 2 - 4, " [ OK ] ", C_WHT, C_GRN);
    } else if (st->dlg_kind != DLG_NONE) {
        int r0 = 12, r1 = 19, c0 = 12, c1 = 83;
        fill_rect(st, r0, c0, r1, c1, ' ', C_BLK, C_LGY);
        draw_box(st, r0, c0, r1, c1, true, C_BLK, C_LGY, st->dlg_title);
        for (int r = r0 + 1; r <= r1 + 1; r++) put_ch(st, r, c1 + 1, BP_CH_SHADE2, C_DGY, C_BLK);
        for (int c = c0 + 2; c <= c1 + 1; c++) put_ch(st, r1 + 1, c, BP_CH_SHADE2, C_DGY, C_BLK);
        put_str(st, r0 + 2, c0 + 3, st->dlg_prompt, C_BLK, C_LGY);
        fill_rect(st, r0 + 3, c0 + 3, r0 + 3, c1 - 3, ' ', C_WHT, C_BLU);
        put_str(st, r0 + 3, c0 + 4, st->dlg_input, C_WHT, C_BLU);
        put_str(st, r0 + 5, (c0 + c1) / 2 - 12, " [ OK (Enter) ]  [ Cancel (Esc) ] ", C_WHT, C_GRN);
    }

    /* 6. Bottom status bar (row 33) - LightGray with Red hotkeys! */
    fill_rect(st, 33, 0, 33, COLS - 1, ' ', C_BLK, C_LGY);
    static const struct { const char *key; const char *lbl; } hints[] = {
        {"F1", "Help "}, {"F2", "Save "}, {"F3", "Open "},
        {"F5", "Zoom "}, {"F9", "Comp "}, {"^F9", "Run "}, {"F10", "Menu"}, {NULL, NULL}
    };
    int sc = 1;
    for (int i = 0; hints[i].key; i++) {
        put_str(st, 33, sc, hints[i].key, C_RED, C_LGY); sc += (int)strlen(hints[i].key);
        put_str(st, 33, sc, hints[i].lbl, C_BLK, C_LGY); sc += (int)strlen(hints[i].lbl);
    }
    char brand[48];
    snprintf(brand, sizeof(brand), "%s | %s",
             st->is_fpc ? "Free Pascal 3.2.2" : "Borland Pascal 7.0",
             st->last_rc == 0 ? "OK" : "ERR");
    put_str(st, 33, COLS - (int)strlen(brand) - 1, brand, st->last_rc == 0 ? C_BLU : C_RED, C_LGY);
}

static void render_fb(ide_t *st) {
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            cell_t cl = st->grid[r][c];
            if (st->prev_valid &&
                cl.ch == st->prev_grid[r][c].ch &&
                cl.fg == st->prev_grid[r][c].fg &&
                cl.bg == st->prev_grid[r][c].bg) {
                continue;
            }
            st->prev_grid[r][c] = cl;
            uint32_t fg = g_pal[cl.fg & 15];
            uint32_t bg = g_pal[cl.bg & 15];
            uint8_t rows[16];
            bp_glyph_rows(cl.ch, rows);
            int py = r * CELL_H;
            int px = c * CELL_W;
            for (int y = 0; y < CELL_H; y++) {
                uint8_t bits = rows[y];
                uint32_t *dst = st->fb + (py + y) * WIN_W + px;
                dst[0] = (bits & 0x80U) ? fg : bg;
                dst[1] = (bits & 0x40U) ? fg : bg;
                dst[2] = (bits & 0x20U) ? fg : bg;
                dst[3] = (bits & 0x10U) ? fg : bg;
                dst[4] = (bits & 0x08U) ? fg : bg;
                dst[5] = (bits & 0x04U) ? fg : bg;
                dst[6] = (bits & 0x02U) ? fg : bg;
                dst[7] = (bits & 0x01U) ? fg : bg;
            }
        }
    }
    st->prev_valid = true;
}

static void render_tui(ide_t *st) {
    printf("\033[H");
    int last_fg = -1, last_bg = -1;
    static const int afg[16] = {30,34,32,36,31,35,33,37,90,94,92,96,91,95,93,97};
    static const int abg[8]  = {40,44,42,46,41,45,43,47};
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            cell_t cl = st->grid[r][c];
            if (cl.fg != last_fg || cl.bg != last_bg) {
                printf("\033[%d;%dm", afg[cl.fg & 15], abg[cl.bg & 7]);
                last_fg = cl.fg; last_bg = cl.bg;
            }
            if (cl.ch >= 0x20 && cl.ch <= 0x7E) putchar(cl.ch);
            else fputs(bp_utf8_glyph(cl.ch), stdout);
        }
        printf("\033[0m\n");
        last_fg = last_bg = -1;
    }
    fflush(stdout);
}

static void execute_cmd(ide_t *st, int cmd) {
    st->open_menu = -1;
    switch (cmd) {
        case CMD_NEW: new_file(st); break;
        case CMD_OPEN: show_prompt_dialog(st, DLG_OPEN, "Open File", "Enter source file path:", st->file_path); break;
        case CMD_SAVE: save_file(st); break;
        case CMD_SAVE_AS: show_prompt_dialog(st, DLG_SAVE_AS, "Save File As", "Enter destination path:", st->file_path); break;
        case CMD_PRINT:
            add_msg(st, "Sent source listing to printer spooler (PRINTER:).");
            break;
        case CMD_CHDIR: show_prompt_dialog(st, DLG_OPEN, "Change Directory", "Path:", "/usr/share/bp7/examples/"); break;
        case CMD_SHELL:
            add_msg(st, "Shell: invoke AmigaDOS CLI from Workbench or use Tools->GCC.");
            break;
        case CMD_EXIT: st->running = false; break;

        case CMD_UNDO: do_undo(st); break;
        case CMD_CUT: copy_selection(st, true); break;
        case CMD_COPY: copy_selection(st, false); break;
        case CMD_PASTE: paste_clipboard(st); break;
        case CMD_CLEAR: copy_selection(st, true); free(st->clip); st->clip = NULL; break;
        case CMD_SEL_ALL: st->sel_start = 0; st->sel_end = st->line_cnt - 1; add_msg(st, "Selected all lines."); break;
        case CMD_SHOW_CLIP: {
            const char *cl[3] = {
                st->clip && st->clip[0] ? "Clipboard contents:" : "Clipboard is empty.",
                st->clip && st->clip[0] ? st->clip : "(none)",
                "Use Edit->Copy / Cut / Paste or Ctrl+K B/K."
            };
            show_info_dialog(st, "Clipboard", 3, cl);
            break;
        }

        case CMD_FIND: show_prompt_dialog(st, DLG_FIND, "Find", "Text to find:", st->find_text); break;
        case CMD_REPLACE: show_prompt_dialog(st, DLG_REPLACE, "Find & Replace", "Enter old=new:", st->find_text); break;
        case CMD_FIND_AGAIN: find_next(st, st->find_text); break;
        case CMD_GOTO: {
            char lb[16]; snprintf(lb, sizeof(lb), "%d", st->cur_line + 1);
            show_prompt_dialog(st, DLG_GOTO, "Go to Line", "Enter line number (1..N):", lb);
            break;
        }
        case CMD_FIND_ERR:
            if (st->last_err_line >= 0) {
                st->cur_line = st->last_err_line;
                st->cur_col = 0;
                st->active_pane = 0;
                ensure_cursor_visible(st);
            } else add_msg(st, "No compiler error recorded.");
            break;

        case CMD_RUN: do_compile_ext(st, true, false); break;
        case CMD_STEP_OVER:
        case CMD_TRACE_INTO:
            if (st->cur_line + 1 < st->line_cnt) st->cur_line++;
            ensure_cursor_visible(st);
            add_msg(st, cmd == CMD_TRACE_INTO ? "Debug: Trace into next line." : "Debug: Step over line.");
            break;
        case CMD_GOTO_CURSOR:
            add_msg(st, "Debug: Executing to cursor line...");
            break;
        case CMD_PARAMS:
            show_prompt_dialog(st, DLG_PARAMS, "Run Parameters", "Command-line arguments:", st->run_params);
            break;
        case CMD_RESET:
            st->last_err_line = -1;
            add_msg(st, "Program reset complete.");
            break;

        case CMD_COMPILE:
        case CMD_MAKE:
        case CMD_BUILD_ALL: do_compile_ext(st, false, false); break;
        case CMD_COMPILE_GCC: do_compile_ext(st, false, true); break;
        case CMD_TOGGLE_TARGET:
            st->target_posix = !st->target_posix;
            add_msg(st, st->target_posix ? "Target switched to POSIX ELF32." : "Target switched to AmigaDOS Hunk.");
            break;
        case CMD_TOGGLE_MODE:
            st->mode_objfpc = !st->mode_objfpc;
            add_msg(st, st->mode_objfpc ? "Dialect switched to Free Pascal (OBJFPC)." : "Dialect switched to Borland Pascal 7.0 (TP7).");
            break;
        case CMD_PRIMARY:
            show_prompt_dialog(st, DLG_OPEN, "Primary File", "Set primary build file:", st->primary_file[0] ? st->primary_file : st->file_path);
            break;

        case CMD_EVAL:
            show_prompt_dialog(st, DLG_EVAL, "Evaluate / Modify", "Expression (e.g. line, bp, mode):", "");
            break;
        case CMD_WATCHES: {
            char l1[72], l2[72], l3[72];
            snprintf(l1, sizeof(l1), "File   : %.56s", st->file_path);
            snprintf(l2, sizeof(l2), "Cursor : line %d, col %d (of %d)", st->cur_line + 1, st->cur_col + 1, st->line_cnt);
            snprintf(l3, sizeof(l3), "Status : rc=%d | breakpoints=%d | mod=%d", st->last_rc, st->bp_cnt, st->modified ? 1 : 0);
            const char *wl[3] = { l1, l2, l3 };
            show_info_dialog(st, "Watches", 3, wl);
            break;
        }
        case CMD_CALL_STACK: {
            const char *cs[3] = {
                "#0 main() in IDE runner",
                "#1 bpc/fpc driver (MC68060)",
                "Use Breakpoints (Ctrl+F8) to mark lines."
            };
            show_info_dialog(st, "Call Stack", 3, cs);
            break;
        }
        case CMD_BPS: {
            char bl[64];
            if (st->bp_cnt == 0) snprintf(bl, sizeof(bl), "No breakpoints set.");
            else snprintf(bl, sizeof(bl), "%d breakpoint(s) active (first: line %d).", st->bp_cnt, st->bps[0] + 1);
            const char *lines[2] = { bl, "Toggle with Ctrl+F8 or Debug->Toggle breakpt." };
            show_info_dialog(st, "Breakpoints", 2, lines);
            break;
        }
        case CMD_TOGGLE_BP: toggle_bp(st, st->cur_line); break;
        case CMD_CLEAR_BPS: st->bp_cnt = 0; add_msg(st, "All breakpoints cleared."); break;

        case CMD_TOOL_MSGS: st->zoomed = false; st->active_pane = 1; break;
        case CMD_TOOL_GREP: show_prompt_dialog(st, DLG_FIND, "Grep Search", "Pattern to locate in file:", st->find_text); break;
        case CMD_TOOL_GCC_FILE: do_gcc_on_file(st); break;
        case CMD_TOOL_CLEAN:
            remove("/tmp/bp_ide_out");
            remove("/tmp/bp_ide_run");
            remove("/tmp/bp_gcc_out");
            add_msg(st, "Cleaned /tmp build artifacts.");
            break;
        case CMD_TOOL_MEM: {
            char ml[80];
            snprintf(ml, sizeof(ml), "Buffer: %d/%d lines (%lu KiB) | %.31s",
                     st->line_cnt, st->max_lines,
                     (unsigned long)(((size_t)st->max_lines * MAX_LINE_LEN) / 1024U),
                     st->mem_label);
            const char *lines[2] = { ml, "Editor capacity scales dynamically from system RAM." };
            show_info_dialog(st, "System Memory", 2, lines);
            break;
        }

        case CMD_OPT_COMP:
            st->use_gcc = !st->use_gcc;
            add_msg(st, st->use_gcc ? "Compiler backend: GCC (--use-gcc ON)." : "Compiler backend: Native AS/LD (--use-gcc OFF).");
            break;
        case CMD_OPT_LINK:
            st->target_posix = !st->target_posix;
            add_msg(st, st->target_posix ? "Linker target: POSIX ELF32." : "Linker target: AmigaDOS Hunk.");
            break;
        case CMD_OPT_ENV: {
            const char *ev[3] = {
                "Auto-indent : ON    Tab size : 2 spaces",
                "Syntax color: ON    Palette  : Classic CGA Blue",
                "Progress UI : ON    Editor   : Dynamic RAM scaled"
            };
            show_info_dialog(st, "Environment Options", 3, ev);
            break;
        }
        case CMD_OPT_DIRS: {
            const char *ds[5] = {
                "BP7 Units : /usr/share/bp7/units (44 units)",
                "Includes  : /usr/share/bp7/include (13 .inc)",
                "SDK Libs  : /usr/share/bp7/lib/libbp7sdk_*.a",
                "NDK Units : /sys/NDK/Pascal/Units",
                "Examples  : /usr/share/bp7/examples (13 demos)"
            };
            show_info_dialog(st, "Directories", 5, ds);
            break;
        }
        case CMD_OPT_SAVE: save_options_file(st); break;
        case CMD_OPT_RESET:
            st->mode_objfpc = st->is_fpc;
            st->target_posix = st->is_fpc;
            st->use_gcc = false;
            add_msg(st, "Restored default IDE options.");
            break;

        case CMD_WIN_ZOOM: st->zoomed = !st->zoomed; ensure_cursor_visible(st); break;
        case CMD_WIN_NEXT: st->active_pane ^= 1; break;
        case CMD_WIN_PREV: st->active_pane ^= 1; break;
        case CMD_WIN_TILE:
        case CMD_WIN_CASCADE: st->zoomed = false; ensure_cursor_visible(st); break;
        case CMD_WIN_CLOSE: st->active_pane = 0; break;
        case CMD_WIN_REFRESH: st->dirty = true; break;
        case CMD_WIN_LIST: {
            char wl1[72]; snprintf(wl1, sizeof(wl1), "1. %.60s", st->file_path);
            const char *wl[2] = { wl1, "2. Messages / Output" };
            show_info_dialog(st, "Window List", 2, wl);
            break;
        }

        case CMD_HELP_CONTENTS:
        case CMD_HELP_TOPIC: {
            const char *hc[8] = {
                "Borland Pascal 7.0 / Free Pascal 3.2.2 IDE (MC68060)",
                "Compile: bpc/fpc -Tamiga (Hunk) or -Tposix (ELF32)",
                "SDK Gfx: Graphics Blitter Sprites Gfx2D VectorGfx Warp3D Gfx3D",
                "SDK Snd: Audio AHI SoundFX ModPlayer Midi AudioInput",
                "SDK I/O: Network Sana2 Internet ARexx Printing Scanning USB",
                "SDK Sys: SystemExt MuManual HighMem DataTypes Locale DriverKit",
                "Demos  : blitter_sprite engine_3d sound_studio net_sana2 print_scan_usb",
                "Exit   : File -> Exit or Alt+X (Esc closes menus/dialogs)"
            };
            show_info_dialog(st, "Help Contents", 8, hc);
            break;
        }
        case CMD_HELP_DIRECTIVES: {
            const char *hd[4] = {
                "{$MODE TP}      Borland Pascal 7.0 with Objects",
                "{$MODE OBJFPC}  Free Pascal OOP + Generics + Exceptions",
                "{$H+}           Long AnsiString mode",
                "{$I file}       Include source file"
            };
            show_info_dialog(st, "Compiler Directives", 4, hd);
            break;
        }
        case CMD_HELP_KEYS: {
            const char *hk[6] = {
                "F1=Help   F2=Save   F3=Open   F5=Zoom   F6=Pane",
                "F7=Trace  F8=Step   F9=Comp   ^F9=Run   F10=Menu",
                "Arrows/Home/End/PgUp/PgDn=Move   Enter=Newline+Indent",
                "BkSp/Del=Edit  Tab=2sp  ^F8=Breakpoint  Alt+X=Exit",
                "Esc=Close Menu/Dialog  Enter on error=Jump to line",
                "Mouse: Click menu bar, items, editor, messages, bar"
            };
            show_info_dialog(st, "Keyboard Shortcuts", 6, hk);
            break;
        }
        case CMD_HELP_ABOUT: {
            const char *ab[5] = {
                st->is_fpc ? "Free Pascal 3.2.2 Clean-Room IDE" : "Borland Pascal 7.0 Clean-Room IDE",
                "Target: AmigaOS68k MC68060 (Hunk & POSIX ELF32)",
                "Supports classic Turbo Vision, AmigaOS units, OOP,",
                "visual compile progress, and GCC compile backend.",
                "AmigaDev Clean-Room Edition"
            };
            show_info_dialog(st, "About", 5, ab);
            break;
        }
    }
    st->dirty = true;
}

static void submit_dialog(ide_t *st) {
    int k = st->dlg_kind;
    st->dlg_kind = DLG_NONE;
    if (k == DLG_OPEN) {
        if (st->dlg_input[0]) load_file(st, st->dlg_input);
    } else if (k == DLG_SAVE_AS) {
        if (st->dlg_input[0]) {
            snprintf(st->file_path, sizeof(st->file_path), "%s", st->dlg_input);
            save_file(st);
        }
    } else if (k == DLG_FIND) {
        snprintf(st->find_text, sizeof(st->find_text), "%.127s", st->dlg_input);
        find_next(st, st->find_text);
    } else if (k == DLG_REPLACE) {
        char *eq = strchr(st->dlg_input, '=');
        if (eq) {
            *eq = '\0';
            const char *old_s = st->dlg_input, *new_s = eq + 1;
            int reps = 0;
            size_t ol = strlen(old_s), nl = strlen(new_s);
            if (ol > 0) {
                for (int i = 0; i < st->line_cnt; i++) {
                    char *hit = strstr(st->lines[i], old_s);
                    if (hit && strlen(st->lines[i]) - ol + nl < MAX_LINE_LEN) {
                        push_undo(st, i, 0, 0, st->lines[i]);
                        char tmp[MAX_LINE_LEN];
                        size_t pre = (size_t)(hit - st->lines[i]);
                        snprintf(tmp, sizeof(tmp), "%.*s%s%s", (int)pre, st->lines[i], new_s, hit + ol);
                        snprintf(st->lines[i], MAX_LINE_LEN, "%s", tmp);
                        reps++;
                    }
                }
            }
            st->modified = (reps > 0) || st->modified;
            char m[64]; snprintf(m, sizeof(m), "Replaced %d occurrence(s).", reps);
            add_msg(st, m);
        }
    } else if (k == DLG_GOTO) {
        int ln = atoi(st->dlg_input);
        if (ln >= 1 && ln <= st->line_cnt) {
            st->cur_line = ln - 1;
            st->cur_col = 0;
            st->active_pane = 0;
            ensure_cursor_visible(st);
        }
    } else if (k == DLG_PARAMS) {
        snprintf(st->run_params, sizeof(st->run_params), "%.159s", st->dlg_input);
    } else if (k == DLG_EVAL) {
        char m[128];
        snprintf(m, sizeof(m), "Eval '%.40s' => line=%d col=%d mode=%s target=%s",
                 st->dlg_input, st->cur_line + 1, st->cur_col + 1,
                 st->mode_objfpc ? "OBJFPC" : "TP7",
                 st->target_posix ? "POSIX" : "AMIGA");
        add_msg(st, m);
    }
    st->dirty = true;
}

static void handle_key(ide_t *st, uint32_t code, uint32_t qual, bool raw) {
    bool ctrl = (qual & 0x08U) != 0;
    bool alt = (qual & 0x30U) != 0;

    if (st->dlg_kind != DLG_NONE && st->dlg_kind != DLG_PROGRESS) {
        if (raw) {
            if (code == 0x45) { st->dlg_kind = DLG_NONE; st->dirty = true; }
            return;
        }
        if (code == 27) { st->dlg_kind = DLG_NONE; }
        else if (code == '\r' || code == '\n') {
            if (st->dlg_kind == DLG_INFO) st->dlg_kind = DLG_NONE;
            else submit_dialog(st);
        } else if (st->dlg_kind != DLG_INFO && (code == 8 || code == 127)) {
            size_t l = strlen(st->dlg_input);
            if (l > 0) st->dlg_input[l - 1] = '\0';
        } else if (st->dlg_kind != DLG_INFO && code >= 32 && code < 127) {
            size_t l = strlen(st->dlg_input);
            if (l + 1 < sizeof(st->dlg_input)) {
                st->dlg_input[l] = (char)code;
                st->dlg_input[l + 1] = '\0';
            }
        }
        st->dirty = true;
        return;
    }

    if (st->open_menu >= 0) {
        if (raw) {
            int cnt = menu_item_count(st->open_menu);
            if (code == 0x4C) st->menu_sel = (st->menu_sel + cnt - 1) % cnt;       /* Up */
            else if (code == 0x4D) st->menu_sel = (st->menu_sel + 1) % cnt;        /* Down */
            else if (code == 0x4F) { st->open_menu = (st->open_menu + MENU_COUNT - 1) % MENU_COUNT; st->menu_sel = 0; }
            else if (code == 0x4E) { st->open_menu = (st->open_menu + 1) % MENU_COUNT; st->menu_sel = 0; }
            else if (code == 0x45) st->open_menu = -1;                             /* Esc */
        } else if (code == 27) {
            st->open_menu = -1;
        } else if (code == '\r' || code == '\n') {
            execute_cmd(st, g_menu_items[st->open_menu][st->menu_sel].cmd_id);
        }
        st->dirty = true;
        return;
    }

    if (raw) {
        if (code == 0x45) { /* Esc */
            st->sel_start = st->sel_end = -1;
            st->dirty = true;
            return;
        }
        if (st->active_pane == 1) {
            if (code == 0x4C && st->msg_sel > 0) st->msg_sel--;
            else if (code == 0x4D && st->msg_sel + 1 < st->msg_cnt) st->msg_sel++;
            if (st->msg_sel < st->msg_scroll) st->msg_scroll = st->msg_sel;
            if (st->msg_sel >= st->msg_scroll + 8) st->msg_scroll = st->msg_sel - 7;
        } else {
            if (code == 0x4C) st->cur_line--;
            else if (code == 0x4D) st->cur_line++;
            else if (code == 0x4F) st->cur_col--;
            else if (code == 0x4E) st->cur_col++;
            else if (code == 0x70) st->cur_col = 0;                      /* Home */
            else if (code == 0x71) st->cur_col = (int)strlen(st->lines[st->cur_line]); /* End */
            else if (code == 0x48) st->cur_line -= ed_visible_rows(st);  /* PgUp */
            else if (code == 0x49) st->cur_line += ed_visible_rows(st);  /* PgDn */
            ensure_cursor_visible(st);
        }
        if (code == 0x50) execute_cmd(st, CMD_HELP_CONTENTS);            /* F1 */
        else if (code == 0x51) execute_cmd(st, ctrl ? CMD_RESET : CMD_SAVE); /* F2 */
        else if (code == 0x52) execute_cmd(st, alt ? CMD_WIN_CLOSE : (ctrl ? CMD_CALL_STACK : CMD_OPEN)); /* F3 */
        else if (code == 0x53) execute_cmd(st, ctrl ? CMD_EVAL : CMD_GOTO_CURSOR); /* F4 */
        else if (code == 0x54) execute_cmd(st, CMD_WIN_ZOOM);            /* F5 */
        else if (code == 0x55) st->active_pane ^= 1;                     /* F6 */
        else if (code == 0x56) execute_cmd(st, CMD_TRACE_INTO);          /* F7 */
        else if (code == 0x57) execute_cmd(st, ctrl ? CMD_TOGGLE_BP : CMD_STEP_OVER); /* F8 */
        else if (code == 0x58) execute_cmd(st, ctrl ? CMD_RUN : CMD_COMPILE); /* F9 / Ctrl+F9 */
        else if (code == 0x59) { st->open_menu = 0; st->menu_sel = 0; }  /* F10 */
        else if (code == 0x46 && st->active_pane == 0) {                 /* Delete */
            char *ln = st->lines[st->cur_line];
            int l = (int)strlen(ln);
            push_undo(st, st->cur_line, st->cur_col, 0, ln);
            if (st->cur_col < l) {
                memmove(ln + st->cur_col, ln + st->cur_col + 1, (size_t)(l - st->cur_col));
                st->modified = true;
            } else if (st->cur_line + 1 < st->line_cnt) {
                strncat(ln, st->lines[st->cur_line + 1], MAX_LINE_LEN - 1 - (size_t)l);
                memmove(&st->lines[st->cur_line + 1], &st->lines[st->cur_line + 2],
                        (size_t)(st->line_cnt - st->cur_line - 2) * MAX_LINE_LEN);
                st->line_cnt--;
                st->modified = true;
            }
        }
        st->dirty = true;
        return;
    }

    if (alt && (code == 'x' || code == 'X')) { st->running = false; return; }
    if (code == 27) { st->sel_start = st->sel_end = -1; st->ctrl_k_prefix = st->ctrl_q_prefix = false; st->dirty = true; return; }

    /* Ctrl+K / Ctrl+Q Borland Pascal classic sequences */
    if (st->ctrl_k_prefix) {
        st->ctrl_k_prefix = false;
        if (code == 'b' || code == 'B') st->sel_start = st->cur_line;
        else if (code == 'k' || code == 'K') st->sel_end = st->cur_line;
        else if (code == 'c' || code == 'C') execute_cmd(st, CMD_COPY);
        else if (code == 'y' || code == 'Y') execute_cmd(st, CMD_CUT);
        else if (code == 'v' || code == 'V') execute_cmd(st, CMD_PASTE);
        else if (code == 's' || code == 'S') save_file(st);
        st->dirty = true;
        return;
    }
    if (st->ctrl_q_prefix) {
        st->ctrl_q_prefix = false;
        if (code == 'f' || code == 'F') execute_cmd(st, CMD_FIND);
        else if (code == 'a' || code == 'A') execute_cmd(st, CMD_REPLACE);
        st->dirty = true;
        return;
    }
    if (code == 11) { st->ctrl_k_prefix = true; return; }  /* Ctrl+K */
    if (code == 17) { st->ctrl_q_prefix = true; return; }  /* Ctrl+Q */
    if (code == 12) { execute_cmd(st, CMD_FIND_AGAIN); return; } /* Ctrl+L */
    if (code == 10) { execute_cmd(st, CMD_GOTO); return; }       /* Ctrl+J */
    if (code == 7)  { execute_cmd(st, CMD_COMPILE_GCC); return; } /* Ctrl+G */

    if (st->active_pane == 1) {
        if ((code == '\r' || code == '\n') && st->msg_sel >= 0 && st->msg_sel < st->msg_cnt) {
            jump_to_error_msg(st, st->msgs[st->msg_sel]);
        }
        st->dirty = true;
        return;
    }

    if (code == '\r' || code == '\n') {
        if (st->line_cnt < st->max_lines) {
            char *ln = st->lines[st->cur_line];
            int l = (int)strlen(ln);
            if (st->cur_col > l) st->cur_col = l;
            int indent = 0;
            while (indent < st->cur_col && ln[indent] == ' ' && indent < 32) indent++;
            memmove(&st->lines[st->cur_line + 2], &st->lines[st->cur_line + 1],
                    (size_t)(st->line_cnt - st->cur_line - 1) * MAX_LINE_LEN);
            char *nxt = st->lines[st->cur_line + 1];
            memset(nxt, ' ', (size_t)indent);
            nxt[indent] = '\0';
            strncat(nxt, ln + st->cur_col, MAX_LINE_LEN - 1 - (size_t)indent);
            ln[st->cur_col] = '\0';
            push_undo(st, st->cur_line + 1, indent, 1, nxt);
            st->line_cnt++;
            st->cur_line++;
            st->cur_col = indent;
            st->modified = true;
            ensure_cursor_visible(st);
        }
    } else if (code == '\t') {
        char *ln = st->lines[st->cur_line];
        int l = (int)strlen(ln);
        if (l + 2 < MAX_LINE_LEN) {
            push_undo(st, st->cur_line, st->cur_col, 0, ln);
            memmove(ln + st->cur_col + 2, ln + st->cur_col, (size_t)(l - st->cur_col + 1));
            ln[st->cur_col++] = ' ';
            ln[st->cur_col++] = ' ';
            st->modified = true;
            ensure_cursor_visible(st);
        }
    } else if (code == 8 || code == 127) {
        char *ln = st->lines[st->cur_line];
        if (st->cur_col > 0) {
            int l = (int)strlen(ln);
            push_undo(st, st->cur_line, st->cur_col, 0, ln);
            memmove(ln + st->cur_col - 1, ln + st->cur_col, (size_t)(l - st->cur_col + 1));
            st->cur_col--;
            st->modified = true;
        } else if (st->cur_line > 0) {
            char *prev = st->lines[st->cur_line - 1];
            int pl = (int)strlen(prev);
            push_undo(st, st->cur_line, 0, 2, ln);
            { size_t rem = (pl < MAX_LINE_LEN - 1) ? (size_t)(MAX_LINE_LEN - 1 - pl) : 0; size_t ll = strlen(ln); if (ll > rem) ll = rem; if (ll > 0) memcpy(prev + pl, ln, ll); prev[pl + (int)ll] = '\0'; }
            memmove(&st->lines[st->cur_line], &st->lines[st->cur_line + 1],
                    (size_t)(st->line_cnt - st->cur_line - 1) * MAX_LINE_LEN);
            st->line_cnt--;
            st->cur_line--;
            st->cur_col = pl;
            st->modified = true;
        }
        ensure_cursor_visible(st);
    } else if (code >= 32 && code < 127) {
        char *ln = st->lines[st->cur_line];
        int l = (int)strlen(ln);
        if (l + 1 < MAX_LINE_LEN) {
            push_undo(st, st->cur_line, st->cur_col, 0, ln);
            if (st->cur_col > l) st->cur_col = l;
            memmove(ln + st->cur_col + 1, ln + st->cur_col, (size_t)(l - st->cur_col + 1));
            ln[st->cur_col++] = (char)code;
            st->modified = true;
            ensure_cursor_visible(st);
        }
    }
    st->dirty = true;
}

static void handle_click(ide_t *st, int px, int py) {
    int col = px / CELL_W;
    int row = py / CELL_H;

    if (st->dlg_kind != DLG_NONE && st->dlg_kind != DLG_PROGRESS) {
        if (st->dlg_kind == DLG_INFO) st->dlg_kind = DLG_NONE;
        else if (row == 17 && col >= 32 && col < 52) submit_dialog(st);
        else if (row == 17 && col >= 52) st->dlg_kind = DLG_NONE;
        st->dirty = true;
        return;
    }

    if (st->open_menu >= 0) {
        int m = st->open_menu;
        int cnt = menu_item_count(m);
        int width = 28;
        int x0 = g_menu_x[m] - 1;
        if (x0 + width >= COLS - 1) x0 = COLS - width - 2;
        if (row >= 2 && row < 2 + cnt && col >= x0 && col <= x0 + width) {
            execute_cmd(st, g_menu_items[m][row - 2].cmd_id);
            return;
        }
    }

    if (row == 0) {
        for (int i = 0; i < MENU_COUNT; i++) {
            int w = (int)strlen(g_menus[i]);
            if (col >= g_menu_x[i] - 1 && col <= g_menu_x[i] + w) {
                st->open_menu = (st->open_menu == i) ? -1 : i;
                st->menu_sel = 0;
                st->dirty = true;
                return;
            }
        }
        st->open_menu = -1;
    } else if (row == 33) {
        if (col >= 1 && col <= 8) execute_cmd(st, CMD_HELP_CONTENTS);
        else if (col >= 9 && col <= 15) execute_cmd(st, CMD_SAVE);
        else if (col >= 16 && col <= 23) execute_cmd(st, CMD_OPEN);
        else if (col >= 24 && col <= 30) execute_cmd(st, CMD_WIN_ZOOM);
        else if (col >= 31 && col <= 38) execute_cmd(st, CMD_COMPILE);
        else if (col >= 39 && col <= 47) execute_cmd(st, CMD_RUN);
        else if (col >= 48 && col <= 56) { st->open_menu = 0; st->menu_sel = 0; }
    } else if (row == 1 && col >= COLS - 7 && col <= COLS - 3) {
        execute_cmd(st, CMD_WIN_ZOOM);
    } else if (row >= 2 && row < 2 + ed_visible_rows(st)) {
        st->open_menu = -1;
        st->active_pane = 0;
        int li = st->scroll_y + (row - 2);
        if (col == 1 && li >= 0 && li < st->line_cnt) toggle_bp(st, li);
        else if (li >= 0 && li < st->line_cnt) {
            st->cur_line = li;
            st->cur_col = st->scroll_x + (col - 2);
            ensure_cursor_visible(st);
        }
    } else if (!st->zoomed && row >= 24 && row <= 31) {
        st->open_menu = -1;
        st->active_pane = 1;
        int mi = st->msg_scroll + (row - 24);
        if (mi >= 0 && mi < st->msg_cnt) {
            st->msg_sel = mi;
            jump_to_error_msg(st, st->msgs[mi]);
        }
    }
    st->dirty = true;
}

int main(int argc, char **argv) {
    ide_t *st = (ide_t *)calloc(1, sizeof(ide_t));
    if (!st) return 1;

    /* Dynamically size line buffer based on available system memory */
    st->max_lines = 4096;
    snprintf(st->mem_label, sizeof(st->mem_label), "STD");
#ifdef __AMIGAOS68K_POSIX__
    {
        amiga_mem_info_t mi;
        memset(&mi, 0, sizeof(mi));
        if (amiga_mem_query(&mi) == 0) {
            if (mi.hmem_total_mib >= 1024U) {
                st->max_lines = 8192;
                snprintf(st->mem_label, sizeof(st->mem_label), "HIGH (HMEM %u MiB)", (unsigned)mi.hmem_total_mib);
            } else if (mi.exec_free_bytes > 0 && mi.exec_free_bytes < 4U * 1024U * 1024U) {
                st->max_lines = 1024;
                snprintf(st->mem_label, sizeof(st->mem_label), "LOW");
            }
        }
    }
#endif
    st->lines = (char (*)[MAX_LINE_LEN])calloc((size_t)st->max_lines, MAX_LINE_LEN);
    if (!st->lines) { free(st); return 1; }

    const char *base = strrchr(argv[0], '/');
    base = base ? base + 1 : argv[0];
    st->is_fpc = (strcasecmp(base, "fp") == 0 || strstr(base, "fp") != NULL);
    st->mode_objfpc = st->is_fpc;
    st->target_posix = st->is_fpc;
    st->open_menu = -1;
    st->sel_start = -1;
    st->sel_end = -1;
    st->last_err_line = -1;
    st->running = true;
    st->dirty = true;
    st->wb_win = -1;
    load_options_file(st);

    const char *open_file = NULL;
    int open_menu_arg = -1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--tui") == 0) st->tui_mode = true;
        else if (strcmp(argv[i], "--compile") == 0) st->auto_compile = true;
        else if (strcmp(argv[i], "--run") == 0) { st->auto_compile = true; st->auto_run = true; }
        else if (strcmp(argv[i], "--use-gcc") == 0) st->use_gcc = true;
        else if (strcmp(argv[i], "--open-menu") == 0 && i + 1 < argc) open_menu_arg = atoi(argv[++i]);
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) st->hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            i++;
            st->mode_objfpc = (strcasecmp(argv[i], "objfpc") == 0);
        } else if (strcmp(argv[i], "--target") == 0 && i + 1 < argc) {
            i++;
            st->target_posix = (strcasecmp(argv[i], "posix") == 0);
        } else if (argv[i][0] != '-') {
            open_file = argv[i];
        }
    }

    if (!open_file) open_file = "/usr/share/bp7/examples/hello_bp7.pas";
    load_file(st, open_file);
    add_msg(st, st->is_fpc ? "Free Pascal 3.2.2 IDE ready (MC68060, 10 BP7 menus)."
                           : "Borland Pascal 7.0 IDE ready (MC68060, 10 BP7 menus).");
    add_msg(st, "Keys: F2=Save F3=Open F5=Zoom F9=Compile Ctrl+F9=Run Alt+X=Quit");

    if (st->tui_mode) {
        if (st->auto_compile) do_compile_ext(st, st->auto_run, st->use_gcc);
        if (open_menu_arg >= 0 && open_menu_arg < MENU_COUNT) st->open_menu = open_menu_arg;
        compose_screen(st);
        render_tui(st);
        printf("[BP-IDE-READY] mode=tui file='%s' rc=%d\n", st->file_path, st->last_rc);
        fflush(stdout);
        int ret = (st->last_rc == 0) ? 0 : 1;
        free(st->clip); free(st->lines); free(st);
        return ret;
    }

    const char *wtitle = st->is_fpc ? "Free Pascal 3.2.2 IDE (MC68060)" : "Borland Pascal 7.0 IDE (MC68060)";
    st->wb_win = amiga_wb_win_open(wtitle, WIN_W, WIN_H, 0);
    if (st->wb_win < 0) {
        if (st->auto_compile) do_compile_ext(st, st->auto_run, st->use_gcc);
        compose_screen(st);
        render_tui(st);
        printf("[BP-IDE-READY] mode=headless file='%s' rc=%d\n", st->file_path, st->last_rc);
        fflush(stdout);
        int ret = (st->last_rc == 0) ? 0 : 1;
        free(st->clip); free(st->lines); free(st);
        return ret;
    }

    /* Paint IDE window BEFORE auto-compile so the user visually watches compile/link/run progress! */
    compose_screen(st);
    render_fb(st);
    amiga_wb_win_blit(st->wb_win, st->fb, WIN_W, WIN_H);

    if (st->auto_compile) do_compile_ext(st, st->auto_run, st->use_gcc);
    if (open_menu_arg >= 0 && open_menu_arg < MENU_COUNT) {
        st->open_menu = open_menu_arg;
        st->dirty = true;
    }

    char rx_port_name[32];
    rx_port_name[0] = '\0';
    int rx_port = amiga_rexx_port_open("BPIDE", rx_port_name, sizeof(rx_port_name));
    if (rx_port >= 0) {
        printf("[BP-IDE-AREXX] port='%s'\n", rx_port_name);
        fflush(stdout);
    }

    uint32_t t0 = now_ms();
    bool printed = false;
    while (st->running) {
        if (rx_port >= 0) {
            char rx_cmd[256];
            int mid = amiga_rexx_port_poll(rx_port, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                char verb[32]; size_t vi = 0; const char *rp = rx_cmd;
                while (*rp == ' ' || *rp == '\t') rp++;
                while (*rp && *rp != ' ' && *rp != '\t' && vi + 1 < sizeof(verb)) verb[vi++] = *rp++;
                verb[vi] = '\0';
                while (*rp == ' ' || *rp == '\t') rp++;
                char rres[256]; rres[0] = '\0';
                int rrc = 0;
                if (strcasecmp(verb, "GETFILE") == 0) {
                    snprintf(rres, sizeof(rres), "%s", st->file_path);
                } else if (strcasecmp(verb, "LINES") == 0) {
                    snprintf(rres, sizeof(rres), "%d", st->line_cnt);
                } else if (strcasecmp(verb, "COMPILE") == 0) {
                    do_compile_ext(st, false, false);
                    snprintf(rres, sizeof(rres), "RC=%d", st->last_rc);
                    rrc = st->last_rc ? 10 : 0;
                } else if (strcasecmp(verb, "COMPILEGCC") == 0) {
                    do_compile_ext(st, false, true);
                    snprintf(rres, sizeof(rres), "RC=%d", st->last_rc);
                    rrc = st->last_rc ? 10 : 0;
                } else if (strcasecmp(verb, "VERSION") == 0) {
                    snprintf(rres, sizeof(rres), "BP7 IDE 7.0 (AmigaOS68k)");
                } else if (strcasecmp(verb, "QUIT") == 0) {
                    st->running = false;
                    snprintf(rres, sizeof(rres), "OK");
                } else if (strcasecmp(verb, "HELP") == 0) {
                    snprintf(rres, sizeof(rres), "GETFILE LINES COMPILE COMPILEGCC VERSION QUIT HELP");
                } else {
                    snprintf(rres, sizeof(rres), "ERR unknown command: %s", verb);
                    rrc = 10;
                }
                amiga_rexx_port_reply(rx_port, mid, rrc, rres);
                st->dirty = true;
            }
        }
        if (st->dirty) {
            compose_screen(st);
            render_fb(st);
            amiga_wb_win_blit(st->wb_win, st->fb, WIN_W, WIN_H);
            st->dirty = false;
            if (!printed) {
                printed = true;
                printf("[BP-IDE-READY] mode=gui file='%s' rc=%d\n", st->file_path, st->last_rc);
                fflush(stdout);
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(st->wb_win, &ev, 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) st->running = false;
            else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) handle_click(st, ev.x, ev.y);
            else if (ev.type == AMIGA_WB_EV_KEY) handle_key(st, ev.code, ev.qual, false);
            else if (ev.type == AMIGA_WB_EV_RAWKEY) handle_key(st, ev.code, ev.qual, true);
        }
        if (st->hold_ms > 0 && (int)(now_ms() - t0) >= st->hold_ms) st->running = false;
    }

    if (rx_port >= 0) amiga_rexx_port_close(rx_port);
    amiga_wb_win_close(st->wb_win);
    int ret = (st->last_rc == 0) ? 0 : 1;
    free(st->clip);
    free(st->lines);
    free(st);
    return ret;
}
