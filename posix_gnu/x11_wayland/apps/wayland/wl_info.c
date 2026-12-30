#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wayland-client.h"
#include "amigaos68k/amiga_lvo.h"
#include "mesa/mesa_pv.h"

static void on_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
    (void)d; (void)r;
    printf("interface: '%s', version: %u, name: %u\n", iface, ver, name);
}
static const struct wl_registry_listener g_reg_l = { on_global, NULL };

int main(int argc, char **argv) {
    const char *sock = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) sock = argv[++i];
    }
    struct wl_display *dpy = wl_display_connect(sock);
    if (!dpy) { fprintf(stderr, "wl-info: cannot connect to Wayland\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &g_reg_l, NULL);
    wl_display_roundtrip(dpy);
    if (amiga_mesa_rd(PV_MESA_MAGIC) == PV_MESA_MAGIC_VAL) {
        printf("x64 bridge auth: %u\n", amiga_mesa_rd(PV_MESA_X11WL_AUTH));
        printf("x64 wl ops:      %u\n", amiga_mesa_rd(PV_MESA_WL_OPS));
    }
    wl_display_disconnect(dpy);
    return 0;
}
