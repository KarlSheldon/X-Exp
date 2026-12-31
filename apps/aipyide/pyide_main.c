/* Clean-room AmI x64 PyIDE 1.0 — Python 3.12 IDE for MC68060
 * Features:
 *   - Multi-tab Python 3 editor with live syntax highlighting, line numbers,
 *     auto-indent, undo, find/goto, error-line markers
 *   - Run (F5), Syntax Check (F6 / py_compile), Profile (cProfile), Stop
 *   - Interactive Python 3 REPL console with command history
 *   - Built-in offline searchable Help browser + live pydoc lookup
 *   - Packages / Pip manager (offline /usr/share/python-wheels wheelhouse)
 *   - Full Git & GitHub integration (status/diff/stage/commit/pull/push/clone/API)
 *   - ARexx host port PYIDE.1 + --rexx-cmd IPC + Python `arexx` bridge
 *
 * Window Chrome: 980x660, window-attached pull-down menus + 14-tile toolbar.
 */
#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include "pyide.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define PY_INIT_W   980
#define PY_INIT_H   660
#define PY_CHROME_H 56
#define PY_CW       8
#define PY_CH       16
#define PY_TOP_H    28
#define PY_SUBTAB_H 24
#define PY_STAT_H   24
#define PY_GUTTER_W 44
#define PY_SIDE_W   248

typedef enum py_view {
    VIEW_EDITOR = 0,
    VIEW_REPL   = 1,
    VIEW_HELP   = 2,
    VIEW_PIP    = 3,
    VIEW_GIT    = 4
} py_view_t;

static const char *const g_view_names[5] = {
    "Editor", "REPL", "Help", "Pip/Wheels", "GitHub/Git"
};

typedef enum py_modal {
    MOD_NONE   = 0,
    MOD_OPEN   = 1,
    MOD_SAVEAS = 2,
    MOD_FIND   = 3,
    MOD_CLONE  = 4,
    MOD_COMMIT = 5,
    MOD_ABOUT  = 6
} py_modal_t;

static const py_color_theme_t g_themes[2] = {
    {
        .name           = "Midnight Dark",
        .bg             = 0xFF141824U,
        .bg_panel       = 0xFF1C2233U,
        .bg_gutter      = 0xFF181D2BU,
        .bg_active_line = 0xFF232B40U,
        .bg_tab         = 0xFF1F2638U,
        .bg_tab_sel     = 0xFF2E4D88U,
        .bg_btn         = 0xFF2A334AU,
        .bg_btn_accent  = 0xFF2B6CB0U,
        .bg_input       = 0xFF0F131EU,
        .border         = 0xFF425275U,
        .fg             = 0xFFE6ECF7U,
        .fg_dim         = 0xFF8FA0BFU,
        .fg_accent      = 0xFF63B3EDU,
        .fg_ok          = 0xFF68D391U,
        .fg_warn        = 0xFFF6E05EU,
        .fg_err         = 0xFFFC8181U,
        .tok_kw         = 0xFFC792EAU,
        .tok_builtin    = 0xFF82AAFFU,
        .tok_str        = 0xFFC3E88DU,
        .tok_comment    = 0xFF697A96U,
        .tok_num        = 0xFFF78C6CU,
        .tok_dec        = 0xFFFFCB6BU,
        .tok_def        = 0xFF7FDCFFU,
        .tok_op         = 0xFF89DDFFU,
        .tok_self       = 0xFFFF869AU,
    },
    {
        .name           = "Workbench Light",
        .bg             = 0xFFD9DCE2U,
        .bg_panel       = 0xFFF2F4F7U,
        .bg_gutter      = 0xFFE3E7EEU,
        .bg_active_line = 0xFFE6EFFCU,
        .bg_tab         = 0xFFC5CBD6U,
        .bg_tab_sel     = 0xFF3A67A8U,
        .bg_btn         = 0xFFCCD2DCU,
        .bg_btn_accent  = 0xFF2F64AAU,
        .bg_input       = 0xFFFFFFFFU,
        .border         = 0xFF5D6A80U,
        .fg             = 0xFF141923U,
        .fg_dim         = 0xFF505B6EU,
        .fg_accent      = 0xFF1C4F94U,
        .fg_ok          = 0xFF196E3DU,
        .fg_warn        = 0xFF8A5E00U,
        .fg_err         = 0xFFB02020U,
        .tok_kw         = 0xFF6F2DA8U,
        .tok_builtin    = 0xFF0055AAU,
        .tok_str        = 0xFF1B6E2FU,
        .tok_comment    = 0xFF667385U,
        .tok_num        = 0xFFB04A00U,
        .tok_dec        = 0xFF8A5A00U,
        .tok_def        = 0xFF006278U,
        .tok_op         = 0xFF2D3C50U,
        .tok_self       = 0xFFA32648U,
    }
};

typedef struct py_buf {
    char name[64];
    char path[PYIDE_MAX_PATH];
    char text[PYIDE_MAX_BUF];
    int  len;
    int  cursor;
    int  sel_anchor; /* -1 = no selection */
    int  scroll_line;
    int  dirty;
    int  err_line;
    char undo_text[PYIDE_MAX_BUF];
    int  undo_valid;
} py_buf_t;

static uint32_t *g_fb = NULL;
static size_t g_fb_cap = 0;
static int g_w = PY_INIT_W;
static int g_h = PY_INIT_H - PY_CHROME_H;
static int g_theme_idx = 0;
static py_view_t g_view = VIEW_EDITOR;
static py_modal_t g_modal = MOD_NONE;

/* Multi-tab editor buffers */
static py_buf_t g_tabs[PYIDE_MAX_TABS];
static int g_tab_count = 0;
static int g_cur_tab = 0;
static int g_editor_split_pct = 66;
static char g_output[PYIDE_MAX_OUTPUT];
static int  g_out_scroll = 0;
static int  g_out_is_err = 0;
static char g_status[192] = "Ready | Python 3.12.16 | ARexx: PYIDE.1 | Press F5 to Run";

/* Modal input */
static char g_modal_input[PYIDE_MAX_PATH] = "";
static char g_modal_title[64] = "";

/* Async script runner */
static int   g_win = -1;
static pid_t g_run_pid = -1;
static int   g_run_fd = -1;
static char  g_out_file[96];
static long  g_run_start = 0;
static size_t g_run_pos = 0;
static int   g_run_tab = 0;
static char  g_run_label[32] = "Run";
static char  g_run_tmp[64] = "/tmp/pyide_run_tmp.py";

/* REPL state */
static char g_repl_log[PYIDE_MAX_OUTPUT];
static char g_repl_input[256] = "";
static char g_repl_hist[16][256];
static int  g_repl_hist_n = 0;
static int  g_repl_hist_idx = 0;
static char g_repl_state_file[128] = "/tmp/pyide_repl_state.py";

/* Help state */
static int  g_help_idx = 0;
static char g_help_query[128] = "";
static char g_help_custom[16384] = "";
static int  g_help_use_custom = 0;
static int  g_help_scroll = 0;

/* Pip / Wheels state */
static char g_pip_text[PYIDE_MAX_OUTPUT];
static char g_pip_pkg[128] = "rich";
static int  g_pip_scroll = 0;

/* Git / GitHub state */
static char g_git_repo[PYIDE_MAX_PATH] = ".";
static char g_git_slug[128] = "KarlSheldon/AI-X";
static char g_git_text[PYIDE_MAX_OUTPUT];
static char g_git_branch[64] = "(not loaded)";
static int  g_git_scroll = 0;

/* ==================== Utilities & Drawing ==================== */
static const py_color_theme_t *th(void) { return &g_themes[g_theme_idx]; }

static int ensure_fb(int w, int h) {
    if (w < 640) w = 640;
    if (w > 1280) w = 1280;
    if (h < 360) h = 360;
    if (h > 960) h = 960;
    size_t need = (size_t)w * (size_t)h;
    if (!g_fb || need > g_fb_cap) {
        uint32_t *nb = (uint32_t *)realloc(g_fb, need * sizeof(uint32_t));
        if (!nb) return -1;
        g_fb = nb;
        g_fb_cap = need;
    }
    g_w = w;
    g_h = h;
    return 0;
}

static void rfill(int x, int y, int w, int h, uint32_t col) {
    if (!g_fb || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > g_w) w = g_w - x;
    if (y + h > g_h) h = g_h - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * g_w + x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}

static void rbox(int x, int y, int w, int h, uint32_t col) {
    rfill(x, y, w, 1, col);
    rfill(x, y + h - 1, w, 1, col);
    rfill(x, y, 1, h, col);
    rfill(x + w - 1, y, 1, h, col);
}

static void draw_ch(int x, int y, unsigned char c, uint32_t col) {
    if (!g_fb || c < 32 || c > 126) return;
    const uint8_t *g = g_bp_ascii_8x16[c - 32];
    for (int r = 0; r < 16; r++) {
        int py = y + r;
        if (py < 0 || py >= g_h) continue;
        uint8_t bits = g[r];
        for (int b = 0; b < 8; b++) {
            if (bits & (0x80U >> b)) {
                int px = x + b;
                if (px >= 0 && px < g_w) g_fb[py * g_w + px] = col;
            }
        }
    }
}

static void draw_str(int x, int y, const char *s, uint32_t col, int maxc) {
    if (!s) return;
    int n = 0;
    while (*s && (maxc < 0 || n < maxc)) {
        if (*s == '\n' || *s == '\r') break;
        draw_ch(x, y, (unsigned char)*s++, col);
        x += PY_CW;
        n++;
    }
}

static void draw_btn(int x, int y, int w, int h, const char *lbl, uint32_t bg, uint32_t fg) {
    rfill(x, y, w, h, bg);
    rbox(x, y, w, h, th()->border);
    int n = (int)strlen(lbl);
    int tx = x + (w - n * PY_CW) / 2;
    if (tx < x + 4) tx = x + 4;
    draw_str(tx, y + (h - PY_CH) / 2, lbl, fg, (w - 6) / PY_CW);
}

static void draw_text_block(int x, int y, int w, int h, const char *text, uint32_t col, int skip_lines) {
    if (!text || w <= 8 || h <= 16) return;
    int maxc = (w - 10) / PY_CW;
    int maxr = (h - 6) / PY_CH;
    if (maxc < 1 || maxr < 1) return;
    const char *p = text;
    int line_no = 0;
    int row = 0;
    while (*p && row < maxr) {
        const char *eol = strchr(p, '\n');
        int llen = eol ? (int)(eol - p) : (int)strlen(p);
        if (line_no >= skip_lines) {
            int cx = x + 6;
            int cy = y + 3 + row * PY_CH;
            int draw_n = (llen < maxc) ? llen : maxc;
            for (int i = 0; i < draw_n; i++) {
                unsigned char ch = (unsigned char)p[i];
                if (ch == '\t') { cx += PY_CW * 2; continue; }
                if (ch >= 32 && ch <= 126) draw_ch(cx, cy, ch, col);
                cx += PY_CW;
            }
            row++;
        }
        if (!eol) break;
        p = eol + 1;
        line_no++;
    }
}

static int count_lines(const char *s) {
    if (!s || !*s) return 1;
    int n = 1;
    for (const char *p = s; *p; p++) if (*p == '\n') n++;
    return n;
}

static void set_status(const char *msg) {
    snprintf(g_status, sizeof(g_status), "%s", msg ? msg : "");
}

static const char *find_python_bin(void) {
    if (access("/usr/bin/python3", X_OK) == 0) return "/usr/bin/python3";
    if (access("/usr/bin/python", X_OK) == 0) return "/usr/bin/python";
    return "python3";
}

static int run_cmd_capture(const char *cmd, char *out, size_t cap, int *exit_rc) {
    if (out && cap > 0) out[0] = '\0';
    if (g_win >= 0) {
        int pfd[2];
        if (pipe(pfd) != 0) {
            if (out && cap > 0) snprintf(out, cap, "pipe() failed: %s\n", strerror(errno));
            if (exit_rc) *exit_rc = -1;
            return -1;
        }
        pid_t pid = fork();
        if (pid < 0) {
            close(pfd[0]); close(pfd[1]);
            if (out && cap > 0) snprintf(out, cap, "fork() failed: %s\n", strerror(errno));
            if (exit_rc) *exit_rc = -1;
            return -1;
        }
        if (pid == 0) {
            (void)setpgid(0, 0);
            close(pfd[0]);
            dup2(pfd[1], STDOUT_FILENO);
            dup2(pfd[1], STDERR_FILENO);
            close(pfd[1]);
            int devnull = open("/dev/null", O_RDONLY);
            if (devnull >= 0) { dup2(devnull, STDIN_FILENO); close(devnull); }
            execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
            _exit(127);
        }
        close(pfd[1]);
        int fl = fcntl(pfd[0], F_GETFL, 0);
        if (fl >= 0) (void)fcntl(pfd[0], F_SETFL, fl | O_NONBLOCK);
        size_t pos = 0;
        int st = 0, reaped = 0, eof = 0;
        char buf[512];
        while (!reaped || !eof) {
            if (!eof) {
                for (int t = 0; t < 8; t++) {
                    ssize_t n = read(pfd[0], buf, sizeof(buf));
                    if (n > 0) {
                        if (out && pos + 1 < cap) {
                            size_t room = cap - 1 - pos;
                            size_t take = (size_t)n < room ? (size_t)n : room;
                            memcpy(out + pos, buf, take);
                            pos += take;
                            out[pos] = '\0';
                        }
                    } else if (n == 0) {
                        eof = 1;
                        break;
                    } else {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                        eof = 1;
                        break;
                    }
                }
            }
            if (!reaped) {
                pid_t w = waitpid(pid, &st, WNOHANG);
                if (w == pid || (w < 0 && errno == ECHILD)) {
                    reaped = 1;
                    continue;
                }
            }
            if (!reaped || !eof) {
                amiga_wb_event_t ev;
                if (amiga_wb_win_poll_event(g_win, &ev, 20) > 0 && ev.type == AMIGA_WB_EV_CLOSE) {
                    (void)kill(-pid, SIGTERM);
                    (void)kill(pid, SIGTERM);
                    for (int i = 0; i < 4; i++) {
                        if (waitpid(pid, &st, WNOHANG) > 0) { reaped = 1; break; }
                        usleep(10000);
                    }
                    if (!reaped) {
                        (void)kill(-pid, SIGKILL);
                        (void)kill(pid, SIGKILL);
                        (void)waitpid(pid, &st, 0);
                        reaped = 1;
                    }
                    eof = 1;
                }
            }
        }
        close(pfd[0]);
        if (out && cap > 0) out[pos] = '\0';
        int rc = WIFEXITED(st) ? WEXITSTATUS(st) : st;
        if (exit_rc) *exit_rc = rc;
        return rc;
    }
    FILE *fp = popen(cmd, "r");
    if (!fp) {
        if (out && cap > 0) snprintf(out, cap, "Failed to run: %s (%s)\n", cmd, strerror(errno));
        if (exit_rc) *exit_rc = -1;
        return -1;
    }
    size_t pos = 0;
    while (out && pos + 1 < cap) {
        size_t n = fread(out + pos, 1, cap - 1 - pos, fp);
        if (n == 0) break;
        pos += n;
    }
    if (out && cap > 0) out[pos] = '\0';
    int st = pclose(fp);
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : st;
    if (exit_rc) *exit_rc = rc;
    return rc;
}

static void shell_escape_single(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    if (j + 1 < cap) dst[j++] = '\'';
    for (size_t i = 0; src && src[i] && j + 5 < cap; i++) {
        if (src[i] == '\'') {
            memcpy(dst + j, "'\\''", 4);
            j += 4;
        } else {
            dst[j++] = src[i];
        }
    }
    if (j + 1 < cap) dst[j++] = '\'';
    dst[j] = '\0';
}

/* ==================== Buffer / File Management ==================== */
static void buf_save_undo(py_buf_t *b) {
    memcpy(b->undo_text, b->text, (size_t)b->len + 1);
    b->undo_valid = 1;
}

static void buf_undo(py_buf_t *b) {
    if (!b->undo_valid) { set_status("Nothing to undo."); return; }
    strcpy(b->text, b->undo_text);
    b->len = (int)strlen(b->text);
    if (b->cursor > b->len) b->cursor = b->len;
    b->dirty = 1;
    b->undo_valid = 0;
    set_status("Undo restored previous edit.");
}

static int buf_cursor_line_col(const py_buf_t *b, int *out_line, int *out_col) {
    int line = 0, col = 0;
    for (int i = 0; i < b->cursor && i < b->len; i++) {
        if (b->text[i] == '\n') { line++; col = 0; }
        else col++;
    }
    if (out_line) *out_line = line;
    if (out_col) *out_col = col;
    return line;
}

static int buf_line_offset(const py_buf_t *b, int target_line) {
    if (target_line <= 0) return 0;
    int line = 0;
    for (int i = 0; i < b->len; i++) {
        if (b->text[i] == '\n') {
            line++;
            if (line == target_line) return i + 1;
        }
    }
    return b->len;
}

static void buf_ensure_visible(py_buf_t *b, int visible_rows) {
    int line = 0;
    buf_cursor_line_col(b, &line, NULL);
    if (line < b->scroll_line) b->scroll_line = line;
    if (visible_rows > 1 && line >= b->scroll_line + visible_rows)
        b->scroll_line = line - visible_rows + 1;
    if (b->scroll_line < 0) b->scroll_line = 0;
}

static void buf_insert_str(py_buf_t *b, const char *s, int slen) {
    if (!s || slen <= 0 || b->len + slen >= PYIDE_MAX_BUF - 2) return;
    memmove(b->text + b->cursor + slen, b->text + b->cursor, (size_t)(b->len - b->cursor + 1));
    memcpy(b->text + b->cursor, s, (size_t)slen);
    b->cursor += slen;
    b->len += slen;
    b->dirty = 1;
    b->err_line = 0;
}

static void buf_backspace(py_buf_t *b) {
    if (b->cursor <= 0) return;
    memmove(b->text + b->cursor - 1, b->text + b->cursor, (size_t)(b->len - b->cursor + 1));
    b->cursor--;
    b->len--;
    b->dirty = 1;
}

static int open_file_into_tab(const char *path, int new_tab) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        char msg[200];
        snprintf(msg, sizeof(msg), "Cannot open %s: %s", path, strerror(errno));
        set_status(msg);
        return -1;
    }
    if (new_tab && g_tab_count < PYIDE_MAX_TABS) g_cur_tab = g_tab_count++;
    py_buf_t *b = &g_tabs[g_cur_tab];
    memset(b, 0, sizeof(*b));
    size_t n = fread(b->text, 1, PYIDE_MAX_BUF - 2, fp);
    fclose(fp);
    b->text[n] = '\0';
    b->len = (int)n;
    strncpy(b->path, path, sizeof(b->path) - 1);
    const char *sl = strrchr(path, '/');
    if (!sl) sl = strrchr(path, ':');
    strncpy(b->name, sl ? sl + 1 : path, sizeof(b->name) - 1);
    b->dirty = 0;
    b->cursor = 0;
    b->sel_anchor = -1;
    b->scroll_line = 0;
    char msg[200];
    snprintf(msg, sizeof(msg), "Opened %s (%d bytes)", b->name, b->len);
    set_status(msg);
    return 0;
}

static int save_current_tab(void) {
    py_buf_t *b = &g_tabs[g_cur_tab];
    if (!b->path[0]) {
        snprintf(b->path, sizeof(b->path), "/tmp/%s", b->name[0] ? b->name : "untitled.py");
    }
    FILE *fp = fopen(b->path, "wb");
    if (!fp) {
        char msg[200];
        snprintf(msg, sizeof(msg), "Save failed: %s", strerror(errno));
        set_status(msg);
        return -1;
    }
    fwrite(b->text, 1, (size_t)b->len, fp);
    fclose(fp);
    b->dirty = 0;
    char msg[200];
    snprintf(msg, sizeof(msg), "Saved %s (%d bytes)", b->path, b->len);
    set_status(msg);
    return 0;
}

static void add_sample_tabs(void) {
    g_tab_count = 0;
    g_cur_tab = 0;

    if (access("SYS:Examples/Python/hello_amix64.py", R_OK) == 0) {
        (void)open_file_into_tab("SYS:Examples/Python/hello_amix64.py", 1);
    } else if (access("/Examples/Python/hello_amix64.py", R_OK) == 0) {
        (void)open_file_into_tab("/Examples/Python/hello_amix64.py", 1);
    } else {
        py_buf_t *b = &g_tabs[g_tab_count++];
        memset(b, 0, sizeof(*b));
        strcpy(b->name, "hello_amix64.py");
        strcpy(b->path, "/tmp/hello_amix64.py");
        strcpy(b->text,
            "#!/usr/bin/env python3\n"
            "\"\"\"AmI x64 Python 3.12 Showcase Script.\"\"\"\n"
            "\n"
            "import hashlib, json, platform, sqlite3, ssl, sys, zlib\n"
            "\n"
            "\n"
            "@staticmethod\n"
            "def greet(name: str = \"AmI x64\") -> str:\n"
            "    return f\"Hello from {name} running Python {sys.version.split()[0]}!\"\n"
            "\n"
            "\n"
            "def main() -> None:\n"
            "    print(greet())\n"
            "    print(\"CPU / Machine :\", platform.machine())\n"
            "    print(\"OpenSSL       :\", ssl.OPENSSL_VERSION)\n"
            "    print(\"SQLite        :\", sqlite3.sqlite_version)\n"
            "    data = b\"MC68060\" * 16\n"
            "    print(\"zlib bytes    :\", len(zlib.compress(data)))\n"
            "    print(\"SHA-256       :\", hashlib.sha256(data).hexdigest()[:16])\n"
            "    print(\"JSON          :\", json.dumps({\"os\": \"AmI x64\", \"ide\": \"PyIDE\"}))\n"
            "\n"
            "\n"
            "if __name__ == \"__main__\":\n"
            "    main()\n");
        b->len = (int)strlen(b->text);
    }

    if (access("SYS:Examples/Python/arexx_workbench.py", R_OK) == 0) {
        (void)open_file_into_tab("SYS:Examples/Python/arexx_workbench.py", 1);
    } else {
        py_buf_t *b = &g_tabs[g_tab_count++];
        memset(b, 0, sizeof(*b));
        strcpy(b->name, "arexx_demo.py");
        strcpy(b->path, "/tmp/arexx_demo.py");
        strcpy(b->text,
            "#!/usr/bin/env python3\n"
            "\"\"\"Automate AmI x64 apps via the native `arexx` bridge.\"\"\"\n"
            "import arexx\n"
            "\n"
            "def main():\n"
            "    print(\"ARexx ports:\", \", \".join(arexx.ports()))\n"
            "    res = arexx.send(\"PYIDE\", \"STATUS\")\n"
            "    print(f\"PYIDE -> RC={res.rc} {res.output}\")\n"
            "\n"
            "if __name__ == \"__main__\":\n"
            "    main()\n");
        b->len = (int)strlen(b->text);
    }
    g_cur_tab = 0;
}

static void new_blank_tab(void) {
    if (g_tab_count < PYIDE_MAX_TABS) g_cur_tab = g_tab_count++;
    py_buf_t *b = &g_tabs[g_cur_tab];
    memset(b, 0, sizeof(*b));
    snprintf(b->name, sizeof(b->name), "script%d.py", g_tab_count);
    snprintf(b->path, sizeof(b->path), "/tmp/%s", b->name);
    strcpy(b->text, "# New Python 3 script\n\ndef main():\n    print(\"Hello AmI x64!\")\n\nif __name__ == \"__main__\":\n    main()\n");
    b->len = (int)strlen(b->text);
    b->sel_anchor = -1;
    b->dirty = 1;
    set_status("Created new Python buffer.");
}

/* ==================== Execution / Check / Profile ==================== */
static void stop_running(void) {
    if (g_run_pid > 0) {
        (void)kill(-g_run_pid, SIGTERM);
        (void)kill(g_run_pid, SIGTERM);
        int st = 0;
        for (int i = 0; i < 4; i++) {
            if (waitpid(g_run_pid, &st, WNOHANG) > 0) { g_run_pid = -1; break; }
            usleep(10000);
        }
        if (g_run_pid > 0) {
            (void)kill(-g_run_pid, SIGKILL);
            (void)kill(g_run_pid, SIGKILL);
            (void)waitpid(g_run_pid, &st, WNOHANG);
            g_run_pid = -1;
        }
    }
    if (g_run_fd >= 0) { close(g_run_fd); g_run_fd = -1; }
    set_status("Stopped running process.");
}

static int run_python_script(const char *mode_flag) {
    py_buf_t *b = &g_tabs[g_cur_tab];
    const char *tmp_path = "/tmp/pyide_run_tmp.py";
    FILE *fp = fopen(tmp_path, "wb");
    if (!fp) { set_status("Failed to write temp script."); return -1; }
    fwrite(b->text, 1, (size_t)b->len, fp);
    fclose(fp);

    const char *py = find_python_bin();
    char cmd[512];
    if (mode_flag && strcmp(mode_flag, "check") == 0) {
        snprintf(cmd, sizeof(cmd), "%s -S -m py_compile '%s' 2>&1", py, tmp_path);
    } else if (mode_flag && strcmp(mode_flag, "profile") == 0) {
        snprintf(cmd, sizeof(cmd), "%s -S -m cProfile -s cumtime '%s' 2>&1 | head -n 40", py, tmp_path);
    } else {
        snprintf(cmd, sizeof(cmd), "%s -u '%s' 2>&1", py, tmp_path);
    }
    int rc = 0;
    run_cmd_capture(cmd, g_output, sizeof(g_output), &rc);
    g_out_scroll = 0;
    g_out_is_err = (rc != 0);
    if (rc == 0 && mode_flag && strcmp(mode_flag, "check") == 0) {
        snprintf(g_output, sizeof(g_output), "[OK] Syntax check passed for %s (0 errors)\n", b->name);
    }
    b->err_line = (rc != 0) ? py_parse_traceback_line(g_output, NULL, 0) : 0;
    char msg[192];
    if (rc == 0) {
        snprintf(msg, sizeof(msg), "%s succeeded (RC=0) | %s",
                 (mode_flag && strcmp(mode_flag, "check") == 0) ? "Check" :
                 (mode_flag && strcmp(mode_flag, "profile") == 0) ? "Profile" : "Run",
                 b->name);
    } else {
        snprintf(msg, sizeof(msg), "Exited RC=%d%s", rc, b->err_line > 0 ? " (error line marked)" : "");
    }
    set_status(msg);
    return rc;
}

static void start_python_async(const char *mode_flag) {
    if (g_run_pid > 0 || g_run_fd >= 0) {
        stop_running();
    }
    py_buf_t *b = &g_tabs[g_cur_tab];
    FILE *fp = fopen(g_run_tmp, "wb");
    if (!fp) {
        snprintf(g_output, sizeof(g_output), "Failed to write %s: %s\n", g_run_tmp, strerror(errno));
        g_out_is_err = 1;
        set_status("Failed to write temp script.");
        return;
    }
    fwrite(b->text, 1, (size_t)b->len, fp);
    fclose(fp);

    int pfd[2];
    snprintf(g_out_file, sizeof(g_out_file), "/tmp/pyide_out_%d.txt", (int)getpid());
    pfd[1] = open(g_out_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    pfd[0] = open(g_out_file, O_RDONLY);
    if (pfd[0] < 0 || pfd[1] < 0) {
        snprintf(g_output, sizeof(g_output), "output file failed: %s\n", strerror(errno));
        g_out_is_err = 1;
        set_status("Failed to create output pipe.");
        return;
    }

    const char *py = find_python_bin();
    const char *lbl = (mode_flag && strcmp(mode_flag, "check") == 0) ? "Check" :
                      (mode_flag && strcmp(mode_flag, "profile") == 0) ? "Profile" : "Run";
    char cmd[512];
    int is_check = (mode_flag && strcmp(mode_flag, "check") == 0);
    int is_profile = (mode_flag && strcmp(mode_flag, "profile") == 0);
    if (is_profile) {
        snprintf(cmd, sizeof(cmd), "%s -B -S -m cProfile -s cumtime '%s' | head -n 40", py, g_run_tmp);
    }

    g_run_start = 0;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        snprintf(g_output, sizeof(g_output), "fork() failed: %s\n", strerror(errno));
        g_out_is_err = 1;
        set_status("Failed to spawn Python process.");
        return;
    }
    if (pid == 0) {
        (void)setpgid(0, 0);
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) { dup2(devnull, STDIN_FILENO); close(devnull); }
        if (is_check) {
            execl(py, py, "-B", "-S", "-m", "py_compile", g_run_tmp, (char *)NULL);
        } else if (is_profile) {
            execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        } else {
            execl(py, py, "-B", "-u", g_run_tmp, (char *)NULL);
        }
        _exit(127);
    }
    close(pfd[1]);

    g_run_start = 0;
    g_run_pid = pid;
    g_run_fd = pfd[0];
    g_run_pos = 0;
    g_run_tab = g_cur_tab;
    snprintf(g_run_label, sizeof(g_run_label), "%s", lbl);
    b->err_line = 0;
    g_out_scroll = 0;
    g_out_is_err = 0;
    snprintf(g_output, sizeof(g_output), "[%s] Running %s (PID %d)...\n", lbl, b->name, (int)pid);
    g_run_pos = strlen(g_output);
    char msg[192];
    snprintf(msg, sizeof(msg), "%s running %s (PID %d) - click Stop to cancel", lbl, b->name, (int)pid);
    set_status(msg);
}

static int poll_running_proc(void) {
    int changed = 0;
    if (g_run_pid > 0) {
        static long last_s = 0;
        struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
        if (g_run_start == 0) g_run_start = ts.tv_sec;
        if (ts.tv_sec - last_s >= 5) {
            last_s = ts.tv_sec;
            char dm[160];
            snprintf(dm, sizeof(dm), "%s running... %lds elapsed (Python start-up is slow under emulation; output streams in as produced) - click Stop to cancel",
                     g_run_label, (long)(ts.tv_sec - g_run_start));
            set_status(dm);
            changed = 1;
        }
    }
    if (g_run_fd >= 0) {
        char buf[1024];
        for (int tries = 0; tries < 8; tries++) {
            ssize_t n = read(g_run_fd, buf, sizeof(buf) - 1);
            if (n > 0) {
                size_t room = sizeof(g_output) - 1 - g_run_pos;
                if ((size_t)n > room) n = (ssize_t)room;
                if (n > 0) {
                    memcpy(g_output + g_run_pos, buf, (size_t)n);
                    g_run_pos += (size_t)n;
                    g_output[g_run_pos] = '\0';
                    changed = 1;
                }
            } else if (n == 0) {
                break;
            } else {
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                close(g_run_fd);
                g_run_fd = -1;
                changed = 1;
                break;
            }
        }
    }
    if (g_run_pid > 0) {
        int st = 0;
        pid_t w = waitpid(g_run_pid, &st, WNOHANG);
        if (w == g_run_pid || (w < 0 && errno == ECHILD)) {
            if (g_run_fd >= 0) {
                char buf[512];
                for (;;) {
                    ssize_t n = read(g_run_fd, buf, sizeof(buf) - 1);
                    if (n <= 0) break;
                    size_t room = sizeof(g_output) - 1 - g_run_pos;
                    if ((size_t)n > room) n = (ssize_t)room;
                    if (n > 0) {
                        memcpy(g_output + g_run_pos, buf, (size_t)n);
                        g_run_pos += (size_t)n;
                        g_output[g_run_pos] = '\0';
                    }
                }
                close(g_run_fd);
                g_run_fd = -1;
            }
            int rc = (w == g_run_pid && WIFEXITED(st)) ? WEXITSTATUS(st) :
                     (w == g_run_pid && WIFSIGNALED(st)) ? (128 + WTERMSIG(st)) : 0;
            g_run_pid = -1;
            py_buf_t *b = (g_run_tab >= 0 && g_run_tab < g_tab_count) ? &g_tabs[g_run_tab] : &g_tabs[g_cur_tab];
            g_out_is_err = (rc != 0);
            if (rc == 0 && strcmp(g_run_label, "Check") == 0) {
                snprintf(g_output, sizeof(g_output), "[OK] Syntax check passed for %s (0 errors)\n", b->name);
            }
            b->err_line = (rc != 0) ? py_parse_traceback_line(g_output, NULL, 0) : 0;
            char msg[192];
            if (rc == 0) {
                snprintf(msg, sizeof(msg), "%s succeeded (RC=0) | %s", g_run_label, b->name);
            } else {
                snprintf(msg, sizeof(msg), "Exited RC=%d%s", rc, b->err_line > 0 ? " (error line marked)" : "");
            }
            set_status(msg);
            changed = 1;
        }
    }
    return changed;
}

/* ==================== REPL ==================== */
static void repl_append(const char *s) {
    size_t cur = strlen(g_repl_log);
    size_t add = strlen(s);
    if (cur + add + 16 >= sizeof(g_repl_log)) {
        size_t keep = sizeof(g_repl_log) / 2;
        memmove(g_repl_log, g_repl_log + cur - keep, keep + 1);
        cur = strlen(g_repl_log);
    }
    strncat(g_repl_log, s, sizeof(g_repl_log) - cur - 1);
}

static void repl_eval(const char *expr) {
    if (!expr || !*expr) return;
    if (g_repl_hist_n < 16) strcpy(g_repl_hist[g_repl_hist_n++], expr);
    else {
        memmove(g_repl_hist[0], g_repl_hist[1], 15 * sizeof(g_repl_hist[0]));
        strcpy(g_repl_hist[15], expr);
    }
    g_repl_hist_idx = g_repl_hist_n;

    char header[300];
    snprintf(header, sizeof(header), ">>> %s\n", expr);
    repl_append(header);

    char esc_expr[640];
    shell_escape_single(expr, esc_expr, sizeof(esc_expr));
    char cmd[1400];
    snprintf(cmd, sizeof(cmd),
        "%s -B -c \"import os,code,sys\n"
        "p='%s'\n"
        "src=%s\n"
        "ns={'__name__':'__repl__'}\n"
        "if os.path.exists(p):\n"
        "  try: exec(open(p).read(), ns)\n"
        "  except Exception: pass\n"
        "try:\n"
        "  _v=eval(src, ns)\n"
        "  if _v is not None: print(repr(_v))\n"
        "except SyntaxError:\n"
        "  exec(src, ns)\n"
        "  try:\n"
        "    with open(p,'a') as _f: _f.write(src+'\\n')\n"
        "  except Exception: pass\n"
        "\" 2>&1",
        find_python_bin(), g_repl_state_file, esc_expr);
    char res[4096];
    int rc = 0;
    run_cmd_capture(cmd, res, sizeof(res), &rc);
    if (res[0]) repl_append(res);
    set_status(rc == 0 ? "REPL evaluated OK." : "REPL raised an exception.");
}

/* ==================== Help / pydoc ==================== */
static void help_run_pydoc(const char *topic) {
    if (!topic || !*topic) return;
    char esc[256];
    shell_escape_single(topic, esc, sizeof(esc));
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "PAGER=cat %s -B -m pydoc %s 2>&1 | head -n 180", find_python_bin(), esc);
    int rc = 0;
    run_cmd_capture(cmd, g_help_custom, sizeof(g_help_custom), &rc);
    g_help_use_custom = 1;
    g_help_scroll = 0;
    set_status(rc == 0 ? "Loaded pydoc documentation." : "pydoc lookup finished.");
}

/* ==================== Pip / Wheels ==================== */
static void pip_load_manifest(void) {
    FILE *fp = fopen("/usr/share/python-wheels/MANIFEST.txt", "rb");
    if (!fp) fp = fopen("/sys/usr/share/python-wheels/MANIFEST.txt", "rb");
    if (fp) {
        char buf[PYIDE_MAX_OUTPUT - 256];
        size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
        fclose(fp);
        buf[n] = '\0';
        int cnt = 0;
        for (size_t i = 0; i < n; i++) if (buf[i] == '\n') cnt++;
        snprintf(g_pip_text, sizeof(g_pip_text),
                 "AmI x64 Python 3.12 Bundled Pure-Python Wheels (%d installed & cached)\n"
                 "Wheelhouse: /usr/share/python-wheels/ (offline pip ready)\n"
                 "=====================================================================\n%s",
                 cnt, buf);
        g_pip_scroll = 0;
        set_status("Loaded bundled wheelhouse (48 wheels ready to import).");
    } else {
        strcpy(g_pip_text, "Offline wheelhouse: /usr/share/python-wheels/\nClick 'Refresh' to query pip list.\n");
        set_status("MANIFEST.txt not found.");
    }
}

static void pip_refresh_list(void) {
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "%s -m pip list --format=columns 2>&1", find_python_bin());
    int rc = 0;
    run_cmd_capture(cmd, g_pip_text, sizeof(g_pip_text), &rc);
    if (rc != 0 || !g_pip_text[0]) {
        pip_load_manifest();
    } else {
        set_status("Updated installed Python packages list.");
    }
    g_pip_scroll = 0;
}

static void pip_install_offline(const char *pkg) {
    if (!pkg || !*pkg) return;
    char esc[256];
    shell_escape_single(pkg, esc, sizeof(esc));
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
             "%s -m pip install --no-index --find-links=/usr/share/python-wheels %s 2>&1",
             find_python_bin(), esc);
    int rc = 0;
    run_cmd_capture(cmd, g_pip_text, sizeof(g_pip_text), &rc);
    g_pip_scroll = 0;
    set_status(rc == 0 ? "Wheel installed from local wheelhouse." : "Offline pip install failed.");
}

static void pip_show_pkg(const char *pkg) {
    if (!pkg || !*pkg) return;
    char esc[256];
    shell_escape_single(pkg, esc, sizeof(esc));
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "%s -m pip show %s 2>&1", find_python_bin(), esc);
    int rc = 0;
    run_cmd_capture(cmd, g_pip_text, sizeof(g_pip_text), &rc);
    g_pip_scroll = 0;
    set_status(rc == 0 ? "Showing package metadata." : "Package not found.");
}

/* ==================== Git & GitHub ==================== */
static void git_run_op(const char *subcmd, const char *arg) {
    char repo_esc[320];
    shell_escape_single(g_git_repo, repo_esc, sizeof(repo_esc));
    char br_cmd[512];
    snprintf(br_cmd, sizeof(br_cmd), "git -C %s rev-parse --abbrev-ref HEAD 2>/dev/null", repo_esc);
    int brc = 0;
    run_cmd_capture(br_cmd, g_git_branch, sizeof(g_git_branch), &brc);
    size_t bl = strlen(g_git_branch);
    while (bl > 0 && (g_git_branch[bl - 1] == '\n' || g_git_branch[bl - 1] == '\r')) g_git_branch[--bl] = '\0';
    if (brc != 0 || !g_git_branch[0]) strcpy(g_git_branch, "(no repo)");

    char cmd[1024];
    if (strcmp(subcmd, "status") == 0) {
        snprintf(cmd, sizeof(cmd), "git -C %s status -sb 2>&1; echo '--- Recent Commits ---'; git -C %s log --oneline -n 10 2>&1", repo_esc, repo_esc);
    } else if (strcmp(subcmd, "diff") == 0) {
        snprintf(cmd, sizeof(cmd), "git -C %s diff --stat 2>&1; echo '---'; git -C %s diff 2>&1 | head -n 120", repo_esc, repo_esc);
    } else if (strcmp(subcmd, "stage") == 0) {
        snprintf(cmd, sizeof(cmd), "git -C %s add -A 2>&1 && git -C %s status -sb 2>&1", repo_esc, repo_esc);
    } else if (strcmp(subcmd, "commit") == 0) {
        char m_esc[320];
        shell_escape_single(arg && *arg ? arg : "Update from AmI x64 PyIDE", m_esc, sizeof(m_esc));
        snprintf(cmd, sizeof(cmd), "git -C %s add -A 2>&1 && git -C %s commit -m %s 2>&1", repo_esc, repo_esc, m_esc);
    } else if (strcmp(subcmd, "pull") == 0) {
        snprintf(cmd, sizeof(cmd), "git -C %s pull --ff-only 2>&1", repo_esc);
    } else if (strcmp(subcmd, "push") == 0) {
        snprintf(cmd, sizeof(cmd), "git -C %s push 2>&1", repo_esc);
    } else if (strcmp(subcmd, "clone") == 0) {
        char u_esc[384];
        shell_escape_single(arg && *arg ? arg : "", u_esc, sizeof(u_esc));
        snprintf(cmd, sizeof(cmd), "git clone %s 2>&1", u_esc);
    } else {
        return;
    }
    int rc = 0;
    run_cmd_capture(cmd, g_git_text, sizeof(g_git_text), &rc);
    g_git_scroll = 0;
    char msg[160];
    snprintf(msg, sizeof(msg), "git %s %s (RC=%d)", subcmd, rc == 0 ? "OK" : "failed", rc);
    set_status(msg);
}

static void github_query_api(const char *slug) {
    if (!slug || !*slug) return;
    char esc[256];
    shell_escape_single(slug, esc, sizeof(esc));
    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
        "%s -B -c \"import json, urllib.request\n"
        "url='https://api.github.com/repos/' + %s\n"
        "req=urllib.request.Request(url, headers={'User-Agent':'AmI-x64-PyIDE/1.0'})\n"
        "with urllib.request.urlopen(req, timeout=15) as r:\n"
        "    d=json.loads(r.read().decode())\n"
        "print('Repository  :', d.get('full_name'))\n"
        "print('Description :', d.get('description'))\n"
        "print('Default Br  :', d.get('default_branch'))\n"
        "print('Stars/Forks :', d.get('stargazers_count'), '/', d.get('forks_count'))\n"
        "print('Open Issues :', d.get('open_issues_count'))\n"
        "print('License     :', (d.get('license') or {}).get('spdx_id', 'n/a'))\n"
        "print('Clone URL   :', d.get('clone_url'))\n"
        "\" 2>&1",
        find_python_bin(), esc);
    int rc = 0;
    run_cmd_capture(cmd, g_git_text, sizeof(g_git_text), &rc);
    g_git_scroll = 0;
    set_status(rc == 0 ? "Loaded GitHub repository metadata." : "GitHub API request failed.");
}

/* ==================== ARexx Command Handler ==================== */
static int handle_rexx_cmd(const char *raw, char *rep, size_t rep_cap, int *quit_flag) {
    if (!raw) { snprintf(rep, rep_cap, "ERR empty"); return 10; }
    while (*raw && isspace((unsigned char)*raw)) raw++;
    char cmd[512];
    strncpy(cmd, raw, sizeof(cmd) - 1);
    cmd[sizeof(cmd) - 1] = '\0';
    size_t l = strlen(cmd);
    while (l > 0 && isspace((unsigned char)cmd[l - 1])) cmd[--l] = '\0';

    if (strcasecmp(cmd, "STATUS") == 0) {
        py_buf_t *b = &g_tabs[g_cur_tab];
        snprintf(rep, rep_cap, "OK tab=%s file=%s lines=%d theme=%s",
                 g_view_names[g_view], b->name, count_lines(b->text), th()->name);
        return 0;
    }
    if (strcasecmp(cmd, "NEW") == 0) {
        new_blank_tab(); g_view = VIEW_EDITOR;
        snprintf(rep, rep_cap, "OK %s", g_tabs[g_cur_tab].name);
        return 0;
    }
    if (strncasecmp(cmd, "OPEN ", 5) == 0) {
        int r = open_file_into_tab(cmd + 5, 1);
        g_view = VIEW_EDITOR;
        snprintf(rep, rep_cap, "%s %.200s", r == 0 ? "OK" : "ERR", cmd + 5);
        return r == 0 ? 0 : 10;
    }
    if (strcasecmp(cmd, "SAVE") == 0) {
        int r = save_current_tab();
        snprintf(rep, rep_cap, "%s %.200s", r == 0 ? "OK" : "ERR", g_tabs[g_cur_tab].path);
        return r == 0 ? 0 : 10;
    }
    if (strcasecmp(cmd, "RUN") == 0) {
        int r = run_python_script(NULL);
        g_view = VIEW_EDITOR;
        snprintf(rep, rep_cap, "%s RC=%d", r == 0 ? "OK" : "ERR", r);
        return r;
    }
    if (strcasecmp(cmd, "CHECK") == 0) {
        int r = run_python_script("check");
        g_view = VIEW_EDITOR;
        snprintf(rep, rep_cap, "%s RC=%d", r == 0 ? "OK" : "ERR", r);
        return r;
    }
    if (strcasecmp(cmd, "PROFILE") == 0) {
        int r = run_python_script("profile");
        g_view = VIEW_EDITOR;
        snprintf(rep, rep_cap, "%s RC=%d", r == 0 ? "OK" : "ERR", r);
        return r;
    }
    if (strncasecmp(cmd, "EXEC ", 5) == 0) {
        repl_eval(cmd + 5);
        g_view = VIEW_REPL;
        snprintf(rep, rep_cap, "OK evaluated");
        return 0;
    }
    if (strncasecmp(cmd, "TAB ", 4) == 0) {
        const char *tn = cmd + 4;
        if (strcasecmp(tn, "editor") == 0) g_view = VIEW_EDITOR;
        else if (strcasecmp(tn, "repl") == 0) g_view = VIEW_REPL;
        else if (strcasecmp(tn, "help") == 0) g_view = VIEW_HELP;
        else if (strcasecmp(tn, "pip") == 0 || strcasecmp(tn, "wheels") == 0) { g_view = VIEW_PIP; pip_refresh_list(); }
        else if (strcasecmp(tn, "git") == 0 || strcasecmp(tn, "github") == 0) { g_view = VIEW_GIT; git_run_op("status", NULL); }
        snprintf(rep, rep_cap, "OK tab=%s", g_view_names[g_view]);
        return 0;
    }
    if (strncasecmp(cmd, "HELP", 4) == 0) {
        const char *q = (cmd[4] == ' ') ? cmd + 5 : "welcome";
        int idx = py_help_find_topic(q);
        g_view = VIEW_HELP;
        if (idx >= 0) { g_help_idx = idx; g_help_use_custom = 0; snprintf(rep, rep_cap, "OK topic=%s", py_help_get_topic(idx)->id); }
        else { help_run_pydoc(q); snprintf(rep, rep_cap, "OK pydoc=%.200s", q); }
        return 0;
    }
    if (strcasecmp(cmd, "PIP LIST") == 0) {
        pip_refresh_list(); g_view = VIEW_PIP;
        snprintf(rep, rep_cap, "OK pip list loaded");
        return 0;
    }
    if (strncasecmp(cmd, "PIP INSTALL ", 12) == 0) {
        pip_install_offline(cmd + 12); g_view = VIEW_PIP;
        snprintf(rep, rep_cap, "OK pip install %.200s", cmd + 12);
        return 0;
    }
    if (strcasecmp(cmd, "GIT STATUS") == 0) { git_run_op("status", NULL); g_view = VIEW_GIT; snprintf(rep, rep_cap, "OK branch=%s", g_git_branch); return 0; }
    if (strcasecmp(cmd, "GIT PULL") == 0)   { git_run_op("pull", NULL);   g_view = VIEW_GIT; snprintf(rep, rep_cap, "OK pull"); return 0; }
    if (strcasecmp(cmd, "GIT PUSH") == 0)   { git_run_op("push", NULL);   g_view = VIEW_GIT; snprintf(rep, rep_cap, "OK push"); return 0; }
    if (strncasecmp(cmd, "GIT COMMIT ", 11) == 0) { git_run_op("commit", cmd + 11); g_view = VIEW_GIT; snprintf(rep, rep_cap, "OK commit"); return 0; }
    if (strncasecmp(cmd, "GIT CLONE ", 10) == 0)  { git_run_op("clone", cmd + 10);  g_view = VIEW_GIT; snprintf(rep, rep_cap, "OK clone"); return 0; }
    if (strncasecmp(cmd, "THEME ", 6) == 0) {
        g_theme_idx = (strcasecmp(cmd + 6, "light") == 0) ? 1 : 0;
        snprintf(rep, rep_cap, "OK theme=%s", th()->name);
        return 0;
    }
    if (strcasecmp(cmd, "QUIT") == 0) {
        if (quit_flag) *quit_flag = 1;
        snprintf(rep, rep_cap, "OK quitting");
        return 0;
    }
    snprintf(rep, rep_cap, "ERR unknown command: %.200s", cmd);
    return 10;
}

/* ==================== UI Rendering ==================== */
static void render_editor_view(int y0, int h) {
    const py_color_theme_t *t = th();
    /* Sub-tab strip for open Python files */
    rfill(0, y0, g_w, PY_SUBTAB_H, t->bg_gutter);
    rfill(0, y0 + PY_SUBTAB_H - 1, g_w, 1, t->border);
    int tx = 6;
    for (int i = 0; i < g_tab_count; i++) {
        char lbl[80];
        snprintf(lbl, sizeof(lbl), "%.63s%s", g_tabs[i].name, g_tabs[i].dirty ? "*" : "");
        int tw = (int)strlen(lbl) * PY_CW + 20;
        uint32_t bg = (i == g_cur_tab) ? t->bg_tab_sel : t->bg_tab;
        uint32_t fg = (i == g_cur_tab) ? 0xFFFFFFFFU : t->fg_dim;
        rfill(tx, y0 + 2, tw, PY_SUBTAB_H - 3, bg);
        rbox(tx, y0 + 2, tw, PY_SUBTAB_H - 3, t->border);
        draw_str(tx + 10, y0 + 5, lbl, fg, (tw - 8) / PY_CW);
        tx += tw + 4;
    }
    draw_btn(tx + 2, y0 + 2, 28, PY_SUBTAB_H - 4, "+", t->bg_btn, t->fg);

    int body_y = y0 + PY_SUBTAB_H;
    int body_h = h - PY_SUBTAB_H;
    int ed_h = (body_h * g_editor_split_pct) / 100;
    int con_y = body_y + ed_h;
    int con_h = body_h - ed_h;

    /* Editor pane with syntax highlighting & line numbers */
    rfill(0, body_y, g_w, ed_h, t->bg);
    rfill(0, body_y, PY_GUTTER_W, ed_h, t->bg_gutter);
    rfill(PY_GUTTER_W, body_y, 1, ed_h, t->border);

    py_buf_t *b = &g_tabs[g_cur_tab];
    int cur_line = 0, cur_col = 0;
    buf_cursor_line_col(b, &cur_line, &cur_col);
    int vis_rows = (ed_h - 6) / PY_CH;
    if (vis_rows < 1) vis_rows = 1;
    buf_ensure_visible(b, vis_rows);

    int tq = 0;
    const char *p = b->text;
    int line_no = 0;
    int row = 0;
    int maxc = (g_w - PY_GUTTER_W - 16) / PY_CW;
    if (maxc < 10) maxc = 10;
    static uint8_t kinds[1024];

    while (row < vis_rows) {
        const char *eol = strchr(p, '\n');
        int llen = eol ? (int)(eol - p) : (int)strlen(p);
        int hlen = (llen < 1020) ? llen : 1020;
        memset(kinds, 0, (size_t)hlen);
        py_highlight_line(p, hlen, &tq, kinds);

        if (line_no >= b->scroll_line) {
            int ry = body_y + 4 + row * PY_CH;
            if (line_no == cur_line) {
                rfill(PY_GUTTER_W + 1, ry, g_w - PY_GUTTER_W - 1, PY_CH, t->bg_active_line);
            }
            if (b->err_line > 0 && line_no + 1 == b->err_line) {
                rfill(2, ry + 4, 8, 8, t->fg_err);
            }
            char lnum[12];
            snprintf(lnum, sizeof(lnum), "%3d", line_no + 1);
            draw_str(10, ry, lnum, (line_no == cur_line) ? t->fg_accent : t->fg_dim, 4);

            int sel0 = -1, sel1 = -1;
            if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
                sel0 = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
                sel1 = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
            }
            int line_off = (int)(p - b->text);
            int cx = PY_GUTTER_W + 8;
            int draw_n = (hlen < maxc) ? hlen : maxc;
            for (int i = 0; i < draw_n; i++) {
                unsigned char ch = (unsigned char)p[i];
                int is_sel = (sel0 >= 0 && line_off + i >= sel0 && line_off + i < sel1);
                if (ch == '\t') {
                    if (is_sel) rfill(cx, ry, PY_CW * 4, PY_CH, 0xFF285898U);
                    cx += PY_CW * 4;
                    continue;
                }
                if (is_sel) rfill(cx, ry, PY_CW, PY_CH, 0xFF285898U);
                if (ch >= 32 && ch <= 126) {
                    draw_ch(cx, ry, ch, is_sel ? 0xFFFFFFFFU : py_tok_color(t, kinds[i]));
                }
                cx += PY_CW;
            }
            if (line_no == cur_line) {
                int caret_x = PY_GUTTER_W + 8 + cur_col * PY_CW;
                if (caret_x < g_w - 4) rfill(caret_x, ry, 2, PY_CH, t->fg_accent);
            }
            row++;
        }
        if (!eol) break;
        p = eol + 1;
        line_no++;
    }

    /* Output / Console pane */
    rfill(0, con_y, g_w, 22, t->bg_panel);
    rfill(0, con_y, g_w, 1, t->border);
    rfill(0, con_y + 21, g_w, 1, t->border);
    draw_str(8, con_y + 3, "Output Console (F5 Run | F6 Check | Click traceback to jump)", t->fg_accent, 72);
    draw_btn(g_w - 224, con_y + 2, 68, 18, "Run", t->bg_btn_accent, 0xFFFFFFFFU);
    draw_btn(g_w - 150, con_y + 2, 68, 18, "Check", t->bg_btn, t->fg);
    draw_btn(g_w - 76,  con_y + 2, 68, 18, "Clear", t->bg_btn, t->fg);

    rfill(0, con_y + 22, g_w, con_h - 22, t->bg_input);
    draw_text_block(4, con_y + 22, g_w - 8, con_h - 24, g_output,
                    g_out_is_err ? t->fg_err : t->fg_ok, g_out_scroll);
}

static void render_repl_view(int y0, int h) {
    const py_color_theme_t *t = th();
    rfill(0, y0, g_w, 28, t->bg_panel);
    rfill(0, y0 + 27, g_w, 1, t->border);
    draw_str(10, y0 + 6, "Interactive Python 3.12 REPL", t->fg_accent, 40);
    draw_btn(g_w - 304, y0 + 4, 88, 20, "sys info", t->bg_btn, t->fg);
    draw_btn(g_w - 208, y0 + 4, 100, 20, "arexx.ports", t->bg_btn, t->fg);
    draw_btn(g_w - 100, y0 + 4, 88, 20, "Clear", t->bg_btn, t->fg);

    int log_h = h - 28 - 34;
    rfill(0, y0 + 28, g_w, log_h, t->bg_input);
    draw_text_block(6, y0 + 30, g_w - 12, log_h - 4, g_repl_log, t->fg, 0);

    int iy = y0 + h - 34;
    rfill(0, iy, g_w, 34, t->bg_panel);
    rfill(0, iy, g_w, 1, t->border);
    draw_str(8, iy + 9, ">>>", t->fg_ok, 4);
    rfill(40, iy + 6, g_w - 128, 22, t->bg_input);
    rbox(40, iy + 6, g_w - 128, 22, t->border);
    draw_str(46, iy + 9, g_repl_input, t->fg, (g_w - 140) / PY_CW);
    int cx = 46 + (int)strlen(g_repl_input) * PY_CW;
    if (cx < g_w - 94) rfill(cx, iy + 9, 2, 16, t->fg_accent);
    draw_btn(g_w - 80, iy + 6, 70, 22, "Eval", t->bg_btn_accent, 0xFFFFFFFFU);
}

static void render_help_view(int y0, int h) {
    const py_color_theme_t *t = th();
    rfill(0, y0, g_w, 32, t->bg_panel);
    rfill(0, y0 + 31, g_w, 1, t->border);
    draw_str(10, y0 + 8, "Search / pydoc:", t->fg_dim, 16);
    rfill(142, y0 + 5, g_w - 340, 22, t->bg_input);
    rbox(142, y0 + 5, g_w - 340, 22, t->border);
    draw_str(148, y0 + 8, g_help_query, t->fg, (g_w - 352) / PY_CW);
    draw_btn(g_w - 188, y0 + 5, 84, 22, "Search", t->bg_btn, t->fg);
    draw_btn(g_w - 96,  y0 + 5, 84, 22, "pydoc", t->bg_btn_accent, 0xFFFFFFFFU);

    int body_y = y0 + 32;
    int body_h = h - 32;
    rfill(0, body_y, PY_SIDE_W, body_h, t->bg_gutter);
    rfill(PY_SIDE_W, body_y, 1, body_h, t->border);
    int cnt = py_help_topic_count();
    for (int i = 0; i < cnt; i++) {
        const py_help_topic_t *tp = py_help_get_topic(i);
        int ry = body_y + 8 + i * 28;
        int sel = (!g_help_use_custom && i == g_help_idx);
        rfill(6, ry, PY_SIDE_W - 12, 24, sel ? t->bg_tab_sel : t->bg_panel);
        rbox(6, ry, PY_SIDE_W - 12, 24, t->border);
        draw_str(12, ry + 4, tp->title, sel ? 0xFFFFFFFFU : t->fg, 28);
    }

    rfill(PY_SIDE_W + 1, body_y, g_w - PY_SIDE_W - 1, body_h, t->bg);
    const char *text = g_help_use_custom ? g_help_custom : py_help_get_topic(g_help_idx)->body;
    draw_text_block(PY_SIDE_W + 10, body_y + 6, g_w - PY_SIDE_W - 20, body_h - 12,
                    text, t->fg, g_help_scroll);
}

static void render_pip_view(int y0, int h) {
    const py_color_theme_t *t = th();
    rfill(0, y0, g_w, 34, t->bg_panel);
    rfill(0, y0 + 33, g_w, 1, t->border);
    draw_str(10, y0 + 9, "Package:", t->fg_dim, 9);
    rfill(82, y0 + 6, 230, 22, t->bg_input);
    rbox(82, y0 + 6, 230, 22, t->border);
    draw_str(88, y0 + 9, g_pip_pkg, t->fg, 26);
    draw_btn(322, y0 + 6, 118, 22, "Install Wheel", t->bg_btn_accent, 0xFFFFFFFFU);
    draw_btn(448, y0 + 6, 92, 22, "Show Info", t->bg_btn, t->fg);
    draw_btn(548, y0 + 6, 92, 22, "Refresh", t->bg_btn, t->fg);
    draw_str(654, y0 + 9, "/usr/share/python-wheels", t->fg_dim, 38);

    rfill(0, y0 + 34, g_w, h - 34, t->bg_input);
    draw_text_block(8, y0 + 38, g_w - 16, h - 42, g_pip_text, t->fg, g_pip_scroll);
}

static void render_git_view(int y0, int h) {
    const py_color_theme_t *t = th();
    rfill(0, y0, g_w, 60, t->bg_panel);
    rfill(0, y0 + 59, g_w, 1, t->border);
    draw_str(10, y0 + 7, "Repo:", t->fg_dim, 6);
    draw_str(56, y0 + 7, g_git_repo, t->fg, 36);
    draw_str(360, y0 + 7, "Branch:", t->fg_dim, 8);
    draw_str(422, y0 + 7, g_git_branch, t->fg_ok, 18);
    draw_str(580, y0 + 7, "GitHub:", t->fg_dim, 8);
    draw_str(642, y0 + 7, g_git_slug, t->fg_accent, 34);

    int bx = 8, by = y0 + 30;
    draw_btn(bx, by, 78, 22, "Status", t->bg_btn_accent, 0xFFFFFFFFU); bx += 84;
    draw_btn(bx, by, 68, 22, "Diff",   t->bg_btn, t->fg); bx += 74;
    draw_btn(bx, by, 78, 22, "Stage",  t->bg_btn, t->fg); bx += 84;
    draw_btn(bx, by, 84, 22, "Commit", t->bg_btn, t->fg); bx += 90;
    draw_btn(bx, by, 68, 22, "Pull",   t->bg_btn, t->fg); bx += 74;
    draw_btn(bx, by, 68, 22, "Push",   t->bg_btn, t->fg); bx += 74;
    draw_btn(bx, by, 78, 22, "Clone",  t->bg_btn, t->fg); bx += 84;
    draw_btn(bx, by, 98, 22, "GH API", t->bg_btn_accent, 0xFFFFFFFFU); bx += 104;
    draw_btn(bx, by, 128, 22, "AmIGitHub", t->bg_btn, t->fg);

    rfill(0, y0 + 60, g_w, h - 60, t->bg_input);
    draw_text_block(8, y0 + 64, g_w - 16, h - 68, g_git_text, t->fg, g_git_scroll);
}

static void render_modal(void) {
    if (g_modal == MOD_NONE) return;
    const py_color_theme_t *t = th();
    int mw = 520, mh = (g_modal == MOD_ABOUT) ? 200 : 140;
    int mx = (g_w - mw) / 2;
    int my = (g_h - mh) / 2;
    rfill(mx + 4, my + 4, mw, mh, 0xFF090C14U);
    rfill(mx, my, mw, mh, t->bg_panel);
    rbox(mx, my, mw, mh, t->fg_accent);
    rfill(mx, my, mw, 26, t->bg_tab_sel);
    draw_str(mx + 12, my + 5, g_modal_title, 0xFFFFFFFFU, 56);

    if (g_modal == MOD_ABOUT) {
        draw_str(mx + 18, my + 44, "AmI x64 PyIDE 1.0 - Python 3.12 IDE for MC68060", t->fg_accent, 58);
        draw_str(mx + 18, my + 70, "CPython 3.12.16 + OpenSSL 3 + SQLite 3 + libffi + expat", t->fg, 58);
        draw_str(mx + 18, my + 94, "Bundled pure-Python wheels + ARexx (PYIDE.1) + GitHub", t->fg, 58);
        draw_str(mx + 18, my + 118, "Part of AmI x64 OS (GNU GPLv3 / PSF / MIT notices)", t->fg_dim, 58);
        draw_btn(mx + mw - 104, my + mh - 36, 86, 24, "OK", t->bg_btn_accent, 0xFFFFFFFFU);
        return;
    }

    rfill(mx + 16, my + 48, mw - 32, 26, t->bg_input);
    rbox(mx + 16, my + 48, mw - 32, 26, t->border);
    draw_str(mx + 22, my + 53, g_modal_input, t->fg, 58);
    draw_btn(mx + mw - 192, my + mh - 38, 84, 26, "OK", t->bg_btn_accent, 0xFFFFFFFFU);
    draw_btn(mx + mw - 98,  my + mh - 38, 84, 26, "Cancel", t->bg_btn, t->fg);
}

static void render_ui(int win) {
    if (!g_fb) return;
    const py_color_theme_t *t = th();
    rfill(0, 0, g_w, g_h, t->bg);

    /* Top workspace tab bar */
    rfill(0, 0, g_w, PY_TOP_H, t->bg_panel);
    rfill(0, PY_TOP_H - 1, g_w, 1, t->border);
    int tx = 6;
    for (int i = 0; i < 5; i++) {
        int tw = (int)strlen(g_view_names[i]) * PY_CW + 24;
        uint32_t bg = (i == (int)g_view) ? t->bg_tab_sel : t->bg_tab;
        uint32_t fg = (i == (int)g_view) ? 0xFFFFFFFFU : t->fg_dim;
        rfill(tx, 3, tw, PY_TOP_H - 4, bg);
        rbox(tx, 3, tw, PY_TOP_H - 4, t->border);
        draw_str(tx + 12, 6, g_view_names[i], fg, (tw - 8) / PY_CW);
        tx += tw + 5;
    }
    draw_str(g_w - 252, 6, "Python 3.12.16 | ARexx: PYIDE", t->fg_dim, 32);

    int body_y = PY_TOP_H;
    int body_h = g_h - PY_TOP_H - PY_STAT_H;
    switch (g_view) {
        case VIEW_EDITOR: render_editor_view(body_y, body_h); break;
        case VIEW_REPL:   render_repl_view(body_y, body_h);   break;
        case VIEW_HELP:   render_help_view(body_y, body_h);   break;
        case VIEW_PIP:    render_pip_view(body_y, body_h);    break;
        case VIEW_GIT:    render_git_view(body_y, body_h);    break;
    }

    /* Status bar */
    int sy = g_h - PY_STAT_H;
    rfill(0, sy, g_w, PY_STAT_H, t->bg_panel);
    rfill(0, sy, g_w, 1, t->border);
    py_buf_t *b = &g_tabs[g_cur_tab];
    int ln = 0, cl = 0;
    buf_cursor_line_col(b, &ln, &cl);
    char right[64];
    snprintf(right, sizeof(right), "Ln %d Col %d | %s", ln + 1, cl + 1, t->name);
    draw_str(10, sy + 4, g_status, t->fg, (g_w - 270) / PY_CW);
    draw_str(g_w - (int)strlen(right) * PY_CW - 12, sy + 4, right, t->fg_accent, 34);

    render_modal();
    amiga_wb_win_blit(win, g_fb, (unsigned long)g_w, (unsigned long)g_h);
}

static void setup_chrome(int win) {
    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 6;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Run");
    strcpy(ms.menu_titles[3], "Python");
    strcpy(ms.menu_titles[4], "GitHub");
    strcpy(ms.menu_titles[5], "Help");

    int k = 0;
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "New Script (Ctrl+N)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open File...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save (Ctrl+S)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save As...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");

    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Undo (Ctrl+Z)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Cut (Ctrl+X)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Copy (Ctrl+C)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Paste (Ctrl+V)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Select All (Ctrl+A)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Find / Goto...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Toggle Theme (F9)");

    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Run Script (F5)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Check Syntax (F6)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Profile (cProfile)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Stop Process");

    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Open REPL Console");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Packages / Pip Wheels");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Run ARexx Demo");

    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Git Status");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Git Diff");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Commit Changes...");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Pull / Update");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Push");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Clone Repo...");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Query GitHub API");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Open AmIGitHub");

    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Built-in Help (F1)");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "ARexx Bridge Reference");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Bundled Wheels Guide");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "About AmI x64 PyIDE");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 64; tb.tile_h = 26; tb.pad = 4; tb.gap = 3; tb.count = 14;
    const struct { uint16_t id, icon; const char *lbl; const char *tip; } btns[14] = {
        { 1,  1,  "New",    "New Python script" },
        { 2,  2,  "Open",   "Open .py file" },
        { 3,  3,  "Save",   "Save script (Ctrl+S)" },
        { 4,  5,  "Run",    "Run script (F5)" },
        { 5,  9,  "Check",  "Syntax check (F6)" },
        { 6,  14, "Prof",   "Profile with cProfile" },
        { 7,  8,  "Stop",   "Stop process" },
        { 8,  11, "REPL",   "Interactive REPL" },
        { 9,  16, "Help",   "Built-in Help (F1)" },
        { 10, 12, "Pip",    "Pip & wheelhouse" },
        { 11, 20, "Git",    "GitHub / Git status" },
        { 12, 6,  "Push",   "git push" },
        { 13, 18, "ARexx",  "ARexx demo & docs" },
        { 14, 22, "Theme",  "Toggle Dark/Light (F9)" },
    };
    for (int i = 0; i < 14; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010; /* TBF_SHOWLABEL */
        tb.tiles[i].gfx_type = 3;   /* TBG_BUILTIN */
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strncpy(tb.tiles[i].label, btns[i].lbl, sizeof(tb.tiles[i].label) - 1);
        strncpy(tb.tiles[i].tooltip, btns[i].tip, sizeof(tb.tiles[i].tooltip) - 1);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);
}

static void open_modal(py_modal_t m, const char *title, const char *init_val) {
    g_modal = m;
    strncpy(g_modal_title, title, sizeof(g_modal_title) - 1);
    strncpy(g_modal_input, init_val ? init_val : "", sizeof(g_modal_input) - 1);
}

static void confirm_modal(void) {
    py_modal_t m = g_modal;
    g_modal = MOD_NONE;
    if (m == MOD_OPEN && g_modal_input[0]) {
        (void)open_file_into_tab(g_modal_input, 1);
        g_view = VIEW_EDITOR;
    } else if (m == MOD_SAVEAS && g_modal_input[0]) {
        strncpy(g_tabs[g_cur_tab].path, g_modal_input, PYIDE_MAX_PATH - 1);
        const char *sl = strrchr(g_modal_input, '/');
        strncpy(g_tabs[g_cur_tab].name, sl ? sl + 1 : g_modal_input, 63);
        (void)save_current_tab();
    } else if (m == MOD_FIND && g_modal_input[0]) {
        py_buf_t *b = &g_tabs[g_cur_tab];
        if (isdigit((unsigned char)g_modal_input[0])) {
            int ln = atoi(g_modal_input);
            if (ln > 0) {
                b->cursor = buf_line_offset(b, ln - 1);
                set_status("Jumped to line.");
            }
        } else {
            char *hit = strcasestr(b->text + b->cursor, g_modal_input);
            if (!hit) hit = strcasestr(b->text, g_modal_input);
            if (hit) { b->cursor = (int)(hit - b->text); set_status("Match found."); }
            else set_status("No match found.");
        }
    } else if (m == MOD_CLONE && g_modal_input[0]) {
        git_run_op("clone", g_modal_input);
        g_view = VIEW_GIT;
    } else if (m == MOD_COMMIT) {
        git_run_op("commit", g_modal_input);
        g_view = VIEW_GIT;
    }
}

static void launch_amigithub(void) {
    if (fork() == 0) {
        execl("/usr/bin/amigithub", "amigithub", (char *)NULL);
        _exit(127);
    }
    set_status("Launched AmIGitHub.");
}

/* ==================== Entry Point ==================== */
int main(int argc, char **argv) {
    const char *rexx_cmd = NULL;
    const char *open_path = NULL;
    const char *init_tab = NULL;
    int do_run = 0;
    int do_check = 0;
    int init_theme = 0;
    int hold_ms = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--rexx-cmd") == 0 && i + 1 < argc) rexx_cmd = argv[++i];
        else if (strcmp(argv[i], "--open") == 0 && i + 1 < argc) open_path = argv[++i];
        else if (strcmp(argv[i], "--tab") == 0 && i + 1 < argc) init_tab = argv[++i];
        else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) init_theme = (strcasecmp(argv[++i], "light") == 0) ? 1 : 0;
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--run") == 0) do_run = 1;
        else if (strcmp(argv[i], "--check") == 0) do_check = 1;
        else if (argv[i][0] != '-') open_path = argv[i];
    }

    g_theme_idx = init_theme;
    add_sample_tabs();
    if (open_path) (void)open_file_into_tab(open_path, 1);
    else set_status("Ready | Python 3.12.16 | ARexx: PYIDE.1 | Press F5 to Run");

    strcpy(g_output, "AmI x64 PyIDE 1.0 Ready — Press F5 to Run, F6 to Check Syntax, F1 for Help.\n");
    strcpy(g_repl_log, "AmI x64 Python 3.12 Interactive REPL\nType any Python expression or statement below and press Enter.\n\n");
    strcpy(g_pip_text, "Click 'Refresh' to query installed packages or enter a wheel name above.\nOffline wheelhouse: /usr/share/python-wheels/\n");
    strcpy(g_git_text, "Click 'Status' to inspect the current Git repository or 'GH API' for GitHub metadata.\n");

    if (rexx_cmd) {
        char rep[256] = "OK";
        int qf = 0;
        int rc = handle_rexx_cmd(rexx_cmd, rep, sizeof(rep), &qf);
        puts(rep);
        return rc;
    }

    if (do_check) return run_python_script("check");
    if (do_run) {
        int rc = run_python_script(NULL);
        fputs(g_output, stdout);
        if (!init_tab) return rc;
    }

    if (init_tab) {
        if (strcasecmp(init_tab, "repl") == 0) {
            g_view = VIEW_REPL;
            repl_append(">>> # Click 'sys info' or 'arexx.ports' above, or type Python code below\n");
            repl_append(">>> # Example: import sys, sqlite3, arexx; print(sys.version, arexx.ports())\n");
            strcpy(g_repl_input, "import arexx; print(arexx.ports())");
        } else if (strcasecmp(init_tab, "help") == 0) {
            g_view = VIEW_HELP;
            g_help_idx = 4; /* ARexx Bridge Reference */
        } else if (strcasecmp(init_tab, "pip") == 0 || strcasecmp(init_tab, "wheels") == 0) {
            g_view = VIEW_PIP;
            pip_load_manifest();
        } else if (strcasecmp(init_tab, "git") == 0 || strcasecmp(init_tab, "github") == 0) {
            g_view = VIEW_GIT;
            git_run_op("status", NULL);
        }
    }

    if (ensure_fb(PY_INIT_W, PY_INIT_H - PY_CHROME_H) != 0) {
        fprintf(stderr, "aipyide: out of memory allocating framebuffer\n");
        return 1;
    }

    int win = amiga_wb_win_open("AmI x64 PyIDE 1.0 - Python 3.12 IDE", PY_INIT_W, PY_INIT_H, AMIGA_WB_WIN_MENU);
    if (win < 0) {
        fprintf(stderr, "aipyide: failed to open Workbench window\n");
        free(g_fb);
        return 1;
    }
    g_win = win;
    setup_chrome(win);

    char rx_name[32];
    int rx_h = amiga_rexx_port_open("PYIDE", rx_name, sizeof(rx_name));
    render_ui(win);
    printf("[PYIDE-READY] port=%s tab=%s file=%s theme=%s\n",
           rx_h >= 0 ? rx_name : "none", g_view_names[g_view],
           g_tabs[g_cur_tab].name, th()->name);
    fflush(stdout);

    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    int running = 1;
    while (running) {
        if (hold_ms > 0) {
            struct timespec tn;
            clock_gettime(CLOCK_MONOTONIC, &tn);
            long elapsed = (long)((tn.tv_sec - t0.tv_sec) * 1000L + (tn.tv_nsec - t0.tv_nsec) / 1000000L);
            if (elapsed >= hold_ms) break;
        }
        if (rx_h >= 0) {
            char rx_cmd[512];
            int mid = amiga_rexx_port_poll(rx_h, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                char rep[256] = "OK";
                int qf = 0;
                int rc = handle_rexx_cmd(rx_cmd, rep, sizeof(rep), &qf);
                amiga_rexx_port_reply(rx_h, mid, rc, rep);
                if (qf) { running = 0; break; }
                render_ui(win);
            }
        }

        if (poll_running_proc()) {
            render_ui(win);
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 30) <= 0) continue;

        if (ev.type == AMIGA_WB_EV_CLOSE) {
            running = 0;
        } else if (ev.type == AMIGA_WB_EV_RESIZE) {
            if (ev.x > 0 && ev.y > 0) (void)ensure_fb(ev.x, ev.y);
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
            switch (ev.code) {
                case 1:  new_blank_tab(); g_view = VIEW_EDITOR; break;
                case 2:  {
                    char chosen[PYIDE_MAX_PATH];
                    if (amiga_wb_open_file_dialog("Open Python File", "/sys/Examples/Python", "*.py;*.txt", chosen, sizeof(chosen)) > 0) {
                        (void)open_file_into_tab(chosen, 1);
                        g_view = VIEW_EDITOR;
                    }
                    break;
                }
                case 3:  (void)save_current_tab(); break;
                case 4:  start_python_async(NULL); g_view = VIEW_EDITOR; break;
                case 5:  start_python_async("check"); g_view = VIEW_EDITOR; break;
                case 6:  start_python_async("profile"); g_view = VIEW_EDITOR; break;
                case 7:  stop_running(); break;
                case 8:  g_view = VIEW_REPL; break;
                case 9:  g_view = VIEW_HELP; break;
                case 10: g_view = VIEW_PIP; pip_load_manifest(); break;
                case 11: g_view = VIEW_GIT; git_run_op("status", NULL); break;
                case 12: g_view = VIEW_GIT; git_run_op("push", NULL); break;
                case 13: g_view = VIEW_HELP; g_help_idx = 4; g_help_use_custom = 0; break;
                case 14: g_theme_idx = (g_theme_idx + 1) % 2; break;
                default: break;
            }
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
            uint16_t mn = (uint16_t)(ev.code & 0x1F);
            uint16_t it = (uint16_t)((ev.code >> 5) & 0x3F);
            if (mn == 0) {
                if (it == 0) { new_blank_tab(); g_view = VIEW_EDITOR; }
                else if (it == 1) {
                    char chosen[PYIDE_MAX_PATH];
                    if (amiga_wb_open_file_dialog("Open Python File", "/sys/Examples/Python", "*.py;*.txt", chosen, sizeof(chosen)) > 0) {
                        (void)open_file_into_tab(chosen, 1);
                        g_view = VIEW_EDITOR;
                    }
                }
                else if (it == 2) (void)save_current_tab();
                else if (it == 3) {
                    char chosen[PYIDE_MAX_PATH];
                    if (amiga_wb_save_file_dialog("Save Python File As", "/sys/Examples/Python",
                                           g_tabs[g_cur_tab].name[0] ? g_tabs[g_cur_tab].name : "untitled.py",
                                           "*.py", chosen, sizeof(chosen)) > 0) {
                        snprintf(g_tabs[g_cur_tab].path, sizeof(g_tabs[g_cur_tab].path), "%s", chosen);
                        (void)save_current_tab();
                    }
                }
                else if (it == 4) (void)amiga_wb_print_window(win, g_tabs[g_cur_tab].name, 0, 0);
                else if (it == 5) running = 0;
            } else if (mn == 1) {
                py_buf_t *b = &g_tabs[g_cur_tab];
                if (it == 0) buf_undo(b);
                else if (it == 1 || it == 2) {
                    int s = (b->sel_anchor >= 0 && b->sel_anchor != b->cursor)
                          ? (b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor) : 0;
                    int e = (b->sel_anchor >= 0 && b->sel_anchor != b->cursor)
                          ? (b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor) : b->len;
                    if (e > s) {
                        (void)amiga_clip_write_ex(0, b->text + s, (unsigned long)(e - s), 0U, "PyIDE");
                        if (it == 1) {
                            buf_save_undo(b);
                            memmove(b->text + s, b->text + e, (size_t)(b->len - e + 1));
                            b->len -= (e - s); b->cursor = s; b->sel_anchor = -1; b->dirty = 1;
                        }
                    }
                } else if (it == 3) {
                    char pbuf[2048];
                    int got = amiga_clip_read(0, pbuf, sizeof(pbuf) - 1U);
                    if (got > 0) {
                        buf_save_undo(b);
                        if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
                            int s = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
                            int e = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
                            memmove(b->text + s, b->text + e, (size_t)(b->len - e + 1));
                            b->len -= (e - s); b->cursor = s; b->sel_anchor = -1;
                        }
                        buf_insert_str(b, pbuf, got);
                    }
                } else if (it == 4) {
                    b->sel_anchor = 0; b->cursor = b->len;
                }
                else if (it == 5) open_modal(MOD_FIND, "Find Text or Line Number", "");
                else if (it == 6) g_theme_idx = (g_theme_idx + 1) % 2;
            } else if (mn == 2) {
                if (it == 0) { start_python_async(NULL); g_view = VIEW_EDITOR; }
                else if (it == 1) { start_python_async("check"); g_view = VIEW_EDITOR; }
                else if (it == 2) { start_python_async("profile"); g_view = VIEW_EDITOR; }
                else if (it == 3) stop_running();
            } else if (mn == 3) {
                if (it == 0) g_view = VIEW_REPL;
                else if (it == 1) { g_view = VIEW_PIP; pip_refresh_list(); }
                else if (it == 2) { g_view = VIEW_EDITOR; if (g_tab_count > 1) g_cur_tab = 1; start_python_async(NULL); }
            } else if (mn == 4) {
                if (it == 0) { g_view = VIEW_GIT; git_run_op("status", NULL); }
                else if (it == 1) { g_view = VIEW_GIT; git_run_op("diff", NULL); }
                else if (it == 2) open_modal(MOD_COMMIT, "Git Commit Message", "Update from AmI x64 PyIDE");
                else if (it == 3) { g_view = VIEW_GIT; git_run_op("pull", NULL); }
                else if (it == 4) { g_view = VIEW_GIT; git_run_op("push", NULL); }
                else if (it == 5) open_modal(MOD_CLONE, "Clone Repository URL", "https://github.com/KarlSheldon/AI-X.git");
                else if (it == 6) { g_view = VIEW_GIT; github_query_api(g_git_slug); }
                else if (it == 7) launch_amigithub();
            } else if (mn == 5) {
                if (it == 0) { g_view = VIEW_HELP; g_help_use_custom = 0; }
                else if (it == 1) { g_view = VIEW_HELP; g_help_idx = 4; g_help_use_custom = 0; }
                else if (it == 2) { g_view = VIEW_HELP; g_help_idx = 5; g_help_use_custom = 0; }
                else if (it == 3) open_modal(MOD_ABOUT, "About AmI x64 PyIDE", "");
            }
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
            if (g_modal != MOD_NONE) {
                int mw = 520, mh = (g_modal == MOD_ABOUT) ? 200 : 140;
                int mx = (g_w - mw) / 2, my = (g_h - mh) / 2;
                if (g_modal == MOD_ABOUT) {
                    if (ev.y >= my + mh - 40 && ev.x >= mx + mw - 110) g_modal = MOD_NONE;
                } else if (ev.y >= my + mh - 42 && ev.y <= my + mh - 8) {
                    if (ev.x >= mx + mw - 196 && ev.x <= mx + mw - 104) confirm_modal();
                    else if (ev.x >= mx + mw - 102) g_modal = MOD_NONE;
                }
                render_ui(win);
                continue;
            }
            /* Top workspace tab bar */
            if (ev.y < PY_TOP_H) {
                int tx = 6;
                for (int i = 0; i < 5; i++) {
                    int tw = (int)strlen(g_view_names[i]) * PY_CW + 24;
                    if (ev.x >= tx && ev.x < tx + tw) {
                        g_view = (py_view_t)i;
                        if (g_view == VIEW_PIP && !strstr(g_pip_text, "Wheelhouse") && !strstr(g_pip_text, "pip")) pip_load_manifest();
                        if (g_view == VIEW_GIT && strcmp(g_git_branch, "(not loaded)") == 0) git_run_op("status", NULL);
                        break;
                    }
                    tx += tw + 5;
                }
                render_ui(win);
                continue;
            }
            int by = PY_TOP_H;
            int bh = g_h - PY_TOP_H - PY_STAT_H;
            if (g_view == VIEW_EDITOR) {
                if (ev.y < by + PY_SUBTAB_H) {
                    int tx = 6;
                    for (int i = 0; i < g_tab_count; i++) {
                        char lbl[80];
                        snprintf(lbl, sizeof(lbl), "%.63s%s", g_tabs[i].name, g_tabs[i].dirty ? "*" : "");
                        int tw = (int)strlen(lbl) * PY_CW + 20;
                        if (ev.x >= tx && ev.x < tx + tw) { g_cur_tab = i; break; }
                        tx += tw + 4;
                    }
                    if (ev.x >= tx + 2 && ev.x < tx + 30) new_blank_tab();
                } else {
                    int body_y = by + PY_SUBTAB_H;
                    int ed_h = ((bh - PY_SUBTAB_H) * g_editor_split_pct) / 100;
                    int con_y = body_y + ed_h;
                    if (ev.y >= con_y && ev.y < con_y + 22) {
                        if (ev.x >= g_w - 224 && ev.x < g_w - 156) start_python_async(NULL);
                        else if (ev.x >= g_w - 150 && ev.x < g_w - 82) start_python_async("check");
                        else if (ev.x >= g_w - 76) { g_output[0] = '\0'; g_tabs[g_cur_tab].err_line = 0; }
                    } else if (ev.y >= con_y + 22) {
                        int err_ln = py_parse_traceback_line(g_output, NULL, 0);
                        if (err_ln > 0) {
                            g_tabs[g_cur_tab].cursor = buf_line_offset(&g_tabs[g_cur_tab], err_ln - 1);
                            g_tabs[g_cur_tab].err_line = err_ln;
                            set_status("Jumped to traceback line.");
                        }
                    } else {
                        py_buf_t *b = &g_tabs[g_cur_tab];
                        int row = (ev.y - body_y - 4) / PY_CH;
                        int col = (ev.x - PY_GUTTER_W - 8) / PY_CW;
                        if (row < 0) row = 0;
                        if (col < 0) col = 0;
                        int off = buf_line_offset(b, b->scroll_line + row);
                        int llen = 0;
                        while (off + llen < b->len && b->text[off + llen] != '\n') llen++;
                        if (col > llen) col = llen;
                        b->cursor = off + col;
                    }
                }
            } else if (g_view == VIEW_REPL) {
                if (ev.y < by + 28) {
                    if (ev.x >= g_w - 304 && ev.x < g_w - 216) repl_eval("import sys, platform; print(sys.version.split()[0], platform.machine())");
                    else if (ev.x >= g_w - 208 && ev.x < g_w - 108) repl_eval("import arexx; print(arexx.ports())");
                    else if (ev.x >= g_w - 100) g_repl_log[0] = '\0';
                } else if (ev.y >= by + bh - 34 && ev.x >= g_w - 84) {
                    repl_eval(g_repl_input);
                    g_repl_input[0] = '\0';
                }
            } else if (g_view == VIEW_HELP) {
                if (ev.y < by + 32) {
                    if (ev.x >= g_w - 188 && ev.x < g_w - 104) {
                        int idx = py_help_find_topic(g_help_query);
                        if (idx >= 0) { g_help_idx = idx; g_help_use_custom = 0; }
                        else { py_help_search_summary(g_help_query, g_help_custom, sizeof(g_help_custom)); g_help_use_custom = 1; }
                        g_help_scroll = 0;
                    } else if (ev.x >= g_w - 96) {
                        help_run_pydoc(g_help_query[0] ? g_help_query : "builtins");
                    }
                } else if (ev.x < PY_SIDE_W) {
                    int idx = (ev.y - (by + 32) - 8) / 28;
                    if (idx >= 0 && idx < py_help_topic_count()) {
                        g_help_idx = idx;
                        g_help_use_custom = 0;
                        g_help_scroll = 0;
                    }
                }
            } else if (g_view == VIEW_PIP && ev.y < by + 34) {
                if (ev.x >= 322 && ev.x < 440) pip_install_offline(g_pip_pkg);
                else if (ev.x >= 448 && ev.x < 540) pip_show_pkg(g_pip_pkg);
                else if (ev.x >= 548 && ev.x < 640) pip_refresh_list();
            } else if (g_view == VIEW_GIT && ev.y >= by + 28 && ev.y < by + 56) {
                int x = ev.x;
                if (x >= 8 && x < 86) git_run_op("status", NULL);
                else if (x >= 92 && x < 160) git_run_op("diff", NULL);
                else if (x >= 166 && x < 244) git_run_op("stage", NULL);
                else if (x >= 250 && x < 334) open_modal(MOD_COMMIT, "Git Commit Message", "Update from AmI x64 PyIDE");
                else if (x >= 340 && x < 408) git_run_op("pull", NULL);
                else if (x >= 414 && x < 482) git_run_op("push", NULL);
                else if (x >= 488 && x < 566) open_modal(MOD_CLONE, "Clone Repository URL", "https://github.com/KarlSheldon/AI-X.git");
                else if (x >= 572 && x < 670) github_query_api(g_git_slug);
                else if (x >= 676 && x < 804) launch_amigithub();
            }
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
            if (ev.code == 0x50) { g_view = VIEW_HELP; g_help_use_custom = 0; }
            else if (ev.code == 0x54) { start_python_async(NULL); g_view = VIEW_EDITOR; }
            else if (ev.code == 0x55) { start_python_async("check"); g_view = VIEW_EDITOR; }
            else if (ev.code == 0x58) { g_theme_idx = (g_theme_idx + 1) % 2; }
            else if (g_view == VIEW_EDITOR) {
                py_buf_t *b = &g_tabs[g_cur_tab];
                int shift = (ev.qual & 0x0003U) ? 1 : 0;
                if (ev.code == 0x4F || ev.code == 0x4E || ev.code == 0x4C || ev.code == 0x4D ||
                    ev.code == 0x70 || ev.code == 0x71) {
                    if (shift) {
                        if (b->sel_anchor < 0) b->sel_anchor = b->cursor;
                    } else {
                        b->sel_anchor = -1;
                    }
                    if (ev.code == 0x4F && b->cursor > 0) b->cursor--;
                    else if (ev.code == 0x4E && b->cursor < b->len) b->cursor++;
                    else if (ev.code == 0x70) {
                        int ln = 0, cl = 0;
                        buf_cursor_line_col(b, &ln, &cl);
                        b->cursor = buf_line_offset(b, ln);
                    } else if (ev.code == 0x71) {
                        int ln = 0, cl = 0;
                        buf_cursor_line_col(b, &ln, &cl);
                        int off = buf_line_offset(b, ln);
                        while (off < b->len && b->text[off] != '\n') off++;
                        b->cursor = off;
                    } else if (ev.code == 0x4C) {
                        int ln = 0, cl = 0;
                        buf_cursor_line_col(b, &ln, &cl);
                        if (ln > 0) {
                            int off = buf_line_offset(b, ln - 1);
                            int ll = 0; while (off + ll < b->len && b->text[off + ll] != '\n') ll++;
                            b->cursor = off + (cl < ll ? cl : ll);
                        } else b->cursor = 0;
                    } else if (ev.code == 0x4D) {
                        int ln = 0, cl = 0;
                        buf_cursor_line_col(b, &ln, &cl);
                        if (ln + 1 < count_lines(b->text)) {
                            int off = buf_line_offset(b, ln + 1);
                            int ll = 0; while (off + ll < b->len && b->text[off + ll] != '\n') ll++;
                            b->cursor = off + (cl < ll ? cl : ll);
                        } else b->cursor = b->len;
                    }
                    if (shift && b->sel_anchor == b->cursor) b->sel_anchor = -1;
                } else if (ev.code == 0x46) { /* Delete forward */
                    if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
                        int s = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
                        int e = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
                        buf_save_undo(b);
                        memmove(b->text + s, b->text + e, (size_t)(b->len - e + 1));
                        b->len -= (e - s); b->cursor = s; b->sel_anchor = -1; b->dirty = 1;
                    } else if (b->cursor < b->len) {
                        buf_save_undo(b);
                        memmove(b->text + b->cursor, b->text + b->cursor + 1, (size_t)(b->len - b->cursor));
                        b->len--; b->dirty = 1;
                    }
                }
            } else if (g_view == VIEW_HELP) {
                if (ev.code == 0x4C && g_help_scroll > 0) g_help_scroll--;
                else if (ev.code == 0x4D) g_help_scroll++;
            } else if (g_view == VIEW_PIP) {
                if (ev.code == 0x4C && g_pip_scroll > 0) g_pip_scroll--;
                else if (ev.code == 0x4D) g_pip_scroll++;
            } else if (g_view == VIEW_GIT) {
                if (ev.code == 0x4C && g_git_scroll > 0) g_git_scroll--;
                else if (ev.code == 0x4D) g_git_scroll++;
            } else if (g_view == VIEW_REPL) {
                if (ev.code == 0x4C && g_repl_hist_idx > 0) {
                    g_repl_hist_idx--;
                    strcpy(g_repl_input, g_repl_hist[g_repl_hist_idx]);
                } else if (ev.code == 0x4D && g_repl_hist_idx + 1 < g_repl_hist_n) {
                    g_repl_hist_idx++;
                    strcpy(g_repl_input, g_repl_hist[g_repl_hist_idx]);
                }
            }
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_KEY) {
            unsigned char ch = (unsigned char)ev.code;
            if (g_modal != MOD_NONE) {
                if (ch == 0x1B) g_modal = MOD_NONE;
                else if (ch == '\r' || ch == '\n') confirm_modal();
                else if ((ch == 8 || ch == 127) && g_modal != MOD_ABOUT) {
                    size_t l = strlen(g_modal_input);
                    if (l > 0) g_modal_input[l - 1] = '\0';
                } else if (ch >= 32 && ch <= 126 && g_modal != MOD_ABOUT) {
                    size_t l = strlen(g_modal_input);
                    if (l + 1 < sizeof(g_modal_input)) { g_modal_input[l] = (char)ch; g_modal_input[l + 1] = '\0'; }
                }
                render_ui(win);
                continue;
            }
            if (ch == 0x1B) { running = 0; continue; }
            if (ch == 14) { new_blank_tab(); g_view = VIEW_EDITOR; } /* Ctrl+N */
            else if (ch == 19) { (void)save_current_tab(); } /* Ctrl+S */
            else if (ch == 26) { buf_undo(&g_tabs[g_cur_tab]); } /* Ctrl+Z */
            else if (ch == 6)  { open_modal(MOD_FIND, "Find Text or Line Number", ""); } /* Ctrl+F */
            else if (ch == 1 && g_view == VIEW_EDITOR) { /* Ctrl+A */
                py_buf_t *b = &g_tabs[g_cur_tab];
                b->sel_anchor = 0; b->cursor = b->len;
            } else if ((ch == 3 || ch == 24) && g_view == VIEW_EDITOR) { /* Ctrl+C / Ctrl+X */
                py_buf_t *b = &g_tabs[g_cur_tab];
                if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
                    int s = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
                    int e = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
                    (void)amiga_clip_write_ex(0, b->text + s, (unsigned long)(e - s), 0, "AiPyIDE");
                    if (ch == 24) {
                        buf_save_undo(b);
                        memmove(b->text + s, b->text + e, (size_t)(b->len - e + 1));
                        b->len -= (e - s); b->cursor = s; b->sel_anchor = -1; b->dirty = 1;
                    }
                    set_status(ch == 24 ? "Cut selection to clipboard." : "Copied selection to clipboard.");
                }
            } else if (ch == 22 && g_view == VIEW_EDITOR) { /* Ctrl+V */
                py_buf_t *b = &g_tabs[g_cur_tab];
                char clip[4096];
                int n = amiga_clip_read(0, clip, sizeof(clip) - 1);
                if (n > 0) {
                    buf_save_undo(b);
                    if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
                        int s = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
                        int e = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
                        memmove(b->text + s, b->text + e, (size_t)(b->len - e + 1));
                        b->len -= (e - s); b->cursor = s; b->sel_anchor = -1;
                    }
                    buf_insert_str(b, clip, n);
                    set_status("Pasted from clipboard.");
                }
            } else if (g_view == VIEW_EDITOR) {
                py_buf_t *b = &g_tabs[g_cur_tab];
                if (ch == 8 || ch == 127) { buf_save_undo(b); buf_backspace(b); }
                else if (ch == '\t') { buf_save_undo(b); buf_insert_str(b, "    ", 4); }
                else if (ch == '\r' || ch == '\n') {
                    buf_save_undo(b);
                    int ln = 0;
                    buf_cursor_line_col(b, &ln, NULL);
                    int lo = buf_line_offset(b, ln);
                    int ind = 0;
                    while (lo + ind < b->len && b->text[lo + ind] == ' ' && ind < 24) ind++;
                    if (b->cursor > 0 && b->text[b->cursor - 1] == ':') ind += 4;
                    char nl[32]; nl[0] = '\n';
                    for (int i = 0; i < ind; i++) nl[1 + i] = ' ';
                    buf_insert_str(b, nl, 1 + ind);
                } else if (ch >= 32 && ch <= 126) {
                    char s[2] = { (char)ch, '\0' };
                    buf_insert_str(b, s, 1);
                }
            } else if (g_view == VIEW_REPL) {
                size_t l = strlen(g_repl_input);
                if (ch == '\r' || ch == '\n') { repl_eval(g_repl_input); g_repl_input[0] = '\0'; }
                else if ((ch == 8 || ch == 127) && l > 0) g_repl_input[l - 1] = '\0';
                else if (ch >= 32 && ch <= 126 && l + 1 < sizeof(g_repl_input)) { g_repl_input[l] = (char)ch; g_repl_input[l + 1] = '\0'; }
            } else if (g_view == VIEW_HELP) {
                size_t l = strlen(g_help_query);
                if (ch == '\r' || ch == '\n') help_run_pydoc(g_help_query);
                else if ((ch == 8 || ch == 127) && l > 0) g_help_query[l - 1] = '\0';
                else if (ch >= 32 && ch <= 126 && l + 1 < sizeof(g_help_query)) { g_help_query[l] = (char)ch; g_help_query[l + 1] = '\0'; }
            } else if (g_view == VIEW_PIP) {
                size_t l = strlen(g_pip_pkg);
                if (ch == '\r' || ch == '\n') pip_install_offline(g_pip_pkg);
                else if ((ch == 8 || ch == 127) && l > 0) g_pip_pkg[l - 1] = '\0';
                else if (ch >= 32 && ch <= 126 && l + 1 < sizeof(g_pip_pkg)) { g_pip_pkg[l] = (char)ch; g_pip_pkg[l + 1] = '\0'; }
            }
            render_ui(win);
        }
    }

    stop_running();
    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    g_win = -1;
    amiga_wb_win_close(win);
    free(g_fb);
    return 0;
}
