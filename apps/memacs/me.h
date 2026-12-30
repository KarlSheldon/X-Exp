#ifndef MEMACS_ME_H
#define MEMACS_ME_H

#include <stdint.h>
#include <stddef.h>

#define MEMACS_VERSION "MEmacs 4.0 (MicroEMACS 3.10 MC68060)"
#define MEMACS_MAX_BUFS     32
#define MEMACS_MAX_WINS     8
#define MEMACS_MAX_KILL     16
#define MEMACS_MAX_UNDO     512
#define MEMACS_MAX_MACRO    512
#define MEMACS_MAX_PAT      128
#define MEMACS_MAX_PROMPT   256
#define MEMACS_MAX_PATH     256
#define MEMACS_NAME_MAX     48
#define MEMACS_DEFAULT_FILL 72
#define MEMACS_DEFAULT_TAB  4

/* Buffer mode bits (MicroEMACS 3.10 compatible) */
#define MD_WRAP    (1U << 0)
#define MD_CMODE   (1U << 1)
#define MD_EXACT   (1U << 2)
#define MD_OVER    (1U << 3)
#define MD_VIEW    (1U << 4)
#define MD_MAGIC   (1U << 5)
#define MD_LINENUM (1U << 6)
#define MD_SYNTAX  (1U << 7)

/* Syntax languages */
#define ME_LANG_NONE     0
#define ME_LANG_C        1
#define ME_LANG_ASM      2
#define ME_LANG_PASCAL   3
#define ME_LANG_AREXX    4
#define ME_LANG_SHELL    5
#define ME_LANG_MARKDOWN 6

/* Syntax token classes */
#define ME_TOK_NORMAL  0
#define ME_TOK_KEYWORD 1
#define ME_TOK_STRING  2
#define ME_TOK_COMMENT 3
#define ME_TOK_NUMBER  4
#define ME_TOK_PREPROC 5
#define ME_TOK_TYPE    6

/* Normalized key codes */
#define ME_KEY_BASE     0x1000
#define ME_KEY_CTRL(c)  ((int)((unsigned char)(c) & 0x1F))
#define ME_KEY_META(c)  (0x2000 | (int)((unsigned char)(c)))
#define ME_KEY_UP       (ME_KEY_BASE + 1)
#define ME_KEY_DOWN     (ME_KEY_BASE + 2)
#define ME_KEY_LEFT     (ME_KEY_BASE + 3)
#define ME_KEY_RIGHT    (ME_KEY_BASE + 4)
#define ME_KEY_HOME     (ME_KEY_BASE + 5)
#define ME_KEY_END      (ME_KEY_BASE + 6)
#define ME_KEY_PGUP     (ME_KEY_BASE + 7)
#define ME_KEY_PGDN     (ME_KEY_BASE + 8)
#define ME_KEY_DEL      (ME_KEY_BASE + 9)
#define ME_KEY_BS       8
#define ME_KEY_TAB      9
#define ME_KEY_RET      13
#define ME_KEY_ESC      27
#define ME_KEY_F(n)     (ME_KEY_BASE + 20 + (n)) /* F1..F10 */

/* Prefix states */
#define ME_PFX_NONE  0
#define ME_PFX_CTRLX 1
#define ME_PFX_META  2
#define ME_PFX_QUOTE 3

/* Minibuffer prompt purposes */
#define ME_PROMPT_NONE        0
#define ME_PROMPT_FIND_FILE   1
#define ME_PROMPT_READ_FILE   2
#define ME_PROMPT_INSERT_FILE 3
#define ME_PROMPT_WRITE_FILE  4
#define ME_PROMPT_SWITCH_BUF  5
#define ME_PROMPT_KILL_BUF    6
#define ME_PROMPT_NAME_BUF    7
#define ME_PROMPT_CH_FNAME    8
#define ME_PROMPT_GOTO_LINE   9
#define ME_PROMPT_SEARCH_FWD  10
#define ME_PROMPT_SEARCH_REV  11
#define ME_PROMPT_REPL_OLD    12
#define ME_PROMPT_REPL_NEW    13
#define ME_PROMPT_QREPL_OLD   14
#define ME_PROMPT_QREPL_NEW   15
#define ME_PROMPT_EXEC_CMD    16
#define ME_PROMPT_SET_MODE    17
#define ME_PROMPT_DEL_MODE    18
#define ME_PROMPT_FILL_COL    19
#define ME_PROMPT_SHELL_CMD   20
#define ME_PROMPT_APROPOS     21

/* Line node */
typedef struct me_line {
    struct me_line *prev;
    struct me_line *next;
    char *text;
    int len;
    int cap;
} me_line_t;

/* Per-buffer undo entry (full-text snapshot for rock-solid undo/redo, bounded) */
typedef struct me_undo_ent {
    char *data;
    int len;
    int dot_row;
    int dot_col;
} me_undo_ent_t;

/* Buffer */
typedef struct me_buf {
    char name[MEMACS_NAME_MAX];
    char filename[MEMACS_MAX_PATH];
    me_line_t *head;
    me_line_t *tail;
    int line_count;
    me_line_t *dot_line;
    int dot_row;
    int dot_col;
    me_line_t *mark_line;
    int mark_row;
    int mark_col;
    int mark_set;
    int top_row;
    int left_col;
    int modified;
    int readonly;
    uint32_t modes;
    int lang;
    /* Undo/Redo ring stacks */
    me_undo_ent_t undo[MEMACS_MAX_UNDO];
    int undo_top;
    int undo_count;
    me_undo_ent_t redo[MEMACS_MAX_UNDO];
    int redo_top;
    int redo_count;
    int ref_wins;
} me_buf_t;

/* Split window */
typedef struct me_win {
    me_buf_t *buf;
    me_line_t *dot_line;
    int dot_row;
    int dot_col;
    me_line_t *mark_line;
    int mark_row;
    int mark_col;
    int mark_set;
    int top_row;
    int left_col;
    int y;          /* top pixel y in canvas */
    int h;          /* total pixel height including mode line */
    int vis_rows;   /* text rows visible */
    int vis_cols;   /* text cols visible */
} me_win_t;

/* Theme palette */
typedef struct me_theme {
    const char *name;
    uint32_t bg;
    uint32_t fg;
    uint32_t gutter_bg;
    uint32_t gutter_fg;
    uint32_t curline_bg;
    uint32_t sel_bg;
    uint32_t cursor_bg;
    uint32_t cursor_fg;
    uint32_t modeline_bg;
    uint32_t modeline_fg;
    uint32_t modeline_dim;
    uint32_t tab_bg;
    uint32_t tab_act_bg;
    uint32_t tab_act_fg;
    uint32_t tab_fg;
    uint32_t mini_bg;
    uint32_t mini_fg;
    uint32_t sb_bg;
    uint32_t sb_thumb;
    uint32_t tok_kw;
    uint32_t tok_str;
    uint32_t tok_cmt;
    uint32_t tok_num;
    uint32_t tok_pp;
    uint32_t tok_type;
} me_theme_t;

/* File picker entry */
#define ME_PICKER_MAX 128
typedef struct me_picker_ent {
    char name[96];
    int is_dir;
    uint32_t size;
} me_picker_ent_t;

/* Global editor state */
typedef struct me_ed {
    me_buf_t *bufs[MEMACS_MAX_BUFS];
    int nbufs;
    me_win_t wins[MEMACS_MAX_WINS];
    int nwins;
    int cur_win;

    char *kill_ring[MEMACS_MAX_KILL];
    int kill_head;
    int kill_count;
    int last_was_kill;
    int last_was_yank;
    int yank_idx;
    int yank_start_row;
    int yank_start_col;
    int yank_end_row;
    int yank_end_col;

    char search_pat[MEMACS_MAX_PAT];
    char replace_pat[MEMACS_MAX_PAT];
    int last_search_dir; /* 1=fwd, -1=rev */
    int fillcol;
    int tabsize;

    int prefix;
    int arg;
    int arg_set;
    int quote_next;

    /* Macro recording / playback */
    int macro_rec;
    int macro_playing;
    int macro_keys[MEMACS_MAX_MACRO];
    int macro_len;

    /* Minibuffer prompt */
    int prompt_kind;
    char prompt_label[64];
    char prompt_buf[MEMACS_MAX_PROMPT];
    int prompt_pos;
    char prompt_aux[MEMACS_MAX_PAT];

    /* Interactive query-replace */
    int qrepl_active;
    char qrepl_old[MEMACS_MAX_PAT];
    char qrepl_new[MEMACS_MAX_PAT];
    int qrepl_match_len;
    int qrepl_count;

    /* File picker modal */
    int picker_active;
    int picker_mode; /* 0=open, 1=insert, 2=save-as */
    char picker_dir[MEMACS_MAX_PATH];
    me_picker_ent_t picker_ents[ME_PICKER_MAX];
    int picker_count;
    int picker_sel;
    int picker_scroll;

    /* Info / Help overlay (0=none, 1=about, 2=keys) */
    int overlay;

    int theme;
    int show_linenum;
    int show_syntax;
    int dirty;
    int running;
    int quit_confirm;
    char status_msg[192];
} me_ed_t;

typedef struct me_cmd {
    const char *name;
    const char *binding;
    const char *desc;
    int (*fn)(me_ed_t *ed, int arg);
} me_cmd_t;

/* Core (me_core.c) */
void me_strlcpy(char *dst, const char *src, size_t cap);
int  me_resolve_path(const char *in, char *out, size_t cap);
const char *me_basename(const char *path);

me_line_t *me_line_new(const char *s, int len);
void me_line_free(me_line_t *ln);
int  me_line_ensure(me_line_t *ln, int need);
int  me_line_insert_bytes(me_line_t *ln, int col, const char *s, int n);
int  me_line_delete_bytes(me_line_t *ln, int col, int n);
me_line_t *me_line_split(me_buf_t *b, me_line_t *ln, int col);
int  me_line_join_next(me_buf_t *b, me_line_t *ln);
me_line_t *me_buf_line_at(me_buf_t *b, int row);
int  me_buf_row_of(me_buf_t *b, me_line_t *target);
void me_buf_clear(me_buf_t *b);
int  me_buf_detect_lang(const char *filename);
char *me_buf_flatten(me_buf_t *b, int *out_len);
void me_buf_load_from_mem(me_buf_t *b, const char *data, int len);

void me_undo_clear(me_buf_t *b);
void me_undo_save(me_buf_t *b);
int  me_buf_undo(me_ed_t *ed);
int  me_buf_redo(me_ed_t *ed);

me_buf_t *me_buf_create(me_ed_t *ed, const char *name);
me_buf_t *me_buf_find(me_ed_t *ed, const char *name);
me_buf_t *me_buf_find_by_file(me_ed_t *ed, const char *path);
int  me_buf_read_file(me_buf_t *b, const char *path);
int  me_buf_save_file(me_buf_t *b, const char *path);
int  me_buf_insert_file(me_buf_t *b, const char *path);
int  me_buf_kill(me_ed_t *ed, me_buf_t *b);

void me_ed_init(me_ed_t *ed);
void me_ed_free(me_ed_t *ed);
void me_set_status(me_ed_t *ed, const char *fmt, ...);

void me_win_sync_to_buf(me_win_t *w);
void me_win_sync_from_buf(me_win_t *w);
me_win_t *me_cur_win(me_ed_t *ed);
me_buf_t *me_cur_buf(me_ed_t *ed);
int  me_win_switch_buf(me_ed_t *ed, me_buf_t *b);
int  me_win_split(me_ed_t *ed);
int  me_win_only(me_ed_t *ed);
int  me_win_delete(me_ed_t *ed);
int  me_win_next(me_ed_t *ed);
int  me_win_prev(me_ed_t *ed);
void me_win_ensure_visible(me_win_t *w);

void me_kill_clear_last(me_ed_t *ed);
void me_kill_push(me_ed_t *ed, const char *text, int len, int append);
const char *me_kill_get(me_ed_t *ed, int offset);
int  me_region_bounds(me_buf_t *b, int *r1, int *c1, int *r2, int *c2);
char *me_region_extract(me_buf_t *b, int *out_len);
int  me_region_delete(me_buf_t *b, me_ed_t *ed, int push_kill);
int  me_insert_text_at_dot(me_buf_t *b, const char *text, int len);

int  me_search(me_ed_t *ed, const char *pat, int dir, int *match_len_out);
int  me_replace_all(me_ed_t *ed, const char *oldp, const char *newp);

void me_syntax_highlight_line(const me_buf_t *b, const char *s, int len, uint8_t *toks, int *in_block_cmt);

/* Commands (me_cmds.c) */
extern const me_cmd_t g_me_cmds[];
extern const int g_me_cmd_count;

const me_cmd_t *me_find_cmd(const char *name);
int  me_exec_cmd_name(me_ed_t *ed, const char *name, int arg);
void me_start_prompt(me_ed_t *ed, int kind, const char *label, const char *initial);
void me_handle_key(me_ed_t *ed, int key);
void me_open_picker(me_ed_t *ed, int mode, const char *dir);
void me_picker_refresh(me_ed_t *ed);
void me_picker_activate(me_ed_t *ed);
int  me_handle_rexx_cmd(me_ed_t *ed, const char *cmd, char *res_out, size_t res_cap);
int  me_run_self_test(void);

/* Named command entry points used by GUI menus/toolbar */
int cmd_new_buf(me_ed_t *ed, int arg);
int cmd_find_file(me_ed_t *ed, int arg);
int cmd_insert_file(me_ed_t *ed, int arg);
int cmd_save_file(me_ed_t *ed, int arg);
int cmd_write_file(me_ed_t *ed, int arg);
int cmd_revert_buffer(me_ed_t *ed, int arg);
int cmd_quit(me_ed_t *ed, int arg);
int cmd_undo(me_ed_t *ed, int arg);
int cmd_redo(me_ed_t *ed, int arg);
int cmd_kill_region(me_ed_t *ed, int arg);
int cmd_copy_region(me_ed_t *ed, int arg);
int cmd_yank(me_ed_t *ed, int arg);
int cmd_kill_line(me_ed_t *ed, int arg);
int cmd_set_mark(me_ed_t *ed, int arg);
int cmd_select_all(me_ed_t *ed, int arg);
int cmd_fill_paragraph(me_ed_t *ed, int arg);
int cmd_search_fwd(me_ed_t *ed, int arg);
int cmd_search_rev(me_ed_t *ed, int arg);
int cmd_hunt_fwd(me_ed_t *ed, int arg);
int cmd_replace_string(me_ed_t *ed, int arg);
int cmd_query_replace(me_ed_t *ed, int arg);
int cmd_goto_line(me_ed_t *ed, int arg);
int cmd_select_buffer(me_ed_t *ed, int arg);
int cmd_next_buffer(me_ed_t *ed, int arg);
int cmd_list_buffers(me_ed_t *ed, int arg);
int cmd_kill_buffer(me_ed_t *ed, int arg);
int cmd_split_win(me_ed_t *ed, int arg);
int cmd_only_win(me_ed_t *ed, int arg);
int cmd_other_win(me_ed_t *ed, int arg);
int cmd_delete_win(me_ed_t *ed, int arg);
int cmd_exec_named(me_ed_t *ed, int arg);
int cmd_begin_macro(me_ed_t *ed, int arg);
int cmd_end_macro(me_ed_t *ed, int arg);
int cmd_exec_macro(me_ed_t *ed, int arg);
int cmd_match_fence(me_ed_t *ed, int arg);
int cmd_count_words(me_ed_t *ed, int arg);
int cmd_shell_cmd(me_ed_t *ed, int arg);
int cmd_toggle_syntax(me_ed_t *ed, int arg);
int cmd_toggle_linenum(me_ed_t *ed, int arg);
int cmd_cycle_theme(me_ed_t *ed, int arg);
int cmd_describe_bindings(me_ed_t *ed, int arg);
int cmd_quick_guide(me_ed_t *ed, int arg);
int cmd_about(me_ed_t *ed, int arg);
int cmd_open_file_direct(me_ed_t *ed, const char *path);

/* GUI / CLI entry points (me_gui.c) */
extern const me_theme_t g_me_themes[4];

#endif /* MEMACS_ME_H */
