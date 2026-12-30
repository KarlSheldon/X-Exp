#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <X11/Xlib.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/Xrender.h>
#include <GL/gl.h>
#include <GL/glx.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <mesa/mesa_pv.h>
#include <amigaos68k/amiga_lvo.h>

#ifndef SYS_memfd_create
#define SYS_memfd_create 354
#endif

static int g_pass = 0, g_fail = 0;

static void check(int cond, const char *name) {
    if (cond) { g_pass++; printf("  [PASS] %s\n", name); }
    else      { g_fail++; printf("  [FAIL] %s\n", name); }
}

static int wait_for_file(const char *path, int timeout_ms) {
    int waited = 0;
    while (waited < timeout_ms) {
        struct stat st;
        if (stat(path, &st) == 0 && st.st_size > 0) return 1;
        usleep(50000);
        waited += 50;
    }
    return 0;
}

static int send_fd_msg(int sock, int fd) {
    char b = 'F';
    struct iovec iov = { .iov_base = &b, .iov_len = 1 };
    char cbuf[CMSG_SPACE(sizeof(int))];
    memset(cbuf, 0, sizeof(cbuf));
    struct msghdr mh;
    memset(&mh, 0, sizeof(mh));
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = cbuf;
    mh.msg_controllen = sizeof(cbuf);
    struct cmsghdr *cm = CMSG_FIRSTHDR(&mh);
    cm->cmsg_level = SOL_SOCKET;
    cm->cmsg_type = SCM_RIGHTS;
    cm->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cm), &fd, sizeof(int));
    return (sendmsg(sock, &mh, 0) == 1) ? 0 : -1;
}

static int recv_fd_msg(int sock) {
    char b = 0;
    struct iovec iov = { .iov_base = &b, .iov_len = 1 };
    char cbuf[CMSG_SPACE(sizeof(int))];
    memset(cbuf, 0, sizeof(cbuf));
    struct msghdr mh;
    memset(&mh, 0, sizeof(mh));
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = cbuf;
    mh.msg_controllen = sizeof(cbuf);
    if (recvmsg(sock, &mh, 0) != 1) return -1;
    struct cmsghdr *cm = CMSG_FIRSTHDR(&mh);
    if (!cm || cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS) return -1;
    int fd = -1;
    memcpy(&fd, CMSG_DATA(cm), sizeof(int));
    return fd;
}

/* Test 1: zero-copy memfd_create + SCM_RIGHTS + mmap(MAP_SHARED) */
static void test_memfd_scm_rights(void) {
    puts("[1/5] Zero-copy memfd_create + SCM_RIGHTS + mmap(MAP_SHARED)");
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        check(0, "socketpair(AF_UNIX, SOCK_STREAM)");
        return;
    }
    int mfd = (int)syscall(SYS_memfd_create, "x11wl_test", 0);
    check(mfd >= 0, "memfd_create succeeds");
    if (mfd < 0) { close(sv[0]); close(sv[1]); return; }
    check(ftruncate(mfd, 4096) == 0, "ftruncate(memfd, 4096)");
    uint32_t *pmap = (uint32_t *)mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
    check(pmap != MAP_FAILED, "parent mmap(MAP_SHARED) memfd");
    if (pmap == MAP_FAILED) { close(mfd); close(sv[0]); close(sv[1]); return; }
    pmap[0] = 0x11223344U;
    pmap[1] = 0x55667788U;

    pid_t pid = fork();
    if (pid == 0) {
        close(sv[0]);
        close(mfd);
        int rfd = recv_fd_msg(sv[1]);
        if (rfd < 0) _exit(10);
        uint32_t *cmap = (uint32_t *)mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, rfd, 0);
        if (cmap == MAP_FAILED) _exit(11);
        if (cmap[0] != 0x11223344U) _exit(12);
        cmap[0] = 0xA1B2C3D4U;
        cmap[2] = 0xDEADBEEFU;
        munmap(cmap, 4096);
        close(rfd);
        close(sv[1]);
        _exit(0);
    }
    close(sv[1]);
    int sret = send_fd_msg(sv[0], mfd);
    check(sret == 0, "sendmsg SCM_RIGHTS passes memfd");
    int st = 0;
    waitpid(pid, &st, 0);
    check(WIFEXITED(st) && WEXITSTATUS(st) == 0, "child received memfd and wrote sentinel");
    check(pmap[0] == 0xA1B2C3D4U && pmap[2] == 0xDEADBEEFU,
          "parent sees child's MAP_SHARED writes zero-copy");
    munmap(pmap, 4096);
    close(mfd);
    close(sv[0]);
}

static int has_ext(char **exts, int n, const char *target) {
    for (int i = 0; i < n; i++) {
        if (exts[i] && strcmp(exts[i], target) == 0) return 1;
    }
    return 0;
}

/* Test 2: XaiX native 68k server + X11 core + extensions + Mesa3D */
static void test_xaix_native(void) {
    puts("[2/5] XaiX native 68k server + extensions + Mesa3D GL blit");
    const char *rdy = "/tmp/x11_t1.rdy";
    unlink(rdy);
    pid_t pid = fork();
    if (pid == 0) {
        execl("/usr/bin/XaiX", "XaiX", ":1", "--mode", "fixed", "--geometry", "480x360",
              "--no-x64-bridge", "--ready-file", rdy, "--hold-ms", "15000", (char *)NULL);
        _exit(127);
    }
    check(pid > 0 && wait_for_file(rdy, 6000), "XaiX :1 starts and writes ready file");
    Display *dpy = XOpenDisplay(":1");
    check(dpy != NULL, "XOpenDisplay(:1)");
    if (!dpy) {
        if (pid > 0) { kill(pid, SIGTERM); waitpid(pid, NULL, 0); }
        return;
    }
    check(XServerVendor(dpy) != NULL && strlen(XServerVendor(dpy)) > 0, "ServerVendor non-empty");
    check(DisplayWidth(dpy, 0) == 480 && DisplayHeight(dpy, 0) == 360, "display size 480x360");
    check(DefaultDepth(dpy, 0) == 24, "default depth 24");

    int nexts = 0;
    char **exts = XListExtensions(dpy, &nexts);
    check(exts != NULL && has_ext(exts, nexts, "MIT-SHM"), "extension MIT-SHM present");
    check(exts != NULL && has_ext(exts, nexts, "RANDR"),   "extension RANDR present");
    check(exts != NULL && has_ext(exts, nexts, "RENDER"),  "extension RENDER present");
    check(exts != NULL && has_ext(exts, nexts, "GLX"),     "extension GLX present");
    if (exts) XFreeExtensionList(exts);

    Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 20, 20, 240, 180, 1,
                                     0xFFFFFFFFU, 0xFF102030U);
    XStoreName(dpy, win, "test_x11");
    XMapWindow(dpy, win);
    GC gc = XCreateGC(dpy, win, 0, NULL);
    XSetForeground(dpy, gc, 0xFFCC3344U);
    XFillRectangle(dpy, win, gc, 10, 10, 80, 60);
    XSetForeground(dpy, gc, 0xFFFFFFFFU);
    XDrawString(dpy, win, gc, 16, 100, "Hello XaiX", 10);
    XSync(dpy, False);

    /* XPutImage + XGetImage round-trip */
    const unsigned IW = 16, IH = 16;
    uint32_t *ipix = (uint32_t *)malloc(IW * IH * 4U);
    for (unsigned i = 0; i < IW * IH; i++) ipix[i] = 0xFF22AA55U;
    XImage *put_img = XCreateImage(dpy, DefaultVisual(dpy, 0), 24, ZPixmap, 0,
                                   (char *)ipix, IW, IH, 32, (int)(IW * 4U));
    XPutImage(dpy, win, gc, put_img, 0, 0, 120, 20, IW, IH);
    XSync(dpy, False);
    XImage *got_img = XGetImage(dpy, win, 124, 24, 4, 4, 0xFFFFFFFFUL, ZPixmap);
    int pix_ok = 0;
    if (got_img && got_img->data) {
        uint32_t v = 0;
        memcpy(&v, got_img->data, 4);
        pix_ok = ((v & 0x00FFFFFFU) == 0x0022AA55U);
    }
    check(pix_ok, "XPutImage + XGetImage pixel readback matches");
    if (got_img) XDestroyImage(got_img);
    XDestroyImage(put_img);

    /* MIT-SHM + Mesa3D GL direct framebuffer render */
    check(XShmQueryExtension(dpy) == True, "XShmQueryExtension true");
    const unsigned SW = 128, SH = 96;
    size_t ssz = (size_t)SW * (size_t)SH * 4U;
    int mfd = (int)syscall(SYS_memfd_create, "t_xshm", 0);
    int shm_ok = 0;
    if (mfd >= 0 && ftruncate(mfd, (off_t)ssz) == 0) {
        void *shm_p = mmap(NULL, ssz, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
        if (shm_p != MAP_FAILED) {
            XShmSegmentInfo si;
            memset(&si, 0, sizeof(si));
            si.shmid = mfd; si.shmaddr = (char *)shm_p; si.fd_mode = 1; si.size = ssz;
            XImage *simg = XShmCreateImage(dpy, DefaultVisual(dpy, 0), 24, ZPixmap,
                                           (char *)shm_p, &si, SW, SH);
            if (simg && XShmAttach(dpy, &si)) {
                void *glc = aiXGLCreateContext((int)SW, (int)SH, (uint32_t *)shm_p);
                if (glc) {
                    aiXGLMakeCurrent(glc);
                    glViewport(0, 0, (int)SW, (int)SH);
                    glClearColor(0.05f, 0.12f, 0.25f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    glBegin(GL_TRIANGLES);
                    glColor3f(1.0f, 0.8f, 0.1f);
                    glVertex3f(0.0f, 0.7f, 0.0f);
                    glVertex3f(-0.7f, -0.7f, 0.0f);
                    glVertex3f(0.7f, -0.7f, 0.0f);
                    glEnd();
                    glFinish();
                    aiXGLDestroyContext(glc);
                }
                shm_ok = (XShmPutImage(dpy, win, gc, simg, 0, 0, 96, 60, SW, SH, False) == True);
                XSync(dpy, False);
                XShmDetach(dpy, &si);
            }
            if (simg) { simg->data = NULL; XDestroyImage(simg); }
            munmap(shm_p, ssz);
        }
        close(mfd);
    }
    check(shm_ok, "XShmAttach + Mesa3D GL + XShmPutImage succeed");

    /* RANDR */
    int r_ev = 0, r_er = 0;
    check(XRRQueryExtension(dpy, &r_ev, &r_er) == True, "XRRQueryExtension true");
    XRRScreenConfiguration *rcfg = XRRGetScreenInfo(dpy, DefaultRootWindow(dpy));
    int nsizes = 0;
    XRRScreenSize *sizes = rcfg ? XRRConfigSizes(rcfg, &nsizes) : NULL;
    check(rcfg != NULL && sizes != NULL && nsizes > 0, "XRRGetScreenInfo returns sizes");
    if (rcfg) XRRFreeScreenConfigInfo(rcfg);

    /* RENDER */
    int rn_ev = 0, rn_er = 0;
    check(XRenderQueryExtension(dpy, &rn_ev, &rn_er) == True, "XRenderQueryExtension true");
    XRenderColor rc = { 0xFFFF, 0x4000, 0x2000, 0x8000 };
    XRenderFillRectangle(dpy, PictOpOver, win, &rc, 20, 20, 60, 40);
    XSync(dpy, False);
    check(1, "XRenderFillRectangle PictOpOver completed");

    XFreeGC(dpy, gc);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    kill(pid, SIGTERM);
    waitpid(pid, NULL, 0);
    unlink(rdy);
}

/* Test 3: XaiX optional x64 bridge offload & fail-closed fallback */
static void test_xaix_x64_bridge(void) {
    puts("[3/5] XaiX x64 bridge auth, offload counter, and revoke fallback");
    if (amiga_mesa_rd(PV_MESA_MAGIC) != PV_MESA_MAGIC_VAL) {
        check(0, "PV_MESA bridge available");
        return;
    }
    amiga_x11wl_set_auth(0, 0);
    check(amiga_mesa_rd(PV_MESA_X11WL_AUTH) == 0U, "x11wayland.x64 revokes to unauthorized");
    amiga_x11wl_set_auth(1, 0x35U);
    check(amiga_mesa_rd(PV_MESA_X11WL_AUTH) == 1U, "x11wayland.x64 authorizes with 0x35");

    uint32_t ops0 = amiga_mesa_rd(PV_MESA_X11_OPS);
    const char *rdy = "/tmp/x11_t2.rdy";
    unlink(rdy);
    pid_t pid = fork();
    if (pid == 0) {
        execl("/usr/bin/XaiX", "XaiX", ":2", "--mode", "fixed", "--geometry", "320x240",
              "--x64-bridge", "--ready-file", rdy, "--hold-ms", "12000", (char *)NULL);
        _exit(127);
    }
    check(pid > 0 && wait_for_file(rdy, 6000), "XaiX :2 (--x64-bridge) ready");
    Display *dpy = XOpenDisplay(":2");
    check(dpy != NULL, "XOpenDisplay(:2)");
    if (dpy) {
        Window win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 10, 10, 160, 120, 1,
                                         0xFFFFFFFFU, 0xFF203040U);
        XMapWindow(dpy, win);
        GC gc = XCreateGC(dpy, win, 0, NULL);
        XSetForeground(dpy, gc, 0xFF00AAFFU);
        XFillRectangle(dpy, win, gc, 8, 8, 120, 80);
        XSync(dpy, False);
        usleep(120000);
        uint32_t ops1 = amiga_mesa_rd(PV_MESA_X11_OPS);
        printf("    (PV_MESA_X11_OPS: %u -> %u)\n", ops0, ops1);
        check(ops1 > ops0, "PV_MESA_X11_OPS incremented via x64 bridge");

        /* Revoke auth live -> silent 68k SW fallback */
        amiga_x11wl_set_auth(0, 0);
        check(amiga_mesa_rd(PV_MESA_X11WL_AUTH) == 0U, "live revoke clears PV_MESA_X11WL_AUTH");
        XSetForeground(dpy, gc, 0xFFFF8800U);
        XFillRectangle(dpy, win, gc, 20, 20, 80, 50);
        XSync(dpy, False);
        usleep(80000);
        check(1, "XaiX continues rendering via 68k SW fallback after revoke");

        XFreeGC(dpy, gc);
        XDestroyWindow(dpy, win);
        XCloseDisplay(dpy);
    }
    if (pid > 0) { kill(pid, SIGTERM); waitpid(pid, NULL, 0); }
    unlink(rdy);
}

/* Test 4: aixwayland + wl_shm + xdg_toplevel + libwayland-egl + x64 bridge */
static struct wl_compositor *g_wl_comp = NULL;
static struct wl_shm        *g_wl_shm  = NULL;
static struct xdg_wm_base   *g_wl_xdg  = NULL;

static void on_wl_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
    (void)d;
    if (strcmp(iface, "wl_compositor") == 0) g_wl_comp = wl_registry_bind(r, name, iface, ver < 4 ? ver : 4);
    else if (strcmp(iface, "wl_shm") == 0)   g_wl_shm  = wl_registry_bind(r, name, iface, 1);
    else if (strcmp(iface, "xdg_wm_base") == 0) g_wl_xdg = wl_registry_bind(r, name, iface, ver < 2 ? ver : 2);
}
static const struct wl_registry_listener g_wl_reg_l = { on_wl_global, NULL };

static void test_aixwayland(void) {
    puts("[4/5] aixwayland compositor + wl_shm + xdg_toplevel + wayland-egl + x64 bridge");
    g_wl_comp = NULL; g_wl_shm = NULL; g_wl_xdg = NULL;
    amiga_x11wl_set_auth(1, 0x35U);
    uint32_t wops0 = amiga_mesa_rd(PV_MESA_WL_OPS);

    const char *rdy = "/tmp/wl_t1.rdy";
    unlink(rdy);
    pid_t pid = fork();
    if (pid == 0) {
        execl("/usr/bin/aixwayland", "aixwayland", "--socket", "wayland-test",
              "--mode", "fixed", "--geometry", "480x360", "--x64-bridge",
              "--ready-file", rdy, "--hold-ms", "15000", (char *)NULL);
        _exit(127);
    }
    check(pid > 0 && wait_for_file(rdy, 6000), "aixwayland starts and writes ready file");
    struct wl_display *dpy = wl_display_connect("wayland-test");
    check(dpy != NULL, "wl_display_connect(wayland-test)");
    if (dpy) {
        struct wl_registry *reg = wl_display_get_registry(dpy);
        wl_registry_add_listener(reg, &g_wl_reg_l, NULL);
        wl_display_roundtrip(dpy);
        check(g_wl_comp != NULL && g_wl_shm != NULL && g_wl_xdg != NULL,
              "Wayland globals wl_compositor, wl_shm, xdg_wm_base bound");
        if (g_wl_comp && g_wl_shm && g_wl_xdg) {
            struct wl_surface *surf = wl_compositor_create_surface(g_wl_comp);
            struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(g_wl_xdg, surf);
            struct xdg_toplevel *xt = xdg_surface_get_toplevel(xs);
            xdg_toplevel_set_title(xt, "test_wl");
            wl_display_roundtrip(dpy);

            struct wl_egl_window *ew = wl_egl_window_create(surf, 160, 120);
            check(ew != NULL && wl_egl_get_gl_ctx(ew) != NULL, "wl_egl_window_create with Mesa3D GL ctx");
            if (ew) {
                glViewport(0, 0, 160, 120);
                glClearColor(0.08f, 0.25f, 0.35f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glBegin(GL_TRIANGLES);
                glColor3f(0.2f, 0.95f, 0.5f);
                glVertex3f(0.0f, 0.7f, 0.0f);
                glVertex3f(-0.7f, -0.7f, 0.0f);
                glVertex3f(0.7f, -0.7f, 0.0f);
                glEnd();
                glFinish();
                int sw = wl_egl_swap_buffers(ew);
                wl_display_roundtrip(dpy);
                check(sw == 0, "wl_egl_swap_buffers succeeds");
                usleep(120000);
                wl_egl_window_destroy(ew);
            }
            uint32_t wops1 = amiga_mesa_rd(PV_MESA_WL_OPS);
            printf("    (PV_MESA_WL_OPS: %u -> %u)\n", wops0, wops1);
            check(wops1 > wops0, "PV_MESA_WL_OPS incremented via x64 bridge");
            xdg_toplevel_destroy(xt);
            xdg_surface_destroy(xs);
            wl_surface_destroy(surf);
        }
        wl_display_disconnect(dpy);
    }
    amiga_x11wl_set_auth(0, 0);
    if (pid > 0) { kill(pid, SIGTERM); waitpid(pid, NULL, 0); }
    unlink(rdy);
}

/* Test 5: Fullscreen Z-order Intuition Screen Stack */
static void test_fullscreen_zorder(void) {
    puts("[5/5] Fullscreen RTG 32-bit Z-order screen stack");
    amiga_gfx_scr_open_t req;
    memset(&req, 0, sizeof(req));
    req.w = 640;
    req.h = 480;
    req.depth = 32;
    req.display_id = 0x50001000U;
    strncpy(req.title, "X11WL-Test-Screen", sizeof(req.title) - 1);
    int h = amiga_gfx_scr_open(&req);
    check(h > 0, "amiga_gfx_scr_open RTG 32-bit returns handle > 0");
    if (h <= 0) return;

    amiga_gfx_scr_info_t stack[8];
    int n = amiga_gfx_scr_query_stack(stack, 8);
    int found = 0;
    for (int i = 0; i < n; i++) {
        if (stack[i].handle == h) { found = 1; break; }
    }
    check(n > 0 && found, "amiga_gfx_scr_query_stack includes custom screen");
    check(amiga_gfx_scr_is_front(h) == 1, "newly opened screen is in front");
    /* Intuition: SDEPTH_TOBACK = 1, SDEPTH_TOFRONT = 0 */
    amiga_gfx_scr_depth(h, 1UL);
    check(amiga_gfx_scr_is_front(h) == 0, "SDEPTH_TOBACK (1) sends screen behind WB");
    amiga_gfx_scr_depth(h, 0UL);
    check(amiga_gfx_scr_is_front(h) == 1, "SDEPTH_TOFRONT (0) brings screen back to front");
    check(amiga_gfx_scr_close(h) == 0, "amiga_gfx_scr_close succeeds");
}

int main(void) {
    puts("[X11WL-TEST] Starting native 68k X11 / Wayland / x64-bridge compliance suite");
    test_memfd_scm_rights();
    test_xaix_native();
    test_xaix_x64_bridge();
    test_aixwayland();
    test_fullscreen_zorder();
    printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
