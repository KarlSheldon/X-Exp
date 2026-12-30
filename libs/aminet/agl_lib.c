/* Clean-room agl.library v3.1 (StormMesa-compatible OpenGL 1.1 software 3D).
 * On-disk Amiga Hunk shared library (0 B ROM cost).
 * Implements matrix stacks, display lists, ambient+diffuse lighting, and
 * Z-buffered software rasterization of points, lines, triangles, quads, and
 * polygons into an ARGB32 color buffer consumed by aglut.library.
 *
 * Exact StormMesa 3.1 LVO offsets (-30..-2958, 489 entries) plus private
 * context accessor at -2964 for aglu.library / aglut.library.
 */
#include "stormmesa_internal.h"

#define MAX_MAT_STACK 16
#define MAX_VERTS     256
#define MAX_LISTS     64
#define MAX_DL_CMDS   2048

typedef struct {
    float x, y, z;
    float nx, ny, nz;
    float r, g, b, a;
} sm_vert_t;

typedef struct {
    float sx, sy, sz; /* Screen coords + NDC depth [0,1] */
    float r, g, b;
} sm_svert_t;

enum {
    DL_NONE = 0, DL_BEGIN, DL_END, DL_VERTEX, DL_NORMAL, DL_COLOR,
    DL_PUSH, DL_POP, DL_LOADID, DL_TRANS, DL_ROT, DL_SCALE, DL_MAT,
    DL_LIGHT, DL_ENABLE, DL_DISABLE, DL_CALL
};

typedef struct {
    UBYTE op;
    UBYTE pad;
    UWORD u0;
    ULONG u1;
    float f[4];
} dl_cmd_t;

typedef struct {
    dl_cmd_t *cmds;
    ULONG cnt;
    ULONG cap;
} dl_list_t;

static sm_ctx_t g_ctx;
static float g_mv[MAX_MAT_STACK][16];
static float g_pr[MAX_MAT_STACK][16];
static int   g_mv_top = 0, g_pr_top = 0;
static ULONG g_mat_mode = GL_MODELVIEW;
static int   g_vp_x = 0, g_vp_y = 0, g_vp_w = 320, g_vp_h = 240;
static float g_clr_r = 0.0f, g_clr_g = 0.0f, g_clr_b = 0.0f, g_clr_a = 1.0f;
static BOOL  g_depth_test = FALSE;
static BOOL  g_lighting = FALSE;
static BOOL  g_light_en[2] = { TRUE, FALSE };
static float g_light_pos[2][4] = { { 0.0f, 0.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 1.0f, 0.0f } };
static float g_light_amb[2][4] = { { 0.25f, 0.25f, 0.25f, 1.0f }, { 0.1f, 0.1f, 0.1f, 1.0f } };
static float g_light_dif[2][4] = { { 0.85f, 0.85f, 0.85f, 1.0f }, { 0.5f, 0.5f, 0.5f, 1.0f } };
static float g_mat_amb[4] = { 0.25f, 0.25f, 0.25f, 1.0f };
static float g_mat_dif[4] = { 0.8f, 0.8f, 0.8f, 1.0f };
static float g_cur_nx = 0.0f, g_cur_ny = 0.0f, g_cur_nz = 1.0f;
static float g_cur_r = 1.0f, g_cur_g = 1.0f, g_cur_b = 1.0f, g_cur_a = 1.0f;
static BOOL  g_in_begin = FALSE;
static ULONG g_prim_mode = GL_TRIANGLES;
static sm_vert_t g_verts[MAX_VERTS];
static int   g_nverts = 0;

static dl_list_t g_lists[MAX_LISTS];
static ULONG g_next_list = 1;
static ULONG g_rec_list = 0;
static ULONG g_rec_mode = 0;

/* Matrix math (column-major 4x4, standard OpenGL) */
static void mat_id(float m[16]) {
    memset(m, 0, sizeof(float) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void mat_mul(float out[16], const float a[16], const float b[16]) {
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

static float *cur_mat(void) {
    return (g_mat_mode == GL_PROJECTION) ? g_pr[g_pr_top] : g_mv[g_mv_top];
}

static void xform_pt(const float m[16], float x, float y, float z, float o[4]) {
    o[0] = m[0]*x + m[4]*y + m[8]*z  + m[12];
    o[1] = m[1]*x + m[5]*y + m[9]*z  + m[13];
    o[2] = m[2]*x + m[6]*y + m[10]*z + m[14];
    o[3] = m[3]*x + m[7]*y + m[11]*z + m[15];
}

static void xform_dir(const float m[16], float x, float y, float z, float o[3]) {
    o[0] = m[0]*x + m[4]*y + m[8]*z;
    o[1] = m[1]*x + m[5]*y + m[9]*z;
    o[2] = m[2]*x + m[6]*y + m[10]*z;
    float len = sm_sqrt(o[0]*o[0] + o[1]*o[1] + o[2]*o[2]);
    if (len > 1e-6f) { o[0] /= len; o[1] /= len; o[2] /= len; }
}

static inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

static ULONG pack_rgb(float r, float g, float b) {
    ULONG ri = (ULONG)(clamp01(r) * 255.0f);
    ULONG gi = (ULONG)(clamp01(g) * 255.0f);
    ULONG bi = (ULONG)(clamp01(b) * 255.0f);
    return 0xFF000000UL | (ri << 16) | (gi << 8) | bi;
}

static void dl_record(UBYTE op, ULONG u1, float f0, float f1, float f2, float f3) {
    if (!g_rec_list || g_rec_list >= MAX_LISTS) return;
    dl_list_t *dl = &g_lists[g_rec_list];
    if (!dl->cmds) {
        dl->cap = 512;
        dl->cmds = (dl_cmd_t *)am_AllocMem(sizeof(dl_cmd_t) * dl->cap, MEMF_PUBLIC | MEMF_CLEAR);
        if (!dl->cmds) return;
    }
    if (dl->cnt >= dl->cap) {
        if (dl->cap >= MAX_DL_CMDS) return;
        ULONG ncap = dl->cap * 2;
        if (ncap > MAX_DL_CMDS) ncap = MAX_DL_CMDS;
        dl_cmd_t *nc = (dl_cmd_t *)am_AllocMem(sizeof(dl_cmd_t) * ncap, MEMF_PUBLIC | MEMF_CLEAR);
        if (!nc) return;
        memcpy(nc, dl->cmds, sizeof(dl_cmd_t) * dl->cnt);
        am_FreeMem(dl->cmds, sizeof(dl_cmd_t) * dl->cap);
        dl->cmds = nc;
        dl->cap = ncap;
    }
    dl_cmd_t *c = &dl->cmds[dl->cnt++];
    c->op = op;
    c->u1 = u1;
    c->f[0] = f0; c->f[1] = f1; c->f[2] = f2; c->f[3] = f3;
}

static void sm_resize(ULONG w, ULONG h) {
    if (w < 16) w = 16;
    if (h < 16) h = 16;
    if (w > 1024) w = 1024;
    if (h > 768) h = 768;
    if (g_ctx.width == w && g_ctx.height == h && g_ctx.argb && g_ctx.zbuf) return;
    if (g_ctx.argb) { am_FreeMem(g_ctx.argb, g_ctx.width * g_ctx.height * 4UL); g_ctx.argb = NULL; }
    if (g_ctx.zbuf) { am_FreeMem(g_ctx.zbuf, g_ctx.width * g_ctx.height * 4UL); g_ctx.zbuf = NULL; }
    g_ctx.width = w;
    g_ctx.height = h;
    g_ctx.argb = (ULONG *)am_AllocMem(w * h * 4UL, MEMF_PUBLIC | MEMF_CLEAR);
    g_ctx.zbuf = (float *)am_AllocMem(w * h * 4UL, MEMF_PUBLIC | MEMF_CLEAR);
    g_vp_x = 0; g_vp_y = 0; g_vp_w = (int)w; g_vp_h = (int)h;
}

static void plot_px(int x, int y, float z, ULONG col) {
    if (!g_ctx.argb || x < 0 || y < 0 || x >= (int)g_ctx.width || y >= (int)g_ctx.height) return;
    ULONG idx = (ULONG)y * g_ctx.width + (ULONG)x;
    if (g_depth_test && g_ctx.zbuf) {
        if (z < 0.0f || z > 1.0f || z > g_ctx.zbuf[idx]) return;
        g_ctx.zbuf[idx] = z;
    }
    g_ctx.argb[idx] = col;
}

static void draw_line(const sm_svert_t *a, const sm_svert_t *b) {
    float dx = b->sx - a->sx, dy = b->sy - a->sy;
    int steps = (int)(sm_fabs(dx) > sm_fabs(dy) ? sm_fabs(dx) : sm_fabs(dy));
    if (steps <= 0) { plot_px((int)a->sx, (int)a->sy, a->sz, pack_rgb(a->r, a->g, a->b)); return; }
    if (steps > 2048) steps = 2048;
    float inv = 1.0f / (float)steps;
    for (int i = 0; i <= steps; i++) {
        float t = (float)i * inv;
        plot_px((int)(a->sx + dx * t), (int)(a->sy + dy * t),
                a->sz + (b->sz - a->sz) * t,
                pack_rgb(a->r + (b->r - a->r)*t, a->g + (b->g - a->g)*t, a->b + (b->b - a->b)*t));
    }
}

static void draw_tri(const sm_svert_t *v0, const sm_svert_t *v1, const sm_svert_t *v2) {
    if (!g_ctx.argb) return;
    float x0 = v0->sx, y0 = v0->sy, x1 = v1->sx, y1 = v1->sy, x2 = v2->sx, y2 = v2->sy;
    float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (sm_fabs(area) < 0.25f) return;
    float inv_a = 1.0f / area;

    int minx = (int)(x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2));
    int maxx = (int)(x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2)) + 1;
    int miny = (int)(y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2));
    int maxy = (int)(y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2)) + 1;
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= (int)g_ctx.width) maxx = (int)g_ctx.width - 1;
    if (maxy >= (int)g_ctx.height) maxy = (int)g_ctx.height - 1;

    ULONG flat_col = pack_rgb((v0->r + v1->r + v2->r) * 0.3333f,
                              (v0->g + v1->g + v2->g) * 0.3333f,
                              (v0->b + v1->b + v2->b) * 0.3333f);
    for (int y = miny; y <= maxy; y++) {
        float py = (float)y + 0.5f;
        ULONG row = (ULONG)y * g_ctx.width;
        for (int x = minx; x <= maxx; x++) {
            float px = (float)x + 0.5f;
            float w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) * inv_a;
            float w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) * inv_a;
            float w2 = 1.0f - w0 - w1;
            if (w0 >= -0.001f && w1 >= -0.001f && w2 >= -0.001f) {
                float z = w0 * v0->sz + w1 * v1->sz + w2 * v2->sz;
                ULONG idx = row + (ULONG)x;
                if (g_depth_test && g_ctx.zbuf) {
                    if (z < 0.0f || z > 1.0f || z > g_ctx.zbuf[idx]) continue;
                    g_ctx.zbuf[idx] = z;
                }
                g_ctx.argb[idx] = flat_col;
            }
        }
    }
}

static BOOL project_vert(const sm_vert_t *v, sm_svert_t *out) {
    float eye[4], clip[4];
    xform_pt(g_mv[g_mv_top], v->x, v->y, v->z, eye);
    xform_pt(g_pr[g_pr_top], eye[0], eye[1], eye[2], clip);
    if (clip[3] <= 0.0001f) return FALSE;
    float invw = 1.0f / clip[3];
    float nx = clip[0] * invw, ny = clip[1] * invw, nz = clip[2] * invw;
    out->sx = (float)g_vp_x + (nx * 0.5f + 0.5f) * (float)g_vp_w;
    out->sy = (float)g_vp_y + (0.5f - ny * 0.5f) * (float)g_vp_h;
    out->sz = nz * 0.5f + 0.5f;
    if (g_lighting) {
        float en[3];
        xform_dir(g_mv[g_mv_top], v->nx, v->ny, v->nz, en);
        float rr = g_mat_amb[0] * 0.35f;
        float gg = g_mat_amb[1] * 0.35f;
        float bb = g_mat_amb[2] * 0.35f;
        for (int li = 0; li < 2; li++) {
            if (!g_light_en[li]) continue;
            float lx = g_light_pos[li][0], ly = g_light_pos[li][1], lz = g_light_pos[li][2];
            if (g_light_pos[li][3] != 0.0f) { lx -= eye[0]; ly -= eye[1]; lz -= eye[2]; }
            float ll = sm_sqrt(lx*lx + ly*ly + lz*lz);
            if (ll > 1e-6f) { lx /= ll; ly /= ll; lz /= ll; }
            float ndotl = en[0]*lx + en[1]*ly + en[2]*lz;
            if (ndotl < 0.0f) ndotl = -ndotl * 0.35f; /* Soft two-sided fill for clock hands */
            rr += g_mat_amb[0] * g_light_amb[li][0] + g_mat_dif[0] * g_light_dif[li][0] * ndotl;
            gg += g_mat_amb[1] * g_light_amb[li][1] + g_mat_dif[1] * g_light_dif[li][1] * ndotl;
            bb += g_mat_amb[2] * g_light_amb[li][2] + g_mat_dif[2] * g_light_dif[li][2] * ndotl;
        }
        out->r = clamp01(rr);
        out->g = clamp01(gg);
        out->b = clamp01(bb);
    } else {
        out->r = v->r; out->g = v->g; out->b = v->b;
    }
    return TRUE;
}

static void exec_begin(ULONG mode) { g_prim_mode = mode; g_nverts = 0; g_in_begin = TRUE; }
static void exec_end(void) {
    if (!g_in_begin) return;
    g_in_begin = FALSE;
    sm_svert_t sv[MAX_VERTS];
    int ok_cnt = 0;
    for (int i = 0; i < g_nverts; i++) {
        if (project_vert(&g_verts[i], &sv[ok_cnt])) ok_cnt++;
    }
    if (ok_cnt == 0) return;
    switch (g_prim_mode) {
        case GL_POINTS:
            for (int i = 0; i < ok_cnt; i++) plot_px((int)sv[i].sx, (int)sv[i].sy, sv[i].sz, pack_rgb(sv[i].r, sv[i].g, sv[i].b));
            break;
        case GL_LINES:
            for (int i = 0; i + 1 < ok_cnt; i += 2) draw_line(&sv[i], &sv[i + 1]);
            break;
        case GL_LINE_STRIP:
            for (int i = 0; i + 1 < ok_cnt; i++) draw_line(&sv[i], &sv[i + 1]);
            break;
        case GL_LINE_LOOP:
            for (int i = 0; i + 1 < ok_cnt; i++) draw_line(&sv[i], &sv[i + 1]);
            if (ok_cnt > 2) draw_line(&sv[ok_cnt - 1], &sv[0]);
            break;
        case GL_TRIANGLES:
            for (int i = 0; i + 2 < ok_cnt; i += 3) draw_tri(&sv[i], &sv[i + 1], &sv[i + 2]);
            break;
        case GL_TRIANGLE_STRIP:
            for (int i = 0; i + 2 < ok_cnt; i++) {
                if (i & 1) draw_tri(&sv[i + 1], &sv[i], &sv[i + 2]);
                else draw_tri(&sv[i], &sv[i + 1], &sv[i + 2]);
            }
            break;
        case GL_TRIANGLE_FAN:
        case GL_POLYGON:
            for (int i = 1; i + 1 < ok_cnt; i++) draw_tri(&sv[0], &sv[i], &sv[i + 1]);
            break;
        case GL_QUADS:
            for (int i = 0; i + 3 < ok_cnt; i += 4) {
                draw_tri(&sv[i], &sv[i + 1], &sv[i + 2]);
                draw_tri(&sv[i], &sv[i + 2], &sv[i + 3]);
            }
            break;
        case GL_QUAD_STRIP:
            for (int i = 0; i + 3 < ok_cnt; i += 2) {
                draw_tri(&sv[i], &sv[i + 1], &sv[i + 3]);
                draw_tri(&sv[i], &sv[i + 3], &sv[i + 2]);
            }
            break;
        default: break;
    }
    g_nverts = 0;
}

static void exec_vertex3f(float x, float y, float z) {
    if (!g_in_begin || g_nverts >= MAX_VERTS) return;
    sm_vert_t *v = &g_verts[g_nverts++];
    v->x = x; v->y = y; v->z = z;
    v->nx = g_cur_nx; v->ny = g_cur_ny; v->nz = g_cur_nz;
    v->r = g_cur_r; v->g = g_cur_g; v->b = g_cur_b; v->a = g_cur_a;
}

static void exec_push(void) {
    if (g_mat_mode == GL_PROJECTION) {
        if (g_pr_top + 1 < MAX_MAT_STACK) { memcpy(g_pr[g_pr_top + 1], g_pr[g_pr_top], 64); g_pr_top++; }
    } else {
        if (g_mv_top + 1 < MAX_MAT_STACK) { memcpy(g_mv[g_mv_top + 1], g_mv[g_mv_top], 64); g_mv_top++; }
    }
}
static void exec_pop(void) {
    if (g_mat_mode == GL_PROJECTION) { if (g_pr_top > 0) g_pr_top--; }
    else { if (g_mv_top > 0) g_mv_top--; }
}
static void exec_trans(float x, float y, float z) {
    float t[16]; mat_id(t); t[12] = x; t[13] = y; t[14] = z;
    mat_mul(cur_mat(), cur_mat(), t);
}
static void exec_scale(float x, float y, float z) {
    float s[16]; mat_id(s); s[0] = x; s[5] = y; s[10] = z;
    mat_mul(cur_mat(), cur_mat(), s);
}
static void exec_rot(float deg, float x, float y, float z) {
    float len = sm_sqrt(x*x + y*y + z*z);
    if (len < 1e-6f) return;
    x /= len; y /= len; z /= len;
    float rad = deg * (float)(SM_PI / 180.0);
    float c = sm_cos(rad), s = sm_sin(rad), ic = 1.0f - c;
    float r[16]; mat_id(r);
    r[0] = x*x*ic + c;   r[4] = x*y*ic - z*s; r[8]  = x*z*ic + y*s;
    r[1] = y*x*ic + z*s; r[5] = y*y*ic + c;   r[9]  = y*z*ic - x*s;
    r[2] = z*x*ic - y*s; r[6] = z*y*ic + x*s; r[10] = z*z*ic + c;
    mat_mul(cur_mat(), cur_mat(), r);
}
static void exec_lightfv(ULONG light, ULONG pname, const float *p) {
    if (!p) return;
    int li = (light == GL_LIGHT1) ? 1 : 0;
    if (pname == GL_POSITION) memcpy(g_light_pos[li], p, 16);
    else if (pname == GL_AMBIENT) memcpy(g_light_amb[li], p, 16);
    else if (pname == GL_DIFFUSE || pname == GL_SPECULAR) memcpy(g_light_dif[li], p, 16);
}
static void exec_materialfv(ULONG face, ULONG pname, const float *p) {
    (void)face;
    if (!p) return;
    if (pname == GL_AMBIENT) memcpy(g_mat_amb, p, 16);
    else if (pname == GL_DIFFUSE) memcpy(g_mat_dif, p, 16);
    else if (pname == GL_AMBIENT_AND_DIFFUSE) { memcpy(g_mat_amb, p, 16); memcpy(g_mat_dif, p, 16); }
}

static void exec_call_list(ULONG id, int depth) {
    if (!id || id >= MAX_LISTS || depth > 8 || !g_lists[id].cmds) return;
    dl_list_t *dl = &g_lists[id];
    for (ULONG i = 0; i < dl->cnt; i++) {
        dl_cmd_t *c = &dl->cmds[i];
        switch (c->op) {
            case DL_BEGIN:   exec_begin(c->u1); break;
            case DL_END:     exec_end(); break;
            case DL_VERTEX:  exec_vertex3f(c->f[0], c->f[1], c->f[2]); break;
            case DL_NORMAL:  g_cur_nx = c->f[0]; g_cur_ny = c->f[1]; g_cur_nz = c->f[2]; break;
            case DL_COLOR:   g_cur_r = c->f[0]; g_cur_g = c->f[1]; g_cur_b = c->f[2]; g_cur_a = c->f[3]; break;
            case DL_PUSH:    exec_push(); break;
            case DL_POP:     exec_pop(); break;
            case DL_LOADID:  mat_id(cur_mat()); break;
            case DL_TRANS:   exec_trans(c->f[0], c->f[1], c->f[2]); break;
            case DL_ROT:     exec_rot(c->f[0], c->f[1], c->f[2], c->f[3]); break;
            case DL_SCALE:   exec_scale(c->f[0], c->f[1], c->f[2]); break;
            case DL_MAT:     exec_materialfv(GL_FRONT_AND_BACK, c->u1, c->f); break;
            case DL_LIGHT:   exec_lightfv(GL_LIGHT0, c->u1, c->f); break;
            case DL_ENABLE:  if (c->u1 == GL_DEPTH_TEST) g_depth_test = TRUE; else if (c->u1 == GL_LIGHTING) g_lighting = TRUE; break;
            case DL_DISABLE: if (c->u1 == GL_DEPTH_TEST) g_depth_test = FALSE; else if (c->u1 == GL_LIGHTING) g_lighting = FALSE; break;
            case DL_CALL:    exec_call_list(c->u1, depth + 1); break;
            default: break;
        }
    }
}

/* Public C entry points */
void c_glClearColor(double r, double g, double b, double a) {
    g_clr_r = (float)r; g_clr_g = (float)g; g_clr_b = (float)b; g_clr_a = (float)a;
}
void c_glClear(ULONG mask) {
    if (!g_ctx.argb) sm_resize(320, 240);
    ULONG n = g_ctx.width * g_ctx.height;
    if ((mask & GL_COLOR_BUFFER_BIT) && g_ctx.argb) {
        ULONG bg = pack_rgb(g_clr_r, g_clr_g, g_clr_b);
        for (ULONG i = 0; i < n; i++) g_ctx.argb[i] = bg;
    }
    if ((mask & GL_DEPTH_BUFFER_BIT) && g_ctx.zbuf) {
        for (ULONG i = 0; i < n; i++) g_ctx.zbuf[i] = 1.0f;
    }
}
void c_glEnable(ULONG cap) {
    if (g_rec_list) dl_record(DL_ENABLE, cap, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    if (cap == GL_DEPTH_TEST) g_depth_test = TRUE;
    else if (cap == GL_LIGHTING) g_lighting = TRUE;
    else if (cap == GL_LIGHT0) g_light_en[0] = TRUE;
    else if (cap == GL_LIGHT1) g_light_en[1] = TRUE;
}
void c_glDisable(ULONG cap) {
    if (g_rec_list) dl_record(DL_DISABLE, cap, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    if (cap == GL_DEPTH_TEST) g_depth_test = FALSE;
    else if (cap == GL_LIGHTING) g_lighting = FALSE;
    else if (cap == GL_LIGHT0) g_light_en[0] = FALSE;
    else if (cap == GL_LIGHT1) g_light_en[1] = FALSE;
}
void c_glMatrixMode(ULONG mode) { g_mat_mode = mode; }
void c_glViewport(LONG x, LONG y, LONG w, LONG h) { g_vp_x = (int)x; g_vp_y = (int)y; g_vp_w = (int)w; g_vp_h = (int)h; }
void c_glFrustum(double l, double r, double b, double t, double n, double f) {
    float rl = (float)(r - l), tb = (float)(t - b), fn = (float)(f - n);
    if (sm_fabs(rl) < 1e-6f || sm_fabs(tb) < 1e-6f || sm_fabs(fn) < 1e-6f) return;
    float m[16]; memset(m, 0, sizeof(m));
    m[0]  = (2.0f * (float)n) / rl;
    m[5]  = (2.0f * (float)n) / tb;
    m[8]  = (float)(r + l) / rl;
    m[9]  = (float)(t + b) / tb;
    m[10] = -(float)(f + n) / fn;
    m[11] = -1.0f;
    m[14] = -(2.0f * (float)f * (float)n) / fn;
    mat_mul(cur_mat(), cur_mat(), m);
}
void c_glOrtho(double l, double r, double b, double t, double n, double f) {
    float rl = (float)(r - l), tb = (float)(t - b), fn = (float)(f - n);
    if (sm_fabs(rl) < 1e-6f || sm_fabs(tb) < 1e-6f || sm_fabs(fn) < 1e-6f) return;
    float m[16]; mat_id(m);
    m[0]  = 2.0f / rl;
    m[5]  = 2.0f / tb;
    m[10] = -2.0f / fn;
    m[12] = -(float)(r + l) / rl;
    m[13] = -(float)(t + b) / tb;
    m[14] = -(float)(f + n) / fn;
    mat_mul(cur_mat(), cur_mat(), m);
}
void c_glPushMatrix(void) {
    if (g_rec_list) dl_record(DL_PUSH, 0, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_push();
}
void c_glPopMatrix(void) {
    if (g_rec_list) dl_record(DL_POP, 0, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_pop();
}
void c_glLoadIdentity(void) {
    if (g_rec_list) dl_record(DL_LOADID, 0, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    mat_id(cur_mat());
}
void c_glRotatef(double ang, double x, double y, double z) {
    if (g_rec_list) dl_record(DL_ROT, 0, (float)ang, (float)x, (float)y, (float)z);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_rot((float)ang, (float)x, (float)y, (float)z);
}
void c_glScalef(double x, double y, double z) {
    if (g_rec_list) dl_record(DL_SCALE, 0, (float)x, (float)y, (float)z, 0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_scale((float)x, (float)y, (float)z);
}
void c_glTranslatef(double x, double y, double z) {
    if (g_rec_list) dl_record(DL_TRANS, 0, (float)x, (float)y, (float)z, 0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_trans((float)x, (float)y, (float)z);
}
ULONG c_glGenLists(LONG range) {
    if (range <= 0 || g_next_list + (ULONG)range >= MAX_LISTS) return 0;
    ULONG base = g_next_list;
    g_next_list += (ULONG)range;
    return base;
}
void c_glNewList(ULONG list, ULONG mode) {
    if (!list || list >= MAX_LISTS) return;
    g_lists[list].cnt = 0;
    g_rec_list = list;
    g_rec_mode = mode;
}
void c_glEndList(void) { g_rec_list = 0; g_rec_mode = 0; }
void c_glCallList(ULONG list) {
    if (g_rec_list) dl_record(DL_CALL, list, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_call_list(list, 0);
}
void c_glBegin(ULONG mode) {
    if (g_rec_list) dl_record(DL_BEGIN, mode, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_begin(mode);
}
void c_glEnd(void) {
    if (g_rec_list) dl_record(DL_END, 0, 0,0,0,0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_end();
}
void c_glVertex3f(double x, double y, double z) {
    if (g_rec_list) dl_record(DL_VERTEX, 0, (float)x, (float)y, (float)z, 0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_vertex3f((float)x, (float)y, (float)z);
}
void c_glVertex2f(double x, double y) { c_glVertex3f(x, y, 0.0); }
void c_glNormal3f(double x, double y, double z) {
    if (g_rec_list) dl_record(DL_NORMAL, 0, (float)x, (float)y, (float)z, 0);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    g_cur_nx = (float)x; g_cur_ny = (float)y; g_cur_nz = (float)z;
}
void c_glColor4f(double r, double g, double b, double a) {
    if (g_rec_list) dl_record(DL_COLOR, 0, (float)r, (float)g, (float)b, (float)a);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    g_cur_r = (float)r; g_cur_g = (float)g; g_cur_b = (float)b; g_cur_a = (float)a;
}
void c_glColor3f(double r, double g, double b) { c_glColor4f(r, g, b, 1.0); }
void c_glLightfv(ULONG light, ULONG pname, const float *params) {
    if (g_rec_list && params) dl_record(DL_LIGHT, pname, params[0], params[1], params[2], params[3]);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_lightfv(light, pname, params);
}
void c_glMaterialfv(ULONG face, ULONG pname, const float *params) {
    if (g_rec_list && params) dl_record(DL_MAT, pname, params[0], params[1], params[2], params[3]);
    if (g_rec_list && g_rec_mode == GL_COMPILE) return;
    exec_materialfv(face, pname, params);
}
void c_glNoop(void) {}
void c_registerGL(APTR ptr) { (void)ptr; }

/* Bridge callbacks exposed via sm_ctx_t to aglu.library & aglut.library */
static void sm_cb_begin(ULONG mode) { c_glBegin(mode); }
static void sm_cb_end(void) { c_glEnd(); }
static void sm_cb_vertex3f(double x, double y, double z) { c_glVertex3f(x, y, z); }
static void sm_cb_normal3f(double x, double y, double z) { c_glNormal3f(x, y, z); }
static void sm_cb_color4f(double r, double g, double b, double a) { c_glColor4f(r, g, b, a); }
static void sm_cb_mult_mat(const float m[16]) { mat_mul(cur_mat(), cur_mat(), m); }

sm_ctx_t *c_agl_get_ctx(void) { return &g_ctx; }

struct Library *agl_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 3;
    lib->lib_Revision = 1;
    memset(&g_ctx, 0, sizeof(g_ctx));
    memset(g_lists, 0, sizeof(g_lists));
    g_ctx.magic = SM_CTX_MAGIC;
    g_ctx.fn_begin       = sm_cb_begin;
    g_ctx.fn_end         = sm_cb_end;
    g_ctx.fn_vertex3f    = sm_cb_vertex3f;
    g_ctx.fn_normal3f    = sm_cb_normal3f;
    g_ctx.fn_color4f     = sm_cb_color4f;
    g_ctx.fn_resize      = sm_resize;
    g_ctx.fn_mult_matrix = sm_cb_mult_mat;
    g_ctx.fn_frustum     = c_glFrustum;
    g_ctx.fn_ortho       = c_glOrtho;
    g_ctx.fn_clear       = c_glClear;
    for (int i = 0; i < MAX_MAT_STACK; i++) { mat_id(g_mv[i]); mat_id(g_pr[i]); }
    g_mv_top = g_pr_top = 0;
    g_next_list = 1;
    g_rec_list = 0;
    return lib;
}

AMINET_LIB_BASE_STUBS(agl, agl_init)
LVO_FN0(_agl_noop, c_glNoop)
LVO_FN1(_agl_reg,  c_registerGL, "%a0")
LVO_FP4(_agl_ccol, c_glClearColor)
LVO_FN1(_agl_clr,  c_glClear, "%d0")
LVO_FN1(_agl_en,   c_glEnable, "%d0")
LVO_FN1(_agl_dis,  c_glDisable, "%d0")
LVO_FN1(_agl_mm,   c_glMatrixMode, "%d0")
LVO_FP6(_agl_fru,  c_glFrustum)
LVO_FP6(_agl_ort,  c_glOrtho)
LVO_FN4(_agl_vp,   c_glViewport, "%d0", "%d1", "%d2", "%d3")
LVO_FN0(_agl_push, c_glPushMatrix)
LVO_FN0(_agl_pop,  c_glPopMatrix)
LVO_FN0(_agl_id,   c_glLoadIdentity)
LVO_FP4(_agl_rot,  c_glRotatef)
LVO_FP3(_agl_scl,  c_glScalef)
LVO_FP3(_agl_trn,  c_glTranslatef)
LVO_FN1(_agl_genl, c_glGenLists, "%d0")
LVO_FN2(_agl_newl, c_glNewList, "%d0", "%d1")
LVO_FN0(_agl_endl, c_glEndList)
LVO_FN1(_agl_cal,  c_glCallList, "%d0")
LVO_FN1(_agl_beg,  c_glBegin, "%d0")
LVO_FN0(_agl_end,  c_glEnd)
LVO_FP2(_agl_v2f,  c_glVertex2f)
LVO_FP3(_agl_v3f,  c_glVertex3f)
LVO_FP3(_agl_n3f,  c_glNormal3f)
LVO_FP3(_agl_c3f,  c_glColor3f)
LVO_FP4(_agl_c4f,  c_glColor4f)
LVO_FN3(_agl_lfv,  c_glLightfv, "%d0", "%d1", "%a0")
LVO_FN3(_agl_mfv,  c_glMaterialfv, "%d0", "%d1", "%a0")
LVO_FN0(_agl_ctx,  c_agl_get_ctx)

/* Exact 489-entry StormMesa 3.1 agl.library jump table (-30..-2958) + -2964 ctx */
#define N4 (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop
#define N10 (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, \
            (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop
#define N25 N10, N10, N4, (ULONG)_agl_noop
#define N50 N25, N25

static const ULONG g_agl_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_agl_open_entry, (ULONG)_agl_close_entry, (ULONG)_agl_expunge_entry, (ULONG)_agl_extfunc_entry,
    /* idx 0..24: -30..-174 */
    (ULONG)_agl_reg, /* -30 registerGL */
    N4, N10, N10, /* -36..-174 (24 slots) */
    /* idx 25..49: -180..-324 */
    (ULONG)_agl_noop, /* -180 */
    (ULONG)_agl_ccol, /* -186 glClearColor */
    (ULONG)_agl_clr,  /* -192 glClear */
    N10, N10, (ULONG)_agl_noop, /* -198..-318 (21 slots) */
    (ULONG)_agl_en,   /* -324 glEnable */
    /* idx 50..74: -330..-474 */
    (ULONG)_agl_dis,  /* -330 glDisable */
    N10, N10, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, /* -336..-468 (23 slots) */
    (ULONG)_agl_mm,   /* -474 glMatrixMode */
    /* idx 75..99: -480..-624 */
    (ULONG)_agl_ort,  /* -480 glOrtho */
    (ULONG)_agl_fru,  /* -486 glFrustum */
    (ULONG)_agl_vp,   /* -492 glViewport */
    (ULONG)_agl_push, /* -498 glPushMatrix */
    (ULONG)_agl_pop,  /* -504 glPopMatrix */
    (ULONG)_agl_id,   /* -510 glLoadIdentity */
    N4, (ULONG)_agl_noop, /* -516..-540 (5 slots) */
    (ULONG)_agl_rot,  /* -546 glRotatef */
    (ULONG)_agl_scl,  /* -552 glScaled */
    (ULONG)_agl_scl,  /* -558 glScalef */
    (ULONG)_agl_trn,  /* -564 glTranslated */
    (ULONG)_agl_trn,  /* -570 glTranslatef */
    (ULONG)_agl_noop, (ULONG)_agl_noop, /* -576..-582 */
    (ULONG)_agl_genl, /* -588 glGenLists */
    (ULONG)_agl_newl, /* -594 glNewList */
    (ULONG)_agl_endl, /* -600 glEndList */
    (ULONG)_agl_cal,  /* -606 glCallList */
    (ULONG)_agl_noop, (ULONG)_agl_noop, /* -612..-618 */
    (ULONG)_agl_beg,  /* -624 glBegin */
    /* idx 100..124: -630..-774 */
    (ULONG)_agl_end,  /* -630 glEnd */
    (ULONG)_agl_v2f,  /* -636 glVertex2d */
    (ULONG)_agl_v2f,  /* -642 glVertex2f */
    (ULONG)_agl_noop, (ULONG)_agl_noop, /* -648..-654 */
    (ULONG)_agl_v3f,  /* -660 glVertex3d */
    (ULONG)_agl_v3f,  /* -666 glVertex3f */
    N10, N4, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, /* -672..-774 (18 slots) */
    /* idx 125..149: -780..-924 */
    (ULONG)_agl_noop, (ULONG)_agl_noop, /* -780..-786 */
    (ULONG)_agl_n3f,  /* -792 glNormal3f */
    N10, N4, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, (ULONG)_agl_noop, /* -798..-906 (19 slots) */
    (ULONG)_agl_c3f,  /* -912 glColor3f */
    (ULONG)_agl_noop, (ULONG)_agl_noop, /* -918..-924 */
    /* idx 150..174: -930..-1074 */
    N4, (ULONG)_agl_noop, /* -930..-954 (5 slots) */
    (ULONG)_agl_c4f,  /* -960 glColor4f */
    N10, N4, N4, (ULONG)_agl_noop, /* -966..-1074 (19 slots) */
    /* idx 175..254: -1080..-1554 (80 slots) */
    N50, N25, N4, (ULONG)_agl_noop,
    /* idx 255..269: -1560..-1644 */
    (ULONG)_agl_lfv,  /* -1560 glLightfv */
    N4, N4, (ULONG)_agl_noop, /* -1566..-1614 (9 slots) */
    (ULONG)_agl_mfv,  /* -1620 glMaterialfv */
    N4, /* -1626..-1644 (4 slots) */
    /* idx 270..488: -1650..-2958 (219 slots) */
    N50, N50, N50, N50, N10, N4, N4, (ULONG)_agl_noop,
    /* idx 489: -2964 private sm_ctx_t* accessor */
    (ULONG)_agl_ctx,
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(agl, "agl.library", "agl 3.1 (Clean-Room StormMesa)", 3)
