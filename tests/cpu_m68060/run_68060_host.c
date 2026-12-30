#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <time.h>
#include "m68060.h"

static int host_fseek(FILE *fp, uint64_t off, int whence) {
#if defined(_WIN32)
    return _fseeki64(fp, (__int64)off, whence);
#else
    return fseeko(fp, (off_t)off, whence);
#endif
}

static uint64_t host_ftell(FILE *fp) {
#if defined(_WIN32)
    return (uint64_t)_ftelli64(fp);
#else
    return (uint64_t)ftello(fp);
#endif
}

/* Fast native host MC68060 runner booting kickstart31.rom + disk image(s)
 * directly on cpu_m68060 (no QEMU TCG overhead) with in-memory 1024x768 GOP FB,
 * PV_HID mouse/keyboard queue, scriptable GUI test driver, and PPM dumps!
 * Usage:
 *   run_68060_host --rom kickstart31.rom --ext kickstart31_ext.rom \
 *                  --disk AmigaOS68k-AmigaDOS-USB.img [--disk nvme.img] \
 *                  [--ram-mb 256] [--cmd "Info; Dir SYS:; Shutdown"] \
 *                  [--fb-dump out.ppm] [--hid-script gui_test.txt] \
 *                  [--max-insns 2000000000]
 */

#define ROM_BASE 0x00F80000U
#define ROM_SIZE (512U * 1024U)
#define EXT_BASE 0x00E00000U
#define EXT_SIZE (1536U * 1024U)
#define MAX_DISKS 4
#define FB_W 1024U
#define FB_H 768U
#define HID_Q_CAP 4096
#define SCRIPT_MAX 1024

typedef struct {
    FILE *fp;
    char name[24];
    char model[40];
    uint64_t total_sectors;
} host_disk_t;

typedef struct {
    uint8_t  type;
    uint8_t  rawkey;
    uint8_t  ascii;
    uint8_t  mod;
    int16_t  dx, dy;
    uint16_t buttons;
} host_hid_ev_t;

typedef struct {
    char     op[16];
    int      a, b, c, d;
    uint64_t wait_insns;
    char     text[256];
} script_step_t;

typedef struct {
    uint8_t *ram;
    uint8_t *rom;
    uint8_t *ext;
    uint32_t ram_size;
    host_disk_t disks[MAX_DISKS];
    int disk_count;
    uint32_t sys_arg0, sys_arg1, sys_res;
    uint32_t blk_sel, blk_lba_lo, blk_lba_hi, blk_nsec, blk_buf_pa, blk_status;

    /* In-memory 1024x768 ARGB32 framebuffer */
    uint32_t *fb_px;
    uint32_t fb_x, fb_y, fb_w, fb_h, fb_fg, fb_bg, fb_data, fb_stride;
    uint32_t fb_logical_w, fb_logical_h, fb_depth, fb_mode_flags, fb_border_color, fb_oscan_xy;
    uint32_t fb_view_x, fb_view_y, fb_view_w, fb_view_h;
    uint32_t con_cx, con_cy;

    /* HID event queue + simulated cursor position for ABS/CLICK/DRAG */
    host_hid_ev_t hid_q[HID_Q_CAP];
    int hid_head, hid_tail;
    host_hid_ev_t last_hid;
    int cur_mx, cur_my;
    uint16_t cur_btn;

    /* Scripted GUI automation */
    script_step_t script[SCRIPT_MAX];
    int script_len, script_pos;
    uint64_t script_next_insns;
    uint64_t executed;
    const char *fb_dump_path;

    uint64_t boot_epoch;
    uint64_t start_ms;
    uint32_t tmr_period_ms;
    uint64_t tmr_last_ms;
    char rx_buf[65536];
    size_t rx_len, rx_pos;
    bool shutdown_req;
    int exit_rc;
} hrun_t;

static hrun_t g_hr;
static m68060_cpu_t g_cpu;

static uint64_t now_ms(void) {
#if defined(_WIN32)
    static LARGE_INTEGER freq;
    LARGE_INTEGER cnt;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (uint64_t)((double)cnt.QuadPart * 1000.0 / (double)freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000ULL);
#endif
}

static void save_ppm(const char *path, const uint32_t *px, uint32_t w, uint32_t h) {
    FILE *fp = fopen(path, "wb");
    if (!fp) { perror(path); return; }
    fprintf(fp, "P6\n%u %u\n255\n", w, h);
    uint8_t row[FB_W * 3];
    for (uint32_t y = 0; y < h; y++) {
        const uint32_t *s = px + (size_t)y * w;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t c = s[x];
            row[x * 3 + 0] = (uint8_t)(c >> 16);
            row[x * 3 + 1] = (uint8_t)(c >> 8);
            row[x * 3 + 2] = (uint8_t)c;
        }
        fwrite(row, 1, (size_t)w * 3, fp);
    }
    fclose(fp);
    fprintf(stderr, "[run_68060_host] Saved framebuffer -> %s (%ux%u)\n", path, w, h);
}

static void hid_push(uint8_t type, uint8_t rawkey, uint8_t ascii, uint8_t mod,
                     int16_t dx, int16_t dy, uint16_t buttons) {
    int next = (g_hr.hid_head + 1) % HID_Q_CAP;
    if (next == g_hr.hid_tail) return;
    host_hid_ev_t *e = &g_hr.hid_q[g_hr.hid_head];
    e->type = type; e->rawkey = rawkey; e->ascii = ascii; e->mod = mod;
    e->dx = dx; e->dy = dy; e->buttons = buttons;
    g_hr.hid_head = next;
}

static int hid_pop(host_hid_ev_t *out) {
    if (g_hr.hid_tail == g_hr.hid_head) return -1;
    *out = g_hr.hid_q[g_hr.hid_tail];
    g_hr.hid_tail = (g_hr.hid_tail + 1) % HID_Q_CAP;
    return 0;
}

static void rx_append(const char *s, bool nl) {
    size_t sl = strlen(s);
    if (g_hr.rx_len + sl + 2 < sizeof(g_hr.rx_buf)) {
        memcpy(g_hr.rx_buf + g_hr.rx_len, s, sl);
        g_hr.rx_len += sl;
        if (nl) g_hr.rx_buf[g_hr.rx_len++] = '\n';
        g_hr.rx_buf[g_hr.rx_len] = '\0';
    }
}

static void fb_fill_rect_host(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    if (!g_hr.fb_px || x >= FB_W || y >= FB_H) return;
    if (x + w > FB_W) w = FB_W - x;
    if (y + h > FB_H) h = FB_H - y;
    for (uint32_t r = 0; r < h; r++) {
        uint32_t *row = g_hr.fb_px + (size_t)(y + r) * FB_W + x;
        for (uint32_t c = 0; c < w; c++) row[c] = argb;
    }
}

static void fb_blit_be_host(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            const uint8_t *src_be, uint32_t src_stride) {
    if (!g_hr.fb_px || !src_be || x >= FB_W || y >= FB_H) return;
    if (!src_stride) src_stride = w;
    if (x + w > FB_W) w = FB_W - x;
    if (y + h > FB_H) h = FB_H - y;
    for (uint32_t r = 0; r < h; r++) {
        uint32_t *dst = g_hr.fb_px + (size_t)(y + r) * FB_W + x;
        const uint8_t *p = src_be + (size_t)r * src_stride * 4U;
        for (uint32_t c = 0; c < w; c++) {
            dst[c] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                     ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
            p += 4;
        }
    }
}

static void push_abs_move(int tx, int ty, uint16_t buttons) {
    int dx = tx - g_hr.cur_mx;
    int dy = ty - g_hr.cur_my;
    /* Break into <= 120px steps to mirror real USB HID relative packets */
    while (dx != 0 || dy != 0) {
        int sx = dx > 120 ? 120 : (dx < -120 ? -120 : dx);
        int sy = dy > 120 ? 120 : (dy < -120 ? -120 : dy);
        hid_push(3, 0, 0, 0, (int16_t)sx, (int16_t)sy, buttons);
        dx -= sx;
        dy -= sy;
    }
    g_hr.cur_mx = tx;
    g_hr.cur_my = ty;
    g_hr.cur_btn = buttons;
}

static void load_hid_script(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) { perror(path); return; }
    char line[512];
    while (fgets(line, sizeof(line), fp) && g_hr.script_len < SCRIPT_MAX) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0' || *p == '#') continue;
        script_step_t *st = &g_hr.script[g_hr.script_len];
        memset(st, 0, sizeof(*st));
        if (sscanf(p, "%15s", st->op) != 1) continue;
        if (strcmp(st->op, "WAIT") == 0) {
            int ms = 0; sscanf(p + 4, "%d", &ms);
            st->wait_insns = (uint64_t)(ms > 0 ? ms : 1) * 50000ULL;
        } else if (strcmp(st->op, "WAITE") == 0) {
            unsigned long long n = 0; sscanf(p + 5, "%llu", &n);
            st->wait_insns = n;
        } else if (strcmp(st->op, "MOVE") == 0) {
            sscanf(p + 4, "%d %d", &st->a, &st->b);
        } else if (strcmp(st->op, "ABS") == 0) {
            sscanf(p + 3, "%d %d", &st->a, &st->b);
        } else if (strcmp(st->op, "BTN") == 0) {
            sscanf(p + 3, "%d", &st->a);
        } else if (strcmp(st->op, "CLICK") == 0 || strcmp(st->op, "DBLCLICK") == 0 || strcmp(st->op, "RCLICK") == 0) {
            sscanf(p + strlen(st->op), "%d %d", &st->a, &st->b);
        } else if (strcmp(st->op, "DRAG") == 0) {
            sscanf(p + 4, "%d %d %d %d", &st->a, &st->b, &st->c, &st->d);
        } else if (strcmp(st->op, "KEY") == 0) {
            sscanf(p + 3, "%i %i %i", &st->a, &st->b, &st->c);
        } else if (strcmp(st->op, "SERIAL") == 0) {
            char *sp = p + 6; while (*sp == ' ') sp++;
            strncpy(st->text, sp, sizeof(st->text) - 1);
        } else if (strcmp(st->op, "SNAP") == 0) {
            char *sp = p + 4; while (*sp == ' ') sp++;
            strncpy(st->text, sp, sizeof(st->text) - 1);
        } else if (strcmp(st->op, "QUIT") == 0) {
            /* graceful exit */
        } else {
            continue;
        }
        g_hr.script_len++;
    }
    fclose(fp);
    /* Start cursor at center of 1024x768 (matching Workbench initial pointer) */
    g_hr.cur_mx = FB_W / 2;
    g_hr.cur_my = FB_H / 2;
}

static void pump_hid_script(void) {
    while (g_hr.script_pos < g_hr.script_len && g_hr.executed >= g_hr.script_next_insns) {
        script_step_t *st = &g_hr.script[g_hr.script_pos++];
        if (strcmp(st->op, "WAIT") == 0 || strcmp(st->op, "WAITE") == 0) {
            g_hr.script_next_insns = g_hr.executed + st->wait_insns;
            break;
        } else if (strcmp(st->op, "MOVE") == 0) {
            g_hr.cur_mx += st->a; g_hr.cur_my += st->b;
            hid_push(3, 0, 0, 0, (int16_t)st->a, (int16_t)st->b, g_hr.cur_btn);
        } else if (strcmp(st->op, "ABS") == 0) {
            push_abs_move(st->a, st->b, g_hr.cur_btn);
        } else if (strcmp(st->op, "BTN") == 0) {
            g_hr.cur_btn = (uint16_t)st->a;
            hid_push(3, 0, 0, 0, 0, 0, g_hr.cur_btn);
        } else if (strcmp(st->op, "CLICK") == 0) {
            push_abs_move(st->a, st->b, 0);
            hid_push(3, 0, 0, 0, 0, 0, 1);
            hid_push(3, 0, 0, 0, 0, 0, 0);
            g_hr.cur_btn = 0;
        } else if (strcmp(st->op, "RCLICK") == 0) {
            push_abs_move(st->a, st->b, 0);
            hid_push(3, 0, 0, 0, 0, 0, 2);
            hid_push(3, 0, 0, 0, 0, 0, 0);
            g_hr.cur_btn = 0;
        } else if (strcmp(st->op, "DBLCLICK") == 0) {
            push_abs_move(st->a, st->b, 0);
            hid_push(3, 0, 0, 0, 0, 0, 1);
            hid_push(3, 0, 0, 0, 0, 0, 0);
            hid_push(3, 0, 0, 0, 0, 0, 1);
            hid_push(3, 0, 0, 0, 0, 0, 0);
            g_hr.cur_btn = 0;
        } else if (strcmp(st->op, "DRAG") == 0) {
            push_abs_move(st->a, st->b, 0);
            hid_push(3, 0, 0, 0, 0, 0, 1);
            int mx = (st->a + st->c) / 2, my = (st->b + st->d) / 2;
            push_abs_move(mx, my, 1);
            push_abs_move(st->c, st->d, 1);
            hid_push(3, 0, 0, 0, 0, 0, 0);
            g_hr.cur_btn = 0;
        } else if (strcmp(st->op, "KEY") == 0) {
            hid_push(1, (uint8_t)st->a, (uint8_t)st->b, (uint8_t)st->c, 0, 0, 0);
            hid_push(2, (uint8_t)st->a, (uint8_t)st->b, (uint8_t)st->c, 0, 0, 0);
        } else if (strcmp(st->op, "SERIAL") == 0) {
            rx_append(st->text, true);
        } else if (strcmp(st->op, "SNAP") == 0) {
            save_ppm(st->text, g_hr.fb_px, FB_W, FB_H);
        } else if (strcmp(st->op, "QUIT") == 0) {
            g_hr.shutdown_req = true;
            g_cpu.halted = true;
            break;
        }
        /* Wait slightly between injected actions so event loop processes them cleanly */
        if (strcmp(st->op, "SNAP") != 0 && strcmp(st->op, "SERIAL") != 0) {
            g_hr.script_next_insns = g_hr.executed + 800000ULL;
            break;
        }
    }
}

static uint8_t *hr_phys_to_host(void *ctx, uint32_t paddr, uint32_t size, bool *out_ro) {
    hrun_t *s = (hrun_t *)ctx;
    if (paddr >= PV_BASE) return NULL;
    if (paddr >= ROM_BASE && (paddr + size) <= (ROM_BASE + ROM_SIZE)) {
        if (out_ro) *out_ro = true;
        return s->rom + (paddr - ROM_BASE);
    }
    if (paddr >= EXT_BASE && (paddr + size) <= (EXT_BASE + EXT_SIZE)) {
        if (out_ro) *out_ro = true;
        return s->ext + (paddr - EXT_BASE);
    }
    if (paddr < s->ram_size && (uint64_t)paddr + size <= s->ram_size) {
        if (out_ro) *out_ro = false;
        return s->ram + paddr;
    }
    return NULL;
}

static uint32_t hr_mmio_read(void *ctx, uint32_t paddr, int size) {
    hrun_t *s = (hrun_t *)ctx;
    uint32_t page = paddr & 0xFFFFF000U;
    uint32_t off  = paddr & 0xFFFU;
    (void)size;
    if (page == PV_SYS_BASE) {
        switch (off) {
            case PV_SYS_MAGIC:      return 0x414D3036U;
            case PV_SYS_RAM_SIZE:   return s->ram_size;
            case PV_SYS_ROM_BASE:   return ROM_BASE;
            case PV_SYS_ROM_SIZE:   return ROM_SIZE;
            case PV_SYS_EXT_BASE:   return EXT_BASE;
            case PV_SYS_EXT_SIZE:   return EXT_SIZE;
            case PV_SYS_RESULT:     return s->sys_res;
            case PV_SYS_CPU_COUNT:  return 1;
            default:                return 0;
        }
    } else if (page == PV_SER_BASE) {
        if (off == PV_SER_RX) {
            if (s->rx_pos < s->rx_len) {
                return (uint8_t)s->rx_buf[s->rx_pos++];
            }
            return 0xFFFFFFFFU;
        }
        if (off == PV_SER_STATUS) return 2U;
    } else if (page == PV_FB_BASE) {
        if (off == PV_FB_WIDTH)        return FB_W;
        if (off == PV_FB_HEIGHT)       return FB_H;
        if (off == PV_FB_PITCH)        return FB_W;
        if (off == PV_FB_LOGICAL_W)    return s->fb_logical_w;
        if (off == PV_FB_LOGICAL_H)    return s->fb_logical_h;
        if (off == PV_FB_DEPTH)        return s->fb_depth;
        if (off == PV_FB_MODE_FLAGS)   return s->fb_mode_flags;
        if (off == PV_FB_BORDER_COLOR) return s->fb_border_color;
        if (off == PV_FB_OVERSCAN_XY)  return s->fb_oscan_xy;
        if (off == PV_FB_VIEW_X)       return s->fb_view_w ? s->fb_view_x : 0U;
        if (off == PV_FB_VIEW_Y)       return s->fb_view_w ? s->fb_view_y : 0U;
        if (off == PV_FB_VIEW_W)       return s->fb_view_w ? s->fb_view_w : FB_W;
        if (off == PV_FB_VIEW_H)       return s->fb_view_h ? s->fb_view_h : FB_H;
    } else if (page == PV_HID_BASE) {
        if (off == PV_HID_POLL) {
            if (hid_pop(&s->last_hid) == 0) return 1U;
            return 0U;
        }
        if (off == PV_HID_TYPE)     return s->last_hid.type;
        if (off == PV_HID_KEY)      return (uint32_t)s->last_hid.rawkey |
                                           ((uint32_t)s->last_hid.ascii << 8) |
                                           ((uint32_t)s->last_hid.mod << 16);
        if (off == PV_HID_MOUSE_XY) return ((uint32_t)(uint16_t)s->last_hid.dx) |
                                           ((uint32_t)(uint16_t)s->last_hid.dy << 16);
        if (off == PV_HID_BUTTONS)  return s->last_hid.buttons;
    } else if (page == PV_BLK_BASE) {
        host_disk_t *d = (s->blk_sel < (uint32_t)s->disk_count) ? &s->disks[s->blk_sel] : NULL;
        switch (off) {
            case PV_BLK_COUNT:    return (uint32_t)s->disk_count;
            case PV_BLK_SEL:      return s->blk_sel;
            case PV_BLK_SEC_SIZE: return d ? 512U : 0U;
            case PV_BLK_TOTAL_LO: return d ? (uint32_t)d->total_sectors : 0U;
            case PV_BLK_TOTAL_HI: return d ? (uint32_t)(d->total_sectors >> 32) : 0U;
            case PV_BLK_STATUS:   return s->blk_status;
        }
    } else if (page == PV_RTC_BASE) {
        uint64_t ms = now_ms() - s->start_ms;
        uint64_t ep = s->boot_epoch + ms / 1000ULL;
        if (off == PV_RTC_EPOCH_LO) return (uint32_t)ep;
        if (off == PV_RTC_EPOCH_HI) return (uint32_t)(ep >> 32);
        if (off == PV_RTC_MS_LO)    return (uint32_t)ms;
        if (off == PV_RTC_MS_HI)    return (uint32_t)(ms >> 32);
    } else if (page == PV_PRN_BASE) {
        return 1U;
    }
    return 0;
}

static void hr_mmio_write(void *ctx, uint32_t paddr, int size, uint32_t val) {
    hrun_t *s = (hrun_t *)ctx;
    uint32_t page = paddr & 0xFFFFF000U;
    uint32_t off  = paddr & 0xFFFU;
    (void)size;
    if (page == PV_SYS_BASE) {
        if (off == PV_SYS_ARG0) s->sys_arg0 = val;
        else if (off == PV_SYS_ARG1) s->sys_arg1 = val;
        else if (off == PV_SYS_CMD) {
            if (val == 1 || val == 2) {
                s->shutdown_req = true;
                g_cpu.halted = true;
            } else if (val == 5) {
                if ((uint64_t)s->sys_arg0 + 128ULL <= (uint64_t)s->ram_size) {
                    m68k_jit_stats_t js;
                    m68060_jit_get_stats(&g_cpu, &js);
                    snprintf((char *)(s->ram + s->sys_arg0), 128,
                             "x86_64-JIT %s | blocks=%llu hits=%llu jit_insns=%llu interp=%llu flushes=%llu",
                             js.active ? "ON" : "OFF",
                             (unsigned long long)js.blocks_compiled,
                             (unsigned long long)js.jit_hits,
                             (unsigned long long)js.jit_insns,
                             (unsigned long long)js.interp_insns,
                             (unsigned long long)js.flushes);
                    s->sys_res = 0;
                } else {
                    s->sys_res = 1;
                }
            }
        }
    } else if (page == PV_SER_BASE) {
        if (off == PV_SER_TX) {
            putchar((char)(val & 0xFF));
            fflush(stdout);
        }
    } else if (page == PV_FB_BASE) {
        switch (off) {
            case PV_FB_X:            s->fb_x = val; break;
            case PV_FB_Y:            s->fb_y = val; break;
            case PV_FB_W:            s->fb_w = val; break;
            case PV_FB_H:            s->fb_h = val; break;
            case PV_FB_FG:           s->fb_fg = val; break;
            case PV_FB_BG:           s->fb_bg = val; break;
            case PV_FB_DATA:         s->fb_data = val; break;
            case PV_FB_STRIDE:       s->fb_stride = val; break;
            case PV_FB_LOGICAL_W:    s->fb_logical_w = val; break;
            case PV_FB_LOGICAL_H:    s->fb_logical_h = val; break;
            case PV_FB_DEPTH:        s->fb_depth = val; break;
            case PV_FB_MODE_FLAGS:   s->fb_mode_flags = val; break;
            case PV_FB_BORDER_COLOR: s->fb_border_color = val; break;
            case PV_FB_OVERSCAN_XY:  s->fb_oscan_xy = val; break;
            case PV_FB_CMD:
                if (val == 1) {
                    fb_fill_rect_host(0, 0, FB_W, FB_H, s->fb_bg ? s->fb_bg : 0xFF0055AAU);
                    s->con_cx = 0; s->con_cy = 0;
                } else if (val == 2) {
                    fb_fill_rect_host(s->fb_x, s->fb_y, s->fb_w, s->fb_h, s->fb_fg);
                } else if (val == 4 && s->fb_w > 0 && s->fb_h > 0 && s->fb_data < s->ram_size) {
                    uint32_t stride = s->fb_stride ? s->fb_stride : s->fb_w;
                    uint64_t end = (uint64_t)s->fb_data +
                                   (uint64_t)(s->fb_h - 1U) * (uint64_t)stride * 4ULL +
                                   (uint64_t)s->fb_w * 4ULL;
                    if (end <= (uint64_t)s->ram_size) {
                        fb_blit_be_host(s->fb_x, s->fb_y, s->fb_w, s->fb_h,
                                        s->ram + s->fb_data, stride);
                    }
                } else if (val == 5) {
                    char ch = (char)(s->fb_data & 0xFF);
                    if (ch == '\n') { s->con_cx = 0; s->con_cy++; }
                    else if (ch == '\r') s->con_cx = 0;
                    else if (ch == '\b') { if (s->con_cx > 0) s->con_cx--; }
                    else s->con_cx++;
                    if (s->con_cx >= FB_W / 8) { s->con_cx = 0; s->con_cy++; }
                    if (s->con_cy >= FB_H / 16) s->con_cy = FB_H / 16 - 1;
                } else if (val == 6) {
                    uint32_t lw = s->fb_logical_w ? s->fb_logical_w : FB_W;
                    uint32_t lh = s->fb_logical_h ? s->fb_logical_h : FB_H;
                    uint32_t vw = FB_W, vh = FB_H;
                    if (s->fb_mode_flags & PV_FBF_ASPECT_4_3) {
                        uint32_t w43 = (FB_H * 4U) / 3U;
                        if (w43 <= FB_W) { vw = w43; vh = FB_H; }
                        else             { vw = FB_W; vh = (FB_W * 3U) / 4U; }
                    } else if ((uint64_t)FB_W * lh <= (uint64_t)FB_H * lw) {
                        vw = FB_W; vh = (uint32_t)((uint64_t)FB_W * lh / lw);
                    } else {
                        vh = FB_H; vw = (uint32_t)((uint64_t)FB_H * lw / lh);
                    }
                    s->fb_view_x = (FB_W - vw) / 2U;
                    s->fb_view_y = (FB_H - vh) / 2U;
                    s->fb_view_w = vw ? vw : FB_W;
                    s->fb_view_h = vh ? vh : FB_H;
                    fb_fill_rect_host(0, 0, FB_W, FB_H, 0xFF0A0C10U);
                } else if (val == 7 && s->fb_w > 0 && s->fb_h > 0 && s->fb_data < s->ram_size) {
                    uint32_t stride = s->fb_stride ? s->fb_stride : s->fb_w;
                    uint64_t end = (uint64_t)s->fb_data +
                                   (uint64_t)(s->fb_h - 1U) * (uint64_t)stride * 4ULL +
                                   (uint64_t)s->fb_w * 4ULL;
                    if (end <= (uint64_t)s->ram_size) {
                        uint32_t vx = s->fb_view_w ? s->fb_view_x : 0U;
                        uint32_t vy = s->fb_view_w ? s->fb_view_y : 0U;
                        uint32_t vw = s->fb_view_w ? s->fb_view_w : FB_W;
                        uint32_t vh = s->fb_view_h ? s->fb_view_h : FB_H;
                        uint32_t xs = (s->fb_w << 16) / vw, ys = (s->fb_h << 16) / vh;
                        const uint8_t *src = s->ram + s->fb_data;
                        for (uint32_t dy = 0; dy < vh && vy + dy < FB_H; dy++) {
                            uint32_t sy = (dy * ys) >> 16;
                            if (sy >= s->fb_h) sy = s->fb_h - 1U;
                            const uint8_t *sr = src + (size_t)sy * stride * 4U;
                            uint32_t *dr = s->fb_px + (size_t)(vy + dy) * FB_W + vx;
                            for (uint32_t dx = 0; dx < vw && vx + dx < FB_W; dx++) {
                                uint32_t sx = (dx * xs) >> 16;
                                if (sx >= s->fb_w) sx = s->fb_w - 1U;
                                const uint8_t *p = sr + (size_t)sx * 4U;
                                dr[dx] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                                         ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
                            }
                        }
                    }
                }
                break;
        }
    } else if (page == PV_BLK_BASE) {
        switch (off) {
            case PV_BLK_SEL:    s->blk_sel = val; break;
            case PV_BLK_LBA_LO: s->blk_lba_lo = val; break;
            case PV_BLK_LBA_HI: s->blk_lba_hi = val; break;
            case PV_BLK_NSEC:   s->blk_nsec = val; break;
            case PV_BLK_BUF_PA: s->blk_buf_pa = val; break;
            case PV_BLK_CMD: {
                s->blk_status = 1;
                if (s->blk_sel >= (uint32_t)s->disk_count) break;
                host_disk_t *d = &s->disks[s->blk_sel];
                uint64_t lba = ((uint64_t)s->blk_lba_hi << 32) | s->blk_lba_lo;
                uint64_t bytes = (uint64_t)s->blk_nsec * 512ULL;
                if (val == 1 && (uint64_t)s->blk_buf_pa + bytes <= s->ram_size) {
                    if (host_fseek(d->fp, lba * 512ULL, SEEK_SET) == 0 &&
                        fread(s->ram + s->blk_buf_pa, 512, s->blk_nsec, d->fp) == s->blk_nsec) {
                        s->blk_status = 0;
                        if (bytes > 0 && g_cpu.jit) {
                            uint32_t pg0 = s->blk_buf_pa >> 12;
                            uint32_t pg1 = (uint32_t)((s->blk_buf_pa + bytes - 1ULL) >> 12);
                            for (uint32_t pg = pg0; pg <= pg1; pg++) {
                                if (m68060_jit_page_has_code(&g_cpu, pg << 12)) {
                                    m68060_jit_on_write(&g_cpu, pg << 12, 4096U);
                                }
                            }
                        }
                    }
                } else if (val == 2 && (uint64_t)s->blk_buf_pa + bytes <= s->ram_size) {
                    if (host_fseek(d->fp, lba * 512ULL, SEEK_SET) == 0 &&
                        fwrite(s->ram + s->blk_buf_pa, 512, s->blk_nsec, d->fp) == s->blk_nsec) {
                        s->blk_status = 0;
                    }
                } else if (val == 3) {
                    fflush(d->fp);
                    s->blk_status = 0;
                } else if (val == 4 && s->blk_buf_pa + 24 <= s->ram_size) {
                    strncpy((char *)(s->ram + s->blk_buf_pa), d->name, 24);
                    s->blk_status = 0;
                } else if (val == 5 && s->blk_buf_pa + 40 <= s->ram_size) {
                    strncpy((char *)(s->ram + s->blk_buf_pa), d->model, 40);
                    s->blk_status = 0;
                }
                break;
            }
        }
    } else if (page == PV_TIMER_BASE) {
        if (off == PV_TMR_PERIOD_MS) { s->tmr_period_ms = val; s->tmr_last_ms = now_ms(); }
    }
}

static void hr_on_halt(void *ctx, uint32_t reason) {
    hrun_t *s = (hrun_t *)ctx;
    if (!s->shutdown_req) {
        fprintf(stderr, "\n[run_68060_host] CPU halted unexpectedly (reason=0x%x pc=0x%08x sr=0x%04x fa=0x%08x fslw=0x%08x)\n",
                reason, g_cpu.pc, g_cpu.sr, g_cpu.bus_error_addr, g_cpu.bus_error_fslw);
        s->exit_rc = 2;
    }
}

static uint8_t *load_file(const char *path, size_t max_sz, size_t *out_sz) {
    FILE *fp = fopen(path, "rb");
    if (!fp) { perror(path); return NULL; }
    uint8_t *buf = (uint8_t *)calloc(1, max_sz);
    size_t got = fread(buf, 1, max_sz, fp);
    fclose(fp);
    if (out_sz) *out_sz = got;
    return buf;
}

int main(int argc, char **argv) {
    const char *rom_path = NULL, *ext_path = NULL, *script_path = NULL;
    uint32_t ram_mb = 256;
    uint64_t max_insns = 4000000000ULL;
    memset(&g_hr, 0, sizeof(g_hr));
    g_hr.fb_px = (uint32_t *)calloc(FB_W * FB_H, sizeof(uint32_t));
    g_hr.fb_fg = 0xFFFFFFFFU;
    g_hr.fb_bg = 0xFF0055AAU;
    fb_fill_rect_host(0, 0, FB_W, FB_H, g_hr.fb_bg);

    bool use_jit = true;
    uint32_t jit_thresh = 8U;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) rom_path = argv[++i];
        else if (strcmp(argv[i], "--ext") == 0 && i + 1 < argc) ext_path = argv[++i];
        else if (strcmp(argv[i], "--ram-mb") == 0 && i + 1 < argc) ram_mb = (uint32_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--max-insns") == 0 && i + 1 < argc) max_insns = strtoull(argv[++i], NULL, 0);
        else if (strcmp(argv[i], "--fb-dump") == 0 && i + 1 < argc) g_hr.fb_dump_path = argv[++i];
        else if (strcmp(argv[i], "--hid-script") == 0 && i + 1 < argc) script_path = argv[++i];
        else if (strcmp(argv[i], "--cmd") == 0 && i + 1 < argc) rx_append(argv[++i], true);
        else if (strcmp(argv[i], "--no-jit") == 0) use_jit = false;
        else if (strcmp(argv[i], "--jit-thresh") == 0 && i + 1 < argc) jit_thresh = (uint32_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--disk") == 0 && i + 1 < argc && g_hr.disk_count < MAX_DISKS) {
            const char *dp = argv[++i];
            FILE *fp = fopen(dp, "r+b");
            if (!fp) { perror(dp); return 1; }
            host_fseek(fp, 0, SEEK_END);
            uint64_t fsz = host_ftell(fp);
            host_disk_t *d = &g_hr.disks[g_hr.disk_count];
            d->fp = fp;
            snprintf(d->name, sizeof(d->name), g_hr.disk_count == 0 ? "usb0" : "nvme0n%d", g_hr.disk_count);
            snprintf(d->model, sizeof(d->model), "HostImage%d", g_hr.disk_count);
            d->total_sectors = fsz / 512ULL;
            g_hr.disk_count++;
        }
    }
    if (!rom_path) {
        fprintf(stderr, "Usage: %s --rom kickstart31.rom [--ext ext.rom] [--disk img] [--cmd line] [--fb-dump out.ppm] [--hid-script file] [--no-jit] [--jit-thresh N]\n", argv[0]);
        return 1;
    }

    g_hr.ram_size = ram_mb * 1024U * 1024U;
    g_hr.ram = (uint8_t *)calloc(1, g_hr.ram_size);
    g_hr.rom = load_file(rom_path, ROM_SIZE, NULL);
    g_hr.ext = ext_path ? load_file(ext_path, EXT_SIZE, NULL) : (uint8_t *)calloc(1, EXT_SIZE);
    if (!g_hr.ram || !g_hr.rom || !g_hr.ext || !g_hr.fb_px) return 1;
    memcpy(g_hr.ram, g_hr.rom, 8);

    g_hr.boot_epoch = (uint64_t)time(NULL);
    g_hr.start_ms = now_ms();
    if (script_path) load_hid_script(script_path);

    m68k_host_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.phys_to_host = hr_phys_to_host;
    ops.mmio_read = hr_mmio_read;
    ops.mmio_write = hr_mmio_write;
    ops.on_halt = hr_on_halt;
    ops.ctx = &g_hr;
    m68060_init(&g_cpu, &ops);
    if (use_jit && m68060_jit_init(&g_cpu)) {
        m68060_jit_set_threshold(&g_cpu, jit_thresh);
    }

    while (!g_cpu.halted && g_hr.executed < max_insns) {
        if (g_hr.script_len > 0) pump_hid_script();
        if (g_cpu.halted) break;
        uint64_t ran = m68060_run(&g_cpu, 100000);
        g_hr.executed += ran ? ran : 1;
        if (g_hr.tmr_period_ms > 0) {
            uint64_t t = now_ms();
            if (t - g_hr.tmr_last_ms >= g_hr.tmr_period_ms) {
                g_hr.tmr_last_ms = t;
                m68060_set_irq(&g_cpu, 6);
            }
        }
        if (g_cpu.stopped && g_cpu.pending_irq == 0 &&
            g_hr.rx_pos >= g_hr.rx_len && g_hr.script_pos >= g_hr.script_len) {
            fprintf(stderr, "\n[run_68060_host] CPU stopped pc=0x%08x sr=0x%04x fa=0x%08x fslw=0x%08x sp=0x%08x (executed=%llu)\n",
                    g_cpu.pc, g_cpu.sr, g_cpu.bus_error_addr, g_cpu.bus_error_fslw, g_cpu.a[7], (unsigned long long)g_hr.executed);
            for (int r = 0; r < 8; r++) fprintf(stderr, "  d%d=0x%08x a%d=0x%08x\n", r, g_cpu.d[r], r, g_cpu.a[r]);
            g_hr.exit_rc = 4;
            break;
        }
    }
    if (!g_hr.shutdown_req && g_hr.executed >= max_insns) {
        fprintf(stderr, "\n[run_68060_host] Hit max_insns=%llu pc=0x%08x fa=0x%08x fslw=0x%08x sp=0x%08x\n",
                (unsigned long long)max_insns, g_cpu.pc, g_cpu.bus_error_addr, g_cpu.bus_error_fslw, g_cpu.a[7]);
        for (int r = 0; r < 8; r++) fprintf(stderr, "  d%d=0x%08x a%d=0x%08x\n", r, g_cpu.d[r], r, g_cpu.a[r]);
        g_hr.exit_rc = 3;
    }
    if (g_hr.fb_dump_path) save_ppm(g_hr.fb_dump_path, g_hr.fb_px, FB_W, FB_H);
    m68060_jit_destroy(&g_cpu);
    for (int i = 0; i < g_hr.disk_count; i++) fclose(g_hr.disks[i].fp);
    free(g_hr.fb_px);
    return g_hr.exit_rc;
}
