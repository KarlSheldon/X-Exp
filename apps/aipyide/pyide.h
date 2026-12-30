#ifndef AMIX64_PYIDE_H
#define AMIX64_PYIDE_H

#include <stddef.h>
#include <stdint.h>

#define PYIDE_MAX_TABS      6
#define PYIDE_MAX_BUF       65536
#define PYIDE_MAX_OUTPUT    32768
#define PYIDE_MAX_UNDO      16
#define PYIDE_MAX_PATH      256

/* Syntax token types for Python 3 highlighting */
typedef enum py_tok_kind {
    PY_TOK_PLAIN = 0,
    PY_TOK_KEYWORD,
    PY_TOK_BUILTIN,
    PY_TOK_STRING,
    PY_TOK_COMMENT,
    PY_TOK_NUMBER,
    PY_TOK_DECORATOR,
    PY_TOK_DEFNAME,
    PY_TOK_OPERATOR,
    PY_TOK_PUNCT,
    PY_TOK_SELF
} py_tok_kind_t;

typedef struct py_color_theme {
    const char *name;
    uint32_t bg;
    uint32_t bg_panel;
    uint32_t bg_gutter;
    uint32_t bg_active_line;
    uint32_t bg_tab;
    uint32_t bg_tab_sel;
    uint32_t bg_btn;
    uint32_t bg_btn_accent;
    uint32_t bg_input;
    uint32_t border;
    uint32_t fg;
    uint32_t fg_dim;
    uint32_t fg_accent;
    uint32_t fg_ok;
    uint32_t fg_warn;
    uint32_t fg_err;
    uint32_t tok_kw;
    uint32_t tok_builtin;
    uint32_t tok_str;
    uint32_t tok_comment;
    uint32_t tok_num;
    uint32_t tok_dec;
    uint32_t tok_def;
    uint32_t tok_op;
    uint32_t tok_self;
} py_color_theme_t;

typedef struct py_help_topic {
    const char *id;
    const char *category;
    const char *title;
    const char *body;
} py_help_topic_t;

/* Syntax highlighter (pyide_syntax.c) */
void py_highlight_line(const char *line, int len, int *in_triple_quote,
                       uint8_t *out_kinds);
uint32_t py_tok_color(const py_color_theme_t *th, uint8_t kind);
int py_parse_traceback_line(const char *output, char *out_file, size_t file_cap);

/* Built-in offline Help database (pyide_help.c) */
int py_help_topic_count(void);
const py_help_topic_t *py_help_get_topic(int idx);
int py_help_find_topic(const char *query);
int py_help_search_summary(const char *query, char *out, size_t cap);

#endif
