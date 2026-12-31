/* Clean-room AmI x64 Dev 1.0 — Unified GNU & Pascal GUI IDE + Legacy Amiga C/C++ Converter.
 * Features:
 *   - Window-attached menus + top icon toolbar via amiga_wb_win_chrome()
 *   - Toggleable Project Explorer (multi-file .aixproj) + single-file editing
 *   - Syntax highlighting: C, C++, Pascal/BP7, Fortran, Obj-C/C++, Modula-2, Ada, M68k ASM, Makefile, ARexx
 *   - Legacy Amiga C/C++ converter (Lattice, SAS/C, HiSoft, StormC, VBCC, Maxon, older Amiga GCC)
 *   - Bottom tabbed Build Output / Conversion Report console
 *   - ARexx port 'AIXDEV' (OPEN, OPEN_PROJECT, IMPORT, COMPILE, BUILD, RUN, STATUS, QUIT)
 *   - Keeps BP7IDE alongside it (accessible from Tools menu / toolbar)
 */
#define _POSIX_C_SOURCE 200809L
#include "aixdev.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define IDE_W 960
#define IDE_H 640
#define EXPL_W 196
#define CON_H 148
#define STAT_H 24

static uint32_t g_fb[IDE_W * IDE_H];
static aix_project_t g_proj;
static int g_has_proj = 0;
static int g_show_explorer = 1;
static int g_console_tab = 0; /* 0 = Build Output, 1 = Conversion Report */
static int g_sel_file = 0;
static char g_cur_file[256] = "";
static char g_buf[AIX_MAX_BUF];
static int g_buf_len = 0;
static int g_buf_pos = 0;
static int g_buf_sel = -1;

static void aix_move_cur(int npos, int shift) {
    if (npos < 0) npos = 0;
    if (npos > g_buf_len) npos = g_buf_len;
    if (shift) {
        if (g_buf_sel < 0) g_buf_sel = g_buf_pos;
    } else {
        g_buf_sel = -1;
    }
    g_buf_pos = npos;
    if (shift && g_buf_sel == g_buf_pos) g_buf_sel = -1;
}

static void aix_del_sel(void) {
    if (g_buf_sel < 0 || g_buf_sel == g_buf_pos) { g_buf_sel = -1; return; }
    int s = g_buf_sel < g_buf_pos ? g_buf_sel : g_buf_pos;
    int e = g_buf_sel < g_buf_pos ? g_buf_pos : g_buf_sel;
    if (e > g_buf_len) e = g_buf_len;
    memmove(g_buf + s, g_buf + e, (size_t)(g_buf_len - e + 1));
    g_buf_len -= (e - s);
    g_buf_pos = s;
    g_buf_sel = -1;
}

static void aix_line_move(int dir, int shift) {
    int ls = g_buf_pos;
    while (ls > 0 && g_buf[ls - 1] != '\n') ls--;
    int col = g_buf_pos - ls;
    if (dir < 0) {
        if (ls == 0) { aix_move_cur(0, shift); return; }
        int pe = ls - 1, ps = pe;
        while (ps > 0 && g_buf[ps - 1] != '\n') ps--;
        int pl = pe - ps;
        aix_move_cur(ps + (col < pl ? col : pl), shift);
    } else {
        int le = g_buf_pos;
        while (le < g_buf_len && g_buf[le] != '\n') le++;
        if (le >= g_buf_len) { aix_move_cur(g_buf_len, shift); return; }
        int ns = le + 1, ne = ns;
        while (ne < g_buf_len && g_buf[ne] != '\n') ne++;
        int nl = ne - ns;
        aix_move_cur(ns + (col < nl ? col : nl), shift);
    }
}
static int g_scroll_line = 0;
static int g_cursor_line = 0;
static int g_err_line = 0;
static aix_lang_t g_lang = AIX_LANG_AUTO;
static char g_build_log[AIX_MAX_LOG] = "AmI x64 Dev 1.0 Ready — GNU 13.3.0 (C/C++/Fortran/Obj-C/M2/Ada) + BP7 Pascal\n";
static char g_report_log[AIX_MAX_LOG] = "Use Project -> Import Legacy Amiga Project... or ARexx IMPORT.\n";
static char g_status[160] = "Ready | ARexx: AIXDEV | BP7IDE available on Tools menu";
static char g_last_bin[256] = "";

static uint32_t ide_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static void ide_rect(int x, int y, int w, int h, uint32_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > IDE_W) w = IDE_W - x;
    if (y + h > IDE_H) h = IDE_H - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * IDE_W + x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}

static void ide_outline(int x, int y, int w, int h, uint32_t col) {
    ide_rect(x, y, w, 1, col);
    ide_rect(x, y + h - 1, w, 1, col);
    ide_rect(x, y, 1, h, col);
    ide_rect(x + w - 1, y, 1, h, col);
}

static void ide_ch(int x, int y, unsigned char c, uint32_t col) {
    if (c < 32 || c > 126) return;
    const uint8_t *g = g_bp_ascii_8x16[c - 32];
    for (int r = 0; r < 16; r++) {
        int py = y + r;
        if (py < 0 || py >= IDE_H) continue;
        uint8_t bits = g[r];
        for (int b = 0; b < 8; b++) {
            if (bits & (0x80U >> b)) {
                int px = x + b;
                if (px >= 0 && px < IDE_W) g_fb[py * IDE_W + px] = col;
            }
        }
    }
}

static void ide_str(int x, int y, const char *s, uint32_t col, int max_chars) {
    int n = 0;
    if (!s) return;
    while (*s && (max_chars < 0 || n < max_chars)) {
        ide_ch(x, y, (unsigned char)*s++, col);
        x += 8; n++;
    }
}

static void load_sample_buffer(void) {
    const char *smp =
        "/* AmI x64 Dev 1.0 - Unified GNU & Pascal IDE (AmI x64 v0.7) */\n"
        "#include <stdio.h>\n"
        "#include <exec/types.h>\n"
        "\n"
        "int main(int argc, char **argv) {\n"
        "    LONG version = 47;\n"
        "    (void)argc; (void)argv;\n"
        "    printf(\"Hello from AmI x64 Dev MC68060! OS compat v%ld\\n\", (long)version);\n"
        "    return 0;\n"
        "}\n";
    strncpy(g_buf, smp, sizeof(g_buf) - 1);
    g_buf[sizeof(g_buf) - 1] = 0;
    g_buf_len = (int)strlen(g_buf);
    g_cur_file[0] = 0;
    g_lang = AIX_LANG_C;
    g_scroll_line = 0; g_err_line = 0;
}

static int open_source_file(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(g_status, sizeof(g_status), "Cannot open '%s'", path);
        return -1;
    }
    size_t n = fread(g_buf, 1, sizeof(g_buf) - 1, f);
    g_buf[n] = 0;
    g_buf_len = (int)n;
    fclose(f);
    strncpy(g_cur_file, path, sizeof(g_cur_file) - 1);
    g_lang = aix_detect_lang(path);
    g_scroll_line = 0; g_cursor_line = 0; g_err_line = 0;
    snprintf(g_status, sizeof(g_status), "Opened %s [%s, %d B]", path, aix_lang_label(g_lang), g_buf_len);
    return 0;
}

static int save_current_file(void) {
    const char *path = g_cur_file[0] ? g_cur_file : "/tmp/aixdev_untitled.c";
    FILE *f = fopen(path, "w");
    if (!f) { snprintf(g_status, sizeof(g_status), "Save failed: %s", path); return -1; }
    fwrite(g_buf, 1, (size_t)g_buf_len, f);
    fclose(f);
    strncpy(g_cur_file, path, sizeof(g_cur_file) - 1);
    snprintf(g_status, sizeof(g_status), "Saved %s (%d B)", path, g_buf_len);
    return 0;
}

static void open_project_file(const char *path) {
    if (aix_proj_load(path, &g_proj) == 0) {
        g_has_proj = 1; g_show_explorer = 1; g_sel_file = 0;
        if (g_proj.file_count > 0) {
            char fp[320];
            snprintf(fp, sizeof(fp), "%s/%s", g_proj.root_dir, g_proj.files[0]);
            open_source_file(fp);
        }
        snprintf(g_status, sizeof(g_status), "Project: %s (%d files, %s)", g_proj.name, g_proj.file_count, g_proj.origin_tc);
    } else {
        snprintf(g_status, sizeof(g_status), "Failed to open project '%s'", path);
    }
}

static void do_import(const char *src_dir, const char *out_dir, const char *tc_s) {
    aix_conv_stats_t st;
    if (aix_convert_project(src_dir, out_dir, aix_tc_from_str(tc_s), NULL, &st, g_report_log, sizeof(g_report_log)) == 0) {
        g_console_tab = 1;
        open_project_file(st.proj_path);
        snprintf(g_status, sizeof(g_status), "Imported %s -> %s (%d src, %d hdr)",
                 aix_tc_name(st.detected), out_dir, st.files_converted, st.headers_converted);
    } else {
        snprintf(g_report_log, sizeof(g_report_log), "Import failed for '%s' -> '%s'\n", src_dir, out_dir);
        g_console_tab = 1;
        snprintf(g_status, sizeof(g_status), "Import failed: %s", src_dir);
    }
}

/* Asynchronous non-blocking build job state (so UI and other apps stay responsive!) */
typedef struct aix_async_build {
    int      active;          /* 1 = child currently running */
    int      show_popup;      /* 1 = draw floating compile pop-up box */
    int      done;            /* 1 = finished (showing final status) */
    int      cancelled;       /* 1 = user clicked Cancel */
    int      rc;              /* exit code */
    int      fd;              /* non-blocking read end of stdout/stderr pipe */
    pid_t    pid;
    uint32_t start_ms;
    uint32_t end_ms;
    size_t   log_pos;
    int      pending_rexx_id; /* >=0 if triggered by ARexx COMPILE/BUILD */
    char     title[80];
    char     target[160];
    char     cmd_line[320];
} aix_async_build_t;

static aix_async_build_t g_bld = { 0, 0, 0, 0, 0, -1, -1, 0, 0, 0, -1, "", "", "" };

static void spawn_bg_exec(const char *path, const char *arg) {
    if (!path || !path[0]) return;
    pid_t pid = fork();
    if (pid == 0) {
        if (arg && arg[0]) execl(path, path, arg, (char *)NULL);
        else execl(path, path, (char *)NULL);
        _exit(127);
    }
}

static void run_last_binary(void) {
    if (!g_last_bin[0]) {
        snprintf(g_status, sizeof(g_status), "No compiled binary yet — Compile or Build first.");
        return;
    }
    if (access(g_last_bin, F_OK) != 0) {
        /* Try fallback .pas output name (bpc strips or keeps lowercase) */
        snprintf(g_status, sizeof(g_status), "Binary not found: %s (compile succeeded?)", g_last_bin);
        return;
    }
    pid_t pid = fork();
    if (pid == 0) {
        execl(g_last_bin, g_last_bin, (char *)NULL);
        _exit(127);
    }
    if (pid > 0) {
        snprintf(g_status, sizeof(g_status), "Running %s (PID %ld) asynchronously...", g_last_bin, (long)pid);
    } else {
        snprintf(g_status, sizeof(g_status), "Failed to spawn %s", g_last_bin);
    }
}

static void build_cancel(void) {
    if (!g_bld.active) return;
    g_bld.cancelled = 1;
    if (g_bld.pid > 0) (void)kill(g_bld.pid, SIGTERM);
    snprintf(g_status, sizeof(g_status), "Build cancelled.");
}

static int start_async_build(int as_project, int rebuild, int rexx_mid) {
    if (g_bld.active) {
        snprintf(g_status, sizeof(g_status), "Build already in progress — please wait or Cancel.");
        return -1;
    }
    g_console_tab = 0;
    char cmd[640];
    cmd[0] = 0;
    memset(&g_bld, 0, sizeof(g_bld));
    g_bld.fd = -1;
    g_bld.pid = -1;
    g_bld.pending_rexx_id = rexx_mid;
    if (as_project && g_has_proj) {
        if (aix_make_project_cmd(&g_proj, rebuild, cmd, sizeof(cmd), g_last_bin, sizeof(g_last_bin)) != 0) {
            strcpy(g_build_log, "ERROR: Invalid project configuration.\n");
            snprintf(g_status, sizeof(g_status), "Build error: invalid project");
            return -1;
        }
        snprintf(g_bld.title, sizeof(g_bld.title), rebuild ? "Rebuilding Project..." : "Building Project...");
        snprintf(g_bld.target, sizeof(g_bld.target), "%s", g_proj.name);
    } else {
        (void)save_current_file();
        if (aix_make_file_cmd(g_cur_file, g_lang, cmd, sizeof(cmd), g_last_bin, sizeof(g_last_bin)) != 0) {
            strcpy(g_build_log, "ERROR: Cannot build current file.\n");
            snprintf(g_status, sizeof(g_status), "Build error: no source file");
            return -1;
        }
        snprintf(g_bld.title, sizeof(g_bld.title), "Compiling %s...", aix_lang_label(g_lang));
        snprintf(g_bld.target, sizeof(g_bld.target), "%s", g_cur_file);
    }
    snprintf(g_bld.cmd_line, sizeof(g_bld.cmd_line), "%s", cmd);
    g_build_log[0] = 0;
    g_bld.log_pos = 0;
    g_err_line = 0;

    int pfd[2];
    if (pipe(pfd) != 0) {
        snprintf(g_build_log, sizeof(g_build_log), "ERROR: pipe() failed.\n");
        snprintf(g_status, sizeof(g_status), "Build error: pipe failed");
        return -1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        snprintf(g_build_log, sizeof(g_build_log), "ERROR: fork() failed.\n");
        snprintf(g_status, sizeof(g_status), "Build error: fork failed");
        return -1;
    }
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
    close(pfd[1]);
    int fl = fcntl(pfd[0], F_GETFL, 0);
    if (fl >= 0) (void)fcntl(pfd[0], F_SETFL, fl | O_NONBLOCK);
    g_bld.fd = pfd[0];
    g_bld.pid = pid;
    g_bld.active = 1;
    g_bld.done = 0;
    g_bld.show_popup = 1;
    g_bld.start_ms = ide_now_ms();
    snprintf(g_status, sizeof(g_status), "%s %s", g_bld.title, g_bld.target);
    return 0;
}

/* Returns 1 if state changed and IDE should redraw */
static int poll_async_build(int rx_h) {
    if (!g_bld.active) return 0;
    int changed = 0;
    while (g_bld.fd >= 0 && g_bld.log_pos + 1 < sizeof(g_build_log)) {
        ssize_t n = read(g_bld.fd, g_build_log + g_bld.log_pos,
                         sizeof(g_build_log) - 1 - g_bld.log_pos);
        if (n > 0) {
            g_bld.log_pos += (size_t)n;
            g_build_log[g_bld.log_pos] = 0;
            changed = 1;
        } else {
            break;
        }
    }
    {
        static long last_tick = -1;
        long el = (long)((ide_now_ms() - g_bld.start_ms) / 1000);
        if (el / 5 != last_tick) {
            last_tick = el / 5;
            snprintf(g_status, sizeof(g_status),
                     "%s %s - running %lds (slow under emulation, please wait)",
                     g_bld.title, g_bld.target, el);
            changed = 1;
        }
    }
    int wstatus = 0;
    pid_t wr = (g_bld.pid > 0) ? waitpid(g_bld.pid, &wstatus, WNOHANG) : 0;
    if (wr == g_bld.pid) {
        if (g_bld.fd >= 0) {
            while (g_bld.log_pos + 1 < sizeof(g_build_log)) {
                ssize_t n = read(g_bld.fd, g_build_log + g_bld.log_pos,
                                 sizeof(g_build_log) - 1 - g_bld.log_pos);
                if (n > 0) { g_bld.log_pos += (size_t)n; g_build_log[g_bld.log_pos] = 0; }
                else break;
            }
            close(g_bld.fd);
            g_bld.fd = -1;
        }
        g_bld.pid = -1;
        g_bld.active = 0;
        g_bld.done = 1;
        g_bld.end_ms = ide_now_ms();
        if (g_bld.cancelled) {
            g_bld.rc = 130;
            g_err_line = 0;
            snprintf(g_status, sizeof(g_status), "Build cancelled (%s)", g_bld.target);
        } else {
            g_bld.rc = WIFEXITED(wstatus) ? WEXITSTATUS(wstatus) : -1;
            g_err_line = (g_bld.rc != 0) ? aix_parse_err_line(g_build_log) : 0;
            if (!g_build_log[0]) {
                strcpy(g_build_log, g_bld.rc == 0 ? "Build succeeded with 0 errors.\n" : "Build failed.\n");
            }
            if (g_bld.rc == 0) {
                snprintf(g_status, sizeof(g_status), "Build OK: %s (%.1fs) — click Run to launch",
                         g_bld.target, (double)(g_bld.end_ms - g_bld.start_ms) / 1000.0);
            } else {
                snprintf(g_status, sizeof(g_status), "Build FAILED (rc=%d, line=%d): %s",
                         g_bld.rc, g_err_line, g_bld.target);
            }
        }
        if (rx_h >= 0 && g_bld.pending_rexx_id >= 0) {
            amiga_rexx_port_reply(rx_h, g_bld.pending_rexx_id, g_bld.rc,
                                  g_bld.rc == 0 ? "OK" : "ERR");
            g_bld.pending_rexx_id = -1;
        }
        return 1;
    }
    return changed;
}

static void do_compile_sync(int as_project, int rebuild) {
    g_console_tab = 0;
    int rc;
    if (as_project && g_has_proj) {
        char dummy_cmd[512];
        (void)aix_make_project_cmd(&g_proj, rebuild, dummy_cmd, sizeof(dummy_cmd), g_last_bin, sizeof(g_last_bin));
        rc = aix_build_project(&g_proj, rebuild, g_build_log, sizeof(g_build_log), &g_err_line);
        snprintf(g_status, sizeof(g_status), "Build %s: %s (rc=%d)",
                 g_proj.name, rc == 0 ? "SUCCESS" : "ERROR", rc);
    } else {
        (void)save_current_file();
        rc = aix_build_file(g_cur_file, g_lang, g_build_log, sizeof(g_build_log),
                            &g_err_line, g_last_bin, sizeof(g_last_bin));
        snprintf(g_status, sizeof(g_status), "Compile %s: %s (rc=%d, err_line=%d)",
                 aix_lang_label(g_lang), rc == 0 ? "OK" : "ERROR", rc, g_err_line);
    }
    if (!g_build_log[0]) strcpy(g_build_log, rc == 0 ? "Build succeeded with 0 errors.\n" : "Build failed.\n");
}

static void render_ide(int win) {
    int ed_x = g_show_explorer ? EXPL_W : 0;
    int ed_w = IDE_W - ed_x;
    int ed_h = IDE_H - CON_H - STAT_H;

    ide_rect(0, 0, IDE_W, IDE_H, 0xFF1E222AU);

    /* Left Project Explorer pane */
    if (g_show_explorer) {
        ide_rect(0, 0, EXPL_W, IDE_H - STAT_H, 0xFF252B36U);
        ide_rect(EXPL_W - 1, 0, 1, IDE_H - STAT_H, 0xFF3E4858U);
        ide_rect(0, 0, EXPL_W - 1, 22, 0xFF313948U);
        ide_str(8, 3, g_has_proj ? "PROJECT EXPLORER" : "MODE: SINGLE FILE", 0xFFDCE4F0U, 22);
        if (g_has_proj) {
            ide_str(8, 28, g_proj.name, 0xFF4EC9B0U, 22);
            ide_str(8, 44, g_proj.origin_tc, 0xFF8C98AAU, 22);
            for (int i = 0; i < g_proj.file_count && i < 24; i++) {
                int ry = 66 + i * 18;
                if (i == g_sel_file) ide_rect(4, ry, EXPL_W - 9, 17, 0xFF2C62B8U);
                ide_str(10, ry + 1, g_proj.files[i], (i == g_sel_file) ? 0xFFFFFFFFU : 0xFFD0D8E4U, 22);
            }
        } else {
            ide_str(8, 32, "No project loaded.", 0xFF8C98AAU, 22);
            ide_str(8, 52, "Open .aixproj or", 0xFF8C98AAU, 22);
            ide_str(8, 68, "Import Legacy Amiga", 0xFF569CD6U, 22);
            ide_str(8, 84, "Project (SAS/Lattice/", 0xFF8C98AAU, 22);
            ide_str(8, 100, "HiSoft/StormC/VBCC/", 0xFF8C98AAU, 22);
            ide_str(8, 116, "Maxon/Old GCC).", 0xFF8C98AAU, 22);
        }
    }

    /* Main Syntax-Highlighted Editor */
    ide_rect(ed_x, 0, ed_w, 22, 0xFF2B3240U);
    char hdr[128];
    snprintf(hdr, sizeof(hdr), " %s  [%s]", g_cur_file[0] ? g_cur_file : "untitled.c", aix_lang_label(g_lang));
    ide_str(ed_x + 4, 3, hdr, 0xFFE6EBF2U, (ed_w - 8) / 8);

    int gutter_w = 44;
    ide_rect(ed_x, 22, gutter_w, ed_h - 22, 0xFF212630U);
    aix_lang_t use_lang = (g_lang == AIX_LANG_AUTO) ? aix_detect_lang(g_cur_file) : g_lang;
    int max_rows = (ed_h - 26) / 16;
    int max_cols = (ed_w - gutter_w - 10) / 8;
    if (max_cols > 160) max_cols = 160;
    uint8_t cls[256];

    const char *p = g_buf;
    int cur_ln = 0;
    while (*p && cur_ln < g_scroll_line) {
        const char *nl = strchr(p, '\n');
        if (!nl) { p += strlen(p); break; }
        p = nl + 1; cur_ln++;
    }
    int sel0 = -1, sel1 = -1;
    if (g_buf_sel >= 0 && g_buf_sel != g_buf_pos) {
        sel0 = g_buf_sel < g_buf_pos ? g_buf_sel : g_buf_pos;
        sel1 = g_buf_sel < g_buf_pos ? g_buf_pos : g_buf_sel;
    }
    for (int r = 0; r < max_rows; r++) {
        int ln_no = g_scroll_line + r + 1;
        int ry = 24 + r * 16;
        if (ln_no == g_err_line) ide_rect(ed_x + gutter_w, ry, ed_w - gutter_w, 16, 0xFF4A2024U);
        char lnb[8];
        snprintf(lnb, sizeof(lnb), "%4d", ln_no);
        ide_str(ed_x + 4, ry, lnb, (ln_no == g_err_line) ? 0xFFFF8888U : 0xFF687488U, 4);
        if (!*p) continue;
        const char *nl = strchr(p, '\n');
        int ll = nl ? (int)(nl - p) : (int)strlen(p);
        if (ll > 0 && p[ll - 1] == '\r') ll--;
        int loff = (int)(p - g_buf);
        int draw_len = ll < max_cols ? ll : max_cols;
        if (draw_len > 0) {
            aix_highlight_line(p, draw_len, use_lang, cls);
            for (int c = 0; c < draw_len; c++) {
                int is_sel = (sel0 >= 0 && loff + c >= sel0 && loff + c < sel1);
                if (is_sel) ide_rect(ed_x + gutter_w + 6 + c * 8, ry, 8, 16, 0xFF2B60A8U);
                ide_ch(ed_x + gutter_w + 6 + c * 8, ry, (unsigned char)p[c], is_sel ? 0xFFFFFFFFU : aix_tok_color(cls[c]));
            }
        }
        if (g_buf_pos >= loff && g_buf_pos <= loff + ll) {
            int cx = ed_x + gutter_w + 6 + (g_buf_pos - loff) * 8;
            if (cx < ed_x + ed_w - 4) ide_rect(cx, ry, 2, 16, 0xFF7FC8FFU);
        }
        if (!nl) { p += strlen(p); } else { p = nl + 1; }
    }

    /* Bottom Console (Tabbed: Build Output / Conversion Report) */
    int cy = IDE_H - CON_H - STAT_H;
    ide_rect(ed_x, cy, ed_w, CON_H, 0xFF14181FU);
    ide_rect(ed_x, cy, ed_w, 22, 0xFF2B3240U);
    ide_outline(ed_x, cy, ed_w, CON_H, 0xFF3E4858U);
    ide_rect(ed_x + 2, cy + 2, 128, 19, g_console_tab == 0 ? 0xFF2C62B8U : 0xFF384152U);
    ide_str(ed_x + 12, cy + 3, "Build Output", 0xFFFFFFFFU, 14);
    ide_rect(ed_x + 134, cy + 2, 160, 19, g_console_tab == 1 ? 0xFF2C62B8U : 0xFF384152U);
    ide_str(ed_x + 144, cy + 3, "Conversion Report", 0xFFFFFFFFU, 18);

    const char *cp = (g_console_tab == 0) ? g_build_log : g_report_log;
    int crows = (CON_H - 26) / 16;
    for (int r = 0; r < crows && *cp; r++) {
        const char *nl = strchr(cp, '\n');
        int len = nl ? (int)(nl - cp) : (int)strlen(cp);
        if (len > (ed_w - 16) / 8) len = (ed_w - 16) / 8;
        ide_str(ed_x + 8, cy + 24 + r * 16, cp, g_console_tab == 0 ? 0xFFB8E8C0U : 0xFFDCE4F0U, len);
        if (!nl) break;
        cp = nl + 1;
    }

    /* Status bar */
    ide_rect(0, IDE_H - STAT_H, IDE_W, STAT_H, 0xFF005AA0U);
    ide_str(10, IDE_H - 20, g_status, 0xFFFFFFFFU, 114);

    /* Floating Compile / Build Progress Pop-Up Box */
    if (g_bld.show_popup) {
        int px = 190, py = 150, pw = 580, ph = 240;
        uint32_t bar_col = g_bld.active ? 0xFF2C62B8U
                         : (g_bld.cancelled ? 0xFF9A6B16U
                         : (g_bld.rc == 0 ? 0xFF1D7A46U : 0xFFA4262CU));
        /* Drop shadow */
        ide_rect(px + 6, py + 6, pw, ph, 0xFF0B0E14U);
        ide_rect(px, py, pw, ph, 0xFF1F2633U);
        ide_outline(px, py, pw, ph, 0xFF6B7B94U);
        ide_rect(px, py, pw, 28, bar_col);
        const char *hdr_txt = g_bld.active ? g_bld.title
                            : (g_bld.cancelled ? "Build Cancelled"
                            : (g_bld.rc == 0 ? "Build Succeeded" : "Build Failed"));
        ide_str(px + 12, py + 6, hdr_txt, 0xFFFFFFFFU, 66);

        char tline[128];
        uint32_t el_ms = g_bld.active ? (ide_now_ms() - g_bld.start_ms) : (g_bld.end_ms - g_bld.start_ms);
        snprintf(tline, sizeof(tline), "Target: %s   (%.1fs)", g_bld.target, (double)el_ms / 1000.0);
        ide_str(px + 14, py + 38, tline, 0xFFE6EBF2U, 68);
        ide_str(px + 14, py + 56, g_bld.cmd_line, 0xFF9EB0C8U, 68);

        /* Progress bar */
        int bx = px + 14, by = py + 80, bw = pw - 28, bh = 18;
        ide_rect(bx, by, bw, bh, 0xFF11151CU);
        ide_outline(bx, by, bw, bh, 0xFF4A566AU);
        if (g_bld.active) {
            int seg_w = 110;
            int span = bw - seg_w - 4;
            int pos = (int)((el_ms / 16U) % (uint32_t)(span > 0 ? span * 2 : 1));
            if (pos > span) pos = span * 2 - pos;
            ide_rect(bx + 2 + pos, by + 2, seg_w, bh - 4, 0xFF38BDF8U);
        } else {
            ide_rect(bx + 2, by + 2, bw - 4, bh - 4, bar_col);
        }

        /* Live tail of compiler output (last 4 lines) */
        ide_rect(px + 14, py + 108, pw - 28, 76, 0xFF10141BU);
        ide_outline(px + 14, py + 108, pw - 28, 76, 0xFF364152U);
        const char *lines_p[4] = { NULL, NULL, NULL, NULL };
        int lines_l[4] = { 0, 0, 0, 0 };
        int lcnt = 0;
        const char *s = g_build_log;
        while (*s) {
            const char *nl = strchr(s, '\n');
            int l = nl ? (int)(nl - s) : (int)strlen(s);
            if (l > 0 && s[l - 1] == '\r') l--;
            if (l > 0) {
                if (lcnt < 4) { lines_p[lcnt] = s; lines_l[lcnt] = l; lcnt++; }
                else {
                    for (int q = 0; q < 3; q++) { lines_p[q] = lines_p[q + 1]; lines_l[q] = lines_l[q + 1]; }
                    lines_p[3] = s; lines_l[3] = l;
                }
            }
            if (!nl) break;
            s = nl + 1;
        }
        if (lcnt == 0 && g_bld.active) {
            ide_str(px + 20, py + 118, "Running compiler in background (desktop stays responsive)...", 0xFF90CDF4U, 66);
        } else {
            for (int r = 0; r < lcnt; r++) {
                int dl = lines_l[r] < 66 ? lines_l[r] : 66;
                ide_str(px + 20, py + 114 + r * 16, lines_p[r],
                        (g_bld.done && g_bld.rc != 0) ? 0xFFFFB0B0U : 0xFFB8E8C0U, dl);
            }
        }

        /* Pop-up buttons */
        if (g_bld.active) {
            ide_rect(px + pw - 118, py + ph - 42, 104, 28, 0xFF991B1BU);
            ide_outline(px + pw - 118, py + ph - 42, 104, 28, 0xFFFCA5A5U);
            ide_str(px + pw - 92, py + ph - 36, "Cancel", 0xFFFFFFFFU, 8);
        } else {
            if (g_bld.rc == 0 && g_last_bin[0]) {
                ide_rect(px + pw - 234, py + ph - 42, 104, 28, 0xFF047857U);
                ide_outline(px + pw - 234, py + ph - 42, 104, 28, 0xFF6EE7B7U);
                ide_str(px + pw - 196, py + ph - 36, "Run", 0xFFFFFFFFU, 6);
            }
            ide_rect(px + pw - 118, py + ph - 42, 104, 28, 0xFF2C62B8U);
            ide_outline(px + pw - 118, py + ph - 42, 104, 28, 0xFF93C5FDU);
            ide_str(px + pw - 86, py + ph - 36, "Close", 0xFFFFFFFFU, 6);
        }
    }

    amiga_wb_win_blit(win, g_fb, IDE_W, IDE_H);
}

int main(int argc, char **argv) {
    signal(SIGCHLD, SIG_IGN);
    unsigned long hold_ms = 0;
    const char *open_arg = NULL;
    const char *imp_src = NULL, *imp_out = NULL;
    int imp_compile = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = strtoul(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--import") == 0 && i + 2 < argc) { imp_src = argv[++i]; imp_out = argv[++i]; }
        else if (strcmp(argv[i], "--compile") == 0) imp_compile = 1;
        else if (argv[i][0] != '-') open_arg = argv[i];
    }

    load_sample_buffer();
    if (imp_src && imp_out) {
        do_import(imp_src, imp_out, "auto");
    } else if (open_arg) {
        const char *ext = strrchr(open_arg, '.');
        if (ext && strcasecmp(ext, ".aixproj") == 0) open_project_file(open_arg);
        else open_source_file(open_arg);
    }

    int win = amiga_wb_win_open("AmI x64 Dev 1.0 - Unified GNU & Pascal IDE", IDE_W, IDE_H, AMIGA_WB_WIN_MENU);
    if (win < 0) return 1;

    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 7;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Project");
    strcpy(ms.menu_titles[3], "Build");
    strcpy(ms.menu_titles[4], "Language");
    strcpy(ms.menu_titles[5], "Tools");
    strcpy(ms.menu_titles[6], "Help");
    int k = 0;
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "New Source");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save As...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Cut (Ctrl+X)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Copy (Ctrl+C)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Paste (Ctrl+V)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Select All (Ctrl+A)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Toggle Explorer");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Import Legacy Project");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Compile File");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Build Project (F5)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Rebuild All");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Run Binary");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "C / C++");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Pascal / BP7");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Fortran");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Modula-2 / Ada");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "AminetSearch");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "BP7IDE");
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "About AmI x64 Dev (F1)");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 64; tb.tile_h = 28; tb.pad = 4; tb.gap = 4; tb.count = 9;
    const struct { uint16_t id, icon; const char *lbl; const char *tip; } btns[9] = {
        { 1, 1, "New",    "New source file" },
        { 9, 2, "Open",   "Open source file (File Browser)" },
        { 2, 3, "Save",   "Save current file" },
        { 3, 2, "Import", "Import legacy project" },
        { 4, 15, "Compile","Compile active file" },
        { 5, 14, "Build", "Build project (F5)" },
        { 6, 15, "Run",   "Run compiled binary" },
        { 7, 13, "Explor","Toggle project explorer" },
        { 8, 21, "BP7IDE","Launch Borland Pascal 7 IDE" }
    };
    for (int i = 0; i < 9; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010;
        tb.tiles[i].gfx_type = 3;
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strcpy(tb.tiles[i].label, btns[i].lbl);
        strcpy(tb.tiles[i].tooltip, btns[i].tip);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);

    char rx_name[32];
    int rx_h = amiga_rexx_port_open("AIXDEV", rx_name, sizeof(rx_name));
    render_ide(win);
    printf("[AIXDEV-READY] port=%s proj=%s\n", rx_h >= 0 ? rx_name : "none", g_has_proj ? g_proj.name : "none");
    fflush(stdout);
    if (imp_compile && g_has_proj) {
        do_compile_sync(1, 0);
        render_ide(win);
    }

    uint32_t start_ms = ide_now_ms();
    uint32_t last_anim_ms = start_ms;
    int running = 1;
    while (running) {
        if (hold_ms > 0 && !g_bld.active && (ide_now_ms() - start_ms) >= hold_ms) break;
        if (g_bld.active) {
            int chg = poll_async_build(rx_h);
            uint32_t now = ide_now_ms();
            if (chg || (now - last_anim_ms) >= 120U) {
                last_anim_ms = now;
                render_ide(win);
            }
        }
        if (rx_h >= 0) {
            char rx_cmd[512];
            int mid = amiga_rexx_port_poll(rx_h, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                if (strncasecmp(rx_cmd, "OPEN_PROJECT ", 13) == 0) {
                    open_project_file(rx_cmd + 13);
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strncasecmp(rx_cmd, "OPEN ", 5) == 0) {
                    open_source_file(rx_cmd + 5);
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strncasecmp(rx_cmd, "IMPORT ", 7) == 0) {
                    char s[200] = {0}, o[200] = {0}, tc[32] = "auto";
                    const char *p = rx_cmd + 7;
                    while (*p == ' ') p++;
                    if (*p == '"') { p++; char *e = strchr(p, '"'); if (e) { size_t l = (size_t)(e - p); if (l > 199) l = 199; memcpy(s, p, l); p = e + 1; } }
                    else { sscanf(p, "%199s", s); p += strlen(s); }
                    while (*p == ' ') p++;
                    if (*p == '"') { p++; char *e = strchr(p, '"'); if (e) { size_t l = (size_t)(e - p); if (l > 199) l = 199; memcpy(o, p, l); p = e + 1; } }
                    else { sscanf(p, "%199s", o); p += strlen(o); }
                    while (*p == ' ') p++;
                    if (*p) sscanf(p, "%31s", tc);
                    do_import(s, o, tc);
                    amiga_rexx_port_reply(rx_h, mid, 0, "OK");
                } else if (strcasecmp(rx_cmd, "COMPILE") == 0) {
                    if (start_async_build(g_has_proj, 0, mid) != 0)
                        amiga_rexx_port_reply(rx_h, mid, 10, "BUSY");
                } else if (strcasecmp(rx_cmd, "BUILD") == 0) {
                    if (start_async_build(1, 0, mid) != 0)
                        amiga_rexx_port_reply(rx_h, mid, 10, "BUSY");
                } else if (strcasecmp(rx_cmd, "RUN") == 0) {
                    run_last_binary();
                    amiga_rexx_port_reply(rx_h, mid, 0, g_status);
                } else if (strcasecmp(rx_cmd, "STATUS") == 0) {
                    amiga_rexx_port_reply(rx_h, mid, 0, g_status);
                } else if (strcasecmp(rx_cmd, "QUIT") == 0) {
                    amiga_rexx_port_reply(rx_h, mid, 0, "BYE");
                    running = 0;
                } else {
                    amiga_rexx_port_reply(rx_h, mid, 10, "ERR");
                }
                render_ide(win);
            }
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 25) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                running = 0;
            } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                if (ev.code == 1) { load_sample_buffer(); g_buf_pos = g_buf_len; g_buf_sel = -1; }
                else if (ev.code == 9) {
                    char p[256];
                    if (amiga_wb_open_file_dialog("Open Source File", "/sys/Examples", "*.c;*.cpp;*.pas;*.f;*.h;*.txt", p, sizeof(p)) > 0) {
                        open_source_file(p); g_buf_pos = 0; g_buf_sel = -1;
                    }
                }
                else if (ev.code == 2) {
                    if (!g_cur_file[0]) {
                        char p[256];
                        if (amiga_wb_save_file_dialog("Save Source File", "/sys/Examples", "untitled.c", "*.c;*.cpp;*.pas", p, sizeof(p)) > 0)
                            snprintf(g_cur_file, sizeof(g_cur_file), "%s", p);
                    }
                    if (g_cur_file[0]) (void)save_current_file();
                }
                else if (ev.code == 3) { strcpy(g_status, "ARexx: Send IMPORT <src> <out> or run amigaconv"); g_console_tab = 1; }
                else if (ev.code == 4) (void)start_async_build(0, 0, -1);
                else if (ev.code == 5) (void)start_async_build(1, 0, -1);
                else if (ev.code == 6) run_last_binary();
                else if (ev.code == 7) g_show_explorer = !g_show_explorer;
                else if (ev.code == 8) spawn_bg_exec("/usr/bin/bp", NULL);
                render_ide(win);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                uint16_t mn = (uint16_t)(ev.code & 0x1F);
                uint16_t it = (uint16_t)((ev.code >> 5) & 0x3F);
                if (mn == 0 && it == 0) { load_sample_buffer(); g_buf_pos = g_buf_len; g_buf_sel = -1; }
                else if (mn == 0 && it == 1) {
                    char p[256];
                    if (amiga_wb_open_file_dialog("Open Source File", "/sys/Examples", "*.c;*.cpp;*.pas;*.f;*.h;*.txt", p, sizeof(p)) > 0) {
                        open_source_file(p); g_buf_pos = 0; g_buf_sel = -1;
                    }
                }
                else if (mn == 0 && it == 2) (void)save_current_file();
                else if (mn == 0 && it == 3) {
                    char p[256];
                    if (amiga_wb_save_file_dialog("Save Source File As", "/sys/Examples", g_cur_file[0] ? g_cur_file : "untitled.c", "*.c;*.cpp;*.pas", p, sizeof(p)) > 0) {
                        snprintf(g_cur_file, sizeof(g_cur_file), "%s", p);
                        (void)save_current_file();
                    }
                }
                else if (mn == 0 && it == 4) (void)amiga_wb_print_window(win, g_cur_file[0] ? g_cur_file : "AmI x64 Dev", 0, 0);
                else if (mn == 0 && it == 5) running = 0;
                else if (mn == 1 && (it == 0 || it == 1)) {
                    int s = (g_buf_sel >= 0 && g_buf_sel != g_buf_pos) ? (g_buf_sel < g_buf_pos ? g_buf_sel : g_buf_pos) : 0;
                    int e = (g_buf_sel >= 0 && g_buf_sel != g_buf_pos) ? (g_buf_sel < g_buf_pos ? g_buf_pos : g_buf_sel) : g_buf_len;
                    if (e > s) {
                        (void)amiga_clip_write_ex(0, g_buf + s, (unsigned long)(e - s), 0U, "AmIx64Dev");
                        if (it == 0) { memmove(g_buf + s, g_buf + e, (size_t)(g_buf_len - e + 1)); g_buf_len -= (e - s); g_buf_pos = s; g_buf_sel = -1; }
                    }
                } else if (mn == 1 && it == 2) {
                    char cb[2048]; int got = amiga_clip_read(0, cb, sizeof(cb) - 1);
                    if (got > 0) {
                        aix_del_sel();
                        if (g_buf_len + got < AIX_MAX_BUF - 2) {
                            memmove(g_buf + g_buf_pos + got, g_buf + g_buf_pos, (size_t)(g_buf_len - g_buf_pos + 1));
                            memcpy(g_buf + g_buf_pos, cb, (size_t)got);
                            g_buf_len += got; g_buf_pos += got;
                        }
                    }
                } else if (mn == 1 && it == 3) { g_buf_sel = 0; g_buf_pos = g_buf_len; }
                else if (mn == 2 && it == 0) g_show_explorer = !g_show_explorer;
                else if (mn == 2 && it == 1) { strcpy(g_status, "ARexx: Send IMPORT <src> <out> or run amigaconv"); g_console_tab = 1; }
                else if (mn == 3 && it == 0) (void)start_async_build(0, 0, -1);
                else if (mn == 3 && it == 1) (void)start_async_build(1, 0, -1);
                else if (mn == 3 && it == 2) (void)start_async_build(1, 1, -1);
                else if (mn == 3 && it == 3) run_last_binary();
                else if (mn == 4 && it == 0) g_lang = AIX_LANG_C;
                else if (mn == 4 && it == 1) g_lang = AIX_LANG_PASCAL;
                else if (mn == 4 && it == 2) g_lang = AIX_LANG_FORTRAN;
                else if (mn == 4 && it == 3) g_lang = AIX_LANG_MODULA2;
                else if (mn == 5 && it == 0) spawn_bg_exec("/usr/bin/aminetsearch", NULL);
                else if (mn == 5 && it == 1) spawn_bg_exec("/usr/bin/bp", NULL);
                else if (mn == 6 && it == 0) strcpy(g_status, "AmI x64 Dev 1.0 - AmI x64 (Arrows move, Shift+Arrows select, F5 Build, Ctrl+X/C/V/A)");
                render_ide(win);
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                int shift = (ev.qual & 0x0003U) ? 1 : 0;
                if (ev.code == 0x50) strcpy(g_status, "AmI x64 Dev Help: Arrows move, Shift+Arrows select, F5 Build, Ctrl+X/C/V/A");
                else if (ev.code == 0x54) (void)start_async_build(1, 0, -1);
                else if (ev.code == 0x4F) aix_move_cur(g_buf_pos - 1, shift);
                else if (ev.code == 0x4E) aix_move_cur(g_buf_pos + 1, shift);
                else if (ev.code == 0x4C) aix_line_move(-1, shift);
                else if (ev.code == 0x4D) aix_line_move(1, shift);
                else if (ev.code == 0x70) { int ls = g_buf_pos; while (ls > 0 && g_buf[ls - 1] != '\n') ls--; aix_move_cur(ls, shift); }
                else if (ev.code == 0x71) { int le = g_buf_pos; while (le < g_buf_len && g_buf[le] != '\n') le++; aix_move_cur(le, shift); }
                else if (ev.code == 0x46) {
                    if (g_buf_sel >= 0 && g_buf_sel != g_buf_pos) aix_del_sel();
                    else if (g_buf_pos < g_buf_len) { memmove(g_buf + g_buf_pos, g_buf + g_buf_pos + 1, (size_t)(g_buf_len - g_buf_pos)); g_buf_len--; }
                }
                render_ide(win);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                if (g_bld.show_popup) {
                    int px = 190, py = 150, pw = 580, ph = 240;
                    if (ev.x >= px + pw - 118 && ev.x <= px + pw - 14 &&
                        ev.y >= py + ph - 42 && ev.y <= py + ph - 14) {
                        if (g_bld.active) build_cancel();
                        else g_bld.show_popup = 0;
                    } else if (!g_bld.active && g_bld.rc == 0 && g_last_bin[0] &&
                               ev.x >= px + pw - 234 && ev.x <= px + pw - 130 &&
                               ev.y >= py + ph - 42 && ev.y <= py + ph - 14) {
                        g_bld.show_popup = 0;
                        run_last_binary();
                    }
                    render_ide(win);
                    continue;
                }
                int cy = IDE_H - CON_H - STAT_H;
                int ex = g_show_explorer ? EXPL_W : 0;
                if (g_show_explorer && g_has_proj && ev.x < EXPL_W && ev.y >= 66) {
                    int row = (ev.y - 66) / 18;
                    if (row >= 0 && row < g_proj.file_count) {
                        g_sel_file = row;
                        char fp[320];
                        snprintf(fp, sizeof(fp), "%s/%s", g_proj.root_dir, g_proj.files[row]);
                        open_source_file(fp);
                    }
                } else if (ev.y >= cy && ev.y <= cy + 22 && ev.x >= ex) {
                    if (ev.x < ex + 132) g_console_tab = 0;
                    else if (ev.x < ex + 300) g_console_tab = 1;
                }
                render_ide(win);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                unsigned char ch = (unsigned char)ev.code;
                if (g_bld.show_popup) {
                    if (ch == 0x1B || ch == '\r' || ch == '\n') {
                        if (g_bld.active && ch == 0x1B) build_cancel();
                        else if (!g_bld.active) g_bld.show_popup = 0;
                    }
                    render_ide(win);
                    continue;
                }
                if (ch == 0x1B) running = 0;
                else if (ch == 1) { g_buf_sel = 0; g_buf_pos = g_buf_len; }
                else if (ch == 8 || ch == 127) {
                    if (g_buf_sel >= 0 && g_buf_sel != g_buf_pos) aix_del_sel();
                    else if (g_buf_pos > 0) { memmove(g_buf + g_buf_pos - 1, g_buf + g_buf_pos, (size_t)(g_buf_len - g_buf_pos + 1)); g_buf_pos--; g_buf_len--; }
                } else if (ch == '\r' || ch == '\n') {
                    aix_del_sel();
                    if (g_buf_len < AIX_MAX_BUF - 2) { memmove(g_buf + g_buf_pos + 1, g_buf + g_buf_pos, (size_t)(g_buf_len - g_buf_pos + 1)); g_buf[g_buf_pos++] = '\n'; g_buf_len++; }
                } else if (ch >= 32 && ch <= 126 && g_buf_len < AIX_MAX_BUF - 2) {
                    aix_del_sel();
                    memmove(g_buf + g_buf_pos + 1, g_buf + g_buf_pos, (size_t)(g_buf_len - g_buf_pos + 1));
                    g_buf[g_buf_pos++] = (char)ch; g_buf_len++;
                }
                render_ide(win);
            }
        }
    }
    if (g_bld.active) {
        if (g_bld.pid > 0) (void)kill(g_bld.pid, SIGTERM);
        if (g_bld.fd >= 0) close(g_bld.fd);
    }
    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    amiga_wb_win_close(win);
    return 0;
}
