/* Clean-room built-in MUI custom classes for muimaster.library v20.68060.
 *
 * Provides in-ROM implementations of the most widely used third-party MCCs so
 * that applications written against their public headers work out of the box:
 *   BetterString.mcc, NList.mcc, NListview.mcc, NFloattext.mcc, NBalance.mcc,
 *   TextEditor.mcc, Textinput.mcc, Textinputscroll.mcc, Busy.mcc, Lamp.mcc,
 *   Urltext.mcc, Hyperlink.mcc, TheButton.mcc, TheBar.mcc, TheBarVirt.mcc,
 *   Aboutbox.mcc.
 * Written exclusively from public attribute/method IDs and documented
 * behaviour. Strictly portable C11: no VLAs, no compiler extensions. */

#include "mui_widget_priv.h"
#include "datatypes/datatypes.h"
#include "utility/hooks.h"

#ifdef PFS3_FREESTANDING
APTR exec_alloc_vec(ULONG size, ULONG flags);
void exec_free_vec(APTR ptr);
void wb_app_amigaweb(const char *url);
#endif

/* ------------------------------------------------------------------------- */
/* Public IDs (exact values from the public MCC headers)                     */
/* ------------------------------------------------------------------------- */
/* NList.mcc */
#define NL_A(x) (0x9d510000UL + (x))
#define MCC_NLA_DoubleClick   NL_A(0x47)
#define MCC_NLA_Input         NL_A(0x49)
#define MCC_NLA_MultiSelect   NL_A(0x4a)
#define MCC_NLA_SelectChange  NL_A(0x4b)
#define MCC_NLA_Active        NL_A(0x4c)
#define MCC_NLA_AutoVisible   NL_A(0x4f)
#define MCC_NLA_CompareHook   NL_A(0x50)
#define MCC_NLA_ConstructHook NL_A(0x51)
#define MCC_NLA_DestructHook  NL_A(0x52)
#define MCC_NLA_DisplayHook   NL_A(0x53)
#define MCC_NLA_Entries       NL_A(0x56)
#define MCC_NLA_First         NL_A(0x57)
#define MCC_NLA_Format        NL_A(0x58)
#define MCC_NLA_Pool          NL_A(0x5c)
#define MCC_NLA_Quiet         NL_A(0x5f)
#define MCC_NLA_SourceArray   NL_A(0x61)
#define MCC_NLA_Title         NL_A(0x62)
#define MCC_NLA_Visible       NL_A(0x63)
#define MCC_NLA_EntryClick    NL_A(0x99)
#define MCC_NLA_TitleSeparator NL_A(0x9f)
#define MCC_NLM_Clear         NL_A(0x70)
#define MCC_NLM_Exchange      NL_A(0x73)
#define MCC_NLM_GetEntry      NL_A(0x74)
#define MCC_NLM_Insert        NL_A(0x75)
#define MCC_NLM_InsertSingle  NL_A(0x76)
#define MCC_NLM_Jump          NL_A(0x77)
#define MCC_NLM_Move          NL_A(0x78)
#define MCC_NLM_NextSelected  NL_A(0x79)
#define MCC_NLM_Redraw        NL_A(0x7a)
#define MCC_NLM_Remove        NL_A(0x7b)
#define MCC_NLM_Select        NL_A(0x7c)
#define MCC_NLM_Sort          NL_A(0x7d)
#define MCC_NLM_TestPos       NL_A(0x7e)
#define MCC_NLM_InsertWrap    NL_A(0x82)
#define MCC_NLM_InsertSingleWrap NL_A(0x83)
#define MCC_NLM_GetEntryInfo  NL_A(0x84)
#define MCC_NLM_RedrawEntry   NL_A(0x8a)
#define MCC_NLVA_NList        NL_A(0x20)
#define MCC_NFA_Text          NL_A(0xa1)
#define MCC_NFA_SkipChars     NL_A(0xa2)
#define MCC_NFA_TabSize       NL_A(0xa3)
#define MCC_NFA_Justify       NL_A(0xa4)
#define MCC_NFA_Align         NL_A(0xa5)

#ifndef MUIM_List_Clear
#define MUIM_List_Clear 0x8042ad89UL
#endif
#ifndef MUIV_List_Redraw_All
#define MUIV_List_Redraw_All (-2)
#endif
#ifndef MUIA_List_AutoVisible
#define MUIA_List_AutoVisible 0x8042a445UL
#endif
#ifndef MUIA_List_SelectChange
#define MUIA_List_SelectChange 0x80422f1aUL
#endif
#ifndef MUIA_Floattext_Text
#define MUIA_Floattext_Text 0x8042d16aUL
#endif

/* TextEditor.mcc */
#define TE_A(x) (0xad000000UL + (x))
#define MCC_TEA_Contents        TE_A(0x02)
#define MCC_TEA_CursorX         TE_A(0x04)
#define MCC_TEA_CursorY         TE_A(0x05)
#define MCC_TEA_FixedFont       TE_A(0x0a)
#define MCC_TEA_HasChanged      TE_A(0x0c)
#define MCC_TEA_Prop_DeltaFactor TE_A(0x0d)
#define MCC_TEA_UndoAvailable   TE_A(0x12)
#define MCC_TEA_RedoAvailable   TE_A(0x13)
#define MCC_TEA_AreaMarked      TE_A(0x14)
#define MCC_TEA_Prop_Entries    TE_A(0x15)
#define MCC_TEA_Prop_Visible    TE_A(0x16)
#define MCC_TEA_Quiet           TE_A(0x17)
#define MCC_TEA_ReadOnly        TE_A(0x19)
#define MCC_TEA_Slider          TE_A(0x1a)
#define MCC_TEA_Prop_First      TE_A(0x20)
#define MCC_TEA_WrapBorder      TE_A(0x21)
#define MCC_TEA_Rows            TE_A(0x32)
#define MCC_TEA_Columns         TE_A(0x33)
#define MCC_TEA_CursorPosition  TE_A(0x35)
#define MCC_TEA_TabSize         TE_A(0x3f)
#define MCC_TEA_ContentsChanged TE_A(0x4b)
#define MCC_TEM_ARexxCmd        TE_A(0x23)
#define MCC_TEM_ClearText       TE_A(0x24)
#define MCC_TEM_ExportText      TE_A(0x25)
#define MCC_TEM_InsertText      TE_A(0x26)
#define MCC_TEM_Replace         TE_A(0x2a)
#define MCC_TEM_Search          TE_A(0x2b)
#define MCC_TEM_MarkText        TE_A(0x2c)
#define MCC_TEM_SetBlock        TE_A(0x2e)
#define MCC_TEM_BlockInfo       TE_A(0x30)
#define MCC_TEM_ExportBlock     TE_A(0x37)
#define MCC_TEV_InsertText_Cursor 0
#define MCC_TEV_InsertText_Top    1
#define MCC_TEV_InsertText_Bottom 2
#define MCC_TEF_Search_FromTop       (1UL << 0)
#define MCC_TEF_Search_Next          (1UL << 1)
#define MCC_TEF_Search_CaseSensitive (1UL << 2)
#define MCC_TEF_Search_Backwards     (1UL << 4)

/* BetterString.mcc */
#define MCC_BSA_SelectSize       0xad001001UL
#define MCC_BSA_StayActive       0xad001003UL
#define MCC_BSA_Columns          0xad001005UL
#define MCC_BSA_NoInput          0xad001007UL
#define MCC_BSA_KeyUpFocus       0xad001008UL
#define MCC_BSA_KeyDownFocus     0xad001009UL
#define MCC_BSA_InactiveContents 0xad00100aUL
#define MCC_BSA_NoShortcuts      0xad00100cUL
#define MCC_BSA_SelectOnActive   0xad00100dUL
#define MCC_BSA_NoNotify         0xad00100eUL
#define MCC_BSM_Insert           0xad001002UL
#define MCC_BSM_ClearSelected    0xad001004UL
#define MCC_BSM_FileNameStart    0xad001006UL
#define MCC_BSM_DoAction         0xad00100bUL
#define MCC_BSV_Insert_BufferPos  (-1)
#define MCC_BSV_Insert_StartOfString 0
#define MCC_BSV_Insert_EndOfString (-2)

/* Busy.mcc */
#define MCC_BUSYA_Speed          0x80020049UL
#define MCC_BUSYM_Move           0x80020001UL
#define MCC_BUSYV_Speed_Off      0
#define MCC_BUSYV_Speed_User     (-1)

/* Lamp.mcc */
#define MCC_LAMPA_Type           0x85b90001UL
#define MCC_LAMPA_Color          0x85b90002UL
#define MCC_LAMPA_ColorType      0x85b90003UL
#define MCC_LAMPA_Red            0x85b90004UL
#define MCC_LAMPA_Green          0x85b90005UL
#define MCC_LAMPA_Blue           0x85b90006UL
#define MCC_LAMPA_PenSpec        0x85b90007UL

/* Urltext.mcc / Hyperlink.mcc */
#define MCC_URLA_Url             0xfec900d0UL
#define MCC_URLA_Text            0xfec900d1UL
#define MCC_HLA_URI              0xfed10033UL
#define MCC_HLA_HoverTip         0xfed10036UL

/* Aboutbox.mcc */
#define MCC_ABA_Credits          0xfed10001UL
#define MCC_ABA_LogoData         0xfed10002UL
#define MCC_ABA_LogoFallbackMode 0xfed10003UL
#define MCC_ABA_LogoFile         0xfed10004UL
#define MCC_ABA_Build            0xfed1001eUL
#define MCC_ABA_URL              0xfed10021UL
#define MCC_ABA_URLText          0xfed10022UL

/* NBalance.mcc */
#define MCC_NBA_Pointer          0xa95f0000UL

/* TheBar.mcc */
#define TB_A(x)  (0xF76B022CUL + (x))
#define TBU_A(x) (0xF76B01C8UL + (x))
#define MCC_TBM_Rebuild          TB_A(0)
#define MCC_TBM_DeActivate       TB_A(2)
#define MCC_TBM_AddButton        TB_A(3)
#define MCC_TBM_AddSpacer        TB_A(4)
#define MCC_TBM_GetObject        TB_A(5)
#define MCC_TBM_DoOnButton       TB_A(6)
#define MCC_TBM_SetAttr          TB_A(7)
#define MCC_TBM_GetAttr          TB_A(8)
#define MCC_TBM_Clear            TB_A(9)
#define MCC_TBM_Sort             TB_A(10)
#define MCC_TBM_Remove           TB_A(11)
#define MCC_TBM_GetDragImage     TB_A(12)
#define MCC_TBM_Notify           TB_A(13)
#define MCC_TBM_KillNotify       TB_A(14)
#define MCC_TBM_NoNotifySetAttr  TB_A(15)
#define MCC_TBA_Buttons          TB_A(11)
#define MCC_TBA_Images           TB_A(12)
#define MCC_TBA_Pics             TB_A(13)
#define MCC_TBA_PicsDrawer       TB_A(14)
#define MCC_TBA_ViewMode         TB_A(15)
#define MCC_TBA_Borderless       TB_A(16)
#define MCC_TBA_Raised           TB_A(17)
#define MCC_TBA_Sunny            TB_A(18)
#define MCC_TBA_Scaled           TB_A(19)
#define MCC_TBA_Strip            TB_A(21)
#define MCC_TBA_EnableKeys       TB_A(23)
#define MCC_TBA_LabelPos         TB_A(25)
#define MCC_TBA_BarPos           TB_A(26)
#define MCC_TBA_DragBar          TB_A(27)
#define MCC_TBA_Frame            TB_A(28)
#define MCC_TBA_Active           TB_A(30)
#define MCC_TBA_Columns          TB_A(31)
#define MCC_TBA_Rows             TB_A(32)
#define MCC_TBA_BarSpacer        TB_A(36)
#define MCC_TBV_Attr_Hide        TB_A(0)
#define MCC_TBV_Attr_Sleep       TB_A(1)
#define MCC_TBV_Attr_Disabled    TB_A(2)
#define MCC_TBV_Attr_Selected    TB_A(3)
#define MCC_TBV_ViewMode_TextGfx 0
#define MCC_TBV_ViewMode_Gfx     1
#define MCC_TBV_ViewMode_Text    2
#define MCC_TBF_NoClick    (1UL << 0)
#define MCC_TBF_Immediate  (1UL << 1)
#define MCC_TBF_Toggle     (1UL << 2)
#define MCC_TBF_Disabled   (1UL << 3)
#define MCC_TBF_Selected   (1UL << 4)
#define MCC_TBF_Sleep      (1UL << 5)
#define MCC_TBF_Hide       (1UL << 6)
#define MCC_TBUA_TheBar    TBU_A(4)
#define MCC_TBUA_Image     TBU_A(5)
#define MCC_TBUA_Label     TBU_A(6)
#define MCC_TBUA_ViewMode  TBU_A(8)

/* Private link tags for this file. */
#define MCC_TAG_BASE        0x8049F100UL
#define MCC_TAG_TB_SEL      (MCC_TAG_BASE + 1)
#define MCC_TAG_TBU_PIC     (MCC_TAG_BASE + 2)
#define MCC_TAG_TBU_ID      (MCC_TAG_BASE + 3)
#define MCC_TAG_TBU_FLAT    (MCC_TAG_BASE + 4)
#define MCC_TAG_AB_OK       (MCC_TAG_BASE + 5)

#ifndef MUIA_FixWidth
#define MUIA_FixWidth 0x8042a3f1UL
#endif
#ifndef MUIM_KillNotify
#define MUIM_KillNotify 0x8042d240UL
#endif
#ifndef MUIM_KillNotifyObj
#define MUIM_KillNotifyObj 0x8042b145UL
#endif

/* ------------------------------------------------------------------------- */
/* Small shared helpers                                                       */
/* ------------------------------------------------------------------------- */
static struct IClass *g_cl_te, *g_cl_tb, *g_cl_tbu;
static char g_mcc_last_url[256];
static ULONG g_mcc_url_opens;

const char *mui_mcc_last_opened_url(void) { return g_mcc_last_url; }
ULONG mui_mcc_url_open_count(void) { return g_mcc_url_opens; }

static LONG mcc_px(struct RastPort *rp, const char *s, LONG n) {
    if (!s || n <= 0) return 0;
    if (rp) return (LONG)TextLength(rp, s, (ULONG)n);
    return n * 8;
}

static LONG mcc_baseline(struct RastPort *rp, LONG fh) {
    return (rp && rp->TxBaseline) ? (LONG)rp->TxBaseline : fh - 2;
}

static BOOL mcc_shift(const struct IntuiMessage *im) {
    return (im->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? TRUE : FALSE;
}

static BOOL mcc_amiga(const struct IntuiMessage *im) {
    return (im->Qualifier & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) ? TRUE : FALSE;
}

/* Memory returned to applications must be freeable with exec FreeVec(). */
static char *mcc_vec_alloc(size_t n) {
#ifdef PFS3_FREESTANDING
    return (char *)exec_alloc_vec((ULONG)n, 0x10000UL /* MEMF_CLEAR */);
#else
    return (char *)wb_zalloc(n);
#endif
}

static void mcc_open_url(const char *url) {
    if (!url || !url[0]) return;
    wb_strncpy(g_mcc_last_url, url, sizeof(g_mcc_last_url) - 1);
    g_mcc_last_url[sizeof(g_mcc_last_url) - 1] = '\0';
    g_mcc_url_opens++;
#ifdef PFS3_FREESTANDING
    wb_app_amigaweb(url);
#endif
}

static int mcc_tolower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

static void mcc_notify_obj(APTR src, Tag attr, ULONG val, APTR dest, ULONG count, ULONG p0, ULONG p1, ULONG p2) {
    struct MUIP_Notify n;
    wb_memset(&n, 0, sizeof(n));
    n.MethodID = MUIM_Notify; n.TrigAttr = (ULONG)attr; n.TrigVal = val;
    n.DestObj = dest; n.FollowParams = count; n.p0 = p0; n.p1 = p1; n.p2 = p2;
    boopsi_do_method(src, (Msg)&n);
}

/* Translate a tag list through a mapping function into a freshly allocated
 * flat array (TAG_MORE chains are followed by NextTagItem). */
typedef Tag (*mcc_tagmap_t)(Tag t);

static struct TagItem *mcc_translate_tags(struct TagItem *src, mcc_tagmap_t map) {
    struct TagItem *p = src, *ti;
    size_t n = 0;
    while ((ti = NextTagItem(&p)) != NULL) n++;
    struct TagItem *out = (struct TagItem *)wb_zalloc((n + 1) * sizeof(struct TagItem));
    if (!out) return NULL;
    p = src;
    size_t i = 0;
    while ((ti = NextTagItem(&p)) != NULL && i < n) {
        Tag m = map(ti->ti_Tag);
        out[i].ti_Tag = m ? m : ti->ti_Tag;
        out[i].ti_Data = ti->ti_Data;
        i++;
    }
    out[i].ti_Tag = TAG_DONE;
    out[i].ti_Data = 0;
    return out;
}

static IPTR mcc_super_translated(struct IClass *cl, APTR obj, Msg msg, mcc_tagmap_t map) {
    struct opSet *os = (struct opSet *)msg;
    struct TagItem *tr = mcc_translate_tags(os->ops_AttrList, map);
    if (!tr) return boopsi_do_super(cl, obj, msg);
    struct opSet ns = *os;
    ns.ops_AttrList = tr;
    IPTR r = boopsi_do_super(cl, obj, (Msg)&ns);
    wb_free(tr);
    return r;
}

/* ========================================================================= */
/* NList.mcc / NListview.mcc / NFloattext.mcc                                */
/* ========================================================================= */
static Tag nlist_map_attr(Tag t) {
    switch (t) {
        case MCC_NLA_Active:        return MUIA_List_Active;
        case MCC_NLA_Entries:       return MUIA_List_Entries;
        case MCC_NLA_First:         return MUIA_List_First;
        case MCC_NLA_Format:        return MUIA_List_Format;
        case MCC_NLA_Quiet:         return MUIA_List_Quiet;
        case MCC_NLA_SourceArray:   return MUIA_List_SourceArray;
        case MCC_NLA_Title:         return MUIA_List_Title;
        case MCC_NLA_Visible:       return MUIA_List_Visible;
        case MCC_NLA_ConstructHook: return MUIA_List_ConstructHook;
        case MCC_NLA_DestructHook:  return MUIA_List_DestructHook;
        case MCC_NLA_DisplayHook:   return MUIA_List_DisplayHook;
        case MCC_NLA_CompareHook:   return MUIA_List_CompareHook;
        case MCC_NLA_Pool:          return MUIA_List_Pool;
        case MCC_NLA_Input:         return MUIA_List_Input;
        case MCC_NLA_MultiSelect:   return MUIA_List_MultiSelect;
        case MCC_NLA_AutoVisible:   return MUIA_List_AutoVisible;
        case MCC_NLA_DoubleClick:   return MUIA_List_DoubleClick;
        case MCC_NLA_SelectChange:  return MUIA_List_SelectChange;
        default: return 0;
    }
}

static ULONG nlist_map_method(ULONG m) {
    switch (m) {
        case MCC_NLM_Clear:            return MUIM_List_Clear;
        case MCC_NLM_Exchange:         return MUIM_List_Exchange;
        case MCC_NLM_GetEntry:         return MUIM_List_GetEntry;
        case MCC_NLM_Insert:           return MUIM_List_Insert;
        case MCC_NLM_InsertWrap:       return MUIM_List_Insert;
        case MCC_NLM_InsertSingle:     return MUIM_List_InsertSingle;
        case MCC_NLM_InsertSingleWrap: return MUIM_List_InsertSingle;
        case MCC_NLM_Jump:             return MUIM_List_Jump;
        case MCC_NLM_Move:             return MUIM_List_Move;
        case MCC_NLM_NextSelected:     return MUIM_List_NextSelected;
        case MCC_NLM_Redraw:           return MUIM_List_Redraw;
        case MCC_NLM_Remove:           return MUIM_List_Remove;
        case MCC_NLM_Select:           return MUIM_List_Select;
        case MCC_NLM_Sort:             return MUIM_List_Sort;
        case MCC_NLM_TestPos:          return MUIM_List_TestPos;
        default: return 0;
    }
}

struct mcc_NList_GetEntryInfo { LONG pos; LONG line; LONG entry_pos; APTR entry; LONG wrapcol; LONG charpos; LONG charlen; };
struct MCCP_NList_GetEntryInfo { ULONG MethodID; struct mcc_NList_GetEntryInfo *res; };

/* Copy a method message, replacing only its MethodID. Message sizes of the NList
 * methods we forward never exceed 8 machine words. */
typedef struct { ULONG MethodID; IPTR w[8]; } mcc_msgbuf_t;

static IPTR nlist_forward(struct IClass *cl, APTR obj, Msg msg, ULONG newmid, BOOL to_super) {
    mcc_msgbuf_t b;
    wb_memcpy(&b, msg, sizeof(b));
    b.MethodID = newmid;
    return to_super ? boopsi_do_super(cl, obj, (Msg)&b) : boopsi_do_method(obj, (Msg)&b);
}

static IPTR nlist_common(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_SET || mid == OM_UPDATE) return mcc_super_translated(cl, obj, msg, nlist_map_attr);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage && og->opg_AttrID == MUIA_Version)  { *og->opg_Storage = 20;  return 1; }
        if (og->opg_Storage && og->opg_AttrID == MUIA_Revision) { *og->opg_Storage = 121; return 1; }
        Tag m = nlist_map_attr(og->opg_AttrID);
        if (og->opg_AttrID == MCC_NLA_DoubleClick) m = MUIA_List_Active;
        if (m) { struct opGet g = *og; g.opg_AttrID = m; return boopsi_do_super(cl, obj, (Msg)&g); }
        if (og->opg_AttrID == MCC_NLA_EntryClick) { struct opGet g = *og; g.opg_AttrID = MUIA_List_Active; return boopsi_do_super(cl, obj, (Msg)&g); }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MCC_NLM_GetEntryInfo) {
        struct mcc_NList_GetEntryInfo *r = ((struct MCCP_NList_GetEntryInfo *)msg)->res;
        if (!r) return 0;
        LONG pos = r->pos;
        if (pos < 0) pos = r->line;
        APTR e = NULL;
        struct MUIP_List_GetEntry ge = { MUIM_List_GetEntry, pos, &e };
        boopsi_do_super(cl, obj, (Msg)&ge);
        r->entry = e; r->entry_pos = pos; r->line = pos; r->wrapcol = 0; r->charpos = 0; r->charlen = 0;
        return (IPTR)(e != NULL);
    }
    if (mid == MCC_NLM_RedrawEntry) {
        struct MUIP_List_Redraw rd = { MUIM_List_Redraw, MUIV_List_Redraw_All, NULL };
        return boopsi_do_super(cl, obj, (Msg)&rd);
    }
    ULONG nm = nlist_map_method(mid);
    if (nm) return nlist_forward(cl, obj, msg, nm, TRUE);
    return boopsi_do_super(cl, obj, msg);
}

static IPTR nlist_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_NEW) {
        APTR o = (APTR)mcc_super_translated(cl, obj, msg, nlist_map_attr);
        if (o) mui_list_set_nlist_mode(o, TRUE);
        return (IPTR)o;
    }
    return nlist_common(cl, obj, msg);
}

static Tag nlistview_map_attr(Tag t) {
    if (t == MCC_NLVA_NList) return MUIA_Listview_List;
    return nlist_map_attr(t);
}

static IPTR nlistview_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        APTR inner = (APTR)(uintptr_t)GetTagData(MCC_NLVA_NList, 0, os->ops_AttrList);
        if (!inner) inner = (APTR)(uintptr_t)GetTagData(MUIA_Listview_List, 0, os->ops_AttrList);
        struct TagItem *tr = mcc_translate_tags(os->ops_AttrList, nlistview_map_attr);
        struct TagItem pre[3];
        BOOL made = FALSE;
        if (!inner) {
            inner = MUI_NewObjectA((CONST_STRPTR)MUIC_NList, tr);
            made = TRUE;
        }
        pre[0].ti_Tag = MUIA_Listview_List; pre[0].ti_Data = (IPTR)(uintptr_t)inner;
        pre[1].ti_Tag = TAG_MORE;           pre[1].ti_Data = (IPTR)(uintptr_t)(tr ? tr : os->ops_AttrList);
        pre[2].ti_Tag = TAG_DONE;           pre[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = pre;
        APTR o = inner ? (APTR)boopsi_do_super(cl, obj, (Msg)&ns) : NULL;
        if (!o && made && inner) MUI_DisposeObject(inner);
        if (tr) wb_free(tr);
        return (IPTR)o;
    }
    if (mid == OM_GET && ((struct opGet *)msg)->opg_AttrID == MCC_NLVA_NList) {
        *((struct opGet *)msg)->opg_Storage = (IPTR)(uintptr_t)mui_list_inner(obj);
        return 1;
    }
    if (mid == OM_SET || mid == OM_UPDATE) return mcc_super_translated(cl, obj, msg, nlistview_map_attr);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage && og->opg_AttrID == MUIA_Version)  { *og->opg_Storage = 20;  return 1; }
        if (og->opg_Storage && og->opg_AttrID == MUIA_Revision) { *og->opg_Storage = 121; return 1; }
        Tag m = nlist_map_attr(og->opg_AttrID);
        if (m) { struct opGet g = *og; g.opg_AttrID = m; return boopsi_do_super(cl, obj, (Msg)&g); }
        return boopsi_do_super(cl, obj, msg);
    }
    if ((mid & 0xffff0000UL) == 0x9d510000UL) {
        APTR in = mui_list_inner(obj);
        if (in && in != obj) return boopsi_do_method(in, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

static Tag nfloattext_map_attr(Tag t) {
    switch (t) {
        case MCC_NFA_Text:      return MUIA_Floattext_Text;
        case MCC_NFA_SkipChars: return MUIA_Floattext_SkipChars;
        case MCC_NFA_TabSize:   return MUIA_Floattext_TabSize;
        case MCC_NFA_Justify:   return MUIA_Floattext_Justify;
        default: return nlist_map_attr(t);
    }
}

static IPTR nfloattext_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)mcc_super_translated(cl, obj, msg, nfloattext_map_attr);
        if (o) mui_list_set_nlist_mode(o, TRUE);
        return (IPTR)o;
    }
    if (mid == OM_SET || mid == OM_UPDATE) return mcc_super_translated(cl, obj, msg, nfloattext_map_attr);
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        Tag m = nfloattext_map_attr(og->opg_AttrID);
        if (m) { struct opGet g = *og; g.opg_AttrID = m; return boopsi_do_super(cl, obj, (Msg)&g); }
        return boopsi_do_super(cl, obj, msg);
    }
    return nlist_common(cl, obj, msg);
}

static IPTR nbalance_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    if (msg[0] == OM_GET && ((struct opGet *)msg)->opg_AttrID == MCC_NBA_Pointer) {
        *((struct opGet *)msg)->opg_Storage = 0;
        return 1;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* BetterString.mcc / Textinput.mcc                                           */
/* ========================================================================= */
typedef struct { LONG columns; UBYTE noinput, stayactive, selectonactive, nonotify; char inactive[64]; } bs_data_t;

struct MCCP_BS_Insert { ULONG MethodID; STRPTR text; LONG pos; };

static void bs_parse(bs_data_t *d, struct TagItem *tags) {
    struct TagItem *p = tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        switch (ti->ti_Tag) {
            case MCC_BSA_Columns:        d->columns = (LONG)ti->ti_Data; break;
            case MCC_BSA_NoInput:        d->noinput = ti->ti_Data ? 1 : 0; break;
            case MCC_BSA_StayActive:     d->stayactive = ti->ti_Data ? 1 : 0; break;
            case MCC_BSA_SelectOnActive: d->selectonactive = ti->ti_Data ? 1 : 0; break;
            case MCC_BSA_NoNotify:       d->nonotify = ti->ti_Data ? 1 : 0; break;
            case MCC_BSA_InactiveContents:
                d->inactive[0] = '\0';
                if (ti->ti_Data) wb_strncpy(d->inactive, (const char *)(uintptr_t)ti->ti_Data, sizeof(d->inactive) - 1);
                break;
            default: break;
        }
    }
}

static IPTR bs_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        bs_data_t *d = (bs_data_t *)INST_DATA(cl, o);
        bs_parse(d, ((struct opSet *)msg)->ops_AttrList);
        if (d->inactive[0]) mui_set(o, MUIA_String_Placeholder, (IPTR)(uintptr_t)d->inactive);
        return (IPTR)o;
    }
    bs_data_t *d = (bs_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        bs_parse(d, ((struct opSet *)msg)->ops_AttrList);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        switch (og->opg_AttrID) {
            case MCC_BSA_Columns:    *og->opg_Storage = (IPTR)d->columns; return 1;
            case MCC_BSA_NoInput:    *og->opg_Storage = (IPTR)d->noinput; return 1;
            case MCC_BSA_StayActive: *og->opg_Storage = (IPTR)d->stayactive; return 1;
            case MCC_BSA_SelectSize: *og->opg_Storage = 0; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_AskMinMax) {
        IPTR r = boopsi_do_super(cl, obj, msg);
        if (d->columns > 0) {
            struct MUI_MinMax *mm = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
            LONG cw = mw_text_w(obj, "n");
            if (cw <= 0) cw = 8;
            LONG want = cw * d->columns + 8;
            if (mm->DefWidth < want) mm->DefWidth = (WORD)want;
            if (mm->MinWidth < want) mm->MinWidth = (WORD)want;
        }
        return r;
    }
    if (mid == MUIM_HandleInput && d->noinput) {
        struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
        if (im && (im->Class == IDCMP_VANILLAKEY)) return 0;
    }
    if (mid == MCC_BSM_Insert) {
        struct MCCP_BS_Insert *ins = (struct MCCP_BS_Insert *)msg;
        IPTR cur = 0, bpos = 0;
        mui_get(obj, MUIA_String_Contents, &cur);
        mui_get(obj, MUIA_String_BufferPos, &bpos);
        const char *s = cur ? (const char *)(uintptr_t)cur : "";
        const char *add = ins->text ? (const char *)ins->text : "";
        size_t sl = wb_strlen(s), al = wb_strlen(add);
        LONG at = ins->pos;
        if (at == MCC_BSV_Insert_BufferPos) at = (LONG)bpos;
        else if (at == MCC_BSV_Insert_EndOfString || at > (LONG)sl) at = (LONG)sl;
        if (at < 0) at = 0;
        char *nb = (char *)wb_malloc(sl + al + 1);
        if (!nb) return 0;
        wb_memcpy(nb, s, (size_t)at);
        wb_memcpy(nb + at, add, al);
        wb_memcpy(nb + at + al, s + at, sl - (size_t)at);
        nb[sl + al] = '\0';
        mui_set(obj, MUIA_String_Contents, (IPTR)(uintptr_t)nb);
        mui_set(obj, MUIA_String_BufferPos, (IPTR)(at + (LONG)al));
        wb_free(nb);
        return 1;
    }
    if (mid == MCC_BSM_FileNameStart) {
        IPTR cur = 0;
        mui_get(obj, MUIA_String_Contents, &cur);
        const char *s = cur ? (const char *)(uintptr_t)cur : "";
        LONG st = 0;
        for (LONG i = 0; s[i]; i++) if (s[i] == '/' || s[i] == ':') st = i + 1;
        return (IPTR)st;
    }
    if (mid == MCC_BSM_ClearSelected || mid == MCC_BSM_DoAction) return 0;
    return boopsi_do_super(cl, obj, msg);
}

static IPTR textinput_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* TextEditor.mcc                                                             */
/* ========================================================================= */
typedef struct {
    char **lines;
    LONG n, cap;
    LONG cx, cy;           /* cursor column / line */
    LONG top, leftc;       /* first visible line / first visible column */
    LONG ax, ay;           /* mark anchor */
    LONG rows, cols, tabsize, visible;
    UBYTE marked, readonly, changed, active, quiet, dragging, fixed;
    APTR slider;
    char *export_cache;
    char *undo;
    char *redo;
} te_data_t;

static char *g_te_clip;

struct MCCP_TE_InsertText { ULONG MethodID; STRPTR text; LONG pos; };
struct MCCP_TE_MarkText   { ULONG MethodID; LONG start_x, start_y, stop_x, stop_y; };
struct MCCP_TE_BlockInfo  { ULONG MethodID; ULONG *startx, *starty, *stopx, *stopy; };
struct MCCP_TE_Search     { ULONG MethodID; STRPTR string; ULONG flags; };
struct MCCP_TE_Replace    { ULONG MethodID; STRPTR newstring; ULONG flags; };
struct MCCP_TE_ARexxCmd   { ULONG MethodID; STRPTR command; };
struct MCCP_TE_ExportBlock{ ULONG MethodID; ULONG flags; };

static BOOL te_reserve(te_data_t *d, LONG need) {
    if (need <= d->cap) return TRUE;
    LONG nc = d->cap ? d->cap * 2 : 32;
    while (nc < need) nc *= 2;
    char **nl = (char **)wb_zalloc((size_t)nc * sizeof(char *));
    if (!nl) return FALSE;
    if (d->lines) { wb_memcpy(nl, d->lines, (size_t)d->n * sizeof(char *)); wb_free(d->lines); }
    d->lines = nl;
    d->cap = nc;
    return TRUE;
}

static void te_free_lines(te_data_t *d) {
    for (LONG i = 0; i < d->n; i++) if (d->lines[i]) wb_free(d->lines[i]);
    d->n = 0;
}

static char *te_dup_n(const char *s, size_t n) {
    char *r = (char *)wb_malloc(n + 1);
    if (r) { if (n) wb_memcpy(r, s, n); r[n] = '\0'; }
    return r;
}

static LONG te_len(te_data_t *d, LONG y) { return (y >= 0 && y < d->n && d->lines[y]) ? (LONG)wb_strlen(d->lines[y]) : 0; }

static void te_set_text(te_data_t *d, const char *s) {
    te_free_lines(d);
    if (!s) s = "";
    const char *p = s;
    for (;;) {
        const char *e = p;
        while (*e && *e != '\n') e++;
        size_t len = (size_t)(e - p);
        if (len && p[len - 1] == '\r') len--;
        if (!te_reserve(d, d->n + 1)) break;
        d->lines[d->n++] = te_dup_n(p, len);
        if (!*e) break;
        p = e + 1;
        if (!*p) break;   /* trailing newline does not create an extra empty line */
    }
    if (d->n == 0 && te_reserve(d, 1)) d->lines[d->n++] = te_dup_n("", 0);
    d->cx = d->cy = d->top = d->leftc = 0;
    d->marked = 0;
}

static char *te_export_range(te_data_t *d, LONG x0, LONG y0, LONG x1, LONG y1, BOOL vec) {
    size_t total = 1;
    for (LONG y = y0; y <= y1 && y < d->n; y++) total += (size_t)te_len(d, y) + 1;
    char *out = vec ? mcc_vec_alloc(total) : (char *)wb_malloc(total);
    if (!out) return NULL;
    size_t o = 0;
    for (LONG y = y0; y <= y1 && y < d->n; y++) {
        LONG l = te_len(d, y);
        LONG a = (y == y0) ? x0 : 0;
        LONG b = (y == y1) ? x1 : l;
        if (a > l) a = l;
        if (b > l) b = l;
        if (b > a) { wb_memcpy(out + o, d->lines[y] + a, (size_t)(b - a)); o += (size_t)(b - a); }
        if (y != y1) out[o++] = '\n';
    }
    out[o] = '\0';
    return out;
}

static char *te_export_all(te_data_t *d, BOOL vec) {
    char *r = te_export_range(d, 0, 0, te_len(d, d->n - 1), d->n - 1, vec);
    if (!r) return NULL;
    /* Exported text always ends with a newline (matches TextEditor.mcc). */
    size_t l = wb_strlen(r);
    if (l == 0 || r[l - 1] == '\n') return r;
    char *r2 = vec ? mcc_vec_alloc(l + 2) : (char *)wb_malloc(l + 2);
    if (!r2) return r;
    wb_memcpy(r2, r, l); r2[l] = '\n'; r2[l + 1] = '\0';
#ifdef PFS3_FREESTANDING
    if (vec) exec_free_vec(r); else wb_free(r);
#else
    wb_free(r);
#endif
    return r2;
}

static void te_order_mark(te_data_t *d, LONG *x0, LONG *y0, LONG *x1, LONG *y1) {
    if (d->ay < d->cy || (d->ay == d->cy && d->ax <= d->cx)) { *x0 = d->ax; *y0 = d->ay; *x1 = d->cx; *y1 = d->cy; }
    else { *x0 = d->cx; *y0 = d->cy; *x1 = d->ax; *y1 = d->ay; }
}

static void te_delete_range(te_data_t *d, LONG x0, LONG y0, LONG x1, LONG y1) {
    if (y0 < 0 || y1 >= d->n) return;
    LONG l0 = te_len(d, y0), l1 = te_len(d, y1);
    if (x0 > l0) x0 = l0;
    if (x1 > l1) x1 = l1;
    size_t nl = (size_t)x0 + (size_t)(l1 - x1);
    char *joined = (char *)wb_malloc(nl + 1);
    if (!joined) return;
    wb_memcpy(joined, d->lines[y0], (size_t)x0);
    wb_memcpy(joined + x0, d->lines[y1] + x1, (size_t)(l1 - x1));
    joined[nl] = '\0';
    for (LONG y = y0; y <= y1; y++) if (d->lines[y]) wb_free(d->lines[y]);
    d->lines[y0] = joined;
    LONG rm = y1 - y0;
    if (rm > 0) {
        for (LONG y = y0 + 1; y + rm < d->n; y++) d->lines[y] = d->lines[y + rm];
        d->n -= rm;
    }
    d->cx = x0; d->cy = y0;
}

static void te_insert_str(te_data_t *d, const char *s) {
    if (!s) return;
    LONG ts = d->tabsize > 0 ? d->tabsize : 4;
    while (*s) {
        if (*s == '\r') { s++; continue; }
        if (*s == '\n') {
            LONG l = te_len(d, d->cy);
            if (d->cx > l) d->cx = l;
            if (!te_reserve(d, d->n + 1)) return;
            char *tail = te_dup_n(d->lines[d->cy] + d->cx, (size_t)(l - d->cx));
            d->lines[d->cy][d->cx] = '\0';
            for (LONG y = d->n; y > d->cy + 1; y--) d->lines[y] = d->lines[y - 1];
            d->lines[d->cy + 1] = tail ? tail : te_dup_n("", 0);
            d->n++;
            d->cy++; d->cx = 0;
            s++;
            continue;
        }
        /* gather a run of ordinary characters */
        char run[256];
        LONG rn = 0;
        while (*s && *s != '\n' && *s != '\r' && rn < (LONG)sizeof(run) - 16) {
            if (*s == '\t') { LONG sp = ts - ((d->cx + rn) % ts); while (sp-- > 0) run[rn++] = ' '; }
            else if ((UBYTE)*s >= 32) run[rn++] = *s;
            s++;
        }
        if (rn == 0) continue;
        LONG l = te_len(d, d->cy);
        if (d->cx > l) d->cx = l;
        char *nl = (char *)wb_malloc((size_t)(l + rn + 1));
        if (!nl) return;
        wb_memcpy(nl, d->lines[d->cy], (size_t)d->cx);
        wb_memcpy(nl + d->cx, run, (size_t)rn);
        wb_memcpy(nl + d->cx + rn, d->lines[d->cy] + d->cx, (size_t)(l - d->cx));
        nl[l + rn] = '\0';
        wb_free(d->lines[d->cy]);
        d->lines[d->cy] = nl;
        d->cx += rn;
    }
}

static void te_visible_lines(APTR obj, te_data_t *d) {
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    LONG lh = mw_font_h(obj) + 1;
    d->visible = lh > 0 ? h / lh : 1;
    if (d->visible < 1) d->visible = 1;
}

static void te_sync_slider(APTR obj, te_data_t *d) {
    (void)obj;
    if (d->slider) mw_prop_update_quiet(d->slider, d->n, d->visible, d->top);
}

static void te_ensure_cursor(APTR obj, te_data_t *d) {
    if (d->cy < 0) d->cy = 0;
    if (d->cy >= d->n) d->cy = d->n - 1;
    LONG l = te_len(d, d->cy);
    if (d->cx > l) d->cx = l;
    if (d->cx < 0) d->cx = 0;
    te_visible_lines(obj, d);
    LONG oldtop = d->top;
    if (d->cy < d->top) d->top = d->cy;
    if (d->cy >= d->top + d->visible) d->top = d->cy - d->visible + 1;
    LONG maxtop = d->n - d->visible;
    if (maxtop < 0) maxtop = 0;
    if (d->top > maxtop) d->top = maxtop;
    if (d->top < 0) d->top = 0;
    /* horizontal scrolling by whole columns */
    struct RastPort *rp = mw_rp(obj);
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    if (d->cx < d->leftc) d->leftc = d->cx;
    while (d->leftc < d->cx && mcc_px(rp, d->lines[d->cy] + d->leftc, d->cx - d->leftc) > w - 10) d->leftc++;
    te_sync_slider(obj, d);
    if (oldtop != d->top) mui_notify_fire(obj, MCC_TEA_Prop_First, (IPTR)d->top);
}

static void te_cursor_moved(APTR obj, te_data_t *d) {
    te_ensure_cursor(obj, d);
    mui_notify_fire(obj, MCC_TEA_CursorX, (IPTR)d->cx);
    mui_notify_fire(obj, MCC_TEA_CursorY, (IPTR)d->cy);
    if (!d->quiet) mw_redraw(obj);
}

static void te_snapshot(te_data_t *d) {
    if (d->undo) wb_free(d->undo);
    d->undo = te_export_range(d, 0, 0, te_len(d, d->n - 1), d->n - 1, FALSE);
    if (d->redo) { wb_free(d->redo); d->redo = NULL; }
}

static void te_changed(APTR obj, te_data_t *d) {
    BOOL first = d->changed ? FALSE : TRUE;
    d->changed = 1;
    if (first) mui_notify_fire(obj, MCC_TEA_HasChanged, 1);
    mui_notify_fire(obj, MCC_TEA_ContentsChanged, 1);
    mui_notify_fire(obj, MCC_TEA_Prop_Entries, (IPTR)d->n);
    mui_notify_fire(obj, MCC_TEA_UndoAvailable, (IPTR)(d->undo != NULL));
    te_cursor_moved(obj, d);
}

static BOOL te_delete_marked(te_data_t *d) {
    if (!d->marked) return FALSE;
    LONG x0, y0, x1, y1;
    te_order_mark(d, &x0, &y0, &x1, &y1);
    te_delete_range(d, x0, y0, x1, y1);
    d->marked = 0;
    return TRUE;
}

static void te_mark_update(APTR obj, te_data_t *d, BOOL extend, LONG ox, LONG oy) {
    UBYTE was = d->marked;
    if (extend) {
        if (!d->marked) { d->ax = ox; d->ay = oy; }
        d->marked = (d->ax != d->cx || d->ay != d->cy) ? 1 : 0;
    } else {
        d->marked = 0;
    }
    if (was != d->marked) mui_notify_fire(obj, MCC_TEA_AreaMarked, (IPTR)d->marked);
}

static void te_pos_from_mouse(APTR obj, te_data_t *d, LONG mx, LONG my) {
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    LONG lh = mw_font_h(obj) + 1;
    LONG line = d->top + (lh > 0 ? (my - y - 1) / lh : 0);
    if (my < y) line = d->top - 1;
    if (line < 0) line = 0;
    if (line >= d->n) line = d->n - 1;
    d->cy = line;
    struct RastPort *rp = mw_rp(obj);
    LONG l = te_len(d, line), c = d->leftc;
    if (c > l) c = l;
    while (c < l && x + 3 + mcc_px(rp, d->lines[line] + d->leftc, c - d->leftc + 1) - mcc_px(rp, d->lines[line] + c, 1) / 2 <= mx) c++;
    d->cx = c;
}

static ULONG te_search(APTR obj, te_data_t *d, const char *str, ULONG flags) {
    if (!str || !*str) return 0;
    LONG sl = (LONG)wb_strlen(str);
    LONG sy = d->cy, sx = d->cx;
    if (flags & MCC_TEF_Search_FromTop) { sy = 0; sx = 0; }
    for (LONG y = sy; y < d->n; y++) {
        const char *ln = d->lines[y];
        LONG l = te_len(d, y);
        for (LONG x = (y == sy ? sx : 0); x + sl <= l; x++) {
            LONG k = 0;
            while (k < sl) {
                int a = (UBYTE)ln[x + k], b = (UBYTE)str[k];
                if (!(flags & MCC_TEF_Search_CaseSensitive)) { a = mcc_tolower(a); b = mcc_tolower(b); }
                if (a != b) break;
                k++;
            }
            if (k == sl) {
                d->ax = x; d->ay = y; d->cx = x + sl; d->cy = y; d->marked = 1;
                mui_notify_fire(obj, MCC_TEA_AreaMarked, 1);
                te_cursor_moved(obj, d);
                return 1;
            }
        }
    }
    return 0;
}

static void te_parse_tags(APTR obj, te_data_t *d, struct TagItem *tags, BOOL init) {
    struct TagItem *p = tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        IPTR v = ti->ti_Data;
        switch (ti->ti_Tag) {
            case MCC_TEA_Contents:
                te_set_text(d, (const char *)(uintptr_t)v);
                if (!init) { te_cursor_moved(obj, d); mui_notify_fire(obj, MCC_TEA_Prop_Entries, (IPTR)d->n); }
                break;
            case MCC_TEA_ReadOnly:   d->readonly = v ? 1 : 0; break;
            case MCC_TEA_HasChanged: d->changed = v ? 1 : 0; break;
            case MCC_TEA_Quiet:      d->quiet = v ? 1 : 0; if (!d->quiet && !init) mw_redraw(obj); break;
            case MCC_TEA_Rows:       d->rows = (LONG)v; break;
            case MCC_TEA_Columns:    d->cols = (LONG)v; break;
            case MCC_TEA_TabSize:    d->tabsize = (LONG)v > 0 ? (LONG)v : 4; break;
            case MCC_TEA_FixedFont:  d->fixed = v ? 1 : 0; break;
            case MCC_TEA_CursorX:    d->cx = (LONG)v; if (!init) te_cursor_moved(obj, d); break;
            case MCC_TEA_CursorY:    d->cy = (LONG)v; if (!init) te_cursor_moved(obj, d); break;
            case MCC_TEA_Prop_First: {
                LONG nt = (LONG)v;
                LONG maxtop = d->n - d->visible;
                if (maxtop < 0) maxtop = 0;
                if (nt > maxtop) nt = maxtop;
                if (nt < 0) nt = 0;
                if (nt != d->top) {
                    d->top = nt;
                    if (d->cy < d->top) d->cy = d->top;
                    if (d->cy >= d->top + d->visible) d->cy = d->top + d->visible - 1;
                    if (!init) { te_sync_slider(obj, d); mw_redraw(obj); }
                }
                break;
            }
            case MCC_TEA_Slider:
                d->slider = (APTR)(uintptr_t)v;
                if (d->slider) { mw_prop_link(d->slider, obj, MCC_TEA_Prop_First); te_sync_slider(obj, d); }
                break;
            default: break;
        }
    }
}

static BOOL te_key_vanilla(APTR obj, te_data_t *d, struct IntuiMessage *im) {
    UWORD c = im->Code;
    if (mcc_amiga(im)) {
        int k = mcc_tolower((int)c);
        if (k == 'c' || k == 'x') {
            if (!d->marked) return TRUE;
            LONG x0, y0, x1, y1;
            te_order_mark(d, &x0, &y0, &x1, &y1);
            if (g_te_clip) wb_free(g_te_clip);
            g_te_clip = te_export_range(d, x0, y0, x1, y1, FALSE);
            if (k == 'x' && !d->readonly) { te_snapshot(d); te_delete_marked(d); mui_notify_fire(obj, MCC_TEA_AreaMarked, 0); te_changed(obj, d); }
            return TRUE;
        }
        if (k == 'v') {
            if (d->readonly || !g_te_clip) return TRUE;
            te_snapshot(d); te_delete_marked(d); te_insert_str(d, g_te_clip); te_changed(obj, d);
            return TRUE;
        }
        if (k == 'a') {
            d->ax = 0; d->ay = 0; d->cy = d->n - 1; d->cx = te_len(d, d->cy); d->marked = 1;
            mui_notify_fire(obj, MCC_TEA_AreaMarked, 1);
            te_cursor_moved(obj, d);
            return TRUE;
        }
        if (k == 'z' || k == 'y') {
            if (d->readonly) return TRUE;
            char **src = (k == 'z') ? &d->undo : &d->redo;
            char **dst = (k == 'z') ? &d->redo : &d->undo;
            if (!*src) return TRUE;
            char *cur = te_export_range(d, 0, 0, te_len(d, d->n - 1), d->n - 1, FALSE);
            LONG cy = d->cy, cx = d->cx;
            te_set_text(d, *src);
            wb_free(*src); *src = NULL;
            if (*dst) wb_free(*dst);
            *dst = cur;
            d->cy = cy; d->cx = cx;
            mui_notify_fire(obj, MCC_TEA_UndoAvailable, (IPTR)(d->undo != NULL));
            mui_notify_fire(obj, MCC_TEA_RedoAvailable, (IPTR)(d->redo != NULL));
            d->changed = 1;
            mui_notify_fire(obj, MCC_TEA_ContentsChanged, 1);
            te_cursor_moved(obj, d);
            return TRUE;
        }
        return FALSE;
    }
    if (c == 27) { if (mw_winobj(obj)) mui_win_set_active_obj(mw_winobj(obj), NULL); return TRUE; }
    if (d->readonly) return (c >= 32 || c == 13 || c == 8 || c == 127) ? TRUE : FALSE;
    if (c == 13 || c == 10) { te_snapshot(d); te_delete_marked(d); te_insert_str(d, "\n"); te_changed(obj, d); return TRUE; }
    if (c == 8) {
        te_snapshot(d);
        if (!te_delete_marked(d)) {
            if (d->cx > 0) te_delete_range(d, d->cx - 1, d->cy, d->cx, d->cy);
            else if (d->cy > 0) { LONG pl = te_len(d, d->cy - 1); te_delete_range(d, pl, d->cy - 1, 0, d->cy); }
        }
        te_changed(obj, d);
        return TRUE;
    }
    if (c == 127) {
        te_snapshot(d);
        if (!te_delete_marked(d)) {
            LONG l = te_len(d, d->cy);
            if (d->cx < l) te_delete_range(d, d->cx, d->cy, d->cx + 1, d->cy);
            else if (d->cy + 1 < d->n) te_delete_range(d, d->cx, d->cy, 0, d->cy + 1);
        }
        te_changed(obj, d);
        return TRUE;
    }
    if (c == 9) { te_snapshot(d); te_delete_marked(d); te_insert_str(d, "\t"); te_changed(obj, d); return TRUE; }
    if (c >= 32 && c < 256) {
        char s[2]; s[0] = (char)c; s[1] = '\0';
        if (!d->undo || d->marked) te_snapshot(d);
        te_delete_marked(d);
        te_insert_str(d, s);
        te_changed(obj, d);
        return TRUE;
    }
    return FALSE;
}

static BOOL te_key_raw(APTR obj, te_data_t *d, struct IntuiMessage *im) {
    LONG ox = d->cx, oy = d->cy;
    BOOL sh = mcc_shift(im);
    switch (im->Code) {
        case MW_RAW_LEFT:
            if (d->cx > 0) d->cx--; else if (d->cy > 0) { d->cy--; d->cx = te_len(d, d->cy); }
            break;
        case MW_RAW_RIGHT:
            if (d->cx < te_len(d, d->cy)) d->cx++; else if (d->cy + 1 < d->n) { d->cy++; d->cx = 0; }
            break;
        case MW_RAW_UP:   if (d->cy > 0) d->cy--; break;
        case MW_RAW_DOWN: if (d->cy + 1 < d->n) d->cy++; break;
        case MW_RAW_HOME: d->cx = 0; break;
        case MW_RAW_END:  d->cx = te_len(d, d->cy); break;
        case MW_RAW_PGUP: d->cy -= d->visible > 1 ? d->visible - 1 : 1; if (d->cy < 0) d->cy = 0; break;
        case MW_RAW_PGDN: d->cy += d->visible > 1 ? d->visible - 1 : 1; if (d->cy >= d->n) d->cy = d->n - 1; break;
        case MW_RAW_DEL: {
            struct IntuiMessage fake = *im;
            fake.Class = IDCMP_VANILLAKEY; fake.Code = 127;
            return te_key_vanilla(obj, d, &fake);
        }
        default: return FALSE;
    }
    te_mark_update(obj, d, sh, ox, oy);
    te_cursor_moved(obj, d);
    return TRUE;
}

static void te_draw(APTR obj, te_data_t *d) {
    struct RastPort *rp = mw_rp(obj);
    if (!rp) return;
    LONG x, y, w, h;
    mw_inner(obj, &x, &y, &w, &h);
    LONG fh = mw_font_h(obj), lh = fh + 1;
    te_visible_lines(obj, d);
    LONG x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (d->marked) te_order_mark(d, &x0, &y0, &x1, &y1);
    ULONG txt = mui_pen_argb(MPEN_TEXT), mark = mui_pen_argb(MPEN_MARK), marktxt = mui_pen_argb(MPEN_MARKTEXT);
    for (LONG i = 0; i < d->visible && d->top + i < d->n; i++) {
        LONG ln = d->top + i;
        LONG ly = y + 1 + i * lh;
        if (ly + fh > y + h) break;
        const char *s = d->lines[ln];
        LONG l = te_len(d, ln);
        LONG from = d->leftc < l ? d->leftc : l;
        LONG fit = l - from;
        while (fit > 0 && mcc_px(rp, s + from, fit) > w - 4) fit--;
        LONG bl = ly + mcc_baseline(rp, fh);
        if (d->marked && ln >= y0 && ln <= y1) {
            LONG a = (ln == y0) ? x0 : 0, b = (ln == y1) ? x1 : l + 1;
            if (a < from) a = from;
            if (b > from + fit + 1) b = from + fit + 1;
            if (b > a) {
                LONG ax = x + 2 + mcc_px(rp, s + from, a - from);
                LONG bw = (b <= l) ? mcc_px(rp, s + a, b - a) : mcc_px(rp, s + a, l - a) + 6;
                gfx_fill_rect_argb(rp, ax, ly, bw, fh, mark);
            }
        }
        if (fit > 0) {
            if (d->marked && ln >= y0 && ln <= y1) {
                /* draw character runs in marked/unmarked colours */
                LONG a = (ln == y0) ? x0 : 0, b = (ln == y1) ? x1 : l;
                for (LONG k = from; k < from + fit; k++) {
                    BOOL in = (k >= a && k < b);
                    gfx_draw_text_argb(rp, x + 2 + mcc_px(rp, s + from, k - from), bl, s + k, 1, in ? marktxt : txt, 0, FALSE);
                }
            } else {
                gfx_draw_text_argb(rp, x + 2, bl, s + from, (int)fit, txt, 0, FALSE);
            }
        }
        if (d->active && ln == d->cy && d->cx >= from) {
            LONG cxp = x + 2 + mcc_px(rp, s + from, d->cx - from);
            LONG cw = d->cx < l ? mcc_px(rp, s + d->cx, 1) : 6;
            if (cw < 2) cw = 6;
            if (cxp < x + w) {
                gfx_fill_rect_argb(rp, cxp, ly, cw, fh, mui_pen_argb(MPEN_FILL));
                if (d->cx < l) gfx_draw_text_argb(rp, cxp, bl, s + d->cx, 1, mui_pen_argb(MPEN_SHINE), 0, FALSE);
            }
        }
    }
}

static ULONG te_arexx(APTR obj, te_data_t *d, const char *cmd) {
    if (!cmd) return 0;
    while (*cmd == ' ') cmd++;
    char word[24];
    LONG n = 0;
    while (cmd[n] && cmd[n] != ' ' && n < (LONG)sizeof(word) - 1) { word[n] = (char)mcc_tolower((UBYTE)cmd[n]); n++; }
    word[n] = '\0';
    const char *arg = cmd + n;
    while (*arg == ' ') arg++;
    if (!wb_strcmp(word, "clear")) { te_snapshot(d); te_set_text(d, ""); te_changed(obj, d); return 1; }
    if (!wb_strcmp(word, "gotoline")) { d->cy = (LONG)wb_atoi(arg) - 1; d->cx = 0; te_cursor_moved(obj, d); return 1; }
    if (!wb_strcmp(word, "gotocolumn")) { d->cx = (LONG)wb_atoi(arg) - 1; te_cursor_moved(obj, d); return 1; }
    if (!wb_strcmp(word, "insert") || !wb_strcmp(word, "text")) {
        if (d->readonly) return 0;
        te_snapshot(d); te_insert_str(d, arg); te_changed(obj, d); return 1;
    }
    if (!wb_strcmp(word, "line")) {
        LONG dl = (LONG)wb_atoi(arg);
        d->cy += dl; te_cursor_moved(obj, d); return 1;
    }
    if (!wb_strcmp(word, "selectall")) {
        d->ax = 0; d->ay = 0; d->cy = d->n - 1; d->cx = te_len(d, d->cy); d->marked = 1; te_cursor_moved(obj, d); return 1;
    }
    if (!wb_strcmp(word, "selectnone")) { d->marked = 0; te_cursor_moved(obj, d); return 1; }
    if (!wb_strcmp(word, "undo") || !wb_strcmp(word, "redo")) {
        struct IntuiMessage fake;
        wb_memset(&fake, 0, sizeof(fake));
        fake.Class = IDCMP_VANILLAKEY; fake.Code = (UWORD)(word[0] == 'u' ? 'z' : 'y'); fake.Qualifier = IEQUALIFIER_LCOMMAND;
        te_key_vanilla(obj, d, &fake);
        return 1;
    }
    return 0;
}

static IPTR te_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        te_data_t *d = (te_data_t *)INST_DATA(cl, o);
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
        d->tabsize = 4;
        te_set_text(d, "");
        te_parse_tags(o, d, tags, TRUE);
        mui_area_priv_t *ap = mui_ap(o);
        if (ap) {
            if (!GetTagData(MUIA_Background, 0, tags)) ap->bg = MUII_TextBack;
            if (!GetTagData(MUIA_Frame, 0, tags)) ap->frame = MUIV_Frame_String;
            ap->cycle_chain = 1;
        }
        return (IPTR)o;
    }
    te_data_t *d = (te_data_t *)INST_DATA(cl, obj);
    switch (mid) {
        case OM_DISPOSE:
            te_free_lines(d);
            if (d->lines) wb_free(d->lines);
            if (d->export_cache) wb_free(d->export_cache);
            if (d->undo) wb_free(d->undo);
            if (d->redo) wb_free(d->redo);
            d->lines = NULL; d->export_cache = d->undo = d->redo = NULL;
            return boopsi_do_super(cl, obj, msg);
        case OM_SET: case OM_UPDATE:
            te_parse_tags(obj, d, ((struct opSet *)msg)->ops_AttrList, FALSE);
            return boopsi_do_super(cl, obj, msg);
        case OM_GET: {
            struct opGet *og = (struct opGet *)msg;
            IPTR *s = og->opg_Storage;
            switch (og->opg_AttrID) {
                case MCC_TEA_Contents:
                    if (d->export_cache) wb_free(d->export_cache);
                    d->export_cache = te_export_all(d, FALSE);
                    *s = (IPTR)(uintptr_t)d->export_cache; return 1;
                case MCC_TEA_CursorX:       *s = (IPTR)d->cx; return 1;
                case MCC_TEA_CursorY:       *s = (IPTR)d->cy; return 1;
                case MCC_TEA_HasChanged:    *s = (IPTR)d->changed; return 1;
                case MCC_TEA_ReadOnly:      *s = (IPTR)d->readonly; return 1;
                case MCC_TEA_Quiet:         *s = (IPTR)d->quiet; return 1;
                case MCC_TEA_AreaMarked:    *s = (IPTR)d->marked; return 1;
                case MCC_TEA_UndoAvailable: *s = (IPTR)(d->undo != NULL); return 1;
                case MCC_TEA_RedoAvailable: *s = (IPTR)(d->redo != NULL); return 1;
                case MCC_TEA_Prop_Entries:  *s = (IPTR)d->n; return 1;
                case MCC_TEA_Prop_Visible:  *s = (IPTR)d->visible; return 1;
                case MCC_TEA_Prop_First:    *s = (IPTR)d->top; return 1;
                case MCC_TEA_Prop_DeltaFactor: *s = 1; return 1;
                case MCC_TEA_TabSize:       *s = (IPTR)d->tabsize; return 1;
                case MCC_TEA_Rows:          *s = (IPTR)d->rows; return 1;
                case MCC_TEA_Columns:       *s = (IPTR)d->cols; return 1;
                case MCC_TEA_CursorPosition: {
                    LONG pos = 0;
                    for (LONG y = 0; y < d->cy && y < d->n; y++) pos += te_len(d, y) + 1;
                    *s = (IPTR)(pos + d->cx); return 1;
                }
                default: break;
            }
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_AskMinMax: {
            LONG fh = mw_font_h(obj) + 1;
            LONG cw = mw_text_w(obj, "n");
            if (cw <= 0) cw = 8;
            LONG dw = d->cols > 0 ? d->cols * cw + 8 : 240;
            LONG dh = d->rows > 0 ? d->rows * fh + 4 : fh * 6 + 4;
            mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 64, fh * 2 + 4, dw, dh, MUI_MAXMAX, MUI_MAXMAX);
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_Draw:
            boopsi_do_super(cl, obj, msg);
            te_draw(obj, d);
            te_sync_slider(obj, d);
            return 0;
        case MUIM_GoActive:   d->active = 1; mw_redraw(obj); return 1;
        case MUIM_GoInactive: d->active = 0; d->dragging = 0; mw_redraw(obj); return 1;
        case MUIM_HandleInput: {
            struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
            mui_area_priv_t *ap = mui_ap(obj);
            if (!im || (ap && ap->disabled)) return 0;
            if (im->Class == IDCMP_RAWKEY && (im->Code == MW_RAW_WHEEL_UP || im->Code == MW_RAW_WHEEL_DOWN) && mw_inside(obj, im->MouseX, im->MouseY)) {
                struct TagItem t[2];
                t[0].ti_Tag = MCC_TEA_Prop_First; t[0].ti_Data = (IPTR)(d->top + (im->Code == MW_RAW_WHEEL_UP ? -3 : 3));
                t[1].ti_Tag = TAG_DONE; t[1].ti_Data = 0;
                te_parse_tags(obj, d, t, FALSE);
                mui_notify_fire(obj, MCC_TEA_Prop_First, (IPTR)d->top);
                return 1;
            }
            if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN) {
                if (!mw_inside(obj, im->MouseX, im->MouseY)) return 0;
                LONG ox = d->cx, oy = d->cy;
                if (mw_winobj(obj)) mui_win_set_active_obj(mw_winobj(obj), obj); else d->active = 1;
                te_pos_from_mouse(obj, d, im->MouseX, im->MouseY);
                te_mark_update(obj, d, mcc_shift(im), ox, oy);
                if (!d->marked) { d->ax = d->cx; d->ay = d->cy; }
                d->dragging = 1;
                te_cursor_moved(obj, d);
                return 1;
            }
            if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && d->dragging) { d->dragging = 0; return 1; }
            if (im->Class == IDCMP_MOUSEMOVE && d->dragging) {
                te_pos_from_mouse(obj, d, im->MouseX, im->MouseY);
                UBYTE was = d->marked;
                d->marked = (d->ax != d->cx || d->ay != d->cy) ? 1 : 0;
                if (was != d->marked) mui_notify_fire(obj, MCC_TEA_AreaMarked, (IPTR)d->marked);
                te_cursor_moved(obj, d);
                return 1;
            }
            if (!d->active) return 0;
            if (im->Class == IDCMP_RAWKEY && !(im->Code & 0x80)) return te_key_raw(obj, d, im) ? 1 : 0;
            if (im->Class == IDCMP_VANILLAKEY) return te_key_vanilla(obj, d, im) ? 1 : 0;
            return 0;
        }
        case MCC_TEM_ClearText:
            te_snapshot(d);
            te_set_text(d, "");
            te_changed(obj, d);
            return 1;
        case MCC_TEM_InsertText: {
            struct MCCP_TE_InsertText *it = (struct MCCP_TE_InsertText *)msg;
            if (it->pos == MCC_TEV_InsertText_Top) { d->cx = 0; d->cy = 0; }
            else if (it->pos == MCC_TEV_InsertText_Bottom) { d->cy = d->n - 1; d->cx = te_len(d, d->cy); }
            te_snapshot(d);
            te_insert_str(d, (const char *)it->text);
            te_changed(obj, d);
            return 1;
        }
        case MCC_TEM_ExportText:
            return (IPTR)(uintptr_t)te_export_all(d, TRUE);
        case MCC_TEM_ExportBlock: {
            if (!d->marked) return 0;
            LONG x0, y0, x1, y1;
            te_order_mark(d, &x0, &y0, &x1, &y1);
            return (IPTR)(uintptr_t)te_export_range(d, x0, y0, x1, y1, TRUE);
        }
        case MCC_TEM_MarkText: {
            struct MCCP_TE_MarkText *mt = (struct MCCP_TE_MarkText *)msg;
            d->ax = mt->start_x; d->ay = mt->start_y; d->cx = mt->stop_x; d->cy = mt->stop_y;
            if (d->ay < 0) d->ay = 0;
            if (d->ay >= d->n) d->ay = d->n - 1;
            if (d->ax > te_len(d, d->ay)) d->ax = te_len(d, d->ay);
            te_ensure_cursor(obj, d);
            d->marked = (d->ax != d->cx || d->ay != d->cy) ? 1 : 0;
            mui_notify_fire(obj, MCC_TEA_AreaMarked, (IPTR)d->marked);
            te_cursor_moved(obj, d);
            return 1;
        }
        case MCC_TEM_BlockInfo: {
            struct MCCP_TE_BlockInfo *bi = (struct MCCP_TE_BlockInfo *)msg;
            if (!d->marked) return 0;
            LONG x0, y0, x1, y1;
            te_order_mark(d, &x0, &y0, &x1, &y1);
            if (bi->startx) *bi->startx = (ULONG)x0;
            if (bi->starty) *bi->starty = (ULONG)y0;
            if (bi->stopx)  *bi->stopx = (ULONG)x1;
            if (bi->stopy)  *bi->stopy = (ULONG)y1;
            return 1;
        }
        case MCC_TEM_Search: {
            struct MCCP_TE_Search *se = (struct MCCP_TE_Search *)msg;
            return te_search(obj, d, (const char *)se->string, se->flags);
        }
        case MCC_TEM_Replace: {
            struct MCCP_TE_Replace *rp = (struct MCCP_TE_Replace *)msg;
            if (!d->marked || d->readonly) return 0;
            te_snapshot(d);
            te_delete_marked(d);
            te_insert_str(d, (const char *)rp->newstring);
            mui_notify_fire(obj, MCC_TEA_AreaMarked, 0);
            te_changed(obj, d);
            return 1;
        }
        case MCC_TEM_ARexxCmd:
            return te_arexx(obj, d, (const char *)((struct MCCP_TE_ARexxCmd *)msg)->command);
        case MCC_TEM_SetBlock:
            return 0;
        default: break;
    }
    return boopsi_do_super(cl, obj, msg);
}

static IPTR textinputscroll_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* Busy.mcc                                                                   */
/* ========================================================================= */
typedef struct { LONG speed; LONG phase; UBYTE ih_added; struct MUI_InputHandlerNode ihn; } busy_data_t;
#define MCC_BUSYM_Tick (MCC_TAG_BASE + 0x40)

static void busy_ih(APTR obj, busy_data_t *d, BOOL add) {
    APTR app = mw_appobj(obj);
    if (!app) return;
    if (add && !d->ih_added && d->speed > 0) {
        wb_memset(&d->ihn, 0, sizeof(d->ihn));
        d->ihn.ihn_Object = obj;
        d->ihn.ihn_Method = MCC_BUSYM_Tick;
        d->ihn.ihn_Flags = MUIIHNF_TIMER;
        d->ihn.ihn_Signals = (ULONG)d->speed;
        struct MUIP_Application_IH m = { MUIM_Application_AddInputHandler, &d->ihn };
        boopsi_do_method(app, (Msg)&m);
        d->ih_added = 1;
    } else if (!add && d->ih_added) {
        struct MUIP_Application_IH m = { MUIM_Application_RemInputHandler, &d->ihn };
        boopsi_do_method(app, (Msg)&m);
        d->ih_added = 0;
    }
}

static IPTR busy_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        busy_data_t *d = (busy_data_t *)INST_DATA(cl, o);
        d->speed = (LONG)GetTagData(MCC_BUSYA_Speed, 50, ((struct opSet *)msg)->ops_AttrList);
        mui_area_priv_t *ap = mui_ap(o);
        if (ap && !GetTagData(MUIA_Frame, 0, ((struct opSet *)msg)->ops_AttrList)) ap->frame = MUIV_Frame_Gauge;
        return (IPTR)o;
    }
    busy_data_t *d = (busy_data_t *)INST_DATA(cl, obj);
    switch (mid) {
        case OM_DISPOSE: busy_ih(obj, d, FALSE); return boopsi_do_super(cl, obj, msg);
        case OM_SET: case OM_UPDATE: {
            struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
            while ((ti = NextTagItem(&p)) != NULL) {
                if (ti->ti_Tag == MCC_BUSYA_Speed) {
                    BOOL shown = mui_ap(obj) && mui_ap(obj)->is_shown;
                    busy_ih(obj, d, FALSE);
                    d->speed = (LONG)ti->ti_Data;
                    if (shown) busy_ih(obj, d, TRUE);
                    mw_redraw(obj);
                }
            }
            return boopsi_do_super(cl, obj, msg);
        }
        case OM_GET:
            if (((struct opGet *)msg)->opg_AttrID == MCC_BUSYA_Speed) { *((struct opGet *)msg)->opg_Storage = (IPTR)d->speed; return 1; }
            return boopsi_do_super(cl, obj, msg);
        case MUIM_Show: { IPTR r = boopsi_do_super(cl, obj, msg); busy_ih(obj, d, TRUE); return r; }
        case MUIM_Hide: busy_ih(obj, d, FALSE); return boopsi_do_super(cl, obj, msg);
        case MCC_BUSYM_Move: case MCC_BUSYM_Tick:
            if (d->speed == MCC_BUSYV_Speed_Off) return 0;
            d->phase = (d->phase + 2) % 32;
            mw_redraw(obj);
            return 1;
        case MUIM_AskMinMax: {
            LONG fh = mw_font_h(obj);
            mw_minmax(obj, (struct MUIP_AskMinMax *)msg, 32, fh / 2 + 2, 120, fh / 2 + 4, MUI_MAXMAX, fh + 2);
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_Draw: {
            boopsi_do_super(cl, obj, msg);
            struct RastPort *rp = mw_rp(obj);
            if (!rp) return 0;
            LONG x, y, w, h;
            mw_inner(obj, &x, &y, &w, &h);
            if (w <= 0 || h <= 0) return 0;
            ULONG fill = mui_pen_argb(MPEN_FILL), half = mui_pen_argb(MPEN_HALFSHINE);
            gfx_fill_rect_argb(rp, x, y, w, h, half);
            if (d->speed == MCC_BUSYV_Speed_Off) return 0;
            /* slanted barber-pole stripes: 16px period, each row offset by one pixel */
            for (LONG row = 0; row < h; row++) {
                LONG off = (d->phase + row) % 16;
                for (LONG sx = -16 + off; sx < w; sx += 16) {
                    LONG a = sx < 0 ? 0 : sx, b = sx + 8 > w ? w : sx + 8;
                    if (b > a) gfx_fill_rect_argb(rp, x + a, y + row, b - a, 1, fill);
                }
            }
            return 0;
        }
        default: break;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* Lamp.mcc                                                                   */
/* ========================================================================= */
typedef struct { LONG type; ULONG argb; LONG colortype; } lamp_data_t;

static ULONG lamp_index_argb(LONG idx) {
    static const ULONG tab[12] = {
        0xFF505050U, /* Off */           0xFF20C030U, /* Ok */
        0xFFF0C020U, /* Warning */       0xFFE02020U, /* Error */
        0xFF900090U, /* FatalError */    0xFF2060F0U, /* Processing */
        0xFF20C0E0U, /* LookingUp */     0xFFE07020U, /* Connecting */
        0xFF30E0A0U, /* SendingData */   0xFF60A0FFU, /* ReceivingData */
        0xFFA0A0FFU, /* LoadingData */   0xFFFF80C0U  /* SavingData */
    };
    if (idx < 0 || idx > 11) idx = 0;
    return tab[idx];
}

static void lamp_parse(APTR obj, lamp_data_t *d, struct TagItem *tags) {
    struct TagItem *p = tags, *ti;
    BOOL ch = FALSE;
    while ((ti = NextTagItem(&p)) != NULL) {
        IPTR v = ti->ti_Data;
        switch (ti->ti_Tag) {
            case MCC_LAMPA_Type: d->type = (LONG)v; ch = TRUE; break;
            case MCC_LAMPA_Color:
                if (v < 256) { d->argb = lamp_index_argb((LONG)v); d->colortype = 1; }
                else {
                    const ULONG *rgb = (const ULONG *)(uintptr_t)v;
                    d->argb = 0xFF000000U | ((rgb[0] >> 24) << 16) | ((rgb[1] >> 24) << 8) | (rgb[2] >> 24);
                    d->colortype = 0;
                }
                ch = TRUE;
                break;
            case MCC_LAMPA_Red:   d->argb = (d->argb & 0xFF00FFFFU) | (((ULONG)v >> 24) << 16); ch = TRUE; break;
            case MCC_LAMPA_Green: d->argb = (d->argb & 0xFFFF00FFU) | (((ULONG)v >> 24) << 8); ch = TRUE; break;
            case MCC_LAMPA_Blue:  d->argb = (d->argb & 0xFFFFFF00U) | ((ULONG)v >> 24); ch = TRUE; break;
            case MCC_LAMPA_PenSpec:
                if (v) { d->argb = mui_parse_penspec((const char *)(uintptr_t)v, d->argb); d->colortype = 2; ch = TRUE; }
                break;
            case MCC_LAMPA_ColorType: d->colortype = (LONG)v; ch = TRUE; break;
            default: break;
        }
    }
    if (ch) mw_redraw(obj);
}

static IPTR lamp_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        lamp_data_t *d = (lamp_data_t *)INST_DATA(cl, o);
        d->type = 2;
        d->argb = lamp_index_argb(0);
        d->colortype = 1;
        lamp_parse(o, d, ((struct opSet *)msg)->ops_AttrList);
        return (IPTR)o;
    }
    lamp_data_t *d = (lamp_data_t *)INST_DATA(cl, obj);
    switch (mid) {
        case OM_SET: case OM_UPDATE:
            lamp_parse(obj, d, ((struct opSet *)msg)->ops_AttrList);
            return boopsi_do_super(cl, obj, msg);
        case OM_GET: {
            struct opGet *og = (struct opGet *)msg;
            switch (og->opg_AttrID) {
                case MCC_LAMPA_Type:      *og->opg_Storage = (IPTR)d->type; return 1;
                case MCC_LAMPA_ColorType: *og->opg_Storage = (IPTR)d->colortype; return 1;
                case MCC_LAMPA_Red:       *og->opg_Storage = (IPTR)(((d->argb >> 16) & 0xFF) * 0x01010101U); return 1;
                case MCC_LAMPA_Green:     *og->opg_Storage = (IPTR)(((d->argb >> 8) & 0xFF) * 0x01010101U); return 1;
                case MCC_LAMPA_Blue:      *og->opg_Storage = (IPTR)((d->argb & 0xFF) * 0x01010101U); return 1;
                default: break;
            }
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_AskMinMax: {
            LONG s = d->type + 5;
            if (s < 4) s = 4;
            mw_minmax(obj, (struct MUIP_AskMinMax *)msg, s + 2, s + 2, s + 2, s + 2, s + 2, s + 2);
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_Draw: {
            boopsi_do_super(cl, obj, msg);
            struct RastPort *rp = mw_rp(obj);
            if (!rp || d->colortype == 3) return 0;
            LONG x, y, w, h;
            mw_inner(obj, &x, &y, &w, &h);
            LONG s = d->type + 5;
            if (s > w) s = w;
            if (s > h) s = h;
            LONG lx = x + (w - s) / 2, ly = y + (h - s) / 2;
            gfx_fill_rect_argb(rp, lx, ly, s, s, mui_pen_argb(MPEN_SHADOW));
            if (s > 2) {
                gfx_fill_rect_argb(rp, lx + 1, ly + 1, s - 2, s - 2, d->argb);
                ULONG hi = d->argb | 0xFF404040U;
                if (s > 5) gfx_fill_rect_argb(rp, lx + 2, ly + 2, (s - 4) / 2, (s - 4) / 2 > 0 ? 1 : 0, hi);
            }
            return 0;
        }
        default: break;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* Urltext.mcc / Hyperlink.mcc                                                */
/* ========================================================================= */
typedef struct { char *url; char *text; char *tip; UBYTE visited, armed, hover; } url_data_t;

static void url_parse(APTR obj, url_data_t *d, struct TagItem *tags) {
    struct TagItem *p = tags, *ti;
    BOOL ch = FALSE;
    while ((ti = NextTagItem(&p)) != NULL) {
        const char *s = (const char *)(uintptr_t)ti->ti_Data;
        switch (ti->ti_Tag) {
            case MCC_URLA_Url: case MCC_HLA_URI: mw_set_str(&d->url, s); ch = TRUE; break;
            case MCC_URLA_Text: case MUIA_Text_Contents: mw_set_str(&d->text, s); ch = TRUE; break;
            case MCC_HLA_HoverTip: mw_set_str(&d->tip, s); break;
            default: break;
        }
    }
    if (ch) mw_redraw(obj);
}

static const char *url_label(url_data_t *d) {
    if (d->text && d->text[0]) return d->text;
    return d->url ? d->url : "";
}

static IPTR url_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        url_data_t *d = (url_data_t *)INST_DATA(cl, o);
        url_parse(o, d, ((struct opSet *)msg)->ops_AttrList);
        mui_area_priv_t *ap = mui_ap(o);
        if (ap) {
            ap->cycle_chain = 1;
            if (d->url && !ap->short_help[0]) wb_strncpy(ap->short_help, d->tip ? d->tip : d->url, sizeof(ap->short_help) - 1);
        }
        return (IPTR)o;
    }
    url_data_t *d = (url_data_t *)INST_DATA(cl, obj);
    switch (mid) {
        case OM_DISPOSE:
            if (d->url) wb_free(d->url);
            if (d->text) wb_free(d->text);
            if (d->tip) wb_free(d->tip);
            d->url = d->text = d->tip = NULL;
            return boopsi_do_super(cl, obj, msg);
        case OM_SET: case OM_UPDATE:
            url_parse(obj, d, ((struct opSet *)msg)->ops_AttrList);
            return boopsi_do_super(cl, obj, msg);
        case OM_GET: {
            struct opGet *og = (struct opGet *)msg;
            switch (og->opg_AttrID) {
                case MCC_URLA_Url: case MCC_HLA_URI: *og->opg_Storage = (IPTR)(uintptr_t)d->url; return 1;
                case MCC_URLA_Text: case MUIA_Text_Contents: *og->opg_Storage = (IPTR)(uintptr_t)url_label(d); return 1;
                default: break;
            }
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_AskMinMax: {
            LONG tw = mw_text_w(obj, url_label(d)), fh = mw_font_h(obj);
            mw_minmax(obj, (struct MUIP_AskMinMax *)msg, tw + 2, fh + 2, tw + 2, fh + 2, MUI_MAXMAX, fh + 2);
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_Draw: {
            boopsi_do_super(cl, obj, msg);
            struct RastPort *rp = mw_rp(obj);
            if (!rp) return 0;
            LONG x, y, w, h;
            mw_inner(obj, &x, &y, &w, &h);
            const char *s = url_label(d);
            LONG n = (LONG)wb_strlen(s), fh = mw_font_h(obj);
            while (n > 0 && mcc_px(rp, s, n) > w - 2) n--;
            ULONG col = d->armed ? 0xFFD02020U : (d->visited ? 0xFF8030A0U : 0xFF2050D0U);
            LONG ty = y + (h - fh) / 2;
            LONG bl = ty + mcc_baseline(rp, fh);
            if (n > 0) {
                gfx_draw_text_argb(rp, x + 1, bl, s, (int)n, col, 0, FALSE);
                gfx_draw_line_argb(rp, x + 1, bl + 1, x + 1 + mcc_px(rp, s, n) - 1, bl + 1, col);
            }
            return 0;
        }
        case MUIM_HandleInput: {
            struct IntuiMessage *im = ((struct MUIP_HandleInput *)msg)->imsg;
            if (!im) return 0;
            if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTDOWN && mw_inside(obj, im->MouseX, im->MouseY)) {
                d->armed = 1; mw_redraw(obj); return 1;
            }
            if (im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP && d->armed) {
                d->armed = 0;
                if (mw_inside(obj, im->MouseX, im->MouseY)) {
                    d->visited = 1;
                    mcc_open_url(d->url);
                    mui_notify_fire(obj, MUIA_Pressed, 0);
                }
                mw_redraw(obj);
                return 1;
            }
            return 0;
        }
        default: break;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* TheButton.mcc                                                              */
/* ========================================================================= */
typedef struct {
    char label[64];
    char pic[256];
    LONG viewmode;
    ULONG id, flags;
    APTR bar;
    ULONG *argb; LONG pw, ph; UBYTE pic_tried, flat;
} tbu_data_t;

#define TBU_GLYPH 24

static void tbu_load_pic(tbu_data_t *d) {
    if (d->pic_tried) return;
    d->pic_tried = 1;
    if (!d->pic[0]) return;
    dt_object_t *dto = NewDTObjectA(d->pic, NULL);
    if (!dto) return;
    if (dto->pic_argb && dto->pic_w > 0 && dto->pic_h > 0) {
        if (dto->pic_w > TBU_GLYPH * 2 || dto->pic_h > TBU_GLYPH * 2) {
            ULONG ow = 0, oh = 0;
            ULONG *tmp = NULL;
            dt_scale_argb_fit(dto->pic_argb, dto->pic_w, dto->pic_h, TBU_GLYPH, TBU_GLYPH, &tmp, &ow, &oh);
            if (tmp) { d->argb = tmp; d->pw = (LONG)ow; d->ph = (LONG)oh; }
        } else {
            size_t sz = (size_t)dto->pic_w * dto->pic_h * sizeof(ULONG);
            d->argb = (ULONG *)wb_malloc(sz);
            if (d->argb) { wb_memcpy(d->argb, dto->pic_argb, sz); d->pw = (LONG)dto->pic_w; d->ph = (LONG)dto->pic_h; }
        }
    }
    DisposeDTObject(dto);
}

static ULONG tbu_glyph_colour(const char *s) {
    static const ULONG pal[8] = { 0xFF3A6EA5U, 0xFF4E9A06U, 0xFFC4A000U, 0xFFCE5C00U,
                                  0xFF75507BU, 0xFF06989AU, 0xFFCC0000U, 0xFF555753U };
    ULONG h = 0;
    while (s && *s) h = h * 31U + (UBYTE)*s++;
    return pal[h & 7U];
}

static void tbu_parse(APTR obj, tbu_data_t *d, struct TagItem *tags) {
    struct TagItem *p = tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        IPTR v = ti->ti_Data;
        switch (ti->ti_Tag) {
            case MCC_TBUA_Label: case MUIA_Text_Contents:
                d->label[0] = '\0';
                if (v) wb_strncpy(d->label, (const char *)(uintptr_t)v, sizeof(d->label) - 1);
                mw_redraw(obj);
                break;
            case MCC_TBUA_ViewMode: d->viewmode = (LONG)v; mw_redraw(obj); break;
            case MCC_TBUA_TheBar:   d->bar = (APTR)(uintptr_t)v; break;
            case MCC_TAG_TBU_PIC:
                d->pic[0] = '\0';
                if (v) wb_strncpy(d->pic, (const char *)(uintptr_t)v, sizeof(d->pic) - 1);
                if (d->argb) { wb_free(d->argb); d->argb = NULL; }
                d->pic_tried = 0;
                break;
            case MCC_TAG_TBU_ID:   d->id = (ULONG)v; break;
            case MCC_TAG_TBU_FLAT: d->flat = v ? 1 : 0; break;
            default: break;
        }
    }
}

static IPTR tbu_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList;
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        tbu_data_t *d = (tbu_data_t *)INST_DATA(cl, o);
        tbu_parse(o, d, tags);
        mui_area_priv_t *ap = mui_ap(o);
        if (ap) {
            if (!GetTagData(MUIA_Frame, 0, tags)) ap->frame = d->flat ? MUIV_Frame_None : MUIV_Frame_Button;
            if (!GetTagData(MUIA_Background, 0, tags)) ap->bg = MUII_ButtonBack;
            if (!GetTagData(MUIA_InputMode, 0, tags)) ap->input_mode = MUIV_InputMode_RelVerify;
            ap->cycle_chain = 1;
            if (d->label[0] && !ap->short_help[0]) wb_strncpy(ap->short_help, d->label, sizeof(ap->short_help) - 1);
        }
        return (IPTR)o;
    }
    tbu_data_t *d = (tbu_data_t *)INST_DATA(cl, obj);
    switch (mid) {
        case OM_DISPOSE:
            if (d->argb) { wb_free(d->argb); d->argb = NULL; }
            return boopsi_do_super(cl, obj, msg);
        case OM_SET: case OM_UPDATE:
            tbu_parse(obj, d, ((struct opSet *)msg)->ops_AttrList);
            return boopsi_do_super(cl, obj, msg);
        case OM_GET: {
            struct opGet *og = (struct opGet *)msg;
            if (og->opg_AttrID == MCC_TBUA_Label)    { *og->opg_Storage = (IPTR)(uintptr_t)d->label; return 1; }
            if (og->opg_AttrID == MCC_TBUA_ViewMode) { *og->opg_Storage = (IPTR)d->viewmode; return 1; }
            if (og->opg_AttrID == MCC_TBUA_TheBar)   { *og->opg_Storage = (IPTR)(uintptr_t)d->bar; return 1; }
            if (og->opg_AttrID == MCC_TAG_TBU_ID)    { *og->opg_Storage = (IPTR)d->id; return 1; }
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_AskMinMax: {
            LONG fh = mw_font_h(obj), tw = mw_text_w(obj, d->label);
            LONG w = 0, h = 0;
            if (d->viewmode != MCC_TBV_ViewMode_Text) { w = TBU_GLYPH; h = TBU_GLYPH; }
            if (d->viewmode != MCC_TBV_ViewMode_Gfx) {
                if (tw > w) w = tw;
                h += fh + (h ? 2 : 0);
            }
            w += 6; h += 4;
            mw_minmax(obj, (struct MUIP_AskMinMax *)msg, w, h, w, h, w, h);
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_Draw: {
            boopsi_do_super(cl, obj, msg);
            struct RastPort *rp = mw_rp(obj);
            if (!rp) return 0;
            LONG x, y, w, h;
            mw_inner(obj, &x, &y, &w, &h);
            mui_area_priv_t *ap = mui_ap(obj);
            BOOL sel = ap && (ap->selected || ap->pressed);
            BOOL dis = ap && ap->disabled;
            LONG fh = mw_font_h(obj);
            LONG gy = y + 2;
            if (d->viewmode != MCC_TBV_ViewMode_Text) {
                LONG gx = x + (w - TBU_GLYPH) / 2 + (sel ? 1 : 0);
                LONG gyy = gy + (sel ? 1 : 0);
                if (d->viewmode == MCC_TBV_ViewMode_Gfx) gyy = y + (h - TBU_GLYPH) / 2 + (sel ? 1 : 0);
                tbu_load_pic(d);
                if (d->argb) {
                    gfx_blit_argb_alpha(rp, gx + (TBU_GLYPH - d->pw) / 2, gyy + (TBU_GLYPH - d->ph) / 2, d->pw, d->ph, d->argb, d->pw);
                } else {
                    ULONG c = dis ? 0xFF9A9A9AU : tbu_glyph_colour(d->label);
                    gfx_fill_rect_argb(rp, gx + 2, gyy + 1, TBU_GLYPH - 4, TBU_GLYPH - 2, c);
                    gfx_fill_rect_argb(rp, gx + 1, gyy + 2, TBU_GLYPH - 2, TBU_GLYPH - 4, c);
                    gfx_draw_line_argb(rp, gx + 2, gyy + 2, gx + TBU_GLYPH - 4, gyy + 2, 0x60FFFFFFU | 0xFF000000U);
                    if (d->label[0]) {
                        char ch = d->label[0];
                        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
                        LONG cw = mcc_px(rp, &ch, 1);
                        gfx_draw_text_argb(rp, gx + (TBU_GLYPH - cw) / 2, gyy + (TBU_GLYPH - fh) / 2 + mcc_baseline(rp, fh), &ch, 1, 0xFFFFFFFFU, 0, FALSE);
                    }
                }
                gy += TBU_GLYPH + 2;
            } else {
                gy = y + (h - fh) / 2;
            }
            if (d->viewmode != MCC_TBV_ViewMode_Gfx && d->label[0]) {
                LONG n = (LONG)wb_strlen(d->label);
                while (n > 0 && mcc_px(rp, d->label, n) > w) n--;
                LONG tw = mcc_px(rp, d->label, n);
                gfx_draw_text_argb(rp, x + (w - tw) / 2 + (sel ? 1 : 0), gy + mcc_baseline(rp, fh) + (sel ? 1 : 0), d->label, (int)n,
                                   dis ? mui_pen_argb(MPEN_HALFSHADOW) : mui_pen_argb(MPEN_TEXT), 0, FALSE);
            }
            return 0;
        }
        default: break;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* TheBar.mcc / TheBarVirt.mcc                                                */
/* ========================================================================= */
#define TB_MAX 64
typedef struct { ULONG id; ULONG flags; ULONG exclude; APTR obj; UBYTE spacer; } tb_item_t;
typedef struct {
    tb_item_t items[TB_MAX];
    LONG count;
    LONG viewmode;
    char drawer[192];
    const char *const *pics;
    UBYTE borderless, raised, sunny, horiz;
    ULONG active;
    APTR filler;
} tb_data_t;

struct MCCP_TB_ID       { ULONG MethodID; ULONG ID; };
struct MCCP_TB_SetAttr  { ULONG MethodID; ULONG ID; ULONG attr; IPTR value; };
struct MCCP_TB_GetAttr  { ULONG MethodID; ULONG ID; ULONG attr; IPTR *storage; };
struct MCCP_TB_DoOnBtn  { ULONG MethodID; ULONG ID; ULONG method; IPTR args[6]; };
struct MCCP_TB_Notify   { ULONG MethodID; ULONG ID; ULONG attr; ULONG value; APTR dest; ULONG followParams; ULONG p[4]; };
struct MCCP_TB_KillNtfy { ULONG MethodID; ULONG ID; ULONG attr; APTR dest; };
struct MCCP_TB_AddBtn   { ULONG MethodID; struct MUIS_TheBar_Button *button; };
struct MCCP_TB_AddSpc   { ULONG MethodID; ULONG ID; ULONG type; };

static tb_item_t *tb_find(tb_data_t *d, ULONG id) {
    for (LONG i = 0; i < d->count; i++) if (!d->items[i].spacer && d->items[i].id == id) return &d->items[i];
    return NULL;
}

static Tag tb_attr_map(ULONG a) {
    switch (a) {
        case MCC_TBV_Attr_Hide:     return MUIA_ShowMe;
        case MCC_TBV_Attr_Disabled: return MUIA_Disabled;
        case MCC_TBV_Attr_Selected: return MUIA_Selected;
        case MCC_TBV_Attr_Sleep:    return MUIA_Disabled;
        default: return (Tag)a;
    }
}

static APTR tb_make_spacer(tb_data_t *d, ULONG type) {
    LONG fw = (type == MUIV_TheBar_BarSpacer) ? 6 : 4;
    (void)d;
    return mui_new_obj(MUIC_Rectangle,
                       MUIA_FixWidth, (IPTR)fw,
                       MUIA_Rectangle_VBar, (IPTR)(type == MUIV_TheBar_BarSpacer ? 1 : 0),
                       TAG_DONE);
}

static APTR tb_make_button(APTR bar, tb_data_t *d, struct MUIS_TheBar_Button *b) {
    char pic[256];
    pic[0] = '\0';
    if (d->pics && b->img < 256) {
        const char *pn = NULL;
        for (ULONG i = 0; i <= b->img; i++) { pn = d->pics[i]; if (!pn) break; }
        if (pn) {
            if (d->drawer[0]) {
                wb_strncpy(pic, d->drawer, sizeof(pic) - 2);
                size_t l = wb_strlen(pic);
                if (l && pic[l - 1] != '/' && pic[l - 1] != ':') { pic[l++] = '/'; pic[l] = '\0'; }
                wb_strncpy(pic + l, pn, sizeof(pic) - 1 - l);
            } else {
                wb_strncpy(pic, pn, sizeof(pic) - 1);
            }
            pic[sizeof(pic) - 1] = '\0';
        }
    }
    LONG im = MUIV_InputMode_RelVerify;
    if (b->flags & MCC_TBF_Toggle) im = MUIV_InputMode_Toggle;
    else if (b->flags & MCC_TBF_Immediate) im = MUIV_InputMode_Immediate;
    else if (b->flags & MCC_TBF_NoClick) im = MUIV_InputMode_None;
    struct TagItem t[12];
    int k = 0;
    t[k].ti_Tag = MCC_TBUA_Label;    t[k++].ti_Data = (IPTR)(uintptr_t)(b->text ? (const char *)b->text : "");
    t[k].ti_Tag = MCC_TBUA_ViewMode; t[k++].ti_Data = (IPTR)d->viewmode;
    t[k].ti_Tag = MCC_TBUA_TheBar;   t[k++].ti_Data = (IPTR)(uintptr_t)bar;
    t[k].ti_Tag = MCC_TAG_TBU_PIC;   t[k++].ti_Data = (IPTR)(uintptr_t)(pic[0] ? pic : NULL);
    t[k].ti_Tag = MCC_TAG_TBU_ID;    t[k++].ti_Data = (IPTR)b->ID;
    t[k].ti_Tag = MCC_TAG_TBU_FLAT;  t[k++].ti_Data = (IPTR)(d->borderless ? 1 : 0);
    t[k].ti_Tag = MUIA_InputMode;    t[k++].ti_Data = (IPTR)im;
    t[k].ti_Tag = MUIA_Selected;     t[k++].ti_Data = (IPTR)((b->flags & MCC_TBF_Selected) ? 1 : 0);
    t[k].ti_Tag = MUIA_Disabled;     t[k++].ti_Data = (IPTR)((b->flags & (MCC_TBF_Disabled | MCC_TBF_Sleep)) ? 1 : 0);
    t[k].ti_Tag = MUIA_ShowMe;       t[k++].ti_Data = (IPTR)((b->flags & MCC_TBF_Hide) ? 0 : 1);
    if (b->help) { t[k].ti_Tag = MUIA_ShortHelp; t[k++].ti_Data = (IPTR)(uintptr_t)b->help; }
    t[k].ti_Tag = TAG_DONE; t[k].ti_Data = 0;
    APTR o = (b->_class) ? NewObjectA(b->_class, NULL, t) : NewObjectA(g_cl_tbu, NULL, t);
    if (o && (b->flags & MCC_TBF_Toggle)) mcc_notify_obj(o, MUIA_Selected, 1, bar, 3, MUIM_Set, MCC_TAG_TB_SEL, b->ID);
    return o;
}

static void tb_add_item(APTR bar, tb_data_t *d, struct MUIS_TheBar_Button *b) {
    if (d->count >= TB_MAX || !b) return;
    tb_item_t *it = &d->items[d->count];
    wb_memset(it, 0, sizeof(*it));
    if (b->img == MUIV_TheBar_BarSpacer || b->img == MUIV_TheBar_ButtonSpacer || b->img == MUIV_TheBar_ImageSpacer) {
        it->spacer = 1;
        it->id = b->ID;
        it->obj = tb_make_spacer(d, b->img);
    } else {
        it->id = b->ID; it->flags = b->flags; it->exclude = b->exclude;
        it->obj = tb_make_button(bar, d, b);
        b->obj = it->obj;
    }
    if (!it->obj) return;
    struct MUIP_Family_Obj fa = { OM_ADDMEMBER, it->obj };
    boopsi_do_super(g_cl_tb, bar, (Msg)&fa);
    d->count++;
}

static void tb_ensure_filler(APTR bar, tb_data_t *d) {
    if (d->filler) {
        struct MUIP_Family_Obj fr = { OM_REMMEMBER, d->filler };
        boopsi_do_super(g_cl_tb, bar, (Msg)&fr);
    } else {
        d->filler = mui_new_obj(MUIC_Rectangle, MUIA_Weight, (IPTR)1, TAG_DONE);
    }
    if (d->filler) {
        struct MUIP_Family_Obj fa = { OM_ADDMEMBER, d->filler };
        boopsi_do_super(g_cl_tb, bar, (Msg)&fa);
    }
}

static void tb_remove_item(APTR bar, tb_data_t *d, LONG idx) {
    if (idx < 0 || idx >= d->count) return;
    APTR o = d->items[idx].obj;
    if (o) {
        struct MUIP_Family_Obj fr = { OM_REMMEMBER, o };
        boopsi_do_super(g_cl_tb, bar, (Msg)&fr);
        MUI_DisposeObject(o);
    }
    for (LONG i = idx; i + 1 < d->count; i++) d->items[i] = d->items[i + 1];
    d->count--;
}

static void tb_set_btn(APTR bar, tb_data_t *d, ULONG id, ULONG attr, IPTR value, BOOL nonotify) {
    tb_item_t *it = tb_find(d, id);
    if (!it || !it->obj) return;
    Tag a = tb_attr_map(attr);
    if (attr == MCC_TBV_Attr_Hide) value = value ? 0 : 1;
    struct TagItem t[3];
    t[0].ti_Tag = a; t[0].ti_Data = value;
    t[1].ti_Tag = nonotify ? MUIA_NoNotify : TAG_IGNORE; t[1].ti_Data = 1;
    t[2].ti_Tag = TAG_DONE; t[2].ti_Data = 0;
    SetAttrsA(it->obj, t);
    if (a == MUIA_Selected && value) {
        d->active = id;
        for (LONG i = 0; i < d->count; i++) {
            tb_item_t *o = &d->items[i];
            if (o == it || o->spacer || !o->obj) continue;
            if (it->exclude & (1UL << (o->id & 31))) mui_set(o->obj, MUIA_Selected, 0);
        }
        if (!nonotify) mui_notify_fire(bar, MCC_TBA_Active, (IPTR)id);
    }
}

static void tb_parse(APTR bar, tb_data_t *d, struct TagItem *tags, BOOL init) {
    struct TagItem *p = tags, *ti;
    while ((ti = NextTagItem(&p)) != NULL) {
        IPTR v = ti->ti_Data;
        switch (ti->ti_Tag) {
            case MCC_TBA_ViewMode:
                d->viewmode = (LONG)v;
                if (!init) {
                    for (LONG i = 0; i < d->count; i++) if (!d->items[i].spacer && d->items[i].obj) mui_set(d->items[i].obj, MCC_TBUA_ViewMode, v);
                    ULONG ic = MUIM_Group_InitChange, ec = MUIM_Group_ExitChange;
                    boopsi_do_method(bar, (Msg)&ic);
                    boopsi_do_method(bar, (Msg)&ec);
                }
                break;
            case MCC_TBA_PicsDrawer:
                d->drawer[0] = '\0';
                if (v) wb_strncpy(d->drawer, (const char *)(uintptr_t)v, sizeof(d->drawer) - 1);
                break;
            case MCC_TBA_Pics:       d->pics = (const char *const *)(uintptr_t)v; break;
            case MCC_TBA_Borderless: d->borderless = v ? 1 : 0; break;
            case MCC_TBA_Raised:     d->raised = v ? 1 : 0; break;
            case MCC_TBA_Sunny:      d->sunny = v ? 1 : 0; break;
            case MCC_TBA_Active:
                if (!init) tb_set_btn(bar, d, (ULONG)v, MCC_TBV_Attr_Selected, 1, FALSE);
                else d->active = (ULONG)v;
                break;
            case MCC_TAG_TB_SEL:
                if (!init) {
                    tb_set_btn(bar, d, (ULONG)v, MCC_TBV_Attr_Selected, 1, TRUE);
                    mui_notify_fire(bar, MCC_TBA_Active, v);
                }
                break;
            default: break;
        }
    }
}

static IPTR tb_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem pre[3];
        BOOL vert = FALSE;
        struct TagItem *hz = FindTagItem(MUIA_Group_Horiz, os->ops_AttrList);
        if (hz && !hz->ti_Data) vert = TRUE;
        pre[0].ti_Tag = MUIA_Group_Horiz; pre[0].ti_Data = vert ? 0 : 1;
        pre[1].ti_Tag = TAG_MORE;         pre[1].ti_Data = (IPTR)(uintptr_t)os->ops_AttrList;
        pre[2].ti_Tag = TAG_DONE;         pre[2].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = pre;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) return 0;
        tb_data_t *d = (tb_data_t *)INST_DATA(g_cl_tb, o);
        d->horiz = vert ? 0 : 1;
        tb_parse(o, d, os->ops_AttrList, TRUE);
        struct MUIS_TheBar_Button *b = (struct MUIS_TheBar_Button *)(uintptr_t)GetTagData(MCC_TBA_Buttons, 0, os->ops_AttrList);
        if (b) for (; b->img != MUIV_TheBar_End && d->count < TB_MAX; b++) tb_add_item(o, d, b);
        tb_ensure_filler(o, d);
        if (d->active) tb_set_btn(o, d, d->active, MCC_TBV_Attr_Selected, 1, TRUE);
        return (IPTR)o;
    }
    tb_data_t *d = (tb_data_t *)INST_DATA(g_cl_tb, obj);
    switch (mid) {
        case OM_SET: case OM_UPDATE:
            tb_parse(obj, d, ((struct opSet *)msg)->ops_AttrList, FALSE);
            return boopsi_do_super(cl, obj, msg);
        case OM_GET: {
            struct opGet *og = (struct opGet *)msg;
            switch (og->opg_AttrID) {
                case MCC_TBA_ViewMode:   *og->opg_Storage = (IPTR)d->viewmode; return 1;
                case MCC_TBA_Active:     *og->opg_Storage = (IPTR)d->active; return 1;
                case MCC_TBA_Borderless: *og->opg_Storage = (IPTR)d->borderless; return 1;
                case MCC_TBA_Raised:     *og->opg_Storage = (IPTR)d->raised; return 1;
                case MCC_TBA_Sunny:      *og->opg_Storage = (IPTR)d->sunny; return 1;
                case MCC_TBA_PicsDrawer: *og->opg_Storage = (IPTR)(uintptr_t)d->drawer; return 1;
                default: break;
            }
            return boopsi_do_super(cl, obj, msg);
        }
        case MCC_TBM_GetObject: {
            tb_item_t *it = tb_find(d, ((struct MCCP_TB_ID *)msg)->ID);
            return it ? (IPTR)(uintptr_t)it->obj : 0;
        }
        case MCC_TBM_DoOnButton: {
            struct MCCP_TB_DoOnBtn *m = (struct MCCP_TB_DoOnBtn *)msg;
            tb_item_t *it = tb_find(d, m->ID);
            if (!it || !it->obj) return 0;
            mcc_msgbuf_t b;
            wb_memset(&b, 0, sizeof(b));
            b.MethodID = m->method;
            for (int i = 0; i < 6; i++) b.w[i] = m->args[i];
            return boopsi_do_method(it->obj, (Msg)&b);
        }
        case MCC_TBM_SetAttr: case MCC_TBM_NoNotifySetAttr: {
            struct MCCP_TB_SetAttr *m = (struct MCCP_TB_SetAttr *)msg;
            tb_set_btn(obj, d, m->ID, m->attr, m->value, mid == MCC_TBM_NoNotifySetAttr);
            return 1;
        }
        case MCC_TBM_GetAttr: {
            struct MCCP_TB_GetAttr *m = (struct MCCP_TB_GetAttr *)msg;
            tb_item_t *it = tb_find(d, m->ID);
            if (!it || !it->obj || !m->storage) return 0;
            IPTR v = 0;
            mui_get(it->obj, tb_attr_map(m->attr), &v);
            if (m->attr == MCC_TBV_Attr_Hide) v = v ? 0 : 1;
            *m->storage = v;
            return 1;
        }
        case MCC_TBM_Notify: {
            struct MCCP_TB_Notify *m = (struct MCCP_TB_Notify *)msg;
            tb_item_t *it = tb_find(d, m->ID);
            if (!it || !it->obj) return 0;
            struct MUIP_Notify n;
            wb_memset(&n, 0, sizeof(n));
            n.MethodID = MUIM_Notify; n.TrigAttr = (ULONG)tb_attr_map(m->attr); n.TrigVal = m->value;
            n.DestObj = m->dest; n.FollowParams = m->followParams > 4 ? 4 : m->followParams;
            n.p0 = m->p[0]; n.p1 = m->p[1]; n.p2 = m->p[2]; n.p3 = m->p[3];
            return boopsi_do_method(it->obj, (Msg)&n);
        }
        case MCC_TBM_KillNotify: {
            struct MCCP_TB_KillNtfy *m = (struct MCCP_TB_KillNtfy *)msg;
            tb_item_t *it = tb_find(d, m->ID);
            if (!it || !it->obj) return 0;
            if (m->dest) { struct MUIP_KillNotifyObj k = { MUIM_KillNotifyObj, (ULONG)tb_attr_map(m->attr), m->dest }; return boopsi_do_method(it->obj, (Msg)&k); }
            struct MUIP_KillNotify k = { MUIM_KillNotify, (ULONG)tb_attr_map(m->attr) };
            return boopsi_do_method(it->obj, (Msg)&k);
        }
        case MCC_TBM_AddButton: {
            ULONG ic = MUIM_Group_InitChange, ec = MUIM_Group_ExitChange;
            boopsi_do_method(obj, (Msg)&ic);
            tb_add_item(obj, d, ((struct MCCP_TB_AddBtn *)msg)->button);
            tb_ensure_filler(obj, d);
            boopsi_do_method(obj, (Msg)&ec);
            return 1;
        }
        case MCC_TBM_AddSpacer: {
            struct MCCP_TB_AddSpc *m = (struct MCCP_TB_AddSpc *)msg;
            struct MUIS_TheBar_Button sb;
            wb_memset(&sb, 0, sizeof(sb));
            sb.img = m->type ? m->type : MUIV_TheBar_BarSpacer;
            sb.ID = m->ID;
            ULONG ic = MUIM_Group_InitChange, ec = MUIM_Group_ExitChange;
            boopsi_do_method(obj, (Msg)&ic);
            tb_add_item(obj, d, &sb);
            tb_ensure_filler(obj, d);
            boopsi_do_method(obj, (Msg)&ec);
            return 1;
        }
        case MCC_TBM_Remove: {
            ULONG id = ((struct MCCP_TB_ID *)msg)->ID;
            ULONG ic = MUIM_Group_InitChange, ec = MUIM_Group_ExitChange;
            boopsi_do_method(obj, (Msg)&ic);
            for (LONG i = 0; i < d->count; i++) if (d->items[i].id == id) { tb_remove_item(obj, d, i); break; }
            boopsi_do_method(obj, (Msg)&ec);
            return 1;
        }
        case MCC_TBM_Clear: {
            ULONG ic = MUIM_Group_InitChange, ec = MUIM_Group_ExitChange;
            boopsi_do_method(obj, (Msg)&ic);
            while (d->count > 0) tb_remove_item(obj, d, d->count - 1);
            boopsi_do_method(obj, (Msg)&ec);
            return 1;
        }
        case MCC_TBM_Rebuild: case MCC_TBM_Sort: case MCC_TBM_DeActivate: {
            ULONG ic = MUIM_Group_InitChange, ec = MUIM_Group_ExitChange;
            boopsi_do_method(obj, (Msg)&ic);
            boopsi_do_method(obj, (Msg)&ec);
            return 1;
        }
        case MCC_TBM_GetDragImage:
            return 0;
        default: break;
    }
    return boopsi_do_super(cl, obj, msg);
}

static IPTR tbvirt_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* Aboutbox.mcc (Window subclass)                                             */
/* ========================================================================= */
typedef struct { APTR t_title, t_version, t_copyright, t_desc, credits, build, link; char *credits_txt; } ab_data_t;

static APTR ab_text(const char *s, const char *pre) {
    return mui_new_obj(MUIC_Text,
                       MUIA_Text_Contents, (IPTR)(uintptr_t)(s ? s : ""),
                       MUIA_Text_PreParse, (IPTR)(uintptr_t)(pre ? pre : "\33c"),
                       TAG_DONE);
}

static void ab_fill_from_app(APTR win, ab_data_t *d) {
    APTR app = mw_appobj(win);
    if (!app) return;
    IPTR t = 0, v = 0, c = 0, ds = 0;
    mui_get(app, MUIA_Application_Title, &t);
    mui_get(app, MUIA_Application_Version, &v);
    mui_get(app, MUIA_Application_Copyright, &c);
    mui_get(app, MUIA_Application_Description, &ds);
    const char *vs = v ? (const char *)(uintptr_t)v : "";
    if (!wb_strncmp(vs, "$VER: ", 6)) vs += 6;
    if (d->t_title)     mui_set(d->t_title, MUIA_Text_Contents, (IPTR)(t ? t : (IPTR)(uintptr_t)"MUI Application"));
    if (d->t_version)   mui_set(d->t_version, MUIA_Text_Contents, (IPTR)(uintptr_t)vs);
    if (d->t_copyright) mui_set(d->t_copyright, MUIA_Text_Contents, (IPTR)(c ? c : (IPTR)(uintptr_t)""));
    if (d->t_desc)      mui_set(d->t_desc, MUIA_Text_Contents, (IPTR)(ds ? ds : (IPTR)(uintptr_t)""));
}

static IPTR ab_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        struct TagItem *tags = os->ops_AttrList;
        ab_data_t tmp;
        wb_memset(&tmp, 0, sizeof(tmp));
        const char *credits = (const char *)(uintptr_t)GetTagData(MCC_ABA_Credits, 0, tags);
        const char *build = (const char *)(uintptr_t)GetTagData(MCC_ABA_Build, 0, tags);
        const char *url = (const char *)(uintptr_t)GetTagData(MCC_ABA_URL, 0, tags);
        const char *urltext = (const char *)(uintptr_t)GetTagData(MCC_ABA_URLText, 0, tags);
        APTR root = NULL, ok = NULL;
        if (!GetTagData(MUIA_Window_RootObject, 0, tags)) {
            tmp.t_title = ab_text("", "\33c\33b");
            tmp.t_version = ab_text("", "\33c");
            tmp.t_copyright = ab_text("", "\33c");
            tmp.t_desc = ab_text("", "\33c");
            tmp.credits = mui_new_obj(MUIC_Floattext,
                                      MUIA_Floattext_Text, (IPTR)(uintptr_t)(credits ? credits :
                                          "This application uses MUI - the Magic User Interface.\n"
                                          "muimaster.library 20.68060 (clean-room MUI 3.8/5)."),
                                      MUIA_Frame, (IPTR)MUIV_Frame_ReadList,
                                      TAG_DONE);
            tmp.build = build ? ab_text(build, "\33c") : NULL;
            tmp.link = url ? mui_new_obj(MUIC_Hyperlink, MCC_HLA_URI, (IPTR)(uintptr_t)url,
                                         MUIA_Text_Contents, (IPTR)(uintptr_t)(urltext ? urltext : url), TAG_DONE) : NULL;
            IPTR okp[2] = { (IPTR)(uintptr_t)"_OK", 0 };
            ok = MUI_MakeObjectA(MUIO_Button, okp);
            root = mui_new_obj(MUIC_Group,
                               MUIA_Group_Child, (IPTR)(uintptr_t)tmp.t_title,
                               MUIA_Group_Child, (IPTR)(uintptr_t)tmp.t_version,
                               MUIA_Group_Child, (IPTR)(uintptr_t)tmp.t_copyright,
                               MUIA_Group_Child, (IPTR)(uintptr_t)tmp.t_desc,
                               MUIA_Group_Child, (IPTR)(uintptr_t)tmp.credits,
                               tmp.build ? MUIA_Group_Child : TAG_IGNORE, (IPTR)(uintptr_t)tmp.build,
                               tmp.link ? MUIA_Group_Child : TAG_IGNORE, (IPTR)(uintptr_t)tmp.link,
                               ok ? MUIA_Group_Child : TAG_IGNORE, (IPTR)(uintptr_t)ok,
                               TAG_DONE);
        }
        struct TagItem pre[4];
        pre[0].ti_Tag = root ? MUIA_Window_RootObject : TAG_IGNORE; pre[0].ti_Data = (IPTR)(uintptr_t)root;
        pre[1].ti_Tag = FindTagItem(MUIA_Window_Title, tags) ? TAG_IGNORE : MUIA_Window_Title;
        pre[1].ti_Data = (IPTR)(uintptr_t)"About";
        pre[2].ti_Tag = TAG_MORE; pre[2].ti_Data = (IPTR)(uintptr_t)tags;
        pre[3].ti_Tag = TAG_DONE; pre[3].ti_Data = 0;
        struct opSet ns = *os;
        ns.ops_AttrList = pre;
        APTR o = (APTR)boopsi_do_super(cl, obj, (Msg)&ns);
        if (!o) { if (root) MUI_DisposeObject(root); return 0; }
        ab_data_t *d = (ab_data_t *)INST_DATA(cl, o);
        *d = tmp;
        if (ok) mcc_notify_obj(ok, MUIA_Pressed, 0, o, 3, MUIM_Set, MUIA_Window_Open, 0);
        mcc_notify_obj(o, MUIA_Window_CloseRequest, 1, o, 3, MUIM_Set, MUIA_Window_Open, 0);
        return (IPTR)o;
    }
    ab_data_t *d = (ab_data_t *)INST_DATA(cl, obj);
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Window_Open && ti->ti_Data) ab_fill_from_app(obj, d);
            else if (ti->ti_Tag == MCC_ABA_Credits && d->credits) mui_set(d->credits, MUIA_Floattext_Text, ti->ti_Data);
            else if (ti->ti_Tag == MCC_ABA_Build && d->build) mui_set(d->build, MUIA_Text_Contents, ti->ti_Data);
            else if (ti->ti_Tag == MCC_ABA_URL && d->link) mui_set(d->link, MCC_HLA_URI, ti->ti_Data);
        }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* Listtree.mcc (public IDs per Klaus Melchior / MorphOS mui/Listtree_mcc.h) */
/* ========================================================================= */
#define MUIC_Listtree "Listtree.mcc"

#define MUIM_Listtree_Close       0x8002001fUL
#define MUIM_Listtree_Exchange    0x80020008UL
#define MUIM_Listtree_FindName    0x8002003cUL
#define MUIM_Listtree_GetEntry    0x8002002bUL
#define MUIM_Listtree_GetNr       0x8002000eUL
#define MUIM_Listtree_Insert      0x80020011UL
#define MUIM_Listtree_Move        0x80020009UL
#define MUIM_Listtree_Open        0x8002001eUL
#define MUIM_Listtree_Remove      0x80020012UL
#define MUIM_Listtree_Rename      0x8002000cUL
#define MUIM_Listtree_SetDropMark 0x8002004cUL
#define MUIM_Listtree_Sort        0x80020029UL
#define MUIM_Listtree_TestPos     0x8002004bUL

#define MUIA_Listtree_Quiet             0x8002000aUL
#define MUIA_Listtree_DoubleClick       0x8002000dUL
#define MUIA_Listtree_SortHook          0x80020010UL
#define MUIA_Listtree_TreeColumn        0x80020013UL
#define MUIA_Listtree_Format            0x80020014UL
#define MUIA_Listtree_Title             0x80020015UL
#define MUIA_Listtree_ConstructHook     0x80020016UL
#define MUIA_Listtree_DestructHook      0x80020017UL
#define MUIA_Listtree_DisplayHook       0x80020018UL
#define MUIA_Listtree_Active            0x80020020UL
#define MUIA_Listtree_EmptyNodes        0x80020030UL
#define MUIA_Listtree_DragDropSort      0x80020031UL
#define MUIA_Listtree_OpenHook          0x80020032UL
#define MUIA_Listtree_CloseHook         0x80020033UL
#define MUIA_Listtree_DuplicateNodeName 0x8002003dUL
#define MUIA_Listtree_MultiSelect       0x800200c3UL
#define MUIA_Listtree_NList             0x800200c4UL

#define MUIS_LT_TNF_OPEN   (1U << 0)
#define MUIS_LT_TNF_LIST   (1U << 1)
#define MUIS_LT_TNF_FROZEN (1U << 2)
#define MUIS_LT_TNF_NOSIGN (1U << 3)

typedef struct lt_node {
    /* Public MUIS_Listtree_TreeNode prefix (exact offsets 0..17) */
    LONG   tn_Private1;
    LONG   tn_Private2;
    char  *tn_Name;
    UWORD  tn_Flags;
    APTR   tn_User;
    /* Private tree links */
    struct lt_node *parent;
    struct lt_node *first_child;
    struct lt_node *last_child;
    struct lt_node *prev;
    struct lt_node *next;
    char   label[128];
} lt_node_t;

typedef struct {
    lt_node_t *root_first;
    lt_node_t *root_last;
    lt_node_t *active;
    struct Hook *display_hook;
    struct Hook *construct_hook;
    struct Hook *destruct_hook;
    struct Hook *sort_hook;
    struct Hook *open_hook;
    struct Hook *close_hook;
    IPTR  format;
    IPTR  title;
    LONG  tree_col;
    LONG  dbl_click;
    BOOL  quiet;
    BOOL  empty_nodes;
    BOOL  dup_names;
    BOOL  drag_sort;
} lt_data_t;

static void lt_link_after(lt_data_t *d, lt_node_t *parent, lt_node_t *prev, lt_node_t *nd) {
    nd->parent = parent;
    lt_node_t **head = parent ? &parent->first_child : &d->root_first;
    lt_node_t **tail = parent ? &parent->last_child  : &d->root_last;
    if (!prev) {
        nd->prev = NULL;
        nd->next = *head;
        if (*head) (*head)->prev = nd;
        else *tail = nd;
        *head = nd;
    } else if (prev == (lt_node_t *)(intptr_t)-1) {
        nd->next = NULL;
        nd->prev = *tail;
        if (*tail) (*tail)->next = nd;
        else *head = nd;
        *tail = nd;
    } else {
        nd->prev = prev;
        nd->next = prev->next;
        if (prev->next) prev->next->prev = nd;
        else *tail = nd;
        prev->next = nd;
    }
}

static void lt_unlink(lt_data_t *d, lt_node_t *nd) {
    lt_node_t **head = nd->parent ? &nd->parent->first_child : &d->root_first;
    lt_node_t **tail = nd->parent ? &nd->parent->last_child  : &d->root_last;
    if (nd->prev) nd->prev->next = nd->next;
    else *head = nd->next;
    if (nd->next) nd->next->prev = nd->prev;
    else *tail = nd->prev;
    nd->prev = nd->next = NULL;
}

static void lt_free_subtree(lt_data_t *d, lt_node_t *nd) {
    if (!nd) return;
    lt_node_t *c = nd->first_child;
    while (c) {
        lt_node_t *nx = c->next;
        lt_free_subtree(d, c);
        c = nx;
    }
    if (d->active == nd) d->active = NULL;
    wb_free(nd);
}

static LONG lt_count_subtree(const lt_node_t *head, BOOL recurse) {
    LONG cnt = 0;
    for (const lt_node_t *n = head; n; n = n->next) {
        cnt++;
        if (recurse && n->first_child) cnt += lt_count_subtree(n->first_child, TRUE);
    }
    return cnt;
}

static lt_node_t *lt_resolve_list(lt_data_t *d, APTR lp) {
    intptr_t v = (intptr_t)lp;
    if (v == 0) return NULL;               /* Root */
    if (v == -1) return d->active ? d->active->parent : NULL;
    if (v == -2) return (d->active && (d->active->tn_Flags & MUIS_LT_TNF_LIST)) ? d->active : NULL;
    return (lt_node_t *)lp;
}

static lt_node_t *lt_resolve_node(lt_data_t *d, lt_node_t *list_nd, APTR np) {
    intptr_t v = (intptr_t)np;
    lt_node_t *head = list_nd ? list_nd->first_child : d->root_first;
    lt_node_t *tail = list_nd ? list_nd->last_child  : d->root_last;
    if (v == 0) return head;
    if (v == -1) return tail;
    if (v == -2) return d->active;
    return (lt_node_t *)np;
}

static void lt_emit_visible(struct IClass *cl, APTR obj, lt_node_t *first, int depth) {
    for (lt_node_t *n = first; n; n = n->next) {
        int pos = 0;
        for (int i = 0; i < depth && pos + 2 < (int)sizeof(n->label); i++) {
            n->label[pos++] = ' ';
            n->label[pos++] = ' ';
        }
        if (n->tn_Flags & MUIS_LT_TNF_LIST) {
            n->label[pos++] = (n->tn_Flags & MUIS_LT_TNF_OPEN) ? '-' : '+';
            n->label[pos++] = ' ';
        }
        const char *nm = n->tn_Name ? n->tn_Name : "";
        for (int i = 0; nm[i] && pos + 1 < (int)sizeof(n->label); i++) {
            n->label[pos++] = nm[i];
        }
        n->label[pos] = '\0';
        struct { ULONG MethodID; APTR entry; LONG pos; } im;
        im.MethodID = MUIM_List_InsertSingle;
        im.entry = (APTR)n->label;
        im.pos = MUIV_List_Insert_Bottom;
        (void)boopsi_do_super(cl, obj, (Msg)&im);
        if ((n->tn_Flags & MUIS_LT_TNF_LIST) && (n->tn_Flags & MUIS_LT_TNF_OPEN) && n->first_child) {
            lt_emit_visible(cl, obj, n->first_child, depth + 1);
        }
    }
}

static void lt_rebuild(struct IClass *cl, APTR obj, lt_data_t *d) {
    if (d->quiet) return;
    ULONG clr = MUIM_List_Clear;
    (void)boopsi_do_super(cl, obj, (Msg)&clr);
    lt_emit_visible(cl, obj, d->root_first, 0);
}

static lt_node_t *lt_find_by_name(lt_node_t *first, const char *name, BOOL recurse) {
    if (!name) return NULL;
    for (lt_node_t *n = first; n; n = n->next) {
        if (n->tn_Name && wb_stricmp(n->tn_Name, name) == 0) return n;
        if (recurse && n->first_child) {
            lt_node_t *f = lt_find_by_name(n->first_child, name, TRUE);
            if (f) return f;
        }
    }
    return NULL;
}

static lt_node_t *lt_nth_child(lt_node_t *first, LONG idx) {
    LONG i = 0;
    for (lt_node_t *n = first; n; n = n->next, i++) {
        if (i == idx) return n;
    }
    return NULL;
}

static void lt_apply_tags(struct IClass *cl, APTR obj, lt_data_t *d, struct TagItem *tags) {
    struct TagItem *ti = tags;
    int guard = 0;
    BOOL need_rebuild = FALSE;
    while (ti && guard++ < 128) {
        ULONG t = ti->ti_Tag;
        if (t == TAG_DONE) break;
        if (t == TAG_MORE) { ti = (struct TagItem *)(uintptr_t)ti->ti_Data; continue; }
        if (t == TAG_IGNORE) { ti++; continue; }
        if (t == TAG_SKIP) { ti += 1 + (LONG)ti->ti_Data; continue; }
        switch (t) {
            case MUIA_Listtree_Quiet:
                d->quiet = (BOOL)(ti->ti_Data != 0);
                if (!d->quiet) need_rebuild = TRUE;
                break;
            case MUIA_Listtree_Format:      d->format = ti->ti_Data; break;
            case MUIA_Listtree_Title:       d->title = ti->ti_Data; break;
            case MUIA_Listtree_TreeColumn:  d->tree_col = (LONG)ti->ti_Data; break;
            case MUIA_Listtree_DoubleClick: d->dbl_click = (LONG)ti->ti_Data; break;
            case MUIA_Listtree_EmptyNodes:  d->empty_nodes = (BOOL)(ti->ti_Data != 0); break;
            case MUIA_Listtree_DuplicateNodeName: d->dup_names = (BOOL)(ti->ti_Data != 0); break;
            case MUIA_Listtree_DragDropSort: d->drag_sort = (BOOL)(ti->ti_Data != 0); break;
            case MUIA_Listtree_DisplayHook:   d->display_hook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
            case MUIA_Listtree_ConstructHook: d->construct_hook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
            case MUIA_Listtree_DestructHook:  d->destruct_hook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
            case MUIA_Listtree_SortHook:      d->sort_hook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
            case MUIA_Listtree_OpenHook:      d->open_hook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
            case MUIA_Listtree_CloseHook:     d->close_hook = (struct Hook *)(uintptr_t)ti->ti_Data; break;
            case MUIA_Listtree_Active:
                d->active = (ti->ti_Data == 0) ? NULL : (lt_node_t *)(uintptr_t)ti->ti_Data;
                break;
            default: break;
        }
        ti++;
    }
    if (need_rebuild) lt_rebuild(cl, obj, d);
}

static IPTR listtree_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        struct opSet *os = (struct opSet *)msg;
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (o) {
            lt_data_t *d = (lt_data_t *)INST_DATA(cl, o);
            wb_memset(d, 0, sizeof(*d));
            lt_apply_tags(cl, o, d, os ? os->ops_AttrList : NULL);
        }
        return (IPTR)(uintptr_t)o;
    }
    lt_data_t *d = (lt_data_t *)INST_DATA(cl, obj);
    switch (mid) {
        case OM_DISPOSE: {
            lt_node_t *n = d->root_first;
            while (n) {
                lt_node_t *nx = n->next;
                lt_free_subtree(d, n);
                n = nx;
            }
            d->root_first = d->root_last = d->active = NULL;
            return boopsi_do_super(cl, obj, msg);
        }
        case OM_SET: {
            struct opSet *os = (struct opSet *)msg;
            if (os && os->ops_AttrList) lt_apply_tags(cl, obj, d, os->ops_AttrList);
            return boopsi_do_super(cl, obj, msg);
        }
        case OM_GET: {
            struct opGet *og = (struct opGet *)msg;
            if (og && og->opg_Storage) {
                switch (og->opg_AttrID) {
                    case MUIA_Listtree_Active: *og->opg_Storage = (IPTR)(uintptr_t)d->active; return TRUE;
                    case MUIA_Listtree_Quiet:  *og->opg_Storage = (IPTR)(d->quiet ? TRUE : FALSE); return TRUE;
                    case MUIA_Listtree_Format: *og->opg_Storage = d->format; return TRUE;
                    case MUIA_Listtree_Title:  *og->opg_Storage = d->title; return TRUE;
                    case MUIA_Listtree_TreeColumn: *og->opg_Storage = (IPTR)d->tree_col; return TRUE;
                    case MUIA_Listtree_EmptyNodes: *og->opg_Storage = (IPTR)(d->empty_nodes ? TRUE : FALSE); return TRUE;
                    case MUIA_Listtree_DoubleClick: *og->opg_Storage = (IPTR)d->dbl_click; return TRUE;
                    case MUIA_Listtree_NList: *og->opg_Storage = FALSE; return TRUE;
                    case MUIA_Version:  *og->opg_Storage = 17; return TRUE;
                    case MUIA_Revision: *og->opg_Storage = 30; return TRUE;
                    default: break;
                }
            }
            return boopsi_do_super(cl, obj, msg);
        }
        case MUIM_Listtree_Insert: {
            const char *name = (const char *)(uintptr_t)msg[1];
            APTR user = (APTR)(uintptr_t)msg[2];
            APTR list_p = (APTR)(uintptr_t)msg[3];
            APTR prev_p = (APTR)(uintptr_t)msg[4];
            ULONG flags = (ULONG)msg[5];
            lt_node_t *nd = (lt_node_t *)wb_zalloc(sizeof(lt_node_t));
            if (!nd) return 0;
            size_t nl = name ? wb_strlen(name) : 0;
            if (nl >= sizeof(nd->label)) nl = sizeof(nd->label) - 1;
            if (name && nl > 0) wb_memcpy(nd->label, name, nl);
            nd->label[nl] = '\0';
            nd->tn_Name = nd->label;
            nd->tn_User = user;
            nd->tn_Flags = (UWORD)(flags & 0x0FU);
            lt_node_t *parent = lt_resolve_list(d, list_p);
            intptr_t pv = (intptr_t)prev_p;
            lt_node_t *prev = NULL;
            if (pv == 0) prev = NULL;
            else if (pv == -1 || pv == -4) prev = (lt_node_t *)(intptr_t)-1;
            else if (pv == -2) prev = d->active;
            else prev = (lt_node_t *)prev_p;
            lt_link_after(d, parent, prev, nd);
            if (parent) parent->tn_Flags |= MUIS_LT_TNF_LIST;
            if (flags & (1U << 13)) d->active = nd;
            lt_rebuild(cl, obj, d);
            return (IPTR)(uintptr_t)nd;
        }
        case MUIM_Listtree_Remove: {
            lt_node_t *list_nd = lt_resolve_list(d, (APTR)(uintptr_t)msg[1]);
            intptr_t tv = (intptr_t)msg[2];
            if (tv == -3) { /* All */
                lt_node_t **head = list_nd ? &list_nd->first_child : &d->root_first;
                lt_node_t **tail = list_nd ? &list_nd->last_child  : &d->root_last;
                lt_node_t *c = *head;
                while (c) { lt_node_t *nx = c->next; lt_free_subtree(d, c); c = nx; }
                *head = *tail = NULL;
            } else {
                lt_node_t *nd = lt_resolve_node(d, list_nd, (APTR)(uintptr_t)msg[2]);
                if (nd) { lt_unlink(d, nd); lt_free_subtree(d, nd); }
            }
            lt_rebuild(cl, obj, d);
            return 0;
        }
        case MUIM_Listtree_GetEntry: {
            lt_node_t *base = lt_resolve_list(d, (APTR)(uintptr_t)msg[1]);
            LONG pos = (LONG)msg[2];
            lt_node_t *head = base ? base->first_child : d->root_first;
            lt_node_t *tail = base ? base->last_child  : d->root_last;
            lt_node_t *res = NULL;
            if (pos == 0) res = head;
            else if (pos == -1) res = tail;
            else if (pos == -2) res = d->active;
            else if (pos == -3) res = d->active ? d->active->next : head;
            else if (pos == -4) res = d->active ? d->active->prev : tail;
            else if (pos == -5) res = d->active ? d->active->parent : NULL;
            else if (pos > 0) res = lt_nth_child(head, pos);
            return (IPTR)(uintptr_t)res;
        }
        case MUIM_Listtree_GetNr: {
            intptr_t tv = (intptr_t)msg[1];
            ULONG flags = (ULONG)msg[2];
            if (flags & (1U << 12)) return d->root_first ? 0 : 1; /* ListEmpty */
            if (flags & (1U << 15)) return (IPTR)lt_count_subtree(d->root_first, TRUE); /* CountAll */
            if (flags & (1U << 14)) { /* CountLevel */
                lt_node_t *h = (tv == -2 && d->active) ? d->active->first_child : d->root_first;
                return (IPTR)lt_count_subtree(h, FALSE);
            }
            if (flags & (1U << 13)) { /* CountList */
                lt_node_t *h = (tv == -2 && d->active) ? d->active->first_child : d->root_first;
                return (IPTR)lt_count_subtree(h, TRUE);
            }
            lt_node_t *target = (tv == -2) ? d->active : (lt_node_t *)(uintptr_t)msg[1];
            if (!target) return (IPTR)-1;
            LONG idx = 0;
            for (lt_node_t *n = target->parent ? target->parent->first_child : d->root_first; n; n = n->next, idx++) {
                if (n == target) return (IPTR)idx;
            }
            return (IPTR)-1;
        }
        case MUIM_Listtree_Open: {
            lt_node_t *list_nd = lt_resolve_list(d, (APTR)(uintptr_t)msg[1]);
            lt_node_t *nd = lt_resolve_node(d, list_nd, (APTR)(uintptr_t)msg[2]);
            if (nd) nd->tn_Flags |= MUIS_LT_TNF_OPEN;
            lt_rebuild(cl, obj, d);
            return 0;
        }
        case MUIM_Listtree_Close: {
            lt_node_t *list_nd = lt_resolve_list(d, (APTR)(uintptr_t)msg[1]);
            lt_node_t *nd = lt_resolve_node(d, list_nd, (APTR)(uintptr_t)msg[2]);
            if (nd) nd->tn_Flags &= (UWORD)~MUIS_LT_TNF_OPEN;
            lt_rebuild(cl, obj, d);
            return 0;
        }
        case MUIM_Listtree_FindName: {
            lt_node_t *list_nd = lt_resolve_list(d, (APTR)(uintptr_t)msg[1]);
            const char *name = (const char *)(uintptr_t)msg[2];
            ULONG flags = (ULONG)msg[3];
            BOOL same = (flags & (1U << 15)) != 0;
            lt_node_t *head = list_nd ? list_nd->first_child : d->root_first;
            return (IPTR)(uintptr_t)lt_find_by_name(head, name, !same);
        }
        case MUIM_Listtree_Rename: {
            lt_node_t *nd = ((intptr_t)msg[1] == -2) ? d->active : (lt_node_t *)(uintptr_t)msg[1];
            const char *nn = (const char *)(uintptr_t)msg[2];
            if (nd && nn) {
                size_t nl = wb_strlen(nn);
                if (nl >= sizeof(nd->label)) nl = sizeof(nd->label) - 1;
                wb_memcpy(nd->label, nn, nl);
                nd->label[nl] = '\0';
                nd->tn_Name = nd->label;
                if (!(msg[3] & (1U << 9))) lt_rebuild(cl, obj, d);
            }
            return 0;
        }
        case MUIM_Listtree_Move: {
            lt_node_t *nd = lt_resolve_node(d, lt_resolve_list(d, (APTR)(uintptr_t)msg[1]), (APTR)(uintptr_t)msg[2]);
            lt_node_t *np = lt_resolve_list(d, (APTR)(uintptr_t)msg[3]);
            if (nd && nd != np) {
                lt_unlink(d, nd);
                lt_link_after(d, np, (lt_node_t *)(intptr_t)-1, nd);
                if (np) np->tn_Flags |= MUIS_LT_TNF_LIST;
                lt_rebuild(cl, obj, d);
            }
            return 0;
        }
        case MUIM_Listtree_Exchange:
        case MUIM_Listtree_Sort:
        case MUIM_Listtree_SetDropMark:
            lt_rebuild(cl, obj, d);
            return 0;
        case MUIM_Listtree_TestPos: {
            struct { APTR tree; UWORD flags; LONG entry; UWORD lflags; } *res =
                (void *)(uintptr_t)msg[3];
            if (res) { res->tree = NULL; res->flags = 0; res->entry = -1; res->lflags = 0; }
            return 0;
        }
        default: break;
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ========================================================================= */
/* Registration                                                               */
/* ========================================================================= */
static IPTR mcc_super_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    return boopsi_do_super(cl, obj, msg);
}

void mui_register_mcc_classes(void) {
    mw_make(MUIC_BetterString, MUIC_String, sizeof(bs_data_t), bs_dispatch);
    mw_make(MUIC_Textinput, MUIC_BetterString, 0, textinput_dispatch);
    mw_make(MUIC_NList, MUIC_List, 0, nlist_dispatch);
    mw_make(MUIC_NListview, MUIC_Listview, 0, nlistview_dispatch);
    mw_make(MUIC_NFloattext, MUIC_Floattext, 0, nfloattext_dispatch);
    mw_make(MUIC_NBalance, MUIC_Balance, 0, nbalance_dispatch);
    mw_make(MUIC_Listtree, MUIC_List, sizeof(lt_data_t), listtree_dispatch);
    mw_make("NListtree.mcc", MUIC_List, sizeof(lt_data_t), listtree_dispatch);
    g_cl_te = mw_make(MUIC_TextEditor, MUIC_Area, sizeof(te_data_t), te_dispatch);
    mw_make(MUIC_Textinputscroll, MUIC_TextEditor, 0, textinputscroll_dispatch);
    mw_make(MUIC_Busy, MUIC_Area, sizeof(busy_data_t), busy_dispatch);
    mw_make(MUIC_Lamp, MUIC_Area, sizeof(lamp_data_t), lamp_dispatch);
    mw_make(MUIC_Urltext, MUIC_Area, sizeof(url_data_t), url_dispatch);
    mw_make(MUIC_Hyperlink, MUIC_Area, sizeof(url_data_t), url_dispatch);
    g_cl_tbu = mw_make(MUIC_TheButton, MUIC_Area, sizeof(tbu_data_t), tbu_dispatch);
    g_cl_tb = mw_make(MUIC_TheBar, MUIC_Group, sizeof(tb_data_t), tb_dispatch);
    mw_make(MUIC_TheBarVirt, MUIC_TheBar, 0, tbvirt_dispatch);
    mw_make(MUIC_Aboutbox, MUIC_Window, sizeof(ab_data_t), ab_dispatch);
    /* Additional widely-used MUI .mcc classes (fixes HomeBank, AmiFTP, IRC, mailers, etc.) */
    mw_make("HotkeyString.mcc", MUIC_BetterString, sizeof(bs_data_t), bs_dispatch);
    mw_make("Crawling.mcc", MUIC_Text, 0, mcc_super_dispatch);
    mw_make("InfoText.mcc", MUIC_Text, 0, mcc_super_dispatch);
    mw_make("Popplaceholder.mcc", MUIC_Group, 0, mcc_super_dispatch);
    mw_make("SpeedBar.mcc", MUIC_TheBar, 0, tbvirt_dispatch);
    mw_make("Toolbar.mcc", MUIC_TheBar, 0, tbvirt_dispatch);
    mw_make("HTMLview.mcc", MUIC_TextEditor, 0, textinputscroll_dispatch);
    mw_make("BWin.mcc", MUIC_Window, 0, mcc_super_dispatch);
    mw_make("TransferAnim.mcc", MUIC_Busy, 0, mcc_super_dispatch);
    mw_make("DateString.mcc", MUIC_BetterString, sizeof(bs_data_t), bs_dispatch);
    mw_make("MonthNavigator.mcc", MUIC_Group, 0, mcc_super_dispatch);
    mw_make("Listtree.mcc", MUIC_List, sizeof(lt_data_t), listtree_dispatch);
    mw_make("Balance.mcc", MUIC_Balance, 0, nbalance_dispatch);
}
