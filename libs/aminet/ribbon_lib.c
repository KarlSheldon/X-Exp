/* Clean-room ribbon.library v47.1 (on-disk Amiga Hunk shared library, 0 B ROM cost).
 * Routes all 20 LVOs through intuition.library IntuitionControlA (LVO -1212).
 *
 * LVOs:
 *   -30  RB_CreateA(a0=tags)
 *   -36  RB_Dispose(a0=rb)
 *   -42  RB_AddTabA(a0=rb, a1=tags)
 *   -48  RB_RemoveTab(a0=rb, d0=tabID)
 *   -54  RB_AddGroupA(a0=rb, d0=tabID, a1=tags)
 *   -60  RB_AddItemA(a0=rb, d0=tabID, d1=groupID, a1=tags)
 *   -66  RB_AddItemStruct(a0=rb, d0=tabID, d1=groupID, a1=item)
 *   -72  RB_AttachWindow(a0=win, a1=rb, d0=dockEdge)
 *   -78  RB_DetachWindow(a0=win, d0=dockEdge)
 *   -84  RB_SetActiveTab(a0=rb, d0=tabID)
 *   -90  RB_GetActiveTab(a0=rb)
 *   -96  RB_SetCollapsed(a0=rb, d0=collapsed)
 *  -102  RB_IsCollapsed(a0=rb)
 *  -108  RB_SetItemAttrsA(a0=rb, d0=itemID, a1=tags)
 *  -114  RB_GetItemAttrsA(a0=rb, d0=itemID, a1=tags)
 *  -120  RB_SetAttrsA(a0=rb, a1=tags)
 *  -126  RB_GetAttrsA(a0=rb, a1=tags)
 *  -132  RB_TriggerItem(a0=win, d0=dockEdge, d1=itemID)
 *  -138  RB_GetRect(a0=win, d0=dockEdge, a1=outBox)
 *  -144  RB_RefreshWindow(a0=win)
 */
#include "aminet_lib_common.h"

#define RB_ICTRL_BASE    0x8007C000UL
#define RB_ICTRL_OP      (RB_ICTRL_BASE + 1UL)
#define RB_ICTRL_ARG0    (RB_ICTRL_BASE + 2UL)
#define RB_ICTRL_ARG1    (RB_ICTRL_BASE + 3UL)
#define RB_ICTRL_ARG2    (RB_ICTRL_BASE + 4UL)
#define RB_ICTRL_ARG3    (RB_ICTRL_BASE + 5UL)
#define RB_ICTRL_OUT     (RB_ICTRL_BASE + 6UL)

#define RB_OP_CREATE         1UL
#define RB_OP_DISPOSE        2UL
#define RB_OP_ADDTAB         3UL
#define RB_OP_REMOVETAB      4UL
#define RB_OP_ADDGROUP       5UL
#define RB_OP_ADDITEM_TAGS   6UL
#define RB_OP_ADDITEM_STRUCT 7UL
#define RB_OP_ATTACH         8UL
#define RB_OP_DETACH         9UL
#define RB_OP_SETACTIVETAB   10UL
#define RB_OP_GETACTIVETAB   11UL
#define RB_OP_SETCOLLAPSED   12UL
#define RB_OP_ISCOLLAPSED    13UL
#define RB_OP_SETITEMATTRS   14UL
#define RB_OP_GETITEMATTRS   15UL
#define RB_OP_SETATTRS       16UL
#define RB_OP_GETATTRS       17UL
#define RB_OP_TRIGGER        18UL
#define RB_OP_GETRECT        19UL
#define RB_OP_REFRESH        20UL

static struct Library *g_rb_intbase = NULL;

struct Library *rb_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 47;
    lib->lib_Revision = 1;
    g_rb_intbase = am_OpenLibrary("intuition.library", 39);
    return lib;
}

static struct Library *rb_int(void) {
    if (!g_rb_intbase && g_sysbase) {
        g_rb_intbase = am_OpenLibrary("intuition.library", 39);
    }
    return g_rb_intbase;
}

static ULONG rb_call(ULONG op, ULONG a0, ULONG a1, ULONG a2, ULONG a3) {
    struct Library *ib = rb_int();
    if (!ib) return 0;
    ULONG out = 0;
    struct TagItem tags[7];
    tags[0].ti_Tag = RB_ICTRL_OP;   tags[0].ti_Data = op;
    tags[1].ti_Tag = RB_ICTRL_ARG0; tags[1].ti_Data = a0;
    tags[2].ti_Tag = RB_ICTRL_ARG1; tags[2].ti_Data = a1;
    tags[3].ti_Tag = RB_ICTRL_ARG2; tags[3].ti_Data = a2;
    tags[4].ti_Tag = RB_ICTRL_ARG3; tags[4].ti_Data = a3;
    tags[5].ti_Tag = RB_ICTRL_OUT;  tags[5].ti_Data = (ULONG)(uintptr_t)&out;
    tags[6].ti_Tag = TAG_DONE;      tags[6].ti_Data = 0;
    am_regs_t r;
    memset(&r, 0, sizeof(r));
    r.a[0] = 0;
    r.a[1] = (ULONG)(uintptr_t)tags;
    return __amiga_lvo_call(ib, -1212, &r);
}

ULONG c_RB_CreateA(APTR tags) {
    return rb_call(RB_OP_CREATE, (ULONG)(uintptr_t)tags, 0, 0, 0);
}
void c_RB_Dispose(APTR rb) {
    (void)rb_call(RB_OP_DISPOSE, (ULONG)(uintptr_t)rb, 0, 0, 0);
}
LONG c_RB_AddTabA(APTR rb, APTR tags) {
    return (LONG)rb_call(RB_OP_ADDTAB, (ULONG)(uintptr_t)rb, (ULONG)(uintptr_t)tags, 0, 0);
}
BOOL c_RB_RemoveTab(APTR rb, ULONG tabID) {
    return (BOOL)rb_call(RB_OP_REMOVETAB, (ULONG)(uintptr_t)rb, tabID, 0, 0);
}
LONG c_RB_AddGroupA(APTR rb, ULONG tabID, APTR tags) {
    return (LONG)rb_call(RB_OP_ADDGROUP, (ULONG)(uintptr_t)rb, tabID, (ULONG)(uintptr_t)tags, 0);
}
BOOL c_RB_AddItemA(APTR rb, ULONG tabID, ULONG groupID, APTR tags) {
    return (BOOL)rb_call(RB_OP_ADDITEM_TAGS, (ULONG)(uintptr_t)rb, tabID, groupID, (ULONG)(uintptr_t)tags);
}
BOOL c_RB_AddItemStruct(APTR rb, ULONG tabID, ULONG groupID, APTR item) {
    return (BOOL)rb_call(RB_OP_ADDITEM_STRUCT, (ULONG)(uintptr_t)rb, tabID, groupID, (ULONG)(uintptr_t)item);
}
BOOL c_RB_AttachWindow(APTR win, APTR rb, ULONG dockEdge) {
    return (BOOL)rb_call(RB_OP_ATTACH, (ULONG)(uintptr_t)win, (ULONG)(uintptr_t)rb, dockEdge, 0);
}
BOOL c_RB_DetachWindow(APTR win, ULONG dockEdge) {
    return (BOOL)rb_call(RB_OP_DETACH, (ULONG)(uintptr_t)win, dockEdge, 0, 0);
}
BOOL c_RB_SetActiveTab(APTR rb, ULONG tabID) {
    return (BOOL)rb_call(RB_OP_SETACTIVETAB, (ULONG)(uintptr_t)rb, tabID, 0, 0);
}
ULONG c_RB_GetActiveTab(APTR rb) {
    return rb_call(RB_OP_GETACTIVETAB, (ULONG)(uintptr_t)rb, 0, 0, 0);
}
BOOL c_RB_SetCollapsed(APTR rb, ULONG collapsed) {
    return (BOOL)rb_call(RB_OP_SETCOLLAPSED, (ULONG)(uintptr_t)rb, collapsed, 0, 0);
}
BOOL c_RB_IsCollapsed(APTR rb) {
    return (BOOL)rb_call(RB_OP_ISCOLLAPSED, (ULONG)(uintptr_t)rb, 0, 0, 0);
}
ULONG c_RB_SetItemAttrsA(APTR rb, ULONG itemID, APTR tags) {
    return rb_call(RB_OP_SETITEMATTRS, (ULONG)(uintptr_t)rb, itemID, (ULONG)(uintptr_t)tags, 0);
}
ULONG c_RB_GetItemAttrsA(APTR rb, ULONG itemID, APTR tags) {
    return rb_call(RB_OP_GETITEMATTRS, (ULONG)(uintptr_t)rb, itemID, (ULONG)(uintptr_t)tags, 0);
}
ULONG c_RB_SetAttrsA(APTR rb, APTR tags) {
    return rb_call(RB_OP_SETATTRS, (ULONG)(uintptr_t)rb, (ULONG)(uintptr_t)tags, 0, 0);
}
ULONG c_RB_GetAttrsA(APTR rb, APTR tags) {
    return rb_call(RB_OP_GETATTRS, (ULONG)(uintptr_t)rb, (ULONG)(uintptr_t)tags, 0, 0);
}
BOOL c_RB_TriggerItem(APTR win, ULONG dockEdge, ULONG itemID) {
    return (BOOL)rb_call(RB_OP_TRIGGER, (ULONG)(uintptr_t)win, dockEdge, itemID, 0);
}
BOOL c_RB_GetRect(APTR win, ULONG dockEdge, APTR outBox) {
    return (BOOL)rb_call(RB_OP_GETRECT, (ULONG)(uintptr_t)win, dockEdge, (ULONG)(uintptr_t)outBox, 0);
}
void c_RB_RefreshWindow(APTR win) {
    (void)rb_call(RB_OP_REFRESH, (ULONG)(uintptr_t)win, 0, 0, 0);
}

AMINET_LIB_BASE_STUBS(rb, rb_init)
LVO_FN1(_rb_create,       c_RB_CreateA,       "%a0")
LVO_FN1(_rb_dispose,      c_RB_Dispose,       "%a0")
LVO_FN2(_rb_addtab,       c_RB_AddTabA,       "%a0", "%a1")
LVO_FN2(_rb_removetab,    c_RB_RemoveTab,     "%a0", "%d0")
LVO_FN3(_rb_addgroup,     c_RB_AddGroupA,     "%a0", "%d0", "%a1")
LVO_FN4(_rb_additem_t,    c_RB_AddItemA,      "%a0", "%d0", "%d1", "%a1")
LVO_FN4(_rb_additem_s,    c_RB_AddItemStruct, "%a0", "%d0", "%d1", "%a1")
LVO_FN3(_rb_attach,       c_RB_AttachWindow,  "%a0", "%a1", "%d0")
LVO_FN2(_rb_detach,       c_RB_DetachWindow,  "%a0", "%d0")
LVO_FN2(_rb_setacttab,    c_RB_SetActiveTab,  "%a0", "%d0")
LVO_FN1(_rb_getacttab,    c_RB_GetActiveTab,  "%a0")
LVO_FN2(_rb_setcollapsed, c_RB_SetCollapsed,  "%a0", "%d0")
LVO_FN1(_rb_iscollapsed,  c_RB_IsCollapsed,   "%a0")
LVO_FN3(_rb_setitemattrs, c_RB_SetItemAttrsA, "%a0", "%d0", "%a1")
LVO_FN3(_rb_getitemattrs, c_RB_GetItemAttrsA, "%a0", "%d0", "%a1")
LVO_FN2(_rb_setattrs,     c_RB_SetAttrsA,     "%a0", "%a1")
LVO_FN2(_rb_getattrs,     c_RB_GetAttrsA,     "%a0", "%a1")
LVO_FN3(_rb_trigger,      c_RB_TriggerItem,   "%a0", "%d0", "%d1")
LVO_FN3(_rb_getrect,      c_RB_GetRect,       "%a0", "%d0", "%a1")
LVO_FN1(_rb_refresh,      c_RB_RefreshWindow, "%a0")

static const ULONG g_rb_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_rb_open_entry, (ULONG)_rb_close_entry, (ULONG)_rb_expunge_entry, (ULONG)_rb_extfunc_entry,
    (ULONG)_rb_create,       /* -30 */
    (ULONG)_rb_dispose,      /* -36 */
    (ULONG)_rb_addtab,       /* -42 */
    (ULONG)_rb_removetab,    /* -48 */
    (ULONG)_rb_addgroup,     /* -54 */
    (ULONG)_rb_additem_t,    /* -60 */
    (ULONG)_rb_additem_s,    /* -66 */
    (ULONG)_rb_attach,       /* -72 */
    (ULONG)_rb_detach,       /* -78 */
    (ULONG)_rb_setacttab,    /* -84 */
    (ULONG)_rb_getacttab,    /* -90 */
    (ULONG)_rb_setcollapsed, /* -96 */
    (ULONG)_rb_iscollapsed,  /* -102 */
    (ULONG)_rb_setitemattrs, /* -108 */
    (ULONG)_rb_getitemattrs, /* -114 */
    (ULONG)_rb_setattrs,     /* -120 */
    (ULONG)_rb_getattrs,     /* -126 */
    (ULONG)_rb_trigger,      /* -132 */
    (ULONG)_rb_getrect,      /* -138 */
    (ULONG)_rb_refresh,      /* -144 */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(rb, "ribbon.library", "ribbon 47.1 (Clean-Room)", 47)
