/* Clean-room AmigaOS BOOPSI Class Registry & Object Dispatcher
 * Compatible with BOTH freestanding MC68060 ROM (-DPFS3_FREESTANDING) AND
 * 64-bit host C11/MSVC unit tests (no pointer truncation on OM_NEW / OM_GET).
 */
#include "wb_port.h"
#include "intuition/classusr.h"
#include "utility/tagitem.h"

#define BOOPSI_MAGIC       0x424F4F50U
#define MAX_BOOPSI_CLASSES 256
#define MAX_BOOPSI_PROPS   16

typedef struct boopsi_alloc {
    ULONG magic;
    ULONG alloc_sz;
    Tag   prop_tags[MAX_BOOPSI_PROPS];
    IPTR  prop_vals[MAX_BOOPSI_PROPS];
    int   prop_cnt;
    struct _Object hdr; /* MUST be final field so OCLASS(BASEOBJECT(&hdr)) works */
} boopsi_alloc_t;

static struct IClass *g_classes[MAX_BOOPSI_CLASSES];
static int  g_class_cnt = 0;
static BOOL g_base_classes_done = FALSE;

#ifndef __m68k__
typedef struct host_disp_slot {
    struct IClass *cl;
    boopsi_disp_t  fn;
} host_disp_slot_t;
static host_disp_slot_t g_host_disps[MAX_BOOPSI_CLASSES];
#endif

static boopsi_alloc_t *boopsi_get_alloc(CONST_APTR obj) {
    if (!obj) return NULL;
    const struct _Object *hdr = _OBJECT(obj);
    return (boopsi_alloc_t *)(void *)((const UBYTE *)hdr - offsetof(boopsi_alloc_t, hdr));
}

BOOL boopsi_is_object(CONST_APTR ptr) {
    if (!ptr) return FALSE;
    const boopsi_alloc_t *a = boopsi_get_alloc(ptr);
    if (a->magic != BOOPSI_MAGIC) return FALSE;
    return (a->hdr.o_Class != NULL) ? TRUE : FALSE;
}

static void boopsi_set_prop(boopsi_alloc_t *a, Tag tag, IPTR val) {
    for (int i = 0; i < a->prop_cnt; i++) {
        if (a->prop_tags[i] == tag) { a->prop_vals[i] = val; return; }
    }
    if (a->prop_cnt < MAX_BOOPSI_PROPS) {
        a->prop_tags[a->prop_cnt] = tag;
        a->prop_vals[a->prop_cnt] = val;
        a->prop_cnt++;
    }
}

static BOOL boopsi_get_prop(const boopsi_alloc_t *a, Tag tag, IPTR *out) {
    for (int i = 0; i < a->prop_cnt; i++) {
        if (a->prop_tags[i] == tag) {
            if (out) *out = a->prop_vals[i];
            return TRUE;
        }
    }
    return FALSE;
}

#ifndef __m68k__
static void host_disp_set(struct IClass *cl, boopsi_disp_t fn) {
    for (int i = 0; i < MAX_BOOPSI_CLASSES; i++) {
        if (g_host_disps[i].cl == cl) { g_host_disps[i].fn = fn; return; }
    }
    for (int i = 0; i < MAX_BOOPSI_CLASSES; i++) {
        if (!g_host_disps[i].cl) {
            g_host_disps[i].cl = cl;
            g_host_disps[i].fn = fn;
            return;
        }
    }
}

static boopsi_disp_t host_disp_get(struct IClass *cl) {
    for (int i = 0; i < MAX_BOOPSI_CLASSES; i++) {
        if (g_host_disps[i].cl == cl) return g_host_disps[i].fn;
    }
    return NULL;
}

static void host_disp_clear(struct IClass *cl) {
    for (int i = 0; i < MAX_BOOPSI_CLASSES; i++) {
        if (g_host_disps[i].cl == cl) {
            g_host_disps[i].cl = NULL;
            g_host_disps[i].fn = NULL;
            return;
        }
    }
}
#endif

static IPTR root_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    (void)cl;
    if (!msg) return 0;
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct IClass *true_cl = (struct IClass *)obj;
        if (!true_cl) return 0;
        ULONG data_sz = (ULONG)true_cl->cl_InstOffset + (ULONG)true_cl->cl_InstSize;
        ULONG total = (ULONG)sizeof(boopsi_alloc_t) + data_sz;
        boopsi_alloc_t *a = (boopsi_alloc_t *)wb_zalloc(total);
        if (!a) return 0;
        a->magic = BOOPSI_MAGIC;
        a->alloc_sz = total;
        a->hdr.o_Class = true_cl;
        true_cl->cl_ObjectCount++;
        if (!boopsi_is_subclass(true_cl, "Notify.mui")) {
            struct opSet *os = (struct opSet *)msg;
            struct TagItem *p = os->ops_AttrList, *ti;
            while ((ti = NextTagItem(&p)) != NULL) {
                boopsi_set_prop(a, ti->ti_Tag, ti->ti_Data);
            }
        }
        return (IPTR)BASEOBJECT(&a->hdr);
    }
    if (!boopsi_is_object(obj)) return 0;
    boopsi_alloc_t *a = boopsi_get_alloc(obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem *p = os->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            boopsi_set_prop(a, ti->ti_Tag, ti->ti_Data);
        }
        return 1;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage) {
            IPTR v = 0;
            if (boopsi_get_prop(a, og->opg_AttrID, &v)) {
                *og->opg_Storage = v;
                return 1;
            }
        }
        return 0;
    }
    if (mid == OM_ADDTAIL) {
        struct opAddTail *oa = (struct opAddTail *)msg;
        if (!oa->opat_List) return 0;
        struct MinNode *n = &a->hdr.o_Node;
        struct MinList *ml = (struct MinList *)oa->opat_List;
        if (!ml->mlh_Head) {
            ml->mlh_Head = (struct MinNode *)&ml->mlh_Tail;
            ml->mlh_Tail = NULL;
            ml->mlh_TailPred = (struct MinNode *)&ml->mlh_Head;
        }
        struct MinNode *prev = ml->mlh_TailPred;
        n->mln_Succ = (struct MinNode *)&ml->mlh_Tail;
        n->mln_Pred = prev;
        prev->mln_Succ = n;
        ml->mlh_TailPred = n;
        return 1;
    }
    if (mid == OM_REMOVE) {
        struct MinNode *n = &a->hdr.o_Node;
        if (n->mln_Succ && n->mln_Pred) {
            n->mln_Pred->mln_Succ = n->mln_Succ;
            n->mln_Succ->mln_Pred = n->mln_Pred;
            n->mln_Succ = NULL;
            n->mln_Pred = NULL;
        }
        return 1;
    }
    if (mid == OM_DISPOSE) {
        struct MinNode *n = &a->hdr.o_Node;
        if (n->mln_Succ && n->mln_Pred) {
            n->mln_Pred->mln_Succ = n->mln_Succ;
            n->mln_Succ->mln_Pred = n->mln_Pred;
            n->mln_Succ = NULL;
            n->mln_Pred = NULL;
        }
        if (a->hdr.o_Class && a->hdr.o_Class->cl_ObjectCount > 0) {
            a->hdr.o_Class->cl_ObjectCount--;
        }
        a->magic = 0;
        wb_free(a);
        return 1;
    }
    return 0;
}

#ifndef __m68k__
static ULONG root_hook_entry(struct Hook *h, APTR obj, APTR msg) {
    return (ULONG)root_dispatch((struct IClass *)h, obj, (Msg)msg);
}
#endif

#ifdef __m68k__
_Static_assert(offsetof(struct Hook, h_SubEntry) == 12, "Hook.h_SubEntry != 12");
extern ULONG boopsi_c_hook_entry(struct Hook *hook, APTR obj, APTR msg);
#endif

void boopsi_set_dispatcher(struct IClass *cl, boopsi_disp_t fn) {
    if (!cl) return;
#ifdef __m68k__
    cl->cl_Dispatcher.h_Entry    = boopsi_c_hook_entry;
    cl->cl_Dispatcher.h_SubEntry = (ULONG (*)(void))(void *)fn;
#else
    cl->cl_Dispatcher.h_Entry = (ULONG (*)(struct Hook *, APTR, APTR))root_hook_entry;
    host_disp_set(cl, fn);
#endif
}

struct IClass *boopsi_find_class(ClassID cid) {
    if (!cid || !cid[0]) return NULL;
    for (int i = 0; i < g_class_cnt; i++) {
        if (g_classes[i] && g_classes[i]->cl_ID && wb_stricmp(g_classes[i]->cl_ID, cid) == 0) {
            return g_classes[i];
        }
    }
    return NULL;
}

BOOL boopsi_is_subclass(struct IClass *cl, ClassID ancestorID) {
    if (!cl || !ancestorID) return FALSE;
    for (struct IClass *c = cl; c; c = c->cl_Super) {
        if (c->cl_ID && wb_stricmp(c->cl_ID, ancestorID) == 0) return TRUE;
    }
    return FALSE;
}

static IPTR pass_to_super_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    return boopsi_do_super(cl, obj, msg);
}

struct IClass *MakeClass(ClassID cid, ClassID superID, struct IClass *superPtr, ULONG instSize, ULONG flags) {
    if (cid && cid[0]) {
        struct IClass *existing = boopsi_find_class(cid);
        if (existing) return existing;
    }
    struct IClass *sup = superPtr;
    if (!sup && superID) sup = boopsi_find_class(superID);
    if ((superID || superPtr) && !sup) return NULL;

    struct IClass *cl = (struct IClass *)wb_zalloc(sizeof(struct IClass));
    if (!cl) return NULL;
    cl->cl_ID = cid;
    cl->cl_Super = sup;
    if (sup) {
        sup->cl_SubclassCount++;
        cl->cl_InstOffset = (UWORD)(sup->cl_InstOffset + sup->cl_InstSize);
        boopsi_set_dispatcher(cl, pass_to_super_dispatch);
    } else {
        cl->cl_InstOffset = 0;
        boopsi_set_dispatcher(cl, root_dispatch);
    }
    cl->cl_InstSize = (UWORD)(instSize & 0xFFFFU);
    cl->cl_Flags = flags & ~CLF_INLIST;
    if (cid && cid[0]) {
        AddClass(cl);
    }
    return cl;
}

BOOL FreeClass(struct IClass *cl) {
    if (!cl) return FALSE;
    if (cl->cl_ObjectCount > 0 || cl->cl_SubclassCount > 0) return FALSE;
    RemoveClass(cl);
    if (cl->cl_Super && cl->cl_Super->cl_SubclassCount > 0) cl->cl_Super->cl_SubclassCount--;
#ifndef __m68k__
    host_disp_clear(cl);
#endif
    wb_free(cl);
    return TRUE;
}

void AddClass(struct IClass *cl) {
    if (!cl) return;
    if (cl->cl_Flags & CLF_INLIST) return;
    if (cl->cl_ID && boopsi_find_class(cl->cl_ID)) return;
    for (int i = 0; i < MAX_BOOPSI_CLASSES; i++) {
        if (!g_classes[i]) {
            g_classes[i] = cl;
            cl->cl_Flags |= CLF_INLIST;
            if (i >= g_class_cnt) g_class_cnt = i + 1;
            return;
        }
    }
}

void RemoveClass(struct IClass *cl) {
    if (!cl) return;
    for (int i = 0; i < g_class_cnt; i++) {
        if (g_classes[i] == cl) {
            g_classes[i] = NULL;
            cl->cl_Flags &= ~CLF_INLIST;
            return;
        }
    }
}

#ifdef __m68k__
extern ULONG k68_call_hook_abi(struct Hook *hook, APTR object, APTR paramPacket);
#endif

static BOOL boopsi_is_valid_class_ptr(const struct IClass *cl) {
    ULONG a = (ULONG)(uintptr_t)cl;
    if (!cl || (a & 1U)) return FALSE;
#ifdef __m68k__
    if (a < 0x00100000U || a >= 0xFF000000U) return FALSE;
    if (a >= 0x80000000U && a < 0x80010000U) return FALSE;
#endif
    return TRUE;
}

IPTR boopsi_call_class(struct IClass *cl, APTR obj, Msg message) {
    if (!boopsi_is_valid_class_ptr(cl) || !message) return 0;
#ifdef __m68k__
    if (!cl->cl_Dispatcher.h_Entry) return 0;
    return (IPTR)k68_call_hook_abi(&cl->cl_Dispatcher, obj, message);
#else
    boopsi_disp_t fn = host_disp_get(cl);
    if (fn) return fn(cl, obj, message);
    if (cl->cl_Dispatcher.h_Entry) {
        return (IPTR)cl->cl_Dispatcher.h_Entry(&cl->cl_Dispatcher, obj, message);
    }
    return 0;
#endif
}

IPTR boopsi_do_method(APTR obj, Msg message) {
    if (!boopsi_is_object(obj) || !message) return 0;
    struct IClass *cl = OCLASS(obj);
    return boopsi_call_class(cl, obj, message);
}

IPTR boopsi_do_super(struct IClass *cl, APTR obj, Msg message) {
    if (!cl || !cl->cl_Super || !message) return 0;
    return boopsi_call_class(cl->cl_Super, obj, message);
}

APTR NewObjectA(struct IClass *cl, ClassID cid, const struct TagItem *tags) {
    if (!cl && cid) cl = boopsi_find_class(cid);
    if (!cl) return NULL;
    struct opSet os;
    os.MethodID = OM_NEW;
    os.ops_AttrList = (struct TagItem *)tags;
    os.ops_GInfo = NULL;
    return (APTR)boopsi_call_class(cl, (APTR)cl, (Msg)&os);
}

void DisposeObject(APTR obj) {
    if (!boopsi_is_object(obj)) return;
    ULONG msg = OM_DISPOSE;
    (void)boopsi_do_method(obj, &msg);
}

IPTR boopsi_set_attrs_ex(APTR obj, const struct TagItem *tags, APTR ginfo, ULONG flags) {
    if (!boopsi_is_object(obj) || !tags) return 0;
    (void)flags;
    struct opSet os;
    os.MethodID = OM_SET;
    os.ops_AttrList = (struct TagItem *)tags;
    os.ops_GInfo = ginfo;
    return boopsi_do_method(obj, (Msg)&os);
}

ULONG SetAttrsA(APTR obj, const struct TagItem *tags) {
    return (ULONG)boopsi_set_attrs_ex(obj, tags, NULL, 0);
}

ULONG boopsi_get_attr_ptr(ULONG attrID, APTR obj, IPTR *storage) {
    if (!boopsi_is_object(obj)) return 0;
    struct opGet og;
    og.MethodID = OM_GET;
    og.opg_AttrID = attrID;
    og.opg_Storage = storage;
    return (ULONG)boopsi_do_method(obj, (Msg)&og);
}

ULONG GetAttr(ULONG attrID, APTR obj, ULONG *storage) {
    if (!boopsi_is_object(obj)) return 0;
    IPTR tmp = 0;
    ULONG rv = boopsi_get_attr_ptr(attrID, obj, &tmp);
    if (storage && rv) *storage = (ULONG)tmp;
    return rv;
}

ULONG DoMethodA(APTR obj, Msg message) {
    return (ULONG)boopsi_do_method(obj, message);
}

ULONG DoSuperMethodA(struct IClass *cl, APTR obj, Msg message) {
    return (ULONG)boopsi_do_super(cl, obj, message);
}

ULONG CoerceMethodA(struct IClass *cl, APTR obj, Msg message) {
    return (ULONG)boopsi_call_class(cl, obj, message);
}

ULONG IDoMethodA(APTR obj, Msg message) { return DoMethodA(obj, message); }
ULONG IDoSuperMethodA(struct IClass *cl, APTR obj, Msg message) { return DoSuperMethodA(cl, obj, message); }

struct IClass *OpenClass(ClassID name, ULONG version, struct IClass **classPtr) {
    (void)version;
    struct IClass *cl = boopsi_find_class(name);
    if (classPtr) *classPtr = cl;
    return cl;
}

void CloseClass(struct IClass *cl) { (void)cl; }

APTR NextObject(APTR objectPtrPtr) {
    if (!objectPtrPtr) return NULL;
    struct MinNode **p = (struct MinNode **)objectPtrPtr;
    struct MinNode *cur = *p;
    if (!cur || !cur->mln_Succ) {
        *p = NULL;
        return NULL;
    }
    *p = cur->mln_Succ;
    return BASEOBJECT(cur);
}

static IPTR icclass_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (!msg) return 0;
    if (msg[0] == OM_UPDATE) {
        IPTR tgt = 0;
        if (boopsi_get_attr_ptr(TAG_USER + 0x40001U, obj, &tgt) && tgt && boopsi_is_object((APTR)tgt)) {
            return boopsi_do_method((APTR)tgt, msg);
        }
        return 1;
    }
    return boopsi_do_super(cl, obj, msg);
}

void intuition_register_base_classes(void) {
    if (g_base_classes_done) return;
    g_base_classes_done = TRUE;
    struct IClass *rc = MakeClass(ROOTCLASS, NULL, NULL, 0, 0);
    struct IClass *gc = MakeClass(GADGETCLASS, NULL, rc, 32, 0);
    struct IClass *ic = MakeClass(IMAGECLASS, NULL, rc, 16, 0);
    struct IClass *icc = MakeClass("icclass", NULL, rc, 16, 0);
    if (icc) boopsi_set_dispatcher(icc, icclass_dispatch);
    MakeClass("modelclass", NULL, icc, 16, 0);
    MakeClass("groupgclass", NULL, gc, 24, 0);
    MakeClass("fillrectclass", NULL, ic, 8, 0);
    MakeClass(SYSICLASS, NULL, ic, 8, 0);
    MakeClass(FRAMEICLASS, NULL, ic, 8, 0);
    MakeClass(BUTTONGCLASS, NULL, gc, 16, 0);
    MakeClass(STRGCLASS, NULL, gc, 64, 0);
    MakeClass(PROPGCLASS, NULL, gc, 24, 0);
}
