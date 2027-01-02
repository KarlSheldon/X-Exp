/* Clean-room MUI 3.8 / MUI 5 (muimaster.library v20.68060):
 *   - All 29 muimaster.library LVOs (MUI_NewObjectA .. MUI_Offset)
 *   - Disk-loaded external .mcc/.mcp discovery via exec_open_library() + MCC_Query(0)
 *   - Notify.mui, Family.mui, Menustrip/Menu/Menuitem/Popmenu,
 *     Application.mui (ReturnID FIFO, PushMethod, InputHandlers, ARexx, Commodities, IFF Save/Load),
 *     Window.mui (Setup/AskMinMax/Layout/Show/Draw/Hide/Cleanup, EventHandlers, CycleChain, ShortHelp),
 *     Aboutmui.mui, Semaphore.mui, Dataspace.mui, Configdata.mui, Datamap.mui, Objectmap.mui,
 *     Textdata.mui, Process.mui, Slave.mui.
 * Strictly portable C11 (GCC m68k freestanding + host Clang/GCC + Windows MSVC). */

#include "libraries/mui_clean.h"
#include "libraries/gadtools.h"
#include "libraries/commodities.h"
#include "libraries/asl.h"
#ifdef PFS3_FREESTANDING
ULONG exec_wait_sig(ULONG sigSet);
#endif

#define ID_PREF MAKE_ID('P','R','E','F')
#define ID_MUIC MAKE_ID('M','U','I','C')

/* ==================== Class Registry & Error State ==================== */
#define MUI_MAX_REG_CLASSES 160
#define MUI_MAX_ACTIVE_APPS 16
#define MUI_MAX_EXT_MCCS    32

static struct IClass *g_mui_classes[MUI_MAX_REG_CLASSES];
static int  g_mui_class_cnt = 0;
static LONG g_mui_error = MUIE_OK;
static BOOL g_mui_inited = FALSE;

#ifdef PFS3_FREESTANDING
typedef struct mui_ext_mcc {
    struct Library *lib;
    struct IClass  *cl;
    char name[64];
} mui_ext_mcc_t;
static mui_ext_mcc_t g_ext_mccs[MUI_MAX_EXT_MCCS];
#endif

typedef struct mui_active_app {
    APTR app;
    char port_name[48];
} mui_active_app_t;
static mui_active_app_t g_active_apps[MUI_MAX_ACTIVE_APPS];

void mui_register_class(struct IClass *cl) {
    if (!cl) return;
    for (int i = 0; i < g_mui_class_cnt; i++) {
        if (g_mui_classes[i] == cl) return;
    }
    if (g_mui_class_cnt < MUI_MAX_REG_CLASSES) {
        g_mui_classes[g_mui_class_cnt++] = cl;
    }
}

int mui_list_classes(const char **out_names, int max_count) {
    int n = 0;
    for (int i = 0; i < g_mui_class_cnt && n < max_count; i++) {
        if (g_mui_classes[i] && g_mui_classes[i]->cl_ID) {
            if (out_names) out_names[n] = g_mui_classes[i]->cl_ID;
            n++;
        }
    }
    return n;
}

LONG MUI_Error(void) {
    LONG e = g_mui_error;
    g_mui_error = MUIE_OK;
    return e;
}

LONG MUI_SetError(LONG num) {
    LONG old = g_mui_error;
    g_mui_error = num;
    return old;
}

struct IClass *MUI_GetClass(CONST_STRPTR classname) {
    if (!classname || !classname[0]) return NULL;
    for (int i = 0; i < g_mui_class_cnt; i++) {
        if (g_mui_classes[i] && g_mui_classes[i]->cl_ID &&
            wb_stricmp(g_mui_classes[i]->cl_ID, classname) == 0) {
            return g_mui_classes[i];
        }
    }
    struct IClass *bc = boopsi_find_class(classname);
    if (bc) return bc;

#ifdef PFS3_FREESTANDING
    /* Check external disk-loaded .mcc / .mcp / .mui class libraries */
    size_t nl = wb_strlen(classname);
    BOOL is_ext = (nl > 4 && (wb_stricmp(classname + nl - 4, ".mcc") == 0 ||
                              wb_stricmp(classname + nl - 4, ".mcp") == 0 ||
                              wb_stricmp(classname + nl - 4, ".mui") == 0));
    if (is_ext) {
        for (int i = 0; i < MUI_MAX_EXT_MCCS; i++) {
            if (g_ext_mccs[i].cl && wb_stricmp(g_ext_mccs[i].name, classname) == 0) {
                return g_ext_mccs[i].cl;
            }
        }
        char path[96];
        wb_snprintf(path, sizeof(path), "mui/%s", classname);
        struct Library *lib = exec_open_library(path, 0);
        if (!lib) lib = exec_open_library(classname, 0);
        if (lib) {
            extern ULONG k68_call_lvo(void *base, int32_t neg_lvo, uint32_t *regs14);
            uint32_t regs[14];
            wb_memset(regs, 0, sizeof(regs));
            regs[0] = 0; /* MCC_Query(0) -> struct MUI_CustomClass * */
            ULONG rv = k68_call_lvo(lib, -30, regs);
            struct MUI_CustomClass *mcc = (struct MUI_CustomClass *)(uintptr_t)rv;
            if (mcc && mcc->mcc_Class) {
                for (int i = 0; i < MUI_MAX_EXT_MCCS; i++) {
                    if (!g_ext_mccs[i].cl) {
                        g_ext_mccs[i].lib = lib;
                        g_ext_mccs[i].cl = mcc->mcc_Class;
                        wb_strncpy(g_ext_mccs[i].name, classname, sizeof(g_ext_mccs[i].name) - 1);
                        break;
                    }
                }
                return mcc->mcc_Class;
            }
            exec_close_library(lib);
        }
    }
#endif
    return NULL;
}

void MUI_FreeClass(struct IClass *classptr) {
    (void)classptr;
}

struct MUI_CustomClass *MUI_CreateCustomClass(struct Library *base, CONST_STRPTR supername,
                                              struct MUI_CustomClass *supermcc, ULONG datasize,
                                              APTR dispatcher) {
    (void)base;
    struct IClass *sup = NULL;
    if (supermcc && supermcc->mcc_Class) sup = supermcc->mcc_Class;
    else if (supername && supername[0]) sup = MUI_GetClass(supername);
    if (!sup) { MUI_SetError(MUIE_MissingLibrary); return NULL; }

    struct MUI_CustomClass *mcc = (struct MUI_CustomClass *)wb_zalloc(sizeof(struct MUI_CustomClass));
    if (!mcc) { MUI_SetError(MUIE_OutOfMemory); return NULL; }

    struct IClass *cl = MakeClass(NULL, NULL, sup, datasize, 0);
    if (!cl) { wb_free(mcc); MUI_SetError(MUIE_OutOfMemory); return NULL; }
    cl->cl_Dispatcher.h_Entry = (ULONG (*)(struct Hook *, APTR, APTR))(uintptr_t)dispatcher;
#ifndef __m68k__
    boopsi_set_dispatcher(cl, (boopsi_disp_t)(uintptr_t)dispatcher);
#endif
    cl->cl_UserData = (ULONG)(uintptr_t)mcc;
    mcc->mcc_Super = sup;
    mcc->mcc_Class = cl;
#ifdef PFS3_FREESTANDING
    mcc->mcc_UtilityBase   = exec_open_library("utility.library", 0);
    mcc->mcc_DOSBase       = exec_open_library("dos.library", 0);
    mcc->mcc_GfxBase       = exec_open_library("graphics.library", 0);
    mcc->mcc_IntuitionBase = exec_open_library("intuition.library", 0);
#endif
    return mcc;
}

BOOL MUI_DeleteCustomClass(struct MUI_CustomClass *mcc) {
    if (!mcc) return FALSE;
    if (mcc->mcc_Class) {
        if (!FreeClass(mcc->mcc_Class)) return FALSE;
    }
#ifdef PFS3_FREESTANDING
    if (mcc->mcc_IntuitionBase) exec_close_library(mcc->mcc_IntuitionBase);
    if (mcc->mcc_GfxBase)       exec_close_library(mcc->mcc_GfxBase);
    if (mcc->mcc_DOSBase)       exec_close_library(mcc->mcc_DOSBase);
    if (mcc->mcc_UtilityBase)   exec_close_library(mcc->mcc_UtilityBase);
#endif
    wb_free(mcc);
    return TRUE;
}

APTR MUI_NewObjectA(CONST_STRPTR classname, struct TagItem *tags) {
    if (!g_mui_inited) mui_init();
    struct IClass *cl = MUI_GetClass(classname);
    if (!cl) { MUI_SetError(MUIE_MissingLibrary); return NULL; }
    return NewObjectA(cl, NULL, tags);
}

APTR mui_new_obj(CONST_STRPTR classname, ...) {
    struct TagItem tv[96];
    int n = 0;
    va_list ap;
    va_start(ap, classname);
    while (n < 94) {
        Tag t = (Tag)va_arg(ap, IPTR);
        tv[n].ti_Tag = t;
        if (t == TAG_DONE) { tv[n].ti_Data = 0; n++; break; }
        tv[n].ti_Data = va_arg(ap, IPTR);
        n++;
        if (t == TAG_MORE) break;
    }
    va_end(ap);
    tv[n].ti_Tag = TAG_DONE;
    tv[n].ti_Data = 0;
    return MUI_NewObjectA(classname, tv);
}

void mui_set(APTR obj, Tag attr, IPTR val) {
    struct TagItem t[2];
    t[0].ti_Tag = attr; t[0].ti_Data = val;
    t[1].ti_Tag = TAG_DONE; t[1].ti_Data = 0;
    (void)boopsi_set_attrs_ex(obj, t, NULL, 0);
}

ULONG mui_get(APTR obj, Tag attr, IPTR *out) {
    return boopsi_get_attr_ptr(attr, obj, out);
}

void MUI_DisposeObject(APTR obj) {
    DisposeObject(obj);
}

/* ==================== MUI_MakeObjectA (all 16 MUIO_* types) ==================== */
APTR MUI_MakeObjectA(LONG type, IPTR *params) {
    if (!g_mui_inited) mui_init();
    if (!params && type != MUIO_HSpace && type != MUIO_VSpace) return NULL;
    switch (type) {
        case MUIO_Label: {
            const char *lbl = (const char *)(uintptr_t)params[0];
            ULONG fl = (ULONG)params[1];
            const char *pp = (fl & MUIO_Label_LeftAligned) ? "\33l" :
                             (fl & MUIO_Label_Centered) ? "\33c" : "\33r";
            BYTE hichar = (BYTE)(fl & 0xFFU);
            return mui_new_obj(MUIC_Text,
                MUIA_Text_Contents, (IPTR)(uintptr_t)(lbl ? lbl : ""),
                MUIA_Text_PreParse, (IPTR)(uintptr_t)pp,
                MUIA_Text_HiChar,   (IPTR)(UBYTE)hichar,
                MUIA_Frame,         (IPTR)((fl & (MUIO_Label_SingleFrame | MUIO_Label_DoubleFrame)) ? MUIV_Frame_Button : MUIV_Frame_None),
                MUIA_FrameVisible,  (IPTR)0,
                MUIA_FillArea,      (IPTR)0,
                MUIA_Text_SetMax,   (IPTR)1,
                TAG_DONE);
        }
        case MUIO_Button: {
            const char *lbl = (const char *)(uintptr_t)params[0];
            char clean[96]; char hi = 0;
            int o = 0;
            if (lbl) {
                for (int i = 0; lbl[i] && o < 95; i++) {
                    if (lbl[i] == '_' && lbl[i + 1] && !hi) { hi = lbl[++i]; }
                    clean[o++] = lbl[i];
                }
            }
            clean[o] = '\0';
            return mui_new_obj(MUIC_Text,
                MUIA_Frame,         (IPTR)MUIV_Frame_Button,
                MUIA_Background,    (IPTR)MUII_ButtonBack,
                MUIA_InputMode,     (IPTR)MUIV_InputMode_RelVerify,
                MUIA_Text_Contents, (IPTR)(uintptr_t)clean,
                MUIA_Text_PreParse, (IPTR)(uintptr_t)"\33c",
                MUIA_Text_HiChar,   (IPTR)(UBYTE)hi,
                MUIA_ControlChar,   (IPTR)(UBYTE)(hi >= 'A' && hi <= 'Z' ? hi + 32 : hi),
                MUIA_CycleChain,    (IPTR)1,
                TAG_DONE);
        }
        case MUIO_Checkmark: {
            const char *lbl = (const char *)(uintptr_t)params[0];
            return mui_new_obj(MUIC_Image,
                MUIA_Frame,         (IPTR)MUIV_Frame_ImageButton,
                MUIA_Background,    (IPTR)MUII_ButtonBack,
                MUIA_InputMode,     (IPTR)MUIV_InputMode_Toggle,
                MUIA_Image_Spec,    (IPTR)MUII_CheckMark,
                MUIA_ShowSelState,  (IPTR)0,
                MUIA_FixWidth,      (IPTR)18,
                MUIA_FixHeight,     (IPTR)16,
                MUIA_CycleChain,    (IPTR)1,
                MUIA_ShortHelp,     (IPTR)(uintptr_t)(lbl ? lbl : ""),
                TAG_DONE);
        }
        case MUIO_Cycle:
            return mui_new_obj(MUIC_Cycle,
                MUIA_Cycle_Entries, (IPTR)params[1],
                MUIA_CycleChain,    (IPTR)1,
                TAG_DONE);
        case MUIO_Radio:
            return mui_new_obj(MUIC_Radio,
                MUIA_Frame,         (IPTR)(params[0] ? MUIV_Frame_Group : MUIV_Frame_None),
                MUIA_FrameTitle,    (IPTR)params[0],
                MUIA_Radio_Entries, (IPTR)params[1],
                TAG_DONE);
        case MUIO_Slider:
            return mui_new_obj(MUIC_Slider,
                MUIA_Numeric_Min,   (IPTR)params[1],
                MUIA_Numeric_Max,   (IPTR)params[2],
                MUIA_CycleChain,    (IPTR)1,
                TAG_DONE);
        case MUIO_String:
            return mui_new_obj(MUIC_String,
                MUIA_Frame,         (IPTR)MUIV_Frame_String,
                MUIA_String_MaxLen, (IPTR)(params[1] ? params[1] : (IPTR)128),
                MUIA_CycleChain,    (IPTR)1,
                TAG_DONE);
        case MUIO_PopButton:
            return mui_new_obj(MUIC_Image,
                MUIA_Frame,         (IPTR)MUIV_Frame_ImageButton,
                MUIA_Background,    (IPTR)MUII_PopupBack,
                MUIA_InputMode,     (IPTR)MUIV_InputMode_RelVerify,
                MUIA_Image_Spec,    (IPTR)(params[0] ? params[0] : MUII_PopUp),
                MUIA_FixWidth,      (IPTR)18,
                MUIA_CycleChain,    (IPTR)1,
                TAG_DONE);
        case MUIO_HSpace: {
            LONG sp = params ? (LONG)params[0] : 0;
            if (sp > 0) return mui_new_obj(MUIC_Rectangle, MUIA_FixWidth, (IPTR)sp, TAG_DONE);
            return mui_new_obj(MUIC_Rectangle, MUIA_Weight, (IPTR)100, TAG_DONE);
        }
        case MUIO_VSpace: {
            LONG sp = params ? (LONG)params[0] : 0;
            if (sp > 0) return mui_new_obj(MUIC_Rectangle, MUIA_FixHeight, (IPTR)sp, TAG_DONE);
            return mui_new_obj(MUIC_Rectangle, MUIA_Weight, (IPTR)100, TAG_DONE);
        }
        case MUIO_HBar:
            return mui_new_obj(MUIC_Rectangle, MUIA_Rectangle_HBar, (IPTR)1, MUIA_FixHeight, (IPTR)(params[0] > 2 ? params[0] : 4), TAG_DONE);
        case MUIO_VBar:
            return mui_new_obj(MUIC_Rectangle, MUIA_Rectangle_VBar, (IPTR)1, MUIA_FixWidth, (IPTR)(params[0] > 2 ? params[0] : 4), TAG_DONE);
        case MUIO_BarTitle:
            return mui_new_obj(MUIC_Rectangle, MUIA_Rectangle_HBar, (IPTR)1, MUIA_Rectangle_BarTitle, (IPTR)params[0], MUIA_FixHeight, (IPTR)12, TAG_DONE);
        case MUIO_Menuitem:
            return mui_new_obj(MUIC_Menuitem,
                MUIA_Menuitem_Title,    (IPTR)params[0],
                MUIA_Menuitem_Shortcut, (IPTR)params[1],
                MUIA_UserData,          (IPTR)params[3],
                TAG_DONE);
        case MUIO_NumericButton:
            return mui_new_obj(MUIC_Numericbutton,
                MUIA_Numeric_Min,    (IPTR)params[1],
                MUIA_Numeric_Max,    (IPTR)params[2],
                MUIA_Numeric_Format, (IPTR)params[3],
                MUIA_CycleChain,     (IPTR)1,
                TAG_DONE);
        case MUIO_MenustripNM: {
            struct NewMenu *nm = (struct NewMenu *)(uintptr_t)params[0];
            APTR ms = mui_new_obj(MUIC_Menustrip, TAG_DONE);
            if (!ms || !nm) return ms;
            APTR cur_menu = NULL;
            for (int i = 0; nm[i].nm_Type != NM_END; i++) {
                if (nm[i].nm_Type == NM_TITLE) {
                    cur_menu = mui_new_obj(MUIC_Menu, MUIA_Menu_Title, (IPTR)(uintptr_t)nm[i].nm_Label, TAG_DONE);
                    if (cur_menu) {
                        struct MUIP_Family_Obj fa = { MUIM_Family_AddTail, cur_menu };
                        boopsi_do_method(ms, (Msg)&fa);
                    }
                } else if (nm[i].nm_Type == NM_ITEM && cur_menu) {
                    APTR mi = mui_new_obj(MUIC_Menuitem,
                        MUIA_Menuitem_Title,    (IPTR)(uintptr_t)nm[i].nm_Label,
                        MUIA_Menuitem_Shortcut, (IPTR)(uintptr_t)nm[i].nm_CommKey,
                        MUIA_Menuitem_Checkit,  (IPTR)((nm[i].nm_Flags & CHECKIT) ? 1 : 0),
                        MUIA_Menuitem_Checked,  (IPTR)((nm[i].nm_Flags & CHECKED) ? 1 : 0),
                        MUIA_Menuitem_Toggle,   (IPTR)((nm[i].nm_Flags & MENUTOGGLE) ? 1 : 0),
                        MUIA_UserData,          (IPTR)(uintptr_t)nm[i].nm_UserData,
                        TAG_DONE);
                    if (mi) {
                        struct MUIP_Family_Obj fa = { MUIM_Family_AddTail, mi };
                        boopsi_do_method(cur_menu, (Msg)&fa);
                    }
                }
            }
            return ms;
        }
        default:
            return NULL;
    }
}

/* ==================== Clipping / Pen / Refresh / Layout Helpers ==================== */
#define MUI_CLIP_STACK_MAX 24
typedef struct mui_clip_ent {
    struct RastPort *rp;
    struct Rectangle old_bounds;
    BOOL old_has_clip;
    BOOL used;
} mui_clip_ent_t;
static mui_clip_ent_t g_clip_stack[MUI_CLIP_STACK_MAX];

APTR MUI_AddClipping(struct MUI_RenderInfo *mri, WORD left, WORD top, WORD width, WORD height) {
    if (!mri || !mri->mri_RastPort) return NULL;
    struct RastPort *rp = mri->mri_RastPort;
    mui_clip_ent_t *ce = NULL;
    for (int i = 0; i < MUI_CLIP_STACK_MAX; i++) {
        if (!g_clip_stack[i].used) { ce = &g_clip_stack[i]; break; }
    }
    if (!ce) return NULL;
    ce->used = TRUE;
    ce->rp = rp;
    ce->old_bounds = rp->ClipBounds;
    ce->old_has_clip = rp->HasClip;
    LONG ax0 = rp->OriginX + (LONG)left;
    LONG ay0 = rp->OriginY + (LONG)top;
    LONG ax1 = ax0 + (LONG)width - 1;
    LONG ay1 = ay0 + (LONG)height - 1;
    if (ce->old_has_clip) {
        if (ax0 < ce->old_bounds.MinX) ax0 = ce->old_bounds.MinX;
        if (ay0 < ce->old_bounds.MinY) ay0 = ce->old_bounds.MinY;
        if (ax1 > ce->old_bounds.MaxX) ax1 = ce->old_bounds.MaxX;
        if (ay1 > ce->old_bounds.MaxY) ay1 = ce->old_bounds.MaxY;
    }
    rp->HasClip = TRUE;
    rp->ClipBounds.MinX = (WORD)ax0;
    rp->ClipBounds.MinY = (WORD)ay0;
    rp->ClipBounds.MaxX = (WORD)ax1;
    rp->ClipBounds.MaxY = (WORD)ay1;
    return ce;
}

void MUI_RemoveClipping(struct MUI_RenderInfo *mri, APTR handle) {
    (void)mri;
    if (!handle) return;
    mui_clip_ent_t *ce = (mui_clip_ent_t *)handle;
    if (!ce->used) return;
    if (ce->rp) {
        ce->rp->ClipBounds = ce->old_bounds;
        ce->rp->HasClip = ce->old_has_clip;
    }
    ce->used = FALSE;
    ce->rp = NULL;
}

APTR MUI_AddClipRegion(struct MUI_RenderInfo *mri, struct Region *r) {
    if (!mri || !r) return NULL;
    return MUI_AddClipping(mri, r->bounds.MinX, r->bounds.MinY,
                           (WORD)(r->bounds.MaxX - r->bounds.MinX + 1),
                           (WORD)(r->bounds.MaxY - r->bounds.MinY + 1));
}

void MUI_RemoveClipRegion(struct MUI_RenderInfo *mri, APTR handle) {
    MUI_RemoveClipping(mri, handle);
}

BOOL MUI_BeginRefresh(struct MUI_RenderInfo *mri, ULONG flags) {
    (void)flags;
    if (!mri) return FALSE;
    mri->mri_Flags |= MUIMRI_REFRESHMODE;
    return TRUE;
}

void MUI_EndRefresh(struct MUI_RenderInfo *mri, ULONG flags) {
    (void)flags;
    if (!mri) return;
    mri->mri_Flags &= ~MUIMRI_REFRESHMODE;
}

LONG MUI_ObtainPen(struct MUI_RenderInfo *mri, const struct MUI_PenSpec *spec, ULONG flags) {
    (void)mri; (void)flags;
    if (!spec) return 1;
    ULONG argb = mui_parse_penspec(spec->buf, mui_pen_argb(MPEN_TEXT));
    return (LONG)(argb & 0x00FFFFFFU);
}

void MUI_ReleasePen(struct MUI_RenderInfo *mri, LONG pen) {
    (void)mri; (void)pen;
}

void MUI_RequestIDCMP(APTR obj, ULONG flags) {
    if (!boopsi_is_object(obj) || !flags) return;
    struct MUI_AreaData *ad = mui_ad(obj);
    if (ad && ad->mad_RenderInfo && ad->mad_RenderInfo->mri_Window) {
        ad->mad_RenderInfo->mri_Window->IDCMPFlags |= flags;
    }
}
void MUI_RejectIDCMP(APTR obj, ULONG flags) {
    if (!boopsi_is_object(obj) || !flags) return;
    struct MUI_AreaData *ad = mui_ad(obj);
    if (ad && ad->mad_RenderInfo && ad->mad_RenderInfo->mri_Window) {
        ad->mad_RenderInfo->mri_Window->IDCMPFlags &= ~flags;
    }
}

void MUI_Redraw(APTR obj, ULONG flags) {
    if (!boopsi_is_object(obj)) return;
    struct MUI_AreaData *ad = mui_ad(obj);
    ad->mad_Flags |= flags ? flags : MADF_DRAWOBJECT;
    if (ad->mad_RenderInfo && ad->mad_RenderInfo->mri_WindowObject) {
        mui_win_request_redraw(ad->mad_RenderInfo->mri_WindowObject, obj);
    } else if (ad->mad_RenderInfo && ad->mad_RenderInfo->mri_RastPort) {
        struct MUIP_Draw md = { MUIM_Draw, flags ? flags : MADF_DRAWOBJECT };
        boopsi_do_method(obj, (Msg)&md);
    }
}

BOOL MUI_Layout(APTR obj, LONG left, LONG top, LONG width, LONG height, ULONG flags) {
    if (!boopsi_is_object(obj)) return FALSE;
    struct MUI_AreaData *ad = mui_ad(obj);
    if (width < 0) width = 0;
    if (height < 0) height = 0;
    ad->mad_Box.Left = (WORD)left;
    ad->mad_Box.Top = (WORD)top;
    ad->mad_Box.Width = (WORD)width;
    ad->mad_Box.Height = (WORD)height;
    struct MUIP_Layout ml = { MUIM_Layout, left, top, width, height, flags };
    (void)boopsi_do_method(obj, (Msg)&ml);
    return TRUE;
}

BOOL MUI_LayoutObj(APTR obj, LONG left, LONG top, LONG width, LONG height, ULONG flags) {
    return MUI_Layout(obj, left, top, width, height, flags);
}

ULONG MUI_Show(APTR obj) {
    ULONG m = MUIM_Show;
    return (ULONG)boopsi_do_method(obj, &m);
}

ULONG MUI_Hide(APTR obj) {
    ULONG m = MUIM_Hide;
    return (ULONG)boopsi_do_method(obj, &m);
}

void MUI_Offset(APTR obj, LONG addx, LONG addy) {
    if (!boopsi_is_object(obj)) return;
    struct MUI_AreaData *ad = mui_ad(obj);
    ad->mad_Box.Left = (WORD)(ad->mad_Box.Left + addx);
    ad->mad_Box.Top  = (WORD)(ad->mad_Box.Top + addy);
    if (boopsi_is_subclass(OCLASS(obj), MUIC_Group)) {
        IPTR lp = 0;
        boopsi_get_attr_ptr(MUIA_Group_ChildList, obj, &lp);
        struct MinList *ml = (struct MinList *)(uintptr_t)lp;
        if (ml) {
            APTR cs = ml->mlh_Head, ch;
            while ((ch = NextObject(&cs)) != NULL) MUI_Offset(ch, addx, addy);
        }
    }
}

/* ==================== ASL & Requester Helpers ==================== */
APTR MUI_AllocAslRequest(ULONG reqType, struct TagItem *tagList) {
#ifdef PFS3_FREESTANDING
    return AllocAslRequest(reqType, tagList);
#else
    (void)reqType; (void)tagList; return NULL;
#endif
}

void MUI_FreeAslRequest(APTR requester) {
#ifdef PFS3_FREESTANDING
    FreeAslRequest(requester);
#else
    (void)requester;
#endif
}

BOOL MUI_AslRequest(APTR requester, struct TagItem *tagList) {
#ifdef PFS3_FREESTANDING
    return AslRequest(requester, tagList);
#else
    (void)requester; (void)tagList; return FALSE;
#endif
}

static void mui_format_params(char *out, size_t cap, const char *fmt, const ULONG *params) {
    size_t o = 0;
    int pi = 0;
    if (!fmt) { out[0] = '\0'; return; }
    for (size_t i = 0; fmt[i] && o + 1 < cap; i++) {
        if (fmt[i] != '%') { out[o++] = fmt[i]; continue; }
        i++;
        if (fmt[i] == '%') { out[o++] = '%'; continue; }
        if (fmt[i] == 'l') i++;
        char spec = fmt[i];
        if (!spec) break;
        ULONG val = params ? params[pi++] : 0;
        char tmp[48];
        if (spec == 's') {
            const char *s = val ? (const char *)(uintptr_t)val : "(null)";
            while (*s && o + 1 < cap) out[o++] = *s++;
        } else if (spec == 'd') {
            wb_snprintf(tmp, sizeof(tmp), "%ld", (long)(int32_t)val);
            for (int k = 0; tmp[k] && o + 1 < cap; k++) out[o++] = tmp[k];
        } else if (spec == 'u') {
            wb_snprintf(tmp, sizeof(tmp), "%lu", (unsigned long)val);
            for (int k = 0; tmp[k] && o + 1 < cap; k++) out[o++] = tmp[k];
        } else if (spec == 'x' || spec == 'X') {
            wb_snprintf(tmp, sizeof(tmp), spec == 'x' ? "%lx" : "%lX", (unsigned long)val);
            for (int k = 0; tmp[k] && o + 1 < cap; k++) out[o++] = tmp[k];
        } else if (spec == 'c') {
            out[o++] = (char)(val & 0xFFU);
        }
    }
    out[o] = '\0';
}

LONG MUI_RequestA(APTR app, APTR win, ULONG flags, CONST_STRPTR title,
                  CONST_STRPTR gadgets, CONST_STRPTR format, APTR params) {
    (void)flags;
    char body[512];
    mui_format_params(body, sizeof(body), format, (const ULONG *)params);
#ifdef PFS3_FREESTANDING
    if (intuition_get_wb_screen()) {
        if (app) mui_set(app, MUIA_Application_Sleep, 1);
        struct EasyStruct es;
        es.es_StructSize = sizeof(es);
        es.es_Flags = 0;
        es.es_Title = (STRPTR)(title ? title : "MUI Request");
        es.es_TextFormat = body;
        es.es_GadgetFormat = (STRPTR)(gadgets ? gadgets : "OK");
        struct Window *iw = NULL;
        if (win) { IPTR wp = 0; mui_get(win, MUIA_Window_Window, &wp); iw = (struct Window *)(uintptr_t)wp; }
        LONG rc = EasyRequestArgs(iw, &es, NULL, NULL);
        if (app) mui_set(app, MUIA_Application_Sleep, 0);
        return rc;
    }
#endif
    (void)app; (void)win; (void)title; (void)gadgets;
    return 1;
}

/* ==================== Notify.mui ==================== */
#define MUI_MAX_NOTIFY_RULES 24
typedef struct mui_notify_rule {
    ULONG trig_attr;
    ULONG trig_val;
    APTR  dest;
    ULONG nparams;
    IPTR  params[6];
} mui_notify_rule_t;

typedef struct mui_notify_list {
    mui_notify_rule_t rules[MUI_MAX_NOTIFY_RULES];
    int count;
    int depth;
    char help_node[64];
    ULONG help_line;
} mui_notify_list_t;

static APTR resolve_notify_dest(APTR src, APTR dest) {
    IPTR dv = (IPTR)(uintptr_t)dest;
    if (dv == MUIV_Notify_Self) return src;
    if (dv == MUIV_Notify_Parent) return (APTR)(uintptr_t)mui_nd(src)->priv3;
    if (dv == MUIV_Notify_ParentParent) {
        APTR p = (APTR)(uintptr_t)mui_nd(src)->priv3;
        return p ? (APTR)(uintptr_t)mui_nd(p)->priv3 : NULL;
    }
    if (dv == MUIV_Notify_Window) {
        APTR cur = src;
        while (cur && boopsi_is_object(cur)) {
            if (boopsi_is_subclass(OCLASS(cur), MUIC_Window)) return cur;
            cur = (APTR)(uintptr_t)mui_nd(cur)->priv3;
        }
        if (boopsi_is_subclass(OCLASS(src), MUIC_Area) && mui_ad(src)->mad_RenderInfo) {
            return mui_ad(src)->mad_RenderInfo->mri_WindowObject;
        }
        return NULL;
    }
    if (dv == MUIV_Notify_Application) {
        struct MUI_GlobalInfo *gi = mui_nd(src)->mnd_GlobalInfo;
        if (gi && gi->mgi_ApplicationObject) return gi->mgi_ApplicationObject;
        APTR cur = src;
        while (cur && boopsi_is_object(cur)) {
            if (boopsi_is_subclass(OCLASS(cur), MUIC_Application)) return cur;
            cur = (APTR)(uintptr_t)mui_nd(cur)->priv3;
        }
        return NULL;
    }
    return dest;
}

void mui_notify_fire(APTR obj, Tag attr, IPTR val) {
    if (!boopsi_is_object(obj)) return;
    struct MUI_NotifyData *nd = mui_nd(obj);
    mui_notify_list_t *nl = (mui_notify_list_t *)(uintptr_t)nd->priv1;
    if (!nl || nl->depth > 4) return;
    nl->depth++;
    for (int i = 0; i < nl->count; i++) {
        mui_notify_rule_t *r = &nl->rules[i];
        if (r->trig_attr != attr) continue;
        if (r->trig_val != MUIV_EveryTime && r->trig_val != val) continue;
        APTR dest = resolve_notify_dest(obj, r->dest);
        if (!dest || !boopsi_is_object(dest)) continue;
        ULONG msg[8];
        for (ULONG k = 0; k < r->nparams && k < 6; k++) {
            IPTR pv = r->params[k];
            if (pv == MUIV_TriggerValue) pv = val;
            else if (pv == MUIV_NotTriggerValue) pv = val ? 0 : 1;
            msg[k] = (ULONG)pv;
        }
        if (r->nparams >= 1) {
            if (msg[0] == MUIM_Set && r->nparams >= 3) {
                mui_set(dest, msg[1], (IPTR)msg[2]);
            } else if (msg[0] == MUIM_NoNotifySet && r->nparams >= 3) {
                struct TagItem t[3] = {
                    { MUIA_NoNotify, 1 }, { msg[1], (IPTR)msg[2] }, { TAG_DONE, 0 }
                };
                boopsi_set_attrs_ex(dest, t, NULL, 0);
            } else if (msg[0] == MUIM_Application_ReturnID && r->nparams >= 2) {
                mui_app_push_retid(dest, msg[1]);
            } else if (msg[0] == MUIM_CallHook && r->nparams >= 2) {
                struct Hook *h = (struct Hook *)(uintptr_t)r->params[1];
                IPTR hp = (r->nparams >= 3) ? r->params[2] : val;
                if (hp == MUIV_TriggerValue) hp = val;
                if (h) (void)CallHookPkt(h, dest, (APTR)(uintptr_t)hp);
            } else {
                (void)boopsi_do_method(dest, msg);
            }
        }
    }
    nl->depth--;
}

void mui_notify_clear(APTR obj) {
    if (!boopsi_is_object(obj)) return;
    struct MUI_NotifyData *nd = mui_nd(obj);
    mui_notify_list_t *nl = (mui_notify_list_t *)(uintptr_t)nd->priv1;
    if (nl) { wb_free(nl); nd->priv1 = 0; }
}

void mui_set_parent_recursive(APTR obj, APTR parent, struct MUI_GlobalInfo *gi) {
    if (!boopsi_is_object(obj)) return;
    struct MUI_NotifyData *nd = mui_nd(obj);
    if (parent) nd->priv3 = (IPTR)(uintptr_t)parent;
    if (gi) nd->mnd_GlobalInfo = gi;
    if (boopsi_is_subclass(OCLASS(obj), MUIC_Group)) {
        IPTR lp = 0;
        boopsi_get_attr_ptr(MUIA_Group_ChildList, obj, &lp);
        struct MinList *ml = (struct MinList *)(uintptr_t)lp;
        if (ml) {
            APTR cs = ml->mlh_Head, ch;
            while ((ch = NextObject(&cs)) != NULL) mui_set_parent_recursive(ch, obj, gi);
        }
    }
}

static IPTR notify_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        struct MUI_NotifyData *nd = mui_nd(o);
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_UserData) nd->mnd_UserData = (ULONG)ti->ti_Data;
            else if (ti->ti_Tag == MUIA_ObjectID) nd->mnd_ObjectID = (ULONG)ti->ti_Data;
            else if (ti->ti_Tag == MUIA_HelpNode && ti->ti_Data) {
                mui_notify_list_t *nl = (mui_notify_list_t *)wb_zalloc(sizeof(mui_notify_list_t));
                if (nl) { wb_strncpy(nl->help_node, (const char *)(uintptr_t)ti->ti_Data, 63); nd->priv1 = (IPTR)(uintptr_t)nl; }
            }
        }
        return (IPTR)o;
    }
    struct MUI_NotifyData *nd = mui_nd(obj);
    if (mid == OM_DISPOSE) {
        mui_notify_clear(obj);
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET || mid == OM_UPDATE) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        BOOL no_not = FALSE;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_NoNotify) no_not = ti->ti_Data ? TRUE : FALSE;
            else if (ti->ti_Tag == MUIA_UserData) nd->mnd_UserData = (ULONG)ti->ti_Data;
            else if (ti->ti_Tag == MUIA_ObjectID) nd->mnd_ObjectID = (ULONG)ti->ti_Data;
        }
        (void)no_not;
        return 1;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (!og->opg_Storage) return 0;
        switch (og->opg_AttrID) {
            case MUIA_UserData: *og->opg_Storage = (IPTR)nd->mnd_UserData; return 1;
            case MUIA_ObjectID: *og->opg_Storage = (IPTR)nd->mnd_ObjectID; return 1;
            case MUIA_Parent:   *og->opg_Storage = nd->priv3; return 1;
            case MUIA_Version:  *og->opg_Storage = 20; return 1;
            case MUIA_Revision: *og->opg_Storage = 60; return 1;
            case MUIA_ApplicationObject:
                *og->opg_Storage = nd->mnd_GlobalInfo ? (IPTR)(uintptr_t)nd->mnd_GlobalInfo->mgi_ApplicationObject : 0;
                return 1;
            default: return 0;
        }
    }
    if (mid == MUIM_Notify) {
        struct MUIP_Notify *mn = (struct MUIP_Notify *)msg;
        mui_notify_list_t *nl = (mui_notify_list_t *)(uintptr_t)nd->priv1;
        if (!nl) {
            nl = (mui_notify_list_t *)wb_zalloc(sizeof(mui_notify_list_t));
            if (!nl) return 0;
            nd->priv1 = (IPTR)(uintptr_t)nl;
        }
        if (nl->count < MUI_MAX_NOTIFY_RULES) {
            mui_notify_rule_t *r = &nl->rules[nl->count++];
            r->trig_attr = mn->TrigAttr;
            r->trig_val = mn->TrigVal;
            r->dest = mn->DestObj;
            r->nparams = mn->FollowParams <= 6 ? mn->FollowParams : 6;
            r->params[0] = mn->p0; r->params[1] = mn->p1;
            r->params[2] = mn->p2; r->params[3] = mn->p3;
        }
        return 1;
    }
    if (mid == MUIM_KillNotify) {
        ULONG ta = ((struct MUIP_KillNotify *)msg)->TrigAttr;
        mui_notify_list_t *nl = (mui_notify_list_t *)(uintptr_t)nd->priv1;
        if (nl) {
            int w = 0;
            for (int i = 0; i < nl->count; i++) {
                if (nl->rules[i].trig_attr != ta) nl->rules[w++] = nl->rules[i];
            }
            nl->count = w;
        }
        return 1;
    }
    if (mid == MUIM_KillNotifyObj) {
        struct MUIP_KillNotifyObj *kn = (struct MUIP_KillNotifyObj *)msg;
        mui_notify_list_t *nl = (mui_notify_list_t *)(uintptr_t)nd->priv1;
        if (nl) {
            int w = 0;
            for (int i = 0; i < nl->count; i++) {
                if (!(nl->rules[i].trig_attr == kn->TrigAttr && nl->rules[i].dest == kn->dest)) {
                    nl->rules[w++] = nl->rules[i];
                }
            }
            nl->count = w;
        }
        return 1;
    }
    if (mid == MUIM_Set) {
        struct MUIP_Set *ms = (struct MUIP_Set *)msg;
        mui_set(obj, ms->attr, ms->val);
        return 1;
    }
    if (mid == MUIM_NoNotifySet) {
        struct MUIP_NoNotifySet *ms = (struct MUIP_NoNotifySet *)msg;
        struct TagItem t[3] = { { MUIA_NoNotify, 1 }, { ms->attr, ms->val }, { TAG_DONE, 0 } };
        return (IPTR)boopsi_set_attrs_ex(obj, t, NULL, 0);
    }
    if (mid == MUIM_MultiSet) {
        struct MUIP_MultiSet *mm = (struct MUIP_MultiSet *)msg;
        for (int i = 0; i < 32 && mm->objs[i]; i++) mui_set(mm->objs[i], mm->attr, mm->val);
        return 1;
    }
    if (mid == MUIM_CallHook) {
        struct MUIP_CallHook *ch = (struct MUIP_CallHook *)msg;
        if (ch->Hook) return (IPTR)CallHookPkt(ch->Hook, obj, (APTR)(uintptr_t)ch->param1);
        return 0;
    }
    if (mid == MUIM_WriteLong) {
        struct MUIP_WriteLong *wl = (struct MUIP_WriteLong *)msg;
        if (wl->memory) *wl->memory = wl->val;
        return 1;
    }
    if (mid == MUIM_WriteString) {
        struct MUIP_WriteString *ws = (struct MUIP_WriteString *)msg;
        if (ws->memory && ws->str) wb_strcpy(ws->memory, ws->str);
        return 1;
    }
    if (mid == MUIM_FindUData) {
        return (nd->mnd_UserData == ((struct MUIP_FindUData *)msg)->udata) ? (IPTR)obj : 0;
    }
    if (mid == MUIM_FindObject) {
        return (obj == ((struct MUIP_FindObject *)msg)->findme) ? (IPTR)obj : 0;
    }
    if (mid == MUIM_GetUData) {
        struct MUIP_GetUData *gu = (struct MUIP_GetUData *)msg;
        ULONG fm[2] = { MUIM_FindUData, gu->udata };
        APTR f = (APTR)boopsi_do_method(obj, fm);
        if (!f) return 0;
        return (IPTR)boopsi_get_attr_ptr(gu->attr, f, gu->storage);
    }
    if (mid == MUIM_SetUData || mid == MUIM_SetUDataOnce) {
        struct MUIP_SetUData *su = (struct MUIP_SetUData *)msg;
        ULONG fm[2] = { MUIM_FindUData, su->udata };
        APTR f = (APTR)boopsi_do_method(obj, fm);
        if (!f) return 0;
        mui_set(f, su->attr, su->val);
        return 1;
    }
    if (mid == MUIM_GetConfigItem) {
        struct MUIP_GetConfigItem *gc = (struct MUIP_GetConfigItem *)msg;
        if (gc->storage && gc->id == MUICFG_PublicScreen) {
            *gc->storage = (IPTR)(uintptr_t)"Workbench";
            return 1;
        }
        return 0;
    }
    return 0;
}

/* ==================== Family / Menustrip / Menu / Menuitem ==================== */
typedef struct mui_family_data {
    struct MinList list;
    LONG count;
    char title[64];
    char shortcut[8];
    ULONG enabled, checkit, checked, toggle, exclude;
    struct Menu *built_menu;
} mui_family_data_t;

static IPTR family_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        mui_family_data_t *fd = (mui_family_data_t *)INST_DATA(cl, o);
        fd->list.mlh_Head = (struct MinNode *)&fd->list.mlh_Tail;
        fd->list.mlh_Tail = NULL;
        fd->list.mlh_TailPred = (struct MinNode *)&fd->list.mlh_Head;
        fd->enabled = 1;
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case MUIA_Family_Child:
                    if (ti->ti_Data) {
                        struct MUIP_Family_Obj fa = { MUIM_Family_AddTail, (APTR)(uintptr_t)ti->ti_Data };
                        boopsi_do_method(o, (Msg)&fa);
                    }
                    break;
                case MUIA_Menu_Title:
                case MUIA_Menuitem_Title:
                    if (ti->ti_Data && (IPTR)ti->ti_Data != (IPTR)-1)
                        wb_strncpy(fd->title, (const char *)(uintptr_t)ti->ti_Data, 63);
                    else if ((IPTR)ti->ti_Data == (IPTR)-1)
                        wb_strcpy(fd->title, "-");
                    break;
                case MUIA_Menuitem_Shortcut:
                    if (ti->ti_Data && (IPTR)ti->ti_Data != (IPTR)-1)
                        wb_strncpy(fd->shortcut, (const char *)(uintptr_t)ti->ti_Data, 7);
                    break;
                case MUIA_Menustrip_Enabled:
                case MUIA_Menu_Enabled:
                case MUIA_Menuitem_Enabled: fd->enabled = ti->ti_Data ? 1 : 0; break;
                case MUIA_Menuitem_Checkit: fd->checkit = ti->ti_Data ? 1 : 0; break;
                case MUIA_Menuitem_Checked: fd->checked = ti->ti_Data ? 1 : 0; break;
                case MUIA_Menuitem_Toggle:  fd->toggle  = ti->ti_Data ? 1 : 0; break;
                case MUIA_Menuitem_Exclude: fd->exclude = (ULONG)ti->ti_Data; break;
                default: break;
            }
        }
        return (IPTR)o;
    }
    mui_family_data_t *fd = (mui_family_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        if (fd->built_menu) { wb_free(fd->built_menu); fd->built_menu = NULL; }
        while (fd->list.mlh_Head && fd->list.mlh_Head->mln_Succ) {
            DisposeObject(BASEOBJECT(fd->list.mlh_Head));
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Menuitem_Checked) { fd->checked = ti->ti_Data ? 1 : 0; mui_notify_fire(obj, MUIA_Menuitem_Checked, fd->checked); }
            else if (ti->ti_Tag == MUIA_Menuitem_Enabled || ti->ti_Tag == MUIA_Menu_Enabled || ti->ti_Tag == MUIA_Menustrip_Enabled) fd->enabled = ti->ti_Data ? 1 : 0;
            else if (ti->ti_Tag == MUIA_Menuitem_Title && ti->ti_Data) wb_strncpy(fd->title, (const char *)(uintptr_t)ti->ti_Data, 63);
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage) {
            if (og->opg_AttrID == MUIA_Family_List)       { *og->opg_Storage = (IPTR)(uintptr_t)&fd->list; return 1; }
            if (og->opg_AttrID == MUIA_Family_ChildCount) { *og->opg_Storage = (IPTR)fd->count; return 1; }
            if (og->opg_AttrID == MUIA_Menuitem_Checked)  { *og->opg_Storage = (IPTR)fd->checked; return 1; }
            if (og->opg_AttrID == MUIA_Menuitem_Enabled || og->opg_AttrID == MUIA_Menu_Enabled || og->opg_AttrID == MUIA_Menustrip_Enabled) { *og->opg_Storage = (IPTR)fd->enabled; return 1; }
            if (og->opg_AttrID == MUIA_Menuitem_Title || og->opg_AttrID == MUIA_Menu_Title) { *og->opg_Storage = (IPTR)(uintptr_t)fd->title; return 1; }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Family_AddTail || mid == MUIM_Family_AddHead) {
        APTR ch = ((struct MUIP_Family_Obj *)msg)->obj;
        if (ch && boopsi_is_object(ch)) {
            struct MinNode *n = &_OBJECT(ch)->o_Node;
            if (mid == MUIM_Family_AddHead) {
                struct MinNode *old = fd->list.mlh_Head;
                n->mln_Succ = old; n->mln_Pred = (struct MinNode *)&fd->list.mlh_Head;
                old->mln_Pred = n; fd->list.mlh_Head = n;
            } else {
                struct MinNode *prev = fd->list.mlh_TailPred;
                n->mln_Succ = (struct MinNode *)&fd->list.mlh_Tail;
                n->mln_Pred = prev; prev->mln_Succ = n; fd->list.mlh_TailPred = n;
            }
            fd->count++;
            mui_nd(ch)->priv3 = (IPTR)(uintptr_t)obj;
        }
        return 1;
    }
    if (mid == MUIM_Family_Remove) {
        APTR ch = ((struct MUIP_Family_Obj *)msg)->obj;
        if (ch && boopsi_is_object(ch)) {
            struct MinNode *n = &_OBJECT(ch)->o_Node;
            if (n->mln_Succ && n->mln_Pred) {
                n->mln_Pred->mln_Succ = n->mln_Succ; n->mln_Succ->mln_Pred = n->mln_Pred;
                n->mln_Succ = NULL; n->mln_Pred = NULL;
                if (fd->count > 0) fd->count--;
            }
        }
        return 1;
    }
    if (mid == MUIM_FindUData) {
        if (mui_nd(obj)->mnd_UserData == ((struct MUIP_FindUData *)msg)->udata) return (IPTR)obj;
        APTR cs = fd->list.mlh_Head, ch;
        while ((ch = NextObject(&cs)) != NULL) { IPTR r = boopsi_do_method(ch, msg); if (r) return r; }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

struct Menu *mui_menustrip_build(APTR ms_obj) {
    if (!ms_obj || !boopsi_is_object(ms_obj)) return NULL;
    IPTR lp = 0;
    boopsi_get_attr_ptr(MUIA_Family_List, ms_obj, &lp);
    struct MinList *ml = (struct MinList *)(uintptr_t)lp;
    if (!ml) return NULL;
    struct Menu *head = NULL, *tail = NULL;
    APTR cs = ml->mlh_Head, mobj;
    LONG mx = 8;
    while ((mobj = NextObject(&cs)) != NULL) {
        mui_family_data_t *mfd = (mui_family_data_t *)INST_DATA(boopsi_find_class(MUIC_Family), mobj);
        struct Menu *m = (struct Menu *)wb_zalloc(sizeof(struct Menu));
        if (!m) break;
        m->MenuName = mfd->title;
        m->LeftEdge = (WORD)mx;
        m->Width = (WORD)(wb_strlen(mfd->title) * 8 + 16);
        m->Flags = mfd->enabled ? MENUENABLED : 0;
        mx += m->Width;
        struct MenuItem *ihead = NULL, *itail = NULL;
        APTR ics = mfd->list.mlh_Head, iobj;
        LONG iy = 0;
        while ((iobj = NextObject(&ics)) != NULL) {
            mui_family_data_t *ifd = (mui_family_data_t *)INST_DATA(boopsi_find_class(MUIC_Family), iobj);
            struct MenuItem *it = (struct MenuItem *)wb_zalloc(sizeof(struct MenuItem));
            if (!it) break;
            it->LeftEdge = 0; it->TopEdge = (WORD)iy; it->Width = 160; it->Height = 14;
            iy += 14;
            it->mi_Label = (wb_strcmp(ifd->title, "-") == 0) ? (const char *)NM_BARLABEL : ifd->title;
            it->Flags = ITEMTEXT | HIGHCOMP | (ifd->enabled ? ITEMENABLED : 0);
            if (ifd->checkit) it->Flags |= CHECKIT | (ifd->checked ? CHECKED : 0);
            if (ifd->toggle) it->Flags |= MENUTOGGLE;
            if (ifd->shortcut[0]) { it->Flags |= COMMSEQ; it->Command = (UBYTE)ifd->shortcut[0]; }
            it->MutualExclude = mui_nd(iobj)->mnd_UserData;
            if (!ihead) ihead = it; else itail->NextItem = it;
            itail = it;
        }
        m->FirstItem = ihead;
        if (!head) head = m; else tail->NextMenu = m;
        tail = m;
    }
    return head;
}

void mui_menustrip_pick(APTR ms_obj, UWORD menucode, APTR win_obj, APTR app_obj) {
    if (!ms_obj || menucode == MENUNULL) return;
    int mnum = (int)MENUNUM(menucode), inum = (int)ITEMNUM(menucode);
    IPTR lp = 0;
    boopsi_get_attr_ptr(MUIA_Family_List, ms_obj, &lp);
    struct MinList *ml = (struct MinList *)(uintptr_t)lp;
    if (!ml) return;
    APTR cs = ml->mlh_Head, mobj = NULL;
    for (int i = 0; i <= mnum; i++) mobj = NextObject(&cs);
    if (!mobj) return;
    boopsi_get_attr_ptr(MUIA_Family_List, mobj, &lp);
    ml = (struct MinList *)(uintptr_t)lp;
    if (!ml) return;
    APTR ics = ml->mlh_Head, iobj = NULL;
    for (int i = 0; i <= inum; i++) iobj = NextObject(&ics);
    if (!iobj) return;
    mui_family_data_t *ifd = (mui_family_data_t *)INST_DATA(boopsi_find_class(MUIC_Family), iobj);
    if (ifd->checkit && ifd->toggle) {
        ifd->checked = ifd->checked ? 0 : 1;
        mui_notify_fire(iobj, MUIA_Menuitem_Checked, ifd->checked);
    }
    ULONG uid = mui_nd(iobj)->mnd_UserData;
    mui_notify_fire(iobj, MUIA_Menuitem_Trigger, (IPTR)uid);
    if (win_obj) mui_win_set_menu_action(win_obj, uid);
    if (app_obj) { mui_set(app_obj, MUIA_Application_MenuAction, uid); mui_app_push_retid(app_obj, uid); }
}

/* ==================== Application.mui ==================== */
#define MUI_MAX_RETIDS 32
#define MUI_MAX_PUSHED 16
#define MUI_MAX_IH     16

typedef struct mui_pushed_method {
    APTR  dest;
    ULONG nparams;
    ULONG params[6];
} mui_pushed_method_t;

typedef struct mui_app_data {
    struct MUI_GlobalInfo gi;
    char title[64], version[64], copyright[64], author[64], desc[96], base[32], port_name[48];
    char help_file[96];
    APTR menustrip;
    struct MinList win_list;
    ULONG retid_q[MUI_MAX_RETIDS];
    int   retid_h, retid_t, retid_cnt;
    mui_pushed_method_t pushed[MUI_MAX_PUSHED];
    int   pushed_cnt;
    struct MUI_InputHandlerNode *ihs[MUI_MAX_IH];
    int   ih_cnt;
    ULONG active, sleep, iconified, force_quit, single_task;
    ULONG use_cx, use_rexx, menu_action;
    struct MUI_Command *commands;
    struct Hook *rexx_hook;
    struct Hook *broker_hook;
    struct MsgPort *rexx_port;
    APTR broker;
    APTR last_win;
    char last_rexx[128];
} mui_app_data_t;

static struct IClass *g_cl_app = NULL;
static struct IClass *g_cl_win = NULL;

void mui_app_register_active(APTR app, const char *base) {
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        if (g_active_apps[i].app == app) return;
    }
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        if (!g_active_apps[i].app) {
            g_active_apps[i].app = app;
            wb_snprintf(g_active_apps[i].port_name, sizeof(g_active_apps[i].port_name), "%s.1",
                        (base && base[0]) ? base : "MUIAPP");
            return;
        }
    }
}

void mui_app_unregister_active(APTR app) {
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        if (g_active_apps[i].app == app) { g_active_apps[i].app = NULL; g_active_apps[i].port_name[0] = '\0'; return; }
    }
}

int mui_has_active_apps(void) {
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        if (g_active_apps[i].app) return 1;
    }
    return 0;
}

int mui_active_app_count(void) {
    int c = 0;
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) if (g_active_apps[i].app) c++;
    return c;
}

const char *mui_active_app_name(int idx) {
    int c = 0;
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        if (g_active_apps[i].app) {
            if (c == idx) return g_active_apps[i].port_name;
            c++;
        }
    }
    return NULL;
}

void mui_app_push_retid(APTR app, ULONG retid) {
    if (!app || !boopsi_is_subclass(OCLASS(app), MUIC_Application)) return;
    mui_app_data_t *ad = (mui_app_data_t *)INST_DATA(g_cl_app, app);
    if (ad->retid_cnt < MUI_MAX_RETIDS) {
        ad->retid_q[ad->retid_t] = retid;
        ad->retid_t = (ad->retid_t + 1) % MUI_MAX_RETIDS;
        ad->retid_cnt++;
    }
}

void mui_app_enqueue_rexx(APTR app, const char *cmd) {
    if (!app || !cmd) return;
    mui_app_data_t *ad = (mui_app_data_t *)INST_DATA(g_cl_app, app);
    wb_strncpy(ad->last_rexx, cmd, sizeof(ad->last_rexx) - 1);
    mui_notify_fire(app, MUIA_Application_RexxString, (IPTR)(uintptr_t)ad->last_rexx);
}

int mui_arexx_has_port(const char *port_name) {
    if (!port_name || !port_name[0]) return 0;
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        if (g_active_apps[i].app && wb_stricmp(g_active_apps[i].port_name, port_name) == 0) return 1;
    }
    return 0;
}

int mui_arexx_dispatch(const char *port_name, const char *cmd, int want_res, char *res, size_t rsz) {
    (void)want_res;
    if (res && rsz) res[0] = '\0';
    APTR app = NULL;
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        if (g_active_apps[i].app && wb_stricmp(g_active_apps[i].port_name, port_name) == 0) {
            app = g_active_apps[i].app; break;
        }
    }
    if (!app || !cmd) return 10;
    mui_app_data_t *ad = (mui_app_data_t *)INST_DATA(g_cl_app, app);
    if (wb_stricmp(cmd, "QUIT") == 0) {
        mui_app_push_retid(app, MUIV_Application_ReturnID_Quit);
        if (res && rsz) wb_snprintf(res, rsz, "OK");
        return 0;
    }
    if (wb_stricmp(cmd, "HIDE") == 0 || wb_stricmp(cmd, "DEACTIVATE") == 0) {
        mui_set(app, MUIA_Application_Iconified, 1);
        return 0;
    }
    if (wb_stricmp(cmd, "SHOW") == 0 || wb_stricmp(cmd, "ACTIVATE") == 0) {
        mui_set(app, MUIA_Application_Iconified, 0);
        return 0;
    }
    if (wb_stricmp(cmd, "INFO") == 0) {
        if (res && rsz) wb_snprintf(res, rsz, "%s %s (%s)", ad->title, ad->version, ad->port_name);
        return 0;
    }
    if (wb_stricmp(cmd, "HELP") == 0) {
        if (res && rsz) wb_snprintf(res, rsz, "QUIT HIDE SHOW ACTIVATE DEACTIVATE INFO HELP");
        return 0;
    }
    if (ad->commands) {
        for (int i = 0; ad->commands[i].mc_Name; i++) {
            size_t cl = wb_strlen(ad->commands[i].mc_Name);
            if (wb_strnicmp(cmd, ad->commands[i].mc_Name, cl) == 0 && (cmd[cl] == '\0' || cmd[cl] == ' ')) {
                if (ad->commands[i].mc_Hook) {
                    (void)CallHookPkt(ad->commands[i].mc_Hook, app, (APTR)(uintptr_t)cmd);
                    if (res && rsz) wb_snprintf(res, rsz, "OK");
                    return 0;
                }
            }
        }
    }
    if (ad->rexx_hook) {
        (void)CallHookPkt(ad->rexx_hook, app, (APTR)(uintptr_t)cmd);
        return 0;
    }
    return 10;
}

void mui_tick_all(void) {
    for (int i = 0; i < MUI_MAX_ACTIVE_APPS; i++) {
        APTR app = g_active_apps[i].app;
        if (!app) continue;
        mui_app_data_t *ad = (mui_app_data_t *)INST_DATA(g_cl_app, app);
        for (int h = 0; h < ad->ih_cnt; h++) {
            struct MUI_InputHandlerNode *ihn = ad->ihs[h];
            if (ihn && ihn->ihn_Object && (ihn->ihn_Flags & MUIIHNF_TIMER)) {
                ULONG m = ihn->ihn_Method;
                (void)boopsi_do_method(ihn->ihn_Object, &m);
            }
        }
    }
}

static IPTR app_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        mui_app_data_t *ad = (mui_app_data_t *)INST_DATA(cl, o);
        ad->gi.mgi_ApplicationObject = o;
        mui_nd(o)->mnd_GlobalInfo = &ad->gi;
        ad->win_list.mlh_Head = (struct MinNode *)&ad->win_list.mlh_Tail;
        ad->win_list.mlh_Tail = NULL;
        ad->win_list.mlh_TailPred = (struct MinNode *)&ad->win_list.mlh_Head;
        ad->active = 1;
        ad->use_cx = 1;
        ad->use_rexx = 1;
        wb_strcpy(ad->title, "MUI Application");
        wb_strcpy(ad->base, "MUIAPP");
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Application_Title:       if (v) wb_strncpy(ad->title, (const char *)(uintptr_t)v, 63); break;
                case MUIA_Application_Version:     if (v) wb_strncpy(ad->version, (const char *)(uintptr_t)v, 63); break;
                case MUIA_Application_Copyright:   if (v) wb_strncpy(ad->copyright, (const char *)(uintptr_t)v, 63); break;
                case MUIA_Application_Author:      if (v) wb_strncpy(ad->author, (const char *)(uintptr_t)v, 63); break;
                case MUIA_Application_Description: if (v) wb_strncpy(ad->desc, (const char *)(uintptr_t)v, 95); break;
                case MUIA_Application_Base:        if (v) wb_strncpy(ad->base, (const char *)(uintptr_t)v, 31); break;
                case MUIA_Application_HelpFile:    if (v) wb_strncpy(ad->help_file, (const char *)(uintptr_t)v, 95); break;
                case MUIA_Application_Menustrip:   ad->menustrip = (APTR)(uintptr_t)v; break;
                case MUIA_Application_Commands:    ad->commands = (struct MUI_Command *)(uintptr_t)v; break;
                case MUIA_Application_RexxHook:    ad->rexx_hook = (struct Hook *)(uintptr_t)v; break;
                case MUIA_Application_BrokerHook:  ad->broker_hook = (struct Hook *)(uintptr_t)v; break;
                case MUIA_Application_UseCommodities: ad->use_cx = v ? 1 : 0; break;
                case MUIA_Application_UseRexx:     ad->use_rexx = v ? 1 : 0; break;
                case MUIA_Application_SingleTask:  ad->single_task = v ? 1 : 0; break;
                case MUIA_Application_Window:
                    if (v) {
                        APTR w = (APTR)(uintptr_t)v;
                        struct opAddTail oa = { OM_ADDTAIL, (struct List *)&ad->win_list };
                        boopsi_do_method(w, (Msg)&oa);
                        mui_set_parent_recursive(w, o, &ad->gi);
                        ad->last_win = w;
                    }
                    break;
                default: break;
            }
        }
        wb_snprintf(ad->port_name, sizeof(ad->port_name), "%s.1", ad->base);
        mui_app_register_active(o, ad->base);
#ifdef PFS3_FREESTANDING
        if (ad->use_rexx) ad->rexx_port = exec_create_port(ad->port_name, 0);
        if (ad->use_cx) {
            struct NewBroker nb;
            wb_memset(&nb, 0, sizeof(nb));
            nb.nb_Version = 5; /* NB_VERSION */
            nb.nb_Name = ad->title;
            nb.nb_Title = ad->title;
            nb.nb_Descr = ad->desc[0] ? ad->desc : "MUI Application";
            nb.nb_Unique = 0;
            nb.nb_Flags = 0;
            LONG err = 0;
            ad->broker = CxBroker(&nb, &err);
            if (ad->broker) ActivateCxObj((struct CxObj *)ad->broker, 1);
        }
#endif
        return (IPTR)o;
    }
    mui_app_data_t *ad = (mui_app_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        mui_app_unregister_active(obj);
#ifdef PFS3_FREESTANDING
        if (ad->rexx_port) { exec_delete_port(ad->rexx_port); ad->rexx_port = NULL; }
        if (ad->broker) { DeleteCxObjAll((struct CxObj *)ad->broker); ad->broker = NULL; }
#endif
        while (ad->win_list.mlh_Head && ad->win_list.mlh_Head->mln_Succ) {
            DisposeObject(BASEOBJECT(ad->win_list.mlh_Head));
        }
        if (ad->menustrip) { DisposeObject(ad->menustrip); ad->menustrip = NULL; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            switch (ti->ti_Tag) {
                case MUIA_Application_Active: ad->active = ti->ti_Data ? 1 : 0; break;
                case MUIA_Application_Sleep:  ad->sleep = ti->ti_Data ? 1 : 0; break;
                case MUIA_Application_Iconified:
                    ad->iconified = ti->ti_Data ? 1 : 0;
                    mui_notify_fire(obj, MUIA_Application_Iconified, ad->iconified);
                    break;
                case MUIA_Application_MenuAction: ad->menu_action = (ULONG)ti->ti_Data; break;
                case MUIA_Application_ForceQuit: ad->force_quit = ti->ti_Data ? 1 : 0; break;
                case MUIA_Application_RexxString:
                    if (ti->ti_Data) mui_app_enqueue_rexx(obj, (const char *)(uintptr_t)ti->ti_Data);
                    break;
                default: break;
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (!og->opg_Storage) return boopsi_do_super(cl, obj, msg);
        switch (og->opg_AttrID) {
            case MUIA_Application_Title:       *og->opg_Storage = (IPTR)(uintptr_t)ad->title; return 1;
            case MUIA_Application_Base:        *og->opg_Storage = (IPTR)(uintptr_t)ad->base; return 1;
            case MUIA_Application_Version:     *og->opg_Storage = (IPTR)(uintptr_t)ad->version; return 1;
            case MUIA_Application_Author:      *og->opg_Storage = (IPTR)(uintptr_t)ad->author; return 1;
            case MUIA_Application_Description: *og->opg_Storage = (IPTR)(uintptr_t)ad->desc; return 1;
            case MUIA_Application_Active:      *og->opg_Storage = (IPTR)ad->active; return 1;
            case MUIA_Application_Sleep:       *og->opg_Storage = (IPTR)ad->sleep; return 1;
            case MUIA_Application_Iconified:   *og->opg_Storage = (IPTR)ad->iconified; return 1;
            case MUIA_Application_Menustrip:   *og->opg_Storage = (IPTR)(uintptr_t)ad->menustrip; return 1;
            case MUIA_Application_WindowList:  *og->opg_Storage = (IPTR)(uintptr_t)&ad->win_list; return 1;
            case MUIA_Application_BrokerPort:  *og->opg_Storage = (IPTR)(uintptr_t)ad->rexx_port; return 1;
            case MUIA_Application_Broker:      *og->opg_Storage = (IPTR)(uintptr_t)ad->broker; return 1;
            case MUIA_Application_MenuAction:  *og->opg_Storage = (IPTR)ad->menu_action; return 1;
            default: break;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_ADDMEMBER) {
        APTR w = ((struct opMember *)msg)->opam_Object;
        if (w) {
            struct opAddTail oa = { OM_ADDTAIL, (struct List *)&ad->win_list };
            boopsi_do_method(w, (Msg)&oa);
            mui_set_parent_recursive(w, obj, &ad->gi);
        }
        return 1;
    }
    if (mid == MUIM_Application_ReturnID) {
        mui_app_push_retid(obj, ((struct MUIP_Application_RetID *)msg)->retid);
        return 1;
    }
    if (mid == MUIM_Application_PushMethod) {
        struct MUIP_Application_Push *pm = (struct MUIP_Application_Push *)msg;
        if (ad->pushed_cnt < MUI_MAX_PUSHED && pm->dest) {
            mui_pushed_method_t *slot = &ad->pushed[ad->pushed_cnt++];
            slot->dest = pm->dest;
            slot->nparams = (ULONG)(pm->count <= 4 ? pm->count : 4);
            slot->params[0] = pm->m0; slot->params[1] = pm->m1;
            slot->params[2] = pm->m2; slot->params[3] = pm->m3;
        }
        return 1;
    }
    if (mid == MUIM_Application_UnpushMethod) {
        ad->pushed_cnt = 0;
        return 1;
    }
    if (mid == MUIM_Application_AddInputHandler) {
        struct MUI_InputHandlerNode *ihn = ((struct MUIP_Application_IH *)msg)->ihnode;
        if (ihn && ad->ih_cnt < MUI_MAX_IH) ad->ihs[ad->ih_cnt++] = ihn;
        return 1;
    }
    if (mid == MUIM_Application_RemInputHandler) {
        struct MUI_InputHandlerNode *ihn = ((struct MUIP_Application_IH *)msg)->ihnode;
        for (int i = 0; i < ad->ih_cnt; i++) {
            if (ad->ihs[i] == ihn) {
                for (int j = i + 1; j < ad->ih_cnt; j++) ad->ihs[j - 1] = ad->ihs[j];
                ad->ih_cnt--; break;
            }
        }
        return 1;
    }
    if (mid == MUIM_Application_NewInput || mid == MUIM_Application_Input || mid == MUIM_Application_InputBuffered) {
        struct MUIP_Application_Input *mi = (struct MUIP_Application_Input *)msg;
        ULONG sigs = 0;
#ifdef PFS3_FREESTANDING
        intuition_poll_input();
        intuition_process_tick();
        APTR cs = ad->win_list.mlh_Head, wo;
        while ((wo = NextObject(&cs)) != NULL) {
            IPTR wp = 0;
            mui_get(wo, MUIA_Window_Window, &wp);
            struct Window *iw = (struct Window *)(uintptr_t)wp;
            if (iw && iw->UserPort) {
                sigs |= (1UL << iw->UserPort->mp_SigBit);
                struct IntuiMessage *im;
                while ((im = intuition_get_imsg(iw->UserPort)) != NULL) {
                    (void)mui_win_handle_imsg(wo, im);
                    intuition_reply_imsg(im);
                }
            }
        }
#endif
        /* Drain pushed methods */
        while (ad->pushed_cnt > 0) {
            mui_pushed_method_t pm = ad->pushed[0];
            for (int j = 1; j < ad->pushed_cnt; j++) ad->pushed[j - 1] = ad->pushed[j];
            ad->pushed_cnt--;
            if (pm.dest && boopsi_is_object(pm.dest)) (void)boopsi_do_method(pm.dest, pm.params);
        }
        if (mi->signal) *mi->signal = sigs;
        if (ad->retid_cnt > 0) {
            ULONG rv = ad->retid_q[ad->retid_h];
            ad->retid_h = (ad->retid_h + 1) % MUI_MAX_RETIDS;
            ad->retid_cnt--;
            return (IPTR)rv;
        }
        return 0;
    }
    if (mid == MUIM_Application_Save || mid == MUIM_Application_Load) {
        CONST_STRPTR nm = ((struct MUIP_Application_LoadSave *)msg)->name;
        char path[128];
        if (nm == MUIV_Application_Save_ENV) wb_snprintf(path, sizeof(path), "ENV:%s.mui", ad->base);
        else if (nm == MUIV_Application_Save_ENVARC) wb_snprintf(path, sizeof(path), "ENVARC:%s.mui", ad->base);
        else wb_strncpy(path, nm, sizeof(path) - 1);
        APTR ds = MUI_NewObjectA(MUIC_Dataspace, NULL);
        if (!ds) return 0;
        if (mid == MUIM_Application_Save) {
            APTR cs = ad->win_list.mlh_Head, wo;
            while ((wo = NextObject(&cs)) != NULL) {
                struct MUIP_Export me = { MUIM_Export, ds };
                boopsi_do_method(wo, (Msg)&me);
            }
            struct IFFHandle *iff = AllocIFF();
            if (iff) {
                (void)InitIFFasFile(iff, path, TRUE);
                if (OpenIFF(iff, IFFF_WRITE) == 0) {
                    struct MUIP_Dataspace_WriteIFF wi = { MUIM_Dataspace_WriteIFF, iff, ID_PREF, ID_MUIC };
                    boopsi_do_method(ds, (Msg)&wi);
                    CloseIFF(iff);
                }
                FreeIFF(iff);
            }
        } else {
            struct IFFHandle *iff = AllocIFF();
            if (iff) {
                (void)InitIFFasFile(iff, path, FALSE);
                if (OpenIFF(iff, IFFF_READ) == 0) {
                    struct MUIP_Dataspace_ReadIFF ri = { MUIM_Dataspace_ReadIFF, iff };
                    boopsi_do_method(ds, (Msg)&ri);
                    CloseIFF(iff);
                }
                FreeIFF(iff);
            }
            APTR cs = ad->win_list.mlh_Head, wo;
            while ((wo = NextObject(&cs)) != NULL) {
                struct MUIP_Import mi2 = { MUIM_Import, ds };
                boopsi_do_method(wo, (Msg)&mi2);
            }
        }
        DisposeObject(ds);
        return 1;
    }
    if (mid == MUIM_Application_AboutMUI) {
        char buf[256];
        wb_snprintf(buf, sizeof(buf), "MUI 20.68060 (Clean-Room MUI 3.8/5)\nApplication: %s\nARexx Port: %s",
                    ad->title, ad->port_name);
        for (char *q = buf; *q; q++) if (*q == '%') *q = '_';
        return (IPTR)MUI_RequestA(obj, NULL, 0, "About MUI", "OK", buf, NULL);
    }
    if (mid == MUIM_Application_Run || mid == MUIM_Application_Execute) {
        ULONG sigs = 0;
        for (;;) {
            struct MUIP_Application_Input inp = { MUIM_Application_NewInput, &sigs };
            if ((ULONG)boopsi_do_method(obj, (Msg)&inp) == MUIV_Application_ReturnID_Quit) break;
#ifdef PFS3_FREESTANDING
            if (sigs) (void)exec_wait_sig(sigs | (1UL << 12));
            else break;
#else
            break;
#endif
        }
        return 0;
    }
    if (mid == MUIM_FindUData) {
        APTR cs = ad->win_list.mlh_Head, wo;
        while ((wo = NextObject(&cs)) != NULL) { IPTR r = boopsi_do_method(wo, msg); if (r) return r; }
        return boopsi_do_super(cl, obj, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ==================== Window.mui ==================== */
typedef struct mui_win_data {
    char title[96];
    char screen_title[96];
    LONG left, top, width, height;
    ULONG id;
    ULONG open;
    ULONG close_gadget, depth_gadget, drag_bar, size_gadget, borderless, backdrop, activate;
    ULONG menu_action;
    APTR  root;
    APTR  menustrip;
    UBYTE window_menu;
    APTR  tb_strips[4];
    APTR  active_obj;
    APTR  default_obj;
    APTR  mouse_obj;
    APTR  cycle_objs[48];
    int   cycle_cnt;
    struct Window *win;
    struct MUI_RenderInfo mri;
    struct Menu *built_menu;
    struct MUI_EventHandlerNode *ehs[16];
    int   eh_cnt;
    char  bubble_text[128];
    LONG  bubble_x, bubble_y;
} mui_win_data_t;

void mui_win_register_cycle(APTR win_obj, APTR obj) {
    if (!win_obj || !obj || !boopsi_is_subclass(OCLASS(win_obj), MUIC_Window)) return;
    mui_win_data_t *wd = (mui_win_data_t *)INST_DATA(g_cl_win, win_obj);
    for (int i = 0; i < wd->cycle_cnt; i++) if (wd->cycle_objs[i] == obj) return;
    if (wd->cycle_cnt < 48) wd->cycle_objs[wd->cycle_cnt++] = obj;
}

void mui_win_set_active_obj(APTR win_obj, APTR obj) {
    if (!win_obj || !boopsi_is_subclass(OCLASS(win_obj), MUIC_Window)) return;
    mui_win_data_t *wd = (mui_win_data_t *)INST_DATA(g_cl_win, win_obj);
    if (wd->active_obj == obj) return;
    APTR old = wd->active_obj;
    wd->active_obj = obj;
    if (old) { ULONG m = MUIM_GoInactive; boopsi_do_method(old, &m); mui_win_request_redraw(win_obj, old); }
    if (obj) { ULONG m = MUIM_GoActive;   boopsi_do_method(obj, &m); mui_win_request_redraw(win_obj, obj); }
}

void mui_win_set_mouse_obj(APTR win_obj, APTR obj) {
    if (!win_obj || !boopsi_is_subclass(OCLASS(win_obj), MUIC_Window)) return;
    ((mui_win_data_t *)INST_DATA(g_cl_win, win_obj))->mouse_obj = obj;
}

void mui_win_set_menu_action(APTR win_obj, ULONG id) {
    if (!win_obj || !boopsi_is_subclass(OCLASS(win_obj), MUIC_Window)) return;
    ((mui_win_data_t *)INST_DATA(g_cl_win, win_obj))->menu_action = id;
    mui_notify_fire(win_obj, MUIA_Window_MenuAction, id);
}

void mui_win_request_redraw(APTR win_obj, APTR target_obj) {
    (void)target_obj;
#ifdef PFS3_FREESTANDING
    if (!win_obj || !boopsi_is_subclass(OCLASS(win_obj), MUIC_Window)) return;
    mui_win_data_t *wd = (mui_win_data_t *)INST_DATA(g_cl_win, win_obj);
    if (wd->win && wd->open) {
        intuition_redraw_window(wd->win);
        gfx_present();
    }
#else
    (void)win_obj;
#endif
}

static void mui_win_layout_root(APTR win_obj, mui_win_data_t *wd) {
    if (!wd->root) return;
    mui_prefs_t mp;
    mui_prefs_get(&mp);
    LONG bl = wd->win ? wd->win->BorderLeft : 4;
    LONG bt = wd->win ? wd->win->BorderTop : 20;
    LONG br = wd->win ? wd->win->BorderRight : 4;
    LONG bb = wd->win ? wd->win->BorderBottom : 4;
    LONG ww = wd->win ? wd->win->Width : (wd->width > 0 ? wd->width : 480);
    LONG wh = wd->win ? wd->win->Height : (wd->height > 0 ? wd->height : 320);
    LONG pad = mp.win_margin;
    LONG ix = bl + pad, iy = bt + pad;
    LONG iw = ww - bl - br - pad * 2;
    LONG ih = wh - bt - bb - pad * 2;
    if (iw < 40) iw = 40;
    if (ih < 30) ih = 30;
    MUI_Layout(wd->root, ix, iy, iw, ih, 0);
}

#ifdef PFS3_FREESTANDING
static void mui_win_on_redraw(struct Window *win, struct RastPort *wrp) {
    APTR wo = win ? win->UserData : NULL;
    if (!wo || !boopsi_is_subclass(OCLASS(wo), MUIC_Window)) return;
    mui_win_data_t *wd = (mui_win_data_t *)INST_DATA(g_cl_win, wo);
    if (!wd->root) return;
    /* Copy wrp into mrp with window-outer origin so _left/_top match imsg->MouseX/Y! */
    struct RastPort mrp = *wrp;
    mrp.OriginX = win->LeftEdge;
    mrp.OriginY = win->TopEdge;
    wd->mri.mri_RastPort = &mrp;
    wd->mri.mri_Window = win;
    mui_draw_bg(&mrp, win->BorderLeft, win->BorderTop,
                win->Width - win->BorderLeft - win->BorderRight,
                win->Height - win->BorderTop - win->BorderBottom,
                MUII_WindowBack, FALSE, FALSE);
    struct MUIP_Draw md = { MUIM_Draw, MADF_DRAWOBJECT };
    boopsi_do_method(wd->root, (Msg)&md);
    if (wd->bubble_text[0]) {
        LONG tw = 0, th = 0;
        mui_text_measure(&mrp, wd->bubble_text, NULL, &tw, &th);
        LONG bx = wd->bubble_x, by = wd->bubble_y + 14;
        gfx_fill_rect_argb(&mrp, bx, by, tw + 8, th + 4, 0xFFFFF8C8U);
        gfx_draw_bevel(&mrp, bx, by, tw + 8, th + 4, FALSE, 0xFF000000U, 0xFF000000U);
        mui_text_draw(&mrp, bx + 4, by + 2, tw + 2, th, wd->bubble_text, NULL, 0, 0, 0xFF000000U);
    }
    wd->mri.mri_RastPort = win->RPort;
}

static void mui_win_on_close(struct Window *win) {
    APTR wo = win ? win->UserData : NULL;
    if (!wo) return;
    mui_notify_fire(wo, MUIA_Window_CloseRequest, 1);
}
#endif

static void mui_win_cycle_focus(APTR wo, mui_win_data_t *wd, BOOL rev) {
    if (wd->cycle_cnt <= 0) return;
    int cur = -1;
    for (int i = 0; i < wd->cycle_cnt; i++) if (wd->cycle_objs[i] == wd->active_obj) { cur = i; break; }
    int nxt = rev ? ((cur <= 0) ? wd->cycle_cnt - 1 : cur - 1) : ((cur + 1) % wd->cycle_cnt);
    mui_win_set_active_obj(wo, wd->cycle_objs[nxt]);
}

BOOL mui_win_handle_imsg(APTR win_obj, struct IntuiMessage *imsg) {
    if (!win_obj || !imsg || !boopsi_is_subclass(OCLASS(win_obj), MUIC_Window)) return FALSE;
    mui_win_data_t *wd = (mui_win_data_t *)INST_DATA(g_cl_win, win_obj);
    if (imsg->Class == IDCMP_CLOSEWINDOW) {
        mui_notify_fire(win_obj, MUIA_Window_CloseRequest, 1);
        return TRUE;
    }
    if (imsg->Class == IDCMP_NEWSIZE) {
        mui_win_layout_root(win_obj, wd);
        mui_win_request_redraw(win_obj, wd->root);
        return TRUE;
    }
    if (imsg->Class == IDCMP_MENUPICK) {
        APTR ms = wd->menustrip;
        APTR app = mui_nd(win_obj)->mnd_GlobalInfo ? mui_nd(win_obj)->mnd_GlobalInfo->mgi_ApplicationObject : NULL;
        if (!ms && app) { IPTR mp = 0; mui_get(app, MUIA_Application_Menustrip, &mp); ms = (APTR)(uintptr_t)mp; }
        mui_menustrip_pick(ms, imsg->Code, win_obj, app);
        return TRUE;
    }
    if (imsg->Class == IDCMP_VANILLAKEY && imsg->Code == 9) {
        mui_win_cycle_focus(win_obj, wd, (imsg->Qualifier & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) ? TRUE : FALSE);
        return TRUE;
    }
    for (int i = 0; i < wd->eh_cnt; i++) {
        struct MUI_EventHandlerNode *ehn = wd->ehs[i];
        if (ehn && ehn->ehn_Object && (ehn->ehn_Events & imsg->Class)) {
            struct MUIP_HandleEvent he = { MUIM_HandleEvent, imsg, MUIKEY_NONE, ehn };
            if (boopsi_do_method(ehn->ehn_Object, (Msg)&he) & MUI_EventHandlerRC_Eat) return TRUE;
        }
    }
    if (wd->active_obj && (imsg->Class == IDCMP_VANILLAKEY || imsg->Class == IDCMP_RAWKEY)) {
        struct MUIP_HandleInput hi = { MUIM_HandleInput, imsg, MUIKEY_NONE };
        if (boopsi_do_method(wd->active_obj, (Msg)&hi)) return TRUE;
    }
    if (wd->root) {
        struct MUIP_HandleInput hi = { MUIM_HandleInput, imsg, MUIKEY_NONE };
        if (boopsi_do_method(wd->root, (Msg)&hi)) return TRUE;
    }
    return FALSE;
}

#ifdef PFS3_FREESTANDING
static void mui_win_on_event(struct Window *win, struct IntuiMessage *imsg) {
    APTR wo = win ? win->UserData : NULL;
    if (wo) (void)mui_win_handle_imsg(wo, imsg);
}
#endif

static void mui_win_open(APTR obj, mui_win_data_t *wd) {
    if (wd->open) return;
    wd->cycle_cnt = 0;
    wd->mri.mri_WindowObject = obj;
    wd->mri.mri_Flags = MUIMRI_TRUECOLOR | MUIMRI_RECTFILL;
#ifdef PFS3_FREESTANDING
    struct Screen *scr = intuition_get_wb_screen();
    wd->mri.mri_Screen = scr;
    if (scr) {
        wd->mri.mri_DrawInfo = GetScreenDrawInfo(scr);
        if (wd->mri.mri_DrawInfo) wd->mri.mri_Pens = wd->mri.mri_DrawInfo->dri_Pens;
    }
#endif
    if (wd->root) {
        struct MUIP_Setup ms = { MUIM_Setup, &wd->mri };
        boopsi_do_method(wd->root, (Msg)&ms);
        struct MUI_MinMax mm = { 0, 0, MUI_MAXMAX, MUI_MAXMAX, 0, 0 };
        struct MUIP_AskMinMax ma = { MUIM_AskMinMax, &mm };
        boopsi_do_method(wd->root, (Msg)&ma);
        if (wd->width <= 0) wd->width = mm.DefWidth + 32;
        if (wd->height <= 0) wd->height = mm.DefHeight + 44;
        if (wd->width < mm.MinWidth + 24) wd->width = mm.MinWidth + 24;
        if (wd->height < mm.MinHeight + 36) wd->height = mm.MinHeight + 36;
        if (wd->width > 960) wd->width = 960;
        if (wd->height > 680) wd->height = 680;
    }
#ifdef PFS3_FREESTANDING
    if (wd->mri.mri_Screen) {
        LONG sw = wd->mri.mri_Screen->Width, sh = wd->mri.mri_Screen->Height;
        LONG lx = (wd->left == MUIV_Window_LeftEdge_Centered) ? (sw - wd->width) / 2 : wd->left;
        LONG ty = (wd->top == MUIV_Window_TopEdge_Centered) ? (sh - wd->height) / 2 : wd->top;
        if (lx < 4) lx = 4;
        if (ty < wd->mri.mri_Screen->BarHeight + 2) ty = wd->mri.mri_Screen->BarHeight + 2;
        ULONG wf = (wd->drag_bar ? WFLG_DRAGBAR : 0) | (wd->depth_gadget ? WFLG_DEPTHGADGET : 0) |
                   (wd->close_gadget ? WFLG_CLOSEGADGET : 0) | (wd->size_gadget ? WFLG_SIZEGADGET : 0) |
                   (wd->borderless ? WFLG_BORDERLESS : 0) | (wd->backdrop ? WFLG_BACKDROP : 0) |
                   (wd->activate ? WFLG_ACTIVATE : 0) | WFLG_HASZOOM;
        struct TagItem wt[15];
        int wti = 0;
        wt[wti].ti_Tag = WA_Left; wt[wti].ti_Data = (IPTR)lx; wti++;
        wt[wti].ti_Tag = WA_Top;  wt[wti].ti_Data = (IPTR)ty; wti++;
        wt[wti].ti_Tag = WA_Width; wt[wti].ti_Data = (IPTR)wd->width; wti++;
        wt[wti].ti_Tag = WA_Height; wt[wti].ti_Data = (IPTR)wd->height; wti++;
        wt[wti].ti_Tag = WA_Title; wt[wti].ti_Data = (IPTR)(uintptr_t)wd->title; wti++;
        wt[wti].ti_Tag = WA_Flags; wt[wti].ti_Data = wf; wti++;
        wt[wti].ti_Tag = WA_IDCMP; wt[wti].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_VANILLAKEY | IDCMP_RAWKEY | IDCMP_NEWSIZE | IDCMP_MENUPICK | IDCMP_GADGETUP; wti++;
        wt[wti].ti_Tag = WA_MinWidth; wt[wti].ti_Data = 180; wti++;
        wt[wti].ti_Tag = WA_MinHeight; wt[wti].ti_Data = 100; wti++;
        if (wd->window_menu) { wt[wti].ti_Tag = WA_WindowMenu; wt[wti].ti_Data = 1; wti++; }
        if (wd->tb_strips[0]) { wt[wti].ti_Tag = WA_ToolbarTop; wt[wti].ti_Data = (IPTR)(uintptr_t)wd->tb_strips[0]; wti++; }
        if (wd->tb_strips[1]) { wt[wti].ti_Tag = WA_ToolbarBottom; wt[wti].ti_Data = (IPTR)(uintptr_t)wd->tb_strips[1]; wti++; }
        if (wd->tb_strips[2]) { wt[wti].ti_Tag = WA_ToolbarLeft; wt[wti].ti_Data = (IPTR)(uintptr_t)wd->tb_strips[2]; wti++; }
        if (wd->tb_strips[3]) { wt[wti].ti_Tag = WA_ToolbarRight; wt[wti].ti_Data = (IPTR)(uintptr_t)wd->tb_strips[3]; wti++; }
        wt[wti].ti_Tag = TAG_DONE; wt[wti].ti_Data = 0;
        wd->win = OpenWindowTagList(NULL, wt);
        if (wd->win) {
            wd->win->UserData = obj;
            wd->win->OnRedraw = mui_win_on_redraw;
            wd->win->OnEvent = mui_win_on_event;
            wd->win->OnClose = mui_win_on_close;
            wd->mri.mri_Window = wd->win;
            wd->mri.mri_RastPort = wd->win->RPort;
            APTR ms = wd->menustrip;
            if (!ms && mui_nd(obj)->mnd_GlobalInfo && mui_nd(obj)->mnd_GlobalInfo->mgi_ApplicationObject) {
                IPTR mp = 0;
                mui_get(mui_nd(obj)->mnd_GlobalInfo->mgi_ApplicationObject, MUIA_Application_Menustrip, &mp);
                ms = (APTR)(uintptr_t)mp;
            }
            if (ms) {
                wd->built_menu = mui_menustrip_build(ms);
                if (wd->built_menu) SetMenuStrip(wd->win, wd->built_menu);
            }
        }
    }
#endif
    wd->open = 1;
    mui_win_layout_root(obj, wd);
    if (wd->root) { ULONG m = MUIM_Show; boopsi_do_method(wd->root, &m); }
#ifdef PFS3_FREESTANDING
    if (wd->win) { intuition_redraw_window(wd->win); gfx_present(); }
#endif
    mui_notify_fire(obj, MUIA_Window_Open, 1);
}

static void mui_win_close(APTR obj, mui_win_data_t *wd) {
    if (!wd->open) return;
    if (wd->root) {
        ULONG mh = MUIM_Hide; boopsi_do_method(wd->root, &mh);
        ULONG mc = MUIM_Cleanup; boopsi_do_method(wd->root, &mc);
    }
#ifdef PFS3_FREESTANDING
    if (wd->win) {
        if (wd->built_menu) { ClearMenuStrip(wd->win); wd->built_menu = NULL; }
        CloseWindow(wd->win);
        wd->win = NULL;
    }
    if (wd->mri.mri_DrawInfo && wd->mri.mri_Screen) {
        FreeScreenDrawInfo(wd->mri.mri_Screen, wd->mri.mri_DrawInfo);
        wd->mri.mri_DrawInfo = NULL;
    }
#endif
    wd->mri.mri_Window = NULL;
    wd->mri.mri_RastPort = NULL;
    wd->open = 0;
    mui_notify_fire(obj, MUIA_Window_Open, 0);
}

static IPTR win_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        mui_win_data_t *wd = (mui_win_data_t *)INST_DATA(cl, o);
        wd->left = MUIV_Window_LeftEdge_Centered;
        wd->top = MUIV_Window_TopEdge_Centered;
        wd->close_gadget = wd->depth_gadget = wd->drag_bar = wd->size_gadget = wd->activate = 1;
        wb_strcpy(wd->title, "MUI Window");
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Window_Title:       if (v) wb_strncpy(wd->title, (const char *)(uintptr_t)v, 95); break;
                case MUIA_Window_ScreenTitle: if (v) wb_strncpy(wd->screen_title, (const char *)(uintptr_t)v, 95); break;
                case MUIA_Window_LeftEdge:    wd->left = (LONG)v; break;
                case MUIA_Window_TopEdge:     wd->top = (LONG)v; break;
                case MUIA_Window_Width:       wd->width = (LONG)v; break;
                case MUIA_Window_Height:      wd->height = (LONG)v; break;
                case MUIA_Window_ID:          wd->id = (ULONG)v; break;
                case MUIA_Window_CloseGadget: wd->close_gadget = v ? 1 : 0; break;
                case MUIA_Window_DepthGadget: wd->depth_gadget = v ? 1 : 0; break;
                case MUIA_Window_DragBar:     wd->drag_bar = v ? 1 : 0; break;
                case MUIA_Window_SizeGadget:  wd->size_gadget = v ? 1 : 0; break;
                case MUIA_Window_Borderless:  wd->borderless = v ? 1 : 0; break;
                case MUIA_Window_Backdrop:    wd->backdrop = v ? 1 : 0; break;
                case MUIA_Window_Activate:    wd->activate = v ? 1 : 0; break;
                case MUIA_Window_Menustrip:   wd->menustrip = (APTR)(uintptr_t)v; break;
                case MUIA_Window_WindowMenu:  wd->window_menu = v ? 1 : 0; break;
                case MUIA_Window_ToolbarTop:    wd->tb_strips[0] = (APTR)(uintptr_t)v; break;
                case MUIA_Window_ToolbarBottom: wd->tb_strips[1] = (APTR)(uintptr_t)v; break;
                case MUIA_Window_ToolbarLeft:   wd->tb_strips[2] = (APTR)(uintptr_t)v; break;
                case MUIA_Window_ToolbarRight:  wd->tb_strips[3] = (APTR)(uintptr_t)v; break;
                case MUIA_Window_DefaultObject: wd->default_obj = (APTR)(uintptr_t)v; break;
                case MUIA_Window_RootObject:
                    wd->root = (APTR)(uintptr_t)v;
                    if (wd->root) mui_set_parent_recursive(wd->root, o, mui_nd(o)->mnd_GlobalInfo);
                    break;
                default: break;
            }
        }
        return (IPTR)o;
    }
    mui_win_data_t *wd = (mui_win_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE) {
        mui_win_close(obj, wd);
        if (wd->root) { DisposeObject(wd->root); wd->root = NULL; }
        if (wd->menustrip) { DisposeObject(wd->menustrip); wd->menustrip = NULL; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_SET) {
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            IPTR v = ti->ti_Data;
            switch (ti->ti_Tag) {
                case MUIA_Window_Open:
                    if (v) mui_win_open(obj, wd);
                    else mui_win_close(obj, wd);
                    break;
                case MUIA_Window_WindowMenu:
                    wd->window_menu = v ? 1 : 0;
#ifdef PFS3_FREESTANDING
                    if (wd->win) {
                        SetWindowMenuMode(wd->win, wd->window_menu ? TRUE : FALSE);
                        mui_win_layout_root(obj, wd);
                    }
#endif
                    break;
                case MUIA_Window_ToolbarTop:
                case MUIA_Window_ToolbarBottom:
                case MUIA_Window_ToolbarLeft:
                case MUIA_Window_ToolbarRight: {
                    ULONG edge = (ULONG)(ti->ti_Tag - MUIA_Window_ToolbarTop);
                    wd->tb_strips[edge] = (APTR)(uintptr_t)v;
#ifdef PFS3_FREESTANDING
                    if (wd->win) {
                        extern BOOL win_tb_attach(struct Window *w, APTR s, ULONG e);
                        extern BOOL win_tb_detach(struct Window *w, ULONG e);
                        if (v) win_tb_attach(wd->win, (APTR)(uintptr_t)v, edge);
                        else win_tb_detach(wd->win, edge);
                        mui_win_layout_root(obj, wd);
                    }
#endif
                    break;
                }
                case MUIA_Window_Title:
                    if (v) {
                        wb_strncpy(wd->title, (const char *)(uintptr_t)v, 95);
#ifdef PFS3_FREESTANDING
                        if (wd->win) SetWindowTitles(wd->win, wd->title, (STRPTR)-1);
#endif
                    }
                    break;
                case MUIA_Window_ActiveObject:
                    if ((LONG)v == MUIV_Window_ActiveObject_Next) mui_win_cycle_focus(obj, wd, FALSE);
                    else if ((LONG)v == MUIV_Window_ActiveObject_Prev) mui_win_cycle_focus(obj, wd, TRUE);
                    else mui_win_set_active_obj(obj, (APTR)(uintptr_t)v);
                    break;
                case MUIA_Window_RootObject:
                    wd->root = (APTR)(uintptr_t)v;
                    if (wd->root) mui_set_parent_recursive(wd->root, obj, mui_nd(obj)->mnd_GlobalInfo);
                    break;
                default: break;
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage) {
            switch (og->opg_AttrID) {
                case MUIA_Window_Open:       *og->opg_Storage = (IPTR)wd->open; return 1;
                case MUIA_Window_Title:      *og->opg_Storage = (IPTR)(uintptr_t)wd->title; return 1;
                case MUIA_Window_RootObject: *og->opg_Storage = (IPTR)(uintptr_t)wd->root; return 1;
                case MUIA_Window_Window:     *og->opg_Storage = (IPTR)(uintptr_t)wd->win; return 1;
                case MUIA_Window_WindowMenu: *og->opg_Storage = (IPTR)wd->window_menu; return 1;
                case MUIA_Window_ToolbarTop:    *og->opg_Storage = (IPTR)(uintptr_t)wd->tb_strips[0]; return 1;
                case MUIA_Window_ToolbarBottom: *og->opg_Storage = (IPTR)(uintptr_t)wd->tb_strips[1]; return 1;
                case MUIA_Window_ToolbarLeft:   *og->opg_Storage = (IPTR)(uintptr_t)wd->tb_strips[2]; return 1;
                case MUIA_Window_ToolbarRight:  *og->opg_Storage = (IPTR)(uintptr_t)wd->tb_strips[3]; return 1;
                case MUIA_Window_LeftEdge:   *og->opg_Storage = (IPTR)(wd->win ? wd->win->LeftEdge : wd->left); return 1;
                case MUIA_Window_TopEdge:    *og->opg_Storage = (IPTR)(wd->win ? wd->win->TopEdge : wd->top); return 1;
                case MUIA_Window_Width:      *og->opg_Storage = (IPTR)(wd->win ? wd->win->Width : wd->width); return 1;
                case MUIA_Window_Height:     *og->opg_Storage = (IPTR)(wd->win ? wd->win->Height : wd->height); return 1;
                case MUIA_Window_ActiveObject: *og->opg_Storage = (IPTR)(uintptr_t)wd->active_obj; return 1;
                case MUIA_Window_MouseObject:  *og->opg_Storage = (IPTR)(uintptr_t)wd->mouse_obj; return 1;
                case MUIA_Window_MenuAction: *og->opg_Storage = (IPTR)wd->menu_action; return 1;
                case MUIA_Window_ID:         *og->opg_Storage = (IPTR)wd->id; return 1;
                default: break;
            }
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Window_AddEventHandler) {
        struct MUI_EventHandlerNode *eh = ((struct MUIP_Window_EH *)msg)->ehnode;
        if (eh && wd->eh_cnt < 16) wd->ehs[wd->eh_cnt++] = eh;
        return 1;
    }
    if (mid == MUIM_Window_RemEventHandler) {
        struct MUI_EventHandlerNode *eh = ((struct MUIP_Window_EH *)msg)->ehnode;
        for (int i = 0; i < wd->eh_cnt; i++) {
            if (wd->ehs[i] == eh) {
                for (int j = i + 1; j < wd->eh_cnt; j++) wd->ehs[j - 1] = wd->ehs[j];
                wd->eh_cnt--; break;
            }
        }
        return 1;
    }
#ifdef PFS3_FREESTANDING
    if (mid == MUIM_Window_ToFront && wd->win) { WindowToFront(wd->win); return 1; }
    if (mid == MUIM_Window_ToBack && wd->win)  { WindowToBack(wd->win); return 1; }
#endif
    if (mid == MUIM_FindUData && wd->root) {
        IPTR r = boopsi_do_method(wd->root, msg);
        if (r) return r;
    }
    if ((mid == MUIM_Export || mid == MUIM_Import) && wd->root) {
        return boopsi_do_method(wd->root, msg);
    }
    return boopsi_do_super(cl, obj, msg);
}

/* ==================== Semaphore / Dataspace / Datamap / Objectmap / Textdata ==================== */
#define DS_MAX_ITEMS 64
typedef struct ds_item { ULONG id; ULONG len; UBYTE *data; } ds_item_t;
typedef struct ds_data { ds_item_t items[DS_MAX_ITEMS]; int count; } ds_data_t;

static IPTR dataspace_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    ds_data_t *ds = (mid == OM_NEW) ? NULL : (ds_data_t *)INST_DATA(cl, obj);
    if (mid == OM_NEW) return boopsi_do_super(cl, obj, msg);
    if (mid == OM_DISPOSE || mid == MUIM_Dataspace_Clear) {
        for (int i = 0; i < ds->count; i++) { if (ds->items[i].data) wb_free(ds->items[i].data); ds->items[i].data = NULL; }
        ds->count = 0;
        if (mid == OM_DISPOSE) return boopsi_do_super(cl, obj, msg);
        return 1;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage && og->opg_AttrID == MUIA_Dataspace_Count) { *og->opg_Storage = (IPTR)ds->count; return 1; }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Dataspace_Add) {
        struct MUIP_Dataspace_Add *ma = (struct MUIP_Dataspace_Add *)msg;
        if (!ma->data || ma->len <= 0) return 0;
        for (int i = 0; i < ds->count; i++) {
            if (ds->items[i].id == ma->id) {
                wb_free(ds->items[i].data);
                ds->items[i].data = (UBYTE *)wb_malloc((size_t)ma->len);
                if (!ds->items[i].data) return 0;
                wb_memcpy(ds->items[i].data, ma->data, (size_t)ma->len);
                ds->items[i].len = (ULONG)ma->len;
                return 1;
            }
        }
        if (ds->count >= DS_MAX_ITEMS) return 0;
        UBYTE *cp = (UBYTE *)wb_malloc((size_t)ma->len);
        if (!cp) return 0;
        wb_memcpy(cp, ma->data, (size_t)ma->len);
        ds->items[ds->count].id = ma->id;
        ds->items[ds->count].len = (ULONG)ma->len;
        ds->items[ds->count].data = cp;
        ds->count++;
        return 1;
    }
    if (mid == MUIM_Dataspace_Find) {
        ULONG id = ((struct MUIP_Dataspace_Find *)msg)->id;
        for (int i = 0; i < ds->count; i++) if (ds->items[i].id == id) return (IPTR)(uintptr_t)ds->items[i].data;
        return 0;
    }
    if (mid == MUIM_Dataspace_Get) {
        struct MUIP_Dataspace_Get *mg = (struct MUIP_Dataspace_Get *)msg;
        for (int i = 0; i < ds->count; i++) {
            if (ds->items[i].id == mg->id) {
                if (mg->size) *mg->size = ds->items[i].len;
                return (IPTR)(uintptr_t)ds->items[i].data;
            }
        }
        return 0;
    }
    if (mid == MUIM_Dataspace_Remove) {
        ULONG id = ((struct MUIP_Dataspace_Remove *)msg)->id;
        for (int i = 0; i < ds->count; i++) {
            if (ds->items[i].id == id) {
                if (ds->items[i].data) wb_free(ds->items[i].data);
                for (int j = i + 1; j < ds->count; j++) ds->items[j - 1] = ds->items[j];
                ds->count--; return 1;
            }
        }
        return 0;
    }
    if (mid == MUIM_Dataspace_WriteIFF) {
        struct MUIP_Dataspace_WriteIFF *wi = (struct MUIP_Dataspace_WriteIFF *)msg;
        if (!wi->handle) return 1;
        if (PushChunk(wi->handle, wi->type ? (LONG)wi->type : (LONG)ID_PREF, ID_FORM, IFFSIZE_UNKNOWN) != 0) return 1;
        for (int i = 0; i < ds->count; i++) {
            ULONG cid = ds->items[i].id ? ds->items[i].id : wi->id;
            if (PushChunk(wi->handle, wi->type ? (LONG)wi->type : (LONG)ID_PREF, (LONG)cid, (LONG)ds->items[i].len) == 0) {
                WriteChunkBytes(wi->handle, ds->items[i].data, (LONG)ds->items[i].len);
                PopChunk(wi->handle);
            }
        }
        PopChunk(wi->handle);
        return 0;
    }
    if (mid == MUIM_Dataspace_ReadIFF) {
        struct MUIP_Dataspace_ReadIFF *ri = (struct MUIP_Dataspace_ReadIFF *)msg;
        if (!ri->handle) return 1;
        while (ParseIFF(ri->handle, IFFPARSE_STEP) == 0) {
            struct ContextNode *cn = CurrentChunk(ri->handle);
            if (!cn || cn->cn_ID == ID_FORM || cn->cn_Size <= 0 || cn->cn_Size > 65536) continue;
            UBYTE *buf = (UBYTE *)wb_malloc((size_t)cn->cn_Size);
            if (!buf) continue;
            LONG got = ReadChunkBytes(ri->handle, buf, cn->cn_Size);
            if (got > 0) {
                struct MUIP_Dataspace_Add ma = { MUIM_Dataspace_Add, buf, got, (ULONG)cn->cn_ID };
                boopsi_do_method(obj, (Msg)&ma);
            }
            wb_free(buf);
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

#define DM_MAX_ITEMS 32
typedef struct dm_item { char key[48]; ULONG len; UBYTE *data; APTR ptr; } dm_item_t;
typedef struct dm_data { dm_item_t items[DM_MAX_ITEMS]; int count; } dm_data_t;

static IPTR map_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) return boopsi_do_super(cl, obj, msg);
    dm_data_t *dm = (dm_data_t *)INST_DATA(cl, obj);
    if (mid == OM_DISPOSE || mid == MUIM_Datamap_Clear || mid == MUIM_Objectmap_Clear) {
        for (int i = 0; i < dm->count; i++) { if (dm->items[i].data) wb_free(dm->items[i].data); dm->items[i].data = NULL; dm->items[i].ptr = NULL; }
        dm->count = 0;
        if (mid == OM_DISPOSE) return boopsi_do_super(cl, obj, msg);
        return 1;
    }
    if (mid == OM_GET) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_Storage && (og->opg_AttrID == MUIA_Datamap_Count || og->opg_AttrID == MUIA_Objectmap_Count)) {
            *og->opg_Storage = (IPTR)dm->count; return 1;
        }
        return boopsi_do_super(cl, obj, msg);
    }
    if (mid == MUIM_Datamap_Set) {
        struct MUIP_Datamap_Set *ms = (struct MUIP_Datamap_Set *)msg;
        if (!ms->key || !ms->data || ms->len <= 0) return 0;
        for (int i = 0; i < dm->count; i++) {
            if (wb_strcmp(dm->items[i].key, ms->key) == 0) {
                if (dm->items[i].data) wb_free(dm->items[i].data);
                dm->items[i].data = (UBYTE *)wb_malloc((size_t)ms->len);
                wb_memcpy(dm->items[i].data, ms->data, (size_t)ms->len);
                dm->items[i].len = (ULONG)ms->len;
                return 1;
            }
        }
        if (dm->count >= DM_MAX_ITEMS) return 0;
        wb_strncpy(dm->items[dm->count].key, ms->key, 47);
        dm->items[dm->count].data = (UBYTE *)wb_malloc((size_t)ms->len);
        wb_memcpy(dm->items[dm->count].data, ms->data, (size_t)ms->len);
        dm->items[dm->count].len = (ULONG)ms->len;
        dm->count++;
        return 1;
    }
    if (mid == MUIM_Objectmap_Set) {
        struct MUIP_Objectmap_Set *ms = (struct MUIP_Objectmap_Set *)msg;
        if (!ms->key) return 0;
        for (int i = 0; i < dm->count; i++) {
            if (wb_strcmp(dm->items[i].key, ms->key) == 0) { dm->items[i].ptr = ms->o; return 1; }
        }
        if (dm->count >= DM_MAX_ITEMS) return 0;
        wb_strncpy(dm->items[dm->count].key, ms->key, 47);
        dm->items[dm->count].ptr = ms->o;
        dm->count++;
        return 1;
    }
    if (mid == MUIM_Datamap_Find || mid == MUIM_Objectmap_Find) {
        const char *k = ((struct MUIP_Datamap_Key *)msg)->key;
        if (!k) return 0;
        for (int i = 0; i < dm->count; i++) {
            if (wb_strcmp(dm->items[i].key, k) == 0) {
                return (mid == MUIM_Datamap_Find) ? (IPTR)(uintptr_t)dm->items[i].data : (IPTR)(uintptr_t)dm->items[i].ptr;
            }
        }
        return 0;
    }
    return boopsi_do_super(cl, obj, msg);
}

typedef struct td_data { char text[256]; ULONG enc; } td_data_t;
static IPTR textdata_dispatch(struct IClass *cl, APTR obj, Msg msg) {
    ULONG mid = msg[0];
    if (mid == OM_NEW) {
        APTR o = (APTR)boopsi_do_super(cl, obj, msg);
        if (!o) return 0;
        td_data_t *td = (td_data_t *)INST_DATA(cl, o);
        td->enc = 4;
        struct TagItem *p = ((struct opSet *)msg)->ops_AttrList, *ti;
        while ((ti = NextTagItem(&p)) != NULL) {
            if (ti->ti_Tag == MUIA_Textdata_Contents && ti->ti_Data)
                wb_strncpy(td->text, (const char *)(uintptr_t)ti->ti_Data, 255);
            else if (ti->ti_Tag == MUIA_Textdata_Encoding) td->enc = (ULONG)ti->ti_Data;
        }
        return (IPTR)o;
    }
    td_data_t *td = (td_data_t *)INST_DATA(cl, obj);
    if (mid == OM_GET && ((struct opGet *)msg)->opg_Storage) {
        struct opGet *og = (struct opGet *)msg;
        if (og->opg_AttrID == MUIA_Textdata_Contents) { *og->opg_Storage = (IPTR)(uintptr_t)td->text; return 1; }
        if (og->opg_AttrID == MUIA_Textdata_Encoding) { *og->opg_Storage = (IPTR)td->enc; return 1; }
    }
    return boopsi_do_super(cl, obj, msg);
}

void mui_register_core_classes(void) {
    struct IClass *cl;
    cl = MakeClass(MUIC_Notify, ROOTCLASS, NULL, sizeof(struct MUI_NotifyData), 0);
    if (cl) { boopsi_set_dispatcher(cl, notify_dispatch); mui_register_class(cl); }

    cl = MakeClass(MUIC_Family, MUIC_Notify, NULL, sizeof(mui_family_data_t), 0);
    if (cl) { boopsi_set_dispatcher(cl, family_dispatch); mui_register_class(cl); }

    static const char *const fam_subs[] = { MUIC_Menustrip, MUIC_Menu, MUIC_Menuitem, MUIC_Popmenu, NULL };
    for (int i = 0; fam_subs[i]; i++) {
        cl = MakeClass(fam_subs[i], MUIC_Family, NULL, 0, 0);
        if (cl) mui_register_class(cl);
    }

    g_cl_app = MakeClass(MUIC_Application, MUIC_Notify, NULL, sizeof(mui_app_data_t), 0);
    if (g_cl_app) { boopsi_set_dispatcher(g_cl_app, app_dispatch); mui_register_class(g_cl_app); }

    g_cl_win = MakeClass(MUIC_Window, MUIC_Notify, NULL, sizeof(mui_win_data_t), 0);
    if (g_cl_win) { boopsi_set_dispatcher(g_cl_win, win_dispatch); mui_register_class(g_cl_win); }

    cl = MakeClass(MUIC_Aboutmui, MUIC_Window, NULL, 0, 0);
    if (cl) mui_register_class(cl);

    cl = MakeClass(MUIC_Semaphore, ROOTCLASS, NULL, 16, 0);
    if (cl) mui_register_class(cl);

    cl = MakeClass(MUIC_Dataspace, MUIC_Semaphore, NULL, sizeof(ds_data_t), 0);
    if (cl) { boopsi_set_dispatcher(cl, dataspace_dispatch); mui_register_class(cl); }

    cl = MakeClass(MUIC_Configdata, MUIC_Dataspace, NULL, 0, 0);
    if (cl) mui_register_class(cl);

    cl = MakeClass(MUIC_Datamap, MUIC_Semaphore, NULL, sizeof(dm_data_t), 0);
    if (cl) { boopsi_set_dispatcher(cl, map_dispatch); mui_register_class(cl); }

    cl = MakeClass(MUIC_Objectmap, MUIC_Semaphore, NULL, sizeof(dm_data_t), 0);
    if (cl) { boopsi_set_dispatcher(cl, map_dispatch); mui_register_class(cl); }

    cl = MakeClass(MUIC_Textdata, MUIC_Notify, NULL, sizeof(td_data_t), 0);
    if (cl) { boopsi_set_dispatcher(cl, textdata_dispatch); mui_register_class(cl); }

    cl = MakeClass(MUIC_Process, MUIC_Semaphore, NULL, 16, 0);
    if (cl) mui_register_class(cl);

    cl = MakeClass(MUIC_Slave, MUIC_Process, NULL, 0, 0);
    if (cl) mui_register_class(cl);
}

void mui_init(void) {
    if (g_mui_inited) return;
    g_mui_inited = TRUE;
    intuition_register_base_classes();
    mui_register_core_classes();
    mui_register_layout_classes();
    mui_register_widget_classes();
    mui_register_mcc_classes();
}
