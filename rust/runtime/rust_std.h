#ifndef AMIX64_RUST_STD_H
#define AMIX64_RUST_STD_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Primitive Rust type aliases */
typedef int8_t   rs_i8;
typedef int16_t  rs_i16;
typedef int32_t  rs_i32;
typedef int64_t  rs_i64;
typedef uint8_t  rs_u8;
typedef uint16_t rs_u16;
typedef uint32_t rs_u32;
typedef uint64_t rs_u64;
typedef ptrdiff_t rs_isize;
typedef size_t   rs_usize;
typedef float    rs_f32;
typedef double   rs_f64;
typedef bool     rs_bool;
typedef uint32_t rs_char;

/* Panic & assertions */
void rs_panic(const char *file, int line, const char *msg);
void rs_assert_impl(int cond, const char *file, int line, const char *expr);
void rs_assert_eq_i64(int64_t a, int64_t b, const char *file, int line);
void rs_assert_ne_i64(int64_t a, int64_t b, const char *file, int line);
void rs_assert_eq_f64(double a, double b, const char *file, int line);
void rs_assert_eq_str(const char *a, const char *b, const char *file, int line);
void rs_assert_ne_str(const char *a, const char *b, const char *file, int line);
#define RS_ASSERT(c)         rs_assert_impl((int)(c), __FILE__, __LINE__, #c)
#define RS_ASSERT_EQ_I(a, b) rs_assert_eq_i64((int64_t)(a), (int64_t)(b), __FILE__, __LINE__)
#define RS_ASSERT_NE_I(a, b) rs_assert_ne_i64((int64_t)(a), (int64_t)(b), __FILE__, __LINE__)
#define RS_ASSERT_EQ_F(a, b) rs_assert_eq_f64((double)(a), (double)(b), __FILE__, __LINE__)
#define RS_ASSERT_EQ_S(a, b) rs_assert_eq_str((a), (b), __FILE__, __LINE__)
#define RS_ASSERT_NE_S(a, b) rs_assert_ne_str((a), (b), __FILE__, __LINE__)

/* RsString: owned growable UTF-8 string */
typedef struct RsString {
    char  *data;
    size_t len;
    size_t cap;
} RsString;

RsString    rs_string_new(void);
RsString    rs_string_from(const char *s);
RsString    rs_string_with_capacity(size_t cap);
RsString    rs_string_clone(const RsString *s);
void        rs_string_drop(RsString *s);
void        rs_string_push_str(RsString *s, const char *t);
void        rs_string_push(RsString *s, char c);
void        rs_string_clear(RsString *s);
const char *rs_string_as_str(const RsString *s);
size_t      rs_string_len(const RsString *s);
int         rs_string_is_empty(const RsString *s);
RsString    rs_string_trim(const char *s);
RsString    rs_string_to_uppercase(const char *s);
RsString    rs_string_to_lowercase(const char *s);
int         rs_string_contains(const char *s, const char *sub);
int         rs_string_starts_with(const char *s, const char *pre);
int         rs_string_ends_with(const char *s, const char *suf);
RsString    rs_string_replace(const char *s, const char *from, const char *to);
int         rs_string_split_count(const char *s, const char *delim);
RsString    rs_string_split_get(const char *s, const char *delim, int idx);
int         rs_string_eq(const char *a, const char *b);
RsString    rs_string_concat(const char *a, const char *b);
RsString    rs_string_repeat(const char *s, int64_t n);
RsString    rs_string_chars_rev(const char *s);
RsString    rs_to_string_i64(int64_t v);
RsString    rs_to_string_f64(double v);
RsString    rs_to_string_bool(int v);

/* Option & Result types */
typedef struct RsOptI64 { int is_some; int64_t val; } RsOptI64;
typedef struct RsOptF64 { int is_some; double val; } RsOptF64;
typedef struct RsOptStr { int is_some; RsString val; } RsOptStr;
typedef struct RsResI64 { int is_ok; int64_t ok; RsString err; } RsResI64;
typedef struct RsResStr { int is_ok; RsString ok; RsString err; } RsResStr;

RsOptI64    rs_opt_i64_some(int64_t v);
RsOptI64    rs_opt_i64_none(void);
int64_t     rs_opt_i64_unwrap(RsOptI64 o, const char *file, int line);
int64_t     rs_opt_i64_unwrap_or(RsOptI64 o, int64_t d);
int64_t     rs_opt_i64_expect(RsOptI64 o, const char *msg, const char *file, int line);
RsOptF64    rs_opt_f64_some(double v);
RsOptF64    rs_opt_f64_none(void);
double      rs_opt_f64_unwrap(RsOptF64 o, const char *file, int line);
double      rs_opt_f64_unwrap_or(RsOptF64 o, double d);
RsOptStr    rs_opt_str_some(const char *s);
RsOptStr    rs_opt_str_none(void);
RsString    rs_opt_str_unwrap(RsOptStr o, const char *file, int line);
RsString    rs_opt_str_unwrap_or(RsOptStr o, const char *d);

RsResI64    rs_res_i64_ok(int64_t v);
RsResI64    rs_res_i64_err(const char *e);
int64_t     rs_res_i64_unwrap(RsResI64 r, const char *file, int line);
int64_t     rs_res_i64_unwrap_or(RsResI64 r, int64_t d);
int64_t     rs_res_i64_expect(RsResI64 r, const char *msg, const char *file, int line);
RsResStr    rs_res_str_ok(const char *s);
RsResStr    rs_res_str_err(const char *e);
RsString    rs_res_str_unwrap(RsResStr r, const char *file, int line);
RsString    rs_res_str_unwrap_or(RsResStr r, const char *d);
RsString    rs_res_str_expect(RsResStr r, const char *msg, const char *file, int line);

RsResI64    rs_parse_i64(const char *s);
typedef struct RsResF64 { int is_ok; double ok; RsString err; } RsResF64;
RsResF64    rs_parse_f64(const char *s);
double      rs_res_f64_unwrap_or(RsResF64 r, double d);

/* RsVec: dynamic array of tagged i64/f64/str or raw words */
typedef struct RsVec {
    int64_t *items;
    char   **strs;
    double  *fvals;
    size_t   len;
    size_t   cap;
    int      kind; /* 0=i64, 1=str, 2=f64 */
} RsVec;

RsVec       rs_vec_new(void);
RsVec       rs_vec_new_str(void);
RsVec       rs_vec_new_f64(void);
RsVec       rs_vec_clone(const RsVec *v);
void        rs_vec_drop(RsVec *v);
void        rs_vec_push_i64(RsVec *v, int64_t x);
void        rs_vec_push_f64(RsVec *v, double x);
void        rs_vec_push_str(RsVec *v, const char *s);
int64_t     rs_vec_pop_i64(RsVec *v);
RsOptI64    rs_vec_pop_opt_i64(RsVec *v);
int64_t     rs_vec_get_i64(const RsVec *v, size_t idx);
double      rs_vec_get_f64(const RsVec *v, size_t idx);
const char *rs_vec_get_str(const RsVec *v, size_t idx);
void        rs_vec_set_i64(RsVec *v, size_t idx, int64_t x);
void        rs_vec_set_str(RsVec *v, size_t idx, const char *s);
size_t      rs_vec_len(const RsVec *v);
int         rs_vec_is_empty(const RsVec *v);
void        rs_vec_clear(RsVec *v);
int         rs_vec_contains_i64(const RsVec *v, int64_t x);
int         rs_vec_contains_str(const RsVec *v, const char *s);
void        rs_vec_sort_i64(RsVec *v);
void        rs_vec_reverse_i64(RsVec *v);
int64_t     rs_vec_sum_i64(const RsVec *v);
RsString    rs_vec_join(const RsVec *v, const char *sep);
RsString    rs_vec_debug(const RsVec *v);

/* RsHashMap: string-keyed map storing i64 / f64 / RsString */
typedef struct RsMapEntry {
    char    *key;
    int      kind; /* 0=i64, 1=str, 2=f64 */
    int64_t  ival;
    double   fval;
    char    *sval;
    int      used;
} RsMapEntry;

typedef struct RsHashMap {
    RsMapEntry *entries;
    size_t      len;
    size_t      cap;
} RsHashMap;

RsHashMap   rs_map_new(void);
void        rs_map_drop(RsHashMap *m);
void        rs_map_insert_i64(RsHashMap *m, const char *k, int64_t v);
void        rs_map_insert_f64(RsHashMap *m, const char *k, double v);
void        rs_map_insert_str(RsHashMap *m, const char *k, const char *v);
RsOptI64    rs_map_get_i64(const RsHashMap *m, const char *k);
RsOptStr    rs_map_get_str(const RsHashMap *m, const char *k);
int64_t     rs_map_get_i64_or(const RsHashMap *m, const char *k, int64_t d);
const char *rs_map_get_str_or(const RsHashMap *m, const char *k, const char *d);
int         rs_map_contains_key(const RsHashMap *m, const char *k);
void        rs_map_remove(RsHashMap *m, const char *k);
size_t      rs_map_len(const RsHashMap *m);
int         rs_map_is_empty(const RsHashMap *m);
void        rs_map_clear(RsHashMap *m);
RsVec       rs_map_keys(const RsHashMap *m);

/* Rust-style formatter ({}, {:?}, {:x}, {:X}, {:b}, {:o}, {:.Nf}, {:0Nw}, {{, }}) */
typedef enum RsFmtType {
    RS_FMT_I64 = 0,
    RS_FMT_U64 = 1,
    RS_FMT_F64 = 2,
    RS_FMT_STR = 3,
    RS_FMT_BOOL = 4,
    RS_FMT_CHAR = 5,
    RS_FMT_VEC = 6
} RsFmtType;

typedef struct RsFmtArg {
    RsFmtType   type;
    int64_t     ival;
    uint64_t    uval;
    double      fval;
    const char *sval;
    const RsVec *vval;
} RsFmtArg;

static inline RsFmtArg rs_arg_i(int64_t v)      { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_I64;  a.ival = v; return a; }
static inline RsFmtArg rs_arg_u(uint64_t v)     { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_U64;  a.uval = v; return a; }
static inline RsFmtArg rs_arg_f(double v)       { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_F64;  a.fval = v; return a; }
static inline RsFmtArg rs_arg_s(const char *v)  { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_STR;  a.sval = v ? v : ""; return a; }
static inline RsFmtArg rs_arg_S(RsString v)     { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_STR;  a.sval = v.data ? v.data : ""; return a; }
static inline RsFmtArg rs_arg_b(int v)          { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_BOOL; a.ival = v ? 1 : 0; return a; }
static inline RsFmtArg rs_arg_c(uint32_t v)     { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_CHAR; a.uval = v; return a; }
static inline RsFmtArg rs_arg_v(const RsVec *v) { RsFmtArg a; memset(&a, 0, sizeof(a)); a.type = RS_FMT_VEC;  a.vval = v; return a; }

int         rs_fmt_buf(char *out, size_t cap, const char *fmt, int nargs, const RsFmtArg *args);
RsString    rs_format(const char *fmt, int nargs, const RsFmtArg *args);
void        rs_print(const char *fmt, int nargs, const RsFmtArg *args);
void        rs_println(const char *fmt, int nargs, const RsFmtArg *args);
void        rs_eprintln(const char *fmt, int nargs, const RsFmtArg *args);
void        rs_eprint(const char *fmt, int nargs, const RsFmtArg *args);

/* std::fs */
RsResStr    rs_fs_read_to_string(const char *path);
RsResI64    rs_fs_write(const char *path, const char *content);
int         rs_fs_exists(const char *path);
RsResI64    rs_fs_create_dir_all(const char *path);
RsResI64    rs_fs_remove_file(const char *path);

/* std::env */
void        rs_env_init(int argc, char **argv);
int         rs_env_args_len(void);
RsString    rs_env_arg(int idx);
RsOptStr    rs_env_var(const char *name);
void        rs_env_set_var(const char *name, const char *val);
RsString    rs_env_current_dir(void);

/* std::process */
int         rs_process_run(const char *cmd);
void        rs_process_exit(int code);

/* std::time & std::thread & std::sync */
uint64_t    rs_time_now_ms(void);
void        rs_thread_sleep_ms(uint64_t ms);

typedef struct RsMutex {
    void *handle;
} RsMutex;
RsMutex     rs_mutex_new(void);
void        rs_mutex_lock(RsMutex *m);
void        rs_mutex_unlock(RsMutex *m);
void        rs_mutex_drop(RsMutex *m);

typedef struct RsAtomicI64 {
    volatile int64_t val;
} RsAtomicI64;
static inline RsAtomicI64 rs_atomic_new(int64_t v)           { RsAtomicI64 a; a.val = v; return a; }
static inline int64_t     rs_atomic_load(const RsAtomicI64 *a) { return __atomic_load_n(&a->val, __ATOMIC_SEQ_CST); }
static inline void        rs_atomic_store(RsAtomicI64 *a, int64_t v) { __atomic_store_n(&a->val, v, __ATOMIC_SEQ_CST); }
static inline int64_t     rs_atomic_fetch_add(RsAtomicI64 *a, int64_t d) { return __atomic_fetch_add(&a->val, d, __ATOMIC_SEQ_CST); }

/* std::net */
int         rs_tcp_connect(const char *host, int port);
int         rs_tcp_write(int fd, const char *data, size_t len);
RsString    rs_tcp_read(int fd, size_t max_bytes);
void        rs_tcp_close(int fd);

/* Bundled Crate: arexx */
RsString    rs_arexx_send(const char *port, const char *cmd);
RsString    rs_arexx_exec(const char *script);
RsString    rs_arexx_ports(void);

/* Bundled Crate: amiga */
RsString    rs_amiga_clip_read(void);
int         rs_amiga_clip_write(const char *text);
RsString    rs_amiga_sys_info(void);

/* Bundled Crate: serde_json */
RsString    rs_json_escape(const char *s);
int         rs_json_is_valid(const char *s);
RsOptStr    rs_json_get_str(const char *json, const char *key);
RsOptI64    rs_json_get_i64(const char *json, const char *key);
RsString    rs_json_kv_str(const char *k, const char *v);
RsString    rs_json_kv_i64(const char *k, int64_t v);

/* Bundled Crate: rand */
void        rs_rand_seed(uint64_t seed);
uint64_t    rs_rand_u64(void);
int64_t     rs_rand_range(int64_t lo, int64_t hi);
double      rs_rand_f64(void);

/* Bundled Crate: sha2 & crc32 */
RsString    rs_sha256_hex(const char *s);
uint32_t    rs_crc32(const char *s);

/* Bundled Crate: regex */
int         rs_regex_is_match(const char *pattern, const char *text);
RsOptStr    rs_regex_find(const char *pattern, const char *text);

/* Bundled Crate: chrono */
RsString    rs_chrono_now_rfc3339(void);
int64_t     rs_chrono_timestamp(void);

/* Bundled Crate: flate2 */
uint32_t    rs_flate2_adler32(const char *s);
uint32_t    rs_flate2_crc32(const char *s);

/* Bundled Crate: clap */
int         rs_clap_has_flag(const char *flag);
RsString    rs_clap_opt(const char *flag, const char *def);

/* Math helpers */
static inline int64_t rs_i64_abs(int64_t x) { return x < 0 ? -x : x; }
static inline int64_t rs_i64_min(int64_t a, int64_t b) { return a < b ? a : b; }
static inline int64_t rs_i64_max(int64_t a, int64_t b) { return a > b ? a : b; }
static inline int64_t rs_i64_clamp(int64_t x, int64_t lo, int64_t hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline int64_t rs_i64_pow(int64_t base, int64_t exp) {
    int64_t r = 1;
    while (exp > 0) { if (exp & 1) r *= base; base *= base; exp >>= 1; }
    return r;
}

#ifdef __cplusplus
}
#endif

#endif
