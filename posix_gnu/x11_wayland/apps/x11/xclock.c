#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xlib.h>

int main(int argc, char **argv) {
    const char *disp = NULL;
    int hold_ms = 0, x = 24, y = 46;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-display") == 0 && i + 1 < argc) disp = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "-x") == 0 && i + 1 < argc) x = atoi(argv[++i]);
        else if (strcmp(argv[i], "-y") == 0 && i + 1 < argc) y = atoi(argv[++i]);
    }
    Display *dpy = XOpenDisplay(disp);
    if (!dpy) { fprintf(stderr, "xclock: cannot open display\n"); return 1; }
    int W = 170, H = 186;
    Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), x, y, (unsigned)W, (unsigned)H, 2, 0xFF334155U, 0xFFF8FAFCU);
    XStoreName(dpy, win, "xclock");
    XSelectInput(dpy, win, ExposureMask | ButtonPressMask | KeyPressMask);
    XMapWindow(dpy, win);
    GC gc = XCreateGC(dpy, win, 0, NULL);

    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    int last_sec = -1;
    for (;;) {
        struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
        int elapsed = (int)((tn.tv_sec - t0.tv_sec) * 1000 + (tn.tv_nsec - t0.tv_nsec) / 1000000);
        if (hold_ms > 0 && elapsed >= hold_ms) break;
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        if (tm && tm->tm_sec != last_sec) {
            last_sec = tm->tm_sec;
            XSetForeground(dpy, gc, 0xFFF1F5F9U);
            XFillRectangle(dpy, win, gc, 0, 0, (unsigned)W, (unsigned)H);
            int cx = W / 2, cy = 78, r = 64;
            XSetForeground(dpy, gc, 0xFFFFFFFFU);
            XFillArc(dpy, win, gc, cx - r, cy - r, (unsigned)(r * 2), (unsigned)(r * 2), 0, 360 * 64);
            XSetForeground(dpy, gc, 0xFF1E293BU);
            XDrawArc(dpy, win, gc, cx - r, cy - r, (unsigned)(r * 2), (unsigned)(r * 2), 0, 360 * 64);
            for (int h = 0; h < 12; h++) {
                double a = (h * 30.0 - 90.0) * 3.14159265 / 180.0;
                XDrawLine(dpy, win, gc, cx + (int)(cos(a) * (r - 10)), cy + (int)(sin(a) * (r - 10)),
                          cx + (int)(cos(a) * (r - 2)), cy + (int)(sin(a) * (r - 2)));
            }
            double ha = (((tm->tm_hour % 12) * 30.0 + tm->tm_min * 0.5) - 90.0) * 3.14159265 / 180.0;
            double ma = ((tm->tm_min * 6.0) - 90.0) * 3.14159265 / 180.0;
            double sa = ((tm->tm_sec * 6.0) - 90.0) * 3.14159265 / 180.0;
            XSetLineAttributes(dpy, gc, 3, 0, 0, 0);
            XSetForeground(dpy, gc, 0xFF0F172AU);
            XDrawLine(dpy, win, gc, cx, cy, cx + (int)(cos(ha) * 34), cy + (int)(sin(ha) * 34));
            XSetLineAttributes(dpy, gc, 2, 0, 0, 0);
            XDrawLine(dpy, win, gc, cx, cy, cx + (int)(cos(ma) * 48), cy + (int)(sin(ma) * 48));
            XSetLineAttributes(dpy, gc, 1, 0, 0, 0);
            XSetForeground(dpy, gc, 0xFFDC2626U);
            XDrawLine(dpy, win, gc, cx, cy, cx + (int)(cos(sa) * 54), cy + (int)(sin(sa) * 54));
            XFillArc(dpy, win, gc, cx - 3, cy - 3, 6, 6, 0, 360 * 64);
            char buf[32]; snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec);
            XSetForeground(dpy, gc, 0xFF0F172AU);
            XSetBackground(dpy, gc, 0xFFF1F5F9U);
            XDrawString(dpy, win, gc, 53, 170, buf, (int)strlen(buf));
            XFlush(dpy);
        }
        XEvent ev;
        while (XPending(dpy) > 0) { XNextEvent(dpy, &ev); if (ev.type == ClientMessage) goto done; }
        usleep(50000);
    }
done:
    XFreeGC(dpy, gc); XDestroyWindow(dpy, win); XCloseDisplay(dpy);
    return 0;
}
