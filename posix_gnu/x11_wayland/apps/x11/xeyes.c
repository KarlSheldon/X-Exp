#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xlib.h>

int main(int argc, char **argv) {
    const char *disp = NULL;
    int hold_ms = 0, x = 212, y = 46;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-display") == 0 && i + 1 < argc) disp = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "-x") == 0 && i + 1 < argc) x = atoi(argv[++i]);
        else if (strcmp(argv[i], "-y") == 0 && i + 1 < argc) y = atoi(argv[++i]);
    }
    Display *dpy = XOpenDisplay(disp);
    if (!dpy) { fprintf(stderr, "xeyes: cannot open display\n"); return 1; }
    int W = 160, H = 100;
    Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), x, y, (unsigned)W, (unsigned)H, 2, 0xFF334155U, 0xFFE2E8F0U);
    XStoreName(dpy, win, "xeyes");
    XSelectInput(dpy, win, ExposureMask | PointerMotionMask);
    XMapWindow(dpy, win);
    GC gc = XCreateGC(dpy, win, 0, NULL);

    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int frame = 0;; frame++) {
        struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
        int elapsed = (int)((tn.tv_sec - t0.tv_sec) * 1000 + (tn.tv_nsec - t0.tv_nsec) / 1000000);
        if (hold_ms > 0 && elapsed >= hold_ms) break;
        Window rr, cr; int rx = 0, ry = 0, wx = W / 2, wy = H / 2; unsigned mask = 0;
        XQueryPointer(dpy, win, &rr, &cr, &rx, &ry, &wx, &wy, &mask);

        XSetForeground(dpy, gc, 0xFFCBD5E1U);
        XFillRectangle(dpy, win, gc, 0, 0, (unsigned)W, (unsigned)H);
        int ecx[2] = { 46, 114 }, ecy = 50, erx = 28, ery = 36;
        for (int i = 0; i < 2; i++) {
            XSetForeground(dpy, gc, 0xFFFFFFFFU);
            XFillArc(dpy, win, gc, ecx[i] - erx, ecy - ery, (unsigned)(erx * 2), (unsigned)(ery * 2), 0, 360 * 64);
            XSetForeground(dpy, gc, 0xFF0F172AU);
            XDrawArc(dpy, win, gc, ecx[i] - erx, ecy - ery, (unsigned)(erx * 2), (unsigned)(ery * 2), 0, 360 * 64);
            double dx = (double)(wx - ecx[i]), dy = (double)(wy - ecy);
            double len = sqrt(dx * dx + dy * dy);
            if (len < 1.0) { dx = cos(frame * 0.2); dy = sin(frame * 0.2); len = 1.0; }
            int px = ecx[i] + (int)((dx / len) * 12.0);
            int py = ecy + (int)((dy / len) * 16.0);
            XFillArc(dpy, win, gc, px - 8, py - 10, 16, 20, 0, 360 * 64);
            XSetForeground(dpy, gc, 0xFFFFFFFFU);
            XFillArc(dpy, win, gc, px - 3, py - 5, 4, 4, 0, 360 * 64);
        }
        XFlush(dpy);
        XEvent ev;
        while (XPending(dpy) > 0) { XNextEvent(dpy, &ev); if (ev.type == ClientMessage) goto done; }
        usleep(60000);
    }
done:
    XFreeGC(dpy, gc); XDestroyWindow(dpy, win); XCloseDisplay(dpy);
    return 0;
}
