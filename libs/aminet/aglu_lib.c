/* Clean-room aglu.library v3.1 (StormMesa-compatible GLU 1.2).
 * On-disk Amiga Hunk shared library (0 B ROM cost).
 * Exact 45-entry StormMesa 3.1 aglu.library LVO table (-30..-294).
 */
#include "stormmesa_internal.h"

typedef struct {
    ULONG normals;
    ULONG orientation;
    ULONG draw_style;
    ULONG texture;
} glu_quad_t;

static struct Library *g_agl_base = NULL;
static sm_ctx_t *g_sm = NULL;

static sm_ctx_t *get_sm(void) {
    if (g_sm && g_sm->magic == SM_CTX_MAGIC) return g_sm;
    if (!g_agl_base) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    sm_ctx_t *c = (sm_ctx_t *)(uintptr_t)__amiga_lvo_call(g_agl_base, SM_GET_CTX_LVO, &r);
    if (c && c->magic == SM_CTX_MAGIC) g_sm = c;
    return g_sm;
}

struct Library *aglu_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 3;
    lib->lib_Revision = 1;
    g_agl_base = NULL;
    g_sm = NULL;
    return lib;
}

void c_registerGLU(const ULONG *ptr) {
    /* StormMesa glureg struct: { ULONG size; struct Library *aglBase; } */
    if (ptr && ptr[0] >= 8U) {
        g_agl_base = (struct Library *)(uintptr_t)ptr[1];
        g_sm = NULL;
        (void)get_sm();
    }
}

void c_gluNoop(void) {}

void c_gluPerspective(double fovy, double aspect, double znear, double zfar) {
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_frustum || aspect == 0.0 || znear <= 0.0) return;
    double half_rad = fovy * (SM_PI / 360.0);
    double s = (double)sm_sin((float)half_rad);
    double c = (double)sm_cos((float)half_rad);
    if (c == 0.0) return;
    double top = znear * (s / c);
    double right = top * aspect;
    sm->fn_frustum(-right, right, -top, top, znear, zfar);
}

APTR c_gluNewQuadric(void) {
    glu_quad_t *q = (glu_quad_t *)am_AllocMem(sizeof(*q), MEMF_PUBLIC | MEMF_CLEAR);
    if (q) { q->normals = 100000UL; q->orientation = 100020UL; q->draw_style = 100012UL; }
    return q;
}
void c_gluDeleteQuadric(APTR q) {
    if (q) am_FreeMem(q, sizeof(glu_quad_t));
}
void c_gluQuadricOrientation(APTR q, ULONG orient) {
    if (q) ((glu_quad_t *)q)->orientation = orient;
}
void c_gluQuadricNormals(APTR q, ULONG normals) {
    if (q) ((glu_quad_t *)q)->normals = normals;
}

void c_gluCylinder(APTR q, double baseR, double topR, double height, LONG slices, LONG stacks) {
    (void)q;
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_begin || !sm->fn_end || !sm->fn_vertex3f || !sm->fn_normal3f) return;
    if (slices < 3) slices = 3;
    if (slices > 36) slices = 36;
    if (stacks < 1) stacks = 1;
    if (stacks > 8) stacks = 8;
    float dz = (float)(height / (double)stacks);
    float dr = (float)((topR - baseR) / (double)stacks);
    for (LONG st = 0; st < stacks; st++) {
        float z0 = (float)st * dz;
        float z1 = z0 + dz;
        float r0 = (float)baseR + (float)st * dr;
        float r1 = r0 + dr;
        sm->fn_begin(GL_QUAD_STRIP);
        for (LONG sl = 0; sl <= slices; sl++) {
            float a = (float)(2.0 * SM_PI * (double)sl / (double)slices);
            float ca = sm_cos(a), sa = sm_sin(a);
            sm->fn_normal3f((double)ca, (double)sa, 0.0);
            sm->fn_vertex3f((double)(r0 * ca), (double)(r0 * sa), (double)z0);
            sm->fn_vertex3f((double)(r1 * ca), (double)(r1 * sa), (double)z1);
        }
        sm->fn_end();
    }
}

void c_gluSphere(APTR q, double radius, LONG slices, LONG stacks) {
    (void)q;
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_begin || !sm->fn_end || !sm->fn_vertex3f || !sm->fn_normal3f) return;
    if (slices < 4) slices = 4;
    if (slices > 24) slices = 24;
    if (stacks < 2) stacks = 2;
    if (stacks > 16) stacks = 16;
    for (LONG st = 0; st < stacks; st++) {
        float p0 = (float)(SM_PI * ((double)st / (double)stacks - 0.5));
        float p1 = (float)(SM_PI * ((double)(st + 1) / (double)stacks - 0.5));
        float cp0 = sm_cos(p0), sp0 = sm_sin(p0);
        float cp1 = sm_cos(p1), sp1 = sm_sin(p1);
        sm->fn_begin(GL_QUAD_STRIP);
        for (LONG sl = 0; sl <= slices; sl++) {
            float th = (float)(2.0 * SM_PI * (double)sl / (double)slices);
            float ct = sm_cos(th), stn = sm_sin(th);
            float x0 = cp0 * ct, y0 = sp0, z0 = cp0 * stn;
            float x1 = cp1 * ct, y1 = sp1, z1 = cp1 * stn;
            sm->fn_normal3f(x0, y0, z0);
            sm->fn_vertex3f(radius * x0, radius * y0, radius * z0);
            sm->fn_normal3f(x1, y1, z1);
            sm->fn_vertex3f(radius * x1, radius * y1, radius * z1);
        }
        sm->fn_end();
    }
}

void c_gluDisk(APTR q, double innerR, double outerR, LONG slices, LONG loops) {
    (void)q; (void)loops;
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_begin || !sm->fn_end || !sm->fn_vertex3f || !sm->fn_normal3f) return;
    if (slices < 3) slices = 3;
    if (slices > 48) slices = 48;
    sm->fn_normal3f(0.0, 0.0, 1.0);
    if (innerR <= 0.0001) {
        sm->fn_begin(GL_TRIANGLE_FAN);
        sm->fn_vertex3f(0.0, 0.0, 0.0);
        for (LONG sl = 0; sl <= slices; sl++) {
            float a = (float)(2.0 * SM_PI * (double)sl / (double)slices);
            sm->fn_vertex3f(outerR * (double)sm_cos(a), outerR * (double)sm_sin(a), 0.0);
        }
        sm->fn_end();
    } else {
        sm->fn_begin(GL_QUAD_STRIP);
        for (LONG sl = 0; sl <= slices; sl++) {
            float a = (float)(2.0 * SM_PI * (double)sl / (double)slices);
            float ca = sm_cos(a), sa = sm_sin(a);
            sm->fn_vertex3f(innerR * (double)ca, innerR * (double)sa, 0.0);
            sm->fn_vertex3f(outerR * (double)ca, outerR * (double)sa, 0.0);
        }
        sm->fn_end();
    }
}

void c_gluLookAt(double ex, double ey, double ez,
                 double cx, double cy, double cz,
                 double ux, double uy, double uz) {
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_mult_matrix) return;
    float fx = (float)(cx - ex), fy = (float)(cy - ey), fz = (float)(cz - ez);
    float fl = sm_sqrt(fx*fx + fy*fy + fz*fz);
    if (fl < 1e-6f) return;
    fx /= fl; fy /= fl; fz /= fl;
    float sx = fy * (float)uz - fz * (float)uy;
    float sy = fz * (float)ux - fx * (float)uz;
    float sz = fx * (float)uy - fy * (float)ux;
    float sl = sm_sqrt(sx*sx + sy*sy + sz*sz);
    if (sl < 1e-6f) return;
    sx /= sl; sy /= sl; sz /= sl;
    float upx = sy * fz - sz * fy;
    float upy = sz * fx - sx * fz;
    float upz = sx * fy - sy * fx;
    float m[16];
    m[0] = sx;  m[4] = sy;  m[8]  = sz;  m[12] = -(sx*(float)ex + sy*(float)ey + sz*(float)ez);
    m[1] = upx; m[5] = upy; m[9]  = upz; m[13] = -(upx*(float)ex + upy*(float)ey + upz*(float)ez);
    m[2] = -fx; m[6] = -fy; m[10] = -fz; m[14] =  (fx*(float)ex + fy*(float)ey + fz*(float)ez);
    m[3] = 0.0f; m[7] = 0.0f; m[11] = 0.0f; m[15] = 1.0f;
    sm->fn_mult_matrix(m);
}

void c_gluOrtho2D(double left, double right, double bottom, double top) {
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_ortho) return;
    sm->fn_ortho(left, right, bottom, top, -1.0, 1.0);
}

#define LVO_FP9(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "move.l 124(%sp),-(%sp)\nmove.l 124(%sp),-(%sp)\n" \
            "fmove.d %fp7,-(%sp)\nfmove.d %fp6,-(%sp)\nfmove.d %fp5,-(%sp)\n" \
            "fmove.d %fp4,-(%sp)\nfmove.d %fp3,-(%sp)\nfmove.d %fp2,-(%sp)\n" \
            "fmove.d %fp1,-(%sp)\nfmove.d %fp0,-(%sp)\n" \
            "jsr " #cfn "\nlea 72(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

AMINET_LIB_BASE_STUBS(aglu, aglu_init)
LVO_FN0(_aglu_noop, c_gluNoop)
LVO_FN1(_aglu_reg,  c_registerGLU, "%a0")
LVO_FP9(_aglu_look, c_gluLookAt)
LVO_FP4(_aglu_ort2, c_gluOrtho2D)
LVO_FP4(_aglu_pers, c_gluPerspective)
LVO_FN0(_aglu_newq, c_gluNewQuadric)
LVO_FN1(_aglu_delq, c_gluDeleteQuadric, "%a0")
LVO_FN2(_aglu_qori, c_gluQuadricOrientation, "%a0", "%d0")
LVO_FN2(_aglu_qnrm, c_gluQuadricNormals, "%a0", "%d0")
LVO_A0_FP3_D0_D1(_aglu_cyl, c_gluCylinder)
LVO_A0_FP1_D0_D1(_aglu_sph, c_gluSphere)
LVO_A0_FP2_D0_D1(_aglu_dsk, c_gluDisk)

#define UN4 (ULONG)_aglu_noop, (ULONG)_aglu_noop, (ULONG)_aglu_noop, (ULONG)_aglu_noop
#define UN10 UN4, UN4, (ULONG)_aglu_noop, (ULONG)_aglu_noop

static const ULONG g_aglu_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_aglu_open_entry, (ULONG)_aglu_close_entry, (ULONG)_aglu_expunge_entry, (ULONG)_aglu_extfunc_entry,
    (ULONG)_aglu_reg,  /* idx 0:  -30 registerGLU */
    (ULONG)_aglu_look, /* idx 1:  -36 gluLookAt */
    (ULONG)_aglu_ort2, /* idx 2:  -42 gluOrtho2D */
    (ULONG)_aglu_pers, /* idx 3:  -48 gluPerspective */
    (ULONG)_aglu_noop, (ULONG)_aglu_noop, (ULONG)_aglu_noop, (ULONG)_aglu_noop, /* -54..-72 */
    (ULONG)_aglu_noop, (ULONG)_aglu_noop, (ULONG)_aglu_noop, /* -78..-90 */
    (ULONG)_aglu_newq, /* idx 11: -96 gluNewQuadric */
    (ULONG)_aglu_delq, /* idx 12: -102 gluDeleteQuadric */
    (ULONG)_aglu_noop, /* idx 13: -108 */
    (ULONG)_aglu_qori, /* idx 14: -114 gluQuadricOrientation */
    (ULONG)_aglu_qnrm, /* idx 15: -120 gluQuadricNormals */
    (ULONG)_aglu_noop, (ULONG)_aglu_noop, /* -126..-132 */
    (ULONG)_aglu_cyl,  /* idx 18: -138 gluCylinder */
    (ULONG)_aglu_sph,  /* idx 19: -144 gluSphere */
    (ULONG)_aglu_dsk,  /* idx 20: -150 gluDisk */
    UN10, UN10, UN4,   /* idx 21..44: -156..-294 (24 slots) */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(aglu, "aglu.library", "aglu 3.1 (Clean-Room StormMesa)", 3)
