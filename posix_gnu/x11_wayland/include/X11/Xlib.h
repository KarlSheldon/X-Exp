#ifndef _X11_XLIB_H_
#define _X11_XLIB_H_

#include <stdint.h>
#include <stddef.h>
#include <X11/X.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int Bool;
typedef int Status;
typedef char *XPointer;

#define True  1
#define False 0

typedef struct _XDisplay Display;
typedef struct _XGC *GC;

typedef struct {
    VisualID visualid;
    int      c_class;
    unsigned long red_mask, green_mask, blue_mask;
    int      bits_per_rgb;
    int      map_entries;
} Visual;

typedef struct {
    int width, height;
    int xoffset;
    int format;
    char *data;
    int byte_order;
    int bitmap_unit;
    int bitmap_bit_order;
    int bitmap_pad;
    int depth;
    int bytes_per_line;
    int bits_per_pixel;
    unsigned long red_mask, green_mask, blue_mask;
    XPointer obdata;
} XImage;

typedef struct {
    short x, y;
} XPoint;

typedef struct {
    short x1, y1, x2, y2;
} XSegment;

typedef struct {
    short x, y;
    unsigned short width, height;
} XRectangle;

typedef struct {
    short x, y;
    unsigned short width, height;
    short angle1, angle2;
} XArc;

typedef struct {
    int function;
    unsigned long plane_mask;
    unsigned long foreground;
    unsigned long background;
    int line_width;
    int line_style;
    int cap_style;
    int join_style;
    int fill_style;
    Font font;
    int subwindow_mode;
    Bool graphics_exposures;
} XGCValues;

typedef struct {
    Pixmap background_pixmap;
    unsigned long background_pixel;
    Pixmap border_pixmap;
    unsigned long border_pixel;
    int bit_gravity;
    int win_gravity;
    int backing_store;
    Bool override_redirect;
    long event_mask;
    Colormap colormap;
    Cursor cursor;
} XSetWindowAttributes;

typedef struct {
    int x, y;
    int width, height;
    int border_width;
    int depth;
    Visual *visual;
    Window root;
    int c_class;
    long your_event_mask;
    int map_state;
    Bool override_redirect;
} XWindowAttributes;

typedef struct {
    int x, y;
    int width, height;
    int border_width;
    Window sibling;
    int stack_mode;
} XWindowChanges;

typedef struct {
    short lbearing, rbearing, width, ascent, descent;
    unsigned short attributes;
} XCharStruct;

typedef struct _XFontStruct {
    Font fid;
    int direction;
    unsigned min_char_or_byte2;
    unsigned max_char_or_byte2;
    int ascent;
    int descent;
    XCharStruct max_bounds;
    XCharStruct min_bounds;
} XFontStruct;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int keycode;
    Bool same_screen;
} XKeyEvent;
typedef XKeyEvent XKeyPressedEvent;
typedef XKeyEvent XKeyReleasedEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int button;
    Bool same_screen;
} XButtonEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    char is_hint;
    Bool same_screen;
} XMotionEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    int x, y;
    int width, height;
    int count;
} XExposeEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window event;
    Window window;
    int x, y;
    int width, height;
    int border_width;
    Window above;
    Bool override_redirect;
} XConfigureEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Atom message_type;
    int format;
    union {
        char b[20];
        short s[10];
        long l[5];
    } data;
} XClientMessageEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Atom atom;
    Time time;
    int state;
} XPropertyEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    int mode;
    int detail;
} XFocusChangeEvent;

typedef union _XEvent {
    int type;
    XKeyEvent xkey;
    XButtonEvent xbutton;
    XMotionEvent xmotion;
    XExposeEvent xexpose;
    XConfigureEvent xconfigure;
    XClientMessageEvent xclient;
    XPropertyEvent xproperty;
    XFocusChangeEvent xfocus;
    long pad[24];
} XEvent;

typedef struct {
    unsigned char ext_data;
    int major_opcode;
    int first_event;
    int first_error;
} XExtInfo;

/* Core Display helpers */
Display *XOpenDisplay(const char *display_name);
int      XCloseDisplay(Display *dpy);
int      XFlush(Display *dpy);
int      XSync(Display *dpy, Bool discard);
int      XNoOp(Display *dpy);
int      XConnectionNumber(Display *dpy);
const char *XDisplayString(Display *dpy);
const char *XServerVendor(Display *dpy);
int      XVendorRelease(Display *dpy);
int      XProtocolVersion(Display *dpy);
int      XProtocolRevision(Display *dpy);
int      XDefaultScreen(Display *dpy);
int      XScreenCount(Display *dpy);
Window   XRootWindow(Display *dpy, int scr);
Window   XDefaultRootWindow(Display *dpy);
int      XDisplayWidth(Display *dpy, int scr);
int      XDisplayHeight(Display *dpy, int scr);
int      XDefaultDepth(Display *dpy, int scr);
Visual  *XDefaultVisual(Display *dpy, int scr);
Colormap XDefaultColormap(Display *dpy, int scr);
unsigned long XBlackPixel(Display *dpy, int scr);
unsigned long XWhitePixel(Display *dpy, int scr);

#define RootWindow(d, s)        XRootWindow((d), (s))
#define DefaultRootWindow(d)    XDefaultRootWindow((d))
#define DefaultScreen(d)        XDefaultScreen((d))
#define ScreenCount(d)          XScreenCount((d))
#define DisplayWidth(d, s)      XDisplayWidth((d), (s))
#define DisplayHeight(d, s)     XDisplayHeight((d), (s))
#define DefaultDepth(d, s)      XDefaultDepth((d), (s))
#define DefaultVisual(d, s)     XDefaultVisual((d), (s))
#define DefaultColormap(d, s)   XDefaultColormap((d), (s))
#define BlackPixel(d, s)        XBlackPixel((d), (s))
#define WhitePixel(d, s)        XWhitePixel((d), (s))
#define ConnectionNumber(d)     XConnectionNumber((d))
#define ServerVendor(d)         XServerVendor((d))
#define VendorRelease(d)        XVendorRelease((d))
#define ProtocolVersion(d)      XProtocolVersion((d))
#define ProtocolRevision(d)     XProtocolRevision((d))
#define DisplayString(d)        XDisplayString((d))

/* Window management */
Window XCreateSimpleWindow(Display *dpy, Window parent, int x, int y,
                           unsigned int w, unsigned int h, unsigned int bw,
                           unsigned long border, unsigned long bg);
Window XCreateWindow(Display *dpy, Window parent, int x, int y,
                     unsigned int w, unsigned int h, unsigned int bw,
                     int depth, unsigned int c_class, Visual *vis,
                     unsigned long valuemask, XSetWindowAttributes *attrs);
int    XDestroyWindow(Display *dpy, Window w);
int    XMapWindow(Display *dpy, Window w);
int    XMapRaised(Display *dpy, Window w);
int    XUnmapWindow(Display *dpy, Window w);
int    XConfigureWindow(Display *dpy, Window w, unsigned int mask, XWindowChanges *changes);
int    XMoveResizeWindow(Display *dpy, Window w, int x, int y, unsigned int width, unsigned int height);
int    XRaiseWindow(Display *dpy, Window w);
int    XLowerWindow(Display *dpy, Window w);
int    XSelectInput(Display *dpy, Window w, long event_mask);
int    XStoreName(Display *dpy, Window w, const char *name);
int    XSetWMProtocols(Display *dpy, Window w, Atom *protocols, int count);
int    XSetInputFocus(Display *dpy, Window focus, int revert_to, Time time);
int    XGetInputFocus(Display *dpy, Window *focus, int *revert_to);
Status XGetGeometry(Display *dpy, Drawable d, Window *root, int *x, int *y,
                    unsigned int *w, unsigned int *h, unsigned int *bw, unsigned int *depth);
Bool   XQueryPointer(Display *dpy, Window w, Window *root, Window *child,
                     int *rx, int *ry, int *wx, int *wy, unsigned int *mask);

/* Atoms & properties */
Atom   XInternAtom(Display *dpy, const char *name, Bool only_if_exists);
char  *XGetAtomName(Display *dpy, Atom atom);
int    XChangeProperty(Display *dpy, Window w, Atom prop, Atom type, int format,
                       int mode, const unsigned char *data, int nelements);
int    XDeleteProperty(Display *dpy, Window w, Atom prop);
int    XGetWindowProperty(Display *dpy, Window w, Atom prop, long offset, long length,
                          Bool del, Atom req_type, Atom *actual_type, int *actual_format,
                          unsigned long *nitems, unsigned long *bytes_after, unsigned char **prop_return);

/* Graphics & Pixmaps */
Pixmap XCreatePixmap(Display *dpy, Drawable d, unsigned int w, unsigned int h, unsigned int depth);
int    XFreePixmap(Display *dpy, Pixmap p);
GC     XCreateGC(Display *dpy, Drawable d, unsigned long valuemask, XGCValues *values);
int    XChangeGC(Display *dpy, GC gc, unsigned long valuemask, XGCValues *values);
int    XFreeGC(Display *dpy, GC gc);
int    XSetForeground(Display *dpy, GC gc, unsigned long fg);
int    XSetBackground(Display *dpy, GC gc, unsigned long bg);
int    XSetFunction(Display *dpy, GC gc, int func);
int    XSetLineAttributes(Display *dpy, GC gc, unsigned int lw, int ls, int cs, int js);
int    XSetFont(Display *dpy, GC gc, Font font);
int    XClearWindow(Display *dpy, Window w);
int    XClearArea(Display *dpy, Window w, int x, int y, unsigned int width, unsigned int height, Bool exposures);
int    XCopyArea(Display *dpy, Drawable src, Drawable dst, GC gc, int sx, int sy,
                 unsigned int w, unsigned int h, int dx, int dy);
int    XDrawPoint(Display *dpy, Drawable d, GC gc, int x, int y);
int    XDrawPoints(Display *dpy, Drawable d, GC gc, XPoint *pts, int n, int mode);
int    XDrawLine(Display *dpy, Drawable d, GC gc, int x1, int y1, int x2, int y2);
int    XDrawLines(Display *dpy, Drawable d, GC gc, XPoint *pts, int n, int mode);
int    XDrawSegments(Display *dpy, Drawable d, GC gc, XSegment *segs, int n);
int    XDrawRectangle(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h);
int    XDrawRectangles(Display *dpy, Drawable d, GC gc, XRectangle *rects, int n);
int    XFillRectangle(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h);
int    XFillRectangles(Display *dpy, Drawable d, GC gc, XRectangle *rects, int n);
int    XFillPolygon(Display *dpy, Drawable d, GC gc, XPoint *pts, int n, int shape, int mode);
int    XDrawArc(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h, int a1, int a2);
int    XFillArc(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h, int a1, int a2);
int    XDrawString(Display *dpy, Drawable d, GC gc, int x, int y, const char *str, int len);
int    XDrawImageString(Display *dpy, Drawable d, GC gc, int x, int y, const char *str, int len);

/* Images */
XImage *XCreateImage(Display *dpy, Visual *vis, unsigned int depth, int format,
                     int offset, char *data, unsigned int w, unsigned int h,
                     int bitmap_pad, int bytes_per_line);
int    XDestroyImage(XImage *img);
int    XPutImage(Display *dpy, Drawable d, GC gc, XImage *img,
                 int sx, int sy, int dx, int dy, unsigned int w, unsigned int h);
XImage *XGetImage(Display *dpy, Drawable d, int x, int y, unsigned int w, unsigned int h,
                  unsigned long plane_mask, int format);

/* Fonts */
Font         XLoadFont(Display *dpy, const char *name);
int          XUnloadFont(Display *dpy, Font f);
XFontStruct *XLoadQueryFont(Display *dpy, const char *name);
int          XFreeFont(Display *dpy, XFontStruct *fs);
int          XTextWidth(XFontStruct *fs, const char *str, int len);

/* Events */
int    XPending(Display *dpy);
int    XNextEvent(Display *dpy, XEvent *ev);
Bool   XCheckMaskEvent(Display *dpy, long event_mask, XEvent *ev);
int    XSendEvent(Display *dpy, Window w, Bool propagate, long event_mask, XEvent *ev);
int    XBell(Display *dpy, int percent);

/* Extensions */
Bool   XQueryExtension(Display *dpy, const char *name, int *major_op, int *first_ev, int *first_err);
char **XListExtensions(Display *dpy, int *nexts);
int    XFreeExtensionList(char **list);
int    XFree(void *data);

/* Internal helpers used by libXext / libXrandr / libXrender */
int    _aix_x11_fd(Display *dpy);
int    _aix_x11_send_raw(Display *dpy, const void *buf, size_t len, int pass_fd);
int    _aix_x11_recv_raw(Display *dpy, void *buf, size_t len);
XID    _aix_x11_alloc_xid(Display *dpy);
uint32_t _aix_x11_next_seq(Display *dpy);
int    _aix_x11_read_reply(Display *dpy, uint32_t seq, uint8_t hdr32[32], void **extra_out, uint32_t *extra_len);
void   _aix_x11_poll_events(Display *dpy, int wait_ms);

#ifdef __cplusplus
}
#endif

#endif /* _X11_XLIB_H_ */
