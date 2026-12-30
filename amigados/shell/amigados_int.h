#ifndef AMIGAOS68K_AMIGADOS_INT_H
#define AMIGAOS68K_AMIGADOS_INT_H

#include "k68_kernel.h"

#define DOS_MAX_VARS      32
#define DOS_MAX_ALIASES   64
#define DOS_MAX_RESIDENTS 24
#define DOS_MAX_PATHS     12

typedef struct {
    char name[32];
    char val[160];
} dos_kv_t;

extern dos_kv_t g_dos_local_vars[DOS_MAX_VARS];
extern int      g_dos_lvar_cnt;
extern dos_kv_t g_dos_aliases[DOS_MAX_ALIASES];
extern int      g_dos_alias_cnt;
extern char     g_dos_residents[DOS_MAX_RESIDENTS][32];
extern BPTR     g_dos_res_segs[DOS_MAX_RESIDENTS];
extern char     g_dos_res_paths[DOS_MAX_RESIDENTS][128];
extern int      g_dos_res_cnt;
extern char     g_dos_paths[DOS_MAX_PATHS][96];
extern int      g_dos_path_cnt;
extern int      g_dos_stack_sz;

/* Shared helpers in amigados.c */
void dos_tok(const char **p, char *out, size_t max);
void dos_trim_nl(char *s);
void dos_unescape(const char *in, char *out, size_t out_sz);
int  dos_has_wildcard(const char *s);
void dos_split_dir_pat(const char *spec, char *dir_out, size_t dsz, char *pat_out, size_t psz);
void dos_resolve_rel(const char *in, char *out, size_t out_sz);
void dos_join_amiga(const char *base, const char *name, char *out, size_t out_sz);
void dos_format_prot(uint32_t prot, char out[9]);
void dos_format_amiga_date(uint64_t unix_sec, char *date_out, size_t dsz, char *time_out, size_t tsz, int with_day);
int  dos_read_file_dyn(const char *path, uint8_t **out_buf, uint32_t *out_sz);
int  dos_append_file(const char *path, const void *data, uint32_t len);
int  dos_is_builtin_cmd(const char *cmd);
int  dos_exec_script_file(const char *path, const char *argstr);
int  dos_dispatch_builtin_cmd(const char *cmd, const char *args);

/* Command handlers implemented in amigados_cmds.c */
int dcmd_dir(const char *args);
int dcmd_list(const char *args);
int dcmd_cd(const char *args);
int dcmd_assign(const char *args);
int dcmd_makedir(const char *args);
int dcmd_delete(const char *args);
int dcmd_copy(const char *args);
int dcmd_rename(const char *args);
int dcmd_makelink(const char *args);
int dcmd_protect(const char *args);
int dcmd_filenote(const char *args);
int dcmd_setdate(const char *args);
int dcmd_type(const char *args);
int dcmd_search(const char *args);
int dcmd_sort(const char *args);
int dcmd_join(const char *args);
int dcmd_echo(const char *args);
int dcmd_eval(const char *args);
int dcmd_date(const char *args);
int dcmd_version(const char *args);
int dcmd_cpu(const char *args);
int dcmd_avail(const char *args);
int dcmd_info(const char *args);
int dcmd_set(const char *args);
int dcmd_get(const char *args);
int dcmd_unset(const char *args);
int dcmd_setenv(const char *args);
int dcmd_getenv(const char *args);
int dcmd_unsetenv(const char *args);
int dcmd_path(const char *args);
int dcmd_resident(const char *args);
int dcmd_which(const char *args);
int dcmd_fault(const char *args);
int dcmd_why(const char *args);
int dcmd_status(const char *args);
int dcmd_wait(const char *args);
/* Former v40 stubs + newly completed OS 3.1/3.2 commands */
int dcmd_addbuffers(const char *args);
int dcmd_binddrivers(const char *args);
int dcmd_break(const char *args);
int dcmd_changetaskpri(const char *args);
int dcmd_conclip(const char *args);
int dcmd_diskchange(const char *args);
int dcmd_ed(const char *args);
int dcmd_edit(const char *args);
int dcmd_install(const char *args);
int dcmd_lock(const char *args);
int dcmd_magtape(const char *args);
int dcmd_newcli(const char *args);
int dcmd_relabel(const char *args);
int dcmd_setclock(const char *args);
int dcmd_setfont(const char *args);
int dcmd_setkeyboard(const char *args);
int dcmd_setpatch(const char *args);
int dcmd_group(const char *args);
int dcmd_owner(const char *args);
int dcmd_iconx(const char *args);
int dcmd_loadmondrvs(const char *args);
int dcmd_remrad(const char *args);
int dcmd_highmem(const char *args);
int dcmd_rad(const char *args);
int dcmd_requestchoice(const char *args);
int dcmd_requestfile(const char *args);
int dcmd_requeststring(const char *args);
int dcmd_cpucheck(const char *args);
int dcmd_setcpu(const char *args);
int dcmd_loadmodule(const char *args);
int dcmd_loadresource(const char *args);
int dcmd_dacontrol(const char *args);
int dcmd_find(const char *args);
int dcmd_help(const char *args);
int dcmd_diskcopy(const char *args);
int dcmd_nofastmem(const char *args);
int dcmd_showconfig_cli(const char *args);
int dcmd_more_cli(const char *args);
int dcmd_screenmode_cli(const char *args);
int dcmd_rexxmast(const char *args);
int dcmd_unzip(const char *args);
int dcmd_zip(const char *args);
int dcmd_7z(const char *args);
int dcmd_lha(const char *args);
int dcmd_dtinfo(const char *args);
int dcmd_mountimage(const char *args);
int dcmd_unmount(const char *args);
int dcmd_rar(const char *args);
int dcmd_unrar(const char *args);
int dcmd_gzip(const char *args);
int dcmd_gunzip(const char *args);
int dcmd_bzip2(const char *args);
int dcmd_bunzip2(const char *args);
int dcmd_xz(const char *args);
int dcmd_unxz(const char *args);
int dcmd_ahi_cli(const char *args);
int dcmd_picasso96mode_cli(const char *args);
int dcmd_tar(const char *args);
int dcmd_unarc_cli(const char *args);
int dcmd_open(const char *args);
int dcmd_wbrun(const char *args);
int dcmd_flush(const char *args);
int dcmd_diskdoctor(const char *args);
int dcmd_fastmemfirst(const char *args);
int dcmd_crc32(const char *args);
int dcmd_makepath(const char *args);
int dcmd_md5sum(const char *args);
int dcmd_compare(const char *args);
int dcmd_touch(const char *args);
int dcmd_cls(const char *args);
int dcmd_setecho(const char *args);
int dcmd_history(const char *args);
int dcmd_theme(const char *args);
int dcmd_iconset(const char *args);
int  dos_get_local_var(const char *name, char *out, size_t sz);
const char *dos_cmd_template(const char *cmd);
int  dcmd_adddatatypes(const char *args);
int  dcmd_format_wrap(const char *args);
int  dcmd_eject(const char *args);
int  dcmd_rescan(const char *args);
void dos_history_record(const char *line);

#endif /* AMIGAOS68K_AMIGADOS_INT_H */
