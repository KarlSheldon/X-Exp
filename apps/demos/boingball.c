/* Clean-room Amiga Boing Ball Demo (1984 Tribute) — Native MC68060 ELF32
 *
 * Features:
 *   - Iconic 1984 perspective purple/magenta grid on light grey backdrop
 *   - Precomputed 3D sphere lookup table (R=54, 16 deg axial tilt, zero trig/sqrt per frame)
 *   - Crisp red/white checkerboard shading with live axial rotation reversing on wall bounces
 *   - Semi-transparent drop shadow composited onto the grid
 *   - Gravity + elastic bounce physics with damped 110 Hz "BOING!" S16LE sound via amiga_audio_ctl
 *   - Multitasking-friendly Workbench window event loop (--frames N for automated verification)
 *
 * Controls: Space=Pause  S=Sound On/Off  +/-=Speed  Click=Kick  ESC/Q=Quit
 */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <amigaos68k/amiga_lvo.h>
#include "bp_font_cp437.h"

#define WIN_W       480
#define WIN_H       360
#define STATUS_Y    336
#define BALL_R      54
#define BALL_D      (BALL_R * 2 + 1)
#define FLOOR_Y     252
#define MIN_X       (BALL_R + 36)
#define MAX_X       (WIN_W - BALL_R - 36)
#define MIN_Y       (BALL_R + 18)

#define BOING_RATE  11025U
#define BOING_SAMPS 992U   /* ~90 ms damped 110 Hz thump */

#define COL_BG_GREY   0xFFA8A8A8U
#define COL_GRID      0xFFA820A8U
#define COL_GRID_DARK 0xFF7D167DU
#define COL_FLOOR_BG  0xFF949494U
#define COL_STATUS_BG 0xFF1E2430U
#define COL_STATUS_LN 0xFF42506BU
#define COL_TEXT      0xFFE8EEF8U
#define COL_ACCENT    0xFFFF6666U
#define COL_GREEN     0xFF66EE88U

typedef struct sphere_px {
    uint8_t inside;
    uint8_t u;      /* longitude angle 0..255 */
    uint8_t v_band; /* latitude band 0..7 */
    uint8_t shade;  /* lighting intensity 0..255 */
} sphere_px_t;

static uint32_t    g_bg[WIN_W * WIN_H];
static uint32_t    g_fb[WIN_W * WIN_H];
static sphere_px_t g_lut[BALL_D * BALL_D];
static uint8_t     g_shadow[BALL_D * BALL_D];
static int16_t     g_boing_pcm[BOING_SAMPS];

/* Pure arithmetic math helpers used only once during init (avoids -lm) */
static double d_fabs(double x) { return x < 0.0 ? -x : x; }

static double d_sqrt(double x) {
    if (x <= 0.0) return 0.0;
    double g = x > 1.0 ? x * 0.5 : 1.0;
    for (int i = 0; i < 18; i++) g = 0.5 * (g + x / g);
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

static double d_atan(double z) {
    const double PI2 = 1.57079632679489661923;
    if (z < 0.0) return -d_atan(-z);
    if (z > 1.0) return PI2 - d_atan(1.0 / z);
    /* Rational-reduced Taylor series on [0, 1] */
    if (z > 0.414213562373095) {
        const double PI4 = 0.78539816339744830962;
        return PI4 + d_atan((z - 1.0) / (z + 1.0));
    }
    double z2 = z * z, term = z, sum = z;
    for (int n = 1; n <= 9; n++) {
        term *= -z2;
        sum += term / (double)(2 * n + 1);
    }
    return sum;
}

static double d_atan2(double y, double x) {
    const double PI = 3.14159265358979323846;
    if (x > 0.0) return d_atan(y / x);
    if (x < 0.0 && y >= 0.0) return d_atan(y / x) + PI;
    if (x < 0.0 && y < 0.0) return d_atan(y / x) - PI;
    if (y > 0.0) return PI * 0.5;
    if (y < 0.0) return -PI * 0.5;
    return 0.0;
}

static double d_asin(double z) {
    if (z >= 1.0) return 1.57079632679489661923;
    if (z <= -1.0) return -1.57079632679489661923;
    return d_atan2(z, d_sqrt(1.0 - z * z));
}

/* ==================== Drawing Helpers ==================== */
static void put_px(uint32_t *dst, int x, int y, uint32_t c) {
    if ((unsigned)x < WIN_W && (unsigned)y < WIN_H) dst[y * WIN_W + x] = c;
}

static void fill_rect(uint32_t *dst, int x, int y, int w, int h, uint32_t c) {
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if ((unsigned)yy >= WIN_H) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i;
            if ((unsigned)xx < WIN_W) dst[yy * WIN_W + xx] = c;
        }
    }
}

static void draw_line(uint32_t *dst, int x0, int y0, int x1, int y1, uint32_t c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_px(dst, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_str(uint32_t *dst, int x, int y, const char *s, uint32_t fg) {
    while (*s && x + 8 <= WIN_W) {
        unsigned char ch = (unsigned char)*s++;
        if (ch < 32 || ch > 126) ch = ' ';
        const uint8_t *g = g_bp_ascii_8x16[ch - 32];
        for (int r = 0; r < 16; r++) {
            int yy = y + r;
            if ((unsigned)yy >= WIN_H) continue;
            uint8_t bits = g[r];
            for (int c = 0; c < 8; c++) {
                if (bits & (0x80U >> c)) dst[yy * WIN_W + x + c] = fg;
            }
        }
        x += 8;
    }
}

/* ==================== Init Precomputed Assets ==================== */
static void build_background(void) {
    fill_rect(g_bg, 0, 0, WIN_W, 285, COL_BG_GREY);
    fill_rect(g_bg, 0, 285, WIN_W, STATUS_Y - 285, COL_FLOOR_BG);

    /* Back wall perspective grid */
    int wall_l = 40, wall_r = WIN_W - 40, wall_t = 16, wall_b = 284;
    for (int i = 0; i <= 10; i++) {
        int gx = wall_l + (i * (wall_r - wall_l)) / 10;
        draw_line(g_bg, gx, wall_t, gx, wall_b, COL_GRID);
        /* Receding floor lines fanning out from the back wall */
        int fx = (gx - WIN_W / 2) * 145 / 100 + WIN_W / 2;
        draw_line(g_bg, gx, wall_b, fx, STATUS_Y - 1, COL_GRID_DARK);
    }
    for (int j = 0; j <= 8; j++) {
        int gy = wall_t + (j * (wall_b - wall_t)) / 8;
        draw_line(g_bg, wall_l, gy, wall_r, gy, COL_GRID);
    }
    /* Floor depth lines (nonlinear spacing for true perspective) */
    static const int floor_ys[4] = { 292, 302, 314, 329 };
    for (int k = 0; k < 4; k++) {
        int fy = floor_ys[k];
        int half_w = ((wall_r - wall_l) / 2) + ((fy - wall_b) * 90) / (STATUS_Y - wall_b);
        int lx = WIN_W / 2 - half_w;
        int rx = WIN_W / 2 + half_w;
        draw_line(g_bg, lx < 0 ? 0 : lx, fy, rx >= WIN_W ? WIN_W - 1 : rx, fy, COL_GRID_DARK);
    }
    /* Crisp outer frame shadow on status separator */
    fill_rect(g_bg, 0, STATUS_Y, WIN_W, WIN_H - STATUS_Y, COL_STATUS_BG);
    fill_rect(g_bg, 0, STATUS_Y, WIN_W, 2, COL_STATUS_LN);
}

static void build_sphere_lut(void) {
    const double PI = 3.14159265358979323846;
    const double sin16 = 0.2756373558;
    const double cos16 = 0.9612616959;
    /* Directional light from upper-left-front */
    const double lx = -0.38, ly = -0.42, lz = 0.824;

    for (int dy = -BALL_R; dy <= BALL_R; dy++) {
        for (int dx = -BALL_R; dx <= BALL_R; dx++) {
            int idx = (dy + BALL_R) * BALL_D + (dx + BALL_R);
            double r2 = (double)(dx * dx + dy * dy);
            double R2 = (double)(BALL_R * BALL_R);
            if (r2 > R2) {
                g_lut[idx].inside = 0;
                g_shadow[idx] = 0;
                continue;
            }
            double dz = d_sqrt(R2 - r2);
            double nx = (double)dx / (double)BALL_R;
            double ny = (double)dy / (double)BALL_R;
            double nz = dz / (double)BALL_R;

            /* Soft elliptical drop shadow mask */
            double s = 1.0 - (r2 / R2);
            int alpha = (int)(s * 130.0);
            if (alpha > 110) alpha = 110;
            g_shadow[idx] = (uint8_t)alpha;

            /* Axial tilt ~16 degrees in the XY plane */
            double tx = nx * cos16 - ny * sin16;
            double ty = nx * sin16 + ny * cos16;
            double tz = nz;

            double lat = d_asin(ty);                /* -PI/2 .. +PI/2 */
            double lon = d_atan2(tx, tz);           /* -PI .. +PI */
            int u = (int)(((lon + PI) / (2.0 * PI)) * 256.0) & 255;
            int v = (int)(((lat + PI * 0.5) / PI) * 8.0);
            if (v < 0) v = 0;
            if (v > 7) v = 7;

            /* Subtle Lambert + ambient shading so red/white stays iconic & vivid */
            double diff = nx * lx + ny * ly + nz * lz;
            if (diff < 0.0) diff = 0.0;
            double spec = diff * diff * diff * diff * diff;
            double lum = 0.60 + 0.40 * diff + 0.20 * spec;
            if (lum > 1.0) lum = 1.0;

            g_lut[idx].inside = 1;
            g_lut[idx].u = (uint8_t)u;
            g_lut[idx].v_band = (uint8_t)v;
            g_lut[idx].shade = (uint8_t)(lum * 255.0);
        }
    }
    (void)d_fabs;
}

static void build_boing_sound(void) {
    const double TWO_PI = 6.28318530717958647692;
    double phase = 0.0;
    for (uint32_t i = 0; i < BOING_SAMPS; i++) {
        double t = (double)i / (double)BOING_SAMPS;
        double freq = 110.0 + 55.0 * (1.0 - t) * (1.0 - t);
        double env = (1.0 - t) * (1.0 - t);
        phase += TWO_PI * freq / (double)BOING_RATE;
        double s = d_sin(phase) * env * 14000.0;
        g_boing_pcm[i] = (int16_t)s;
    }
}

static inline uint32_t shade_rgb(uint32_t r, uint32_t g, uint32_t b, uint32_t sh) {
    return 0xFF000000U | (((r * sh) >> 8) << 16) | (((g * sh) >> 8) << 8) | ((b * sh) >> 8);
}

static void render_frame(int cx, int cy, int rot_u, int frames, int bounces,
                         int paused, int sound_on, int speed) {
    memcpy(g_fb, g_bg, sizeof(g_fb));

    /* 1. Soft semi-transparent drop shadow offset (+18, +10) */
    int scx = cx + 18, scy = cy + 10;
    for (int dy = -BALL_R; dy <= BALL_R; dy++) {
        int yy = scy + dy;
        if ((unsigned)yy >= STATUS_Y) continue;
        int row = (dy + BALL_R) * BALL_D;
        uint32_t *drow = g_fb + yy * WIN_W;
        for (int dx = -BALL_R; dx <= BALL_R; dx++) {
            uint8_t sa = g_shadow[row + dx + BALL_R];
            if (!sa) continue;
            int xx = scx + dx;
            if ((unsigned)xx >= WIN_W) continue;
            uint32_t bg = drow[xx];
            uint32_t inv = 255U - sa;
            uint32_t r = (((bg >> 16) & 0xFFU) * inv) >> 8;
            uint32_t g = (((bg >> 8) & 0xFFU) * inv) >> 8;
            uint32_t b = ((bg & 0xFFU) * inv) >> 8;
            drow[xx] = 0xFF000000U | (r << 16) | (g << 8) | b;
        }
    }

    /* 2. Classic rotated 3D red/white checkerboard Boing Ball */
    for (int dy = -BALL_R; dy <= BALL_R; dy++) {
        int yy = cy + dy;
        if ((unsigned)yy >= STATUS_Y) continue;
        int row = (dy + BALL_R) * BALL_D;
        uint32_t *drow = g_fb + yy * WIN_W;
        for (int dx = -BALL_R; dx <= BALL_R; dx++) {
            const sphere_px_t *sp = &g_lut[row + dx + BALL_R];
            if (!sp->inside) continue;
            int xx = cx + dx;
            if ((unsigned)xx >= WIN_W) continue;
            uint32_t u = (uint32_t)(sp->u + rot_u) & 255U;
            uint32_t chk = ((u >> 5) ^ sp->v_band) & 1U;
            if (chk) drow[xx] = shade_rgb(228U, 28U, 28U, sp->shade);
            else     drow[xx] = shade_rgb(248U, 248U, 248U, sp->shade);
        }
    }

    /* 3. Compact status strip */
    char info[96];
    snprintf(info, sizeof(info), "F:%d B:%d %s %dx | Space:Pause S:Snd +/-:Spd ESC",
             frames, bounces, sound_on ? "SND:ON" : "SND:OFF", speed);
    draw_str(g_fb, 8, STATUS_Y + 4, info, paused ? COL_ACCENT : COL_TEXT);
}

int main(int argc, char **argv) {
    int max_frames = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = atoi(argv[++i]);
        }
    }

    build_background();
    build_sphere_lut();
    build_boing_sound();

    int win = amiga_wb_win_open("Amiga Boing Ball Demo", WIN_W, WIN_H, 0);
    if (win < 0) {
        fprintf(stderr, "[BOING] amiga_wb_win_open failed (%d)\n", win);
        return 1;
    }

    /* Fixed-point x16 physics for deterministic, smooth 68060 motion */
    int x16 = (WIN_W / 2) * 16;
    int y16 = 96 * 16;
    int vx16 = 52;
    int vy16 = 0;
    const int grav16 = 6;
    int rot_u = 0;
    int spin_dir = 1;
    int speed = 1;
    int paused = 0;
    int sound_on = 1;
    int quit = 0;
    int frames = 0;
    int bounces = 0;

    render_frame(x16 >> 4, y16 >> 4, rot_u, frames, bounces, paused, sound_on, speed);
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
                else if (k == ' ') paused = !paused;
                else if (k == 's' || k == 'S') sound_on = !sound_on;
                else if (k == '+' || k == '=') { if (speed < 4) speed++; }
                else if (k == '-' || k == '_') { if (speed > 1) speed--; }
            } else if (ev.type == AMIGA_WB_EV_MOUSE_DOWN) {
                /* Interactive kick toward click horizontal direction */
                vx16 = (ev.x >= (x16 >> 4)) ? 68 : -68;
                vy16 = -96;
                spin_dir = vx16 > 0 ? 1 : -1;
            }
            rc = amiga_wb_win_poll_event(win, &ev, 0);
        }
        if (quit) break;

        if (!paused) {
            for (int step = 0; step < speed; step++) {
                int bounced = 0;
                x16 += vx16;
                if ((x16 >> 4) <= MIN_X) {
                    x16 = MIN_X << 4;
                    vx16 = -vx16;
                    spin_dir = 1;
                    bounced = 1;
                } else if ((x16 >> 4) >= MAX_X) {
                    x16 = MAX_X << 4;
                    vx16 = -vx16;
                    spin_dir = -1;
                    bounced = 1;
                }

                vy16 += grav16;
                y16 += vy16;
                if ((y16 >> 4) >= FLOOR_Y) {
                    y16 = FLOOR_Y << 4;
                    vy16 = -114;
                    bounced = 1;
                } else if ((y16 >> 4) < MIN_Y) {
                    y16 = MIN_Y << 4;
                    vy16 = -vy16;
                }

                rot_u = (rot_u + spin_dir * 6) & 255;
                if (bounced) {
                    bounces++;
                    if (sound_on) {
                        (void)amiga_audio_ctl(0, g_boing_pcm, sizeof(g_boing_pcm), BOING_RATE);
                    }
                }
            }
            frames++;
            render_frame(x16 >> 4, y16 >> 4, rot_u, frames, bounces, paused, sound_on, speed);
            amiga_wb_win_blit(win, g_fb, WIN_W, WIN_H);
            if (max_frames > 0 && frames >= max_frames) break;
        }
    }

    amiga_wb_win_close(win);
    printf("BOINGBALL_OK frames=%d bounces=%d\n", frames, bounces);
    fflush(stdout);
    return 0;
}
