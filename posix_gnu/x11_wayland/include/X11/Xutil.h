#ifndef _X11_XUTIL_H_
#define _X11_XUTIL_H_

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PMinSize    (1L<<4)
#define PMaxSize    (1L<<5)
#define PPosition   (1L<<2)
#define PSize       (1L<<3)

typedef struct {
    long flags;
    int x, y;
    int width, height;
    int min_width, min_height;
    int max_width, max_height;
} XSizeHints;

int    XLookupString(XKeyEvent *ev, char *buf, int nbytes, KeySym *ks_ret, void *status);
void   XSetNormalHints(Display *dpy, Window w, XSizeHints *hints);
XSizeHints *XAllocSizeHints(void);

#ifdef __cplusplus
}
#endif

#endif /* _X11_XUTIL_H_ */
