#ifndef AMIGABASIC_H
#define AMIGABASIC_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AB_VERSION "1.0"
#define AB_DATE    "29.12.2026"

#define AB_MAX_FILES     16
#define AB_MAX_DIMS      8
#define AB_MAX_PARAMS    16
#define AB_MAX_FOR       64
#define AB_MAX_WHILE     64
#define AB_MAX_DO        64
#define AB_MAX_SELECT    32
#define AB_MAX_GOSUB     128
#define AB_MAX_CALLS     64
#define AB_MAX_LINE_LEN  1024
#define AB_MAX_STR_LEN   32767
#define AB_MAX_LIBS      16

/* Microsoft AmigaBASIC Appendix B error codes */
enum AbErrorCode {
    AB_ERR_NONE            = 0,
    AB_ERR_NEXT_NO_FOR     = 1,
    AB_ERR_SYNTAX          = 2,
    AB_ERR_RETURN_NO_GOSUB = 3,
    AB_ERR_OUT_OF_DATA     = 4,
    AB_ERR_ILLEGAL_FUNC    = 5,
    AB_ERR_OVERFLOW        = 6,
    AB_ERR_OUT_OF_MEMORY   = 7,
    AB_ERR_UNDEF_LABEL     = 8,
    AB_ERR_SUBSCRIPT       = 9,
    AB_ERR_DUP_DEF         = 10,
    AB_ERR_DIV_ZERO        = 11,
    AB_ERR_ILLEGAL_DIRECT  = 12,
    AB_ERR_TYPE_MISMATCH   = 13,
    AB_ERR_OUT_OF_STRING   = 14,
    AB_ERR_STR_TOO_LONG    = 15,
    AB_ERR_CANT_CONT       = 17,
    AB_ERR_UNDEF_FN        = 18,
    AB_ERR_NO_RESUME       = 19,
    AB_ERR_RESUME_NO_ERR   = 20,
    AB_ERR_FOR_NO_NEXT     = 26,
    AB_ERR_WHILE_NO_WEND   = 29,
    AB_ERR_WEND_NO_WHILE   = 30,
    AB_ERR_UNDEF_SUB       = 35,
    AB_ERR_SUB_IN_USE      = 36,
    AB_ERR_ARG_COUNT       = 37,
    AB_ERR_FIELD_OVERFLOW  = 50,
    AB_ERR_INTERNAL        = 51,
    AB_ERR_BAD_FILE_NUM    = 52,
    AB_ERR_FILE_NOT_FOUND  = 53,
    AB_ERR_BAD_FILE_MODE   = 54,
    AB_ERR_FILE_OPEN       = 55,
    AB_ERR_DISK_IO         = 57,
    AB_ERR_FILE_EXISTS     = 58,
    AB_ERR_INPUT_PAST_END  = 62,
    AB_ERR_BAD_RECORD_NUM  = 63,
    AB_ERR_BAD_FILE_NAME   = 64,
    AB_ERR_BREAK           = 99
};

/* Five Microsoft AmigaBASIC data types */
typedef enum AbType {
    AB_TYPE_NONE = 0,
    AB_TYPE_INT  = 1,   /* % 16-bit signed integer (-32768..32767) */
    AB_TYPE_LNG  = 2,   /* & 32-bit signed long integer */
    AB_TYPE_SNG  = 3,   /* ! 32-bit IEEE float (default) */
    AB_TYPE_DBL  = 4,   /* # 64-bit IEEE double */
    AB_TYPE_STR  = 5    /* $ dynamic string */
} AbType;

typedef struct AbString {
    char    *data;
    uint16_t len;
    uint16_t cap;
    uint8_t  is_field;
    uint8_t  field_file;
    uint16_t field_off;
    uint16_t field_len;
} AbString;

typedef struct AbValue {
    AbType type;
    union {
        int16_t i;
        int32_t l;
        float   f;
        double  d;
        struct {
            char    *data;
            uint16_t len;
        } s;
    } v;
} AbValue;

typedef struct AbVar {
    char *name;         /* uppercase normalized */
    AbType type;
    uint8_t is_const;
    uint8_t is_common;
    uint8_t is_shared;
    uint8_t is_array;
    uint8_t is_ref;     /* parameter passed by reference */
    struct AbVar *ref_target;
    void *ref_elem_ptr;
    union {
        int16_t  i;
        int32_t  l;
        float    f;
        double   d;
        AbString s;
    } scalar;
    int num_dims;
    int32_t lbounds[AB_MAX_DIMS];
    int32_t ubounds[AB_MAX_DIMS];
    int32_t counts[AB_MAX_DIMS];
    size_t total_elems;
    void *arr_data;
    struct AbVar *next;
} AbVar;

typedef struct AbUserFn {
    char *name;
    AbType ret_type;
    int num_args;
    char *args[AB_MAX_PARAMS];
    AbType arg_types[AB_MAX_PARAMS];
    char *expr;
    struct AbUserFn *next;
} AbUserFn;

typedef struct AbSubDef {
    char *name;
    int is_func;        /* 0 = SUB, 1 = FUNCTION */
    AbType ret_type;
    int is_static;
    int num_params;
    char *params[AB_MAX_PARAMS];
    AbType param_types[AB_MAX_PARAMS];
    int start_line;     /* body starts at start_line + 1 */
    int end_line;       /* END SUB / END FUNCTION index */
    struct AbSubDef *next;
} AbSubDef;

typedef struct AbCallFrame {
    AbSubDef *sub;
    AbVar *locals;      /* local scope list */
    AbVar *saved_vars;  /* unused if locals are kept separate */
    int ret_line;
    size_t ret_off;
    int active_gosub_sp;
    int active_for_sp;
    int active_while_sp;
    int active_do_sp;
    int active_sel_sp;
    AbValue func_ret;   /* accumulated FUNCTION return value */
    int is_expr_call;   /* 1 when invoked inside expression evaluator */
    /* Reference param write-back targets */
    int num_refs;
    AbVar *ref_local[AB_MAX_PARAMS];
    AbVar *ref_caller_var[AB_MAX_PARAMS];
    void  *ref_caller_ptr[AB_MAX_PARAMS];
} AbCallFrame;

typedef struct AbSrcLine {
    char    *text;      /* full line text (trimmed of CR/LF) */
    uint32_t lineno;    /* optional line number, 0 if unnumbered */
    char    *label;     /* optional alphanumeric label (without ':'), uppercase */
    size_t   body_off;  /* offset in text after label/lineno */
    uint8_t  breakpoint;
    uint8_t  trace_flag;
} AbSrcLine;

typedef struct AbForFrame {
    AbVar *var;
    double limit;
    double step;
    int line_idx;
    size_t stmt_off;
} AbForFrame;

typedef struct AbWhileFrame {
    int line_idx;
    size_t stmt_off;
} AbWhileFrame;

typedef struct AbDoFrame {
    int line_idx;
    size_t stmt_off;    /* position of DO statement */
    int cond_at_top;    /* 1 if DO WHILE/UNTIL */
} AbDoFrame;

typedef struct AbSelectFrame {
    AbValue expr_val;
    int matched;
    int end_line;
} AbSelectFrame;

typedef struct AbGosubFrame {
    int line_idx;
    size_t stmt_off;
} AbGosubFrame;

typedef enum AbFileMode {
    AB_FMODE_CLOSED = 0,
    AB_FMODE_INPUT,
    AB_FMODE_OUTPUT,
    AB_FMODE_APPEND,
    AB_FMODE_RANDOM
} AbFileMode;

typedef struct AbFile {
    AbFileMode mode;
    FILE *fp;
    char *path;
    int32_t reclen;
    int32_t rec_num;
    int32_t seq_pos;
    uint8_t *field_buf;
} AbFile;

typedef struct AbTrap {
    char target[64];
    int enabled;        /* 0=OFF, 1=ON, 2=STOP */
    int pending;
    double interval;    /* for TIMER(n) */
    double next_fire;
} AbTrap;

typedef struct AbLibEntry {
    char name[128];
    uintptr_t handle;
    int ref_count;
} AbLibEntry;

typedef struct AbRunOptions {
    int mode_ide;
    int mode_repl;
    int mode_check;
    int display_mode;   /* 0=AUTO, 1=RTG, 2=AGA */
    int req_width;
    int req_height;
    int req_depth;
    int autorun;
    const char *program_path;
    const char *dump_ppm_path;
    char command_str[512];
} AbRunOptions;

typedef struct AbState AbState;
struct GfxContext;

typedef void (*AbOutputFn)(void *ctx, const char *text, size_t len);
typedef int  (*AbInputLineFn)(void *ctx, const char *prompt, char *buf, size_t cap);
typedef int  (*AbGetKeyFn)(void *ctx, int wait_key);
typedef int  (*AbBreakCheckFn)(void *ctx);

struct AbState {
    /* Source lines (ordered, line-number-free or numbered) */
    AbSrcLine *lines;
    size_t line_count;
    size_t line_cap;
    char current_file[512];
    char current_dir[512];
    char command_str[512];
    int dirty;

    /* Global vars, constants, user FN, SUB/FUNCTION definitions */
    AbVar *globals;
    AbUserFn *fns;
    AbSubDef *subs;
    AbType def_types[26];
    int option_base;
    uint32_t rng_state;

    /* Call frames (SUB/FUNCTION) */
    AbCallFrame call_stack[AB_MAX_CALLS];
    int call_sp;

    /* Control stacks */
    AbForFrame for_stack[AB_MAX_FOR];
    int for_sp;
    AbWhileFrame while_stack[AB_MAX_WHILE];
    int while_sp;
    AbDoFrame do_stack[AB_MAX_DO];
    int do_sp;
    AbSelectFrame select_stack[AB_MAX_SELECT];
    int select_sp;
    AbGosubFrame gosub_stack[AB_MAX_GOSUB];
    int gosub_sp;

    /* DATA pointer */
    int data_line_idx;
    size_t data_off;
    int data_started;

    /* Execution state */
    int running;
    int paused;
    int step_mode;
    int direct_mode;
    int exit_requested;
    int return_code;
    int cur_line_idx;
    size_t cur_stmt_off;
    int next_line_idx;
    size_t next_stmt_off;
    int resume_line_idx;
    size_t resume_stmt_off;
    int jump_taken;
    int stop_stmt;
    uint32_t stmt_counter;
    int eval_depth;

    /* Error handling & debugging */
    int last_err;
    uint32_t last_erl;
    char last_err_msg[160];
    char on_error_target[64];
    int in_error_handler;
    int err_trapped;
    int tron;
    int suppress_stderr;

    /* Event traps */
    AbTrap trap_menu;
    AbTrap trap_mouse;
    AbTrap trap_timer;
    AbTrap trap_break;
    int last_menu_id;
    int last_menu_item;

    /* Console formatting */
    int col;
    int row;
    int width;

    /* Open files */
    AbFile files[AB_MAX_FILES];

    /* Graphics */
    struct GfxContext *gfx;
    int display_pref;
    int gfx_req_w;
    int gfx_req_h;
    int gfx_req_d;
    int has_graphics_output;
    int keep_gfx_open;
    char gfx_error[256];

    /* Audio/Speech state */
    int16_t wave_buf[4][256];
    int wave_len[4];
    int16_t last_tone_freq;
    int last_tone_dur;
    int sound_wait;
    struct { double freq; double dur; int vol; int voice; } sound_q[16];
    int sound_q_len;

    /* Libraries */
    AbLibEntry libs[AB_MAX_LIBS];
    int lib_count;

    /* I/O hooks */
    void *io_ctx;
    AbOutputFn out_fn;
    AbInputLineFn in_fn;
    AbGetKeyFn getkey_fn;
    AbBreakCheckFn break_fn;
};

/* Core lifecycle (src/exec.c) */
AbState *ab_create(void);
void ab_destroy(AbState *st);
void ab_reset_runtime(AbState *st, int clear_vars);
int  ab_exec_immediate(AbState *st, const char *line);
int  ab_run_program(AbState *st, const char *start_target, int clear_vars);
int  ab_cont_program(AbState *st);
int  ab_step_program(AbState *st);
int  ab_check_program(AbState *st);
int  ab_ensure_gfx(AbState *st, int explicit_screen);
int  ab_invoke_function(AbState *st, AbSubDef *fn, const char **pp, AbValue *out);

/* Errors (src/error.c) */
const char *ab_error_message(int code);
void ab_raise_error(AbState *st, int code);
void ab_clear_error(AbState *st);
void ab_print_len(AbState *st, const char *s, size_t len);
void ab_print_text(AbState *st, const char *s);
void ab_print_error(AbState *st, int code, int line_idx);

/* Lexer (src/lexer.c) */
char *ab_strdup(const char *s);
char *ab_strndup(const char *s, size_t n);
int  ab_str_icmp(const char *a, const char *b);
int  ab_str_nicmp(const char *a, const char *b, size_t n);
const char *ab_skip_ws(const char *p);
int  ab_is_kw(const char *p, const char *kw, const char **after);
int  ab_peek_kw(const char *p, const char *kw);
int  ab_parse_ident(const char *p, char *out, size_t cap, AbType *out_type, const char **after);
int  ab_parse_number(const char *p, AbValue *out, const char **after);
int  ab_parse_string_lit(const char *p, char **out_buf, uint16_t *out_len, const char **after);
const char *ab_find_stmt_end(const char *p);
int  ab_parse_target(const char *p, char *out, size_t cap, const char **after);

/* Program storage (src/program.c) */
void ab_prog_clear(AbState *st);
int  ab_prog_append_line(AbState *st, const char *text);
int  ab_prog_insert_line(AbState *st, size_t idx, const char *text);
int  ab_prog_set_line_at(AbState *st, size_t idx, const char *text);
int  ab_prog_delete_line_at(AbState *st, size_t idx);
int  ab_prog_set_numbered_line(AbState *st, uint32_t lineno, const char *text);
int  ab_prog_load(AbState *st, const char *path, int merge);
int  ab_prog_save(AbState *st, const char *path);
int  ab_prog_list(AbState *st, const char *start_lbl, const char *end_lbl);
void ab_prog_scan_structure(AbState *st);
int  ab_prog_find_target(const AbState *st, const char *target);
AbSubDef *ab_sub_find(const AbState *st, const char *name);
void ab_subs_clear(AbState *st);
int  ab_has_extension(const char *path);
void ab_resolve_path(const AbState *st, const char *in, char *out, size_t cap, int auto_bas);

/* Variables & scope (src/vars.c) */
AbType ab_default_type_for(const AbState *st, const char *name);
void ab_vars_clear_all(AbState *st, int keep_common);
void ab_vars_free_list(AbVar *list);
void ab_fns_clear(AbState *st);
AbVar *ab_var_find_scoped(AbState *st, const char *name, int is_array);
AbVar *ab_var_get_or_create(AbState *st, const char *name, AbType type);
AbVar *ab_var_create_local(AbState *st, const char *name, AbType type);
int  ab_var_dim(AbState *st, const char *name, AbType type, int ndims,
                const int32_t *lb, const int32_t *ub, int is_shared);
int  ab_var_erase(AbState *st, const char *name);
void *ab_var_elem_ptr(AbState *st, AbVar *var, int ndims, const int32_t *idxs);
void ab_str_init(AbString *s);
void ab_str_free(AbString *s);
int  ab_str_assign(AbState *st, AbString *s, const char *data, uint16_t len);
int  ab_str_assign_field(AbState *st, AbString *s, const char *data, uint16_t len, int rj);
void ab_val_free(AbValue *v);
AbValue ab_val_int(int16_t x);
AbValue ab_val_lng(int32_t x);
AbValue ab_val_sng(float x);
AbValue ab_val_dbl(double x);
AbValue ab_val_str(const char *data, uint16_t len);
double  ab_val_to_double(AbState *st, const AbValue *v);
int32_t ab_val_to_lng(AbState *st, const AbValue *v);
int16_t ab_val_to_int(AbState *st, const AbValue *v);
float   ab_val_to_sng(AbState *st, const AbValue *v);
int  ab_assign_value(AbState *st, AbVar *var, void *eptr, const AbValue *val);
AbValue ab_read_elem(AbVar *var, void *eptr);
AbUserFn *ab_fn_find(AbState *st, const char *name);
int  ab_fn_define(AbState *st, const char *name, AbType ret_type, int na,
                  char **args, AbType *atypes, const char *expr);

/* Expressions (src/eval.c) */
int  ab_eval_expr(AbState *st, const char **pp, AbValue *out);
int  ab_eval_num(AbState *st, const char **pp, double *out);
int  ab_eval_lng(AbState *st, const char **pp, int32_t *out);
int  ab_eval_str(AbState *st, const char **pp, char **out, uint16_t *out_len);
void ab_format_number(double val, AbType type, char *buf, size_t cap);
void ab_format_using(const char *fmt, const AbValue *v, char *out, size_t cap, size_t *consumed);
void ab_be_put16(int16_t v, uint8_t b[2]);
int16_t ab_be_get16(const uint8_t b[2]);
void ab_be_put32(int32_t v, uint8_t b[4]);
int32_t ab_be_get32(const uint8_t b[4]);
void ab_be_putf32(float v, uint8_t b[4]);
float ab_be_getf32(const uint8_t b[4]);
void ab_be_putf64(double v, uint8_t b[8]);
double ab_be_getf64(const uint8_t b[8]);
int  ab_translate_english(AbState *st, const char *text, char *out, size_t cap);

/* Files (src/fileio.c) */
void ab_files_close_all(AbState *st);
int  ab_file_close(AbState *st, int fnum);
int  ab_file_open(AbState *st, int fnum, const char *mode, const char *path, int32_t reclen);
AbFile *ab_file_get(AbState *st, int fnum);
int  ab_file_write(AbState *st, int fnum, const char *s, size_t len);
int  ab_file_read_line(AbState *st, int fnum, char *buf, size_t cap);
int  ab_file_read_token(AbState *st, int fnum, char *buf, size_t cap);
int  ab_file_read_chars(AbState *st, int fnum, int count, char *buf);
int  ab_file_get_rec(AbState *st, int fnum, int32_t rec);
int  ab_file_put_rec(AbState *st, int fnum, int32_t rec);
int  ab_file_eof(AbState *st, int fnum);
int32_t ab_file_loc(AbState *st, int fnum);
int32_t ab_file_lof(AbState *st, int fnum);
int  ab_file_kill(AbState *st, const char *path);
int  ab_file_name(AbState *st, const char *oldn, const char *newn);
int  ab_file_files(AbState *st, const char *spec);
int  ab_file_chdir(AbState *st, const char *dir);

/* Platform system (src/amiga_sys.c / src/host_gfx.c) */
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
double ab_sys_timer(void);
void ab_sys_date_str(char *buf, size_t cap);
void ab_sys_time_str(char *buf, size_t cap);
uintptr_t ab_sys_register_ptr(void *p);
uint8_t  ab_sys_peek8(uintptr_t addr);
uint16_t ab_sys_peek16(uintptr_t addr);
uint32_t ab_sys_peek32(uintptr_t addr);
void ab_sys_poke8(uintptr_t addr, uint8_t val);
void ab_sys_poke16(uintptr_t addr, uint16_t val);
void ab_sys_poke32(uintptr_t addr, uint32_t val);
uintptr_t ab_sys_open_library(const char *name);
void ab_sys_close_library(uintptr_t handle);
void ab_sys_beep(void);
void ab_sys_sound(double freq, double dur_ticks, int vol, int voice,
                  const int16_t *wave, int wave_len);
void ab_sys_sound_pcm(const int16_t *pcm, size_t num_samples, int vol, int pan);
int  ab_sys_say(const char *phonemes, const int16_t *mode_arr, int mode_len);
int  ab_sys_translate(const char *english, char *out, size_t cap);
int  ab_sys_parse_workbench(void *wbstartup, AbRunOptions *opts);
void ab_sys_enable_raw_cli(int enable);

#ifdef __cplusplus
}
#endif

#endif /* AMIGABASIC_H */
