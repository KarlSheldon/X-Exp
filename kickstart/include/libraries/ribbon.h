#ifndef LIBRARIES_RIBBON_H
#define LIBRARIES_RIBBON_H

/* Clean-room ribbon.library v47.1 — Tabbed Icon/Text Toolbars & MS Word-Style Ribbons */

#include "exec/types.h"
#include "utility/tagitem.h"
#include "intuition/intuition.h"

#define RIBBONNAME     "ribbon.library"
#define RIBBON_VERSION 47U

/* Ribbon display modes */
#define RBM_RIBBON     0U
#define RBM_TABBED     1U

/* Dock edges (matches TB_DOCK_TOP / TB_DOCK_BOTTOM) */
#define RB_DOCK_TOP    0U
#define RB_DOCK_BOTTOM 1U

/* Display styles (RBM_TABBED and item rendering overrides) */
#define RBS_ICON_TEXT_BELOW 0U
#define RBS_ICON_TEXT_RIGHT 1U
#define RBS_ICON_ONLY       2U
#define RBS_TEXT_ONLY       3U

/* Ribbon item layouts (inside RBM_RIBBON groups) */
#define RBL_LARGE       0U  /* Full-height 24x24 icon on top + centered label below */
#define RBL_SMALL_STACK 1U  /* Compact 14x14 icon + right label, auto-stacked 2-3 rows */
#define RBL_SMALL_ICON  2U  /* Compact 22x22 icon-only tile, auto-stacked 2 rows */
#define RBL_TEXT_ONLY   3U  /* Text-only button/pill, auto-stacked 2 rows */

/* Capacity limits */
#define RB_MAX_TABS     10
#define RB_MAX_GROUPS    8
#define RB_MAX_ITEMS    48

/* Fixed geometry (keeps BorderTop <= 127 even with 20px title + 20px menu bar) */
#define RB_TAB_BAR_H      22
#define RB_RIBBON_BODY_H  50
#define RB_GROUP_FOOTER_H 14
#define RB_RIBBON_TOTAL_H (RB_TAB_BAR_H + RB_RIBBON_BODY_H + RB_GROUP_FOOTER_H) /* 86 */
#define RB_TABBED_DEF_ROW 34
#define RB_TABBED_TOTAL_H (RB_TAB_BAR_H + RB_TABBED_DEF_ROW)                     /* 56 */

/* Ribbon flags */
#define RBAF_COLLAPSIBLE   0x0001U
#define RBAF_COLLAPSED     0x0002U
#define RBAF_SHOWTOOLTIPS  0x0004U
#define RBAF_SHOWGROUPCAPS 0x0008U

/* Tab flags */
#define RBTF_DISABLED      0x0001U
#define RBTF_APPBUTTON     0x0002U
#define RBTF_CONTEXTUAL    0x0004U
#define RBTF_NOTIFY        0x0008U

/* Item flags */
#define RBF_SEPARATOR      0x0001U
#define RBF_DISABLED       0x0002U
#define RBF_TOGGLE         0x0004U
#define RBF_CHECKED        0x0008U
#define RBF_DROPDOWN       0x0010U
#define RBF_SHOWLABEL      0x0020U

/* Graphic types */
#define RBG_NONE           0U
#define RBG_ARGB32         1U
#define RBG_IMAGE          2U
#define RBG_BUILTIN        3U

/* Built-in procedural GlowIcon glyph IDs (1..24 match toolbar.h TBI_*) */
#define RBI_NEW            1U
#define RBI_OPEN           2U
#define RBI_SAVE           3U
#define RBI_PRINT          4U
#define RBI_CUT            5U
#define RBI_COPY           6U
#define RBI_PASTE          7U
#define RBI_UNDO           8U
#define RBI_REDO           9U
#define RBI_SEARCH         10U
#define RBI_ZOOMIN         11U
#define RBI_ZOOMOUT        12U
#define RBI_INFO           13U
#define RBI_PREFS          14U
#define RBI_RUN            15U
#define RBI_STOP           16U
#define RBI_LEFT           17U
#define RBI_RIGHT          18U
#define RBI_UP             19U
#define RBI_DOWN           20U
#define RBI_HOME           21U
#define RBI_HELP           22U
#define RBI_CLOSE          23U
#define RBI_FOLDER         24U

/* Office / MS Word procedural glyphs (25..44) */
#define RBI_BOLD           25U
#define RBI_ITALIC         26U
#define RBI_UNDERLINE      27U
#define RBI_STRIKE         28U
#define RBI_ALIGN_LEFT     29U
#define RBI_ALIGN_CENTER   30U
#define RBI_ALIGN_RIGHT    31U
#define RBI_ALIGN_JUSTIFY  32U
#define RBI_BULLETS        33U
#define RBI_NUMBERS        34U
#define RBI_FONTCOLOR      35U
#define RBI_HIGHLIGHT      36U
#define RBI_TABLE          37U
#define RBI_PICTURE        38U
#define RBI_LINK           39U
#define RBI_CHART          40U
#define RBI_PAGESETUP      41U
#define RBI_COLUMNS        42U
#define RBI_SPELLCHECK     43U
#define RBI_RULER          44U

/* Ribbon creation/get/set tags (RB_CreateA / RB_SetAttrsA / RB_GetAttrsA) */
#define RBA_Dummy          (TAG_USER + 0x0007C100UL)
#define RBA_Mode           (RBA_Dummy + 1UL)
#define RBA_DockEdge       (RBA_Dummy + 2UL)
#define RBA_DisplayStyle   (RBA_Dummy + 3UL)
#define RBA_Height         (RBA_Dummy + 4UL)
#define RBA_BgColor        (RBA_Dummy + 5UL)
#define RBA_AccentColor    (RBA_Dummy + 6UL)
#define RBA_Collapsed      (RBA_Dummy + 7UL)
#define RBA_Collapsible    (RBA_Dummy + 8UL)
#define RBA_ShowTooltips   (RBA_Dummy + 9UL)
#define RBA_Visible        (RBA_Dummy + 10UL)
#define RBA_ActiveTab      (RBA_Dummy + 11UL)
#define RBA_TabCount       (RBA_Dummy + 12UL)
#define RBA_Flags          (RBA_Dummy + 13UL)

/* Tab creation tags (RB_AddTabA) */
#define RBT_Dummy          (TAG_USER + 0x0007C200UL)
#define RBT_ID             (RBT_Dummy + 1UL)
#define RBT_Label          (RBT_Dummy + 2UL)
#define RBT_GfxType        (RBT_Dummy + 3UL)
#define RBT_GfxData        (RBT_Dummy + 4UL)
#define RBT_Flags          (RBT_Dummy + 5UL)
#define RBT_AccentColor    (RBT_Dummy + 6UL)
#define RBT_Tooltip        (RBT_Dummy + 7UL)

/* Group creation tags (RB_AddGroupA) */
#define RBG_Dummy          (TAG_USER + 0x0007C300UL)
#define RBG_ID             (RBG_Dummy + 1UL)
#define RBG_Label          (RBG_Dummy + 2UL)
#define RBG_Flags          (RBG_Dummy + 3UL)

/* Item creation/get/set tags */
#define RBI_Dummy          (TAG_USER + 0x0007C400UL)
#define RBI_ID             (RBI_Dummy + 1UL)
#define RBI_MenuCode       (RBI_Dummy + 2UL)
#define RBI_Layout         (RBI_Dummy + 3UL)
#define RBI_Flags          (RBI_Dummy + 4UL)
#define RBI_RadioGroup     (RBI_Dummy + 5UL)
#define RBI_GfxType        (RBI_Dummy + 6UL)
#define RBI_GfxData        (RBI_Dummy + 7UL)
#define RBI_GfxWidth       (RBI_Dummy + 8UL)
#define RBI_GfxHeight      (RBI_Dummy + 9UL)
#define RBI_Label          (RBI_Dummy + 10UL)
#define RBI_Tooltip        (RBI_Dummy + 11UL)
#define RBI_AccentColor    (RBI_Dummy + 12UL)
#define RBI_MinWidth       (RBI_Dummy + 13UL)
#define RBI_Disabled       (RBI_Dummy + 14UL)
#define RBI_Checked        (RBI_Dummy + 15UL)

/* Private IntuitionControlA dispatch tags (used by on-disk ribbon.library) */
#define RB_ICTRL_BASE      0x8007C000UL
#define RB_ICTRL_OP        (RB_ICTRL_BASE + 1UL)
#define RB_ICTRL_ARG0      (RB_ICTRL_BASE + 2UL)
#define RB_ICTRL_ARG1      (RB_ICTRL_BASE + 3UL)
#define RB_ICTRL_ARG2      (RB_ICTRL_BASE + 4UL)
#define RB_ICTRL_ARG3      (RB_ICTRL_BASE + 5UL)
#define RB_ICTRL_OUT       (RB_ICTRL_BASE + 6UL)

#define RB_OP_CREATE         1U
#define RB_OP_DISPOSE        2U
#define RB_OP_ADDTAB         3U
#define RB_OP_REMOVETAB      4U
#define RB_OP_ADDGROUP       5U
#define RB_OP_ADDITEM_TAGS   6U
#define RB_OP_ADDITEM_STRUCT 7U
#define RB_OP_ATTACH         8U
#define RB_OP_DETACH         9U
#define RB_OP_SETACTIVETAB   10U
#define RB_OP_GETACTIVETAB   11U
#define RB_OP_SETCOLLAPSED   12U
#define RB_OP_ISCOLLAPSED    13U
#define RB_OP_SETITEMATTRS   14U
#define RB_OP_GETITEMATTRS   15U
#define RB_OP_SETATTRS       16U
#define RB_OP_GETATTRS       17U
#define RB_OP_TRIGGER        18U
#define RB_OP_GETRECT        19U
#define RB_OP_REFRESH        20U

struct RibbonItem {
    UWORD item_id;
    UWORD menu_code;
    UWORD layout;
    UWORD flags;
    UWORD radio_group;
    UWORD gfx_type;
    APTR  gfx_data;
    UWORD gfx_w;
    UWORD gfx_h;
    UWORD min_w;
    const char *label;
    const char *tooltip;
    ULONG accent_argb;
};

/* Kernel-internal ribbon.library API */
APTR  win_rb_create(const struct TagItem *tags);
void  win_rb_dispose(APTR rb);
LONG  win_rb_add_tab(APTR rb, const struct TagItem *tags);
BOOL  win_rb_remove_tab(APTR rb, UWORD tab_id);
LONG  win_rb_add_group(APTR rb, UWORD tab_id, const struct TagItem *tags);
BOOL  win_rb_add_item_tags(APTR rb, UWORD tab_id, UWORD group_id, const struct TagItem *tags);
BOOL  win_rb_add_item_struct(APTR rb, UWORD tab_id, UWORD group_id, const struct RibbonItem *item);
BOOL  win_rb_attach(struct Window *win, APTR rb, ULONG dock_edge);
BOOL  win_rb_detach(struct Window *win, ULONG dock_edge);
BOOL  win_rb_set_active_tab(APTR rb, UWORD tab_id);
UWORD win_rb_get_active_tab(APTR rb);
BOOL  win_rb_set_collapsed(APTR rb, BOOL collapsed);
BOOL  win_rb_is_collapsed(APTR rb);
ULONG win_rb_set_item_attrs(APTR rb, UWORD item_id, const struct TagItem *tags);
ULONG win_rb_get_item_attrs(APTR rb, UWORD item_id, const struct TagItem *tags);
ULONG win_rb_set_attrs(APTR rb, const struct TagItem *tags);
ULONG win_rb_get_attrs(APTR rb, const struct TagItem *tags);
BOOL  win_rb_trigger_item(struct Window *win, ULONG dock_edge, UWORD item_id);
BOOL  win_rb_get_rect(struct Window *win, ULONG dock_edge, struct IBox *out_box);
void  win_rb_refresh(struct Window *win);
ULONG win_rb_ictrl_dispatch(APTR object, const struct TagItem *tags);

/* Chrome integration hooks called by win_toolbar_core.c */
BOOL  win_rb_is_ribbon(APTR p);
WORD  win_rb_thickness(APTR p);
void  win_rb_draw(struct Window *win, APTR p, struct RastPort *rp,
                  LONG sx, LONG sy, LONG rw, LONG rh,
                  const char **out_tip, LONG *out_tip_x, LONG *out_tip_y);
BOOL  win_rb_handle_click(struct Window *win, APTR p, ULONG edge, LONG mx, LONG my, UWORD qual);
BOOL  win_rb_handle_release(LONG mx, LONG my, UWORD qual);
BOOL  win_rb_handle_hover(struct Window *win, APTR p, ULONG edge, LONG mx, LONG my, BOOL *out_changed);
void  win_rb_on_window_close(struct Window *win);

#endif /* LIBRARIES_RIBBON_H */
