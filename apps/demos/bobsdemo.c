/* Clean-room Amiga BOBs & Blitter Demo — Native MC68060 ELF32
 *
 * Features:
 *   - Live GPU/Blitter info HUD via amiga_gpu_ctl(0, ...) (PAT-WC / ShadowFB / movntiq badges)
 *   - Classic sweeping Amiga Copper raster bars over a starfield backdrop
 *   - Pre-rendered 28x28 glossy multi-color BOBs (ruby/sapphire/emerald/gold) with specular highlight
 *   - Up to 24 Z-sorted BOBs across 4 animated formations (Lissajous, 3D Sphere, DNA Helix, Swarm)
 *   - Optional blitter trail persistence (75% fade)
 *   - Multitasking-friendly Workbench window event loop (--frames N for automated verification)
 *
 * Controls: Space/Click=Mode  +/-=BOB count  B=Trails  ESC/Q=Quit
 */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define WIN_W       560
#define WIN_H       380
#define HUD_H       34
#define STATUS_Y    354
#define FIELD_H     (STATUS_Y - HUD_H)
#define BOB_SZ      28
#define MAX_BOBS    24
#define NUM_STARS   72

typedef struct bob_state {
    int x, y, z;
    int color_idx;
} bob_state_t;

typedef struct star_pt {
    int x, y;
    int speed;
    uint32_t col;
} star_pt_t;

static uint32_t g_fb[WIN_W * WIN_H];
static uint32_t g_bob_gfx[4][BOB_SZ * BOB_SZ];
static int16_t  g_sin256[256]; /* -1024..+1024 */
static star_pt_t g_stars[NUM_STARS];
static int      g_swarm_x[MAX_BOBS], g_swarm_y[MAX_BOBS];
static int      g_swarm_vx[MAX_BOBS], g_swarm_vy[MAX_BOBS];

static double d_sqrt(double x) {
    if (x <= 0.0) return 0.0;
    double g = x > 1.0 ? x * 0.5 : 1.0;
    for (int i = 0; i < 16; i++) g = 0.5 * (g + x / g);
    return g;
}

static double d_sin(double x) {
    const double PI = 3.14159265358979323846;
    while (x > PI) x -= 2.0 * PI;
    while (x < -PI) x += 2.0 * PI;
    double term = x, sum = x;
    for (int n = 1; n <= 9; n++) {
        term *= -x * x / (double)((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}

static void init_tables(void) {
    const double TWO_PI = 6.28318530717958647692;
    for (int i = 0; i < 256; i++) {
        g_sin256[i] = (int16_t)(d_sin(TWO_PI * (double)i / 256.0) * 1024.0);
    }
    uint32_t rng = 0xC0FFEE11U;
    for (int i = 0; i < NUM_STARS; i++) {
        rng = rng * 1664525U + 1013904223U;
        g_stars[i].x = (int)(rng % WIN_W);
        rng = rng * 1664525U + 1013904223U;
        g_stars[i].y = HUD_H + (int)(rng % FIELD_H);
        g_stars[i].speed = 1 + (i % 3);
        g_stars[i].col = (i % 3 == 0) ? 0xFFFFFFFFU : ((i % 3 == 1) ? 0xFF99B8EEU : 0xFF556888U);
    }
    for (int i = 0; i < MAX_BOBS; i++) {
        rng = rng * 1664525U + 1013904223U;
        g_swarm_x[i] = 40 + (int)(rng % (WIN_W - 80));
        rng = rng * 1664525U + 1013904223U;
        g_swarm_y[i] = HUD_H + 30 + (int)(rng % (FIELD_H - 60));
        g_swarm_vx[i] = (i & 1) ? (2 + (i % 4)) : -(2 + (i % 4));
        g_swarm_vy[i] = (i & 2) ? (2 + ((i + 1) % 3)) : -(2 + ((i + 1) % 3));
    }
}

static void init_bob_sprites(void) {
    /* 4 glossy metallic color themes: ruby, sapphire, emerald, gold */
    static const uint32_t base_rgb[4][3] = {
        { 240,  48,  68 },
        {  52, 152, 250 },
        {  48, 224, 128 },
        { 252, 196,  44 },
    };
    const double R = 12.8;
    const double C = (double)(BOB_SZ - 1) * 0.5;
    for (int t = 0; t < 4; t++) {
        for (int y = 0; y < BOB_SZ; y++) {
            for (int x = 0; x < BOB_SZ; x++) {
                double dx = (double)x - C;
                double dy = (double)y - C;
                double r2 = dx * dx + dy * dy;
                if (r2 > R * R) {
                    g_bob_gfx[t][y * BOB_SZ + x] = 0x00000000U;
                    continue;
                }
                double dz = d_sqrt(R * R - r2);
                double nx = dx / R, ny = dy / R, nz = dz / R;
                double diff = (-0.42 * nx - 0.45 * ny + 0.78 * nz);
                if (diff < 0.0) diff = 0.0;
                double spec = diff * diff * diff * diff * diff * diff;
                double lum = 0.30 + 0.75 * diff;
                uint32_t cr = (uint32_t)(base_rgb[t][0] * lum + 255.0 * spec);
                uint32_t cg = (uint32_t)(base_rgb[t][1] * lum + 255.0 * spec);
                uint32_t cb = (uint32_t)(base_rgb[t][2] * lum + 255.0 * spec);
                if (cr > 255U) cr = 255U;
                if (cg > 255U) cg = 255U;
                if (cb > 255U) cb = 255U;
                /* Subtle rim darken for crisp separation over copper bars */
                if (nz < 0.22) { cr = (cr * 3U) / 5U; cg = (cg * 3U) / 5U; cb = (cb * 3U) / 5U; }
                g_bob_gfx[t][y * BOB_SZ + x] = 0xFF000000U | (cr << 16) | (cg << 8) | cb;
            }
        }
    }
}

static void fill_rect(int x, int y, int w, int h, uint32_t c) {
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if ((unsigned)yy >= WIN_H) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i;
            if ((unsigned)xx < WIN_W) g_fb[yy * WIN_W + xx] = c;
        }
    }
}

static void draw_str(int x, int y, const char *s, uint32_t fg) {
    while (*s && x + 8 <= WIN_W) {
        unsigned char ch = (unsigned char)*s++;
        if (ch < 32 || ch > 126) ch = ' ';
        const uint8_t *g = g_bp_ascii_8x16[ch - 32];
        for (int r = 0; r < 16; r++) {
            int yy = y + r;
            if ((unsigned)yy >= WIN_H) continue;
            uint8_t bits = g[r];
            for (int c = 0; c < 8; c++) {
                if (bits & (0x80U >> c)) g_fb[yy * WIN_W + x + c] = fg;
            }
        }
        x += 8;
    }
}

static void blit_bob(int cx, int cy, int theme) {
    int x0 = cx - BOB_SZ / 2;
    int y0 = cy - BOB_SZ / 2;
    int r0 = (y0 < HUD_H) ? (HUD_H - y0) : 0;
    int r1 = (y0 + BOB_SZ > STATUS_Y) ? (STATUS_Y - y0) : BOB_SZ;
    int c0 = (x0 < 0) ? -x0 : 0;
    int c1 = (x0 + BOB_SZ > WIN_W) ? (WIN_W - x0) : BOB_SZ;
    if (r1 <= r0 || c1 <= c0) return;
    const uint32_t *src = g_bob_gfx[theme & 3];
    for (int j = r0; j < r1; j++) {
        uint32_t *drow = g_fb + (y0 + j) * WIN_W + x0;
        const uint32_t *srow = src + j * BOB_SZ;
        for (int i = c0; i < c1; i++) {
            uint32_t p = srow[i];
            if (p) drow[i] = p;
        }
    }
}

static void draw_copper_bars(int tick) {
    static const uint32_t palettes[4][3] = {
        { 0xFF881828U, 0xFFE84458U, 0xFFFFB0C0U }, /* rose-red */
        { 0xFF184890U, 0xFF3888E8U, 0xFFA8D8FFU }, /* cobalt */
        { 0xFF147048U, 0xFF30C878U, 0xFFB0FFD0U }, /* emerald */
        { 0xFF805010U, 0xFFE8A828U, 0xFFFFEC98U }, /* amber-gold */
    };
    for (int b = 0; b < 4; b++) {
        int ph = (tick * 3 + b * 44) & 255;
        int cy = HUD_H + FIELD_H / 2 + ((int)g_sin256[ph] * (FIELD_H / 2 - 22)) / 1024;
        for (int dy = -11; dy <= 11; dy++) {
            int yy = cy + dy;
            if (yy < HUD_H || yy >= STATUS_Y) continue;
            int ad = abs(dy);
            uint32_t c = (ad <= 2) ? palettes[b][2] : ((ad <= 6) ? palettes[b][1] : palettes[b][0]);
            uint32_t *row = g_fb + yy * WIN_W;
            for (int x = 0; x < WIN_W; x++) row[x] = c;
        }
    }
}

static void fade_playfield_75(void) {
    for (int y = HUD_H; y < STATUS_Y; y++) {
        uint32_t *row = g_fb + y * WIN_W;
        for (int x = 0; x < WIN_W; x++) {
            uint32_t p = row[x];
            uint32_t r = (((p >> 16) & 0xFFU) * 3U) >> 2;
            uint32_t g = (((p >> 8) & 0xFFU) * 3U) >> 2;
            uint32_t b = ((p & 0xFFU) * 3U) >> 2;
            row[x] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }
}

static const char *mode_name(int mode) {
    switch (mode & 3) {
        case 0: return "Lissajous Ribbon";
        case 1: return "3D Sphere";
        case 2: return "DNA Double Helix";
        default: return "Bouncing Swarm";
    }
}

static void render_frame(int tick, int mode, int bob_count, int trails, int frames,
                         const char *gpu_line) {
    if (trails && frames > 0) {
        fade_playfield_75();
    } else {
        fill_rect(0, HUD_H, WIN_W, FIELD_H, 0xFF080D18U);
        for (int i = 0; i < NUM_STARS; i++) {
            g_stars[i].x -= g_stars[i].speed;
            if (g_stars[i].x < 0) g_stars[i].x += WIN_W;
            g_fb[g_stars[i].y * WIN_W + g_stars[i].x] = g_stars[i].col;
        }
        draw_copper_bars(tick);
    }

    /* Compute BOB positions */
    bob_state_t bobs[MAX_BOBS];
    int cx0 = WIN_W / 2;
    int cy0 = HUD_H + FIELD_H / 2;
    for (int i = 0; i < bob_count; i++) {
        bobs[i].color_idx = i & 3;
        if (mode == 0) {
            /* Lissajous Ribbon */
            int ax = (tick * 3 + i * 11) & 255;
            int ay = (tick * 4 + i * 17) & 255;
            int az = (tick * 2 + i * 13) & 255;
            bobs[i].x = cx0 + ((int)g_sin256[ax] * (WIN_W / 2 - 42)) / 1024;
            bobs[i].y = cy0 + ((int)g_sin256[ay] * (FIELD_H / 2 - 34)) / 1024;
            bobs[i].z = g_sin256[az];
        } else if (mode == 1) {
            /* 3D Rotating Sphere Ring */
            int lon = (tick * 3 + i * (256 / (bob_count ? bob_count : 1))) & 255;
            int lat = ((i * 256) / (bob_count ? bob_count : 1) + tick) & 255;
            int ry = (int)g_sin256[lat];
            int rx = (int)g_sin256[(lon + 64) & 255];
            int rz = (int)g_sin256[lon];
            bobs[i].x = cx0 + (rx * 185) / 1024;
            bobs[i].y = cy0 + (ry * 108) / 1024 + (rz * 24) / 1024;
            bobs[i].z = rz;
        } else if (mode == 2) {
            /* Double DNA Helix */
            int strand = i & 1;
            int idx = i >> 1;
            int span = (bob_count + 1) >> 1;
            int px = 48 + (idx * (WIN_W - 96)) / (span > 1 ? span - 1 : 1);
            int ang = (tick * 5 + idx * 24 + (strand ? 128 : 0)) & 255;
            bobs[i].x = px;
            bobs[i].y = cy0 + ((int)g_sin256[ang] * 98) / 1024;
            bobs[i].z = g_sin256[(ang + 64) & 255];
        } else {
            /* Bouncing Swarm */
            g_swarm_x[i] += g_swarm_vx[i];
            g_swarm_y[i] += g_swarm_vy[i];
            if (g_swarm_x[i] < 20 || g_swarm_x[i] > WIN_W - 20) g_swarm_vx[i] = -g_swarm_vx[i];
            if (g_swarm_y[i] < HUD_H + 18 || g_swarm_y[i] > STATUS_Y - 18) g_swarm_vy[i] = -g_swarm_vy[i];
            bobs[i].x = g_swarm_x[i];
            bobs[i].y = g_swarm_y[i];
            bobs[i].z = i * 40;
        }
    }

    /* Z-sort back-to-front (simple insertion sort for N <= 24) */
    for (int i = 1; i < bob_count; i++) {
        bob_state_t key = bobs[i];
        int j = i - 1;
        while (j >= 0 && bobs[j].z > key.z) {
            bobs[j + 1] = bobs[j];
            j--;
        }
        bobs[j + 1] = key;
    }

    for (int i = 0; i < bob_count; i++) blit_bob(bobs[i].x, bobs[i].y, bobs[i].color_idx);

    /* Top HUD bar */
    fill_rect(0, 0, WIN_W, HUD_H, 0xFF142238U);
    fill_rect(0, HUD_H - 2, WIN_W, 2, 0xFF44AAFFU);
    draw_str(10, 9, gpu_line, 0xFF88FFBB);

    /* Bottom status bar */
    fill_rect(0, STATUS_Y, WIN_W, WIN_H - STATUS_Y, 0xFF141C28U);
    fill_rect(0, STATUS_Y, WIN_W, 2, 0xFF3A4E70U);
    char info[96];
    snprintf(info, sizeof(info), "%s | BOBs:%d %s F:%d | Spc +/- B ESC",
             mode_name(mode), bob_count, trails ? "TRL:ON" : "TRL:OFF", frames);
    draw_str(8, STATUS_Y + 6, info, 0xFFE8EEF8U);
}

int main(int argc, char **argv) {
    int max_frames = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = atoi(argv[++i]);
        }
    }

    init_tables();
    init_bob_sprites();

    amiga_gpu_info_t gi;
    memset(&gi, 0, sizeof(gi));
    int gpu_ok = (amiga_gpu_ctl(0, &gi, 0) == 0);
    const char *gname = (gpu_ok && gi.name[0]) ? gi.name : "UEFI GOP RTG";
    char gpu_line[96];
    snprintf(gpu_line, sizeof(gpu_line), "BOBs: %.26s %uMiB %s%s%s",
             gname, gi.vram_mb,
             (gi.caps & (1U << 0)) ? "[PAT-WC]" : "",
             (gi.caps & (1U << 8)) ? "[ShadowFB]" : "",
             (gi.caps & (1U << 9)) ? "[NT]" : "");

    int win = amiga_wb_win_open("Amiga BOBs & Blitter Demo", WIN_W, WIN_H, 0);
    if (win < 0) {
        fprintf(stderr, "[BOBSDEMO] amiga_wb_win_open failed (%d)\n", win);
        return 1;
    }

    int mode = 0, bob_count = 16, trails = 0, quit = 0, tick = 0, frames = 0;
    render_frame(tick, mode, bob_count, trails, frames, gpu_line);
    amiga_wb_win_blit(win, g_fb, WIN_W, WIN_H);

    while (!quit) {
        amiga_wb_event_t ev;
        int rc = amiga_wb_win_poll_event(win, &ev, 33);
        if (rc < 0) break;
        while (rc > 0) {
            if (ev.type == AMIGA_WB_EV_CLOSE) { quit = 1; break; }
            if (ev.type == AMIGA_WB_EV_KEY) {
                uint32_t k = ev.code & 0xFFU;
                if (k == 27U || k == 'q' || k == 'Q') { quit = 1; break; }
                else if (k == ' ') mode = (mode + 1) & 3;
                else if (k == '+' || k == '=') { if (bob_count < MAX_BOBS) bob_count++; }
                else if (k == '-' || k == '_') { if (bob_count > 4) bob_count--; }
                else if (k == 'b' || k == 'B') trails = !trails;
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                mode = (mode + 1) & 3;
            }
            rc = amiga_wb_win_poll_event(win, &ev, 0);
        }
        if (quit) break;

        tick++;
        frames++;
        render_frame(tick, mode, bob_count, trails, frames, gpu_line);
        amiga_wb_win_blit(win, g_fb, WIN_W, WIN_H);
        if (max_frames > 0 && frames >= max_frames) break;
    }

    amiga_wb_win_close(win);
    printf("BOBSDEMO_OK frames=%d bobs=%d gpu=%s\n", frames, bob_count, gname);
    fflush(stdout);
    return 0;
}
