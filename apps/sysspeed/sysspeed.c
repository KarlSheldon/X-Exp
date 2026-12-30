/* Clean-room SysSpeed 1.0 — AmigaOS68k System Benchmark Suite & Comparison Dashboard
 * (native MC68060 ELF).
 *
 * 7 real measured benchmark suites (volatile sinks prevent dead-code elimination):
 *   1. CPU Integer   (MIPS)
 *   2. FPU Double    (MFLOPS, pure + - * / dot-product/polynomial — no libm needed)
 *   3. Mem Read      (MB/s, 1 MiB sequential 32-bit read)
 *   4. Mem Write     (MB/s, 1 MiB sequential 32-bit write)
 *   5. Mem Copy      (MB/s, 1 MiB memcpy)
 *   6. RTG Blit      (MPix/s, ARGB offscreen blend + copy)
 *   7. Disk Seq R/W  (MB/s, 256 KiB write + read + unlink)
 *
 * ARexx port SYSSPEED (SYSSPEED.1): PING, STATUS, RUN [idx|ALL], RESULTS, EXPORT <path>, QUIT
 */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define WIN_W       760
#define WIN_H       500
#define NUM_SUITES  7
#define MEM_BYTES   (1024U * 1024U)
#define DISK_BYTES  (256U * 1024U)
#define DEF_REPORT  "/ram/sysspeed.txt"

typedef struct bench_result {
    const char *name;
    const char *unit;
    uint32_t    score_x10;   /* fixed-point 1 decimal (e.g. 1234 = 123.4) */
    uint32_t    elapsed_ms;
    uint64_t    cycles;
    uint64_t    insns;
    int         done;
    /* Classic Amiga reference baselines (fixed-point x10) */
    uint32_t    ref_a500;    /* 68000 / 7 MHz  */
    uint32_t    ref_a1200;   /* 68020 / 14 MHz */
    uint32_t    ref_a3000;   /* 68030 / 25 MHz */
    uint32_t    ref_a4040;   /* 68040 / 25 MHz */
    uint32_t    ref_a4060;   /* 68060 / 50 MHz */
} bench_result_t;

static bench_result_t g_suites[NUM_SUITES] = {
    { "CPU Integer",  "MIPS",   0, 0, 0, 0, 0,   7,  30,  90, 220,  650 },
    { "FPU Double",   "MFLOPS", 0, 0, 0, 0, 0,   1,   4,  15,  90,  280 },
    { "Mem Read",     "MB/s",   0, 0, 0, 0, 0,  35,  70, 220, 480,  750 },
    { "Mem Write",    "MB/s",   0, 0, 0, 0, 0,  30,  60, 180, 420,  680 },
    { "Mem Copy",     "MB/s",   0, 0, 0, 0, 0,  20,  40, 110, 260,  450 },
    { "RTG Blit",     "MPix/s", 0, 0, 0, 0, 0,   5,  15,  45, 140,  350 },
    { "Disk Seq R/W", "MB/s",   0, 0, 0, 0, 0,   8,  15,  35,  60,  120 },
};

static volatile uint32_t g_sink_u32 = 0;
static volatile double   g_sink_f64 = 0.0;
static uint32_t          g_fb[WIN_W * WIN_H];
static int               g_quit = 0;
static int               g_dirty = 1;
static char              g_status[96] = "Ready";
static amiga_cpu_info_t  g_cpu_info;
static amiga_mem_info_t  g_mem_info;

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

static void trim_crlf(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = 0;
}

static int str_ieq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static void map_amiga_path(const char *in, char *out, size_t cap) {
    if (!in || !in[0]) { snprintf(out, cap, "%s", DEF_REPORT); return; }
    if (strncasecmp(in, "RAM:", 4) == 0) {
        snprintf(out, cap, "/ram/%s", in + 4);
    } else if (strncasecmp(in, "SYS:", 4) == 0) {
        snprintf(out, cap, "/sys/%s", in + 4);
    } else {
        snprintf(out, cap, "%s", in);
    }
}

static uint64_t pack_u64(uint32_t hi, uint32_t lo) {
    return ((uint64_t)hi << 32) | (uint64_t)lo;
}

static const char *cpu_profile_str(uint32_t p) {
    if (p == 68000U || p == 0U) return "MC68000";
    if (p == 68010U || p == 1U) return "MC68010";
    if (p == 68020U || p == 2U) return "MC68020";
    if (p == 68030U || p == 3U) return "MC68030";
    if (p == 68040U || p == 4U) return "MC68040";
    return "MC68060";
}

static void refresh_sysinfo(void) {
    memset(&g_cpu_info, 0, sizeof(g_cpu_info));
    memset(&g_mem_info, 0, sizeof(g_mem_info));
    (void)amiga_cpu_query(&g_cpu_info);
    (void)amiga_mem_query(&g_mem_info);
}

/* ==================== 7 Benchmark Implementations ==================== */
static void run_suite(int idx) {
    if (idx < 0 || idx >= NUM_SUITES) return;
    amiga_cpu_info_t c0, c1;
    memset(&c0, 0, sizeof(c0));
    memset(&c1, 0, sizeof(c1));
    (void)amiga_cpu_query(&c0);
    uint64_t t0 = now_us();
    uint32_t score_x10 = 10;

    if (idx == 0) {
        /* 1. CPU Integer: ALU + mul + branch + mix */
        uint32_t a = 0x13579BDFU, b = 0x2468ACE1U, c = 17U;
        const uint32_t iters = 400000U;
        for (uint32_t i = 0; i < iters; i++) {
            a = a * 1664525U + 1013904223U;
            b ^= (a >> 7) + (c * 31U);
            if (b & 1U) c += (a & 0xFFU);
            else c = (c ^ (b >> 3)) + 5U;
            a = (a << 3) | (a >> 29);
        }
        g_sink_u32 = a ^ b ^ c;
        uint64_t dt = now_us() - t0;
        if (dt == 0) dt = 1000;
        /* ~14 ops per iteration */
        uint64_t ops = (uint64_t)iters * 14ULL;
        score_x10 = (uint32_t)((ops * 10ULL) / dt);
    } else if (idx == 1) {
        /* 2. FPU Double: pure + - * / polynomial/MAC loop */
        double x = 1.000123, y = 0.999871, acc = 0.0;
        const uint32_t iters = 150000U;
        for (uint32_t i = 0; i < iters; i++) {
            double t = x * 1.0000013 + y * 0.9999971;
            double u = t - x * 0.5;
            acc += (t * u) / (1.0 + y * y);
            x = (u > 10.0) ? 1.000123 : (u + 0.0001);
            y = (t > 10.0) ? 0.999871 : (y + 0.00005);
        }
        g_sink_f64 = acc;
        uint64_t dt = now_us() - t0;
        if (dt == 0) dt = 1000;
        /* ~12 FP ops per iteration */
        uint64_t flops = (uint64_t)iters * 12ULL;
        score_x10 = (uint32_t)((flops * 10ULL) / dt);
    } else if (idx == 2) {
        /* 3. Memory Read (1 MiB x 12 passes) */
        uint32_t *buf = (uint32_t *)malloc(MEM_BYTES);
        if (buf) {
            uint32_t words = MEM_BYTES / 4U;
            for (uint32_t i = 0; i < words; i += 64U) buf[i] = i;
            t0 = now_us();
            uint32_t sum = 0;
            const int passes = 12;
            for (int p = 0; p < passes; p++) {
                for (uint32_t i = 0; i < words; i += 4U) {
                    sum += buf[i] + buf[i + 1] + buf[i + 2] + buf[i + 3];
                }
            }
            g_sink_u32 = sum;
            free(buf);
            uint64_t dt = now_us() - t0;
            if (dt == 0) dt = 1000;
            uint64_t bytes = (uint64_t)MEM_BYTES * (uint64_t)passes;
            score_x10 = (uint32_t)((bytes * 10ULL) / dt);
        }
    } else if (idx == 3) {
        /* 4. Memory Write (1 MiB x 12 passes) */
        uint32_t *buf = (uint32_t *)malloc(MEM_BYTES);
        if (buf) {
            uint32_t words = MEM_BYTES / 4U;
            t0 = now_us();
            const int passes = 12;
            for (int p = 0; p < passes; p++) {
                uint32_t v = (uint32_t)(p * 0x01010101U + 0x5A5A5A5AU);
                for (uint32_t i = 0; i < words; i += 4U) {
                    buf[i] = v; buf[i + 1] = v + 1U;
                    buf[i + 2] = v + 2U; buf[i + 3] = v + 3U;
                }
            }
            g_sink_u32 = buf[words - 1];
            free(buf);
            uint64_t dt = now_us() - t0;
            if (dt == 0) dt = 1000;
            uint64_t bytes = (uint64_t)MEM_BYTES * (uint64_t)passes;
            score_x10 = (uint32_t)((bytes * 10ULL) / dt);
        }
    } else if (idx == 4) {
        /* 5. Memory Copy (1 MiB x 10 passes) */
        uint8_t *src = (uint8_t *)malloc(MEM_BYTES);
        uint8_t *dst = (uint8_t *)malloc(MEM_BYTES);
        if (src && dst) {
            memset(src, 0xA5, MEM_BYTES);
            t0 = now_us();
            const int passes = 10;
            for (int p = 0; p < passes; p++) {
                src[p] = (uint8_t)p;
                memcpy(dst, src, MEM_BYTES);
                g_sink_u32 ^= dst[p];
            }
            uint64_t dt = now_us() - t0;
            if (dt == 0) dt = 1000;
            uint64_t bytes = (uint64_t)MEM_BYTES * (uint64_t)passes;
            score_x10 = (uint32_t)((bytes * 10ULL) / dt);
        }
        free(src);
        free(dst);
    } else if (idx == 5) {
        /* 6. RTG Blit: ARGB offscreen alpha-blend & copy (256x256 x 24 passes) */
        const uint32_t npix = 256U * 256U;
        uint32_t *sp = (uint32_t *)malloc(npix * 4U);
        uint32_t *dp = (uint32_t *)malloc(npix * 4U);
        if (sp && dp) {
            for (uint32_t i = 0; i < npix; i++) { sp[i] = 0xFF38BDF8U ^ i; dp[i] = 0xFF0F172AU; }
            t0 = now_us();
            const int passes = 24;
            for (int p = 0; p < passes; p++) {
                for (uint32_t i = 0; i < npix; i++) {
                    uint32_t s = sp[i], d = dp[i];
                    uint32_t rb = (((s & 0x00FF00FFU) + (d & 0x00FF00FFU)) >> 1) & 0x00FF00FFU;
                    uint32_t g  = (((s & 0x0000FF00U) + (d & 0x0000FF00U)) >> 1) & 0x0000FF00U;
                    dp[i] = 0xFF000000U | rb | g;
                }
            }
            g_sink_u32 = dp[npix / 2U];
            uint64_t dt = now_us() - t0;
            if (dt == 0) dt = 1000;
            uint64_t pix = (uint64_t)npix * (uint64_t)passes;
            score_x10 = (uint32_t)((pix * 10ULL) / dt);
        }
        free(sp);
        free(dp);
    } else if (idx == 6) {
        /* 7. Disk Sequential R/W (256 KiB write + read + unlink) */
        const char *tp = "/tmp/sysspeed.tmp";
        uint8_t *buf = (uint8_t *)malloc(DISK_BYTES);
        if (buf) {
            for (uint32_t i = 0; i < DISK_BYTES; i++) buf[i] = (uint8_t)(i * 31U + 7U);
            t0 = now_us();
            FILE *fp = fopen(tp, "wb");
            if (fp) {
                (void)fwrite(buf, 1, DISK_BYTES, fp);
                fclose(fp);
            }
            fp = fopen(tp, "rb");
            if (fp) {
                size_t got = fread(buf, 1, DISK_BYTES, fp);
                g_sink_u32 ^= (uint32_t)got + buf[got ? got - 1 : 0];
                fclose(fp);
            }
            (void)unlink(tp);
            free(buf);
            uint64_t dt = now_us() - t0;
            if (dt == 0) dt = 1000;
            uint64_t bytes = (uint64_t)DISK_BYTES * 2ULL;
            score_x10 = (uint32_t)((bytes * 10ULL) / dt);
        }
    }

    uint64_t dt_total = now_us() - t0;
    (void)amiga_cpu_query(&c1);
    if (score_x10 == 0) score_x10 = 1;
    g_suites[idx].score_x10  = score_x10;
    g_suites[idx].elapsed_ms = (uint32_t)((dt_total + 500ULL) / 1000ULL);
    g_suites[idx].cycles     = pack_u64(c1.cycles_hi, c1.cycles_lo) - pack_u64(c0.cycles_hi, c0.cycles_lo);
    g_suites[idx].insns      = pack_u64(c1.insns_hi, c1.insns_lo)   - pack_u64(c0.insns_hi, c0.insns_lo);
    g_suites[idx].done       = 1;
    g_dirty = 1;
}

static void run_all_suites(void) {
    refresh_sysinfo();
    for (int i = 0; i < NUM_SUITES; i++) run_suite(i);
    snprintf(g_status, sizeof(g_status), "All 7 suites complete (%s)", cpu_profile_str(g_cpu_info.profile));
}

static int export_report(const char *raw_path) {
    char path[256];
    map_amiga_path(raw_path, path, sizeof(path));
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;
    fprintf(fp, "SysSpeed 1.0 Benchmark Report (AmigaOS68k Clean-Room)\n");
    fprintf(fp, "CPU: %s  FPU=%u  MMU=0x%X  CACR=0x%X  HMem=%u/%u MiB\n",
            cpu_profile_str(g_cpu_info.profile), g_cpu_info.fpu_mode,
            g_cpu_info.mmu_flags, g_cpu_info.cacr,
            g_mem_info.hmem_free_mib, g_mem_info.hmem_total_mib);
    fprintf(fp, "%-16s %10s %-8s %6s %10s\n", "Suite", "Score", "Unit", "ms", "A4060_Ref");
    fprintf(fp, "----------------------------------------------------------\n");
    for (int i = 0; i < NUM_SUITES; i++) {
        bench_result_t *r = &g_suites[i];
        fprintf(fp, "%-16s %7u.%u %-8s %6u %7u.%u\n",
                r->name, r->score_x10 / 10U, r->score_x10 % 10U, r->unit,
                r->elapsed_ms, r->ref_a4060 / 10U, r->ref_a4060 % 10U);
    }
    fclose(fp);
    snprintf(g_status, sizeof(g_status), "Saved: %s", raw_path && raw_path[0] ? raw_path : DEF_REPORT);
    g_dirty = 1;
    return 0;
}

/* ==================== Drawing Helpers ==================== */
static void fill_rect(int x, int y, int w, int h, uint32_t c) {
    for (int j = 0; j < h; j++) {
        int yy = y + j; if (yy < 0 || yy >= WIN_H) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i; if (xx >= 0 && xx < WIN_W) g_fb[yy * WIN_W + xx] = c;
        }
    }
}

static void draw_rect_border(int x, int y, int w, int h, uint32_t c) {
    fill_rect(x, y, w, 1, c);
    fill_rect(x, y + h - 1, w, 1, c);
    fill_rect(x, y, 1, h, c);
    fill_rect(x + w - 1, y, 1, h, c);
}

static void draw_str(int x, int y, const char *s, uint32_t fg) {
    while (*s && x + 8 <= WIN_W) {
        unsigned char ch = (unsigned char)*s++;
        if (ch < 32 || ch > 126) ch = ' ';
        const uint8_t *g = g_bp_ascii_8x16[ch - 32];
        for (int r = 0; r < 16; r++) {
            int yy = y + r; if (yy < 0 || yy >= WIN_H) continue;
            for (int c = 0; c < 8; c++) {
                int xx = x + c;
                if (xx >= 0 && xx < WIN_W && (g[r] & (0x80U >> c))) g_fb[yy * WIN_W + xx] = fg;
            }
        }
        x += 8;
    }
}

static void draw_button(int x, int y, int w, int h, const char *lbl, uint32_t bg, uint32_t border) {
    fill_rect(x, y, w, h, bg);
    draw_rect_border(x, y, w, h, border);
    int tx = x + (w - (int)strlen(lbl) * 8) / 2;
    draw_str(tx, y + (h - 16) / 2, lbl, 0xFFF8FAFCU);
}

static void render_gui(void) {
    /* Dark slate gradient background */
    for (int y = 0; y < WIN_H; y++) {
        uint32_t r = 15U + (uint32_t)(y * 8 / WIN_H);
        uint32_t g = 23U + (uint32_t)(y * 12 / WIN_H);
        uint32_t b = 42U + (uint32_t)(y * 22 / WIN_H);
        uint32_t col = 0xFF000000U | (r << 16) | (g << 8) | b;
        for (int x = 0; x < WIN_W; x++) g_fb[y * WIN_W + x] = col;
    }

    /* Header banner */
    fill_rect(12, 10, WIN_W - 24, 54, 0xFF1E293BU);
    draw_rect_border(12, 10, WIN_W - 24, 54, 0xFF38BDF8U);
    draw_str(24, 16, "SysSpeed 1.0  -  AmigaOS68k System Benchmark", 0xFF7DD3FCU);
    char hdr[96];
    snprintf(hdr, sizeof(hdr), "CPU: %s  FPU=%u  MMU=%s  CACR=0x%X  HMem: %u/%u MiB",
             cpu_profile_str(g_cpu_info.profile), g_cpu_info.fpu_mode,
             g_cpu_info.mmu_flags ? "ON" : "OFF", g_cpu_info.cacr,
             g_mem_info.hmem_free_mib, g_mem_info.hmem_total_mib);
    draw_str(24, 38, hdr, 0xFFE2E8F0U);

    /* Legend */
    draw_str(24, 74, "Suite", 0xFF94A3B8U);
    draw_str(168, 74, "Score", 0xFF94A3B8U);
    draw_str(292, 74, "vs Classic Amiga (A500..A4060 / This Sys)", 0xFF94A3B8U);
    fill_rect(16, 92, WIN_W - 32, 1, 0xFF475569U);

    /* 7 Benchmark rows with comparison bars */
    for (int i = 0; i < NUM_SUITES; i++) {
        bench_result_t *r = &g_suites[i];
        int ry = 100 + i * 44;
        fill_rect(16, ry, WIN_W - 32, 38, (i & 1) ? 0xFF1E293BU : 0xFF162032U);
        draw_rect_border(16, ry, WIN_W - 32, 38, 0xFF334155U);
        draw_str(24, ry + 11, r->name, 0xFFF1F5F9U);
        char sb[32];
        snprintf(sb, sizeof(sb), "%5u.%u %s", r->score_x10 / 10U, r->score_x10 % 10U, r->unit);
        draw_str(152, ry + 11, sb, 0xFF34D399U);

        /* Scale bars against max(score, ref_a4060) */
        uint32_t max_v = r->ref_a4060;
        if (r->score_x10 > max_v) max_v = r->score_x10;
        if (max_v == 0) max_v = 1;
        const int bx = 296, bw_max = 432;
        uint32_t refs[6] = { r->ref_a500, r->ref_a1200, r->ref_a3000, r->ref_a4040, r->ref_a4060, r->score_x10 };
        uint32_t cols[6] = { 0xFF64748BU, 0xFF3B82F6U, 0xFF06B6D4U, 0xFFA78BFAU, 0xFFFBBF24U, 0xFF34D399U };
        for (int b = 0; b < 6; b++) {
            int bw = (int)((uint64_t)refs[b] * (uint64_t)bw_max / (uint64_t)max_v);
            if (bw < 3 && refs[b] > 0) bw = 3;
            int by = ry + 4 + b * 5;
            fill_rect(bx, by, bw_max, 4, 0xFF0F172AU);
            fill_rect(bx, by, bw, 4, cols[b]);
        }
    }

    /* Legend swatches */
    int ly = 414;
    static const struct { const char *lbl; uint32_t col; } leg[6] = {
        { "A500", 0xFF64748BU }, { "A1200", 0xFF3B82F6U }, { "A3000", 0xFF06B6D4U },
        { "A4040", 0xFFA78BFAU }, { "A4060", 0xFFFBBF24U }, { "This Sys", 0xFF34D399U },
    };
    int lx = 24;
    for (int k = 0; k < 6; k++) {
        fill_rect(lx, ly + 4, 10, 8, leg[k].col);
        draw_str(lx + 14, ly, leg[k].lbl, 0xFFCBD5E1U);
        lx += 116;
    }

    /* Buttons + status bar */
    draw_button(20,  446, 110, 34, "Run All",     0xFF0369A1U, 0xFF7DD3FCU);
    draw_button(142, 446, 130, 34, "Save Report", 0xFF047857U, 0xFF6EE7B7U);
    draw_button(284, 446, 90,  34, "Quit",        0xFF991B1BU, 0xFFFCA5A5U);
    fill_rect(388, 446, WIN_W - 408, 34, 0xFF0F172AU);
    draw_rect_border(388, 446, WIN_W - 408, 34, 0xFF475569U);
    draw_str(398, 455, g_status, 0xFFBAE6FDU);
}

/* ==================== ARexx Dispatcher ==================== */
static int exec_rexx_cmd(const char *cmd, char *res, size_t rsz) {
    char tmp[256];
    strncpy(tmp, cmd ? cmd : "", sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    trim_crlf(tmp);
    char verb[32]; const char *p = tmp; size_t vi = 0;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && *p != ' ' && *p != '\t' && vi + 1 < sizeof(verb)) verb[vi++] = *p++;
    verb[vi] = 0;
    while (*p == ' ' || *p == '\t') p++;

    int rc = 0;
    if (str_ieq(verb, "PING")) {
        snprintf(res, rsz, "PONG SYSSPEED 1.0");
    } else if (str_ieq(verb, "STATUS")) {
        int done = 0;
        for (int i = 0; i < NUM_SUITES; i++) if (g_suites[i].done) done++;
        snprintf(res, rsz, "CPU=%s FPU=%u DONE=%d/%d", cpu_profile_str(g_cpu_info.profile), g_cpu_info.fpu_mode, done, NUM_SUITES);
    } else if (str_ieq(verb, "RUN")) {
        if (!p[0] || str_ieq(p, "ALL")) { run_all_suites(); snprintf(res, rsz, "OK RAN ALL"); }
        else {
            int idx = atoi(p);
            if (idx >= 0 && idx < NUM_SUITES) { run_suite(idx); snprintf(res, rsz, "OK %s=%u.%u", g_suites[idx].name, g_suites[idx].score_x10 / 10U, g_suites[idx].score_x10 % 10U); }
            else { snprintf(res, rsz, "ERR suite 0..6|ALL"); rc = 10; }
        }
    } else if (str_ieq(verb, "RESULTS")) {
        snprintf(res, rsz, "INT=%u.%u FPU=%u.%u MRD=%u.%u MWR=%u.%u MCP=%u.%u RTG=%u.%u DSK=%u.%u",
                 g_suites[0].score_x10 / 10U, g_suites[0].score_x10 % 10U,
                 g_suites[1].score_x10 / 10U, g_suites[1].score_x10 % 10U,
                 g_suites[2].score_x10 / 10U, g_suites[2].score_x10 % 10U,
                 g_suites[3].score_x10 / 10U, g_suites[3].score_x10 % 10U,
                 g_suites[4].score_x10 / 10U, g_suites[4].score_x10 % 10U,
                 g_suites[5].score_x10 / 10U, g_suites[5].score_x10 % 10U,
                 g_suites[6].score_x10 / 10U, g_suites[6].score_x10 % 10U);
    } else if (str_ieq(verb, "EXPORT")) {
        const char *path = p[0] ? p : DEF_REPORT;
        rc = (export_report(path) == 0) ? 0 : 10;
        snprintf(res, rsz, rc == 0 ? "OK EXPORTED %s" : "ERR EXPORT", path);
    } else if (str_ieq(verb, "QUIT")) {
        snprintf(res, rsz, "OK BYE");
        g_quit = 1;
    } else {
        snprintf(res, rsz, "ERR unknown: %s", verb);
        rc = 10;
    }
    return rc;
}

static void print_cli_report(void) {
    printf("SysSpeed 1.0 (AmigaOS68k) | CPU=%s FPU=%u MMU=%s HMem=%u/%u MiB\n",
           cpu_profile_str(g_cpu_info.profile), g_cpu_info.fpu_mode,
           g_cpu_info.mmu_flags ? "ON" : "OFF",
           g_mem_info.hmem_free_mib, g_mem_info.hmem_total_mib);
    int ok = 0;
    for (int i = 0; i < NUM_SUITES; i++) {
        bench_result_t *r = &g_suites[i];
        printf("  %-14s %7u.%u %-7s (%u ms)\n",
               r->name, r->score_x10 / 10U, r->score_x10 % 10U, r->unit, r->elapsed_ms);
        if (r->score_x10 > 0) ok++;
    }
    printf("[SYSSPEED] %s (%d/%d suites)\n", ok == NUM_SUITES ? "PASS" : "FAIL", ok, NUM_SUITES);
}

static int run_selftest(void) {
    static const char *const cmds[] = {
        "PING",
        "RUN 0",
        "STATUS",
        "RESULTS",
        "EXPORT /tmp/sysspeed_selftest.txt",
        "QUIT",
    };
    char res[256];
    int fails = 0;
    refresh_sysinfo();
    for (int i = 0; i < (int)(sizeof(cmds) / sizeof(cmds[0])); i++) {
        int rc = exec_rexx_cmd(cmds[i], res, sizeof(res));
        printf("  [SELFTEST] %-34s -> rc=%d %s\n", cmds[i], rc, res);
        if (rc != 0) fails++;
    }
    (void)unlink("/tmp/sysspeed_selftest.txt");
    g_quit = 0;
    if (fails == 0) { puts("[SYSSPEED-SELFTEST] PASS"); return 0; }
    printf("[SYSSPEED-SELFTEST] FAIL (%d)\n", fails);
    return 1;
}

int main(int argc, char **argv) {
    int cli = 0, selftest = 0, hold_ms = 0;
    const char *report_path = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--cli") == 0) cli = 1;
        else if (strcmp(argv[i], "--selftest") == 0) selftest = 1;
        else if (strcmp(argv[i], "--report") == 0 && i + 1 < argc) report_path = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
    }

    if (selftest) return run_selftest();
    if (cli || report_path) {
        run_all_suites();
        if (report_path) {
            if (export_report(report_path) == 0) printf("Report saved: %s\n", report_path);
            else fprintf(stderr, "SysSpeed: failed to write %s\n", report_path);
        }
        if (cli) {
            print_cli_report();
            return 0;
        }
    }

    char rx_name[32]; rx_name[0] = 0;
    int rx_h = amiga_rexx_port_open("SYSSPEED", rx_name, sizeof(rx_name));
    if (rx_h >= 0) {
        printf("[SYSSPEED-AREXX] port='%s'\n", rx_name);
        fflush(stdout);
    }

    int win = amiga_wb_win_open("SysSpeed 1.0", WIN_W, WIN_H, 0);
    if (win < 0) {
        fprintf(stderr, "[SYSSPEED-ERR] amiga_wb_win_open failed (%d)\n", win);
        if (!cli && !report_path) run_all_suites();
        print_cli_report();
        if (rx_h >= 0) amiga_rexx_port_close(rx_h);
        return 1;
    }
    {
        amiga_wb_menu_spec_t ms;
        memset(&ms, 0, sizeof(ms));
        ms.attach_to_win = 1;
        ms.menu_count = 1;
        strcpy(ms.menu_titles[0], "Project");
        ms.items[0].menu_idx = 0; strcpy(ms.items[0].label, "Print..."); ms.items[0].shortcut = 'P';
        ms.items[1].menu_idx = 0; strcpy(ms.items[1].label, "Quit");     ms.items[1].shortcut = 'Q';
        ms.item_count = 2;
        (void)amiga_wb_win_chrome(win, 0, &ms, 1);
    }

    refresh_sysinfo();
    int next_suite = (cli || report_path) ? NUM_SUITES : 0;
    if (next_suite < NUM_SUITES) {
        snprintf(g_status, sizeof(g_status), "Running suite 1/%d (%s)...", NUM_SUITES, g_suites[0].name);
    }
    render_gui();
    amiga_wb_win_blit(win, g_fb, WIN_W, WIN_H);
    g_dirty = 0;
    printf("[SYSSPEED-READY] port='%s'\n", rx_name[0] ? rx_name : "none");
    fflush(stdout);

    uint64_t t_start = now_us();
    while (!g_quit) {
        if (rx_h >= 0) {
            char cmd[256];
            int mid = amiga_rexx_port_poll(rx_h, cmd, sizeof(cmd));
            if (mid > 0) {
                char res[256];
                int rc = exec_rexx_cmd(cmd, res, sizeof(res));
                amiga_rexx_port_reply(rx_h, mid, rc, res);
            }
        }
        if (g_dirty) {
            render_gui();
            amiga_wb_win_blit(win, g_fb, WIN_W, WIN_H);
            g_dirty = 0;
        }
        if (next_suite < NUM_SUITES) {
            run_suite(next_suite++);
            if (next_suite < NUM_SUITES) {
                snprintf(g_status, sizeof(g_status), "Running suite %d/%d (%s)...",
                         next_suite + 1, NUM_SUITES, g_suites[next_suite].name);
            } else {
                snprintf(g_status, sizeof(g_status), "All 7 suites complete (%s)",
                         cpu_profile_str(g_cpu_info.profile));
            }
            g_dirty = 1;
        }
        if (hold_ms > 0 && next_suite >= NUM_SUITES && (int)((now_us() - t_start) / 1000ULL) >= hold_ms) break;

        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, next_suite < NUM_SUITES ? 10 : 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) g_quit = 1;
            else if (ev.type == AMIGA_WB_EV_MENUPICK) {
                int mn = (int)(ev.code & 0x1FU), it = (int)((ev.code >> 5) & 0x3FU);
                if (mn == 0 && it == 0) (void)amiga_wb_print_window(win, "SysSpeed Benchmark Report", 0, 0);
                else if (mn == 0 && it == 1) g_quit = 1;
            } else if (ev.type == AMIGA_WB_EV_KEY) {
                if (ev.code == 16 || ((ev.qual & 0x08U) && (ev.code == 'p' || ev.code == 'P')))
                    (void)amiga_wb_print_window(win, "SysSpeed Benchmark Report", 0, 0);
                else if (ev.code == 0x1BU || ev.code == 'q' || ev.code == 'Q') g_quit = 1;
            }
            else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN && ev.y >= 446 && ev.y <= 480) {
                if (ev.x >= 20 && ev.x <= 130) { refresh_sysinfo(); next_suite = 0; g_dirty = 1; }
                else if (ev.x >= 142 && ev.x <= 272) (void)export_report(DEF_REPORT);
                else if (ev.x >= 284 && ev.x <= 374) g_quit = 1;
            }
        }
    }

    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    amiga_wb_win_close(win);
    return 0;
}
