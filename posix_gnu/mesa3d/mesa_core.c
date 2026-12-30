#include <mesa/mesa_pv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <stdint.h>

/* Direct syscall 499 (SYS_AMIGA_LVO) subop 42 (AMIGA_LVO_MESA_CTL) */
static inline int mesa_lvo_call(int subop, int d3, int d4) {
    register int d0 __asm__("d0") = 499;
    register int d1 __asm__("d1") = 42;
    register int d2 __asm__("d2") = subop;
    register int r3 __asm__("d3") = d3;
    register int r4 __asm__("d4") = d4;
    __asm__ __volatile__("trap #0"
                         : "+d"(d0)
                         : "d"(d1), "d"(d2), "d"(r3), "d"(r4)
                         : "memory");
    return d0;
}

typedef struct {
    uint32_t buf_va, zbuf_va, pkt_va, pkt_len;
    uint32_t a0, a1, a2, a3, a4, a5;
    uint32_t cmd;
} mesa_req_t;

int mesa_pv_available(void) {
    return mesa_lvo_call(0, (int)PV_MESA_MAGIC, 0) == (int)PV_MESA_MAGIC_VAL;
}

uint32_t mesa_pv_read(uint32_t off) {
    return (uint32_t)mesa_lvo_call(0, (int)off, 0);
}

int mesa_pv_write(uint32_t off, uint32_t val) {
    return mesa_lvo_call(1, (int)off, (int)val);
}

static int mesa_pv_submit(const mesa_req_t *r) {
    return mesa_lvo_call(2, (int)(unsigned long)r, 0);
}

int mesa_pv_set_auth(int auth, uint32_t caps) {
    return mesa_lvo_call(3, auth ? 1 : 0, (int)caps);
}

int mesa_pv_query_info(char *buf, uint32_t cap) {
    if (!buf || cap < 32) return -1;
    mesa_req_t r;
    memset(&r, 0, sizeof(r));
    r.pkt_va = (uint32_t)(unsigned long)buf;
    r.pkt_len = cap - 1U;
    r.cmd = MESA_CMD_QUERY_INFO;
    int rc = mesa_pv_submit(&r);
    if (rc > 0 && (uint32_t)rc < cap) buf[rc] = '\0';
    else buf[0] = '\0';
    return rc;
}

int mesa_pv_get_stats(char *buf, uint32_t cap) {
    if (!buf || cap < 32) return -1;
    mesa_req_t r;
    memset(&r, 0, sizeof(r));
    r.pkt_va = (uint32_t)(unsigned long)buf;
    r.pkt_len = cap - 1U;
    r.cmd = MESA_CMD_GET_STATS;
    int rc = mesa_pv_submit(&r);
    if (rc > 0 && (uint32_t)rc < cap) buf[rc] = '\0';
    else buf[0] = '\0';
    return rc;
}

int mesa_pv_bench(uint32_t *out_us, uint32_t *out_tris_s) {
    mesa_req_t r;
    memset(&r, 0, sizeof(r));
    r.cmd = MESA_CMD_BENCH;
    int rc = mesa_pv_submit(&r);
    if (rc == 0) {
        if (out_us) *out_us = mesa_pv_read(PV_MESA_LAST_BENCH_US);
        if (out_tris_s) *out_tris_s = mesa_pv_read(PV_MESA_LAST_TRIS_S);
    }
    return rc;
}

int mesa_pv_is_app_selected(const char *app_name) {
    if (!app_name || !app_name[0]) return 0;
    const char *paths[2] = { "/sys/Prefs/Env-Archive/Sys/mesa3d.ini", "/etc/mesa3d.ini" };
    for (int pi = 0; pi < 2; pi++) {
        FILE *fp = fopen(paths[pi], "r");
        if (!fp) continue;
        char line[256];
        int found = 0;
        while (fgets(line, sizeof(line), fp)) {
            if (strncasecmp(line, "selected_apps=", 14) == 0) {
                char *p = line + 14;
                if (strcasestr(p, app_name) != NULL) { found = 1; break; }
            }
        }
        fclose(fp);
        return found;
    }
    return 0;
}

static void parse_kv(const char *info, const char *key, char *out, size_t cap) {
    size_t klen = strlen(key);
    const char *p = info;
    out[0] = '\0';
    while (p && *p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            p += klen + 1;
            size_t i = 0;
            while (p[i] && p[i] != '\n' && p[i] != '\r' && i + 1 < cap) {
                out[i] = p[i];
                i++;
            }
            out[i] = '\0';
            return;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
}

void mesa_mat_identity(float m[16]) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

void mesa_mat_mul(float out[16], const float a[16], const float b[16]) {
    float r[16];
    for (int c = 0; c < 4; c++) {
        for (int row = 0; row < 4; row++) {
            r[c * 4 + row] =
                a[0 * 4 + row] * b[c * 4 + 0] +
                a[1 * 4 + row] * b[c * 4 + 1] +
                a[2 * 4 + row] * b[c * 4 + 2] +
                a[3 * 4 + row] * b[c * 4 + 3];
        }
    }
    memcpy(out, r, sizeof(r));
}

void mesa_mat_transform_pt(const float m[16], float x, float y, float z, float out[4]) {
    out[0] = m[0] * x + m[4] * y + m[8]  * z + m[12];
    out[1] = m[1] * x + m[5] * y + m[9]  * z + m[13];
    out[2] = m[2] * x + m[6] * y + m[10] * z + m[14];
    out[3] = m[3] * x + m[7] * y + m[11] * z + m[15];
}

static inline int64_t sw_edge(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t px, int32_t py) {
    return (int64_t)(px - ax) * (int64_t)(by - ay) - (int64_t)(py - ay) * (int64_t)(bx - ax);
}

static void sw_raster_tri(mesa_sw_ctx_t *c, const mesa_vtx_pkt_t v[3]) {
    int64_t area = sw_edge(v[0].sx, v[0].sy, v[1].sx, v[1].sy, v[2].sx, v[2].sy);
    if (area == 0) return;
    if (c->cull_on && area < 0) return;
    int flip = (area < 0);
    if (flip) area = -area;

    int minx = v[0].sx, maxx = v[0].sx, miny = v[0].sy, maxy = v[0].sy;
    for (int i = 1; i < 3; i++) {
        if (v[i].sx < minx) minx = v[i].sx;
        if (v[i].sx > maxx) maxx = v[i].sx;
        if (v[i].sy < miny) miny = v[i].sy;
        if (v[i].sy > maxy) maxy = v[i].sy;
    }
    int cx0 = c->scissor_on ? c->sc_x : 0;
    int cy0 = c->scissor_on ? c->sc_y : 0;
    int cx1 = c->scissor_on ? (c->sc_x + c->sc_w - 1) : (c->w - 1);
    int cy1 = c->scissor_on ? (c->sc_y + c->sc_h - 1) : (c->h - 1);
    if (cx0 < 0) cx0 = 0; if (cy0 < 0) cy0 = 0;
    if (cx1 >= c->w) cx1 = c->w - 1; if (cy1 >= c->h) cy1 = c->h - 1;
    if (minx < cx0) minx = cx0; if (miny < cy0) miny = cy0;
    if (maxx > cx1) maxx = cx1; if (maxy > cy1) maxy = cy1;
    if (minx > maxx || miny > maxy) return;

    int64_t a0 = (v[0].argb >> 24) & 0xFFU, r0 = (v[0].argb >> 16) & 0xFFU, g0 = (v[0].argb >> 8) & 0xFFU, b0 = v[0].argb & 0xFFU;
    int64_t a1 = (v[1].argb >> 24) & 0xFFU, r1 = (v[1].argb >> 16) & 0xFFU, g1 = (v[1].argb >> 8) & 0xFFU, b1 = v[1].argb & 0xFFU;
    int64_t a2 = (v[2].argb >> 24) & 0xFFU, r2 = (v[2].argb >> 16) & 0xFFU, g2 = (v[2].argb >> 8) & 0xFFU, b2 = v[2].argb & 0xFFU;

    int64_t dx0 = v[2].sy - v[1].sy, dy0 = -(v[2].sx - v[1].sx);
    int64_t dx1 = v[0].sy - v[2].sy, dy1 = -(v[0].sx - v[2].sx);
    int64_t dx2 = v[1].sy - v[0].sy, dy2 = -(v[1].sx - v[0].sx);
    if (flip) { dx0 = -dx0; dy0 = -dy0; dx1 = -dx1; dy1 = -dy1; dx2 = -dx2; dy2 = -dy2; }

    int64_t w0_row = sw_edge(v[1].sx, v[1].sy, v[2].sx, v[2].sy, minx, miny);
    int64_t w1_row = sw_edge(v[2].sx, v[2].sy, v[0].sx, v[0].sy, minx, miny);
    int64_t w2_row = sw_edge(v[0].sx, v[0].sy, v[1].sx, v[1].sy, minx, miny);
    if (flip) { w0_row = -w0_row; w1_row = -w1_row; w2_row = -w2_row; }

    for (int y = miny; y <= maxy; y++) {
        int64_t w0 = w0_row, w1 = w1_row, w2 = w2_row;
        uint32_t *crow = c->color + (size_t)y * c->stride;
        uint32_t *zrow = c->zbuf ? (c->zbuf + (size_t)y * c->stride) : NULL;
        for (int x = minx; x <= maxx; x++) {
            if (w0 >= 0 && w1 >= 0 && w2 >= 0) {
                uint32_t z = (uint32_t)((w0 * v[0].sz + w1 * v[1].sz + w2 * v[2].sz) / area);
                if (c->depth_test && zrow && z >= zrow[x]) {
                    w0 += dx0; w1 += dx1; w2 += dx2;
                    continue;
                }
                if (c->depth_write && zrow) zrow[x] = z;
                uint32_t aa, rr, gg, bb;
                if (c->smooth_on) {
                    aa = (uint32_t)((w0 * a0 + w1 * a1 + w2 * a2) / area);
                    rr = (uint32_t)((w0 * r0 + w1 * r1 + w2 * r2) / area);
                    gg = (uint32_t)((w0 * g0 + w1 * g1 + w2 * g2) / area);
                    bb = (uint32_t)((w0 * b0 + w1 * b1 + w2 * b2) / area);
                } else {
                    aa = (uint32_t)a0; rr = (uint32_t)r0; gg = (uint32_t)g0; bb = (uint32_t)b0;
                }
                if (aa > 255U) aa = 255U; if (rr > 255U) rr = 255U;
                if (gg > 255U) gg = 255U; if (bb > 255U) bb = 255U;
                if (c->blend_on && aa < 255U) {
                    uint32_t dst = crow[x], ia = 255U - aa;
                    rr = (rr * aa + ((dst >> 16) & 0xFFU) * ia) / 255U;
                    gg = (gg * aa + ((dst >> 8)  & 0xFFU) * ia) / 255U;
                    bb = (bb * aa + ( dst        & 0xFFU) * ia) / 255U;
                    aa = 255U;
                }
                crow[x] = (aa << 24) | (rr << 16) | (gg << 8) | bb;
            }
            w0 += dx0; w1 += dx1; w2 += dx2;
        }
        w0_row += dy0; w1_row += dy1; w2_row += dy2;
    }
}

mesa_sw_ctx_t *mesa_ctx_create(int w, int h, uint32_t *ext_argb) {
    if (w <= 0) w = 320;
    if (h <= 0) h = 240;
    if (w > 1024) w = 1024;
    if (h > 1024) h = 1024;
    mesa_sw_ctx_t *c = (mesa_sw_ctx_t *)calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->w = w; c->h = h; c->stride = w;
    if (ext_argb) {
        c->color = ext_argb;
        c->owns_buf = 0;
    } else {
        c->color = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
        c->owns_buf = 1;
    }
    c->zbuf = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    c->tri_cap = 256;
    c->tri_batch = (mesa_tri_pkt_t *)malloc((size_t)c->tri_cap * sizeof(mesa_tri_pkt_t));
    if (!c->color || !c->zbuf || !c->tri_batch) {
        mesa_ctx_destroy(c);
        return NULL;
    }
    c->vp_x = 0; c->vp_y = 0; c->vp_w = w; c->vp_h = h;
    c->sc_x = 0; c->sc_y = 0; c->sc_w = w; c->sc_h = h;
    c->depth_write = 1;
    c->smooth_on = 1;
    c->clear_argb = 0xFF000000U;
    c->clear_z = 0x00FFFFFFU;
    c->cur_r = 1.0f; c->cur_g = 1.0f; c->cur_b = 1.0f; c->cur_a = 1.0f;
    c->cur_nz = 1.0f;
    c->light_dir[0] = 0.45f; c->light_dir[1] = 0.65f; c->light_dir[2] = 0.61f;
    c->light_diff[0] = 0.85f; c->light_diff[1] = 0.85f; c->light_diff[2] = 0.90f;
    c->light_amb[0] = 0.22f; c->light_amb[1] = 0.24f; c->light_amb[2] = 0.28f;
    mesa_mat_identity(c->mv);
    mesa_mat_identity(c->proj);

    snprintf(c->renderer_str, sizeof(c->renderer_str), "Mesa 24.3 llvmpipe (MC68060 SW)");
    snprintf(c->vk_dev_str, sizeof(c->vk_dev_str), "llvmpipe / lavapipe (MC68060 SW)");
    if (mesa_pv_available()) {
        char info[512];
        if (mesa_pv_query_info(info, sizeof(info)) > 0) {
            char tmp[96];
            parse_kv(info, "gl_renderer", tmp, sizeof(tmp));
            if (tmp[0]) snprintf(c->renderer_str, sizeof(c->renderer_str), "%s", tmp);
            parse_kv(info, "vk_device", tmp, sizeof(tmp));
            if (tmp[0]) snprintf(c->vk_dev_str, sizeof(c->vk_dev_str), "%s", tmp);
        }
        c->use_x64_bridge = (mesa_pv_read(PV_MESA_AUTH_STATE) != 0U) &&
                            ((mesa_pv_read(PV_MESA_FLAGS) & MESA_FLAG_FORCE_SW) == 0U);
    }
    return c;
}

void mesa_ctx_destroy(mesa_sw_ctx_t *c) {
    if (!c) return;
    if (c->owns_buf && c->color) free(c->color);
    free(c->zbuf);
    free(c->tri_batch);
    free(c);
}

int mesa_ctx_resize(mesa_sw_ctx_t *c, int w, int h, uint32_t *ext_argb) {
    if (!c || w <= 0 || h <= 0) return -1;
    mesa_ctx_flush(c);
    if (c->owns_buf && c->color) free(c->color);
    free(c->zbuf);
    c->w = w; c->h = h; c->stride = w;
    if (ext_argb) { c->color = ext_argb; c->owns_buf = 0; }
    else { c->color = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t)); c->owns_buf = 1; }
    c->zbuf = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    c->vp_w = w; c->vp_h = h;
    return (c->color && c->zbuf) ? 0 : -1;
}

static int can_use_bridge(const mesa_sw_ctx_t *c) {
    if (!c || c->force_sw || !c->use_x64_bridge) return 0;
    if (c->w > 512 || c->h > 512) return 0;
    return mesa_pv_read(PV_MESA_AUTH_STATE) != 0U;
}

void mesa_ctx_clear(mesa_sw_ctx_t *c, uint32_t mask) {
    if (!c || !c->color) return;
    c->tri_cnt = 0;
    int clear_c = (mask & 0x00004000U) != 0U;
    int clear_d = (mask & 0x00000100U) != 0U;

    if (can_use_bridge(c) && clear_c) {
        mesa_req_t r;
        memset(&r, 0, sizeof(r));
        r.buf_va = (uint32_t)(unsigned long)c->color;
        r.zbuf_va = clear_d ? (uint32_t)(unsigned long)c->zbuf : 0U;
        r.a0 = (uint32_t)c->w;
        r.a1 = (uint32_t)c->h;
        r.a2 = (uint32_t)c->stride;
        r.a4 = c->clear_z;
        r.a5 = c->clear_argb;
        r.cmd = c->is_vk ? MESA_CMD_VK_CLEAR : MESA_CMD_CLEAR;
        if (mesa_pv_submit(&r) == 0) return;
    }

    size_t n = (size_t)c->w * (size_t)c->h;
    if (clear_c) {
        for (size_t i = 0; i < n; i++) c->color[i] = c->clear_argb;
    }
    if (clear_d && c->zbuf) {
        for (size_t i = 0; i < n; i++) c->zbuf[i] = c->clear_z;
    }
}

void mesa_ctx_flush(mesa_sw_ctx_t *c) {
    if (!c || c->tri_cnt <= 0) return;
    if (can_use_bridge(c)) {
        uint32_t st = 0U;
        if (c->depth_test)  st |= MESA_TRI_ZTEST;
        if (c->depth_write) st |= MESA_TRI_ZWRITE;
        if (c->smooth_on)   st |= MESA_TRI_GOURAUD;
        if (c->blend_on)    st |= MESA_TRI_BLEND;
        if (c->cull_on)     st |= MESA_TRI_CULL_BACK;
        mesa_req_t r;
        memset(&r, 0, sizeof(r));
        r.buf_va  = (uint32_t)(unsigned long)c->color;
        r.zbuf_va = (uint32_t)(unsigned long)c->zbuf;
        r.pkt_va  = (uint32_t)(unsigned long)c->tri_batch;
        r.pkt_len = (uint32_t)c->tri_cnt;
        r.a0 = (uint32_t)c->w;
        r.a1 = (uint32_t)c->h;
        r.a2 = st;
        r.a3 = (uint32_t)c->stride;
        r.cmd = c->is_vk ? MESA_CMD_VK_DRAW_TRIS : MESA_CMD_DRAW_TRIS;
        if (mesa_pv_submit(&r) >= 0) {
            c->tris_rendered += (uint32_t)c->tri_cnt;
            c->tri_cnt = 0;
            return;
        }
    }
    for (int i = 0; i < c->tri_cnt; i++) {
        sw_raster_tri(c, c->tri_batch[i].v);
    }
    c->tris_rendered += (uint32_t)c->tri_cnt;
    c->tri_cnt = 0;
}

void mesa_ctx_submit_tri(mesa_sw_ctx_t *c, const mesa_vtx_pkt_t v[3]) {
    if (!c) return;
    if (c->tri_cnt >= c->tri_cap) mesa_ctx_flush(c);
    c->tri_batch[c->tri_cnt].v[0] = v[0];
    c->tri_batch[c->tri_cnt].v[1] = v[1];
    c->tri_batch[c->tri_cnt].v[2] = v[2];
    c->tri_cnt++;
}

void mesa_ctx_draw_line(mesa_sw_ctx_t *c, int x0, int y0, int x1, int y1, uint32_t argb) {
    if (!c || !c->color) return;
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int g = 0; g < 4096; g++) {
        if (x0 >= 0 && x0 < c->w && y0 >= 0 && y0 < c->h) {
            c->color[(size_t)y0 * c->stride + (size_t)x0] = argb;
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void mesa_ctx_present(mesa_sw_ctx_t *c, int dst_x, int dst_y) {
    if (!c) return;
    mesa_ctx_flush(c);
    c->frames_rendered++;
    if (can_use_bridge(c)) {
        mesa_req_t r;
        memset(&r, 0, sizeof(r));
        r.buf_va = (uint32_t)(unsigned long)c->color;
        r.a0 = (uint32_t)c->w;
        r.a1 = (uint32_t)c->h;
        r.a2 = (uint32_t)dst_x;
        r.a3 = (uint32_t)dst_y;
        r.a4 = (uint32_t)c->stride;
        r.cmd = MESA_CMD_PRESENT_FB;
        mesa_pv_submit(&r);
    }
}
