#ifndef _X11_EXTENSIONS_XSHM_H_
#define _X11_EXTENSIONS_XSHM_H_

#include <X11/Xlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned long ShmSeg;

typedef struct {
    ShmSeg shmseg;
    int    shmid;     /* SysV shmid or memfd (>=0 when fd_mode=1) */
    char  *shmaddr;
    Bool   readOnly;
    int    fd_mode;   /* 1 if backed by memfd + SCM_RIGHTS */
    size_t size;
} XShmSegmentInfo;

Bool    XShmQueryExtension(Display *dpy);
Bool    XShmQueryVersion(Display *dpy, int *major, int *minor, Bool *pixmaps);
XImage *XShmCreateImage(Display *dpy, Visual *vis, unsigned int depth, int format,
                        char *data, XShmSegmentInfo *shminfo,
                        unsigned int width, unsigned int height);
Bool    XShmAttach(Display *dpy, XShmSegmentInfo *shminfo);
Bool    XShmDetach(Display *dpy, XShmSegmentInfo *shminfo);
Bool    XShmPutImage(Display *dpy, Drawable d, GC gc, XImage *img,
                     int sx, int sy, int dx, int dy,
                     unsigned int w, unsigned int h, Bool send_event);

#ifdef __cplusplus
}
#endif

#endif /* _X11_EXTENSIONS_XSHM_H_ */
