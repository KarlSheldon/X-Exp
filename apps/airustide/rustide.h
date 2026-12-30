#ifndef AMIX64_RUSTIDE_H
#define AMIX64_RUSTIDE_H

#include <stddef.h>
#include <stdint.h>

#define RUSTIDE_MAX_TABS    6
#define RUSTIDE_MAX_BUF     65536
#define RUSTIDE_MAX_OUTPUT  32768
#define RUSTIDE_MAX_PATH    256

typedef enum rs_hl_tok {
    RS_TOK_PLAIN = 0,
    RS_TOK_KEYWORD,
    RS_TOK_TYPE,
    RS_TOK_MACRO,
    RS_TOK_LIFETIME,
    RS_TOK_ATTR,
    RS_TOK_STRING,
    RS_TOK_COMMENT,
    RS_TOK_DOC_COMMENT,
    RS_TOK_NUMBER,
    RS_TOK_DEFNAME,
    RS_TOK_OPERATOR,
    RS_TOK_SELF
} rs_hl_tok_t;

typedef struct rs_color_theme {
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
    uint32_t tok_type;
    uint32_t tok_macro;
    uint32_t tok_life;
    uint32_t tok_attr;
    uint32_t tok_str;
    uint32_t tok_comment;
    uint32_t tok_doc;
    uint32_t tok_num;
    uint32_t tok_def;
    uint32_t tok_op;
    uint32_t tok_self;
} rs_color_theme_t;

typedef struct rs_help_topic {
    const char *id;
    const char *category;
    const char *title;
    const char *body;
} rs_help_topic_t;

/* Syntax highlighter (rustide_syntax.c) */
void     rs_highlight_line(const char *line, int len, int *block_comment_depth,
                           uint8_t *out_kinds);
uint32_t rs_tok_color(const rs_color_theme_t *th, uint8_t kind);
int      rs_parse_error_line(const char *output, char *out_file, size_t file_cap);

/* Built-in offline Help database (rustide_help.c) */
int                    rs_help_topic_count(void);
const rs_help_topic_t *rs_help_get_topic(int idx);
int                    rs_help_find_topic(const char *query);
int                    rs_help_search_summary(const char *query, char *out, size_t cap);

#endif
