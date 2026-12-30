#ifndef AIXDEV_H
#define AIXDEV_H

#include <stddef.h>
#include <stdint.h>

typedef enum aix_lang {
    AIX_LANG_AUTO = 0,
    AIX_LANG_C,
    AIX_LANG_CPP,
    AIX_LANG_PASCAL,
    AIX_LANG_FORTRAN,
    AIX_LANG_OBJC,
    AIX_LANG_OBJCPP,
    AIX_LANG_MODULA2,
    AIX_LANG_ADA,
    AIX_LANG_ASM,
    AIX_LANG_MAKEFILE,
    AIX_LANG_AREXX,
    AIX_LANG_TEXT
} aix_lang_t;

typedef enum aix_tok_cls {
    AIX_TOK_NORMAL = 0,
    AIX_TOK_KEYWORD,
    AIX_TOK_TYPE,
    AIX_TOK_PREPROC,
    AIX_TOK_STRING,
    AIX_TOK_COMMENT,
    AIX_TOK_NUMBER,
    AIX_TOK_OPERATOR
} aix_tok_cls_t;

typedef enum aix_toolchain {
    AIX_TC_AUTO = 0,
    AIX_TC_LATTICE,
    AIX_TC_SASC,
    AIX_TC_HISOFT,
    AIX_TC_STORMC,
    AIX_TC_VBCC,
    AIX_TC_MAXON,
    AIX_TC_OLDGCC
} aix_toolchain_t;

#define AIX_MAX_FILES 64
#define AIX_MAX_BUF   65536
#define AIX_MAX_LOG   16384

typedef struct aix_project {
    char name[64];
    char root_dir[200];
    char proj_file[256];
    char origin_tc[24];
    char lang_name[24];
    char output_bin[64];
    char cflags[160];
    int  file_count;
    char files[AIX_MAX_FILES][96];
} aix_project_t;

typedef struct aix_conv_stats {
    aix_toolchain_t detected;
    int files_total;
    int files_converted;
    int headers_converted;
    int pragmas_rewritten;
    int qualifiers_rewritten;
    int includes_rewritten;
    int cpp_upgrades;
    char proj_path[256];
    char report_path[256];
    char compat_path[256];
    char makefile_path[256];
} aix_conv_stats_t;

/* Syntax highlighting (aixdev_syntax.c) */
aix_lang_t  aix_detect_lang(const char *filename);
const char *aix_lang_label(aix_lang_t lang);
void        aix_highlight_line(const char *line, int len, aix_lang_t lang, uint8_t *out_cls);
uint32_t    aix_tok_color(uint8_t cls);

/* Legacy Amiga C/C++ project & source converter (aixdev_converter.c) */
const char *aix_tc_name(aix_toolchain_t tc);
aix_toolchain_t aix_tc_from_str(const char *s);
int aix_convert_project(const char *src_path, const char *out_dir,
                        aix_toolchain_t forced_tc, const char *proj_name,
                        aix_conv_stats_t *out_stats, char *report_buf, size_t report_cap);

/* Project & Build helper (aixdev_project.c) */
int aix_proj_load(const char *path, aix_project_t *proj);
int aix_proj_save(const aix_project_t *proj);
int aix_parse_err_line(const char *log);
int aix_make_file_cmd(const char *path, aix_lang_t lang, char *out_cmd, size_t cmd_cap,
                      char *out_bin, size_t bin_cap);
int aix_make_project_cmd(const aix_project_t *proj, int rebuild, char *out_cmd, size_t cmd_cap,
                         char *out_bin, size_t bin_cap);
int aix_build_file(const char *path, aix_lang_t lang, char *out_log, size_t log_cap,
                   int *out_err_line, char *out_bin, size_t bin_cap);
int aix_build_project(const aix_project_t *proj, int rebuild, char *out_log, size_t log_cap,
                      int *out_err_line);

#endif
