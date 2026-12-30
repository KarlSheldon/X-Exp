#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GL/glx.h>
#include <mesa/mesa_pv.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int magic;
    int initialized;
} egl_dpy_t;

typedef struct {
    int magic;
    int w, h;
    uint32_t *ext_win_argb;
} egl_surf_t;

static egl_dpy_t g_dpy = { 0x45474C44, 0 };
static int g_cfg_token = 0x43464731;
static EGLint g_egl_err = EGL_SUCCESS;

EGLDisplay eglGetDisplay(EGLNativeDisplayType id) {
    (void)id;
    return (EGLDisplay)&g_dpy;
}

EGLBoolean eglInitialize(EGLDisplay dpy, EGLint *major, EGLint *minor) {
    if (dpy != &g_dpy) { g_egl_err = EGL_BAD_DISPLAY; return EGL_FALSE; }
    g_dpy.initialized = 1;
    if (major) *major = 1;
    if (minor) *minor = 5;
    g_egl_err = EGL_SUCCESS;
    return EGL_TRUE;
}

EGLBoolean eglTerminate(EGLDisplay dpy) {
    if (dpy != &g_dpy) { g_egl_err = EGL_BAD_DISPLAY; return EGL_FALSE; }
    g_dpy.initialized = 0;
    return EGL_TRUE;
}

const char *eglQueryString(EGLDisplay dpy, EGLint name) {
    if (dpy != &g_dpy) return NULL;
    switch (name) {
        case EGL_VENDOR:      return "Mesa Project / AmI x64";
        case EGL_VERSION:     return "1.5 Mesa 24.3";
        case EGL_CLIENT_APIS: return "OpenGL OpenGL_ES";
        case EGL_EXTENSIONS:  return "EGL_KHR_create_context EGL_KHR_surfaceless_context EGL_MESA_platform_surfaceless";
        default: return "";
    }
}

EGLBoolean eglBindAPI(EGLenum api) {
    return (api == EGL_OPENGL_ES_API || api == EGL_OPENGL_API) ? EGL_TRUE : EGL_FALSE;
}

EGLBoolean eglChooseConfig(EGLDisplay dpy, const EGLint *attribs, EGLConfig *configs, EGLint cfg_size, EGLint *num_cfg) {
    (void)attribs;
    if (dpy != &g_dpy || !num_cfg) { g_egl_err = EGL_BAD_PARAMETER; return EGL_FALSE; }
    *num_cfg = 1;
    if (configs && cfg_size > 0) configs[0] = (EGLConfig)&g_cfg_token;
    g_egl_err = EGL_SUCCESS;
    return EGL_TRUE;
}

EGLSurface eglCreatePbufferSurface(EGLDisplay dpy, EGLConfig cfg, const EGLint *attribs) {
    (void)cfg;
    if (dpy != &g_dpy) { g_egl_err = EGL_BAD_DISPLAY; return EGL_NO_SURFACE; }
    int w = 320, h = 240;
    if (attribs) {
        for (int i = 0; attribs[i] != EGL_NONE; i += 2) {
            if (attribs[i] == EGL_WIDTH)  w = attribs[i + 1];
            if (attribs[i] == EGL_HEIGHT) h = attribs[i + 1];
        }
    }
    egl_surf_t *s = (egl_surf_t *)calloc(1, sizeof(*s));
    if (!s) return EGL_NO_SURFACE;
    s->magic = 0x53555246; s->w = w; s->h = h;
    return (EGLSurface)s;
}

EGLSurface eglCreateWindowSurface(EGLDisplay dpy, EGLConfig cfg, EGLNativeWindowType win, const EGLint *attribs) {
    egl_surf_t *s = (egl_surf_t *)eglCreatePbufferSurface(dpy, cfg, attribs);
    if (s) s->ext_win_argb = (uint32_t *)win;
    return (EGLSurface)s;
}

EGLBoolean eglDestroySurface(EGLDisplay dpy, EGLSurface surf) {
    (void)dpy;
    free(surf);
    return EGL_TRUE;
}

EGLContext eglCreateContext(EGLDisplay dpy, EGLConfig cfg, EGLContext share, const EGLint *attribs) {
    (void)cfg; (void)share; (void)attribs;
    if (dpy != &g_dpy) { g_egl_err = EGL_BAD_DISPLAY; return EGL_NO_CONTEXT; }
    return (EGLContext)aiXGLCreateContext(320, 240, NULL);
}

EGLBoolean eglDestroyContext(EGLDisplay dpy, EGLContext ctx) {
    (void)dpy;
    aiXGLDestroyContext(ctx);
    return EGL_TRUE;
}

EGLBoolean eglMakeCurrent(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext ctx) {
    (void)dpy; (void)read;
    egl_surf_t *s = (egl_surf_t *)draw;
    if (ctx && s) {
        mesa_ctx_resize((mesa_sw_ctx_t *)ctx, s->w, s->h, s->ext_win_argb);
    }
    aiXGLMakeCurrent(ctx);
    g_egl_err = EGL_SUCCESS;
    return EGL_TRUE;
}

EGLBoolean eglSwapBuffers(EGLDisplay dpy, EGLSurface surf) {
    (void)dpy;
    egl_surf_t *s = (egl_surf_t *)surf;
    glFinish();
    if (s && s->ext_win_argb) return EGL_TRUE;
    return EGL_TRUE;
}

EGLint eglGetError(void) {
    EGLint e = g_egl_err;
    g_egl_err = EGL_SUCCESS;
    return e;
}

void *eglGetProcAddress(const char *name) {
    return glXGetProcAddress((const GLubyte *)name);
}
