/* Clean-room AmiDock 1.0 — macOS-style floating application dock & dockies
 * for AmigaOS68k Workbench 3.2 (native MC68060 ELF).
 *
 * Features:
 *   - Borderless positioned capsule window (bottom or top of 1024x768 screen)
 *   - Procedural 40x40 GlowIcon-style app tiles with hover magnification (40->52px)
 *     and floating tooltip label
 *   - Live dockies: CPU load/profile (PV_CPUCTL), Memory bar, Clock (HH:MM), Trashcan
 *   - Persistent ENVARC:Sys/amidock.prefs (/sys/Prefs/Env-Archive/Sys/amidock.prefs)
 *   - ARexx port AMIDOCK (AMIDOCK.1): PING, STATUS, POSITION, ADD, REMOVE, LAUNCH,
 *     HOVER, SAVE, QUIT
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

#define DOCK_W       740
#define DOCK_H       76
#define DOCK_X       142
#define DOCK_Y_BOT   686
#define DOCK_Y_TOP   22
#define MAX_ITEMS    12
#define PREFS_PATH   "/sys/Prefs/Env-Archive/Sys/amidock.prefs"

typedef struct dock_item {
    char     name[24];
    char     path[128];
    uint32_t col_top;
    uint32_t col_bot;
    uint32_t glyph_kind; /* 0..7 procedural icon art, 8=generic */
} dock_item_t;

static dock_item_t g_items[MAX_ITEMS];
static int         g_item_cnt = 0;
static int         g_pos_top  = 0; /* 0=BOTTOM, 1=TOP */
static int         g_magnify  = 1;
static int         g_autohide = 0;
static int         g_hover    = -1;
static int         g_quit     = 0;
static int         g_win      = -1;
static uint32_t    g_fb[DOCK_W * DOCK_H];

static uint32_t g_prev_cyc = 0;
static uint32_t g_prev_ins = 0;
static int      g_cpu_pct  = 18;
static int      g_mem_pct  = 24;
static char     g_cpu_lbl[8] = "060";
static uint32_t g_last_sample_ms = 0;
static char     g_status_note[64] = "";

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL);
}

static void init_default_items(void) {
    static const struct {
        const char *name;
        const char *path;
        uint32_t    ct, cb, gk;
    } defs[8] = {
        { "Shell",     "SYS:System/Shell",      0xFF2D3748U, 0xFF111827U, 0 },
        { "Web",       "SYS:Tools/AmigaWeb",    0xFF38BDF8U, 0xFF0369A1U, 1 },
        { "MultiView", "SYS:Utilities/MultiView",0xFFA78BFAU, 0xFF5B21B6U, 2 },
        { "TextEdit",  "SYS:Tools/TextEdit",    0xFFFBBF24U, 0xFFD97706U, 3 },
        { "BP7 IDE",   "SYS:Development/BP7IDE",0xFF60A5FAU, 0xFF1D4ED8U, 4 },
        { "SysSpeed",  "SYS:Tools/SysSpeed",    0xFF34D399U, 0xFF047857U, 5 },
        { "Prefs",     "SYS:Prefs",             0xFF94A3B8U, 0xFF334155U, 6 },
        { "Calc",      "SYS:Tools/Calculator",  0xFFFB7185U, 0xFFBE123CU, 7 },
    };
    g_item_cnt = 0;
    for (int i = 0; i < 8; i++) {
        strncpy(g_items[i].name, defs[i].name, 23); g_items[i].name[23] = 0;
        strncpy(g_items[i].path, defs[i].path, 127); g_items[i].path[127] = 0;
        g_items[i].col_top = defs[i].ct;
        g_items[i].col_bot = defs[i].cb;
        g_items[i].glyph_kind = defs[i].gk;
        g_item_cnt++;
    }
}

static void trim_crlf(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = 0;
    }
}

static int str_ieq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static int add_item(const char *name, const char *path) {
    if (!name || !name[0] || !path || !path[0]) return -1;
    for (int i = 0; i < g_item_cnt; i++) {
        if (str_ieq(g_items[i].name, name)) {
            strncpy(g_items[i].path, path, 127);
            g_items[i].path[127] = 0;
            return i;
        }
    }
    if (g_item_cnt >= MAX_ITEMS) return -1;
    int idx = g_item_cnt++;
    strncpy(g_items[idx].name, name, 23); g_items[idx].name[23] = 0;
    strncpy(g_items[idx].path, path, 127); g_items[idx].path[127] = 0;
    g_items[idx].col_top = 0xFF818CF8U;
    g_items[idx].col_bot = 0xFF4338CAU;
    g_items[idx].glyph_kind = 8;
    return idx;
}

static int remove_item(const char *name) {
    for (int i = 0; i < g_item_cnt; i++) {
        if (str_ieq(g_items[i].name, name)) {
            for (int j = i; j < g_item_cnt - 1; j++) g_items[j] = g_items[j + 1];
            g_item_cnt--;
            if (g_hover >= g_item_cnt) g_hover = -1;
            return 0;
        }
    }
    return -1;
}

static void prefs_load(void) {
    FILE *fp = fopen(PREFS_PATH, "r");
    if (!fp) return;
    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        trim_crlf(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        if (strncmp(line, "POSITION=", 9) == 0) {
            g_pos_top = str_ieq(line + 9, "TOP") ? 1 : 0;
        } else if (strncmp(line, "MAGNIFY=", 8) == 0) {
            g_magnify = atoi(line + 8) ? 1 : 0;
        } else if (strncmp(line, "AUTOHIDE=", 9) == 0) {
            g_autohide = atoi(line + 9) ? 1 : 0;
        } else if (strncmp(line, "ADD=", 4) == 0) {
            char *sep = strchr(line + 4, '|');
            if (sep) { *sep = 0; (void)add_item(line + 4, sep + 1); }
        }
    }
    fclose(fp);
}

static int prefs_save(void) {
    FILE *fp = fopen(PREFS_PATH, "w");
    if (!fp) return -1;
    fprintf(fp, "# AmiDock 1.0 Preferences\n");
    fprintf(fp, "POSITION=%s\n", g_pos_top ? "TOP" : "BOTTOM");
    fprintf(fp, "MAGNIFY=%d\n", g_magnify);
    fprintf(fp, "AUTOHIDE=%d\n", g_autohide);
    fprintf(fp, "ITEMS=");
    for (int i = 0; i < g_item_cnt; i++) {
        fprintf(fp, "%s%s", i ? "," : "", g_items[i].name);
    }
    fprintf(fp, "\n");
    for (int i = 8; i < g_item_cnt; i++) {
        fprintf(fp, "ADD=%s|%s\n", g_items[i].name, g_items[i].path);
    }
    fclose(fp);
    return 0;
}

/* ==================== Pixel / Text Drawing Helpers ==================== */
static inline uint32_t blend_px(uint32_t dst, uint32_t src, uint32_t a) {
    uint32_t inv = 256U - a;
    uint32_t sr = (src >> 16) & 255U, sg = (src >> 8) & 255U, sb = src & 255U;
    uint32_t dr = (dst >> 16) & 255U, dg = (dst >> 8) & 255U, db = dst & 255U;
    uint32_t rr = (sr * a + dr * inv) >> 8;
    uint32_t rg = (sg * a + dg * inv) >> 8;
    uint32_t rb = (sb * a + db * inv) >> 8;
    return 0xFF000000U | (rr << 16) | (rg << 8) | rb;
}

static inline uint32_t lerp_col(uint32_t c0, uint32_t c1, int t, int max_t) {
    if (max_t <= 0) return c0;
    if (t < 0) t = 0;
    if (t > max_t) t = max_t;
    uint32_t r0 = (c0 >> 16) & 255U, g0 = (c0 >> 8) & 255U, b0 = c0 & 255U;
    uint32_t r1 = (c1 >> 16) & 255U, g1 = (c1 >> 8) & 255U, b1 = c1 & 255U;
    uint32_t rr = r0 + (uint32_t)(((int)r1 - (int)r0) * t / max_t);
    uint32_t rg = g0 + (uint32_t)(((int)g1 - (int)g0) * t / max_t);
    uint32_t rb = b0 + (uint32_t)(((int)b1 - (int)b0) * t / max_t);
    return 0xFF000000U | (rr << 16) | (rg << 8) | rb;
}

static void put_px(int x, int y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < DOCK_W && y < DOCK_H) g_fb[y * DOCK_W + x] = c;
}

static void fill_rect(int x, int y, int w, int h, uint32_t c) {
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= DOCK_H) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i;
            if (xx >= 0 && xx < DOCK_W) g_fb[yy * DOCK_W + xx] = c;
        }
    }
}

static int inside_rrect(int px, int py, int x, int y, int w, int h, int r) {
    if (px < x || py < y || px >= x + w || py >= y + h) return 0;
    int cx = -1, cy = -1;
    if (px < x + r) cx = x + r;
    else if (px >= x + w - r) cx = x + w - r - 1;
    if (py < y + r) cy = y + r;
    else if (py >= y + h - r) cy = y + h - r - 1;
    if (cx >= 0 && cy >= 0) {
        int dx = px - cx, dy = py - cy;
        if (dx * dx + dy * dy > r * r) return 0;
    }
    return 1;
}

static void fill_rrect_grad(int x, int y, int w, int h, int r, uint32_t ct, uint32_t cb) {
    for (int py = y; py < y + h; py++) {
        if (py < 0 || py >= DOCK_H) continue;
        uint32_t col = lerp_col(ct, cb, py - y, h > 1 ? h - 1 : 1);
        int dy = 0;
        if (py < y + r) dy = (y + r) - py;
        else if (py >= y + h - r) dy = py - (y + h - r - 1);
        int inset = 0;
        while (inset < r && (r - inset) * (r - inset) + dy * dy > r * r) inset++;
        int x0 = x + inset, x1 = x + w - inset;
        if (x0 < 0) x0 = 0;
        if (x1 > DOCK_W) x1 = DOCK_W;
        for (int px = x0; px < x1; px++) g_fb[py * DOCK_W + px] = col;
    }
}

static void stroke_rrect(int x, int y, int w, int h, int r, uint32_t col) {
    for (int py = y; py < y + h; py++) {
        if (py < 0 || py >= DOCK_H) continue;
        int dy = 0;
        if (py < y + r) dy = (y + r) - py;
        else if (py >= y + h - r) dy = py - (y + h - r - 1);
        int inset = 0;
        while (inset < r && (r - inset) * (r - inset) + dy * dy > r * r) inset++;
        int x0 = x + inset, x1 = x + w - inset;
        if (py == y || py == y + h - 1) {
            for (int px = x0; px < x1; px++) put_px(px, py, col);
        } else {
            put_px(x0, py, col);
            put_px(x1 - 1, py, col);
        }
    }
}

static void draw_char(int x, int y, unsigned char ch, uint32_t fg) {
    if (ch < 32 || ch > 126) ch = ' ';
    const uint8_t *g = g_bp_ascii_8x16[ch - 32];
    for (int r = 0; r < 16; r += 2) {
        uint8_t bits = (uint8_t)(g[r] | g[r + 1]);
        for (int c = 0; c < 8; c++) {
            if (bits & (0x80U >> c)) put_px(x + c, y + (r >> 1), fg);
        }
    }
}

static void draw_text(int x, int y, const char *s, uint32_t fg) {
    while (*s && x + 8 < DOCK_W) {
        draw_char(x, y, (unsigned char)*s++, fg);
        x += 7;
    }
}

static void draw_icon_glyph(int x, int y, int sz, uint32_t kind, uint32_t ct, uint32_t cb) {
    int r = sz / 5;
    fill_rrect_grad(x, y, sz, sz, r, ct, cb);
    /* Gloss highlight */
    for (int j = 2; j < sz / 3; j++) {
        for (int i = 3; i < sz - 3; i++) {
            if (inside_rrect(x + i, y + j, x, y, sz, sz, r)) {
                g_fb[(y + j) * DOCK_W + (x + i)] = blend_px(g_fb[(y + j) * DOCK_W + (x + i)], 0xFFFFFFFFU, 50);
            }
        }
    }
    stroke_rrect(x, y, sz, sz, r, 0xFFCBD5E1U);

    int cx = x + sz / 2, cy = y + sz / 2;
    switch (kind) {
        case 0: /* Shell: >_ */
            fill_rect(cx - sz / 4, cy - 1, sz / 6, 2, 0xFF4ADE80U);
            put_px(cx - sz / 4 + 2, cy - 3, 0xFF4ADE80U);
            put_px(cx - sz / 4 + 3, cy - 2, 0xFF4ADE80U);
            put_px(cx - sz / 4 + 2, cy + 2, 0xFF4ADE80U);
            fill_rect(cx + 1, cy + 3, sz / 4, 3, 0xFF4ADE80U);
            break;
        case 1: /* Web: globe rings */
            stroke_rrect(cx - sz / 4, cy - sz / 4, sz / 2, sz / 2, sz / 4, 0xFFFFFFFFU);
            fill_rect(cx - sz / 4, cy, sz / 2, 2, 0xFFE0F2FEU);
            fill_rect(cx - 1, cy - sz / 4, 2, sz / 2, 0xFFE0F2FEU);
            break;
        case 2: /* MultiView: mountain/sun */
            fill_rrect_grad(x + sz / 4, y + sz / 4, sz / 5, sz / 5, sz / 10, 0xFFFEF08AU, 0xFFFACC15U);
            for (int k = 0; k < sz / 3; k++) {
                fill_rect(cx - k, y + sz * 3 / 4 - sz / 3 + k, k * 2, 1, 0xFFEDE9FEU);
            }
            break;
        case 3: /* TextEdit: ruled lines */
            for (int l = 0; l < 4; l++) {
                fill_rect(x + sz / 4, y + sz / 4 + l * (sz / 7), sz / 2, 2, 0xFFFFFFFFU);
            }
            break;
        case 4: /* BP7 IDE: brackets */
            fill_rect(x + sz / 4, y + sz / 4, 3, sz / 2, 0xFFFEF08AU);
            fill_rect(x + sz / 4, y + sz / 4, sz / 5, 3, 0xFFFEF08AU);
            fill_rect(x + sz * 3 / 4 - 3, y + sz / 4, 3, sz / 2, 0xFFFEF08AU);
            fill_rect(x + sz * 3 / 4 - sz / 5, y + sz * 3 / 4 - 3, sz / 5, 3, 0xFFFEF08AU);
            break;
        case 5: /* SysSpeed: gauge arc + needle */
            for (int l = 0; l < 4; l++) {
                int bh = 4 + l * (sz / 10);
                fill_rect(x + sz / 5 + l * (sz / 6), y + sz * 4 / 5 - bh, sz / 8, bh, 0xFFECFDF5U);
            }
            break;
        case 6: /* Prefs: slider bars */
            for (int l = 0; l < 3; l++) {
                int yy = y + sz / 3 + l * (sz / 6);
                fill_rect(x + sz / 5, yy, sz * 3 / 5, 2, 0xFFE2E8F0U);
                fill_rect(x + sz / 4 + l * 6, yy - 2, 5, 6, 0xFF38BDF8U);
            }
            break;
        case 7: /* Calc: 2x2 buttons */
            for (int r0 = 0; r0 < 2; r0++)
                for (int c0 = 0; c0 < 2; c0++)
                    fill_rect(x + sz / 4 + c0 * (sz / 3), y + sz / 4 + r0 * (sz / 3), sz / 4, sz / 4, 0xFFFFE4E6U);
            break;
        default:
            fill_rect(cx - sz / 5, cy - sz / 5, sz * 2 / 5, sz * 2 / 5, 0xFFE0E7FFU);
            break;
    }
}

static void sample_dockies(void) {
    uint32_t t = now_ms();
    if (g_last_sample_ms != 0 && (t - g_last_sample_ms) < 400U) return;
    g_last_sample_ms = t;

    amiga_cpu_info_t ci;
    memset(&ci, 0, sizeof(ci));
    if (amiga_cpu_query(&ci) == 0) {
        if (ci.profile == 68000U || ci.profile == 0U) strcpy(g_cpu_lbl, "000");
        else if (ci.profile == 68010U || ci.profile == 1U) strcpy(g_cpu_lbl, "010");
        else if (ci.profile == 68020U || ci.profile == 2U) strcpy(g_cpu_lbl, "020");
        else if (ci.profile == 68030U || ci.profile == 3U) strcpy(g_cpu_lbl, "030");
        else if (ci.profile == 68040U || ci.profile == 4U) strcpy(g_cpu_lbl, "040");
        else strcpy(g_cpu_lbl, "060");

        uint32_t dc = ci.cycles_lo - g_prev_cyc;
        uint32_t di = ci.insns_lo - g_prev_ins;
        if (g_prev_cyc != 0 && dc > 0) {
            int pct = (int)((di % 100000U) * 100U / (dc < 1000U ? 1000U : (dc % 100000U + 1000U)));
            if (pct < 8) pct = 8;
            if (pct > 96) pct = 96;
            g_cpu_pct = pct;
        }
        g_prev_cyc = ci.cycles_lo;
        g_prev_ins = ci.insns_lo;
    }

    amiga_mem_info_t mi;
    memset(&mi, 0, sizeof(mi));
    if (amiga_mem_query(&mi) == 0 && mi.hmem_total_mib > 0) {
        uint32_t used = mi.hmem_total_mib - mi.hmem_free_mib;
        int pct = (int)(used * 100U / mi.hmem_total_mib);
        if (pct < 4) pct = 4;
        if (pct > 99) pct = 99;
        g_mem_pct = pct;
    }
}

static int item_slot_x(int idx) {
    return 18 + idx * 54;
}

static void render_dock(void) {
    /* Subtle dark translucent glass backdrop matching Workbench teal-slate tone */
    for (int y = 0; y < DOCK_H; y++) {
        uint32_t bg = lerp_col(0xFF0B1220U, 0xFF172554U, y, DOCK_H - 1);
        for (int x = 0; x < DOCK_W; x++) g_fb[y * DOCK_W + x] = bg;
    }
    /* Rounded glass capsule */
    fill_rrect_grad(2, 10, DOCK_W - 4, DOCK_H - 12, 18, 0xFF1E293BU, 0xFF0F172AU);
    /* Top specular band */
    for (int y = 12; y < 28; y++) {
        for (int x = 14; x < DOCK_W - 14; x++) {
            if (inside_rrect(x, y, 2, 10, DOCK_W - 4, DOCK_H - 12, 18)) {
                uint32_t idx = (uint32_t)(y * DOCK_W + x);
                g_fb[idx] = blend_px(g_fb[idx], 0xFF93C5FDU, (uint32_t)(32 - (y - 12)));
            }
        }
    }
    stroke_rrect(2, 10, DOCK_W - 4, DOCK_H - 12, 18, 0xFF60A5FAU);

    /* App tiles (up to 8 visible on main bar) */
    int vis = g_item_cnt < 9 ? g_item_cnt : 9;
    for (int i = 0; i < vis; i++) {
        int is_hov = (i == g_hover);
        int sz = (is_hov && g_magnify) ? 50 : 40;
        int bx = item_slot_x(i) + (40 - sz) / 2;
        int by = g_pos_top ? 22 : (DOCK_H - 12 - sz);
        draw_icon_glyph(bx, by, sz, g_items[i].glyph_kind, g_items[i].col_top, g_items[i].col_bot);
        if (is_hov) {
            /* Active dot + floating tooltip pill */
            fill_rect(bx + sz / 2 - 2, DOCK_H - 7, 4, 3, 0xFF38BDF8U);
            int tw = (int)strlen(g_items[i].name) * 7 + 12;
            int tx = bx + sz / 2 - tw / 2;
            if (tx < 6) tx = 6;
            if (tx + tw > DOCK_W - 6) tx = DOCK_W - 6 - tw;
            fill_rrect_grad(tx, 1, tw, 13, 5, 0xFF334155U, 0xFF0F172AU);
            stroke_rrect(tx, 1, tw, 13, 5, 0xFF93C5FDU);
            draw_text(tx + 6, 4, g_items[i].name, 0xFFF8FAFCU);
        }
    }

    /* Separator before dockies */
    int dx = 516;
    fill_rect(dx, 20, 2, DOCK_H - 30, 0xFF475569U);

    /* Dockie 1: CPU */
    fill_rrect_grad(dx + 10, 22, 46, 40, 8, 0xFF1E293BU, 0xFF090D16U);
    stroke_rrect(dx + 10, 22, 46, 40, 8, 0xFF38BDF8U);
    draw_text(dx + 18, 25, g_cpu_lbl, 0xFF7DD3FCU);
    draw_text(dx + 18, 36, "CPU", 0xFFCBD5E1U);
    fill_rect(dx + 15, 49, 36, 7, 0xFF334155U);
    fill_rect(dx + 15, 49, (36 * g_cpu_pct) / 100, 7, g_cpu_pct > 75 ? 0xFFF87171U : 0xFF34D399U);

    /* Dockie 2: MEM */
    fill_rrect_grad(dx + 62, 22, 46, 40, 8, 0xFF1E293BU, 0xFF090D16U);
    stroke_rrect(dx + 62, 22, 46, 40, 8, 0xFFA78BFAU);
    char mp[8]; snprintf(mp, sizeof(mp), "%2d%%", g_mem_pct);
    draw_text(dx + 72, 25, mp, 0xFFC4B5FDU);
    draw_text(dx + 72, 36, "MEM", 0xFFCBD5E1U);
    fill_rect(dx + 67, 49, 36, 7, 0xFF334155U);
    fill_rect(dx + 67, 49, (36 * g_mem_pct) / 100, 7, 0xFFA78BFAU);

    /* Dockie 3: Clock */
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char clk[16];
    if (tm) snprintf(clk, sizeof(clk), "%02d:%02d", tm->tm_hour, tm->tm_min);
    else strcpy(clk, "12:00");
    fill_rrect_grad(dx + 114, 22, 52, 40, 8, 0xFF1E293BU, 0xFF090D16U);
    stroke_rrect(dx + 114, 22, 52, 40, 8, 0xFFFBBF24U);
    draw_text(dx + 122, 30, clk, 0xFFFEF08AU);
    draw_text(dx + 126, 45, "CLK", 0xFFCBD5E1U);

    /* Dockie 4: Trash */
    fill_rrect_grad(dx + 174, 22, 42, 40, 8, 0xFF1E293BU, 0xFF090D16U);
    stroke_rrect(dx + 174, 22, 42, 40, 8, 0xFF94A3B8U);
    fill_rect(dx + 186, 27, 18, 3, 0xFFE2E8F0U);
    fill_rect(dx + 192, 25, 6, 2, 0xFFE2E8F0U);
    fill_rect(dx + 188, 31, 14, 14, 0xFF64748BU);
    fill_rect(dx + 191, 33, 2, 10, 0xFF1E293BU);
    fill_rect(dx + 197, 33, 2, 10, 0xFF1E293BU);
    draw_text(dx + 181, 49, "TRSH", 0xFFCBD5E1U);

    if (g_status_note[0]) {
        draw_text(20, 2, g_status_note, 0xFFBAE6FDU);
    }
}

static void launch_item(const dock_item_t *it) {
    if (!it) return;
    if (str_ieq(it->name, "Prefs")) {
        (void)amiga_wb_open_drawer("SYS:Prefs");
    } else if (str_ieq(it->name, "Trash")) {
        (void)amiga_wb_open_drawer("SYS:Trashcan");
    } else {
        (void)amiga_wb_open_file(it->path);
    }
}

static void reopen_window(void) {
    if (g_win >= 0) {
        amiga_wb_win_close(g_win);
        g_win = -1;
    }
    long y = g_pos_top ? DOCK_Y_TOP : DOCK_Y_BOT;
    g_win = amiga_wb_win_open_at("AmiDock", DOCK_X, y, DOCK_W, DOCK_H, AMIGA_WB_WIN_BORDERLESS);
    if (g_win >= 0) {
        render_dock();
        amiga_wb_win_blit(g_win, g_fb, DOCK_W, DOCK_H);
    }
}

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
    snprintf(res, rsz, "OK");
    if (str_ieq(verb, "PING")) {
        snprintf(res, rsz, "PONG AMIDOCK 1.0");
    } else if (str_ieq(verb, "STATUS")) {
        snprintf(res, rsz, "POS=%s ITEMS=%d HOVER=%d CPU=%d%% MEM=%d%% MAG=%d",
                 g_pos_top ? "TOP" : "BOTTOM", g_item_cnt, g_hover, g_cpu_pct, g_mem_pct, g_magnify);
    } else if (str_ieq(verb, "POSITION")) {
        if (str_ieq(p, "TOP")) { g_pos_top = 1; if (g_win >= 0) reopen_window(); snprintf(res, rsz, "OK TOP"); }
        else if (str_ieq(p, "BOTTOM")) { g_pos_top = 0; if (g_win >= 0) reopen_window(); snprintf(res, rsz, "OK BOTTOM"); }
        else { snprintf(res, rsz, "ERR TOP|BOTTOM"); rc = 10; }
    } else if (str_ieq(verb, "ADD")) {
        char nm[24]; size_t ni = 0;
        while (*p && *p != ' ' && ni + 1 < sizeof(nm)) nm[ni++] = *p++;
        nm[ni] = 0;
        while (*p == ' ') p++;
        if (add_item(nm, p) >= 0) snprintf(res, rsz, "OK ADDED %s (%d)", nm, g_item_cnt);
        else { snprintf(res, rsz, "ERR ADD failed"); rc = 10; }
    } else if (str_ieq(verb, "REMOVE")) {
        if (remove_item(p) == 0) snprintf(res, rsz, "OK REMOVED %s (%d)", p, g_item_cnt);
        else { snprintf(res, rsz, "ERR not found"); rc = 5; }
    } else if (str_ieq(verb, "HOVER")) {
        g_hover = atoi(p);
        if (g_hover < -1 || g_hover >= g_item_cnt) g_hover = -1;
        snprintf(res, rsz, "OK HOVER=%d", g_hover);
    } else if (str_ieq(verb, "LAUNCH")) {
        int found = 0;
        for (int i = 0; i < g_item_cnt; i++) {
            if (str_ieq(g_items[i].name, p)) { launch_item(&g_items[i]); found = 1; break; }
        }
        if (found) snprintf(res, rsz, "OK LAUNCH %s", p);
        else { snprintf(res, rsz, "ERR unknown item"); rc = 5; }
    } else if (str_ieq(verb, "SAVE")) {
        rc = (prefs_save() == 0) ? 0 : 10;
        snprintf(res, rsz, rc == 0 ? "OK SAVED" : "ERR SAVE");
    } else if (str_ieq(verb, "QUIT")) {
        snprintf(res, rsz, "OK BYE");
        g_quit = 1;
    } else {
        snprintf(res, rsz, "ERR unknown: %s", verb);
        rc = 10;
    }
    return rc;
}

static void handle_rexx(int rx_h) {
    if (rx_h < 0) return;
    char cmd[256];
    int mid = amiga_rexx_port_poll(rx_h, cmd, sizeof(cmd));
    if (mid <= 0) return;
    char res[192];
    int rc = exec_rexx_cmd(cmd, res, sizeof(res));
    amiga_rexx_port_reply(rx_h, mid, rc, res);
}

static int run_selftest(void) {
    static const char *const cmds[] = {
        "PING",
        "STATUS",
        "HOVER 2",
        "POSITION TOP",
        "POSITION BOTTOM",
        "ADD TestApp SYS:Tools/Calculator",
        "REMOVE TestApp",
        "SAVE",
    };
    char res[192];
    int fails = 0;
    for (int i = 0; i < (int)(sizeof(cmds) / sizeof(cmds[0])); i++) {
        int rc = exec_rexx_cmd(cmds[i], res, sizeof(res));
        printf("  [SELFTEST] %-34s -> rc=%d %s\n", cmds[i], rc, res);
        if (rc != 0) fails++;
    }
    if (fails == 0) {
        puts("[AMIDOCK-SELFTEST] PASS");
        return 0;
    }
    printf("[AMIDOCK-SELFTEST] FAIL (%d)\n", fails);
    return 1;
}

int main(int argc, char **argv) {
    int headless = 0, selftest = 0, demo_ms = 0;
    init_default_items();
    prefs_load();
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--headless") == 0 || strcmp(argv[i], "--once") == 0) headless = 1;
        else if (strcmp(argv[i], "--selftest") == 0) selftest = 1;
        else if ((strcmp(argv[i], "--demo-ms") == 0 || strcmp(argv[i], "--hold-ms") == 0) && i + 1 < argc) demo_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--hover") == 0 && i + 1 < argc) g_hover = atoi(argv[++i]);
        else if (strcmp(argv[i], "--position") == 0 && i + 1 < argc) g_pos_top = str_ieq(argv[++i], "TOP");
    }

    sample_dockies();
    if (selftest) return run_selftest();
    if (headless) {
        printf("[AMIDOCK] pos=%s items=%d cpu=%d%% (%s) mem=%d%% magnify=%d\n",
               g_pos_top ? "TOP" : "BOTTOM", g_item_cnt, g_cpu_pct, g_cpu_lbl, g_mem_pct, g_magnify);
        return 0;
    }

    char rx_name[32]; rx_name[0] = 0;
    int rx_h = amiga_rexx_port_open("AMIDOCK", rx_name, sizeof(rx_name));
    if (rx_h >= 0) {
        printf("[AMIDOCK-AREXX] port='%s'\n", rx_name);
        fflush(stdout);
    }
    long y = g_pos_top ? DOCK_Y_TOP : DOCK_Y_BOT;
    g_win = amiga_wb_win_open_at("AmiDock", DOCK_X, y, DOCK_W, DOCK_H, AMIGA_WB_WIN_BORDERLESS);
    if (g_win < 0) {
        fprintf(stderr, "[AMIDOCK-ERR] amiga_wb_win_open_at failed (%d)\n", g_win);
        if (rx_h >= 0) amiga_rexx_port_close(rx_h);
        return 1;
    }
    render_dock();
    amiga_wb_win_blit(g_win, g_fb, DOCK_W, DOCK_H);
    printf("[AMIDOCK-READY] port='%s' items=%d pos=%s\n",
           rx_name[0] ? rx_name : "none", g_item_cnt, g_pos_top ? "TOP" : "BOTTOM");
    fflush(stdout);

    uint32_t start = now_ms();
    int dirty = 0;
    uint32_t last_draw = start;
    while (!g_quit) {
        handle_rexx(rx_h);
        sample_dockies();
        uint32_t t = now_ms();
        if (demo_ms > 0 && (int)(t - start) >= demo_ms) break;
        if (dirty || (t - last_draw) >= 500U) {
            render_dock();
            amiga_wb_win_blit(g_win, g_fb, DOCK_W, DOCK_H);
            last_draw = t;
            dirty = 0;
        }
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(g_win, &ev, 50) > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) {
                g_quit = 1;
            } else if (ev.type == AMIGA_WB_EV_KEY && (ev.code == 0x1BU || ev.code == 'q' || ev.code == 'Q')) {
                g_quit = 1;
            } else if (ev.type == AMIGA_WB_EV_MOUSE_MOVE) {
                int nh = -1;
                int vis = g_item_cnt < 9 ? g_item_cnt : 9;
                for (int i = 0; i < vis; i++) {
                    int sx = item_slot_x(i);
                    if (ev.x >= sx && ev.x < sx + 44) { nh = i; break; }
                }
                if (nh != g_hover) { g_hover = nh; dirty = 1; }
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                int vis = g_item_cnt < 9 ? g_item_cnt : 9;
                for (int i = 0; i < vis; i++) {
                    int sx = item_slot_x(i);
                    if (ev.x >= sx && ev.x < sx + 44) { launch_item(&g_items[i]); break; }
                }
                if (ev.x >= 690 && ev.x < 734) (void)amiga_wb_open_drawer("SYS:Trashcan");
                else if (ev.x >= 526 && ev.x < 572) {
                    snprintf(g_status_note, sizeof(g_status_note), "CPU %s %d%%", g_cpu_lbl, g_cpu_pct);
                    dirty = 1;
                }
            }
        }
    }

    if (rx_h >= 0) amiga_rexx_port_close(rx_h);
    if (g_win >= 0) amiga_wb_win_close(g_win);
    return 0;
}
