#ifndef AMIX64_RS_COMMON_H
#define AMIX64_RS_COMMON_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RS_MAX_DIAGS   64
#define RS_MAX_SYMS    256
#define RS_MAX_STRUCTS 64
#define RS_MAX_ENUMS   64
#define RS_MAX_FUNCS   256
#define RS_MAX_MODS    16

typedef enum rs_tok_type {
    RT_EOF = 0,
    RT_IDENT,
    RT_INT,
    RT_FLOAT,
    RT_STR,
    RT_CHAR,
    RT_LIFETIME,
    RT_DOC_COMMENT,
    /* Keywords */
    RT_FN, RT_LET, RT_MUT, RT_CONST, RT_STATIC, RT_STRUCT, RT_ENUM,
    RT_IMPL, RT_TRAIT, RT_FOR, RT_IN, RT_WHILE, RT_LOOP, RT_IF, RT_ELSE,
    RT_MATCH, RT_RETURN, RT_BREAK, RT_CONTINUE, RT_PUB, RT_USE, RT_MOD,
    RT_AS, RT_TRUE, RT_FALSE, RT_TYPE, RT_WHERE, RT_MOVE, RT_REF,
    RT_SELF, RT_SELF_TYPE, RT_EXTERN, RT_UNSAFE, RT_ASYNC, RT_AWAIT, RT_DYN,
    /* Punctuation & Operators */
    RT_LPAREN, RT_RPAREN, RT_LBRACE, RT_RBRACE, RT_LBRACK, RT_RBRACK,
    RT_SEMI, RT_COLON, RT_DCOLON, RT_COMMA, RT_DOT, RT_DOTDOT, RT_DOTDOTEQ,
    RT_ARROW, RT_FATARROW, RT_HASH, RT_BANG, RT_QUEST, RT_AT, RT_UNDERSCORE,
    RT_EQ, RT_EQEQ, RT_NEQ, RT_LT, RT_LE, RT_GT, RT_GE,
    RT_PLUS, RT_MINUS, RT_STAR, RT_SLASH, RT_PERCENT,
    RT_AMP, RT_AMPAMP, RT_PIPE, RT_PIPEPIPE, RT_CARET, RT_SHL, RT_SHR,
    RT_PLUSEQ, RT_MINUSEQ, RT_STAREQ, RT_SLASHEQ, RT_PERCENTEQ,
    RT_AMPEQ, RT_PIPEEQ, RT_CARETEQ
} rs_tok_type_t;

typedef struct rs_tok {
    rs_tok_type_t type;
    const char   *start;
    int           len;
    int           line;
    int           col;
    char          text[256];
    int64_t       ival;
    double        fval;
    int           is_float_lit;
    char          suffix[16];
} rs_tok_t;

typedef struct rs_tok_vec {
    rs_tok_t *data;
    int       len;
    int       cap;
} rs_tok_vec_t;

typedef enum rs_ty_kind {
    TY_UNKNOWN = 0,
    TY_UNIT,
    TY_I64,
    TY_U64,
    TY_F64,
    TY_BOOL,
    TY_CHAR,
    TY_STR,     /* &str */
    TY_STRING,  /* String (owned/move) */
    TY_VEC,     /* Vec<T> (owned/move) */
    TY_MAP,     /* HashMap<K,V> (owned/move) */
    TY_OPTION,  /* Option<T> */
    TY_RESULT,  /* Result<T,E> */
    TY_STRUCT,
    TY_ENUM,
    TY_REF,
    TY_MUT_REF
} rs_ty_kind_t;

typedef struct rs_type {
    rs_ty_kind_t kind;
    char         name[64];
    int          elem_kind; /* for Vec/Option/Result */
} rs_type_t;

static inline int rs_ty_is_move(rs_ty_kind_t k) {
    return (k == TY_STRING || k == TY_VEC || k == TY_MAP || k == TY_STRUCT);
}

typedef struct rs_diag {
    char code[16];
    char msg[256];
    char file[256];
    int  line;
    int  col;
    int  is_warn;
} rs_diag_t;

typedef struct rs_diag_list {
    rs_diag_t items[RS_MAX_DIAGS];
    int       count;
    int       errors;
} rs_diag_list_t;

/* AST Node */
typedef enum rs_node_kind {
    RN_PROGRAM = 0,
    RN_FN,
    RN_STRUCT,
    RN_ENUM,
    RN_IMPL,
    RN_TRAIT,
    RN_CONST,
    RN_USE,
    RN_MOD,
    RN_TYPE_ALIAS,
    RN_EXTERN_FN,
    /* Statements */
    RN_BLOCK,
    RN_LET,
    RN_RETURN,
    RN_BREAK,
    RN_CONTINUE,
    RN_EXPR_STMT,
    /* Expressions */
    RN_INT,
    RN_FLOAT,
    RN_STR,
    RN_CHAR,
    RN_BOOL,
    RN_UNIT,
    RN_IDENT,
    RN_PATH,
    RN_BINOP,
    RN_UNOP,
    RN_ASSIGN,
    RN_CAST,
    RN_TRY,
    RN_CALL,
    RN_METHOD,
    RN_FIELD,
    RN_INDEX,
    RN_MACRO,
    RN_IF,
    RN_IF_LET,
    RN_WHILE,
    RN_LOOP,
    RN_FOR,
    RN_MATCH,
    RN_MATCH_ARM,
    RN_CLOSURE,
    RN_STRUCT_LIT,
    RN_ARRAY_LIT,
    RN_RANGE,
    RN_FIELD_INIT,
    RN_PARAM,
    RN_ENUM_VAR,
    RN_TUPLE
} rs_node_kind_t;

typedef struct rs_node {
    rs_node_kind_t   kind;
    int              line;
    int              col;
    char             name[128];
    char             op[16];
    char             doc[512];
    int64_t          ival;
    double           fval;
    int              flag_pub;
    int              flag_mut;
    int              flag_test;
    int              flag_ref;
    int              flag_inclusive;
    int              flag_borrow_mut;
    rs_type_t        ty;
    struct rs_node **kids;
    int              nkids;
    int              kcap;
    struct rs_node  *a;
    struct rs_node  *b;
    struct rs_node  *c;
    /* Extra metadata for impl / fn / struct */
    char             trait_name[64];
    char             self_type[64];
    char             params_raw[128];
    int              ret_tail; /* last stmt in block is tail expression */
} rs_node_t;

/* Compiler context */
typedef struct rs_sym_meta {
    char         name[64];
    rs_type_t    ty;
    int          is_mut;
    int          moved;
    int          moved_line;
    int          is_param;
    int          is_const;
    int          scope_depth;
} rs_sym_meta_t;

typedef struct rs_struct_field {
    char      name[64];
    rs_type_t ty;
} rs_struct_field_t;

typedef struct rs_struct_info {
    char              name[64];
    rs_struct_field_t fields[24];
    int               nfields;
    int               has_debug;
    int               has_clone;
    int               has_copy;
} rs_struct_info_t;

typedef struct rs_enum_var_info {
    char      name[64];
    int       has_payload;
    rs_type_t payload_ty;
} rs_enum_var_info_t;

typedef struct rs_enum_info {
    char               name[64];
    rs_enum_var_info_t vars[24];
    int                nvars;
} rs_enum_info_t;

typedef struct rs_fn_sig {
    char      name[128]; /* plain name or Type::method */
    rs_type_t params[16];
    char      param_names[16][64];
    int       param_mut[16];
    int       nparams;
    rs_type_t ret_ty;
    int       is_method;
    int       self_mut;
    int       is_test;
    int       is_extern;
    char      owner[64];
} rs_fn_sig_t;

typedef struct rs_ctx {
    const char      *filename;
    const char      *src;
    rs_diag_list_t   diags;
    rs_struct_info_t structs[RS_MAX_STRUCTS];
    int              nstructs;
    rs_enum_info_t   enums[RS_MAX_ENUMS];
    int              nenums;
    rs_fn_sig_t      funcs[RS_MAX_FUNCS];
    int              nfuncs;
    int              test_mode;
} rs_ctx_t;

/* Helpers */
rs_node_t *rs_node_new(rs_node_kind_t k, int line, int col);
void       rs_node_add(rs_node_t *parent, rs_node_t *child);
void       rs_node_free(rs_node_t *n);
void       rs_diag_emit(rs_ctx_t *ctx, int is_warn, const char *code,
                        int line, int col, const char *msg);
void       rs_diags_print(const rs_ctx_t *ctx, FILE *out);

/* Lexer */
int        rs_lex(const char *src, rs_tok_vec_t *out, rs_ctx_t *ctx);
void       rs_tok_vec_free(rs_tok_vec_t *v);

/* Parser */
rs_node_t *rs_parse(const rs_tok_vec_t *toks, rs_ctx_t *ctx);
rs_type_t  rs_parse_type_name(const char *name);

/* Checker (ownership, mutability, moves, types) */
int        rs_check_program(rs_node_t *prog, rs_ctx_t *ctx);
rs_struct_info_t *rs_find_struct(rs_ctx_t *ctx, const char *name);
rs_enum_info_t   *rs_find_enum(rs_ctx_t *ctx, const char *name);
rs_fn_sig_t      *rs_find_func(rs_ctx_t *ctx, const char *name);

/* Codegen (emits clean C11 linked against rust_std.h / librust_std.a) */
int        rs_codegen_c(rs_node_t *prog, rs_ctx_t *ctx, FILE *out);

/* Built-in rustfmt & rustdoc */
int        rs_format_source(const char *src, char **out_buf);
int        rs_generate_docs(const rs_node_t *prog, const char *crate_name, FILE *out);

#endif
