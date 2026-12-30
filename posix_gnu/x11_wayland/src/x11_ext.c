#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/Xrender.h>

#ifndef SYS_memfd_create
#define SYS_memfd_create 354
#endif

#define X_EXT_SHM_MAJOR    130
#define X_EXT_RANDR_MAJOR  140
#define X_EXT_RENDER_MAJOR 150

static inline void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static inline uint16_t get_u16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }

/* ---- MIT-SHM (memfd + SCM_RIGHTS zero-copy!) ---- */
Bool XShmQueryExtension(Display *dpy) {
    int maj = 0, fe = 0, ferr = 0;
    return XQueryExtension(dpy, "MIT-SHM", &maj, &fe, &ferr);
}
Bool XShmQueryVersion(Display *dpy, int *major, int *minor, Bool *pixmaps) {
    if (!XShmQueryExtension(dpy)) return False;
    if (major) *major = 1;
    if (minor) *minor = 2;
    if (pixmaps) *pixmaps = False;
    return True;
}
XImage *XShmCreateImage(Display *dpy, Visual *vis, unsigned int depth, int format,
                        char *data, XShmSegmentInfo *shminfo, unsigned int w, unsigned int h) {
    XImage *img = XCreateImage(dpy, vis, depth, format, 0, data, w, h, 32, (int)(w * 4U));
    if (img) img->obdata = (XPointer)shminfo;
    if (shminfo) shminfo->size = (size_t)w * (size_t)h * 4U;
    return img;
}
Bool XShmAttach(Display *dpy, XShmSegmentInfo *si) {
    if (!dpy || !si) return False;
    if (si->fd_mode && si->shmid >= 0) {
        si->shmseg = _aix_x11_alloc_xid(dpy);
        uint8_t b[16];
        b[0] = X_EXT_SHM_MAJOR; b[1] = 1; /* AttachFD */ put_u16(b + 2, 4);
        put_u32(b + 4, (uint32_t)si->shmseg);
        put_u32(b + 8, (uint32_t)si->size);
        b[12] = si->readOnly ? 1 : 0; b[13] = b[14] = b[15] = 0;
        _aix_x11_next_seq(dpy);
        return (_aix_x11_send_raw(dpy, b, 16, si->shmid) == 0) ? True : False;
    }
    return False;
}
Bool XShmDetach(Display *dpy, XShmSegmentInfo *si) {
    if (!dpy || !si || !si->shmseg) return False;
    uint8_t b[8]; b[0] = X_EXT_SHM_MAJOR; b[1] = 2; put_u16(b + 2, 2);
    put_u32(b + 4, (uint32_t)si->shmseg);
    _aix_x11_next_seq(dpy);
    return (_aix_x11_send_raw(dpy, b, 8, -1) == 0) ? True : False;
}
Bool XShmPutImage(Display *dpy, Drawable d, GC gc, XImage *img,
                  int sx, int sy, int dx, int dy, unsigned int w, unsigned int h, Bool send_ev) {
    if (!dpy || !img || !img->obdata) return False;
    XShmSegmentInfo *si = (XShmSegmentInfo *)img->obdata;
    if (!si->shmseg) return (XPutImage(dpy, d, gc, img, sx, sy, dx, dy, w, h) == 0) ? True : False;
    uint8_t b[36]; memset(b, 0, sizeof(b));
    b[0] = X_EXT_SHM_MAJOR; b[1] = 3; /* PutImage */ put_u16(b + 2, 9);
    put_u32(b + 4, (uint32_t)d);
    put_u32(b + 8, (uint32_t)si->shmseg);
    put_u16(b + 12, (uint16_t)img->width);
    put_u16(b + 14, (uint16_t)img->height);
    put_u16(b + 16, (uint16_t)sx);
    put_u16(b + 18, (uint16_t)sy);
    put_u16(b + 20, (uint16_t)w);
    put_u16(b + 22, (uint16_t)h);
    put_u16(b + 24, (uint16_t)dx);
    put_u16(b + 26, (uint16_t)dy);
    b[28] = send_ev ? 1 : 0;
    _aix_x11_next_seq(dpy);
    return (_aix_x11_send_raw(dpy, b, 36, -1) == 0) ? True : False;
}

/* ---- RANDR ---- */
Bool XRRQueryExtension(Display *dpy, int *eb, int *errb) {
    int maj = 0, fe = 0, ferr = 0;
    Bool ok = XQueryExtension(dpy, "RANDR", &maj, &fe, &ferr);
    if (eb) *eb = fe; if (errb) *errb = ferr;
    return ok;
}
Status XRRQueryVersion(Display *dpy, int *maj, int *min) {
    if (!XRRQueryExtension(dpy, NULL, NULL)) return 0;
    if (maj) *maj = 1; if (min) *min = 5;
    return 1;
}
XRRScreenConfiguration *XRRGetScreenInfo(Display *dpy, Window w) {
    (void)w;
    XRRScreenConfiguration *cfg = (XRRScreenConfiguration *)calloc(1, sizeof(*cfg));
    if (!cfg) return NULL;
    uint8_t b[4] = { X_EXT_RANDR_MAJOR, 1, 0, 1 };
    uint32_t seq = _aix_x11_next_seq(dpy);
    _aix_x11_send_raw(dpy, b, 4, -1);
    uint8_t rh[32];
    if (_aix_x11_read_reply(dpy, seq, rh, NULL, NULL) == 0) {
        cfg->width = get_u16(rh + 8);
        cfg->height = get_u16(rh + 10);
    } else {
        cfg->width = DisplayWidth(dpy, 0);
        cfg->height = DisplayHeight(dpy, 0);
    }
    cfg->rate = 60;
    cfg->n_sizes = 3;
    cfg->sizes[0].width = 640;  cfg->sizes[0].height = 480;
    cfg->sizes[1].width = 800;  cfg->sizes[1].height = 600;
    cfg->sizes[2].width = 1024; cfg->sizes[2].height = 768;
    return cfg;
}
void XRRFreeScreenConfigInfo(XRRScreenConfiguration *c) { free(c); }
XRRScreenSize *XRRConfigSizes(XRRScreenConfiguration *c, int *n) { if (n) *n = c ? c->n_sizes : 0; return c ? c->sizes : NULL; }
Status XRRSetScreenConfig(Display *dpy, XRRScreenConfiguration *c, Drawable dr, int idx, int rot, Time t) {
    (void)dr; (void)rot; (void)t;
    if (!c || idx < 0 || idx >= c->n_sizes) return 0;
    uint8_t b[8]; b[0] = X_EXT_RANDR_MAJOR; b[1] = 2; put_u16(b + 2, 2);
    put_u16(b + 4, (uint16_t)c->sizes[idx].width);
    put_u16(b + 6, (uint16_t)c->sizes[idx].height);
    _aix_x11_next_seq(dpy);
    return (_aix_x11_send_raw(dpy, b, 8, -1) == 0) ? Success : 0;
}

/* ---- RENDER ---- */
Bool XRenderQueryExtension(Display *dpy, int *eb, int *errb) {
    int maj = 0, fe = 0, ferr = 0;
    Bool ok = XQueryExtension(dpy, "RENDER", &maj, &fe, &ferr);
    if (eb) *eb = fe; if (errb) *errb = ferr;
    return ok;
}
Status XRenderQueryVersion(Display *dpy, int *maj, int *min) {
    if (!XRenderQueryExtension(dpy, NULL, NULL)) return 0;
    if (maj) *maj = 0; if (min) *min = 11;
    return 1;
}
void XRenderFillRectangle(Display *dpy, int op, Drawable dst, const XRenderColor *col,
                          int x, int y, unsigned int w, unsigned int h) {
    if (!dpy || !col) return;
    uint32_t argb = ((uint32_t)(col->alpha >> 8) << 24) |
                    ((uint32_t)(col->red >> 8) << 16)   |
                    ((uint32_t)(col->green >> 8) << 8)  |
                    ((uint32_t)(col->blue >> 8));
    uint8_t b[20]; b[0] = X_EXT_RENDER_MAJOR; b[1] = (uint8_t)op; put_u16(b + 2, 5);
    put_u32(b + 4, (uint32_t)dst); put_u32(b + 8, argb);
    put_u16(b + 12, (uint16_t)x); put_u16(b + 14, (uint16_t)y);
    put_u16(b + 16, (uint16_t)w); put_u16(b + 18, (uint16_t)h);
    _aix_x11_next_seq(dpy);
    _aix_x11_send_raw(dpy, b, 20, -1);
}
