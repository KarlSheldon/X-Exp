#ifndef AIPAGE_AP_H
#define AIPAGE_AP_H

#include <stddef.h>
#include <stdint.h>
#include "outline_font.h"

#define AP_APP_NAME   "AiPage"
#define AP_VERSION    "2.0"
#define AP_DATE       "29.12.2026"

/* Display / screen modes */
enum {
    AP_DISP_AUTO = 0,
    AP_DISP_WB   = 1,
    AP_DISP_RTG  = 2,
    AP_DISP_AGA  = 3,
    AP_DISP_CL   = 4,
    AP_DISP_CN   = 5
};

/* Classic built-in fallback font slots (indices 0..3; outline/WB fonts start at 4) */
enum {
    AP_FONT_SOFTSERIF = 0,
    AP_FONT_SOFTSANS  = 1,
    AP_FONT_TOPAZ     = 2,
    AP_FONT_COURIER   = 3,
    AP_FONT_COUNT     = 4
};

/* Text style bitflags (compatible with outline_font.c) */
#define FW_STYLE_BOLD      0x01U
#define FW_STYLE_ITALIC    0x02U
#define FW_STYLE_UNDERLINE 0x04U
#define FW_STYLE_DBLUNDER  0x08U
#define FW_STYLE_STRIKE    0x10U

enum {
    FW_POS_NORMAL = 0,
    FW_POS_SUPER  = 1,
    FW_POS_SUB    = 2
};

enum {
    FW_CASE_NORMAL    = 0,
    FW_CASE_SMALLCAPS = 1,
    FW_CASE_ALLCAPS   = 2
};

/* DTP palette colors (0..11 + AP_COL_NONE=255) */
enum {
    AP_COL_BLACK     = 0,
    AP_COL_WHITE     = 1,
    AP_COL_NAVY      = 2,
    AP_COL_CRIMSON   = 3,
    AP_COL_FOREST    = 4,
    AP_COL_PURPLE    = 5,
    AP_COL_AMBER     = 6,
    AP_COL_TEAL      = 7,
    AP_COL_DARKGREY  = 8,
    AP_COL_LIGHTGREY = 9,
    AP_COL_CREAM     = 10,
    AP_COL_SKY       = 11,
    AP_COL_COUNT     = 12,
    AP_COL_NONE      = 255
};

/* Text alignment */
enum {
    AP_ALIGN_LEFT    = 0,
    AP_ALIGN_CENTER  = 1,
    AP_ALIGN_RIGHT   = 2,
    AP_ALIGN_JUSTIFY = 3
};

/* Units */
enum {
    AP_UNIT_INCH   = 0,
    AP_UNIT_CM     = 1,
    AP_UNIT_POINTS = 2,
    AP_UNIT_PICAS  = 3
};

/* Coordinates are in decipoints (1/10 pt): 1 in = 720 dp, 1 pt = 10 dp */
#define AP_INCH_DP  720
#define AP_PT_DP    10

/* Box types */
enum {
    AP_BOX_TEXT    = 0,
    AP_BOX_GRAPHIC = 1,
    AP_BOX_RECT    = 2,
    AP_BOX_OVAL    = 3,
    AP_BOX_LINE    = 4
};

/* Graphic scaling modes */
enum {
    AP_IMG_FIT     = 0,
    AP_IMG_FILL    = 1,
    AP_IMG_STRETCH = 2,
    AP_IMG_CROP    = 3
};

/* Active DTP tools */
enum {
    AP_TOOL_POINTER  = 0,
    AP_TOOL_TEXT     = 1,
    AP_TOOL_BOX_TEXT = 2,
    AP_TOOL_BOX_GFX  = 3,
    AP_TOOL_LINE     = 4,
    AP_TOOL_RECT     = 5,
    AP_TOOL_OVAL     = 6,
    AP_TOOL_HAND     = 7,
    AP_TOOL_MOP      = 8,
    AP_TOOL_LINK     = 9
};

/* Top tabbed toolbar tabs */
enum {
    AP_TAB_FILE   = 0,
    AP_TAB_TOOLS  = 1,
    AP_TAB_TYPE   = 2,
    AP_TAB_INSERT = 3,
    AP_TAB_COUNT  = 4
};

/* Limits */
#define AP_MAX_PAGES      64
#define AP_MAX_STYLE_TAGS 8
#define AP_MAX_UNDO       24

/* Text attribute struct (shared with outline_font.c via FwTextAttr) */
typedef struct FwTextAttr {
    uint8_t  font_id;
    uint8_t  size_pt;
    uint8_t  style_flags;
    uint8_t  color;
    uint8_t  position;
    uint8_t  case_mode;
    uint16_t width_pct;
    int8_t   oblique_pct;
} FwTextAttr;

typedef FwTextAttr ApTextAttr;

/* Named DTP Style Tag */
typedef struct ApStyleTag {
    char       name[32];
    ApTextAttr attr;
    uint8_t    align;
    uint16_t   leading_dp;
    int8_t     tracking_dp;
} ApStyleTag;

/* Single DTP Box (Text block, Graphic box, Rule/Line, Rect, Oval) */
typedef struct ApBox {
    uint32_t   id;
    uint8_t    type;
    uint8_t    locked;
    uint8_t    selected;
    uint8_t    wrap_around;
    uint8_t    rounded;
    uint8_t    border_w;    /* tenths of pt (0=none, 10=1pt) */
    uint8_t    border_col;
    uint8_t    fill_col;    /* AP_COL_NONE = transparent */
    uint8_t    pad_dp;      /* internal text padding in dp */
    int32_t    x, y, w, h;  /* page coordinates in decipoints */

    /* Text box fields */
    char      *text;
    int        text_len;
    int        text_cap;
    ApTextAttr attr;
    uint8_t    align;
    uint16_t   leading_dp;  /* 0 = auto (120% of size_pt) */
    int8_t     tracking_dp;
    uint8_t    style_tag;
    uint32_t   next_link_id;
    uint32_t   prev_link_id;

    /* Graphic box fields */
    uint32_t  *argb;
    int        img_w;
    int        img_h;
    uint8_t   *ilbm_raw;
    size_t     ilbm_raw_len;
    uint8_t    scale_mode;
    char       img_path[256];
    char       caption[128];
} ApBox;

/* Document Page */
typedef struct ApPage {
    int32_t  width_dp;
    int32_t  height_dp;
    int32_t  margin_l;
    int32_t  margin_r;
    int32_t  margin_t;
    int32_t  margin_b;
    int      columns;
    int32_t  gutter_dp;
    int      show_template;
    ApBox   *boxes;
    int      box_count;
    int      box_cap;
} ApPage;

/* Directory entry (shared with outline_font.c) */
typedef struct FwDirEntry {
    char name[128];
    int  is_dir;
    long size;
} FwDirEntry;

/* ZIP writer (shared with zip_codec.c) */
#define FW_ZIP_MAX_ENTRIES 64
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

/* Preferences */
typedef struct ApPrefs {
    int  tabbed_toolbars;  /* 1 = tabbed top toolbar (default ON) */
    int  active_tab;       /* AP_TAB_* */
    int  show_tb_file;
    int  show_tb_tools;
    int  show_tb_type;
    int  show_tb_insert;
    int  show_rulers;
    int  show_grid;
    int  show_guides;
    int  snap_grid;
    int  grid_dp;          /* default 360 (0.5 in) or 180 (0.25 in) */
    int  text_greeking;    /* greek text below N px */
    int  unit;             /* AP_UNIT_* */
    int  dpi;              /* default 96 */
    int  aspect_2x;        /* 1 = AGA/PAL non-laced 2:1 pixel aspect (dpi_y = dpi_x / 2) */
    int  live_spell;       /* 1 = live in-work UK spell check, 0 = post-work manual check */
    int  clip_unit;        /* 0..9 */
    int  make_backup;
    char doc_drawer[128];
    char gfx_drawer[128];
    char font_drawer[128];
    char dict_drawer[128];
    char rexx_drawer[128];
} ApPrefs;

/* Launch options */
typedef struct ApOptions {
    int  disp_mode;
    int  win_w;
    int  win_h;
    int  use_toolbar;
    int  use_winmenu;
    int  zoom_pct;
    int  fit_mode;         /* 0=manual, 1=fit-width, 2=fit-page, 3=fit-selection */
    int  dpi_override;
    int  aspect_override;  /* -1=auto/pref, 0=1:1, 1=2:1 */
    int  spell_override;   /* -1=pref, 0=post-work/manual, 1=live */
    int  tabbed_override;  /* -1=pref, 0=stacked, 1=tabbed */
    int  initial_tab;      /* -1=default */
    int  clip_unit;
    char rexx_port[48];
    char rexx_script[256];
    char rexx_cmds[8][256];
    int  rexx_cmd_count;
    char initial_file[256];
    char dump_ppm[256];
    char export_pdf[256];
    char export_pdf_page[256];
    char export_pdf_sel[256];
    char export_docx[256];
    char export_rtf[256];
    char export_dt[256];
    char import_file[256];
    char create_otf_doc[256];
    char load_fonts[8][256];
    int  load_font_count;
    char wb_fonts[8][128];
    int  wb_font_count;
    int  list_fonts;
    int  run_spell;
    int  show_info;
    int  show_version;
    int  show_help;
} ApOptions;

/* Undo snapshot (serialized FORM AIPG in memory) */
typedef struct ApUndoSlot {
    uint8_t *data;
    size_t   len;
    int      cur_page;
    uint32_t sel_box_id;
} ApUndoSlot;

/* Modal dialog IDs */
enum {
    AP_DLG_NONE = 0,
    AP_DLG_OPEN,
    AP_DLG_SAVE,
    AP_DLG_EXPORT_PDF,
    AP_DLG_EXPORT_PDF_PAGE,
    AP_DLG_EXPORT_PDF_SEL,
    AP_DLG_SAVE_DOCX,
    AP_DLG_SAVE_RTF,
    AP_DLG_IMPORT_ANY,
    AP_DLG_IMPORT_GFX,
    AP_DLG_IMPORT_TEXT,
    AP_DLG_EXPORT_DT,
    AP_DLG_OPEN_FONT,
    AP_DLG_REXX_RUN,
    AP_DLG_FONT_PICKER,
    AP_DLG_PAGE_SETUP,
    AP_DLG_BOX_ALTER,
    AP_DLG_FIND,
    AP_DLG_SPELLER,
    AP_DLG_GOTO,
    AP_DLG_INFO,
    AP_DLG_ABOUT,
    AP_DLG_HELP
};

/* Menu / Toolbar command IDs */
enum {
    AP_CMD_NONE = 0,
    /* Project */
    AP_CMD_NEW = 100,
    AP_CMD_OPEN,
    AP_CMD_SAVE,
    AP_CMD_SAVE_AS,
    AP_CMD_SAVE_DOCX,
    AP_CMD_SAVE_RTF,
    AP_CMD_EXPORT_PDF_DOC,
    AP_CMD_EXPORT_PDF_PAGE,
    AP_CMD_EXPORT_PDF_SEL,
    AP_CMD_EXPORT_DT_IMG,
    AP_CMD_EXPORT_DT_TXT,
    AP_CMD_IMPORT_ANY,
    AP_CMD_IMPORT_TEXT,
    AP_CMD_IMPORT_GFX,
    AP_CMD_REXX_RUN,
    AP_CMD_DOC_INFO,
    AP_CMD_PRINT,
    AP_CMD_ABOUT,
    AP_CMD_HELP,
    AP_CMD_QUIT,
    /* Page */
    AP_CMD_PAGE_ADD = 200,
    AP_CMD_PAGE_INSERT_BEFORE,
    AP_CMD_PAGE_DELETE,
    AP_CMD_PAGE_PREV,
    AP_CMD_PAGE_NEXT,
    AP_CMD_PAGE_FIRST,
    AP_CMD_PAGE_LAST,
    AP_CMD_PAGE_GOTO,
    AP_CMD_PAGE_SETUP,
    AP_CMD_PAGE_MAKE_TMPL,
    AP_CMD_PAGE_EDIT_TMPL_ODD,
    AP_CMD_PAGE_EDIT_TMPL_EVEN,
    AP_CMD_PAGE_EDIT_BODY,
    AP_CMD_TOGGLE_RULERS,
    AP_CMD_TOGGLE_GRID,
    AP_CMD_TOGGLE_GUIDES,
    AP_CMD_TOGGLE_SNAP,
    AP_CMD_VIEW_25,
    AP_CMD_VIEW_50,
    AP_CMD_VIEW_75,
    AP_CMD_VIEW_100,
    AP_CMD_VIEW_125,
    AP_CMD_VIEW_150,
    AP_CMD_VIEW_200,
    AP_CMD_VIEW_300,
    AP_CMD_VIEW_400,
    AP_CMD_VIEW_FIT_WIDTH,
    AP_CMD_VIEW_FIT_PAGE,
    AP_CMD_VIEW_FIT_SEL,
    AP_CMD_DPI_CYCLE,
    AP_CMD_TOGGLE_ASPECT_2X,
    AP_CMD_ZOOM_IN,
    AP_CMD_ZOOM_OUT,
    /* Box */
    AP_CMD_BOX_NEW_TEXT = 300,
    AP_CMD_BOX_NEW_GFX,
    AP_CMD_BOX_NEW_RECT,
    AP_CMD_BOX_NEW_OVAL,
    AP_CMD_BOX_NEW_LINE,
    AP_CMD_BOX_SHOW_ACTIVE,
    AP_CMD_BOX_CLONE,
    AP_CMD_BOX_DELETE,
    AP_CMD_BOX_ALTER,
    AP_CMD_BOX_TO_FRONT,
    AP_CMD_BOX_TO_BACK,
    AP_CMD_BOX_LOCK,
    AP_CMD_BOX_WRAP,
    AP_CMD_BOX_MOP,
    AP_CMD_BOX_LINK,
    AP_CMD_BOX_UNLINK,
    AP_CMD_BOX_NEXT_LINK,
    AP_CMD_BOX_PREV_LINK,
    AP_CMD_BOX_BORDER_CYCLE,
    AP_CMD_BOX_FILL_CYCLE,
    /* Style / Typography */
    AP_CMD_FONT_OPEN = 400,
    AP_CMD_FONT_PICKER,
    AP_CMD_FONT_WORKBENCH,
    AP_CMD_FONT_SERIF,
    AP_CMD_FONT_SANS,
    AP_CMD_FONT_TOPAZ,
    AP_CMD_FONT_COURIER,
    AP_CMD_SIZE_DEC,
    AP_CMD_SIZE_INC,
    AP_CMD_SIZE_8,
    AP_CMD_SIZE_10,
    AP_CMD_SIZE_12,
    AP_CMD_SIZE_14,
    AP_CMD_SIZE_18,
    AP_CMD_SIZE_24,
    AP_CMD_SIZE_36,
    AP_CMD_SIZE_48,
    AP_CMD_STYLE_PLAIN,
    AP_CMD_STYLE_BOLD,
    AP_CMD_STYLE_ITALIC,
    AP_CMD_STYLE_UNDER,
    AP_CMD_STYLE_STRIKE,
    AP_CMD_ALIGN_LEFT,
    AP_CMD_ALIGN_CENTER,
    AP_CMD_ALIGN_RIGHT,
    AP_CMD_ALIGN_JUSTIFY,
    AP_CMD_LEAD_DEC,
    AP_CMD_LEAD_INC,
    AP_CMD_COLOR_CYCLE,
    AP_CMD_TAG_BODY,
    AP_CMD_TAG_HEADLINE,
    AP_CMD_TAG_SUBHEAD,
    AP_CMD_TAG_CAPTION,
    AP_CMD_TAG_QUOTE,
    /* Edit */
    AP_CMD_UNDO = 500,
    AP_CMD_CUT,
    AP_CMD_COPY,
    AP_CMD_PASTE,
    AP_CMD_PASTE_PLAIN,
    AP_CMD_CLIP_UNIT_CYCLE,
    AP_CMD_CLIP_CLEAR,
    AP_CMD_SELECT_ALL,
    AP_CMD_FIND,
    AP_CMD_SPELL_CHECK,
    AP_CMD_SPELL_TOGGLE_LIVE,
    AP_CMD_SPELL_CLEAR,
    AP_CMD_INSERT_DATE,
    AP_CMD_INSERT_PAGENO,
    AP_CMD_TOGGLE_GREEKING,
    /* Tools */
    AP_CMD_TOOL_POINTER = 600,
    AP_CMD_TOOL_TEXT,
    AP_CMD_TOOL_BOX_TEXT,
    AP_CMD_TOOL_BOX_GFX,
    AP_CMD_TOOL_LINE,
    AP_CMD_TOOL_RECT,
    AP_CMD_TOOL_OVAL,
    AP_CMD_TOOL_HAND,
    AP_CMD_TOOL_MOP,
    AP_CMD_TOOL_LINK,
    /* Toolbars */
    AP_CMD_TB_TABBED = 700,
    AP_CMD_TB_TAB_FILE,
    AP_CMD_TB_TAB_TOOLS,
    AP_CMD_TB_TAB_TYPE,
    AP_CMD_TB_TAB_INSERT,
    AP_CMD_TB_TOGGLE_FILE,
    AP_CMD_TB_TOGGLE_TOOLS,
    AP_CMD_TB_TOGGLE_TYPE,
    AP_CMD_TB_TOGGLE_INSERT,
    AP_CMD_TB_SHOW_ALL,
    AP_CMD_TB_HIDE_ALL
};

/* Key codes */
enum {
    AP_KEY_NONE = 0,
    AP_KEY_LEFT = 0x100,
    AP_KEY_RIGHT,
    AP_KEY_UP,
    AP_KEY_DOWN,
    AP_KEY_HOME,
    AP_KEY_END,
    AP_KEY_PGUP,
    AP_KEY_PGDN,
    AP_KEY_BACKSPACE,
    AP_KEY_DELETE,
    AP_KEY_RETURN,
    AP_KEY_TAB,
    AP_KEY_ESC,
    AP_KEY_F1,
    AP_KEY_F2,
    AP_KEY_F3,
    AP_KEY_F4,
    AP_KEY_F5
};

#define AP_MOD_SHIFT 0x01U
#define AP_MOD_CTRL  0x02U
#define AP_MOD_ALT   0x04U
#define AP_MOD_AMIGA 0x08U

/* Toolbar icons for native toolbar.library */
enum {
    AP_ICON_TEXTBOX = 0,
    AP_ICON_GFXBOX,
    AP_ICON_BOLD,
    AP_ICON_ITALIC,
    AP_ICON_UNDER,
    AP_ICON_PDF,
    AP_ICON_WORD,
    AP_ICON_COUNT
};
#define AP_ICON_DIM 16

/* Document */
typedef struct ApDocument {
    char       filename[256];
    int        modified;
    uint32_t   next_box_id;

    ApPage     pages[AP_MAX_PAGES];
    int        page_count;
    int        cur_page;       /* 0..page_count-1 */
    int        edit_template;  /* 0=body page, 1=odd template, 2=even template */
    ApPage     tmpl_odd;
    ApPage     tmpl_even;

    ApStyleTag style_tags[AP_MAX_STYLE_TAGS];
    int        style_tag_count;

    uint32_t   sel_box_id;
    int        text_edit_active;
    int        caret_pos;
    int        sel_anchor;     /* -1 = no text selection */

    /* Internal clipboard mirror */
    char      *clip_text;
    int        clip_text_len;
    ApBox      clip_box;
    int        clip_has_box;
    uint32_t   clip_os_hash;

    /* Undo stack */
    ApUndoSlot undo[AP_MAX_UNDO];
    int        undo_count;
} ApDocument;

/* Hit-test / drag state */
typedef struct ApDragState {
    int      active;
    int      mode;        /* 0=none, 1=move, 2=resize, 3=create, 4=pan */
    int      handle;      /* 0..7 resize handles */
    int      start_mx, start_my;
    int32_t  orig_x, orig_y, orig_w, orig_h;
    int32_t  cur_x, cur_y, cur_w, cur_h;
    int      orig_scroll_x, orig_scroll_y;
} ApDragState;

/* Toolbar button rect for hit testing */
#define AP_MAX_UI_BTNS 96
typedef struct ApUiBtn {
    int         x, y, w, h;
    int         cmd;
    int         active;
    int         is_tab;
    const char *label;
} ApUiBtn;

/* UK English Spell Checker hit */
typedef struct ApSpellHit {
    int      page_idx;
    int      box_idx;
    uint32_t box_id;
    int      offset;
    int      length;
    char     word[48];
    char     suggs[5][48];
    int      sugg_count;
} ApSpellHit;

/* Main application state */
typedef struct ApApp {
    ApDocument doc;
    ApPrefs    prefs;
    ApOptions  opts;

    int        win_w;
    int        win_h;
    uint32_t  *fb;
    int        fb_w;
    int        fb_h;

    int        zoom_pct;
    int        fit_mode;
    int        scroll_x;
    int        scroll_y;
    int        active_tool;
    uint32_t   link_source_id;
    int        mouse_x;
    int        mouse_y;

    ApDragState drag;

    /* Chrome geometry */
    int        toolbar_h;
    int        ruler_h;
    int        ruler_w;
    int        status_h;
    int        native_toolbar_active;
    ApUiBtn    btns[AP_MAX_UI_BTNS];
    int        btn_count;

    /* Dialog & UK Spell Checker state */
    int        dlg_kind;
    char       dlg_input[256];
    char       dlg_input2[256];
    int        dlg_sel_idx;
    int        dlg_scroll;
    int        spell_marks_active;
    int        spell_has_hit;
    ApSpellHit spell_hit;
    char       status_msg[192];
    char       rexx_port_name[48];

    int        running;
    int        dirty_render;
    int        dirty_chrome;

    /* Platform hooks */
    void      *plat_ctx;
    int      (*plat_file_req)(struct ApApp *app, int is_save, const char *title,
                              const char *dir, const char *def_file,
                              char *out_path, size_t out_cap);
    int      (*plat_font_req)(struct ApApp *app, char *out_name, size_t name_cap, int *out_size);
    void     (*plat_sync_chrome)(struct ApApp *app);
    void     (*plat_get_date_str)(char *buf, size_t cap);
    int      (*plat_clip_write)(int unit, const uint8_t *data, size_t len);
    int      (*plat_clip_read)(int unit, uint8_t **out, size_t *out_len);
    int      (*plat_dt_load_picture)(const char *path, uint32_t **out_argb, int *out_w, int *out_h);
    int      (*plat_dt_load_text)(const char *path, char **out_text, size_t *out_len);
    int      (*plat_dt_load_clip_picture)(int unit, uint32_t **out_argb, int *out_w, int *out_h);
    int      (*plat_dt_export_picture)(const char *path, const uint32_t *argb, int w, int h);
    int      (*plat_rexx_exec)(struct ApApp *app, const char *script_path);
} ApApp;

/* ---- Utility helpers (doc.c) ---- */
size_t   fw_strlcpy(char *dst, const char *src, size_t cap);
int      fw_strcasecmp(const char *a, const char *b);
int      fw_strncasecmp(const char *a, const char *b, size_t n);
uint16_t fw_read_be16(const uint8_t *p);
uint32_t fw_read_be32(const uint8_t *p);
int32_t  fw_read_be32s(const uint8_t *p);
void     fw_write_be16(uint8_t *p, uint16_t v);
void     fw_write_be32(uint8_t *p, uint32_t v);
uint32_t ap_color_argb(uint8_t col);
const char *ap_color_name(uint8_t col);

/* ---- Document engine (doc.c) ---- */
void     ap_prefs_defaults(ApPrefs *p);
void     ap_doc_init(ApDocument *doc);
void     ap_doc_free(ApDocument *doc);
void     ap_doc_reset(ApDocument *doc);
void     ap_doc_populate_sample(ApDocument *doc);
void     ap_doc_populate_otf_showcase(ApDocument *doc);
ApPage  *ap_doc_active_page(ApDocument *doc);
const ApPage *ap_doc_active_page_c(const ApDocument *doc);
int      ap_doc_add_page(ApDocument *doc, int after_idx, int from_template);
int      ap_doc_delete_page(ApDocument *doc, int idx);
void     ap_doc_make_template(ApDocument *doc, int odd_even);

ApBox   *ap_page_add_box(ApDocument *doc, ApPage *pg, uint8_t type,
                         int32_t x, int32_t y, int32_t w, int32_t h);
ApBox   *ap_page_find_box(ApPage *pg, uint32_t id, int *out_idx);
ApBox   *ap_doc_selected_box(ApDocument *doc);
void     ap_box_free_contents(ApBox *b);
void     ap_box_copy_deep(ApBox *dst, const ApBox *src);
int      ap_box_set_text(ApBox *b, const char *txt, int len);
int      ap_box_insert_text(ApBox *b, int pos, const char *txt, int len);
void     ap_box_delete_range(ApBox *b, int pos, int len);
int      ap_page_delete_box(ApPage *pg, uint32_t id);
int      ap_page_bring_to_front(ApPage *pg, uint32_t id);
int      ap_page_send_to_back(ApPage *pg, uint32_t id);
ApBox   *ap_page_clone_box(ApDocument *doc, ApPage *pg, uint32_t id);
int      ap_doc_link_boxes(ApDocument *doc, uint32_t from_id, uint32_t to_id);
void     ap_doc_unlink_box(ApDocument *doc, uint32_t id);
void     ap_box_apply_style_tag(ApDocument *doc, ApBox *b, int tag_idx);
void     ap_doc_push_undo(ApDocument *doc);
int      ap_doc_undo(ApDocument *doc);

/* ---- Native IFF AIPG format (io_aipg.c) ---- */
int      ap_aipg_serialize(const ApDocument *doc, uint8_t **out, size_t *out_len);
int      ap_aipg_deserialize(ApDocument *doc, const uint8_t *data, size_t len);
int      ap_aipg_save(const ApDocument *doc, const char *path, char *err, size_t errcap);
int      ap_aipg_load(ApDocument *doc, const char *path, char *err, size_t errcap);
int      ap_prefs_save(const ApPrefs *p, const char *path);
int      ap_prefs_load(ApPrefs *p, const char *path);

/* ---- PDF 1.4 export (export_pdf.c) ---- */
enum {
    AP_PDF_WHOLE_DOC = 0,
    AP_PDF_CUR_PAGE  = 1,
    AP_PDF_SELECTION = 2
};
int      ap_export_pdf(const ApDocument *doc, const char *path, int scope, char *err, size_t errcap);

/* ---- Microsoft Word .docx & RTF export (export_word.c) ---- */
int      ap_export_docx(const ApDocument *doc, const char *path, char *err, size_t errcap);
int      ap_export_rtf(const ApDocument *doc, const char *path, char *err, size_t errcap);

/* ---- ZIP & ILBM codecs (zip_codec.c, ilbm.c) ---- */
uint32_t fw_crc32(const uint8_t *data, size_t len);
void     fw_zipw_init(FwZipWriter *zw);
void     fw_zipw_free(FwZipWriter *zw);
int      fw_zipw_add(FwZipWriter *zw, const char *name, const void *buf, size_t len);
int      fw_zipw_finish(FwZipWriter *zw, const char *path, char *err, size_t errcap);
int      fw_inflate_raw(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len);
int      fw_zlib_inflate(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len);
int      fw_zip_has_entry(const uint8_t *zip, size_t zlen, const char *entry_name);
int      fw_zip_read_entry(const uint8_t *zip, size_t zlen, const char *entry_name,
                           uint8_t **out, size_t *out_len);
int      fw_ilbm_decode(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h);
int      fw_ilbm_encode(const uint32_t *argb, int w, int h, uint8_t **out_iff, size_t *out_len);
int      fw_ilbm_load_file(const char *path, uint8_t **out_raw, size_t *out_raw_len,
                           uint32_t **out_argb, int *out_w, int *out_h);

/* ---- DataTypes Import & Export (datatypes_io.c) ---- */
int      ap_dt_import_graphic(ApApp *app, const char *path, uint32_t **out_argb, int *out_w, int *out_h,
                              uint8_t **out_ilbm, size_t *out_ilbm_len, char *err, size_t errcap);
int      ap_dt_import_text(ApApp *app, const char *path, char **out_text, size_t *out_len,
                           char *err, size_t errcap);
int      ap_dt_import_any(ApApp *app, const char *path, char *err, size_t errcap);
int      ap_dt_export_graphic(ApApp *app, const ApBox *box, const char *path, char *err, size_t errcap);
int      ap_dt_export_text(const ApDocument *doc, const char *path, char *err, size_t errcap);
int      ap_export_bmp(const uint32_t *argb, int w, int h, const char *path);
int      ap_export_ppm(const uint32_t *argb, int w, int h, const char *path);

/* ---- Amiga IFF Clipboard (clipboard.c) ---- */
int      ap_clip_copy(ApApp *app);
int      ap_clip_cut(ApApp *app);
int      ap_clip_paste(ApApp *app, int plain_only);
void     ap_clip_clear(ApApp *app);

/* ---- UK English Spell Checker (spell.c) ---- */
void     ap_spell_init(const char *dict_dir);
void     ap_spell_shutdown(void);
int      ap_spell_dict_count(void);
const char *ap_spell_us_to_uk(const char *word);
int      ap_spell_check_word(const char *word, int len);
int      ap_spell_suggest(const char *word, char out[][48], int max_out);
void     ap_spell_ignore_word(const char *word);
int      ap_spell_learn_word(const char *word, const char *user_dict_path);
int      ap_spell_find_next(const ApDocument *doc, int start_page, int start_box, int start_off, ApSpellHit *out);
int      ap_spell_count_document_errors(const ApDocument *doc);

/* ---- ARexx Host Engine (arexx.c) ---- */
#define AP_REXX_OK    0
#define AP_REXX_WARN  5
#define AP_REXX_ERROR 10
#define AP_REXX_FATAL 20
int      ap_rexx_dispatch(ApApp *app, const char *cmdline, char *result_out, size_t result_cap);
int      ap_rexx_exec_file(ApApp *app, const char *path, char *err, size_t err_cap);

/* ---- Renderer (render.c) ---- */
void     ap_render_app(ApApp *app);
int      ap_render_page_to_buffer(const ApDocument *doc, int page_idx, int zoom_pct,
                                  uint32_t **out_argb, int *out_w, int *out_h);
int      ap_eff_dpi_x(const ApApp *app);
int      ap_eff_dpi_y(const ApApp *app);
int      ap_dp_to_px(const ApApp *app, int32_t dp);
int      ap_dp_to_px_x(const ApApp *app, int32_t dp);
int      ap_dp_to_px_y(const ApApp *app, int32_t dp);
int32_t  ap_px_to_dp(const ApApp *app, int px);
int32_t  ap_px_to_dp_x(const ApApp *app, int px);
int32_t  ap_px_to_dp_y(const ApApp *app, int px);
void     ap_page_origin_px(const ApApp *app, int *ox, int *oy);
const uint32_t *ap_get_toolbar_icon(int icon_id);

/* ---- UI & Event Handling (ui.c) ---- */
void     ap_app_init(ApApp *app);
void     ap_app_free(ApApp *app);
void     ap_set_status(ApApp *app, const char *fmt, ...);
void     ap_exec_cmd(ApApp *app, int cmd);
void     ap_handle_key(ApApp *app, int key, char ch, uint32_t mods);
void     ap_handle_mouse_down(ApApp *app, int mx, int my, int button, int dbl_click, uint32_t mods);
void     ap_handle_mouse_move(ApApp *app, int mx, int my, uint32_t mods);
void     ap_handle_mouse_up(ApApp *app, int mx, int my, int button);
void     ap_handle_wheel(ApApp *app, int delta_y, uint32_t mods);
void     ap_compute_fit_zoom(ApApp *app);
void     ap_clamp_scroll(ApApp *app);
void     ap_zoom_around(ApApp *app, int new_zoom, int anchor_mx, int anchor_my);

/* ---- Platform abstraction (amiga_plat.c / host_plat.c) ---- */
int      fw_plat_list_dir(const char *dir, FwDirEntry *entries, int max_entries);
int      ap_plat_run(ApApp *app);

#endif /* AIPAGE_AP_H */
