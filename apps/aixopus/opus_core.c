#define _GNU_SOURCE
#include "opus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#ifndef FNM_CASEFOLD
#define FNM_CASEFOLD (1 << 4)
#endif
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>

const uint32_t g_opus_swatches[OPUS_SWATCH_CNT] = {
    0xFF1E3A5FU, /* 0: DOpus Steel Blue */
    0xFF0F766EU, /* 1: Teal */
    0xFF1D4ED8U, /* 2: Cobalt */
    0xFF166534U, /* 3: Emerald */
    0xFF9A3412U, /* 4: Amber/Rust */
    0xFF991B1BU, /* 5: Crimson */
    0xFF6B21A8U, /* 6: Violet */
    0xFF334155U  /* 7: Slate */
};

const char *g_opus_swatch_names[OPUS_SWATCH_CNT] = {
    "Blue", "Teal", "Cobalt", "Green", "Amber", "Red", "Violet", "Slate"
};

void opus_set_status(opus_app_t *app, uint32_t col, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(app->status, sizeof(app->status), fmt, ap);
    va_end(ap);
    app->status_col = col;
    app->needs_redraw = 1;
}

static void mkdir_p(const char *path) {
    char tmp[OPUS_MAX_PATH];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    if (len == 0) return;
    if (len > 1 && tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    (void)mkdir(tmp, 0755);
}

void opus_amiga_to_posix(const char *in, char *out, size_t cap) {
    if (!in || !in[0]) { snprintf(out, cap, "/sys"); return; }
    if (in[0] == '/') {
        snprintf(out, cap, "%s", in);
    } else if (strncasecmp(in, "SYS:", 4) == 0) {
        snprintf(out, cap, "/sys%s%s", (in[4] && in[4] != '/') ? "/" : "", in + 4);
    } else if (strncasecmp(in, "DH0:", 4) == 0) {
        snprintf(out, cap, "/sys%s%s", (in[4] && in[4] != '/') ? "/" : "", in + 4);
    } else if (strncasecmp(in, "DH1:", 4) == 0) {
        snprintf(out, cap, "/mnt/dh1%s%s", (in[4] && in[4] != '/') ? "/" : "", in + 4);
    } else if (strncasecmp(in, "RAM:", 4) == 0) {
        snprintf(out, cap, "/ram%s%s", (in[4] && in[4] != '/') ? "/" : "", in + 4);
    } else if (strncasecmp(in, "GDRIVE:", 7) == 0) {
        snprintf(out, cap, "/mnt/gdrive%s%s", (in[7] && in[7] != '/') ? "/" : "", in + 7);
    } else if (strncasecmp(in, "RAD:", 4) == 0) {
        snprintf(out, cap, "/mnt/rad%s%s", (in[4] && in[4] != '/') ? "/" : "", in + 4);
    } else {
        snprintf(out, cap, "%s", in);
    }
    size_t l = strlen(out);
    while (l > 1 && out[l - 1] == '/') out[--l] = '\0';
}

void opus_join_path(const char *dir, const char *name, char *out, size_t cap) {
    if (!dir || !dir[0] || (dir[0] == '/' && dir[1] == '\0')) {
        snprintf(out, cap, "/%s", name ? name : "");
    } else {
        size_t dl = strlen(dir);
        snprintf(out, cap, "%s%s%s", dir, (dl > 0 && dir[dl - 1] == '/') ? "" : "/", name ? name : "");
    }
}

void opus_fmt_size(uint64_t sz, char *out, size_t cap) {
    if (sz < 1024ULL) snprintf(out, cap, "%luB", (unsigned long)sz);
    else if (sz < 1024ULL * 1024ULL) snprintf(out, cap, "%luK", (unsigned long)((sz + 512ULL) / 1024ULL));
    else if (sz < 1024ULL * 1024ULL * 1024ULL) snprintf(out, cap, "%lu.%luM",
             (unsigned long)(sz / (1024ULL * 1024ULL)),
             (unsigned long)(((sz % (1024ULL * 1024ULL)) * 10ULL) / (1024ULL * 1024ULL)));
    else snprintf(out, cap, "%luG", (unsigned long)(sz / (1024ULL * 1024ULL * 1024ULL)));
}

void opus_fmt_mode(uint32_t mode, uint8_t is_dir, char *out, size_t cap) {
    if (cap < 6) { if (cap > 0) out[0] = '\0'; return; }
    out[0] = is_dir ? 'd' : '-';
    out[1] = (mode & S_IRUSR) ? 'r' : '-';
    out[2] = (mode & S_IWUSR) ? 'w' : '-';
    out[3] = (mode & S_IXUSR) ? 'e' : '-';
    out[4] = (mode & S_IWUSR) ? 'd' : '-';
    out[5] = '\0';
}

void opus_fmt_date(int64_t t, char *out, size_t cap) {
    time_t tt = (time_t)t;
    struct tm *tm = localtime(&tt);
    if (!tm) { snprintf(out, cap, "--/-- --:--"); return; }
    snprintf(out, cap, "%02d-%02d %02d:%02d", tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min);
}

static int is_archive_ext(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    return strcasecmp(dot, ".zip") == 0 || strcasecmp(dot, ".lha") == 0 ||
           strcasecmp(dot, ".lzh") == 0 || strcasecmp(dot, ".lhz") == 0 ||
           strcasecmp(dot, ".7z") == 0  || strcasecmp(dot, ".rar") == 0 ||
           strcasecmp(dot, ".gz") == 0  || strcasecmp(dot, ".tar") == 0 ||
           strcasecmp(dot, ".dms") == 0 || strcasecmp(dot, ".bz2") == 0 ||
           strcasecmp(dot, ".xz") == 0;
}

static const opus_pane_t *g_sort_pane = NULL;
static int cmp_entries(const void *a, const void *b) {
    const opus_entry_t *ea = (const opus_entry_t *)a;
    const opus_entry_t *eb = (const opus_entry_t *)b;
    if (ea->is_dir != eb->is_dir) return ea->is_dir ? -1 : 1;
    int mode = g_sort_pane ? g_sort_pane->sort_mode : OPUS_SORT_NAME;
    int desc = g_sort_pane ? g_sort_pane->sort_desc : 0;
    int r = 0;
    if (mode == OPUS_SORT_SIZE) {
        if (ea->size < eb->size) r = -1;
        else if (ea->size > eb->size) r = 1;
    } else if (mode == OPUS_SORT_DATE) {
        if (ea->mtime < eb->mtime) r = -1;
        else if (ea->mtime > eb->mtime) r = 1;
    } else if (mode == OPUS_SORT_TYPE) {
        const char *da = strrchr(ea->name, '.');
        const char *db = strrchr(eb->name, '.');
        r = strcasecmp(da ? da : "", db ? db : "");
    }
    if (r == 0) r = strcasecmp(ea->name, eb->name);
    return desc ? -r : r;
}

void opus_pane_recalc_sel(opus_pane_t *p) {
    p->sel_count = 0;
    p->sel_bytes = 0;
    for (int i = 0; i < p->count; i++) {
        if (p->entries[i].selected) {
            p->sel_count++;
            if (!p->entries[i].is_dir) p->sel_bytes += p->entries[i].size;
        }
    }
}

void opus_pane_rescan(opus_pane_t *p) {
    char prev_sel[OPUS_MAX_NAME] = { 0 };
    if (p->cursor >= 0 && p->cursor < p->count) {
        snprintf(prev_sel, sizeof(prev_sel), "%s", p->entries[p->cursor].name);
    }
    p->count = 0;
    p->total_bytes = 0;
    p->free_bytes = 0;

    DIR *dir = opendir(p->path);
    if (!dir) {
        p->cursor = 0;
        p->scroll = 0;
        opus_pane_recalc_sel(p);
        return;
    }
    struct statvfs sv;
    if (statvfs(p->path, &sv) == 0) {
        p->free_bytes = (uint64_t)sv.f_bavail * (uint64_t)sv.f_frsize;
    }
    struct dirent *de;
    while ((de = readdir(dir)) != NULL && p->count < OPUS_MAX_ENTRIES) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        if (!p->show_hidden && de->d_name[0] == '.') continue;
        char full[OPUS_MAX_PATH];
        opus_join_path(p->path, de->d_name, full, sizeof(full));
        struct stat st;
        int is_lnk = 0;
        if (lstat(full, &st) == 0 && S_ISLNK(st.st_mode)) {
            is_lnk = 1;
            struct stat tst;
            if (stat(full, &tst) == 0) st = tst;
        } else if (stat(full, &st) != 0) {
            memset(&st, 0, sizeof(st));
        }
        opus_entry_t *e = &p->entries[p->count++];
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "%s", de->d_name);
        e->size = S_ISDIR(st.st_mode) ? 0ULL : (uint64_t)st.st_size;
        e->mtime = (int64_t)st.st_mtime;
        e->mode = (uint32_t)st.st_mode;
        e->is_dir = S_ISDIR(st.st_mode) ? 1U : 0U;
        e->is_link = (uint8_t)is_lnk;
        e->is_exec = (!e->is_dir && (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH))) ? 1U : 0U;
        if (!e->is_dir) p->total_bytes += e->size;
    }
    closedir(dir);

    g_sort_pane = p;
    if (p->count > 1) qsort(p->entries, (size_t)p->count, sizeof(opus_entry_t), cmp_entries);
    g_sort_pane = NULL;

    p->cursor = 0;
    if (prev_sel[0]) {
        for (int i = 0; i < p->count; i++) {
            if (strcmp(p->entries[i].name, prev_sel) == 0) { p->cursor = i; break; }
        }
    }
    if (p->scroll >= p->count) p->scroll = (p->count > 0) ? p->count - 1 : 0;
    if (p->scroll < 0) p->scroll = 0;
    opus_pane_recalc_sel(p);
}

void opus_pane_set_path(opus_pane_t *p, const char *path, int push_hist) {
    char mapped[OPUS_MAX_PATH];
    opus_amiga_to_posix(path, mapped, sizeof(mapped));
    struct stat st;
    if (stat(mapped, &st) != 0 || !S_ISDIR(st.st_mode)) {
        return;
    }
    if (push_hist && strcmp(p->path, mapped) != 0) {
        if (p->hist_pos + 1 < p->hist_len) p->hist_len = p->hist_pos + 1;
        if (p->hist_len < OPUS_MAX_HIST) {
            snprintf(p->hist[p->hist_len], OPUS_MAX_PATH, "%s", mapped);
            p->hist_pos = p->hist_len++;
        } else {
            memmove(p->hist[0], p->hist[1], (OPUS_MAX_HIST - 1) * OPUS_MAX_PATH);
            snprintf(p->hist[OPUS_MAX_HIST - 1], OPUS_MAX_PATH, "%s", mapped);
            p->hist_pos = OPUS_MAX_HIST - 1;
        }
    }
    snprintf(p->path, sizeof(p->path), "%s", mapped);
    snprintf(p->path_edit, sizeof(p->path_edit), "%s", mapped);
    p->scroll = 0;
    p->cursor = 0;
    opus_pane_rescan(p);
}

void opus_pane_parent(opus_pane_t *p) {
    if (strcmp(p->path, "/") == 0) return;
    char tmp[OPUS_MAX_PATH];
    snprintf(tmp, sizeof(tmp), "%s", p->path);
    char *sl = strrchr(tmp, '/');
    if (!sl || sl == tmp) snprintf(tmp, sizeof(tmp), "/");
    else *sl = '\0';
    opus_pane_set_path(p, tmp, 1);
}

void opus_pane_select_all(opus_pane_t *p, int mode) {
    for (int i = 0; i < p->count; i++) {
        if (mode == 1) p->entries[i].selected = 1;
        else if (mode == 0) p->entries[i].selected = 0;
        else p->entries[i].selected = !p->entries[i].selected;
    }
    opus_pane_recalc_sel(p);
}

int opus_pane_select_pattern(opus_pane_t *p, const char *pat) {
    int n = 0;
    for (int i = 0; i < p->count; i++) {
        if (fnmatch(pat, p->entries[i].name, FNM_CASEFOLD) == 0) {
            p->entries[i].selected = 1;
            n++;
        }
    }
    opus_pane_recalc_sel(p);
    return n;
}

int opus_pane_first_sel(const opus_pane_t *p) {
    for (int i = 0; i < p->count; i++) if (p->entries[i].selected) return i;
    if (p->cursor >= 0 && p->cursor < p->count) return p->cursor;
    return -1;
}

/* ==================== Default Editable Button Banks ==================== */
static void set_def_btn(opus_app_t *app, int idx, const char *lbl, uint8_t type,
                        uint8_t color, uint8_t flags, const char *cmd) {
    if (idx < 0 || idx >= OPUS_BANK_TOTAL) return;
    opus_btn_t *b = &app->btns[idx];
    memset(b, 0, sizeof(*b));
    snprintf(b->label, sizeof(b->label), "%s", lbl);
    b->type = type;
    b->color_idx = color;
    b->flags = flags;
    snprintf(b->cmd, sizeof(b->cmd), "%s", cmd);
}

void opus_init_default_banks(opus_app_t *app) {
    memset(app->btns, 0, sizeof(app->btns));
    uint8_t RF_S = OPUS_BF_RESCAN_SRC;
    uint8_t RF_D = OPUS_BF_RESCAN_DST;
    uint8_t RF_B = OPUS_BF_RESCAN_SRC | OPUS_BF_RESCAN_DST;

    /* Bank 1: Classic Directory Opus 4 File Operations (default active bank) */
    set_def_btn(app, 0,  "Copy",    OPUS_ACT_BUILTIN, 2, RF_D, "COPY");
    set_def_btn(app, 1,  "Move",    OPUS_ACT_BUILTIN, 2, RF_B, "MOVE");
    set_def_btn(app, 2,  "Rename",  OPUS_ACT_BUILTIN, 0, RF_S, "RENAME");
    set_def_btn(app, 3,  "Clone",   OPUS_ACT_BUILTIN, 0, RF_S, "CLONE");
    set_def_btn(app, 4,  "MakeDir", OPUS_ACT_BUILTIN, 3, RF_S, "MKDIR");
    set_def_btn(app, 5,  "Delete",  OPUS_ACT_BUILTIN, 5, RF_S | OPUS_BF_CONFIRM, "DELETE");
    set_def_btn(app, 6,  "GetSize", OPUS_ACT_BUILTIN, 1, 0,    "GETSIZE");
    set_def_btn(app, 7,  "Info",    OPUS_ACT_BUILTIN, 1, 0,    "INFO");

    set_def_btn(app, 8,  "Read",    OPUS_ACT_BUILTIN, 1, 0,    "READ");
    set_def_btn(app, 9,  "Hex",     OPUS_ACT_BUILTIN, 1, 0,    "HEX");
    set_def_btn(app, 10, "Edit",    OPUS_ACT_APP,     3, OPUS_BF_BG, "/usr/bin/memacs {f}");
    set_def_btn(app, 11, "Zip",     OPUS_ACT_BUILTIN, 4, RF_D, "ZIP");
    set_def_btn(app, 12, "LHA",     OPUS_ACT_BUILTIN, 4, RF_D, "LHA");
    set_def_btn(app, 13, "Extract", OPUS_ACT_BUILTIN, 4, RF_D, "EXTRACT");
    set_def_btn(app, 14, "Protect", OPUS_ACT_BUILTIN, 6, RF_S, "PROTECT");
    set_def_btn(app, 15, "Shell",   OPUS_ACT_BUILTIN, 7, RF_S, "SHELL");

    /* Bank 2: Selection, Panes, Apps, Shell & ARexx Examples */
    set_def_btn(app, 16, "All",      OPUS_ACT_BUILTIN, 0, 0,    "ALL");
    set_def_btn(app, 17, "None",     OPUS_ACT_BUILTIN, 7, 0,    "NONE");
    set_def_btn(app, 18, "Invert",   OPUS_ACT_BUILTIN, 7, 0,    "INVERT");
    set_def_btn(app, 19, "Swap",     OPUS_ACT_BUILTIN, 2, 0,    "SWAP");
    set_def_btn(app, 20, "Src=Dst",  OPUS_ACT_BUILTIN, 2, 0,    "CLONEPANE");
    set_def_btn(app, 21, "OpenWB",   OPUS_ACT_BUILTIN, 1, 0,    "OPENWB");
    set_def_btn(app, 22, "Web",      OPUS_ACT_APP,     2, OPUS_BF_BG, "/usr/bin/amigaweb file://{f}");
    set_def_btn(app, 23, "PDF",      OPUS_ACT_APP,     4, OPUS_BF_BG, "/usr/bin/amigapdf {f}");

    set_def_btn(app, 24, "GitHub",   OPUS_ACT_APP,     6, OPUS_BF_BG, "/usr/bin/amigithub");
    set_def_btn(app, 25, "AiXAsm",   OPUS_ACT_APP,     6, OPUS_BF_BG, "/usr/bin/aixasm {f}");
    set_def_btn(app, 26, "Find",     OPUS_ACT_BUILTIN, 1, 0,    "FIND");
    set_def_btn(app, 27, "Touch",    OPUS_ACT_BUILTIN, 3, RF_S, "TOUCH");
    set_def_btn(app, 28, "ArcList",  OPUS_ACT_SHELL,   4, 0,    "/usr/bin/aixpacker l {f}");
    set_def_btn(app, 29, "DiskFree", OPUS_ACT_SHELL,   1, 0,    "df -h {s}");
    set_def_btn(app, 30, "RxWBInfo", OPUS_ACT_AREXX,   6, 0,    "ADDRESS REXX; 'SAY \"AmI x64 Opus ARexx OK\"'");
    set_def_btn(app, 31, "EditBtn",  OPUS_ACT_BUILTIN, 4, 0,    "EDITMODE");

    /* Banks 3 & 4: Customizable User Banks */
    for (int i = 32; i < OPUS_BANK_TOTAL; i++) {
        char lbl[20];
        snprintf(lbl, sizeof(lbl), "User %d", i - 31);
        set_def_btn(app, i, lbl, OPUS_ACT_SHELL, 7, RF_S, "");
    }
    app->cfg_dirty = 0;
}

/* ==================== Config Load / Save (ENVARC: / ENV:) ==================== */
static void sanitize_field(char *s) {
    for (; *s; s++) if (*s == '\t' || *s == '\n' || *s == '\r') *s = ' ';
}

int opus_save_config(opus_app_t *app, int save_envarc) {
    mkdir_p(OPUS_ENV_DIR);
    if (save_envarc) mkdir_p(OPUS_ENVARC_DIR);
    const char *paths[2] = { OPUS_ENV_CFG, save_envarc ? OPUS_ENVARC_CFG : NULL };
    int ok = 0;
    for (int pi = 0; pi < 2; pi++) {
        if (!paths[pi]) continue;
        FILE *fp = fopen(paths[pi], "w");
        if (!fp) continue;
        fprintf(fp, "# AmI x64 Opus Button Bank & Pane Configuration v1\n");
        fprintf(fp, "LEFT\t%s\n", app->pane[0].path);
        fprintf(fp, "RIGHT\t%s\n", app->pane[1].path);
        fprintf(fp, "BANK\t%d\n", app->bank_page);
        for (int i = 0; i < OPUS_BANK_TOTAL; i++) {
            opus_btn_t b = app->btns[i];
            sanitize_field(b.label);
            sanitize_field(b.cmd);
            fprintf(fp, "BTN\t%d\t%d\t%d\t%u\t%s\t%s\n",
                    i, (int)b.type, (int)b.color_idx, (unsigned)b.flags, b.label, b.cmd);
        }
        fclose(fp);
        ok++;
    }
    if (ok > 0) {
        app->cfg_dirty = 0;
        opus_set_status(app, COL_OK, "Saved button bank to %s",
                        save_envarc ? "ENV: & ENVARC:Sys/aixopus.cfg" : "ENV:Sys/aixopus.cfg");
        return 0;
    }
    opus_set_status(app, COL_ERR, "Failed to save configuration!");
    return -1;
}

int opus_load_config(opus_app_t *app) {
    FILE *fp = fopen(OPUS_ENV_CFG, "r");
    if (!fp) fp = fopen(OPUS_ENVARC_CFG, "r");
    if (!fp) return -1;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
        if (!line[0] || line[0] == '#') continue;
        if (strncmp(line, "LEFT\t", 5) == 0) {
            opus_pane_set_path(&app->pane[0], line + 5, 1);
        } else if (strncmp(line, "RIGHT\t", 6) == 0) {
            opus_pane_set_path(&app->pane[1], line + 6, 1);
        } else if (strncmp(line, "BANK\t", 5) == 0) {
            int bp = atoi(line + 5);
            if (bp >= 0 && bp < OPUS_BANK_PAGES) app->bank_page = bp;
        } else if (strncmp(line, "BTN\t", 4) == 0) {
            char *p = line + 4;
            char *f[6] = { 0 };
            int nf = 0;
            f[nf++] = p;
            while (*p && nf < 6) {
                if (*p == '\t') { *p = '\0'; f[nf++] = p + 1; }
                p++;
            }
            if (nf >= 5) {
                int idx = atoi(f[0]);
                if (idx >= 0 && idx < OPUS_BANK_TOTAL) {
                    app->btns[idx].type = (uint8_t)(atoi(f[1]) & 3);
                    app->btns[idx].color_idx = (uint8_t)(atoi(f[2]) % OPUS_SWATCH_CNT);
                    app->btns[idx].flags = (uint8_t)atoi(f[3]);
                    snprintf(app->btns[idx].label, sizeof(app->btns[idx].label), "%s", f[4]);
                    snprintf(app->btns[idx].cmd, sizeof(app->btns[idx].cmd), "%s", (nf >= 6) ? f[5] : "");
                }
            }
        }
    }
    fclose(fp);
    app->cfg_dirty = 0;
    return 0;
}

/* ==================== Recursive File Helpers ==================== */
static int copy_file_single(const char *src, const char *dst) {
    struct stat st;
    if (stat(src, &st) != 0) return -1;
    int fi = open(src, O_RDONLY);
    if (fi < 0) return -1;
    int fo = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
    if (fo < 0) { close(fi); return -1; }
    uint8_t buf[16384];
    ssize_t n;
    int err = 0;
    while ((n = read(fi, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(fo, buf + off, (size_t)(n - off));
            if (w <= 0) { err = -1; break; }
            off += w;
        }
        if (err) break;
    }
    if (n < 0) err = -1;
    close(fi);
    close(fo);
    return err;
}

static int copy_recursive(const char *src, const char *dst, int *files_ok) {
    struct stat st;
    if (lstat(src, &st) != 0) return -1;
    if (S_ISDIR(st.st_mode)) {
        (void)mkdir(dst, (st.st_mode & 0777) | 0700);
        DIR *d = opendir(src);
        if (!d) return -1;
        struct dirent *de;
        int rc = 0;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            char sp[OPUS_MAX_PATH], dp[OPUS_MAX_PATH];
            opus_join_path(src, de->d_name, sp, sizeof(sp));
            opus_join_path(dst, de->d_name, dp, sizeof(dp));
            if (copy_recursive(sp, dp, files_ok) != 0) rc = -1;
        }
        closedir(d);
        return rc;
    }
    if (copy_file_single(src, dst) == 0) { (*files_ok)++; return 0; }
    return -1;
}

static int remove_recursive(const char *path, int *removed) {
    struct stat st;
    if (lstat(path, &st) != 0) return -1;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (!d) return -1;
        struct dirent *de;
        int rc = 0;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            char cp[OPUS_MAX_PATH];
            opus_join_path(path, de->d_name, cp, sizeof(cp));
            if (remove_recursive(cp, removed) != 0) rc = -1;
        }
        closedir(d);
        if (rmdir(path) == 0) { (*removed)++; return rc; }
        return -1;
    }
    if (unlink(path) == 0) { (*removed)++; return 0; }
    return -1;
}

static void sum_recursive(const char *path, uint64_t *bytes, int *files, int *dirs) {
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        (*dirs)++;
        DIR *d = opendir(path);
        if (!d) return;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
            char cp[OPUS_MAX_PATH];
            opus_join_path(path, de->d_name, cp, sizeof(cp));
            sum_recursive(cp, bytes, files, dirs);
        }
        closedir(d);
    } else {
        (*files)++;
        *bytes += (uint64_t)st.st_size;
    }
}

static void find_recursive(const char *dir, const char *pat, int depth, int *hits, char *first_hit, size_t fcap) {
    if (depth > 6 || *hits >= 100) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char cp[OPUS_MAX_PATH];
        opus_join_path(dir, de->d_name, cp, sizeof(cp));
        if (fnmatch(pat, de->d_name, FNM_CASEFOLD) == 0) {
            if (*hits == 0 && first_hit) snprintf(first_hit, fcap, "%s", cp);
            (*hits)++;
        }
        struct stat st;
        if (lstat(cp, &st) == 0 && S_ISDIR(st.st_mode)) {
            find_recursive(cp, pat, depth + 1, hits, first_hit, fcap);
        }
    }
    closedir(d);
}

/* ==================== Built-in File Operations ==================== */
static int get_target_indices(const opus_pane_t *p, int *idxs, int max_n) {
    int n = 0;
    for (int i = 0; i < p->count && n < max_n; i++) {
        if (p->entries[i].selected) idxs[n++] = i;
    }
    if (n == 0 && p->cursor >= 0 && p->cursor < p->count) {
        idxs[n++] = p->cursor;
    }
    return n;
}

int opus_op_copy(opus_app_t *app, const char *dest_override_name) {
    opus_pane_t *src = &app->pane[app->active];
    opus_pane_t *dst = &app->pane[1 - app->active];
    int idxs[256];
    int n = get_target_indices(src, idxs, 256);
    if (n == 0) { opus_set_status(app, COL_WARN, "Copy: nothing selected"); return -1; }
    int ok = 0, fail = 0;
    for (int i = 0; i < n; i++) {
        const opus_entry_t *e = &src->entries[idxs[i]];
        char sp[OPUS_MAX_PATH], dp[OPUS_MAX_PATH];
        opus_join_path(src->path, e->name, sp, sizeof(sp));
        opus_join_path(dst->path, (n == 1 && dest_override_name && dest_override_name[0]) ? dest_override_name : e->name, dp, sizeof(dp));
        if (strcmp(sp, dp) == 0) {
            char alt[OPUS_MAX_NAME + 8];
            snprintf(alt, sizeof(alt), "%s.copy", e->name);
            opus_join_path(dst->path, alt, dp, sizeof(dp));
        }
        int files = 0;
        if (copy_recursive(sp, dp, &files) == 0) ok++; else fail++;
    }
    opus_pane_rescan(dst);
    opus_set_status(app, fail ? COL_WARN : COL_OK, "Copied %d item(s)%s -> %s",
                    ok, fail ? " (some failed)" : "", dst->path);
    return fail ? -1 : 0;
}

int opus_op_move(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    opus_pane_t *dst = &app->pane[1 - app->active];
    if (strcmp(src->path, dst->path) == 0) {
        opus_set_status(app, COL_WARN, "Move: source and destination are identical");
        return -1;
    }
    int idxs[256];
    int n = get_target_indices(src, idxs, 256);
    if (n == 0) { opus_set_status(app, COL_WARN, "Move: nothing selected"); return -1; }
    int ok = 0, fail = 0;
    for (int i = 0; i < n; i++) {
        const opus_entry_t *e = &src->entries[idxs[i]];
        char sp[OPUS_MAX_PATH], dp[OPUS_MAX_PATH];
        opus_join_path(src->path, e->name, sp, sizeof(sp));
        opus_join_path(dst->path, e->name, dp, sizeof(dp));
        if (rename(sp, dp) == 0) { ok++; continue; }
        int files = 0, rem = 0;
        if (copy_recursive(sp, dp, &files) == 0 && remove_recursive(sp, &rem) == 0) ok++;
        else fail++;
    }
    opus_pane_rescan(src);
    opus_pane_rescan(dst);
    opus_set_status(app, fail ? COL_WARN : COL_OK, "Moved %d item(s)%s -> %s",
                    ok, fail ? " (some failed)" : "", dst->path);
    return fail ? -1 : 0;
}

int opus_op_clone(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0) { opus_set_status(app, COL_WARN, "Clone: nothing selected"); return -1; }
    const opus_entry_t *e = &src->entries[idx];
    char sp[OPUS_MAX_PATH], dp[OPUS_MAX_PATH], nm[OPUS_MAX_NAME + 16];
    opus_join_path(src->path, e->name, sp, sizeof(sp));
    snprintf(nm, sizeof(nm), "%s.copy", e->name);
    opus_join_path(src->path, nm, dp, sizeof(dp));
    int files = 0;
    if (copy_recursive(sp, dp, &files) == 0) {
        opus_pane_rescan(src);
        opus_set_status(app, COL_OK, "Cloned %s -> %s", e->name, nm);
        return 0;
    }
    opus_set_status(app, COL_ERR, "Clone failed: %s", strerror(errno));
    return -1;
}

int opus_op_rename(opus_app_t *app, const char *new_name) {
    opus_pane_t *src = &app->pane[app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0 || !new_name || !new_name[0]) return -1;
    char sp[OPUS_MAX_PATH], dp[OPUS_MAX_PATH];
    opus_join_path(src->path, src->entries[idx].name, sp, sizeof(sp));
    opus_join_path(src->path, new_name, dp, sizeof(dp));
    if (rename(sp, dp) == 0) {
        opus_pane_rescan(src);
        opus_set_status(app, COL_OK, "Renamed -> %s", new_name);
        return 0;
    }
    opus_set_status(app, COL_ERR, "Rename failed: %s", strerror(errno));
    return -1;
}

int opus_op_mkdir(opus_app_t *app, const char *name) {
    if (!name || !name[0]) return -1;
    opus_pane_t *src = &app->pane[app->active];
    char dp[OPUS_MAX_PATH];
    opus_join_path(src->path, name, dp, sizeof(dp));
    if (mkdir(dp, 0755) == 0) {
        opus_pane_rescan(src);
        opus_set_status(app, COL_OK, "Created drawer '%s'", name);
        return 0;
    }
    opus_set_status(app, COL_ERR, "MakeDir failed: %s", strerror(errno));
    return -1;
}

int opus_op_delete(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    int idxs[256];
    int n = get_target_indices(src, idxs, 256);
    if (n == 0) { opus_set_status(app, COL_WARN, "Delete: nothing selected"); return -1; }
    int ok = 0, fail = 0;
    for (int i = 0; i < n; i++) {
        char sp[OPUS_MAX_PATH];
        opus_join_path(src->path, src->entries[idxs[i]].name, sp, sizeof(sp));
        int rem = 0;
        if (remove_recursive(sp, &rem) == 0) ok++; else fail++;
    }
    opus_pane_rescan(src);
    if (strcmp(app->pane[1 - app->active].path, src->path) == 0) {
        opus_pane_rescan(&app->pane[1 - app->active]);
    }
    opus_set_status(app, fail ? COL_WARN : COL_OK, "Deleted %d item(s)%s",
                    ok, fail ? " (some failed)" : "");
    return fail ? -1 : 0;
}

int opus_op_getsize(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    int idxs[256];
    int n = get_target_indices(src, idxs, 256);
    if (n == 0) { opus_set_status(app, COL_WARN, "GetSize: nothing selected"); return -1; }
    uint64_t total = 0; int files = 0, dirs = 0;
    for (int i = 0; i < n; i++) {
        char sp[OPUS_MAX_PATH];
        opus_join_path(src->path, src->entries[idxs[i]].name, sp, sizeof(sp));
        sum_recursive(sp, &total, &files, &dirs);
    }
    char szs[32];
    opus_fmt_size(total, szs, sizeof(szs));
    opus_set_status(app, COL_TEXT_DIR, "Size: %lu B (%s) in %d file(s), %d dir(s)",
                    (unsigned long)total, szs, files, dirs);
    return 0;
}

int opus_op_touch(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0) return -1;
    char sp[OPUS_MAX_PATH];
    opus_join_path(src->path, src->entries[idx].name, sp, sizeof(sp));
    int fd = open(sp, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { close(fd); opus_pane_rescan(src); opus_set_status(app, COL_OK, "Touched %s", src->entries[idx].name); return 0; }
    opus_set_status(app, COL_ERR, "Touch failed: %s", strerror(errno));
    return -1;
}

int opus_op_archive(opus_app_t *app, const char *fmt, const char *arc_name) {
    opus_pane_t *src = &app->pane[app->active];
    opus_pane_t *dst = &app->pane[1 - app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0 || !arc_name || !arc_name[0]) return -1;
    char ap[OPUS_MAX_PATH], cmd[768];
    opus_join_path(dst->path, arc_name, ap, sizeof(ap));
    snprintf(cmd, sizeof(cmd), "cd '%s' && /usr/bin/aixpacker a '%s' '%s'",
             src->path, ap, src->entries[idx].name);
    int rc = opus_exec_shell(app, cmd, 0);
    opus_pane_rescan(dst);
    opus_set_status(app, rc == 0 ? COL_OK : COL_WARN,
                    "Archive %s (%s) rc=%d", arc_name, fmt ? fmt : "arc", rc);
    return rc;
}

int opus_op_extract(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    opus_pane_t *dst = &app->pane[1 - app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0) { opus_set_status(app, COL_WARN, "Extract: select an archive"); return -1; }
    char sp[OPUS_MAX_PATH], cmd[768];
    opus_join_path(src->path, src->entries[idx].name, sp, sizeof(sp));
    snprintf(cmd, sizeof(cmd), "/usr/bin/aixpacker x '%s' -o '%s'", sp, dst->path);
    int rc = opus_exec_shell(app, cmd, 0);
    opus_pane_rescan(dst);
    opus_set_status(app, rc == 0 ? COL_OK : COL_WARN,
                    "Extract %s -> %s (rc=%d)", src->entries[idx].name, dst->path, rc);
    return rc;
}

int opus_op_find(opus_app_t *app, const char *pat) {
    if (!pat || !pat[0]) return -1;
    opus_pane_t *src = &app->pane[app->active];
    int hits = 0;
    char first_hit[OPUS_MAX_PATH] = { 0 };
    find_recursive(src->path, pat, 0, &hits, first_hit, sizeof(first_hit));
    if (hits > 0 && first_hit[0]) {
        opus_set_status(app, COL_OK, "Found %d match(es): %s", hits, first_hit);
    } else {
        opus_set_status(app, COL_WARN, "No matches for '%s'", pat);
    }
    return 0;
}

int opus_op_info(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0) { opus_set_status(app, COL_WARN, "Info: nothing selected"); return -1; }
    const opus_entry_t *e = &src->entries[idx];
    char sp[OPUS_MAX_PATH], szs[32], ms[16], ds[24];
    opus_join_path(src->path, e->name, sp, sizeof(sp));
    opus_fmt_size(e->size, szs, sizeof(szs));
    opus_fmt_mode(e->mode, e->is_dir, ms, sizeof(ms));
    opus_fmt_date(e->mtime, ds, sizeof(ds));

    amiga_dt_info_t dti;
    memset(&dti, 0, sizeof(dti));
    int has_dt = (!e->is_dir && amiga_dt_probe(sp, &dti) == 0);

    free(app->view_buf);
    app->view_buf = (char *)malloc(2048);
    if (!app->view_buf) return -1;
    int n = snprintf(app->view_buf, 2048,
        "File Information\n"
        "========================================\n"
        "Name      : %s\n"
        "Path      : %s\n"
        "Type      : %s%s\n"
        "Size      : %lu bytes (%s)\n"
        "Protect   : %s (octal %04o)\n"
        "Modified  : %s\n\n",
        e->name, sp, e->is_dir ? "Drawer / Directory" : "File",
        e->is_link ? " (symlink)" : "",
        (unsigned long)e->size, szs, ms, (unsigned)(e->mode & 07777U), ds);
    if (has_dt && n < 1800) {
        char gid[5];
        gid[0] = (char)((dti.group_id >> 24) & 0xFF);
        gid[1] = (char)((dti.group_id >> 16) & 0xFF);
        gid[2] = (char)((dti.group_id >> 8) & 0xFF);
        gid[3] = (char)(dti.group_id & 0xFF);
        gid[4] = '\0';
        n += snprintf(app->view_buf + n, (size_t)(2048 - n),
            "DataTypes v47.4 Identification\n"
            "----------------------------------------\n"
            "Class     : %s\n"
            "Group ID  : %s (0x%08lX)\n"
            "Geometry  : %u x %u (%u frame(s))\n"
            "Audio PCM : %u Hz (%u bytes)\n"
            "Archive   : %u entry(s)\n",
            dti.base_name[0] ? dti.base_name : "binary",
            gid, (unsigned long)dti.group_id,
            (unsigned)dti.w, (unsigned)dti.h, (unsigned)dti.frames,
            (unsigned)dti.pcm_rate, (unsigned)dti.pcm_len,
            (unsigned)dti.arc_count);
    }
    app->view_len = (size_t)n;
    app->view_hex = 0;
    app->view_scroll = 0;
    snprintf(app->view_path, sizeof(app->view_path), "%s", sp);
    snprintf(app->view_info, sizeof(app->view_info), "Info: %s", e->name);
    app->modal = MODAL_VIEWER;
    app->needs_redraw = 1;
    return 0;
}

int opus_op_open_viewer(opus_app_t *app, int hex_mode) {
    opus_pane_t *src = &app->pane[app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0 || src->entries[idx].is_dir) {
        opus_set_status(app, COL_WARN, "View: select a file");
        return -1;
    }
    char sp[OPUS_MAX_PATH];
    opus_join_path(src->path, src->entries[idx].name, sp, sizeof(sp));
    FILE *fp = fopen(sp, "rb");
    if (!fp) { opus_set_status(app, COL_ERR, "Cannot open %s", sp); return -1; }
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    if (fsz < 0) fsz = 0;
    size_t cap = (size_t)fsz;
    if (cap > 65536U) cap = 65536U;
    fseek(fp, 0, SEEK_SET);
    free(app->view_buf);
    app->view_buf = (char *)malloc(cap + 1U);
    if (!app->view_buf) { fclose(fp); return -1; }
    app->view_len = fread(app->view_buf, 1, cap, fp);
    app->view_buf[app->view_len] = '\0';
    fclose(fp);
    app->view_hex = hex_mode;
    app->view_scroll = 0;
    snprintf(app->view_path, sizeof(app->view_path), "%s", sp);
    snprintf(app->view_info, sizeof(app->view_info), "%s | %lu B%s",
             src->entries[idx].name, (unsigned long)fsz, fsz > 65536L ? " (first 64K)" : "");
    app->modal = MODAL_VIEWER;
    app->needs_redraw = 1;
    return 0;
}

int opus_op_open_selected(opus_app_t *app) {
    opus_pane_t *src = &app->pane[app->active];
    int idx = opus_pane_first_sel(src);
    if (idx < 0) return -1;
    const opus_entry_t *e = &src->entries[idx];
    char sp[OPUS_MAX_PATH];
    opus_join_path(src->path, e->name, sp, sizeof(sp));
    if (e->is_dir) {
        opus_pane_set_path(src, sp, 1);
        opus_set_status(app, COL_TEXT, "%s (%d items)", src->path, src->count);
        return 0;
    }
    if (is_archive_ext(e->name)) {
        return opus_op_extract(app);
    }
    if (amiga_wb_open_file(sp) == 0) {
        opus_set_status(app, COL_OK, "Opened %s", e->name);
        return 0;
    }
    return opus_op_open_viewer(app, 0);
}

/* ==================== Placeholder Expansion & Command Runners ==================== */
static void append_quoted(char *dst, size_t cap, size_t *pos, const char *s) {
    if (*pos + 2 >= cap) return;
    dst[(*pos)++] = '\'';
    for (; *s && *pos + 5 < cap; s++) {
        if (*s == '\'') {
            dst[(*pos)++] = '\''; dst[(*pos)++] = '\\';
            dst[(*pos)++] = '\''; dst[(*pos)++] = '\'';
        } else {
            dst[(*pos)++] = *s;
        }
    }
    dst[(*pos)++] = '\'';
    dst[*pos] = '\0';
}

static void append_str(char *dst, size_t cap, size_t *pos, const char *s) {
    for (; *s && *pos + 1 < cap; s++) dst[(*pos)++] = *s;
    dst[*pos] = '\0';
}

void opus_expand_cmd(const opus_app_t *app, const char *tpl, char *out, size_t cap) {
    if (!tpl || cap == 0) { if (cap > 0) out[0] = '\0'; return; }
    const opus_pane_t *src = &app->pane[app->active];
    const opus_pane_t *dst = &app->pane[1 - app->active];
    int first = opus_pane_first_sel(src);
    char first_full[OPUS_MAX_PATH] = { 0 };
    const char *first_name = "";
    if (first >= 0) {
        first_name = src->entries[first].name;
        opus_join_path(src->path, first_name, first_full, sizeof(first_full));
    }
    size_t pos = 0;
    out[0] = '\0';
    for (const char *p = tpl; *p && pos + 1 < cap; p++) {
        if (p[0] == '{' && p[2] == '}') {
            char tok = p[1];
            if (tok == 'f') {
                if (first_full[0]) append_quoted(out, cap, &pos, first_full);
                p += 2; continue;
            } else if (tok == 'u') {
                append_str(out, cap, &pos, first_full);
                p += 2; continue;
            } else if (tok == 'n') {
                append_str(out, cap, &pos, first_name);
                p += 2; continue;
            } else if (tok == 's') {
                append_quoted(out, cap, &pos, src->path);
                p += 2; continue;
            } else if (tok == 'd') {
                append_quoted(out, cap, &pos, dst->path);
                p += 2; continue;
            } else if (tok == 'F') {
                int idxs[64];
                int n = get_target_indices(src, idxs, 64);
                for (int i = 0; i < n; i++) {
                    if (i > 0) append_str(out, cap, &pos, " ");
                    char fp[OPUS_MAX_PATH];
                    opus_join_path(src->path, src->entries[idxs[i]].name, fp, sizeof(fp));
                    append_quoted(out, cap, &pos, fp);
                }
                p += 2; continue;
            }
        }
        out[pos++] = *p;
        out[pos] = '\0';
    }
}

int opus_exec_shell(opus_app_t *app, const char *cmd, int bg) {
    if (!cmd || !cmd[0]) return -1;
    char full[1024];
    if (bg) {
        snprintf(full, sizeof(full), "(cd '%s' && %s) >/tmp/aixopus_cmd.log 2>&1 &",
                 app->pane[app->active].path, cmd);
    } else {
        snprintf(full, sizeof(full), "cd '%s' && %s >/tmp/aixopus_cmd.log 2>&1",
                 app->pane[app->active].path, cmd);
    }
    int rc = system(full);
    if (!bg) {
        FILE *fp = fopen("/tmp/aixopus_cmd.log", "r");
        if (fp) {
            char line[160] = { 0 };
            if (fgets(line, sizeof(line), fp)) {
                size_t l = strlen(line);
                while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
                if (line[0]) {
                    opus_set_status(app, rc == 0 ? COL_OK : COL_WARN, "%s", line);
                }
            }
            fclose(fp);
        }
    } else {
        opus_set_status(app, COL_OK, "Launched in background: %.72s", cmd);
    }
    return rc;
}

int opus_exec_arexx(opus_app_t *app, const char *cmd) {
    if (!cmd || !cmd[0]) return -1;
    char res[256] = { 0 };
    int is_file = (cmd[0] == '/' || strstr(cmd, ".rexx") != NULL || strstr(cmd, ".rx") != NULL);
    int rc = amiga_rexx_exec(cmd, is_file ? 1 : 0, "", res, sizeof(res));
    if (rc == 0) {
        opus_set_status(app, COL_OK, "ARexx OK: %s", res[0] ? res : cmd);
    } else {
        opus_set_status(app, COL_WARN, "ARexx rc=%d: %s", rc, res[0] ? res : cmd);
    }
    return rc;
}

int opus_exec_app(opus_app_t *app, const char *cmd_tpl, int bg) {
    if (!cmd_tpl || !cmd_tpl[0]) return -1;
    char expanded[768];
    int has_tok = (strstr(cmd_tpl, "{f}") || strstr(cmd_tpl, "{F}") || strstr(cmd_tpl, "{u}"));
    opus_expand_cmd(app, cmd_tpl, expanded, sizeof(expanded));
    /* If bare app path with no placeholder and something selected, pass selected file/folder! */
    if (!has_tok && !strchr(cmd_tpl, ' ')) {
        const opus_pane_t *src = &app->pane[app->active];
        int idx = opus_pane_first_sel(src);
        if (idx >= 0) {
            char sp[OPUS_MAX_PATH];
            opus_join_path(src->path, src->entries[idx].name, sp, sizeof(sp));
            size_t el = strlen(expanded);
            snprintf(expanded + el, sizeof(expanded) - el, " '%s'", sp);
        }
    }
    return opus_exec_shell(app, expanded, bg);
}

int opus_exec_builtin(opus_app_t *app, const char *cmd) {
    if (!cmd || !cmd[0]) return -1;
    opus_pane_t *src = &app->pane[app->active];
    opus_pane_t *dst = &app->pane[1 - app->active];
    if (strcasecmp(cmd, "COPY") == 0) return opus_op_copy(app, NULL);
    if (strcasecmp(cmd, "MOVE") == 0) return opus_op_move(app);
    if (strcasecmp(cmd, "CLONE") == 0) return opus_op_clone(app);
    if (strcasecmp(cmd, "DELETE") == 0) return opus_op_delete(app);
    if (strcasecmp(cmd, "GETSIZE") == 0) return opus_op_getsize(app);
    if (strcasecmp(cmd, "INFO") == 0) return opus_op_info(app);
    if (strcasecmp(cmd, "READ") == 0 || strcasecmp(cmd, "VIEW") == 0) return opus_op_open_viewer(app, 0);
    if (strcasecmp(cmd, "HEX") == 0) return opus_op_open_viewer(app, 1);
    if (strcasecmp(cmd, "EXTRACT") == 0) return opus_op_extract(app);
    if (strcasecmp(cmd, "TOUCH") == 0) return opus_op_touch(app);
    if (strcasecmp(cmd, "PROTECT") == 0) { opus_open_protect(app); return 0; }
    if (strcasecmp(cmd, "MKDIR") == 0) { opus_open_prompt(app, PRM_MKDIR, "Make Directory", "New drawer name:", "NewDrawer"); return 0; }
    if (strcasecmp(cmd, "RENAME") == 0) {
        int i = opus_pane_first_sel(src);
        opus_open_prompt(app, PRM_RENAME, "Rename Entry", "New name:", i >= 0 ? src->entries[i].name : "");
        return 0;
    }
    if (strcasecmp(cmd, "COPYAS") == 0) {
        int i = opus_pane_first_sel(src);
        opus_open_prompt(app, PRM_COPY_AS, "Copy As", "Destination filename:", i >= 0 ? src->entries[i].name : "");
        return 0;
    }
    if (strcasecmp(cmd, "ZIP") == 0) {
        int i = opus_pane_first_sel(src);
        char defn[OPUS_MAX_NAME + 8];
        snprintf(defn, sizeof(defn), "%s.zip", i >= 0 ? src->entries[i].name : "archive");
        opus_open_prompt(app, PRM_ARCHIVE_ZIP, "Create ZIP Archive (AmI x64 Packer)", "Archive name:", defn);
        return 0;
    }
    if (strcasecmp(cmd, "LHA") == 0) {
        int i = opus_pane_first_sel(src);
        char defn[OPUS_MAX_NAME + 8];
        snprintf(defn, sizeof(defn), "%s.lha", i >= 0 ? src->entries[i].name : "archive");
        opus_open_prompt(app, PRM_ARCHIVE_LHA, "Create LHA Archive (AmI x64 Packer)", "Archive name:", defn);
        return 0;
    }
    if (strcasecmp(cmd, "FIND") == 0) { opus_open_prompt(app, PRM_FIND, "Find Files", "Filename pattern (glob):", "*.c"); return 0; }
    if (strcasecmp(cmd, "SHELL") == 0) { opus_open_prompt(app, PRM_SHELL_CMD, "Run Shell Command", "Command ({f} {F} {n} {s} {d}):", "ls -l {s}"); return 0; }
    if (strcasecmp(cmd, "AREXX") == 0) { opus_open_prompt(app, PRM_AREXX_CMD, "Run ARexx Script/Command", "ARexx command or .rexx path:", ""); return 0; }
    if (strcasecmp(cmd, "ALL") == 0) { opus_pane_select_all(src, 1); opus_set_status(app, COL_TEXT, "Selected all (%d)", src->sel_count); return 0; }
    if (strcasecmp(cmd, "NONE") == 0) { opus_pane_select_all(src, 0); opus_set_status(app, COL_TEXT, "Cleared selection"); return 0; }
    if (strcasecmp(cmd, "INVERT") == 0) { opus_pane_select_all(src, 2); opus_set_status(app, COL_TEXT, "Inverted selection (%d)", src->sel_count); return 0; }
    if (strcasecmp(cmd, "SWAP") == 0) {
        char a[OPUS_MAX_PATH], b[OPUS_MAX_PATH];
        snprintf(a, sizeof(a), "%s", app->pane[0].path);
        snprintf(b, sizeof(b), "%s", app->pane[1].path);
        opus_pane_set_path(&app->pane[0], b, 1);
        opus_pane_set_path(&app->pane[1], a, 1);
        opus_set_status(app, COL_TEXT, "Swapped Left/Right panes");
        return 0;
    }
    if (strcasecmp(cmd, "CLONEPANE") == 0) {
        opus_pane_set_path(dst, src->path, 1);
        opus_set_status(app, COL_TEXT, "Destination set to %s", src->path);
        return 0;
    }
    if (strcasecmp(cmd, "PARENT") == 0) { opus_pane_parent(src); opus_set_status(app, COL_TEXT, "%s", src->path); return 0; }
    if (strcasecmp(cmd, "RESCAN") == 0) { opus_pane_rescan(&app->pane[0]); opus_pane_rescan(&app->pane[1]); opus_set_status(app, COL_OK, "Rescanned both panes"); return 0; }
    if (strcasecmp(cmd, "OPENWB") == 0) {
        amiga_wb_open_drawer(src->path);
        opus_set_status(app, COL_OK, "Opened Workbench drawer %s", src->path);
        return 0;
    }
    if (strcasecmp(cmd, "EDITMODE") == 0) {
        app->edit_bank_mode = !app->edit_bank_mode;
        opus_set_status(app, app->edit_bank_mode ? COL_WARN : COL_TEXT,
                        app->edit_bank_mode ? "Button EDIT mode ON: click any bank button to edit" : "Button EDIT mode OFF");
        return 0;
    }
    opus_set_status(app, COL_WARN, "Unknown builtin command: %s", cmd);
    return -1;
}

int opus_exec_button(opus_app_t *app, int btn_idx, int skip_confirm) {
    if (btn_idx < 0 || btn_idx >= OPUS_BANK_TOTAL) return -1;
    const opus_btn_t *b = &app->btns[btn_idx];
    if (!b->cmd[0]) {
        opus_open_btn_editor(app, btn_idx);
        return 0;
    }
    if ((b->flags & OPUS_BF_CONFIRM) && !skip_confirm) {
        char msg[128];
        if (strcasecmp(b->cmd, "DELETE") == 0) {
            const opus_pane_t *src = &app->pane[app->active];
            int cnt = src->sel_count ? src->sel_count : 1;
            snprintf(msg, sizeof(msg), "Delete %d selected item(s) from %s?", cnt, src->path);
        } else {
            snprintf(msg, sizeof(msg), "Execute button '%s'?", b->label);
        }
        opus_open_confirm(app, CFM_EXEC_BTN, btn_idx, b->label, msg);
        return 0;
    }
    int rc = 0;
    if (b->type == OPUS_ACT_BUILTIN) {
        rc = opus_exec_builtin(app, b->cmd);
    } else if (b->type == OPUS_ACT_SHELL) {
        char exp[768];
        opus_expand_cmd(app, b->cmd, exp, sizeof(exp));
        rc = opus_exec_shell(app, exp, (b->flags & OPUS_BF_BG) ? 1 : 0);
    } else if (b->type == OPUS_ACT_AREXX) {
        char exp[768];
        opus_expand_cmd(app, b->cmd, exp, sizeof(exp));
        rc = opus_exec_arexx(app, exp);
    } else if (b->type == OPUS_ACT_APP) {
        rc = opus_exec_app(app, b->cmd, (b->flags & OPUS_BF_BG) ? 1 : 0);
    }
    if (b->flags & OPUS_BF_RESCAN_SRC) opus_pane_rescan(&app->pane[app->active]);
    if (b->flags & OPUS_BF_RESCAN_DST) opus_pane_rescan(&app->pane[1 - app->active]);
    app->needs_redraw = 1;
    return rc;
}

/* ==================== ARexx Port Command Handler ==================== */
int opus_handle_rexx_cmd(opus_app_t *app, const char *cmd, char *res, size_t res_cap) {
    if (!cmd) return 5;
    while (*cmd == ' ') cmd++;
    if (strncasecmp(cmd, "CDLEFT ", 7) == 0) {
        opus_pane_set_path(&app->pane[0], cmd + 7, 1);
        snprintf(res, res_cap, "%s", app->pane[0].path);
        app->needs_redraw = 1;
        return 0;
    }
    if (strncasecmp(cmd, "CDRIGHT ", 8) == 0) {
        opus_pane_set_path(&app->pane[1], cmd + 8, 1);
        snprintf(res, res_cap, "%s", app->pane[1].path);
        app->needs_redraw = 1;
        return 0;
    }
    if (strcasecmp(cmd, "SWAP") == 0) { opus_exec_builtin(app, "SWAP"); snprintf(res, res_cap, "OK"); return 0; }
    if (strcasecmp(cmd, "RESCAN") == 0) { opus_exec_builtin(app, "RESCAN"); snprintf(res, res_cap, "OK"); return 0; }
    if (strcasecmp(cmd, "COPY") == 0) { int rc = opus_op_copy(app, NULL); snprintf(res, res_cap, "%s", app->status); return rc == 0 ? 0 : 10; }
    if (strcasecmp(cmd, "MOVE") == 0) { int rc = opus_op_move(app); snprintf(res, res_cap, "%s", app->status); return rc == 0 ? 0 : 10; }
    if (strcasecmp(cmd, "DELETE") == 0) { int rc = opus_op_delete(app); snprintf(res, res_cap, "%s", app->status); return rc == 0 ? 0 : 10; }
    if (strncasecmp(cmd, "MKDIR ", 6) == 0) { int rc = opus_op_mkdir(app, cmd + 6); snprintf(res, res_cap, "%s", app->status); return rc == 0 ? 0 : 10; }
    if (strncasecmp(cmd, "SELECT ", 7) == 0) {
        const char *arg = cmd + 7;
        opus_pane_t *p = &app->pane[app->active];
        if (strcasecmp(arg, "ALL") == 0) opus_pane_select_all(p, 1);
        else if (strcasecmp(arg, "NONE") == 0) opus_pane_select_all(p, 0);
        else if (strcasecmp(arg, "INVERT") == 0) opus_pane_select_all(p, 2);
        else opus_pane_select_pattern(p, arg);
        snprintf(res, res_cap, "%d", p->sel_count);
        app->needs_redraw = 1;
        return 0;
    }
    if (strncasecmp(cmd, "BANK ", 5) == 0) {
        int b = atoi(cmd + 5) - 1;
        if (b >= 0 && b < OPUS_BANK_PAGES) app->bank_page = b;
        snprintf(res, res_cap, "%d", app->bank_page + 1);
        app->needs_redraw = 1;
        return 0;
    }
    if (strncasecmp(cmd, "EDITBTN ", 8) == 0) {
        int idx = atoi(cmd + 8);
        if (idx >= 0 && idx < OPUS_BANK_TOTAL) {
            opus_open_btn_editor(app, idx);
            snprintf(res, res_cap, "EDITING %d", idx);
            return 0;
        }
        return 10;
    }
    if (strncasecmp(cmd, "RUNBTN ", 7) == 0) {
        int idx = atoi(cmd + 7);
        int rc = opus_exec_button(app, idx, 1);
        snprintf(res, res_cap, "%s", app->status);
        return rc == 0 ? 0 : 10;
    }
    if (strncasecmp(cmd, "SETBTN ", 7) == 0) {
        /* SETBTN <idx> <type:0-3> <label>|<cmd> */
        int idx = 0, typ = 1;
        char rest[300] = { 0 };
        if (sscanf(cmd + 7, "%d %d %299[^\n]", &idx, &typ, rest) >= 2 && idx >= 0 && idx < OPUS_BANK_TOTAL) {
            char *bar = strchr(rest, '|');
            if (bar) {
                *bar = '\0';
                snprintf(app->btns[idx].label, sizeof(app->btns[idx].label), "%s", rest);
                snprintf(app->btns[idx].cmd, sizeof(app->btns[idx].cmd), "%s", bar + 1);
                app->btns[idx].type = (uint8_t)(typ & 3);
                app->cfg_dirty = 1;
                app->needs_redraw = 1;
                snprintf(res, res_cap, "SET %d", idx);
                return 0;
            }
        }
        return 10;
    }
    if (strcasecmp(cmd, "VIEW") == 0) { opus_op_open_viewer(app, 0); snprintf(res, res_cap, "OK"); return 0; }
    if (strcasecmp(cmd, "INFO") == 0) { opus_op_info(app); snprintf(res, res_cap, "OK"); return 0; }
    if (strcasecmp(cmd, "CLOSEMODAL") == 0) { app->modal = MODAL_NONE; app->needs_redraw = 1; snprintf(res, res_cap, "OK"); return 0; }
    if (strcasecmp(cmd, "SAVE") == 0) { int rc = opus_save_config(app, 1); snprintf(res, res_cap, "%s", app->status); return rc == 0 ? 0 : 10; }
    if (strcasecmp(cmd, "STATUS") == 0) {
        snprintf(res, res_cap, "L=%s(%d) R=%s(%d) BANK=%d ACTIVE=%d SEL=%d",
                 app->pane[0].path, app->pane[0].count,
                 app->pane[1].path, app->pane[1].count,
                 app->bank_page + 1, app->active, app->pane[app->active].sel_count);
        return 0;
    }
    if (strcasecmp(cmd, "QUIT") == 0) { app->running = 0; snprintf(res, res_cap, "BYE"); return 0; }
    snprintf(res, res_cap, "UNKNOWN");
    return 5;
}
