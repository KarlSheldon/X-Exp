#ifndef LIBRARIES_MUI_CLEAN_H
#define LIBRARIES_MUI_CLEAN_H

/* Clean-room MUI 3.8 / MUI 5 (muimaster.library v20.68060) public ABI & internal API.
 * Strictly portable C11 (GCC m68k freestanding + host Linux Clang/GCC + Windows MSVC). */

#include "wb_port.h"
#include "utility/tagitem.h"
#include "utility/hooks.h"
#include "intuition/classusr.h"
#include "intuition/intuition.h"
#include "graphics/gfx.h"
#include "graphics/rastport.h"
#include "graphics/text.h"
#include "libraries/iffparse.h"

#define MUIMASTER_NAME    "muimaster.library"
#define MUIMASTER_VMIN    20
#define MUIMASTER_VLATEST 20
#define MUI_MAXMAX        10000

/* Error codes */
#define MUIE_OK                  0
#define MUIE_OutOfMemory         1
#define MUIE_OutOfGfxMemory      2
#define MUIE_InvalidWindowObject 3
#define MUIE_MissingLibrary      4
#define MUIE_NoARexx             5
#define MUIE_SingleTask          6

/* MUI_MakeObject types */
#define MUIO_Label          1
#define MUIO_Button         2
#define MUIO_Checkmark      3
#define MUIO_Cycle          4
#define MUIO_Radio          5
#define MUIO_Slider         6
#define MUIO_String         7
#define MUIO_PopButton      8
#define MUIO_HSpace         9
#define MUIO_VSpace        10
#define MUIO_HBar          11
#define MUIO_VBar          12
#define MUIO_MenustripNM   13
#define MUIO_Menuitem      14
#define MUIO_BarTitle      15
#define MUIO_NumericButton 16

#define MUIO_Menuitem_CopyStrings (1U << 30)
#define MUIO_Label_SingleFrame    (1U << 8)
#define MUIO_Label_DoubleFrame    (1U << 9)
#define MUIO_Label_LeftAligned    (1U << 10)
#define MUIO_Label_Centered       (1U << 11)
#define MUIO_Label_FreeVert       (1U << 12)
#define MUIO_Label_Tiny           (1U << 13)
#define MUIO_Label_DontCopy       (1U << 14)
#define MUIO_MenustripNM_CommandKeyCheck (1U << 0)

/* Standard MUI Images & Backgrounds */
#define MUII_WindowBack         0
#define MUII_RequesterBack      1
#define MUII_ButtonBack         2
#define MUII_ListBack           3
#define MUII_TextBack           4
#define MUII_PropBack           5
#define MUII_PopupBack          6
#define MUII_SelectedBack       7
#define MUII_ListCursor         8
#define MUII_ListSelect         9
#define MUII_ListSelCur        10
#define MUII_ArrowUp           11
#define MUII_ArrowDown         12
#define MUII_ArrowLeft         13
#define MUII_ArrowRight        14
#define MUII_CheckMark         15
#define MUII_RadioButton       16
#define MUII_Cycle             17
#define MUII_PopUp             18
#define MUII_PopFile           19
#define MUII_PopDrawer         20
#define MUII_PropKnob          21
#define MUII_Drawer            22
#define MUII_HardDisk          23
#define MUII_Disk              24
#define MUII_Chip              25
#define MUII_Volume            26
#define MUII_RegisterBack      27
#define MUII_Network           28
#define MUII_Assign            29
#define MUII_TapePlay          30
#define MUII_TapePlayBack      31
#define MUII_TapePause         32
#define MUII_TapeStop          33
#define MUII_TapeRecord        34
#define MUII_GroupBack         35
#define MUII_SliderBack        36
#define MUII_SliderKnob        37
#define MUII_TapeUp            38
#define MUII_TapeDown          39
#define MUII_PageBack          40
#define MUII_ReadListBack      41
#define MUII_PopFont           42
#define MUII_ImageButtonBack   43
#define MUII_ImageSelectedBack 44
#define MUII_GaugeFull         45
#define MUII_GaugeEmpty        46
#define MUII_Menudisplay       47
#define MUII_PullOpen          48
#define MUII_StringBack        49
#define MUII_StringActiveBack  50
#define MUII_ListTitle         51
#define MUII_GroupTitle        52
#define MUII_RegisterTitle     53
#define MUII_Close             54
#define MUII_Count             55
#define MUII_BACKGROUND       128
#define MUII_SHADOW           129
#define MUII_SHINE            130
#define MUII_FILL             131
#define MUII_SHADOWBACK       132
#define MUII_SHADOWFILL       133
#define MUII_SHADOWSHINE      134
#define MUII_FILLBACK         135
#define MUII_FILLSHINE        136
#define MUII_SHINEBACK        137
#define MUII_FILLBACK2        138
#define MUII_HSHINEBACK       139
#define MUII_HSHADOWBACK      140
#define MUII_HSHINESHINE      141
#define MUII_HSHADOWSHADOW    142
#define MUII_MARKSHINE        143
#define MUII_MARKHALFSHINE    144
#define MUII_MARKBACKGROUND   145
#define MUII_BARBLOCK         146
#define MUII_BARDETAIL        147
#define MUII_LASTPAT          147

/* Pens */
#define MPEN_SHINE      0
#define MPEN_HALFSHINE  1
#define MPEN_BACKGROUND 2
#define MPEN_HALFSHADOW 3
#define MPEN_SHADOW     4
#define MPEN_TEXT       5
#define MPEN_FILL       6
#define MPEN_MARK       7
#define MPEN_MARKTEXT   8
#define MPEN_COUNT      9

/* Special Notification & Application values */
#define MUIV_TriggerValue    0x49893131U
#define MUIV_NotTriggerValue 0x49893133U
#define MUIV_EveryTime       0x49893131U

#define MUIV_Notify_Self               1U
#define MUIV_Notify_Window             2U
#define MUIV_Notify_Application        3U
#define MUIV_Notify_Parent             4U
#define MUIV_Notify_ParentParent       5U
#define MUIV_Notify_ParentParentParent 6U

#define MUIV_Application_Save_ENV     ((STRPTR)0)
#define MUIV_Application_Save_ENVARC  ((STRPTR)(~(uintptr_t)0))
#define MUIV_Application_Load_ENV     ((STRPTR)0)
#define MUIV_Application_Load_ENVARC  ((STRPTR)(~(uintptr_t)0))
#define MUIV_Application_ReturnID_Quit ((ULONG)-1)

#define MUICFG_PublicScreen 36U

/* Frames */
#define MUIV_Frame_None            0
#define MUIV_Frame_Button          1
#define MUIV_Frame_ImageButton     2
#define MUIV_Frame_Text            3
#define MUIV_Frame_String          4
#define MUIV_Frame_ReadList        5
#define MUIV_Frame_InputList       6
#define MUIV_Frame_Prop            7
#define MUIV_Frame_Gauge           8
#define MUIV_Frame_Group           9
#define MUIV_Frame_PopUp          10
#define MUIV_Frame_Virtual        11
#define MUIV_Frame_Slider         12
#define MUIV_Frame_SliderKnob     13
#define MUIV_Frame_GaugeInner     14
#define MUIV_Frame_Menudisplay    15
#define MUIV_Frame_MenudisplayMenu 16
#define MUIV_Frame_PropKnob       17
#define MUIV_Frame_Window         18
#define MUIV_Frame_Requester      19
#define MUIV_Frame_Page           20
#define MUIV_Frame_Register       21
#define MUIV_Frame_GroupTitle     22
#define MUIV_Frame_RegisterTitle  23
#define MUIV_Frame_Count          24

/* Input modes & Fonts */
#define MUIV_InputMode_None      0
#define MUIV_InputMode_RelVerify 1
#define MUIV_InputMode_Immediate 2
#define MUIV_InputMode_Toggle    3

#define MUIV_Font_Inherit  0
#define MUIV_Font_Normal  -1
#define MUIV_Font_List    -2
#define MUIV_Font_Tiny    -3
#define MUIV_Font_Fixed   -4
#define MUIV_Font_Title   -5
#define MUIV_Font_Big     -6
#define MUIV_Font_Button  -7
#define MUIV_Font_Slider  -8
#define MUIV_Font_Gauge   -9
#define MUIV_Font_Menu   -10
#define MUIV_Font_Tab    -11
#define MUIV_Font_Bubble -12
#define MUIV_Font_Huge   -13

/* Layout msg */
#define MUILM_MINMAX   1U
#define MUILM_LAYOUT   2U
#define MUILM_UNKNOWN (-1)

/* Flags */
#define MADF_DRAWOBJECT (1U << 0)
#define MADF_DRAWUPDATE (1U << 1)

#define MUIMRI_RECTFILL    (1U << 0)
#define MUIMRI_TRUECOLOR   (1U << 1)
#define MUIMRI_THINFRAMES  (1U << 2)
#define MUIMRI_REFRESHMODE (1U << 3)
#define MUIMRI_PLANAR      (1U << 4)

/* Keys */
enum {
    MUIKEY_RELEASE = -2,
    MUIKEY_NONE    = -1,
    MUIKEY_PRESS = 0,
    MUIKEY_TOGGLE,
    MUIKEY_UP,
    MUIKEY_DOWN,
    MUIKEY_PAGEUP,
    MUIKEY_PAGEDOWN,
    MUIKEY_TOP,
    MUIKEY_BOTTOM,
    MUIKEY_LEFT,
    MUIKEY_RIGHT,
    MUIKEY_WORDLEFT,
    MUIKEY_WORDRIGHT,
    MUIKEY_LINESTART,
    MUIKEY_LINEEND,
    MUIKEY_GADGET_NEXT,
    MUIKEY_GADGET_PREV,
    MUIKEY_GADGET_OFF,
    MUIKEY_WINDOW_CLOSE,
    MUIKEY_WINDOW_NEXT,
    MUIKEY_WINDOW_PREV,
    MUIKEY_HELP,
    MUIKEY_POPUP,
    MUIKEY_CUT,
    MUIKEY_COPY,
    MUIKEY_PASTE,
    MUIKEY_UNDO,
    MUIKEY_REDO,
    MUIKEY_DELETE,
    MUIKEY_BACKSPACE,
    MUIKEY_ICONIFY
};

/* Binary ABI Structures (32-bit exact on m68k, pointer-safe on 64-bit host) */
struct MUI_PenSpec { char buf[32]; };
struct MUI_RGBcolor { ULONG red, green, blue; };

struct MUI_Command {
    CONST_STRPTR mc_Name;
    CONST_STRPTR mc_Template;
    LONG         mc_Parameters;
    struct Hook *mc_Hook;
    LONG         mc_Reserved[5];
};
#define MC_TEMPLATE_ID ((CONST_STRPTR)(~(uintptr_t)0))

struct MUI_Palette_Entry {
    LONG  mpe_ID;
    ULONG mpe_Red, mpe_Green, mpe_Blue;
    LONG  mpe_Group;
};

struct MUI_InputHandlerNode {
    struct MinNode ihn_Node;
    APTR           ihn_Object;
    ULONG          ihn_Signals;
    ULONG          ihn_Method;
    ULONG          ihn_Flags;
};
#define MUIIHNF_TIMER (1U << 0)

struct MUI_EventHandlerNode {
    struct MinNode ehn_Node;
    BYTE           ehn_Priority;
    UBYTE          ehn_Flags;
    APTR           ehn_Object;
    struct IClass *ehn_Class;
    ULONG          ehn_Events;
};
#define MUI_EHF_ALWAYSKEYS (1U << 0)
#define MUI_EHF_GUIMODE    (1U << 1)
#define MUI_EventHandlerRC_Eat (1U << 0)

struct MUI_List_TestPos_Result {
    LONG entry;
    WORD column;
    WORD flags;
    WORD xoffset;
    WORD yoffset;
};

struct MUI_GlobalInfo {
    IPTR priv0;
    APTR mgi_ApplicationObject;
};

struct MUI_NotifyData {
    struct MUI_GlobalInfo *mnd_GlobalInfo;
    ULONG                  mnd_UserData;
    ULONG                  mnd_ObjectID;
    IPTR                   priv1; /* notify rule list */
    IPTR                   priv2; /* help/node/misc ptr */
    IPTR                   priv3; /* parent object */
    IPTR                   priv4; /* flags / notify depth */
};

struct MUI_MinMax {
    WORD MinWidth;
    WORD MinHeight;
    WORD MaxWidth;
    WORD MaxHeight;
    WORD DefWidth;
    WORD DefHeight;
};

struct MUI_LayoutMsg {
    ULONG             lm_Type;
    struct MinList   *lm_Children;
    struct MUI_MinMax lm_MinMax;
    struct {
        LONG  Width;
        LONG  Height;
        ULONG priv5;
        ULONG priv6;
    } lm_Layout;
};

struct MUI_RenderInfo {
    APTR             mri_WindowObject;
    struct Screen   *mri_Screen;
    struct DrawInfo *mri_DrawInfo;
    UWORD           *mri_Pens;
    struct Window   *mri_Window;
    struct RastPort *mri_RastPort;
    ULONG            mri_Flags;
};

struct MUI_AreaData {
    struct MUI_RenderInfo *mad_RenderInfo;
    IPTR                   priv7; /* area priv struct */
    struct TextFont       *mad_Font;
    struct MUI_MinMax      mad_MinMax;
    struct IBox            mad_Box;
    BYTE                   mad_addleft;
    BYTE                   mad_addtop;
    BYTE                   mad_subwidth;
    BYTE                   mad_subheight;
    ULONG                  mad_Flags;
};

struct MUI_CustomClass {
    APTR            mcc_UserData;
    struct Library *mcc_UtilityBase;
    struct Library *mcc_DOSBase;
    struct Library *mcc_GfxBase;
    struct Library *mcc_IntuitionBase;
    struct IClass  *mcc_Super;
    struct IClass  *mcc_Class;
};

struct MUI_DragImage {
    struct BitMap *bm;
    WORD  width, height, touchx, touchy;
    ULONG flags;
    UBYTE *mask;
};

#ifdef __m68k__
_Static_assert(sizeof(struct MUI_NotifyData) == 28, "MUI_NotifyData ABI size mismatch");
_Static_assert(offsetof(struct MUI_AreaData, mad_Box) == 24, "MUI_AreaData.mad_Box offset mismatch");
_Static_assert(offsetof(struct MUI_AreaData, mad_Flags) == 36, "MUI_AreaData.mad_Flags offset mismatch");
_Static_assert(offsetof(struct MUI_RenderInfo, mri_RastPort) == 20, "MUI_RenderInfo.mri_RastPort offset mismatch");
_Static_assert(offsetof(struct MUI_CustomClass, mcc_Class) == 24, "MUI_CustomClass.mcc_Class offset mismatch");
#endif

/* Class IDs */
#define MUIC_Notify           "Notify.mui"
#define MUIC_Family           "Family.mui"
#define MUIC_Menustrip        "Menustrip.mui"
#define MUIC_Menu             "Menu.mui"
#define MUIC_Menuitem         "Menuitem.mui"
#define MUIC_Popmenu          "Popmenu.mui"
#define MUIC_Application      "Application.mui"
#define MUIC_Window           "Window.mui"
#define MUIC_Aboutmui         "Aboutmui.mui"
#define MUIC_Area             "Area.mui"
#define MUIC_Dtpic            "Dtpic.mui"
#define MUIC_Rectangle        "Rectangle.mui"
#define MUIC_Balance          "Balance.mui"
#define MUIC_Image            "Image.mui"
#define MUIC_Menubar          "Menubar.mui"
#define MUIC_Bitmap           "Bitmap.mui"
#define MUIC_Bodychunk        "Bodychunk.mui"
#define MUIC_Text             "Text.mui"
#define MUIC_Gadget           "Gadget.mui"
#define MUIC_String           "String.mui"
#define MUIC_Boopsi           "Boopsi.mui"
#define MUIC_Prop             "Prop.mui"
#define MUIC_Gauge            "Gauge.mui"
#define MUIC_Scale            "Scale.mui"
#define MUIC_Colorfield       "Colorfield.mui"
#define MUIC_Numeric          "Numeric.mui"
#define MUIC_Knob             "Knob.mui"
#define MUIC_Levelmeter       "Levelmeter.mui"
#define MUIC_Numericbutton    "Numericbutton.mui"
#define MUIC_Slider           "Slider.mui"
#define MUIC_Framedisplay     "Framedisplay.mui"
#define MUIC_Imagedisplay     "Imagedisplay.mui"
#define MUIC_Frimagedisplay   "Frimagedisplay.mui"
#define MUIC_Popimage         "Popimage.mui"
#define MUIC_Popframe         "Popframe.mui"
#define MUIC_Popfrimage       "Popfrimage.mui"
#define MUIC_Pendisplay       "Pendisplay.mui"
#define MUIC_Poppen           "Poppen.mui"
#define MUIC_Fontdisplay      "Fontdisplay.mui"
#define MUIC_Group            "Group.mui"
#define MUIC_List             "List.mui"
#define MUIC_Floattext        "Floattext.mui"
#define MUIC_Volumelist       "Volumelist.mui"
#define MUIC_Scrmodelist      "Scrmodelist.mui"
#define MUIC_Dirlist          "Dirlist.mui"
#define MUIC_Selectgroup      "Selectgroup.mui"
#define MUIC_Argstring        "Argstring.mui"
#define MUIC_Menudisplay      "Menudisplay.mui"
#define MUIC_Mccprefs         "Mccprefs.mui"
#define MUIC_Register         "Register.mui"
#define MUIC_Penadjust        "Penadjust.mui"
#define MUIC_Settingsgroup    "Settingsgroup.mui"
#define MUIC_Settings         "Settings.mui"
#define MUIC_Frameadjust      "Frameadjust.mui"
#define MUIC_Imageadjust      "Imageadjust.mui"
#define MUIC_Backgroundadjust "Backgroundadjust.mui"
#define MUIC_Virtgroup        "Virtgroup.mui"
#define MUIC_Scrollgroup      "Scrollgroup.mui"
#define MUIC_Scrollbar        "Scrollbar.mui"
#define MUIC_Listview         "Listview.mui"
#define MUIC_Radio            "Radio.mui"
#define MUIC_Cycle            "Cycle.mui"
#define MUIC_Palette          "Palette.mui"
#define MUIC_Popstring        "Popstring.mui"
#define MUIC_Pubscreenadjust  "Pubscreenadjust.mui"
#define MUIC_Pubscreenpanel   "Pubscreenpanel.mui"
#define MUIC_Pubscreenlist    "Pubscreenlist.mui"
#define MUIC_Popobject        "Popobject.mui"
#define MUIC_Poplist          "Poplist.mui"
#define MUIC_Popscreen        "Popscreen.mui"
#define MUIC_Popasl           "Popasl.mui"
#define MUIC_Semaphore        "Semaphore.mui"
#define MUIC_Applist          "Applist.mui"
#define MUIC_Cclist           "Cclist.mui"
#define MUIC_Dataspace        "Dataspace.mui"
#define MUIC_Configdata       "Configdata.mui"
#define MUIC_Screenspace      "Screenspace.mui"
#define MUIC_Imagespace       "Imagespace.mui"
#define MUIC_Rootgrp          "Rootgrp.mui"
#define MUIC_Audiocontrols    "Audiocontrols.mui"
#define MUIC_Audiomixer       "Audiomixer.mui"
#define MUIC_Panel            "Panel.mui"
#define MUIC_Filepanel        "Filepanel.mui"
#define MUIC_Fontpanel        "Fontpanel.mui"
#define MUIC_Screenmodepanel  "Screenmodepanel.mui"
#define MUIC_Keyadjust        "Keyadjust.mui"
#define MUIC_Imagebrowser     "Imagebrowser.mui"
#define MUIC_Colorring        "Colorring.mui"
#define MUIC_Coloradjust      "Coloradjust.mui"
#define MUIC_Process          "Process.mui"
#define MUIC_Pubscreen        "Pubscreen.mui"
#define MUIC_Aboutpage        "Aboutpage.mui"
#define MUIC_Title            "Title.mui"
#define MUIC_Pixmap           "Pixmap.mui"
#define MUIC_Winborder        "Winborder.mui"
#define MUIC_Datamap          "Datamap.mui"
#define MUIC_Slave            "Slave.mui"
#define MUIC_Objectmap        "Objectmap.mui"
#define MUIC_Textdata         "Textdata.mui"

/* Built-in MCC IDs */
#define MUIC_BetterString    "BetterString.mcc"
#define MUIC_NList           "NList.mcc"
#define MUIC_NListview       "NListview.mcc"
#define MUIC_NFloattext      "NFloattext.mcc"
#define MUIC_NBalance        "NBalance.mcc"
#define MUIC_TextEditor      "TextEditor.mcc"
#define MUIC_Busy            "Busy.mcc"
#define MUIC_Lamp            "Lamp.mcc"
#define MUIC_Urltext         "Urltext.mcc"
#define MUIC_Hyperlink       "Hyperlink.mcc"
#define MUIC_TheButton       "TheButton.mcc"
#define MUIC_TheBar          "TheBar.mcc"
#define MUIC_TheBarVirt      "TheBarVirt.mcc"
#define MUIC_Aboutbox        "Aboutbox.mcc"
#define MUIC_Textinput       "Textinput.mcc"
#define MUIC_Textinputscroll "Textinputscroll.mcc"

/* Notify methods & attrs */
#define MUIM_CallHook       0x8042b96bU
#define MUIM_Export         0x80420f1cU
#define MUIM_FindObject     0x8042038fU
#define MUIM_FindUData      0x8042c196U
#define MUIM_GetConfigItem  0x80423edbU
#define MUIM_GetUData       0x8042ed0cU
#define MUIM_Import         0x8042d012U
#define MUIM_KillNotify     0x8042d240U
#define MUIM_KillNotifyObj  0x8042b145U
#define MUIM_MultiSet       0x8042d356U
#define MUIM_NoNotifySet    0x8042216fU
#define MUIM_Notify         0x8042c9cbU
#define MUIM_Set            0x8042549aU
#define MUIM_SetAsString    0x80422590U
#define MUIM_SetUData       0x8042c920U
#define MUIM_SetUDataOnce   0x8042ca19U
#define MUIM_WriteLong      0x80428d86U
#define MUIM_WriteString    0x80424bf4U

#define MUIA_ApplicationObject 0x8042d3eeU
#define MUIA_AppMessage        0x80421955U
#define MUIA_HelpLine          0x8042a825U
#define MUIA_HelpNode          0x80420b85U
#define MUIA_NoNotify          0x804237f9U
#define MUIA_NoNotifyMethod    0x80420a74U
#define MUIA_ObjectID          0x8042d76eU
#define MUIA_Parent            0x8042e35fU
#define MUIA_Revision          0x80427eaaU
#define MUIA_UserData          0x80420313U
#define MUIA_Version           0x80422301U

/* Family / Menu */
#define MUIM_Family_AddHead    0x8042e200U
#define MUIM_Family_AddTail    0x8042d752U
#define MUIM_Family_GetChild   0x8042c556U
#define MUIM_Family_Insert     0x80424d34U
#define MUIM_Family_Remove     0x8042f8a9U
#define MUIM_Family_Sort       0x80421c49U
#define MUIM_Family_Transfer   0x8042c14aU
#define MUIA_Family_Child      0x8042c696U
#define MUIA_Family_ChildCount 0x8042b25aU
#define MUIA_Family_List       0x80424b9eU

#define MUIM_Menustrip_InitChange 0x8042dcd9U
#define MUIM_Menustrip_ExitChange 0x8042ce4dU
#define MUIM_Menustrip_Popup      0x80420e76U
#define MUIA_Menustrip_Enabled    0x8042815bU
#define MUIA_Menu_Enabled         0x8042ed48U
#define MUIA_Menu_Title           0x8042a0e3U
#define MUIA_Menuitem_Checked     0x8042562aU
#define MUIA_Menuitem_Checkit     0x80425aceU
#define MUIA_Menuitem_CopyStrings 0x8042dc1bU
#define MUIA_Menuitem_Enabled     0x8042ae0fU
#define MUIA_Menuitem_Exclude     0x80420bc6U
#define MUIA_Menuitem_Menuitem    0x80424b21U
#define MUIA_Menuitem_Shortcut    0x80422030U
#define MUIA_Menuitem_Title       0x804218beU
#define MUIA_Menuitem_Toggle      0x80424d5cU
#define MUIA_Menuitem_Trigger     0x80426f32U

/* Application */
#define MUIM_Application_AboutMUI         0x8042d21dU
#define MUIM_Application_AddInputHandler  0x8042f099U
#define MUIM_Application_CheckRefresh     0x80424d68U
#define MUIM_Application_Execute          0x804253f3U
#define MUIM_Application_GetMenuCheck     0x8042c0a7U
#define MUIM_Application_GetMenuState     0x8042a58fU
#define MUIM_Application_Input            0x8042d0f5U
#define MUIM_Application_InputBuffered    0x80427e59U
#define MUIM_Application_Load             0x8042f90dU
#define MUIM_Application_NewInput         0x80423ba6U
#define MUIM_Application_OpenConfigWindow 0x804299baU
#define MUIM_Application_PushMethod       0x80429ef8U
#define MUIM_Application_RemInputHandler  0x8042e7afU
#define MUIM_Application_ReturnID         0x804276efU
#define MUIM_Application_Run              0x90420103U
#define MUIM_Application_Save             0x804227efU
#define MUIM_Application_SetMenuCheck     0x8042a707U
#define MUIM_Application_SetMenuState     0x80428befU
#define MUIM_Application_ShowHelp         0x80426479U
#define MUIM_Application_UnpushMethod     0x804211ddU

#define MUIA_Application_Active           0x804260abU
#define MUIA_Application_Author           0x80424842U
#define MUIA_Application_Base             0x8042e07aU
#define MUIA_Application_Broker           0x8042dbceU
#define MUIA_Application_BrokerHook       0x80428f4bU
#define MUIA_Application_BrokerPort       0x8042e0adU
#define MUIA_Application_BrokerPri        0x8042c8d0U
#define MUIA_Application_Commands         0x80428648U
#define MUIA_Application_Copyright        0x8042ef4dU
#define MUIA_Application_Description      0x80421fc6U
#define MUIA_Application_ForceQuit        0x804257dfU
#define MUIA_Application_HelpFile         0x804293f4U
#define MUIA_Application_Iconified        0x8042a07fU
#define MUIA_Application_IconifyTitle     0x80422cb8U
#define MUIA_Application_MenuAction       0x80428961U
#define MUIA_Application_Menustrip        0x804252d9U
#define MUIA_Application_RexxHook         0x80427c42U
#define MUIA_Application_RexxMsg          0x8042fd88U
#define MUIA_Application_RexxString       0x8042d711U
#define MUIA_Application_SingleTask       0x8042a2c8U
#define MUIA_Application_Sleep            0x80425711U
#define MUIA_Application_Title            0x804281b8U
#define MUIA_Application_UseCommodities   0x80425ee5U
#define MUIA_Application_UseRexx          0x80422387U
#define MUIA_Application_Version          0x8042b33fU
#define MUIA_Application_Window           0x8042bfe0U
#define MUIA_Application_WindowList       0x80429abeU

/* Window */
#define MUIM_Window_AddEventHandler 0x804203b7U
#define MUIM_Window_Cleanup         0x8042ab26U
#define MUIM_Window_RemEventHandler 0x8042679eU
#define MUIM_Window_ScreenToBack    0x8042913dU
#define MUIM_Window_ScreenToFront   0x804227a4U
#define MUIM_Window_SetCycleChain   0x80426510U
#define MUIM_Window_Setup           0x8042c34cU
#define MUIM_Window_Snapshot        0x8042945eU
#define MUIM_Window_ToBack          0x8042152eU
#define MUIM_Window_ToFront         0x8042554fU

#define MUIA_Window_Activate        0x80428d2fU
#define MUIA_Window_ActiveObject    0x80427925U
#define MUIA_Window_AppWindow       0x804280cfU
#define MUIA_Window_Backdrop        0x8042c0bbU
#define MUIA_Window_Borderless      0x80429b79U
#define MUIA_Window_CloseGadget     0x8042a110U
#define MUIA_Window_CloseRequest    0x8042e86eU
#define MUIA_Window_DefaultObject   0x804294d7U
#define MUIA_Window_DepthGadget     0x80421923U
#define MUIA_Window_DragBar         0x8042045dU
#define MUIA_Window_DrawInfo        0x80423726U
#define MUIA_Window_Height          0x80425846U
#define MUIA_Window_ID              0x804201bdU
#define MUIA_Window_InputEvent      0x804247d8U
#define MUIA_Window_LeftEdge        0x80426c65U
#define MUIA_Window_MenuAction      0x80427521U
#define MUIA_Window_Menustrip       0x8042855eU
#define MUIA_Window_MouseObject     0x8042bf9bU
#define MUIA_Window_NoMenus         0x80429df5U
#define MUIA_Window_Open            0x80428aa0U
#define MUIA_Window_PublicScreen    0x804278e4U
#define MUIA_Window_RefWindow       0x804201f4U
#define MUIA_Window_RootObject      0x8042cba5U
#define MUIA_Window_Screen          0x8042df4fU
#define MUIA_Window_ScreenTitle     0x804234b0U
#define MUIA_Window_SizeGadget      0x8042e33dU
#define MUIA_Window_Sleep           0x8042e7dbU
#define MUIA_Window_Title           0x8042ad3dU
#define MUIA_Window_TopEdge         0x80427c66U
#define MUIA_Window_Width           0x8042dcaeU
#define MUIA_Window_Window          0x80426a42U
#define MUIA_Window_WindowMenu      0x8042F101U
#define MUIA_Window_ToolbarTop      0x8042F102U
#define MUIA_Window_ToolbarBottom   0x8042F103U
#define MUIA_Window_ToolbarLeft     0x8042F104U
#define MUIA_Window_ToolbarRight    0x8042F105U
#define MUIV_Window_ActiveObject_Next (-1)
#define MUIV_Window_ActiveObject_Prev (-2)
#define MUIV_Window_LeftEdge_Centered (-1)
#define MUIV_Window_TopEdge_Centered  (-1)
#define MUIA_Aboutmui_Application     0x80422523U

/* Area */
#define MUIM_AskMinMax        0x80423874U
#define MUIM_Cleanup          0x8042d985U
#define MUIM_ContextMenuBuild 0x80429d2eU
#define MUIM_ContextMenuChoice 0x80420f0eU
#define MUIM_CreateShortHelp  0x80428e93U
#define MUIM_DeleteShortHelp  0x8042d35aU
#define MUIM_DragBegin        0x8042c03aU
#define MUIM_DragDrop         0x8042c555U
#define MUIM_DragFinish       0x804251f0U
#define MUIM_DragQuery        0x80420261U
#define MUIM_DragReport       0x8042edadU
#define MUIM_Draw             0x80426f3fU
#define MUIM_DrawBackground   0x804238caU
#define MUIM_GoActive         0x8042491aU
#define MUIM_GoInactive       0x80422c0cU
#define MUIM_HandleEvent      0x80426d66U
#define MUIM_HandleInput      0x80422a1aU
#define MUIM_Hide             0x8042f20fU
#define MUIM_Layout           0x8042845bU
#define MUIM_Relayout         0x8042b381U
#define MUIM_Setup            0x80428354U
#define MUIM_Show             0x8042cc84U
#define MUIM_Text             0x8042ee70U
#define MUIM_TextDim          0x80422ad7U

#define MUIA_Background       0x8042545bU
#define MUIA_BottomEdge       0x8042e552U
#define MUIA_ContextMenu      0x8042b704U
#define MUIA_ContextMenuTrigger 0x8042a2c1U
#define MUIA_ControlChar      0x8042120bU
#define MUIA_CycleChain       0x80421ce7U
#define MUIA_Disabled         0x80423661U
#define MUIA_Draggable        0x80420b6eU
#define MUIA_Dropable         0x8042fbceU
#define MUIA_FillArea         0x804294a3U
#define MUIA_FixHeight        0x8042a92bU
#define MUIA_FixHeightTxt     0x804276f2U
#define MUIA_FixWidth         0x8042a3f1U
#define MUIA_FixWidthTxt      0x8042d044U
#define MUIA_Font             0x8042be50U
#define MUIA_Frame            0x8042ac64U
#define MUIA_FrameTitle       0x8042d1c7U
#define MUIA_FrameVisible     0x80426498U
#define MUIA_Height           0x80423237U
#define MUIA_HorizWeight      0x80426db9U
#define MUIA_InnerBottom      0x8042f2c0U
#define MUIA_InnerLeft        0x804228f8U
#define MUIA_InnerRight       0x804297ffU
#define MUIA_InnerTop         0x80421eb6U
#define MUIA_InputMode        0x8042fb04U
#define MUIA_LeftEdge         0x8042bec6U
#define MUIA_MaxHeight        0x804293e4U
#define MUIA_MaxWidth         0x8042f112U
#define MUIA_MinHeight        0x8042c04aU
#define MUIA_MinWidth         0x80424342U
#define MUIA_Pressed          0x80423535U
#define MUIA_RightEdge        0x8042ba82U
#define MUIA_Selected         0x8042654bU
#define MUIA_ShortHelp        0x80428fe3U
#define MUIA_ShowMe           0x80429ba8U
#define MUIA_ShowSelState     0x8042caacU
#define MUIA_Timer            0x80426435U
#define MUIA_TopEdge          0x8042509bU
#define MUIA_VertWeight       0x804298d0U
#define MUIA_Weight           0x80421d1fU
#define MUIA_Width            0x8042b59cU
#define MUIA_Window           0x80421591U
#define MUIA_WindowObject     0x8042669eU

/* Group */
#define MUIM_Group_AddHead    0x8042e200U
#define MUIM_Group_AddTail    0x8042d752U
#define MUIM_Group_ExitChange 0x8042d1ccU
#define MUIM_Group_ExitChange2 0x8042e541U
#define MUIM_Group_InitChange 0x80420887U
#define MUIM_Group_MoveMember 0x8042ff4eU
#define MUIM_Group_Remove     0x8042f8a9U
#define MUIM_Group_Sort       0x80427417U

#define MUIA_Group_ActivePage   0x80424199U
#define MUIA_Group_Child        0x804226e6U
#define MUIA_Group_ChildCount   0x80420322U
#define MUIA_Group_ChildList    0x80424748U
#define MUIA_Group_Columns      0x8042f416U
#define MUIA_Group_Forward      0x80421422U
#define MUIA_Group_Horiz        0x8042536bU
#define MUIA_Group_HorizSpacing 0x8042c651U
#define MUIA_Group_LayoutHook   0x8042c3b2U
#define MUIA_Group_PageMode     0x80421a5fU
#define MUIA_Group_Rows         0x8042b68fU
#define MUIA_Group_SameHeight   0x8042037eU
#define MUIA_Group_SameSize     0x80420860U
#define MUIA_Group_SameWidth    0x8042b3ecU
#define MUIA_Group_Spacing      0x8042866dU
#define MUIA_Group_VertSpacing  0x8042e1bfU
#define MUIV_Group_ActivePage_First 0
#define MUIV_Group_ActivePage_Last  (-1)
#define MUIV_Group_ActivePage_Prev  (-2)
#define MUIV_Group_ActivePage_Next  (-3)

/* Widgets */
#define MUIA_Rectangle_BarTitle 0x80426689U
#define MUIA_Rectangle_HBar     0x8042c943U
#define MUIA_Rectangle_VBar     0x80422204U
#define MUIA_Balance_Quiet      0x80427486U

#define MUIA_Image_Spec         0x804233d5U
#define MUIA_Image_State        0x8042a3adU
#define MUIA_Image_FreeHoriz    0x8042da84U
#define MUIA_Image_FreeVert     0x8042ea28U
#define MUIA_Image_OldImage     0x80424f3dU
#define MUIA_Image_FontMatch    0x8042815dU

#define MUIA_Bitmap_Bitmap      0x804279bdU
#define MUIA_Bitmap_Height      0x80421560U
#define MUIA_Bitmap_Width       0x8042eb3aU
#define MUIA_Bitmap_SourceColors 0x80425360U
#define MUIA_Pixmap_Data        0x80429ea0U
#define MUIA_Pixmap_Format      0x8042ab14U
#define MUIA_Pixmap_Height      0x804288beU
#define MUIA_Pixmap_Width       0x8042ccb8U
#define MUIA_Dtpic_Name         0x80423d72U

#define MUIA_Text_Contents      0x8042f8dcU
#define MUIA_Text_Copy          0x80427727U
#define MUIA_Text_HiChar        0x804218ffU
#define MUIA_Text_PreParse      0x8042566dU
#define MUIA_Text_SetMax        0x80424d0aU
#define MUIA_Text_SetMin        0x80424e10U
#define MUIA_Text_SetVMax       0x80420d8bU
#define MUIA_Text_Shorten       0x80428bbdU
#define MUIA_Text_Data          0x80424838U

#define MUIA_String_Accept      0x8042e3e1U
#define MUIA_String_Acknowledge 0x8042026cU
#define MUIA_String_AdvanceOnCR 0x804226deU
#define MUIA_String_BufferPos   0x80428b6cU
#define MUIA_String_Contents    0x80428ffdU
#define MUIA_String_DisplayPos  0x8042ccbfU
#define MUIA_String_Format      0x80427484U
#define MUIA_String_Integer     0x80426e8aU
#define MUIA_String_MaxLen      0x80424984U
#define MUIA_String_Placeholder 0x8042ae65U
#define MUIA_String_Reject      0x8042179cU
#define MUIA_String_Secret      0x80428769U
#define MUIA_Gadget_Gadget      0x8042ec1aU

#define MUIA_Gauge_Current      0x8042f0ddU
#define MUIA_Gauge_Divide       0x8042d8dfU
#define MUIA_Gauge_Horiz        0x804232ddU
#define MUIA_Gauge_InfoText     0x8042bf15U
#define MUIA_Gauge_Max          0x8042bcdbU
#define MUIA_Scale_Horiz        0x8042919aU

#define MUIM_Prop_Decrease      0x80420dd1U
#define MUIM_Prop_Increase      0x8042cac0U
#define MUIA_Prop_Entries       0x8042fbdbU
#define MUIA_Prop_First         0x8042d4b2U
#define MUIA_Prop_Horiz         0x8042f4f3U
#define MUIA_Prop_Visible       0x8042fea6U

#define MUIM_Numeric_Decrease   0x804243a7U
#define MUIM_Numeric_Increase   0x80426ecdU
#define MUIM_Numeric_SetDefault 0x8042ab0aU
#define MUIM_Numeric_Stringify  0x80424891U
#define MUIA_Numeric_Default    0x804263e8U
#define MUIA_Numeric_Format     0x804263e9U
#define MUIA_Numeric_Max        0x8042d78aU
#define MUIA_Numeric_Min        0x8042e404U
#define MUIA_Numeric_Reverse    0x8042f2a0U
#define MUIA_Numeric_Value      0x8042ae3aU
#define MUIA_Slider_Horiz       0x8042fad1U
#define MUIA_Levelmeter_Label   0x80420dd5U

#define MUIA_Cycle_Active       0x80421788U
#define MUIA_Cycle_Entries      0x80420629U
#define MUIV_Cycle_Active_Next  (-1)
#define MUIV_Cycle_Active_Prev  (-2)
#define MUIA_Radio_Active       0x80429b41U
#define MUIA_Radio_Entries      0x8042b6a1U
#define MUIA_Register_Titles    0x804297ecU
#define MUIA_Selectgroup_Active 0x80421788U

#define MUIA_Colorfield_Blue    0x8042d3b0U
#define MUIA_Colorfield_Green   0x80424466U
#define MUIA_Colorfield_Pen     0x8042713aU
#define MUIA_Colorfield_Red     0x804279f6U
#define MUIA_Colorfield_RGB     0x8042677aU
#define MUIA_Coloradjust_Red    0x80420eaaU
#define MUIA_Coloradjust_Green  0x804285abU
#define MUIA_Coloradjust_Blue   0x8042b8a3U
#define MUIA_Coloradjust_RGB    0x8042f899U
#define MUIA_Pendisplay_Pen     0x8042a748U
#define MUIA_Pendisplay_Spec    0x8042a204U
#define MUIA_Pendisplay_RGBcolor 0x8042a1a9U
#define MUIA_Palette_Entries    0x8042a3d8U
#define MUIA_Palette_Names      0x8042c3a2U

#define MUIM_List_Clear         0x8042ad89U
#define MUIM_List_Exchange      0x8042468cU
#define MUIM_List_GetEntry      0x804280ecU
#define MUIM_List_Insert        0x80426c87U
#define MUIM_List_InsertSingle  0x804254d5U
#define MUIM_List_Jump          0x8042baabU
#define MUIM_List_Move          0x804253c2U
#define MUIM_List_NextSelected  0x80425f17U
#define MUIM_List_Redraw        0x80427993U
#define MUIM_List_Remove        0x8042647eU
#define MUIM_List_Select        0x804252d8U
#define MUIM_List_Sort          0x80422275U
#define MUIM_List_TestPos       0x80425f48U
#define MUIA_List_Active        0x8042391cU
#define MUIA_List_CompareHook   0x80425c14U
#define MUIA_List_ConstructHook 0x8042894fU
#define MUIA_List_DestructHook  0x804297ceU
#define MUIA_List_DisplayHook   0x8042b4d5U
#define MUIA_List_DoubleClick   0x80424635U
#define MUIA_List_Entries       0x80421654U
#define MUIA_List_First         0x804238d4U
#define MUIA_List_Format        0x80423c0aU
#define MUIA_List_Input         0x8042682dU
#define MUIA_List_MultiSelect   0x80427e08U
#define MUIA_List_Quiet         0x8042d8c7U
#define MUIA_List_SourceArray   0x8042c0a0U
#define MUIA_List_Stripes       0x8042a308U
#define MUIA_List_Title         0x80423e66U
#define MUIA_List_Visible       0x8042191fU
#define MUIA_Listview_List      0x8042bcceU
#define MUIA_Listview_Input     0x8042682dU
#define MUIA_Listview_DoubleClick 0x80424635U
#define MUIA_Listview_MultiSelect 0x80427e08U

#define MUIV_List_Active_Off      (-1)
#define MUIV_List_Insert_Top       0
#define MUIV_List_Insert_Active   (-1)
#define MUIV_List_Insert_Sorted   (-2)
#define MUIV_List_Insert_Bottom   (-3)
#define MUIV_List_Remove_First     0
#define MUIV_List_Remove_Active   (-1)
#define MUIV_List_Remove_Last     (-2)
#define MUIV_List_GetEntry_Active (-1)
#define MUIV_List_Select_Off       0
#define MUIV_List_Select_On        1
#define MUIV_List_Select_Toggle    2
#define MUIV_List_Select_Ask       3
#define MUIV_List_Select_Active   (-1)
#define MUIV_List_Select_All      (-2)
#define MUIV_List_NextSelected_Start (-1)
#define MUIV_List_NextSelected_End   (-1)
#define MUIV_List_ConstructHook_String (-1)
#define MUIV_List_DestructHook_String  (-1)
#define MUIV_List_DisplayHook_String   (-1)

#define MUIA_Floattext_Text      0x8042d16aU
#define MUIA_Floattext_Justify   0x8042dc03U
#define MUIM_Floattext_Append    0x8042a221U
#define MUIM_Dirlist_ReRead      0x80422d71U
#define MUIA_Dirlist_Directory   0x8042ea41U
#define MUIA_Dirlist_Path        0x80426176U
#define MUIA_Dirlist_NumFiles    0x8042a6f0U
#define MUIA_Dirlist_NumDrawers  0x80429cb8U
#define MUIA_Dirlist_Status      0x804240deU
#define MUIA_Dirlist_FilesOnly   0x8042896aU
#define MUIA_Dirlist_DrawersOnly 0x8042b379U
#define MUIV_Dirlist_Status_Valid 2

#define MUIA_Virtgroup_Left      0x80429371U
#define MUIA_Virtgroup_Top       0x80425200U
#define MUIA_Virtgroup_Width     0x80427c49U
#define MUIA_Virtgroup_Height    0x80423038U
#define MUIA_Scrollgroup_Contents 0x80421261U
#define MUIA_Scrollgroup_HorizBar 0x8042b63dU
#define MUIA_Scrollgroup_VertBar  0x8042cdc0U

#define MUIM_Popstring_Open      0x804258baU
#define MUIM_Popstring_Close     0x8042dc52U
#define MUIA_Popstring_Button    0x8042d0b9U
#define MUIA_Popstring_String    0x804239eaU
#define MUIA_Popobject_Object    0x804293e3U
#define MUIA_Poplist_Array       0x8042084cU
#define MUIA_Popasl_Type         0x8042df3dU

#define MUIA_Boopsi_ClassID      0x8042bfa3U
#define MUIA_Boopsi_Class        0x80426999U
#define MUIA_Boopsi_Object       0x80420178U

/* Dataspace / Datamap / Objectmap / Textdata */
#define MUIM_Dataspace_Add      0x80423366U
#define MUIM_Dataspace_Clear    0x8042b6c9U
#define MUIM_Dataspace_Find     0x8042832cU
#define MUIM_Dataspace_Get      0x8042483fU
#define MUIM_Dataspace_Merge    0x80423e2bU
#define MUIM_Dataspace_ReadIFF  0x80420dfbU
#define MUIM_Dataspace_Remove   0x8042dce1U
#define MUIM_Dataspace_WriteIFF 0x80425e8eU
#define MUIA_Dataspace_Count    0x8042e7eaU

#define MUIM_Datamap_Clear      0x8042eebcU
#define MUIM_Datamap_Find       0x8042d650U
#define MUIM_Datamap_Remove     0x804203d8U
#define MUIM_Datamap_Set        0x8042b84fU
#define MUIA_Datamap_Count      0x80427580U

#define MUIM_Objectmap_Clear    0x80422ee5U
#define MUIM_Objectmap_Find     0x80426506U
#define MUIM_Objectmap_Remove   0x8042f649U
#define MUIM_Objectmap_Set      0x80421ec5U
#define MUIA_Objectmap_Count    0x80426006U

#define MUIA_Textdata_Contents  0x80424f84U
#define MUIA_Textdata_Encoding  0x804250b9U

/* Semaphore */
#define MUIM_Semaphore_Attempt  0x80426ce2U
#define MUIM_Semaphore_Obtain   0x804276f0U
#define MUIM_Semaphore_Release  0x80421f2dU

/* Built-in MCC tags */
#define MUIA_BetterString_SelectSize 0xad001001U
#define MUIA_BetterString_StayActive 0xad001003U
#define MUIA_BetterString_NoInput    0xad001007U

#define MUIA_NListview_NList    0x9d510020U
#define MUIA_NList_Active       0x9d51004cU
#define MUIA_NList_Entries      0x9d510056U
#define MUIA_NList_Format       0x9d510058U
#define MUIA_NList_Quiet        0x9d51005fU
#define MUIA_NList_SourceArray  0x9d510061U
#define MUIA_NList_Title        0x9d510062U
#define MUIA_NList_DoubleClick  0x9d510047U
#define MUIA_NList_MultiSelect  0x9d51004aU
#define MUIA_NFloattext_Text    0x9d5100a1U
#define MUIA_NFloattext_Justify 0x9d5100a4U

#define MUIA_TextEditor_Contents 0xad000002U
#define MUIA_TextEditor_ReadOnly 0xad000019U
#define MUIA_TextEditor_HasChanged 0xad00000cU
#define MUIM_TextEditor_ClearText  0xad000024U
#define MUIM_TextEditor_InsertText 0xad000026U
#define MUIM_TextEditor_ExportText 0xad000025U

#define MUIA_Busy_Speed         0x80020049U
#define MUIA_Lamp_Color         0x85b90002U
#define MUIA_Lamp_ColorType     0x85b90003U
#define MUIA_Urltext_Url        0xfec900d0U
#define MUIA_Urltext_Text       0xfec900d1U
#define MUIA_Hyperlink_URI      0xfed10033U
#define MUIA_Aboutbox_Credits   0xfed10001U
#define MUIA_Aboutbox_Build     0xfed1001eU
#define MUIA_Aboutbox_URL       0xfed10021U
#define MUIA_Aboutbox_URLText   0xfed10022U

#define TBTAGBASE               0xF76B022CU
#define MUIA_TheBar_Buttons     (TBTAGBASE + 11U)
#define MUIA_TheBar_Active      (TBTAGBASE + 30U)

struct MUIS_TheBar_Button {
    ULONG img;               /* image index or MUIV_TheBar_* spacer/end */
    ULONG ID;                /* button ID */
    CONST_STRPTR text;       /* label (not copied) */
    CONST_STRPTR help;       /* bubble help (not copied) */
    ULONG flags;             /* MUIV_TheBar_ButtonFlag_* */
    ULONG exclude;           /* exclude mask */
    struct IClass *_class;   /* optional button subclass */
    APTR  obj;               /* filled in when created */
};
#define MUIV_TheBar_End          ((ULONG)-1)
#define MUIV_TheBar_BarSpacer    ((ULONG)-2)
#define MUIV_TheBar_ButtonSpacer ((ULONG)-3)
#define MUIV_TheBar_ImageSpacer  ((ULONG)-4)

/* Method Parameter Structs */
struct MUIP_Notify             { ULONG MethodID; ULONG TrigAttr; ULONG TrigVal; APTR DestObj; ULONG FollowParams; ULONG p0, p1, p2, p3; };
struct MUIP_KillNotify         { ULONG MethodID; ULONG TrigAttr; };
struct MUIP_KillNotifyObj      { ULONG MethodID; ULONG TrigAttr; APTR dest; };
struct MUIP_Set                { ULONG MethodID; ULONG attr; IPTR val; };
struct MUIP_NoNotifySet        { ULONG MethodID; ULONG attr; IPTR val; };
struct MUIP_MultiSet           { ULONG MethodID; ULONG attr; IPTR val; APTR objs[1]; };
struct MUIP_CallHook           { ULONG MethodID; struct Hook *Hook; IPTR param1; };
struct MUIP_WriteLong          { ULONG MethodID; ULONG val; ULONG *memory; };
struct MUIP_WriteString        { ULONG MethodID; CONST_STRPTR str; STRPTR memory; };
struct MUIP_FindUData          { ULONG MethodID; ULONG udata; };
struct MUIP_FindObject         { ULONG MethodID; APTR findme; };
struct MUIP_GetUData           { ULONG MethodID; ULONG udata; ULONG attr; IPTR *storage; };
struct MUIP_SetUData           { ULONG MethodID; ULONG udata; ULONG attr; IPTR val; };
struct MUIP_Export             { ULONG MethodID; APTR dataspace; };
struct MUIP_Import             { ULONG MethodID; APTR dataspace; };
struct MUIP_GetConfigItem      { ULONG MethodID; ULONG id; IPTR *storage; };

struct MUIP_Family_Obj         { ULONG MethodID; APTR obj; };
struct MUIP_Family_Insert      { ULONG MethodID; APTR obj; APTR pred; };
struct MUIP_Family_GetChild    { ULONG MethodID; LONG nr; APTR ref; };
struct MUIP_Application_Input  { ULONG MethodID; ULONG *signal; };
struct MUIP_Application_RetID  { ULONG MethodID; ULONG retid; };
struct MUIP_Application_LoadSave { ULONG MethodID; CONST_STRPTR name; };
struct MUIP_Application_IH     { ULONG MethodID; struct MUI_InputHandlerNode *ihnode; };
struct MUIP_Application_Push   { ULONG MethodID; APTR dest; LONG count; ULONG m0, m1, m2, m3; };
struct MUIP_Window_EH          { ULONG MethodID; struct MUI_EventHandlerNode *ehnode; };
struct MUIP_Window_Snapshot    { ULONG MethodID; LONG flags; };

struct MUIP_AskMinMax          { ULONG MethodID; struct MUI_MinMax *MinMaxInfo; };
struct MUIP_Setup              { ULONG MethodID; struct MUI_RenderInfo *RenderInfo; };
struct MUIP_Show               { ULONG MethodID; struct LongRect *clip; };
struct MUIP_Draw               { ULONG MethodID; ULONG flags; };
struct MUIP_DrawBackground     { ULONG MethodID; LONG left, top, width, height, xoffset, yoffset, flags; };
struct MUIP_HandleInput        { ULONG MethodID; struct IntuiMessage *imsg; LONG muikey; };
struct MUIP_HandleEvent        { ULONG MethodID; struct IntuiMessage *imsg; LONG muikey; struct MUI_EventHandlerNode *ehn; };
struct MUIP_Layout             { ULONG MethodID; LONG left, top, width, height, flags; };
struct MUIP_Group_MoveMember   { ULONG MethodID; APTR o; LONG pos; };

struct MUIP_List_Insert        { ULONG MethodID; APTR *entries; LONG count; LONG pos; };
struct MUIP_List_InsertSingle  { ULONG MethodID; APTR entry; LONG pos; };
struct MUIP_List_Remove        { ULONG MethodID; LONG pos; };
struct MUIP_List_GetEntry      { ULONG MethodID; LONG pos; APTR *entry; };
struct MUIP_List_Jump          { ULONG MethodID; LONG pos; };
struct MUIP_List_Move          { ULONG MethodID; LONG from, to; };
struct MUIP_List_Exchange      { ULONG MethodID; LONG pos1, pos2; };
struct MUIP_List_Select        { ULONG MethodID; LONG pos, seltype; LONG *state; };
struct MUIP_List_NextSelected  { ULONG MethodID; LONG *pos; };
struct MUIP_List_Redraw        { ULONG MethodID; LONG pos; APTR entry; };
struct MUIP_List_TestPos       { ULONG MethodID; LONG x, y; struct MUI_List_TestPos_Result *res; };
struct MUIP_Floattext_Append   { ULONG MethodID; CONST_STRPTR Text; };
struct MUIP_Numeric_Delta      { ULONG MethodID; LONG amount; };

struct MUIP_Dataspace_Add      { ULONG MethodID; CONST_APTR data; LONG len; ULONG id; };
struct MUIP_Dataspace_Find     { ULONG MethodID; ULONG id; };
struct MUIP_Dataspace_Get      { ULONG MethodID; ULONG id; ULONG *size; };
struct MUIP_Dataspace_Remove   { ULONG MethodID; ULONG id; };
struct MUIP_Dataspace_Merge    { ULONG MethodID; APTR dataspace; };
struct MUIP_Dataspace_ReadIFF  { ULONG MethodID; struct IFFHandle *handle; };
struct MUIP_Dataspace_WriteIFF { ULONG MethodID; struct IFFHandle *handle; ULONG type; ULONG id; };
struct MUIP_Datamap_Set        { ULONG MethodID; CONST_APTR data; LONG len; CONST_STRPTR key; };
struct MUIP_Datamap_Key        { ULONG MethodID; CONST_STRPTR key; };
struct MUIP_Objectmap_Set      { ULONG MethodID; APTR o; CONST_STRPTR key; };

/* MUI Theme / Global Preferences (IFF FORM PREF / MUIP) */
#define MUI_THEME_CLASSIC  0
#define MUI_THEME_MAGICWB  1
#define MUI_THEME_MODERN   2
#define MUI_THEME_CONTRAST 3

typedef struct mui_prefs {
    ULONG version;
    ULONG theme;
    ULONG pens[MPEN_COUNT];   /* ARGB32 */
    ULONG frame_style;        /* 0=Classic 3D bevel, 1=Thin 1px, 2=Flat modern */
    LONG  group_spacing_h;    /* Default 6 */
    LONG  group_spacing_v;    /* Default 4 */
    LONG  inner_pad_h;        /* Default 4 */
    LONG  inner_pad_v;        /* Default 3 */
    LONG  win_margin;         /* Default 8 */
    ULONG show_bubble_help;   /* 1=on */
    ULONG active_border;      /* 1=highlight active focus */
    char  font_normal[40];
    char  font_fixed[40];
} mui_prefs_t;

/* Internal shared structures for core / layout / widgets / MCCs */
#define MUI_MAX_CHILDREN 96

typedef struct mui_area_priv {
    LONG  frame;
    LONG  bg;
    LONG  input_mode;
    LONG  weight;
    LONG  hweight;
    LONG  vweight;
    LONG  fix_w, fix_h;
    LONG  min_w, min_h;
    LONG  max_w, max_h;
    LONG  inner_l, inner_r, inner_t, inner_b;
    BYTE  control_char;
    UBYTE selected;
    UBYTE pressed;
    UBYTE disabled;
    UBYTE show_me;
    UBYTE show_sel;
    UBYTE fill_area;
    UBYTE cycle_chain;
    UBYTE draggable;
    UBYTE dropable;
    UBYTE is_setup;
    UBYTE is_shown;
    UBYTE in_change;
    UBYTE frame_visible;
    char  frame_title[64];
    char  short_help[128];
    APTR  context_menu;
    ULONG font_spec;
    ULONG last_click_ms;
    ULONG bg_argb;
} mui_area_priv_t;

/* Public muimaster.library v20.68060 API (all 29 LVOs) */
APTR  MUI_NewObjectA(CONST_STRPTR classname, struct TagItem *tags);
APTR  MUI_MakeObjectA(LONG type, IPTR *params);
void  MUI_DisposeObject(APTR obj);
LONG  MUI_RequestA(APTR app, APTR win, ULONG flags, CONST_STRPTR title, CONST_STRPTR gadgets, CONST_STRPTR format, APTR params);
LONG  MUI_Error(void);
LONG  MUI_SetError(LONG num);
APTR  MUI_AllocAslRequest(ULONG reqType, struct TagItem *tagList);
void  MUI_FreeAslRequest(APTR requester);
BOOL  MUI_AslRequest(APTR requester, struct TagItem *tagList);
struct IClass *MUI_GetClass(CONST_STRPTR classname);
void  MUI_FreeClass(struct IClass *classptr);
void  MUI_RequestIDCMP(APTR obj, ULONG flags);
void  MUI_RejectIDCMP(APTR obj, ULONG flags);
void  MUI_Redraw(APTR obj, ULONG flags);
APTR  MUI_AddClipping(struct MUI_RenderInfo *mri, WORD left, WORD top, WORD width, WORD height);
void  MUI_RemoveClipping(struct MUI_RenderInfo *mri, APTR handle);
APTR  MUI_AddClipRegion(struct MUI_RenderInfo *mri, struct Region *r);
void  MUI_RemoveClipRegion(struct MUI_RenderInfo *mri, APTR handle);
BOOL  MUI_BeginRefresh(struct MUI_RenderInfo *mri, ULONG flags);
void  MUI_EndRefresh(struct MUI_RenderInfo *mri, ULONG flags);
struct MUI_CustomClass *MUI_CreateCustomClass(struct Library *base, CONST_STRPTR supername, struct MUI_CustomClass *supermcc, ULONG datasize, APTR dispatcher);
BOOL  MUI_DeleteCustomClass(struct MUI_CustomClass *mcc);
LONG  MUI_ObtainPen(struct MUI_RenderInfo *mri, const struct MUI_PenSpec *spec, ULONG flags);
void  MUI_ReleasePen(struct MUI_RenderInfo *mri, LONG pen);
BOOL  MUI_Layout(APTR obj, LONG left, LONG top, LONG width, LONG height, ULONG flags);
BOOL  MUI_LayoutObj(APTR obj, LONG left, LONG top, LONG width, LONG height, ULONG flags);
ULONG MUI_Show(APTR obj);
ULONG MUI_Hide(APTR obj);
void  MUI_Offset(APTR obj, LONG addx, LONG addy);

/* Clean-room C varargs helper used by internal WB prefs / host tests */
APTR  mui_new_obj(CONST_STRPTR classname, ...);
void  mui_set(APTR obj, Tag attr, IPTR val);
ULONG mui_get(APTR obj, Tag attr, IPTR *out);

/* Internal lifecycle, prefs, registry, ARexx, and drawing APIs */
void mui_init(void);
int  mui_has_active_apps(void);
void mui_tick_all(void);
int  mui_list_classes(const char **out_names, int max_count);
int  mui_active_app_count(void);
const char *mui_active_app_name(int idx);
int  mui_arexx_has_port(const char *port_name);
int  mui_arexx_dispatch(const char *port_name, const char *cmd, int want_res, char *res, size_t rsz);

void mui_prefs_defaults(mui_prefs_t *p, int theme);
void mui_prefs_get(mui_prefs_t *out);
void mui_prefs_set(const mui_prefs_t *in);
int  mui_prefs_save(const mui_prefs_t *in, BOOL envarc);
int  mui_prefs_load(mui_prefs_t *out, BOOL envarc);
ULONG mui_pen_argb(int mpen);
ULONG mui_parse_penspec(const char *spec, ULONG fallback_argb);

/* Text, Frame, Background & Vector Image helpers */
void mui_text_measure(struct RastPort *rp, const char *txt, const char *preparse, LONG *out_w, LONG *out_h);
void mui_text_draw(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, const char *txt, const char *preparse, char hichar, LONG shorten, ULONG def_color);
void mui_draw_bg(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, LONG bg_spec, BOOL selected, BOOL active);
void mui_draw_frame(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, LONG frame_type, const char *title, BOOL recessed, BOOL active);
void mui_draw_mui_image(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, LONG spec, BOOL selected);
void mui_frame_insets(LONG frame_type, const char *title, BYTE *al, BYTE *at, BYTE *sw, BYTE *sh);
void mui_area_init_priv(mui_area_priv_t *ap);

/* Notify helpers */
void mui_notify_fire(APTR obj, Tag attr, IPTR val);
void mui_notify_clear(APTR obj);
void mui_set_parent_recursive(APTR obj, APTR parent, struct MUI_GlobalInfo *gi);
void mui_app_push_retid(APTR app, ULONG retid);
void mui_app_enqueue_rexx(APTR app, const char *cmd);
void mui_app_register_active(APTR app, const char *base);
void mui_app_unregister_active(APTR app);
void mui_win_request_redraw(APTR win_obj, APTR target_obj);
void mui_win_register_cycle(APTR win_obj, APTR obj);
void mui_win_set_active_obj(APTR win_obj, APTR obj);
void mui_win_set_mouse_obj(APTR win_obj, APTR obj);
void mui_win_set_menu_action(APTR win_obj, ULONG id);
struct Menu *mui_menustrip_build(APTR ms_obj);
void mui_menustrip_pick(APTR ms_obj, UWORD menucode, APTR win_obj, APTR app_obj);
BOOL mui_win_handle_imsg(APTR win_obj, struct IntuiMessage *imsg);

/* Class registration routines */
void mui_register_class(struct IClass *cl);
void mui_register_core_classes(void);
void mui_register_layout_classes(void);
void mui_register_widget_classes(void);
void mui_register_mcc_classes(void);

/* Helper to read mui_notify/mui_area cleanly */
static inline struct MUI_NotifyData *mui_nd(APTR o) { return (struct MUI_NotifyData *)o; }
static inline struct MUI_AreaData   *mui_ad(APTR o) { return (struct MUI_AreaData *)((UBYTE *)o + sizeof(struct MUI_NotifyData)); }
static inline mui_area_priv_t       *mui_ap(APTR o) { return (mui_area_priv_t *)(uintptr_t)mui_ad(o)->priv7; }

#endif /* LIBRARIES_MUI_CLEAN_H */
