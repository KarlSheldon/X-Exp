#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/extensions/XShm.h>
#include <GL/gl.h>

#ifndef SYS_memfd_create
#define SYS_memfd_create 354
#endif

static void draw_gear(float r_in, float r_out, float tooth_h, int teeth,
                      float cr, float cg, float cb, float cx, float cy, float ang) {
    float step = 6.2831853f / (float)teeth;
    glBegin(GL_TRIANGLES);
    for (int i = 0; i < teeth; i++) {
        float a0 = ang + (float)i * step;
        float a1 = a0 + step * 0.25f;
        float a2 = a0 + step * 0.50f;
        float a3 = a0 + step * 0.75f;
        float a4 = a0 + step;
        float shade = 0.72f + 0.28f * sinf(a0 + 0.6f);
        glColor3f(cr * shade, cg * shade, cb * shade);
        /* Ring sector */
        glVertex3f(cx + cosf(a0) * r_in,  cy + sinf(a0) * r_in,  0.0f);
        glVertex3f(cx + cosf(a0) * r_out, cy + sinf(a0) * r_out, 0.0f);
        glVertex3f(cx + cosf(a4) * r_out, cy + sinf(a4) * r_out, 0.0f);
        glVertex3f(cx + cosf(a0) * r_in,  cy + sinf(a0) * r_in,  0.0f);
        glVertex3f(cx + cosf(a4) * r_out, cy + sinf(a4) * r_out, 0.0f);
        glVertex3f(cx + cosf(a4) * r_in,  cy + sinf(a4) * r_in,  0.0f);
        /* Tooth */
        float rt = r_out + tooth_h;
        glColor3f(cr, cg, cb);
        glVertex3f(cx + cosf(a1) * r_out, cy + sinf(a1) * r_out, 0.0f);
        glVertex3f(cx + cosf(a1) * rt,    cy + sinf(a1) * rt,    0.0f);
        glVertex3f(cx + cosf(a2) * rt,    cy + sinf(a2) * rt,    0.0f);
        glVertex3f(cx + cosf(a1) * r_out, cy + sinf(a1) * r_out, 0.0f);
        glVertex3f(cx + cosf(a2) * rt,    cy + sinf(a2) * rt,    0.0f);
        glVertex3f(cx + cosf(a2) * r_out, cy + sinf(a2) * r_out, 0.0f);
        (void)a3;
    }
    glEnd();
}

int main(int argc, char **argv) {
    const char *disp = NULL;
    int hold_ms = 0, x = 212, y = 178, max_frames = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-display") == 0 && i + 1 < argc) disp = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) max_frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "-x") == 0 && i + 1 < argc) x = atoi(argv[++i]);
        else if (strcmp(argv[i], "-y") == 0 && i + 1 < argc) y = atoi(argv[++i]);
    }
    Display *dpy = XOpenDisplay(disp);
    if (!dpy) { fprintf(stderr, "glxgears: cannot open display\n"); return 1; }
    int W = 220, H = 180;
    Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), x, y, (unsigned)W, (unsigned)H, 2, 0xFF334155U, 0xFF0A0F1CU);
    XStoreName(dpy, win, "glxgears (Mesa3D)");
    XMapWindow(dpy, win);
    GC gc = XCreateGC(dpy, win, 0, NULL);

    int use_shm = 0;
    XShmSegmentInfo si; memset(&si, 0, sizeof(si)); si.shmid = -1;
    uint32_t *pix = NULL;
    XImage *img = NULL;
    size_t sz = (size_t)W * (size_t)H * 4U;
    if (XShmQueryExtension(dpy)) {
        int mfd = (int)syscall(SYS_memfd_create, "glxgears-shm", 0);
        if (mfd >= 0 && ftruncate(mfd, (off_t)sz) == 0) {
            void *m = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
            if (m != MAP_FAILED) {
                si.shmid = mfd; si.shmaddr = (char *)m; si.fd_mode = 1; si.size = sz;
                img = XShmCreateImage(dpy, DefaultVisual(dpy, 0), 24, ZPixmap, (char *)m, &si, (unsigned)W, (unsigned)H);
                if (img && XShmAttach(dpy, &si)) { pix = (uint32_t *)m; use_shm = 1; }
            }
        }
    }
    if (!pix) {
        pix = (uint32_t *)calloc((size_t)W * (size_t)H, 4U);
        img = XCreateImage(dpy, DefaultVisual(dpy, 0), 24, ZPixmap, 0, (char *)pix, (unsigned)W, (unsigned)H, 32, W * 4);
    }

    void *gl = aiXGLCreateContext(W, H, pix);
    if (gl) {
        aiXGLMakeCurrent(gl);
        glViewport(0, 0, W, H);
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        glOrtho(-1.3, 1.3, -1.05, 1.05, -2.0, 2.0);
        glMatrixMode(GL_MODELVIEW);
    }

    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int f = 0;; f++) {
        struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
        int elapsed = (int)((tn.tv_sec - t0.tv_sec) * 1000 + (tn.tv_nsec - t0.tv_nsec) / 1000000);
        if ((hold_ms > 0 && elapsed >= hold_ms) || (max_frames > 0 && f >= max_frames)) break;
        if (gl) {
            glClearColor(0.05f, 0.08f, 0.14f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glLoadIdentity();
            float a = (float)f * 0.08f;
            draw_gear(0.18f, 0.44f, 0.11f, 12, 0.92f, 0.25f, 0.25f, -0.35f, -0.10f, a);
            draw_gear(0.12f, 0.28f, 0.09f, 8,  0.22f, 0.85f, 0.42f,  0.48f, -0.10f, -a * 1.5f + 0.3f);
            draw_gear(0.10f, 0.24f, 0.08f, 8,  0.25f, 0.56f, 0.98f, -0.35f,  0.64f, -a * 1.5f + 0.1f);
            glFinish();
        }
        if (use_shm) XShmPutImage(dpy, win, gc, img, 0, 0, 0, 0, (unsigned)W, (unsigned)H, False);
        else XPutImage(dpy, win, gc, img, 0, 0, 0, 0, (unsigned)W, (unsigned)H);
        XFlush(dpy);
        XEvent ev;
        while (XPending(dpy) > 0) { XNextEvent(dpy, &ev); if (ev.type == ClientMessage) goto done; }
        usleep(40000);
    }
done:
    if (gl) aiXGLDestroyContext(gl);
    if (use_shm) { XShmDetach(dpy, &si); munmap(si.shmaddr, si.size); close(si.shmid); free(img); }
    else XDestroyImage(img);
    XFreeGC(dpy, gc); XDestroyWindow(dpy, win); XCloseDisplay(dpy);
    return 0;
}
