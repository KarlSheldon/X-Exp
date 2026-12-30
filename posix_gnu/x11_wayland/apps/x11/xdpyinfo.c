#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include "amigaos68k/amiga_lvo.h"
#include "mesa/mesa_pv.h"

int main(int argc, char **argv) {
    const char *disp = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-display") == 0 && i + 1 < argc) disp = argv[++i];
    }
    Display *dpy = XOpenDisplay(disp);
    if (!dpy) { fprintf(stderr, "xdpyinfo: unable to open display\n"); return 1; }
    printf("name of display:    %s\n", XDisplayString(dpy));
    printf("version number:     %d.%d\n", XProtocolVersion(dpy), XProtocolRevision(dpy));
    printf("vendor string:      %s\n", XServerVendor(dpy));
    printf("vendor release:     %d\n", XVendorRelease(dpy));
    printf("dimensions:         %dx%d pixels\n", DisplayWidth(dpy, 0), DisplayHeight(dpy, 0));
    printf("depth of root:      %d\n", DefaultDepth(dpy, 0));
    int n = 0; char **exts = XListExtensions(dpy, &n);
    printf("number of extensions: %d\n", n);
    for (int i = 0; i < n; i++) printf("    %s\n", exts[i]);
    if (exts) XFreeExtensionList(exts);
    if (amiga_mesa_rd(PV_MESA_MAGIC) == PV_MESA_MAGIC_VAL) {
        printf("x64 bridge auth:    %u\n", amiga_mesa_rd(PV_MESA_X11WL_AUTH));
        printf("x64 x11 ops:        %u\n", amiga_mesa_rd(PV_MESA_X11_OPS));
    }
    XCloseDisplay(dpy);
    return 0;
}
