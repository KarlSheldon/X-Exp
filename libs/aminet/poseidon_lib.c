/* Clean-room poseidon.library v4.5 (on-disk Amiga Hunk shared library, 0 B ROM cost).
 * USB stack enumeration, device lookup, VID/PID/class query, and attribute tags.
 * LVOs: -30..-54 (5 functions). */
#include "aminet_lib_common.h"

#define PSD_VENDOR   (TAG_USER + 0x101U)
#define PSD_PRODUCT  (TAG_USER + 0x102U)
#define PSD_CLASS    (TAG_USER + 0x103U)
#define PSD_SUBCLASS (TAG_USER + 0x104U)
#define PSD_PROTO    (TAG_USER + 0x105U)
#define PSD_NAME     (TAG_USER + 0x106U)

typedef struct {
    UWORD vid, pid;
    UBYTE dev_class;
    UBYTE subclass;
    UBYTE proto;
    UBYTE port;
    const char *name;
    const char *mfr;
    const char *serial;
    ULONG speed;
} psd_dev_t;

typedef struct {
    const char *name;
    ULONG unit;
    ULONG speed;
} psd_hw_t;

typedef struct {
    const psd_dev_t *dev;
    struct MsgPort *mp;
    APTR ep;
    LONG actual;
    LONG err;
    ULONG timeout;
} psd_pipe_t;

typedef struct {
    ULONG magic;
    ULONG flags;
    APTR  hook;
} psd_binding_t;

static const psd_hw_t g_psd_hw[1] = {
    { "usbxhci.device", 0, 3 /* SuperSpeed */ }
};

static const psd_dev_t g_psd_devs[5] = {
    { 0x1B36, 0x000D, 0x09, 0x00, 0x03, 0, "xHCI 3.0 Root Hub",           "QEMU",    "0000", 3 },
    { 0x46F4, 0x0001, 0x08, 0x06, 0x50, 1, "QEMU USB Mass Storage (usb0)","QEMU",    "0001", 3 },
    { 0x1209, 0x6801, 0x01, 0x03, 0x00, 2, "AmigaOS Virtual USB-MIDI",    "AmI x64",    "MIDI", 2 },
    { 0x1209, 0x6802, 0x06, 0x01, 0x01, 3, "AmigaOS Virtual USB-Scanner", "AmI x64",    "SCAN", 2 },
    { 0x0627, 0x0001, 0x03, 0x01, 0x02, 4, "USB HID Keyboard/Tablet",     "QEMU",    "HID0", 1 },
};

static LONG g_psd_locks = 0;
static struct Library *g_dos = NULL;

struct Library *psd_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 4;
    lib->lib_Revision = 5;
    return lib;
}

ULONG c_PSDGetDeviceCount(void) { return 5U; }
ULONG c_PSDGetDeviceIDs(ULONG idx) {
    if (idx >= 5U) return 0U;
    return ((ULONG)g_psd_devs[idx].vid << 16) | (ULONG)g_psd_devs[idx].pid;
}
CONST_STRPTR c_PSDGetDeviceName(ULONG idx) {
    return (idx < 5U) ? g_psd_devs[idx].name : "";
}
ULONG c_PSDGetDeviceClass(ULONG idx) {
    return (idx < 5U) ? (ULONG)g_psd_devs[idx].dev_class : 0U;
}
LONG c_PSDFindDeviceByClass(ULONG dev_class) {
    for (LONG i = 0; i < 5; i++) {
        if ((ULONG)g_psd_devs[i].dev_class == dev_class) return i;
    }
    return -1;
}

APTR c_psdAllocVec(ULONG sz) {
    if (!sz) sz = 1;
    ULONG *p = (ULONG *)am_AllocMem(sz + 4, MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p[0] = sz + 4;
    return p + 1;
}
void c_psdFreeVec(APTR ptr) {
    if (!ptr) return;
    ULONG *p = ((ULONG *)ptr) - 1;
    if (p[0] >= 4) am_FreeMem(p, p[0]);
}
void c_psdLockReadPBase(void) { g_psd_locks++; }
void c_psdLockWritePBase(void) { g_psd_locks++; }
void c_psdUnlockPBase(void) { if (g_psd_locks > 0) g_psd_locks--; }

LONG c_psdGetAttrsA(ULONG type, APTR obj, const struct TagItem *tags) {
    (void)type;
    if (!obj || !tags) return 0;
    const psd_dev_t *d = (const psd_dev_t *)obj;
    LONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (!out) continue;
        if (t->ti_Tag == PSD_VENDOR) { *out = d->vid; cnt++; }
        else if (t->ti_Tag == PSD_PRODUCT) { *out = d->pid; cnt++; }
        else if (t->ti_Tag == PSD_CLASS) { *out = d->dev_class; cnt++; }
        else if (t->ti_Tag == PSD_SUBCLASS) { *out = d->subclass; cnt++; }
        else if (t->ti_Tag == PSD_PROTO) { *out = d->proto; cnt++; }
        else if (t->ti_Tag == PSD_NAME) { *out = (ULONG)(uintptr_t)d->name; cnt++; }
    }
    return cnt;
}
LONG c_psdSetAttrsA(ULONG type, APTR obj, const struct TagItem *tags) {
    (void)type; (void)obj; (void)tags;
    return 0;
}
APTR c_psdGetNextHardware(APTR hw) {
    return hw ? NULL : (APTR)&g_psd_hw[0];
}
APTR c_psdGetNextDevice(APTR dev) {
    if (!dev) return (APTR)&g_psd_devs[0];
    const psd_dev_t *cur = (const psd_dev_t *)dev;
    for (int i = 0; i < 4; i++) {
        if (cur == &g_psd_devs[i]) return (APTR)&g_psd_devs[i + 1];
    }
    return NULL;
}
APTR c_psdFindDeviceA(APTR start, const struct TagItem *tags) {
    int i = 0;
    if (start) {
        for (; i < 5; i++) if (start == &g_psd_devs[i]) { i++; break; }
    }
    ULONG want_v = am_tag_get(tags, PSD_VENDOR, 0xFFFFFFFFUL);
    ULONG want_p = am_tag_get(tags, PSD_PRODUCT, 0xFFFFFFFFUL);
    ULONG want_c = am_tag_get(tags, PSD_CLASS, 0xFFFFFFFFUL);
    for (; i < 5; i++) {
        if (want_v != 0xFFFFFFFFUL && g_psd_devs[i].vid != want_v) continue;
        if (want_p != 0xFFFFFFFFUL && g_psd_devs[i].pid != want_p) continue;
        if (want_c != 0xFFFFFFFFUL && g_psd_devs[i].dev_class != want_c) continue;
        return (APTR)&g_psd_devs[i];
    }
    return NULL;
}
APTR c_psdAllocPipe(APTR dev, struct MsgPort *mp, APTR ep) {
    psd_pipe_t *p = (psd_pipe_t *)c_psdAllocVec(sizeof(*p));
    if (!p) return NULL;
    p->dev = (const psd_dev_t *)dev;
    p->mp = mp;
    p->ep = ep;
    p->actual = 0;
    p->err = 0;
    return p;
}
void c_psdFreePipe(APTR pipe) { c_psdFreeVec(pipe); }
LONG c_psdDoPipe(APTR pipe, APTR data, ULONG len) {
    (void)data;
    if (!pipe) return -1;
    psd_pipe_t *p = (psd_pipe_t *)pipe;
    p->actual = (LONG)len;
    p->err = 0;
    return 0;
}
ULONG c_psdGetPipeActual(APTR pipe) {
    return pipe ? (ULONG)((psd_pipe_t *)pipe)->actual : 0;
}
LONG c_psdGetPipeError(APTR pipe) {
    return pipe ? ((psd_pipe_t *)pipe)->err : -1;
}
void c_psdDelayMS(ULONG ms) {
    if (!g_dos) g_dos = am_OpenLibrary("dos.library", 36);
    if (g_dos) am_dos_Delay(g_dos, (LONG)((ms + 19U) / 20U));
}
CONST_STRPTR c_psdNumToStr(ULONG type, LONG idx, CONST_STRPTR def) {
    if (type == 1 /* class */) {
        switch (idx) {
            case 0x01: return "Audio";
            case 0x02: return "CDC";
            case 0x03: return "HID";
            case 0x06: return "Image";
            case 0x07: return "Printer";
            case 0x08: return "MassStorage";
            case 0x09: return "Hub";
            case 0xE0: return "Wireless";
        }
    } else if (type == 2 /* speed */) {
        switch (idx) {
            case 0: return "LowSpeed 1.5Mbps";
            case 1: return "FullSpeed 12Mbps";
            case 2: return "HighSpeed 480Mbps";
            case 3: return "SuperSpeed 5Gbps";
        }
    }
    return def ? def : "Unknown";
}
typedef struct {
    ULONG lvl;
    char  origin[24];
    char  msg[64];
} psd_err_rec_t;
static psd_err_rec_t g_psd_errs[8];
static ULONG g_psd_err_idx = 0;

APTR c_psdAddErrorMsgA(ULONG lvl, CONST_STRPTR orig, CONST_STRPTR str, APTR args) {
    (void)args;
    psd_err_rec_t *e = &g_psd_errs[g_psd_err_idx++ & 7U];
    e->lvl = lvl;
    am_strncpy(e->origin, orig ? orig : "poseidon", sizeof(e->origin));
    am_strncpy(e->msg, str ? str : "", sizeof(e->msg));
    return e;
}
APTR c_psdClaimAppBindingA(const struct TagItem *tags) {
    psd_binding_t *b = (psd_binding_t *)c_psdAllocVec(sizeof(*b));
    if (!b) return NULL;
    b->magic = 0x50534442UL;
    b->flags = am_tag_get(tags, PSD_CLASS, 0);
    return b;
}
void c_psdReleaseAppBinding(APTR bind) {
    c_psdFreeVec(bind);
}

AMINET_LIB_BASE_STUBS(psd, psd_init)
LVO_FN0(_psd_cnt,    c_PSDGetDeviceCount)
LVO_FN1(_psd_ids,    c_PSDGetDeviceIDs,      "%d0")
LVO_FN1(_psd_name,   c_PSDGetDeviceName,     "%d0")
LVO_FN1(_psd_cls,    c_PSDGetDeviceClass,    "%d0")
LVO_FN1(_psd_find,   c_PSDFindDeviceByClass, "%d0")
LVO_FN1(_psd_avec,   c_psdAllocVec,          "%d0")
LVO_FN1(_psd_fvec,   c_psdFreeVec,           "%a1")
LVO_FN0(_psd_lkr,    c_psdLockReadPBase)
LVO_FN0(_psd_lkw,    c_psdLockWritePBase)
LVO_FN0(_psd_ulk,    c_psdUnlockPBase)
LVO_FN3(_psd_geta,   c_psdGetAttrsA,         "%d0", "%a0", "%a1")
LVO_FN3(_psd_seta,   c_psdSetAttrsA,         "%d0", "%a0", "%a1")
LVO_FN1(_psd_nexthw, c_psdGetNextHardware,   "%a0")
LVO_FN1(_psd_nextdv, c_psdGetNextDevice,     "%a0")
LVO_FN2(_psd_finddv, c_psdFindDeviceA,       "%a0", "%a1")
LVO_FN3(_psd_apipe,  c_psdAllocPipe,         "%a0", "%a1", "%a2")
LVO_FN1(_psd_fpipe,  c_psdFreePipe,          "%a1")
LVO_FN3(_psd_dopipe, c_psdDoPipe,            "%a1", "%a0", "%d0")
LVO_FN1(_psd_pact,   c_psdGetPipeActual,     "%a1")
LVO_FN1(_psd_perr,   c_psdGetPipeError,      "%a1")
LVO_FN1(_psd_delay,  c_psdDelayMS,           "%d0")
LVO_FN3(_psd_n2s,    c_psdNumToStr,          "%d0", "%d1", "%a0")
LVO_FN4(_psd_errmsg, c_psdAddErrorMsgA,      "%d0", "%a0", "%a1", "%a2")
LVO_FN1(_psd_claim,  c_psdClaimAppBindingA,  "%a1")
LVO_FN1(_psd_rel,    c_psdReleaseAppBinding, "%a1")

static const ULONG g_psd_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_psd_open_entry, (ULONG)_psd_close_entry, (ULONG)_psd_expunge_entry, (ULONG)_psd_extfunc_entry,
    (ULONG)_psd_cnt,    /* -30 */
    (ULONG)_psd_ids,    /* -36 */
    (ULONG)_psd_name,   /* -42 */
    (ULONG)_psd_cls,    /* -48 */
    (ULONG)_psd_find,   /* -54 */
    (ULONG)_psd_avec,   /* -60 psdAllocVec */
    (ULONG)_psd_fvec,   /* -66 psdFreeVec */
    (ULONG)_psd_lkr,    /* -72 psdLockReadPBase */
    (ULONG)_psd_lkw,    /* -78 psdLockWritePBase */
    (ULONG)_psd_ulk,    /* -84 psdUnlockPBase */
    (ULONG)_psd_geta,   /* -90 psdGetAttrsA */
    (ULONG)_psd_seta,   /* -96 psdSetAttrsA */
    (ULONG)_psd_nexthw, /* -102 psdGetNextHardware */
    (ULONG)_psd_nextdv, /* -108 psdGetNextDevice */
    (ULONG)_psd_finddv, /* -114 psdFindDeviceA */
    (ULONG)_psd_apipe,  /* -120 psdAllocPipe */
    (ULONG)_psd_fpipe,  /* -126 psdFreePipe */
    (ULONG)_psd_dopipe, /* -132 psdDoPipe */
    (ULONG)_psd_pact,   /* -138 psdGetPipeActual */
    (ULONG)_psd_perr,   /* -144 psdGetPipeError */
    (ULONG)_psd_delay,  /* -150 psdDelayMS */
    (ULONG)_psd_n2s,    /* -156 psdNumToStr */
    (ULONG)_psd_errmsg, /* -162 psdAddErrorMsgA */
    (ULONG)_psd_claim,  /* -168 psdClaimAppBindingA */
    (ULONG)_psd_rel,    /* -174 psdReleaseAppBinding */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(psd, "poseidon.library", "poseidon 4.5 (Clean-Room)", 4)
