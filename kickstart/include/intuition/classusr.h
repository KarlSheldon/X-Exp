#ifndef INTUITION_CLASSUSR_H
#define INTUITION_CLASSUSR_H
#include "exec/types.h"
#include "utility/hooks.h"

typedef ULONG Object;
typedef ULONG *Msg;
typedef const char *ClassID;

struct opSet {
    ULONG MethodID;
    struct TagItem *ops_AttrList;
    APTR  ops_GInfo;
};

struct opGet {
    ULONG MethodID;
    ULONG opg_AttrID;
    IPTR *opg_Storage;
};

struct opUpdate {
    ULONG MethodID;
    struct TagItem *opu_AttrList;
    APTR  opu_GInfo;
    ULONG opu_Flags;
};

struct opAddTail {
    ULONG MethodID;
    struct List *opat_List;
};

struct opMember {
    ULONG MethodID;
    APTR  opam_Object;
};

struct IClass {
    struct Hook cl_Dispatcher;
    ULONG cl_Reserved;
    struct IClass *cl_Super;
    ClassID cl_ID;
    UWORD cl_InstOffset;
    UWORD cl_InstSize;
    ULONG cl_UserData;
    ULONG cl_SubclassCount;
    ULONG cl_ObjectCount;
    ULONG cl_Flags;
};

#define CLF_INLIST 0x00000001U

struct _Object {
    struct MinNode o_Node;
    struct IClass *o_Class;
};

#define _OBJ(o)          ((struct _Object *)(o))
#define BASEOBJECT(obj)  ((APTR)(_OBJ(obj) + 1))
#define _OBJECT(o)       (_OBJ(o) - 1)
#define OCLASS(o)        ((_OBJECT(o))->o_Class)
#define INST_DATA(cl, o) ((void *)(((UBYTE *)(o)) + (cl)->cl_InstOffset))
#define SIZEOF_INSTANCE(cl) ((ULONG)(cl)->cl_InstOffset + (ULONG)(cl)->cl_InstSize + (ULONG)sizeof(struct _Object))

#define OPUF_INTERIM (1U << 0)

#define OM_Dummy     0x100U
#define OM_NEW       0x101U
#define OM_DISPOSE   0x102U
#define OM_SET       0x103U
#define OM_GET       0x104U
#define OM_ADDTAIL   0x105U
#define OM_REMOVE    0x106U
#define OM_NOTIFY    0x107U
#define OM_UPDATE    0x108U
#define OM_ADDMEMBER 0x109U
#define OM_REMMEMBER 0x10AU

#define ROOTCLASS    "rootclass"
#define GADGETCLASS  "gadgetclass"
#define IMAGECLASS   "imageclass"
#define SYSICLASS    "sysiclass"
#define FRAMEICLASS  "frameiclass"
#define BUTTONGCLASS "buttongclass"
#define STRGCLASS    "strgclass"
#define PROPGCLASS   "propgclass"
#define WINDOWCLASS  "window.class"
#define LAYOUTGADGET "layout.gadget"

/* Clean-room BOOPSI dispatcher return type (32-bit on m68k, pointer-width on 64-bit host) */
typedef IPTR (*boopsi_disp_t)(struct IClass *cl, APTR obj, Msg message);

struct IClass *MakeClass(ClassID classID, ClassID superClassID, struct IClass *superClassPtr, ULONG instanceSize, ULONG flags);
BOOL FreeClass(struct IClass *cl);
void AddClass(struct IClass *cl);
void RemoveClass(struct IClass *cl);
APTR NewObjectA(struct IClass *cl, ClassID classID, const struct TagItem *tags);
void DisposeObject(APTR obj);
ULONG SetAttrsA(APTR obj, const struct TagItem *tags);
ULONG GetAttr(ULONG attrID, APTR obj, ULONG *storagePtr);
ULONG DoMethodA(APTR obj, Msg message);
ULONG DoSuperMethodA(struct IClass *cl, APTR obj, Msg message);
ULONG CoerceMethodA(struct IClass *cl, APTR obj, Msg message);
ULONG IDoMethodA(APTR obj, Msg message);
ULONG IDoSuperMethodA(struct IClass *cl, APTR obj, Msg message);
struct IClass *OpenClass(ClassID name, ULONG version, struct IClass **classPtr);
void CloseClass(struct IClass *cl);
APTR NextObject(APTR objectPtrPtr);
void intuition_register_base_classes(void);

/* Internal clean-room BOOPSI helpers (safe on both 32-bit m68k and 64-bit hosts) */
BOOL boopsi_is_object(CONST_APTR ptr);
struct IClass *boopsi_find_class(ClassID cid);
void boopsi_set_dispatcher(struct IClass *cl, boopsi_disp_t fn);
IPTR boopsi_call_class(struct IClass *cl, APTR obj, Msg message);
IPTR boopsi_do_method(APTR obj, Msg message);
IPTR boopsi_do_super(struct IClass *cl, APTR obj, Msg message);
ULONG boopsi_get_attr_ptr(ULONG attrID, APTR obj, IPTR *storagePtr);
BOOL boopsi_is_subclass(struct IClass *cl, ClassID ancestorID);
IPTR boopsi_set_attrs_ex(APTR obj, const struct TagItem *tags, APTR ginfo, ULONG flags);

#endif
