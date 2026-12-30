#ifndef ABASIC_GFX_H
#define ABASIC_GFX_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GFX_MAX_WINDOWS 16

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

/* Special virtual key codes above 255 */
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

/* Qualifier bits */
#define GFX_MOD_SHIFT  1
#define GFX_MOD_CTRL   2
#define GFX_MOD_ALT    4
#define GFX_MOD_AMIGA  8

typedef struct GfxEvent {
    GfxEventType type;
    int key;        /* ASCII 1..127 or GfxSpecialKey */
    int mods;       /* GFX_MOD_* */
    int x;
    int y;
    int button;     /* 0 = left, 1 = right */
    int menu_id;
} GfxEvent;

typedef struct GfxWindow {
    int active;
    int x;
    int y;
    int w;
    int h;
    int cur_x;      /* text cursor column in pixels relative to inner rect */
    int cur_y;      /* text cursor row in pixels relative to inner rect */
    int inner_x;
    int inner_y;
    int inner_w;
    int inner_h;
    char title[64];
} GfxWindow;

typedef struct GfxContext GfxContext;

struct GfxContext {
    int width;
    int height;
    int depth;          /* 1..8 bitplanes logically (default 4 = 16 colors, AGA 8 = 256) */
    int backend_active; /* 0 = headless, 1 = RTG, 2 = AGA */
    int is_ide;         /* 1 when running IDE screen */
    int open;
    char mode_desc[64];

    uint8_t *fb;                /* 8-bit chunky framebuffer (width * height) */
    uint32_t palette_argb[256]; /* 0x00RRGGBB */
    uint8_t  palette_rgb4[32][3]; /* Amiga 0..15 RGB per register */

    /* Drawing state */
    int pen_a;          /* primary foreground pen */
    int pen_b;          /* secondary background pen */
    int pen_o;          /* outline pen */
    int draw_mode;      /* 0 = JAM1, 1 = JAM2, 2 = XOR */
    int outline;        /* 0 or 1 */
    uint16_t line_pat;  /* 16-bit line mask */
    uint16_t fill_pat[16];
    int fill_pat_rows;
    int font_id;        /* 0, 1, 2 */
    int cur_px;         /* pixel cursor X */
    int cur_py;         /* pixel cursor Y */
    int text_cx;        /* character cursor X */
    int text_cy;        /* character cursor Y */
    int graphic_text;   /* 0 = char coords, 1 = pixel coords */
    int inverse;        /* 0 or 1 */
    int screen_top;     /* SCREEN top% offset */
    int active_win;     /* 0 = full screen, 1..15 = custom window */
    GfxWindow windows[GFX_MAX_WINDOWS];

    /* Mouse tracking */
    int mouse_x;
    int mouse_y;
    int mouse_btn_left;
    int mouse_clicked;
    int mouse_click_x;
    int mouse_click_y;

    /* Platform handle */
    void *platform;
    /* Optional IDE saved framebuffer snapshot */
    uint8_t *saved_fb;
    int saved_w;
    int saved_h;
};

/* Core graphics drawing engine (src/gfx_draw.c) */
GfxContext *gfx_create_context(int width, int height, int depth);
void gfx_destroy_context(GfxContext *g);
void gfx_init_default_palette(GfxContext *g);
void gfx_reset_state(GfxContext *g);
int  gfx_resize_buffer(GfxContext *g, int width, int height, int depth);
void gfx_set_rgb4(GfxContext *g, int reg, int r, int gr, int b);
void gfx_get_rgb4(const GfxContext *g, int reg, int *r, int *gr, int *b);
void gfx_clear(GfxContext *g, int color);
void gfx_clear_window(GfxContext *g, int win_id, int color);
void gfx_plot_raw(GfxContext *g, int x, int y, uint8_t color);
void gfx_plot(GfxContext *g, int x, int y, int color);
void gfx_plot_pat(GfxContext *g, int x, int y, int set_bit);
int  gfx_get_pixel(const GfxContext *g, int x, int y);
void gfx_line(GfxContext *g, int x0, int y0, int x1, int y1, int color, int use_pat);
void gfx_box(GfxContext *g, int x0, int y0, int x1, int y1, int fill);
void gfx_fill_rect_raw(GfxContext *g, int x, int y, int w, int h, uint8_t color);
void gfx_rect_raw(GfxContext *g, int x, int y, int w, int h, uint8_t color);
void gfx_hline_raw(GfxContext *g, int x, int y, int w, uint8_t color);
void gfx_vline_raw(GfxContext *g, int x, int y, int h, uint8_t color);
void gfx_circle(GfxContext *g, int cx, int cy, int r, double aspect);
void gfx_fill_polygon(GfxContext *g, const int *xs, const int *ys, int n);
void gfx_paint(GfxContext *g, int sx, int sy, int mode);
void gfx_draw_char_raw(GfxContext *g, int x, int y, unsigned char ch,
                       uint8_t fg, uint8_t bg, int use_bg, int scale_y);
void gfx_draw_text_raw(GfxContext *g, int x, int y, const char *s,
                       uint8_t fg, uint8_t bg, int use_bg, int scale_y);
void gfx_print_str(GfxContext *g, const char *s, size_t len);
void gfx_print_at(GfxContext *g, int x, int y);
void gfx_set_font(GfxContext *g, int font_id);
void gfx_open_window(GfxContext *g, int win_id, int x, int y, int w, int h,
                     const char *title);
void gfx_close_window(GfxContext *g, int win_id);
void gfx_sshape(const GfxContext *g, int x0, int y0, int x1, int y1,
                int32_t *arr, size_t arr_len, int *err_out);
void gfx_gshape(GfxContext *g, int x, int y, const int32_t *arr,
                size_t arr_len, int mode, int *err_out);
int  gfx_save_ppm(const GfxContext *g, const char *path);

/* Platform backend (src/amiga_gfx.c / src/host_gfx.c) */
int  gfx_plat_open(GfxContext *g, int display_pref, int width, int height,
                   int depth, int is_ide, const char *title,
                   char *errbuf, size_t errcap);
void gfx_plat_close(GfxContext *g);
void gfx_plat_sync_palette(GfxContext *g);
void gfx_plat_present(GfxContext *g);
int  gfx_plat_poll_event(GfxContext *g, GfxEvent *ev);
int  gfx_plat_wait_event(GfxContext *g, GfxEvent *ev, int timeout_ms);
void gfx_plat_set_title(GfxContext *g, const char *title);

#ifdef __cplusplus
}
#endif

#endif /* ABASIC_GFX_H */
