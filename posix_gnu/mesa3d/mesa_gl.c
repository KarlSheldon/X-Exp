#include <GL/gl.h>
#include <GL/glx.h>
#include <mesa/mesa_pv.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_GL_OBJS 64

typedef struct {
    int   used;
    void *data;
    size_t size;
} gl_buf_obj_t;

typedef struct {
    int  used;
    int  type;
    int  compiled;
    int  linked;
} gl_shader_obj_t;

typedef struct {
    int       used;
    int       w, h;
    uint32_t *pixels;
} gl_tex_obj_t;

static mesa_sw_ctx_t   *g_cur = NULL;
static gl_buf_obj_t     g_bufs[MAX_GL_OBJS];
static gl_shader_obj_t  g_shaders[MAX_GL_OBJS];
static gl_shader_obj_t  g_progs[MAX_GL_OBJS];
static gl_tex_obj_t     g_texs[MAX_GL_OBJS];
static GLuint           g_bound_array = 0, g_bound_elem = 0;
static GLuint           g_bound_tex = 0, g_cur_prog = 0;
static const GLfloat   *g_va_pos = NULL;
static GLint            g_va_pos_size = 3;
static GLsizei          g_va_pos_stride = 0;
static const GLfloat   *g_va_col = NULL;
static GLint            g_va_col_size = 4;
static GLsizei          g_va_col_stride = 0;
static int              g_va_pos_en = 0, g_va_col_en = 0;

void *aiXGLCreateContext(int w, int h, uint32_t *ext_argb) {
    return mesa_ctx_create(w, h, ext_argb);
}
void aiXGLDestroyContext(void *ctx) {
    if (g_cur == (mesa_sw_ctx_t *)ctx) g_cur = NULL;
    mesa_ctx_destroy((mesa_sw_ctx_t *)ctx);
}
void aiXGLMakeCurrent(void *ctx) {
    g_cur = (mesa_sw_ctx_t *)ctx;
}
void aiXGLSwapPresent(void *ctx, int dst_x, int dst_y) {
    mesa_ctx_present((mesa_sw_ctx_t *)ctx, dst_x, dst_y);
}
void aiXGLSetForceSW(int force_sw) {
    if (g_cur) g_cur->force_sw = force_sw ? 1 : 0;
}

static uint32_t pack_argb(float r, float g, float b, float a) {
    if (r < 0.0f) r = 0.0f; if (r > 1.0f) r = 1.0f;
    if (g < 0.0f) g = 0.0f; if (g > 1.0f) g = 1.0f;
    if (b < 0.0f) b = 0.0f; if (b > 1.0f) b = 1.0f;
    if (a < 0.0f) a = 0.0f; if (a > 1.0f) a = 1.0f;
    return ((uint32_t)(a * 255.0f) << 24) | ((uint32_t)(r * 255.0f) << 16) |
           ((uint32_t)(g * 255.0f) << 8)  |  (uint32_t)(b * 255.0f);
}

static mesa_vtx_pkt_t xform_vtx(mesa_sw_ctx_t *c, float x, float y, float z,
                                float r, float g, float b, float a) {
    float eye[4], clip[4];
    mesa_mat_transform_pt(c->mv, x, y, z, eye);
    mesa_mat_transform_pt(c->proj, eye[0], eye[1], eye[2], clip);
    float iw = (fabsf(clip[3]) > 1e-6f) ? (1.0f / clip[3]) : 1.0f;
    float ndx = clip[0] * iw, ndy = clip[1] * iw, ndz = clip[2] * iw;

    mesa_vtx_pkt_t v;
    v.sx = c->vp_x + (int32_t)((ndx * 0.5f + 0.5f) * (float)c->vp_w);
    v.sy = c->vp_y + (int32_t)((-ndy * 0.5f + 0.5f) * (float)c->vp_h);
    float zn = (ndz * 0.5f + 0.5f);
    if (zn < 0.0f) zn = 0.0f; if (zn > 1.0f) zn = 1.0f;
    v.sz = (uint32_t)(zn * 16777215.0f);

    if (c->lighting_on) {
        float nx = c->mv[0] * c->cur_nx + c->mv[4] * c->cur_ny + c->mv[8]  * c->cur_nz;
        float ny = c->mv[1] * c->cur_nx + c->mv[5] * c->cur_ny + c->mv[9]  * c->cur_nz;
        float nz = c->mv[2] * c->cur_nx + c->mv[6] * c->cur_ny + c->mv[10] * c->cur_nz;
        float nl = sqrtf(nx * nx + ny * ny + nz * nz);
        if (nl > 1e-5f) { nx /= nl; ny /= nl; nz /= nl; }
        float ndl = nx * c->light_dir[0] + ny * c->light_dir[1] + nz * c->light_dir[2];
        if (ndl < 0.0f) ndl = 0.0f;
        r *= (c->light_amb[0] + c->light_diff[0] * ndl);
        g *= (c->light_amb[1] + c->light_diff[1] * ndl);
        b *= (c->light_amb[2] + c->light_diff[2] * ndl);
    }
    v.argb = pack_argb(r, g, b, a);
    v.u = (int32_t)(c->cur_u * 65536.0f);
    v.v = (int32_t)(c->cur_v * 65536.0f);
    return v;
}

const GLubyte *glGetString(GLenum name) {
    if (name == GL_VENDOR)   return (const GLubyte *)"Mesa / AmI x64";
    if (name == GL_VERSION)  return (const GLubyte *)"3.3 (Compatibility Profile) Mesa 24.3";
    if (name == GL_SHADING_LANGUAGE_VERSION) return (const GLubyte *)"3.30";
    if (name == GL_RENDERER) return (const GLubyte *)(g_cur ? g_cur->renderer_str : "Mesa 24.3 llvmpipe (MC68060)");
    if (name == GL_EXTENSIONS)
        return (const GLubyte *)"GL_ARB_vertex_buffer_object GL_ARB_vertex_array_object GL_ARB_shader_objects GL_ARB_framebuffer_object GL_EXT_bgra";
    return (const GLubyte *)"";
}

GLenum glGetError(void) {
    if (!g_cur) return GL_NO_ERROR;
    GLenum e = g_cur->last_err;
    g_cur->last_err = GL_NO_ERROR;
    return e;
}

void glViewport(GLint x, GLint y, GLsizei w, GLsizei h) {
    if (!g_cur) return;
    g_cur->vp_x = x; g_cur->vp_y = y; g_cur->vp_w = w; g_cur->vp_h = h;
}
void glScissor(GLint x, GLint y, GLsizei w, GLsizei h) {
    if (!g_cur) return;
    g_cur->sc_x = x; g_cur->sc_y = y; g_cur->sc_w = w; g_cur->sc_h = h;
}
void glClearColor(GLclampf r, GLclampf g, GLclampf b, GLclampf a) {
    if (g_cur) g_cur->clear_argb = pack_argb(r, g, b, a);
}
void glClearDepth(GLclampd depth) {
    if (!g_cur) return;
    if (depth < 0.0) depth = 0.0; if (depth > 1.0) depth = 1.0;
    g_cur->clear_z = (uint32_t)(depth * 16777215.0);
}
void glClear(GLbitfield mask) { if (g_cur) mesa_ctx_clear(g_cur, mask); }

static void gl_set_cap(GLenum cap, int on) {
    if (!g_cur) return;
    switch (cap) {
        case GL_DEPTH_TEST:   g_cur->depth_test = on; break;
        case GL_BLEND:        g_cur->blend_on = on; break;
        case GL_CULL_FACE:    g_cur->cull_on = on; break;
        case GL_SCISSOR_TEST: g_cur->scissor_on = on; break;
        case GL_LIGHTING:     g_cur->lighting_on = on; break;
        default: break;
    }
}
void glEnable(GLenum cap)  { gl_set_cap(cap, 1); }
void glDisable(GLenum cap) { gl_set_cap(cap, 0); }
void glShadeModel(GLenum mode) { if (g_cur) g_cur->smooth_on = (mode == GL_SMOOTH); }
void glBlendFunc(GLenum s, GLenum d) { (void)s; (void)d; }
void glDepthFunc(GLenum f) { (void)f; }
void glDepthMask(GLboolean flag) { if (g_cur) g_cur->depth_write = flag ? 1 : 0; }
void glCullFace(GLenum m) { (void)m; }
void glFlush(void)  { if (g_cur) mesa_ctx_flush(g_cur); }
void glFinish(void) { if (g_cur) mesa_ctx_flush(g_cur); }

static float *cur_mat(mesa_sw_ctx_t *c) { return c->mat_mode == 1 ? c->proj : c->mv; }

void glMatrixMode(GLenum mode) {
    if (!g_cur) return;
    g_cur->mat_mode = (mode == GL_PROJECTION) ? 1 : 0;
}
void glLoadIdentity(void) { if (g_cur) mesa_mat_identity(cur_mat(g_cur)); }
void glPushMatrix(void) {
    if (!g_cur) return;
    if (g_cur->mat_mode == 1) {
        if (g_cur->proj_sp < 8) memcpy(g_cur->proj_stack[g_cur->proj_sp++], g_cur->proj, sizeof(g_cur->proj));
    } else {
        if (g_cur->mv_sp < 16) memcpy(g_cur->mv_stack[g_cur->mv_sp++], g_cur->mv, sizeof(g_cur->mv));
    }
}
void glPopMatrix(void) {
    if (!g_cur) return;
    if (g_cur->mat_mode == 1) {
        if (g_cur->proj_sp > 0) memcpy(g_cur->proj, g_cur->proj_stack[--g_cur->proj_sp], sizeof(g_cur->proj));
    } else {
        if (g_cur->mv_sp > 0) memcpy(g_cur->mv, g_cur->mv_stack[--g_cur->mv_sp], sizeof(g_cur->mv));
    }
}
void glLoadMatrixf(const GLfloat *m) { if (g_cur && m) memcpy(cur_mat(g_cur), m, 16 * sizeof(float)); }
void glMultMatrixf(const GLfloat *m) { if (g_cur && m) mesa_mat_mul(cur_mat(g_cur), cur_mat(g_cur), m); }

void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    if (!g_cur) return;
    float m[16]; memset(m, 0, sizeof(m));
    m[0]  = (float)(2.0 / (r - l));
    m[5]  = (float)(2.0 / (t - b));
    m[10] = (float)(-2.0 / (f - n));
    m[12] = (float)(-(r + l) / (r - l));
    m[13] = (float)(-(t + b) / (t - b));
    m[14] = (float)(-(f + n) / (f - n));
    m[15] = 1.0f;
    glMultMatrixf(m);
}
void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f) {
    if (!g_cur) return;
    float m[16]; memset(m, 0, sizeof(m));
    m[0]  = (float)(2.0 * n / (r - l));
    m[5]  = (float)(2.0 * n / (t - b));
    m[8]  = (float)((r + l) / (r - l));
    m[9]  = (float)((t + b) / (t - b));
    m[10] = (float)(-(f + n) / (f - n));
    m[11] = -1.0f;
    m[14] = (float)(-2.0 * f * n / (f - n));
    glMultMatrixf(m);
}
void glTranslated(GLdouble x, GLdouble y, GLdouble z) {
    float m[16]; mesa_mat_identity(m);
    m[12] = (float)x; m[13] = (float)y; m[14] = (float)z;
    glMultMatrixf(m);
}
void glTranslatef(GLfloat x, GLfloat y, GLfloat z) { glTranslated(x, y, z); }
void glScaled(GLdouble x, GLdouble y, GLdouble z) {
    float m[16]; mesa_mat_identity(m);
    m[0] = (float)x; m[5] = (float)y; m[10] = (float)z;
    glMultMatrixf(m);
}
void glScalef(GLfloat x, GLfloat y, GLfloat z) { glScaled(x, y, z); }
void glRotated(GLdouble angle, GLdouble x, GLdouble y, GLdouble z) {
    float len = (float)sqrt(x * x + y * y + z * z);
    if (len < 1e-6f) return;
    float nx = (float)x / len, ny = (float)y / len, nz = (float)z / len;
    float rad = (float)(angle * 3.14159265358979323846 / 180.0);
    float s = sinf(rad), c = cosf(rad), ic = 1.0f - c;
    float m[16]; mesa_mat_identity(m);
    m[0] = nx * nx * ic + c;      m[4] = nx * ny * ic - nz * s; m[8]  = nx * nz * ic + ny * s;
    m[1] = ny * nx * ic + nz * s; m[5] = ny * ny * ic + c;      m[9]  = ny * nz * ic - nx * s;
    m[2] = nz * nx * ic - ny * s; m[6] = nz * ny * ic + nx * s; m[10] = nz * nz * ic + c;
    glMultMatrixf(m);
}
void glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z) { glRotated(angle, x, y, z); }

void glBegin(GLenum mode) {
    if (!g_cur) return;
    g_cur->in_begin = 1;
    g_cur->prim_mode = (int)mode;
    g_cur->prim_cnt = 0;
}
void glEnd(void) {
    if (!g_cur) return;
    g_cur->in_begin = 0;
    g_cur->prim_cnt = 0;
}
void glColor3f(GLfloat r, GLfloat g, GLfloat b) { glColor4f(r, g, b, 1.0f); }
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a) {
    if (!g_cur) return;
    g_cur->cur_r = r; g_cur->cur_g = g; g_cur->cur_b = b; g_cur->cur_a = a;
}
void glColor4ub(GLubyte r, GLubyte g, GLubyte b, GLubyte a) {
    glColor4f(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}
void glNormal3f(GLfloat nx, GLfloat ny, GLfloat nz) {
    if (!g_cur) return;
    g_cur->cur_nx = nx; g_cur->cur_ny = ny; g_cur->cur_nz = nz;
}
void glTexCoord2f(GLfloat s, GLfloat t) {
    if (!g_cur) return;
    g_cur->cur_u = s; g_cur->cur_v = t;
}
void glLightfv(GLenum light, GLenum pname, const GLfloat *params) {
    (void)light;
    if (!g_cur || !params) return;
    if (pname == GL_POSITION) {
        float l = sqrtf(params[0] * params[0] + params[1] * params[1] + params[2] * params[2]);
        if (l > 1e-5f) { g_cur->light_dir[0] = params[0] / l; g_cur->light_dir[1] = params[1] / l; g_cur->light_dir[2] = params[2] / l; }
    } else if (pname == GL_DIFFUSE) {
        memcpy(g_cur->light_diff, params, 3 * sizeof(float));
    } else if (pname == GL_AMBIENT) {
        memcpy(g_cur->light_amb, params, 3 * sizeof(float));
    }
}

void glVertex2f(GLfloat x, GLfloat y) { glVertex3f(x, y, 0.0f); }
void glVertex3d(GLdouble x, GLdouble y, GLdouble z) { glVertex3f((GLfloat)x, (GLfloat)y, (GLfloat)z); }
void glVertex3f(GLfloat x, GLfloat y, GLfloat z) {
    if (!g_cur || !g_cur->in_begin) return;
    mesa_vtx_pkt_t v = xform_vtx(g_cur, x, y, z, g_cur->cur_r, g_cur->cur_g, g_cur->cur_b, g_cur->cur_a);
    int m = g_cur->prim_mode;
    if (m == GL_LINES) {
        g_cur->prim_v[g_cur->prim_cnt++] = v;
        if (g_cur->prim_cnt == 2) {
            mesa_ctx_draw_line(g_cur, g_cur->prim_v[0].sx, g_cur->prim_v[0].sy,
                               g_cur->prim_v[1].sx, g_cur->prim_v[1].sy, v.argb);
            g_cur->prim_cnt = 0;
        }
    } else if (m == GL_TRIANGLES) {
        g_cur->prim_v[g_cur->prim_cnt++] = v;
        if (g_cur->prim_cnt == 3) {
            mesa_ctx_submit_tri(g_cur, g_cur->prim_v);
            g_cur->prim_cnt = 0;
        }
    } else if (m == GL_QUADS) {
        g_cur->prim_v[g_cur->prim_cnt++] = v;
        if (g_cur->prim_cnt == 4) {
            mesa_vtx_pkt_t t1[3] = { g_cur->prim_v[0], g_cur->prim_v[1], g_cur->prim_v[2] };
            mesa_vtx_pkt_t t2[3] = { g_cur->prim_v[0], g_cur->prim_v[2], g_cur->prim_v[3] };
            mesa_ctx_submit_tri(g_cur, t1);
            mesa_ctx_submit_tri(g_cur, t2);
            g_cur->prim_cnt = 0;
        }
    } else if (m == GL_TRIANGLE_FAN || m == GL_POLYGON) {
        if (g_cur->prim_cnt == 0) g_cur->prim_v[0] = v;
        else if (g_cur->prim_cnt == 1) g_cur->prim_v[1] = v;
        else {
            mesa_vtx_pkt_t t[3] = { g_cur->prim_v[0], g_cur->prim_v[1], v };
            mesa_ctx_submit_tri(g_cur, t);
            g_cur->prim_v[1] = v;
        }
        if (g_cur->prim_cnt < 3) g_cur->prim_cnt++;
    } else if (m == GL_TRIANGLE_STRIP) {
        if (g_cur->prim_cnt < 2) g_cur->prim_v[g_cur->prim_cnt++] = v;
        else {
            mesa_vtx_pkt_t t[3] = { g_cur->prim_v[0], g_cur->prim_v[1], v };
            mesa_ctx_submit_tri(g_cur, t);
            g_cur->prim_v[0] = g_cur->prim_v[1];
            g_cur->prim_v[1] = v;
        }
    }
}

void glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, GLvoid *pixels) {
    (void)type;
    if (!g_cur || !pixels || w <= 0 || h <= 0) return;
    mesa_ctx_flush(g_cur);
    uint8_t *dst = (uint8_t *)pixels;
    for (int row = 0; row < h; row++) {
        int sy = y + row;
        if (sy < 0 || sy >= g_cur->h) continue;
        for (int col = 0; col < w; col++) {
            int sx = x + col;
            uint32_t px = (sx >= 0 && sx < g_cur->w) ? g_cur->color[(size_t)sy * g_cur->stride + sx] : 0U;
            size_t o = ((size_t)row * (size_t)w + col) * 4U;
            if (fmt == GL_BGRA) {
                dst[o+0] = (uint8_t)px; dst[o+1] = (uint8_t)(px>>8);
                dst[o+2] = (uint8_t)(px>>16); dst[o+3] = (uint8_t)(px>>24);
            } else {
                dst[o+0] = (uint8_t)(px>>16); dst[o+1] = (uint8_t)(px>>8);
                dst[o+2] = (uint8_t)px; dst[o+3] = (uint8_t)(px>>24);
            }
        }
    }
}

void glGenBuffers(GLsizei n, GLuint *buffers) {
    int got = 0;
    for (GLuint i = 1; i < MAX_GL_OBJS && got < n; i++) {
        if (!g_bufs[i].used) { g_bufs[i].used = 1; g_bufs[i].data = NULL; g_bufs[i].size = 0; buffers[got++] = i; }
    }
}
void glDeleteBuffers(GLsizei n, const GLuint *buffers) {
    for (int i = 0; i < n; i++) {
        GLuint id = buffers[i];
        if (id > 0 && id < MAX_GL_OBJS) { free(g_bufs[id].data); memset(&g_bufs[id], 0, sizeof(g_bufs[id])); }
    }
}
void glBindBuffer(GLenum target, GLuint buffer) {
    if (target == GL_ARRAY_BUFFER) g_bound_array = buffer;
    else if (target == GL_ELEMENT_ARRAY_BUFFER) g_bound_elem = buffer;
}
void glBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage) {
    (void)usage;
    GLuint id = (target == GL_ELEMENT_ARRAY_BUFFER) ? g_bound_elem : g_bound_array;
    if (id == 0 || id >= MAX_GL_OBJS || size <= 0) return;
    free(g_bufs[id].data);
    g_bufs[id].data = malloc((size_t)size);
    g_bufs[id].size = (size_t)size;
    if (g_bufs[id].data && data) memcpy(g_bufs[id].data, data, (size_t)size);
}
void glGenVertexArrays(GLsizei n, GLuint *arrays) { for (int i = 0; i < n; i++) arrays[i] = (GLuint)(i + 1); }
void glBindVertexArray(GLuint a) { (void)a; }
void glDeleteVertexArrays(GLsizei n, const GLuint *a) { (void)n; (void)a; }
void glEnableVertexAttribArray(GLuint idx)  { if (idx == 0) g_va_pos_en = 1; else if (idx == 1) g_va_col_en = 1; }
void glDisableVertexAttribArray(GLuint idx) { if (idx == 0) g_va_pos_en = 0; else if (idx == 1) g_va_col_en = 0; }
void glVertexAttribPointer(GLuint idx, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void *ptr) {
    (void)type; (void)norm;
    const uint8_t *base = (g_bound_array > 0 && g_bound_array < MAX_GL_OBJS && g_bufs[g_bound_array].data)
                          ? ((const uint8_t *)g_bufs[g_bound_array].data + (size_t)(uintptr_t)ptr)
                          : (const uint8_t *)ptr;
    if (idx == 0) { g_va_pos = (const GLfloat *)base; g_va_pos_size = size; g_va_pos_stride = stride ? stride : size * 4; }
    else if (idx == 1) { g_va_col = (const GLfloat *)base; g_va_col_size = size; g_va_col_stride = stride ? stride : size * 4; }
}
void glDrawArrays(GLenum mode, GLint first, GLsizei count) {
    if (!g_cur || !g_va_pos_en || !g_va_pos || count <= 0) return;
    glBegin(mode);
    for (int i = first; i < first + count; i++) {
        if (g_va_col_en && g_va_col) {
            const float *cp = (const float *)((const uint8_t *)g_va_col + (size_t)i * g_va_col_stride);
            glColor4f(cp[0], cp[1], cp[2], g_va_col_size >= 4 ? cp[3] : 1.0f);
        }
        const float *pp = (const float *)((const uint8_t *)g_va_pos + (size_t)i * g_va_pos_stride);
        glVertex3f(pp[0], pp[1], g_va_pos_size >= 3 ? pp[2] : 0.0f);
    }
    glEnd();
}
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) {
    if (!g_cur || !g_va_pos_en || !g_va_pos || count <= 0) return;
    const void *src = (g_bound_elem > 0 && g_bound_elem < MAX_GL_OBJS && g_bufs[g_bound_elem].data)
                      ? ((const uint8_t *)g_bufs[g_bound_elem].data + (size_t)(uintptr_t)indices)
                      : indices;
    if (!src) return;
    glBegin(mode);
    for (int i = 0; i < count; i++) {
        int vi = (type == GL_UNSIGNED_INT) ? (int)((const uint32_t *)src)[i] : (int)((const uint16_t *)src)[i];
        if (g_va_col_en && g_va_col) {
            const float *cp = (const float *)((const uint8_t *)g_va_col + (size_t)vi * g_va_col_stride);
            glColor4f(cp[0], cp[1], cp[2], g_va_col_size >= 4 ? cp[3] : 1.0f);
        }
        const float *pp = (const float *)((const uint8_t *)g_va_pos + (size_t)vi * g_va_pos_stride);
        glVertex3f(pp[0], pp[1], g_va_pos_size >= 3 ? pp[2] : 0.0f);
    }
    glEnd();
}

GLuint glCreateShader(GLenum type) {
    for (GLuint i = 1; i < MAX_GL_OBJS; i++) {
        if (!g_shaders[i].used) { g_shaders[i].used = 1; g_shaders[i].type = (int)type; g_shaders[i].compiled = 0; return i; }
    }
    return 0;
}
void glDeleteShader(GLuint s) { if (s > 0 && s < MAX_GL_OBJS) g_shaders[s].used = 0; }
void glShaderSource(GLuint s, GLsizei cnt, const GLchar *const *str, const GLint *len) { (void)s; (void)cnt; (void)str; (void)len; }
void glCompileShader(GLuint s) { if (s > 0 && s < MAX_GL_OBJS) g_shaders[s].compiled = 1; }
void glGetShaderiv(GLuint s, GLenum p, GLint *out) {
    if (out && s > 0 && s < MAX_GL_OBJS && p == GL_COMPILE_STATUS) *out = g_shaders[s].compiled;
}
GLuint glCreateProgram(void) {
    for (GLuint i = 1; i < MAX_GL_OBJS; i++) {
        if (!g_progs[i].used) { g_progs[i].used = 1; g_progs[i].linked = 0; return i; }
    }
    return 0;
}
void glDeleteProgram(GLuint p) { if (p > 0 && p < MAX_GL_OBJS) g_progs[p].used = 0; }
void glAttachShader(GLuint p, GLuint s) { (void)p; (void)s; }
void glLinkProgram(GLuint p) { if (p > 0 && p < MAX_GL_OBJS) g_progs[p].linked = 1; }
void glGetProgramiv(GLuint p, GLenum pname, GLint *out) {
    if (out && p > 0 && p < MAX_GL_OBJS && pname == GL_LINK_STATUS) *out = g_progs[p].linked;
}
void glUseProgram(GLuint p) { g_cur_prog = p; (void)g_cur_prog; }
GLint glGetUniformLocation(GLuint p, const GLchar *name) { (void)p; return name ? 1 : -1; }
void glUniformMatrix4fv(GLint loc, GLsizei cnt, GLboolean tr, const GLfloat *val) {
    (void)loc; (void)cnt; (void)tr;
    if (val && g_cur) memcpy(g_cur->mv, val, 16 * sizeof(float));
}
void glUniform4f(GLint loc, GLfloat x, GLfloat y, GLfloat z, GLfloat w) {
    (void)loc; glColor4f(x, y, z, w);
}

void glGenTextures(GLsizei n, GLuint *t) {
    int got = 0;
    for (GLuint i = 1; i < MAX_GL_OBJS && got < n; i++) {
        if (!g_texs[i].used) { g_texs[i].used = 1; g_texs[i].pixels = NULL; t[got++] = i; }
    }
}
void glDeleteTextures(GLsizei n, const GLuint *t) {
    for (int i = 0; i < n; i++) {
        if (t[i] > 0 && t[i] < MAX_GL_OBJS) { free(g_texs[t[i]].pixels); memset(&g_texs[t[i]], 0, sizeof(g_texs[0])); }
    }
}
void glBindTexture(GLenum target, GLuint tex) { (void)target; g_bound_tex = tex; }
void glTexParameteri(GLenum t, GLenum p, GLint v) { (void)t; (void)p; (void)v; }
void glTexImage2D(GLenum t, GLint lvl, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum fmt, GLenum type, const void *px) {
    (void)t; (void)lvl; (void)ifmt; (void)b; (void)fmt; (void)type;
    if (g_bound_tex == 0 || g_bound_tex >= MAX_GL_OBJS || w <= 0 || h <= 0) return;
    free(g_texs[g_bound_tex].pixels);
    size_t sz = (size_t)w * (size_t)h * 4U;
    g_texs[g_bound_tex].pixels = (uint32_t *)malloc(sz);
    g_texs[g_bound_tex].w = w; g_texs[g_bound_tex].h = h;
    if (g_texs[g_bound_tex].pixels && px) memcpy(g_texs[g_bound_tex].pixels, px, sz);
}

/* GLX API */
GLXContext glXCreateContext(void *dpy, void *vis, GLXContext share, int direct) {
    (void)dpy; (void)vis; (void)share; (void)direct;
    return aiXGLCreateContext(320, 240, NULL);
}
void glXDestroyContext(void *dpy, GLXContext ctx) { (void)dpy; aiXGLDestroyContext(ctx); }
int glXMakeCurrent(void *dpy, GLXDrawable drw, GLXContext ctx) {
    (void)dpy; (void)drw; aiXGLMakeCurrent(ctx); return 1;
}
void glXSwapBuffers(void *dpy, GLXDrawable drw) { (void)dpy; (void)drw; if (g_cur) mesa_ctx_present(g_cur, 0, 0); }
const char *glXQueryExtensionsString(void *dpy, int scr) {
    (void)dpy; (void)scr; return "GLX_ARB_create_context GLX_MESA_swap_control";
}
void *glXGetProcAddress(const GLubyte *proc) {
    if (!proc) return NULL;
    if (strcmp((const char *)proc, "glClear") == 0) return (void *)glClear;
    if (strcmp((const char *)proc, "glGetString") == 0) return (void *)glGetString;
    if (strcmp((const char *)proc, "glDrawArrays") == 0) return (void *)glDrawArrays;
    return NULL;
}
