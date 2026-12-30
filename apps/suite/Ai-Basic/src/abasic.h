#ifndef ABASIC_H
#define ABASIC_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ABASIC_VERSION "1.0"
#define ABASIC_DATE    "28.12.2026"
#define ABASIC_MAX_FILES    16
#define ABASIC_MAX_DIMS     8
#define ABASIC_MAX_FN_ARGS  8
#define ABASIC_MAX_FOR      64
#define ABASIC_MAX_WHILE    64
#define ABASIC_MAX_GOSUB    128
#define ABASIC_MAX_LINE_LEN 1024
#define ABASIC_MAX_STR_LEN  32767
#define ABASIC_MAX_FOLLOW   32
#define ABASIC_PI           3.14159265358979323846

/* Appendix B ABasiC Error Codes */
enum AbErrorCode {
    ERR_UNDEFINED        = 0,
    ERR_SYNTAX           = 2,
    ERR_RETURN_NO_GOSUB  = 3,
    ERR_OUT_OF_DATA      = 4,
    ERR_ILLEGAL_FUNC     = 5,
    ERR_OVERFLOW         = 6,
    ERR_OUT_OF_MEMORY    = 7,
    ERR_UNDEF_LINE       = 8,
    ERR_SUBSCRIPT        = 9,
    ERR_DUP_ARRAY        = 10,
    ERR_DIV_ZERO         = 11,
    ERR_ILLEGAL_DIRECT   = 12,
    ERR_TYPE_MISMATCH    = 13,
    ERR_STRING_TOO_LONG  = 15,
    ERR_CONT_ONLY_BREAK  = 17,
    ERR_UNDEF_FUNC       = 18,
    ERR_RESUME_NO_TRAP   = 20,
    ERR_OPERAND_MISSING  = 22,
    ERR_LINE_TOO_LONG    = 23,
    ERR_FIELD_OVERFLOW   = 50,
    ERR_BAD_FILE_NUM     = 51,
    ERR_FILE_NOT_FOUND   = 52,
    ERR_BAD_FILE_MODE    = 53,
    ERR_FILE_OPEN        = 54,
    ERR_DISK_IO          = 57,
    ERR_FILE_EXISTS      = 58,
    ERR_EOF              = 62,
    ERR_BAD_RECORD       = 63,
    ERR_BAD_FILE_NAME    = 64,
    ERR_BAD_CHAR_FILE    = 65,
    ERR_NO_LINE_NUM      = 66,
    ERR_BREAK            = 99,
    ERR_PROG_TOO_LARGE   = 101,
    ERR_BAD_LINE_NUM     = 103,
    ERR_VAR_REQUIRED     = 104,
    ERR_EXPR_COMPLEX     = 106,
    ERR_INT_OVERFLOW     = 107,
    ERR_REDO_FROM_START  = 108,
    ERR_STOP             = 109,
    ERR_GOSUB_DEEP       = 110,
    ERR_BAD_BLOAD        = 111,
    ERR_CMD_NOT_ALLOWED  = 202,
    ERR_LINE_NUM_REQ     = 203,
    ERR_FOR_NO_NEXT      = 204,
    ERR_NEXT_NO_FOR      = 205,
    ERR_COMMA_REQ        = 206,
    ERR_PAREN_REQ        = 207,
    ERR_BAD_OPT_BASE     = 208,
    ERR_TOO_MANY_ARGS    = 210,
    ERR_DUP_FUNC         = 213,
    ERR_JUMP_INTO_LOOP   = 214,
    ERR_DUP_LINE_NUM     = 215,
    ERR_SYSTEM_ERROR     = 221,
    ERR_PROG_WONT_RUN    = 222,
    ERR_TOO_MANY_FOR     = 223
};

typedef enum AbType {
    AB_TYPE_NONE = 0,
    AB_TYPE_INT  = 1,   /* % 32-bit signed integer */
    AB_TYPE_SNG  = 2,   /* ! single-precision float (default) */
    AB_TYPE_DBL  = 3,   /* # double-precision float */
    AB_TYPE_STR  = 4    /* $ string */
} AbType;

/* Errata R-148: VARPTR(S$) yields a descriptor with 2-byte length at +0
 * followed by the data pointer at +2 (4-byte pointer on m68k). */
#if defined(_MSC_VER)
#pragma pack(push, 2)
typedef struct AbStrHdr {
    uint16_t len;
    char *data;
} AbStrHdr;
#pragma pack(pop)
#else
typedef struct __attribute__((packed, aligned(2))) AbStrHdr {
    uint16_t len;
    char *data;
} AbStrHdr;
#endif

typedef struct AbString {
    AbStrHdr hdr;       /* must stay at offset 0 for VARPTR(S$) */
    uint16_t cap;
    uint8_t  is_field;  /* 1 if aliased into a random file FIELD buffer */
    uint8_t  field_file;
    uint16_t field_off;
    uint16_t field_len;
} AbString;

typedef struct AbValue {
    AbType type;
    union {
        int32_t i;
        float   f;
        double  d;
        struct {
            uint16_t len;
            char *data;
        } s;
    } v;
} AbValue;

typedef struct AbVar {
    char *name;         /* uppercase normalized including type suffix */
    AbType type;
    uint8_t is_common;
    uint8_t is_array;
    union {
        int32_t  i;
        float    f;
        double   d;
        AbString s;
    } scalar;
    /* Array storage */
    int num_dims;
    int32_t dims[ABASIC_MAX_DIMS]; /* allocated element count per dim */
    size_t total_elems;
    void *arr_data;     /* int32_t*, float*, double*, or AbString* */
    struct AbVar *next;
} AbVar;

typedef struct AbUserFn {
    char *name;         /* uppercase normalized e.g. "FNSQ" */
    AbType ret_type;
    int num_args;
    char *args[ABASIC_MAX_FN_ARGS];
    AbType arg_types[ABASIC_MAX_FN_ARGS];
    char *expr;         /* raw expression text */
    struct AbUserFn *next;
} AbUserFn;

typedef struct AbLine {
    uint32_t lineno;
    char *text;         /* line body without leading line number */
    uint8_t breakpoint;
    uint8_t trace_flag;
} AbLine;

typedef struct AbForFrame {
    AbVar *var;
    double limit;
    double step;
    int line_idx;
    size_t stmt_off;    /* offset after the FOR statement on that line */
} AbForFrame;

typedef struct AbWhileFrame {
    int line_idx;
    size_t stmt_off;    /* offset at the WHILE statement */
} AbWhileFrame;

typedef struct AbGosubFrame {
    int line_idx;
    size_t stmt_off;    /* offset to resume at after RETURN */
    int is_error_handler;
} AbGosubFrame;

typedef enum AbFileMode {
    AB_FMODE_CLOSED = 0,
    AB_FMODE_INPUT,
    AB_FMODE_OUTPUT,
    AB_FMODE_APPEND,
    AB_FMODE_RANDOM,
    AB_FMODE_WINDOW
} AbFileMode;

typedef struct AbFile {
    AbFileMode mode;
    FILE *fp;
    char *path;
    int32_t reclen;
    int32_t rec_num;    /* 1-based current/next random record */
    int32_t seq_pos;    /* bytes read/written for sequential LOC() */
    uint8_t *field_buf; /* random-access buffer */
    int win_id;         /* index into GfxContext windows if AB_FMODE_WINDOW */
} AbFile;

typedef struct AbState AbState;

struct GfxContext;

typedef struct AbRunOptions {
    int mode_ide;       /* 1 = start IDE */
    int mode_repl;      /* 1 = CLI REPL */
    int mode_check;     /* 1 = syntax check only */
    int display_mode;   /* 0 = AUTO, 1 = RTG, 2 = AGA */
    int req_width;
    int req_height;
    int req_depth;
    int autorun;        /* Workbench AUTORUN=YES */
    const char *program_path;
    const char *dump_ppm_path;
    int prog_argc;
    char **prog_argv;
} AbRunOptions;

/* Console/IDE output hook */
typedef void (*AbOutputFn)(void *ctx, const char *text, size_t len);
typedef int  (*AbInputLineFn)(void *ctx, const char *prompt, char *buf, size_t cap);
typedef int  (*AbGetKeyFn)(void *ctx, int wait_key);
typedef int  (*AbBreakCheckFn)(void *ctx);
typedef void (*AbStepHookFn)(void *ctx, AbState *st, int line_idx, uint32_t lineno);

struct AbState {
    /* Program lines (sorted ascending by lineno) */
    AbLine *lines;
    size_t line_count;
    size_t line_cap;
    char current_file[512];
    char current_dir[512];
    char orig_dir[512];
    int dirty;

    /* Variables & user functions */
    AbVar *vars;
    AbUserFn *fns;
    int option_base;    /* 0 or 1 */
    uint32_t rng_state;

    /* Execution state */
    int running;
    int paused;         /* 1 after STOP / Break / breakpoint */
    int step_mode;      /* 1 to pause after next line */
    int direct_mode;    /* 1 while executing immediate statement */
    int exit_requested; /* 1 after SYSTEM */
    int return_code;    /* AmigaDOS RC (0 ok, 10 error) */
    int cur_line_idx;
    size_t cur_stmt_off;
    int resume_line_idx;
    size_t resume_stmt_off;
    int next_line_idx;
    size_t next_stmt_off;
    int jump_taken;
    int stop_stmt;
    uint32_t stmt_counter;

    /* Control stacks */
    AbForFrame for_stack[ABASIC_MAX_FOR];
    int for_sp;
    AbWhileFrame while_stack[ABASIC_MAX_WHILE];
    int while_sp;
    AbGosubFrame gosub_stack[ABASIC_MAX_GOSUB];
    int gosub_sp;

    /* DATA pointer */
    int data_line_idx;
    size_t data_off;
    int data_started;

    /* Error handling & debugging */
    int last_err;
    uint32_t last_erl;
    int last_status;        /* AmigaDOS / translator STATUS */
    char last_err_msg[160];
    uint32_t on_error_line;
    int on_error_is_gosub;
    int in_error_handler;
    int err_trapped;        /* raised during current statement */
    int tron;               /* trace all lines */
    char *follow_vars[ABASIC_MAX_FOLLOW];
    int follow_count;

    /* Text formatting */
    int col;
    int width;
    int print_inverse;
    int graphic_mode;       /* 0 = character coords, 1 = pixel coords */
    int cmd_file;           /* 0 = default screen/console, 1..16 = #file/window */

    /* Open files (#1..#16 stored at index 0..15) */
    AbFile files[ABASIC_MAX_FILES];

    /* Graphics & display settings */
    struct GfxContext *gfx;
    int display_pref;       /* 0 = AUTO, 1 = RTG, 2 = AGA */
    int gfx_auto_opened;    /* 1 if CLI lazily opened gfx screen */
    int gfx_req_w;
    int gfx_req_h;
    int gfx_req_d;
    const char *dump_ppm_path;
    int has_graphics_output;
    int keep_gfx_open;      /* 1 in IDE mode */
    char gfx_error[256];

    /* Sound state */
    int16_t wave_samples[4][256];
    int wave_len[4];
    int wave_pending_len;
    int16_t wave_pending[256];
    int32_t period_env[16];
    int period_env_pairs;
    int32_t volume_env[16];
    int volume_env_pairs;
    int sound_ch_active;    /* bitmask 0..15 */

    /* CLI args passed to program */
    int prog_argc;
    char **prog_argv;

    /* Hooks for IDE / CLI / tests */
    void *io_ctx;
    AbOutputFn out_fn;
    AbInputLineFn in_fn;
    AbGetKeyFn getkey_fn;
    AbBreakCheckFn break_fn;
    AbStepHookFn step_fn;

    /* Error capture for host tests */
    int suppress_stderr;
    int trap_depth;
    int active_err_code;

    /* Simple recursion guard for expressions/FN */
    int eval_depth;
};

/* Core lifecycle (src/exec.c) */
AbState *ab_create(void);
void ab_destroy(AbState *st);
void ab_reset_runtime(AbState *st, int clear_vars);
int  ab_exec_immediate(AbState *st, const char *line);
int  ab_run_program(AbState *st, uint32_t start_line, int clear_vars);
int  ab_cont_program(AbState *st);
int  ab_step_program(AbState *st);
int  ab_exec_statement_str(AbState *st, const char *text, size_t start_off,
                           size_t *out_next_off, int *out_line_done);
int  ab_check_syntax_program(AbState *st);
int  ab_ensure_gfx(AbState *st, int is_explicit_mode);

/* Error handling (src/error.c) */
const char *ab_error_message(int code);
void ab_raise_error(AbState *st, int code);
void ab_clear_error(AbState *st);
void ab_print_text(AbState *st, const char *s);
void ab_print_len(AbState *st, const char *s, size_t len);
void ab_print_error(AbState *st, int code, uint32_t lineno);

/* Lexer helpers (src/lexer.c) */
const char *ab_skip_ws(const char *p);
int  ab_is_kw(const char *p, const char *kw, const char **after);
int  ab_peek_kw(const char *p, const char *kw);
int  ab_parse_ident(const char *p, char *out, size_t cap, AbType *out_type,
                    const char **after);
int  ab_parse_number(const char *p, AbValue *out, const char **after);
int  ab_parse_string_lit(const char *p, char **out_buf, uint16_t *out_len,
                         const char **after);
int  ab_str_icmp(const char *a, const char *b);
int  ab_str_nicmp(const char *a, const char *b, size_t n);
char *ab_strdup(const char *s);
char *ab_strndup(const char *s, size_t n);
int  ab_parse_line_number(const char *p, uint32_t *out_line, const char **after);
const char *ab_find_stmt_end(const char *p);

/* Program storage & management (src/program.c) */
int  ab_prog_find_line(const AbState *st, uint32_t lineno);
int  ab_prog_set_line(AbState *st, uint32_t lineno, const char *text);
int  ab_prog_delete_line(AbState *st, uint32_t lineno);
int  ab_prog_delete_range(AbState *st, uint32_t start, uint32_t end);
void ab_prog_clear(AbState *st);
int  ab_prog_load(AbState *st, const char *filename, int merge, int auto_ext);
int  ab_prog_save(AbState *st, const char *filename, int allow_overwrite,
                  int auto_ext);
int  ab_prog_list(AbState *st, uint32_t start, uint32_t end, int file_num);
int  ab_prog_renumber(AbState *st, uint32_t new_start, uint32_t old_start,
                      uint32_t step);
void ab_prog_resolve_path(const AbState *st, const char *input, char *out,
                          size_t cap, int auto_bas_ext);
int  ab_has_extension(const char *path);

/* Variables & DEF FN (src/vars.c) */
void ab_vars_clear(AbState *st, int keep_common);
void ab_fns_clear(AbState *st);
AbVar *ab_var_find(AbState *st, const char *name);
AbVar *ab_var_get_or_create(AbState *st, const char *name, AbType type);
int  ab_var_dim(AbState *st, const char *name, AbType type,
                int num_dims, const int32_t *ubounds);
int  ab_var_erase(AbState *st, const char *name);
void *ab_var_elem_ptr(AbState *st, AbVar *var, int num_dims,
                      const int32_t *indices, int auto_dim);
void ab_str_init(AbString *s);
void ab_str_free(AbString *s);
int  ab_str_assign(AbState *st, AbString *s, const char *data, uint16_t len);
int  ab_str_assign_field_mode(AbState *st, AbString *s, const char *data,
                              uint16_t len, int right_justify);
void ab_val_free(AbValue *v);
AbValue ab_val_int(int32_t x);
AbValue ab_val_sng(float x);
AbValue ab_val_dbl(double x);
AbValue ab_val_str_copy(const char *data, uint16_t len);
double  ab_val_to_double(AbState *st, const AbValue *v);
int32_t ab_val_to_int(AbState *st, const AbValue *v);
float   ab_val_to_sng(AbState *st, const AbValue *v);
int  ab_assign_value(AbState *st, AbVar *var, void *elem_ptr,
                     const AbValue *val);
AbValue ab_read_elem(AbVar *var, void *elem_ptr);
AbUserFn *ab_fn_find(AbState *st, const char *name);
int  ab_fn_define(AbState *st, const char *name, AbType ret_type,
                  int num_args, char **args, AbType *arg_types,
                  const char *expr);
void ab_vars_follow_print(AbState *st, const char *var_list);

/* Expression evaluator (src/eval.c) */
int ab_eval_expr(AbState *st, const char **pp, AbValue *out);
int ab_eval_num(AbState *st, const char **pp, double *out);
int ab_eval_int(AbState *st, const char **pp, int32_t *out);
int ab_eval_str(AbState *st, const char **pp, char **out_buf, uint16_t *out_len);
void ab_format_number(double val, AbType type, char *buf, size_t cap);
void ab_format_using(const char *fmt, const AbValue *v, char *out, size_t cap,
                     size_t *out_consumed);
int  ab_be_encode_i32(int32_t v, uint8_t out[4]);
int32_t ab_be_decode_i32(const uint8_t in[4]);
int  ab_be_encode_f32(float v, uint8_t out[4]);
float ab_be_decode_f32(const uint8_t in[4]);
int  ab_be_encode_f64(double v, uint8_t out[8]);
double ab_be_decode_f64(const uint8_t in[8]);
int  ab_translate_english(AbState *st, const char *text, char *out, size_t cap);

/* File I/O & binary files (src/fileio.c) */
void ab_files_close_all(AbState *st);
int  ab_file_close(AbState *st, int fnum);
int  ab_file_open(AbState *st, int fnum, const char *mode, const char *path,
                  int32_t reclen);
AbFile *ab_file_get(AbState *st, int fnum);
int  ab_file_write_str(AbState *st, int fnum, const char *s, size_t len);
int  ab_file_read_line(AbState *st, int fnum, char *buf, size_t cap);
int  ab_file_read_token(AbState *st, int fnum, char *buf, size_t cap);
int  ab_file_rget(AbState *st, int fnum, int32_t rec_num);
int  ab_file_rput(AbState *st, int fnum, int32_t rec_num);
int  ab_file_eof(AbState *st, int fnum);
int32_t ab_file_loc(AbState *st, int fnum);
int32_t ab_file_lof(AbState *st, int fnum);
int  ab_file_bload(AbState *st, const char *path, uintptr_t addr);
int  ab_file_bsave(AbState *st, const char *path, uintptr_t addr,
                   uint32_t length);
int  ab_file_scratch(AbState *st, const char *path);
int  ab_file_rename(AbState *st, const char *old_name, const char *new_name);
int  ab_file_dir(AbState *st, const char *spec);
int  ab_file_chdir(AbState *st, const char *dir);

/* Platform system hooks (src/amiga_sys.c / src/host_gfx.c) */
void ab_sys_init(void);
void ab_sys_shutdown(void);
int  ab_sys_check_ctrl_c(void);
void ab_sys_sleep_ms(uint32_t ms);
int  ab_sys_shell(const char *cmd);
int  ab_sys_getcwd(char *buf, size_t cap);
int  ab_sys_chdir(const char *path);
int  ab_sys_list_dir(const char *path,
                     void (*cb)(void *ctx, const char *name, int is_dir, uint32_t size),
                     void *ctx);
int  ab_sys_file_exists(const char *path);
uint32_t ab_sys_free_mem(void);
uintptr_t ab_sys_execbase(void);
uintptr_t ab_sys_register_ptr(void *ptr);
uint8_t  ab_sys_peek8(uintptr_t addr);
uint16_t ab_sys_peek16(uintptr_t addr);
uint32_t ab_sys_peek32(uintptr_t addr);
void ab_sys_poke8(uintptr_t addr, uint8_t val);
void ab_sys_poke16(uintptr_t addr, uint16_t val);
void ab_sys_poke32(uintptr_t addr, uint32_t val);
int  ab_sys_libcall(uintptr_t base, int32_t offset, int32_t regs[16]);
void ab_sys_sound_play(int ch_mask, int override, int32_t cycles,
                       int32_t vol, int32_t period,
                       const int16_t *wave, int wave_len, int *out_ch);
void ab_sys_sound_audio(int ch_mask, int action);
int  ab_sys_sound_inplay(void);
int  ab_sys_translate(const char *english, char *out, size_t cap, int *status);
int  ab_sys_narrate(const char *phonemes, const int32_t *params, int nparams,
                    int *status);
int  ab_sys_parse_workbench(void *wbstartup, AbRunOptions *opts);
void ab_sys_enable_raw_cli(int enable);

#ifdef __cplusplus
}
#endif

#endif /* ABASIC_H */
