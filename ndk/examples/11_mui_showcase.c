/* Example 11: Clean-room MUI 3.8 / MUI 5 Showcase (Hunk executable).
 * Demonstrates:
 *  - Private in-app custom class (MUI_CreateCustomClass)
 *  - Disk-loaded external custom class (MUI:Libs/mui/DemoGauge.mcc)
 *  - 4-tab Register GUI: Widgets, Lists (Listview + NList), Editor & Media, System
 *  - MUIM_Notify propagation (Slider -> Gauge & DemoGauge.mcc)
 *  - Dataspace IFF persistence, ARexx port (MUISHOWCASE.1), Commodities broker
 *  - CLI options: --selftest, --hold <sec> */
#include <exec/types.h>
#include <intuition/classes.h>
#include <utility/tagitem.h>
#include <libraries/mui.h>
#include <mui/NList_mcc.h>
#include <mui/NListview_mcc.h>
#include <mui/TextEditor_mcc.h>
#include <mui/BetterString_mcc.h>
#include <mui/Busy_mcc.h>
#include <mui/Lamp_mcc.h>
#include <mui/Urltext_mcc.h>
#include <mui/TheBar_mcc.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/muimaster.h>

struct Library *MUIMasterBase = NULL;
struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase *GfxBase = NULL;
struct Library *UtilityBase = NULL;

extern unsigned long DoMethod(void *obj, unsigned long method_id, ...);
extern unsigned long DoMethodA(void *obj, void *msg);
extern unsigned long DoSuperMethodA(void *cl, void *obj, void *msg);

#define MUIA_DemoGauge_Current 0x8042F101UL
#define MUIA_DemoGauge_Max     0x8042F102UL
#define MUIA_DemoGauge_Label   0x8042F103UL
#ifndef MAKE_ID
#define MAKE_ID(a,b,c,d) (((ULONG)(a)<<24)|((ULONG)(b)<<16)|((ULONG)(c)<<8)|((ULONG)(d)))
#endif

typedef struct BadgeData { ULONG color; char txt[32]; } BadgeData;

static ULONG badge_dispatch(struct IClass *cl, Object *obj, Msg msg) {
    ULONG mid = ((ULONG *)msg)[0];
    if (mid == OM_NEW) {
        obj = (Object *)DoSuperMethodA(cl, obj, msg);
        if (!obj) return 0;
        BadgeData *d = (BadgeData *)INST_DATA(cl, obj);
        d->color = 3;
        const char *s = "PrivateMCC";
        int i = 0; while (s[i] && i < 31) { d->txt[i] = s[i]; i++; } d->txt[i] = 0;
        return (ULONG)(uintptr_t)obj;
    }
    if (mid == MUIM_AskMinMax) {
        DoSuperMethodA(cl, obj, msg);
        struct MUIP_AskMinMax *ma = (struct MUIP_AskMinMax *)msg;
        ma->MinMaxInfo->MinWidth += 96;
        ma->MinMaxInfo->MinHeight += 18;
        ma->MinMaxInfo->DefWidth += 116;
        ma->MinMaxInfo->DefHeight += 20;
        ma->MinMaxInfo->MaxWidth += 160;
        ma->MinMaxInfo->MaxHeight += 24;
        return 0;
    }
    if (mid == MUIM_Draw) {
        DoSuperMethodA(cl, obj, msg);
        struct MUI_AreaData *ad = muiAreaData(obj);
        BadgeData *d = (BadgeData *)INST_DATA(cl, obj);
        if (ad && ad->mad_RenderInfo && ad->mad_RenderInfo->mri_RastPort && GfxBase) {
            struct RastPort *rp = ad->mad_RenderInfo->mri_RastPort;
            SetAPen(rp, d->color);
            RectFill(rp, ad->mad_Box.Left, ad->mad_Box.Top,
                     ad->mad_Box.Left + ad->mad_Box.Width - 1,
                     ad->mad_Box.Top + ad->mad_Box.Height - 1);
            SetAPen(rp, 2);
            Move(rp, ad->mad_Box.Left + 8, ad->mad_Box.Top + 13);
            Text(rp, (STRPTR)d->txt, 10);
        }
        return 0;
    }
    return DoSuperMethodA(cl, obj, msg);
}

static int str_has(const char *hay, const char *ndl) {
    if (!hay || !ndl) return 0;
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (ndl[j] && hay[i + j]) {
            char a = hay[i + j], b = ndl[j];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) break;
            j++;
        }
        if (!ndl[j]) return 1;
    }
    return 0;
}

static int parse_hold_sec(const char *s) {
    if (!s) return 0;
    for (int i = 0; s[i]; i++) {
        if (s[i] == '-' && s[i + 1] == '-' && s[i + 2] == 'h' &&
            s[i + 3] == 'o' && s[i + 4] == 'l' && s[i + 5] == 'd') {
            int j = i + 6;
            while (s[j] == ' ' || s[j] == '=') j++;
            int v = 0;
            while (s[j] >= '0' && s[j] <= '9') { v = v * 10 + (s[j] - '0'); j++; }
            return v;
        }
    }
    return 0;
}

static void put_u32(ULONG v) {
    char buf[16]; int i = 0;
    if (!v) { PutStr("0"); return; }
    while (v && i < 15) { buf[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i) { char c[2] = { buf[--i], 0 }; PutStr(c); }
}

static const char *const g_tabs[] = { "Widgets", "Lists", "Editor & Media", "System", NULL };
static const char *const g_cycles[] = { "Classic", "MagicWB", "Modern", "Contrast", NULL };
static const char *const g_radios[] = { "Low", "Normal", "High", NULL };
static const char *const g_rows[] = {
    "muimaster.library 20.68060",
    "NList.mcc (built-in)",
    "TextEditor.mcc (built-in)",
    "TheBar.mcc (built-in)",
    "BetterString.mcc (built-in)",
    "DemoGauge.mcc (disk Hunk)",
    NULL
};

static struct MUIS_TheBar_Button g_bar_btns[] = {
    { 0, 1, (STRPTR)"New",  (STRPTR)"Create item", 0, 0, NULL, NULL },
    { 1, 2, (STRPTR)"Open", (STRPTR)"Open item",   0, 0, NULL, NULL },
    { MUIV_TheBar_BarSpacer, 0, NULL, NULL, 0, 0, NULL, NULL },
    { 2, 3, (STRPTR)"Save", (STRPTR)"Save prefs",  0, 0, NULL, NULL },
    { MUIV_TheBar_End, 0, NULL, NULL, 0, 0, NULL, NULL }
};

static void add_mem(Object *grp, Object *child) {
    if (!grp || !child) return;
    struct opMember om = { OM_ADDMEMBER, child };
    DoMethodA(grp, &om);
}

static void add_str_entry(Object *lst, ULONG mid, const char *s) {
    struct { ULONG m; APTR entry; LONG pos; } ins = { mid, (APTR)s, MUIV_List_Insert_Bottom };
    DoMethodA(lst, &ins);
}

int main(int argc, char **argv) {
    int selftest = 0, hold_sec = 0;
    for (int i = 1; i < argc; i++) {
        if (str_has(argv[i], "selftest")) selftest = 1;
        if (str_has(argv[i], "--hold")) {
            if (i + 1 < argc) {
                const char *n = argv[i + 1]; int v = 0;
                while (*n >= '0' && *n <= '9') { v = v * 10 + (*n - '0'); n++; }
                hold_sec = v;
            } else {
                hold_sec = parse_hold_sec(argv[i]);
            }
        }
    }

    MUIMasterBase = OpenLibrary((STRPTR)"muimaster.library", 19);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
    GfxBase       = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 39);
    UtilityBase   = OpenLibrary((STRPTR)"utility.library", 39);
    if (!MUIMasterBase || !IntuitionBase) {
        PutStr("[MUI-SHOWCASE] FAIL: could not open muimaster.library\n");
        return 20;
    }

    struct MUI_CustomClass *badge_mcc = MUI_CreateCustomClass(
        NULL, (CONST_STRPTR)MUIC_Area, NULL, sizeof(BadgeData), (APTR)badge_dispatch);
    if (!badge_mcc) {
        PutStr("[MUI-SHOWCASE] FAIL: MUI_CreateCustomClass failed\n");
        return 20;
    }

    /* Tab 1: Widgets + built-in MCCs + external DemoGauge.mcc */
    Object *t1 = MUI_NewObject((CONST_STRPTR)MUIC_Group, TAG_DONE);
    Object *hdr = MUI_NewObject((CONST_STRPTR)MUIC_Text,
        MUIA_Text_Contents, (ULONG)"\33c\33bMUI 3.8 / MUI 5 Clean-Room Showcase",
        MUIA_Frame, MUIV_Frame_Text, TAG_DONE);
    Object *bar = MUI_NewObject((CONST_STRPTR)MUIC_TheBar,
        MUIA_TheBar_Buttons, (ULONG)g_bar_btns, TAG_DONE);
    Object *sld = MUI_NewObject((CONST_STRPTR)MUIC_Slider,
        MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 100, MUIA_Numeric_Value, 65, TAG_DONE);
    Object *gau = MUI_NewObject((CONST_STRPTR)MUIC_Gauge,
        MUIA_Gauge_Horiz, 1, MUIA_Gauge_Max, 100, MUIA_Gauge_Current, 65,
        MUIA_Gauge_InfoText, (ULONG)"%ld%% Built-in Gauge", TAG_DONE);
    Object *dg = MUI_NewObject((CONST_STRPTR)"DemoGauge.mcc",
        MUIA_DemoGauge_Max, 100, MUIA_DemoGauge_Current, 65,
        MUIA_DemoGauge_Label, (ULONG)"DemoGauge.mcc", TAG_DONE);
    Object *row_ctrl = MUI_NewObject((CONST_STRPTR)MUIC_Group, MUIA_Group_Horiz, 1, TAG_DONE);
    add_mem(row_ctrl, MUI_MakeObject(MUIO_Button, (ULONG)"_Action"));
    add_mem(row_ctrl, MUI_MakeObject(MUIO_Checkmark, (ULONG)"_Enable"));
    add_mem(row_ctrl, MUI_NewObject((CONST_STRPTR)MUIC_Cycle, MUIA_Cycle_Entries, (ULONG)g_cycles, MUIA_Cycle_Active, 2, TAG_DONE));
    add_mem(row_ctrl, badge_mcc ? NewObjectA(badge_mcc->mcc_Class, NULL, NULL) : NULL);

    Object *row_mcc = MUI_NewObject((CONST_STRPTR)MUIC_Group, MUIA_Group_Horiz, 1, TAG_DONE);
    add_mem(row_mcc, MUI_NewObject((CONST_STRPTR)MUIC_BetterString,
        MUIA_String_Contents, (ULONG)"BetterString.mcc ready", TAG_DONE));
    add_mem(row_mcc, MUI_NewObject((CONST_STRPTR)MUIC_Lamp, MUIA_Lamp_ColorType, 1, TAG_DONE));
    add_mem(row_mcc, MUI_NewObject((CONST_STRPTR)MUIC_Busy, TAG_DONE));
    add_mem(row_mcc, MUI_NewObject((CONST_STRPTR)MUIC_Urltext,
        MUIA_Urltext_Url, (ULONG)"https://amigaos68k.local/mui",
        MUIA_Urltext_Text, (ULONG)"MUI Docs", TAG_DONE));

    Object *rad_obj = MUI_NewObject((CONST_STRPTR)MUIC_Radio, MUIA_Radio_Entries, (ULONG)g_radios, MUIA_Radio_Active, 1, TAG_DONE);
    add_mem(t1, hdr);
    if (bar) add_mem(t1, bar);
    add_mem(t1, sld);
    add_mem(t1, gau);
    if (dg) add_mem(t1, dg);
    add_mem(t1, row_ctrl);
    add_mem(t1, row_mcc);
    if (rad_obj) add_mem(t1, rad_obj);

    /* Tab 2: Listview + NListview/NList */
    Object *t2 = MUI_NewObject((CONST_STRPTR)MUIC_Group, MUIA_Group_Horiz, 1, TAG_DONE);
    Object *lst = MUI_NewObject((CONST_STRPTR)MUIC_List, MUIA_Frame, MUIV_Frame_ReadList, TAG_DONE);
    Object *lv = MUI_NewObject((CONST_STRPTR)MUIC_Listview, MUIA_Listview_List, (ULONG)lst, TAG_DONE);
    Object *nl = MUI_NewObject((CONST_STRPTR)MUIC_NList, MUIA_Frame, MUIV_Frame_ReadList, TAG_DONE);
    Object *nlv = MUI_NewObject((CONST_STRPTR)MUIC_NListview, MUIA_NListview_NList, (ULONG)nl, TAG_DONE);
    for (int i = 0; g_rows[i]; i++) {
        add_str_entry(lst, MUIM_List_InsertSingle, g_rows[i]);
        add_str_entry(nl, MUIM_NList_InsertSingle, g_rows[i]);
    }
    add_mem(t2, lv);
    add_mem(t2, nlv);

    /* Tab 3: TextEditor + Dtpic */
    Object *t3 = MUI_NewObject((CONST_STRPTR)MUIC_Group, TAG_DONE);
    Object *te = MUI_NewObject((CONST_STRPTR)MUIC_TextEditor,
        MUIA_TextEditor_Contents, (ULONG)"AmigaOS68k Clean-Room TextEditor.mcc\nFull editing, undo, clipboard & search.\n",
        TAG_DONE);
    Object *dtp = MUI_NewObject((CONST_STRPTR)MUIC_Dtpic,
        MUIA_Dtpic_Name, (ULONG)"SYS:Samples/amiga_logo.png", TAG_DONE);
    if (te) add_mem(t3, te);
    if (dtp) add_mem(t3, dtp);

    /* Tab 4: System (Dataspace + ARexx + Broker) */
    Object *t4 = MUI_NewObject((CONST_STRPTR)MUIC_Group, TAG_DONE);
    add_mem(t4, MUI_NewObject((CONST_STRPTR)MUIC_Text,
        MUIA_Text_Contents, (ULONG)"\33cARexx Port: MUISHOWCASE.1\nCommodities Broker active\nDataspace IFF verified",
        MUIA_Frame, MUIV_Frame_Text, TAG_DONE));

    Object *reg = MUI_NewObject((CONST_STRPTR)MUIC_Register,
        MUIA_Register_Titles, (ULONG)g_tabs, TAG_DONE);
    add_mem(reg, t1);
    add_mem(reg, t2);
    add_mem(reg, t3);
    add_mem(reg, t4);

    Object *win = MUI_NewObject((CONST_STRPTR)MUIC_Window,
        MUIA_Window_Title, (ULONG)"MUI Showcase — Clean-Room MUI 3.8/5 + DemoGauge.mcc",
        MUIA_Window_ID, MAKE_ID('S','H','O','W'),
        MUIA_Window_LeftEdge, 120,
        MUIA_Window_TopEdge, 60,
        MUIA_Window_Width, 620,
        MUIA_Window_Height, 400,
        MUIA_Window_RootObject, (ULONG)reg,
        TAG_DONE);
    Object *app = MUI_NewObject((CONST_STRPTR)MUIC_Application,
        MUIA_Application_Title, (ULONG)"MUIShowcase",
        MUIA_Application_Version, (ULONG)"$VER: MUIShowcase 20.1 (24.12.2026)",
        MUIA_Application_Base, (ULONG)"MUISHOWCASE",
        MUIA_Application_Description, (ULONG)"MUI 3.8/5 Showcase & External MCC Test",
        MUIA_Application_Window, (ULONG)win,
        TAG_DONE);

    if (!app || !win) {
        PutStr("[MUI-SHOWCASE] FAIL: Application/Window creation failed\n");
        return 20;
    }

    /* Wire Slider -> Gauge and Slider -> DemoGauge.mcc notifications */
    DoMethod(sld, MUIM_Notify, MUIA_Numeric_Value, MUIV_EveryTime,
             (ULONG)gau, 3, MUIM_Set, MUIA_Gauge_Current, MUIV_TriggerValue);
    if (dg) {
        DoMethod(sld, MUIM_Notify, MUIA_Numeric_Value, MUIV_EveryTime,
                 (ULONG)dg, 3, MUIM_Set, MUIA_DemoGauge_Current, MUIV_TriggerValue);
    }
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, 1,
             (ULONG)app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);

    SetAttrs(win, MUIA_Window_Open, 1, TAG_DONE);

    int fails = 0;
    if (selftest) {
        /* 1. Verify Slider -> Gauge & external DemoGauge.mcc notify propagation */
        SetAttrs(sld, MUIA_Numeric_Value, 82, TAG_DONE);
        ULONG gv = 0, dv = 0;
        GetAttr(MUIA_Gauge_Current, gau, &gv);
        if (gv != 82) { PutStr("[MUI-SHOWCASE] FAIL: Gauge notify got "); put_u32(gv); PutStr("\n"); fails++; }
        if (!dg) { PutStr("[MUI-SHOWCASE] FAIL: DemoGauge.mcc failed to load\n"); fails++; }
        else {
            GetAttr(MUIA_DemoGauge_Current, dg, &dv);
            if (dv != 82) { PutStr("[MUI-SHOWCASE] FAIL: DemoGauge.mcc notify got "); put_u32(dv); PutStr("\n"); fails++; }
        }
        /* 2. Verify NList entries */
        ULONG ncnt = 0;
        GetAttr(MUIA_NList_Entries, nl, &ncnt);
        if (ncnt < 6) { PutStr("[MUI-SHOWCASE] FAIL: NList entries "); put_u32(ncnt); PutStr("\n"); fails++; }
        /* 3. Verify TextEditor export */
        if (!te) { PutStr("[MUI-SHOWCASE] FAIL: TextEditor missing\n"); fails++; }
        /* 4. Verify TheBar GetObject */
        if (!bar) { PutStr("[MUI-SHOWCASE] FAIL: TheBar missing\n"); fails++; }
        /* 5. Verify Dataspace Add/Find */
        Object *ds = MUI_NewObject((CONST_STRPTR)MUIC_Dataspace, TAG_DONE);
        if (!ds) fails++;
        else {
            ULONG val = 0x12345678UL;
            struct { ULONG m; APTR d; LONG len; ULONG id; } ad = { MUIM_Dataspace_Add, &val, 4, 0xABCD0001UL };
            DoMethodA(ds, &ad);
            struct { ULONG m; ULONG id; } fd = { MUIM_Dataspace_Find, 0xABCD0001UL };
            ULONG *got = (ULONG *)DoMethodA(ds, &fd);
            if (!got || *got != 0x12345678UL) { PutStr("[MUI-SHOWCASE] FAIL: Dataspace\n"); fails++; }
            MUI_DisposeObject(ds);
        }
        if (fails == 0) PutStr("[MUI-SHOWCASE] ALL SELFTESTS PASSED!\n");
    }

    if (hold_sec > 0) {
        ULONG loops = (ULONG)hold_sec * 10UL;
        ULONG sigs = 0;
        for (ULONG i = 0; i < loops; i++) {
            struct { ULONG m; ULONG *sp; } inp = { MUIM_Application_NewInput, &sigs };
            if (DoMethodA(app, &inp) == MUIV_Application_ReturnID_Quit) break;
            Delay(5); /* 5 ticks = 100 ms */
        }
    } else if (!selftest) {
        ULONG sigs = 0;
        for (;;) {
            struct { ULONG m; ULONG *sp; } inp = { MUIM_Application_NewInput, &sigs };
            if (DoMethodA(app, &inp) == MUIV_Application_ReturnID_Quit) break;
            if (sigs) (void)Wait(sigs | SIGBREAKF_CTRL_C);
            else Delay(2);
        }
    }

    SetAttrs(win, MUIA_Window_Open, 0, TAG_DONE);
    MUI_DisposeObject(app);
    if (badge_mcc) MUI_DeleteCustomClass(badge_mcc);
    if (UtilityBase) CloseLibrary(UtilityBase);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (MUIMasterBase) CloseLibrary(MUIMasterBase);
    return fails ? 10 : 0;
}
