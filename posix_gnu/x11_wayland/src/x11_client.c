#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>

#define X11_EVQ_CAP 64

struct _XGC {
    GContext gid;
    uint32_t fg;
    uint32_t bg;
    int      func;
    int      lw;
    Font     font;
};

struct _XDisplay {
    int      fd;
    char     disp_name[64];
    char     vendor[64];
    int      vendor_rel;
    int      proto_maj;
    int      proto_min;
    int      width;
    int      height;
    int      depth;
    Window   root;
    Visual   visual;
    uint32_t next_xid;
    uint32_t xid_base;
    uint32_t seq;
    XEvent   evq[X11_EVQ_CAP];
    int      ev_h, ev_t, ev_cnt;
};

static inline void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static inline void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static inline uint16_t get_u16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }
static inline uint32_t get_u32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline int16_t get_s16(const uint8_t *p) { return (int16_t)get_u16(p); }

int _aix_x11_fd(Display *dpy) { return dpy ? dpy->fd : -1; }
XID _aix_x11_alloc_xid(Display *dpy) { return dpy ? (XID)(dpy->xid_base | (dpy->next_xid++ & 0x001FFFFFU)) : 0; }
uint32_t _aix_x11_next_seq(Display *dpy) { return dpy ? ++dpy->seq : 0; }

int _aix_x11_send_raw(Display *dpy, const void *buf, size_t len, int pass_fd) {
    if (!dpy || dpy->fd < 0) return -1;
    const uint8_t *p = (const uint8_t *)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n;
        if (sent == 0 && pass_fd >= 0) {
            struct iovec iov = { (void *)p, len };
            struct msghdr msg;
            memset(&msg, 0, sizeof(msg));
            msg.msg_iov = &iov;
            msg.msg_iovlen = 1;
            union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr a; } ctrl;
            memset(&ctrl, 0, sizeof(ctrl));
            msg.msg_control = ctrl.b;
            msg.msg_controllen = sizeof(ctrl.b);
            struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
            cm->cmsg_level = SOL_SOCKET; cm->cmsg_type = SCM_RIGHTS; cm->cmsg_len = CMSG_LEN(sizeof(int));
            memcpy(CMSG_DATA(cm), &pass_fd, sizeof(int));
            n = sendmsg(dpy->fd, &msg, MSG_NOSIGNAL);
        } else {
            n = send(dpy->fd, p + sent, len - sent, MSG_NOSIGNAL);
        }
        if (n > 0) { sent += (size_t)n; continue; }
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd = { dpy->fd, POLLOUT, 0 };
            poll(&pfd, 1, 50);
            continue;
        }
        return -1;
    }
    return 0;
}

int _aix_x11_recv_raw(Display *dpy, void *buf, size_t len) {
    if (!dpy || dpy->fd < 0) return -1;
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    int retries = 0;
    while (got < len) {
        ssize_t n = recv(dpy->fd, p + got, len - got, 0);
        if (n > 0) { got += (size_t)n; retries = 0; continue; }
        if (n == 0) return -1;
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            struct pollfd pfd = { dpy->fd, POLLIN, 0 };
            if (poll(&pfd, 1, 250) <= 0) {
                if (got == 0) return 0;
                if (++retries < 20) continue;
                return -1;
            }
            continue;
        }
        return -1;
    }
    return (int)got;
}

static void push_xevent(Display *dpy, const uint8_t raw[32]) {
    if (dpy->ev_cnt >= X11_EVQ_CAP) return;
    XEvent *ev = &dpy->evq[dpy->ev_t];
    memset(ev, 0, sizeof(*ev));
    int type = raw[0] & 0x7FU;
    ev->type = type;
    if (type == Expose) {
        ev->xexpose.type = Expose; ev->xexpose.display = dpy;
        ev->xexpose.serial = get_u16(raw + 2);
        ev->xexpose.window = get_u32(raw + 4);
        ev->xexpose.x = get_u16(raw + 8); ev->xexpose.y = get_u16(raw + 10);
        ev->xexpose.width = get_u16(raw + 12); ev->xexpose.height = get_u16(raw + 14);
        ev->xexpose.count = get_u16(raw + 16);
    } else if (type == ButtonPress || type == ButtonRelease) {
        ev->xbutton.type = type; ev->xbutton.display = dpy;
        ev->xbutton.button = raw[1];
        ev->xbutton.time = get_u32(raw + 4);
        ev->xbutton.root = get_u32(raw + 8);
        ev->xbutton.window = get_u32(raw + 12);
        ev->xbutton.x_root = get_s16(raw + 20); ev->xbutton.y_root = get_s16(raw + 22);
        ev->xbutton.x = get_s16(raw + 24); ev->xbutton.y = get_s16(raw + 26);
        ev->xbutton.state = get_u16(raw + 28);
    } else if (type == MotionNotify) {
        ev->xmotion.type = MotionNotify; ev->xmotion.display = dpy;
        ev->xmotion.time = get_u32(raw + 4);
        ev->xmotion.root = get_u32(raw + 8);
        ev->xmotion.window = get_u32(raw + 12);
        ev->xmotion.x_root = get_s16(raw + 20); ev->xmotion.y_root = get_s16(raw + 22);
        ev->xmotion.x = get_s16(raw + 24); ev->xmotion.y = get_s16(raw + 26);
        ev->xmotion.state = get_u16(raw + 28);
    } else if (type == KeyPress || type == KeyRelease) {
        ev->xkey.type = type; ev->xkey.display = dpy;
        ev->xkey.keycode = raw[1];
        ev->xkey.time = get_u32(raw + 4);
        ev->xkey.root = get_u32(raw + 8);
        ev->xkey.window = get_u32(raw + 12);
        ev->xkey.x = get_s16(raw + 24); ev->xkey.y = get_s16(raw + 26);
        ev->xkey.state = get_u16(raw + 28);
    } else if (type == ConfigureNotify) {
        ev->xconfigure.type = ConfigureNotify; ev->xconfigure.display = dpy;
        ev->xconfigure.event = get_u32(raw + 4);
        ev->xconfigure.window = get_u32(raw + 8);
        ev->xconfigure.x = get_s16(raw + 16); ev->xconfigure.y = get_s16(raw + 18);
        ev->xconfigure.width = get_u16(raw + 20); ev->xconfigure.height = get_u16(raw + 22);
    } else if (type == ClientMessage) {
        ev->xclient.type = ClientMessage; ev->xclient.display = dpy;
        ev->xclient.format = raw[1];
        ev->xclient.window = get_u32(raw + 4);
        ev->xclient.message_type = get_u32(raw + 8);
        for (int i = 0; i < 5; i++) ev->xclient.data.l[i] = (long)get_u32(raw + 12 + i * 4);
    } else if (type == MapNotify || type == UnmapNotify) {
        ev->xconfigure.window = get_u32(raw + 8);
    }
    dpy->ev_t = (dpy->ev_t + 1) % X11_EVQ_CAP;
    dpy->ev_cnt++;
}

void _aix_x11_poll_events(Display *dpy, int wait_ms) {
    if (!dpy || dpy->fd < 0) return;
    struct pollfd pfd = { dpy->fd, POLLIN, 0 };
    if (poll(&pfd, 1, wait_ms) <= 0) return;
    for (;;) {
        uint8_t raw[32];
        ssize_t n = recv(dpy->fd, raw, 32, MSG_PEEK);
        if (n < 32) break;
        if (raw[0] == 1 || raw[0] == 0) break; /* reply or error */
        if (_aix_x11_recv_raw(dpy, raw, 32) != 32) break;
        push_xevent(dpy, raw);
    }
}

int _aix_x11_read_reply(Display *dpy, uint32_t seq, uint8_t hdr32[32], void **extra_out, uint32_t *extra_len) {
    if (extra_out) *extra_out = NULL;
    if (extra_len) *extra_len = 0;
    for (int guard = 0; guard < 256; guard++) {
        uint8_t raw[32];
        int r = _aix_x11_recv_raw(dpy, raw, 32);
        if (r != 32) {
            if (r == 0) continue;
            return -1;
        }
        if (raw[0] == 1) { /* Reply */
            uint32_t words = get_u32(raw + 4);
            uint32_t bytes = words * 4U;
            uint16_t rseq = get_u16(raw + 2);
            if (seq != 0 && rseq != (uint16_t)(seq & 0xFFFFU) &&
                (uint16_t)((seq & 0xFFFFU) - rseq) < 32U) {
                uint8_t disc[256];
                uint32_t rem = bytes;
                while (rem) {
                    uint32_t ch = rem > sizeof(disc) ? sizeof(disc) : rem;
                    if (_aix_x11_recv_raw(dpy, disc, ch) != (int)ch) return -1;
                    rem -= ch;
                }
                continue;
            }
            memcpy(hdr32, raw, 32);
            if (bytes > 0) {
                if (extra_out && extra_len) {
                    void *ex = malloc(bytes);
                    if (!ex) return -1;
                    if (_aix_x11_recv_raw(dpy, ex, bytes) != (int)bytes) { free(ex); return -1; }
                    *extra_out = ex;
                    *extra_len = bytes;
                } else {
                    uint8_t disc[256];
                    uint32_t rem = bytes;
                    while (rem) {
                        uint32_t ch = rem > sizeof(disc) ? sizeof(disc) : rem;
                        if (_aix_x11_recv_raw(dpy, disc, ch) != (int)ch) return -1;
                        rem -= ch;
                    }
                }
            }
            return 0;
        }
        if (raw[0] == 0) { /* Error */
            memcpy(hdr32, raw, 32);
            return -2;
        }
        push_xevent(dpy, raw);
    }
    return -1;
}

Display *XOpenDisplay(const char *display_name) {
    const char *dn = (display_name && display_name[0]) ? display_name : getenv("DISPLAY");
    if (!dn || !dn[0]) dn = ":0";
    int dnum = 0;
    char host[64]; host[0] = '\0';
    const char *colon = strchr(dn, ':');
    if (colon) {
        size_t hl = (size_t)(colon - dn);
        if (hl >= sizeof(host)) hl = sizeof(host) - 1;
        memcpy(host, dn, hl); host[hl] = '\0';
        dnum = atoi(colon + 1);
    }
    int fd = -1;
    if (host[0] == '\0' || strcmp(host, "unix") == 0) {
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) return NULL;
        struct sockaddr_un sa;
        memset(&sa, 0, sizeof(sa));
        sa.sun_family = AF_UNIX;
        snprintf(sa.sun_path, sizeof(sa.sun_path), "/tmp/.X11-unix/X%d", dnum);
        if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) { close(fd); return NULL; }
    } else {
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return NULL;
        struct sockaddr_in sin;
        memset(&sin, 0, sizeof(sin));
        sin.sin_family = AF_INET;
        sin.sin_port = htons((uint16_t)(6000 + dnum));
        inet_pton(AF_INET, host, &sin.sin_addr);
        if (connect(fd, (struct sockaddr *)&sin, sizeof(sin)) < 0) { close(fd); return NULL; }
    }

    Display *dpy = (Display *)calloc(1, sizeof(*dpy));
    if (!dpy) { close(fd); return NULL; }
    dpy->fd = fd;
    snprintf(dpy->disp_name, sizeof(dpy->disp_name), "%s", dn);

    /* X11 big-endian connection setup */
    uint8_t req[12];
    memset(req, 0, sizeof(req));
    req[0] = 'B';
    put_u16(req + 2, 11);
    put_u16(req + 4, 0);
    if (_aix_x11_send_raw(dpy, req, 12, -1) != 0) { close(fd); free(dpy); return NULL; }

    uint8_t rhdr[8];
    if (_aix_x11_recv_raw(dpy, rhdr, 8) != 8 || rhdr[0] != 1) { close(fd); free(dpy); return NULL; }
    dpy->proto_maj = get_u16(rhdr + 2);
    dpy->proto_min = get_u16(rhdr + 4);
    uint32_t add_bytes = (uint32_t)get_u16(rhdr + 6) * 4U;
    uint8_t *body = (uint8_t *)malloc(add_bytes);
    if (!body) { close(fd); free(dpy); return NULL; }
    if (_aix_x11_recv_raw(dpy, body, add_bytes) != (int)add_bytes) { free(body); close(fd); free(dpy); return NULL; }

    dpy->vendor_rel = (int)get_u32(body + 0);
    dpy->xid_base   = get_u32(body + 4);
    dpy->next_xid   = 1U;
    uint16_t vlen   = get_u16(body + 16);
    uint32_t nfmt   = body[21];
    uint32_t vpad   = (4U - (vlen & 3U)) & 3U;
    size_t vl_cp = vlen < sizeof(dpy->vendor) - 1 ? vlen : sizeof(dpy->vendor) - 1;
    memcpy(dpy->vendor, body + 32, vl_cp);
    dpy->vendor[vl_cp] = '\0';

    size_t off = 32U + vlen + vpad + nfmt * 8U;
    if (off + 40U <= add_bytes) {
        dpy->root   = get_u32(body + off + 0);
        dpy->width  = get_u16(body + off + 20);
        dpy->height = get_u16(body + off + 22);
        dpy->depth  = body[off + 38];
    } else {
        dpy->root = 1; dpy->width = 640; dpy->height = 480; dpy->depth = 24;
    }
    dpy->visual.visualid = 0x21U;
    dpy->visual.c_class = TrueColor;
    dpy->visual.red_mask = 0x00FF0000UL;
    dpy->visual.green_mask = 0x0000FF00UL;
    dpy->visual.blue_mask = 0x000000FFUL;
    dpy->visual.bits_per_rgb = 8;
    dpy->visual.map_entries = 256;
    free(body);

    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    return dpy;
}

int XCloseDisplay(Display *dpy) { if (!dpy) return 0; if (dpy->fd >= 0) close(dpy->fd); free(dpy); return 0; }
int XFlush(Display *dpy) { return (dpy && dpy->fd >= 0) ? 0 : -1; }
int XNoOp(Display *dpy) {
    uint8_t b[4] = { X_NoOperation, 0, 0, 1 };
    _aix_x11_next_seq(dpy);
    return _aix_x11_send_raw(dpy, b, 4, -1);
}
int XSync(Display *dpy, Bool discard) {
    uint8_t b[4] = { X_GetInputFocus, 0, 0, 1 };
    uint32_t seq = _aix_x11_next_seq(dpy);
    if (_aix_x11_send_raw(dpy, b, 4, -1) != 0) return -1;
    uint8_t rh[32];
    if (_aix_x11_read_reply(dpy, seq, rh, NULL, NULL) != 0) return -1;
    if (discard) dpy->ev_h = dpy->ev_t = dpy->ev_cnt = 0;
    return 0;
}

const char *XDisplayString(Display *dpy) { return dpy ? dpy->disp_name : ""; }
const char *XServerVendor(Display *dpy) { return dpy ? dpy->vendor : ""; }
int XVendorRelease(Display *dpy) { return dpy ? dpy->vendor_rel : 0; }
int XProtocolVersion(Display *dpy) { return dpy ? dpy->proto_maj : 11; }
int XProtocolRevision(Display *dpy) { return dpy ? dpy->proto_min : 0; }
int XDefaultScreen(Display *dpy) { (void)dpy; return 0; }
int XScreenCount(Display *dpy) { (void)dpy; return 1; }
Window XRootWindow(Display *dpy, int s) { (void)s; return dpy ? dpy->root : 0; }
Window XDefaultRootWindow(Display *dpy) { return dpy ? dpy->root : 0; }
int XDisplayWidth(Display *dpy, int s) { (void)s; return dpy ? dpy->width : 0; }
int XDisplayHeight(Display *dpy, int s) { (void)s; return dpy ? dpy->height : 0; }
int XDefaultDepth(Display *dpy, int s) { (void)s; return dpy ? dpy->depth : 24; }
Visual *XDefaultVisual(Display *dpy, int s) { (void)s; return dpy ? &dpy->visual : NULL; }
Colormap XDefaultColormap(Display *dpy, int s) { (void)dpy; (void)s; return 0x20UL; }
unsigned long XBlackPixel(Display *dpy, int s) { (void)dpy; (void)s; return 0xFF000000UL; }
unsigned long XWhitePixel(Display *dpy, int s) { (void)dpy; (void)s; return 0xFFFFFFFFUL; }

Window XCreateWindow(Display *dpy, Window parent, int x, int y, unsigned int w, unsigned int h,
                     unsigned int bw, int depth, unsigned int c_class, Visual *vis,
                     unsigned long vmask, XSetWindowAttributes *attrs) {
    Window wid = _aix_x11_alloc_xid(dpy);
    uint8_t b[64]; memset(b, 0, sizeof(b));
    uint32_t vals[4]; int nv = 0; uint32_t em = 0;
    if (attrs && (vmask & CWBackPixel)) { em |= CWBackPixel; vals[nv++] = (uint32_t)attrs->background_pixel; }
    if (attrs && (vmask & CWBorderPixel)) { em |= CWBorderPixel; vals[nv++] = (uint32_t)attrs->border_pixel; }
    if (attrs && (vmask & CWEventMask)) { em |= CWEventMask; vals[nv++] = (uint32_t)attrs->event_mask; }
    uint16_t words = (uint16_t)(8 + nv);
    b[0] = X_CreateWindow; b[1] = (uint8_t)(depth ? depth : dpy->depth); put_u16(b + 2, words);
    put_u32(b + 4, (uint32_t)wid); put_u32(b + 8, (uint32_t)parent);
    put_u16(b + 12, (uint16_t)x); put_u16(b + 14, (uint16_t)y);
    put_u16(b + 16, (uint16_t)w); put_u16(b + 18, (uint16_t)h);
    put_u16(b + 20, (uint16_t)bw); put_u16(b + 22, (uint16_t)(c_class ? c_class : InputOutput));
    put_u32(b + 24, vis ? (uint32_t)vis->visualid : 0U);
    put_u32(b + 28, em);
    for (int i = 0; i < nv; i++) put_u32(b + 32 + i * 4, vals[i]);
    _aix_x11_next_seq(dpy);
    _aix_x11_send_raw(dpy, b, (size_t)words * 4U, -1);
    return wid;
}

Window XCreateSimpleWindow(Display *dpy, Window parent, int x, int y, unsigned int w, unsigned int h,
                           unsigned int bw, unsigned long border, unsigned long bg) {
    XSetWindowAttributes a; memset(&a, 0, sizeof(a));
    a.background_pixel = bg; a.border_pixel = border;
    return XCreateWindow(dpy, parent, x, y, w, h, bw, dpy->depth, InputOutput, &dpy->visual,
                         CWBackPixel | CWBorderPixel, &a);
}

int XDestroyWindow(Display *dpy, Window w) {
    uint8_t b[8]; b[0] = X_DestroyWindow; b[1] = 0; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)w);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 8, -1);
}
int XMapWindow(Display *dpy, Window w) {
    uint8_t b[8]; b[0] = X_MapWindow; b[1] = 0; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)w);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 8, -1);
}
int XMapRaised(Display *dpy, Window w) { XRaiseWindow(dpy, w); return XMapWindow(dpy, w); }
int XUnmapWindow(Display *dpy, Window w) {
    uint8_t b[8]; b[0] = X_UnmapWindow; b[1] = 0; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)w);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 8, -1);
}
int XConfigureWindow(Display *dpy, Window w, unsigned int mask, XWindowChanges *c) {
    uint8_t b[40]; memset(b, 0, sizeof(b));
    uint32_t vals[7]; int nv = 0;
    if (mask & CWX) vals[nv++] = (uint32_t)c->x;
    if (mask & CWY) vals[nv++] = (uint32_t)c->y;
    if (mask & CWWidth) vals[nv++] = (uint32_t)c->width;
    if (mask & CWHeight) vals[nv++] = (uint32_t)c->height;
    if (mask & CWBorderWidth) vals[nv++] = (uint32_t)c->border_width;
    if (mask & CWSibling) vals[nv++] = (uint32_t)c->sibling;
    if (mask & CWStackMode) vals[nv++] = (uint32_t)c->stack_mode;
    uint16_t words = (uint16_t)(3 + nv);
    b[0] = X_ConfigureWindow; put_u16(b + 2, words); put_u32(b + 4, (uint32_t)w); put_u16(b + 8, (uint16_t)mask);
    for (int i = 0; i < nv; i++) put_u32(b + 12 + i * 4, vals[i]);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, (size_t)words * 4U, -1);
}
int XMoveResizeWindow(Display *dpy, Window w, int x, int y, unsigned int wi, unsigned int h) {
    XWindowChanges c = { x, y, (int)wi, (int)h, 0, 0, 0 };
    return XConfigureWindow(dpy, w, CWX | CWY | CWWidth | CWHeight, &c);
}
int XRaiseWindow(Display *dpy, Window w) { XWindowChanges c; memset(&c, 0, sizeof(c)); c.stack_mode = Above; return XConfigureWindow(dpy, w, CWStackMode, &c); }
int XLowerWindow(Display *dpy, Window w) { XWindowChanges c; memset(&c, 0, sizeof(c)); c.stack_mode = Below; return XConfigureWindow(dpy, w, CWStackMode, &c); }

int XSelectInput(Display *dpy, Window w, long event_mask) {
    uint8_t b[16]; b[0] = X_ChangeWindowAttributes; b[1] = 0; put_u16(b + 2, 4);
    put_u32(b + 4, (uint32_t)w); put_u32(b + 8, CWEventMask); put_u32(b + 12, (uint32_t)event_mask);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 16, -1);
}

int XStoreName(Display *dpy, Window w, const char *name) {
    return XChangeProperty(dpy, w, XA_WM_NAME, XA_STRING, 8, PropModeReplace,
                           (const unsigned char *)(name ? name : ""), name ? (int)strlen(name) : 0);
}
int XSetWMProtocols(Display *dpy, Window w, Atom *protocols, int count) {
    Atom wmp = XInternAtom(dpy, "WM_PROTOCOLS", False);
    return XChangeProperty(dpy, w, wmp, XA_ATOM, 32, PropModeReplace, (const unsigned char *)protocols, count);
}
int XSetInputFocus(Display *dpy, Window focus, int revert_to, Time t) {
    uint8_t b[12]; b[0] = X_SetInputFocus; b[1] = (uint8_t)revert_to; put_u16(b + 2, 3);
    put_u32(b + 4, (uint32_t)focus); put_u32(b + 8, (uint32_t)t);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 12, -1);
}
int XGetInputFocus(Display *dpy, Window *focus, int *revert_to) {
    uint8_t b[4] = { X_GetInputFocus, 0, 0, 1 };
    uint32_t seq = _aix_x11_next_seq(dpy);
    if (_aix_x11_send_raw(dpy, b, 4, -1) != 0) return -1;
    uint8_t rh[32];
    if (_aix_x11_read_reply(dpy, seq, rh, NULL, NULL) != 0) return -1;
    if (revert_to) *revert_to = rh[1];
    if (focus) *focus = get_u32(rh + 8);
    return 1;
}
Status XGetGeometry(Display *dpy, Drawable d, Window *root, int *x, int *y,
                    unsigned int *w, unsigned int *h, unsigned int *bw, unsigned int *depth) {
    uint8_t b[8]; b[0] = X_GetGeometry; b[1] = 0; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)d);
    uint32_t seq = _aix_x11_next_seq(dpy);
    if (_aix_x11_send_raw(dpy, b, 8, -1) != 0) return 0;
    uint8_t rh[32];
    if (_aix_x11_read_reply(dpy, seq, rh, NULL, NULL) != 0) return 0;
    if (depth) *depth = rh[1];
    if (root) *root = get_u32(rh + 8);
    if (x) *x = get_s16(rh + 12); if (y) *y = get_s16(rh + 14);
    if (w) *w = get_u16(rh + 16); if (h) *h = get_u16(rh + 18);
    if (bw) *bw = get_u16(rh + 20);
    return 1;
}
Bool XQueryPointer(Display *dpy, Window w, Window *root, Window *child,
                   int *rx, int *ry, int *wx, int *wy, unsigned int *mask) {
    uint8_t b[8]; b[0] = X_QueryPointer; b[1] = 0; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)w);
    uint32_t seq = _aix_x11_next_seq(dpy);
    if (_aix_x11_send_raw(dpy, b, 8, -1) != 0) return False;
    uint8_t rh[32];
    if (_aix_x11_read_reply(dpy, seq, rh, NULL, NULL) != 0) return False;
    if (root) *root = get_u32(rh + 8);
    if (child) *child = get_u32(rh + 12);
    if (rx) *rx = get_s16(rh + 16); if (ry) *ry = get_s16(rh + 18);
    if (wx) *wx = get_s16(rh + 20); if (wy) *wy = get_s16(rh + 22);
    if (mask) *mask = get_u16(rh + 24);
    return True;
}

Atom XInternAtom(Display *dpy, const char *name, Bool only_if_exists) {
    uint16_t nlen = (uint16_t)(name ? strlen(name) : 0);
    uint16_t pad = (uint16_t)((4U - (nlen & 3U)) & 3U);
    uint16_t total = (uint16_t)(8U + nlen + pad);
    uint8_t *b = (uint8_t *)calloc(1, total);
    if (!b) return None;
    b[0] = X_InternAtom; b[1] = only_if_exists ? 1 : 0; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u16(b + 4, nlen);
    if (nlen) memcpy(b + 8, name, nlen);
    uint32_t seq = _aix_x11_next_seq(dpy);
    _aix_x11_send_raw(dpy, b, total, -1);
    free(b);
    uint8_t rh[32];
    if (_aix_x11_read_reply(dpy, seq, rh, NULL, NULL) != 0) return None;
    return (Atom)get_u32(rh + 8);
}

int XChangeProperty(Display *dpy, Window w, Atom prop, Atom type, int format,
                    int mode, const unsigned char *data, int nelements) {
    uint32_t bytes = (uint32_t)nelements * (uint32_t)(format / 8);
    uint32_t pad = (4U - (bytes & 3U)) & 3U;
    uint32_t total = 24U + bytes + pad;
    uint8_t *b = (uint8_t *)calloc(1, total);
    if (!b) return -1;
    b[0] = X_ChangeProperty; b[1] = (uint8_t)mode; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u32(b + 4, (uint32_t)w); put_u32(b + 8, (uint32_t)prop); put_u32(b + 12, (uint32_t)type);
    b[16] = (uint8_t)format; put_u32(b + 20, (uint32_t)nelements);
    if (bytes && data) memcpy(b + 24, data, bytes);
    _aix_x11_next_seq(dpy);
    int rc = _aix_x11_send_raw(dpy, b, total, -1);
    free(b);
    return rc;
}

int XDeleteProperty(Display *dpy, Window w, Atom prop) {
    uint8_t b[12]; b[0] = X_DeleteProperty; b[1] = 0; put_u16(b + 2, 3);
    put_u32(b + 4, (uint32_t)w); put_u32(b + 8, (uint32_t)prop);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 12, -1);
}

int XGetWindowProperty(Display *dpy, Window w, Atom prop, long offset, long length,
                       Bool del, Atom req_type, Atom *actual_type, int *actual_format,
                       unsigned long *nitems, unsigned long *bytes_after, unsigned char **prop_ret) {
    uint8_t b[24]; b[0] = X_GetProperty; b[1] = del ? 1 : 0; put_u16(b + 2, 6);
    put_u32(b + 4, (uint32_t)w); put_u32(b + 8, (uint32_t)prop); put_u32(b + 12, (uint32_t)req_type);
    put_u32(b + 16, (uint32_t)offset); put_u32(b + 20, (uint32_t)length);
    uint32_t seq = _aix_x11_next_seq(dpy);
    if (_aix_x11_send_raw(dpy, b, 24, -1) != 0) return -1;
    uint8_t rh[32]; void *ex = NULL; uint32_t exlen = 0;
    if (_aix_x11_read_reply(dpy, seq, rh, &ex, &exlen) != 0) return -1;
    if (actual_format) *actual_format = rh[1];
    if (actual_type) *actual_type = get_u32(rh + 8);
    if (bytes_after) *bytes_after = get_u32(rh + 12);
    if (nitems) *nitems = get_u32(rh + 16);
    if (prop_ret) *prop_ret = (unsigned char *)ex;
    else free(ex);
    return Success;
}

Pixmap XCreatePixmap(Display *dpy, Drawable d, unsigned int w, unsigned int h, unsigned int depth) {
    Pixmap pid = _aix_x11_alloc_xid(dpy);
    uint8_t b[16]; b[0] = X_CreatePixmap; b[1] = (uint8_t)(depth ? depth : dpy->depth); put_u16(b + 2, 4);
    put_u32(b + 4, (uint32_t)pid); put_u32(b + 8, (uint32_t)d);
    put_u16(b + 12, (uint16_t)w); put_u16(b + 14, (uint16_t)h);
    _aix_x11_next_seq(dpy); _aix_x11_send_raw(dpy, b, 16, -1);
    return pid;
}
int XFreePixmap(Display *dpy, Pixmap p) {
    uint8_t b[8]; b[0] = X_FreePixmap; b[1] = 0; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)p);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 8, -1);
}

GC XCreateGC(Display *dpy, Drawable d, unsigned long vmask, XGCValues *v) {
    GC gc = (GC)calloc(1, sizeof(*gc));
    if (!gc) return NULL;
    gc->gid = _aix_x11_alloc_xid(dpy);
    gc->fg = (v && (vmask & GCForeground)) ? (uint32_t)v->foreground : 0xFFFFFFFFU;
    gc->bg = (v && (vmask & GCBackground)) ? (uint32_t)v->background : 0xFF000000U;
    gc->func = (v && (vmask & GCFunction)) ? v->function : GXcopy;
    gc->lw = (v && (vmask & GCLineWidth)) ? v->line_width : 1;
    uint8_t b[32]; memset(b, 0, sizeof(b));
    uint32_t vals[4]; int nv = 0; uint32_t em = 0;
    if (v && (vmask & GCFunction))   { em |= GCFunction;   vals[nv++] = (uint32_t)v->function; }
    if (v && (vmask & GCForeground)) { em |= GCForeground; vals[nv++] = (uint32_t)v->foreground; }
    if (v && (vmask & GCBackground)) { em |= GCBackground; vals[nv++] = (uint32_t)v->background; }
    if (v && (vmask & GCLineWidth))  { em |= GCLineWidth;  vals[nv++] = (uint32_t)v->line_width; }
    uint16_t words = (uint16_t)(4 + nv);
    b[0] = X_CreateGC; put_u16(b + 2, words); put_u32(b + 4, (uint32_t)gc->gid);
    put_u32(b + 8, (uint32_t)d); put_u32(b + 12, em);
    for (int i = 0; i < nv; i++) put_u32(b + 16 + i * 4, vals[i]);
    _aix_x11_next_seq(dpy); _aix_x11_send_raw(dpy, b, (size_t)words * 4U, -1);
    return gc;
}

int XChangeGC(Display *dpy, GC gc, unsigned long vmask, XGCValues *v) {
    if (!gc || !v) return 0;
    uint8_t b[32]; memset(b, 0, sizeof(b));
    uint32_t vals[4]; int nv = 0; uint32_t em = 0;
    if (vmask & GCFunction)   { gc->func = v->function; em |= GCFunction; vals[nv++] = (uint32_t)v->function; }
    if (vmask & GCForeground) { gc->fg = (uint32_t)v->foreground; em |= GCForeground; vals[nv++] = gc->fg; }
    if (vmask & GCBackground) { gc->bg = (uint32_t)v->background; em |= GCBackground; vals[nv++] = gc->bg; }
    if (vmask & GCLineWidth)  { gc->lw = v->line_width; em |= GCLineWidth; vals[nv++] = (uint32_t)gc->lw; }
    uint16_t words = (uint16_t)(3 + nv);
    b[0] = X_ChangeGC; put_u16(b + 2, words); put_u32(b + 4, (uint32_t)gc->gid); put_u32(b + 8, em);
    for (int i = 0; i < nv; i++) put_u32(b + 12 + i * 4, vals[i]);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, (size_t)words * 4U, -1);
}
int XFreeGC(Display *dpy, GC gc) {
    if (!gc) return 0;
    uint8_t b[8]; b[0] = X_FreeGC; b[1] = 0; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)gc->gid);
    _aix_x11_next_seq(dpy); int rc = _aix_x11_send_raw(dpy, b, 8, -1); free(gc); return rc;
}
int XSetForeground(Display *dpy, GC gc, unsigned long fg) { XGCValues v; v.foreground = fg; return XChangeGC(dpy, gc, GCForeground, &v); }
int XSetBackground(Display *dpy, GC gc, unsigned long bg) { XGCValues v; v.background = bg; return XChangeGC(dpy, gc, GCBackground, &v); }
int XSetFunction(Display *dpy, GC gc, int fn) { XGCValues v; v.function = fn; return XChangeGC(dpy, gc, GCFunction, &v); }
int XSetLineAttributes(Display *dpy, GC gc, unsigned int lw, int ls, int cs, int js) {
    (void)ls; (void)cs; (void)js; XGCValues v; v.line_width = (int)lw; return XChangeGC(dpy, gc, GCLineWidth, &v);
}
int XSetFont(Display *dpy, GC gc, Font f) { (void)dpy; if (gc) gc->font = f; return 0; }

int XClearArea(Display *dpy, Window w, int x, int y, unsigned int wi, unsigned int h, Bool exp) {
    uint8_t b[16]; b[0] = X_ClearArea; b[1] = exp ? 1 : 0; put_u16(b + 2, 4);
    put_u32(b + 4, (uint32_t)w); put_u16(b + 8, (uint16_t)x); put_u16(b + 10, (uint16_t)y);
    put_u16(b + 12, (uint16_t)wi); put_u16(b + 14, (uint16_t)h);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 16, -1);
}
int XClearWindow(Display *dpy, Window w) { return XClearArea(dpy, w, 0, 0, 0, 0, False); }

int XCopyArea(Display *dpy, Drawable src, Drawable dst, GC gc, int sx, int sy, unsigned int w, unsigned int h, int dx, int dy) {
    uint8_t b[28]; b[0] = X_CopyArea; b[1] = 0; put_u16(b + 2, 7);
    put_u32(b + 4, (uint32_t)src); put_u32(b + 8, (uint32_t)dst); put_u32(b + 12, (uint32_t)gc->gid);
    put_u16(b + 16, (uint16_t)sx); put_u16(b + 18, (uint16_t)sy);
    put_u16(b + 20, (uint16_t)dx); put_u16(b + 22, (uint16_t)dy);
    put_u16(b + 24, (uint16_t)w);  put_u16(b + 26, (uint16_t)h);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 28, -1);
}

int XDrawLines(Display *dpy, Drawable d, GC gc, XPoint *pts, int n, int mode) {
    if (!pts || n <= 0) return 0;
    uint32_t total = 12U + (uint32_t)n * 4U;
    uint8_t *b = (uint8_t *)malloc(total);
    if (!b) return -1;
    b[0] = X_PolyLine; b[1] = (uint8_t)mode; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
    for (int i = 0; i < n; i++) { put_u16(b + 12 + i * 4, (uint16_t)pts[i].x); put_u16(b + 14 + i * 4, (uint16_t)pts[i].y); }
    _aix_x11_next_seq(dpy); int rc = _aix_x11_send_raw(dpy, b, total, -1); free(b); return rc;
}
int XDrawLine(Display *dpy, Drawable d, GC gc, int x1, int y1, int x2, int y2) {
    XPoint pts[2] = { { (short)x1, (short)y1 }, { (short)x2, (short)y2 } };
    return XDrawLines(dpy, d, gc, pts, 2, CoordModeOrigin);
}
int XDrawPoints(Display *dpy, Drawable d, GC gc, XPoint *pts, int n, int mode) {
    if (!pts || n <= 0) return 0;
    uint32_t total = 12U + (uint32_t)n * 4U;
    uint8_t *b = (uint8_t *)malloc(total);
    if (!b) return -1;
    b[0] = X_PolyPoint; b[1] = (uint8_t)mode; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
    for (int i = 0; i < n; i++) { put_u16(b + 12 + i * 4, (uint16_t)pts[i].x); put_u16(b + 14 + i * 4, (uint16_t)pts[i].y); }
    _aix_x11_next_seq(dpy); int rc = _aix_x11_send_raw(dpy, b, total, -1); free(b); return rc;
}
int XDrawPoint(Display *dpy, Drawable d, GC gc, int x, int y) { XPoint p = { (short)x, (short)y }; return XDrawPoints(dpy, d, gc, &p, 1, 0); }

int XDrawSegments(Display *dpy, Drawable d, GC gc, XSegment *segs, int n) {
    if (!segs || n <= 0) return 0;
    uint32_t total = 12U + (uint32_t)n * 8U;
    uint8_t *b = (uint8_t *)malloc(total); if (!b) return -1;
    b[0] = X_PolySegment; b[1] = 0; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
    for (int i = 0; i < n; i++) {
        put_u16(b + 12 + i * 8, (uint16_t)segs[i].x1); put_u16(b + 14 + i * 8, (uint16_t)segs[i].y1);
        put_u16(b + 16 + i * 8, (uint16_t)segs[i].x2); put_u16(b + 18 + i * 8, (uint16_t)segs[i].y2);
    }
    _aix_x11_next_seq(dpy); int rc = _aix_x11_send_raw(dpy, b, total, -1); free(b); return rc;
}

static int send_rects(Display *dpy, uint8_t op, Drawable d, GC gc, XRectangle *rects, int n) {
    if (!rects || n <= 0) return 0;
    uint32_t total = 12U + (uint32_t)n * 8U;
    uint8_t *b = (uint8_t *)malloc(total); if (!b) return -1;
    b[0] = op; b[1] = 0; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
    for (int i = 0; i < n; i++) {
        put_u16(b + 12 + i * 8, (uint16_t)rects[i].x); put_u16(b + 14 + i * 8, (uint16_t)rects[i].y);
        put_u16(b + 16 + i * 8, rects[i].width); put_u16(b + 18 + i * 8, rects[i].height);
    }
    _aix_x11_next_seq(dpy); int rc = _aix_x11_send_raw(dpy, b, total, -1); free(b); return rc;
}
int XDrawRectangles(Display *dpy, Drawable d, GC gc, XRectangle *r, int n) { return send_rects(dpy, X_PolyRectangle, d, gc, r, n); }
int XDrawRectangle(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h) {
    XRectangle r = { (short)x, (short)y, (unsigned short)w, (unsigned short)h }; return XDrawRectangles(dpy, d, gc, &r, 1);
}
int XFillRectangles(Display *dpy, Drawable d, GC gc, XRectangle *r, int n) { return send_rects(dpy, X_PolyFillRectangle, d, gc, r, n); }
int XFillRectangle(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h) {
    XRectangle r = { (short)x, (short)y, (unsigned short)w, (unsigned short)h }; return XFillRectangles(dpy, d, gc, &r, 1);
}

int XFillPolygon(Display *dpy, Drawable d, GC gc, XPoint *pts, int n, int shape, int mode) {
    if (!pts || n <= 0) return 0;
    uint32_t total = 16U + (uint32_t)n * 4U;
    uint8_t *b = (uint8_t *)malloc(total); if (!b) return -1;
    b[0] = X_FillPoly; b[1] = 0; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
    b[12] = (uint8_t)shape; b[13] = (uint8_t)mode; b[14] = 0; b[15] = 0;
    for (int i = 0; i < n; i++) { put_u16(b + 16 + i * 4, (uint16_t)pts[i].x); put_u16(b + 18 + i * 4, (uint16_t)pts[i].y); }
    _aix_x11_next_seq(dpy); int rc = _aix_x11_send_raw(dpy, b, total, -1); free(b); return rc;
}

static int send_arc(Display *dpy, uint8_t op, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h, int a1, int a2) {
    uint8_t b[24]; b[0] = op; b[1] = 0; put_u16(b + 2, 6);
    put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
    put_u16(b + 12, (uint16_t)x); put_u16(b + 14, (uint16_t)y);
    put_u16(b + 16, (uint16_t)w); put_u16(b + 18, (uint16_t)h);
    put_u16(b + 20, (uint16_t)a1); put_u16(b + 22, (uint16_t)a2);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 24, -1);
}
int XDrawArc(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h, int a1, int a2) { return send_arc(dpy, X_PolyArc, d, gc, x, y, w, h, a1, a2); }
int XFillArc(Display *dpy, Drawable d, GC gc, int x, int y, unsigned int w, unsigned int h, int a1, int a2) { return send_arc(dpy, X_PolyFillArc, d, gc, x, y, w, h, a1, a2); }

static int send_text8(Display *dpy, uint8_t op, Drawable d, GC gc, int x, int y, const char *s, int len) {
    if (!s || len <= 0) return 0;
    if (len > 255) len = 255;
    uint32_t pad = (4U - ((uint32_t)len & 3U)) & 3U;
    uint32_t total = 16U + (uint32_t)len + pad;
    uint8_t *b = (uint8_t *)calloc(1, total); if (!b) return -1;
    b[0] = op; b[1] = (uint8_t)len; put_u16(b + 2, (uint16_t)(total / 4U));
    put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
    put_u16(b + 12, (uint16_t)x); put_u16(b + 14, (uint16_t)y);
    memcpy(b + 16, s, (size_t)len);
    _aix_x11_next_seq(dpy); int rc = _aix_x11_send_raw(dpy, b, total, -1); free(b); return rc;
}
int XDrawString(Display *dpy, Drawable d, GC gc, int x, int y, const char *s, int len) { return send_text8(dpy, X_ImageText8, d, gc, x, y, s, len); }
int XDrawImageString(Display *dpy, Drawable d, GC gc, int x, int y, const char *s, int len) { return send_text8(dpy, X_ImageText8, d, gc, x, y, s, len); }

XImage *XCreateImage(Display *dpy, Visual *vis, unsigned int depth, int fmt, int off,
                     char *data, unsigned int w, unsigned int h, int pad, int bpl) {
    (void)dpy; (void)vis;
    XImage *img = (XImage *)calloc(1, sizeof(*img));
    if (!img) return NULL;
    img->width = (int)w; img->height = (int)h; img->xoffset = off;
    img->format = fmt; img->data = data; img->depth = (int)depth;
    img->byte_order = MSBFirst; img->bitmap_pad = pad; img->bits_per_pixel = 32;
    img->bytes_per_line = bpl ? bpl : (int)(w * 4U);
    return img;
}
int XDestroyImage(XImage *img) { if (!img) return 0; if (img->data) free(img->data); free(img); return 0; }

int XPutImage(Display *dpy, Drawable d, GC gc, XImage *img, int sx, int sy, int dx, int dy, unsigned int w, unsigned int h) {
    if (!img || !img->data || w == 0 || h == 0) return 0;
    /* Chunk into horizontal strips <= 32 KiB so AF_UNIX never saturates */
    uint32_t row_bytes = w * 4U;
    uint32_t max_rows = (32768U / row_bytes);
    if (max_rows == 0) max_rows = 1;
    uint32_t done = 0;
    while (done < h) {
        uint32_t rh = h - done;
        if (rh > max_rows) rh = max_rows;
        uint32_t dbytes = rh * row_bytes;
        uint32_t total = 24U + dbytes;
        uint8_t *b = (uint8_t *)malloc(total); if (!b) return -1;
        b[0] = X_PutImage; b[1] = (uint8_t)img->format; put_u16(b + 2, (uint16_t)(total / 4U));
        put_u32(b + 4, (uint32_t)d); put_u32(b + 8, (uint32_t)gc->gid);
        put_u16(b + 12, (uint16_t)w); put_u16(b + 14, (uint16_t)rh);
        put_u16(b + 16, (uint16_t)dx); put_u16(b + 18, (uint16_t)(dy + (int)done));
        b[20] = 0; b[21] = (uint8_t)(img->depth ? img->depth : 24); b[22] = 0; b[23] = 0;
        for (uint32_t r = 0; r < rh; r++) {
            const uint8_t *sp = (const uint8_t *)img->data + (size_t)(sy + (int)done + (int)r) * (size_t)img->bytes_per_line + (size_t)sx * 4U;
            memcpy(b + 24 + r * row_bytes, sp, row_bytes);
        }
        _aix_x11_next_seq(dpy);
        int rc = _aix_x11_send_raw(dpy, b, total, -1);
        free(b);
        if (rc != 0) return -1;
        done += rh;
    }
    return 0;
}

XImage *XGetImage(Display *dpy, Drawable d, int x, int y, unsigned int w, unsigned int h, unsigned long pm, int fmt) {
    uint8_t b[20]; b[0] = X_GetImage; b[1] = (uint8_t)fmt; put_u16(b + 2, 5);
    put_u32(b + 4, (uint32_t)d); put_u16(b + 8, (uint16_t)x); put_u16(b + 10, (uint16_t)y);
    put_u16(b + 12, (uint16_t)w); put_u16(b + 14, (uint16_t)h); put_u32(b + 16, (uint32_t)pm);
    uint32_t seq = _aix_x11_next_seq(dpy);
    if (_aix_x11_send_raw(dpy, b, 20, -1) != 0) return NULL;
    uint8_t rh[32]; void *ex = NULL; uint32_t exlen = 0;
    if (_aix_x11_read_reply(dpy, seq, rh, &ex, &exlen) != 0) return NULL;
    return XCreateImage(dpy, &dpy->visual, rh[1] ? rh[1] : 24, fmt, 0, (char *)ex, w, h, 32, (int)(w * 4U));
}

Font XLoadFont(Display *dpy, const char *name) {
    Font fid = _aix_x11_alloc_xid(dpy);
    uint16_t nlen = (uint16_t)(name ? strlen(name) : 0);
    uint16_t pad = (uint16_t)((4U - (nlen & 3U)) & 3U);
    uint16_t total = (uint16_t)(12U + nlen + pad);
    uint8_t *b = (uint8_t *)calloc(1, total); if (!b) return None;
    b[0] = X_OpenFont; put_u16(b + 2, (uint16_t)(total / 4U)); put_u32(b + 4, (uint32_t)fid); put_u16(b + 8, nlen);
    if (nlen) memcpy(b + 12, name, nlen);
    _aix_x11_next_seq(dpy); _aix_x11_send_raw(dpy, b, total, -1); free(b);
    return fid;
}
int XUnloadFont(Display *dpy, Font f) {
    uint8_t b[8]; b[0] = X_CloseFont; put_u16(b + 2, 2); put_u32(b + 4, (uint32_t)f);
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 8, -1);
}
XFontStruct *XLoadQueryFont(Display *dpy, const char *name) {
    Font f = XLoadFont(dpy, name);
    XFontStruct *fs = (XFontStruct *)calloc(1, sizeof(*fs));
    if (!fs) return NULL;
    fs->fid = f; fs->min_char_or_byte2 = 32; fs->max_char_or_byte2 = 126;
    fs->ascent = 12; fs->descent = 4;
    fs->max_bounds.width = 8; fs->max_bounds.ascent = 12; fs->max_bounds.descent = 4;
    fs->min_bounds = fs->max_bounds;
    return fs;
}
int XFreeFont(Display *dpy, XFontStruct *fs) { if (!fs) return 0; XUnloadFont(dpy, fs->fid); free(fs); return 0; }
int XTextWidth(XFontStruct *fs, const char *s, int len) { (void)fs; (void)s; return len * 8; }

int XPending(Display *dpy) {
    if (!dpy) return 0;
    _aix_x11_poll_events(dpy, 0);
    return dpy->ev_cnt;
}
int XNextEvent(Display *dpy, XEvent *ev) {
    while (dpy->ev_cnt == 0) _aix_x11_poll_events(dpy, 15);
    *ev = dpy->evq[dpy->ev_h];
    dpy->ev_h = (dpy->ev_h + 1) % X11_EVQ_CAP;
    dpy->ev_cnt--;
    return 0;
}
Bool XCheckMaskEvent(Display *dpy, long em, XEvent *ev) {
    (void)em;
    _aix_x11_poll_events(dpy, 0);
    if (dpy->ev_cnt == 0) return False;
    *ev = dpy->evq[dpy->ev_h];
    dpy->ev_h = (dpy->ev_h + 1) % X11_EVQ_CAP;
    dpy->ev_cnt--;
    return True;
}
int XSendEvent(Display *dpy, Window w, Bool prop, long em, XEvent *ev) { (void)dpy; (void)w; (void)prop; (void)em; (void)ev; return 1; }
int XBell(Display *dpy, int pct) {
    uint8_t b[4] = { X_Bell, (uint8_t)pct, 0, 1 };
    _aix_x11_next_seq(dpy); return _aix_x11_send_raw(dpy, b, 4, -1);
}

Bool XQueryExtension(Display *dpy, const char *name, int *maj, int *fev, int *ferr) {
    uint16_t nlen = (uint16_t)(name ? strlen(name) : 0);
    uint16_t pad = (uint16_t)((4U - (nlen & 3U)) & 3U);
    uint16_t total = (uint16_t)(8U + nlen + pad);
    uint8_t *b = (uint8_t *)calloc(1, total); if (!b) return False;
    b[0] = X_QueryExtension; put_u16(b + 2, (uint16_t)(total / 4U)); put_u16(b + 4, nlen);
    if (nlen) memcpy(b + 8, name, nlen);
    uint32_t seq = _aix_x11_next_seq(dpy);
    _aix_x11_send_raw(dpy, b, total, -1); free(b);
    uint8_t rh[32];
    if (_aix_x11_read_reply(dpy, seq, rh, NULL, NULL) != 0) return False;
    if (maj) *maj = rh[9];
    if (fev) *fev = rh[10];
    if (ferr) *ferr = rh[11];
    return rh[8] ? True : False;
}

char **XListExtensions(Display *dpy, int *nexts) {
    if (nexts) *nexts = 0;
    uint8_t b[4] = { X_ListExtensions, 0, 0, 1 };
    uint32_t seq = _aix_x11_next_seq(dpy);
    if (_aix_x11_send_raw(dpy, b, 4, -1) != 0) return NULL;
    uint8_t rh[32]; void *ex = NULL; uint32_t exlen = 0;
    if (_aix_x11_read_reply(dpy, seq, rh, &ex, &exlen) != 0) return NULL;
    int cnt = rh[1];
    char **list = (char **)calloc((size_t)(cnt + 1), sizeof(char *));
    if (!list) { free(ex); return NULL; }
    uint8_t *p = (uint8_t *)ex; uint32_t off = 0;
    for (int i = 0; i < cnt && off < exlen; i++) {
        uint8_t l = p[off++];
        if (off + l > exlen) break;
        list[i] = (char *)malloc((size_t)l + 1);
        memcpy(list[i], p + off, l); list[i][l] = '\0';
        off += l;
    }
    free(ex);
    if (nexts) *nexts = cnt;
    return list;
}
int XFreeExtensionList(char **list) {
    if (!list) return 0;
    for (int i = 0; list[i]; i++) free(list[i]);
    free(list);
    return 0;
}
int XFree(void *data) { free(data); return 0; }

int XLookupString(XKeyEvent *ev, char *buf, int nbytes, KeySym *ks_ret, void *status) {
    (void)status;
    if (!ev) return 0;
    unsigned int kc = ev->keycode;
    if (ks_ret) *ks_ret = (KeySym)kc;
    if (buf && nbytes > 0 && kc >= 32 && kc < 127) { buf[0] = (char)kc; return 1; }
    if (buf && nbytes > 0 && (kc == 13 || kc == 10)) { buf[0] = '\r'; return 1; }
    if (buf && nbytes > 0 && kc == 8) { buf[0] = '\b'; return 1; }
    if (buf && nbytes > 0 && kc == 27) { buf[0] = 27; return 1; }
    return 0;
}
void XSetNormalHints(Display *dpy, Window w, XSizeHints *h) { (void)dpy; (void)w; (void)h; }
XSizeHints *XAllocSizeHints(void) { return (XSizeHints *)calloc(1, sizeof(XSizeHints)); }
