#ifndef NDK_LIBRARIES_RIBBON_H
#define NDK_LIBRARIES_RIBBON_H

/*
** $VER: ribbon.h 47.1 (29.12.2026)
** Clean-room Tabbed Icon/Text Toolbar & MS Word-Style Ribbon Library
*/

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#ifndef INTUITION_INTUITION_H
#include <intuition/intuition.h>
#endif

#define RIBBONNAME     "ribbon.library"
#define RIBBON_VERSION 47U

/* Display modes */
#define RBM_RIBBON     0U
#define RBM_TABBED     1U

/* Dock edges */
#define RB_DOCK_TOP    0U
#define RB_DOCK_BOTTOM 1U

/* Display styles (RBM_TABBED and item overrides) */
#define RBS_ICON_TEXT_BELOW 0U
#define RBS_ICON_TEXT_RIGHT 1U
#define RBS_ICON_ONLY       2U
#define RBS_TEXT_ONLY       3U

/* Ribbon item layouts (inside RBM_RIBBON groups) */
#define RBL_LARGE       0U
#define RBL_SMALL_STACK 1U
#define RBL_SMALL_ICON  2U
#define RBL_TEXT_ONLY   3U

/* Capacity limits */
#define RB_MAX_TABS     10
#define RB_MAX_GROUPS    8
#define RB_MAX_ITEMS    48

/* Fixed geometry */
#define RB_TAB_BAR_H      22
#define RB_RIBBON_BODY_H  50
#define RB_GROUP_FOOTER_H 14
#define RB_RIBBON_TOTAL_H 86
#define RB_TABBED_DEF_ROW 34
#define RB_TABBED_TOTAL_H 56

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

/* Ribbon creation/get/set tags */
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

/* Tab creation tags */
#define RBT_Dummy          (TAG_USER + 0x0007C200UL)
#define RBT_ID             (RBT_Dummy + 1UL)
#define RBT_Label          (RBT_Dummy + 2UL)
#define RBT_GfxType        (RBT_Dummy + 3UL)
#define RBT_GfxData        (RBT_Dummy + 4UL)
#define RBT_Flags          (RBT_Dummy + 5UL)
#define RBT_AccentColor    (RBT_Dummy + 6UL)
#define RBT_Tooltip        (RBT_Dummy + 7UL)

/* Group creation tags */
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

#endif /* NDK_LIBRARIES_RIBBON_H */
