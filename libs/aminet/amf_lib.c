/* Clean-room amf.library v10.0 (AmigaMetaFormat vector graphics library).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30 AmfOpen, -36 AmfClose, -42 AmfFunction.
 */
#include "aminet_lib_common.h"

#define AMF_CLEAR    1UL
#define AMF_MOVE_TO  2UL
#define AMF_DRAW_TO  3UL
#define AMF_LINE     4UL
#define AMF_TEXT     5UL
#define AMF_BOX      7UL
#define AMF_FILL_BOX 8UL
#define AMF_SETFGPEN 100UL
#define AMF_SETBGPEN 101UL
#define AMF_SETDRMD  102UL

typedef struct {
    ULONG channel;
    APTR  rp;
    LONG  min_x, min_y, max_x, max_y;
    ULONG fg_pen, bg_pen;
    ULONG op_count;
} amf_ctx_t;

static struct Library *g_gfx = NULL;

struct Library *amf_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 10;
    lib->lib_Revision = 0;
    g_gfx = am_OpenLibrary("graphics.library", 36);
    return lib;
}

static void amf_bbox(amf_ctx_t *a, LONG x, LONG y) {
    if (a->op_count == 0) { a->min_x = a->max_x = x; a->min_y = a->max_y = y; }
    else {
        if (x < a->min_x) a->min_x = x;
        if (x > a->max_x) a->max_x = x;
        if (y < a->min_y) a->min_y = y;
        if (y > a->max_y) a->max_y = y;
    }
}

amf_ctx_t *c_AmfOpen(ULONG channel, APTR data) {
    amf_ctx_t *a = (amf_ctx_t *)am_AllocMem(sizeof(*a), MEMF_PUBLIC | MEMF_CLEAR);
    if (!a) return NULL;
    a->channel = channel;
    if (channel == 2 /* AMF_WINDOW/RASTPORT */ && data) {
        a->rp = *(APTR *)data;
    }
    a->fg_pen = 1;
    a->bg_pen = 0;
    return a;
}

void c_AmfClose(amf_ctx_t *a) {
    if (a) am_FreeMem(a, sizeof(*a));
}

ULONG c_AmfFunction(amf_ctx_t *a, const ULONG *arr, ULONG func, ULONG count) {
    if (!a) return 1;
    am_regs_t r;
    if (func == AMF_CLEAR && a->rp && g_gfx) {
        memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = a->bg_pen;
        (void)__amiga_lvo_call(g_gfx, -354 /* SetRast */, &r);
    } else if (func == AMF_SETFGPEN && arr && count >= 1) {
        a->fg_pen = arr[0];
        if (a->rp && g_gfx) {
            memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = a->fg_pen;
            (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
        }
    } else if (func == AMF_SETBGPEN && arr && count >= 1) {
        a->bg_pen = arr[0];
        if (a->rp && g_gfx) {
            memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = a->bg_pen;
            (void)__amiga_lvo_call(g_gfx, -348 /* SetBPen */, &r);
        }
    } else if (func == AMF_SETDRMD && arr && count >= 1 && a->rp && g_gfx) {
        memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = arr[0];
        (void)__amiga_lvo_call(g_gfx, -354 /* SetDrMd */, &r);
    } else if (func == AMF_MOVE_TO && arr && count >= 2) {
        amf_bbox(a, (LONG)arr[0], (LONG)arr[1]);
        if (a->rp && g_gfx) {
            memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = arr[0]; r.d[1] = arr[1];
            (void)__amiga_lvo_call(g_gfx, -240 /* Move */, &r);
        }
    } else if (func == AMF_DRAW_TO && arr && count >= 2) {
        amf_bbox(a, (LONG)arr[0], (LONG)arr[1]);
        if (a->rp && g_gfx) {
            memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = arr[0]; r.d[1] = arr[1];
            (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
        }
    } else if ((func == AMF_LINE || func == AMF_BOX || func == AMF_FILL_BOX) && arr && count >= 4) {
        amf_bbox(a, (LONG)arr[0], (LONG)arr[1]);
        amf_bbox(a, (LONG)arr[2], (LONG)arr[3]);
        if (a->rp && g_gfx) {
            if (func == AMF_FILL_BOX) {
                memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp;
                r.d[0] = arr[0]; r.d[1] = arr[1]; r.d[2] = arr[2]; r.d[3] = arr[3];
                (void)__amiga_lvo_call(g_gfx, -306 /* RectFill */, &r);
            } else {
                memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = arr[0]; r.d[1] = arr[1];
                (void)__amiga_lvo_call(g_gfx, -240, &r);
                memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = arr[2]; r.d[1] = arr[3];
                (void)__amiga_lvo_call(g_gfx, -246, &r);
            }
        }
    } else if (func == AMF_TEXT && arr && count >= 3 && a->rp && g_gfx) {
        const char *txt = (const char *)(uintptr_t)arr[2];
        if (txt) {
            amf_bbox(a, (LONG)arr[0], (LONG)arr[1]);
            memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.d[0] = arr[0]; r.d[1] = arr[1];
            (void)__amiga_lvo_call(g_gfx, -240, &r);
            memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)a->rp; r.a[0] = (ULONG)(uintptr_t)txt; r.d[0] = am_strlen(txt);
            (void)__amiga_lvo_call(g_gfx, -60 /* Text */, &r);
        }
    }
    a->op_count++;
    return 0;
}

AMINET_LIB_BASE_STUBS(amf, amf_init)
LVO_FN2(_amf_open,  c_AmfOpen,     "%d0", "%a1")
LVO_FN1(_amf_close, c_AmfClose,    "%a1")
LVO_FN4(_amf_func,  c_AmfFunction, "%a1", "%a0", "%d1", "%d0")

static const ULONG g_amf_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_amf_open_entry, (ULONG)_amf_close_entry, (ULONG)_amf_expunge_entry, (ULONG)_amf_extfunc_entry,
    (ULONG)_amf_open,  /* -30 */
    (ULONG)_amf_close, /* -36 */
    (ULONG)_amf_func,  /* -42 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(amf, "amf.library", "amf 10.0 (Clean-Room)", 10)
