#include "wb_port.h"
#include "workbench/workbench.h"
#include "workbench_apps.h"

/* Clean-room workbench.library v47.10 (AppIcons, AppWindows, AppMenuItems, ARexx port) */

#define MAX_APPICONS 32
#define MAX_APPWINS  16
#define MAX_APPMENUS 16

static struct AppIcon *g_appicons[MAX_APPICONS];
static int g_appicon_cnt = 0;
static struct AppWindow *g_appwins[MAX_APPWINS];
static int g_appwin_cnt = 0;
static struct AppMenuItem *g_appmenus[MAX_APPMENUS];
static int g_appmenu_cnt = 0;

void workbench_lib_init(void) {
#ifdef PFS3_FREESTANDING
    if (!exec_find_name(&g_sysbase->PortList, "WORKBENCH")) {
        exec_create_sys_port("WORKBENCH", 0);
    }
#endif
}

struct AppIcon *AddAppIconA(ULONG id, ULONG userdata, const char *text, struct MsgPort *mp,
                            APTR lock, struct DiskObject *dob, const struct TagItem *tags) {
    (void)lock; (void)tags;
    if (g_appicon_cnt >= MAX_APPICONS) return NULL;
    struct AppIcon *ai = (struct AppIcon *)wb_zalloc(sizeof(struct AppIcon));
    if (!ai) return NULL;
    ai->ai_ID = id;
    ai->ai_UserData = userdata;
    ai->ai_MsgPort = mp;
    ai->ai_DiskObj = dob;
    if (text) {
        char *nc = (char *)wb_malloc(wb_strlen(text) + 1);
        wb_strcpy(nc, text);
        ai->ai_Node.ln_Name = nc;
    }
    ai->ai_X = 24;
    ai->ai_Y = (WORD)(280 + g_appicon_cnt * 64);
    g_appicons[g_appicon_cnt++] = ai;
    return ai;
}

BOOL RemoveAppIcon(struct AppIcon *ai) {
    if (!ai) return FALSE;
    for (int i = 0; i < g_appicon_cnt; i++) {
        if (g_appicons[i] == ai) {
            for (int j = i; j + 1 < g_appicon_cnt; j++) g_appicons[j] = g_appicons[j + 1];
            g_appicons[--g_appicon_cnt] = NULL;
            if (ai->ai_Node.ln_Name) wb_free(ai->ai_Node.ln_Name);
            wb_free(ai);
            return TRUE;
        }
    }
    return FALSE;
}

LONG wb_appicon_count(void) { return g_appicon_cnt; }
struct AppIcon *wb_appicon_get(int idx) { return (idx >= 0 && idx < g_appicon_cnt) ? g_appicons[idx] : NULL; }

struct AppWindow *AddAppWindowA(ULONG id, ULONG ud, struct Window *win, struct MsgPort *mp, const struct TagItem *tags) {
    (void)tags;
    if (g_appwin_cnt >= MAX_APPWINS) return NULL;
    struct AppWindow *aw = (struct AppWindow *)wb_zalloc(sizeof(struct AppWindow));
    aw->aw_ID = id; aw->aw_UserData = ud; aw->aw_Window = win; aw->aw_MsgPort = mp;
    g_appwins[g_appwin_cnt++] = aw;
    return aw;
}
BOOL RemoveAppWindow(struct AppWindow *aw) {
    for (int i = 0; i < g_appwin_cnt; i++) {
        if (g_appwins[i] == aw) {
            for (int j = i; j + 1 < g_appwin_cnt; j++) g_appwins[j] = g_appwins[j + 1];
            g_appwins[--g_appwin_cnt] = NULL; wb_free(aw); return TRUE;
        }
    }
    return FALSE;
}

struct AppMenuItem *AddAppMenuItemA(ULONG id, ULONG ud, const char *text, struct MsgPort *mp, const struct TagItem *tags) {
    (void)tags;
    if (g_appmenu_cnt >= MAX_APPMENUS) return NULL;
    struct AppMenuItem *am = (struct AppMenuItem *)wb_zalloc(sizeof(struct AppMenuItem));
    am->am_ID = id; am->am_UserData = ud; am->am_MsgPort = mp;
    if (text) wb_strncpy(am->am_Text, text, sizeof(am->am_Text) - 1);
    g_appmenus[g_appmenu_cnt++] = am;
    return am;
}
BOOL RemoveAppMenuItem(struct AppMenuItem *am) {
    for (int i = 0; i < g_appmenu_cnt; i++) {
        if (g_appmenus[i] == am) {
            for (int j = i; j + 1 < g_appmenu_cnt; j++) g_appmenus[j] = g_appmenus[j + 1];
            g_appmenus[--g_appmenu_cnt] = NULL; wb_free(am); return TRUE;
        }
    }
    return FALSE;
}
LONG wb_appmenu_count(void) { return g_appmenu_cnt; }
struct AppMenuItem *wb_appmenu_get(int idx) { return (idx >= 0 && idx < g_appmenu_cnt) ? g_appmenus[idx] : NULL; }

BOOL OpenWorkbenchObjectA(const char *name, const struct TagItem *tags) {
    (void)tags;
#ifdef PFS3_FREESTANDING
    if (!name) return FALSE;
    fs_stat_t st;
    if (vfs_stat(name, &st) == 0 && (st.mode & FS_MODE_IFDIR)) wb_desktop_open_drawer(name);
    else wb_desktop_open_file(name);
    return TRUE;
#else
    (void)name; return FALSE;
#endif
}
static struct List *wb_make_empty_str_list(void) {
    struct List *l = (struct List *)wb_zalloc(sizeof(struct List));
    if (!l) return NULL;
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
    return l;
}

static void wb_free_str_list(struct List *l) {
    if (!l) return;
    struct Node *n = l->lh_Head;
    while (n && n->ln_Succ) {
        struct Node *nx = n->ln_Succ;
        if (n->ln_Name) wb_free(n->ln_Name);
        wb_free(n);
        n = nx;
    }
    wb_free(l);
}

static void wb_add_str_node(struct List *l, const char *s) {
    if (!l || !s) return;
    struct Node *n = (struct Node *)wb_zalloc(sizeof(struct Node));
    if (!n) return;
    size_t len = wb_strlen(s);
    char *copy = (char *)wb_malloc(len + 1);
    if (!copy) { wb_free(n); return; }
    wb_strcpy(copy, s);
    n->ln_Name = copy;
    struct Node *tail = (struct Node *)&l->lh_Tail;
    n->ln_Succ = tail;
    n->ln_Pred = l->lh_TailPred;
    l->lh_TailPred->ln_Succ = n;
    l->lh_TailPred = n;
}

#define MAX_WB_HIDDEN_DEVS 16
static char g_wb_hidden_devs[MAX_WB_HIDDEN_DEVS][48];
static APTR g_wb_copy_hook = NULL;
static APTR g_wb_delete_hook = NULL;

extern BOOL wb_desktop_is_drawer_open(const char *path);
extern BOOL wb_desktop_close_drawer(const char *path);
extern int  wb_desktop_get_open_drawers(char out[][160], int max_cnt);

BOOL CloseWorkbenchObjectA(const char *name, const struct TagItem *tags) {
    (void)tags;
#ifdef PFS3_FREESTANDING
    if (!name || !name[0]) return FALSE;
    return wb_desktop_close_drawer(name);
#else
    (void)name; return TRUE;
#endif
}

void UpdateWorkbench(const char *name, APTR lock, LONG action) {
    (void)name; (void)lock; (void)action;
#ifdef PFS3_FREESTANDING
    wb_desktop_redraw_all();
#endif
}

LONG wb_appwin_count(void) { return g_appwin_cnt; }
struct AppWindow *wb_appwin_get(int idx) { return (idx >= 0 && idx < g_appwin_cnt) ? g_appwins[idx] : NULL; }

static ULONG g_wb_def_stack = 4096U;

BOOL WBInfo(BPTR lock, const char *name, struct Screen *screen) {
    (void)lock;
    if (!name || !name[0]) return FALSE;
    char body[320];
    ULONG st_sz = g_wb_def_stack;
    struct DiskObject *dob = GetDiskObject(name);
    if (dob && dob->do_StackSize) st_sz = dob->do_StackSize;
    wb_snprintf(body, sizeof(body), "Object: %s\nType: %s | Stack: %u bytes",
                name, dob ? (dob->do_Type == 2 ? "Drawer" : (dob->do_Type == 1 ? "Disk" : "Tool/Project")) : "File",
                (unsigned)st_sz);
    if (dob) FreeDiskObject(dob);
    struct EasyStruct es;
    es.es_StructSize = sizeof(es);
    es.es_Flags = 0;
    es.es_Title = (STRPTR)"Icon Information";
    es.es_TextFormat = (STRPTR)body;
    es.es_GadgetFormat = (STRPTR)"OK";
    (void)EasyRequestArgs(screen ? screen->FirstWindow : NULL, &es, NULL, NULL);
    return TRUE;
}

BOOL WorkbenchControlA(const char *name, const struct TagItem *tags) {
    if (!tags) return FALSE;
    struct TagItem *p = (struct TagItem *)tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        if (ti->ti_Tag == WBCTRLA_IsOpen && ti->ti_Data) {
#ifdef PFS3_FREESTANDING
            *(ULONG *)(uintptr_t)ti->ti_Data = (name && wb_desktop_is_drawer_open(name)) ? 1U : 0U;
#else
            *(ULONG *)(uintptr_t)ti->ti_Data = 0U;
#endif
        } else if (ti->ti_Tag == WBCTRLA_GetDefaultStackSize && ti->ti_Data) {
            *(ULONG *)(uintptr_t)ti->ti_Data = g_wb_def_stack;
        } else if (ti->ti_Tag == WBCTRLA_SetDefaultStackSize && ti->ti_Data) {
            g_wb_def_stack = (ULONG)ti->ti_Data;
        } else if (ti->ti_Tag == WBCTRLA_GetOpenDrawerList && ti->ti_Data) {
            struct List *l = wb_make_empty_str_list();
#ifdef PFS3_FREESTANDING
            char paths[12][160];
            int n = wb_desktop_get_open_drawers(paths, 12);
            for (int i = 0; i < n; i++) wb_add_str_node(l, paths[i]);
#endif
            *(struct List **)(uintptr_t)ti->ti_Data = l;
        } else if (ti->ti_Tag == WBCTRLA_FreeOpenDrawerList) {
            wb_free_str_list((struct List *)(uintptr_t)ti->ti_Data);
        } else if (ti->ti_Tag == WBCTRLA_GetSelectedIconList && ti->ti_Data) {
            *(struct List **)(uintptr_t)ti->ti_Data = wb_make_empty_str_list();
        } else if (ti->ti_Tag == WBCTRLA_FreeSelectedIconList) {
            wb_free_str_list((struct List *)(uintptr_t)ti->ti_Data);
        } else if (ti->ti_Tag == WBCTRLA_GetProgramList && ti->ti_Data) {
            *(struct List **)(uintptr_t)ti->ti_Data = wb_make_empty_str_list();
        } else if (ti->ti_Tag == WBCTRLA_FreeProgramList) {
            wb_free_str_list((struct List *)(uintptr_t)ti->ti_Data);
        } else if (ti->ti_Tag == WBCTRLA_GetHiddenDeviceList && ti->ti_Data) {
            struct List *l = wb_make_empty_str_list();
            for (int i = 0; i < MAX_WB_HIDDEN_DEVS; i++) {
                if (g_wb_hidden_devs[i][0]) wb_add_str_node(l, g_wb_hidden_devs[i]);
            }
            *(struct List **)(uintptr_t)ti->ti_Data = l;
        } else if (ti->ti_Tag == WBCTRLA_FreeHiddenDeviceList) {
            wb_free_str_list((struct List *)(uintptr_t)ti->ti_Data);
        } else if (ti->ti_Tag == WBCTRLA_AddHiddenDeviceName && ti->ti_Data) {
            const char *dn = (const char *)(uintptr_t)ti->ti_Data;
            for (int i = 0; i < MAX_WB_HIDDEN_DEVS; i++) {
                if (!g_wb_hidden_devs[i][0]) {
                    wb_strncpy(g_wb_hidden_devs[i], dn, sizeof(g_wb_hidden_devs[i]) - 1);
                    break;
                }
            }
        } else if (ti->ti_Tag == WBCTRLA_RemoveHiddenDeviceName && ti->ti_Data) {
            const char *dn = (const char *)(uintptr_t)ti->ti_Data;
            for (int i = 0; i < MAX_WB_HIDDEN_DEVS; i++) {
                if (g_wb_hidden_devs[i][0] && wb_stricmp(g_wb_hidden_devs[i], dn) == 0) {
                    g_wb_hidden_devs[i][0] = '\0';
                }
            }
        } else if (ti->ti_Tag == WBCTRLA_GetCopyHook && ti->ti_Data) {
            *(APTR *)(uintptr_t)ti->ti_Data = g_wb_copy_hook;
        } else if (ti->ti_Tag == WBCTRLA_SetCopyHook) {
            g_wb_copy_hook = (APTR)(uintptr_t)ti->ti_Data;
        } else if (ti->ti_Tag == WBCTRLA_GetDeleteHook && ti->ti_Data) {
            *(APTR *)(uintptr_t)ti->ti_Data = g_wb_delete_hook;
        } else if (ti->ti_Tag == WBCTRLA_SetDeleteHook) {
            g_wb_delete_hook = (APTR)(uintptr_t)ti->ti_Data;
        }
    }
    return TRUE;
}

static char g_wb_selected_obj[160] = "";
BOOL ChangeWorkbenchSelectionA(const char *name, struct Hook *hook, const struct TagItem *tags) {
    (void)tags;
    if (name && name[0]) {
        wb_strncpy(g_wb_selected_obj, name, sizeof(g_wb_selected_obj) - 1);
        g_wb_selected_obj[sizeof(g_wb_selected_obj) - 1] = '\0';
    } else {
        g_wb_selected_obj[0] = '\0';
    }
    if (hook && hook->h_Entry) {
        extern ULONG CallHookPkt(struct Hook *h, APTR obj, APTR msg);
        (void)CallHookPkt(hook, (APTR)g_wb_selected_obj, (APTR)tags);
    }
    return TRUE;
}

BOOL MakeWorkbenchObjectVisibleA(const char *name, const struct TagItem *tags) {
    (void)tags;
    if (!name || !name[0]) return FALSE;
#ifdef PFS3_FREESTANDING
    if (!wb_desktop_is_drawer_open(name)) {
        wb_desktop_open_drawer(name);
    }
    wb_desktop_redraw_all();
#endif
    return TRUE;
}

ULONG WhichWorkbenchObjectA(struct Window *window, LONG x, LONG y, const struct TagItem *tags) {
    (void)window;
    for (int i = 0; i < g_appicon_cnt; i++) {
        struct AppIcon *ai = g_appicons[i];
        if (!ai) continue;
        if (x >= ai->ai_X && x < ai->ai_X + 64 && y >= ai->ai_Y && y < ai->ai_Y + 48) {
            if (tags) {
                const struct TagItem *t = tags;
                for (int g = 0; g < 16 && t->ti_Tag != TAG_DONE; g++, t++) {
                    if (t->ti_Tag == (TAG_USER + 0x0A000011U) && t->ti_Data) { /* WBOBJA_Name */
                        wb_strncpy((char *)(uintptr_t)t->ti_Data, ai->ai_Node.ln_Name ? ai->ai_Node.ln_Name : "", 63);
                    }
                }
            }
            return 2U; /* WBO_ICON */
        }
    }
    return 0U; /* WBO_NONE */
}

BOOL wb_notify_appicon_click(struct AppIcon *ai) {
#ifdef PFS3_FREESTANDING
    if (!ai || !ai->ai_MsgPort) return FALSE;
    struct AppMessage *am = (struct AppMessage *)exec_alloc_mem((ULONG)sizeof(struct AppMessage), MEMF_PUBLIC | MEMF_CLEAR);
    if (!am) return FALSE;
    am->am_Message.mn_Node.ln_Type = NT_MESSAGE;
    am->am_Message.mn_Length = (UWORD)sizeof(struct AppMessage);
    am->am_Type = 8U; /* AMTYPE_APPICON */
    am->am_UserData = ai->ai_UserData;
    am->am_ID = ai->ai_ID;
    am->am_NumArgs = 0;
    am->am_Version = 1U;
    am->am_MouseX = ai->ai_X;
    am->am_MouseY = ai->ai_Y;
    exec_put_msg(ai->ai_MsgPort, &am->am_Message);
    return TRUE;
#else
    (void)ai;
    return FALSE;
#endif
}
