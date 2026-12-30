/* Pascal SDK 2D, Vector & 3D Graphics Engines (Wave 2)
 * Portable MC68060 C11 implementation (zero 64-bit integer div/mod).
 * Uses native 68060 FPU math via bp7_sin/bp7_cos/bp7_sqrt from bp7_rtl.h. */
#include "bp7_sdk_common.h"

/* ==================== 2D Primitives Engine ==================== */
static void g2d_plot(uint32_t *d, int32_t dw, int32_t dh, int32_t x, int32_t y, uint32_t col) {
    if (x >= 0 && x < dw && y >= 0 && y < dh) {
        d[(uint32_t)y * (uint32_t)dw + (uint32_t)x] = col;
    }
}

static void g2d_blend(uint32_t *d, int32_t dw, int32_t dh, int32_t x, int32_t y, uint32_t col, uint32_t alpha) {
    if (x < 0 || x >= dw || y < 0 || y >= dh || alpha == 0U) return;
    if (alpha > 255U) alpha = 255U;
    uint32_t *p = &d[(uint32_t)y * (uint32_t)dw + (uint32_t)x];
    *p = bp7sdk_lerp_argb(*p, col, alpha);
}

void bp7_g2d_line_aa(uint32_t buf_ptr, int32_t dw, int32_t dh,
                     int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t col) {
    if (!buf_ptr || dw <= 0 || dh <= 0) return;
    uint32_t *d = (uint32_t *)(uintptr_t)buf_ptr;
    int32_t steep = (int32_t)bp7sdk_abs_i32(y1 - y0) > (int32_t)bp7sdk_abs_i32(x1 - x0);
    if (steep) { int32_t t = x0; x0 = y0; y0 = t; t = x1; x1 = y1; y1 = t; }
    if (x0 > x1) { int32_t t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    int32_t dx = x1 - x0, dy = y1 - y0;
    if (dx == 0) {
        if (steep) g2d_plot(d, dw, dh, y0, x0, col);
        else g2d_plot(d, dw, dh, x0, y0, col);
        return;
    }
    int32_t grad = (dy * 65536) / dx;
    int32_t iy = y0 * 65536;
    for (int32_t x = x0; x <= x1; x++, iy += grad) {
        int32_t yi = iy >> 16;
        uint32_t f = (uint32_t)((iy >> 8) & 0xFF);
        if (steep) {
            g2d_blend(d, dw, dh, yi, x, col, 255U - f);
            g2d_blend(d, dw, dh, yi + 1, x, col, f);
        } else {
            g2d_blend(d, dw, dh, x, yi, col, 255U - f);
            g2d_blend(d, dw, dh, x, yi + 1, col, f);
        }
    }
}

void bp7_g2d_circle(uint32_t buf_ptr, int32_t dw, int32_t dh,
                    int32_t cx, int32_t cy, int32_t rad, uint32_t col, int32_t filled) {
    if (!buf_ptr || dw <= 0 || dh <= 0 || rad <= 0) return;
    uint32_t *d = (uint32_t *)(uintptr_t)buf_ptr;
    int32_t r2 = rad * rad;
    if (filled) {
        for (int32_t dy = -rad; dy <= rad; dy++) {
            int32_t y = cy + dy;
            if (y < 0 || y >= dh) continue;
            int32_t x = 0;
            while ((x + 1) * (x + 1) + dy * dy <= r2) x++;
            int32_t x0 = cx - x; if (x0 < 0) x0 = 0;
            int32_t x1 = cx + x; if (x1 >= dw) x1 = dw - 1;
            for (int32_t px = x0; px <= x1; px++) d[(uint32_t)y * (uint32_t)dw + (uint32_t)px] = col;
        }
    } else {
        int32_t x = rad, y = 0, err = 1 - x;
        while (x >= y) {
            g2d_plot(d, dw, dh, cx + x, cy + y, col); g2d_plot(d, dw, dh, cx + y, cy + x, col);
            g2d_plot(d, dw, dh, cx - y, cy + x, col); g2d_plot(d, dw, dh, cx - x, cy + y, col);
            g2d_plot(d, dw, dh, cx - x, cy - y, col); g2d_plot(d, dw, dh, cx - y, cy - x, col);
            g2d_plot(d, dw, dh, cx + y, cy - x, col); g2d_plot(d, dw, dh, cx + x, cy - y, col);
            y++;
            if (err < 0) err += 2 * y + 1;
            else { x--; err += 2 * (y - x + 1); }
        }
    }
}

void bp7_g2d_ellipse(uint32_t buf_ptr, int32_t dw, int32_t dh,
                     int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint32_t col, int32_t filled) {
    if (!buf_ptr || dw <= 0 || dh <= 0 || rx <= 0 || ry <= 0) return;
    uint32_t *d = (uint32_t *)(uintptr_t)buf_ptr;
    int32_t rx2 = rx * rx, ry2 = ry * ry;
    for (int32_t dy = -ry; dy <= ry; dy++) {
        int32_t y = cy + dy;
        if (y < 0 || y >= dh) continue;
        int32_t rem = (ry2 - dy * dy);
        if (rem < 0) continue;
        int32_t target = (rx2 * rem) / ry2;
        int32_t x = 0;
        while ((x + 1) * (x + 1) <= target) x++;
        if (filled) {
            int32_t x0 = cx - x; if (x0 < 0) x0 = 0;
            int32_t x1 = cx + x; if (x1 >= dw) x1 = dw - 1;
            for (int32_t px = x0; px <= x1; px++) d[(uint32_t)y * (uint32_t)dw + (uint32_t)px] = col;
        } else {
            g2d_plot(d, dw, dh, cx - x, y, col);
            g2d_plot(d, dw, dh, cx + x, y, col);
        }
    }
}

void bp7_g2d_round_rect(uint32_t buf_ptr, int32_t dw, int32_t dh,
                        int32_t x, int32_t y, int32_t rw, int32_t rh,
                        int32_t rad, uint32_t col, int32_t filled) {
    if (!buf_ptr || rw <= 0 || rh <= 0) return;
    if (rad < 0) rad = 0;
    if (rad * 2 > rw) rad = rw / 2;
    if (rad * 2 > rh) rad = rh / 2;
    uint32_t *d = (uint32_t *)(uintptr_t)buf_ptr;
    for (int32_t py = 0; py < rh; py++) {
        int32_t yy = y + py;
        if (yy < 0 || yy >= dh) continue;
        int32_t ins = 0;
        if (rad > 0) {
            int32_t dy = -1;
            if (py < rad) dy = rad - py - 1;
            else if (py >= rh - rad) dy = py - (rh - rad);
            if (dy >= 0) {
                int32_t dx = 0;
                while ((dx + 1) * (dx + 1) + dy * dy <= rad * rad) dx++;
                ins = rad - dx;
            }
        }
        int32_t x0 = x + ins, x1 = x + rw - 1 - ins;
        if (filled) {
            if (x0 < 0) x0 = 0;
            if (x1 >= dw) x1 = dw - 1;
            for (int32_t px = x0; px <= x1; px++) d[(uint32_t)yy * (uint32_t)dw + (uint32_t)px] = col;
        } else if (py == 0 || py == rh - 1) {
            if (x0 < 0) x0 = 0;
            if (x1 >= dw) x1 = dw - 1;
            for (int32_t px = x0; px <= x1; px++) d[(uint32_t)yy * (uint32_t)dw + (uint32_t)px] = col;
        } else {
            g2d_plot(d, dw, dh, x0, yy, col);
            g2d_plot(d, dw, dh, x1, yy, col);
        }
    }
}

void bp7_g2d_grad_rect(uint32_t buf_ptr, int32_t dw, int32_t dh,
                       int32_t x, int32_t y, int32_t rw, int32_t rh,
                       uint32_t c0, uint32_t c1, int32_t vertical) {
    if (!buf_ptr || rw <= 0 || rh <= 0) return;
    uint32_t *d = (uint32_t *)(uintptr_t)buf_ptr;
    int32_t span = vertical ? (rh > 1 ? rh - 1 : 1) : (rw > 1 ? rw - 1 : 1);
    if (vertical) {
        for (int32_t py = 0; py < rh; py++) {
            int32_t yy = y + py;
            if (yy < 0 || yy >= dh) continue;
            uint32_t t = (uint32_t)(py * 255 / span);
            uint32_t col = bp7sdk_lerp_argb(c0, c1, t);
            uint32_t *row = d + (uint32_t)yy * (uint32_t)dw;
            for (int32_t px = 0; px < rw; px++) {
                int32_t xx = x + px;
                if (xx >= 0 && xx < dw) row[xx] = col;
            }
        }
    } else {
        for (int32_t px = 0; px < rw; px++) {
            int32_t xx = x + px;
            if (xx < 0 || xx >= dw) continue;
            uint32_t t = (uint32_t)(px * 255 / span);
            uint32_t col = bp7sdk_lerp_argb(c0, c1, t);
            for (int32_t py = 0; py < rh; py++) {
                int32_t yy = y + py;
                if (yy >= 0 && yy < dh) d[(uint32_t)yy * (uint32_t)dw + (uint32_t)xx] = col;
            }
        }
    }
}

/* ==================== 2D Vector Path Engine (Affine + Cubic Bezier) ==================== */
#define VEC_MAX_PTS 256
static int32_t g_vec_px[VEC_MAX_PTS], g_vec_py[VEC_MAX_PTS];
static int32_t g_vec_n = 0;
static int32_t g_vec_cx = 0, g_vec_cy = 0;
static double  g_vec_m[6] = { 1.0, 0.0, 0.0, 0.0, 1.0, 0.0 };

static void vec_xf(double x, double y, int32_t *ox, int32_t *oy) {
    *ox = bp7_round(g_vec_m[0] * x + g_vec_m[1] * y + g_vec_m[2]);
    *oy = bp7_round(g_vec_m[3] * x + g_vec_m[4] * y + g_vec_m[5]);
}

void bp7_vec_identity(void) {
    g_vec_m[0] = 1.0; g_vec_m[1] = 0.0; g_vec_m[2] = 0.0;
    g_vec_m[3] = 0.0; g_vec_m[4] = 1.0; g_vec_m[5] = 0.0;
}

void bp7_vec_translate(double tx, double ty) {
    g_vec_m[2] += g_vec_m[0] * tx + g_vec_m[1] * ty;
    g_vec_m[5] += g_vec_m[3] * tx + g_vec_m[4] * ty;
}

void bp7_vec_scale(double sx, double sy) {
    g_vec_m[0] *= sx; g_vec_m[1] *= sy;
    g_vec_m[3] *= sx; g_vec_m[4] *= sy;
}

void bp7_vec_rotate(double rad) {
    double c = bp7_cos(rad), s = bp7_sin(rad);
    double m0 = g_vec_m[0], m1 = g_vec_m[1];
    double m3 = g_vec_m[3], m4 = g_vec_m[4];
    g_vec_m[0] = m0 * c + m1 * s;
    g_vec_m[1] = -m0 * s + m1 * c;
    g_vec_m[3] = m3 * c + m4 * s;
    g_vec_m[4] = -m3 * s + m4 * c;
}

void bp7_vec_begin(void) { g_vec_n = 0; }

void bp7_vec_moveto(double x, double y) {
    int32_t ix, iy; vec_xf(x, y, &ix, &iy);
    g_vec_cx = ix; g_vec_cy = iy;
    if (g_vec_n < VEC_MAX_PTS) { g_vec_px[g_vec_n] = ix; g_vec_py[g_vec_n] = iy; g_vec_n++; }
}

void bp7_vec_lineto(double x, double y) {
    bp7_vec_moveto(x, y);
}

void bp7_vec_curveto(double cx1, double cy1, double cx2, double cy2, double ex, double ey) {
    int32_t x1, y1, x2, y2, x3, y3;
    vec_xf(cx1, cy1, &x1, &y1);
    vec_xf(cx2, cy2, &x2, &y2);
    vec_xf(ex, ey, &x3, &y3);
    int32_t x0 = g_vec_cx, y0 = g_vec_cy;
    for (int i = 1; i <= 16 && g_vec_n < VEC_MAX_PTS; i++) {
        double t = (double)i / 16.0;
        double u = 1.0 - t;
        double b0 = u * u * u;
        double b1 = 3.0 * u * u * t;
        double b2 = 3.0 * u * t * t;
        double b3 = t * t * t;
        g_vec_px[g_vec_n] = bp7_round(b0 * x0 + b1 * x1 + b2 * x2 + b3 * x3);
        g_vec_py[g_vec_n] = bp7_round(b0 * y0 + b1 * y1 + b2 * y2 + b3 * y3);
        g_vec_n++;
    }
    g_vec_cx = x3; g_vec_cy = y3;
}

void bp7_vec_stroke(uint32_t buf_ptr, int32_t dw, int32_t dh, uint32_t col, int32_t closed) {
    if (!buf_ptr || g_vec_n < 2) return;
    for (int32_t i = 0; i < g_vec_n - 1; i++) {
        bp7_g2d_line_aa(buf_ptr, dw, dh, g_vec_px[i], g_vec_py[i], g_vec_px[i + 1], g_vec_py[i + 1], col);
    }
    if (closed && g_vec_n > 2) {
        bp7_g2d_line_aa(buf_ptr, dw, dh, g_vec_px[g_vec_n - 1], g_vec_py[g_vec_n - 1], g_vec_px[0], g_vec_py[0], col);
    }
}

void bp7_vec_fill(uint32_t buf_ptr, int32_t dw, int32_t dh, uint32_t col) {
    if (!buf_ptr || g_vec_n < 3 || dw <= 0 || dh <= 0) return;
    uint32_t *d = (uint32_t *)(uintptr_t)buf_ptr;
    int32_t miny = g_vec_py[0], maxy = g_vec_py[0];
    for (int32_t i = 1; i < g_vec_n; i++) {
        if (g_vec_py[i] < miny) miny = g_vec_py[i];
        if (g_vec_py[i] > maxy) maxy = g_vec_py[i];
    }
    if (miny < 0) miny = 0;
    if (maxy >= dh) maxy = dh - 1;
    int32_t xs[64];
    for (int32_t y = miny; y <= maxy; y++) {
        int32_t nx = 0;
        for (int32_t i = 0, j = g_vec_n - 1; i < g_vec_n && nx < 64; j = i++) {
            int32_t yi = g_vec_py[i], yj = g_vec_py[j];
            if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                xs[nx++] = g_vec_px[i] + ((y - yi) * (g_vec_px[j] - g_vec_px[i])) / (yj - yi);
            }
        }
        for (int32_t a = 1; a < nx; a++) {
            int32_t k = xs[a], b = a - 1;
            while (b >= 0 && xs[b] > k) { xs[b + 1] = xs[b]; b--; }
            xs[b + 1] = k;
        }
        for (int32_t a = 0; a + 1 < nx; a += 2) {
            int32_t x0 = xs[a] < 0 ? 0 : xs[a];
            int32_t x1 = xs[a + 1] >= dw ? (dw - 1) : xs[a + 1];
            for (int32_t x = x0; x <= x1; x++) d[(uint32_t)y * (uint32_t)dw + (uint32_t)x] = col;
        }
    }
}

/* ==================== amigavector.library & warp3d.library LVO Bridges ==================== */
static uint32_t g_av_base = 0;
static uint32_t g_w3d_base = 0;

void *bp7_av_open(void) {
    if (!g_av_base) {
        static const uint8_t nm[] = { 19, 'a','m','i','g','a','v','e','c','t','o','r','.','l','i','b','r','a','r','y' };
        g_av_base = bp7_amiga_open_lib(nm, 1U);
    }
    return (void *)(uintptr_t)g_av_base;
}

void *bp7_w3d_open(void) {
    if (!g_w3d_base) {
        static const uint8_t nm[] = { 14, 'w','a','r','p','3','d','.','l','i','b','r','a','r','y' };
        g_w3d_base = bp7_amiga_open_lib(nm, 4U);
    }
    return (void *)(uintptr_t)g_w3d_base;
}

uint32_t bp7_w3d_query_driver(void) {
    (void)bp7_w3d_open();
    if (!g_w3d_base) return 0;
    uint32_t r[14]; bp7sdk_zero_regs(r);
    return bp7sdk_call_lvo(g_w3d_base, -66, r);
}

/* ==================== Software 3D Engine (Z-Buffer, Flat/Gouraud, Meshes) ==================== */
typedef struct {
    uint32_t *color;
    int32_t  *zbuf;
    int32_t   w, h;
    int32_t   vp_x, vp_y, vp_w, vp_h;
    double    cam_z;
    double    fov;
    double    lx, ly, lz;
    uint32_t  tris_drawn;
    int32_t   wireframe;
} g3d_state_t;

static g3d_state_t g_3d;

int32_t bp7_g3d_init(uint32_t buf_ptr, int32_t w, int32_t h) {
    if (!buf_ptr || w <= 0 || h <= 0) return 0;
    if (g_3d.zbuf && (g_3d.w != w || g_3d.h != h)) {
        bp7_free((uint32_t)(uintptr_t)g_3d.zbuf);
        g_3d.zbuf = NULL;
    }
    if (!g_3d.zbuf) {
        g_3d.zbuf = (int32_t *)(uintptr_t)bp7_alloc((uint32_t)w * (uint32_t)h * 4U);
        if (!g_3d.zbuf) return 0;
    }
    g_3d.color = (uint32_t *)(uintptr_t)buf_ptr;
    g_3d.w = w; g_3d.h = h;
    g_3d.vp_x = 0; g_3d.vp_y = 0; g_3d.vp_w = w; g_3d.vp_h = h;
    g_3d.cam_z = 4.2;
    g_3d.fov = 260.0;
    g_3d.lx = -0.45; g_3d.ly = -0.60; g_3d.lz = -0.66;
    g_3d.wireframe = 0;
    g_3d.tris_drawn = 0;
    return 1;
}

void bp7_g3d_shutdown(void) {
    if (g_3d.zbuf) {
        bp7_free((uint32_t)(uintptr_t)g_3d.zbuf);
        g_3d.zbuf = NULL;
    }
    g_3d.color = NULL;
}

void bp7_g3d_viewport(int32_t x, int32_t y, int32_t w, int32_t h) {
    g_3d.vp_x = x; g_3d.vp_y = y; g_3d.vp_w = w; g_3d.vp_h = h;
}

void bp7_g3d_clear_z(void) {
    if (!g_3d.zbuf) return;
    uint32_t n = (uint32_t)g_3d.w * (uint32_t)g_3d.h;
    for (uint32_t i = 0; i < n; i++) g_3d.zbuf[i] = 0x7FFFFFFF;
    g_3d.tris_drawn = 0;
}

void bp7_g3d_set_camera(double dist, double fov) {
    g_3d.cam_z = (dist > 0.5) ? dist : 0.5;
    g_3d.fov = (fov > 20.0) ? fov : 20.0;
}

void bp7_g3d_set_wireframe(int32_t on) {
    g_3d.wireframe = on ? 1 : 0;
}

uint32_t bp7_g3d_tris_drawn(void) { return g_3d.tris_drawn; }

typedef struct { double x, y, z; } v3_t;

static v3_t v3_rot(v3_t v, double rx, double ry, double rz) {
    double cx = bp7_cos(rx), sx = bp7_sin(rx);
    double cy = bp7_cos(ry), sy = bp7_sin(ry);
    double cz = bp7_cos(rz), sz = bp7_sin(rz);
    double y1 = v.y * cx - v.z * sx, z1 = v.y * sx + v.z * cx;
    double x2 = v.x * cy + z1 * sy,  z2 = -v.x * sy + z1 * cy;
    v3_t o;
    o.x = x2 * cz - y1 * sz;
    o.y = x2 * sz + y1 * cz;
    o.z = z2;
    return o;
}

static int32_t g3d_edge(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t px, int32_t py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static uint32_t g3d_shade(uint32_t base_col, double intensity) {
    if (intensity < 0.16) intensity = 0.16;
    if (intensity > 1.15) intensity = 1.15;
    int32_t r = bp7sdk_clamp_i32(bp7_round((double)((base_col >> 16) & 0xFFU) * intensity), 0, 255);
    int32_t g = bp7sdk_clamp_i32(bp7_round((double)((base_col >> 8) & 0xFFU) * intensity), 0, 255);
    int32_t b = bp7sdk_clamp_i32(bp7_round((double)(base_col & 0xFFU) * intensity), 0, 255);
    return bp7sdk_pack_argb(0xFF, (uint8_t)r, (uint8_t)g, (uint8_t)b);
}

static void g3d_draw_tri(v3_t a, v3_t b, v3_t c, uint32_t base_col, double tx, double ty, double tz) {
    if (!g_3d.color || !g_3d.zbuf) return;
    a.x += tx; a.y += ty; a.z += tz + g_3d.cam_z;
    b.x += tx; b.y += ty; b.z += tz + g_3d.cam_z;
    c.x += tx; c.y += ty; c.z += tz + g_3d.cam_z;
    if (a.z < 0.3 || b.z < 0.3 || c.z < 0.3) return;

    /* Compute face normal & directional lighting */
    v3_t u = { b.x - a.x, b.y - a.y, b.z - a.z };
    v3_t v = { c.x - a.x, c.y - a.y, c.z - a.z };
    v3_t n = { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    double nl = bp7_sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (nl < 1e-6) return;
    n.x /= nl; n.y /= nl; n.z /= nl;

    double cx = (double)(g_3d.vp_x + g_3d.vp_w / 2);
    double cy = (double)(g_3d.vp_y + g_3d.vp_h / 2);
    int32_t ax = bp7_round(cx + (a.x * g_3d.fov) / a.z);
    int32_t ay = bp7_round(cy - (a.y * g_3d.fov) / a.z);
    int32_t bx = bp7_round(cx + (b.x * g_3d.fov) / b.z);
    int32_t by = bp7_round(cy - (b.y * g_3d.fov) / b.z);
    int32_t ccx = bp7_round(cx + (c.x * g_3d.fov) / c.z);
    int32_t ccy = bp7_round(cy - (c.y * g_3d.fov) / c.z);

    int32_t area = g3d_edge(ax, ay, bx, by, ccx, ccy);
    if (area == 0) return;
    /* Cull backfaces if area < 0 */
    if (!g_3d.wireframe && area < 0) {
        n.x = -n.x; n.y = -n.y; n.z = -n.z;
        area = -area;
        int32_t tx_ = bx; bx = ccx; ccx = tx_;
        int32_t ty_ = by; by = ccy; ccy = ty_;
        double tz_ = b.z; b.z = c.z; c.z = tz_;
    }

    double ndl = -(n.x * g_3d.lx + n.y * g_3d.ly + n.z * g_3d.lz);
    if (ndl < 0.0) ndl = -ndl * 0.3;
    uint32_t lit = g3d_shade(base_col, 0.24 + 0.86 * ndl);

    if (g_3d.wireframe) {
        bp7_rtg_draw_line((uint32_t)(uintptr_t)g_3d.color, g_3d.w, g_3d.h, ax, ay, bx, by, lit);
        bp7_rtg_draw_line((uint32_t)(uintptr_t)g_3d.color, g_3d.w, g_3d.h, bx, by, ccx, ccy, lit);
        bp7_rtg_draw_line((uint32_t)(uintptr_t)g_3d.color, g_3d.w, g_3d.h, ccx, ccy, ax, ay, lit);
        g_3d.tris_drawn++;
        return;
    }

    int32_t az = bp7_round(a.z * 4096.0);
    int32_t bz = bp7_round(b.z * 4096.0);
    int32_t cz = bp7_round(c.z * 4096.0);

    int32_t minx = ax, maxx = ax, miny = ay, maxy = ay;
    if (bx < minx) minx = bx;
    if (bx > maxx) maxx = bx;
    if (ccx < minx) minx = ccx;
    if (ccx > maxx) maxx = ccx;
    if (by < miny) miny = by;
    if (by > maxy) maxy = by;
    if (ccy < miny) miny = ccy;
    if (ccy > maxy) maxy = ccy;
    if (minx < g_3d.vp_x) minx = g_3d.vp_x;
    if (miny < g_3d.vp_y) miny = g_3d.vp_y;
    if (maxx >= g_3d.vp_x + g_3d.vp_w) maxx = g_3d.vp_x + g_3d.vp_w - 1;
    if (maxy >= g_3d.vp_y + g_3d.vp_h) maxy = g_3d.vp_y + g_3d.vp_h - 1;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= g_3d.w) maxx = g_3d.w - 1;
    if (maxy >= g_3d.h) maxy = g_3d.h - 1;

    for (int32_t y = miny; y <= maxy; y++) {
        for (int32_t x = minx; x <= maxx; x++) {
            int32_t w0 = g3d_edge(bx, by, ccx, ccy, x, y);
            int32_t w1 = g3d_edge(ccx, ccy, ax, ay, x, y);
            int32_t w2 = g3d_edge(ax, ay, bx, by, x, y);
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            uint32_t idx = (uint32_t)y * (uint32_t)g_3d.w + (uint32_t)x;
            int32_t z = (w0 * az + w1 * bz + w2 * cz) / area;
            if (z < g_3d.zbuf[idx]) {
                g_3d.zbuf[idx] = z;
                g_3d.color[idx] = lit;
            }
        }
    }
    g_3d.tris_drawn++;
}

void bp7_g3d_draw_cube(double tx, double ty, double tz, double size,
                       double rx, double ry, double rz, uint32_t col) {
    static const int8_t cv[8][3] = {
        {-1,-1,-1},{ 1,-1,-1},{ 1, 1,-1},{-1, 1,-1},
        {-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1}
    };
    static const uint8_t cf[12][3] = {
        {0,1,2},{0,2,3}, {5,4,7},{5,7,6}, {4,0,3},{4,3,7},
        {1,5,6},{1,6,2}, {3,2,6},{3,6,7}, {4,5,1},{4,1,0}
    };
    static const uint32_t fcol[6] = {
        0xFF3399FFU, 0xFFFF5544U, 0xFF33DD77U, 0xFFFFCC22U, 0xFFAA55FFU, 0xFF00DDDDU
    };
    v3_t v[8];
    double hs = size * 0.5;
    for (int i = 0; i < 8; i++) {
        v3_t raw = { cv[i][0] * hs, cv[i][1] * hs, cv[i][2] * hs };
        v[i] = v3_rot(raw, rx, ry, rz);
    }
    for (int i = 0; i < 12; i++) {
        uint32_t fc = (col == 0U) ? fcol[i / 2] : col;
        g3d_draw_tri(v[cf[i][0]], v[cf[i][1]], v[cf[i][2]], fc, tx, ty, tz);
    }
}

void bp7_g3d_draw_pyramid(double tx, double ty, double tz, double size,
                          double rx, double ry, double rz, uint32_t col) {
    double hs = size * 0.5;
    v3_t raw[5] = {
        { -hs, -hs, -hs }, {  hs, -hs, -hs }, {  hs, -hs,  hs }, { -hs, -hs,  hs }, { 0.0, hs * 1.3, 0.0 }
    };
    v3_t v[5];
    for (int i = 0; i < 5; i++) v[i] = v3_rot(raw[i], rx, ry, rz);
    g3d_draw_tri(v[0], v[1], v[4], col, tx, ty, tz);
    g3d_draw_tri(v[1], v[2], v[4], col, tx, ty, tz);
    g3d_draw_tri(v[2], v[3], v[4], col, tx, ty, tz);
    g3d_draw_tri(v[3], v[0], v[4], col, tx, ty, tz);
    g3d_draw_tri(v[0], v[2], v[1], col, tx, ty, tz);
    g3d_draw_tri(v[0], v[3], v[2], col, tx, ty, tz);
}

void bp7_g3d_draw_sphere(double tx, double ty, double tz, double rad,
                         int32_t segs, uint32_t col) {
    if (segs < 6) segs = 6;
    if (segs > 16) segs = 16;
    int32_t rings = segs / 2;
    const double pi = 3.14159265358979;
    for (int32_t r = 0; r < rings; r++) {
        double p0 = pi * (double)r / (double)rings - pi * 0.5;
        double p1 = pi * (double)(r + 1) / (double)rings - pi * 0.5;
        double y0 = bp7_sin(p0) * rad, rc0 = bp7_cos(p0) * rad;
        double y1 = bp7_sin(p1) * rad, rc1 = bp7_cos(p1) * rad;
        for (int32_t s = 0; s < segs; s++) {
            double t0 = 2.0 * pi * (double)s / (double)segs;
            double t1 = 2.0 * pi * (double)(s + 1) / (double)segs;
            v3_t a = { bp7_cos(t0) * rc0, y0, bp7_sin(t0) * rc0 };
            v3_t b = { bp7_cos(t1) * rc0, y0, bp7_sin(t1) * rc0 };
            v3_t c = { bp7_cos(t1) * rc1, y1, bp7_sin(t1) * rc1 };
            v3_t d = { bp7_cos(t0) * rc1, y1, bp7_sin(t0) * rc1 };
            g3d_draw_tri(a, b, c, col, tx, ty, tz);
            g3d_draw_tri(a, c, d, col, tx, ty, tz);
        }
    }
}
