#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <X11/Xlib.h>

int main(int argc, char **argv) {
    const char *disp = NULL;
    int hold_ms = 0, x = 24, y = 260;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-display") == 0 && i + 1 < argc) disp = argv[++i];
        else if (strcmp(argv[i], "--hold-ms") == 0 && i + 1 < argc) hold_ms = atoi(argv[++i]);
        else if (strcmp(argv[i], "-x") == 0 && i + 1 < argc) x = atoi(argv[++i]);
        else if (strcmp(argv[i], "-y") == 0 && i + 1 < argc) y = atoi(argv[++i]);
    }
    Display *dpy = XOpenDisplay(disp);
    if (!dpy) { fprintf(stderr, "xterm: cannot open display\n"); return 1; }
    int W = 380, H = 148;
    Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), x, y, (unsigned)W, (unsigned)H, 2, 0xFF475569U, 0xFF0C1118U);
    XStoreName(dpy, win, "xterm - AmI x64 Shell");
    XSelectInput(dpy, win, ExposureMask | KeyPressMask);
    XMapWindow(dpy, win);
    GC gc = XCreateGC(dpy, win, 0, NULL);

    static const char *lines[] = {
        "AmI x64 X11R7 Terminal (MC68060 / ELF32)",
        "----------------------------------------",
        "root@amiga060:~# uname -a",
        "AmI x64 3.2.47 amiga060 m68k GNU/Linux",
        "root@amiga060:~# xdpyinfo | head -n 2",
        "name of display: :0",
        "extensions: MIT-SHM RANDR RENDER GLX",
        "root@amiga060:~# _"
    };
    XSetForeground(dpy, gc, 0xFF0C1118U);
    XFillRectangle(dpy, win, gc, 0, 0, (unsigned)W, (unsigned)H);
    XSetBackground(dpy, gc, 0xFF0C1118U);
    for (int i = 0; i < 8; i++) {
        XSetForeground(dpy, gc, (i == 0) ? 0xFF38BDF8U : ((i == 2 || i == 4 || i == 7) ? 0xFF4ADE80U : 0xFFE2E8F0U));
        XDrawString(dpy, win, gc, 8, 18 + i * 16, lines[i], (int)strlen(lines[i]));
    }
    XFlush(dpy);

    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
        struct timespec tn; clock_gettime(CLOCK_MONOTONIC, &tn);
        int elapsed = (int)((tn.tv_sec - t0.tv_sec) * 1000 + (tn.tv_nsec - t0.tv_nsec) / 1000000);
        if (hold_ms > 0 && elapsed >= hold_ms) break;
        XEvent ev;
        while (XPending(dpy) > 0) { XNextEvent(dpy, &ev); if (ev.type == ClientMessage) goto done; }
        usleep(50000);
    }
done:
    XFreeGC(dpy, gc); XDestroyWindow(dpy, win); XCloseDisplay(dpy);
    return 0;
}
