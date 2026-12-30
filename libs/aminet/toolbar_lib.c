/* Clean-room toolbar.library v47.1 (on-disk Amiga Hunk shared library, 0 B ROM cost).
 * Routes all 14 LVOs through intuition.library IntuitionControlA (LVO -1212).
 *
 * LVOs:
 *   -30  TB_CreateA(a0=tags)
 *   -36  TB_Dispose(a0=strip)
 *   -42  TB_AddTileA(a0=strip, a1=tags)
 *   -48  TB_AddTileStruct(a0=strip, a1=tile)
 *   -54  TB_AttachWindow(a0=win, a1=strip, d0=dockEdge)
 *   -60  TB_DetachWindow(a0=win, d0=dockEdge)
 *   -66  TB_SetTileAttrsA(a0=strip, d0=tileID, a1=tags)
 *   -72  TB_GetTileAttrsA(a0=strip, d0=tileID, a1=tags)
 *   -78  TB_SetWindowMenu(a0=win, a1=menu, d0=attachToWindow)
 *   -84  TB_GetWindowMenuMode(a0=win)
 *   -90  TB_TriggerTile(a0=win, d0=dockEdge, d1=tileID)
 *   -96  TB_GetStripRect(a0=win, d0=dockEdge, a1=outBox)
 *  -102  TB_SetVisible(a0=win, d0=dockEdge, d1=visible)
 *  -108  TB_RefreshWindowChrome(a0=win)
 */
#include "aminet_lib_common.h"

#define TB_ICTRL_BASE    0x8007B000UL
#define TB_ICTRL_OP      (TB_ICTRL_BASE + 1UL)
#define TB_ICTRL_ARG0    (TB_ICTRL_BASE + 2UL)
#define TB_ICTRL_ARG1    (TB_ICTRL_BASE + 3UL)
#define TB_ICTRL_ARG2    (TB_ICTRL_BASE + 4UL)
#define TB_ICTRL_ARG3    (TB_ICTRL_BASE + 5UL)
#define TB_ICTRL_OUT     (TB_ICTRL_BASE + 6UL)

#define TB_OP_CREATE         1UL
#define TB_OP_DISPOSE        2UL
#define TB_OP_ADDTILE_TAGS   3UL
#define TB_OP_ADDTILE_STRUCT 4UL
#define TB_OP_ATTACH         5UL
#define TB_OP_DETACH         6UL
#define TB_OP_SETATTRS       7UL
#define TB_OP_GETATTRS       8UL
#define TB_OP_SETWINMENU     9UL
#define TB_OP_GETWINMENU     10UL
#define TB_OP_TRIGGER        11UL
#define TB_OP_GETRECT        12UL
#define TB_OP_SETVISIBLE     13UL
#define TB_OP_REFRESH        14UL

static struct Library *g_intbase = NULL;

struct Library *tb_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 47;
    lib->lib_Revision = 1;
    g_intbase = am_OpenLibrary("intuition.library", 39);
    return lib;
}

static struct Library *tb_int(void) {
    if (!g_intbase && g_sysbase) {
        g_intbase = am_OpenLibrary("intuition.library", 39);
    }
    return g_intbase;
}

static ULONG tb_call(ULONG op, ULONG a0, ULONG a1, ULONG a2, ULONG a3) {
    struct Library *ib = tb_int();
    if (!ib) return 0;
    ULONG out = 0;
    struct TagItem tags[7];
    tags[0].ti_Tag = TB_ICTRL_OP;   tags[0].ti_Data = op;
    tags[1].ti_Tag = TB_ICTRL_ARG0; tags[1].ti_Data = a0;
    tags[2].ti_Tag = TB_ICTRL_ARG1; tags[2].ti_Data = a1;
    tags[3].ti_Tag = TB_ICTRL_ARG2; tags[3].ti_Data = a2;
    tags[4].ti_Tag = TB_ICTRL_ARG3; tags[4].ti_Data = a3;
    tags[5].ti_Tag = TB_ICTRL_OUT;  tags[5].ti_Data = (ULONG)(uintptr_t)&out;
    tags[6].ti_Tag = TAG_DONE;      tags[6].ti_Data = 0;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = 0;
    r.a[1] = (ULONG)(uintptr_t)tags;
    return __amiga_lvo_call(ib, -1212, &r);
}

ULONG c_TB_CreateA(APTR tags) {
    return tb_call(TB_OP_CREATE, (ULONG)(uintptr_t)tags, 0, 0, 0);
}

void c_TB_Dispose(APTR strip) {
    (void)tb_call(TB_OP_DISPOSE, (ULONG)(uintptr_t)strip, 0, 0, 0);
}

BOOL c_TB_AddTileA(APTR strip, APTR tags) {
    return (BOOL)tb_call(TB_OP_ADDTILE_TAGS, (ULONG)(uintptr_t)strip, (ULONG)(uintptr_t)tags, 0, 0);
}

BOOL c_TB_AddTileStruct(APTR strip, APTR tile) {
    return (BOOL)tb_call(TB_OP_ADDTILE_STRUCT, (ULONG)(uintptr_t)strip, (ULONG)(uintptr_t)tile, 0, 0);
}

BOOL c_TB_AttachWindow(APTR win, APTR strip, ULONG dockEdge) {
    return (BOOL)tb_call(TB_OP_ATTACH, (ULONG)(uintptr_t)win, (ULONG)(uintptr_t)strip, dockEdge, 0);
}

BOOL c_TB_DetachWindow(APTR win, ULONG dockEdge) {
    return (BOOL)tb_call(TB_OP_DETACH, (ULONG)(uintptr_t)win, dockEdge, 0, 0);
}

ULONG c_TB_SetTileAttrsA(APTR strip, ULONG tileID, APTR tags) {
    return tb_call(TB_OP_SETATTRS, (ULONG)(uintptr_t)strip, tileID, (ULONG)(uintptr_t)tags, 0);
}

ULONG c_TB_GetTileAttrsA(APTR strip, ULONG tileID, APTR tags) {
    return tb_call(TB_OP_GETATTRS, (ULONG)(uintptr_t)strip, tileID, (ULONG)(uintptr_t)tags, 0);
}

BOOL c_TB_SetWindowMenu(APTR win, APTR menu, ULONG attachToWindow) {
    return (BOOL)tb_call(TB_OP_SETWINMENU, (ULONG)(uintptr_t)win, (ULONG)(uintptr_t)menu, attachToWindow, 0);
}

BOOL c_TB_GetWindowMenuMode(APTR win) {
    return (BOOL)tb_call(TB_OP_GETWINMENU, (ULONG)(uintptr_t)win, 0, 0, 0);
}

BOOL c_TB_TriggerTile(APTR win, ULONG dockEdge, ULONG tileID) {
    return (BOOL)tb_call(TB_OP_TRIGGER, (ULONG)(uintptr_t)win, dockEdge, tileID, 0);
}

BOOL c_TB_GetStripRect(APTR win, ULONG dockEdge, APTR outBox) {
    return (BOOL)tb_call(TB_OP_GETRECT, (ULONG)(uintptr_t)win, dockEdge, (ULONG)(uintptr_t)outBox, 0);
}

BOOL c_TB_SetVisible(APTR win, ULONG dockEdge, ULONG visible) {
    return (BOOL)tb_call(TB_OP_SETVISIBLE, (ULONG)(uintptr_t)win, dockEdge, visible, 0);
}

void c_TB_RefreshWindowChrome(APTR win) {
    (void)tb_call(TB_OP_REFRESH, (ULONG)(uintptr_t)win, 0, 0, 0);
}

AMINET_LIB_BASE_STUBS(tb, tb_init)
LVO_FN1(_tb_create,     c_TB_CreateA,             "%a0")
LVO_FN1(_tb_dispose,    c_TB_Dispose,             "%a0")
LVO_FN2(_tb_addtile_t,  c_TB_AddTileA,            "%a0", "%a1")
LVO_FN2(_tb_addtile_s,  c_TB_AddTileStruct,       "%a0", "%a1")
LVO_FN3(_tb_attach,     c_TB_AttachWindow,        "%a0", "%a1", "%d0")
LVO_FN2(_tb_detach,     c_TB_DetachWindow,        "%a0", "%d0")
LVO_FN3(_tb_setattrs,   c_TB_SetTileAttrsA,       "%a0", "%d0", "%a1")
LVO_FN3(_tb_getattrs,   c_TB_GetTileAttrsA,       "%a0", "%d0", "%a1")
LVO_FN3(_tb_setwinmenu, c_TB_SetWindowMenu,       "%a0", "%a1", "%d0")
LVO_FN1(_tb_getwinmenu, c_TB_GetWindowMenuMode,   "%a0")
LVO_FN3(_tb_trigger,    c_TB_TriggerTile,         "%a0", "%d0", "%d1")
LVO_FN3(_tb_getrect,    c_TB_GetStripRect,        "%a0", "%d0", "%a1")
LVO_FN3(_tb_setvis,     c_TB_SetVisible,          "%a0", "%d0", "%d1")
LVO_FN1(_tb_refresh,    c_TB_RefreshWindowChrome, "%a0")

static const ULONG g_tb_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_tb_open_entry, (ULONG)_tb_close_entry, (ULONG)_tb_expunge_entry, (ULONG)_tb_extfunc_entry,
    (ULONG)_tb_create,     /* -30 */
    (ULONG)_tb_dispose,    /* -36 */
    (ULONG)_tb_addtile_t,  /* -42 */
    (ULONG)_tb_addtile_s,  /* -48 */
    (ULONG)_tb_attach,     /* -54 */
    (ULONG)_tb_detach,     /* -60 */
    (ULONG)_tb_setattrs,   /* -66 */
    (ULONG)_tb_getattrs,   /* -72 */
    (ULONG)_tb_setwinmenu, /* -78 */
    (ULONG)_tb_getwinmenu, /* -84 */
    (ULONG)_tb_trigger,    /* -90 */
    (ULONG)_tb_getrect,    /* -96 */
    (ULONG)_tb_setvis,     /* -102 */
    (ULONG)_tb_refresh,    /* -108 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(tb, "toolbar.library", "toolbar 47.1 (Clean-Room)", 47)
