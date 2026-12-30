/*
 * 10_wb_surface_demo.c — POSIX-hybrid Workbench ARGB surface & DownloadsPrefs demo
 *
 * Uses SYS_AMIGA_LVO ops 7..14 via libamiga_elf.a:
 *   - amiga_downloads_get_dir()
 *   - amiga_wb_win_open() / blit() / poll_event() / set_title() / close()
 */
#define __AMIGAOS68K_POSIX__
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <amigaos68k/amiga_lvo.h>

static void render_demo(uint32_t *px, uint32_t w, uint32_t h, uint32_t phase) {
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t r = ((x + phase * 4U) * 255U) / w;
            uint32_t g = (y * 200U) / h;
            uint32_t b = 120U + ((x ^ y) & 63U);
            if (x < 3 || y < 3 || x + 3 >= w || y + 3 >= h) {
                px[y * w + x] = 0xFF66B3FFU;
            } else {
                px[y * w + x] = 0xFF000000U | ((r & 255U) << 16) | ((g & 255U) << 8) | (b & 255U);
            }
        }
    }
}

int main(void) {
    char dl_amiga[160] = "", dl_posix[192] = "";
    amiga_downloads_get_dir(dl_amiga, sizeof(dl_amiga), 0);
    amiga_downloads_get_dir(dl_posix, sizeof(dl_posix), 1);
    printf("[WB-SURFACE-DEMO] Downloads Amiga='%s' POSIX='%s'\n", dl_amiga, dl_posix);

    const uint32_t W = 320, H = 180;
    int win = amiga_wb_win_open("NDK Surface Demo (POSIX+WB)", W, H, 0);
    if (win < 0) {
        printf("[WB-SURFACE-DEMO] Workbench not active (win=%d); bridge API check OK.\n", win);
        return 0;
    }
    uint32_t *fb = (uint32_t *)malloc((size_t)(W * H * sizeof(uint32_t)));
    if (!fb) {
        amiga_wb_win_close(win);
        return 1;
    }
    for (uint32_t frame = 0; frame < 6; frame++) {
        render_demo(fb, W, H, frame);
        amiga_wb_win_blit(win, fb, W, H);
        amiga_wb_event_t ev;
        if (amiga_wb_win_poll_event(win, &ev, 80) > 0 && ev.type == AMIGA_WB_EV_CLOSE) {
            break;
        }
    }
    amiga_wb_win_set_title(win, "NDK Surface Demo - Done");
    free(fb);
    amiga_wb_win_close(win);
    printf("[WB-SURFACE-DEMO] OK\n");
    return 0;
}
