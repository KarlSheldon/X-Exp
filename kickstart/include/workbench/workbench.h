#ifndef WORKBENCH_WORKBENCH_H
#define WORKBENCH_WORKBENCH_H
#include "exec/types.h"
#include "utility/tagitem.h"
#include "intuition/intuition.h"

#define WB_DISKMAGIC  0xE310U
#define WB_DISKVERSION 1U

#define WBDISK    1
#define WBDRAWER  2
#define WBTOOL    3
#define WBPROJECT 4
#define WBGARBAGE 5
#define WBDEVICE  6
#define WBKICK    7
#define WBAPPICON 8

#define NO_ICON_POSITION ((LONG)0x80000000U)

#define DDFLAGS_SHOWDEFAULT 0x00U
#define DDFLAGS_SHOWICONS   0x01U
#define DDFLAGS_SHOWALL     0x02U
#define DDVM_BYDEFAULT      0x00U
#define DDVM_BYICON         0x01U
#define DDVM_BYNAME         0x02U
#define DDVM_BYDATE         0x03U
#define DDVM_BYSIZE         0x04U

struct DrawerData {
    struct NewWindow dd_NewWindow;
    LONG  dd_CurrentX;
    LONG  dd_CurrentY;
    ULONG dd_Flags;
    UWORD dd_ViewModes;
};

/* TrueColor & Expanded Icon Formats (icon.library v47.5) */
#define ICON_MAX_DIM          256U

#define ICON_FMT_PLANAR       0U
#define ICON_FMT_MAGICWB      1U
#define ICON_FMT_NEWICON      2U
#define ICON_FMT_GLOWICON     3U
#define ICON_FMT_OS4_ARGB     4U
#define ICON_FMT_PNG          5U
#define ICON_FMT_RAW_TRUECOLOR 6U

#define ICONF_CUSTOM          0x0001U
#define ICONF_HAS_ALPHA       0x0002U
#define ICONF_BORDERLESS      0x0004U
#define ICONF_COMPRESSED      0x0008U
#define ICONF_DUAL_IMAGE      0x0010U

#define ICON_SEL_GLOW         0
#define ICON_SEL_INVERT       1
#define ICON_SEL_EMBOSS       2
#define ICON_SEL_DARKEN       3
#define ICON_SEL_HALO         4

#define IDFMT_BITMAPPED       0U
#define IDFMT_PALETTEMAPPED   1U
#define IDFMT_DIRECTMAPPED    2U

#define ICONA_Dummy                    (TAG_USER + 0x9000U)
#define ICONCTRLA_SetGlobalScreen      (ICONA_Dummy + 2U)
#define ICONCTRLA_GetGlobalScreen      (ICONA_Dummy + 3U)
#define ICONCTRLA_SetGlobalPrecision   (ICONA_Dummy + 4U)
#define ICONCTRLA_GetGlobalPrecision   (ICONA_Dummy + 5U)
#define ICONCTRLA_SetGlobalEmbossRect  (ICONA_Dummy + 6U)
#define ICONCTRLA_GetGlobalEmbossRect  (ICONA_Dummy + 7U)
#define ICONCTRLA_SetGlobalFrameless   (ICONA_Dummy + 8U)
#define ICONCTRLA_GetGlobalFrameless   (ICONA_Dummy + 9U)
#define ICONCTRLA_SetGlobalNewIcons    (ICONA_Dummy + 10U)
#define ICONCTRLA_GetGlobalNewIcons    (ICONA_Dummy + 11U)
#define ICONCTRLA_GetAspectRatio       (ICONA_Dummy + 37U)
#define ICONCTRLA_GetWidth             (ICONA_Dummy + 39U)
#define ICONCTRLA_GetHeight            (ICONA_Dummy + 41U)
#define ICONCTRLA_IsPaletteMapped      (ICONA_Dummy + 42U)
#define ICONCTRLA_GetScreen            (ICONA_Dummy + 43U)
#define ICONCTRLA_HasRealImage2        (ICONA_Dummy + 44U)
#define ICONGETA_GetDefaultType        (ICONA_Dummy + 45U)
#define ICONGETA_FailIfUnavailable     (ICONA_Dummy + 47U)
#define ICONGETA_IsDefaultIcon         (ICONA_Dummy + 49U)
#define ICONCTRLA_SetGlobalMaxNameLen  (ICONA_Dummy + 67U)
#define ICONCTRLA_GetGlobalMaxNameLen  (ICONA_Dummy + 68U)
#define ICONCTRLA_SetGlobalColorIcon   (ICONA_Dummy + 77U)
#define ICONCTRLA_GetGlobalColorIcon   (ICONA_Dummy + 78U)
#define ICONCTRLA_IsNewIcon            (ICONA_Dummy + 79U)
#define ICONCTRLA_IsNativeIcon         (ICONA_Dummy + 80U)
#define ICONCTRLA_GetImageDataFormat   (ICONA_Dummy + 90U)
#define ICONCTRLA_SetImageDataFormat   (ICONA_Dummy + 91U)
#define ICONCTRLA_GetImageData1        (ICONA_Dummy + 92U)
#define ICONCTRLA_SetImageData1        (ICONA_Dummy + 93U)
#define ICONCTRLA_GetImageData2        (ICONA_Dummy + 94U)
#define ICONCTRLA_SetImageData2        (ICONA_Dummy + 95U)
#define ICONCTRLA_IsTrueColor          (ICONA_Dummy + 96U)
#define ICONCTRLA_IsPNGIcon            (ICONA_Dummy + 97U)
#define ICONCTRLA_IsGlowIcon           (ICONA_Dummy + 98U)
#define ICONCTRLA_GetColorDepth        (ICONA_Dummy + 99U)
#define ICONCTRLA_SetColorDepth        (ICONA_Dummy + 100U)
#define ICONCTRLA_GetFormat            (ICONA_Dummy + 101U)
#define ICONCTRLA_SetFormat            (ICONA_Dummy + 102U)
#define ICONCTRLA_IsCustomIcon         (ICONA_Dummy + 103U)
#define ICONCTRLA_SetCustomIcon        (ICONA_Dummy + 104U)

struct DiskObject {
    UWORD do_Magic;
    UWORD do_Version;
    struct Gadget do_Gadget;
    UBYTE do_Type;
    UBYTE do_Pad;
    STRPTR do_DefaultTool;
    STRPTR *do_ToolTypes;
    LONG  do_CurrentX;
    LONG  do_CurrentY;
    struct DrawerData *do_DrawerData;
    STRPTR do_ToolWindow;
    LONG  do_StackSize;
    /* Clean-room OS 3.2 / GlowIcons / planar decoded ARGB32 images */
    UWORD do_ImgW, do_ImgH;
    ULONG *do_ARGBNormal;
    ULONG *do_ARGBSelected;
    BOOL   do_HasGlow;
    int    do_ToolTypeCount;
    /* v47.5 TrueColor & expanded format metadata (appended, ABI-safe) */
    UBYTE  do_IconFormat;   /* ICON_FMT_* */
    UBYTE  do_ColorDepth;   /* 1, 2, 3, 4, 8, 16, 24, 32 */
    UWORD  do_IconFlags;    /* ICONF_* */
};

/* AppIcon / AppWindow / AppMenuItem */
struct AppIcon {
    struct Node ai_Node;
    ULONG ai_ID;
    ULONG ai_UserData;
    struct MsgPort *ai_MsgPort;
    struct DiskObject *ai_DiskObj;
    WORD  ai_X, ai_Y;
    void (*ai_OnOpen)(ULONG id, ULONG userdata);
    BOOL  ai_IsIconifiedWin;
};

struct AppWindow {
    struct Node aw_Node;
    ULONG aw_ID;
    ULONG aw_UserData;
    struct Window *aw_Window;
    struct MsgPort *aw_MsgPort;
};

struct AppMenuItem {
    struct Node am_Node;
    ULONG am_ID;
    ULONG am_UserData;
    char  am_Text[48];
    struct MsgPort *am_MsgPort;
    void (*am_OnSelect)(ULONG id, ULONG userdata);
};

#define AMTYPE_APPWINDOW   7U
#define AMTYPE_APPICON     8U
#define AMTYPE_APPMENUITEM 9U

struct AppMessage {
    struct Message am_Message;
    UWORD  am_Type;
    ULONG  am_UserData;
    ULONG  am_ID;
    LONG   am_NumArgs;
    struct WBArg *am_ArgList;
    UWORD  am_Version;
    UWORD  am_Class;
    WORD   am_MouseX;
    WORD   am_MouseY;
    ULONG  am_Seconds;
    ULONG  am_Micros;
    ULONG  am_Reserved[8];
};

#define WBA_Dummy                   (TAG_USER + 0xA000U)
#define WBCTRLA_IsOpen              (WBA_Dummy + 18U)
#define WBCTRLA_GetDefaultStackSize (WBA_Dummy + 21U)
#define WBCTRLA_SetDefaultStackSize (WBA_Dummy + 22U)
#define WBCTRLA_GetProgramList      (WBA_Dummy + 24U)
#define WBCTRLA_FreeProgramList     (WBA_Dummy + 25U)
#define WBCTRLA_GetSelectedIconList (WBA_Dummy + 36U)
#define WBCTRLA_FreeSelectedIconList (WBA_Dummy + 37U)
#define WBCTRLA_GetOpenDrawerList   (WBA_Dummy + 38U)
#define WBCTRLA_FreeOpenDrawerList  (WBA_Dummy + 39U)
#define WBCTRLA_GetHiddenDeviceList (WBA_Dummy + 42U)
#define WBCTRLA_FreeHiddenDeviceList (WBA_Dummy + 43U)
#define WBCTRLA_AddHiddenDeviceName (WBA_Dummy + 44U)
#define WBCTRLA_RemoveHiddenDeviceName (WBA_Dummy + 45U)
#define WBCTRLA_GetCopyHook         (WBA_Dummy + 69U)
#define WBCTRLA_SetCopyHook         (WBA_Dummy + 70U)
#define WBCTRLA_GetDeleteHook       (WBA_Dummy + 71U)
#define WBCTRLA_SetDeleteHook       (WBA_Dummy + 72U)

/* icon.library API */
struct DiskObject *GetDiskObject(const char *name);
struct DiskObject *GetDiskObjectNew(const char *name);
BOOL PutDiskObject(const char *name, const struct DiskObject *diskobj);
void FreeDiskObject(struct DiskObject *diskobj);
BOOL DeleteDiskObject(const char *name);
struct DiskObject *GetDefDiskObject(LONG type);
BOOL PutDefDiskObject(const struct DiskObject *diskobj);
STRPTR FindToolType(STRPTR *toolTypeArray, const char *typeName);
BOOL MatchToolValue(const char *typeString, const char *value);
STRPTR BumpRevision(STRPTR newname, const char *oldname);
BOOL IconControlA(struct DiskObject *icon, const struct TagItem *tags);
void DrawIconStateA(struct RastPort *rp, const struct DiskObject *icon, const char *label, LONG leftOffset, LONG topOffset, ULONG state, const struct TagItem *tags);
BOOL GetIconRectangleA(struct RastPort *rp, const struct DiskObject *icon, const char *label, struct Rectangle *rect, const struct TagItem *tags);
struct DiskObject *GetIconTagList(const char *name, const struct TagItem *tags);
BOOL PutIconTagList(const char *name, const struct DiskObject *icon, const struct TagItem *tags);
struct DiskObject *NewDiskObject(LONG type);
struct DiskObject *DupDiskObjectA(const struct DiskObject *diskObject, const struct TagItem *tags);
void FreeFreeList(APTR freelist);
BOOL AddFreeList(APTR freelist, APTR mem, ULONG size);
struct DiskObject *icon_make_deficon_for_path(const char *path, BOOL is_dir, int wb_type);
BOOL icon_write_info_buf(const struct DiskObject *dob, UBYTE **out_buf, ULONG *out_len);
struct DiskObject *icon_read_info_buf(const UBYTE *buf, ULONG len);
struct DiskObject *icon_get_disk_object_raw(const char *name);
const char *icon_format_name(UBYTE fmt);
ULONG *icon_resize_argb(const ULONG *src, UWORD sw, UWORD sh, UWORD dw, UWORD dh, BOOL bilinear);
void icon_convert_depth(ULONG *px, UWORD w, UWORD h, UBYTE target_bpp, BOOL dither);
ULONG *icon_generate_selected(const ULONG *nrm, UWORD w, UWORD h, int style);
BOOL icon_encode_png_rgba(const ULONG *px, UWORD w, UWORD h, const UBYTE *icon_meta, ULONG icon_meta_len,
                          const UBYTE *aixi_meta, ULONG aixi_meta_len, UBYTE **out_buf, ULONG *out_len);
BOOL icon_import_from_datatype(const char *path, ULONG **out_argb, UWORD *out_w, UWORD *out_h, char *out_fmt, size_t fmt_cap);
BOOL icon_apply_to_target(const char *target_path, const ULONG *nrm, const ULONG *sel, UWORD w, UWORD h,
                          UBYTE fmt, UBYTE depth, UWORD flags, BOOL *out_preserved_meta);

/* workbench.library API */
void workbench_lib_init(void);
struct AppIcon *AddAppIconA(ULONG id, ULONG userdata, const char *text, struct MsgPort *msgport, APTR lock, struct DiskObject *diskobj, const struct TagItem *tags);
BOOL RemoveAppIcon(struct AppIcon *appIcon);
struct AppWindow *AddAppWindowA(ULONG id, ULONG userdata, struct Window *window, struct MsgPort *msgport, const struct TagItem *tags);
BOOL RemoveAppWindow(struct AppWindow *appWindow);
struct AppMenuItem *AddAppMenuItemA(ULONG id, ULONG userdata, const char *text, struct MsgPort *msgport, const struct TagItem *tags);
BOOL RemoveAppMenuItem(struct AppMenuItem *appMenuItem);
BOOL OpenWorkbenchObjectA(const char *name, const struct TagItem *tags);
BOOL CloseWorkbenchObjectA(const char *name, const struct TagItem *tags);
void UpdateWorkbench(const char *name, APTR lock, LONG action);
BOOL WBInfo(BPTR lock, const char *name, struct Screen *screen);
BOOL WorkbenchControlA(const char *name, const struct TagItem *tags);
BOOL ChangeWorkbenchSelectionA(const char *name, struct Hook *hook, const struct TagItem *tags);
BOOL MakeWorkbenchObjectVisibleA(const char *name, const struct TagItem *tags);
ULONG WhichWorkbenchObjectA(struct Window *window, LONG x, LONG y, const struct TagItem *tags);
LONG wb_appicon_count(void);
struct AppIcon *wb_appicon_get(int idx);
LONG wb_appwin_count(void);
struct AppWindow *wb_appwin_get(int idx);
LONG wb_appmenu_count(void);
struct AppMenuItem *wb_appmenu_get(int idx);

#endif
