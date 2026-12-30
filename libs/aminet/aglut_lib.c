/* Clean-room aglut.library v3.1 (StormMesa-compatible GLUT 3.7).
 * On-disk Amiga Hunk shared library (0 B ROM cost).
 * Exact 115-entry StormMesa 3.1 aglut.library LVO table (-30..-714).
 *
 * Opens a real Intuition window, runs a cooperative IDCMP event loop
 * (close/resize/keyboard/arrow-keys/idle/display), and blits agl.library's
 * ARGB32 software framebuffer via cybergraphics.library WritePixelArray().
 */
#include "stormmesa_internal.h"

#define WA_Dummy       (TAG_USER + 99U)
#define WA_Left        (WA_Dummy + 1U)
#define WA_Top         (WA_Dummy + 2U)
#define WA_Width       (WA_Dummy + 3U)
#define WA_Height      (WA_Dummy + 4U)
#define WA_Title       (WA_Dummy + 11U)
#define WA_IDCMP       (WA_Dummy + 7U)
#define WA_Flags       (WA_Dummy + 8U)
#define WA_InnerWidth  (WA_Dummy + 0x13U)
#define WA_InnerHeight (WA_Dummy + 0x14U)

#define WFLG_SIZEGADGET   0x0001UL
#define WFLG_DRAGBAR      0x0002UL
#define WFLG_DEPTHGADGET  0x0004UL
#define WFLG_CLOSEGADGET  0x0008UL
#define WFLG_ACTIVATE     0x1000UL
#define WFLG_SMART_REFRESH 0x0000UL

#define IDCMP_NEWSIZE     0x00000002UL
#define IDCMP_CLOSEWINDOW 0x00000200UL
#define IDCMP_RAWKEY      0x00000400UL
#define IDCMP_VANILLAKEY  0x00200000UL
#define RECTFMT_ARGB      2UL

/* Exact offsets verified against kickstart/include/intuition/intuition.h */
#define WIN_OFF_WIDTH        8
#define WIN_OFF_HEIGHT      10
#define WIN_OFF_RPORT       50
#define WIN_OFF_BORDERLEFT  54
#define WIN_OFF_BORDERTOP   55
#define WIN_OFF_BORDERRIGHT 56
#define WIN_OFF_BORDERBOT   57
#define WIN_OFF_USERPORT    86

#define IMSG_OFF_CLASS      20
#define IMSG_OFF_CODE       24

typedef void (*glut_disp_fn)(void);
typedef void (*glut_resh_fn)(LONG w, LONG h);
typedef void (*glut_key_fn)(ULONG key, LONG x, LONG y);
typedef void (*glut_spec_fn)(LONG key, LONG x, LONG y);
typedef void (*glut_idle_fn)(void);
typedef void (*glut_menu_fn)(LONG val);

static struct Library *g_agl_base  = NULL;
static struct Library *g_aglu_base = NULL;
static struct Library *g_int_base  = NULL;
static struct Library *g_cgx_base  = NULL;
static struct Library *g_dos_base  = NULL;
static sm_ctx_t *g_sm = NULL;

static LONG g_init_x = 120, g_init_y = 60, g_init_w = 320, g_init_h = 320;
static ULONG g_disp_mode = 0;
static APTR g_win = NULL;
static BOOL g_dirty = TRUE;
static BOOL g_quit = FALSE;
#define MAX_GLUT_MENUS   8
#define MAX_GLUT_ENTRIES 16

typedef struct {
    char label[32];
    LONG val;
} glut_menu_entry_t;

typedef struct {
    glut_menu_fn cb;
    glut_menu_entry_t entries[MAX_GLUT_ENTRIES];
    LONG count;
    LONG attached_btn;
} glut_menu_t;

static glut_menu_t g_menus[MAX_GLUT_MENUS];
static LONG g_cur_menu = 0;
static glut_disp_fn g_fn_disp = NULL;
static glut_resh_fn g_fn_resh = NULL;
static glut_key_fn  g_fn_key  = NULL;
static glut_spec_fn g_fn_spec = NULL;
static glut_idle_fn g_fn_idle = NULL;
static glut_menu_fn g_fn_menu = NULL;
static LONG g_menu_id = 1;
static void (*g_app_exit)(LONG) = NULL;

static sm_ctx_t *get_sm(void) {
    if (g_sm && g_sm->magic == SM_CTX_MAGIC) return g_sm;
    if (!g_agl_base) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    sm_ctx_t *c = (sm_ctx_t *)(uintptr_t)__amiga_lvo_call(g_agl_base, SM_GET_CTX_LVO, &r);
    if (c && c->magic == SM_CTX_MAGIC) g_sm = c;
    return g_sm;
}

static void ensure_libs(void) {
    if (!g_int_base) g_int_base = am_OpenLibrary("intuition.library", 36);
    if (!g_cgx_base) g_cgx_base = am_OpenLibrary("cybergraphics.library", 41);
    if (!g_dos_base) g_dos_base = am_OpenLibrary("dos.library", 36);
}

static struct Message *exec_GetMsg(APTR port) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)port;
    return (struct Message *)(uintptr_t)__amiga_lvo_call(g_sysbase, -372, &r);
}
static void exec_ReplyMsg(struct Message *msg) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)msg;
    (void)__amiga_lvo_call(g_sysbase, -378, &r);
}
static ULONG exec_SetSignal(ULONG new_sig, ULONG mask) {
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = new_sig; r.d[1] = mask;
    return __amiga_lvo_call(g_sysbase, -306, &r);
}

struct Library *aglut_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 3;
    lib->lib_Revision = 1;
    g_agl_base = g_aglu_base = g_int_base = g_cgx_base = g_dos_base = NULL;
    g_sm = NULL;
    g_win = NULL;
    g_dirty = TRUE;
    g_quit = FALSE;
    memset(g_menus, 0, sizeof(g_menus));
    g_cur_menu = 0;
    g_menu_id = 1;
    return lib;
}

void c_registerGLUT(const ULONG *ptr) {
    /* StormMesa glutreg struct: { ULONG size; exit_fn; aglBase; agluBase; } */
    if (!ptr) return;
    if (ptr[0] >= 8U)  g_app_exit  = (void (*)(LONG))(uintptr_t)ptr[1];
    if (ptr[0] >= 12U) g_agl_base  = (struct Library *)(uintptr_t)ptr[2];
    if (ptr[0] >= 16U) g_aglu_base = (struct Library *)(uintptr_t)ptr[3];
    g_sm = NULL;
    (void)get_sm();
    ensure_libs();
}

void c_glutNoop(void) {}
void c_glutInit(LONG *argcp, char **argv) { (void)argcp; (void)argv; ensure_libs(); }
void c_glutInitDisplayMode(ULONG mode) { g_disp_mode = mode; }
void c_glutInitWindowPosition(LONG x, LONG y) { g_init_x = x; g_init_y = y; }
void c_glutInitWindowSize(LONG w, LONG h) {
    g_init_w = (w >= 32 && w <= 800) ? w : 320;
    g_init_h = (h >= 32 && h <= 600) ? h : 320;
}

LONG c_glutCreateWindow(CONST_STRPTR title) {
    ensure_libs();
    if (!g_int_base) return 0;
    struct TagItem tags[8];
    tags[0].ti_Tag = WA_Left;        tags[0].ti_Data = (ULONG)g_init_x;
    tags[1].ti_Tag = WA_Top;         tags[1].ti_Data = (ULONG)g_init_y;
    tags[2].ti_Tag = WA_InnerWidth;  tags[2].ti_Data = (ULONG)g_init_w;
    tags[3].ti_Tag = WA_InnerHeight; tags[3].ti_Data = (ULONG)g_init_h;
    tags[4].ti_Tag = WA_Title;       tags[4].ti_Data = (ULONG)(uintptr_t)(title ? title : "OpenGL");
    tags[5].ti_Tag = WA_IDCMP;       tags[5].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE | IDCMP_RAWKEY | IDCMP_VANILLAKEY;
    tags[6].ti_Tag = WA_Flags;       tags[6].ti_Data = WFLG_SIZEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET | WFLG_ACTIVATE | WFLG_SMART_REFRESH;
    tags[7].ti_Tag = TAG_DONE;       tags[7].ti_Data = 0;

    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0;
    r.a[1] = (ULONG)(uintptr_t)tags;
    g_win = (APTR)(uintptr_t)__amiga_lvo_call(g_int_base, -606 /* OpenWindowTagList */, &r);
    if (!g_win) return 0;

    sm_ctx_t *sm = get_sm();
    if (sm) {
        sm->win = g_win;
        sm->cgx_base = g_cgx_base;
        if (sm->fn_resize) sm->fn_resize((ULONG)g_init_w, (ULONG)g_init_h);
    }
    g_dirty = TRUE;
    g_quit = FALSE;
    return 1;
}

void c_glutDestroyWindow(LONG win_id) {
    (void)win_id;
    if (g_win && g_int_base) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)g_win;
        (void)__amiga_lvo_call(g_int_base, -72 /* CloseWindow */, &r);
        g_win = NULL;
    }
    sm_ctx_t *sm = get_sm();
    if (sm) sm->win = NULL;
    g_quit = TRUE;
}

void c_glutPostRedisplay(void) { g_dirty = TRUE; }

void c_glutSwapBuffers(void) {
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->argb || !g_win || !g_cgx_base) return;
    const UBYTE *wp = (const UBYTE *)g_win;
    APTR rp = (APTR)(uintptr_t)am_rd32be(wp + WIN_OFF_RPORT);
    if (!rp) return;
    ULONG bl = wp[WIN_OFF_BORDERLEFT];
    ULONG bt = wp[WIN_OFF_BORDERTOP];
    ULONG br = wp[WIN_OFF_BORDERRIGHT];
    ULONG bb = wp[WIN_OFF_BORDERBOT];
    ULONG ww = am_rd16be(wp + WIN_OFF_WIDTH);
    ULONG wh = am_rd16be(wp + WIN_OFF_HEIGHT);
    ULONG iw = (ww > bl + br) ? (ww - bl - br) : 0;
    ULONG ih = (wh > bt + bb) ? (wh - bt - bb) : 0;
    if (iw > sm->width) iw = sm->width;
    if (ih > sm->height) ih = sm->height;
    if (!iw || !ih) return;

    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)sm->argb;
    r.d[0] = 0;
    r.d[1] = 0;
    r.d[2] = sm->width * 4UL;
    r.a[1] = (ULONG)(uintptr_t)rp;
    r.d[3] = bl;
    r.d[4] = bt;
    r.d[5] = iw;
    r.d[6] = ih;
    r.d[7] = RECTFMT_ARGB;
    (void)__amiga_lvo_call(g_cgx_base, -126 /* WritePixelArray */, &r);
}

LONG c_glutCreateMenu(glut_menu_fn fn) {
    g_fn_menu = fn;
    LONG id = g_menu_id++;
    LONG idx = (id - 1) % MAX_GLUT_MENUS;
    memset(&g_menus[idx], 0, sizeof(g_menus[idx]));
    g_menus[idx].cb = fn;
    g_menus[idx].attached_btn = -1;
    g_cur_menu = idx;
    return id;
}
void c_glutAddMenuEntry(CONST_STRPTR lbl, LONG val) {
    glut_menu_t *m = &g_menus[g_cur_menu];
    if (!m || m->count >= MAX_GLUT_ENTRIES) return;
    if (lbl) am_strncpy(m->entries[m->count].label, lbl, sizeof(m->entries[0].label));
    else m->entries[m->count].label[0] = '\0';
    m->entries[m->count].val = val;
    m->count++;
}
void c_glutAttachMenu(LONG btn) {
    g_menus[g_cur_menu].attached_btn = btn;
}
void c_glutDisplayFunc(glut_disp_fn fn) { g_fn_disp = fn; }
void c_glutReshapeFunc(glut_resh_fn fn) { g_fn_resh = fn; }
void c_glutKeyboardFunc(glut_key_fn fn) { g_fn_key = fn; }
void c_glutSpecialFunc(glut_spec_fn fn) { g_fn_spec = fn; }
void c_glutIdleFunc(glut_idle_fn fn) { g_fn_idle = fn; }

static void emit_quad(sm_ctx_t *sm, float nx, float ny, float nz,
                      float x0, float y0, float z0, float x1, float y1, float z1,
                      float x2, float y2, float z2, float x3, float y3, float z3) {
    sm->fn_normal3f(nx, ny, nz);
    sm->fn_vertex3f(x0, y0, z0);
    sm->fn_vertex3f(x1, y1, z1);
    sm->fn_vertex3f(x2, y2, z2);
    sm->fn_vertex3f(x3, y3, z3);
}

void c_glutSolidCube(double size) {
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_begin || !sm->fn_end || !sm->fn_vertex3f || !sm->fn_normal3f) return;
    float h = (float)(size * 0.5);
    sm->fn_begin(GL_QUADS);
    emit_quad(sm,  0,  0,  1, -h,-h, h,  h,-h, h,  h, h, h, -h, h, h);
    emit_quad(sm,  0,  0, -1,  h,-h,-h, -h,-h,-h, -h, h,-h,  h, h,-h);
    emit_quad(sm,  1,  0,  0,  h,-h, h,  h,-h,-h,  h, h,-h,  h, h, h);
    emit_quad(sm, -1,  0,  0, -h,-h,-h, -h,-h, h, -h, h, h, -h, h,-h);
    emit_quad(sm,  0,  1,  0, -h, h, h,  h, h, h,  h, h,-h, -h, h,-h);
    emit_quad(sm,  0, -1,  0, -h,-h,-h,  h,-h,-h,  h,-h, h, -h,-h, h);
    sm->fn_end();
}

void c_glutWireCube(double size) {
    sm_ctx_t *sm = get_sm();
    if (!sm || !sm->fn_begin || !sm->fn_end || !sm->fn_vertex3f) return;
    float h = (float)(size * 0.5);
    sm->fn_begin(GL_LINE_LOOP);
    sm->fn_vertex3f(-h,-h, h); sm->fn_vertex3f( h,-h, h); sm->fn_vertex3f( h, h, h); sm->fn_vertex3f(-h, h, h);
    sm->fn_end();
    sm->fn_begin(GL_LINE_LOOP);
    sm->fn_vertex3f(-h,-h,-h); sm->fn_vertex3f( h,-h,-h); sm->fn_vertex3f( h, h,-h); sm->fn_vertex3f(-h, h,-h);
    sm->fn_end();
}

static void glut_draw_sphere(double radius, LONG slices, LONG stacks, BOOL wire) {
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
        sm->fn_begin(wire ? GL_LINE_LOOP : GL_QUAD_STRIP);
        for (LONG sl = 0; sl <= slices; sl++) {
            float th = (float)(2.0 * SM_PI * (double)sl / (double)slices);
            float ct = sm_cos(th), stn = sm_sin(th);
            float x0 = cp0 * ct, y0 = sp0, z0 = cp0 * stn;
            float x1 = cp1 * ct, y1 = sp1, z1 = cp1 * stn;
            sm->fn_normal3f(x0, y0, z0);
            sm->fn_vertex3f(radius * x0, radius * y0, radius * z0);
            if (!wire) {
                sm->fn_normal3f(x1, y1, z1);
                sm->fn_vertex3f(radius * x1, radius * y1, radius * z1);
            }
        }
        sm->fn_end();
    }
}

void c_glutSolidSphere(double radius, LONG slices, LONG stacks) {
    glut_draw_sphere(radius, slices, stacks, FALSE);
}

void c_glutWireSphere(double radius, LONG slices, LONG stacks) {
    glut_draw_sphere(radius, slices, stacks, TRUE);
}

void c_glutMainLoop(void) {
    ensure_libs();
    sm_ctx_t *sm = get_sm();
    if (g_fn_resh && g_win) {
        g_fn_resh(g_init_w, g_init_h);
    }
    g_dirty = TRUE;
    while (!g_quit) {
        if (exec_SetSignal(0, 1UL << 12 /* SIGBREAKF_CTRL_C */) & (1UL << 12)) break;

        if (g_win) {
            APTR uport = (APTR)(uintptr_t)am_rd32be((const UBYTE *)g_win + WIN_OFF_USERPORT);
            if (uport) {
                struct Message *m;
                while ((m = exec_GetMsg(uport)) != NULL) {
                    const UBYTE *im = (const UBYTE *)m;
                    ULONG cls = am_rd32be(im + IMSG_OFF_CLASS);
                    UWORD code = am_rd16be(im + IMSG_OFF_CODE);
                    exec_ReplyMsg(m);
                    if (cls == IDCMP_CLOSEWINDOW) {
                        g_quit = TRUE;
                    } else if (cls == IDCMP_NEWSIZE) {
                        const UBYTE *wp = (const UBYTE *)g_win;
                        ULONG bl = wp[WIN_OFF_BORDERLEFT], bt = wp[WIN_OFF_BORDERTOP];
                        ULONG br = wp[WIN_OFF_BORDERRIGHT], bb = wp[WIN_OFF_BORDERBOT];
                        ULONG ww = am_rd16be(wp + WIN_OFF_WIDTH), wh = am_rd16be(wp + WIN_OFF_HEIGHT);
                        LONG iw = (LONG)((ww > bl + br) ? (ww - bl - br) : 64);
                        LONG ih = (LONG)((wh > bt + bb) ? (wh - bt - bb) : 64);
                        if (sm && sm->fn_resize) sm->fn_resize((ULONG)iw, (ULONG)ih);
                        if (g_fn_resh) g_fn_resh(iw, ih);
                        g_dirty = TRUE;
                    } else if (cls == IDCMP_RAWKEY && !(code & 0x80U) && g_fn_spec) {
                        if (code == 0x4FU) g_fn_spec(GLUT_KEY_LEFT, 0, 0);
                        else if (code == 0x4CU) g_fn_spec(GLUT_KEY_UP, 0, 0);
                        else if (code == 0x4EU) g_fn_spec(GLUT_KEY_RIGHT, 0, 0);
                        else if (code == 0x4DU) g_fn_spec(GLUT_KEY_DOWN, 0, 0);
                        g_dirty = TRUE;
                    } else if (cls == IDCMP_VANILLAKEY && g_fn_key) {
                        g_fn_key((ULONG)(code & 0xFFU), 0, 0);
                        g_dirty = TRUE;
                    }
                }
            }
        }
        if (g_quit) break;
        if (g_fn_idle) g_fn_idle();
        if (g_dirty && g_fn_disp) {
            g_dirty = FALSE;
            g_fn_disp();
        }
        if (g_dos_base) am_dos_Delay(g_dos_base, 2);
    }

    if (g_win && g_int_base) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)g_win;
        (void)__amiga_lvo_call(g_int_base, -72 /* CloseWindow */, &r);
        g_win = NULL;
    }
    if (g_app_exit) g_app_exit(0);
}

AMINET_LIB_BASE_STUBS(aglut, aglut_init)
LVO_FN0(_aglut_noop, c_glutNoop)
LVO_FN1(_aglut_reg,  c_registerGLUT, "%a0")
LVO_FN2(_aglut_init, c_glutInit, "%a0", "%a1")
LVO_FN1(_aglut_dm,   c_glutInitDisplayMode, "%d0")
LVO_FN2(_aglut_pos,  c_glutInitWindowPosition, "%d0", "%d1")
LVO_FN2(_aglut_sz,   c_glutInitWindowSize, "%d0", "%d1")
LVO_FN0(_aglut_loop, c_glutMainLoop)
LVO_FN1(_aglut_cw,   c_glutCreateWindow, "%a0")
LVO_FN1(_aglut_dw,   c_glutDestroyWindow, "%d0")
LVO_FN0(_aglut_post, c_glutPostRedisplay)
LVO_FN0(_aglut_swap, c_glutSwapBuffers)
LVO_FN1(_aglut_cm,   c_glutCreateMenu, "%a0")
LVO_FN2(_aglut_ame,  c_glutAddMenuEntry, "%a0", "%d0")
LVO_FN1(_aglut_am,   c_glutAttachMenu, "%d0")
LVO_FN1(_aglut_disp, c_glutDisplayFunc, "%a0")
LVO_FN1(_aglut_resh, c_glutReshapeFunc, "%a0")
LVO_FN1(_aglut_key,  c_glutKeyboardFunc, "%a0")
LVO_FN1(_aglut_idle, c_glutIdleFunc, "%a0")
LVO_FN1(_aglut_spec, c_glutSpecialFunc, "%a0")
LVO_FP1(_aglut_scub, c_glutSolidCube)
LVO_FP1(_aglut_wcub, c_glutWireCube)
LVO_FP1_D0_D1(_aglut_ssph, c_glutSolidSphere)
LVO_FP1_D0_D1(_aglut_wsph, c_glutWireSphere)

#define TN4 (ULONG)_aglut_noop, (ULONG)_aglut_noop, (ULONG)_aglut_noop, (ULONG)_aglut_noop
#define TN10 TN4, TN4, (ULONG)_aglut_noop, (ULONG)_aglut_noop
#define TN25 TN10, TN10, TN4, (ULONG)_aglut_noop

static const ULONG g_aglut_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_aglut_open_entry, (ULONG)_aglut_close_entry, (ULONG)_aglut_expunge_entry, (ULONG)_aglut_extfunc_entry,
    (ULONG)_aglut_reg,  /* idx 0:  -30 registerGLUT */
    (ULONG)_aglut_init, /* idx 1:  -36 glutInit */
    (ULONG)_aglut_dm,   /* idx 2:  -42 glutInitDisplayMode */
    (ULONG)_aglut_noop, /* idx 3:  -48 */
    (ULONG)_aglut_pos,  /* idx 4:  -54 glutInitWindowPosition */
    (ULONG)_aglut_sz,   /* idx 5:  -60 glutInitWindowSize */
    (ULONG)_aglut_loop, /* idx 6:  -66 glutMainLoop */
    (ULONG)_aglut_cw,   /* idx 7:  -72 glutCreateWindow */
    (ULONG)_aglut_dw,   /* idx 8:  -78 glutDestroyWindow */
    (ULONG)_aglut_noop, /* idx 9:  -84 */
    (ULONG)_aglut_post, /* idx 10: -90 glutPostRedisplay */
    (ULONG)_aglut_swap, /* idx 11: -96 glutSwapBuffers */
    TN10, TN10,         /* idx 12..31: -102..-216 (20 slots) */
    (ULONG)_aglut_cm,   /* idx 32: -222 glutCreateMenu */
    (ULONG)_aglut_noop, (ULONG)_aglut_noop, (ULONG)_aglut_noop, /* idx 33..35: -228..-240 */
    (ULONG)_aglut_ame,  /* idx 36: -246 glutAddMenuEntry */
    TN4,                /* idx 37..40: -252..-270 */
    (ULONG)_aglut_am,   /* idx 41: -276 glutAttachMenu */
    (ULONG)_aglut_noop, /* idx 42: -282 */
    (ULONG)_aglut_disp, /* idx 43: -288 glutDisplayFunc */
    (ULONG)_aglut_resh, /* idx 44: -294 glutReshapeFunc */
    (ULONG)_aglut_key,  /* idx 45: -300 glutKeyboardFunc */
    TN4, (ULONG)_aglut_noop, /* idx 46..50: -306..-330 */
    (ULONG)_aglut_idle, /* idx 51: -336 glutIdleFunc */
    (ULONG)_aglut_noop, (ULONG)_aglut_noop, /* idx 52..53: -342..-348 */
    (ULONG)_aglut_spec, /* idx 54: -354 glutSpecialFunc */
    TN25,               /* idx 55..79: -360..-504 (25 slots) */
    (ULONG)_aglut_ssph, /* idx 80: -510 glutSolidSphere */
    (ULONG)_aglut_wsph, /* idx 81: -516 glutWireSphere */
    (ULONG)_aglut_noop, /* idx 82: -522 */
    (ULONG)_aglut_wcub, /* idx 83: -528 glutWireCube */
    (ULONG)_aglut_scub, /* idx 84: -534 glutSolidCube */
    TN25, TN4, (ULONG)_aglut_noop, /* idx 85..114: -540..-714 (30 slots) */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(aglut, "aglut.library", "aglut 3.1 (Clean-Room StormMesa)", 3)
