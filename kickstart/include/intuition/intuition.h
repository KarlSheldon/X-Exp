#ifndef INTUITION_INTUITION_H
#define INTUITION_INTUITION_H
#include "exec/types.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/text.h"
#include "graphics/view.h"
#include "graphics/clip.h"
#include "utility/tagitem.h"
#include "intuition/classusr.h"

/* Screen Flags */
#define CUSTOMSCREEN   0x000FU
#define WBENCHSCREEN   0x0001U
#define PUBLICSCREEN   0x0002U

/* Window Flags (WFLG_*) */
#define WFLG_SIZEGADGET     0x00000001U
#define WFLG_DRAGBAR        0x00000002U
#define WFLG_DEPTHGADGET    0x00000004U
#define WFLG_CLOSEGADGET    0x00000008U
#define WFLG_SIZEBRIGHT     0x00000010U
#define WFLG_SIZEBBOTTOM    0x00000020U
#define WFLG_SIMPLE_REFRESH 0x00000040U
#define WFLG_SMART_REFRESH  0x00000000U
#define WFLG_BACKDROP       0x00000100U
#define WFLG_REPORTMOUSE    0x00000200U
#define WFLG_GIMMEZEROZERO  0x00000400U
#define WFLG_BORDERLESS     0x00000800U
#define WFLG_ACTIVATE       0x00001000U
#define WFLG_WINDOWACTIVE   0x00002000U
#define WFLG_HASZOOM        0x20000000U
#define WFLG_ZOOMED         0x40000000U
#define WFLG_ICONIFY        0x01000000U /* AmigaOS 3.2 (avoid NDK WFLG_RMBTRAP 0x00010000) */
#define WFLG_ICONIFIED      0x02000000U /* AmigaOS 3.2 (avoid NDK WFLG_NOCAREREFRESH 0x00020000) */
#define WFLG_VSCROLL        0x04000000U /* avoid NDK WFLG_NW_EXTENDED 0x00040000 */
#define WFLG_HSCROLL        0x08000000U /* avoid NDK WFLG_SUPER_BITMAP 0x00080000 */
#define WFLG_WINDOWMENU     0x10000000U /* Fixed window-attached menu bar */
#define WFLG_RMBTRAP        0x00010000U /* Pass right mouse button directly to window */

/* IDCMP Flags */
#define IDCMP_SIZEVERIFY     0x00000001U
#define IDCMP_NEWSIZE        0x00000002U
#define IDCMP_REFRESHWINDOW  0x00000004U
#define IDCMP_MOUSEBUTTONS   0x00000008U
#define IDCMP_MOUSEMOVE      0x00000010U
#define IDCMP_GADGETDOWN     0x00000020U
#define IDCMP_GADGETUP       0x00000040U
#define IDCMP_REQSET         0x00000080U
#define IDCMP_MENUPICK       0x00000100U
#define IDCMP_CLOSEWINDOW    0x00000200U
#define IDCMP_RAWKEY         0x00000400U
#define IDCMP_REQVERIFY      0x00000800U
#define IDCMP_REQCLEAR       0x00001000U
#define IDCMP_ACTIVEWINDOW   0x00040000U
#define IDCMP_INACTIVEWINDOW 0x00080000U
#define IDCMP_INTUITICKS     0x00400000U
#define IDCMP_VANILLAKEY     0x00200000U
#define IDCMP_CHANGEWINDOW   0x02000000U
#define IDCMP_MENUHELP       0x01000000U
#define IDCMP_ICONIFY        0x04000000U /* OS 3.2 */

/* Mouse Codes & Qualifiers */
#define SELECTDOWN  0x0068U
#define SELECTUP    0x00E8U
#define MENUDOWN    0x0069U
#define MENUUP      0x00E9U
#define MIDDLEDOWN  0x006AU
#define MIDDLEUP    0x00EAU

#define IEQUALIFIER_LSHIFT    0x0001U
#define IEQUALIFIER_RSHIFT    0x0002U
#define IEQUALIFIER_CAPSLOCK  0x0004U
#define IEQUALIFIER_CONTROL   0x0008U
#define IEQUALIFIER_LALT      0x0010U
#define IEQUALIFIER_RALT      0x0020U
#define IEQUALIFIER_LCOMMAND  0x0040U
#define IEQUALIFIER_RCOMMAND  0x0080U
#define IEQUALIFIER_NUMERICPAD 0x0100U
#define IEQUALIFIER_REPEAT    0x0200U
#define IEQUALIFIER_INTERRUPT 0x0400U
#define IEQUALIFIER_MULTIBROADCAST 0x0800U
#define IEQUALIFIER_MIDBUTTON 0x1000U
#define IEQUALIFIER_RBUTTON   0x2000U
#define IEQUALIFIER_LEFTBUTTON 0x4000U
#define IEQUALIFIER_RELATIVEMOUSE 0x8000U

/* Menu Macros */
#define MENUNULL   0xFFFFU
#define MENUNUM(n) ((n) & 0x1FU)
#define ITEMNUM(n) (((n) >> 5) & 0x3FU)
#define SUBNUM(n)  (((n) >> 11) & 0x1FU)
#define FULLMENUNUM(m,i,s) ((UWORD)(((s) << 11) | ((i) << 5) | (m)))
#define NOITEM 0x3FU
#define NOSUB  0x1FU

#define MENUENABLED  0x0001U
#define ITEMTEXT     0x0002U
#define COMMSEQ      0x0004U
#define MENUTOGGLE   0x0008U
#define ITEMENABLED  0x0010U
#define HIGHCOMP     0x0040U
#define CHECKIT      0x0001U
#define CHECKED      0x0100U
#define NM_BARLABEL  ((STRPTR)-1)

/* Gadget Flags & Types */
#define GFLG_GADGHCOMP    0x0000U
#define GFLG_GADGHBOX     0x0001U
#define GFLG_GADGHIMAGE   0x0002U
#define GFLG_GADGHNONE    0x0003U
#define GFLG_GADGHIGHBITS 0x0003U
#define GFLG_DISABLED     0x0100U
#define GFLG_SELECTED     0x0080U
#define GFLG_GADGIMAGE    0x0004U
#define GFLG_STRINGEXTEND 0x2000U

#define GACT_RELVERIFY  0x0001U
#define GACT_IMMEDIATE  0x0002U
#define GACT_ENDGADGET  0x0004U
#define GACT_TOGGLESELECT 0x0100U
#define GACT_LONGINT      0x0800U

#define GTYP_BOOLGADGET   0x0001U
#define GTYP_PROPGADGET   0x0003U
#define GTYP_STRGADGET    0x0004U
#define GTYP_CUSTOMGADGET 0x0005U
#define GTYP_REQGADGET    0x1000U
#define GTYP_SYSGADGET  0x8000U
#define GTYP_SIZING     0x0010U
#define GTYP_WDRAGGING  0x0020U
#define GTYP_WUPFRONT   0x0040U
#define GTYP_CLOSE      0x0080U
#define GTYP_WZOOM      0x0090U
#define GTYP_WICONIFY   0x00A0U

/* Requester Flags (NDK 3.2) */
#define POINTREL         0x0001U
#define PREDRAWN         0x0002U
#define NOISYREQ         0x0004U
#define SIMPLEREQ        0x0010U
#define USEREQIMAGE      0x0020U
#define NOREQBACKFILL    0x0040U

/* Window Tag IDs */
#define WA_Dummy         (TAG_USER + 0x63000U)
#define WA_Left          (WA_Dummy + 0x01U)
#define WA_Top           (WA_Dummy + 0x02U)
#define WA_Width         (WA_Dummy + 0x03U)
#define WA_Height        (WA_Dummy + 0x04U)
#define WA_DetailPen     (WA_Dummy + 0x05U)
#define WA_BlockPen      (WA_Dummy + 0x06U)
#define WA_IDCMP         (WA_Dummy + 0x07U)
#define WA_Flags         (WA_Dummy + 0x08U)
#define WA_Gadgets       (WA_Dummy + 0x09U)
#define WA_Title         (WA_Dummy + 0x0BU)
#define WA_ScreenTitle   (WA_Dummy + 0x0CU)
#define WA_CustomScreen  (WA_Dummy + 0x0DU)
#define WA_MinWidth      (WA_Dummy + 0x0FU)
#define WA_MinHeight     (WA_Dummy + 0x10U)
#define WA_MaxWidth      (WA_Dummy + 0x11U)
#define WA_MaxHeight     (WA_Dummy + 0x12U)
#define WA_InnerWidth    (WA_Dummy + 0x13U)
#define WA_InnerHeight   (WA_Dummy + 0x14U)
#define WA_SizeGadget    (WA_Dummy + 0x18U)
#define WA_DragBar       (WA_Dummy + 0x19U)
#define WA_DepthGadget   (WA_Dummy + 0x1AU)
#define WA_CloseGadget   (WA_Dummy + 0x1BU)
#define WA_Backdrop      (WA_Dummy + 0x1CU)
#define WA_Borderless    (WA_Dummy + 0x1EU)
#define WA_Activate      (WA_Dummy + 0x1FU)
#define WA_SmartRefresh  (WA_Dummy + 0x20U)
#define WA_SimpleRefresh (WA_Dummy + 0x21U)
#define WA_GimmeZeroZero (WA_Dummy + 0x22U)
#define WA_NewLookMenus  (WA_Dummy + 0x30U)
#define WA_Zoom          (WA_Dummy + 0x29U)
#define WA_IconifyGadget (WA_Dummy + 0x45U) /* OS 3.2 */
#define WA_VScroll       (WA_Dummy + 0x46U)
#define WA_HScroll       (WA_Dummy + 0x47U)
#define WA_UserData      (WA_Dummy + 0x48U)
#define WA_WindowMenu    (WA_Dummy + 0x49U)
#define WA_ToolbarTop    (WA_Dummy + 0x4AU)
#define WA_ToolbarBottom (WA_Dummy + 0x4BU)
#define WA_ToolbarLeft   (WA_Dummy + 0x4CU)
#define WA_ToolbarRight  (WA_Dummy + 0x4DU)

/* Screen Tag IDs */
#define SA_Dummy         (TAG_USER + 0x60000U)
#define SA_Left          (SA_Dummy + 0x01U)
#define SA_Top           (SA_Dummy + 0x02U)
#define SA_Width         (SA_Dummy + 0x03U)
#define SA_Height        (SA_Dummy + 0x04U)
#define SA_Depth         (SA_Dummy + 0x05U)
#define SA_Title         (SA_Dummy + 0x08U)
#define SA_Font          (SA_Dummy + 0x0AU)
#define SA_Type          (SA_Dummy + 0x0DU)
#define SA_DisplayID     (SA_Dummy + 0x12U)
#define SA_Colors        (SA_Dummy + 0x09U)
#define SA_BitMap        (SA_Dummy + 0x0CU)
#define SA_Draggable     (SA_Dummy + 0x16U)
#define SA_Behind        (SA_Dummy + 0x17U)
#define SA_BackFill      (SA_Dummy + 0x1AU)
#define SA_Exclusive     (SA_Dummy + 0x1BU)
#define SA_Parent        (SA_Dummy + 0x1DU)
#define SA_Colors32      (SA_Dummy + 0x23U)

/* ScreenDepth flags (AmigaOS 3.x NDK exact values) */
#define SDEPTH_TOFRONT   0U
#define SDEPTH_TOBACK    1U
#define SDEPTH_CHILDONLY 1U
#define SDEPTH_INFAMILY  2U

/* ScreenPosition flags (AmigaOS 3.x NDK exact values) */
#define SPOS_RELATIVE    0U
#define SPOS_ABSOLUTE    1U
#define SPOS_MAKEVISIBLE 2U
#define SPOS_FORCEDRAG   4U

/* AllocScreenBuffer flags */
#define SB_SCREEN_BITMAP 1U
#define SB_COPY_BITMAP   2U

/* Clean-room Screen mode flags (sc_ModeFlags) */
#define SCR_MF_OWN_BITMAP    (1U << 0)
#define SCR_MF_OWN_COLORMAP  (1U << 1)
#define SCR_MF_HAM6          (1U << 2)
#define SCR_MF_HAM8          (1U << 3)
#define SCR_MF_EHB           (1U << 4)
#define SCR_MF_LORES         (1U << 5)
#define SCR_MF_HIRES         (1U << 6)
#define SCR_MF_SUPERHIRES    (1U << 7)
#define SCR_MF_LACE          (1U << 8)
#define SCR_MF_RTG           (1U << 9)

/* System Image IDs (sysiclass) */
#define SYSIA_Close   1
#define SYSIA_Depth   2
#define SYSIA_Zoom    3
#define SYSIA_Iconify 4
#define SYSIA_Size    5
#define SYSIA_UpArrow 6
#define SYSIA_DnArrow 7
#define SYSIA_LtArrow 8
#define SYSIA_RtArrow 9
#define SYSIA_Check   10
#define SYSIA_Amiga   11

struct IBox {
    WORD Left, Top, Width, Height;
};

struct LongRect {
    LONG MinX, MinY, MaxX, MaxY;
};

struct IntuiText {
    UBYTE FrontPen, BackPen;
    UBYTE DrawMode;
    WORD  LeftEdge, TopEdge;
    struct TextAttr *ITextFont;
    STRPTR IText;
    struct IntuiText *NextText;
};

struct Image {
    WORD LeftEdge, TopEdge;
    WORD Width, Height, Depth;
    UWORD *ImageData;
    UBYTE PlanePick, PlaneOnOff;
    struct Image *NextImage;
};

struct Border {
    WORD LeftEdge, TopEdge;
    UBYTE FrontPen, BackPen, DrawMode;
    BYTE Count;
    WORD *XY;
    struct Border *NextBorder;
};

struct PropInfo {
    UWORD Flags;
    UWORD HorizPot, VertPot;
    UWORD HorizBody, VertBody;
    UWORD CWidth, CHeight;
    UWORD HPotRes, VPotRes;
    UWORD LeftBorder, TopBorder;
};
#define FREEHORIZ   0x0002U
#define FREEVERT    0x0004U
#define AUTOKNOB    0x0001U
#define PROPNEWLOOK 0x0010U
#define MAXPOT      0xFFFFU
#define MAXBODY     0xFFFFU

struct StringInfo {
    STRPTR Buffer;        /*  0 */
    STRPTR UndoBuffer;    /*  4 */
    WORD   BufferPos;     /*  8 */
    WORD   MaxChars;      /* 10 */
    WORD   DispPos;       /* 12 */
    WORD   UndoPos;       /* 14 */
    WORD   NumChars;      /* 16 */
    WORD   DispCount;     /* 18 */
    WORD   CLeft, CTop;   /* 20, 22 */
    APTR   Extension;     /* 24 */
    LONG   LongInt;       /* 28 */
    APTR   AltKeyMap;     /* 32 -> 36 B total */
};

struct Window;
struct Gadget {
    struct Gadget *NextGadget;
    WORD  LeftEdge, TopEdge;
    WORD  Width, Height;
    UWORD Flags;
    UWORD Activation;
    UWORD GadgetType;
    APTR  GadgetRender;
    APTR  SelectRender;
    struct IntuiText *GadgetText;
    ULONG MutualExclude;
    APTR  SpecialInfo;
    UWORD GadgetID;
    APTR  UserData;
};

struct MenuItem {
    struct MenuItem *NextItem;
    WORD  LeftEdge, TopEdge, Width, Height;
    UWORD Flags;
    ULONG MutualExclude;
    APTR  ItemFill;
    APTR  SelectFill;
    UBYTE Command;
    struct MenuItem *SubItem;
    UWORD NextSelect;
    /* Clean-room cached label */
    const char *mi_Label;
};

struct Menu {
    struct Menu *NextMenu;
    WORD  LeftEdge, TopEdge, Width, Height;
    UWORD Flags;
    STRPTR MenuName;
    struct MenuItem *FirstItem;
    WORD  JazzX, JazzY, BeatX, BeatY; /* total 30 B */
};

struct IntuiMessage {
    struct Message ExecMessage;
    ULONG Class;
    UWORD Code;
    UWORD Qualifier;
    APTR  IAddress;
    WORD  MouseX, MouseY;
    ULONG Seconds, Micros;
    struct Window *IDCMPWindow;
    struct IntuiMessage *SpecialLink;
};

struct EasyStruct {
    ULONG es_StructSize;
    ULONG es_Flags;
    STRPTR es_Title;
    STRPTR es_TextFormat;
    STRPTR es_GadgetFormat;
};

struct DrawInfo {
    UWORD dri_Version;       /*  0 */
    UWORD dri_NumPens;       /*  2 */
    UWORD *dri_Pens;         /*  4 */
    struct TextFont *dri_Font;/*  8 */
    UWORD dri_Depth;         /* 12 */
    UWORD dri_ResX;          /* 14 */
    UWORD dri_ResY;          /* 16 */
    ULONG dri_Flags;         /* 18 */
    APTR  dri_CheckMark;     /* 22 */
    APTR  dri_AmigaKey;      /* 26 */
    ULONG dri_Reserved[5];   /* 30..49 -> 50 B total */
};

struct Screen {
    struct Screen *NextScreen;      /*   0 */
    struct Window *FirstWindow;     /*   4 */
    WORD   LeftEdge, TopEdge;       /*   8, 10 */
    WORD   Width, Height;           /*  12, 14 */
    WORD   MouseY, MouseX;          /*  16, 18 */
    UWORD  Flags;                   /*  20 */
    STRPTR Title;                   /*  22 */
    STRPTR DefaultTitle;            /*  26 */
    BYTE   BarHeight;               /*  30 */
    BYTE   BarVBorder;              /*  31 */
    BYTE   BarHBorder;              /*  32 */
    BYTE   MenuVBorder;             /*  33 */
    BYTE   MenuHBorder;             /*  34 */
    BYTE   WBorTop;                 /*  35 */
    BYTE   WBorLeft;                /*  36 */
    BYTE   WBorRight;               /*  37 */
    BYTE   WBorBottom;              /*  38 */
    BYTE   kludgefill00;            /*  39 */
    struct TextAttr *Font;          /*  40 (points to sc_TextAttr) */
    struct ViewPort ViewPort;       /*  44 (40 B on m68k) */
    struct RastPort RastPort;       /*  84 (100 B on m68k) */
    UBYTE  BitMap[40];              /* 184 (exact 40-byte NDK BitMap prefix) */
    UBYTE  LayerInfo[102];          /* 224 (exact 102-byte NDK LayerInfo prefix) */
    struct Gadget *FirstGadget;     /* 326 */
    UBYTE  DetailPen;               /* 330 */
    UBYTE  BlockPen;                /* 331 */
    UWORD  SaveColor0;              /* 332 */
    struct Layer *BarLayer;         /* 334 */
    UBYTE *ExtData;                 /* 338 */
    UBYTE *UserData;                /* 342 -> 346 B NDK prefix */
    /* Clean-room extensions after offset 346 */
    struct TextAttr sc_TextAttr;
    struct TextFont *sc_TextFont;
    struct BitMap   *sc_BitMapPtr;
    struct Layer_Info *sc_LayerInfoPtr;
    struct DrawInfo DrawInfo;
    int    WBPatternID;
    ULONG  WBPatternC0, WBPatternC1;
    int    WinPatternID;
    BOOL   TitleVisible;
    BOOL   OpaqueDrag;
    ULONG  sc_DisplayID;
    ULONG  sc_ModeFlags;
    UWORD  sc_ScaleXNum;
    UWORD  sc_ScaleXDen;
    UWORD  sc_ScaleYNum;
    UWORD  sc_ScaleYDen;
    WORD   sc_ZOrder;
};

struct Window {
    struct Window *NextWindow;      /*   0 */
    WORD   LeftEdge, TopEdge;       /*   4,  6 */
    WORD   Width, Height;           /*   8, 10 */
    WORD   MouseY, MouseX;          /*  12, 14 */
    WORD   MinWidth, MinHeight;     /*  16, 18 */
    UWORD  MaxWidth, MaxHeight;     /*  20, 22 */
    ULONG  Flags;                   /*  24 */
    struct Menu *MenuStrip;         /*  28 */
    STRPTR Title;                   /*  32 */
    APTR   FirstRequest;            /*  36 */
    APTR   DMRequest;               /*  40 */
    WORD   ReqCount;                /*  44 */
    struct Screen *WScreen;         /*  46 */
    struct RastPort *RPort;         /*  50 */
    BYTE   BorderLeft;              /*  54 */
    BYTE   BorderTop;               /*  55 */
    BYTE   BorderRight;             /*  56 */
    BYTE   BorderBottom;            /*  57 */
    struct RastPort *BorderRPort;   /*  58 */
    struct Gadget *FirstGadget;     /*  62 */
    struct Window *Parent;          /*  66 */
    struct Window *Descendant;      /*  70 */
    UWORD *Pointer;                 /*  74 */
    BYTE   PtrHeight;               /*  78 */
    BYTE   PtrWidth;                /*  79 */
    BYTE   XOffset;                 /*  80 */
    BYTE   YOffset;                 /*  81 */
    ULONG  IDCMPFlags;              /*  82 */
    struct MsgPort *UserPort;       /*  86 */
    struct MsgPort *WindowPort;     /*  90 */
    struct IntuiMessage *MessageKey;/*  94 */
    UBYTE  DetailPen;               /*  98 */
    UBYTE  BlockPen;                /*  99 */
    struct Image *CheckMark;        /* 100 */
    STRPTR ScreenTitle;             /* 104 */
    WORD   GZZMouseX, GZZMouseY;    /* 108, 110 */
    WORD   GZZWidth, GZZHeight;     /* 112, 114 */
    UBYTE *ExtData;                 /* 116 */
    APTR   UserData;                /* 120 */
    struct Layer *WLayer;           /* 124 */
    struct TextFont *IFont;         /* 128 */
    ULONG  MoreFlags;               /* 132 -> 136 B NDK prefix */
    /* Clean-room Workbench/GUI state after offset 136 */
    WORD   ZoomBox[4]; /* x, y, w, h */
    BOOL   HasZoomBox;
    struct PropInfo VScrollInfo;
    struct PropInfo HScrollInfo;
    void (*OnRedraw)(struct Window *win, struct RastPort *rp);
    void (*OnEvent)(struct Window *win, struct IntuiMessage *msg);
    void (*OnClose)(struct Window *win);
    void (*OnTick)(struct Window *win);
    void (*OnIconify)(struct Window *win);
    BOOL   IsIconified;
    struct Gadget *ActiveStrGadget;
    BOOL   NeedsRedraw;
    LONG   ContentW, ContentH;   /* virtual content dimensions in px (0 = auto) */
    LONG   ScrollX, ScrollY;     /* current pixel scroll offset for auto-scroll */
    BOOL   CustomScroll;         /* TRUE if OnRedraw/OnEvent handles scrolling */
    WORD   BaseBorderLeft, BaseBorderTop, BaseBorderRight, BaseBorderBottom;
    BOOL   WinMenuEnabled;       /* TRUE when MenuStrip is fixed to window top */
    APTR   WinToolbars[4];       /* TB_DOCK_TOP..TB_DOCK_RIGHT strip pointers */
    BOOL   AlwaysOnTop;          /* TRUE keeps window above normal windows (Task Manager) */
};

struct NewWindow {
    WORD LeftEdge, TopEdge, Width, Height;
    UBYTE DetailPen, BlockPen;
    ULONG IDCMPFlags;
    ULONG Flags;
    struct Gadget *FirstGadget;
    struct Image  *CheckMark;
    STRPTR Title;
    struct Screen *Screen;
    struct BitMap *BitMap;
    WORD MinWidth, MinHeight;
    UWORD MaxWidth, MaxHeight;
    UWORD Type;
};

struct NewScreen {
    WORD LeftEdge, TopEdge, Width, Height, Depth;
    UBYTE DetailPen, BlockPen;
    UWORD ViewModes, Type;
    struct TextAttr *Font;
    STRPTR DefaultTitle;
    struct Gadget *Gadgets;
    struct BitMap *CustomBitMap;
};

/* Core Intuition API */
void intuition_init(void);
struct Screen *OpenScreenTagList(const struct NewScreen *ns, const struct TagItem *tags);
BOOL CloseScreen(struct Screen *scr);
void ScreenToFront(struct Screen *scr);
void ShowTitle(struct Screen *scr, BOOL showIt);
void DisplayBeep(struct Screen *scr);

struct Window *OpenWindowTagList(const struct NewWindow *nw, const struct TagItem *tags);
void CloseWindow(struct Window *win);
void ActivateWindow(struct Window *win);
void WindowToFront(struct Window *win);
void WindowToBack(struct Window *win);
void MoveWindow(struct Window *win, LONG dx, LONG dy);
void SizeWindow(struct Window *win, LONG dx, LONG dy);
void ChangeWindowBox(struct Window *win, LONG left, LONG top, LONG width, LONG height);
void ZipWindow(struct Window *win);
void IconifyWindow(struct Window *win);
void UniconifyWindow(struct Window *win);
void SetWindowTitles(struct Window *win, STRPTR winTitle, STRPTR screenTitle);
void RefreshWindowFrame(struct Window *win);
void RefreshGList(struct Gadget *gad, struct Window *win, APTR req, LONG numGad);
void BeginRefresh(struct Window *win);
void EndRefresh(struct Window *win, BOOL complete);

BOOL SetMenuStrip(struct Window *win, struct Menu *menu);
void ClearMenuStrip(struct Window *win);
struct MenuItem *ItemAddress(struct Menu *menuStrip, ULONG menuNumber);
void OnMenu(struct Window *win, ULONG menuNumber);
void OffMenu(struct Window *win, ULONG menuNumber);
BOOL SetWindowMenuMode(struct Window *win, BOOL attachToWindow);
void intuition_open_win_menu(struct Window *win, int menu_idx);
BOOL intuition_is_win_menu_open(struct Window *win, int *out_sel_menu);

LONG EasyRequestArgs(struct Window *win, const struct EasyStruct *es, ULONG *idcmpPtr, const APTR args);
BOOL AutoRequest(struct Window *win, struct IntuiText *body, struct IntuiText *pos, struct IntuiText *neg, ULONG pFlag, ULONG nFlag, UWORD w, UWORD h);

BOOL ModifyIDCMP(struct Window *win, ULONG flags);
struct Screen *OpenScreen(const struct NewScreen *ns);
struct Window *OpenWindow(const struct NewWindow *nw);
struct Screen *LockPubScreen(const char *name);
void UnlockPubScreen(const char *name, struct Screen *scr);
APTR GetScreenDrawInfo(struct Screen *scr);
void FreeScreenDrawInfo(struct Screen *scr, APTR dri);
ULONG SetGadgetAttrsA(struct Gadget *gad, struct Window *win, APTR req, const struct TagItem *tags);

struct Requester {
    struct Requester *OlderRequest; /*   0 */
    WORD  LeftEdge, TopEdge;        /*   4,   6 */
    WORD  Width, Height;            /*   8,  10 */
    WORD  RelLeft, RelTop;          /*  12,  14 */
    struct Gadget    *ReqGadget;    /*  16 */
    struct Border    *ReqBorder;    /*  20 */
    struct IntuiText *ReqText;      /*  24 */
    UWORD Flags;                    /*  28 */
    UBYTE BackFill;                 /*  30 */
    UBYTE KludgeFill00;             /*  31 */
    struct Layer     *ReqLayer;     /*  32 */
    UBYTE ReqPad1[32];              /*  36..67 */
    struct BitMap    *ImageBMap;    /*  68 */
    struct Window    *RWindow;      /*  72 */
    struct Image     *ReqImage;     /*  76 */
    UBYTE ReqPad2[32];              /*  80..111 */
};

BOOL Request(struct Requester *req, struct Window *win);
void EndRequest(struct Requester *req, struct Window *win);

UWORD AddGadget(struct Window *win, struct Gadget *gad, ULONG pos);
UWORD RemoveGadget(struct Window *win, struct Gadget *gad);
UWORD AddGList(struct Window *win, struct Gadget *gad, ULONG pos, LONG numGad, APTR requester);
UWORD RemoveGList(struct Window *win, struct Gadget *gad, LONG numGad);
void RefreshGadgets(struct Gadget *gad, struct Window *win, APTR requester);
void OnGadget(struct Gadget *gad, struct Window *win, APTR requester);
void OffGadget(struct Gadget *gad, struct Window *win, APTR requester);
BOOL ActivateGadget(struct Gadget *gad, struct Window *win, APTR requester);
void ModifyProp(struct Gadget *gad, struct Window *win, APTR requester, ULONG flags, ULONG hpot, ULONG vpot, ULONG hbody, ULONG vbody);
void NewModifyProp(struct Gadget *gad, struct Window *win, APTR requester, ULONG flags, ULONG hpot, ULONG vpot, ULONG hbody, ULONG vbody, LONG numGad);
BOOL WindowLimits(struct Window *win, LONG minw, LONG minh, ULONG maxw, ULONG maxh);
void MoveWindowInFrontOf(struct Window *win, struct Window *behindWin);
void ReportMouse(LONG flag, struct Window *win);
void SetPointer(struct Window *win, UWORD *ptr, LONG height, LONG width, LONG xOffset, LONG yOffset);
void ClearPointer(struct Window *win);
void SetWindowPointerA(struct Window *win, const struct TagItem *tags);
void ScreenToBack(struct Screen *scr);
BOOL WBenchToFront(void);
BOOL WBenchToBack(void);
ULONG OpenWorkBench(void);
BOOL CloseWorkBench(void);
void DrawImage(struct RastPort *rp, struct Image *img, LONG leftOffset, LONG topOffset);
void DrawImageState(struct RastPort *rp, struct Image *img, LONG leftOffset, LONG topOffset, ULONG state, struct DrawInfo *dri);
void DrawBorder(struct RastPort *rp, const struct Border *border, LONG leftOffset, LONG topOffset);
void PrintIText(struct RastPort *rp, const struct IntuiText *itext, LONG left, LONG top);
LONG IntuiTextLength(const struct IntuiText *itext);
void CurrentTime(ULONG *seconds, ULONG *micros);
BOOL DoubleClick(ULONG startSecs, ULONG startMicros, ULONG curSecs, ULONG curMicros);
ULONG LockIBase(ULONG dontknow);
void UnlockIBase(ULONG ibLock);
struct Window *BuildEasyRequestArgs(struct Window *win, const struct EasyStruct *es, ULONG idcmp, const APTR args);
LONG SysReqHandler(struct Window *win, ULONG *idcmpPtr, BOOL waitInput);
BOOL ResetMenuStrip(struct Window *win, struct Menu *menu);
void ShowWindow(struct Window *win);
void HideWindow(struct Window *win);
void TimedDisplayBeep(ULONG level);
void StripIntuiMessages(struct MsgPort *mp, struct Window *win);
APTR ViewAddress(void);
struct ViewPort *ViewPortAddress(struct Window *win);
BOOL GetScreenData(APTR buffer, UWORD size, UWORD type, struct Screen *screen);
struct Screen *GetDefaultPubScreen(STRPTR nameBuffer);
struct Remember {
    struct Remember *NextRemember;
    ULONG RememberSize;
    UBYTE *Memory;
};
APTR AllocRemember(struct Remember **rememberKey, ULONG size, ULONG flags);
void FreeRemember(struct Remember **rememberKey, BOOL reallyForget);
ULONG DoGadgetMethodA(struct Gadget *gad, struct Window *win, APTR req, APTR message);

/* Clean-room compositor / event loop helpers */
struct Screen *intuition_get_wb_screen(void);
struct Window *intuition_active_window(void);
void intuition_redraw_all(void);
void intuition_request_redraw(void);
void intuition_flush_redraw(BOOL force);
ULONG intuition_coalesced_count(void);
void intuition_redraw_window(struct Window *win);
void intuition_draw_sys_image(struct RastPort *rp, int id, LONG x, LONG y, LONG w, LONG h, BOOL pressed);
void intuition_draw_pointer(BOOL busy);
void intuition_set_busy(BOOL busy);
void intuition_set_pointer_preset(int preset);
void intuition_set_custom_pointer(const ULONG *argb16x16, LONG hot_x, LONG hot_y, BOOL enable);
void intuition_set_beep_hook(void (*fn)(void));
void intuition_set_clicktofront_active(BOOL active);
void intuition_set_mouse_speed(int speed);
void intuition_set_dblclick_ms(int ms);
void intuition_poll_input(void);
void intuition_inject_mouse_pos(LONG x, LONG y);
void intuition_get_mouse_pos(LONG *x, LONG *y);
void intuition_set_desktop_redraw(void (*fn)(struct Screen *scr, struct RastPort *rp));
void intuition_set_blanker_hook(void (*fn)(struct Screen *scr, struct RastPort *rp, BOOL active));
void intuition_set_win_snap_hook(void (*fn)(struct Window *win, UWORD qual));
int  intuition_get_window_list(struct Window **out, int max);
void intuition_set_mouse_accel(int thresh, int mult);
void intuition_set_button_swap(BOOL swap);
void intuition_set_clicktofront_opts(UWORD qual_mask, BOOL single_click, BOOL send_to_back_shift);
void intuition_post_msg(struct Window *win, ULONG cls, UWORD code, UWORD qual, APTR iaddr);
struct IntuiMessage *intuition_get_imsg(struct MsgPort *mp);
void intuition_reply_imsg(struct IntuiMessage *msg);
void intuition_process_tick(void);
void intuition_register_iconified_appicon(void (*cb)(struct Window *win), void (*rm)(struct Window *win));
void intuition_set_menu_active_query(void (*on_desktop_click)(LONG mx, LONG my, UWORD btn, BOOL dbl, UWORD qual));
void intuition_set_desktop_drag(void (*on_move)(LONG mx, LONG my), void (*on_up)(LONG mx, LONG my));
void intuition_set_desktop_rmb_cb(BOOL (*on_desktop_rmb)(LONG mx, LONG my, UWORD qual));
void intuition_set_screen_bar_info(const char *right_text);
void intuition_set_default_menu(struct Menu *menu, void (*on_pick)(UWORD code));
BOOL intuition_menu_is_open(void);
void intuition_open_menu_preview(struct Menu *strip, int menu_idx);
void intuition_set_font_fx(BOOL icon_aa, BOOL icon_sh, BOOL sys_aa, BOOL sys_sh, BOOL menu_aa, BOOL menu_sh);
void intuition_set_magicmenu_opts(BOOL enabled, BOOL sticky, UBYTE style, BOOL drop_shadow,
                                  BOOL remember_last, BOOL keyboard_nav, UBYTE hi_style, UBYTE opacity_pct);
void intuition_set_magicmenu_active(BOOL active);
void intuition_set_bar_tray_cb(LONG (*draw_fn)(struct Screen *scr, struct RastPort *rp, LONG bh),
                               BOOL (*click_fn)(LONG mx, LONG my, BOOL dbl));
void intuition_set_screen_blanked(BOOL blanked);
BOOL intuition_is_screen_blanked(void);
void intuition_set_pointer_hidden(BOOL hidden);
ULONG intuition_idle_ms(void);
void intuition_reset_idle(void);
void intuition_run_modal_window(struct Window *win);
void intuition_resize_screen(ULONG w, ULONG h, ULONG mode_id);
BOOL intuition_has_userport_windows(void);
void intuition_set_scroll(struct Window *win, LONG content_w, LONG content_h, LONG scroll_x, LONG scroll_y);
typedef BOOL (*intuition_scr_input_cb_t)(struct Screen *front_scr, ULONG ev_type, LONG x, LONG y, ULONG code, ULONG qual);
void intuition_set_custom_screen_input_cb(intuition_scr_input_cb_t cb);

/* 13 Selectable System Theme Presets */
#define THEME_WB13        0
#define THEME_WB20        1
#define THEME_WB31        2
#define THEME_WB4         3
#define THEME_MAC7        4
#define THEME_MAC_AQUA    5
#define THEME_MAC_CURRENT 6
#define THEME_WIN95       7
#define THEME_WINXP       8
#define THEME_WIN11       9
#define THEME_BEOS        10
#define THEME_NEXT        11
#define THEME_GEM         12
#define THEME_COUNT       13

/* Window Chrome / Titlebar Layouts */
#define CHROME_AMIGA      0  /* Left close, right depth/zoom/iconify */
#define CHROME_WB4        1  /* Amiga layout with glossy sapphire titlebar */
#define CHROME_MAC7       2  /* 6 horizontal pinstripes, left square close, double frame */
#define CHROME_MAC_AQUA   3  /* Glossy pinstripe bar, left Red/Yellow/Green gel lights */
#define CHROME_MAC_CUR    4  /* Flat-light modern macOS, matte traffic lights */
#define CHROME_WIN95      5  /* Navy bar, right beveled _ [] X, 2px 3D silver frame */
#define CHROME_WINXP      6  /* Luna blue gradient bar, red X close button */
#define CHROME_WIN11      7  /* Fluent light chrome, hairline border, flat _ [] X */
#define CHROME_BEOS       8  /* Yellow left-aligned partial-width tab titlebar */
#define CHROME_NEXT       9  /* Pure black centered bar, left mini & right close squares */
#define CHROME_GEM        10 /* Double black frame, dotted titlebar, square corner boxes */

/* Unified live Intuition/ReAction visual theme (host + ROM portable) */
typedef struct rx_theme {
    int   style;          /* 0=Classic 3.1, 1=Bevel 3.2, 2=Modern Flat */
    UWORD bevel;          /* 0=Thin, 1=Thick, 2=Standard */
    UWORD glyph;          /* 0=Standard, 1=Simple */
    UWORD spacing;        /* 0..8 extra layout padding/gap px */
    BOOL  title_gradient; /* vertical gradient on titlebars/menus/headers */
    BOOL  prop_3d;        /* 3D beveled scroll/slider knobs with grip lines */
    BOOL  label_3d;       /* subtle embossed highlight on labels */
    BOOL  look_3d;        /* 3D beveled widgets vs crisp flat */
    BOOL  simple_refresh; /* simple refresh preference flag */
    BOOL  wb_borderless;  /* borderless desktop/drawer icons */
    int   win_pattern;    /* WBPattern Windows pattern ID (0..4) */
    ULONG pat_c0;         /* harmonized pattern primary ARGB */
    ULONG pat_c1;         /* harmonized pattern secondary ARGB */
    ULONG palette[8];     /* active 8-pen ARGB palette */
    /* Extended 13-theme engine fields */
    int   theme_id;       /* THEME_* (0..12) */
    UBYTE chrome_style;   /* CHROME_* */
    UBYTE button_style;   /* 0=bevel, 1=flat, 2=aqua, 3=fluent, 4=win95, 5=winxp, 6=beos, 7=next, 8=gem */
    UBYTE has_ext_colors; /* TRUE when preset colors are populated */
    UBYTE _pad_ext;
    ULONG title_active_top;
    ULONG title_active_bot;
    ULONG title_inactive;
    ULONG title_text_active;
    ULONG title_text_inactive;
    ULONG menu_bg;
    ULONG menu_fg;
    ULONG menu_hi_bg;
    ULONG menu_hi_fg;
    ULONG desktop_bg;
    ULONG desktop_pat_c1;
    int   desktop_pattern;
    char  name[24];
} rx_theme_t;

void rx_set_theme(const rx_theme_t *theme);
void rx_get_theme(rx_theme_t *out);
void intuition_theme_bevel_colors(ULONG base_argb, ULONG *out_shine, ULONG *out_shadow);
void intuition_draw_window_bg(struct Window *win, struct RastPort *rp);
ULONG intuition_theme_text_argb(const struct RastPort *rp);
ULONG intuition_theme_accent_argb(const struct RastPort *rp);

/* 13-theme engine API (m68k_kernel/gui/theme_engine.c) */
int         theme_count(void);
const char *theme_get_name(int id);
const char *theme_get_slug(int id);
int         theme_find_by_name(const char *name);
BOOL        theme_build_preset(int id, rx_theme_t *out);
int         theme_get_active_id(void);
void        theme_set_active_id(int id);
BOOL        theme_draw_window_chrome(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h,
                                     LONG th_px, LONG bl, LONG br, LONG bb, BOOL act,
                                     const char *title, ULONG flags);
void        theme_draw_preview(struct RastPort *rp, LONG px, LONG py, LONG pw, LONG ph, int theme_id);

#endif
