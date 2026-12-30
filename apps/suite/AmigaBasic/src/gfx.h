#ifndef AMIGABASIC_GFX_H
#define AMIGABASIC_GFX_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GFX_MAX_WINDOWS 16
#define GFX_MAX_OBJECTS 32
#define GFX_MAX_AREA_PTS 256

typedef enum GfxDisplayMode {
    GFX_DISPLAY_AUTO = 0,
    GFX_DISPLAY_RTG  = 1,
    GFX_DISPLAY_AGA  = 2
} GfxDisplayMode;

typedef enum GfxEventType {
    GFX_EVT_NONE = 0,
    GFX_EVT_KEY,
    GFX_EVT_MOUSE_DOWN,
    GFX_EVT_MOUSE_UP,
    GFX_EVT_MOUSE_MOVE,
    GFX_EVT_MENU,
    GFX_EVT_CLOSE
} GfxEventType;

enum GfxSpecialKey {
    GFX_KEY_UP = 256,
    GFX_KEY_DOWN,
    GFX_KEY_LEFT,
    GFX_KEY_RIGHT,
    GFX_KEY_HOME,
    GFX_KEY_END,
    GFX_KEY_PGUP,
    GFX_KEY_PGDN,
    GFX_KEY_DELETE,
    GFX_KEY_HELP,
    GFX_KEY_F1,
    GFX_KEY_F2,
    GFX_KEY_F3,
    GFX_KEY_F4,
    GFX_KEY_F5,
    GFX_KEY_F6,
    GFX_KEY_F7,
    GFX_KEY_F8,
    GFX_KEY_F9,
    GFX_KEY_F10
};

#define GFX_MOD_SHIFT 1
#define GFX_MOD_CTRL  2
#define GFX_MOD_ALT   4
#define GFX_MOD_AMIGA 8

typedef struct GfxEvent {
    GfxEventType type;
    int key;
    int mods;
    int x, y;
    int button;
    int menu_id;
} GfxEvent;

typedef struct GfxWindow {
    int active;
    int x, y, w, h;
    int inner_x, inner_y, inner_w, inner_h;
    int cur_x, cur_y;
    char title[64];
} GfxWindow;

typedef struct GfxObject {
    int active;
    int visible;
    int moving;
    int w, h;
    int priority;
    double x, y;
    double vx, vy;
    double ax, ay;
    uint8_t *pixels;
    uint8_t *bg_save;
    int bg_x, bg_y, has_bg;
} GfxObject;

typedef struct GfxContext GfxContext;

struct GfxContext {
    int width, height, depth;
    int backend_active; /* 0=headless, 1=RTG, 2=AGA */
    int is_ide;
    int open;
    int dirty;
    int draw_ops;       /* batched present counter */
    char mode_desc[64];

    uint8_t *fb;
    uint32_t palette_argb[256];

    /* AmigaBASIC drawing state */
    int fg_pen;
    int bg_pen;
    int cur_x;
    int cur_y;
    int text_row;
    int text_col;
    uint16_t line_pat;
    uint16_t area_pat[16];
    int area_pat_rows;
    int area_xs[GFX_MAX_AREA_PTS];
    int area_ys[GFX_MAX_AREA_PTS];
    int area_count;
    int active_win;
    GfxWindow windows[GFX_MAX_WINDOWS];
    GfxObject objects[GFX_MAX_OBJECTS];

    /* Mouse state for MOUSE(0..6) */
    int mouse_x, mouse_y;
    int mouse_down_x, mouse_down_y;
    int mouse_btn;
    int mouse_status;

    void *platform;
};

/* Core drawing engine (src/gfx_draw.c) */
GfxContext *gfx_create(int width, int height, int depth);
void gfx_destroy(GfxContext *g);
void gfx_init_palette(GfxContext *g);
void gfx_reset_state(GfxContext *g);
int  gfx_resize(GfxContext *g, int width, int height, int depth);
void gfx_set_palette_f(GfxContext *g, int reg, double r, double gr, double b);
void gfx_clear(GfxContext *g, int color);
void gfx_clear_win(GfxContext *g, int color);
void gfx_plot_raw(GfxContext *g, int x, int y, uint8_t color);
void gfx_pset(GfxContext *g, int x, int y, int color);
int  gfx_point(const GfxContext *g, int x, int y);
void gfx_fill_rect_raw(GfxContext *g, int x, int y, int w, int h, uint8_t color);
void gfx_rect_raw(GfxContext *g, int x, int y, int w, int h, uint8_t color);
void gfx_hline_raw(GfxContext *g, int x, int y, int w, uint8_t color);
void gfx_vline_raw(GfxContext *g, int x, int y, int h, uint8_t color);
void gfx_line(GfxContext *g, int x0, int y0, int x1, int y1, int color, int style);
void gfx_circle(GfxContext *g, int cx, int cy, int r, int color,
                double start_rad, double end_rad, double aspect);
void gfx_paint(GfxContext *g, int sx, int sy, int fill_c, int border_c);
void gfx_area_add(GfxContext *g, int x, int y);
void gfx_area_fill(GfxContext *g, int mode);
void gfx_scroll(GfxContext *g, int x1, int y1, int x2, int y2, int dx, int dy);
void gfx_get_bob(const GfxContext *g, int x1, int y1, int x2, int y2,
                 int16_t *arr, size_t len, int *err);
void gfx_put_bob(GfxContext *g, int x, int y, const int16_t *arr,
                 size_t len, int mode, int *err);
void gfx_open_window(GfxContext *g, int id, int x1, int y1, int x2, int y2, const char *title);
void gfx_close_window(GfxContext *g, int id);
void gfx_draw_char_raw(GfxContext *g, int x, int y, unsigned char ch,
                       uint8_t fg, uint8_t bg, int use_bg);
void gfx_draw_text_raw(GfxContext *g, int x, int y, const char *s,
                       uint8_t fg, uint8_t bg, int use_bg);
void gfx_print_str(GfxContext *g, const char *s, size_t len);
void gfx_objects_step(GfxContext *g, double dt);
int  gfx_object_hit(const GfxContext *g, int id);
int  gfx_save_ppm(const GfxContext *g, const char *path);

/* Batched presentation */
void gfx_mark_dirty(GfxContext *g, int immediate);

/* Platform backend (src/amiga_gfx.c / src/host_gfx.c) */
int  gfx_plat_open(GfxContext *g, int display_pref, int w, int h, int d,
                   int is_ide, const char *title, char *errbuf, size_t errcap);
void gfx_plat_close(GfxContext *g);
void gfx_plat_sync_palette(GfxContext *g);
void gfx_plat_present(GfxContext *g);
int  gfx_plat_poll_event(GfxContext *g, GfxEvent *ev);
int  gfx_plat_wait_event(GfxContext *g, GfxEvent *ev, int timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* AMIGABASIC_GFX_H */
