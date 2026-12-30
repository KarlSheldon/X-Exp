#ifndef _X11_EXTENSIONS_XRANDR_H_
#define _X11_EXTENSIONS_XRANDR_H_

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int width, height;
    int mwidth, mheight;
} XRRScreenSize;

typedef struct {
    int width, height;
    short rate;
    int n_sizes;
    XRRScreenSize sizes[4];
} XRRScreenConfiguration;

Bool XRRQueryExtension(Display *dpy, int *event_base, int *error_base);
Status XRRQueryVersion(Display *dpy, int *major, int *minor);
XRRScreenConfiguration *XRRGetScreenInfo(Display *dpy, Window window);
void XRRFreeScreenConfigInfo(XRRScreenConfiguration *config);
XRRScreenSize *XRRConfigSizes(XRRScreenConfiguration *config, int *nsizes);
Status XRRSetScreenConfig(Display *dpy, XRRScreenConfiguration *config, Drawable draw,
                          int size_index, int rotation, Time timestamp);

#ifdef __cplusplus
}
#endif

#endif /* _X11_EXTENSIONS_XRANDR_H_ */
