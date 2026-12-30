#ifndef AIWITER_TOOLBAR_MINIMAL_H
#define AIWITER_TOOLBAR_MINIMAL_H

/* Clean-room toolbar.library v47.1 ABI header and m68k inline LVO wrappers.
 * Matches KarlSheldon/AI-X libs/aminet/toolbar_lib.c & ndk/include_ext/libraries/toolbar.h.
 */
#include <stdint.h>

#ifdef __AMIGA__
#include <exec/types.h>
#include <exec/libraries.h>
#include <intuition/intuition.h>
#include <utility/tagitem.h>
#endif

#ifndef TAG_USER
#define TAG_USER 0x80000000UL
#endif

#define TOOLBARNAME      "toolbar.library"
#define TOOLBAR_VERSION  47U

/* Dock edge positions */
#define TB_DOCK_TOP      0U
#define TB_DOCK_BOTTOM   1U
#define TB_DOCK_LEFT     2U
#define TB_DOCK_RIGHT    3U
#define TB_DOCK_MENUBAR  4U

#define TB_MAX_TILES     24
#define TB_MIN_TILE_DIM  12
#define TB_MAX_TILE_DIM  96

/* Tile flags */
#define TBF_SEPARATOR    0x0001U
#define TBF_DISABLED     0x0002U
#define TBF_TOGGLE       0x0004U
#define TBF_CHECKED      0x0008U
#define TBF_SHOWLABEL    0x0010U

/* Graphic types */
#define TBG_NONE         0U
#define TBG_ARGB32       1U
#define TBG_IMAGE        2U
#define TBG_BUILTIN      3U

/* Built-in procedural GlowIcon glyph IDs */
#define TBI_NEW          1U
#define TBI_OPEN         2U
#define TBI_SAVE         3U
#define TBI_PRINT        4U
#define TBI_CUT          5U
#define TBI_COPY         6U
#define TBI_PASTE        7U
#define TBI_UNDO         8U
#define TBI_REDO         9U
#define TBI_SEARCH       10U
#define TBI_ZOOMIN       11U
#define TBI_ZOOMOUT      12U
#define TBI_INFO         13U
#define TBI_PREFS        14U
#define TBI_RUN          15U
#define TBI_STOP         16U
#define TBI_LEFT         17U
#define TBI_RIGHT        18U
#define TBI_UP           19U
#define TBI_DOWN         20U
#define TBI_HOME         21U
#define TBI_HELP         22U
#define TBI_CLOSE        23U
#define TBI_FOLDER       24U

/* Strip creation tags (TB_CreateA) */
#define TBA_Dummy        (TAG_USER + 0x0007B100UL)
#define TBA_DockEdge     (TBA_Dummy + 1UL)
#define TBA_TileWidth    (TBA_Dummy + 2UL)
#define TBA_TileHeight   (TBA_Dummy + 3UL)
#define TBA_Padding      (TBA_Dummy + 4UL)
#define TBA_Spacing      (TBA_Dummy + 5UL)
#define TBA_Flags        (TBA_Dummy + 6UL)
#define TBA_BgColor      (TBA_Dummy + 7UL)

/* Tile creation/get/set tags */
#define TBT_Dummy        (TAG_USER + 0x0007B200UL)
#define TBT_ID           (TBT_Dummy + 1UL)
#define TBT_MenuCode     (TBT_Dummy + 2UL)
#define TBT_Flags        (TBT_Dummy + 3UL)
#define TBT_GfxType      (TBT_Dummy + 4UL)
#define TBT_GfxData      (TBT_Dummy + 5UL)
#define TBT_GfxWidth     (TBT_Dummy + 6UL)
#define TBT_GfxHeight    (TBT_Dummy + 7UL)
#define TBT_Label        (TBT_Dummy + 8UL)
#define TBT_Tooltip      (TBT_Dummy + 9UL)
#define TBT_AccentColor  (TBT_Dummy + 10UL)
#define TBT_Disabled     (TBT_Dummy + 11UL)
#define TBT_Checked      (TBT_Dummy + 12UL)

/* Intuition WA_* extension tags */
#ifndef WA_WindowMenu
#define WA_WindowMenu    (TAG_USER + 0x63049UL)
#define WA_ToolbarTop    (TAG_USER + 0x6304AUL)
#define WA_ToolbarBottom (TAG_USER + 0x6304BUL)
#define WA_ToolbarLeft   (TAG_USER + 0x6304CUL)
#define WA_ToolbarRight  (TAG_USER + 0x6304DUL)
#endif

/* Exact struct layout matching toolbar.library v47.1 */
struct FwToolbarTile {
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

/* Procedural 16x16 ARGB32 icon IDs shared between toolbar.library & fallback renderer */
enum {
    FW_ICON_NEW = 0,
    FW_ICON_OPEN,
    FW_ICON_SAVE,
    FW_ICON_PRINT,
    FW_ICON_CUT,
    FW_ICON_COPY,
    FW_ICON_PASTE,
    FW_ICON_UNDO,
    FW_ICON_BOLD,
    FW_ICON_ITALIC,
    FW_ICON_UNDER,
    FW_ICON_FIND,
    FW_ICON_SPELL,
    FW_ICON_ZOOMOUT,
    FW_ICON_ZOOMIN,
    FW_ICON_TEXTTOOL,
    FW_ICON_SELECT,
    FW_ICON_LINE,
    FW_ICON_ORTHO,
    FW_ICON_BOX,
    FW_ICON_OVAL,
    FW_ICON_CROP,
    FW_ICON_ILBM,
    FW_ICON_FRONT,
    FW_ICON_BACK,
    FW_ICON_PAGESETUP,
    FW_ICON_COUNT
};

#define FW_ICON_DIM 16

/* Implemented in render.c so both toolbar.library and software fallback share crisp icons */
void fw_build_toolbar_icons(void);
uint32_t *fw_get_toolbar_icon(int icon_id);

#ifdef __AMIGA__

static inline APTR fw_tb_CreateA(struct Library *base, struct TagItem *tags)
{
    register APTR result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct TagItem *a0 __asm("a0") = tags;
    __asm volatile ("jsr a6@(-30)"
        : "=r" (result), "+r" (a0)
        : "r" (a6)
        : "d1", "a1", "cc", "memory");
    return result;
}

static inline void fw_tb_Dispose(struct Library *base, APTR strip)
{
    register void *a6 __asm("a6") = base;
    register APTR a0 __asm("a0") = strip;
    __asm volatile ("jsr a6@(-36)"
        : "+r" (a0)
        : "r" (a6)
        : "d0", "d1", "a1", "cc", "memory");
}

static inline BOOL fw_tb_AddTileA(struct Library *base, APTR strip, struct TagItem *tags)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register APTR a0 __asm("a0") = strip;
    register struct TagItem *a1 __asm("a1") = tags;
    __asm volatile ("jsr a6@(-42)"
        : "=r" (result), "+r" (a0), "+r" (a1)
        : "r" (a6)
        : "d1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline BOOL fw_tb_AddTileStruct(struct Library *base, APTR strip, struct FwToolbarTile *tile)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register APTR a0 __asm("a0") = strip;
    register struct FwToolbarTile *a1 __asm("a1") = tile;
    __asm volatile ("jsr a6@(-48)"
        : "=r" (result), "+r" (a0), "+r" (a1)
        : "r" (a6)
        : "d1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline BOOL fw_tb_AttachWindow(struct Library *base, struct Window *win, APTR strip, ULONG dockEdge)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    register APTR a1 __asm("a1") = strip;
    register ULONG d0 __asm("d0") = dockEdge;
    __asm volatile ("jsr a6@(-54)"
        : "=r" (result), "+r" (a0), "+r" (a1)
        : "r" (a6), "0" (d0)
        : "d1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline BOOL fw_tb_DetachWindow(struct Library *base, struct Window *win, ULONG dockEdge)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    register ULONG d0 __asm("d0") = dockEdge;
    __asm volatile ("jsr a6@(-60)"
        : "=r" (result), "+r" (a0)
        : "r" (a6), "0" (d0)
        : "d1", "a1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline ULONG fw_tb_SetTileAttrsA(struct Library *base, APTR strip, ULONG tileID, struct TagItem *tags)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register APTR a0 __asm("a0") = strip;
    register ULONG d0 __asm("d0") = tileID;
    register struct TagItem *a1 __asm("a1") = tags;
    __asm volatile ("jsr a6@(-66)"
        : "=r" (result), "+r" (a0), "+r" (a1)
        : "r" (a6), "0" (d0)
        : "d1", "cc", "memory");
    return result;
}

static inline ULONG fw_tb_GetTileAttrsA(struct Library *base, APTR strip, ULONG tileID, struct TagItem *tags)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register APTR a0 __asm("a0") = strip;
    register ULONG d0 __asm("d0") = tileID;
    register struct TagItem *a1 __asm("a1") = tags;
    __asm volatile ("jsr a6@(-72)"
        : "=r" (result), "+r" (a0), "+r" (a1)
        : "r" (a6), "0" (d0)
        : "d1", "cc", "memory");
    return result;
}

static inline BOOL fw_tb_SetWindowMenu(struct Library *base, struct Window *win, struct Menu *menu, ULONG attachToWindow)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    register struct Menu *a1 __asm("a1") = menu;
    register ULONG d0 __asm("d0") = attachToWindow;
    __asm volatile ("jsr a6@(-78)"
        : "=r" (result), "+r" (a0), "+r" (a1)
        : "r" (a6), "0" (d0)
        : "d1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline BOOL fw_tb_GetWindowMenuMode(struct Library *base, struct Window *win)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    __asm volatile ("jsr a6@(-84)"
        : "=r" (result), "+r" (a0)
        : "r" (a6)
        : "d1", "a1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline BOOL fw_tb_TriggerTile(struct Library *base, struct Window *win, ULONG dockEdge, ULONG tileID)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    register ULONG d0 __asm("d0") = dockEdge;
    register ULONG d1 __asm("d1") = tileID;
    __asm volatile ("jsr a6@(-90)"
        : "=r" (result), "+r" (a0), "+r" (d1)
        : "r" (a6), "0" (d0)
        : "a1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline BOOL fw_tb_GetStripRect(struct Library *base, struct Window *win, ULONG dockEdge, struct IBox *outBox)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    register ULONG d0 __asm("d0") = dockEdge;
    register struct IBox *a1 __asm("a1") = outBox;
    __asm volatile ("jsr a6@(-96)"
        : "=r" (result), "+r" (a0), "+r" (a1)
        : "r" (a6), "0" (d0)
        : "d1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline BOOL fw_tb_SetVisible(struct Library *base, struct Window *win, ULONG dockEdge, ULONG visible)
{
    register ULONG result __asm("d0");
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    register ULONG d0 __asm("d0") = dockEdge;
    register ULONG d1 __asm("d1") = visible;
    __asm volatile ("jsr a6@(-102)"
        : "=r" (result), "+r" (a0), "+r" (d1)
        : "r" (a6), "0" (d0)
        : "a1", "cc", "memory");
    return (BOOL)(result != 0);
}

static inline void fw_tb_RefreshWindowChrome(struct Library *base, struct Window *win)
{
    register void *a6 __asm("a6") = base;
    register struct Window *a0 __asm("a0") = win;
    __asm volatile ("jsr a6@(-108)"
        : "+r" (a0)
        : "r" (a6)
        : "d0", "d1", "a1", "cc", "memory");
}

#endif /* __AMIGA__ */

#endif /* AIWITER_TOOLBAR_MINIMAL_H */
