#ifndef LIBRARIES_GADTOOLS_H
#define LIBRARIES_GADTOOLS_H
#include "exec/types.h"
#include "utility/tagitem.h"
#include "intuition/intuition.h"

#define GENERIC_KIND   0
#define BUTTON_KIND    1
#define CHECKBOX_KIND  2
#define INTEGER_KIND   3
#define LISTVIEW_KIND  4
#define MX_KIND        5
#define NUMBER_KIND    6
#define CYCLE_KIND     7
#define PALETTE_KIND   8
#define SCROLLER_KIND  9
#define SLIDER_KIND   11
#define STRING_KIND   12
#define TEXT_KIND     13

#define GT_TagBase      (TAG_USER + 0x80000U)
#define GTCB_Checked    (GT_TagBase + 4U)
#define GTLV_Labels     (GT_TagBase + 6U)
#define GTLV_Top        (GT_TagBase + 5U)
#define GTLV_Selected   (GT_TagBase + 54U)
#define GTCY_Labels     (GT_TagBase + 15U)
#define GTCY_Active     (GT_TagBase + 16U)
#define GTST_String     (GT_TagBase + 45U)
#define GTST_MaxChars   (GT_TagBase + 46U)
#define GTIN_Number     (GT_TagBase + 47U)
#define GTIN_MaxChars   (GT_TagBase + 48U)
#define GTSL_Min        (GT_TagBase + 38U)
#define GTSL_Max        (GT_TagBase + 39U)
#define GTSL_Level      (GT_TagBase + 40U)
#define GTSC_Top        (GT_TagBase + 21U)
#define GTSC_Total      (GT_TagBase + 22U)
#define GTSC_Visible    (GT_TagBase + 23U)
#define GTNM_Number     (GT_TagBase + 13U)
#define GTTX_Text       (GT_TagBase + 11U)
#define GTTX_Border     (GT_TagBase + 57U)
#define GTPA_Depth      (GT_TagBase + 17U)
#define GTPA_Color      (GT_TagBase + 18U)
#define GTBB_Recessed   (GT_TagBase + 51U)
#define GTMX_Labels     (GT_TagBase + 9U)
#define GTMX_Active     (GT_TagBase + 10U)
#define GA_Disabled     (GT_TagBase + 90U)

#define PLACETEXT_LEFT  0x0001U
#define PLACETEXT_RIGHT 0x0002U
#define PLACETEXT_ABOVE 0x0004U
#define PLACETEXT_BELOW 0x0008U
#define PLACETEXT_IN    0x0010U

#define NM_END     0
#define NM_TITLE   1
#define NM_ITEM    2
#define NM_SUB     3
#define NM_ITEMDISABLED 0x0020U
#define NM_MENUDISABLED 0x0040U

struct NewGadget {
    WORD   ng_LeftEdge, ng_TopEdge;
    WORD   ng_Width, ng_Height;
    STRPTR ng_GadgetText;
    struct TextAttr *ng_TextAttr;
    UWORD  ng_GadgetID;
    ULONG  ng_Flags;
    APTR   ng_VisualInfo;
    APTR   ng_UserData;
};

struct NewMenu {
    UBYTE  nm_Type;
    UBYTE  nm_Pad;
    STRPTR nm_Label;
    STRPTR nm_CommKey;
    UWORD  nm_Flags;
    LONG   nm_MutualExclude;
    APTR   nm_UserData;
};

APTR GetVisualInfoA(struct Screen *screen, const struct TagItem *tags);
void FreeVisualInfo(APTR vi);
struct Gadget *CreateContext(struct Gadget **glistptr);
void FreeGadgets(struct Gadget *gad);
struct Gadget *CreateGadgetA(ULONG kind, struct Gadget *gad, const struct NewGadget *ng, const struct TagItem *tags);
void GT_SetGadgetAttrsA(struct Gadget *gad, struct Window *win, APTR req, const struct TagItem *tags);
LONG GT_GetGadgetAttrsA(struct Gadget *gad, struct Window *win, APTR req, const struct TagItem *tags);
void GT_RefreshWindow(struct Window *win, APTR req);
void GT_BeginRefresh(struct Window *win);
void GT_EndRefresh(struct Window *win, BOOL complete);
struct IntuiMessage *GT_GetIMsg(struct MsgPort *mp);
void GT_ReplyIMsg(struct IntuiMessage *imsg);
struct IntuiMessage *GT_FilterIMsg(const struct IntuiMessage *imsg);
struct IntuiMessage *GT_PostFilterIMsg(struct IntuiMessage *imsg);
struct Menu *CreateMenusA(const struct NewMenu *newmenu, const struct TagItem *tags);
void FreeMenus(struct Menu *menu);
BOOL LayoutMenuItemsA(struct MenuItem *firstitem, APTR vi, const struct TagItem *tags);
BOOL LayoutMenusA(struct Menu *firstmenu, APTR vi, const struct TagItem *tags);
void DrawBevelBoxA(struct RastPort *rport, LONG left, LONG top, LONG width, LONG height, const struct TagItem *tags);

/* Sidecar GadTools metadata (keeps struct Gadget exact 44-byte NDK ABI) */
typedef struct gt_gadget_ext {
    UWORD gt_Kind;
    LONG  gt_Value;
    LONG  gt_Min, gt_Max;
    const char **gt_Labels;
    ULONG gt_Color;
    BOOL  gt_Recessed;
    APTR  gt_ListData;
    int   gt_ListCount;
    int   gt_ListTop;
    void (*gt_OnDraw)(struct Window *win, struct Gadget *g, struct RastPort *rp);
} gt_gadget_ext_t;

gt_gadget_ext_t *gt_find_ext(const struct Gadget *g);
gt_gadget_ext_t *gt_ensure_ext(struct Gadget *g);
void             gt_free_ext(struct Gadget *g);

static inline LONG gt_get_val(const struct Gadget *g) {
    gt_gadget_ext_t *ex = gt_find_ext(g);
    return ex ? ex->gt_Value : 0;
}

#endif
