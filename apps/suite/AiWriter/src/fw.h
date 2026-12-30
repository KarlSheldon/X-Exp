#ifndef AIWITER_FW_H
#define AIWITER_FW_H

#include <stddef.h>
#include <stdint.h>
#include "outline_font.h"

#define FW_APP_NAME  "AiWriter"
#define FW_VERSION   "1.0"
#define FW_DATE      "29.12.2026"

/* Display / screen modes */
enum {
    FW_DISP_AUTO = 0,
    FW_DISP_WB   = 1,
    FW_DISP_RTG  = 2,
    FW_DISP_AGA  = 3,
    FW_DISP_CL   = 4,
    FW_DISP_CN   = 5
};

/* Fonts */
enum {
    FW_FONT_SOFTSERIF = 0,
    FW_FONT_SOFTSANS  = 1,
    FW_FONT_TOPAZ     = 2,
    FW_FONT_COURIER   = 3,
    FW_FONT_COUNT     = 4
};

/* Text style bitflags */
#define FW_STYLE_BOLD      0x01U
#define FW_STYLE_ITALIC    0x02U
#define FW_STYLE_UNDERLINE 0x04U
#define FW_STYLE_DBLUNDER  0x08U
#define FW_STYLE_STRIKE    0x10U

/* Text vertical position */
enum {
    FW_POS_NORMAL = 0,
    FW_POS_SUPER  = 1,
    FW_POS_SUB    = 2
};

/* Text case mode */
enum {
    FW_CASE_NORMAL    = 0,
    FW_CASE_SMALLCAPS = 1,
    FW_CASE_ALLCAPS   = 2
};

/* Text / graphic colors (0..7) */
enum {
    FW_COL_BLACK  = 0,
    FW_COL_BLUE   = 1,
    FW_COL_RED    = 2,
    FW_COL_GREEN  = 3,
    FW_COL_PURPLE = 4,
    FW_COL_ORANGE = 5,
    FW_COL_GREY   = 6,
    FW_COL_WHITE  = 7,
    FW_COL_COUNT  = 8
};

/* Tab stop alignments */
enum {
    FW_TAB_LEFT    = 0,
    FW_TAB_RIGHT   = 1,
    FW_TAB_CENTER  = 2,
    FW_TAB_DECIMAL = 3
};

/* Paragraph alignments */
enum {
    FW_ALIGN_LEFT   = 0,
    FW_ALIGN_CENTER = 1,
    FW_ALIGN_RIGHT  = 2,
    FW_ALIGN_FULL   = 3
};

/* Line spacing modes */
enum {
    FW_SPACE_SINGLE = 0,
    FW_SPACE_15     = 1,
    FW_SPACE_DOUBLE = 2,
    FW_SPACE_VAR    = 3
};

/* Units */
enum {
    FW_UNIT_INCH   = 0,
    FW_UNIT_CM     = 1,
    FW_UNIT_POINTS = 2
};

/* Document editable sections */
enum {
    FW_SEC_BODY    = 0,
    FW_SEC_LMASTER = 1,
    FW_SEC_RMASTER = 2,
    FW_SEC_HEADER  = 3,
    FW_SEC_FOOTER  = 4,
    FW_SEC_COUNT   = 5
};

/* Active drawing / editing tools */
enum {
    FW_TOOL_TEXT   = 0,
    FW_TOOL_SELECT = 1,
    FW_TOOL_LINE   = 2,
    FW_TOOL_ORTHO  = 3,
    FW_TOOL_BOX    = 4,
    FW_TOOL_OVAL   = 5,
    FW_TOOL_CROP   = 6
};

/* Graphic object types */
enum {
    FW_GFX_LINE      = 0,
    FW_GFX_ORTHOLINE = 1,
    FW_GFX_BOX       = 2,
    FW_GFX_ROUND_BOX = 3,
    FW_GFX_OVAL      = 4,
    FW_GFX_ILBM      = 5
};

/* Coordinates are in 1/10 point ("decipoints"): 1 inch = 720, 1 pt = 10 */
#define FW_INCH_DP  720
#define FW_PT_DP    10

#define FW_MAX_ATTRS  256
#define FW_MAX_STYLES 24
#define FW_MAX_TABS   16
#define FW_MAX_UNDO   32

/* Field delimiters inside paragraph text */
#define FW_FIELD_START '\x01'
#define FW_FIELD_END   '\x02'

/* Modal requester IDs */
enum {
    FW_DLG_NONE = 0,
    FW_DLG_FILE_OPEN,
    FW_DLG_FILE_SAVE,
    FW_DLG_FILE_ILBM,
    FW_DLG_FILE_MERGE,
    FW_DLG_FILE_AREXX,
    FW_DLG_PAGE_SETUP,
    FW_DLG_TYPE_SPECS,
    FW_DLG_PARAGRAPH,
    FW_DLG_FIND,
    FW_DLG_SPELLER,
    FW_DLG_THESAURUS,
    FW_DLG_STATS,
    FW_DLG_PRINT,
    FW_DLG_STYLES,
    FW_DLG_PREFS,
    FW_DLG_ABOUT,
    FW_DLG_HELP,
    FW_DLG_GOTO,
    FW_DLG_MERGE_FIELD,
    FW_DLG_GFX_SETTINGS,
    FW_DLG_FILE_FONT,
    FW_DLG_FONT_PICKER,
    FW_DLG_FILE_SAVE_DOCX,
    FW_DLG_FILE_SAVE_RTF,
    FW_DLG_FILE_EXPORT_PDF,
    FW_DLG_FILE_SAVE_ODT,
    FW_DLG_FILE_SAVE_HTML,
    FW_DLG_FILE_SAVE_MD,
    FW_DLG_FILE_SAVE_GUIDE,
    FW_DLG_FILE_IMPORT_ANY,
    FW_DLG_FILE_IMPORT_TEXT,
    FW_DLG_FILE_IMPORT_TABLE,
    FW_DLG_CLIPBOARD,
    FW_DLG_PASTE_SPECIAL,
    FW_DLG_FILE_CLIP_IMPORT,
    FW_DLG_FILE_CLIP_EXPORT,
    FW_DLG_AREXX_CONSOLE,
    FW_DLG_FILE_AREXX_SAVE
};

/* Table row flags stored in FwParaFmt.table_flags (SWRT byte 23) */
#define FW_TBL_ROW    0x01U
#define FW_TBL_HEADER 0x02U
#define FW_TBL_ALT    0x04U
#define FW_TBL_LAST   0x08U

/* Display zoom fit modes */
enum {
    FW_FIT_NONE  = 0,
    FW_FIT_WIDTH = 1,
    FW_FIT_PAGE  = 2
};

/* Tabbed toolbar pages */
enum {
    FW_TBTAB_ACTION = 0,
    FW_TBTAB_FORMAT = 1,
    FW_TBTAB_DRAW   = 2
};

/* Unified Command IDs (1:1 with menus, toolbar.library tiles, keys & ARexx) */
enum {
    FW_CMD_NONE = 0,
    /* Project menu (100..139) */
    FW_CMD_NEW = 101,
    FW_CMD_OPEN,
    FW_CMD_SAVE,
    FW_CMD_SAVEAS,
    FW_CMD_EXPORT_ASCII,
    FW_CMD_EXPORT_FTXT,
    FW_CMD_EXPORT_RTF,
    FW_CMD_EXPORT_PS,
    FW_CMD_PRINT,
    FW_CMD_PRINT_MERGE,
    FW_CMD_PAGE_SETUP,
    FW_CMD_PREFS_DISPLAY,
    FW_CMD_PREFS_ASCII,
    FW_CMD_PREFS_SPELLER,
    FW_CMD_ABOUT,
    FW_CMD_QUIT,
    FW_CMD_SAVE_DOCX,
    FW_CMD_SAVE_RTF,
    FW_CMD_EXPORT_PDF,
    FW_CMD_SAVE_ODT,
    FW_CMD_SAVE_HTML,
    FW_CMD_SAVE_MD,
    FW_CMD_SAVE_GUIDE,
    FW_CMD_IMPORT_FILE,
    FW_CMD_IMPORT_TEXT,
    FW_CMD_IMPORT_TABLE,

    /* Edit menu (200..229) */
    FW_CMD_UNDO = 201,
    FW_CMD_CUT,
    FW_CMD_COPY,
    FW_CMD_PASTE,
    FW_CMD_CLEAR,
    FW_CMD_SELECT_ALL,
    FW_CMD_INSERT_DATE,
    FW_CMD_INSERT_TIME,
    FW_CMD_INSERT_PAGENO,
    FW_CMD_INSERT_MERGE,
    FW_CMD_UPDATE_DATE,
    FW_CMD_UPDATE_TIME,
    FW_CMD_UPDATE_MERGE,
    FW_CMD_COPY_RULER,
    FW_CMD_PASTE_RULER,
    FW_CMD_PASTE_PLAIN,
    FW_CMD_CLIP_UNIT_CYCLE,
    FW_CMD_CLIP_CLEAR,
    FW_CMD_CLIP_MANAGER,
    FW_CMD_PASTE_SPECIAL,
    FW_CMD_PASTE_STYLE,
    FW_CMD_PASTE_TABLE,
    FW_CMD_PASTE_SMART,
    FW_CMD_COPY_APPEND,
    FW_CMD_CUT_APPEND,
    FW_CMD_COPY_AS_PLAIN,
    FW_CMD_COPY_AS_HTML,
    FW_CMD_COPY_AS_MD,
    FW_CMD_COPY_AS_RTF,
    FW_CMD_CLIP_IMPORT_FILE,
    FW_CMD_CLIP_EXPORT_FILE,
    FW_CMD_CLIP_UNIT_0,
    FW_CMD_CLIP_UNIT_1,
    FW_CMD_CLIP_UNIT_2,
    FW_CMD_CLIP_UNIT_3,
    FW_CMD_CLIP_UNIT_4,
    FW_CMD_CLIP_UNIT_5,
    FW_CMD_CLIP_UNIT_6,
    FW_CMD_CLIP_UNIT_7,
    FW_CMD_CLIP_UNIT_8,
    FW_CMD_CLIP_UNIT_9,

    /* Page menu (300..329) */
    FW_CMD_VIEW_50 = 301,
    FW_CMD_VIEW_75,
    FW_CMD_VIEW_100,
    FW_CMD_VIEW_150,
    FW_CMD_VIEW_200,
    FW_CMD_ZOOM_IN,
    FW_CMD_ZOOM_OUT,
    FW_CMD_INSERT_PB,
    FW_CMD_REMOVE_PB,
    FW_CMD_GOTO_PAGE,
    FW_CMD_GOTO_SEL,
    FW_CMD_SEC_BODY,
    FW_CMD_SEC_LMASTER,
    FW_CMD_SEC_RMASTER,
    FW_CMD_SEC_HEADER,
    FW_CMD_SEC_FOOTER,
    FW_CMD_CYCLE_RULER,
    FW_CMD_VIEW_25,
    FW_CMD_VIEW_125,
    FW_CMD_VIEW_300,
    FW_CMD_VIEW_400,
    FW_CMD_VIEW_FIT_WIDTH,
    FW_CMD_VIEW_FIT_PAGE,
    FW_CMD_DPI_CYCLE,
    FW_CMD_TOGGLE_TB_ACTION,
    FW_CMD_TOGGLE_TB_FORMAT,
    FW_CMD_TOGGLE_TB_DRAW,
    FW_CMD_TB_SHOW_ALL,
    FW_CMD_TB_HIDE_ALL,
    FW_CMD_TOGGLE_TB_TABBED,
    FW_CMD_TB_TAB_ACTION,
    FW_CMD_TB_TAB_FORMAT,
    FW_CMD_TB_TAB_DRAW,

    /* Text menu (400..449) */
    FW_CMD_FONT_SERIF = 401,
    FW_CMD_FONT_SANS,
    FW_CMD_FONT_TOPAZ,
    FW_CMD_FONT_COURIER,
    FW_CMD_SIZE_8,
    FW_CMD_SIZE_10,
    FW_CMD_SIZE_12,
    FW_CMD_SIZE_14,
    FW_CMD_SIZE_18,
    FW_CMD_SIZE_24,
    FW_CMD_SIZE_36,
    FW_CMD_STYLE_NORMAL,
    FW_CMD_STYLE_BOLD,
    FW_CMD_STYLE_ITALIC,
    FW_CMD_STYLE_UNDER,
    FW_CMD_STYLE_DBLUNDER,
    FW_CMD_STYLE_STRIKE,
    FW_CMD_POS_NORMAL,
    FW_CMD_POS_SUPER,
    FW_CMD_POS_SUB,
    FW_CMD_WIDTH_80,
    FW_CMD_WIDTH_100,
    FW_CMD_WIDTH_125,
    FW_CMD_CASE_NORMAL,
    FW_CMD_CASE_SMALLCAPS,
    FW_CMD_CASE_ALLCAPS,
    FW_CMD_COL_BLACK,
    FW_CMD_COL_BLUE,
    FW_CMD_COL_RED,
    FW_CMD_COL_GREEN,
    FW_CMD_COL_PURPLE,
    FW_CMD_COL_ORANGE,
    FW_CMD_OBLIQUE_10,
    FW_CMD_OBLIQUE_15,
    FW_CMD_OBLIQUE_20,
    FW_CMD_ALIGN_LEFT,
    FW_CMD_ALIGN_CENTER,
    FW_CMD_ALIGN_RIGHT,
    FW_CMD_ALIGN_FULL,
    FW_CMD_SPACE_SINGLE,
    FW_CMD_SPACE_15,
    FW_CMD_SPACE_DOUBLE,
    FW_CMD_SPACE_VAR,
    FW_CMD_HYPHEN_TOGGLE,
    FW_CMD_TYPE_SPECS,
    FW_CMD_PARAGRAPH,
    FW_CMD_FONT_OPEN,
    FW_CMD_FONT_PICKER,
    FW_CMD_FONT_WORKBENCH,

    /* Graphics menu (500..529) */
    FW_CMD_TOOL_TEXT = 501,
    FW_CMD_TOOL_SELECT,
    FW_CMD_TOOL_LINE,
    FW_CMD_TOOL_ORTHO,
    FW_CMD_TOOL_BOX,
    FW_CMD_TOOL_OVAL,
    FW_CMD_TOOL_CROP,
    FW_CMD_INSERT_ILBM,
    FW_CMD_GFX_SETTINGS,
    FW_CMD_GFX_FRONT,
    FW_CMD_GFX_BACK,
    FW_CMD_GFX_LOCK,
    FW_CMD_GFX_UNLOCK,
    FW_CMD_GFX_DELETE,

    /* Extras menu (600..629) */
    FW_CMD_FIND = 601,
    FW_CMD_REPLACE,
    FW_CMD_SPELLER,
    FW_CMD_THESAURUS,
    FW_CMD_SORT_ASC,
    FW_CMD_SORT_DESC,
    FW_CMD_STATS,
    FW_CMD_HELP,
    FW_CMD_TOGGLE_LIVE_SPELL,
    FW_CMD_SPELL_CHECK_NOW,
    FW_CMD_SPELL_CLEAR_MARKS,

    /* Styles menu (700..729) */
    FW_CMD_STYLE_DEFINE = 701,
    FW_CMD_OUTLINE_PROMOTE,
    FW_CMD_OUTLINE_DEMOTE,
    FW_CMD_APPLY_STYLE_0 = 710, /* +0..+23 */

    /* ARexx menu (800..829) */
    FW_CMD_AREXX_OTHER = 801,
    FW_CMD_AREXX_M1,
    FW_CMD_AREXX_M2,
    FW_CMD_AREXX_M3,
    FW_CMD_AREXX_M4,
    FW_CMD_AREXX_M5,
    FW_CMD_AREXX_CONSOLE,
    FW_CMD_AREXX_REC_TOGGLE,
    FW_CMD_AREXX_REC_PLAY,
    FW_CMD_AREXX_REC_SAVE,

    /* Dynamic loaded font selection (850..881) */
    FW_CMD_SELECT_FONT_0 = 850
};

/* Extended cursor navigation kinds */
enum {
    FW_MOVE_CHAR_LEFT = 0,
    FW_MOVE_CHAR_RIGHT,
    FW_MOVE_LINE_UP,
    FW_MOVE_LINE_DOWN,
    FW_MOVE_WORD_LEFT,
    FW_MOVE_WORD_RIGHT,
    FW_MOVE_SENT_LEFT,
    FW_MOVE_SENT_RIGHT,
    FW_MOVE_PARA_UP,
    FW_MOVE_PARA_DOWN,
    FW_MOVE_LINE_START,
    FW_MOVE_LINE_END,
    FW_MOVE_DOC_START,
    FW_MOVE_DOC_END
};

typedef struct FwTextAttr {
    uint8_t font_id;
    uint8_t size_pt;
    uint8_t leading_pt;   /* 0 = auto, else explicit pt for FW_SPACE_VAR */
    uint8_t style_flags;
    uint8_t position;
    uint8_t width_pct;    /* 80, 100, 125 */
    uint8_t case_mode;
    uint8_t color_idx;
    uint8_t oblique_pct;  /* 0, 10, 15, 20 */
    uint8_t pad[3];
} FwTextAttr;

typedef struct FwAttrTable {
    FwTextAttr items[FW_MAX_ATTRS];
    int count;
} FwAttrTable;

typedef struct FwTabStop {
    int32_t pos_dp;
    uint8_t align;
    uint8_t pad[3];
} FwTabStop;

typedef struct FwParaFmt {
    int32_t left_margin;
    int32_t right_margin;
    int32_t first_indent;
    int32_t hot_zone;
    uint8_t align;
    uint8_t spacing;
    uint8_t hyphen_on;
    uint8_t page_break_before;
    uint8_t style_id;
    uint8_t outline_level; /* 0=body, 1..4 outline level */
    uint8_t tab_count;
    uint8_t table_flags;   /* FW_TBL_* bitflags (SWRT byte 23) */
    FwTabStop tabs[FW_MAX_TABS];
} FwParaFmt;

typedef struct FwParagraph {
    char    *text;
    uint8_t *attr_ids;
    int      len;
    int      cap;
    FwParaFmt fmt;
} FwParagraph;

typedef struct FwSection {
    FwParagraph *paras;
    int count;
    int cap;
} FwSection;

typedef struct FwStyleDef {
    char name[32];
    FwTextAttr attr;
    FwParaFmt fmt;
} FwStyleDef;

typedef struct FwGraphic {
    int      id;
    uint8_t  type;
    int8_t   page_idx;   /* >=0 body page, -1 L-Master, -2 R-Master */
    uint8_t  filled;
    uint8_t  arrow_end;
    uint8_t  locked;
    uint8_t  selected;
    uint8_t  line_width;
    uint8_t  stroke_color;
    uint8_t  fill_color;
    int32_t  x, y, w, h; /* 1/10 pt */
    int32_t  z_order;
    int32_t  crop_l, crop_t, crop_r, crop_b; /* pixels or 0 */
    char     ilbm_path[256];
    uint8_t *ilbm_raw;
    size_t   ilbm_raw_len;
    uint32_t *argb;
    int      img_w;
    int      img_h;
} FwGraphic;

typedef struct FwPageSetup {
    int32_t page_w;      /* Letter = 6120, A4 = 5950, Legal = 6120 */
    int32_t page_h;      /* Letter = 7920, A4 = 8420, Legal = 10080 */
    uint8_t landscape;
    uint8_t columns;     /* 1..4 */
    uint8_t title_page;
    uint8_t facing_pages;
    int32_t margin_top;
    int32_t margin_bottom;
    int32_t margin_left;
    int32_t margin_right;
    int32_t header_h;
    int32_t footer_h;
    int32_t col_gap;
    int32_t first_page_num;
} FwPageSetup;

typedef struct FwPrefs {
    uint8_t units;
    uint8_t ruler_mode;  /* 0=none, 1=top, 2=both */
    uint8_t show_guides;
    uint8_t show_tb_action;
    uint8_t show_tb_format;
    uint8_t show_tb_draw;
    uint8_t tabbed_toolbars;
    uint8_t live_spell;  /* 1 = inline UK spell check while working, 0 = manual after work */
    uint8_t make_backup;
    uint8_t no_icon;
    uint8_t auto_suggest;
    uint8_t hyphen_default;
    uint8_t ascii_wrap_cols;
    int32_t screen_dpi_x;
    int32_t screen_dpi_y;
    uint8_t clip_unit;   /* Amiga clipboard.device unit 0..9 */
    char    doc_drawer[128];
    char    gfx_drawer[128];
    char    macro_drawer[128];
    char    font_drawer[128];
} FwPrefs;

typedef struct FwUndoEntry {
    int sec_idx;
    FwParagraph *paras;
    int count;
    int cur_para;
    int cur_col;
} FwUndoEntry;

typedef struct FwDocStats {
    int pages;
    int paragraphs;
    int lines;
    int words;
    int chars_with_spaces;
    int chars_no_spaces;
    int avg_word_len_x10;
    int graphics;
} FwDocStats;

typedef struct FwDocument {
    char        filename[256];
    int         modified;
    FwPageSetup setup;
    FwAttrTable attrs;
    FwStyleDef  styles[FW_MAX_STYLES];
    int         style_count;
    FwSection   secs[FW_SEC_COUNT];
    int         active_sec;
    int         cur_para;
    int         cur_col;
    int         sel_active;
    int         sel_para;
    int         sel_col;
    FwTextAttr  cur_attr;
    FwParaFmt   copied_ruler;
    int         has_copied_ruler;
    FwGraphic  *gfx;
    int         gfx_count;
    int         gfx_cap;
    int         next_gfx_id;
    int         selected_gfx; /* index in gfx[] or -1 */
    char       *clip_text;
    uint8_t    *clip_attrs;
    FwTextAttr *clip_attr_defs;
    int         clip_attr_count;
    FwParaFmt  *clip_para_fmts;
    int         clip_para_count;
    int         clip_len;
    FwGraphic   clip_gfx;
    int         has_clip_gfx;
    uint32_t    clip_last_hash;
    FwUndoEntry undo[FW_MAX_UNDO];
    int         undo_top;
    int         undo_count;
    int         active_tool;
    uint8_t     active_tab_align;
    char        date_str[32];
    char        time_str[32];
    char        merge_sample[64];
} FwDocument;

/* Layout structures (computed by layout.c) */
typedef struct FwLayoutLine {
    int     sec_idx;
    int     page_idx;
    int     col_idx;
    int     para_idx;
    int     start_col;
    int     end_col;
    int32_t x_dp;       /* left edge of line in page coordinates */
    int32_t y_dp;       /* top edge of line in page coordinates */
    int32_t width_dp;   /* available column line width */
    int32_t height_dp;  /* line box height */
    int32_t ascent_dp;
    uint8_t is_last_in_para;
    int32_t extra_space_dp; /* for full justification */
    int     space_count;
} FwLayoutLine;

typedef struct FwLayout {
    FwLayoutLine *lines;
    int           line_count;
    int           line_cap;
    int           page_count;
    int           dirty;
} FwLayout;

/* Spell checker & Thesaurus */
typedef struct FwSpellDict {
    char  *word_pool;
    char **words;
    int    word_count;
    int    word_cap;
    char **user_words;
    int    user_count;
    int    user_cap;
    char   user_path[256];
    char **thes_keys;
    char **thes_vals;
    int    thes_count;
    int    thes_cap;
    int    loaded;
} FwSpellDict;

/* Directory entry for built-in file requester */
typedef struct FwDirEntry {
    char     name[64];
    int      is_dir;
    uint32_t size;
} FwDirEntry;

/* Runtime options parsed from CLI or Workbench ToolTypes */
typedef struct FwOptions {
    int  display_mode;
    int  req_width;
    int  req_height;
    int  use_toolbar;
    int  use_winmenu;
    int  hide_tb_action;
    int  hide_tb_format;
    int  hide_tb_draw;
    int  init_tabbed_tb;
    int  init_tb_tab;
    int  init_live_spell;
    int  init_check_inline;
    int  batch_stats;
    int  batch_spell;
    int  batch_help;
    int  batch_version;
    int  batch_list_fonts;
    int  init_zoom;
    int  init_fit_mode;
    int  init_dpi_x;
    int  init_dpi_y;
    int  init_clip_unit;
    int  init_open_clip_mgr;
    const char *extra_fonts[8];
    int  extra_font_count;
    const char *extra_wb_fonts[8];
    int  extra_wb_font_count;
    const char *input_file;
    const char *dump_ppm;
    const char *export_ps;
    const char *export_pdf;
    const char *export_docx;
    const char *export_odt;
    const char *export_html;
    const char *export_md;
    const char *export_guide;
    const char *export_csv;
    const char *export_txt;
    const char *export_rtf;
    const char *export_ftxt;
    const char *import_files[8];
    int  import_file_count;
    const char *import_table;
    const char *import_gfx;
    const char *merge_csv;
    const char *merge_out;
    const char *arexx_script;
    const char *arexx_port_opt;
    const char *arexx_cmds[8];
    int  arexx_cmd_count;
    int  init_open_arexx_console;
} FwOptions;

/* Enhanced Clipboard History */
#define FW_CLIP_HIST_MAX 16

enum {
    FW_CLIP_KIND_TEXT   = 0,
    FW_CLIP_KIND_RICH   = 1,
    FW_CLIP_KIND_TABLE  = 2,
    FW_CLIP_KIND_IMAGE  = 3,
    FW_CLIP_KIND_VECTOR = 4
};

enum {
    FW_COPY_AS_PLAIN = 0,
    FW_COPY_AS_HTML  = 1,
    FW_COPY_AS_MD    = 2,
    FW_COPY_AS_RTF   = 3
};

typedef struct FwClipHistItem {
    uint8_t *iff_data;
    size_t   iff_len;
    uint32_t hash;
    uint8_t  kind;
    uint8_t  unit;
    uint8_t  pinned;
    char     preview[44];
} FwClipHistItem;

/* ARexx Console, Variable Store & Macro Recorder */
#define FW_AREXX_LOG_MAX 32
#define FW_AREXX_REC_MAX 128
#define FW_AREXX_VAR_MAX 64

typedef struct FwArexxLogEntry {
    char cmd[96];
    char reply[96];
    int  rc;
} FwArexxLogEntry;

typedef struct FwArexxVar {
    char name[48];
    char val[192];
} FwArexxVar;

/* Hit region for UI mouse handling */
typedef struct FwHitBox {
    int x, y, w, h;
    int kind;
    int param;
} FwHitBox;

#define FW_MAX_HITBOXES 256

/* Complete Application State */
typedef struct FwApp {
    FwDocument  doc;
    FwLayout    layout;
    FwPrefs     prefs;
    FwSpellDict dict;
    FwOptions   opts;

    FwClipHistItem clip_hist[FW_CLIP_HIST_MAX];
    int         clip_hist_count;
    int         clip_hist_scroll;

    /* ARexx host & macro recorder state */
    char        arexx_port_name[48];
    int         arexx_port_active;
    int         arexx_rexxmast_avail;
    int         arexx_gui_locked;
    int         arexx_last_rc;
    char        arexx_last_result[256];
    char        arexx_last_error[160];
    void       *arexx_cur_msg;
    FwArexxLogEntry arexx_log[FW_AREXX_LOG_MAX];
    int         arexx_log_count;
    int         arexx_log_scroll;
    int         arexx_rec_active;
    char        arexx_rec_lines[FW_AREXX_REC_MAX][128];
    int         arexx_rec_count;
    char        arexx_last_find[128];
    FwArexxVar  arexx_vars[FW_AREXX_VAR_MAX];
    int         arexx_var_count;

    int         native_toolbar_active; /* 1 when toolbar.library v47 is active */
    int         active_tb_tab;         /* FW_TBTAB_ACTION/FORMAT/DRAW */
    int         spell_marks_active;    /* 1 when manual inline check marks are shown */
    int         running;
    int         dirty_render;
    int         zoom_pct;   /* 25..400 */
    int         fit_mode;   /* FW_FIT_NONE, FW_FIT_WIDTH, FW_FIT_PAGE */
    int         cur_page;   /* 0-based visible page */
    int         scroll_x;   /* px */
    int         scroll_y;   /* px */
    int         win_w;      /* client canvas width */
    int         win_h;      /* client canvas height */
    uint32_t   *fb;
    size_t      fb_cap;
    char        status_msg[160];
    int         caret_visible;

    /* Interactive drag state */
    int         drag_mode; /* 0=none, 1=text_sel, 2=draw_gfx, 3=move_gfx, 4=resize_gfx, 5=ruler_left, 6=ruler_indent, 7=ruler_right, 8=vscroll, 9=hscroll */
    int         drag_start_x, drag_start_y;
    int         drag_cur_x, drag_cur_y;
    int         drag_gfx_orig_x, drag_gfx_orig_y, drag_gfx_orig_w, drag_gfx_orig_h;
    int         drag_handle;
    int         last_click_para, last_click_col;
    int         hover_x, hover_y;
    int         last_hover_hit;

    /* Active modal requester */
    int         dlg_id;
    int         dlg_focus;
    char        dlg_buf1[256];
    char        dlg_buf2[256];
    char        dlg_buf3[64];
    int         dlg_int1, dlg_int2, dlg_int3, dlg_int4;
    int         dlg_sel_idx;
    char        dlg_items[16][48];
    int         dlg_item_count;
    char        dlg_dir[256];
    FwDirEntry  dlg_files[96];
    int         dlg_file_count;
    int         dlg_file_scroll;
    int         dlg_spell_para;
    int         dlg_spell_col;
    int         dlg_spell_len;
    char        dlg_msg[160];

    /* Cached layout metrics / hit boxes from last render */
    int         page_scr_x, page_scr_y, page_scr_w, page_scr_h;
    int         ruler_x0, ruler_w, ruler_y, vruler_x, vruler_y0, vruler_h;
    int         canvas_x, canvas_y, canvas_w, canvas_h;
    int         content_total_h, content_total_w;
    FwHitBox    hits[FW_MAX_HITBOXES];
    int         hit_count;

    /* Platform callback to sync toolbar.library / title bar */
    void       *plat_ctx;
    void      (*on_chrome_sync)(struct FwApp *app);
    int       (*on_file_dialog)(struct FwApp *app, int save_mode, const char *title,
                                const char *init_dir, char *out_path, size_t out_cap);
    int       (*on_font_dialog)(struct FwApp *app, char *out_name, size_t name_cap,
                                int *out_size, uint8_t *out_style);
} FwApp;

/* Portable helpers */
char *fw_strdup(const char *s);
int   fw_strcasecmp(const char *a, const char *b);
int   fw_strncasecmp(const char *a, const char *b, size_t n);
void  fw_strlcpy(char *dst, const char *src, size_t cap);

static inline uint16_t fw_read_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline uint32_t fw_read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static inline int32_t fw_read_be32s(const uint8_t *p)
{
    return (int32_t)fw_read_be32(p);
}

static inline void fw_write_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)((v >> 8) & 0xFFU);
    p[1] = (uint8_t)(v & 0xFFU);
}

static inline void fw_write_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8)  & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

/* Color palette lookup */
uint32_t fw_color_argb(int color_idx);
const char *fw_font_name(int font_id);
const char *fw_section_name(int sec_idx);

/* doc.c */
void fw_default_attr(FwTextAttr *a);
void fw_default_para_fmt(FwParaFmt *fmt, const FwPageSetup *setup);
void fw_default_page_setup(FwPageSetup *setup);
void fw_default_prefs(FwPrefs *prefs);
int  fw_attr_intern(FwAttrTable *tbl, const FwTextAttr *a);
int  fw_attr_equal(const FwTextAttr *a, const FwTextAttr *b);
void fw_doc_init(FwDocument *doc);
void fw_doc_free(FwDocument *doc);
void fw_doc_clear(FwDocument *doc);
void fw_doc_push_undo(FwDocument *doc);
int  fw_doc_undo(FwDocument *doc);
FwParagraph *fw_sec_add_para(FwSection *sec, int at_idx, const FwParaFmt *fmt);
void fw_sec_remove_para(FwSection *sec, int idx);
void fw_para_insert_bytes(FwParagraph *p, int col, const char *txt, const uint8_t *aids, int n);
void fw_para_delete_range(FwParagraph *p, int col, int n);
void fw_doc_insert_char(FwDocument *doc, char ch);
void fw_doc_insert_text(FwDocument *doc, const char *txt);
void fw_doc_insert_field(FwDocument *doc, const char *field_spec);
void fw_doc_update_fields(FwDocument *doc, const char *kind, const char *new_val);
void fw_doc_split_para(FwDocument *doc);
void fw_doc_backspace(FwDocument *doc);
void fw_doc_delete_char(FwDocument *doc);
int  fw_doc_get_sel(const FwDocument *doc, int *p0, int *c0, int *p1, int *c1);
void fw_doc_clear_sel(FwDocument *doc);
void fw_doc_select_all(FwDocument *doc);
void fw_doc_select_word_at(FwDocument *doc, int para, int col);
void fw_doc_delete_selection(FwDocument *doc);
void fw_doc_copy(FwDocument *doc);
void fw_doc_cut(FwDocument *doc);
void fw_doc_paste(FwDocument *doc);
void fw_doc_apply_attr_to_sel(FwDocument *doc, const FwTextAttr *mask_attr, int mask_bits);
void fw_doc_apply_style(FwDocument *doc, int style_id);
void fw_doc_outline_step(FwDocument *doc, int delta);
void fw_doc_move_cursor(FwDocument *doc, int move_kind, int extend_sel);
int  fw_doc_find(const FwDocument *doc, const char *needle, int start_p, int start_c, int case_sens, int *out_p, int *out_c);
int  fw_doc_replace_all(FwDocument *doc, const char *needle, const char *repl, int case_sens);
void fw_doc_sort_paras(FwDocument *doc, int descending);
void fw_doc_compute_stats(const FwDocument *doc, const FwLayout *lay, FwDocStats *st);
int  fw_doc_add_graphic(FwDocument *doc, const FwGraphic *tpl);
void fw_doc_delete_graphic(FwDocument *doc, int idx);
void fw_doc_gfx_reorder(FwDocument *doc, int idx, int to_front);
void fw_doc_expand_text(const FwDocument *doc, int page_num_1based, const char *in, int len, char *out, int out_cap);
void fw_doc_append_from_doc(FwDocument *dst, const FwDocument *src);

/* Attribute mask bits for fw_doc_apply_attr_to_sel */
#define FW_AMASK_FONT    0x001
#define FW_AMASK_SIZE    0x002
#define FW_AMASK_LEADING 0x004
#define FW_AMASK_STYLE   0x008
#define FW_AMASK_POS     0x010
#define FW_AMASK_WIDTH   0x020
#define FW_AMASK_CASE    0x040
#define FW_AMASK_COLOR   0x080
#define FW_AMASK_OBLIQUE 0x100
#define FW_AMASK_TOGGLE  0x200
#define FW_AMASK_ALL     0x1FF

/* layout.c */
void fw_layout_init(FwLayout *lay);
void fw_layout_free(FwLayout *lay);
int32_t fw_measure_char_dp(const FwTextAttr *a, char ch);
int32_t fw_layout_next_tab_dp(const FwDocument *doc, const FwParagraph *p, int end_col, int tab_idx, int32_t cur_x_dp);
int32_t fw_measure_text_dp(const FwDocument *doc, const FwParagraph *p, int s, int e, int page_num_1based);
void fw_layout_compute(FwLayout *lay, const FwDocument *doc);
int  fw_layout_pos_to_point(const FwLayout *lay, const FwDocument *doc, int sec, int para, int col,
                            int *out_page, int32_t *out_x_dp, int32_t *out_y_dp, int32_t *out_h_dp, int *out_line_no);
int  fw_layout_point_to_pos(const FwLayout *lay, const FwDocument *doc, int sec, int page, int32_t px_dp, int32_t py_dp,
                            int *out_para, int *out_col);

/* zip_codec.c */
#define FW_ZIP_MAX_ENTRIES 32
typedef struct FwZipEntry {
    char     name[96];
    uint32_t crc;
    uint32_t size;
    uint32_t local_off;
} FwZipEntry;

typedef struct FwZipWriter {
    uint8_t   *data;
    size_t     len;
    size_t     cap;
    FwZipEntry entries[FW_ZIP_MAX_ENTRIES];
    int        count;
} FwZipWriter;

uint32_t fw_crc32(const uint8_t *data, size_t len);
int  fw_inflate_raw(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len);
int  fw_zlib_inflate(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len);
int  fw_zip_has_entry(const uint8_t *zip, size_t zlen, const char *entry_name);
int  fw_zip_read_entry(const uint8_t *zip, size_t zlen, const char *entry_name, uint8_t **out, size_t *out_len);
int  fw_zip_find_first_prefix(const uint8_t *zip, size_t zlen, const char *prefix, char *out_name, size_t out_cap);
void fw_zipw_init(FwZipWriter *zw);
int  fw_zipw_add(FwZipWriter *zw, const char *name, const void *buf, size_t len);
int  fw_zipw_finish(FwZipWriter *zw, const char *path, char *err, size_t errcap);
void fw_zipw_free(FwZipWriter *zw);

/* ilbm.c */
int  fw_ilbm_decode(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h);
int  fw_ilbm_encode(const uint32_t *argb, int w, int h, uint8_t **out_iff, size_t *out_len);
int  fw_ilbm_load_file(const char *path, uint8_t **out_raw, size_t *out_raw_len,
                       uint32_t **out_argb, int *out_w, int *out_h);

/* io_formats.c */
int  fw_save_swrt(FwDocument *doc, const char *path, const FwPrefs *prefs, char *err, size_t errcap);
int  fw_load_swrt(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_load_document_auto(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_ascii(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_ascii(const FwDocument *doc, const char *path, int wrap_cols, char *err, size_t errcap);
int  fw_import_ftxt(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_ftxt(const FwDocument *doc, const char *path, char *err, size_t errcap);
void fw_insert_ansi_text(FwDocument *doc, const char *txt, size_t len, int parse_styles);
/* DPI- and zoom-aware coordinate conversions (1 in = 720 dp) */
static inline int fw_eff_dpi_x(const FwApp *app)
{
    return (app && app->prefs.screen_dpi_x > 16) ? (int)app->prefs.screen_dpi_x : 72;
}

static inline int fw_eff_dpi_y(const FwApp *app)
{
    return (app && app->prefs.screen_dpi_y > 16) ? (int)app->prefs.screen_dpi_y : 72;
}

static inline int fw_dp_to_px_x(const FwApp *app, int32_t dp)
{
    int z = (app && app->zoom_pct > 0) ? app->zoom_pct : 100;
    return (int)(((int64_t)dp * z * fw_eff_dpi_x(app)) / 72000);
}

static inline int fw_dp_to_px_y(const FwApp *app, int32_t dp)
{
    int z = (app && app->zoom_pct > 0) ? app->zoom_pct : 100;
    return (int)(((int64_t)dp * z * fw_eff_dpi_y(app)) / 72000);
}

static inline int32_t fw_px_to_dp_x(const FwApp *app, int px)
{
    int64_t denom = (int64_t)((app && app->zoom_pct > 0) ? app->zoom_pct : 100) * fw_eff_dpi_x(app);
    if (denom < 1) denom = 1;
    return (int32_t)(((int64_t)px * 72000) / denom);
}

static inline int32_t fw_px_to_dp_y(const FwApp *app, int px)
{
    int64_t denom = (int64_t)((app && app->zoom_pct > 0) ? app->zoom_pct : 100) * fw_eff_dpi_y(app);
    if (denom < 1) denom = 1;
    return (int32_t)(((int64_t)px * 72000) / denom);
}

int  fw_export_rtf(const FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_ps(const FwDocument *doc, const FwLayout *lay, const char *path, char *err, size_t errcap);
/* export_docs.c */
int  fw_export_pdf(const FwDocument *doc, const FwLayout *lay, const char *path, char *err, size_t errcap);
int  fw_export_docx(const FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_save_document_auto(FwDocument *doc, const FwLayout *lay, const char *path, const FwPrefs *prefs,
                           char *err, size_t errcap);
int  fw_print_merge(const FwDocument *doc, const char *csv_path, const char *out_path, int as_ps,
                    int *out_records, char *err, size_t errcap);
int  fw_save_prefs(const FwPrefs *prefs, const char *path);
int  fw_load_prefs(FwPrefs *prefs, const char *path);

/* Shared table grid for spreadsheet & document table import */
#define FW_TABLE_MAX_ROWS 500
#define FW_TABLE_MAX_COLS 16
typedef struct FwTableGrid {
    char **cells; /* row * max_cols + col */
    int    rows;
    int    cols;
    int    row_cap;
} FwTableGrid;

void fw_table_init(FwTableGrid *g);
void fw_table_free(FwTableGrid *g);
int  fw_table_set_cell(FwTableGrid *g, int row, int col, const char *text);
const char *fw_table_get_cell(const FwTableGrid *g, int row, int col);
int  fw_table_insert_grid(FwDocument *doc, const FwTableGrid *g);

/* doc_formats.c */
int  fw_import_rtf_mem(FwDocument *doc, const uint8_t *buf, size_t sz, char *err, size_t errcap);
int  fw_import_rtf(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_docx(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_odt(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_odt(const FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_html_mem(FwDocument *doc, const uint8_t *buf, size_t sz, char *err, size_t errcap);
int  fw_import_html(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_html(const FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_markdown_mem(FwDocument *doc, const uint8_t *buf, size_t sz, char *err, size_t errcap);
int  fw_import_markdown(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_markdown(const FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_amigaguide(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_amigaguide(const FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_export_csv(const FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_decode_xml_entities(const char *in, size_t in_len, char *out, size_t out_cap);
int  fw_utf8_to_latin1(const char *in, size_t in_len, char *out, size_t out_cap);
uint8_t fw_nearest_color_idx(uint8_t r, uint8_t g, uint8_t b);

/* datatypes_import.c */
int  fw_image_decode_mem(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h);
int  fw_image_load_file(const char *path, uint32_t **out_argb, int *out_w, int *out_h);
int  fw_import_graphic_file(FwApp *app, const char *path, char *err, size_t errcap);
int  fw_import_csv_tsv(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_sylk(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_dif(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_xlsx(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_ods(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_table_file(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_text_at_cursor(FwDocument *doc, const char *path, char *err, size_t errcap);
int  fw_import_any_file(FwApp *app, const char *path, int insert_at_cursor, char *err, size_t errcap);

/* clipboard.c */
int  fw_clip_copy(FwApp *app);
int  fw_clip_cut(FwApp *app);
int  fw_clip_copy_append(FwApp *app);
int  fw_clip_cut_append(FwApp *app);
int  fw_clip_copy_as(FwApp *app, int fmt_mode);
int  fw_clip_paste(FwApp *app, int plain_only);
int  fw_clip_paste_style(FwApp *app);
int  fw_clip_paste_table(FwApp *app);
int  fw_clip_paste_smart(FwApp *app);
int  fw_clip_copy_unit(FwApp *app, int unit);
int  fw_clip_paste_unit(FwApp *app, int unit, int plain_only);
void fw_clip_clear(FwApp *app);
int  fw_clip_import_file(FwApp *app, const char *path, char *err, size_t errcap);
int  fw_clip_export_file(FwApp *app, const char *path, char *err, size_t errcap);
int  fw_clip_set_text(FwApp *app, const char *txt);
int  fw_clip_get_text(FwApp *app, char *out, size_t cap);
void fw_clip_hist_free(FwApp *app);
int  fw_clip_hist_paste(FwApp *app, int idx, int plain_only);
int  fw_clip_hist_toggle_pin(FwApp *app, int idx);
int  fw_clip_hist_delete(FwApp *app, int idx);
void fw_clip_hist_clear(FwApp *app, int keep_pinned);
int  fw_clip_unit_summary(int unit, char *out, size_t cap);
const char *fw_clip_kind_tag(uint8_t kind);

/* spell.c */
void fw_spell_init(FwSpellDict *d);
void fw_spell_free(FwSpellDict *d);
int  fw_spell_load_default(FwSpellDict *d);
int  fw_spell_load_files(FwSpellDict *d, const char *dict_path, const char *user_path, const char *thes_path);
int  fw_spell_check_word(const FwSpellDict *d, const char *word);
int  fw_spell_suggest(const FwSpellDict *d, const char *word, char out[][48], int max_out);
int  fw_spell_add_user(FwSpellDict *d, const char *word);
int  fw_spell_find_next(const FwSpellDict *d, const FwDocument *doc, int start_p, int start_c,
                        int *out_p, int *out_c, int *out_len, char *out_word, size_t word_cap);
int  fw_spell_should_check_span(const char *text, int len, int start, int end);
int  fw_spell_count_errors(const FwSpellDict *d, const FwDocument *doc);
int  fw_thesaurus_lookup(const FwSpellDict *d, const char *word, char out[][48], int max_out);

/* arexx.c */
int  fw_arexx_exec(FwApp *app, const char *cmd_line, char *reply, size_t reply_cap);
int  fw_arexx_run_string(FwApp *app, const char *script_text, char *summary, size_t summary_cap);
int  fw_arexx_run_script(FwApp *app, const char *path, char *summary, size_t summary_cap);
int  fw_arexx_dispatch_file(FwApp *app, const char *path, char *summary, size_t summary_cap);
void fw_arexx_log_add(FwApp *app, const char *cmd, int rc, const char *reply);
void fw_arexx_set_var(FwApp *app, const char *name, const char *val);
int  fw_arexx_get_var(FwApp *app, const char *name, char *out, size_t cap);
void fw_arexx_record_start(FwApp *app);
void fw_arexx_record_stop(FwApp *app);
void fw_arexx_record_cmd(FwApp *app, const char *cmd_line);
int  fw_arexx_record_play(FwApp *app, char *summary, size_t summary_cap);
int  fw_arexx_record_save(FwApp *app, const char *path, char *err, size_t errcap);

/* render.c */
void fw_app_init(FwApp *app);
void fw_app_free(FwApp *app);
void fw_app_apply_fit_zoom(FwApp *app);
void fw_render(FwApp *app);
int  fw_save_ppm(const char *path, const uint32_t *fb, int w, int h);

/* ui.c */
void fw_ui_set_status(FwApp *app, const char *fmt, ...);
void fw_ui_sync_chrome(FwApp *app);
int  fw_exec_command(FwApp *app, int cmd_id);
void fw_ui_mouse_down(FwApp *app, int x, int y, int button, int shift, int dbl);
void fw_ui_mouse_move(FwApp *app, int x, int y);
void fw_ui_mouse_up(FwApp *app, int x, int y);
void fw_ui_key_down(FwApp *app, int ch, int special_key, int shift, int ctrl, int alt, int r_amiga);
void fw_ui_refresh_file_list(FwApp *app, const char *dir);

/* Special key codes passed to fw_ui_key_down */
enum {
    FW_KEY_NONE = 0,
    FW_KEY_LEFT,
    FW_KEY_RIGHT,
    FW_KEY_UP,
    FW_KEY_DOWN,
    FW_KEY_BACKSPACE,
    FW_KEY_DELETE,
    FW_KEY_RETURN,
    FW_KEY_TAB,
    FW_KEY_ESC,
    FW_KEY_HOME,
    FW_KEY_END,
    FW_KEY_PGUP,
    FW_KEY_PGDN,
    FW_KEY_F1,
    FW_KEY_F2,
    FW_KEY_F3,
    FW_KEY_F4,
    FW_KEY_F5,
    FW_KEY_F6,
    FW_KEY_F7,
    FW_KEY_F8,
    FW_KEY_F9,
    FW_KEY_F10
};

/* Platform hooks (amiga_plat.c / host_plat.c) */
void fw_plat_get_datetime(char *date_out, size_t dcap, char *time_out, size_t tcap);
int  fw_plat_file_exists(const char *path);
int  fw_plat_list_dir(const char *dir, FwDirEntry *out, int max_out);
int  fw_plat_backup_file(const char *path);
int  fw_plat_run_gui(FwApp *app);
int  fw_plat_parse_workbench(void *wbstartup, FwOptions *opts, FwPrefs *prefs);
int  fw_plat_file_dialog(FwApp *app, int save_mode, const char *title,
                         const char *init_dir, char *out_path, size_t out_cap);
int  fw_plat_clip_write(int unit, const uint8_t *iff_data, size_t iff_len);
int  fw_plat_clip_read(int unit, uint8_t **out_iff, size_t *out_len);
int  fw_plat_clip_inspect(int unit, char *form_id_out, size_t *size_out);
void fw_plat_clip_clear(int unit);
int  fw_plat_dt_probe(const char *path, char *group_out, size_t gcap, char *name_out, size_t ncap);
int  fw_plat_dt_load_picture(const char *path, uint32_t **out_argb, int *out_w, int *out_h);
int  fw_plat_dt_load_text(const char *path, char **out_text, size_t *out_len);
int  fw_plat_dt_clip_picture(int unit, uint32_t **out_argb, int *out_w, int *out_h);
int  fw_plat_arexx_set_var(FwApp *app, const char *name, const char *val);
int  fw_plat_arexx_get_var(FwApp *app, const char *name, char *out, size_t cap);
int  fw_plat_arexx_launch(FwApp *app, const char *script_or_cmd, int is_string);
void fw_plat_arexx_window_op(FwApp *app, int op);
void fw_plat_shutdown(void);

#endif /* AIWITER_FW_H */
