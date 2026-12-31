/* Clean-room AmI x64 RustIDE 1.0 — Rust 2021 IDE for MC68060
 * Features:
 *   - Multi-tab Rust 2021 editor with live syntax highlighting, line numbers,
 *     auto-indent, undo, find/goto, click-to-jump rustc error markers
 *   - Full clipboard Cut / Copy / Paste (Ctrl+X/C/V, Edit menu, toolbar, ARexx)
 *   - Left-mouse click + drag selection AND Shift+Arrow / Home / End selection
 *   - Unified ASL Open / Save As dialogs & Printer/PDF print support
 *   - Run (F5), Check (F6), Build (F7), Release, Test (F8), rustfmt, rustdoc
 *   - Crates / Cargo manager (offline crates manifest, cargo new/tree/test/doc)
 *   - Offline searchable 10-topic Help Guide + live rustdoc generator
 *   - GitHub / Git panel + AmIGitHub launcher
 *   - Full ARexx support (live port RUSTIDE.1 + --rexx-cmd IPC)
 *   - 6 window-attached menus + 14-tile toolbar.library icon bar with tooltips
 */
#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include "rustide.h"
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

#define RS_INIT_W    980
#define RS_INIT_H    660
#define RS_CHROME_H  56
#define RS_CW        8
#define RS_CH        16
#define RS_TOP_H     28
#define RS_SUBTAB_H  24
#define RS_STAT_H    24
#define RS_GUTTER_W  44
#define RS_SIDE_W    248

typedef enum rs_view {
    VIEW_EDITOR = 0,
    VIEW_CARGO  = 1,
    VIEW_HELP   = 2,
    VIEW_GIT    = 3
} rs_view_t;

static const char *const g_view_names[4] = {
    "Editor", "Crates/Cargo", "Help Guide", "GitHub/Git"
};

typedef enum rs_modal {
    MOD_NONE   = 0,
    MOD_FIND   = 1,
    MOD_NEWPRJ = 2,
    MOD_COMMIT = 3,
    MOD_ABOUT  = 4
} rs_modal_t;

static const rs_color_theme_t g_themes[2] = {
    {
        .name           = "Ferris Dark",
        .bg             = 0xFF17141AU,
        .bg_panel       = 0xFF231D26U,
        .bg_gutter      = 0xFF1C1720U,
        .bg_active_line = 0xFF2C2332U,
        .bg_tab         = 0xFF261F2CU,
        .bg_tab_sel     = 0xFFB84C24U,
        .bg_btn         = 0xFF33293AU,
        .bg_btn_accent  = 0xFFCC5526U,
        .bg_input       = 0xFF120F15U,
        .border         = 0xFF524055U,
        .fg             = 0xFFF2ECE6U,
        .fg_dim         = 0xFFA495A6U,
        .fg_accent      = 0xFFFF9A62U,
        .fg_ok          = 0xFF68D391U,
        .fg_warn        = 0xFFF6E05EU,
        .fg_err         = 0xFFFC8181U,
        .tok_kw         = 0xFFFF7A59U,
        .tok_type       = 0xFF7FDCFFU,
        .tok_macro      = 0xFFFFCB6BU,
        .tok_life       = 0xFFE6A8FFU,
        .tok_attr       = 0xFFB39DDBU,
        .tok_str        = 0xFFC3E88DU,
        .tok_comment    = 0xFF7E7085U,
        .tok_doc        = 0xFF88B498U,
        .tok_num        = 0xFFF79C6CU,
        .tok_def        = 0xFF82AAFFU,
        .tok_op         = 0xFFD9C7D8U,
        .tok_self       = 0xFFFF6B9DU,
    },
    {
        .name           = "Workbench Light",
        .bg             = 0xFFE2E0DCU,
        .bg_panel       = 0xFFF4F1ECU,
        .bg_gutter      = 0xFFE8E4DCU,
        .bg_active_line = 0xFFFBECE4U,
        .bg_tab         = 0xFFD0CBC2U,
        .bg_tab_sel     = 0xFFBA4A1EU,
        .bg_btn         = 0xFFD8D2C8U,
        .bg_btn_accent  = 0xFFBA4A1EU,
        .bg_input       = 0xFFFFFFFFU,
        .border         = 0xFF6E655BU,
        .fg             = 0xFF1A1614U,
        .fg_dim         = 0xFF5E564FU,
        .fg_accent      = 0xFFA63D14U,
        .fg_ok          = 0xFF196E3DU,
        .fg_warn        = 0xFF8A5E00U,
        .fg_err         = 0xFFB02020U,
        .tok_kw         = 0xFFA63414U,
        .tok_type       = 0xFF005C78U,
        .tok_macro      = 0xFF8A5A00U,
        .tok_life       = 0xFF7A288AU,
        .tok_attr       = 0xFF5A4088U,
        .tok_str        = 0xFF1B6E2FU,
        .tok_comment    = 0xFF6E6A66U,
        .tok_doc        = 0xFF2E6B50U,
        .tok_num        = 0xFFB04A00U,
        .tok_def        = 0xFF004FA0U,
        .tok_op         = 0xFF3A3530U,
        .tok_self       = 0xFFA32648U,
    }
};

typedef struct rs_buf {
    char name[64];
    char path[RUSTIDE_MAX_PATH];
    char text[RUSTIDE_MAX_BUF];
    int  len;
    int  cursor;
    int  sel_anchor; /* -1 = no selection */
    int  scroll_line;
    int  dirty;
    int  err_line;
    char undo_text[RUSTIDE_MAX_BUF];
    int  undo_valid;
} rs_buf_t;

static uint32_t *g_fb = NULL;
static size_t g_fb_cap = 0;
static int g_w = RS_INIT_W;
static int g_h = RS_INIT_H - RS_CHROME_H;
static int g_theme_idx = 0;
static rs_view_t g_view = VIEW_EDITOR;
static rs_modal_t g_modal = MOD_NONE;
static int g_mouse_drag = 0;

static rs_buf_t g_tabs[RUSTIDE_MAX_TABS];
static int g_tab_count = 0;
static int g_cur_tab = 0;
static char g_output[RUSTIDE_MAX_OUTPUT];
static int  g_out_scroll = 0;
static int  g_out_is_err = 0;
static char g_status[192] = "Ready | Rust 1.78 (2021) | ARexx: RUSTIDE.1 | F5 Run | F6 Check";

static char g_modal_title[64] = "";
static char g_modal_input[RUSTIDE_MAX_PATH] = "";

static int  g_help_idx = 0;
static char g_help_query[128] = "";
static char g_help_custom[16384] = "";
static int  g_help_use_custom = 0;
static int  g_help_scroll = 0;

static char g_cargo_text[RUSTIDE_MAX_OUTPUT];
static int  g_cargo_scroll = 0;

static char g_git_branch[64] = "(not loaded)";
static char g_git_text[RUSTIDE_MAX_OUTPUT];
static int  g_git_scroll = 0;

static int    g_win = -1;
static pid_t  g_run_pid = -1;
static int    g_run_fd = -1;
static char     g_out_file[96];
static long     g_run_start = 0;
static size_t g_run_pos = 0;
static int    g_run_tab = 0;
static char   g_run_mode[16] = "run";

static const rs_color_theme_t *th(void) { return &g_themes[g_theme_idx]; }
static void set_status(const char *s) { snprintf(g_status, sizeof(g_status), "%s", s ? s : ""); }

/* ==================== Drawing ==================== */
static int ensure_fb(int w, int h) {
    if (w < 640) w = 640;
    if (w > 1280) w = 1280;
    if (h < 360) h = 360;
    if (h > 960) h = 960;
    size_t need = (size_t)w * (size_t)h;
    if (!g_fb || need > g_fb_cap) {
        uint32_t *nb = (uint32_t *)realloc(g_fb, need * sizeof(uint32_t));
        if (!nb) return -1;
        g_fb = nb; g_fb_cap = need;
    }
    g_w = w; g_h = h;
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
        if (*s == '\t') { x += RS_CW * 4; s++; n += 4; continue; }
        draw_ch(x, y, (unsigned char)*s, col);
        x += RS_CW; s++; n++;
    }
}

static void draw_btn(int x, int y, int w, int h, const char *lbl, uint32_t bg, uint32_t fg) {
    rfill(x, y, w, h, bg);
    rbox(x, y, w, h, th()->border);
    int lw = (int)strlen(lbl) * RS_CW;
    draw_str(x + (w - lw) / 2, y + (h - RS_CH) / 2, lbl, fg, (w - 4) / RS_CW);
}

static void draw_text_block(int x, int y, int w, int h, const char *txt, uint32_t col, int scroll) {
    if (!txt) return;
    int maxc = (w - 8) / RS_CW;
    int maxr = (h - 4) / RS_CH;
    if (maxc < 4 || maxr < 1) return;
    const char *p = txt;
    int ln = 0, row = 0;
    while (*p && row < maxr) {
        const char *eol = strchr(p, '\n');
        int len = eol ? (int)(eol - p) : (int)strlen(p);
        if (ln >= scroll) {
            int n = len < maxc ? len : maxc;
            draw_str(x + 4, y + 2 + row * RS_CH, p, col, n);
            row++;
        }
        if (!eol) break;
        p = eol + 1;
        ln++;
    }
}

/* ==================== Buffer Helpers ==================== */
static int count_lines(const char *s) {
    int c = 1;
    for (; s && *s; s++) if (*s == '\n') c++;
    return c;
}

static int buf_line_offset(const rs_buf_t *b, int target_line) {
    if (!b || target_line <= 0) return 0;
    int ln = 0;
    for (int i = 0; i < b->len; i++) {
        if (b->text[i] == '\n') {
            ln++;
            if (ln == target_line) return i + 1;
        }
    }
    return b->len;
}

static void buf_cursor_line_col(const rs_buf_t *b, int *out_ln, int *out_cl) {
    int ln = 0, cl = 0;
    for (int i = 0; i < b->cursor && i < b->len; i++) {
        if (b->text[i] == '\n') { ln++; cl = 0; } else cl++;
    }
    if (out_ln) *out_ln = ln;
    if (out_cl) *out_cl = cl;
}

static void buf_ensure_visible(rs_buf_t *b, int vis_rows) {
    int ln = 0;
    buf_cursor_line_col(b, &ln, NULL);
    if (ln < b->scroll_line) b->scroll_line = ln;
    if (ln >= b->scroll_line + vis_rows) b->scroll_line = ln - vis_rows + 1;
    if (b->scroll_line < 0) b->scroll_line = 0;
}

static void buf_save_undo(rs_buf_t *b) {
    memcpy(b->undo_text, b->text, (size_t)b->len + 1);
    b->undo_valid = 1;
}

static void buf_undo(rs_buf_t *b) {
    if (!b->undo_valid) return;
    memcpy(b->text, b->undo_text, RUSTIDE_MAX_BUF);
    b->len = (int)strlen(b->text);
    if (b->cursor > b->len) b->cursor = b->len;
    b->sel_anchor = -1;
    b->dirty = 1;
    set_status("Undo applied.");
}

static void buf_delete_sel(rs_buf_t *b) {
    if (b->sel_anchor < 0 || b->sel_anchor == b->cursor) return;
    int s = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
    int e = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
    memmove(b->text + s, b->text + e, (size_t)(b->len - e + 1));
    b->len -= (e - s);
    b->cursor = s;
    b->sel_anchor = -1;
    b->dirty = 1;
}

static void buf_insert_str(rs_buf_t *b, const char *s, int n) {
    if (!b || !s || n <= 0) return;
    if (b->len + n >= RUSTIDE_MAX_BUF - 1) n = RUSTIDE_MAX_BUF - 1 - b->len;
    if (n <= 0) return;
    memmove(b->text + b->cursor + n, b->text + b->cursor, (size_t)(b->len - b->cursor + 1));
    memcpy(b->text + b->cursor, s, (size_t)n);
    b->len += n;
    b->cursor += n;
    b->dirty = 1;
}

static void buf_backspace(rs_buf_t *b) {
    if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
        buf_delete_sel(b); return;
    }
    if (b->cursor <= 0) return;
    memmove(b->text + b->cursor - 1, b->text + b->cursor, (size_t)(b->len - b->cursor + 1));
    b->len--; b->cursor--; b->dirty = 1;
}

static int buf_pos_from_xy(const rs_buf_t *b, int body_y, int mx, int my) {
    int row = (my - body_y - 4) / RS_CH;
    int col = (mx - RS_GUTTER_W - 8) / RS_CW;
    if (row < 0) row = 0;
    if (col < 0) col = 0;
    int off = buf_line_offset(b, b->scroll_line + row);
    int llen = 0;
    while (off + llen < b->len && b->text[off + llen] != '\n') llen++;
    if (col > llen) col = llen;
    return off + col;
}

/* ==================== Clipboard (Cut / Copy / Paste) ==================== */
static void do_copy(int is_cut) {
    rs_buf_t *b = &g_tabs[g_cur_tab];
    int s, e;
    if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
        s = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
        e = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
    } else {
        /* If no selection, copy/cut current line for convenience */
        int ln = 0;
        buf_cursor_line_col(b, &ln, NULL);
        s = buf_line_offset(b, ln);
        e = s;
        while (e < b->len && b->text[e] != '\n') e++;
        if (e < b->len && b->text[e] == '\n') e++;
    }
    if (e <= s) return;
    (void)amiga_clip_write_ex(0, b->text + s, (unsigned long)(e - s), 0U, "RustIDE");
    if (is_cut) {
        buf_save_undo(b);
        memmove(b->text + s, b->text + e, (size_t)(b->len - e + 1));
        b->len -= (e - s);
        b->cursor = s;
        b->sel_anchor = -1;
        b->dirty = 1;
        set_status("Cut to system clipboard.");
    } else {
        set_status("Copied to system clipboard.");
    }
}

static void do_paste(void) {
    rs_buf_t *b = &g_tabs[g_cur_tab];
    char clip[16384];
    int n = amiga_clip_read(0, clip, sizeof(clip) - 1U);
    if (n <= 0) { set_status("Clipboard is empty."); return; }
    clip[n] = '\0';
    buf_save_undo(b);
    buf_delete_sel(b);
    buf_insert_str(b, clip, n);
    set_status("Pasted from system clipboard.");
}

/* ==================== File I/O & Sample Tabs ==================== */
static int open_file_into_tab(const char *path, int new_tab) {
    if (!path || !*path) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) {
        char m[200]; snprintf(m, sizeof(m), "Cannot open %s", path);
        set_status(m);
        return -1;
    }
    if (new_tab && g_tab_count < RUSTIDE_MAX_TABS) g_cur_tab = g_tab_count++;
    rs_buf_t *b = &g_tabs[g_cur_tab];
    memset(b, 0, sizeof(*b));
    size_t n = fread(b->text, 1, RUSTIDE_MAX_BUF - 1, f);
    fclose(f);
    b->text[n] = '\0';
    b->len = (int)n;
    b->sel_anchor = -1;
    snprintf(b->path, sizeof(b->path), "%s", path);
    const char *sl = strrchr(path, '/');
    if (!sl) sl = strrchr(path, ':');
    snprintf(b->name, sizeof(b->name), "%s", sl ? sl + 1 : path);
    char m[200]; snprintf(m, sizeof(m), "Opened %s (%d bytes)", b->name, b->len);
    set_status(m);
    return 0;
}

static int save_current_tab(void) {
    rs_buf_t *b = &g_tabs[g_cur_tab];
    if (!b->path[0]) snprintf(b->path, sizeof(b->path), "/tmp/%s", b->name[0] ? b->name : "main.rs");
    FILE *f = fopen(b->path, "wb");
    if (!f) { set_status("Failed to save file."); return -1; }
    fwrite(b->text, 1, (size_t)b->len, f);
    fclose(f);
    b->dirty = 0;
    const char *sl = strrchr(b->path, '/');
    if (sl) snprintf(b->name, sizeof(b->name), "%s", sl + 1);
    char m[200]; snprintf(m, sizeof(m), "Saved %s", b->path);
    set_status(m);
    return 0;
}

static void new_blank_tab(void) {
    if (g_tab_count < RUSTIDE_MAX_TABS) g_cur_tab = g_tab_count++;
    rs_buf_t *b = &g_tabs[g_cur_tab];
    memset(b, 0, sizeof(*b));
    snprintf(b->name, sizeof(b->name), "main%d.rs", g_tab_count);
    snprintf(b->path, sizeof(b->path), "/tmp/%s", b->name);
    strcpy(b->text,
           "/// AmI x64 Rust 2021 program\n"
           "fn main() {\n"
           "    let msg = String::from(\"Hello from AmI x64 Rust!\");\n"
           "    println!(\"{}\", msg);\n"
           "}\n\n"
           "#[test]\n"
           "fn test_hello() {\n"
           "    assert_eq!(21 * 2, 42);\n"
           "}\n");
    b->len = (int)strlen(b->text);
    b->sel_anchor = -1;
    b->dirty = 1;
    set_status("Created new Rust buffer.");
}

static void add_sample_tabs(void) {
    g_tab_count = 0;
    if (open_file_into_tab("/sys/Examples/Rust/hello_amix64.rs", 1) != 0) new_blank_tab();
    (void)open_file_into_tab("/sys/Examples/Rust/ownership_match.rs", 1);
    (void)open_file_into_tab("/sys/Examples/Rust/crates_demo.rs", 1);
    g_cur_tab = 0;
    set_status("Ready | Rust 1.78 (2021) | ARexx: RUSTIDE.1 | F5 Run | F6 Check");
}

/* ==================== Command Execution ==================== */
static int run_capture(const char *cmd, char *out, size_t cap) {
    if (!out || cap == 0) return -1;
    out[0] = '\0';
    if (g_win >= 0) {
        int pfd[2];
        if (pipe(pfd) != 0) { snprintf(out, cap, "pipe failed: %s\n", strerror(errno)); return -1; }
        pid_t pid = fork();
        if (pid < 0) {
            close(pfd[0]); close(pfd[1]);
            snprintf(out, cap, "fork failed: %s\n", strerror(errno));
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
                        if (pos + 2 < cap) {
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
        out[pos] = '\0';
        return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    }
    FILE *fp = popen(cmd, "r");
    if (!fp) { snprintf(out, cap, "popen failed: %s\n", strerror(errno)); return -1; }
    size_t pos = 0;
    while (pos + 2 < cap) {
        size_t n = fread(out + pos, 1, cap - pos - 1, fp);
        if (n == 0) break;
        pos += n;
    }
    out[pos] = '\0';
    int st = pclose(fp);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static int run_rust_action(const char *mode) {
    rs_buf_t *b = &g_tabs[g_cur_tab];
    if (save_current_tab() != 0) return -1;
    b->err_line = 0;
    g_out_scroll = 0;
    char cmd[1024];
    char out_bin[320];
    snprintf(out_bin, sizeof(out_bin), "/tmp/rustide_out_%d", g_cur_tab);

    if (strcmp(mode, "check") == 0) {
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustc --emit=check %s 2>&1", b->path);
        set_status("Checking syntax & ownership...");
    } else if (strcmp(mode, "build") == 0) {
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustc -o %s %s 2>&1", out_bin, b->path);
        set_status("Building debug binary...");
    } else if (strcmp(mode, "release") == 0) {
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustc -O -o %s %s 2>&1", out_bin, b->path);
        set_status("Building release binary (-O)...");
    } else if (strcmp(mode, "test") == 0) {
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustc --test -o %s_test %s 2>&1 && %s_test 2>&1", out_bin, b->path, out_bin);
        set_status("Running #[test] suite...");
    } else if (strcmp(mode, "fmt") == 0) {
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustfmt %s 2>&1", b->path);
        int rc = run_capture(cmd, g_output, sizeof(g_output));
        if (rc == 0) {
            (void)open_file_into_tab(b->path, 0);
            snprintf(g_output, sizeof(g_output), "Formatted %s (rustfmt 4-space style).\n", b->path);
            g_out_is_err = 0;
            set_status("Formatted with rustfmt.");
        } else { g_out_is_err = 1; set_status("rustfmt failed."); }
        return rc;
    } else if (strcmp(mode, "doc") == 0) {
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustdoc %s 2>&1", b->path);
        int rc = run_capture(cmd, g_help_custom, sizeof(g_help_custom));
        g_help_use_custom = 1; g_help_scroll = 0; g_view = VIEW_HELP;
        set_status(rc == 0 ? "Generated docs with rustdoc." : "rustdoc error.");
        return rc;
    } else {
        /* run */
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustc -o %s %s 2>&1 && %s 2>&1", out_bin, b->path, out_bin);
        set_status("Compiling & running...");
    }

    int rc = run_capture(cmd, g_output, sizeof(g_output));
    g_out_is_err = (rc != 0);
    if (rc != 0) {
        int el = rs_parse_error_line(g_output, NULL, 0);
        if (el > 0) b->err_line = el;
        set_status("Build/run finished with errors.");
    } else {
        if (!g_output[0]) snprintf(g_output, sizeof(g_output), "Success (%s, exit 0).\n", mode);
        set_status("Completed cleanly (exit 0).");
    }
    return rc;
}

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
    set_status("Stopped running Rust build/process.");
}

static void start_rust_async(const char *mode) {
    if (g_run_pid > 0 || g_run_fd >= 0) stop_running();
    rs_buf_t *b = &g_tabs[g_cur_tab];
    const char *src_path = b->path;
    char tmp_src[128];
    if (save_current_tab() != 0) {
        snprintf(tmp_src, sizeof(tmp_src), "/tmp/rustide_src_%d.rs", g_cur_tab);
        FILE *tf = fopen(tmp_src, "wb");
        if (!tf) { set_status("Failed to save source."); return; }
        fwrite(b->text, 1, (size_t)b->len, tf);
        fclose(tf);
        src_path = tmp_src;
    }
    b->err_line = 0;
    g_out_scroll = 0;
    g_out_is_err = 0;
    char cmd[1024];
    char out_bin[320];
    snprintf(out_bin, sizeof(out_bin), "/tmp/rustide_out_%d", g_cur_tab);
    int is_check = (strcmp(mode, "check") == 0);
    int is_build = (strcmp(mode, "build") == 0);
    int is_release = (strcmp(mode, "release") == 0);

    if (strcmp(mode, "test") == 0) {
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustc --test -o '%s_test' '%s' && '%s_test'", out_bin, src_path, out_bin);
    } else if (!is_check && !is_build && !is_release) {
        mode = "run";
        snprintf(cmd, sizeof(cmd), "/usr/bin/rustc -o '%s' '%s' && '%s'", out_bin, src_path, out_bin);
    }

    int pfd[2];
    snprintf(g_out_file, sizeof(g_out_file), "/tmp/rustide_out_%d.txt", (int)getpid());
    pfd[1] = open(g_out_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    pfd[0] = open(g_out_file, O_RDONLY);
    if (pfd[0] < 0 || pfd[1] < 0) {
        snprintf(g_output, sizeof(g_output), "output file failed: %s\n", strerror(errno));
        g_out_is_err = 1;
        set_status("Failed to create pipe.");
        return;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        snprintf(g_output, sizeof(g_output), "fork() failed: %s\n", strerror(errno));
        g_out_is_err = 1;
        set_status("Failed to spawn rustc.");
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
            execl("/usr/bin/rustc", "rustc", "--emit=check", src_path, (char *)NULL);
        } else if (is_build) {
            execl("/usr/bin/rustc", "rustc", "-o", out_bin, src_path, (char *)NULL);
        } else if (is_release) {
            execl("/usr/bin/rustc", "rustc", "-O", "-o", out_bin, src_path, (char *)NULL);
        } else {
            execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        }
        _exit(127);
    }
    close(pfd[1]);

    g_run_start = 0;
    g_run_pid = pid;
    g_run_fd = pfd[0];
    g_run_tab = g_cur_tab;
    snprintf(g_run_mode, sizeof(g_run_mode), "%s", mode);
    snprintf(g_output, sizeof(g_output), "[%s] Running %s (PID %d)...\n", mode, b->name, (int)pid);
    g_run_pos = strlen(g_output);
    char msg[192];
    snprintf(msg, sizeof(msg), "%s running %s (PID %d)...", mode, b->name, (int)pid);
    set_status(msg);
}

static int poll_rust_proc(void) {
    int changed = 0;
    if (g_run_pid > 0) {
        static long last_s = 0;
        struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
        if (g_run_start == 0) g_run_start = ts.tv_sec;
        if (ts.tv_sec - last_s >= 5) {
            last_s = ts.tv_sec;
            char dm[160];
            snprintf(dm, sizeof(dm), "%s running... %lds elapsed (rustc is slow under emulation; output streams in as produced) - click Stop to cancel",
                     g_run_mode, (long)(ts.tv_sec - g_run_start));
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
                close(g_run_fd); g_run_fd = -1; changed = 1; break;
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
                close(g_run_fd); g_run_fd = -1;
            }
            int rc = (w == g_run_pid && WIFEXITED(st)) ? WEXITSTATUS(st) :
                     (w == g_run_pid && WIFSIGNALED(st)) ? (128 + WTERMSIG(st)) : 0;
            g_run_pid = -1;
            rs_buf_t *b = (g_run_tab >= 0 && g_run_tab < g_tab_count) ? &g_tabs[g_run_tab] : &g_tabs[g_cur_tab];
            g_out_is_err = (rc != 0);
            if (rc != 0) {
                int el = rs_parse_error_line(g_output, NULL, 0);
                if (el > 0) b->err_line = el;
                set_status("Build/run finished with errors.");
            } else {
                set_status("Completed cleanly (exit 0).");
            }
            changed = 1;
        }
    }
    return changed;
}

static void cargo_load_manifest(void) {
    FILE *fp = fopen("/usr/lib/rust/crates/crates_manifest.txt", "rb");
    if (!fp) fp = fopen("/sys/usr/lib/rust/crates/crates_manifest.txt", "rb");
    if (fp) {
        char raw[RUSTIDE_MAX_OUTPUT - 256];
        size_t n = fread(raw, 1, sizeof(raw) - 1, fp);
        fclose(fp);
        raw[n] = '\0';
        size_t pos = (size_t)snprintf(g_cargo_text, sizeof(g_cargo_text),
                                      "Bundled Offline Crates (/usr/lib/rust/crates/):\n"
                                      "===============================================\n");
        char *line = raw;
        while (*line && pos + 8 < sizeof(g_cargo_text)) {
            char *nl = strchr(line, '\n');
            if (nl) *nl = '\0';
            if (line[0] && line[0] != '#') {
                char *v = strchr(line, '|');
                char *cat = v ? strchr(v + 1, '|') : NULL;
                char *desc = cat ? strchr(cat + 1, '|') : NULL;
                if (v && cat && desc) {
                    *v = '\0'; *cat = '\0'; *desc = '\0';
                    pos += (size_t)snprintf(g_cargo_text + pos, sizeof(g_cargo_text) - pos,
                                            "  %-12s %-14s [%-6s] %s\n", line, v + 1, cat + 1, desc + 1);
                } else {
                    pos += (size_t)snprintf(g_cargo_text + pos, sizeof(g_cargo_text) - pos, "  %s\n", line);
                }
            }
            if (!nl) break;
            line = nl + 1;
        }
    } else {
        snprintf(g_cargo_text, sizeof(g_cargo_text),
                 "Bundled Offline Crates (/usr/lib/rust/crates/):\n"
                 "  std 1.78.0-amix64 | arexx 1.0.0 | amiga 1.0.0\n"
                 "  amiga_sys 1.0.0 | amiga_gfx 1.0.0 | amiga_sound 1.0.0\n"
                 "  serde_json 1.0.120 | rand 0.8.5 | sha2 0.10.8\n"
                 "  crc32 1.2.0 | regex 1.10.6 | chrono 0.4.38 | flate2 1.0.30 | clap 4.5.9\n");
    }
    g_cargo_scroll = 0;
}

static void cargo_refresh_crates(void) {
    char buf[RUSTIDE_MAX_OUTPUT];
    int rc = run_capture("/usr/bin/cargo tree 2>&1", buf, sizeof(buf));
    if (rc == 0 && buf[0]) snprintf(g_cargo_text, sizeof(g_cargo_text), "%s", buf);
    else snprintf(g_cargo_text, sizeof(g_cargo_text),
                  "Bundled Offline Crates (/usr/lib/rust/crates/):\n"
                  "  std 1.78.0-amix64 | arexx 1.0.0 | amiga 1.0.0\n"
                  "  serde_json 1.0.120 | rand 0.8.5 | sha2 0.10.8\n"
                  "  crc32 1.2.0 | regex 1.10.6 | chrono 0.4.38 | flate2 1.0.30 | clap 4.5.9\n");
    g_cargo_scroll = 0;
}

static void git_run_op(const char *op, const char *arg) {
    char cmd[512];
    if (strcmp(op, "status") == 0) snprintf(cmd, sizeof(cmd), "git status -sb 2>&1");
    else if (strcmp(op, "diff") == 0) snprintf(cmd, sizeof(cmd), "git diff --stat 2>&1");
    else if (strcmp(op, "pull") == 0) snprintf(cmd, sizeof(cmd), "git pull 2>&1");
    else if (strcmp(op, "push") == 0) snprintf(cmd, sizeof(cmd), "git push 2>&1");
    else if (strcmp(op, "commit") == 0) snprintf(cmd, sizeof(cmd), "git add -A && git commit -m \"%s\" 2>&1", arg ? arg : "RustIDE update");
    else snprintf(cmd, sizeof(cmd), "git status -sb 2>&1");
    (void)run_capture(cmd, g_git_text, sizeof(g_git_text));
    if (strcmp(op, "status") == 0) {
        char br[64];
        if (run_capture("git rev-parse --abbrev-ref HEAD 2>/dev/null", br, sizeof(br)) == 0 && br[0]) {
            br[strcspn(br, "\r\n")] = '\0';
            snprintf(g_git_branch, sizeof(g_git_branch), "%s", br);
        }
    }
    g_git_scroll = 0;
}

static void launch_amigithub(void) {
    if (fork() == 0) {
        execl("/usr/bin/amigithub", "amigithub", (char *)NULL);
        _exit(127);
    }
    set_status("Launched AmIGitHub.");
}

/* ==================== ARexx Command Handler ==================== */
static int handle_rexx_cmd(const char *raw, char *rep, size_t rcap, int *quit_flag) {
    while (*raw && isspace((unsigned char)*raw)) raw++;
    char cmd[64]; const char *arg = raw;
    size_t ci = 0;
    while (*arg && !isspace((unsigned char)*arg) && ci + 1 < sizeof(cmd)) cmd[ci++] = *arg++;
    cmd[ci] = '\0';
    while (*arg && isspace((unsigned char)*arg)) arg++;

    if (strcasecmp(cmd, "VERSION") == 0) {
        snprintf(rep, rcap, "AmI x64 RustIDE 1.0 (rustc 1.78.0-amix64)");
        return 0;
    }
    if (strcasecmp(cmd, "STATUS") == 0) {
        int ln = 0, cl = 0;
        buf_cursor_line_col(&g_tabs[g_cur_tab], &ln, &cl);
        snprintf(rep, rcap, "OK file=%s line=%d col=%d tab=%s theme=%s",
                 g_tabs[g_cur_tab].name, ln + 1, cl + 1, g_view_names[g_view], th()->name);
        return 0;
    }
    if (strcasecmp(cmd, "NEW") == 0) { new_blank_tab(); g_view = VIEW_EDITOR; snprintf(rep, rcap, "OK %s", g_tabs[g_cur_tab].name); return 0; }
    if (strcasecmp(cmd, "OPEN") == 0 && *arg) {
        int rc = open_file_into_tab(arg, 1); g_view = VIEW_EDITOR;
        snprintf(rep, rcap, rc == 0 ? "OK %s" : "ERR open failed", arg);
        return rc == 0 ? 0 : 10;
    }
    if (strcasecmp(cmd, "SAVE") == 0) { int rc = save_current_tab(); snprintf(rep, rcap, rc == 0 ? "OK" : "ERR"); return rc == 0 ? 0 : 10; }
    if (strcasecmp(cmd, "GETTEXT") == 0) { snprintf(rep, rcap, "%s", g_tabs[g_cur_tab].text); return 0; }
    if (strcasecmp(cmd, "SETTEXT") == 0) {
        rs_buf_t *b = &g_tabs[g_cur_tab];
        buf_save_undo(b);
        snprintf(b->text, RUSTIDE_MAX_BUF, "%s", arg);
        b->len = (int)strlen(b->text); b->cursor = b->len; b->sel_anchor = -1; b->dirty = 1;
        snprintf(rep, rcap, "OK %d", b->len); return 0;
    }
    if (strcasecmp(cmd, "INSERTTEXT") == 0) {
        rs_buf_t *b = &g_tabs[g_cur_tab]; buf_save_undo(b); buf_insert_str(b, arg, (int)strlen(arg));
        snprintf(rep, rcap, "OK"); return 0;
    }
    if (strcasecmp(cmd, "SELECTALL") == 0) { g_tabs[g_cur_tab].sel_anchor = 0; g_tabs[g_cur_tab].cursor = g_tabs[g_cur_tab].len; snprintf(rep, rcap, "OK"); return 0; }
    if (strcasecmp(cmd, "COPY") == 0) { do_copy(0); snprintf(rep, rcap, "OK copied"); return 0; }
    if (strcasecmp(cmd, "CUT") == 0)  { do_copy(1); snprintf(rep, rcap, "OK cut"); return 0; }
    if (strcasecmp(cmd, "PASTE") == 0){ do_paste(); snprintf(rep, rcap, "OK pasted"); return 0; }
    if (strcasecmp(cmd, "CHECK") == 0){ int rc = run_rust_action("check"); snprintf(rep, rcap, rc == 0 ? "OK 0 errors" : "ERR check failed"); return rc; }
    if (strcasecmp(cmd, "BUILD") == 0){ int rc = run_rust_action("build"); snprintf(rep, rcap, rc == 0 ? "OK built" : "ERR build failed"); return rc; }
    if (strcasecmp(cmd, "RUN") == 0)  { int rc = run_rust_action("run"); snprintf(rep, rcap, rc == 0 ? "OK ran" : "ERR run failed"); return rc; }
    if (strcasecmp(cmd, "TEST") == 0) { int rc = run_rust_action("test"); snprintf(rep, rcap, rc == 0 ? "OK tests passed" : "ERR tests failed"); return rc; }
    if (strcasecmp(cmd, "FMT") == 0)  { int rc = run_rust_action("fmt"); snprintf(rep, rcap, rc == 0 ? "OK formatted" : "ERR fmt"); return rc; }
    if (strcasecmp(cmd, "DOC") == 0)  { int rc = run_rust_action("doc"); snprintf(rep, rcap, rc == 0 ? "OK doc" : "ERR doc"); return rc; }
    if (strcasecmp(cmd, "CRATES") == 0) { cargo_refresh_crates(); g_view = VIEW_CARGO; snprintf(rep, rcap, "OK 14 crates bundled"); return 0; }
    if (strcasecmp(cmd, "HELP") == 0) {
        int idx = rs_help_find_topic(*arg ? arg : "quickstart");
        if (idx >= 0) { g_help_idx = idx; g_help_use_custom = 0; g_view = VIEW_HELP; snprintf(rep, rcap, "OK %s", rs_help_get_topic(idx)->title); }
        else { rs_help_search_summary(arg, g_help_custom, sizeof(g_help_custom)); g_help_use_custom = 1; g_view = VIEW_HELP; snprintf(rep, rcap, "OK search"); }
        return 0;
    }
    if (strcasecmp(cmd, "THEME") == 0) {
        if (strcasecmp(arg, "light") == 0) g_theme_idx = 1;
        else if (strcasecmp(arg, "dark") == 0) g_theme_idx = 0;
        else g_theme_idx = (g_theme_idx + 1) % 2;
        snprintf(rep, rcap, "OK %s", th()->name); return 0;
    }
    if (strcasecmp(cmd, "TAB") == 0) {
        if (strcasecmp(arg, "cargo") == 0 || strcasecmp(arg, "crates") == 0) { g_view = VIEW_CARGO; cargo_refresh_crates(); }
        else if (strcasecmp(arg, "help") == 0) g_view = VIEW_HELP;
        else if (strcasecmp(arg, "git") == 0) { g_view = VIEW_GIT; git_run_op("status", NULL); }
        else g_view = VIEW_EDITOR;
        snprintf(rep, rcap, "OK %s", g_view_names[g_view]); return 0;
    }
    if (strcasecmp(cmd, "GETOUTPUT") == 0) { snprintf(rep, rcap, "%s", g_output); return 0; }
    if (strcasecmp(cmd, "QUIT") == 0) { if (quit_flag) *quit_flag = 1; snprintf(rep, rcap, "OK bye"); return 0; }
    snprintf(rep, rcap, "ERR unknown ARexx command: %s", cmd);
    return 10;
}

/* ==================== Rendering ==================== */
static void render_editor_view(int by, int bh) {
    const rs_color_theme_t *t = th();
    rfill(0, by, g_w, RS_SUBTAB_H, t->bg_gutter);
    rfill(0, by + RS_SUBTAB_H - 1, g_w, 1, t->border);
    int tx = 6;
    for (int i = 0; i < g_tab_count; i++) {
        char lbl[80];
        snprintf(lbl, sizeof(lbl), "%.60s%s", g_tabs[i].name, g_tabs[i].dirty ? "*" : "");
        int tw = (int)strlen(lbl) * RS_CW + 18;
        int sel = (i == g_cur_tab);
        rfill(tx, by + 2, tw, RS_SUBTAB_H - 3, sel ? t->bg_tab_sel : t->bg_tab);
        rbox(tx, by + 2, tw, RS_SUBTAB_H - 3, t->border);
        draw_str(tx + 9, by + 4, lbl, sel ? 0xFFFFFFFFU : t->fg, (tw - 8) / RS_CW);
        tx += tw + 4;
    }
    draw_btn(tx + 2, by + 2, 26, RS_SUBTAB_H - 4, "+", t->bg_btn, t->fg_accent);

    int body_y = by + RS_SUBTAB_H;
    int body_h = bh - RS_SUBTAB_H;
    int ed_h = (body_h * 66) / 100;
    int con_y = body_y + ed_h;
    int con_h = body_h - ed_h;

    rfill(0, body_y, RS_GUTTER_W, ed_h, t->bg_gutter);
    rfill(RS_GUTTER_W, body_y, 1, ed_h, t->border);

    rs_buf_t *b = &g_tabs[g_cur_tab];
    int cur_line = 0, cur_col = 0;
    buf_cursor_line_col(b, &cur_line, &cur_col);
    int vis_rows = (ed_h - 6) / RS_CH;
    if (vis_rows < 1) vis_rows = 1;
    buf_ensure_visible(b, vis_rows);

    int bdepth = 0;
    const char *p = b->text;
    int line_no = 0, row = 0;
    int maxc = (g_w - RS_GUTTER_W - 16) / RS_CW;
    if (maxc < 10) maxc = 10;
    static uint8_t kinds[1024];

    int sel0 = -1, sel1 = -1;
    if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) {
        sel0 = b->sel_anchor < b->cursor ? b->sel_anchor : b->cursor;
        sel1 = b->sel_anchor < b->cursor ? b->cursor : b->sel_anchor;
    }

    while (row < vis_rows) {
        const char *eol = strchr(p, '\n');
        int llen = eol ? (int)(eol - p) : (int)strlen(p);
        int hlen = llen < 1020 ? llen : 1020;
        memset(kinds, 0, (size_t)hlen);
        rs_highlight_line(p, hlen, &bdepth, kinds);

        if (line_no >= b->scroll_line) {
            int ry = body_y + 4 + row * RS_CH;
            if (line_no == cur_line) rfill(RS_GUTTER_W + 1, ry, g_w - RS_GUTTER_W - 1, RS_CH, t->bg_active_line);
            if (b->err_line > 0 && line_no + 1 == b->err_line) rfill(2, ry + 4, 8, 8, t->fg_err);
            char ln_s[12]; snprintf(ln_s, sizeof(ln_s), "%3d", line_no + 1);
            draw_str(10, ry, ln_s, line_no == cur_line ? t->fg_accent : t->fg_dim, 4);

            int line_off = (int)(p - b->text);
            int cx = RS_GUTTER_W + 8;
            int draw_n = hlen < maxc ? hlen : maxc;
            for (int i = 0; i < draw_n; i++) {
                unsigned char ch = (unsigned char)p[i];
                int is_sel = (sel0 >= 0 && line_off + i >= sel0 && line_off + i < sel1);
                if (ch == '\t') {
                    if (is_sel) rfill(cx, ry, RS_CW * 4, RS_CH, 0xFFCC5526U);
                    cx += RS_CW * 4; continue;
                }
                if (is_sel) rfill(cx, ry, RS_CW, RS_CH, 0xFFCC5526U);
                if (ch >= 32 && ch <= 126)
                    draw_ch(cx, ry, ch, is_sel ? 0xFFFFFFFFU : rs_tok_color(t, kinds[i]));
                cx += RS_CW;
            }
            if (line_no == cur_line) {
                int caret_x = RS_GUTTER_W + 8 + cur_col * RS_CW;
                if (caret_x < g_w - 4) rfill(caret_x, ry, 2, RS_CH, t->fg_accent);
            }
            row++;
        }
        if (!eol) break;
        p = eol + 1;
        line_no++;
    }

    rfill(0, con_y, g_w, 22, t->bg_panel);
    rfill(0, con_y, g_w, 1, t->border);
    rfill(0, con_y + 21, g_w, 1, t->border);
    draw_str(8, con_y + 3, "Output Console (F5 Run | F6 Check | F8 Test | Click error line)", t->fg_accent, 72);
    draw_btn(g_w - 298, con_y + 2, 68, 18, "Run", t->bg_btn_accent, 0xFFFFFFFFU);
    draw_btn(g_w - 224, con_y + 2, 68, 18, "Check", t->bg_btn, t->fg);
    draw_btn(g_w - 150, con_y + 2, 68, 18, "Test", t->bg_btn, t->fg);
    draw_btn(g_w - 76,  con_y + 2, 68, 18, "Clear", t->bg_btn, t->fg);

    rfill(0, con_y + 22, g_w, con_h - 22, t->bg_input);
    draw_text_block(4, con_y + 22, g_w - 8, con_h - 24, g_output,
                    g_out_is_err ? t->fg_err : t->fg_ok, g_out_scroll);
}

static void render_cargo_view(int y0, int h) {
    const rs_color_theme_t *t = th();
    rfill(0, y0, g_w, 34, t->bg_panel);
    rfill(0, y0 + 33, g_w, 1, t->border);
    draw_str(10, y0 + 9, "Cargo & Bundled Crates:", t->fg_accent, 28);
    draw_btn(250, y0 + 6, 108, 22, "New Project", t->bg_btn_accent, 0xFFFFFFFFU);
    draw_btn(366, y0 + 6, 86,  22, "Tree",        t->bg_btn, t->fg);
    draw_btn(460, y0 + 6, 98,  22, "Run Tests",   t->bg_btn, t->fg);
    draw_btn(566, y0 + 6, 98,  22, "Gen Docs",    t->bg_btn, t->fg);
    draw_btn(672, y0 + 6, 92,  22, "rustfmt",     t->bg_btn, t->fg);
    rfill(0, y0 + 34, g_w, h - 34, t->bg_input);
    draw_text_block(8, y0 + 38, g_w - 16, h - 42, g_cargo_text, t->fg, g_cargo_scroll);
}

static void render_help_view(int y0, int h) {
    const rs_color_theme_t *t = th();
    rfill(0, y0, g_w, 32, t->bg_panel);
    rfill(0, y0 + 31, g_w, 1, t->border);
    draw_str(10, y0 + 8, "Search / rustdoc:", t->fg_dim, 18);
    rfill(160, y0 + 5, g_w - 358, 22, t->bg_input);
    rbox(160, y0 + 5, g_w - 358, 22, t->border);
    draw_str(166, y0 + 8, g_help_query, t->fg, (g_w - 370) / RS_CW);
    draw_btn(g_w - 188, y0 + 5, 84, 22, "Search", t->bg_btn, t->fg);
    draw_btn(g_w - 96,  y0 + 5, 84, 22, "rustdoc", t->bg_btn_accent, 0xFFFFFFFFU);

    int body_y = y0 + 32, body_h = h - 32;
    rfill(0, body_y, RS_SIDE_W, body_h, t->bg_gutter);
    rfill(RS_SIDE_W, body_y, 1, body_h, t->border);
    int cnt = rs_help_topic_count();
    for (int i = 0; i < cnt; i++) {
        const rs_help_topic_t *tp = rs_help_get_topic(i);
        int ry = body_y + 8 + i * 28;
        int sel = (!g_help_use_custom && i == g_help_idx);
        rfill(6, ry, RS_SIDE_W - 12, 24, sel ? t->bg_tab_sel : t->bg_panel);
        rbox(6, ry, RS_SIDE_W - 12, 24, t->border);
        draw_str(12, ry + 4, tp->title, sel ? 0xFFFFFFFFU : t->fg, 28);
    }
    rfill(RS_SIDE_W + 1, body_y, g_w - RS_SIDE_W - 1, body_h, t->bg);
    const char *txt = g_help_use_custom ? g_help_custom : rs_help_get_topic(g_help_idx)->body;
    draw_text_block(RS_SIDE_W + 10, body_y + 6, g_w - RS_SIDE_W - 20, body_h - 12, txt, t->fg, g_help_scroll);
}

static void render_git_view(int y0, int h) {
    const rs_color_theme_t *t = th();
    rfill(0, y0, g_w, 58, t->bg_panel);
    rfill(0, y0 + 57, g_w, 1, t->border);
    draw_str(10, y0 + 6, "Branch:", t->fg_dim, 8);
    draw_str(74, y0 + 6, g_git_branch, t->fg_ok, 24);
    int bx = 8, by = y0 + 28;
    draw_btn(bx, by, 78, 22, "Status", t->bg_btn_accent, 0xFFFFFFFFU); bx += 84;
    draw_btn(bx, by, 68, 22, "Diff", t->bg_btn, t->fg); bx += 74;
    draw_btn(bx, by, 84, 22, "Commit", t->bg_btn, t->fg); bx += 90;
    draw_btn(bx, by, 68, 22, "Pull", t->bg_btn, t->fg); bx += 74;
    draw_btn(bx, by, 68, 22, "Push", t->bg_btn, t->fg); bx += 74;
    draw_btn(bx, by, 120, 22, "AmIGitHub", t->bg_btn, t->fg);
    rfill(0, y0 + 58, g_w, h - 58, t->bg_input);
    draw_text_block(8, y0 + 62, g_w - 16, h - 66, g_git_text, t->fg, g_git_scroll);
}

static void render_modal(void) {
    if (g_modal == MOD_NONE) return;
    const rs_color_theme_t *t = th();
    int mw = 520, mh = (g_modal == MOD_ABOUT) ? 200 : 140;
    int mx = (g_w - mw) / 2, my = (g_h - mh) / 2;
    rfill(mx + 4, my + 4, mw, mh, 0xFF0A080CU);
    rfill(mx, my, mw, mh, t->bg_panel);
    rbox(mx, my, mw, mh, t->fg_accent);
    rfill(mx, my, mw, 26, t->bg_tab_sel);
    draw_str(mx + 12, my + 5, g_modal_title, 0xFFFFFFFFU, 56);
    if (g_modal == MOD_ABOUT) {
        draw_str(mx + 18, my + 44, "AmI x64 RustIDE 1.0 - Rust 2021 IDE for MC68060", t->fg_accent, 58);
        draw_str(mx + 18, my + 70, "rustc 1.78.0-amix64 + cargo + rustfmt + rustdoc", t->fg, 58);
        draw_str(mx + 18, my + 94, "13 bundled crates (amiga_sys, gfx, sound, arexx...)", t->fg, 58);
        draw_str(mx + 18, my + 118, "Full Clipboard | ARexx RUSTIDE.1 | GPLv3 / MIT", t->fg_dim, 58);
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
    const rs_color_theme_t *t = th();
    rfill(0, 0, g_w, g_h, t->bg);

    rfill(0, 0, g_w, RS_TOP_H, t->bg_panel);
    rfill(0, RS_TOP_H - 1, g_w, 1, t->border);
    int tx = 6;
    for (int i = 0; i < 4; i++) {
        int tw = (int)strlen(g_view_names[i]) * RS_CW + 24;
        rfill(tx, 3, tw, RS_TOP_H - 4, (i == (int)g_view) ? t->bg_tab_sel : t->bg_tab);
        rbox(tx, 3, tw, RS_TOP_H - 4, t->border);
        draw_str(tx + 12, 6, g_view_names[i], (i == (int)g_view) ? 0xFFFFFFFFU : t->fg_dim, (tw - 8) / RS_CW);
        tx += tw + 5;
    }
    draw_str(g_w - 280, 6, "Rust 1.78 (2021) | ARexx: RUSTIDE", t->fg_dim, 36);

    int body_y = RS_TOP_H;
    int body_h = g_h - RS_TOP_H - RS_STAT_H;
    switch (g_view) {
        case VIEW_EDITOR: render_editor_view(body_y, body_h); break;
        case VIEW_CARGO:  render_cargo_view(body_y, body_h);  break;
        case VIEW_HELP:   render_help_view(body_y, body_h);   break;
        case VIEW_GIT:    render_git_view(body_y, body_h);    break;
    }

    int sy = g_h - RS_STAT_H;
    rfill(0, sy, g_w, RS_STAT_H, t->bg_panel);
    rfill(0, sy, g_w, 1, t->border);
    int ln = 0, cl = 0;
    buf_cursor_line_col(&g_tabs[g_cur_tab], &ln, &cl);
    char right[64];
    snprintf(right, sizeof(right), "Ln %d Col %d | %s", ln + 1, cl + 1, t->name);
    draw_str(10, sy + 4, g_status, t->fg, (g_w - 270) / RS_CW);
    draw_str(g_w - (int)strlen(right) * RS_CW - 12, sy + 4, right, t->fg_accent, 34);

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
    strcpy(ms.menu_titles[2], "Build");
    strcpy(ms.menu_titles[3], "Cargo");
    strcpy(ms.menu_titles[4], "GitHub");
    strcpy(ms.menu_titles[5], "Help");

    int k = 0;
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "New .rs (Ctrl+N)");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "New Cargo Project...");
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
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Format (rustfmt)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Find / Goto...");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Toggle Theme (F9)");

    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Run (F5)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Check (F6)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Build Debug (F7)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Build Release (-O)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Test #[test] (F8)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Clean /tmp");

    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Crates & Deps");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Cargo Tree");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Generate Docs (rustdoc)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "Open ARexx Example");

    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Git Status");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Git Diff");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Commit Changes...");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Pull");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Push");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Open AmIGitHub");

    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Rust Help Guide (F1)");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Ownership & Borrowing");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "ARexx Reference");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "Bundled Crates");
    ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, "About RustIDE");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 64; tb.tile_h = 26; tb.pad = 4; tb.gap = 3; tb.count = 14;
    const struct { uint16_t id, icon; const char *lbl; const char *tip; } btns[14] = {
        { 1,  1,  "New",    "New Rust file (Ctrl+N)" },
        { 2,  2,  "Open",   "Open .rs file" },
        { 3,  3,  "Save",   "Save file (Ctrl+S)" },
        { 4,  10, "Cut",    "Cut selection (Ctrl+X)" },
        { 5,  11, "Copy",   "Copy selection (Ctrl+C)" },
        { 6,  12, "Paste",  "Paste clipboard (Ctrl+V)" },
        { 7,  5,  "Run",    "Compile & run (F5)" },
        { 8,  9,  "Check",  "Check syntax/borrow (F6)" },
        { 9,  13, "Build",  "Build debug (F7)" },
        { 10, 14, "Test",   "Run #[test] suite (F8)" },
        { 11, 15, "Fmt",    "Format with rustfmt" },
        { 12, 18, "Crates", "Bundled crates & Cargo" },
        { 13, 16, "Help",   "Rust Help Guide (F1)" },
        { 14, 22, "Theme",  "Toggle Dark/Light (F9)" },
    };
    for (int i = 0; i < 14; i++) {
        tb.tiles[i].tile_id = btns[i].id;
        tb.tiles[i].menu_code = 0xFFFF;
        tb.tiles[i].flags = 0x0010;
        tb.tiles[i].gfx_type = 3;
        tb.tiles[i].gfx_ptr = btns[i].icon;
        strncpy(tb.tiles[i].label, btns[i].lbl, sizeof(tb.tiles[i].label) - 1);
        strncpy(tb.tiles[i].tooltip, btns[i].tip, sizeof(tb.tiles[i].tooltip) - 1);
    }
    (void)amiga_wb_win_chrome(win, 1, &tb, 0);
}

static void open_modal(rs_modal_t m, const char *title, const char *init_val) {
    g_modal = m;
    snprintf(g_modal_title, sizeof(g_modal_title), "%s", title);
    snprintf(g_modal_input, sizeof(g_modal_input), "%s", init_val ? init_val : "");
}

static void confirm_modal(void) {
    rs_modal_t m = g_modal; g_modal = MOD_NONE;
    if (m == MOD_FIND && g_modal_input[0]) {
        rs_buf_t *b = &g_tabs[g_cur_tab];
        if (isdigit((unsigned char)g_modal_input[0])) {
            int ln = atoi(g_modal_input);
            if (ln > 0) { b->cursor = buf_line_offset(b, ln - 1); b->sel_anchor = -1; set_status("Jumped to line."); }
        } else {
            char *hit = strcasestr(b->text + b->cursor, g_modal_input);
            if (!hit) hit = strcasestr(b->text, g_modal_input);
            if (hit) { b->cursor = (int)(hit - b->text); b->sel_anchor = -1; set_status("Match found."); }
            else set_status("No match found.");
        }
    } else if (m == MOD_NEWPRJ && g_modal_input[0]) {
        char cmd[512]; snprintf(cmd, sizeof(cmd), "/usr/bin/cargo new %s 2>&1", g_modal_input);
        (void)run_capture(cmd, g_cargo_text, sizeof(g_cargo_text));
        char main_rs[320]; snprintf(main_rs, sizeof(main_rs), "%s/src/main.rs", g_modal_input);
        (void)open_file_into_tab(main_rs, 1);
        g_view = VIEW_EDITOR;
    } else if (m == MOD_COMMIT) {
        git_run_op("commit", g_modal_input);
        g_view = VIEW_GIT;
    }
}

int main(int argc, char **argv) {
    const char *rexx_cmd = NULL;
    const char *open_path = NULL;
    const char *init_tab = NULL;
    int init_theme = 0, hold_ms = 0, do_run = 0, do_check = 0;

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
    strcpy(g_output, "AmI x64 RustIDE 1.0 Ready — Press F5 to Run, F6 to Check, F8 to Test, F1 for Help.\n");
    cargo_load_manifest();
    strcpy(g_git_text, "Click 'Status' to inspect the current Git repository.\n");

    if (rexx_cmd) {
        char rep[2048] = "OK";
        int qf = 0;
        int rc = handle_rexx_cmd(rexx_cmd, rep, sizeof(rep), &qf);
        puts(rep);
        return rc;
    }
    if (do_check) { int rc = run_rust_action("check"); fputs(g_output, stdout); return rc; }
    if (do_run) { int rc = run_rust_action("run"); fputs(g_output, stdout); if (!init_tab) return rc; }

    if (init_tab) {
        if (strcasecmp(init_tab, "cargo") == 0 || strcasecmp(init_tab, "crates") == 0) g_view = VIEW_CARGO;
        else if (strcasecmp(init_tab, "help") == 0) g_view = VIEW_HELP;
        else if (strcasecmp(init_tab, "git") == 0) { g_view = VIEW_GIT; git_run_op("status", NULL); }
    }

    if (ensure_fb(RS_INIT_W, RS_INIT_H - RS_CHROME_H) != 0) return 1;
    int win = amiga_wb_win_open("AmI x64 RustIDE 1.0 - Rust 2021 IDE", RS_INIT_W, RS_INIT_H, AMIGA_WB_WIN_MENU);
    if (win < 0) { free(g_fb); return 1; }
    g_win = win;
    setup_chrome(win);

    char rx_name[32];
    int rx_h = amiga_rexx_port_open("RUSTIDE", rx_name, sizeof(rx_name));
    render_ui(win);
    printf("[RUSTIDE-READY] port=%s tab=%s file=%s theme=%s\n",
           rx_h >= 0 ? rx_name : "none", g_view_names[g_view],
           g_tabs[g_cur_tab].name, th()->name);
    fflush(stdout);

    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    int running = 1;
    while (running) {
        if (hold_ms > 0) {
            struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
            long el = (long)((tn.tv_sec - t0.tv_sec) * 1000L + (tn.tv_nsec - t0.tv_nsec) / 1000000L);
            if (el >= hold_ms) break;
        }
        if (rx_h >= 0) {
            char rxc[512];
            int mid = amiga_rexx_port_poll(rx_h, rxc, sizeof(rxc));
            if (mid > 0) {
                char rep[2048] = "OK"; int qf = 0;
                int rc = handle_rexx_cmd(rxc, rep, sizeof(rep), &qf);
                amiga_rexx_port_reply(rx_h, mid, rc, rep);
                if (qf) { running = 0; break; }
                render_ui(win);
            }
        }
        if (poll_rust_proc()) {
            render_ui(win);
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 30) <= 0) continue;

        if (ev.type == AMIGA_WB_EV_CLOSE) running = 0;
        else if (ev.type == AMIGA_WB_EV_RESIZE) {
            if (ev.x > 0 && ev.y > 0) (void)ensure_fb(ev.x, ev.y);
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
            switch (ev.code) {
                case 1:  new_blank_tab(); g_view = VIEW_EDITOR; break;
                case 2: {
                    char chosen[RUSTIDE_MAX_PATH];
                    if (amiga_wb_open_file_dialog("Open Rust File", "/sys/Examples/Rust", "*.rs;*.toml;*.txt", chosen, sizeof(chosen)) > 0) {
                        (void)open_file_into_tab(chosen, 1); g_view = VIEW_EDITOR;
                    }
                    break;
                }
                case 3:  (void)save_current_tab(); break;
                case 4:  do_copy(1); break;
                case 5:  do_copy(0); break;
                case 6:  do_paste(); break;
                case 7:  start_rust_async("run"); g_view = VIEW_EDITOR; break;
                case 8:  start_rust_async("check"); g_view = VIEW_EDITOR; break;
                case 9:  start_rust_async("build"); g_view = VIEW_EDITOR; break;
                case 10: start_rust_async("test"); g_view = VIEW_EDITOR; break;
                case 11: (void)run_rust_action("fmt"); g_view = VIEW_EDITOR; break;
                case 12: cargo_refresh_crates(); g_view = VIEW_CARGO; break;
                case 13: g_view = VIEW_HELP; g_help_use_custom = 0; break;
                case 14: g_theme_idx = (g_theme_idx + 1) % 2; break;
                default: break;
            }
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
            uint16_t mn = (uint16_t)(ev.code & 0x1F);
            uint16_t it = (uint16_t)((ev.code >> 5) & 0x3F);
            if (mn == 0) {
                if (it == 0) { new_blank_tab(); g_view = VIEW_EDITOR; }
                else if (it == 1) open_modal(MOD_NEWPRJ, "New Cargo Project Path", "/tmp/my_rust_app");
                else if (it == 2) {
                    char chosen[RUSTIDE_MAX_PATH];
                    if (amiga_wb_open_file_dialog("Open Rust File", "/sys/Examples/Rust", "*.rs;*.toml;*.txt", chosen, sizeof(chosen)) > 0) {
                        (void)open_file_into_tab(chosen, 1); g_view = VIEW_EDITOR;
                    }
                } else if (it == 3) (void)save_current_tab();
                else if (it == 4) {
                    char chosen[RUSTIDE_MAX_PATH];
                    if (amiga_wb_save_file_dialog("Save Rust File As", "/sys/Examples/Rust",
                        g_tabs[g_cur_tab].name[0] ? g_tabs[g_cur_tab].name : "main.rs", "*.rs", chosen, sizeof(chosen)) > 0) {
                        snprintf(g_tabs[g_cur_tab].path, sizeof(g_tabs[g_cur_tab].path), "%s", chosen);
                        (void)save_current_tab();
                    }
                } else if (it == 5) (void)amiga_wb_print_window(win, g_tabs[g_cur_tab].name, 0, 0);
                else if (it == 6) running = 0;
            } else if (mn == 1) {
                if (it == 0) buf_undo(&g_tabs[g_cur_tab]);
                else if (it == 1) do_copy(1);
                else if (it == 2) do_copy(0);
                else if (it == 3) do_paste();
                else if (it == 4) { g_tabs[g_cur_tab].sel_anchor = 0; g_tabs[g_cur_tab].cursor = g_tabs[g_cur_tab].len; }
                else if (it == 5) (void)run_rust_action("fmt");
                else if (it == 6) open_modal(MOD_FIND, "Find Text or Line Number", "");
                else if (it == 7) g_theme_idx = (g_theme_idx + 1) % 2;
            } else if (mn == 2) {
                if (it == 0) start_rust_async("run");
                else if (it == 1) start_rust_async("check");
                else if (it == 2) start_rust_async("build");
                else if (it == 3) start_rust_async("release");
                else if (it == 4) start_rust_async("test");
                else if (it == 5) { stop_running(); (void)system("rm -f /tmp/rustide_out_*"); set_status("Cleaned build outputs."); }
                g_view = VIEW_EDITOR;
            } else if (mn == 3) {
                if (it == 0 || it == 1) { cargo_refresh_crates(); g_view = VIEW_CARGO; }
                else if (it == 2) (void)run_rust_action("doc");
                else if (it == 3) { (void)open_file_into_tab("/sys/Examples/Rust/arexx_workbench.rs", 1); g_view = VIEW_EDITOR; }
            } else if (mn == 4) {
                if (it == 0) { g_view = VIEW_GIT; git_run_op("status", NULL); }
                else if (it == 1) { g_view = VIEW_GIT; git_run_op("diff", NULL); }
                else if (it == 2) open_modal(MOD_COMMIT, "Git Commit Message", "Update from AmI x64 RustIDE");
                else if (it == 3) { g_view = VIEW_GIT; git_run_op("pull", NULL); }
                else if (it == 4) { g_view = VIEW_GIT; git_run_op("push", NULL); }
                else if (it == 5) launch_amigithub();
            } else if (mn == 5) {
                if (it == 0) { g_view = VIEW_HELP; g_help_idx = 0; g_help_use_custom = 0; }
                else if (it == 1) { g_view = VIEW_HELP; g_help_idx = 2; g_help_use_custom = 0; }
                else if (it == 2) { g_view = VIEW_HELP; g_help_idx = 7; g_help_use_custom = 0; }
                else if (it == 3) { g_view = VIEW_HELP; g_help_idx = 5; g_help_use_custom = 0; }
                else if (it == 4) open_modal(MOD_ABOUT, "About AmI x64 RustIDE", "");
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
                render_ui(win); continue;
            }
            if (ev.y < RS_TOP_H) {
                int tx = 6;
                for (int i = 0; i < 4; i++) {
                    int tw = (int)strlen(g_view_names[i]) * RS_CW + 24;
                    if (ev.x >= tx && ev.x < tx + tw) {
                        g_view = (rs_view_t)i;
                        if (g_view == VIEW_CARGO) cargo_refresh_crates();
                        if (g_view == VIEW_GIT && strcmp(g_git_branch, "(not loaded)") == 0) git_run_op("status", NULL);
                        break;
                    }
                    tx += tw + 5;
                }
                render_ui(win); continue;
            }
            int by = RS_TOP_H, bh = g_h - RS_TOP_H - RS_STAT_H;
            if (g_view == VIEW_EDITOR) {
                if (ev.y < by + RS_SUBTAB_H) {
                    int tx = 6;
                    for (int i = 0; i < g_tab_count; i++) {
                        char lbl[80]; snprintf(lbl, sizeof(lbl), "%.60s%s", g_tabs[i].name, g_tabs[i].dirty ? "*" : "");
                        int tw = (int)strlen(lbl) * RS_CW + 18;
                        if (ev.x >= tx && ev.x < tx + tw) { g_cur_tab = i; break; }
                        tx += tw + 4;
                    }
                    if (ev.x >= tx + 2 && ev.x < tx + 28) new_blank_tab();
                } else {
                    int body_y = by + RS_SUBTAB_H;
                    int ed_h = ((bh - RS_SUBTAB_H) * 66) / 100;
                    int con_y = body_y + ed_h;
                    if (ev.y >= con_y && ev.y < con_y + 22) {
                        if (ev.x >= g_w - 298 && ev.x < g_w - 230) start_rust_async("run");
                        else if (ev.x >= g_w - 224 && ev.x < g_w - 156) start_rust_async("check");
                        else if (ev.x >= g_w - 150 && ev.x < g_w - 82) start_rust_async("test");
                        else if (ev.x >= g_w - 76) { stop_running(); g_output[0] = '\0'; g_tabs[g_cur_tab].err_line = 0; }
                    } else if (ev.y >= con_y + 22) {
                        int el = rs_parse_error_line(g_output, NULL, 0);
                        if (el > 0) {
                            g_tabs[g_cur_tab].cursor = buf_line_offset(&g_tabs[g_cur_tab], el - 1);
                            g_tabs[g_cur_tab].err_line = el;
                            set_status("Jumped to compiler error line.");
                        }
                    } else {
                        rs_buf_t *b = &g_tabs[g_cur_tab];
                        int pos = buf_pos_from_xy(b, body_y, ev.x, ev.y);
                        b->cursor = pos;
                        b->sel_anchor = pos;
                        g_mouse_drag = 1;
                    }
                }
            } else if (g_view == VIEW_CARGO && ev.y < by + 34) {
                if (ev.x >= 250 && ev.x < 358) open_modal(MOD_NEWPRJ, "New Cargo Project Path", "/tmp/my_rust_app");
                else if (ev.x >= 366 && ev.x < 452) cargo_refresh_crates();
                else if (ev.x >= 460 && ev.x < 558) { start_rust_async("test"); g_view = VIEW_EDITOR; }
                else if (ev.x >= 566 && ev.x < 664) (void)run_rust_action("doc");
                else if (ev.x >= 672 && ev.x < 764) { (void)run_rust_action("fmt"); g_view = VIEW_EDITOR; }
            } else if (g_view == VIEW_HELP) {
                if (ev.y < by + 32) {
                    if (ev.x >= g_w - 188 && ev.x < g_w - 104) {
                        int idx = rs_help_find_topic(g_help_query);
                        if (idx >= 0) { g_help_idx = idx; g_help_use_custom = 0; }
                        else { rs_help_search_summary(g_help_query, g_help_custom, sizeof(g_help_custom)); g_help_use_custom = 1; }
                        g_help_scroll = 0;
                    } else if (ev.x >= g_w - 96) {
                        (void)run_rust_action("doc");
                    }
                } else if (ev.x < RS_SIDE_W) {
                    int idx = (ev.y - (by + 32) - 8) / 28;
                    if (idx >= 0 && idx < rs_help_topic_count()) {
                        g_help_idx = idx; g_help_use_custom = 0; g_help_scroll = 0;
                    }
                }
            } else if (g_view == VIEW_GIT && ev.y >= by + 28 && ev.y < by + 56) {
                int x = ev.x;
                if (x >= 8 && x < 86) git_run_op("status", NULL);
                else if (x >= 92 && x < 160) git_run_op("diff", NULL);
                else if (x >= 166 && x < 250) open_modal(MOD_COMMIT, "Git Commit Message", "Update from AmI x64 RustIDE");
                else if (x >= 256 && x < 324) git_run_op("pull", NULL);
                else if (x >= 330 && x < 398) git_run_op("push", NULL);
                else if (x >= 404 && x < 524) launch_amigithub();
            }
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_MOUSE_MOVE && g_mouse_drag && g_view == VIEW_EDITOR) {
            int body_y = RS_TOP_H + RS_SUBTAB_H;
            g_tabs[g_cur_tab].cursor = buf_pos_from_xy(&g_tabs[g_cur_tab], body_y, ev.x, ev.y);
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_MOUSE_UP) {
            if (g_mouse_drag) {
                rs_buf_t *b = &g_tabs[g_cur_tab];
                if (b->sel_anchor == b->cursor) b->sel_anchor = -1;
                g_mouse_drag = 0;
                render_ui(win);
            }
        } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
            if (ev.code == 0x50) { g_view = VIEW_HELP; g_help_use_custom = 0; }
            else if (ev.code == 0x54) { start_rust_async("run"); g_view = VIEW_EDITOR; }
            else if (ev.code == 0x55) { start_rust_async("check"); g_view = VIEW_EDITOR; }
            else if (ev.code == 0x56) { start_rust_async("build"); g_view = VIEW_EDITOR; }
            else if (ev.code == 0x57) { start_rust_async("test"); g_view = VIEW_EDITOR; }
            else if (ev.code == 0x58) { g_theme_idx = (g_theme_idx + 1) % 2; }
            else if (g_view == VIEW_EDITOR) {
                rs_buf_t *b = &g_tabs[g_cur_tab];
                int shift = (ev.qual & 0x0003U) ? 1 : 0;
                if (ev.code == 0x4F || ev.code == 0x4E || ev.code == 0x4C || ev.code == 0x4D ||
                    ev.code == 0x70 || ev.code == 0x71) {
                    if (shift) { if (b->sel_anchor < 0) b->sel_anchor = b->cursor; }
                    else b->sel_anchor = -1;
                    if (ev.code == 0x4F && b->cursor > 0) b->cursor--;
                    else if (ev.code == 0x4E && b->cursor < b->len) b->cursor++;
                    else if (ev.code == 0x70) { int ln = 0; buf_cursor_line_col(b, &ln, NULL); b->cursor = buf_line_offset(b, ln); }
                    else if (ev.code == 0x71) {
                        int ln = 0; buf_cursor_line_col(b, &ln, NULL);
                        int off = buf_line_offset(b, ln);
                        while (off < b->len && b->text[off] != '\n') off++;
                        b->cursor = off;
                    } else if (ev.code == 0x4C) {
                        int ln = 0, cl = 0; buf_cursor_line_col(b, &ln, &cl);
                        if (ln > 0) {
                            int off = buf_line_offset(b, ln - 1);
                            int ll = 0; while (off + ll < b->len && b->text[off + ll] != '\n') ll++;
                            b->cursor = off + (cl < ll ? cl : ll);
                        } else b->cursor = 0;
                    } else if (ev.code == 0x4D) {
                        int ln = 0, cl = 0; buf_cursor_line_col(b, &ln, &cl);
                        if (ln + 1 < count_lines(b->text)) {
                            int off = buf_line_offset(b, ln + 1);
                            int ll = 0; while (off + ll < b->len && b->text[off + ll] != '\n') ll++;
                            b->cursor = off + (cl < ll ? cl : ll);
                        } else b->cursor = b->len;
                    }
                    if (shift && b->sel_anchor == b->cursor) b->sel_anchor = -1;
                } else if (ev.code == 0x46) {
                    buf_save_undo(b);
                    if (b->sel_anchor >= 0 && b->sel_anchor != b->cursor) buf_delete_sel(b);
                    else if (b->cursor < b->len) {
                        memmove(b->text + b->cursor, b->text + b->cursor + 1, (size_t)(b->len - b->cursor));
                        b->len--; b->dirty = 1;
                    }
                }
            } else if (g_view == VIEW_HELP) {
                if (ev.code == 0x4C && g_help_scroll > 0) g_help_scroll--;
                else if (ev.code == 0x4D) g_help_scroll++;
            } else if (g_view == VIEW_CARGO) {
                if (ev.code == 0x4C && g_cargo_scroll > 0) g_cargo_scroll--;
                else if (ev.code == 0x4D) g_cargo_scroll++;
            } else if (g_view == VIEW_GIT) {
                if (ev.code == 0x4C && g_git_scroll > 0) g_git_scroll--;
                else if (ev.code == 0x4D) g_git_scroll++;
            }
            render_ui(win);
        } else if (ev.type == AMIGA_WB_EV_KEY) {
            unsigned char ch = (unsigned char)ev.code;
            if (g_modal != MOD_NONE) {
                if (ch == 0x1B) g_modal = MOD_NONE;
                else if (ch == '\r' || ch == '\n') confirm_modal();
                else if ((ch == 8 || ch == 127) && g_modal != MOD_ABOUT) {
                    size_t l = strlen(g_modal_input); if (l > 0) g_modal_input[l - 1] = '\0';
                } else if (ch >= 32 && ch <= 126 && g_modal != MOD_ABOUT) {
                    size_t l = strlen(g_modal_input);
                    if (l + 1 < sizeof(g_modal_input)) { g_modal_input[l] = (char)ch; g_modal_input[l + 1] = '\0'; }
                }
                render_ui(win); continue;
            }
            if (ch == 0x1B) { running = 0; continue; }
            if (ch == 14) { new_blank_tab(); g_view = VIEW_EDITOR; }
            else if (ch == 19) (void)save_current_tab();
            else if (ch == 26) buf_undo(&g_tabs[g_cur_tab]);
            else if (ch == 6) open_modal(MOD_FIND, "Find Text or Line Number", "");
            else if (ch == 1 && g_view == VIEW_EDITOR) { g_tabs[g_cur_tab].sel_anchor = 0; g_tabs[g_cur_tab].cursor = g_tabs[g_cur_tab].len; }
            else if (ch == 3 && g_view == VIEW_EDITOR) do_copy(0);
            else if (ch == 24 && g_view == VIEW_EDITOR) do_copy(1);
            else if (ch == 22 && g_view == VIEW_EDITOR) do_paste();
            else if (g_view == VIEW_EDITOR) {
                rs_buf_t *b = &g_tabs[g_cur_tab];
                if (ch == 8 || ch == 127) { buf_save_undo(b); buf_backspace(b); }
                else if (ch == '\t') { buf_save_undo(b); buf_delete_sel(b); buf_insert_str(b, "    ", 4); }
                else if (ch == '\r' || ch == '\n') {
                    buf_save_undo(b); buf_delete_sel(b);
                    int ln = 0; buf_cursor_line_col(b, &ln, NULL);
                    int lo = buf_line_offset(b, ln), ind = 0;
                    while (lo + ind < b->len && b->text[lo + ind] == ' ' && ind < 24) ind++;
                    if (b->cursor > 0 && b->text[b->cursor - 1] == '{') ind += 4;
                    char nl[32]; nl[0] = '\n';
                    for (int i = 0; i < ind; i++) nl[1 + i] = ' ';
                    buf_insert_str(b, nl, 1 + ind);
                } else if (ch >= 32 && ch <= 126) {
                    buf_delete_sel(b);
                    char s[2] = { (char)ch, '\0' };
                    buf_insert_str(b, s, 1);
                }
            } else if (g_view == VIEW_HELP) {
                size_t l = strlen(g_help_query);
                if (ch == '\r' || ch == '\n') {
                    int idx = rs_help_find_topic(g_help_query);
                    if (idx >= 0) { g_help_idx = idx; g_help_use_custom = 0; }
                    else { rs_help_search_summary(g_help_query, g_help_custom, sizeof(g_help_custom)); g_help_use_custom = 1; }
                    g_help_scroll = 0;
                } else if ((ch == 8 || ch == 127) && l > 0) g_help_query[l - 1] = '\0';
                else if (ch >= 32 && ch <= 126 && l + 1 < sizeof(g_help_query)) { g_help_query[l] = (char)ch; g_help_query[l + 1] = '\0'; }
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
