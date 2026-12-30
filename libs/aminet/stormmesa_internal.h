/* Clean-room internal ABI shared by agl.library, aglu.library, and aglut.library.
 * Zero ROM cost: compiled as standalone Amiga Hunk shared libraries via elf2hunk.
 */
#ifndef STORMMESA_INTERNAL_H
#define STORMMESA_INTERNAL_H

#include "aminet_lib_common.h"

#define SM_CTX_MAGIC 0x534D3331UL /* 'SM31' */
#define SM_GET_CTX_LVO (-2964)

/* OpenGL constants (standard OpenGL 1.1 public spec) */
#define GL_COLOR_BUFFER_BIT 0x00004000UL
#define GL_DEPTH_BUFFER_BIT 0x00000100UL
#define GL_DEPTH_TEST       0x0B71UL
#define GL_LIGHTING         0x0B50UL
#define GL_LIGHT0           0x4000UL
#define GL_LIGHT1           0x4001UL
#define GL_MODELVIEW        0x1700UL
#define GL_PROJECTION       0x1701UL
#define GL_AMBIENT          0x1200UL
#define GL_DIFFUSE          0x1201UL
#define GL_SPECULAR         0x1202UL
#define GL_POSITION         0x1203UL
#define GL_EMISSION         0x1600UL
#define GL_SHININESS        0x1601UL
#define GL_AMBIENT_AND_DIFFUSE 0x1602UL
#define GL_FRONT            0x0404UL
#define GL_BACK             0x0405UL
#define GL_FRONT_AND_BACK   0x0408UL

#define GL_POINTS           0x0000UL
#define GL_LINES            0x0001UL
#define GL_LINE_LOOP        0x0002UL
#define GL_LINE_STRIP       0x0003UL
#define GL_TRIANGLES        0x0004UL
#define GL_TRIANGLE_STRIP   0x0005UL
#define GL_TRIANGLE_FAN     0x0006UL
#define GL_QUADS            0x0007UL
#define GL_QUAD_STRIP       0x0008UL
#define GL_POLYGON          0x0009UL

#define GL_COMPILE          0x1300UL
#define GL_COMPILE_AND_EXECUTE 0x1301UL

/* GLUT constants (standard GLUT public spec) */
#define GLUT_KEY_LEFT       100
#define GLUT_KEY_UP         101
#define GLUT_KEY_RIGHT      102
#define GLUT_KEY_DOWN       103

typedef struct sm_ctx {
    ULONG magic;
    ULONG width;
    ULONG height;
    ULONG *argb;       /* Software ARGB32 color buffer */
    float *zbuf;       /* Software float Z-buffer */
    APTR  win;         /* Bound Intuition Window* (owned by aglut) */
    APTR  cgx_base;    /* Optional cybergraphics.library base */
    void (*fn_begin)(ULONG mode);
    void (*fn_end)(void);
    void (*fn_vertex3f)(double x, double y, double z);
    void (*fn_normal3f)(double nx, double ny, double nz);
    void (*fn_color4f)(double r, double g, double b, double a);
    void (*fn_resize)(ULONG w, ULONG h);
    void (*fn_mult_matrix)(const float m[16]);
    void (*fn_frustum)(double l, double r, double b, double t, double n, double f);
    void (*fn_ortho)(double l, double r, double b, double t, double n, double f);
    void (*fn_clear)(ULONG mask);
} sm_ctx_t;

/* Compact freestanding float math (no libm dependency) */
#define SM_PI 3.14159265358979323846

static inline float sm_fabs(float x) { return x < 0.0f ? -x : x; }

static inline float sm_sqrt(float x) {
    if (x <= 0.0f) return 0.0f;
    float g = x > 1.0f ? x * 0.5f : 1.0f;
    for (int i = 0; i < 12; i++) g = 0.5f * (g + x / g);
    return g;
}

static inline float sm_sin(float x) {
    /* Range-reduce to [-pi, pi] */
    const float two_pi = 6.28318530717958647692f;
    const float pi = 3.14159265358979323846f;
    while (x > pi) x -= two_pi;
    while (x < -pi) x += two_pi;
    float x2 = x * x;
    return x * (1.0f - x2 * (0.16666667f - x2 * (0.00833333f - x2 * 0.00019841f)));
}

static inline float sm_cos(float x) {
    return sm_sin(x + 1.57079632679489661923f);
}

/* FPU register ABI LVO trampolines (StormMesa passes GLfloat/GLdouble in %fp0..%fp7).
 * Each macro converts %fpN -> IEEE 754 double on stack for standard C functions. */
#define LVO_FP1(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "fmove.d %fp0,-(%sp)\njsr " #cfn "\naddq.l #8,%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_FP2(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "fmove.d %fp1,-(%sp)\nfmove.d %fp0,-(%sp)\njsr " #cfn "\nlea 16(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_FP3(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "fmove.d %fp2,-(%sp)\nfmove.d %fp1,-(%sp)\nfmove.d %fp0,-(%sp)\njsr " #cfn "\nlea 24(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_FP4(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "fmove.d %fp3,-(%sp)\nfmove.d %fp2,-(%sp)\nfmove.d %fp1,-(%sp)\nfmove.d %fp0,-(%sp)\njsr " #cfn "\nlea 32(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_FP6(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "fmove.d %fp5,-(%sp)\nfmove.d %fp4,-(%sp)\nfmove.d %fp3,-(%sp)\n" \
            "fmove.d %fp2,-(%sp)\nfmove.d %fp1,-(%sp)\nfmove.d %fp0,-(%sp)\njsr " #cfn "\nlea 48(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_A0_FP1_D0_D1(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "move.l %d1,-(%sp)\nmove.l %d0,-(%sp)\nfmove.d %fp0,-(%sp)\nmove.l %a0,-(%sp)\n" \
            "jsr " #cfn "\nlea 20(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_FP1_D0_D1(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "move.l %d1,-(%sp)\nmove.l %d0,-(%sp)\nfmove.d %fp0,-(%sp)\n" \
            "jsr " #cfn "\nlea 16(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_A0_FP2_D0_D1(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "move.l %d1,-(%sp)\nmove.l %d0,-(%sp)\nfmove.d %fp1,-(%sp)\nfmove.d %fp0,-(%sp)\nmove.l %a0,-(%sp)\n" \
            "jsr " #cfn "\nlea 28(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#define LVO_A0_FP3_D0_D1(sname, cfn) \
    extern void sname(void); \
    __asm__(".section .text, \"ax\", @progbits\n.global " #sname "\n" #sname ":\n" \
            "movem.l %d2-%d7/%a2-%a6,-(%sp)\nfmovem.x %fp2-%fp7,-(%sp)\n" \
            "move.l %d1,-(%sp)\nmove.l %d0,-(%sp)\nfmove.d %fp2,-(%sp)\nfmove.d %fp1,-(%sp)\nfmove.d %fp0,-(%sp)\nmove.l %a0,-(%sp)\n" \
            "jsr " #cfn "\nlea 36(%sp),%sp\n" \
            "fmovem.x (%sp)+,%fp2-%fp7\nmovem.l (%sp)+,%d2-%d7/%a2-%a6\nrts\n");

#endif /* STORMMESA_INTERNAL_H */
