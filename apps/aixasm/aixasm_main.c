/* Clean-room AmI x64 Asm 1.0 — 68060 Assembly IDE, Assembler, Linker, Disassembler,
 * Debugger, Profiler, Monitor, Hunk/Hex/ASCII Viewers, ARexx & Google Gemini AI.
 * Window Chrome: 960x640, window-attached menus + 10-tile icon toolbar.
 */
#define _POSIX_C_SOURCE 200809L
#include "aixasm.h"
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

#define AX_W      960
#define AX_H      640
#define TAB_Y     2
#define TAB_H     24
#define SIDE_W    178
#define CON_H     110
#define STAT_H    24

typedef enum ax_tab {
    TAB_EDITOR = 0,
    TAB_DISASM = 1,
    TAB_DEBUG  = 2,
    TAB_PROF   = 3,
    TAB_MON    = 4,
    TAB_HUNK   = 5,
    TAB_HEX    = 6,
    TAB_ASCII  = 7,
    TAB_GEMINI = 8
} ax_tab_t;

static const char *const g_tab_names[9] = {
    "Editor", "Disasm", "Debug", "Profile", "Monitor", "Hunk", "Hex", "ASCII", "Gemini AI"
};

typedef enum ax_modal {
    MOD_NONE = 0,
    MOD_IMPORT_MEM = 1,
    MOD_IMPORT_TASK = 2,
    MOD_GEMINI_CFG = 3
} ax_modal_t;

static uint32_t g_fb[AX_W * AX_H];
static ax_tab_t g_tab = TAB_EDITOR;
static int g_show_side = 1;
static ax_modal_t g_modal = MOD_NONE;

/* Editor state */
static char g_src[32768];
static int  g_src_len = 0;
static int  g_src_pos = 0;
static int  g_src_sel = -1;

static void asm_move_cur(int npos, int shift) {
    if (npos < 0) npos = 0;
    if (npos > g_src_len) npos = g_src_len;
    if (shift) { if (g_src_sel < 0) g_src_sel = g_src_pos; }
    else g_src_sel = -1;
    g_src_pos = npos;
    if (shift && g_src_sel == g_src_pos) g_src_sel = -1;
}

static void asm_del_sel(void) {
    if (g_src_sel < 0 || g_src_sel == g_src_pos) { g_src_sel = -1; return; }
    int s = g_src_sel < g_src_pos ? g_src_sel : g_src_pos;
    int e = g_src_sel < g_src_pos ? g_src_pos : g_src_sel;
    if (e > g_src_len) e = g_src_len;
    memmove(g_src + s, g_src + e, (size_t)(g_src_len - e + 1));
    g_src_len -= (e - s);
    g_src_pos = s;
    g_src_sel = -1;
}

static void asm_line_move(int dir, int shift) {
    int ls = g_src_pos;
    while (ls > 0 && g_src[ls - 1] != '\n') ls--;
    int col = g_src_pos - ls;
    if (dir < 0) {
        if (ls == 0) { asm_move_cur(0, shift); return; }
        int pe = ls - 1, ps = pe;
        while (ps > 0 && g_src[ps - 1] != '\n') ps--;
        int pl = pe - ps;
        asm_move_cur(ps + (col < pl ? col : pl), shift);
    } else {
        int le = g_src_pos;
        while (le < g_src_len && g_src[le] != '\n') le++;
        if (le >= g_src_len) { asm_move_cur(g_src_len, shift); return; }
        int ns = le + 1, ne = ns;
        while (ne < g_src_len && g_src[ne] != '\n') ne++;
        int nl = ne - ns;
        asm_move_cur(ns + (col < nl ? col : nl), shift);
    }
}
static int  g_scroll_line = 0;
static int  g_cursor_line = 0;
static int  g_sel_start = -1;
static int  g_sel_end = -1;
static char g_cur_file[256] = "";
static char g_out_bin[256] = "/tmp/aixasm_out";
static aixasm_mode_t g_mode = AIXASM_MODE_FIXED;

/* Toolchain state */
static aixasm_asm_result_t g_asm;
static aixasm_dbg_t        g_dbg;
static aixasm_mon_ctx_t    g_mon;
static aixasm_hunk_info_t  g_hunk;
static aixasm_gemini_cfg_t g_gem_cfg;

static uint8_t *g_view_buf = NULL;
static size_t   g_view_sz = 0;
static uint32_t g_view_base = 0x00010000U;
static int      g_hex_row = 0;

static char g_console_log[4096] = "AmI x64 Asm 1.0 Ready — MC68060 Assembler/Linker/Debugger/Profiler/Monitor | ARexx: AIXASM\n";
static char g_disasm_text[16384] = "";
static char g_hunk_text[8192] = "";
static char g_hex_text[8192] = "";
static char g_ascii_text[8192] = "";
static char g_prof_text[8192] = "";
static char g_gemini_text[8192] = "Enter a 68060 / AmigaOS question below and click Ask Gemini, Explain Code, or Optimize.\n";
static char g_gemini_query[200] = "68060 pOEP pairing";
static char g_mon_input[160] = "";
static char g_imp_addr_str[32] = "00F80000";
static char g_imp_len_str[16] = "128";
static int  g_cfg_focus = 0;
static char g_status[160] = "Ready | Mode: FIXED | ARexx: AIXASM";

/* Task list cache */
static amiga_task_mem_info_t g_tasks[32];
static int g_task_count = 0;
static int g_task_sel = 0;

/* Async Gemini job */
static int   g_ai_active = 0;
static int   g_ai_fd = -1;
static pid_t g_ai_pid = -1;
static char  g_ai_buf[8192];
static size_t g_ai_len = 0;

/* ==================== Live Memory Callbacks (SYS_AMIGA_LVO op 39) ==================== */
static int live_mem_read(void *ctx, long pid, uint32_t addr, uint8_t *dst, uint32_t len) {
    (void)ctx;
    return amiga_mem_read(pid, addr, dst, len);
}
static int live_mem_write(void *ctx, long pid, uint32_t addr, const uint8_t *src, uint32_t len) {
    (void)ctx;
    return amiga_mem_write(pid, addr, src, len);
}
static int live_list_tasks(void *ctx, char *out_text, size_t cap) {
    (void)ctx;
    amiga_task_mem_info_t list[32];
    int n = amiga_mem_list_tasks(list, 32);
    if (n <= 0) return snprintf(out_text, cap, "No tasks returned.\n");
    size_t p = 0;
    p += (size_t)snprintf(out_text + p, cap - p, "PID   Name                Code      Size     PC        SP\n");
    for (int i = 0; i < n && p + 72 < cap; i++) {
        p += (size_t)snprintf(out_text + p, cap - p, "%-5u %-18s  $%08X $%06X  $%08X $%08X\n",
                              list[i].pid, list[i].name, list[i].code_start, list[i].code_size,
                              list[i].pc, list[i].sp);
    }
    return n;
}

/* ==================== 2D Drawing Helpers ==================== */
static uint32_t ax_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static void ax_rect(int x, int y, int w, int h, uint32_t col) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > AX_W) w = AX_W - x;
    if (y + h > AX_H) h = AX_H - y;
    for (int yy = 0; yy < h; yy++) {
        uint32_t *row = g_fb + (y + yy) * AX_W + x;
        for (int xx = 0; xx < w; xx++) row[xx] = col;
    }
}
static void ax_box(int x, int y, int w, int h, uint32_t col) {
    ax_rect(x, y, w, 1, col); ax_rect(x, y + h - 1, w, 1, col);
    ax_rect(x, y, 1, h, col); ax_rect(x + w - 1, y, 1, h, col);
}
static void ax_ch(int x, int y, unsigned char c, uint32_t col) {
    if (c < 32 || c > 126) return;
    const uint8_t *g = g_bp_ascii_8x16[c - 32];
    for (int r = 0; r < 16; r++) {
        int py = y + r; if (py < 0 || py >= AX_H) continue;
        uint8_t bits = g[r];
        for (int b = 0; b < 8; b++) {
            if (bits & (0x80U >> b)) {
                int px = x + b; if (px >= 0 && px < AX_W) g_fb[py * AX_W + px] = col;
            }
        }
    }
}
static void ax_str(int x, int y, const char *s, uint32_t col, int maxc) {
    int n = 0;
    if (!s) return;
    while (*s && (maxc < 0 || n < maxc)) { ax_ch(x, y, (unsigned char)*s++, col); x += 8; n++; }
}
static void ax_btn(int x, int y, int w, int h, const char *lbl, uint32_t bg) {
    ax_rect(x, y, w, h, bg);
    ax_box(x, y, w, h, 0xFF6B85B5U);
    int tx = x + (w - (int)strlen(lbl) * 8) / 2;
    if (tx < x + 4) tx = x + 4;
    ax_str(tx, y + (h - 16) / 2, lbl, 0xFFFFFFFFU, (w - 6) / 8);
}
static void ax_draw_text_block(int x, int y, int w, int h, const char *text, uint32_t col, int skip_lines) {
    if (!text) return;
    int maxc = (w - 8) / 8;
    int maxr = (h - 4) / 16;
    const char *p = text;
    int ln = 0, row = 0;
    while (*p && row < maxr) {
        const char *eol = strchr(p, '\n');
        int len = eol ? (int)(eol - p) : (int)strlen(p);
        if (ln >= skip_lines) {
            int draw = len < maxc ? len : maxc;
            for (int i = 0; i < draw; i++) ax_ch(x + 4 + i * 8, y + row * 16, (unsigned char)p[i], col);
            row++;
        }
        ln++;
        if (!eol) break;
        p = eol + 1;
    }
}

/* ==================== Core Actions ==================== */
static void load_default_sample(void) {
    const char *smp =
        "; AmI x64 Asm 1.0 - MC68060 Assembly IDE (AmI x64 v0.7)\n"
        "        INCLUDE \"exec/exec_lib.i\"\n"
        "        INCLUDE \"dos/dos_lib.i\"\n"
        "        INCLUDE \"hardware/mc68060.i\"\n"
        "\n"
        "        SECTION demo,CODE\n"
        "\n"
        "start:\n"
        "        movea.l 4.w,a6                  ; ExecBase\n"
        "        lea     dos_name(pc),a1\n"
        "        moveq   #0,d0\n"
        "        jsr     _LVOOpenLibrary(a6)\n"
        "        tst.l   d0\n"
        "        beq.s   .exit\n"
        "        movea.l d0,a6\n"
        "        lea     hello_msg(pc),a0\n"
        "        move.l  a0,d1\n"
        "        jsr     _LVOPutStr(a6)\n"
        "        movea.l a6,a1\n"
        "        movea.l 4.w,a6\n"
        "        jsr     _LVOCloseLibrary(a6)\n"
        ".exit:\n"
        "        bsr.w   calc_demo\n"
        "        moveq   #0,d0\n"
        "        rts\n"
        "\n"
        "        PROC    calc_demo,d1\n"
        "        moveq   #9,d0\n"
        "        muls.l  d0,d0                   ; 81\n"
        "        fmove.l #144,fp0\n"
        "        fsqrt.x fp0,fp1                 ; 12.0\n"
        "        fmove.l fp1,d1\n"
        "        add.l   d1,d0                   ; 93\n"
        "        ENDP\n"
        "\n"
        "dos_name:  dc.b \"dos.library\",0\n"
        "hello_msg: dc.b \"Hello from AmI x64 Asm 1.0 MC68060!\",10,0\n"
        "        even\n"
        "        END\n";
    strncpy(g_src, smp, sizeof(g_src) - 1);
    g_src_len = (int)strlen(g_src);
    g_scroll_line = 0; g_cursor_line = 0;
}

static void refresh_binary_views(void) {
    if (!g_view_buf || g_view_sz == 0) {
        strcpy(g_disasm_text, "(No binary loaded — Assemble or Import from Memory/Task)");
        strcpy(g_hunk_text, "(No Hunk binary loaded)");
        strcpy(g_hex_text, "(Empty buffer)");
        strcpy(g_ascii_text, "(Empty buffer)");
        return;
    }
    if (aixasm_parse_hunk(g_view_buf, g_view_sz, &g_hunk) == 0) {
        aixasm_format_hunk_report(&g_hunk, g_hunk_text, sizeof(g_hunk_text));
        if (g_hunk.hunk_count > 0 && g_hunk.hunks[0].data_off < g_view_sz) {
            uint32_t doff = g_hunk.hunks[0].data_off;
            uint32_t dsz = g_hunk.hunks[0].data_size;
            if (doff + dsz > g_view_sz) dsz = (uint32_t)(g_view_sz - doff);
            aixasm_disasm_block(g_view_buf + doff, dsz, g_view_base, 80,
                                aixasm_dbg_sym_lookup, &g_dbg, g_disasm_text, sizeof(g_disasm_text));
        }
    } else {
        strcpy(g_hunk_text, "Raw binary / live memory block (not an Amiga Hunk header).\n");
        aixasm_disasm_block(g_view_buf, g_view_sz, g_view_base, 80,
                            aixasm_dbg_sym_lookup, &g_dbg, g_disasm_text, sizeof(g_disasm_text));
    }
    aixasm_format_hex_view(g_view_buf, g_view_sz, g_view_base, g_hex_row, 26, g_hex_text, sizeof(g_hex_text));
    aixasm_format_ascii_strings(g_view_buf, g_view_sz, g_view_base, 4, g_ascii_text, sizeof(g_ascii_text));
}

static void set_view_buffer(const uint8_t *data, size_t sz, uint32_t base_addr) {
    free(g_view_buf);
    g_view_buf = (uint8_t *)malloc(sz ? sz : 1);
    if (g_view_buf && data && sz) memcpy(g_view_buf, data, sz);
    g_view_sz = g_view_buf ? sz : 0;
    g_view_base = base_addr;
    g_hex_row = 0;
    refresh_binary_views();
}

static int do_assemble(int as_obj) {
    aixasm_asm_opts_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.mode = g_mode;
    opts.emit_obj = as_obj;
    opts.emit_syms = 1;
    char dir[256] = "";
    const char *sl = strrchr(g_cur_file, '/');
    if (sl) { size_t l = (size_t)(sl - g_cur_file); if (l > 255) l = 255; memcpy(dir, g_cur_file, l); dir[l] = 0; opts.base_dir = dir; }

    aixasm_result_free(&g_asm);
    int rc = aixasm_assemble(g_src, &opts, &g_asm);
    strncpy(g_console_log, g_asm.log, sizeof(g_console_log) - 1);
    if (rc == 0 && g_asm.out_buf && g_asm.out_size > 0) {
        char outp[280];
        snprintf(outp, sizeof(outp), "%s%s", g_out_bin, as_obj ? ".o" : "");
        (void)aixasm_write_file(outp, g_asm.out_buf, g_asm.out_size);
        set_view_buffer(g_asm.out_buf, g_asm.out_size, AIXASM_DBG_LOAD_BASE);
        if (!as_obj) {
            if (g_mode == AIXASM_MODE_RAW) aixasm_dbg_load_raw(&g_dbg, g_asm.out_buf, g_asm.out_size, AIXASM_DBG_LOAD_BASE);
            else (void)aixasm_dbg_load_hunk(&g_dbg, g_asm.out_buf, g_asm.out_size, NULL, 0);
            aixasm_dbg_import_syms(&g_dbg, &g_asm);
        }
        snprintf(g_status, sizeof(g_status), "ASM OK -> %.96s (%lu B, %d reloc)",
                 outp, (unsigned long)g_asm.out_size, g_asm.reloc_count);
    } else {
        snprintf(g_status, sizeof(g_status), "ASM FAILED (%d error(s), line %d)",
                 g_asm.error_count, g_asm.first_err_line);
    }
    return rc;
}

static void do_run_native(void) {
    if (access(g_out_bin, F_OK) != 0) {
        if (do_assemble(0) != 0) return;
    }
    chmod(g_out_bin, 0755);
    pid_t pid = fork();
    if (pid == 0) { execl(g_out_bin, g_out_bin, (char *)NULL); _exit(127); }
    snprintf(g_status, sizeof(g_status), "Launched %.110s (PID %d)", g_out_bin, (int)pid);
}

static int do_import_mem(long pid, uint32_t addr, uint32_t len, int to_editor) {
    if (len == 0 || len > 16384) len = 128;
    uint8_t *tmp = (uint8_t *)malloc(len);
    if (!tmp) return -1;
    int got = amiga_mem_read(pid, addr, tmp, len);
    if (got <= 0) {
        free(tmp);
        snprintf(g_status, sizeof(g_status), "Memory read failed at $%08X (pid=%ld)", addr, pid);
        return -1;
    }
    set_view_buffer(tmp, (size_t)got, addr);
    aixasm_dbg_load_raw(&g_dbg, tmp, (size_t)got, 0x00010000U);
    if (to_editor) {
        aixasm_disasm_to_source(tmp, (size_t)got, addr, 64, g_src, sizeof(g_src));
        g_src_len = (int)strlen(g_src);
        g_scroll_line = 0;
        g_tab = TAB_EDITOR;
    } else {
        g_tab = TAB_DISASM;
    }
    free(tmp);
    snprintf(g_status, sizeof(g_status), "Imported %d B from %s $%08X", got,
             pid > 0 ? "task" : "system mem", addr);
    return got;
}

static void refresh_prof_text(void) {
    aixasm_dbg_prof_report(&g_dbg, g_prof_text, sizeof(g_prof_text), 22);
}

static void start_gemini_async(aixasm_ai_mode_t mode) {
    if (g_ai_active) return;
    int pf[2];
    if (pipe(pf) != 0) return;
    const char *code = (mode == AIXASM_AI_QUERY) ? "" : g_src;
    pid_t pid = fork();
    if (pid == 0) {
        close(pf[0]);
        aixasm_gemini_resp_t *resp = (aixasm_gemini_resp_t *)calloc(1, sizeof(*resp));
        if (resp) {
            aixasm_gemini_query(&g_gem_cfg, mode, g_gemini_query, code, resp);
            (void)write(pf[1], resp->text, strlen(resp->text));
            free(resp);
        }
        close(pf[1]);
        _exit(0);
    }
    close(pf[1]);
    fcntl(pf[0], F_SETFL, fcntl(pf[0], F_GETFL, 0) | O_NONBLOCK);
    g_ai_fd = pf[0]; g_ai_pid = pid; g_ai_active = 1; g_ai_len = 0; g_ai_buf[0] = 0;
    strcpy(g_gemini_text, "Querying Google Gemini AI (async)...\n");
    strcpy(g_status, "Gemini AI request in flight...");
}

static int poll_gemini_async(void) {
    if (!g_ai_active || g_ai_fd < 0) return 0;
    int chg = 0;
    for (;;) {
        char tmp[512];
        ssize_t n = read(g_ai_fd, tmp, sizeof(tmp));
        if (n > 0) {
            size_t cp = (size_t)n;
            if (g_ai_len + cp + 1 >= sizeof(g_ai_buf)) cp = sizeof(g_ai_buf) - g_ai_len - 1;
            if (cp > 0) { memcpy(g_ai_buf + g_ai_len, tmp, cp); g_ai_len += cp; g_ai_buf[g_ai_len] = 0; }
            chg = 1;
        } else if (n == 0) {
            close(g_ai_fd); g_ai_fd = -1;
            if (g_ai_pid > 0) { waitpid(g_ai_pid, NULL, WNOHANG); g_ai_pid = -1; }
            g_ai_active = 0;
            strncpy(g_gemini_text, g_ai_buf[0] ? g_ai_buf : "(Empty response)", sizeof(g_gemini_text) - 1);
            strcpy(g_status, "Gemini AI search complete.");
            return 1;
        } else {
            break;
        }
    }
    return chg;
}

static void get_line_slice(int idx, const char **out_p, int *out_len) {
    const char *p = g_src;
    int cur = 0;
    while (*p && cur < idx) { if (*p == '\n') cur++; p++; }
    if (cur < idx) { *out_p = ""; *out_len = 0; return; }
    const char *e = strchr(p, '\n');
    *out_p = p;
    *out_len = e ? (int)(e - p) : (int)strlen(p);
}

/* ==================== Renderer ==================== */
static void render_ui(int win) {
    ax_rect(0, 0, AX_W, AX_H, 0xFF141923U);

    /* Top workspace tab bar */
    ax_rect(0, 0, AX_W, TAB_H + 4, 0xFF1E2636U);
    int tx = 6;
    for (int i = 0; i < 9; i++) {
        int tw = (int)strlen(g_tab_names[i]) * 8 + 18;
        uint32_t bg = (i == (int)g_tab) ? 0xFF2D4C82U : 0xFF253045U;
        ax_rect(tx, TAB_Y, tw, TAB_H, bg);
        ax_box(tx, TAB_Y, tw, TAB_H, (i == (int)g_tab) ? 0xFF7FC8FFU : 0xFF3E4E6BU);
        ax_str(tx + 9, TAB_Y + 4, g_tab_names[i], (i == (int)g_tab) ? 0xFFFFFFFFU : 0xFFC0CBE0U, -1);
        tx += tw + 4;
    }
    ax_str(AX_W - 118, 6, g_mode == AIXASM_MODE_PIC ? "[PIC/REL]" : "[FIXED]  ", 0xFFFFCB6BU, 12);

    int main_y = TAB_H + 6;
    int main_h = AX_H - main_y - CON_H - STAT_H;
    int sx = g_show_side ? SIDE_W : 0;

    /* Left Sidebar: Symbols / PROCs / Breakpoints / Tasks */
    if (g_show_side) {
        ax_rect(0, main_y, SIDE_W - 2, main_h, 0xFF19202EU);
        ax_rect(SIDE_W - 2, main_y, 2, main_h, 0xFF32405AU);
        if (g_tab == TAB_MON || g_tab == TAB_HEX || g_tab == TAB_DISASM) {
            ax_str(8, main_y + 4, "Tasks / Regions", 0xFF7FC8FFU, 20);
            int y = main_y + 24;
            for (int i = 0; i < g_task_count && y + 16 < main_y + main_h; i++) {
                char row[24];
                snprintf(row, sizeof(row), "%u:%s", g_tasks[i].pid, g_tasks[i].name);
                ax_str(8, y, row, 0xFFD0DCF0U, 20);
                y += 17;
            }
            if (g_task_count == 0) ax_str(8, y, "(Click ImpMem/TS)", 0xFF7A88A0U, 20);
        } else {
            ax_str(8, main_y + 4, "Symbols / BPs", 0xFF7FC8FFU, 20);
            int y = main_y + 24;
            for (int i = 0; i < g_asm.sym_count && y + 16 < main_y + main_h - 80; i++) {
                if (g_asm.syms[i].is_local) continue;
                char row[24];
                snprintf(row, sizeof(row), "%c%s", g_asm.syms[i].is_proc ? '*' : ' ', g_asm.syms[i].name);
                ax_str(6, y, row, g_asm.syms[i].is_proc ? 0xFF8BE98CU : 0xFFC0CBE0U, 20);
                y += 17;
            }
            if (g_dbg.bp_count > 0) {
                ax_str(8, main_y + main_h - 76, "Breakpoints:", 0xFFFF6B6BU, 16);
                for (int b = 0; b < g_dbg.bp_count && b < 3; b++) {
                    char bp[24]; snprintf(bp, sizeof(bp), "$%08X", g_dbg.bps[b].addr);
                    ax_str(8, main_y + main_h - 58 + b * 17, bp, 0xFFFFCB6BU, 18);
                }
            }
        }
    }

    int mx = sx + 4, mw = AX_W - mx - 4;
    if (g_tab == TAB_EDITOR) {
        int rows = (main_h - 4) / 16;
        for (int r = 0; r < rows; r++) {
            int ln = g_scroll_line + r;
            int ry = main_y + 2 + r * 16;
            const char *lp = ""; int ll = 0;
            get_line_slice(ln, &lp, &ll);
            if (ln + 1 == g_asm.first_err_line && g_asm.error_count > 0) ax_rect(mx, ry, mw, 16, 0xFF4A1F24U);
            else if (ln == g_cursor_line) ax_rect(mx, ry, mw, 16, 0xFF202A3CU);
            else if (g_sel_start >= 0 && ln >= g_sel_start && ln <= g_sel_end) ax_rect(mx, ry, mw, 16, 0xFF243B5AU);
            char num[16]; snprintf(num, sizeof(num), "%3d", ln + 1);
            ax_str(mx + 2, ry, num, 0xFF60708CU, 4);
            int loff = (int)(lp - g_src);
            int sel0 = -1, sel1 = -1;
            if (g_src_sel >= 0 && g_src_sel != g_src_pos) {
                sel0 = g_src_sel < g_src_pos ? g_src_sel : g_src_pos;
                sel1 = g_src_sel < g_src_pos ? g_src_pos : g_src_sel;
            }
            if (ll > 0) {
                uint8_t cls[256];
                int dl = ll < 255 ? ll : 255;
                aixasm_highlight_line(lp, dl, cls);
                int maxc = (mw - 42) / 8;
                if (dl > maxc) dl = maxc;
                for (int ci = 0; ci < dl; ci++) {
                    int is_sel = (sel0 >= 0 && loff + ci >= sel0 && loff + ci < sel1);
                    if (is_sel) ax_rect(mx + 38 + ci * 8, ry, 8, 16, 0xFF2B60A8U);
                    ax_ch(mx + 38 + ci * 8, ry, (unsigned char)lp[ci], is_sel ? 0xFFFFFFFFU : aixasm_tok_color(cls[ci]));
                }
            }
            if (g_src_pos >= loff && g_src_pos <= loff + ll) {
                int cx = mx + 38 + (g_src_pos - loff) * 8;
                if (cx < mx + mw - 2) ax_rect(cx, ry, 2, 16, 0xFF7FC8FFU);
            }
        }
    } else if (g_tab == TAB_DISASM) {
        ax_btn(mx, main_y + 4, 152, 24, "Copy to Editor", 0xFF2D4C82U);
        ax_btn(mx + 160, main_y + 4, 152, 24, "Import Memory...", 0xFF334B6BU);
        ax_btn(mx + 320, main_y + 4, 144, 24, "Import Task...", 0xFF334B6BU);
        ax_draw_text_block(mx, main_y + 34, mw, main_h - 36, g_disasm_text, 0xFFE0E8F5U, 0);
    } else if (g_tab == TAB_DEBUG) {
        char regs[512];
        aixasm_dbg_format_regs(&g_dbg, regs, sizeof(regs));
        ax_rect(mx, main_y + 2, mw, 92, 0xFF1A2438U);
        ax_box(mx, main_y + 2, mw, 92, 0xFF3D5278U);
        ax_draw_text_block(mx + 4, main_y + 6, mw - 8, 84, regs, 0xFFFFCB6BU, 0);
        ax_btn(mx, main_y + 98, 92, 24, "Step F7", 0xFF2D4C82U);
        ax_btn(mx + 98, main_y + 98, 92, 24, "Over F8", 0xFF2D4C82U);
        ax_btn(mx + 196, main_y + 98, 92, 24, "Run F9", 0xFF266B43U);
        ax_btn(mx + 294, main_y + 98, 84, 24, "Reset", 0xFF6B3A2DU);
        ax_str(mx + 390, main_y + 102, g_dbg.stop_reason, 0xFF8BE98CU, 42);
        char dis[2048] = "";
        if (g_dbg.loaded && g_dbg.cpu.pc + 2 <= g_dbg.ram_size) {
            aixasm_disasm_block(g_dbg.ram + g_dbg.cpu.pc, g_dbg.ram_size - g_dbg.cpu.pc,
                                g_dbg.cpu.pc, 12, aixasm_dbg_sym_lookup, &g_dbg, dis, sizeof(dis));
        }
        ax_draw_text_block(mx, main_y + 128, mw, 210, dis, 0xFFE0E8F5U, 0);
        ax_rect(mx, main_y + 344, mw, main_h - 348, 0xFF10151FU);
        ax_box(mx, main_y + 344, mw, main_h - 348, 0xFF32405AU);
        ax_str(mx + 6, main_y + 346, "Debug Console (_LVOPutStr / _LVOWrite):", 0xFF7FC8FFU, 48);
        ax_draw_text_block(mx + 4, main_y + 366, mw - 8, main_h - 372, g_dbg.console_buf, 0xFFC3E88DU, 0);
    } else if (g_tab == TAB_PROF) {
        ax_btn(mx, main_y + 4, 150, 24, "Run & Profile", 0xFF266B43U);
        ax_btn(mx + 158, main_y + 4, 130, 24, "Reset Stats", 0xFF4A3830U);
        refresh_prof_text();
        ax_draw_text_block(mx, main_y + 34, mw, main_h - 38, g_prof_text, 0xFFE0E8F5U, 0);
        /* Mini hotspot bar graph for top 5 entries */
        int bx = mx + mw - 180, by = main_y + 98;
        uint64_t maxc = g_dbg.prof_cycles ? g_dbg.prof_cycles : 1ULL;
        for (int i = 0; i < g_dbg.prof_count && i < 6; i++) {
            int bw = (int)((g_dbg.prof[i].cycles * 160ULL) / maxc);
            if (bw < 2) bw = 2;
            ax_rect(bx, by + i * 16, bw, 10, 0xFF4EA8DEU);
        }
    } else if (g_tab == TAB_MON) {
        ax_draw_text_block(mx, main_y + 2, mw, main_h - 36, g_mon.out_buf, 0xFFC3E88DU, 0);
        ax_rect(mx, main_y + main_h - 30, mw, 26, 0xFF0E131CU);
        ax_box(mx, main_y + main_h - 30, mw, 26, 0xFF5678A8U);
        ax_str(mx + 6, main_y + main_h - 25, "MON>", 0xFFFFCB6BU, 5);
        ax_str(mx + 44, main_y + main_h - 25, g_mon_input, 0xFFFFFFFFU, (mw - 54) / 8);
    } else if (g_tab == TAB_HUNK) {
        ax_btn(mx, main_y + 4, 140, 24, "Disasm Hunk", 0xFF2D4C82U);
        ax_btn(mx + 148, main_y + 4, 120, 24, "Hex View", 0xFF334B6BU);
        ax_draw_text_block(mx, main_y + 34, mw, main_h - 38, g_hunk_text, 0xFFE0E8F5U, 0);
    } else if (g_tab == TAB_HEX) {
        ax_btn(mx, main_y + 4, 96, 24, "Prev", 0xFF334B6BU);
        ax_btn(mx + 102, main_y + 4, 96, 24, "Next", 0xFF334B6BU);
        ax_btn(mx + 204, main_y + 4, 144, 24, "Load Memory...", 0xFF2D4C82U);
        ax_draw_text_block(mx, main_y + 34, mw, main_h - 38, g_hex_text, 0xFFE0E8F5U, 0);
    } else if (g_tab == TAB_ASCII) {
        ax_str(mx + 4, main_y + 6, "Printable ASCII Strings (offset : text):", 0xFF7FC8FFU, 50);
        ax_draw_text_block(mx, main_y + 28, mw, main_h - 32, g_ascii_text, 0xFFC3E88DU, 0);
    } else if (g_tab == TAB_GEMINI) {
        ax_rect(mx, main_y + 4, mw, 26, 0xFF0E131CU);
        ax_box(mx, main_y + 4, mw, 26, 0xFF5678A8U);
        ax_str(mx + 6, main_y + 9, g_gemini_query, 0xFFFFFFFFU, (mw - 12) / 8);
        ax_btn(mx, main_y + 36, 124, 24, "Ask Gemini", 0xFF2D4C82U);
        ax_btn(mx + 130, main_y + 36, 132, 24, "Explain Code", 0xFF266B43U);
        ax_btn(mx + 268, main_y + 36, 136, 24, "68060 Optim", 0xFF6B4B8EU);
        ax_btn(mx + 410, main_y + 36, 120, 24, "AI Settings", 0xFF334B6BU);
        ax_draw_text_block(mx, main_y + 68, mw, main_h - 72, g_gemini_text, 0xFFE0E8F5U, 0);
    }

    /* Bottom console log */
    int cy = AX_H - CON_H - STAT_H;
    ax_rect(0, cy, AX_W, CON_H, 0xFF111620U);
    ax_rect(0, cy, AX_W, 2, 0xFF3A4D70U);
    ax_str(8, cy + 4, "Build / Link / ARexx Output:", 0xFF7FC8FFU, 40);
    ax_draw_text_block(4, cy + 22, AX_W - 8, CON_H - 24, g_console_log, 0xFFD8E2F0U, 0);

    /* Status bar */
    ax_rect(0, AX_H - STAT_H, AX_W, STAT_H, 0xFF1E2636U);
    ax_str(8, AX_H - STAT_H + 4, g_status, 0xFFFFCB6BU, 115);

    /* Modal popups */
    if (g_modal == MOD_IMPORT_MEM) {
        int px = 260, py = 190, pw = 440, ph = 180;
        ax_rect(px, py, pw, ph, 0xFF1E283BU); ax_box(px, py, pw, ph, 0xFF7FC8FFU);
        ax_str(px + 14, py + 12, "Import from Live Memory Address", 0xFFFFFFFFU, 40);
        ax_str(px + 14, py + 48, "Address ($hex):", 0xFFC0CBE0U, 16);
        ax_rect(px + 150, py + 44, 180, 24, 0xFF0E131CU); ax_box(px + 150, py + 44, 180, 24, 0xFF5678A8U);
        ax_str(px + 156, py + 48, g_imp_addr_str, 0xFFFFFFFFU, 20);
        ax_str(px + 14, py + 84, "Length (bytes):", 0xFFC0CBE0U, 16);
        ax_rect(px + 150, py + 80, 120, 24, 0xFF0E131CU); ax_box(px + 150, py + 80, 120, 24, 0xFF5678A8U);
        ax_str(px + 156, py + 84, g_imp_len_str, 0xFFFFFFFFU, 12);
        ax_btn(px + 20, py + 132, 136, 28, "Disasm->Editor", 0xFF266B43U);
        ax_btn(px + 166, py + 132, 124, 28, "View Disasm", 0xFF2D4C82U);
        ax_btn(px + 300, py + 132, 110, 28, "Cancel", 0xFF6B3A2DU);
    } else if (g_modal == MOD_IMPORT_TASK) {
        int px = 190, py = 130, pw = 580, ph = 320;
        ax_rect(px, py, pw, ph, 0xFF1E283BU); ax_box(px, py, pw, ph, 0xFF7FC8FFU);
        ax_str(px + 14, py + 10, "Import from Running Task / System Region", 0xFFFFFFFFU, 46);
        for (int i = 0; i < g_task_count && i < 12; i++) {
            int ry = py + 36 + i * 19;
            if (i == g_task_sel) ax_rect(px + 12, ry, pw - 24, 18, 0xFF2D4C82U);
            char row[72];
            snprintf(row, sizeof(row), "%-4u %-18s code=$%08X (%uK) PC=$%08X",
                     g_tasks[i].pid, g_tasks[i].name, g_tasks[i].code_start,
                     g_tasks[i].code_size >> 10, g_tasks[i].pc);
            ax_str(px + 16, ry + 1, row, 0xFFE0E8F5U, 68);
        }
        ax_btn(px + 20, py + ph - 40, 150, 28, "Import Selected", 0xFF266B43U);
        ax_btn(px + pw - 120, py + ph - 40, 100, 28, "Cancel", 0xFF6B3A2DU);
    } else if (g_modal == MOD_GEMINI_CFG) {
        int px = 190, py = 175, pw = 580, ph = 200;
        ax_rect(px, py, pw, ph, 0xFF1E283BU); ax_box(px, py, pw, ph, 0xFF7FC8FFU);
        ax_str(px + 14, py + 12, "Google Gemini AI Settings (env: GEMINI_API_KEY)", 0xFFFFFFFFU, 54);
        ax_str(px + 14, py + 52, "API Key:", 0xFFC0CBE0U, 10);
        ax_rect(px + 100, py + 48, 456, 24, 0xFF0E131CU); ax_box(px + 100, py + 48, 456, 24, g_cfg_focus == 0 ? 0xFF7FC8FFU : 0xFF5678A8U);
        ax_str(px + 106, py + 52, g_gem_cfg.api_key[0] ? "(key configured)" : "", 0xFF8BE98CU, 48);
        ax_str(px + 14, py + 92, "Model:", 0xFFC0CBE0U, 10);
        ax_rect(px + 100, py + 88, 300, 24, 0xFF0E131CU); ax_box(px + 100, py + 88, 300, 24, g_cfg_focus == 1 ? 0xFF7FC8FFU : 0xFF5678A8U);
        ax_str(px + 106, py + 92, g_gem_cfg.model, 0xFFFFFFFFU, 36);
        ax_btn(px + 20, py + 148, 120, 28, "Save Cfg", 0xFF266B43U);
        ax_btn(px + 150, py + 148, 120, 28, "Close", 0xFF6B3A2DU);
    }

    amiga_wb_win_blit(win, g_fb, AX_W, AX_H);
}

/* ==================== ARexx Command Dispatcher ==================== */
static void copy_first_line(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (!src) return;
    while (*src == '\r' || *src == '\n' || *src == ' ' || *src == '\t') src++;
    size_t i = 0;
    while (src[i] && src[i] != '\r' && src[i] != '\n' && i + 1U < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int handle_rexx_cmd(const char *rx_cmd, char *rep, size_t rep_sz, int *quit_flag, int sync_ai) {
    if (!rx_cmd || !rep || rep_sz == 0) return 10;
    snprintf(rep, rep_sz, "OK");
    int rc = 0;
    if (quit_flag) *quit_flag = 0;
    if (strcasecmp(rx_cmd, "STATUS") == 0) {
        snprintf(rep, rep_sz, "%s", g_status);
    } else if (strcasecmp(rx_cmd, "ASSEMBLE") == 0) {
        rc = do_assemble(0) ? 10 : 0;
        snprintf(rep, rep_sz, "%s", g_status);
    } else if (strcasecmp(rx_cmd, "RUN") == 0) {
        do_run_native();
        snprintf(rep, rep_sz, "%s", g_status);
    } else if (strcasecmp(rx_cmd, "STEP") == 0) {
        (void)aixasm_dbg_step_into(&g_dbg);
        snprintf(rep, rep_sz, "%s", g_dbg.stop_reason);
    } else if (strcasecmp(rx_cmd, "CONT") == 0) {
        (void)aixasm_dbg_continue(&g_dbg, 50000U);
        snprintf(rep, rep_sz, "%s", g_dbg.stop_reason);
    } else if (strcasecmp(rx_cmd, "REGS") == 0) {
        snprintf(rep, rep_sz, "PC=%08X D0=%08X A6=%08X SR=%04X",
                 g_dbg.cpu.pc, g_dbg.cpu.d[0], g_dbg.cpu.a[6], g_dbg.cpu.sr);
    } else if (strcasecmp(rx_cmd, "PROFILE") == 0) {
        if (!g_dbg.loaded) (void)do_assemble(0);
        (void)aixasm_dbg_continue(&g_dbg, 50000U);
        refresh_prof_text();
        g_tab = TAB_PROF;
        snprintf(rep, rep_sz, "INSNS=%lu CYC=%lu",
                 (unsigned long)g_dbg.prof_insns, (unsigned long)g_dbg.prof_cycles);
    } else if (strcasecmp(rx_cmd, "NEW") == 0) {
        load_default_sample();
    } else if (strncasecmp(rx_cmd, "OPEN ", 5) == 0) {
        size_t sz = 0; uint8_t *b = aixasm_read_file(rx_cmd + 5, &sz);
        if (b && sz < sizeof(g_src) - 1) {
            memcpy(g_src, b, sz); g_src[sz] = 0; g_src_len = (int)sz;
            strncpy(g_cur_file, rx_cmd + 5, 255); g_cur_file[255] = 0;
            free(b);
        } else {
            if (b) free(b);
            rc = 10; snprintf(rep, rep_sz, "ERR OPEN");
        }
    } else if (strcasecmp(rx_cmd, "SAVE") == 0) {
        const char *dst = g_cur_file[0] ? g_cur_file : "/tmp/aixasm_src.asm";
        rc = (aixasm_write_file(dst, g_src, (size_t)g_src_len) == 0) ? 0 : 10;
        snprintf(rep, rep_sz, "%s %.180s", rc == 0 ? "SAVED" : "ERR", dst);
    } else if (strncasecmp(rx_cmd, "SETTEXT ", 8) == 0) {
        strncpy(g_src, rx_cmd + 8, sizeof(g_src) - 1);
        g_src[sizeof(g_src) - 1] = 0;
        g_src_len = (int)strlen(g_src);
    } else if (strcasecmp(rx_cmd, "GETTEXT") == 0) {
        size_t n = rep_sz - 1U;
        strncpy(rep, g_src, n);
        rep[n] = '\0';
    } else if (strncasecmp(rx_cmd, "LINK ", 5) == 0) {
        char outp[128] = "", o1[128] = "", o2[128] = "";
        int np = sscanf(rx_cmd + 5, "%127s %127s %127s", outp, o1, o2);
        const char *objs[2] = { o1, o2 };
        if (np >= 2) {
            rc = (aixasm_link_objects(objs, np - 1, outp, g_console_log, sizeof(g_console_log)) == 0) ? 0 : 10;
            size_t n = rep_sz - 1U;
            strncpy(rep, g_console_log, n);
            rep[n] = '\0';
        } else {
            rc = 10; snprintf(rep, rep_sz, "ERR");
        }
    } else if (strncasecmp(rx_cmd, "MODE ", 5) == 0) {
        g_mode = (strcasecmp(rx_cmd + 5, "PIC") == 0) ? AIXASM_MODE_PIC : AIXASM_MODE_FIXED;
    } else if (strncasecmp(rx_cmd, "IMPORTMEM ", 10) == 0) {
        unsigned long a = 0, l = 128;
        sscanf(rx_cmd + 10, "%lx %lu", &a, &l);
        (void)do_import_mem(0, (uint32_t)a, (uint32_t)l, 1);
        snprintf(rep, rep_sz, "%s", g_status);
    } else if (strcasecmp(rx_cmd, "IMPORTTASK") == 0) {
        g_task_count = amiga_mem_list_tasks(g_tasks, 32);
        snprintf(rep, rep_sz, "TASKS=%d", g_task_count);
    } else if (strncasecmp(rx_cmd, "MON ", 4) == 0) {
        aixasm_mon_exec(&g_mon, rx_cmd + 4, rep, rep_sz);
        g_tab = TAB_MON;
    } else if (strncasecmp(rx_cmd, "BREAKSET ", 9) == 0) {
        aixasm_dbg_bp_add(&g_dbg, (uint32_t)strtoul(rx_cmd + 9, NULL, 16), 0);
    } else if (strcasecmp(rx_cmd, "BREAKCLR") == 0) {
        aixasm_dbg_bp_clear(&g_dbg);
    } else if (strcasecmp(rx_cmd, "HUNKVIEW") == 0) {
        g_tab = TAB_HUNK;
    } else if (strcasecmp(rx_cmd, "HEXVIEW") == 0) {
        g_tab = TAB_HEX;
    } else if (strcasecmp(rx_cmd, "ASCIIVIEW") == 0) {
        g_tab = TAB_ASCII;
    } else if (strcasecmp(rx_cmd, "DISASM") == 0) {
        g_tab = TAB_DISASM;
    } else if (strncasecmp(rx_cmd, "AISEARCH ", 9) == 0) {
        strncpy(g_gemini_query, rx_cmd + 9, sizeof(g_gemini_query) - 1);
        g_gemini_query[sizeof(g_gemini_query) - 1] = 0;
        if (sync_ai) {
            aixasm_gemini_resp_t *resp = (aixasm_gemini_resp_t *)calloc(1, sizeof(*resp));
            if (resp) {
                (void)aixasm_gemini_query(&g_gem_cfg, AIXASM_AI_QUERY, g_gemini_query, "", resp);
                strncpy(g_gemini_text, resp->text, sizeof(g_gemini_text) - 1);
                g_gemini_text[sizeof(g_gemini_text) - 1] = 0;
                copy_first_line(resp->text, rep, rep_sz);
                free(resp);
            } else {
                rc = 10; snprintf(rep, rep_sz, "ERR OOM");
            }
        } else {
            aixasm_local_ref_search(AIXASM_AI_QUERY, g_gemini_query, g_src, g_gemini_text, sizeof(g_gemini_text));
            copy_first_line(g_gemini_text, rep, rep_sz);
        }
        g_tab = TAB_GEMINI;
    } else if (strcasecmp(rx_cmd, "AIEXPLAIN") == 0) {
        if (sync_ai) {
            aixasm_gemini_resp_t *resp = (aixasm_gemini_resp_t *)calloc(1, sizeof(*resp));
            if (resp) {
                (void)aixasm_gemini_query(&g_gem_cfg, AIXASM_AI_EXPLAIN, "", g_src, resp);
                strncpy(g_gemini_text, resp->text, sizeof(g_gemini_text) - 1);
                g_gemini_text[sizeof(g_gemini_text) - 1] = 0;
                copy_first_line(resp->text, rep, rep_sz);
                free(resp);
            } else {
                rc = 10; snprintf(rep, rep_sz, "ERR OOM");
            }
        } else {
            start_gemini_async(AIXASM_AI_EXPLAIN);
        }
        g_tab = TAB_GEMINI;
    } else if (strcasecmp(rx_cmd, "QUIT") == 0) {
        snprintf(rep, rep_sz, "BYE");
        if (quit_flag) *quit_flag = 1;
    } else {
        rc = 10; snprintf(rep, rep_sz, "ERR");
    }
    return rc;
}

/* ==================== CLI Sub-Modes ==================== */
static int run_cli(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--rexx-cmd") == 0 && i + 1 < argc) {
            const char *rcmd = argv[++i];
            (void)aixasm_dbg_init(&g_dbg);
            aixasm_mon_init(&g_mon, &g_dbg);
            g_mon.mem_read = live_mem_read;
            g_mon.mem_write = live_mem_write;
            g_mon.list_tasks = live_list_tasks;
            (void)aixasm_gemini_cfg_load(&g_gem_cfg, NULL);
            load_default_sample();
            char rep[256];
            int qf = 0;
            int rc = handle_rexx_cmd(rcmd, rep, sizeof(rep), &qf, 1);
            printf("%s\n", rep);
            fflush(stdout);
            aixasm_dbg_free(&g_dbg);
            return rc == 0 ? 0 : 1;
        }
        if (strcmp(argv[i], "--assemble") == 0 && i + 1 < argc) {
            const char *src_p = argv[++i];
            const char *out_p = "/tmp/aixasm_out";
            aixasm_asm_opts_t opts; memset(&opts, 0, sizeof(opts)); opts.emit_syms = 1;
            for (int j = i + 1; j < argc; j++) {
                if (strcmp(argv[j], "-o") == 0 && j + 1 < argc) out_p = argv[++j];
                else if (strcmp(argv[j], "--obj") == 0) opts.emit_obj = 1;
                else if (strcmp(argv[j], "--pic") == 0) opts.mode = AIXASM_MODE_PIC;
                else if (strcmp(argv[j], "--raw") == 0) opts.mode = AIXASM_MODE_RAW;
                else if (strcmp(argv[j], "-I") == 0 && j + 1 < argc && opts.inc_count < AIXASM_MAX_INCDIRS)
                    opts.inc_dirs[opts.inc_count++] = argv[++j];
            }
            aixasm_asm_result_t *res = (aixasm_asm_result_t *)calloc(1, sizeof(*res));
            int rc = aixasm_assemble_file(src_p, &opts, res);
            printf("%s", res->log);
            if (rc == 0) {
                (void)aixasm_write_file(out_p, res->out_buf, res->out_size);
                printf("Wrote %s (%lu bytes)\n", out_p, (unsigned long)res->out_size);
            }
            aixasm_result_free(res); free(res);
            return rc == 0 ? 0 : 1;
        }
        if (strcmp(argv[i], "--link") == 0 && i + 2 < argc) {
            const char *out_p = argv[++i];
            const char *objs[16]; int oc = 0;
            for (int j = i + 1; j < argc && oc < 16; j++) objs[oc++] = argv[j];
            char log[2048];
            int rc = aixasm_link_objects(objs, oc, out_p, log, sizeof(log));
            printf("%s", log);
            return rc == 0 ? 0 : 1;
        }
        if (strcmp(argv[i], "--hunk") == 0 && i + 1 < argc) {
            size_t sz = 0; uint8_t *b = aixasm_read_file(argv[++i], &sz);
            if (!b) { printf("Cannot open hunk file.\n"); return 1; }
            aixasm_hunk_info_t hi; char rep[4096];
            (void)aixasm_parse_hunk(b, sz, &hi);
            aixasm_format_hunk_report(&hi, rep, sizeof(rep));
            printf("%s", rep);
            free(b);
            return 0;
        }
        if (strcmp(argv[i], "--disasm") == 0 && i + 1 < argc) {
            size_t sz = 0; uint8_t *b = aixasm_read_file(argv[++i], &sz);
            if (!b) { printf("Cannot open binary.\n"); return 1; }
            aixasm_hunk_info_t hi;
            uint32_t off = 0, dsz = (uint32_t)sz;
            if (aixasm_parse_hunk(b, sz, &hi) == 0 && hi.hunk_count > 0) {
                off = hi.hunks[0].data_off; dsz = hi.hunks[0].data_size;
            }
            char out[8192];
            aixasm_disasm_block(b + off, dsz, 0x00010000U, 64, NULL, NULL, out, sizeof(out));
            printf("%s", out);
            free(b);
            return 0;
        }
        if (strcmp(argv[i], "--mon-cmd") == 0 && i + 1 < argc) {
            const char *mc = argv[++i];
            aixasm_dbg_t d; aixasm_dbg_init(&d);
            aixasm_mon_ctx_t m; aixasm_mon_init(&m, &d);
            m.target_pid = 0;
            m.mem_read = live_mem_read;
            m.mem_write = live_mem_write;
            m.list_tasks = live_list_tasks;
            char rep[4096];
            aixasm_mon_exec(&m, mc, rep, sizeof(rep));
            printf("%s", rep);
            aixasm_dbg_free(&d);
            return 0;
        }
    }
    return -1; /* not CLI mode -> launch GUI */
}

int main(int argc, char **argv) {
    signal(SIGCHLD, SIG_IGN);
    int cli_rc = run_cli(argc, argv);
    if (cli_rc >= 0) return cli_rc;

    unsigned long hold_ms = 0;
    int auto_demo = 0;
    const char *open_arg = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = strtoul(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--auto-demo") == 0) auto_demo = 1;
        else if (strcmp(argv[i], "--tab") == 0 && i + 1 < argc) {
            const char *tn = argv[++i];
            for (int t = 0; t < 9; t++) if (strcasecmp(tn, g_tab_names[t]) == 0 || (t == 8 && strcasecmp(tn, "gemini") == 0)) g_tab = (ax_tab_t)t;
        } else if (argv[i][0] != '-') open_arg = argv[i];
    }

    (void)aixasm_dbg_init(&g_dbg);
    aixasm_mon_init(&g_mon, &g_dbg);
    g_mon.mem_read = live_mem_read;
    g_mon.mem_write = live_mem_write;
    g_mon.list_tasks = live_list_tasks;
    (void)aixasm_gemini_cfg_load(&g_gem_cfg, NULL);
    g_task_count = amiga_mem_list_tasks(g_tasks, 32);

    load_default_sample();
    if (open_arg) {
        size_t sz = 0; uint8_t *b = aixasm_read_file(open_arg, &sz);
        if (b && sz < sizeof(g_src) - 1) {
            memcpy(g_src, b, sz); g_src[sz] = 0; g_src_len = (int)sz;
            strncpy(g_cur_file, open_arg, sizeof(g_cur_file) - 1);
            free(b);
        }
    }
    if (auto_demo) {
        (void)do_assemble(0);
        (void)aixasm_dbg_continue(&g_dbg, 5000U);
        refresh_prof_text();
        aixasm_local_ref_search(AIXASM_AI_QUERY, "68060 pOEP pairing", "", g_gemini_text, sizeof(g_gemini_text));
        char tmp[1024];
        aixasm_mon_exec(&g_mon, "TS", tmp, sizeof(tmp));
        aixasm_mon_exec(&g_mon, "R", tmp, sizeof(tmp));
    }

    int win = amiga_wb_win_open("AmI x64 Asm 1.0 - 68060 Assembly IDE", AX_W, AX_H, AMIGA_WB_WIN_MENU);
    if (win < 0) { aixasm_dbg_free(&g_dbg); return 1; }

    amiga_wb_menu_spec_t ms;
    memset(&ms, 0, sizeof(ms));
    ms.attach_to_win = 1;
    ms.menu_count = 8;
    strcpy(ms.menu_titles[0], "File");
    strcpy(ms.menu_titles[1], "Edit");
    strcpy(ms.menu_titles[2], "Assemble");
    strcpy(ms.menu_titles[3], "Import");
    strcpy(ms.menu_titles[4], "Debug");
    strcpy(ms.menu_titles[5], "Views");
    strcpy(ms.menu_titles[6], "Gemini AI");
    strcpy(ms.menu_titles[7], "Help");
    int k = 0;
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "New Source");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Open...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Save As...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Print...");
    ms.items[k].menu_idx = 0; strcpy(ms.items[k++].label, "Quit");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Cut (Ctrl+X)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Copy (Ctrl+C)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Paste (Ctrl+V)");
    ms.items[k].menu_idx = 1; strcpy(ms.items[k++].label, "Select All (Ctrl+A)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Assemble to Hunk (F5)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Assemble Object (.o)");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Run Native");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Mode: Fixed/Reloc");
    ms.items[k].menu_idx = 2; strcpy(ms.items[k++].label, "Mode: PC-Relative (PIC)");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "From Memory Address...");
    ms.items[k].menu_idx = 3; strcpy(ms.items[k++].label, "From Running Task...");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Step Into (F7)");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Step Over (F8)");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Continue (F9)");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Reset CPU");
    ms.items[k].menu_idx = 4; strcpy(ms.items[k++].label, "Run Profiler");
    for (int t = 0; t < 8; t++) { ms.items[k].menu_idx = 5; strcpy(ms.items[k++].label, g_tab_names[t]); }
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "Search Reference...");
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "Explain Code Block");
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "Optimize for 68060");
    ms.items[k].menu_idx = 6; strcpy(ms.items[k++].label, "Gemini Settings...");
    ms.items[k].menu_idx = 7; strcpy(ms.items[k++].label, "About AmI x64 Asm 1.0 (F1)");
    ms.item_count = (uint32_t)k;
    (void)amiga_wb_win_chrome(win, 0, &ms, 1);

    amiga_wb_tb_strip_spec_t tb;
    memset(&tb, 0, sizeof(tb));
    tb.dock_edge = 0; tb.tile_w = 60; tb.tile_h = 26; tb.pad = 3; tb.gap = 3; tb.count = 11;
    const struct { uint16_t id, icon; const char *lbl; const char *tip; } btns[11] = {
        { 1,  1,  "New",    "New 68060 assembly buffer" },
        { 11, 2,  "Open",   "Open .s / .asm file (File Browser)" },
        { 2,  3,  "Save",   "Save assembly source (File Browser)" },
        { 3,  15, "Asm",    "Assemble to Hunk (F5)" },
        { 4,  14, "Obj",    "Assemble object file (.o)" },
        { 5,  15, "Run",    "Run native executable" },
        { 6,  13, "Step",   "Step into instruction (F7)" },
        { 7,  16, "Prof",   "Run profiler" },
        { 8,  2,  "ImpMem", "Import & disassemble memory" },
        { 9,  12, "Mon",    "Open machine monitor" },
        { 10, 21, "Gemini", "Open Gemini AI assistant" }
    };
    for (int i = 0; i < 11; i++) {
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
    int rx_h = amiga_rexx_port_open("AIXASM", rx_name, sizeof(rx_name));
    render_ui(win);
    printf("[AIXASM-READY] port=%s tab=%s tasks=%d\n",
           rx_h >= 0 ? rx_name : "none", g_tab_names[g_tab], g_task_count);
    fflush(stdout);

    uint32_t start_ms = ax_now_ms();
    int running = 1;
    while (running) {
        if (hold_ms > 0 && !g_ai_active && (ax_now_ms() - start_ms) >= hold_ms) break;
        if (poll_gemini_async()) render_ui(win);

        if (rx_h >= 0) {
            char rx_cmd[512];
            int mid = amiga_rexx_port_poll(rx_h, rx_cmd, sizeof(rx_cmd));
            if (mid > 0) {
                char rep[256] = "OK";
                int qf = 0;
                int rc = handle_rexx_cmd(rx_cmd, rep, sizeof(rep), &qf, 0);
                amiga_rexx_port_reply(rx_h, mid, rc, rep);
                if (qf) { running = 0; break; }
                render_ui(win);
            }
        }

        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 25) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) running = 0;
            else if (ev.type == AMIGA_WB_EV_TOOLBAR) {
                if (ev.code == 1) { load_default_sample(); g_src_pos = g_src_len; g_src_sel = -1; }
                else if (ev.code == 11) {
                    char p[256];
                    if (amiga_wb_open_file_dialog("Open Assembly Source", "/sys/Examples", "*.s;*.asm;*.i;*.txt", p, sizeof(p)) > 0) {
                        size_t sz = 0; char *b = aixasm_read_file(p, &sz);
                        if (b) {
                            if (sz >= sizeof(g_src)) sz = sizeof(g_src) - 1;
                            memcpy(g_src, b, sz); g_src[sz] = 0; g_src_len = (int)sz; free(b);
                            g_src_pos = 0; g_src_sel = -1;
                            snprintf(g_cur_file, sizeof(g_cur_file), "%s", p);
                        }
                    }
                }
                else if (ev.code == 2) {
                    if (!g_cur_file[0]) {
                        char p[256];
                        if (amiga_wb_save_file_dialog("Save Assembly Source", "/sys/Examples", "untitled.s", "*.s;*.asm", p, sizeof(p)) > 0)
                            snprintf(g_cur_file, sizeof(g_cur_file), "%s", p);
                    }
                    if (g_cur_file[0]) (void)aixasm_write_file(g_cur_file, g_src, (size_t)g_src_len);
                }
                else if (ev.code == 3) (void)do_assemble(0);
                else if (ev.code == 4) (void)do_assemble(1);
                else if (ev.code == 5) do_run_native();
                else if (ev.code == 6) { (void)aixasm_dbg_step_into(&g_dbg); g_tab = TAB_DEBUG; }
                else if (ev.code == 7) { (void)aixasm_dbg_continue(&g_dbg, 50000U); refresh_prof_text(); g_tab = TAB_PROF; }
                else if (ev.code == 8) g_modal = MOD_IMPORT_MEM;
                else if (ev.code == 9) g_tab = TAB_MON;
                else if (ev.code == 10) g_tab = TAB_GEMINI;
                render_ui(win);
            } else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                uint16_t mn = (uint16_t)(ev.code & 0x1F);
                uint16_t it = (uint16_t)((ev.code >> 5) & 0x3F);
                if (mn == 0 && it == 0) { load_default_sample(); g_src_pos = g_src_len; g_src_sel = -1; }
                else if (mn == 0 && it == 1) {
                    char p[256];
                    if (amiga_wb_open_file_dialog("Open Assembly Source", "/sys/Examples", "*.s;*.asm;*.i;*.txt", p, sizeof(p)) > 0) {
                        size_t sz = 0; char *b = aixasm_read_file(p, &sz);
                        if (b) {
                            if (sz >= sizeof(g_src)) sz = sizeof(g_src) - 1;
                            memcpy(g_src, b, sz); g_src[sz] = 0; g_src_len = (int)sz; free(b);
                            g_src_pos = 0; g_src_sel = -1;
                            snprintf(g_cur_file, sizeof(g_cur_file), "%s", p);
                        }
                    }
                } else if (mn == 0 && it == 2) {
                    char p[256];
                    if (amiga_wb_save_file_dialog("Save Assembly Source As", "/sys/Examples", g_cur_file[0] ? g_cur_file : "untitled.s", "*.s;*.asm", p, sizeof(p)) > 0) {
                        snprintf(g_cur_file, sizeof(g_cur_file), "%s", p);
                        (void)aixasm_write_file(g_cur_file, g_src, (size_t)g_src_len);
                    }
                } else if (mn == 0 && it == 3) (void)amiga_wb_print_window(win, g_cur_file[0] ? g_cur_file : "AmI x64 Asm", 0, 0);
                else if (mn == 0 && it == 4) running = 0;
                else if (mn == 1 && (it == 0 || it == 1)) {
                    int s = (g_src_sel >= 0 && g_src_sel != g_src_pos) ? (g_src_sel < g_src_pos ? g_src_sel : g_src_pos) : 0;
                    int e = (g_src_sel >= 0 && g_src_sel != g_src_pos) ? (g_src_sel < g_src_pos ? g_src_pos : g_src_sel) : g_src_len;
                    if (e > s) {
                        (void)amiga_clip_write_ex(0, g_src + s, (unsigned long)(e - s), 0U, "AmIx64Asm");
                        if (it == 0) { memmove(g_src + s, g_src + e, (size_t)(g_src_len - e + 1)); g_src_len -= (e - s); g_src_pos = s; g_src_sel = -1; }
                    }
                } else if (mn == 1 && it == 2) {
                    char cb[2048]; int got = amiga_clip_read(0, cb, sizeof(cb) - 1);
                    if (got > 0) {
                        asm_del_sel();
                        if (g_src_len + got < (int)sizeof(g_src) - 2) {
                            memmove(g_src + g_src_pos + got, g_src + g_src_pos, (size_t)(g_src_len - g_src_pos + 1));
                            memcpy(g_src + g_src_pos, cb, (size_t)got);
                            g_src_len += got; g_src_pos += got;
                        }
                    }
                } else if (mn == 1 && it == 3) { g_src_sel = 0; g_src_pos = g_src_len; }
                else if (mn == 2 && it == 0) (void)do_assemble(0);
                else if (mn == 2 && it == 1) (void)do_assemble(1);
                else if (mn == 2 && it == 2) do_run_native();
                else if (mn == 2 && it == 3) { g_mode = AIXASM_MODE_FIXED; strcpy(g_status, "Mode: FIXED (HUNK_RELOC32)"); }
                else if (mn == 2 && it == 4) { g_mode = AIXASM_MODE_PIC; strcpy(g_status, "Mode: PIC (PC-Relative, 0 relocs)"); }
                else if (mn == 3 && it == 0) g_modal = MOD_IMPORT_MEM;
                else if (mn == 3 && it == 1) { g_task_count = amiga_mem_list_tasks(g_tasks, 32); g_modal = MOD_IMPORT_TASK; }
                else if (mn == 4 && it == 0) { (void)aixasm_dbg_step_into(&g_dbg); g_tab = TAB_DEBUG; }
                else if (mn == 4 && it == 1) { (void)aixasm_dbg_step_over(&g_dbg, 50000U); g_tab = TAB_DEBUG; }
                else if (mn == 4 && it == 2) { (void)aixasm_dbg_continue(&g_dbg, 50000U); g_tab = TAB_DEBUG; }
                else if (mn == 4 && it == 3) { aixasm_dbg_reset(&g_dbg); g_tab = TAB_DEBUG; }
                else if (mn == 4 && it == 4) { (void)aixasm_dbg_continue(&g_dbg, 50000U); refresh_prof_text(); g_tab = TAB_PROF; }
                else if (mn == 5 && it < 8) g_tab = (ax_tab_t)it;
                else if (mn == 6 && it == 0) { g_tab = TAB_GEMINI; }
                else if (mn == 6 && it == 1) { g_tab = TAB_GEMINI; start_gemini_async(AIXASM_AI_EXPLAIN); }
                else if (mn == 6 && it == 2) { g_tab = TAB_GEMINI; start_gemini_async(AIXASM_AI_OPTIMIZE); }
                else if (mn == 6 && it == 3) { g_modal = MOD_GEMINI_CFG; }
                else if (mn == 7 && it == 0) strcpy(g_status, "AmI x64 Asm 1.0 - Arrows move, Shift+Arrows select, F5 Asm, F7/F8/F9 Debug");
                render_ui(win);
            } else if (ev.type == AMIGA_WB_EV_RAWKEY) {
                int shift = (ev.qual & 0x0003U) ? 1 : 0;
                if (ev.code == 0x50) strcpy(g_status, "Help: Arrows move, Shift+Arrows select, F5 Asm, F7 StepInto, F8 StepOver, F9 Cont");
                else if (ev.code == 0x54) (void)do_assemble(0);
                else if (ev.code == 0x56) { (void)aixasm_dbg_step_into(&g_dbg); g_tab = TAB_DEBUG; }
                else if (ev.code == 0x57) { (void)aixasm_dbg_step_over(&g_dbg, 50000U); g_tab = TAB_DEBUG; }
                else if (ev.code == 0x58) { (void)aixasm_dbg_continue(&g_dbg, 50000U); g_tab = TAB_DEBUG; }
                else if (g_tab == TAB_EDITOR) {
                    if (ev.code == 0x4F) asm_move_cur(g_src_pos - 1, shift);
                    else if (ev.code == 0x4E) asm_move_cur(g_src_pos + 1, shift);
                    else if (ev.code == 0x4C) asm_line_move(-1, shift);
                    else if (ev.code == 0x4D) asm_line_move(1, shift);
                    else if (ev.code == 0x70) { int ls = g_src_pos; while (ls > 0 && g_src[ls - 1] != '\n') ls--; asm_move_cur(ls, shift); }
                    else if (ev.code == 0x71) { int le = g_src_pos; while (le < g_src_len && g_src[le] != '\n') le++; asm_move_cur(le, shift); }
                    else if (ev.code == 0x46) {
                        if (g_src_sel >= 0 && g_src_sel != g_src_pos) asm_del_sel();
                        else if (g_src_pos < g_src_len) { memmove(g_src + g_src_pos, g_src + g_src_pos + 1, (size_t)(g_src_len - g_src_pos)); g_src_len--; }
                    }
                }
                render_ui(win);
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                if (g_modal == MOD_IMPORT_MEM) {
                    int px = 260, py = 190;
                    if (ev.y >= py + 132 && ev.y <= py + 160) {
                        uint32_t a = (uint32_t)strtoul(g_imp_addr_str, NULL, 16);
                        uint32_t l = (uint32_t)strtoul(g_imp_len_str, NULL, 10);
                        if (ev.x >= px + 20 && ev.x <= px + 156) (void)do_import_mem(0, a, l, 1);
                        else if (ev.x >= px + 166 && ev.x <= px + 290) (void)do_import_mem(0, a, l, 0);
                        g_modal = MOD_NONE;
                    }
                    render_ui(win); continue;
                }
                if (g_modal == MOD_IMPORT_TASK) {
                    int px = 190, py = 130, ph = 320;
                    if (ev.y >= py + 36 && ev.y < py + ph - 46) {
                        int row = (ev.y - (py + 36)) / 19;
                        if (row >= 0 && row < g_task_count) g_task_sel = row;
                    } else if (ev.y >= py + ph - 40 && ev.y <= py + ph - 12) {
                        if (ev.x < px + 200 && g_task_sel < g_task_count) {
                            amiga_task_mem_info_t *t = &g_tasks[g_task_sel];
                            (void)do_import_mem((long)t->pid, t->code_start, 256U, 1);
                        }
                        g_modal = MOD_NONE;
                    }
                    render_ui(win); continue;
                }
                if (g_modal == MOD_GEMINI_CFG) {
                    int px = 190, py = 175;
                    if (ev.y >= py + 48 && ev.y <= py + 72) g_cfg_focus = 0;
                    else if (ev.y >= py + 88 && ev.y <= py + 112) g_cfg_focus = 1;
                    else if (ev.y >= py + 148 && ev.y <= py + 176) {
                        if (ev.x < px + 145) (void)aixasm_gemini_cfg_save(&g_gem_cfg, NULL);
                        g_modal = MOD_NONE;
                    }
                    render_ui(win); continue;
                }
                /* Workspace tabs */
                if (ev.y <= TAB_H + 4) {
                    int x = 6;
                    for (int i = 0; i < 9; i++) {
                        int tw = (int)strlen(g_tab_names[i]) * 8 + 18;
                        if (ev.x >= x && ev.x < x + tw) { g_tab = (ax_tab_t)i; break; }
                        x += tw + 4;
                    }
                    render_ui(win); continue;
                }
                int main_y = TAB_H + 6;
                int mx = (g_show_side ? SIDE_W : 0) + 4;
                if (g_tab == TAB_DEBUG && ev.y >= main_y + 98 && ev.y <= main_y + 122) {
                    if (ev.x < mx + 92) (void)aixasm_dbg_step_into(&g_dbg);
                    else if (ev.x < mx + 190) (void)aixasm_dbg_step_over(&g_dbg, 50000U);
                    else if (ev.x < mx + 288) (void)aixasm_dbg_continue(&g_dbg, 50000U);
                    else if (ev.x < mx + 378) aixasm_dbg_reset(&g_dbg);
                } else if (g_tab == TAB_DISASM && ev.y >= main_y + 4 && ev.y <= main_y + 28) {
                    if (ev.x < mx + 152 && g_view_buf) {
                        aixasm_disasm_to_source(g_view_buf, g_view_sz, g_view_base, 64, g_src, sizeof(g_src));
                        g_src_len = (int)strlen(g_src); g_tab = TAB_EDITOR;
                    } else if (ev.x < mx + 312) g_modal = MOD_IMPORT_MEM;
                    else if (ev.x < mx + 464) { g_task_count = amiga_mem_list_tasks(g_tasks, 32); g_modal = MOD_IMPORT_TASK; }
                } else if (g_tab == TAB_PROF && ev.y >= main_y + 4 && ev.y <= main_y + 28) {
                    if (ev.x < mx + 150) { (void)aixasm_dbg_continue(&g_dbg, 50000U); refresh_prof_text(); }
                    else { aixasm_dbg_reset(&g_dbg); refresh_prof_text(); }
                } else if (g_tab == TAB_HEX && ev.y >= main_y + 4 && ev.y <= main_y + 28) {
                    if (ev.x < mx + 96) { if (g_hex_row > 0) g_hex_row -= 8; refresh_binary_views(); }
                    else if (ev.x < mx + 198) { g_hex_row += 8; refresh_binary_views(); }
                    else if (ev.x < mx + 348) g_modal = MOD_IMPORT_MEM;
                } else if (g_tab == TAB_HUNK && ev.y >= main_y + 4 && ev.y <= main_y + 28) {
                    g_tab = (ev.x < mx + 140) ? TAB_DISASM : TAB_HEX;
                } else if (g_tab == TAB_GEMINI && ev.y >= main_y + 36 && ev.y <= main_y + 60) {
                    if (ev.x < mx + 124) start_gemini_async(AIXASM_AI_QUERY);
                    else if (ev.x < mx + 262) start_gemini_async(AIXASM_AI_EXPLAIN);
                    else if (ev.x < mx + 404) start_gemini_async(AIXASM_AI_OPTIMIZE);
                    else if (ev.x < mx + 530) g_modal = MOD_GEMINI_CFG;
                }
                render_ui(win);
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                unsigned char ch = (unsigned char)ev.code;
                if (g_modal != MOD_NONE && ch == 0x1B) { g_modal = MOD_NONE; render_ui(win); continue; }
                if (g_modal == MOD_GEMINI_CFG) {
                    char *dst = (g_cfg_focus == 0) ? g_gem_cfg.api_key : g_gem_cfg.model;
                    size_t cap = (g_cfg_focus == 0) ? sizeof(g_gem_cfg.api_key) : sizeof(g_gem_cfg.model);
                    size_t l = strlen(dst);
                    if ((ch == 8 || ch == 127) && l > 0) dst[l - 1] = 0;
                    else if (ch >= 32 && ch <= 126 && l + 1 < cap) { dst[l] = (char)ch; dst[l + 1] = 0; }
                } else if (g_tab == TAB_MON) {
                    size_t l = strlen(g_mon_input);
                    if (ch == '\r' || ch == '\n') {
                        char rep[1024]; aixasm_mon_exec(&g_mon, g_mon_input, rep, sizeof(rep));
                        g_mon_input[0] = 0;
                    } else if ((ch == 8 || ch == 127) && l > 0) g_mon_input[l - 1] = 0;
                    else if (ch >= 32 && ch <= 126 && l + 1 < sizeof(g_mon_input)) { g_mon_input[l] = (char)ch; g_mon_input[l + 1] = 0; }
                } else if (g_tab == TAB_GEMINI) {
                    size_t l = strlen(g_gemini_query);
                    if (ch == '\r' || ch == '\n') start_gemini_async(AIXASM_AI_QUERY);
                    else if ((ch == 8 || ch == 127) && l > 0) g_gemini_query[l - 1] = 0;
                    else if (ch >= 32 && ch <= 126 && l + 1 < sizeof(g_gemini_query)) { g_gemini_query[l] = (char)ch; g_gemini_query[l + 1] = 0; }
                } else if (g_tab == TAB_EDITOR) {
                    if (ch == 0x1B) running = 0;
                    else if (ch == 1) { g_src_sel = 0; g_src_pos = g_src_len; }
                    else if (ch == 8 || ch == 127) {
                        if (g_src_sel >= 0 && g_src_sel != g_src_pos) asm_del_sel();
                        else if (g_src_pos > 0) { memmove(g_src + g_src_pos - 1, g_src + g_src_pos, (size_t)(g_src_len - g_src_pos + 1)); g_src_pos--; g_src_len--; }
                    } else if (ch == '\r' || ch == '\n') {
                        asm_del_sel();
                        if (g_src_len < (int)sizeof(g_src) - 2) { memmove(g_src + g_src_pos + 1, g_src + g_src_pos, (size_t)(g_src_len - g_src_pos + 1)); g_src[g_src_pos++] = '\n'; g_src_len++; }
                    } else if (ch >= 32 && ch <= 126 && g_src_len < (int)sizeof(g_src) - 2) {
                        asm_del_sel();
                        memmove(g_src + g_src_pos + 1, g_src + g_src_pos, (size_t)(g_src_len - g_src_pos + 1));
                        g_src[g_src_pos++] = (char)ch; g_src_len++;
                    }
                } else if (ch == 0x1B) {
                    running = 0;
                }
                render_ui(win);
            }
        }
    }

    if (g_ai_active) {
        if (g_ai_pid > 0) (void)kill(g_ai_pid, SIGTERM);
        if (g_ai_fd >= 0) close(g_ai_fd);
    }
    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    amiga_wb_win_close(win);
    free(g_view_buf);
    aixasm_result_free(&g_asm);
    aixasm_dbg_free(&g_dbg);
    return 0;
}
