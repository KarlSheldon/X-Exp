#ifndef _X11_EXTENSIONS_XRENDER_H_
#define _X11_EXTENSIONS_XRENDER_H_

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PictOpClear  0
#define PictOpSrc    1
#define PictOpOver   3

typedef struct {
    unsigned short red, green, blue, alpha;
} XRenderColor;

Bool XRenderQueryExtension(Display *dpy, int *event_base, int *error_base);
Status XRenderQueryVersion(Display *dpy, int *major, int *minor);
void XRenderFillRectangle(Display *dpy, int op, Drawable dst, const XRenderColor *color,
                          int x, int y, unsigned int w, unsigned int h);

#ifdef __cplusplus
}
#endif

#endif /* _X11_EXTENSIONS_XRENDER_H_ */
