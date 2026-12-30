#ifndef AISHEET_H
#define AISHEET_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define AS_VERSION      "1.0"
#define AS_DATE         "29.12.2026"
#define AS_TITLE        "AiSheet 1.0 (Amiga 68060)"

/* Sparse grid limits (only occupied cells consume RAM; bounded by AvailMem) */
#define AS_MAX_COLS        16384U
#define AS_MAX_ROWS        1048576U
#define AS_MAX_SHEETS      32
#define AS_MAX_CELL_BYTES  65536U   /* Soft safety cap per cell; further bounded by RAM */
#define AS_MAX_TEXTBLK     131072U  /* Soft safety cap per editable text block */
#define AS_DEFAULT_COL_W   88
#define AS_DEFAULT_ROW_H   22
#define AS_MIN_COL_W       24
#define AS_MAX_COL_W       480
#define AS_MIN_ROW_H       16
#define AS_MAX_ROW_H       240
#define AS_UNDO_MAX        64

/* Display modes */
enum {
    AS_DISP_WB  = 0,
    AS_DISP_RTG = 1,
    AS_DISP_AGA = 2
};

/* Cell types */
typedef enum {
    AS_CELL_EMPTY   = 0,
    AS_CELL_TEXT    = 1,
    AS_CELL_NUMBER  = 2,
    AS_CELL_FORMULA = 3,
    AS_CELL_ERROR   = 4
} AsCellType;

/* Formula error codes */
typedef enum {
    AS_ERR_NONE   = 0,
    AS_ERR_DIV0   = 1,
    AS_ERR_REF    = 2,
    AS_ERR_NAME   = 3,
    AS_ERR_VALUE  = 4,
    AS_ERR_CIRC   = 5,
    AS_ERR_SYNTAX = 6,
    AS_ERR_NUM    = 7,
    AS_ERR_NA     = 8
} AsErrCode;

/* Cell style flags */
#define AS_STYLE_BOLD      0x01U
#define AS_STYLE_ITALIC    0x02U
#define AS_STYLE_UNDERLINE 0x04U
#define AS_STYLE_WRAP      0x08U

/* Cell borders */
#define AS_BORDER_TOP      0x01U
#define AS_BORDER_BOTTOM   0x02U
#define AS_BORDER_LEFT     0x04U
#define AS_BORDER_RIGHT    0x08U
#define AS_BORDER_ALL      0x0FU

/* Cell alignment */
enum {
    AS_ALIGN_AUTO   = 0,
    AS_ALIGN_LEFT   = 1,
    AS_ALIGN_CENTER = 2,
    AS_ALIGN_RIGHT  = 3
};

/* Number formats */
enum {
    AS_NFMT_GENERAL    = 0,
    AS_NFMT_FIXED      = 1,
    AS_NFMT_CURRENCY   = 2,
    AS_NFMT_PERCENT    = 3,
    AS_NFMT_SCIENTIFIC = 4,
    AS_NFMT_COMMA      = 5,
    AS_NFMT_DATE       = 6
};

typedef struct AsCellStyle {
    uint8_t  font_id;
    uint8_t  font_size;   /* 6..72 pt */
    uint8_t  flags;       /* AS_STYLE_* */
    uint8_t  align;       /* AS_ALIGN_* */
    uint8_t  num_fmt;     /* AS_NFMT_* */
    uint8_t  decimals;    /* 0..6 */
    uint8_t  border;      /* AS_BORDER_* */
    uint8_t  reserved;
    uint32_t fg_argb;     /* 0xFF000000 default */
    uint32_t bg_argb;     /* 0x00000000 = transparent/default white */
} AsCellStyle;

typedef struct AsCell {
    uint32_t    col;
    uint32_t    row;
    AsCellType  type;
    AsErrCode   err;
    uint8_t     eval_state; /* 0=clean, 1=visiting, 2=done */
    uint8_t     is_str_res; /* 1 if formula evaluated to string */
    char       *raw;        /* Heap-allocated raw input/formula */
    size_t      raw_len;
    char       *cached_str; /* Heap-allocated string result */
    double      num_val;
    AsCellStyle style;
    struct AsCell *next;    /* Hash bucket chain */
} AsCell;

/* Sparse column width / row height override */
typedef struct AsDimOverride {
    uint32_t index;
    int16_t  size;
} AsDimOverride;

/* Embedded sheet objects: Graphics (ILBM/DataTypes), Editable Text Blocks, Charts */
typedef enum {
    AS_OBJ_IMAGE     = 1,
    AS_OBJ_TEXTBLOCK = 2,
    AS_OBJ_CHART     = 3
} AsObjType;

enum {
    AS_CHART_BAR  = 0,
    AS_CHART_LINE = 1,
    AS_CHART_PIE  = 2
};

typedef struct AsObject {
    int       id;
    AsObjType type;
    int       x, y, w, h;   /* Sheet-space coordinates in pixels (at 100% zoom) */
    int       z_order;
    int       locked;
    uint8_t   selected;
    /* Image payload (AS_OBJ_IMAGE) */
    uint32_t *argb;
    int       img_w;
    int       img_h;
    char      src_path[256];
    /* Editable Text Block payload (AS_OBJ_TEXTBLOCK) */
    char     *text;
    size_t    text_len;
    size_t    text_cap;
    int       font_id;
    int       font_size;
    uint8_t   style_flags;
    uint32_t  fg_argb;
    uint32_t  bg_argb;
    uint32_t  border_argb;
    int       has_border;
    int       has_bg;
    /* Chart payload (AS_OBJ_CHART) */
    int       chart_kind;
    uint32_t  c0, r0, c1, r1;
    char      chart_title[96];
} AsObject;

typedef struct AsSheet {
    char           name[48];
    AsCell       **buckets;
    size_t         bucket_count;
    size_t         cell_count;
    uint32_t       max_col;
    uint32_t       max_row;
    AsDimOverride *col_widths;
    size_t         col_w_count;
    size_t         col_w_cap;
    AsDimOverride *row_heights;
    size_t         row_h_count;
    size_t         row_h_cap;
    AsObject      *objects;
    int            obj_count;
    int            obj_cap;
    int            next_obj_id;
    uint32_t       cur_col;
    uint32_t       cur_row;
    uint32_t       sel_c0, sel_r0, sel_c1, sel_r1;
    uint32_t       scroll_col;
    uint32_t       scroll_row;
    uint32_t       freeze_col;
    uint32_t       freeze_row;
} AsSheet;

typedef struct AsUndoEntry {
    int         sheet_idx;
    uint32_t    col;
    uint32_t    row;
    char       *old_raw;
    AsCellStyle old_style;
    char       *new_raw;
    AsCellStyle new_style;
} AsUndoEntry;

/* Tabbed toolbar tabs */
enum {
    AS_TAB_HOME   = 0,
    AS_TAB_FORMAT = 1,
    AS_TAB_INSERT = 2,
    AS_TAB_DATA   = 3,
    AS_TAB_COUNT  = 4
};

/* Commands (menus, toolbars, shortcuts, ARexx) */
enum {
    AS_CMD_NONE = 0,
    AS_CMD_NEW = 100,
    AS_CMD_OPEN,
    AS_CMD_SAVE,
    AS_CMD_SAVEAS,
    AS_CMD_SAVE_XLSX,
    AS_CMD_SAVE_XLS,
    AS_CMD_SAVE_WK1,
    AS_CMD_SAVE_ODS,
    AS_CMD_SAVE_SLK,
    AS_CMD_SAVE_DIF,
    AS_CMD_SAVE_XML,
    AS_CMD_SAVE_HTML,
    AS_CMD_SAVE_JSON,
    AS_CMD_SAVE_CSV,
    AS_CMD_EXPORT_PDF_SHEET,
    AS_CMD_EXPORT_PDF_SEL,
    AS_CMD_DT_IMPORT_GFX,
    AS_CMD_DT_IMPORT_TEXT,
    AS_CMD_DT_EXPORT_ILBM,
    AS_CMD_DT_EXPORT_FTXT,
    AS_CMD_PRINT,
    AS_CMD_PREFS,
    AS_CMD_ABOUT,
    AS_CMD_QUIT,

    AS_CMD_UNDO = 200,
    AS_CMD_REDO,
    AS_CMD_CUT,
    AS_CMD_COPY,
    AS_CMD_PASTE,
    AS_CMD_PASTE_VALUES,
    AS_CMD_PASTE_FORMULAS,
    AS_CMD_PASTE_FORMATS,
    AS_CMD_PASTE_TRANSPOSE,
    AS_CMD_CLEAR_CELLS,
    AS_CMD_SELECT_ALL,
    AS_CMD_FIND,
    AS_CMD_REPLACE,
    AS_CMD_GOTO_CELL,
    AS_CMD_CLIP_COPY_ILBM,
    AS_CMD_CLIP_COPY_CSV,
    AS_CMD_CLIP_UNIT_CYCLE,
    AS_CMD_CLIP_HISTORY,

    AS_CMD_ZOOM_IN = 300,
    AS_CMD_ZOOM_OUT,
    AS_CMD_ZOOM_25,
    AS_CMD_ZOOM_50,
    AS_CMD_ZOOM_75,
    AS_CMD_ZOOM_100,
    AS_CMD_ZOOM_125,
    AS_CMD_ZOOM_150,
    AS_CMD_ZOOM_200,
    AS_CMD_ZOOM_300,
    AS_CMD_ZOOM_400,
    AS_CMD_ZOOM_FIT_WIDTH,
    AS_CMD_ZOOM_FIT_SHEET,
    AS_CMD_DPI_CYCLE,
    AS_CMD_SCR_SCALE_AUTO,
    AS_CMD_SCR_SCALE_75,
    AS_CMD_SCR_SCALE_100,
    AS_CMD_SCR_SCALE_125,
    AS_CMD_SCR_SCALE_150,
    AS_CMD_SCR_SCALE_200,
    AS_CMD_SCR_SCALE_CYCLE,
    AS_CMD_TOGGLE_GRID,
    AS_CMD_TOGGLE_FORMULAS,
    AS_CMD_FREEZE_PANES,
    AS_CMD_UNFREEZE_PANES,

    AS_CMD_TOGGLE_TB_TABBED = 350,
    AS_CMD_TB_TAB_HOME,
    AS_CMD_TB_TAB_FORMAT,
    AS_CMD_TB_TAB_INSERT,
    AS_CMD_TB_TAB_DATA,
    AS_CMD_TB_SHOW_ALL,
    AS_CMD_TB_HIDE_ALL,

    AS_CMD_FONT_OPEN = 400,
    AS_CMD_FONT_PICKER,
    AS_CMD_FONT_NEXT,
    AS_CMD_FONT_SIZE_UP,
    AS_CMD_FONT_SIZE_DN,
    AS_CMD_STYLE_BOLD,
    AS_CMD_STYLE_ITALIC,
    AS_CMD_STYLE_UNDER,
    AS_CMD_STYLE_WRAP,
    AS_CMD_ALIGN_LEFT,
    AS_CMD_ALIGN_CENTER,
    AS_CMD_ALIGN_RIGHT,
    AS_CMD_NFMT_GENERAL,
    AS_CMD_NFMT_FIXED,
    AS_CMD_NFMT_CURRENCY,
    AS_CMD_NFMT_PERCENT,
    AS_CMD_NFMT_SCI,
    AS_CMD_NFMT_COMMA,
    AS_CMD_NFMT_DATE,
    AS_CMD_DECIMALS_INC,
    AS_CMD_DECIMALS_DEC,
    AS_CMD_BORDER_ALL,
    AS_CMD_BORDER_NONE,
    AS_CMD_BG_CYCLE,
    AS_CMD_FG_CYCLE,

    AS_CMD_SHEET_ADD = 500,
    AS_CMD_SHEET_DEL,
    AS_CMD_SHEET_RENAME,
    AS_CMD_ROW_INSERT,
    AS_CMD_ROW_DELETE,
    AS_CMD_COL_INSERT,
    AS_CMD_COL_DELETE,
    AS_CMD_COL_AUTOFIT,

    AS_CMD_RECALC = 600,
    AS_CMD_TOGGLE_AUTOCALC,
    AS_CMD_AUTOSUM,
    AS_CMD_SORT_ASC,
    AS_CMD_SORT_DESC,
    AS_CMD_FILL_DOWN,
    AS_CMD_FILL_RIGHT,
    AS_CMD_REMOVE_DUPES,
    AS_CMD_TEXT_TO_COLS,
    AS_CMD_TRANSPOSE,
    AS_CMD_DEFINE_NAME,

    AS_CMD_INS_IMAGE = 700,
    AS_CMD_INS_TEXTBLOCK,
    AS_CMD_INS_CHART_BAR,
    AS_CMD_INS_CHART_LINE,
    AS_CMD_INS_CHART_PIE,
    AS_CMD_OBJ_FRONT,
    AS_CMD_OBJ_BACK,
    AS_CMD_OBJ_DELETE,
    AS_CMD_OBJ_EDIT_TEXT,

    AS_CMD_AREXX_RUN = 800,
    AS_CMD_AREXX_CMD,
    AS_CMD_AREXX_PORT,
    AS_CMD_HELP
};

/* Interactive input/dialog modes */
enum {
    AS_MODAL_NONE = 0,
    AS_MODAL_FIND,
    AS_MODAL_GOTO,
    AS_MODAL_RENAME_SHEET,
    AS_MODAL_ABOUT,
    AS_MODAL_HELP,
    AS_MODAL_FONT_PICKER,
    AS_MODAL_CLIP_HISTORY,
    AS_MODAL_AREXX_CMD
};

/* Paste Special modes */
enum {
    AS_PASTE_ALL       = 0,
    AS_PASTE_VALUES    = 1,
    AS_PASTE_FORMULAS  = 2,
    AS_PASTE_FORMATS   = 3,
    AS_PASTE_TRANSPOSE = 4
};

/* Platform events */
enum {
    AS_EV_NONE = 0,
    AS_EV_QUIT,
    AS_EV_RESIZE,
    AS_EV_REDRAW,
    AS_EV_KEY,
    AS_EV_MOUSEDOWN,
    AS_EV_MOUSEUP,
    AS_EV_MOUSEMOVE,
    AS_EV_MENU
};

enum {
    AS_KEY_UP = 0x100,
    AS_KEY_DOWN,
    AS_KEY_LEFT,
    AS_KEY_RIGHT,
    AS_KEY_HOME,
    AS_KEY_END,
    AS_KEY_PGUP,
    AS_KEY_PGDN,
    AS_KEY_BACKSPACE,
    AS_KEY_DELETE,
    AS_KEY_RETURN,
    AS_KEY_TAB,
    AS_KEY_ESC,
    AS_KEY_F1,
    AS_KEY_F2,
    AS_KEY_F9
};

#define AS_MOD_SHIFT  0x01U
#define AS_MOD_CTRL   0x02U
#define AS_MOD_AMIGA  0x04U

typedef struct AsEvent {
    int type;
    int key;
    uint32_t mod;
    int x, y;
    int button;
    int cmd;
    int w, h;
} AsEvent;

#define AS_MAX_NAMES 64

typedef struct AsNamedRange {
    char     name[48];
    int      sheet_idx;
    uint32_t c0, r0, c1, r1;
} AsNamedRange;

#define AS_CLIP_HIST_MAX 8

typedef struct AsClipSlot {
    uint32_t     src_c0, src_r0;
    uint32_t     cols, rows;
    char       **raws;
    char       **vals;
    AsCellStyle *styles;
    char         label[64];
} AsClipSlot;

typedef struct AsWorkbook {
    AsSheet     *sheets[AS_MAX_SHEETS];
    int          sheet_count;
    int          active_sheet;
    int          dirty;
    int          auto_calc;
    int          show_grid;
    int          show_formulas;
    char         currency_sym[8];
    char         filename[256];
    AsUndoEntry  undo_ring[AS_UNDO_MAX];
    int          undo_count;
    int          undo_pos;
    /* Named ranges (Excel / Lotus 1-2-3 / SuperCalc) */
    AsNamedRange names[AS_MAX_NAMES];
    int          name_count;
    /* Enhanced Clipboard with 8-slot history & formula/value/style preservation */
    uint32_t     clip_src_c0;
    uint32_t     clip_src_r0;
    uint32_t     clip_cols;
    uint32_t     clip_rows;
    char       **clip_raws;
    char       **clip_vals;
    AsCellStyle *clip_styles;
    AsClipSlot   clip_hist[AS_CLIP_HIST_MAX];
    int          clip_hist_count;
} AsWorkbook;

typedef struct AsApp {
    AsWorkbook *wb;
    /* Display & UI state */
    int         disp_mode;
    int         win_w, win_h;
    int         zoom_pct;        /* 25..400 */
    int         dpi_x, dpi_y;    /* Screen DPI (default 96x96; AGA non-laced 72x36) */
    int         fit_mode;        /* 0=manual, 1=fit-width, 2=fit-sheet */
    int         ui_scale_pct;    /* Screen UI scale: 0=Auto, 75, 100, 125, 150, 200 */
    int         default_font_id; /* Auto-selected outline font if loaded */
    int         clip_unit;       /* Amiga clipboard.device unit 0..9 */
    int         use_toolbar_lib;
    int         use_win_menu;
    int         tabbed_toolbars; /* 1 = tabbed top toolbar (default), 0 = stacked */
    int         active_tab;      /* AS_TAB_* */
    int         toolbars_visible;
    int         native_tb_height;
    /* Formula / Cell / TextBlock inline editing */
    int         editing_cell;
    int         editing_textblk;
    int         selected_obj_id;
    char       *edit_buf;
    size_t      edit_len;
    size_t      edit_cap;
    size_t      edit_cursor;
    int         edit_sel_anchor; /* -1 = none */
    int         modal_sel_anchor;/* -1 = none */
    /* Dragging state */
    int         drag_mode; /* 0=none, 1=sel, 2=col_resize, 3=row_resize, 4=obj_move, 5=obj_resize */
    uint32_t    drag_idx;
    int         drag_start_x, drag_start_y;
    int         drag_orig_x, drag_orig_y, drag_orig_w, drag_orig_h;
    /* Modal dialog state */
    int         modal;
    char        modal_input[256];
    int         modal_cursor;
    int         font_picker_scroll;
    /* Offscreen 32-bit ARGB framebuffer + logical screen-scaling canvas */
    uint32_t   *fb;
    int         fb_w, fb_h;
    uint32_t   *scale_fb;
    int         scale_w, scale_h;
    int         need_redraw;
    int         running;
    char        status_msg[160];
    char        font_drawer[256];
    char        arexx_port[32];  /* Public AmigaOS ARexx port name, e.g. AISHEET.1 */
    void       *plat;
} AsApp;

/* ==================== Utility Helpers ==================== */
void   as_strlcpy(char *dst, const char *src, size_t cap);
int    as_strcasecmp(const char *a, const char *b);
int    as_strncasecmp(const char *a, const char *b, size_t n);
char  *as_strdup(const char *s);
void   as_col_to_name(uint32_t col, char *buf, size_t cap);
int    as_parse_cell_ref(const char *s, uint32_t *col, uint32_t *row, const char **endp);
size_t as_cell_mem_limit(void);

/* ==================== Workbook & Sheet Engine (sheet.c) ==================== */
AsCellStyle as_default_style(void);
AsWorkbook *as_wb_create(void);
void        as_wb_destroy(AsWorkbook *wb);
AsSheet    *as_wb_active(AsWorkbook *wb);
int         as_wb_add_sheet(AsWorkbook *wb, const char *name);
int         as_wb_delete_sheet(AsWorkbook *wb, int idx);
int         as_wb_find_sheet(AsWorkbook *wb, const char *name);
AsCell     *as_sheet_get(const AsSheet *sh, uint32_t col, uint32_t row);
AsCell     *as_sheet_get_or_create(AsSheet *sh, uint32_t col, uint32_t row);
int         as_sheet_set_cell(AsWorkbook *wb, int sheet_idx, uint32_t col, uint32_t row,
                              const char *raw, int record_undo);
void        as_sheet_clear_cell(AsWorkbook *wb, int sheet_idx, uint32_t col, uint32_t row, int record_undo);
void        as_sheet_set_style(AsWorkbook *wb, int sheet_idx, uint32_t col, uint32_t row, const AsCellStyle *st);
int         as_sheet_col_width(const AsSheet *sh, uint32_t col);
void        as_sheet_set_col_width(AsSheet *sh, uint32_t col, int width);
int         as_sheet_row_height(const AsSheet *sh, uint32_t row);
void        as_sheet_set_row_height(AsSheet *sh, uint32_t row, int height);
void        as_sheet_format_cell(const AsWorkbook *wb, const AsCell *c, char *out, size_t cap);
void        as_sheet_selection_norm(const AsSheet *sh, uint32_t *c0, uint32_t *r0, uint32_t *c1, uint32_t *r1);
int         as_wb_undo(AsWorkbook *wb);
int         as_wb_redo(AsWorkbook *wb);
void        as_sheet_insert_row(AsWorkbook *wb, int sheet_idx, uint32_t at_row);
void        as_sheet_delete_row(AsWorkbook *wb, int sheet_idx, uint32_t at_row);
void        as_sheet_insert_col(AsWorkbook *wb, int sheet_idx, uint32_t at_col);
void        as_sheet_delete_col(AsWorkbook *wb, int sheet_idx, uint32_t at_col);
void        as_sheet_sort_selection(AsWorkbook *wb, int sheet_idx, int ascending);
int         as_wb_define_name(AsWorkbook *wb, const char *name, int sheet_idx,
                              uint32_t c0, uint32_t r0, uint32_t c1, uint32_t r1);
const AsNamedRange *as_wb_find_name(const AsWorkbook *wb, const char *name);
void        as_formula_shift_refs(const char *src, int dcol, int drow, char *dst, size_t cap);
void        as_sheet_fill_down(AsWorkbook *wb, int sheet_idx);
void        as_sheet_fill_right(AsWorkbook *wb, int sheet_idx);
int         as_sheet_remove_duplicates(AsWorkbook *wb, int sheet_idx);
int         as_sheet_text_to_columns(AsWorkbook *wb, int sheet_idx, char delim);
void        as_sheet_transpose_selection(AsWorkbook *wb, int sheet_idx);
void        as_sheet_copy_selection(AsWorkbook *wb, int sheet_idx, char **tsv_out);
void        as_sheet_copy_csv(AsWorkbook *wb, int sheet_idx, char **csv_out);
void        as_sheet_paste_tsv(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, const char *tsv);
void        as_sheet_paste_delimited(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, const char *text);
void        as_sheet_paste_internal(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, int values_only);
void        as_sheet_paste_special(AsWorkbook *wb, int sheet_idx, uint32_t dst_c, uint32_t dst_r, int paste_mode);
int         as_wb_clip_history_select(AsWorkbook *wb, int hist_idx);
int         as_sheet_add_image(AsSheet *sh, const uint32_t *argb, int iw, int ih,
                               int x, int y, int w, int h, const char *src_path);
int         as_sheet_add_textblock(AsSheet *sh, const char *text, int x, int y, int w, int h);
int         as_sheet_add_chart(AsSheet *sh, int kind, uint32_t c0, uint32_t r0,
                               uint32_t c1, uint32_t r1, const char *title, int x, int y, int w, int h);
AsObject   *as_sheet_find_object(AsSheet *sh, int id);
void        as_sheet_delete_object(AsSheet *sh, int id);
void        as_sheet_obj_set_text(AsObject *obj, const char *text);
void        as_sheet_obj_bring_front(AsSheet *sh, int id);
void        as_sheet_obj_send_back(AsSheet *sh, int id);

/* ==================== Formula Engine (formula.c) ==================== */
void        as_wb_recalc(AsWorkbook *wb);
const char *as_err_string(AsErrCode err);

/* ==================== Image / ILBM / BMP / PPM (ilbm.c) ==================== */
int  as_img_load_file(const char *path, uint32_t **argb_out, int *w_out, int *h_out);
int  as_img_decode_ilbm_mem(const uint8_t *data, size_t len, uint32_t **argb_out, int *w_out, int *h_out);
int  as_img_encode_ilbm_mem(const uint32_t *argb, int w, int h, uint8_t **out_buf, size_t *out_len);
int  as_img_save_ilbm(const char *path, const uint32_t *argb, int w, int h);
int  as_img_save_ppm(const char *path, const uint32_t *argb, int w, int h);

/* ==================== File I/O Formats (io_formats.c) ==================== */
int  as_io_save_asht(const AsWorkbook *wb, const char *path);
int  as_io_load_asht(AsWorkbook *wb, const char *path);
int  as_io_save_csv(const AsWorkbook *wb, int sheet_idx, const char *path, char delim);
int  as_io_load_csv(AsWorkbook *wb, int sheet_idx, const char *path, char delim);
int  as_io_save_xlsx(const AsWorkbook *wb, const char *path);
int  as_io_load_xlsx(AsWorkbook *wb, const char *path);
int  as_io_save_xls(const AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_load_xls(AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_save_wk1(const AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_load_wk1(AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_save_ods(const AsWorkbook *wb, const char *path);
int  as_io_load_ods(AsWorkbook *wb, const char *path);
int  as_io_save_sylk(const AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_load_sylk(AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_save_dif(const AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_load_dif(AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_save_xml(const AsWorkbook *wb, const char *path);
int  as_io_load_xml(AsWorkbook *wb, const char *path);
int  as_io_save_html(const AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_load_html(AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_save_json(const AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_load_json(AsWorkbook *wb, int sheet_idx, const char *path);
int  as_io_save_auto(const AsWorkbook *wb, const char *path);
int  as_io_load_auto(AsWorkbook *wb, const char *path);
int  as_io_save_ftxt(const AsWorkbook *wb, int sheet_idx, const char *path, int selection_only);
int  as_io_load_ftxt(AsWorkbook *wb, int sheet_idx, const char *path);

/* ==================== PDF Exporter (export_pdf.c) ==================== */
int  as_export_pdf(const AsWorkbook *wb, int sheet_idx, const char *path, int selection_only);

/* ==================== Renderer & UI (render.c, ui.c) ==================== */
void as_app_init(AsApp *app);
void as_app_shutdown(AsApp *app);
void as_render(AsApp *app);
int  as_render_sheet_bitmap(const AsWorkbook *wb, int sheet_idx, int selection_only,
                            uint32_t **argb_out, int *w_out, int *h_out);
void as_ui_dispatch_cmd(AsApp *app, int cmd);
void as_ui_handle_event(AsApp *app, const AsEvent *ev);
int  as_ui_exec_arexx_line(AsApp *app, const char *line, char *reply, size_t rcap);
int  as_ui_exec_arexx_file(AsApp *app, const char *path);
void as_ui_layout_metrics(const AsApp *app, int *tb_y, int *tb_h, int *fb_y, int *fb_h,
                          int *grid_y, int *grid_h, int *tab_y, int *status_y);
void as_app_effective_scale(const AsApp *app, int *sx_pct, int *sy_pct);
int  as_app_screen_scale(const AsApp *app);
void as_app_logical_size(const AsApp *app, int *lw, int *lh);

/* ==================== Platform Layer (amiga_plat.c / host_plat.c) ==================== */
int      as_plat_init(AsApp *app);
void     as_plat_shutdown(AsApp *app);
void     as_plat_present(AsApp *app);
int      as_plat_poll_event(AsApp *app, AsEvent *ev);
void     as_plat_set_title(AsApp *app, const char *title);
void     as_plat_sync_toolbar(AsApp *app);
int      as_plat_file_dialog(AsApp *app, const char *title, int save, char *path_out, size_t cap);
int      as_plat_font_dialog(AsApp *app, char *font_name_out, size_t cap, int *size_out);
size_t   as_plat_avail_mem(void);
void     as_plat_get_date(int *year, int *month, int *day);
int      as_plat_file_exists(const char *path);
/* Amiga Clipboard (IFF FTXT + ILBM via iffparse.library / clipboard.device units 0..9) */
void     as_plat_clip_set_unit(int unit);
int      as_plat_clip_get_unit(void);
int      as_plat_clip_write_text(const char *text);
char    *as_plat_clip_read_text(void);
int      as_plat_clip_write_ilbm(const uint32_t *argb, int w, int h);
int      as_plat_clip_read_ilbm(uint32_t **argb_out, int *w_out, int *h_out);
/* Amiga DataTypes (datatypes.library v39+ Picture & Text import/export) */
int      as_plat_dt_import_image(const char *path, uint32_t **argb_out, int *w_out, int *h_out);
int      as_plat_dt_import_text(const char *path, char **text_out);
int      as_plat_dt_export_image(const char *path, const uint32_t *argb, int w, int h);
int      as_plat_dt_export_text(const char *path, const char *text);
/* Intuition / Workbench DiskFont support */
int      as_plat_wb_font_scan(void (*cb)(const char *name, int size, void *ud), void *ud);
void    *as_plat_wb_font_open(const char *name, int size);
void     as_plat_wb_font_close(void *handle);
int      as_plat_wb_font_render(void *handle, char ch, uint8_t style_flags,
                                uint8_t **alpha_out, int *w_out, int *h_out,
                                int *left_out, int *top_out, int *adv_out);
/* Native AmigaOS ARexx script launcher (via rexxsyslib.library / REXX port) */
int      as_plat_arexx_run_script(AsApp *app, const char *path);

#endif /* AISHEET_H */
