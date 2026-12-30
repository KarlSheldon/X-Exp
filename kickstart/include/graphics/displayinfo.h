#ifndef GRAPHICS_DISPLAYINFO_H
#define GRAPHICS_DISPLAYINFO_H
#include "exec/types.h"
#include "graphics/gfx.h"
#include "graphics/view.h"
#include "utility/tagitem.h"

/* Clean-room AmigaOS graphics.library DisplayInfo Database & MonitorSpec definitions */

#define INVALID_ID 0xFFFFFFFFU

/* DisplayInfo Data Tag IDs */
#define DTAG_DISP  0x80000000U
#define DTAG_DIMS  0x80001000U
#define DTAG_MNTR  0x80002000U
#define DTAG_NAME  0x80003000U

/* DisplayInfo PropertyFlags */
#define DIPF_IS_LACE          0x00000001U
#define DIPF_IS_DUALPF        0x00000002U
#define DIPF_IS_PF2PRI        0x00000004U
#define DIPF_IS_HAM           0x00000008U
#define DIPF_IS_ECS           0x00000010U
#define DIPF_IS_PAL           0x00000020U
#define DIPF_IS_SPRITES       0x00000040U
#define DIPF_IS_GENLOCK       0x00000080U
#define DIPF_IS_WB            0x00000100U
#define DIPF_IS_DRAGGABLE     0x00000200U
#define DIPF_IS_PANELLED      0x00000400U
#define DIPF_IS_BEAMSYNC      0x00000800U
#define DIPF_IS_EXTRAHALFBRITE 0x00001000U
#define DIPF_IS_FOREIGN       0x00008000U
#define DIPF_IS_AA            0x00010000U

/* BestModeIDA Tag IDs */
#define BIDTAG_DIPFMustHave    0x80000001U
#define BIDTAG_DIPFMustNotHave 0x80000002U
#define BIDTAG_ViewPort        0x80000003U
#define BIDTAG_NominalWidth    0x80000004U
#define BIDTAG_NominalHeight   0x80000005U
#define BIDTAG_DesiredWidth    0x80000006U
#define BIDTAG_DesiredHeight   0x80000007U
#define BIDTAG_Depth           0x80000008U
#define BIDTAG_MonitorID       0x80000009U
#define BIDTAG_SourceID        0x8000000AU

/* Monitor presentation emulation flags (match PV_FBF_* in m68060.h) */
#define GFX_MF_ASPECT_4_3  (1U << 0)
#define GFX_MF_SCANLINES   (1U << 1)
#define GFX_MF_INTERLACE   (1U << 2)
#define GFX_MF_OCS_12BIT   (1U << 3)
#define GFX_MF_MONO_A2024  (1U << 4)
#define GFX_MF_OVERSCAN    (1U << 5)
#define GFX_MF_VESA_NATIVE (1U << 6)

/* Canonical DisplayID families */
#define NTSC_MONITOR_ID      0x00011000U
#define PAL_MONITOR_ID       0x00021000U
#define VGA_MONITOR_ID       0x00031000U /* Multiscan */
#define A2024_MONITOR_ID     0x00041000U
#define VGAONLY_MONITOR_ID   0x00051000U
#define EURO72_MONITOR_ID    0x00061000U
#define EURO36_MONITOR_ID    0x00071000U
#define SUPER72_MONITOR_ID   0x00081000U
#define DBLNTSC_MONITOR_ID   0x00091000U
#define DBLPAL_MONITOR_ID    0x000A1000U
#define RTG_MONITOR_ID       0x50001000U
#define RTG_DEFAULT_MODE_ID  0x50001300U /* 1024x768 ARGB32 */
#define VESA_MONITOR_ID      0x50011000U
#define PICASSOIV_MONITOR_ID 0x50021000U

typedef APTR DisplayInfoHandle;

struct QueryHeader {
    ULONG StructID;
    ULONG DisplayID;
    ULONG SkipID;
    ULONG Length;
};

struct DisplayInfo {
    struct QueryHeader Header;
    UWORD NotAvailable;
    ULONG PropertyFlags;
    Point Resolution;
    UWORD PixelSpeed;
    UWORD NumStdSprites;
    UWORD PaletteRange;
    Point SpriteResolution;
    UBYTE pad[4];
    UBYTE RedBits;
    UBYTE GreenBits;
    UBYTE BlueBits;
    UBYTE pad2[5];
};

struct DimensionInfo {
    struct QueryHeader Header;
    UWORD MaxDepth;
    UWORD MinRasterWidth;
    UWORD MinRasterHeight;
    UWORD MaxRasterWidth;
    UWORD MaxRasterHeight;
    struct Rectangle Nominal;
    struct Rectangle MaxOScan;
    struct Rectangle VideoOScan;
    struct Rectangle TxtOScan;
    struct Rectangle StdOScan;
};

struct MonitorSpec {
    char  ms_Name[32];
    ULONG ms_MonitorID;
    char  ms_Chipset[12];
    char  ms_HScanKHz[12];
    char  ms_VScanHz[12];
    UWORD ms_MaxDepth;
    char  ms_Aspect[8];
    ULONG ms_Flags;
    BOOL  ms_Loaded;
};

struct MonitorInfo {
    struct QueryHeader Header;
    struct MonitorSpec *Mspc;
    Point ViewPosition;
    Point ViewResolution;
    struct Rectangle ViewPositionRange;
    UWORD TotalRows;
    UWORD TotalColorClocks;
    UWORD MinRow;
    WORD  Compatibility;
    UBYTE pad[4];
};

#define DISPLAYNAMELEN 32
struct NameInfo {
    struct QueryHeader Header;
    UBYTE Name[DISPLAYNAMELEN];
};

/* graphics.library DisplayInfo NDK APIs */
struct MonitorSpec *OpenMonitor(const char *monitorName, ULONG displayID);
void CloseMonitor(struct MonitorSpec *monitorSpec);
DisplayInfoHandle FindDisplayInfo(ULONG displayID);
ULONG NextDisplayInfo(ULONG displayID);
ULONG GetDisplayInfoData(DisplayInfoHandle handle, UBYTE *buf, ULONG size, ULONG tagID, ULONG displayID);
ULONG GetVPModeID(const struct ViewPort *vp);
LONG ModeNotAvailable(ULONG modeID);
ULONG BestModeIDA(const struct TagItem *tags);

/* Clean-room Monitor Driver loader & active mode APIs */
int  gfx_load_monitor_file(const char *path);
int  gfx_load_monitors_dir(const char *dir);
int  gfx_monitor_count(void);
const struct MonitorSpec *gfx_get_monitor(int idx);
ULONG gfx_get_mode_flags(ULONG mode_id);
int  gfx_set_display_mode(ULONG mode_id, ULONG w, ULONG h, UBYTE depth, ULONG mode_flags, WORD oscan_x, WORD oscan_y);
void gfx_get_active_mode(ULONG *mode_id, ULONG *w, ULONG *h, UBYTE *depth, ULONG *mode_flags, WORD *oscan_x, WORD *oscan_y);
void gfx_set_border_color(ULONG argb);
const char *gfx_active_monitor_name(void);
int  gfx_mode_count(void);
BOOL gfx_mode_get_by_index(int idx, ULONG *id, char *name, UWORD *w, UWORD *h,
                           UBYTE *depth, UBYTE *pixfmt, ULONG *prop_flags,
                           ULONG *emu_flags, char *mon_name);
BOOL gfx_mode_get_by_id(ULONG id, char *name, UWORD *w, UWORD *h,
                        UBYTE *depth, UBYTE *pixfmt, ULONG *prop_flags,
                        ULONG *emu_flags, char *mon_name);
void gfx_register_rtg_mode(ULONG id, const char *name, UWORD w, UWORD h,
                           UBYTE depth, UBYTE pixfmt, ULONG emu_flags,
                           const char *mon_name, ULONG mon_id);
struct ColorMap *gfx_get_global_colormap(void);
void LoadRGB32(struct ViewPort *vp, const ULONG *table);
void InitRastPort_NDK(APTR rp_raw);
struct RastPort;
BOOL intuition_is_internal_rp(const struct RastPort *rp);

#endif
