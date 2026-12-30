#ifndef LIBRARIES_COMMODITIES_H
#define LIBRARIES_COMMODITIES_H
#include "exec/types.h"
#include "libraries/keymap.h"

/* Object types (NDK 3.2R4 commodities.h v47.2) */
#define CX_INVALID    0
#define CX_FILTER     1
#define CX_TYPEFILTER 2
#define CX_SEND       3
#define CX_SIGNAL     4
#define CX_TRANSLATE  5
#define CX_BROKER     6
#define CX_DEBUG      7
#define CX_CUSTOM     8
#define CX_ZERO       9

/* NewBroker constants */
#define NB_VERSION    5
#define CBD_NAMELEN   24
#define CBD_TITLELEN  40
#define CBD_DESCRLEN  40

#define NBU_DUPLICATE 0
#define NBU_UNIQUE    1
#define NBU_NOTIFY    2

#define COF_ACTIVE    0x02
#define COF_SHOW_HIDE 0x04

/* CxBroker() error returns */
#define CBERR_OK      0
#define CBERR_SYSERR  1
#define CBERR_DUP     2
#define CBERR_VERSION 3

/* CxObjError() bit flags */
#define COERR_ISNULL     1
#define COERR_NULLATTACH 2
#define COERR_BADFILTER  4
#define COERR_BADTYPE    8

/* CxMsg types */
#define CXM_IEVENT  (1U << 5)
#define CXM_COMMAND (1U << 6)

/* CXM_COMMAND IDs */
#define CXCMD_DISABLE   15
#define CXCMD_ENABLE    17
#define CXCMD_APPEAR    19
#define CXCMD_DISAPPEAR 21
#define CXCMD_KILL      23
#define CXCMD_UNIQUE    25
#define CXCMD_LIST_CHG  27

/* InputEvent classes (NDK 3.2R4 devices/inputevent.h) */
#define IECLASS_NULL           0x00
#define IECLASS_RAWKEY         0x01
#define IECLASS_RAWMOUSE       0x02
#define IECLASS_EVENT          0x03
#define IECLASS_POINTERPOS     0x04
#define IECLASS_TIMER          0x06
#define IECLASS_GADGETDOWN     0x07
#define IECLASS_GADGETUP       0x08
#define IECLASS_REQUESTER      0x09
#define IECLASS_MENULIST       0x0A
#define IECLASS_CLOSEWINDOW    0x0B
#define IECLASS_SIZEWINDOW     0x0C
#define IECLASS_REFRESHWINDOW  0x0D
#define IECLASS_NEWPREFS       0x0E
#define IECLASS_DISKREMOVED    0x0F
#define IECLASS_DISKINSERTED   0x10
#define IECLASS_ACTIVEWINDOW   0x11
#define IECLASS_INACTIVEWINDOW 0x12
#define IECLASS_NEWPOINTERPOS  0x13
#define IECLASS_MENUHELP       0x14
#define IECLASS_CHANGEWINDOW   0x15
#define IECLASS_MAX            0x15

/* InputXpression constants */
#define IX_VERSION      2
#define IXSYM_SHIFT     1
#define IXSYM_CAPS      2
#define IXSYM_ALT       4
#define IXSYM_SHIFTMASK (0x0001U | 0x0002U)
#define IXSYM_CAPSMASK  (0x0001U | 0x0002U | 0x0004U)
#define IXSYM_ALTMASK   (0x0010U | 0x0020U)
#define IX_NORMALQUALS  0x7FFFU
#define NULL_IX(ix)     ((ix)->ix_Class == IECLASS_NULL)

/* 22-byte NDK-compatible InputEvent on m68k */
struct InputEvent {
    struct InputEvent *ie_NextEvent;
    UBYTE ie_Class;
    UBYTE ie_SubClass;
    UWORD ie_Code;
    UWORD ie_Qualifier;
    WORD  ie_X;
    WORD  ie_Y;
    ULONG ie_TimeMs;
    ULONG ie_TimeMicro;
};

struct IX {
    UBYTE ix_Version;
    UBYTE ix_Class;
    UWORD ix_Code;
    UWORD ix_CodeMask;
    UWORD ix_Qualifier;
    UWORD ix_QualMask;
    UWORD ix_QualSame;
};

struct NewBroker {
    BYTE  nb_Version;
    BYTE  nb_Reserve1;
    const char *nb_Name;
    const char *nb_Title;
    const char *nb_Descr;
    WORD  nb_Unique;
    WORD  nb_Flags;
    BYTE  nb_Pri;
    BYTE  nb_Reserve2;
    struct MsgPort *nb_Port;
    WORD  nb_ReservedChannel;
};

struct BrokerCopy {
    struct Node bc_Node;
    char bc_Name[CBD_NAMELEN];
    char bc_Title[CBD_TITLELEN];
    char bc_Descr[CBD_DESCRLEN];
    APTR bc_Task;
    APTR bc_Dummy1;
    APTR bc_Dummy2;
    UWORD bc_Flags;
};

struct CxMsg;

struct CxObj {
    struct Node cx_Node;
    UBYTE  cx_Type;
    BOOL   cx_Active;
    BOOL   cx_ShowHide;
    BOOL   cx_HasInterface;
    BOOL   cx_IsInternalCustom;
    LONG   cx_Error;
    ULONG  cx_TypeMask;
    WORD   cx_Unique;
    char   cx_Title[48];
    char   cx_Descr[64];
    char   cx_PopKey[48];
    struct IX cx_IX;
    struct MsgPort *cx_Port;
    APTR   cx_Task;
    LONG   cx_ID;
    struct CxObj *cx_Parent;
    struct CxObj *cx_Next;
    struct CxObj *cx_Children;
    struct InputEvent *cx_Translate;
    void (*cx_CustomFn)(struct CxObj *co, struct InputEvent *ie, BOOL *consumed);
    void (*cx_CustomAmigaFn)(struct CxMsg *cxm, struct CxObj *co);
    void (*cx_OnCommand)(LONG cmd);
    APTR   cx_UserData;
};

struct CxMsg {
    struct Message cxm_Msg;
    ULONG cxm_Type;
    ULONG cxm_ID;
    APTR  cxm_Data;
    BOOL  cxm_Disposed;
    BOOL  cxm_HeapAlloc;
    struct CxObj *cxm_RouteTo;
    struct CxObj *cxm_DivertHead;
    struct CxObj *cxm_DivertReturn;
    struct InputEvent cxm_InlineIE;
};

/* Convenience object creation macros (per NDK commodities.h) */
#define CxFilter(d)         CreateCxObj((ULONG)CX_FILTER,    (IPTR)(d),      0)
#define CxSender(port,id)   CreateCxObj((ULONG)CX_SEND,      (IPTR)(port),   (IPTR)(id))
#define CxSignal(task,sig)  CreateCxObj((ULONG)CX_SIGNAL,    (IPTR)(task),   (IPTR)(sig))
#define CxTranslate(ie)     CreateCxObj((ULONG)CX_TRANSLATE, (IPTR)(ie),     0)
#define CxDebug(id)         CreateCxObj((ULONG)CX_DEBUG,     (IPTR)(id),     0)
#define CxCustom(action,id) CreateCxObj((ULONG)CX_CUSTOM,    (IPTR)(action), (IPTR)(id))

/* Standard NDK 3.2R4 commodities.library v47.2 APIs (all 28 LVOs) */
void commodities_init(void);
struct CxObj *CxBroker(const struct NewBroker *nb, LONG *error);
struct CxObj *CreateCxObj(ULONG type, IPTR arg1, IPTR arg2);
LONG ActivateCxObj(struct CxObj *co, LONG flag);
void DeleteCxObj(struct CxObj *co);
void DeleteCxObjAll(struct CxObj *co);
ULONG CxObjType(const struct CxObj *co);
LONG CxObjError(const struct CxObj *co);
void ClearCxObjError(struct CxObj *co);
LONG SetCxObjPri(struct CxObj *co, LONG pri);

void AttachCxObj(struct CxObj *headObj, struct CxObj *co);
void EnqueueCxObj(struct CxObj *headObj, struct CxObj *co);
void InsertCxObj(struct CxObj *headObj, struct CxObj *co, struct CxObj *pred);
void RemoveCxObj(struct CxObj *co);

void SetTranslate(struct CxObj *translator, struct InputEvent *events);
void SetFilter(struct CxObj *filter, const char *text);
void SetFilterIX(struct CxObj *filter, const struct IX *ix);
LONG ParseIX(const char *desc, struct IX *ix);

ULONG CxMsgType(const struct CxMsg *cxm);
APTR  CxMsgData(const struct CxMsg *cxm);
LONG  CxMsgID(const struct CxMsg *cxm);

void DivertCxMsg(struct CxMsg *cxm, struct CxObj *headObj, struct CxObj *returnObj);
void RouteCxMsg(struct CxMsg *cxm, struct CxObj *co);
void DisposeCxMsg(struct CxMsg *cxm);

BOOL InvertKeyMap(ULONG ansiCode, struct InputEvent *event, const struct KeyMap *km);
void AddIEvents(struct InputEvent *events);

LONG CopyBrokerList(struct List *blist);
void FreeBrokerList(struct List *list);
LONG BrokerCommand(const char *name, LONG id);

BOOL MatchIX(const struct InputEvent *ie, const struct IX *ix);

/* Internal OS / host-test helpers */
struct CxObj *cx_create_internal_custom(void (*fn)(struct CxObj *co, struct InputEvent *ie, BOOL *consumed), LONG id);
void cx_set_ievent_injector(void (*fn)(const struct InputEvent *ie));
void cx_set_signal_hook(void (*fn)(APTR task, ULONG sigmask));
void cx_set_broker_popkey(const char *name, const char *popkey);
const char *cx_broker_get_popkey(const char *name);
BOOL cx_match_ix(const struct IX *ix, const struct InputEvent *ie);
BOOL cx_process_input(struct InputEvent *ie);
int  cx_broker_count(void);
struct CxObj *cx_broker_get(int idx);
int  cx_broker_command(const char *name, LONG cmd);

#endif
