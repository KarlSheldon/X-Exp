#ifndef BP7_RTL_H
#define BP7_RTL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed 288-byte file descriptor record used by Text, file of T, and untyped file */
typedef struct bp7_file {
    uint32_t handle;       /* POSIX FILE ptr or Amiga BPTR (0 = stdin/stdout) */
    uint32_t mode;         /* 0=closed, 1=read, 2=write, 3=rw, 4=append */
    uint32_t rec_size;     /* 1 for Text/byte, sizeof(T) for typed file */
    uint32_t is_text;      /* 1 for Text, 0 for binary */
    uint32_t eof_flag;
    uint32_t eoln_flag;
    uint32_t pad0;
    uint32_t pad1;
    char     name[256];
} bp7_file_t;

/* Exception stack frame (64 bytes, 4-byte aligned) */
typedef struct bp7_exc_frame {
    uint32_t prev;
    uint32_t jb[13];
    uint32_t exc_obj;
    int32_t  state;
} bp7_exc_frame_t;

/* Dos SearchRec (320 bytes) */
typedef struct bp7_searchrec {
    uint32_t fill[5];
    uint8_t  attr;
    uint8_t  pad[3];
    uint32_t time;
    uint32_t size;
    uint8_t  name[256];
    uint32_t dir_handle;
    uint32_t pad2[6];
} bp7_searchrec_t;

extern int32_t  bp7_exit_code;
extern int32_t  bp7_io_result;
extern int32_t  bp7_dos_error_code;
extern uint32_t bp7_halt_jb[13];
extern int32_t  bp7_halt_armed;

/* setjmp / longjmp */
int32_t bp7_setjmp(void *jb);
void    bp7_longjmp(void *jb, int32_t val);

/* Lifecycle & args */
void     bp7_rtl_init(int32_t argc, char **argv);
void     bp7_rtl_done(void);
void     bp7_halt(int32_t code);
int32_t  bp7_param_count(void);
void     bp7_param_str(int32_t idx, uint8_t *dst_sstr, uint32_t max_len);

/* Memory */
uint32_t bp7_alloc(uint32_t sz);
uint32_t bp7_alloc_zero(uint32_t sz);
void     bp7_free(uint32_t ptr);
void     bp7_memcpy(void *d, const void *s, uint32_t n);
void     bp7_fillchar(void *d, uint32_t n, uint8_t v);
uint32_t bp7_memavail(void);
uint32_t bp7_maxavail(void);

/* Console / File I/O */
void     bp7_write_cstr(bp7_file_t *f, const char *s, int32_t width);
void     bp7_write_sstr(bp7_file_t *f, const uint8_t *s, int32_t width);
void     bp7_write_astr(bp7_file_t *f, uint32_t h, int32_t width);
void     bp7_write_char(bp7_file_t *f, uint8_t ch, int32_t width);
void     bp7_write_int(bp7_file_t *f, int32_t v, int32_t width);
void     bp7_write_uint(bp7_file_t *f, uint32_t v, int32_t width);
void     bp7_write_bool(bp7_file_t *f, uint8_t b, int32_t width);
void     bp7_write_real(bp7_file_t *f, double v, int32_t width, int32_t dec);
void     bp7_write_ln(bp7_file_t *f);

int32_t  bp7_read_int(bp7_file_t *f);
double   bp7_read_real(bp7_file_t *f);
uint8_t  bp7_read_char(bp7_file_t *f);
void     bp7_read_sstr(bp7_file_t *f, uint8_t *dst, uint32_t max_len);
uint32_t bp7_read_astr(bp7_file_t *f);
void     bp7_read_ln(bp7_file_t *f);

void     bp7_assign(bp7_file_t *f, const uint8_t *name_sstr);
void     bp7_assign_cstr(bp7_file_t *f, const char *name);
void     bp7_reset(bp7_file_t *f, uint32_t rec_sz);
void     bp7_rewrite(bp7_file_t *f, uint32_t rec_sz);
void     bp7_append(bp7_file_t *f);
void     bp7_close(bp7_file_t *f);
uint8_t  bp7_eof(bp7_file_t *f);
uint8_t  bp7_eoln(bp7_file_t *f);
int32_t  bp7_ioresult(void);
void     bp7_blockread(bp7_file_t *f, void *buf, uint32_t count, int32_t *out_read);
void     bp7_blockwrite(bp7_file_t *f, const void *buf, uint32_t count, int32_t *out_written);
int32_t  bp7_filesize(bp7_file_t *f);
int32_t  bp7_filepos(bp7_file_t *f);
void     bp7_seek(bp7_file_t *f, int32_t pos);
void     bp7_erase(bp7_file_t *f);
void     bp7_rename(bp7_file_t *f, const uint8_t *new_sstr);
void     bp7_mkdir(const uint8_t *path_sstr);
void     bp7_rmdir(const uint8_t *path_sstr);
void     bp7_chdir(const uint8_t *path_sstr);
void     bp7_getdir(uint8_t drv, uint8_t *dst_sstr, uint32_t max_len);
uint8_t  bp7_file_exists_cstr(const char *path);
uint8_t  bp7_file_exists(const uint8_t *s);
uint8_t  bp7_dir_exists_cstr(const char *path);
uint8_t  bp7_dir_exists(const uint8_t *s);

/* ShortString */
void     bp7_sstr_copy(uint8_t *dst, uint32_t max_len, const uint8_t *src);
void     bp7_sstr_from_cstr(uint8_t *dst, uint32_t max_len, const char *src);
void     bp7_sstr_from_char(uint8_t *dst, uint32_t max_len, uint8_t ch);
void     bp7_sstr_to_cstr(const uint8_t *src, char *dst, uint32_t cap);
void     bp7_sstr_concat(uint8_t *dst, uint32_t max_len, const uint8_t *a, const uint8_t *b);
int32_t  bp7_sstr_cmp(const uint8_t *a, const uint8_t *b);
void     bp7_sstr_sub(uint8_t *dst, uint32_t max_len, const uint8_t *src, int32_t idx, int32_t cnt);
int32_t  bp7_sstr_pos(const uint8_t *sub, const uint8_t *s);
void     bp7_sstr_delete(uint8_t *s, int32_t idx, int32_t cnt);
void     bp7_sstr_insert(const uint8_t *ins, uint8_t *s, uint32_t max_len, int32_t idx);
void     bp7_str_int(int32_t val, int32_t width, uint8_t *dst, uint32_t max_len);
void     bp7_str_real(double val, int32_t width, int32_t dec, uint8_t *dst, uint32_t max_len);
void     bp7_val_int(const uint8_t *s, int32_t *out_val, int32_t *out_code);
void     bp7_val_real(const uint8_t *s, double *out_val, int32_t *out_code);
uint8_t  bp7_upcase(uint8_t ch);
void     bp7_sstr_upper(uint8_t *dst, uint32_t max_len, const uint8_t *src);
void     bp7_sstr_lower(uint8_t *dst, uint32_t max_len, const uint8_t *src);
void     bp7_sstr_trim(uint8_t *dst, uint32_t max_len, const uint8_t *src);

/* AnsiString (uint32_t handle) */
uint32_t bp7_astr_from_cstr(const char *s);
uint32_t bp7_astr_from_sstr(const uint8_t *s);
uint32_t bp7_astr_from_char(uint8_t ch);
void     bp7_astr_to_sstr(uint32_t h, uint8_t *dst, uint32_t max_len);
uint32_t bp7_astr_cstr(uint32_t h);
uint32_t bp7_astr_len(uint32_t h);
uint32_t bp7_astr_dup(uint32_t h);
void     bp7_astr_free(uint32_t h);
uint32_t bp7_astr_concat(uint32_t a, uint32_t b);
int32_t  bp7_astr_cmp(uint32_t a, uint32_t b);
uint32_t bp7_astr_sub(uint32_t h, int32_t idx, int32_t cnt);
int32_t  bp7_astr_pos(uint32_t sub, uint32_t h);
uint32_t bp7_astr_upper(uint32_t h);
uint32_t bp7_astr_lower(uint32_t h);
uint32_t bp7_astr_trim(uint32_t h);
uint32_t bp7_astr_from_int(int32_t val);
uint32_t bp7_astr_from_real(double val);
uint32_t bp7_astr_setlength(uint32_t h, int32_t new_len);
uint8_t  bp7_astr_get_char(uint32_t h, int32_t idx1);
uint32_t bp7_astr_set_char(uint32_t h, int32_t idx1, uint8_t ch);

/* Sets (32-byte 256-bit bitset) */
void     bp7_set_zero(uint8_t *s);
void     bp7_set_add(uint8_t *s, uint32_t v);
void     bp7_set_range(uint8_t *s, uint32_t lo, uint32_t hi);
uint8_t  bp7_set_in(uint32_t v, const uint8_t *s);
void     bp7_set_union(uint8_t *dst, const uint8_t *a, const uint8_t *b);
void     bp7_set_diff(uint8_t *dst, const uint8_t *a, const uint8_t *b);
void     bp7_set_inter(uint8_t *dst, const uint8_t *a, const uint8_t *b);
uint8_t  bp7_set_eq(const uint8_t *a, const uint8_t *b);
uint8_t  bp7_set_le(const uint8_t *a, const uint8_t *b);
void     bp7_set_incl(uint8_t *s, uint32_t v);
void     bp7_set_excl(uint8_t *s, uint32_t v);

/* Math & Random */
int32_t  bp7_round(double x);
int32_t  bp7_trunc(double x);
double   bp7_sqrt(double x);
double   bp7_sin(double x);
double   bp7_cos(double x);
double   bp7_exp(double x);
double   bp7_ln(double x);
double   bp7_arctan(double x);
int32_t  bp7_random_int(int32_t range);
double   bp7_random_real(void);
void     bp7_randomize(void);

/* OOP / RTTI / Exceptions */
uint8_t  bp7_is_instance(uint32_t obj, uint32_t target_vmt);
uint32_t bp7_as_instance(uint32_t obj, uint32_t target_vmt);
void     bp7_class_name(uint32_t obj, uint8_t *dst_sstr, uint32_t max_len);
void     bp7_exc_push(bp7_exc_frame_t *f);
void     bp7_exc_pop(void);
void     bp7_exc_raise(uint32_t exc_obj);
uint32_t bp7_exc_current(void);
void     bp7_exc_reraise(void);
uint8_t  bp7_exc_match(uint32_t target_vmt);
void     bp7_exc_raise_msg(uint32_t vmt, const char *msg);
void     bp7_exc_set_default_vmt(uint32_t vmt);
uint32_t bp7_exc_message_astr(uint32_t exc_obj);

/* Crt */
void     bp7_crt_clrscr(void);
void     bp7_crt_clreol(void);
void     bp7_crt_gotoxy(int32_t x, int32_t y);
void     bp7_crt_textcolor(int32_t c);
void     bp7_crt_textbackground(int32_t c);
void     bp7_crt_normvideo(void);
void     bp7_crt_highvideo(void);
void     bp7_crt_lowvideo(void);
uint8_t  bp7_crt_keypressed(void);
uint8_t  bp7_crt_readkey(void);
void     bp7_crt_delay(uint32_t ms);
int32_t  bp7_crt_wherex(void);
int32_t  bp7_crt_wherey(void);

/* Dos */
void     bp7_dos_getdate(uint16_t *y, uint16_t *m, uint16_t *d, uint16_t *dow);
void     bp7_dos_gettime(uint16_t *h, uint16_t *m, uint16_t *s, uint16_t *s100);
void     bp7_dos_findfirst(const uint8_t *path, uint16_t attr, bp7_searchrec_t *sr);
void     bp7_dos_findnext(bp7_searchrec_t *sr);
void     bp7_dos_getenv(const uint8_t *name, uint8_t *dst, uint32_t max_len);
void     bp7_dos_exec(const uint8_t *prog, const uint8_t *cmdline);
int32_t  bp7_dos_error(void);

/* Strings (PChar) */
uint32_t bp7_pchar_len(uint32_t p);
uint32_t bp7_pchar_copy(uint32_t dst, uint32_t src);
int32_t  bp7_pchar_comp(uint32_t a, uint32_t b);
void     bp7_pchar_to_sstr(uint32_t p, uint8_t *dst, uint32_t max_len);
uint32_t bp7_sstr_to_pchar(uint32_t dst, const uint8_t *src);

/* AmigaOS bridge */
uint32_t bp7_amiga_sysbase(void);
uint32_t bp7_amiga_open_lib(const uint8_t *name_sstr, uint32_t ver);
void     bp7_amiga_close_lib(uint32_t lib);
uint32_t bp7_amiga_avail_mem(uint32_t reqs);
uint32_t bp7_amiga_alloc_mem(uint32_t sz, uint32_t reqs);
void     bp7_amiga_free_mem(uint32_t ptr, uint32_t sz);
uint32_t bp7_amiga_lvo(uint32_t lib, int32_t neg_lvo, uint32_t regs14_ptr);
void     bp7_amiga_dos_puts(const uint8_t *sstr);
void     bp7_amiga_dos_delay(uint32_t ticks);
int32_t  bp7_amiga_wb_open_win(const uint8_t *title, uint32_t w, uint32_t h, uint32_t flags);
int32_t  bp7_amiga_wb_blit(int32_t h, uint32_t argb_ptr, uint32_t w, uint32_t bh);
int32_t  bp7_amiga_wb_poll(int32_t h, uint32_t ev_ptr, uint32_t wait_ms);
int32_t  bp7_amiga_wb_close_win(int32_t h);
int32_t  bp7_amiga_wb_open_file(const uint8_t *path);
int32_t  bp7_amiga_wb_open_drawer(const uint8_t *path);

#ifdef __cplusplus
}
#endif

#endif /* BP7_RTL_H */
