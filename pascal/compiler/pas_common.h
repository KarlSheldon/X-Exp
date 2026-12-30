#ifndef PAS_COMMON_H
#define PAS_COMMON_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Clean-room Borland Pascal 7.0 with Objects + Free Pascal compiler (MC68060 GAS backend).
 * Pure portable C11: zero VLAs, zero compiler extensions. */

#define PAS_MAX_DIAG      64
#define PAS_MAX_PATHS     16
#define PAS_MAX_DEFS      64
#define PAS_MAX_UNITS     96
#define PAS_MAX_STR       512
#define PAS_NAME_MAX      64
#define PAS_MAX_SCOPES    16
#define PAS_MAX_FIELDS    96
#define PAS_MAX_METHODS   96
#define PAS_MAX_PARAMS    24
#define PAS_MAX_GENERICS  24
#define PAS_MAX_PROPS     48

typedef enum {
    MODE_TP = 0,
    MODE_OBJFPC = 1,
    MODE_DELPHI = 2
} pas_mode_t;

typedef enum {
    TGT_AMIGA = 0,
    TGT_POSIX = 1
} pas_target_t;

typedef enum {
    TOK_EOF = 0,
    TOK_IDENT,
    TOK_INT,
    TOK_REAL,
    TOK_STR,
    TOK_CHAR,
    /* Punctuation & operators */
    TOK_PLUS, TOK_MINUS, TOK_STAR, TOK_SLASH,
    TOK_EQ, TOK_NE, TOK_LT, TOK_LE, TOK_GT, TOK_GE,
    TOK_ASSIGN, TOK_PLUSEQ, TOK_MINUSEQ, TOK_STAREQ, TOK_SLASHEQ,
    TOK_LPAREN, TOK_RPAREN, TOK_LBRACK, TOK_RBRACK,
    TOK_SEMI, TOK_COLON, TOK_COMMA, TOK_DOT, TOK_DOTDOT,
    TOK_CARET, TOK_AT,
    /* Keywords */
    TOK_PROGRAM, TOK_UNIT, TOK_INTERFACE, TOK_IMPLEMENTATION,
    TOK_INITIALIZATION, TOK_FINALIZATION, TOK_USES,
    TOK_CONST, TOK_TYPE, TOK_VAR, TOK_LABEL, TOK_OUT,
    TOK_PROCEDURE, TOK_FUNCTION, TOK_CONSTRUCTOR, TOK_DESTRUCTOR,
    TOK_PROPERTY, TOK_READ, TOK_WRITE,
    TOK_BEGIN, TOK_END, TOK_IF, TOK_THEN, TOK_ELSE,
    TOK_CASE, TOK_OF, TOK_FOR, TOK_TO, TOK_DOWNTO, TOK_DO,
    TOK_WHILE, TOK_REPEAT, TOK_UNTIL, TOK_WITH, TOK_GOTO,
    TOK_BREAK, TOK_CONTINUE, TOK_EXIT,
    TOK_AND, TOK_OR, TOK_XOR, TOK_NOT, TOK_SHL, TOK_SHR, TOK_DIV, TOK_MOD,
    TOK_IN, TOK_IS, TOK_AS, TOK_NIL, TOK_TRUE, TOK_FALSE,
    TOK_ARRAY, TOK_RECORD, TOK_SET, TOK_FILE, TOK_PACKED,
    TOK_OBJECT, TOK_CLASS, TOK_VIRTUAL, TOK_OVERRIDE, TOK_ABSTRACT,
    TOK_INHERITED, TOK_FORWARD, TOK_EXTERNAL, TOK_NAME, TOK_INLINE,
    TOK_ASM, TOK_PUBLIC, TOK_PRIVATE, TOK_PROTECTED, TOK_PUBLISHED,
    TOK_STRING, TOK_TRY, TOK_EXCEPT, TOK_FINALLY, TOK_RAISE, TOK_ON,
    TOK_GENERIC, TOK_SPECIALIZE, TOK_REINTRODUCE, TOK_OVERLOAD,
    TOK_RESULT_KW, TOK_STATIC, TOK_CDECL, TOK_STDCALL, TOK_PASCAL_KW,
    TOK_ABSOLUTE, TOK_FAR, TOK_NEAR, TOK_EXPORT, TOK_DEFAULT, TOK_INDEX,
    TOK_TEXT_KW, TOK_OPERATOR, TOK_THREADVAR
} pas_tok_kind_t;

typedef struct pas_tok {
    pas_tok_kind_t kind;
    int32_t        line;
    int32_t        col;
    const char    *file;
    int64_t        ival;
    double         fval;
    int32_t        slen;
    char           text[PAS_MAX_STR];
} pas_tok_t;

typedef struct pas_tok_vec {
    pas_tok_t *items;
    int32_t    count;
    int32_t    cap;
    int32_t    pos;
} pas_tok_vec_t;

/* ==================== Types ==================== */
typedef enum {
    TY_VOID = 0,
    TY_BOOL,
    TY_CHAR,
    TY_BYTE,
    TY_SHORTINT,
    TY_SMALLINT,
    TY_WORD,
    TY_LONGINT,
    TY_CARDINAL,
    TY_SINGLE,
    TY_DOUBLE,
    TY_SHORTSTRING,
    TY_ANSISTRING,
    TY_PCHAR,
    TY_POINTER,
    TY_ARRAY,
    TY_RECORD,
    TY_SET,
    TY_TEXT,
    TY_FILE_TYPED,
    TY_FILE_UNTYPED,
    TY_ENUM,
    TY_SUBRANGE,
    TY_OBJECT,   /* BP7 value-type object (optional embedded VMT at offset 0) */
    TY_CLASS,    /* FPC heap-ref class (4-byte handle; VMT at offset 0 of instance) */
    TY_PROC,     /* Procedural / method pointer */
    TY_GENERIC_PARAM
} pas_type_kind_t;

typedef struct pas_type pas_type_t;
typedef struct pas_sym  pas_sym_t;
typedef struct pas_node pas_node_t;

typedef struct pas_field {
    char        name[PAS_NAME_MAX];
    pas_type_t *type;
    uint32_t    offset;
} pas_field_t;

typedef struct pas_method {
    char        name[PAS_NAME_MAX];
    pas_sym_t  *sym;
    int32_t     vmt_slot;     /* -1 = non-virtual */
    bool        is_virtual;
    bool        is_ctor;
    bool        is_dtor;
    bool        is_override;
    pas_type_t *owner;
} pas_method_t;

typedef struct pas_prop {
    char        name[PAS_NAME_MAX];
    pas_type_t *type;
    char        getter[PAS_NAME_MAX];
    char        setter[PAS_NAME_MAX];
    bool        is_field_get;
    bool        is_field_set;
    uint32_t    get_off;
    uint32_t    set_off;
    pas_sym_t  *get_sym;
    pas_sym_t  *set_sym;
} pas_prop_t;

struct pas_type {
    pas_type_kind_t kind;
    char            name[PAS_NAME_MAX];
    char            c_label[96];       /* VMT asm label for object/class */
    uint32_t        size;              /* bytes (4 for class reference!) */
    uint32_t        instance_size;     /* actual bytes allocated for class/object */
    uint32_t        str_max;           /* ShortString max len (1..255) */
    bool            is_signed;
    bool            is_open_array;
    int32_t         arr_lo;
    int32_t         arr_hi;
    pas_type_t     *base;              /* elem / pointed / file elem / subrange base */
    pas_type_t     *parent;            /* object/class parent */
    bool            has_vmt;
    int32_t         vmt_slot_count;
    bool            vmt_emitted;
    pas_field_t    *fields;
    int32_t         field_cnt;
    int32_t         field_cap;
    pas_method_t   *methods;
    int32_t         method_cnt;
    int32_t         method_cap;
    pas_prop_t     *props;
    int32_t         prop_cnt;
    int32_t         prop_cap;
    /* For TY_PROC */
    pas_type_t     *ret_type;
    pas_type_t     *param_types[PAS_MAX_PARAMS];
    int32_t         param_kinds[PAS_MAX_PARAMS]; /* 0=val,1=var,2=const,3=out */
    int32_t         param_cnt;
    bool            is_method_ptr;
    struct pas_type *next;
};

/* ==================== Symbols & Scopes ==================== */
typedef enum {
    SYM_VAR = 0,
    SYM_PARAM,
    SYM_CONST,
    SYM_TYPE,
    SYM_PROC,
    SYM_UNIT
} pas_sym_kind_t;

typedef enum {
    PK_VAL = 0,
    PK_VAR = 1,
    PK_CONST = 2,
    PK_OUT = 3
} pas_param_kind_t;

typedef struct pas_scope {
    pas_sym_t        *syms;
    struct pas_scope *parent;
    pas_sym_t        *owner_proc;
    int32_t           depth;          /* 0 = global/unit, 1 = top-level proc, 2+ = nested */
    int32_t           local_bytes;    /* negative offsets grow down from %a6 */
} pas_scope_t;

struct pas_sym {
    pas_sym_kind_t kind;
    char           name[PAS_NAME_MAX];
    char           asm_name[128];
    char           unit_name[PAS_NAME_MAX];
    pas_type_t    *type;
    int32_t        depth;
    int32_t        offset;            /* %a6-relative for locals/params */
    pas_param_kind_t pkind;
    bool           is_global;
    bool           is_interface;
    bool           is_const_real;
    bool           is_const_str;
    int64_t        c_ival;
    double         c_fval;
    char           c_sval[PAS_MAX_STR];
    int32_t        c_slen;
    /* For SYM_PROC */
    pas_sym_t     *params[PAS_MAX_PARAMS];
    int32_t        param_cnt;
    pas_type_t    *ret_type;
    pas_type_t    *owner_type;        /* non-null for methods */
    bool           is_method;
    bool           is_ctor;
    bool           is_dtor;
    bool           is_virtual;
    bool           is_override;
    bool           is_external;
    bool           is_inline;
    bool           is_forward;
    bool           has_body;
    bool           is_varargs;
    int32_t        vmt_slot;
    uint8_t        inline_bytes[64];
    int32_t        inline_len;
    int32_t        local_bytes;
    int32_t        result_off;
    bool           needs_slink;       /* nested proc takes hidden static link param */
    pas_scope_t   *local_scope;
    pas_node_t    *body;
    pas_sym_t     *next;
    pas_sym_t     *all_proc_next;
};

/* Generic template token capture */
typedef struct pas_generic_def {
    char       name[PAS_NAME_MAX];
    char       tparam[PAS_NAME_MAX];
    pas_tok_t *toks;
    int32_t    tok_cnt;
    bool       is_class;
} pas_generic_def_t;

/* ==================== AST Nodes ==================== */
typedef enum {
    ND_NOP = 0,
    ND_BLOCK,
    ND_ASSIGN,
    ND_CALL,
    ND_IF,
    ND_CASE,
    ND_FOR,
    ND_WHILE,
    ND_REPEAT,
    ND_WITH,
    ND_BREAK,
    ND_CONTINUE,
    ND_EXIT,
    ND_TRY_EXCEPT,
    ND_TRY_FINALLY,
    ND_RAISE,
    ND_ASM,
    ND_INLINE,
    ND_WRITELN,
    ND_READLN,
    ND_NEW,
    ND_DISPOSE,
    /* Expressions */
    ND_INT,
    ND_REAL,
    ND_STR,
    ND_CHAR,
    ND_BOOL,
    ND_NIL,
    ND_VAR,
    ND_SELF,
    ND_RESULT,
    ND_FIELD,
    ND_INDEX,
    ND_DEREF,
    ND_ADDR,
    ND_UNOP,
    ND_BINOP,
    ND_CAST,
    ND_IS,
    ND_AS,
    ND_SET_LIT,
    ND_INTRINSIC,
    ND_PROP_GET,
    ND_PROP_SET,
    ND_INHERITED_CALL
} pas_node_kind_t;

typedef struct pas_case_arm {
    pas_node_t *lo;
    pas_node_t *hi;
    pas_node_t *stmt;
} pas_case_arm_t;

typedef struct pas_except_arm {
    pas_type_t *exc_type;
    pas_sym_t  *exc_var;
    pas_node_t *stmt;
} pas_except_arm_t;

typedef struct pas_write_arg {
    pas_node_t *expr;
    pas_node_t *width;
    pas_node_t *prec;
} pas_write_arg_t;

typedef struct pas_set_elem {
    pas_node_t *lo;
    pas_node_t *hi;
} pas_set_elem_t;

struct pas_node {
    pas_node_kind_t kind;
    int32_t         line;
    pas_type_t     *type;
    pas_sym_t      *sym;
    pas_node_t     *a;
    pas_node_t     *b;
    pas_node_t     *c;
    pas_node_t     *d;
    pas_node_t    **list;
    int32_t         list_cnt;
    int32_t         list_cap;
    int32_t         op;          /* tok kind or intrinsic id or offset */
    int64_t         ival;
    double          fval;
    int32_t         slen;
    char           *sval;
    bool            flag1;
    bool            flag2;
    pas_prop_t     *prop;
    pas_field_t    *field;
    pas_method_t   *method;
    pas_case_arm_t *arms;
    int32_t         arm_cnt;
    pas_except_arm_t *earms;
    int32_t         earm_cnt;
    pas_write_arg_t *wargs;
    int32_t         warg_cnt;
    pas_set_elem_t *selems;
    int32_t         selem_cnt;
};

typedef struct pas_unit_info {
    char        name[PAS_NAME_MAX];
    char        path[PAS_MAX_STR];
    bool        loaded;
    bool        initializing;
    pas_sym_t  *init_proc;
    pas_sym_t  *fini_proc;
    pas_scope_t *iface_scope;
    pas_scope_t *impl_scope;
    pas_node_t *init_body;
    pas_node_t *fini_body;
} pas_unit_info_t;

/* ==================== Compiler Context ==================== */
typedef struct pas_ctx {
    pas_mode_t       mode;
    pas_target_t     target;
    bool             long_strings;    /* {$H+} */
    bool             io_checks;       /* {$I+} */
    bool             range_checks;    /* {$R+} */
    bool             verbose;
    bool             emit_asm_only;   /* -S */
    bool             compile_only;    /* -c */
    const char      *out_path;
    const char      *out_dir;
    const char      *sysroot;
    const char      *ndk_dir;
    const char      *bp7_dir;
    const char      *as_bin;
    const char      *ld_bin;
    const char      *elf2hunk_bin;
    const char      *unit_paths[PAS_MAX_PATHS];
    int32_t          unit_path_cnt;
    const char      *inc_paths[PAS_MAX_PATHS];
    int32_t          inc_path_cnt;
    char             defines[PAS_MAX_DEFS][PAS_NAME_MAX];
    int32_t          def_cnt;
    /* Diagnostics */
    int32_t          err_cnt;
    char             last_err[256];
    /* Global types */
    pas_type_t      *ty_void;
    pas_type_t      *ty_bool;
    pas_type_t      *ty_char;
    pas_type_t      *ty_byte;
    pas_type_t      *ty_shortint;
    pas_type_t      *ty_smallint;
    pas_type_t      *ty_word;
    pas_type_t      *ty_longint;
    pas_type_t      *ty_cardinal;
    pas_type_t      *ty_single;
    pas_type_t      *ty_double;
    pas_type_t      *ty_shortstr;
    pas_type_t      *ty_ansistr;
    pas_type_t      *ty_pchar;
    pas_type_t      *ty_pointer;
    pas_type_t      *ty_text;
    pas_type_t      *ty_file;
    pas_type_t      *ty_charset;
    pas_type_t      *ty_intset;
    pas_type_t      *ty_tobject;
    pas_type_t      *ty_exception;
    pas_type_t      *all_types;
    /* Scopes & symbols */
    pas_scope_t     *global_scope;
    pas_scope_t     *cur_scope;
    pas_sym_t       *all_procs;
    pas_sym_t       *all_procs_tail;
    pas_sym_t       *all_globals;
    pas_sym_t       *cur_proc;
    pas_type_t      *cur_class;
    /* Active parser token stream */
    pas_tok_vec_t   *toks;
    /* Program & units */
    char             prog_name[PAS_NAME_MAX];
    pas_node_t      *prog_body;
    pas_unit_info_t  units[PAS_MAX_UNITS];
    int32_t          unit_cnt;
    pas_unit_info_t *init_order[PAS_MAX_UNITS];
    int32_t          init_order_cnt;
    /* Generics */
    pas_generic_def_t generics[PAS_MAX_GENERICS];
    int32_t          generic_cnt;
    /* Codegen */
    FILE            *out;
    int32_t          lbl_seq;
    int32_t          str_seq;
    int32_t          loop_depth;
    int32_t          break_lbl[32];
    int32_t          cont_lbl[32];
    int32_t          cur_exit_lbl;
    int32_t          cur_exc_depth;
    /* String literal pool */
    char           **str_pool;
    int32_t         *str_lens;
    int32_t          str_cnt;
    int32_t          str_cap;
    /* Globals emitted */
    pas_sym_t      **glob_list;
    int32_t          glob_cnt;
    int32_t          glob_cap;
    /* Active unit context */
    pas_unit_info_t *cur_unit;
    bool             in_interface;
    int32_t          sym_seq;
    /* For parsing with-blocks */
    pas_node_t      *with_exprs[8];
    pas_type_t      *with_types[8];
    int32_t          with_cnt;
} pas_ctx_t;

/* Intrinsic IDs */
enum {
    INTR_INC = 1, INTR_DEC, INTR_ORD, INTR_CHR, INTR_PRED, INTR_SUCC,
    INTR_ODD, INTR_ABS, INTR_SQR, INTR_SQRT, INTR_SIN, INTR_COS,
    INTR_EXP, INTR_LN, INTR_ARCTAN, INTR_TRUNC, INTR_ROUND,
    INTR_RANDOM, INTR_RANDOMIZE, INTR_SIZEOF, INTR_HIGH, INTR_LOW,
    INTR_LENGTH, INTR_SETLENGTH, INTR_COPY, INTR_POS, INTR_DELETE,
    INTR_INSERT, INTR_STR, INTR_VAL, INTR_UPCASE, INTR_INCLUDE,
    INTR_EXCLUDE, INTR_FILLCHAR, INTR_MOVE, INTR_ASSIGNED, INTR_ADDR,
    INTR_HALT, INTR_PARAMCOUNT, INTR_PARAMSTR, INTR_GETMEM, INTR_FREEMEM,
    INTR_ASSIGN, INTR_RESET, INTR_REWRITE, INTR_APPEND, INTR_CLOSE,
    INTR_EOF, INTR_EOLN, INTR_IORESULT, INTR_BLOCKREAD, INTR_BLOCKWRITE,
    INTR_FILESIZE, INTR_FILEPOS, INTR_SEEK, INTR_ERASE, INTR_RENAME,
    INTR_MKDIR, INTR_RMDIR, INTR_CHDIR, INTR_GETDIR,
    INTR_UPPERCASE, INTR_LOWERCASE, INTR_TRIM, INTR_INTTOSTR, INTR_FLOATTOSTR,
    INTR_STRTOINT, INTR_FILEEXISTS, INTR_DIREXISTS, INTR_PTR, INTR_LO, INTR_HI,
    INTR_SWAP, INTR_TYPEOF
};

/* ==================== Shared Helpers ==================== */
int  pas_stricmp(const char *a, const char *b);
void pas_strncpy(char *d, const char *s, size_t n);
void *pas_zalloc(size_t n);
void pas_error(pas_ctx_t *ctx, int32_t line, int32_t col, const char *file, const char *fmt, ...);
void pas_define(pas_ctx_t *ctx, const char *sym);
void pas_undef(pas_ctx_t *ctx, const char *sym);
bool pas_is_defined(pas_ctx_t *ctx, const char *sym);

/* Lexer (pas_lexer.c) */
bool pas_lex_file(pas_ctx_t *ctx, const char *path, pas_tok_vec_t *out, int depth);
void pas_tok_vec_free(pas_tok_vec_t *v);
void pas_tok_vec_push(pas_tok_vec_t *v, const pas_tok_t *t);
const char *pas_tok_name(pas_tok_kind_t k);

/* Types & Symbols (pas_types.c) */
void pas_types_init(pas_ctx_t *ctx);
pas_type_t *pas_type_new(pas_ctx_t *ctx, pas_type_kind_t k, const char *name, uint32_t size);
pas_type_t *pas_type_shortstr(pas_ctx_t *ctx, uint32_t max_len);
pas_type_t *pas_type_ptr(pas_ctx_t *ctx, pas_type_t *base);
pas_type_t *pas_type_array(pas_ctx_t *ctx, int32_t lo, int32_t hi, pas_type_t *elem);
pas_type_t *pas_type_file(pas_ctx_t *ctx, pas_type_t *elem);
pas_type_t *pas_type_set(pas_ctx_t *ctx, pas_type_t *elem);
pas_type_t *pas_type_object(pas_ctx_t *ctx, const char *name, pas_type_t *parent, bool is_class);
void pas_type_add_field(pas_type_t *t, const char *name, pas_type_t *ft);
pas_field_t *pas_type_find_field(pas_type_t *t, const char *name);
pas_method_t *pas_type_find_method(pas_type_t *t, const char *name);
pas_method_t *pas_type_find_method_in(pas_type_t *t, const char *name);
pas_method_t *pas_type_add_method(pas_type_t *t, const char *name, pas_sym_t *sym,
                                  bool is_virt, bool is_ctor, bool is_dtor, bool is_override);
pas_prop_t *pas_type_find_prop(pas_type_t *t, const char *name);
bool pas_type_is_int(const pas_type_t *t);
bool pas_type_is_real(const pas_type_t *t);
bool pas_type_is_str(const pas_type_t *t);
bool pas_type_is_num(const pas_type_t *t);
bool pas_type_is_ord(const pas_type_t *t);
bool pas_type_is_ptr_like(const pas_type_t *t);
bool pas_type_compat_class(const pas_type_t *sub, const pas_type_t *sup);
pas_scope_t *pas_scope_push(pas_ctx_t *ctx, pas_sym_t *owner_proc);
void pas_scope_pop(pas_ctx_t *ctx);
pas_sym_t *pas_sym_add(pas_ctx_t *ctx, pas_scope_t *sc, pas_sym_kind_t k, const char *name, pas_type_t *t);
pas_sym_t *pas_sym_find(pas_ctx_t *ctx, const char *name);
pas_sym_t *pas_sym_find_in(pas_scope_t *sc, const char *name);
void pas_track_global(pas_ctx_t *ctx, pas_sym_t *s);
void pas_track_proc(pas_ctx_t *ctx, pas_sym_t *s);
char *pas_find_file(pas_ctx_t *ctx, const char *name, const char *ext, const char *cur_file, char *out, size_t cap);
pas_node_t *pas_node_new(pas_node_kind_t k, int32_t line);
void pas_node_push(pas_node_t *n, pas_node_t *child);

/* Parser (pas_parser.c) */
bool pas_parse_program(pas_ctx_t *ctx, const char *path);
bool pas_parse_unit(pas_ctx_t *ctx, const char *unit_name, const char *cur_file);

/* Codegen (pas_codegen.c) */
bool pas_codegen(pas_ctx_t *ctx, const char *asm_path);

#endif /* PAS_COMMON_H */
