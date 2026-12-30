#ifndef LIBRARIES_TOOLBAR_H
#define LIBRARIES_TOOLBAR_H

#include "exec/types.h"
#include "utility/tagitem.h"
#include "intuition/intuition.h"

#define TOOLBARNAME     "toolbar.library"
#define TOOLBAR_VERSION 47U

/* Dock edge positions (0..3 are toolbar edges, 4 is window-attached menu bar) */
#define TB_DOCK_TOP     0U
#define TB_DOCK_BOTTOM  1U
#define TB_DOCK_LEFT    2U
#define TB_DOCK_RIGHT   3U
#define TB_DOCK_MENUBAR 4U

/* Default dimensions */
#define TB_MAX_TILES     24
#define TB_MIN_TILE_DIM  12
#define TB_MAX_TILE_DIM  96
#define TB_DEFAULT_TW    32
#define TB_DEFAULT_TH    32
#define TB_DEFAULT_PAD   3
#define TB_DEFAULT_GAP   2
#define TB_MENUBAR_H     20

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
#define TBA_Dummy        (TAG_USER + 0x0007B100U)
#define TBA_DockEdge     (TBA_Dummy + 1U)
#define TBA_TileWidth    (TBA_Dummy + 2U)
#define TBA_TileHeight   (TBA_Dummy + 3U)
#define TBA_Padding      (TBA_Dummy + 4U)
#define TBA_Spacing      (TBA_Dummy + 5U)
#define TBA_Flags        (TBA_Dummy + 6U)
#define TBA_BgColor      (TBA_Dummy + 7U)

/* Tile creation/get/set tags */
#define TBT_Dummy        (TAG_USER + 0x0007B200U)
#define TBT_ID           (TBT_Dummy + 1U)
#define TBT_MenuCode     (TBT_Dummy + 2U)
#define TBT_Flags        (TBT_Dummy + 3U)
#define TBT_GfxType      (TBT_Dummy + 4U)
#define TBT_GfxData      (TBT_Dummy + 5U)
#define TBT_GfxWidth     (TBT_Dummy + 6U)
#define TBT_GfxHeight    (TBT_Dummy + 7U)
#define TBT_Label        (TBT_Dummy + 8U)
#define TBT_Tooltip      (TBT_Dummy + 9U)
#define TBT_AccentColor  (TBT_Dummy + 10U)
#define TBT_Disabled     (TBT_Dummy + 11U)
#define TBT_Checked      (TBT_Dummy + 12U)

/* ReAction window.class extension tags (matching RX_WINDOW_DUMMY = TAG_USER + 0x05025000U) */
#ifndef WINDOW_WindowMenu
#define WINDOW_WindowMenu    (TAG_USER + 0x05025014U)
#define WINDOW_ToolbarTop    (TAG_USER + 0x05025015U)
#define WINDOW_ToolbarBottom (TAG_USER + 0x05025016U)
#define WINDOW_ToolbarLeft   (TAG_USER + 0x05025017U)
#define WINDOW_ToolbarRight  (TAG_USER + 0x05025018U)
#endif

/* Private IntuitionControlA dispatch tags (used by on-disk toolbar.library) */
#define TB_ICTRL_BASE    0x8007B000U
#define TB_ICTRL_OP      (TB_ICTRL_BASE + 1U)
#define TB_ICTRL_ARG0    (TB_ICTRL_BASE + 2U)
#define TB_ICTRL_ARG1    (TB_ICTRL_BASE + 3U)
#define TB_ICTRL_ARG2    (TB_ICTRL_BASE + 4U)
#define TB_ICTRL_ARG3    (TB_ICTRL_BASE + 5U)
#define TB_ICTRL_OUT     (TB_ICTRL_BASE + 6U)

#define TB_OP_CREATE         1U
#define TB_OP_DISPOSE        2U
#define TB_OP_ADDTILE_TAGS   3U
#define TB_OP_ADDTILE_STRUCT 4U
#define TB_OP_ATTACH         5U
#define TB_OP_DETACH         6U
#define TB_OP_SETATTRS       7U
#define TB_OP_GETATTRS       8U
#define TB_OP_SETWINMENU     9U
#define TB_OP_GETWINMENU     10U
#define TB_OP_TRIGGER        11U
#define TB_OP_GETRECT        12U
#define TB_OP_SETVISIBLE     13U
#define TB_OP_REFRESH        14U
#define TB_OP_OPENWINMENU    15U

struct ToolbarTile {
    UWORD tile_id;
    UWORD menu_code;      /* FULLMENUNUM(m,i,s) or MENUNULL (0xFFFF) */
    UWORD flags;          /* TBF_* */
    UWORD gfx_type;       /* TBG_* */
    APTR  gfx_data;       /* ARGB32 ptr, struct Image *, or built-in TBI_* cast to APTR */
    UWORD gfx_w;
    UWORD gfx_h;
    const char *label;
    const char *tooltip;
    ULONG accent_argb;
};

/* Kernel-internal Toolbar & Window-Attached Menu Chrome API */
APTR  win_tb_create(const struct TagItem *tags);
void  win_tb_dispose(APTR strip);
BOOL  win_tb_add_tile_tags(APTR strip, const struct TagItem *tags);
BOOL  win_tb_add_tile_struct(APTR strip, const struct ToolbarTile *tile);
BOOL  win_tb_attach(struct Window *win, APTR strip, ULONG dock_edge);
BOOL  win_tb_detach(struct Window *win, ULONG dock_edge);
ULONG win_tb_set_tile_attrs(APTR strip, UWORD tile_id, const struct TagItem *tags);
ULONG win_tb_get_tile_attrs(APTR strip, UWORD tile_id, const struct TagItem *tags);
BOOL  win_tb_set_window_menu(struct Window *win, struct Menu *menu, BOOL attach_to_win);
BOOL  win_tb_get_window_menu(struct Window *win);
BOOL  win_tb_trigger_tile(struct Window *win, ULONG dock_edge, UWORD tile_id);
BOOL  win_tb_get_strip_rect(struct Window *win, ULONG dock_edge, struct IBox *out_box);
BOOL  win_tb_set_visible(struct Window *win, ULONG dock_edge, BOOL visible);
void  win_tb_refresh(struct Window *win);
ULONG win_tb_ictrl_dispatch(APTR object, const struct TagItem *tags);

void  win_chrome_recalc_borders(struct Window *win);
BOOL  win_chrome_get_rect(struct Window *win, ULONG dock_edge,
                          LONG *ox, LONG *oy, LONG *ow, LONG *oh);
void  win_chrome_draw(struct Window *win, struct RastPort *rp);
BOOL  win_chrome_handle_click(struct Window *win, LONG mx, LONG my, UWORD qual);
BOOL  win_chrome_handle_release(LONG mx, LONG my, UWORD qual);
BOOL  win_chrome_handle_hover(LONG mx, LONG my);
void  win_chrome_on_window_close(struct Window *win);

/* Shared helpers exported by win_toolbar_core.c for ribbon_toolbar_core.c */
void  win_tb_draw_builtin_icon(struct RastPort *rp, ULONG id, LONG x, LONG y,
                               LONG w, LONG h, ULONG acc, BOOL disabled);
void  win_tb_post_event(struct Window *win, ULONG cls, UWORD code, UWORD qual);
void  win_tb_sync_menu_check(struct Window *win, UWORD menu_code);

#ifndef PFS3_FREESTANDING
typedef void (*win_tb_host_event_fn)(struct Window *win, ULONG ev_class, UWORD code, UWORD qual);
typedef void (*win_tb_host_menu_open_fn)(struct Window *win, int menu_idx);
void win_tb_set_host_event_sink(win_tb_host_event_fn ev_fn, win_tb_host_menu_open_fn menu_fn);
#endif

#endif /* LIBRARIES_TOOLBAR_H */
