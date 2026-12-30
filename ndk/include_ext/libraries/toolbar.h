#ifndef NDK_LIBRARIES_TOOLBAR_H
#define NDK_LIBRARIES_TOOLBAR_H

#include <stdint.h>

#ifndef TAG_USER
#define TAG_USER 0x80000000UL
#endif

#define TOOLBARNAME     "toolbar.library"
#define TOOLBAR_VERSION 47U

/* Dock edge positions */
#define TB_DOCK_TOP     0U
#define TB_DOCK_BOTTOM  1U
#define TB_DOCK_LEFT    2U
#define TB_DOCK_RIGHT   3U
#define TB_DOCK_MENUBAR 4U

/* Tile flags */
#define TBF_SEPARATOR   0x0001U
#define TBF_DISABLED    0x0002U
#define TBF_TOGGLE      0x0004U
#define TBF_CHECKED     0x0008U
#define TBF_SHOWLABEL   0x0010U

/* Graphic types */
#define TBG_NONE        0U
#define TBG_ARGB32      1U
#define TBG_IMAGE       2U
#define TBG_BUILTIN     3U

/* Built-in procedural GlowIcon glyph IDs */
#define TBI_NEW         1U
#define TBI_OPEN        2U
#define TBI_SAVE        3U
#define TBI_PRINT       4U
#define TBI_CUT         5U
#define TBI_COPY        6U
#define TBI_PASTE       7U
#define TBI_UNDO        8U
#define TBI_REDO        9U
#define TBI_SEARCH      10U
#define TBI_ZOOMIN      11U
#define TBI_ZOOMOUT     12U
#define TBI_INFO        13U
#define TBI_PREFS       14U
#define TBI_RUN         15U
#define TBI_STOP        16U
#define TBI_LEFT        17U
#define TBI_RIGHT       18U
#define TBI_UP          19U
#define TBI_DOWN        20U
#define TBI_HOME        21U
#define TBI_HELP        22U
#define TBI_CLOSE       23U
#define TBI_FOLDER      24U

/* Strip creation tags (TB_CreateA) */
#define TBA_Dummy       (TAG_USER + 0x0007B100UL)
#define TBA_DockEdge    (TBA_Dummy + 1UL)
#define TBA_TileWidth   (TBA_Dummy + 2UL)
#define TBA_TileHeight  (TBA_Dummy + 3UL)
#define TBA_Padding     (TBA_Dummy + 4UL)
#define TBA_Spacing     (TBA_Dummy + 5UL)
#define TBA_Flags       (TBA_Dummy + 6UL)
#define TBA_BgColor     (TBA_Dummy + 7UL)

/* Tile creation/get/set tags */
#define TBT_Dummy       (TAG_USER + 0x0007B200UL)
#define TBT_ID          (TBT_Dummy + 1UL)
#define TBT_MenuCode    (TBT_Dummy + 2UL)
#define TBT_Flags       (TBT_Dummy + 3UL)
#define TBT_GfxType     (TBT_Dummy + 4UL)
#define TBT_GfxData     (TBT_Dummy + 5UL)
#define TBT_GfxWidth    (TBT_Dummy + 6UL)
#define TBT_GfxHeight   (TBT_Dummy + 7UL)
#define TBT_Label       (TBT_Dummy + 8UL)
#define TBT_Tooltip     (TBT_Dummy + 9UL)
#define TBT_AccentColor (TBT_Dummy + 10UL)
#define TBT_Disabled    (TBT_Dummy + 11UL)
#define TBT_Checked     (TBT_Dummy + 12UL)

/* Intuition WA_* extension tags */
#ifndef WA_WindowMenu
#define WA_WindowMenu    (TAG_USER + 0x63049UL)
#define WA_ToolbarTop    (TAG_USER + 0x6304AUL)
#define WA_ToolbarBottom (TAG_USER + 0x6304BUL)
#define WA_ToolbarLeft   (TAG_USER + 0x6304CUL)
#define WA_ToolbarRight  (TAG_USER + 0x6304DUL)
#endif

/* ReAction window.class extension tags */
#ifndef WINDOW_WindowMenu
#define WINDOW_WindowMenu    (TAG_USER + 0x05025014UL)
#define WINDOW_ToolbarTop    (TAG_USER + 0x05025015UL)
#define WINDOW_ToolbarBottom (TAG_USER + 0x05025016UL)
#define WINDOW_ToolbarLeft   (TAG_USER + 0x05025017UL)
#define WINDOW_ToolbarRight  (TAG_USER + 0x05025018UL)
#endif

/* MUI MUIC_Window extension tags */
#ifndef MUIA_Window_WindowMenu
#define MUIA_Window_WindowMenu    0x8042F101UL
#define MUIA_Window_ToolbarTop    0x8042F102UL
#define MUIA_Window_ToolbarBottom 0x8042F103UL
#define MUIA_Window_ToolbarLeft   0x8042F104UL
#define MUIA_Window_ToolbarRight  0x8042F105UL
#endif

struct ToolbarTile {
    uint16_t    tile_id;
    uint16_t    menu_code;
    uint16_t    flags;
    uint16_t    gfx_type;
    void       *gfx_data;
    uint16_t    gfx_w;
    uint16_t    gfx_h;
    const char *label;
    const char *tooltip;
    uint32_t    accent_argb;
};

/* toolbar.library LVO offsets:
 *   -30 TB_CreateA(a0=tags)
 *   -36 TB_Dispose(a0=strip)
 *   -42 TB_AddTileA(a0=strip, a1=tags)
 *   -48 TB_AddTileStruct(a0=strip, a1=tile)
 *   -54 TB_AttachWindow(a0=win, a1=strip, d0=dockEdge)
 *   -60 TB_DetachWindow(a0=win, d0=dockEdge)
 *   -66 TB_SetTileAttrsA(a0=strip, d0=tileID, a1=tags)
 *   -72 TB_GetTileAttrsA(a0=strip, d0=tileID, a1=tags)
 *   -78 TB_SetWindowMenu(a0=win, a1=menu, d0=attachToWindow)
 *   -84 TB_GetWindowMenuMode(a0=win)
 *   -90 TB_TriggerTile(a0=win, d0=dockEdge, d1=tileID)
 *   -96 TB_GetStripRect(a0=win, d0=dockEdge, a1=outBox)
 *  -102 TB_SetVisible(a0=win, d0=dockEdge, d1=visible)
 *  -108 TB_RefreshWindowChrome(a0=win)
 */

#endif /* NDK_LIBRARIES_TOOLBAR_H */
