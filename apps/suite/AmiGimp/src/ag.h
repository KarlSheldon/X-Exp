#ifndef AMIGIMP_AG_H
#define AMIGIMP_AG_H

#include <stddef.h>
#include <stdint.h>

#define AG_VERSION       "3.2.1"
#define AG_DATE          "29.12.2026"
#define AG_APP_NAME      "AmiGimp"

#define AG_MAX_LAYERS    16
#define AG_MAX_UNDO      16
#define AG_MAX_IMG_W     2048
#define AG_MAX_IMG_H     2048
#define AG_MAX_POINTS    64
#define AG_MAX_TEXT      128
#define AG_MAX_NAME      48
#define AG_MAX_PATH      256
#define AG_PALETTE_SIZE  32

/* Keyboard modifiers */
#define AG_MOD_SHIFT     0x01U
#define AG_MOD_CTRL      0x02U
#define AG_MOD_ALT       0x04U
#define AG_MOD_AMIGA     0x08U

/* Special key codes */
enum {
    AG_KEY_NONE = 0,
    AG_KEY_BACKSPACE,
    AG_KEY_RETURN,
    AG_KEY_ESC,
    AG_KEY_DELETE,
    AG_KEY_LEFT,
    AG_KEY_RIGHT,
    AG_KEY_UP,
    AG_KEY_DOWN,
    AG_KEY_TAB
};

/* GIMP 3.2 Tools */
typedef enum {
    AG_TOOL_MOVE = 0,
    AG_TOOL_RECT_SEL,
    AG_TOOL_ELLIPSE_SEL,
    AG_TOOL_LASSO_SEL,
    AG_TOOL_WAND_SEL,
    AG_TOOL_CROP,
    AG_TOOL_EYEDROP,
    AG_TOOL_ZOOM,
    AG_TOOL_BUCKET,
    AG_TOOL_GRADIENT,
    AG_TOOL_BRUSH,
    AG_TOOL_PENCIL,
    AG_TOOL_AIRBRUSH,
    AG_TOOL_ERASER,
    AG_TOOL_CLONE,
    AG_TOOL_SMUDGE,
    AG_TOOL_DODGE,
    AG_TOOL_PATH,
    AG_TOOL_TEXT,
    AG_TOOL_COUNT
} AgTool;

/* GIMP 3.2 Blend / Paint Modes (including GIMP 3.2 Overwrite mode) */
typedef enum {
    AG_BLEND_NORMAL = 0,
    AG_BLEND_MULTIPLY,
    AG_BLEND_SCREEN,
    AG_BLEND_OVERLAY,
    AG_BLEND_DARKEN,
    AG_BLEND_LIGHTEN,
    AG_BLEND_DIFFERENCE,
    AG_BLEND_ADDITION,
    AG_BLEND_SUBTRACT,
    AG_BLEND_OVERWRITE,
    AG_BLEND_COUNT
} AgBlendMode;

/* GIMP 3.2 Layer Types (Raster + Non-Destructive Vector / Text / Link layers) */
typedef enum {
    AG_LAYER_RASTER = 0,
    AG_LAYER_VECTOR,
    AG_LAYER_TEXT,
    AG_LAYER_LINK
} AgLayerType;

/* Brush Shapes */
typedef enum {
    AG_BRUSH_ROUND_SOFT = 0,
    AG_BRUSH_ROUND_HARD,
    AG_BRUSH_SQUARE,
    AG_BRUSH_CALLIGRAPHY,
    AG_BRUSH_STAR,
    AG_BRUSH_AIRBRUSH,
    AG_BRUSH_CHARCOAL,
    AG_BRUSH_CROSSHATCH,
    AG_BRUSH_COUNT
} AgBrushShape;

/* Non-Destructive Filter Types (GIMP 3.2 NDE stack) */
typedef enum {
    AG_NDE_NONE = 0,
    AG_NDE_BLUR,
    AG_NDE_SHARPEN,
    AG_NDE_BRIGHT_CONTRAST,
    AG_NDE_VIBRANCE,
    AG_NDE_SEPIA,
    AG_NDE_INVERT,
    AG_NDE_DESATURATE,
    AG_NDE_EMBOSS,
    AG_NDE_EDGE,
    AG_NDE_POSTERIZE,
    AG_NDE_PIXELIZE,
    AG_NDE_VIGNETTE
} AgNdeFilter;

/* Ribbon Tabs */
typedef enum {
    AG_TAB_FILE = 0,
    AG_TAB_PAINT,
    AG_TAB_SELECT,
    AG_TAB_LAYERS,
    AG_TAB_FILTERS,
    AG_TAB_COUNT
} AgRibbonTab;

/* Right Dock Upper Tabs */
typedef enum {
    AG_DOCK_LAYERS = 0,
    AG_DOCK_CHANNELS,
    AG_DOCK_PATHS,
    AG_DOCK_HISTORY
} AgUpperDockTab;

/* Right Dock Lower Tabs */
typedef enum {
    AG_LDOCK_COLORS = 0,
    AG_LDOCK_BRUSHES,
    AG_LDOCK_SWATCHES,
    AG_LDOCK_HISTOGRAM
} AgLowerDockTab;

/* Vector shape types for GIMP 3.2 Vector Layers */
typedef enum {
    AG_VEC_RECT = 0,
    AG_VEC_ELLIPSE,
    AG_VEC_STAR,
    AG_VEC_POLYLINE
} AgVecShape;

/* Command IDs (shared by Intuition Menus, toolbar.library, ribbon, ARexx & keyboard) */
enum {
    AG_CMD_NONE = 0,

    /* File & DataTypes I/O */
    AG_CMD_NEW = 100,
    AG_CMD_OPEN,
    AG_CMD_SAVE_XCF,
    AG_CMD_SAVE_AS,
    AG_CMD_IMPORT_DT,
    AG_CMD_IMPORT_DT_TEXT,
    AG_CMD_EXPORT_PNG,
    AG_CMD_EXPORT_ILBM,
    AG_CMD_EXPORT_BMP,
    AG_CMD_EXPORT_PPM,
    AG_CMD_EXPORT_TGA,
    AG_CMD_EXPORT_DT_SEL,
    AG_CMD_EXPORT_DT_TXT,
    AG_CMD_DOC_INFO,
    AG_CMD_ABOUT,
    AG_CMD_QUIT,

    /* Edit & Full Clipboard */
    AG_CMD_UNDO = 150,
    AG_CMD_REDO,
    AG_CMD_CUT,
    AG_CMD_COPY,
    AG_CMD_COPY_VISIBLE,
    AG_CMD_PASTE,
    AG_CMD_PASTE_INTO,
    AG_CMD_PASTE_TEXT,
    AG_CMD_CLIP_UNIT_CYCLE,
    AG_CMD_CLIP_CLEAR,
    AG_CMD_CLIP_INFO,
    AG_CMD_CLEAR,
    AG_CMD_FILL_FG,
    AG_CMD_FILL_BG,

    /* Select */
    AG_CMD_SEL_ALL = 200,
    AG_CMD_SEL_NONE,
    AG_CMD_SEL_INVERT,
    AG_CMD_SEL_CROP,

    /* View & Enhanced On-Screen Scaling */
    AG_CMD_ZOOM_IN = 250,
    AG_CMD_ZOOM_OUT,
    AG_CMD_ZOOM_100,
    AG_CMD_ZOOM_FIT,
    AG_CMD_ZOOM_FIT_WIDTH,
    AG_CMD_ZOOM_FIT_SEL,
    AG_CMD_ZOOM_200,
    AG_CMD_ZOOM_400,
    AG_CMD_TOGGLE_ENHANCED_SCALE,
    AG_CMD_DPI_CYCLE,
    AG_CMD_TOGGLE_ASPECT_2X,
    AG_CMD_TOGGLE_GRID,
    AG_CMD_TOGGLE_RULERS,
    AG_CMD_TOGGLE_DOCKS,
    AG_CMD_TOGGLE_RIBBON,

    /* Image */
    AG_CMD_IMG_FLIP_H = 300,
    AG_CMD_IMG_FLIP_V,
    AG_CMD_IMG_ROTATE_CW,
    AG_CMD_IMG_ROTATE_CCW,
    AG_CMD_IMG_SCALE_HALF,
    AG_CMD_IMG_SCALE_DOUBLE,
    AG_CMD_IMG_FLATTEN,

    /* Layer */
    AG_CMD_LAYER_NEW = 350,
    AG_CMD_LAYER_NEW_VECTOR,
    AG_CMD_LAYER_NEW_TEXT,
    AG_CMD_LAYER_DUP,
    AG_CMD_LAYER_DEL,
    AG_CMD_LAYER_UP,
    AG_CMD_LAYER_DOWN,
    AG_CMD_LAYER_MERGE_DOWN,
    AG_CMD_LAYER_TOGGLE_VIS,
    AG_CMD_LAYER_RASTERIZE,
    AG_CMD_LAYER_REVERT_RAST,
    AG_CMD_LAYER_CYCLE_BLEND,
    AG_CMD_LAYER_OPACITY_UP,
    AG_CMD_LAYER_OPACITY_DN,

    /* Colors */
    AG_CMD_COL_BRIGHT_UP = 400,
    AG_CMD_COL_BRIGHT_DN,
    AG_CMD_COL_CONTRAST_UP,
    AG_CMD_COL_VIBRANCE_UP,
    AG_CMD_COL_INVERT,
    AG_CMD_COL_DESATURATE,
    AG_CMD_COL_AUTO_LEVELS,
    AG_CMD_COL_SEPIA,
    AG_CMD_COL_THRESHOLD,
    AG_CMD_COL_SWAP_FGBG,
    AG_CMD_COL_RESET_FGBG,

    /* Filters */
    AG_CMD_FLT_BLUR = 450,
    AG_CMD_FLT_SHARPEN,
    AG_CMD_FLT_EMBOSS,
    AG_CMD_FLT_EDGE,
    AG_CMD_FLT_POSTERIZE,
    AG_CMD_FLT_PIXELIZE,
    AG_CMD_FLT_NOISE,
    AG_CMD_FLT_VIGNETTE,
    AG_CMD_FLT_DROP_SHADOW,
    AG_CMD_FLT_NDE_TOGGLE,
    AG_CMD_FLT_NDE_CLEAR,

    /* Tools */
    AG_CMD_TOOL_BASE = 500,

    /* Ribbon Tabs */
    AG_CMD_TAB_FILE = 550,
    AG_CMD_TAB_PAINT,
    AG_CMD_TAB_SELECT,
    AG_CMD_TAB_LAYERS,
    AG_CMD_TAB_FILTERS,

    /* ARexx */
    AG_CMD_AREXX_RUN = 600,
    AG_CMD_AREXX_M1,
    AG_CMD_AREXX_M2,
    AG_CMD_AREXX_M3,
    AG_CMD_AREXX_M4
};

/* Layer structure */
typedef struct AgLayer {
    char         name[AG_MAX_NAME];
    AgLayerType  type;
    int          visible;
    int          locked;
    int          rasterized;
    int          opacity;      /* 0..255 */
    AgBlendMode  blend;
    int          offset_x;
    int          offset_y;
    int          w;
    int          h;
    uint32_t    *pixels;

    /* Non-destructive Vector Layer parameters */
    AgVecShape   vec_shape;
    int          vec_x0, vec_y0, vec_x1, vec_y1;
    int          vec_stroke_w;
    uint32_t     vec_stroke_col;
    uint32_t     vec_fill_col;
    int          vec_has_fill;
    int          vec_has_stroke;
    int          vec_pt_count;
    int16_t      vec_pts_x[AG_MAX_POINTS];
    int16_t      vec_pts_y[AG_MAX_POINTS];

    /* Non-destructive Text Layer parameters */
    char         text_str[AG_MAX_TEXT];
    int          text_x, text_y;
    int          text_scale;
    uint32_t     text_color;

    /* Non-destructive Filter (NDE) */
    AgNdeFilter  nde_filter;
    int          nde_enabled;
    int          nde_strength;
} AgLayer;

/* Undo snapshot */
typedef struct AgUndoStep {
    char         label[40];
    int          img_w;
    int          img_h;
    int          layer_idx;
    int          layer_count;
    AgLayer      saved_layer;
} AgUndoStep;

/* Selection Mask */
typedef struct AgSelection {
    int          active;
    int          x0, y0, x1, y1;
    uint8_t     *mask;
} AgSelection;

/* Image Document */
typedef struct AgImage {
    char         filename[AG_MAX_PATH];
    int          w;
    int          h;
    int          modified;
    int          layer_count;
    int          active_layer;
    uint32_t     sel_layers_mask;
    AgLayer      layers[AG_MAX_LAYERS];
    uint32_t    *composite;
    int          chan_vis[4];
    AgSelection  sel;
    uint32_t     hist_r[64];
    uint32_t     hist_g[64];
    uint32_t     hist_b[64];
    uint32_t     hist_l[64];
    int          hist_dirty;
} AgImage;

/* Tool Options */
typedef struct AgToolOpts {
    AgTool       active_tool;
    AgBlendMode  paint_mode;
    int          opacity;
    int          brush_size;
    int          hardness;
    AgBrushShape brush_shape;
    int          tolerance;
    uint32_t     fg_color;
    uint32_t     bg_color;
    int          clone_set;
    int          clone_src_x;
    int          clone_src_y;
} AgToolOpts;

/* Preferences & CLI Options */
typedef struct AgOpts {
    int          use_toolbar;
    int          use_winmenu;
    int          show_ribbon;
    int          show_docks;
    int          show_grid;
    int          show_rulers;
    int          enhanced_scaling; /* 1=16.8 fixed-point bilinear smooth scaling, 0=nearest pixel */
    int          screen_dpi;       /* 72, 96, 120, 144 */
    int          aspect_2x;        /* 1=AGA/PAL/NTSC non-laced 2:1 pixel aspect correction */
    int          aspect_override;  /* -1=auto, 0=off, 1=on */
    int          win_w;
    int          win_h;
    int          zoom_pct;
    int          clip_unit;
    char         arexx_port[32];
    char         open_path[AG_MAX_PATH];
    char         dump_path[AG_MAX_PATH];
    char         export_path[AG_MAX_PATH];
    char         rx_cmd[256];
    char         rx_script[AG_MAX_PATH];
    int          info_only;
} AgOpts;

/* UI Hit-Test Rectangle */
typedef struct AgRect {
    int x, y, w, h;
} AgRect;

/* Internal Clipboard Mirror (in addition to AmigaOS iffparse.library units 0..9) */
typedef struct AgClipState {
    uint32_t    *pixels;
    int          w;
    int          h;
    char        *text;
    uint32_t     os_hash;
} AgClipState;

/* Application Context */
typedef struct AgApp {
    AgImage      img;
    AgToolOpts   tool;
    AgOpts       opts;
    AgClipState  clip;

    /* Viewport & Canvas Transform */
    int          win_w;
    int          win_h;
    int          fb_w;
    int          fb_h;
    uint32_t    *fb;
    int          zoom_pct;
    int          pan_x;
    int          pan_y;
    int          cursor_cx;
    int          cursor_cy;
    int          cursor_in_canvas;

    /* UI State */
    AgRibbonTab    ribbon_tab;
    AgUpperDockTab upper_dock;
    AgLowerDockTab lower_dock;
    int            native_toolbar_active;
    int            running;
    int            dirty_composite;
    int            dirty_render;
    char           status_msg[128];
    int            marching_phase;

    /* Interactive Drag State */
    int            dragging;
    int            drag_mode;
    int            drag_start_cx;
    int            drag_start_cy;
    int            drag_last_cx;
    int            drag_last_cy;

    /* Undo/Redo Stack */
    AgUndoStep     undo[AG_MAX_UNDO];
    int            undo_count;
    int            undo_pos;

    /* Palette */
    uint32_t       palette[AG_PALETTE_SIZE];

    /* Computed Layout Rects */
    AgRect         rc_ribbon_tabs;
    AgRect         rc_ribbon_bar;
    AgRect         rc_left_dock;
    AgRect         rc_toolbox;
    AgRect         rc_toolopts;
    AgRect         rc_right_dock;
    AgRect         rc_upper_dock;
    AgRect         rc_lower_dock;
    AgRect         rc_canvas_area;
    AgRect         rc_status_bar;

    /* Platform Callbacks */
    void          *plat_ctx;
    int          (*plat_file_req)(struct AgApp *app, const char *title, int save, char *out_path, size_t cap);
    void         (*plat_sync_chrome)(struct AgApp *app);
    int          (*plat_clip_write)(int unit, const uint8_t *data, size_t len);
    int          (*plat_clip_read)(int unit, uint8_t **out, size_t *out_len);
    int          (*plat_dt_load_picture)(const char *path, uint32_t **out_argb, int *out_w, int *out_h);
    int          (*plat_dt_load_text)(const char *path, char **out_text, size_t *out_len);
    int          (*plat_dt_load_clip_picture)(int unit, uint32_t **out_argb, int *out_w, int *out_h);
} AgApp;

/* Utility helpers (src/image.c) */
void     ag_strlcpy(char *dst, const char *src, size_t cap);
int      ag_strcasecmp(const char *a, const char *b);
uint16_t ag_read_be16(const uint8_t *p);
uint32_t ag_read_be32(const uint8_t *p);
void     ag_write_be16(uint8_t *p, uint16_t v);
void     ag_write_be32(uint8_t *p, uint32_t v);
uint16_t ag_read_le16(const uint8_t *p);
uint32_t ag_read_le32(const uint8_t *p);
void     ag_write_le16(uint8_t *p, uint16_t v);
void     ag_write_le32(uint8_t *p, uint32_t v);
int      ag_clamp(int v, int lo, int hi);

/* Image & Layer Engine (src/image.c) */
void     ag_app_init(AgApp *app);
void     ag_app_free(AgApp *app);
int      ag_img_create(AgImage *img, int w, int h, uint32_t bg_color);
void     ag_img_free(AgImage *img);
void     ag_img_create_demo(AgApp *app);
int      ag_layer_add_raster(AgImage *img, const char *name, uint32_t fill_col);
int      ag_layer_add_vector(AgImage *img, const char *name, AgVecShape shape,
                             int x0, int y0, int x1, int y1,
                             uint32_t stroke_col, uint32_t fill_col, int stroke_w);
int      ag_layer_add_text(AgImage *img, const char *name, const char *text,
                           int x, int y, int scale, uint32_t color);
int      ag_layer_duplicate(AgImage *img, int idx);
int      ag_layer_delete(AgImage *img, int idx);
int      ag_layer_move(AgImage *img, int idx, int delta);
int      ag_layer_merge_down(AgImage *img, int idx);
void     ag_layer_rerender_procedural(AgLayer *ly);
void     ag_img_composite(AgImage *img);
void     ag_img_compute_histogram(AgImage *img);
void     ag_img_flip(AgImage *img, int horizontal);
void     ag_img_rotate90(AgImage *img, int clockwise);
int      ag_img_scale(AgImage *img, int new_w, int new_h);
int      ag_img_crop(AgImage *img, int x0, int y0, int x1, int y1);
void     ag_img_flatten(AgImage *img);

/* Undo / History (src/image.c) */
void     ag_undo_clear(AgApp *app);
void     ag_undo_push(AgApp *app, const char *label);
int      ag_undo_perform(AgApp *app);
int      ag_redo_perform(AgApp *app);
int      ag_undo_jump(AgApp *app, int target_idx);

/* Painting, Selection & Filters (src/paint.c) */
uint32_t ag_blend_pixel(uint32_t dst, uint32_t src, AgBlendMode mode, int opacity);
void     ag_paint_dab(AgApp *app, int cx, int cy);
void     ag_paint_stroke(AgApp *app, int x0, int y0, int x1, int y1);
void     ag_paint_bucket(AgApp *app, int sx, int sy, uint32_t color);
void     ag_paint_gradient(AgApp *app, int x0, int y0, int x1, int y1);
void     ag_sel_clear(AgImage *img);
void     ag_sel_all(AgImage *img);
void     ag_sel_invert(AgImage *img);
void     ag_sel_rect(AgImage *img, int x0, int y0, int x1, int y1);
void     ag_sel_ellipse(AgImage *img, int x0, int y0, int x1, int y1);
void     ag_sel_wand(AgImage *img, int sx, int sy, int tolerance);
void     ag_apply_filter_buf(uint32_t *buf, int w, int h, AgNdeFilter flt, int strength);
void     ag_apply_color_op(AgApp *app, int cmd);
void     ag_apply_filter_cmd(AgApp *app, int cmd);

/* Full Clipboard (src/clipboard.c) */
int      ag_clip_copy(AgApp *app, int copy_visible);
int      ag_clip_cut(AgApp *app);
int      ag_clip_paste(AgApp *app, int into_active);
int      ag_clip_paste_text(AgApp *app);
void     ag_clip_clear(AgApp *app);
void     ag_clip_info(AgApp *app, char *out, size_t cap);
void     ag_clip_free(AgClipState *clip);

/* Full DataTypes Import & Export (src/datatypes_io.c) */
int      ag_dt_decode_png(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h);
int      ag_dt_import_any(AgApp *app, const char *path);
int      ag_dt_import_text(AgApp *app, const char *path);
int      ag_dt_export_selection(AgApp *app, const char *path);
int      ag_dt_export_ftxt(AgApp *app, const char *path);

/* Codecs & File I/O (src/io_formats.c & src/ilbm.c) */
int      ag_ilbm_decode(const uint8_t *data, size_t len, uint32_t **out_argb, int *out_w, int *out_h);
int      ag_ilbm_encode_24(const uint32_t *argb, int w, int h, uint8_t **out_data, size_t *out_len);
int      ag_save_xcf(const AgImage *img, const char *path);
int      ag_load_xcf(AgImage *img, const char *path);
int      ag_save_png(const uint32_t *argb, int w, int h, const char *path);
int      ag_save_bmp(const uint32_t *argb, int w, int h, const char *path);
int      ag_load_bmp(const char *path, uint32_t **out_argb, int *out_w, int *out_h);
int      ag_save_ppm(const uint32_t *argb, int w, int h, const char *path);
int      ag_load_ppm(const char *path, uint32_t **out_argb, int *out_w, int *out_h);
int      ag_save_tga(const uint32_t *argb, int w, int h, const char *path);
int      ag_load_tga(const char *path, uint32_t **out_argb, int *out_w, int *out_h);
int      ag_load_any_image(AgApp *app, const char *path);
int      ag_export_image(AgApp *app, const char *path);

/* Full ARexx Engine (src/arexx.c) */
int      ag_arexx_exec(AgApp *app, const char *cmd_line, char *reply, size_t reply_cap);
int      ag_arexx_run_file(AgApp *app, const char *path, char *reply, size_t reply_cap);
void     ag_arexx_run_macro(AgApp *app, int macro_idx);

/* Renderer & UI (src/render.c & src/ui.c) */
void     ag_render_app(AgApp *app);
void     ag_layout_ui(AgApp *app);
void     ag_exec_cmd(AgApp *app, int cmd);
void     ag_handle_mouse_down(AgApp *app, int mx, int my, int btn, int dbl, uint32_t mods);
void     ag_handle_mouse_move(AgApp *app, int mx, int my, uint32_t mods);
void     ag_handle_mouse_up(AgApp *app, int mx, int my, int btn);
void     ag_handle_key(AgApp *app, int special_key, char ch, uint32_t mods);
const char *ag_tool_name(AgTool t);
const char *ag_blend_name(AgBlendMode m);
const char *ag_nde_name(AgNdeFilter f);

/* Platform Entry Point (src/amiga_plat.c / src/host_plat.c) */
int      ag_plat_run(AgApp *app);

#endif /* AMIGIMP_AG_H */
