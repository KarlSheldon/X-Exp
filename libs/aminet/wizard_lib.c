/* Clean-room wizard.library v42.100 (StormWizard GUI library).
 * On-disk 68k Hunk shared library — 0 B ROM cost.
 * LVOs: -30..-120 (16 functions).
 */
#include "aminet_lib_common.h"

typedef struct {
    ULONG magic;
    char  name[64];
    ULONG flags;
} wz_surface_t;

typedef struct {
    ULONG magic;
    wz_surface_t *surf;
    APTR  win;
    ULONG id;
    LONG  lock_cnt;
    ULONG attrs[8];
} wz_winhan_t;

static struct Library *g_int = NULL;

struct Library *wz_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 42;
    lib->lib_Revision = 100;
    g_int = am_OpenLibrary("intuition.library", 36);
    return lib;
}

APTR c_WZ_OpenSurfaceA(CONST_STRPTR name, APTR data, const struct TagItem *tags) {
    (void)data;
    wz_surface_t *s = (wz_surface_t *)am_AllocMem(sizeof(*s), MEMF_PUBLIC | MEMF_CLEAR);
    if (!s) return NULL;
    s->magic = 0x575A5346UL;
    if (name) am_strncpy(s->name, name, sizeof(s->name));
    s->flags = am_tag_get(tags, TAG_USER + 1U, 0);
    return s;
}
void c_WZ_CloseSurface(APTR surf) {
    if (surf) am_FreeMem(surf, sizeof(wz_surface_t));
}
APTR c_WZ_AllocWindowHandle(APTR surf, APTR scr, const struct TagItem *tags) {
    (void)scr;
    wz_winhan_t *wh = (wz_winhan_t *)am_AllocMem(sizeof(*wh), MEMF_PUBLIC | MEMF_CLEAR);
    if (!wh) return NULL;
    wh->magic = 0x575A5748UL;
    wh->surf = (wz_surface_t *)surf;
    wh->id = am_tag_get(tags, TAG_USER + 2U, 1);
    return wh;
}
APTR c_WZ_CreateWindowObjA(wz_winhan_t *wh, ULONG id, const struct TagItem *tags) {
    (void)tags;
    if (!wh) return NULL;
    wh->id = id;
    return wh;
}
APTR c_WZ_OpenWindowA(wz_winhan_t *wh, ULONG id, const struct TagItem *tags) {
    if (!wh || !g_int) return NULL;
    wh->id = id;
    if (wh->win) return wh->win;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)tags;
    wh->win = (APTR)(uintptr_t)__amiga_lvo_call(g_int, -606 /* OpenWindowTagList */, &r);
    return wh->win;
}
void c_WZ_CloseWindow(wz_winhan_t *wh) {
    if (!wh) return;
    if (wh->win && g_int) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)wh->win;
        (void)__amiga_lvo_call(g_int, -72 /* CloseWindow */, &r);
        wh->win = NULL;
    }
}
void c_WZ_FreeWindowHandle(wz_winhan_t *wh) {
    if (!wh) return;
    c_WZ_CloseWindow(wh);
    am_FreeMem(wh, sizeof(*wh));
}
void c_WZ_LockWindow(wz_winhan_t *wh) { if (wh) wh->lock_cnt++; }
void c_WZ_UnlockWindow(wz_winhan_t *wh) { if (wh && wh->lock_cnt > 0) wh->lock_cnt--; }
LONG c_WZ_EasyRequestArgs(wz_winhan_t *wh, APTR es, ULONG *idcmp, APTR args) {
    if (!g_int || !es) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = wh ? (ULONG)(uintptr_t)wh->win : 0;
    r.a[1] = (ULONG)(uintptr_t)es;
    r.a[2] = (ULONG)(uintptr_t)idcmp;
    r.a[3] = (ULONG)(uintptr_t)args;
    return (LONG)__amiga_lvo_call(g_int, -588, &r);
}
APTR c_WZ_NewObjectA(CONST_STRPTR cls, const struct TagItem *tags) {
    if (!g_int || !cls) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)cls; r.a[2] = (ULONG)(uintptr_t)tags;
    return (APTR)(uintptr_t)__amiga_lvo_call(g_int, -636 /* NewObjectA */, &r);
}
ULONG c_WZ_SetAttrsA(wz_winhan_t *wh, const struct TagItem *tags) {
    if (!wh || !tags) return 0;
    ULONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        ULONG idx = t->ti_Tag & 7U;
        wh->attrs[idx] = t->ti_Data;
        cnt++;
    }
    return cnt;
}
ULONG c_WZ_GetAttrsA(wz_winhan_t *wh, const struct TagItem *tags) {
    if (!wh || !tags) return 0;
    ULONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        if (t->ti_Data) {
            *(ULONG *)(uintptr_t)t->ti_Data = wh->attrs[t->ti_Tag & 7U];
            cnt++;
        }
    }
    return cnt;
}
LONG c_WZ_GadgetConfig(wz_winhan_t *wh, ULONG id, const struct TagItem *tags) {
    (void)id; (void)tags;
    return wh ? 0 : -1;
}
LONG c_WZ_InitModules(APTR arr, ULONG cnt) { (void)arr; return (LONG)cnt; }
LONG c_WZ_SnapShot(wz_winhan_t *wh, ULONG mode) { (void)mode; return wh ? 1 : 0; }

AMINET_LIB_BASE_STUBS(wz, wz_init)
LVO_FN3(_wz_osurf,  c_WZ_OpenSurfaceA,      "%a0", "%a1", "%a2")
LVO_FN1(_wz_csurf,  c_WZ_CloseSurface,      "%a0")
LVO_FN3(_wz_awh,    c_WZ_AllocWindowHandle, "%a0", "%a1", "%a2")
LVO_FN3(_wz_cwobj,  c_WZ_CreateWindowObjA,  "%a0", "%d0", "%a1")
LVO_FN3(_wz_owin,   c_WZ_OpenWindowA,       "%a0", "%d0", "%a1")
LVO_FN1(_wz_cwin,   c_WZ_CloseWindow,       "%a0")
LVO_FN1(_wz_fwh,    c_WZ_FreeWindowHandle,  "%a0")
LVO_FN1(_wz_lockw,  c_WZ_LockWindow,        "%a0")
LVO_FN1(_wz_ulockw, c_WZ_UnlockWindow,      "%a0")
LVO_FN4(_wz_ereq,   c_WZ_EasyRequestArgs,   "%a0", "%a1", "%a2", "%a3")
LVO_FN2(_wz_newobj, c_WZ_NewObjectA,        "%a0", "%a1")
LVO_FN2(_wz_seta,   c_WZ_SetAttrsA,         "%a0", "%a1")
LVO_FN2(_wz_geta,   c_WZ_GetAttrsA,         "%a0", "%a1")
LVO_FN3(_wz_gcfg,   c_WZ_GadgetConfig,      "%a0", "%d0", "%a1")
LVO_FN2(_wz_initm,  c_WZ_InitModules,       "%a0", "%d0")
LVO_FN2(_wz_snap,   c_WZ_SnapShot,          "%a0", "%d0")

static const ULONG g_wz_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_wz_open_entry, (ULONG)_wz_close_entry, (ULONG)_wz_expunge_entry, (ULONG)_wz_extfunc_entry,
    (ULONG)_wz_osurf,  /* -30 */ (ULONG)_wz_csurf,  /* -36 */
    (ULONG)_wz_awh,    /* -42 */ (ULONG)_wz_cwobj,  /* -48 */
    (ULONG)_wz_owin,   /* -54 */ (ULONG)_wz_cwin,   /* -60 */
    (ULONG)_wz_fwh,    /* -66 */ (ULONG)_wz_lockw,  /* -72 */
    (ULONG)_wz_ulockw, /* -78 */ (ULONG)_wz_ereq,   /* -84 */
    (ULONG)_wz_newobj, /* -90 */ (ULONG)_wz_seta,   /* -96 */
    (ULONG)_wz_geta,   /* -102 */ (ULONG)_wz_gcfg,  /* -108 */
    (ULONG)_wz_initm,  /* -114 */ (ULONG)_wz_snap,  /* -120 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(wz, "wizard.library", "wizard 42.100 (Clean-Room)", 42)
