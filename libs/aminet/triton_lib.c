/* Clean-room triton.library v6.115 (on-disk Amiga Hunk shared library).
 * Exact public triton_lib.fd ABI (35 LVOs: -30..-234).
 * Backed by intuition.library + graphics.library using exact NDK_WA_DUMMY (TAG_USER + 99U).
 * 0 B ROM cost — staged into SYS:Libs/triton.library.
 */
#include "aminet_lib_common.h"

#define NDK_WA_DUMMY     (TAG_USER + 99U)
#define NDK_WA_Left      (NDK_WA_DUMMY + 1U)
#define NDK_WA_Top       (NDK_WA_DUMMY + 2U)
#define NDK_WA_Width     (NDK_WA_DUMMY + 3U)
#define NDK_WA_Height    (NDK_WA_DUMMY + 4U)
#define NDK_WA_IDCMP     (NDK_WA_DUMMY + 7U)
#define NDK_WA_Flags     (NDK_WA_DUMMY + 8U)
#define NDK_WA_Title        (NDK_WA_DUMMY + 0x0BU)
#define NDK_WA_DragBar      (NDK_WA_DUMMY + 0x1FU)
#define NDK_WA_DepthGadget  (NDK_WA_DUMMY + 0x20U)
#define NDK_WA_CloseGadget  (NDK_WA_DUMMY + 0x21U)
#define NDK_WA_Activate     (NDK_WA_DUMMY + 0x26U)
#define NDK_WA_SmartRefresh (NDK_WA_DUMMY + 0x2AU)

#define TRTG_PAT         TAG_USER
#define TRTG_OAT2        (TAG_USER + 0x80U)
#define TRWI_Title       (TRTG_PAT + 0x01U)
#define TRWI_Flags       (TRTG_PAT + 0x02U)
#define TRWI_ID          (TRTG_PAT + 0x0BU)
#define TRWI_Dimensions  (TRTG_PAT + 0x0CU)
#define TRAT_ID          (TRTG_OAT2 + 0x16U)
#define TRAT_Value       (TRTG_OAT2 + 0x18U)
#define TRAT_Text        (TRTG_OAT2 + 0x19U)
#define TRAT_Disabled    (TRTG_OAT2 + 0x1AU)
#define TRCA_Name        (TAG_USER + 1U)
#define TRCA_LongName    (TAG_USER + 2U)

#define TRMS_CLOSEWINDOW 1UL
#define TRMS_NEWVALUE    2UL
#define TRMS_ACTION      3UL
#define TRMS_KEYPRESSED  4UL

#define TR_MAX_ATTRS 32

struct TR_Dimensions {
    UWORD trd_Left;
    UWORD trd_Top;
    UWORD trd_Width;
    UWORD trd_Height;
    UWORD trd_Left2;
    UWORD trd_Top2;
    UWORD trd_Width2;
    UWORD trd_Height2;
    BOOL  trd_Zoomed;
};

#define TR_MAX_PROJECTS 16
#define TR_MAX_QUEUE    16
#define TR_MAX_CLASSES  16

struct TR_ClassSlot {
    ULONG tag;
    ULONG super_tag;
    ULONG (*disp)(APTR, ULONG, APTR);
    ULONG datasize;
};

struct TR_App {
    char  name[48];
    char  longname[64];
    ULONG last_error;
    struct MsgPort *port;
    struct TR_Project *projects[TR_MAX_PROJECTS];
    struct TR_Message *msg_queue[TR_MAX_QUEUE];
    ULONG mq_head, mq_tail;
    struct TR_ClassSlot classes[TR_MAX_CLASSES];
};

struct TR_AttrSlot {
    ULONG id;
    ULONG attr;
    ULONG val;
};

struct TR_Project {
    struct TR_App *trp_App;
    APTR  win;
    ULONG id;
    ULONG lock_cnt;
    ULONG win_locks;
    char  title[64];
    struct TR_AttrSlot attrs[TR_MAX_ATTRS];
};

struct TR_Message {
    struct TR_Project *trm_Project;
    ULONG trm_ID;
    ULONG trm_Class;
    ULONG trm_Data;
    ULONG trm_Code;
    ULONG trm_Qualifier;
    ULONG trm_Seconds;
    ULONG trm_Micros;
    struct TR_App *trm_App;
};

struct tr_EasyStruct {
    ULONG  es_StructSize;
    ULONG  es_Flags;
    STRPTR es_Title;
    STRPTR es_TextFormat;
    STRPTR es_GadgetFormat;
};

static struct Library *g_int = NULL;
static struct Library *g_gfx = NULL;

static void tr_set_busy(APTR win, BOOL busy) {
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int || !win) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    if (busy) {
        struct TagItem bt[2] = { { NDK_WA_DUMMY + 0x33U, TRUE }, { TAG_DONE, 0 } };
        r.a[0] = (ULONG)(uintptr_t)win;
        r.a[1] = (ULONG)(uintptr_t)bt;
        (void)__amiga_lvo_call(g_int, -816 /* SetWindowPointerA */, &r);
    } else {
        r.a[0] = (ULONG)(uintptr_t)win;
        (void)__amiga_lvo_call(g_int, -60 /* ClearPointer */, &r);
    }
}

struct Library *tr_init(struct Library *lib, APTR seg, struct Library *sysbase) {
    (void)seg;
    g_sysbase = sysbase;
    lib->lib_Version = 6;
    lib->lib_Revision = 115;
    g_int = am_OpenLibrary("intuition.library", 36);
    g_gfx = am_OpenLibrary("graphics.library", 36);
    return lib;
}

struct TR_App *c_TR_CreateApp(const struct TagItem *tags) {
    struct TR_App *app = (struct TR_App *)am_AllocMem(sizeof(*app), MEMF_PUBLIC | MEMF_CLEAR);
    if (!app) return NULL;
    CONST_STRPTR nm = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, TRCA_Name, (ULONG)(uintptr_t)"TritonApp");
    CONST_STRPTR lnm = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, TRCA_LongName, (ULONG)(uintptr_t)nm);
    am_strncpy(app->name, nm, sizeof(app->name));
    am_strncpy(app->longname, lnm, sizeof(app->longname));
    am_regs_t r; memset(&r, 0, sizeof(r));
    app->port = (struct MsgPort *)(uintptr_t)__amiga_lvo_call(g_sysbase, -666 /* CreateMsgPort */, &r);
    return app;
}

void c_TR_DeleteApp(struct TR_App *app) {
    if (!app) return;
    while (app->mq_head != app->mq_tail) {
        struct TR_Message *m = app->msg_queue[app->mq_head % TR_MAX_QUEUE];
        app->msg_queue[app->mq_head % TR_MAX_QUEUE] = NULL;
        app->mq_head++;
        if (m) am_FreeMem(m, sizeof(*m));
    }
    if (app->port) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)app->port;
        (void)__amiga_lvo_call(g_sysbase, -672 /* DeleteMsgPort */, &r);
    }
    am_FreeMem(app, sizeof(*app));
}

struct TR_Project *c_TR_OpenProject(struct TR_App *app, const struct TagItem *tags) {
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int) return NULL;
    struct TR_Project *p = (struct TR_Project *)am_AllocMem(sizeof(*p), MEMF_PUBLIC | MEMF_CLEAR);
    if (!p) return NULL;
    p->trp_App = app;
    p->id = am_tag_get(tags, TRWI_ID, 0);
    CONST_STRPTR title = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, TRWI_Title, (ULONG)(uintptr_t)(app ? app->name : "Triton"));
    am_strncpy(p->title, title, sizeof(p->title));
    ULONG l = 40, t = 40, w = 280, h = 120;
    struct TR_Dimensions *dm = (struct TR_Dimensions *)(uintptr_t)am_tag_get(tags, TRWI_Dimensions, 0);
    if (dm) {
        if (dm->trd_Width >= 64) w = dm->trd_Width;
        if (dm->trd_Height >= 40) h = dm->trd_Height;
        l = dm->trd_Left; t = dm->trd_Top;
    }
    struct TagItem wtags[] = {
        { NDK_WA_Left, l }, { NDK_WA_Top, t }, { NDK_WA_Width, w }, { NDK_WA_Height, h },
        { NDK_WA_Title, (ULONG)(uintptr_t)p->title },
        { NDK_WA_IDCMP, 0x00000200UL | 0x00000040UL | 0x00200000UL }, /* CLOSEWINDOW|GADGETUP|VANILLAKEY */
        { NDK_WA_CloseGadget, TRUE },
        { NDK_WA_DragBar, TRUE },
        { NDK_WA_DepthGadget, TRUE },
        { NDK_WA_Activate, FALSE },
        { TAG_DONE, 0 }
    };
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = 0; r.a[1] = (ULONG)(uintptr_t)wtags;
    p->win = (APTR)(uintptr_t)__amiga_lvo_call(g_int, -606 /* OpenWindowTagList */, &r);
    if (!p->win) {
        if (app) app->last_error = 2;
        am_FreeMem(p, sizeof(*p));
        return NULL;
    }
    if (app) {
        for (int i = 0; i < TR_MAX_PROJECTS; i++) {
            if (!app->projects[i]) { app->projects[i] = p; break; }
        }
    }
    return p;
}

void c_TR_CloseProject(struct TR_Project *p) {
    if (!p) return;
    if (p->trp_App) {
        for (int i = 0; i < TR_MAX_PROJECTS; i++) {
            if (p->trp_App->projects[i] == p) { p->trp_App->projects[i] = NULL; break; }
        }
    }
    if (p->win && g_int) {
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)p->win;
        (void)__amiga_lvo_call(g_int, -72 /* CloseWindow */, &r);
    }
    am_FreeMem(p, sizeof(*p));
}

LONG c_TR_FirstOccurance(ULONG ch, CONST_STRPTR str) {
    if (!str) return -1;
    char target = (char)(ch & 0xFFU);
    for (LONG i = 0; str[i]; i++) if (str[i] == target) return i;
    return -1;
}

LONG c_TR_NumOccurances(ULONG ch, CONST_STRPTR str) {
    if (!str) return 0;
    char target = (char)(ch & 0xFFU);
    LONG cnt = 0;
    for (LONG i = 0; str[i]; i++) if (str[i] == target) cnt++;
    return cnt;
}

CONST_STRPTR c_TR_GetErrorString(ULONG num) {
    switch (num) {
        case 0: return "No error";
        case 1: return "Out of memory";
        case 2: return "Could not open window";
        case 3: return "Could not lock screen";
        default: return "Triton error";
    }
}

void c_TR_SetAttribute(struct TR_Project *p, ULONG id, ULONG attr, ULONG val) {
    if (!p) return;
    int free_i = -1;
    for (int i = 0; i < TR_MAX_ATTRS; i++) {
        if (p->attrs[i].id == id && p->attrs[i].attr == attr) { p->attrs[i].val = val; return; }
        if (p->attrs[i].attr == 0 && free_i < 0) free_i = i;
    }
    if (free_i >= 0) { p->attrs[free_i].id = id; p->attrs[free_i].attr = attr; p->attrs[free_i].val = val; }
}

ULONG c_TR_GetAttribute(struct TR_Project *p, ULONG id, ULONG attr) {
    if (!p) return 0;
    for (int i = 0; i < TR_MAX_ATTRS; i++) {
        if (p->attrs[i].id == id && p->attrs[i].attr == attr) return p->attrs[i].val;
    }
    return 0;
}

void c_TR_LockProject(struct TR_Project *p) {
    if (!p) return;
    if (p->lock_cnt == 0 && p->win) tr_set_busy(p->win, TRUE);
    p->lock_cnt++;
}

void c_TR_UnlockProject(struct TR_Project *p) {
    if (!p || p->lock_cnt == 0) return;
    p->lock_cnt--;
    if (p->lock_cnt == 0 && p->win) tr_set_busy(p->win, FALSE);
}

ULONG c_TR_EasyRequest(struct TR_App *app, CONST_STRPTR body, CONST_STRPTR gads, const struct TagItem *tags) {
    (void)tags;
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int) return 0;
    struct tr_EasyStruct es;
    es.es_StructSize = sizeof(es);
    es.es_Flags = 0;
    es.es_Title = app ? app->longname : "Triton";
    es.es_TextFormat = (STRPTR)body;
    es.es_GadgetFormat = (STRPTR)gads;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)&es;
    return __amiga_lvo_call(g_int, -588 /* EasyRequestArgs */, &r);
}

ULONG c_TR_AutoRequest(struct TR_App *app, struct TR_Project *lockproj, const struct TagItem *tags) {
    CONST_STRPTR body = (CONST_STRPTR)(uintptr_t)am_tag_get(tags, TRAT_Text,
                        am_tag_get(tags, TRWI_Title, (ULONG)(uintptr_t)"Triton"));
    if (lockproj) c_TR_LockProject(lockproj);
    ULONG rc = c_TR_EasyRequest(app, body, "OK", tags);
    if (lockproj) c_TR_UnlockProject(lockproj);
    return rc;
}

struct TR_Message *c_TR_CreateMsg(struct TR_App *app) {
    struct TR_Message *m = (struct TR_Message *)am_AllocMem(sizeof(*m), MEMF_PUBLIC | MEMF_CLEAR);
    if (m) m->trm_App = app;
    return m;
}
struct TR_Message *c_TR_GetMsg(struct TR_App *app) {
    if (!app) return NULL;
    if (app->mq_head != app->mq_tail) {
        struct TR_Message *m = app->msg_queue[app->mq_head % TR_MAX_QUEUE];
        app->msg_queue[app->mq_head % TR_MAX_QUEUE] = NULL;
        app->mq_head++;
        return m;
    }
    for (int i = 0; i < TR_MAX_PROJECTS; i++) {
        struct TR_Project *p = app->projects[i];
        if (!p || !p->win) continue;
        APTR uport = *(APTR *)((UBYTE *)p->win + 86);
        if (!uport) continue;
        am_regs_t r; memset(&r, 0, sizeof(r));
        r.a[0] = (ULONG)(uintptr_t)uport;
        UBYTE *im = (UBYTE *)(uintptr_t)__amiga_lvo_call(g_sysbase, -372 /* GetMsg */, &r);
        if (!im) continue;
        ULONG icls = *(ULONG *)(im + 20);
        UWORD icod = *(UWORD *)(im + 24);
        UWORD iqua = *(UWORD *)(im + 26);
        APTR  iadr = *(APTR *)(im + 28);
        memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)im;
        (void)__amiga_lvo_call(g_sysbase, -378 /* ReplyMsg */, &r);
        struct TR_Message *tm = c_TR_CreateMsg(app);
        if (!tm) return NULL;
        tm->trm_Project = p;
        tm->trm_Code = icod;
        tm->trm_Qualifier = iqua;
        if (icls & 0x00000200UL) tm->trm_Class = TRMS_CLOSEWINDOW;
        else if (icls & 0x00000040UL) {
            tm->trm_Class = TRMS_ACTION;
            if (iadr) tm->trm_ID = *(UWORD *)((UBYTE *)iadr + 38);
        } else if (icls & 0x00200000UL) tm->trm_Class = TRMS_KEYPRESSED;
        else tm->trm_Class = icls;
        return tm;
    }
    return NULL;
}
void c_TR_ReplyMsg(struct TR_Message *m) { if (m) am_FreeMem(m, sizeof(*m)); }
ULONG c_TR_Wait(struct TR_App *app, ULONG bits) {
    if (app && app->mq_head != app->mq_tail) return bits;
    if (!bits) return 0;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.d[0] = bits;
    return __amiga_lvo_call(g_sysbase, -318 /* Wait */, &r);
}
void c_TR_CloseWindowSafely(APTR win) {
    if (!win || !g_int) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[0] = (ULONG)(uintptr_t)win;
    (void)__amiga_lvo_call(g_int, -72 /* CloseWindow */, &r);
}
ULONG c_TR_GetLastError(struct TR_App *app) { return app ? app->last_error : 0; }
APTR c_TR_LockScreen(struct TR_Project *p) {
    (void)p;
    if (!g_int) g_int = am_OpenLibrary("intuition.library", 36);
    if (!g_int) return NULL;
    am_regs_t r; memset(&r, 0, sizeof(r));
    return (APTR)(uintptr_t)__amiga_lvo_call(g_int, -510 /* LockPubScreen */, &r);
}
void c_TR_UnlockScreen(APTR scr) {
    if (!g_int || !scr) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)scr;
    (void)__amiga_lvo_call(g_int, -516 /* UnlockPubScreen */, &r);
}
APTR c_TR_ObtainWindow(struct TR_Project *p) {
    if (!p) return NULL;
    p->win_locks++;
    return p->win;
}
void c_TR_ReleaseWindow(struct TR_Project *p) {
    if (p && p->win_locks > 0) p->win_locks--;
}
ULONG c_TR_SendMessage(struct TR_Project *p, ULONG id, ULONG cls, APTR data) {
    if (!p || !p->trp_App) return 0;
    struct TR_App *app = p->trp_App;
    if ((app->mq_tail - app->mq_head) >= TR_MAX_QUEUE) return 0;
    struct TR_Message *m = c_TR_CreateMsg(app);
    if (!m) return 0;
    m->trm_Project = p;
    m->trm_ID = id;
    m->trm_Class = cls;
    m->trm_Data = (ULONG)(uintptr_t)data;
    app->msg_queue[app->mq_tail % TR_MAX_QUEUE] = m;
    app->mq_tail++;
    return 1;
}
ULONG c_TR_AddClass(struct TR_App *app, ULONG tag, ULONG super, APTR disp, ULONG datasize, const struct TagItem *tags) {
    (void)tags;
    if (!app || !tag || !disp) return 0;
    for (int i = 0; i < TR_MAX_CLASSES; i++) {
        if (!app->classes[i].tag || app->classes[i].tag == tag) {
            app->classes[i].tag = tag;
            app->classes[i].super_tag = super;
            app->classes[i].disp = (ULONG (*)(APTR, ULONG, APTR))disp;
            app->classes[i].datasize = datasize;
            return 1;
        }
    }
    return 0;
}
ULONG c_TR_DoMethodClass(APTR obj, ULONG msg_id, APTR data, APTR cl_ptr) {
    struct TR_ClassSlot *cl = (struct TR_ClassSlot *)cl_ptr;
    if (!cl || !cl->disp) return 0;
    return cl->disp(obj, msg_id, data);
}
ULONG c_TR_DoMethod(APTR obj, ULONG msg_id, APTR data) {
    if (!obj) return 0;
    struct TR_ClassSlot *cl = *(struct TR_ClassSlot **)obj;
    return c_TR_DoMethodClass(obj, msg_id, data, cl);
}
ULONG c_TR_GetPen(struct TR_Project *p, ULONG ptype, ULONG pdata) {
    (void)p;
    static const UBYTE k_tr_pens[8] = { 0, 2, 1, 3, 1, 2, 3, 0 };
    if (ptype == 0) return pdata & 7U;
    if (ptype == 1) return pdata;
    return k_tr_pens[pdata & 7U];
}
void c_TR_DrawFrame(struct TR_Project *p, APTR rp, LONG l, LONG t, LONG w, LONG h, ULONG type, ULONG inv) {
    (void)type;
    if (!g_gfx || !rp || w < 2 || h < 2) return;
    ULONG shine = c_TR_GetPen(p, 2, inv ? 2 : 1);
    ULONG shadow = c_TR_GetPen(p, 2, inv ? 1 : 2);
    am_regs_t r;
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = shine;
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)l; r.d[1] = (ULONG)(t + h - 1);
    (void)__amiga_lvo_call(g_gfx, -240 /* Move */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)l; r.d[1] = (ULONG)t;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)(l + w - 1); r.d[1] = (ULONG)t;
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = shadow;
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)(l + w - 1); r.d[1] = (ULONG)(t + h - 1);
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = (ULONG)l; r.d[1] = (ULONG)(t + h - 1);
    (void)__amiga_lvo_call(g_gfx, -246 /* Draw */, &r);
}
void c_TR_AreaFill(struct TR_Project *p, APTR rp, LONG l, LONG t, LONG rgt, LONG bot, ULONG type, APTR dummy) {
    (void)dummy;
    if (!g_gfx || !rp) return;
    am_regs_t r;
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = c_TR_GetPen(p, 2, type);
    (void)__amiga_lvo_call(g_gfx, -342 /* SetAPen */, &r);
    memset(&r, 0, sizeof(r)); r.a[1] = (ULONG)(uintptr_t)rp;
    r.d[0] = (ULONG)l; r.d[1] = (ULONG)t; r.d[2] = (ULONG)rgt; r.d[3] = (ULONG)bot;
    (void)__amiga_lvo_call(g_gfx, -306 /* RectFill */, &r);
}
ULONG c_TR_FrameBorderWidth(struct TR_Project *p, ULONG type) { (void)p; (void)type; return 2; }
ULONG c_TR_FrameBorderHeight(struct TR_Project *p, ULONG type) { (void)p; (void)type; return 2; }
ULONG c_TR_TextWidth(struct TR_Project *p, CONST_STRPTR txt, ULONG flags) {
    (void)p; (void)flags; return txt ? (am_strlen(txt) * 8U) : 0;
}
ULONG c_TR_TextHeight(struct TR_Project *p, CONST_STRPTR txt, ULONG flags) {
    (void)p; (void)txt; (void)flags; return 8;
}
void c_TR_PrintText(struct TR_Project *p, APTR rp, CONST_STRPTR txt, ULONG x, ULONG y, ULONG w, ULONG flags) {
    (void)p; (void)w; (void)flags;
    if (!g_gfx || !rp || !txt) return;
    am_regs_t r; memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.d[0] = x; r.d[1] = y;
    (void)__amiga_lvo_call(g_gfx, -240 /* Move */, &r);
    memset(&r, 0, sizeof(r));
    r.a[1] = (ULONG)(uintptr_t)rp; r.a[0] = (ULONG)(uintptr_t)txt; r.d[0] = am_strlen(txt);
    (void)__amiga_lvo_call(g_gfx, -60 /* Text */, &r);
}

AMINET_LIB_BASE_STUBS(tr, tr_init)
LVO_FN2(lvo_tr_openp,   c_TR_OpenProject,       "%a1", "%a0")
LVO_FN1(lvo_tr_closep,  c_TR_CloseProject,      "%a0")
LVO_FN2(lvo_tr_first,   c_TR_FirstOccurance,    "%d0", "%a0")
LVO_FN2(lvo_tr_num,     c_TR_NumOccurances,     "%d0", "%a0")
LVO_FN1(lvo_tr_errstr,  c_TR_GetErrorString,    "%d0")
LVO_FN4(lvo_tr_seta,    c_TR_SetAttribute,      "%a0", "%d0", "%d1", "%d2")
LVO_FN3(lvo_tr_geta,    c_TR_GetAttribute,      "%a0", "%d0", "%d1")
LVO_FN1(lvo_tr_lockp,   c_TR_LockProject,       "%a0")
LVO_FN1(lvo_tr_unlockp, c_TR_UnlockProject,     "%a0")
LVO_FN3(lvo_tr_autoreq, c_TR_AutoRequest,       "%a1", "%a0", "%a2")
LVO_FN4(lvo_tr_easy,    c_TR_EasyRequest,       "%a1", "%a2", "%a3", "%a0")
LVO_FN1(lvo_tr_capp,    c_TR_CreateApp,         "%a1")
LVO_FN1(lvo_tr_dapp,    c_TR_DeleteApp,         "%a1")
LVO_FN1(lvo_tr_gmsg,    c_TR_GetMsg,            "%a1")
LVO_FN1(lvo_tr_rmsg,    c_TR_ReplyMsg,          "%a1")
LVO_FN2(lvo_tr_wait,    c_TR_Wait,              "%a1", "%d0")
LVO_FN1(lvo_tr_cwsafe,  c_TR_CloseWindowSafely, "%a0")
LVO_FN1(lvo_tr_lasterr, c_TR_GetLastError,      "%a1")
LVO_FN1(lvo_tr_lockscr, c_TR_LockScreen,        "%a0")
LVO_FN1(lvo_tr_unlkscr, c_TR_UnlockScreen,      "%a0")
LVO_FN1(lvo_tr_obtwin,  c_TR_ObtainWindow,      "%a0")
LVO_FN1(lvo_tr_relwin,  c_TR_ReleaseWindow,     "%a0")
LVO_FN4(lvo_tr_sendmsg, c_TR_SendMessage,       "%a0", "%d0", "%d1", "%a1")
LVO_FN6(lvo_tr_addcls,  c_TR_AddClass,          "%a1", "%d0", "%d1", "%a2", "%d2", "%a0")
LVO_FN8(lvo_tr_drawfr,  c_TR_DrawFrame,         "%a0", "%a1", "%d1", "%d2", "%d3", "%d4", "%d0", "%d5")
LVO_FN2(lvo_tr_fbw,     c_TR_FrameBorderWidth,  "%a0", "%d0")
LVO_FN2(lvo_tr_fbh,     c_TR_FrameBorderHeight, "%a0", "%d0")
LVO_FN3(lvo_tr_tw,      c_TR_TextWidth,         "%a0", "%a2", "%d0")
LVO_FN3(lvo_tr_th,      c_TR_TextHeight,        "%a0", "%a2", "%d0")
LVO_FN7(lvo_tr_ptxt,    c_TR_PrintText,         "%a0", "%a1", "%a2", "%d1", "%d2", "%d3", "%d0")
LVO_FN3(lvo_tr_gpen,    c_TR_GetPen,            "%a0", "%d0", "%d1")
LVO_FN3(lvo_tr_dometh,  c_TR_DoMethod,          "%a0", "%d0", "%a1")
LVO_FN4(lvo_tr_domethc, c_TR_DoMethodClass,     "%a0", "%d0", "%a1", "%a2")
LVO_FN8(lvo_tr_afill,   c_TR_AreaFill,          "%a0", "%a1", "%d0", "%d1", "%d2", "%d3", "%d4", "%a2")
LVO_FN1(lvo_tr_cmsg,    c_TR_CreateMsg,         "%a1")

static const APTR g_tr_functable[] = {
    (APTR)_tr_open_entry,
    (APTR)_tr_close_entry,
    (APTR)_tr_expunge_entry,
    (APTR)_tr_extfunc_entry,
    (APTR)lvo_tr_openp,   /* -30 */
    (APTR)lvo_tr_closep,  /* -36 */
    (APTR)lvo_tr_first,   /* -42 */
    (APTR)lvo_tr_num,     /* -48 */
    (APTR)lvo_tr_errstr,  /* -54 */
    (APTR)lvo_tr_seta,    /* -60 */
    (APTR)lvo_tr_geta,    /* -66 */
    (APTR)lvo_tr_lockp,   /* -72 TR_LockProject */
    (APTR)lvo_tr_unlockp, /* -78 TR_UnlockProject */
    (APTR)lvo_tr_autoreq, /* -84 TR_AutoRequest */
    (APTR)lvo_tr_easy,    /* -90 TR_EasyRequest */
    (APTR)lvo_tr_capp,    /* -96 */
    (APTR)lvo_tr_dapp,    /* -102 */
    (APTR)lvo_tr_gmsg,    /* -108 */
    (APTR)lvo_tr_rmsg,    /* -114 */
    (APTR)lvo_tr_wait,    /* -120 */
    (APTR)lvo_tr_cwsafe,  /* -126 */
    (APTR)lvo_tr_lasterr, /* -132 */
    (APTR)lvo_tr_lockscr, /* -138 TR_LockScreen */
    (APTR)lvo_tr_unlkscr, /* -144 TR_UnlockScreen */
    (APTR)lvo_tr_obtwin,  /* -150 */
    (APTR)lvo_tr_relwin,  /* -156 */
    (APTR)lvo_tr_sendmsg, /* -162 TR_SendMessage */
    (APTR)lvo_tr_addcls,  /* -168 TR_AddClass */
    (APTR)lvo_tr_drawfr,  /* -174 TR_DrawFrame */
    (APTR)lvo_tr_fbw,     /* -180 */
    (APTR)lvo_tr_fbh,     /* -186 */
    (APTR)lvo_tr_tw,      /* -192 */
    (APTR)lvo_tr_th,      /* -198 */
    (APTR)lvo_tr_ptxt,    /* -204 */
    (APTR)lvo_tr_gpen,    /* -210 */
    (APTR)lvo_tr_dometh,  /* -216 TR_DoMethod */
    (APTR)lvo_tr_domethc, /* -222 TR_DoMethodClass */
    (APTR)lvo_tr_afill,   /* -228 TR_AreaFill */
    (APTR)lvo_tr_cmsg,    /* -234 */
    (APTR)-1
};

AMINET_LIB_ROMTAG(tr, "triton.library", "triton 6.115 (Clean-Room)", 6)
