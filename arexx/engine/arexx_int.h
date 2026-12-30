#ifndef AMIGAOS68K_AREXX_INT_H
#define AMIGAOS68K_AREXX_INT_H

#include "k68_kernel.h"
#include "rexx/storage.h"

#define RX_MAX_CLAUSES  512
#define RX_MAX_LABELS   64
#define RX_MAX_FRAMES   16
#define RX_MAX_VARS     128
#define RX_MAX_DO_STK   16
#define RX_MAX_SEL_STK  12
#define RX_MAX_ARGS     15
#define RX_MAX_QUEUE    32
#define RX_MAX_FILES    16
#define RX_MAX_CLIPS    32
#define RX_MAX_LIBS     16
#define RX_VAL_SZ       256

/* ARexx 1.15 condition trap indices */
#define RX_COND_ERROR   0
#define RX_COND_FAILURE 1
#define RX_COND_HALT    2
#define RX_COND_IOERR   3
#define RX_COND_NOVALUE 4
#define RX_COND_SYNTAX  5
#define RX_COND_BREAK_C 6
#define RX_COND_BREAK_D 7
#define RX_COND_BREAK_E 8
#define RX_COND_BREAK_F 9
#define RX_COND_COUNT   10

typedef struct {
    char            name[32];
    int             priority;
    int             offset;   /* LVO offset, default -30 */
    int             version;  /* minimum library version, default 0 */
    struct Library *handle;   /* lazily opened on first call, closed on REMLIB/reset */
} rx_lib_entry_t;

typedef struct {
    char name[48];
    char val[RX_VAL_SZ];
    int  is_stem_def;
} rx_var_t;

typedef struct {
    rx_var_t vars[RX_MAX_VARS];
    int      nvars;
    int      ret_pc;
    int      is_func;
    int      is_proc;
    int      saved_do_sp;
    int      saved_sel_sp;
    int      saved_sig_pc;
    char     expose_list[192];
    int      parent_frame;
    char     arg_strs[RX_MAX_ARGS][128];
    uint8_t  arg_present[RX_MAX_ARGS];
    int      nargs;
} rx_frame_t;

typedef struct {
    int    start_pc;
    int    end_pc;
    int    kind;     /* 0=simple, 1=forever, 2=count, 3=controlled, 4=while/until */
    char   ctrl_var[32];
    double end_val;
    int    has_end;
    double by_val;
    int    has_for;
    long   for_left;
    long   count_left;
    char   cond_kind; /* 0=none, 'W'=while, 'U'=until */
    char   cond_expr[128];
} rx_do_t;

typedef struct {
    int start_pc;
    int matched;
    int depth;
} rx_sel_t;

typedef struct {
    char text[256];
    int  lineno;
} rx_clause_t;

typedef struct {
    char name[32];
    int  pc;
} rx_label_t;

typedef struct rx_ctx {
    rx_clause_t  clauses[RX_MAX_CLAUSES];
    int          nclauses;
    rx_label_t   labels[RX_MAX_LABELS];
    int          nlabels;
    char        *src_lines[256];
    int          nsrc_lines;
    char        *src_copy;

    rx_frame_t  *frames[RX_MAX_FRAMES];
    int          fp;
    rx_do_t      do_stk[RX_MAX_DO_STK];
    int          do_sp;
    rx_sel_t     sel_stk[RX_MAX_SEL_STK];
    int          sel_sp;

    int          pc;
    int          stopped;
    int          stop_rc;
    int          has_ret_val;
    char         ret_val[RX_VAL_SZ];

    int          digits;
    int          fuzz;
    int          form_eng;      /* 0=SCIENTIFIC, 1=ENGINEERING */
    int          opt_results;
    int          opt_failat;
    char         opt_prompt[32];
    uint8_t      opt_cache;
    uint8_t      pragma_win;    /* 0='W' Workbench, 1='N' NULL */
    char         trace_mode;    /* 'N','A','C','E','F','I','L','O','R','S' */
    uint8_t      trace_inhibit; /* '!' prefix inhibits host commands */
    uint8_t      trace_inter;   /* '?' interactive prefix */
    char         address[24];
    char         prev_address[24];

    int          cond_pc[RX_COND_COUNT];
    uint8_t      cond_is_call[RX_COND_COUNT];
    int          pending_cond;
    int          pending_err;
    char         pending_desc[64];
    char         last_cond_name[16];
    char         last_cond_desc[64];
    char         last_cond_inst[8];
    char         last_cond_stat[8];
    int          no_novalue_trap;

    char         file_path[128];
    int          step_budget;
    uint32_t     elapsed_t0_ms;
} rx_ctx_t;

/* Shared ClipList / LibList / Queue / Files / Trace state (in rexxsyslib.c) */
extern int            g_rx_global_trace;
extern int            g_rx_halt;
extern int            g_rx_trace_con;
extern rx_lib_entry_t g_rx_libs[RX_MAX_LIBS];
extern int            g_rx_lib_count;

void rx_str_upper(char *s);
void rx_trim(char *s);
int  rx_is_symch_pub(char c);
int  rx_is_alpha_pub(char c);
int  rx_is_num(const char *s, double *out);
void rx_fmt_num(double v, int digits, char *out, size_t osz);
void rx_fmt_num_ex(double v, int digits, int form_eng, char *out, size_t osz);
int  rx_truth(const char *s);
void rx_raise_cond(rx_ctx_t *ctx, int cond, int err_code, const char *desc);
const char *rx_cond_name(int cond);
const char *rx_errortext_lookup(int code);

/* Variables & Stems (arexx.c) */
int         rx_var_exists(rx_ctx_t *ctx, const char *raw_name);
const char *rx_get_var(rx_ctx_t *ctx, const char *raw_name, char *tmp, size_t tsz);
void        rx_set_var(rx_ctx_t *ctx, const char *raw_name, const char *val);
void        rx_drop_var(rx_ctx_t *ctx, const char *raw_name);
void        rx_eval_expr(rx_ctx_t *ctx, const char *expr, char *out, size_t osz);
int         rx_exec_string_in_ctx(rx_ctx_t *ctx, const char *code, char *out, size_t osz);
int         rx_call_user_func(rx_ctx_t *ctx, const char *name, int argc, char **argv, const uint8_t *present, char *out, size_t osz);
int         rx_call_external_rexx(rx_ctx_t *ctx, const char *name, int argc, char **argv, char *out, size_t osz);
int         rx_eval_math_standalone(const char *expr, char *out, size_t osz);
int         arexx_drop_active_var(const char *name);

/* BIFs & external ARexx libraries (arexx_bifs.c) */
int  rx_call_bif(rx_ctx_t *ctx, const char *fn, int argc, char **argv, const uint8_t *present, char *out, size_t osz);
void rx_queue_push(const char *s);
void rx_queue_append(const char *s);
int  rx_queue_pull(char *out, size_t osz);
int  rx_queue_count(void);
void rx_files_reset(void);

/* ClipList / LibList / Host-Port IPC (rexxsyslib.c + arexx_ports.c) */
int         rx_clip_get(const char *name, char *out, size_t osz);
int         rx_clip_set(const char *name, const char *val);
int         rx_clip_del(const char *name);
void        rx_clip_list(char *out, size_t osz);
int         rx_lib_add(const char *name);
int         rx_lib_add_ex(const char *name, int prio, int offset, int ver);
int         rx_lib_rem(const char *name);
int         rx_lib_exists(const char *name);
int         rx_lib_call_external(const char *fn, int argc, char **argv, char *out, size_t osz);
void        rx_lib_list(char *out, size_t osz);
void        rx_lib_list_sep(char *out, size_t osz, char sep);
int         arexx_send_to_port_ex(const char *port_name, const char *cmd, int want_res, char *res_out, size_t rsz);
void        arexx_register_system_ports(void);
void        rxs_split_cmd_pub(const char *line, char *verb, size_t vsz, const char **rest);

struct MsgPort *exec_find_port(const char *name);
struct MsgPort *exec_create_msgport(void);
struct MsgPort *exec_create_sys_port(const char *name, BYTE pri);
void            exec_delete_msgport(struct MsgPort *mp);

#endif /* AMIGAOS68K_AREXX_INT_H */
