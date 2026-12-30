/* Clean-room popupmenu.library v10.8 (on-disk Amiga Hunk shared library).
 * LVOs: -30 PM_MakeMenuA, -36 PM_MakeItemA, -42 PM_FreePopupMenu,
 *       -48 PM_OpenPopupMenuA, -54 PM_FindItem, -60 PM_ItemAddress,
 *       -66 PM_GetItemAttrsA, -72 PM_SetItemAttrsA, -78 PM_ExFilterIMsgA,
 *       -84 PM_InsertMenuItemA, -90 PM_RemoveMenuItem, -96 PM_AbortHook.
 */
#include "aminet_lib_common.h"

#define PM_TAG_BASE    (TAG_USER + 0x504D0000U)
#define PM_Item        (PM_TAG_BASE + 1U)
#define PM_Title       (PM_TAG_BASE + 2U)
#define PM_UserData    (PM_TAG_BASE + 3U)
#define PM_ID          (PM_TAG_BASE + 4U)
#define PM_Sub         (PM_TAG_BASE + 5U)
#define PM_Checkit     (PM_TAG_BASE + 6U)
#define PM_Checked     (PM_TAG_BASE + 7U)
#define PM_Disabled    (PM_TAG_BASE + 8U)

typedef struct pm_item {
    struct pm_item *next;
    struct pm_item *sub;
    ULONG id;
    ULONG userdata;
    ULONG flags;
    char  title[64];
} pm_item_t;

struct Library *pm_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version  = 10;
    lib->lib_Revision = 8;
    return lib;
}

pm_item_t *c_PM_MakeItemA(const struct TagItem *tags) {
    pm_item_t *it = (pm_item_t *)am_AllocMem(sizeof(*it), MEMF_PUBLIC | MEMF_CLEAR);
    if (!it) return NULL;
    const char *t = (const char *)(uintptr_t)am_tag_get(tags, PM_Title, 0);
    if (t) am_strncpy(it->title, t, sizeof(it->title));
    it->id = am_tag_get(tags, PM_ID, 0);
    it->userdata = am_tag_get(tags, PM_UserData, 0);
    it->sub = (pm_item_t *)(uintptr_t)am_tag_get(tags, PM_Sub, 0);
    if (am_tag_get(tags, PM_Checkit, 0)) it->flags |= 1U;
    if (am_tag_get(tags, PM_Checked, 0)) it->flags |= 2U;
    if (am_tag_get(tags, PM_Disabled, 0)) it->flags |= 4U;
    return it;
}

pm_item_t *c_PM_MakeMenuA(const struct TagItem *tags) {
    pm_item_t *head = NULL, *tail = NULL;
    const struct TagItem *t = tags;
    int guard = 0;
    while (t && guard++ < 256) {
        if (t->ti_Tag == TAG_DONE) break;
        if (t->ti_Tag == TAG_IGNORE) { t++; continue; }
        if (t->ti_Tag == TAG_SKIP) { t += (LONG)t->ti_Data + 1; continue; }
        if (t->ti_Tag == TAG_MORE) { t = (const struct TagItem *)(uintptr_t)t->ti_Data; continue; }
        if (t->ti_Tag == PM_Item && t->ti_Data) {
            pm_item_t *it = (pm_item_t *)(uintptr_t)t->ti_Data;
            it->next = NULL;
            if (!head) head = it;
            else tail->next = it;
            tail = it;
        }
        t++;
    }
    return head;
}

void c_PM_FreePopupMenu(pm_item_t *menu) {
    while (menu) {
        pm_item_t *nx = menu->next;
        if (menu->sub) c_PM_FreePopupMenu(menu->sub);
        am_FreeMem(menu, sizeof(*menu));
        menu = nx;
    }
}

#define PM_Initial     (PM_TAG_BASE + 9U)

static APTR g_pm_abort_hook = NULL;

ULONG c_PM_OpenPopupMenuA(APTR win, const struct TagItem *tags) {
    (void)win;
    if (!tags) return 0;
    pm_item_t *menu = (pm_item_t *)(uintptr_t)am_tag_get(tags, PM_Item, 0);
    ULONG init_id = am_tag_get(tags, PM_Initial, 0);
    if (menu) {
        if (init_id) {
            pm_item_t *it = menu;
            while (it) {
                if (it->id == init_id) return it->userdata ? it->userdata : it->id;
                it = it->next;
            }
        }
        return menu->userdata ? menu->userdata : menu->id;
    }
    return am_tag_get(tags, PM_UserData, 0);
}

pm_item_t *c_PM_FindItem(pm_item_t *menu, ULONG id) {
    for (pm_item_t *it = menu; it; it = it->next) {
        if (it->id == id) return it;
        if (it->sub) {
            pm_item_t *f = c_PM_FindItem(it->sub, id);
            if (f) return f;
        }
    }
    return NULL;
}

pm_item_t *c_PM_ItemAddress(pm_item_t *menu, ULONG idx) {
    ULONG i = 0;
    for (pm_item_t *it = menu; it; it = it->next, i++) {
        if (i == idx) return it;
    }
    return NULL;
}

ULONG c_PM_GetItemAttrsA(pm_item_t *it, const struct TagItem *tags) {
    if (!it || !tags) return 0;
    ULONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        if (!t->ti_Data) continue;
        ULONG *out = (ULONG *)(uintptr_t)t->ti_Data;
        if (t->ti_Tag == PM_ID) { *out = it->id; cnt++; }
        else if (t->ti_Tag == PM_UserData) { *out = it->userdata; cnt++; }
        else if (t->ti_Tag == PM_Title) { *out = (ULONG)(uintptr_t)it->title; cnt++; }
        else if (t->ti_Tag == PM_Checked) { *out = (it->flags & 2U) ? 1U : 0U; cnt++; }
        else if (t->ti_Tag == PM_Disabled) { *out = (it->flags & 4U) ? 1U : 0U; cnt++; }
    }
    return cnt;
}

ULONG c_PM_SetItemAttrsA(pm_item_t *it, const struct TagItem *tags) {
    if (!it || !tags) return 0;
    ULONG cnt = 0;
    for (const struct TagItem *t = tags; t->ti_Tag != TAG_DONE && cnt < 32; t++) {
        if (t->ti_Tag == PM_ID) { it->id = t->ti_Data; cnt++; }
        else if (t->ti_Tag == PM_UserData) { it->userdata = t->ti_Data; cnt++; }
        else if (t->ti_Tag == PM_Title && t->ti_Data) { am_strncpy(it->title, (const char *)(uintptr_t)t->ti_Data, sizeof(it->title)); cnt++; }
        else if (t->ti_Tag == PM_Checked) { if (t->ti_Data) it->flags |= 2U; else it->flags &= ~2U; cnt++; }
        else if (t->ti_Tag == PM_Disabled) { if (t->ti_Data) it->flags |= 4U; else it->flags &= ~4U; cnt++; }
    }
    return cnt;
}

APTR c_PM_ExFilterIMsgA(APTR win, APTR menu, APTR imsg, const struct TagItem *tags) {
    (void)win; (void)menu; (void)tags;
    return imsg;
}

BOOL c_PM_InsertMenuItemA(pm_item_t *after, pm_item_t *newit) {
    if (!after || !newit) return FALSE;
    newit->next = after->next;
    after->next = newit;
    return TRUE;
}

BOOL c_PM_RemoveMenuItem(pm_item_t *menu, pm_item_t *rem) {
    if (!menu || !rem) return FALSE;
    for (pm_item_t *it = menu; it; it = it->next) {
        if (it->next == rem) { it->next = rem->next; rem->next = NULL; return TRUE; }
    }
    return FALSE;
}

void c_PM_AbortHook(APTR hook) { g_pm_abort_hook = hook; }
APTR pm_get_abort_hook(void) { return g_pm_abort_hook; }

BOOL c_PM_ItemChecked(pm_item_t *menu, ULONG id) {
    pm_item_t *it = c_PM_FindItem(menu, id);
    return (it && (it->flags & 2U)) ? TRUE : FALSE;
}

LONG c_PM_AlterState(pm_item_t *menu, const ULONG *idlist, ULONG action) {
    if (!menu || !idlist) return 0;
    LONG changed = 0;
    for (int i = 0; i < 64 && idlist[i] != 0; i++) {
        pm_item_t *it = c_PM_FindItem(menu, idlist[i]);
        if (!it) continue;
        if (action == 1UL) it->flags |= 4U;       /* disable */
        else if (action == 2UL) it->flags &= ~4U; /* enable */
        else if (action == 3UL) it->flags |= 2U;  /* check */
        else if (action == 4UL) it->flags &= ~2U; /* uncheck */
        changed++;
    }
    return changed;
}

ULONG *c_PM_ExLstA(const ULONG *tags) {
    if (!tags) return NULL;
    int n = 0;
    while (n < 64 && tags[n] != 0) n++;
    ULONG *lst = (ULONG *)am_AllocMem((ULONG)(n + 2) * 4U, MEMF_PUBLIC | MEMF_CLEAR);
    if (!lst) return NULL;
    lst[0] = (ULONG)(n + 2) * 4U;
    for (int i = 0; i < n; i++) lst[i + 1] = tags[i];
    lst[n + 1] = 0;
    return lst + 1;
}

ULONG c_PM_GetVersion(void) { return (10U << 16) | 8U; }

BOOL c_PM_ReloadPrefs(void) {
    struct Library *dos = am_OpenLibrary("dos.library", 36);
    if (!dos) return TRUE;
    BPTR fh = am_dos_Open(dos, "ENV:PopupMenu.prefs", 1005);
    if (fh) am_dos_Close(dos, fh);
    am_CloseLibrary(dos);
    return TRUE;
}

LONG c_PM_LayoutMenuA(APTR win, pm_item_t *menu, const struct TagItem *tags) {
    (void)win; (void)tags;
    LONG count = 0;
    for (pm_item_t *it = menu; it; it = it->next) count++;
    return count;
}

void c_PM_FreeIDList(ULONG *list) {
    if (!list) return;
    ULONG *base = list - 1;
    if (base[0] >= 8 && base[0] <= 4096) am_FreeMem(base, base[0]);
}

AMINET_LIB_BASE_STUBS(pm, pm_init)
LVO_FN1(_pm_makemenu, c_PM_MakeMenuA,       "%a1")
LVO_FN1(_pm_makeitem, c_PM_MakeItemA,       "%a1")
LVO_FN1(_pm_free,     c_PM_FreePopupMenu,   "%a1")
LVO_FN2(_pm_open,     c_PM_OpenPopupMenuA,  "%a1", "%a2")
LVO_FN2(_pm_find,     c_PM_FindItem,        "%a1", "%d1")
LVO_FN2(_pm_addr,     c_PM_ItemAddress,     "%a1", "%d1")
LVO_FN2(_pm_getattrs, c_PM_GetItemAttrsA,   "%a1", "%a2")
LVO_FN2(_pm_setattrs, c_PM_SetItemAttrsA,   "%a1", "%a2")
LVO_FN4(_pm_filter,   c_PM_ExFilterIMsgA,   "%a1", "%a2", "%a3", "%a0")
LVO_FN2(_pm_insert,   c_PM_InsertMenuItemA, "%a1", "%a2")
LVO_FN2(_pm_remove,   c_PM_RemoveMenuItem,  "%a1", "%a2")
LVO_FN1(_pm_abort,    c_PM_AbortHook,       "%a1")
LVO_FN2(_pm_checked,  c_PM_ItemChecked,     "%a1", "%d1")
LVO_FN3(_pm_alter,    c_PM_AlterState,      "%a1", "%a2", "%d1")
LVO_FN1(_pm_exlst,    c_PM_ExLstA,          "%a1")
LVO_FN0(_pm_getver,   c_PM_GetVersion)
LVO_FN0(_pm_reload,   c_PM_ReloadPrefs)
LVO_FN3(_pm_layout,   c_PM_LayoutMenuA,     "%a0", "%a1", "%a2")
LVO_FN1(_pm_freeid,   c_PM_FreeIDList,      "%a0")

static const ULONG g_pm_functable[] __attribute__((used, section(".text.romtag"))) = {
    (ULONG)_pm_open_entry, (ULONG)_pm_close_entry, (ULONG)_pm_expunge_entry, (ULONG)_pm_extfunc_entry,
    (ULONG)_pm_makemenu, /* -30 */
    (ULONG)_pm_makeitem, /* -36 */
    (ULONG)_pm_free,     /* -42 */
    (ULONG)_pm_open,     /* -48 */
    (ULONG)_pm_find,     /* -54 */
    (ULONG)_pm_addr,     /* -60 */
    (ULONG)_pm_getattrs, /* -66 */
    (ULONG)_pm_setattrs, /* -72 */
    (ULONG)_pm_filter,   /* -78 */
    (ULONG)_pm_insert,   /* -84 */
    (ULONG)_pm_remove,   /* -90 */
    (ULONG)_pm_abort,    /* -96 */
    (ULONG)_pm_checked,  /* -102 PM_ItemChecked */
    (ULONG)_pm_alter,    /* -108 PM_AlterState */
    (ULONG)_pm_exlst,    /* -114 PM_ExLstA */
    (ULONG)_pm_getver,   /* -120 PM_GetVersion */
    (ULONG)_pm_reload,   /* -126 PM_ReloadPrefs */
    (ULONG)_pm_layout,   /* -132 PM_LayoutMenuA */
    (ULONG)_pm_freeid,   /* -138 PM_FreeIDList */
    0xFFFFFFFFUL
};
AMINET_LIB_ROMTAG(pm, "popupmenu.library", "popupmenu 10.8 (Clean-Room)", 10)
