/* Clean-room miamibpf.library v1.3 (on-disk Amiga Hunk shared library).
 * Forwards MiamiBPF calls directly to Roadshow bsdsocket.library bpf_* LVOs (-366..-408).
 * 0 B ROM cost — staged into SYS:Libs/miamibpf.library.
 */
#include "aminet_lib_common.h"

struct MiamiBPFBase {
    struct Library lib;
    struct Library *sysbase;
    struct Library *sockbase;
};

static struct MiamiBPFBase *g_bpf_b = NULL;

struct Library *mb_sock(void) {
    if (!g_bpf_b) return NULL;
    if (!g_bpf_b->sockbase) g_bpf_b->sockbase = am_OpenLibrary("bsdsocket.library", 4);
    return g_bpf_b->sockbase;
}

LONG c_mbpf_open(LONG ch) {
    struct Library *sb = mb_sock(); if (!sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)ch;
    return (LONG)__amiga_lvo_call(sb, -366, &r);
}
LONG c_mbpf_close(LONG ch) {
    struct Library *sb = mb_sock(); if (!sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)ch;
    return (LONG)__amiga_lvo_call(sb, -372, &r);
}
LONG c_mbpf_read(LONG ch, APTR buf, LONG len) {
    struct Library *sb = mb_sock(); if (!sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)ch; r.a[0] = (ULONG)(uintptr_t)buf; r.d[1] = (ULONG)len;
    return (LONG)__amiga_lvo_call(sb, -378, &r);
}
LONG c_mbpf_write(LONG ch, APTR buf, LONG len) {
    struct Library *sb = mb_sock(); if (!sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)ch; r.a[0] = (ULONG)(uintptr_t)buf; r.d[1] = (ULONG)len;
    return (LONG)__amiga_lvo_call(sb, -384, &r);
}
LONG c_mbpf_ioctl(LONG ch, ULONG cmd, APTR buf) {
    struct Library *sb = mb_sock(); if (!sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)ch; r.d[1] = cmd; r.a[0] = (ULONG)(uintptr_t)buf;
    return (LONG)__amiga_lvo_call(sb, -402, &r);
}
LONG c_mbpf_wait(LONG ch) {
    struct Library *sb = mb_sock(); if (!sb) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[0] = (ULONG)ch;
    return (LONG)__amiga_lvo_call(sb, -408, &r);
}
LONG c_mbpf_setsig(LONG ch, ULONG mask) {
    struct Library *sb = mb_sock(); if (!sb) return -1;
    am_regs_t r; memset(&r, 0, sizeof(r)); r.d[1] = mask; r.d[0] = (ULONG)ch;
    return (LONG)__amiga_lvo_call(sb, -390, &r);
}

struct Library *miamibpf_init(struct Library *lib, APTR seglist, struct Library *sysbase) {
    (void)seglist;
    g_sysbase = sysbase;
    g_bpf_b = (struct MiamiBPFBase *)lib;
    g_bpf_b->sysbase = sysbase;
    g_bpf_b->sockbase = NULL;
    lib->lib_Version = 1;
    lib->lib_Revision = 3;
    return lib;
}

AMINET_LIB_BASE_STUBS(miamibpf, miamibpf_init)
LVO_FN1(_mb_open,   c_mbpf_open,   "%d0")
LVO_FN1(_mb_close,  c_mbpf_close,  "%d0")
LVO_FN3(_mb_read,   c_mbpf_read,   "%d0", "%a0", "%d1")
LVO_FN3(_mb_write,  c_mbpf_write,  "%d0", "%a0", "%d1")
LVO_FN3(_mb_ioctl,  c_mbpf_ioctl,  "%d0", "%d1", "%a0")
LVO_FN1(_mb_wait,   c_mbpf_wait,   "%d0")
LVO_FN2(_mb_setsig, c_mbpf_setsig, "%d0", "%d1")

static const APTR g_miamibpf_functable[] __attribute__((section(".rodata"))) = {
    (APTR)_miamibpf_open_entry,
    (APTR)_miamibpf_close_entry,
    (APTR)_miamibpf_expunge_entry,
    (APTR)_miamibpf_extfunc_entry,
    (APTR)_mb_open,    /* -30 MiamiBPFOpen */
    (APTR)_mb_close,   /* -36 MiamiBPFClose */
    (APTR)_mb_read,    /* -42 MiamiBPFRead */
    (APTR)_mb_write,   /* -48 MiamiBPFWrite */
    (APTR)_mb_ioctl,   /* -54 MiamiBPFIoctl */
    (APTR)_mb_wait,    /* -60 MiamiBPFWait */
    (APTR)_mb_setsig,  /* -66 MiamiBPFSetSignal */
    (APTR)_mb_wait,    /* -72 MiamiBPFDataWaiting */
    (APTR)0xFFFFFFFFUL
};

AMINET_LIB_ROMTAG_EX(miamibpf, "miamibpf.library", "miamibpf 1.3 (AmI x64 Roadshow BPF compat)", 1, sizeof(struct MiamiBPFBase))
