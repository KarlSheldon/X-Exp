/* Project manifest & multi-language build runner for AmI x64 Dev IDE. */
#define _POSIX_C_SOURCE 200809L
#include "aixdev.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int aix_proj_save(const aix_project_t *proj) {
    if (!proj || !proj->proj_file[0]) return -1;
    FILE *f = fopen(proj->proj_file, "w");
    if (!f) return -1;
    fprintf(f, "[project]\nname=%s\nroot=%s\ntoolchain=%s\nlang=%s\noutput=%s\ncflags=%s\n",
            proj->name, proj->root_dir, proj->origin_tc, proj->lang_name, proj->output_bin, proj->cflags);
    for (int i = 0; i < proj->file_count; i++) fprintf(f, "file=%s\n", proj->files[i]);
    fclose(f);
    return 0;
}

int aix_proj_load(const char *path, aix_project_t *proj) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    memset(proj, 0, sizeof(*proj));
    strncpy(proj->proj_file, path, sizeof(proj->proj_file) - 1);
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
        if (strncmp(line, "name=", 5) == 0) strncpy(proj->name, line + 5, sizeof(proj->name) - 1);
        else if (strncmp(line, "root=", 5) == 0) strncpy(proj->root_dir, line + 5, sizeof(proj->root_dir) - 1);
        else if (strncmp(line, "toolchain=", 10) == 0) strncpy(proj->origin_tc, line + 10, sizeof(proj->origin_tc) - 1);
        else if (strncmp(line, "lang=", 5) == 0) strncpy(proj->lang_name, line + 5, sizeof(proj->lang_name) - 1);
        else if (strncmp(line, "output=", 7) == 0) strncpy(proj->output_bin, line + 7, sizeof(proj->output_bin) - 1);
        else if (strncmp(line, "cflags=", 7) == 0) strncpy(proj->cflags, line + 7, sizeof(proj->cflags) - 1);
        else if (strncmp(line, "file=", 5) == 0 && proj->file_count < AIX_MAX_FILES) {
            strncpy(proj->files[proj->file_count++], line + 5, 95);
        }
    }
    fclose(f);
    return 0;
}

int aix_parse_err_line(const char *log) {
    /* Look for ":<num>:" GCC/G++/GM2/GNAT style error line */
    const char *p = log;
    while (p && (p = strchr(p, ':')) != NULL) {
        p++;
        if (*p >= '1' && *p <= '9') {
            int ln = atoi(p);
            const char *q = p;
            while (*q >= '0' && *q <= '9') q++;
            if (*q == ':' && ln > 0) return ln;
        }
    }
    return 0;
}

static int run_cmd_capture(const char *cmd, char *out_log, size_t log_cap) {
    FILE *pp = popen(cmd, "r");
    if (!pp) {
        snprintf(out_log, log_cap, "ERROR: popen failed for: %s\n", cmd);
        return -1;
    }
    size_t pos = 0;
    while (pos + 1 < log_cap) {
        size_t n = fread(out_log + pos, 1, log_cap - 1 - pos, pp);
        if (n == 0) break;
        pos += n;
    }
    out_log[pos] = 0;
    return pclose(pp);
}

int aix_make_file_cmd(const char *path, aix_lang_t lang, char *out_cmd, size_t cmd_cap,
                      char *out_bin, size_t bin_cap) {
    if (!path || !path[0] || !out_cmd || cmd_cap == 0) return -1;
    if (lang == AIX_LANG_AUTO) lang = aix_detect_lang(path);
    char bin[256];
    strncpy(bin, path, sizeof(bin) - 1); bin[sizeof(bin) - 1] = 0;
    char *dot = strrchr(bin, '.');
    if (dot) *dot = 0;
    if (out_bin && bin_cap > 0) { strncpy(out_bin, bin, bin_cap - 1); out_bin[bin_cap - 1] = 0; }

    switch (lang) {
    case AIX_LANG_CPP:
        snprintf(out_cmd, cmd_cap, "g++ -m68060 -O2 -I/sys/NDK/Include_H \"%s\" -o \"%s\" 2>&1", path, bin);
        break;
    case AIX_LANG_PASCAL:
        snprintf(out_cmd, cmd_cap, "bpc \"%s\" 2>&1", path);
        break;
    case AIX_LANG_FORTRAN:
        snprintf(out_cmd, cmd_cap, "gfortran -m68060 -O2 \"%s\" -o \"%s\" 2>&1", path, bin);
        break;
    case AIX_LANG_OBJC:
        snprintf(out_cmd, cmd_cap, "gcc -m68060 -O2 -x objective-c \"%s\" -lobjc -o \"%s\" 2>&1", path, bin);
        break;
    case AIX_LANG_OBJCPP:
        snprintf(out_cmd, cmd_cap, "g++ -m68060 -O2 -x objective-c++ \"%s\" -lobjc -o \"%s\" 2>&1", path, bin);
        break;
    case AIX_LANG_MODULA2:
        snprintf(out_cmd, cmd_cap, "gm2 -m68060 -O2 \"%s\" -o \"%s\" 2>&1", path, bin);
        break;
    case AIX_LANG_ADA:
        snprintf(out_cmd, cmd_cap, "gnatmake \"%s\" -o \"%s\" 2>&1", path, bin);
        break;
    case AIX_LANG_AREXX:
        snprintf(out_cmd, cmd_cap, "rx \"%s\" 2>&1", path);
        break;
    default:
        snprintf(out_cmd, cmd_cap, "gcc -m68060 -O2 -I/sys/NDK/Include_H \"%s\" -o \"%s\" 2>&1", path, bin);
        break;
    }
    return 0;
}

int aix_make_project_cmd(const aix_project_t *proj, int rebuild, char *out_cmd, size_t cmd_cap,
                         char *out_bin, size_t bin_cap) {
    if (!proj || !proj->root_dir[0] || !out_cmd || cmd_cap == 0) return -1;
    if (out_bin && bin_cap > 0) {
        if (proj->output_bin[0]) {
            if (proj->output_bin[0] == '/')
                snprintf(out_bin, bin_cap, "%s", proj->output_bin);
            else
                snprintf(out_bin, bin_cap, "%s/%s", proj->root_dir, proj->output_bin);
        } else {
            out_bin[0] = 0;
        }
    }
    if (rebuild)
        snprintf(out_cmd, cmd_cap, "make -C \"%s\" clean all 2>&1", proj->root_dir);
    else
        snprintf(out_cmd, cmd_cap, "make -C \"%s\" all 2>&1", proj->root_dir);
    return 0;
}

int aix_build_file(const char *path, aix_lang_t lang, char *out_log, size_t log_cap,
                   int *out_err_line, char *out_bin, size_t bin_cap) {
    char cmd[640];
    if (aix_make_file_cmd(path, lang, cmd, sizeof(cmd), out_bin, bin_cap) != 0) return -1;
    int rc = run_cmd_capture(cmd, out_log, log_cap);
    if (out_err_line) *out_err_line = (rc != 0) ? aix_parse_err_line(out_log) : 0;
    return rc;
}

int aix_build_project(const aix_project_t *proj, int rebuild, char *out_log, size_t log_cap,
                      int *out_err_line) {
    char cmd[512];
    if (aix_make_project_cmd(proj, rebuild, cmd, sizeof(cmd), NULL, 0) != 0) return -1;
    int rc = run_cmd_capture(cmd, out_log, log_cap);
    if (out_err_line) *out_err_line = (rc != 0) ? aix_parse_err_line(out_log) : 0;
    return rc;
}
