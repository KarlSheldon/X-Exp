#ifndef AIX_DISP_OUT_H
#define AIX_DISP_OUT_H

#include <stdint.h>
#include <stddef.h>
#include "amigaos68k/amiga_lvo.h"
#include "mesa/mesa_pv.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AIX_DISP_SCALED     0
#define AIX_DISP_FIXED      1
#define AIX_DISP_FULLSCREEN 2

#define AIX_EV_NONE         AMIGA_WB_EV_NONE
#define AIX_EV_CLOSE        AMIGA_WB_EV_CLOSE
#define AIX_EV_MOUSE_DOWN   AMIGA_WB_EV_MOUSE_DOWN
#define AIX_EV_MOUSE_UP     AMIGA_WB_EV_MOUSE_UP
#define AIX_EV_MOUSE_MOVE   AMIGA_WB_EV_MOUSE_MOVE
#define AIX_EV_KEY          AMIGA_WB_EV_KEY
#define AIX_EV_RAWKEY       AMIGA_WB_EV_RAWKEY
#define AIX_EV_RESIZE       AMIGA_WB_EV_RESIZE
#define AIX_EV_KEY_UP       9U

typedef struct aix_disp_out {
    int       mode;         /* AIX_DISP_SCALED / FIXED / FULLSCREEN */
    int       handle;       /* wb_win handle or gfx_scr handle */
    uint32_t  w;
    uint32_t  h;
    int       use_x64;      /* user preference / CLI flag */
    int       is_wl;        /* 0=X11, 1=Wayland */
    int       x64_active;   /* last op actually used x64 bridge */
    char      title[96];
} aix_disp_out_t;

typedef struct aix_x11wl_prefs {
    int x11_mode;
    int wl_mode;
    int x11_x64;
    int wl_x64;
    int glx_x64;
} aix_x11wl_prefs_t;

void aix_x11wl_read_prefs(aix_x11wl_prefs_t *out);
int  aix_disp_open(aix_disp_out_t *d, const char *title, uint32_t w, uint32_t h, int mode, int is_wl, int use_x64);
void aix_disp_close(aix_disp_out_t *d);
int  aix_disp_present(aix_disp_out_t *d, const uint32_t *argb);
int  aix_disp_poll_event(aix_disp_out_t *d, amiga_wb_event_t *ev, uint32_t wait_ms);
int  aix_disp_set_title(aix_disp_out_t *d, const char *title);
int  aix_disp_set_size(aix_disp_out_t *d, uint32_t w, uint32_t h);
int  aix_disp_is_front(aix_disp_out_t *d);
int  aix_disp_toggle_depth(aix_disp_out_t *d);

/* Optional x86_64 host bridge offload helpers (return 0 if handled by x64 bridge, -1 to fall back to 68k SW) */
int  aix_x64_available(int is_wl, int want_x64);
int  aix_x64_fill_try(aix_disp_out_t *d, uint32_t *dst, uint32_t dw, uint32_t dh,
                      int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t argb, int alpha);
int  aix_x64_blit_try(aix_disp_out_t *d, uint32_t *dst, uint32_t dw, uint32_t dh,
                      const uint32_t *src, uint32_t sw, uint32_t sh,
                      int32_t dx, int32_t dy, uint32_t bw, uint32_t bh,
                      int32_t sx, int32_t sy, int alpha, int scale);

/* Pure 68k fast ARGB32 fallbacks */
void aix_sw_fill_rect(uint32_t *dst, uint32_t dw, uint32_t dh,
                      int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t argb, int alpha);
void aix_sw_blit_rect(uint32_t *dst, uint32_t dw, uint32_t dh,
                      const uint32_t *src, uint32_t sw, uint32_t sh,
                      int32_t dx, int32_t dy, uint32_t bw, uint32_t bh,
                      int32_t sx, int32_t sy, int alpha, int scale);
void aix_draw_text8x16(uint32_t *dst, uint32_t dw, uint32_t dh,
                       int32_t x, int32_t y, const char *s, uint32_t fg, uint32_t bg, int opaque);
void aix_draw_cursor(uint32_t *dst, uint32_t dw, uint32_t dh, int32_t mx, int32_t my, int style);

#ifdef __cplusplus
}
#endif

#endif /* AIX_DISP_OUT_H */
