#include "ukernel.h"
#include "m68060.h"
#include "pv_hmem.h"
#include "gpu_hw.h"
#include "mesa_bridge.h"
#include "xexp_bridge.h"
#include "smp_pool.h"
#include "amiga_chipset_hle.h"
#include "wifi_drivers.h"

/* Paravirtualized MC68060 -> x86_64 Microkernel Bridge ($FF000000 - $FFFFFFFF)
 * Allocates 68060 guest RAM + Kickstart 3.1 ROMs, wires all PV_* MMIO registers
 * (PV_SYS, PV_SER, PV_FB, PV_HID, PV_BLK, PV_AUDIO, PV_PRN, PV_RTC, PV_TIMER,
 * PV_CHIPSET, PV_MESA), and routes Amiga OCS/ECS/AGA custom chips, dual CIA-8520, and
 * BattClock RTC through the host HLE chipset engine! */

#define GUEST_RAM_SIZE (64U * 1024U * 1024U) /* 64 MiB guest physical RAM */
#define ROM_BASE       0x00F80000U
#define ROM_SIZE       (512U * 1024U)
#define EXT_BASE       0x00E00000U
#define EXT_SIZE       (1536U * 1024U)

#define PV_BLK_CACHE_SLOTS 4096U /* 4096 x 4 KiB = 16 MiB direct-mapped write-through block cache */

typedef struct {
    uint64_t blk;        /* 8-sector (4 KiB) block index = lba >> 3 */
    uint32_t sel;        /* blk_sel device index */
    uint32_t valid_secs; /* 0 = invalid, 1..8 = number of valid 512B sectors */
} pv_blk_tag_t;

typedef struct {
    uint8_t *ram;          /* 64 MiB physical RAM mapped at 0x00000000..0x03FFFFFF */
    uint8_t *rom;          /* 512 KB Kickstart 3.1 primary ROM */
    uint8_t *ext;          /* 512 KB Kickstart 3.1 ext ROM */
    uint32_t ram_size;

    uint32_t sys_arg0, sys_arg1, sys_res;
    uint32_t fb_x, fb_y, fb_w, fb_h, fb_fg, fb_bg, fb_data, fb_stride;
    uint32_t fb_logical_w, fb_logical_h, fb_depth, fb_mode_flags, fb_border_color, fb_oscan_xy;
    uint32_t fb_src_pa, fb_src_stride, fb_dst_pa, fb_dst_stride, fb_op_param, fb_mask_pa, fb_mask_bpr;
    bool explicit_poweroff;
    uk_hid_event_t last_hid;

    uint32_t      blk_sel, blk_lba_lo, blk_lba_hi, blk_nsec, blk_buf_pa, blk_status;
    uint8_t      *blk_cache_data;
    pv_blk_tag_t *blk_cache_tags;
    uint8_t      *blk_ra_buf;
    uint32_t      blk_cache_slots;
    uint32_t      blk_ra_blks;
    uint64_t      blk_last_blk;
    uint32_t      blk_last_sel;
    uint32_t      blk_seq_streak;
    uint32_t aud_rate, aud_fmt, aud_buf_pa, aud_len, aud_status;
    uint32_t prn_buf_pa, prn_len, prn_res;
    uint32_t net_tx_pa, net_tx_len, net_rx_pa, net_rx_max, net_rx_len, net_res;
    uint32_t midi_arg0, midi_buf_pa, midi_len, midi_res;
    uint32_t scan_arg0, scan_buf_pa, scan_len, scan_res;
    uint32_t x64_arg0, x64_arg1, x64_buf_pa, x64_len, x64_res;
    uint32_t usbser_unit, usbser_baud, usbser_line, usbser_buf_pa, usbser_len, usbser_arg0, usbser_res;
    uint32_t wifi_arg0, wifi_buf_pa, wifi_buf_len, wifi_res;
    uint32_t mesa_buf_pa, mesa_zbuf_pa, mesa_pkt_pa, mesa_pkt_len;
    uint32_t mesa_arg0, mesa_arg1, mesa_arg2, mesa_arg3, mesa_arg4, mesa_arg5;
    uint32_t mesa_res;
    uint32_t xexp_src_pa, xexp_dst_pa, xexp_arg[8], xexp_res;

    uint32_t tmr_period_ms;
    uint64_t tmr_last_ms;
    uint64_t boot_epoch;
    bool     paula_aud_open;
} pv_state_t;

static pv_state_t g_pv;
static m68060_cpu_t g_cpu;
static pv_hmem_t g_hmem; /* PV_HMEM: extended PC memory (RAM-disk extents + 2 GiB bank window) */
static amiga_chipset_hle_t g_chipset;

static uint8_t *pv_phys_to_host(void *ctx, uint32_t paddr, uint32_t size, bool *out_ro) {
    pv_state_t *s = (pv_state_t *)ctx;
    if (paddr >= PV_BASE) return NULL;
    if (paddr >= 0x00BFD000U && paddr < 0x00BFF000U) return NULL; /* CIA-B & CIA-A */
    if (paddr >= 0x00DC0000U && paddr < 0x00DC1000U) return NULL; /* BattClock RTC */
    if (paddr >= 0x00DFF000U && paddr < 0x00E00000U) return NULL; /* Custom Chips */
    if (pv_hmem_in_window(paddr)) { /* $80000000..$FEFFFFFF: selected high-memory bank */
        if (out_ro) *out_ro = false;
        return pv_hmem_translate(&g_hmem, paddr, size);
    }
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

static uint32_t pv_mmio_read(void *ctx, uint32_t paddr, int size) {
    pv_state_t *s = (pv_state_t *)ctx;
    uint32_t page = paddr & 0xFFFFF000U;
    uint32_t off  = paddr & 0xFFFU;

    if (page == 0x00DFF000U) {
        return amiga_chipset_hle_custom_read(&g_chipset, off, size);
    }
    if (page == 0x00BFD000U) {
        return amiga_chipset_hle_cia_read(&g_chipset, 1, off, size);
    }
    if (page == 0x00BFE000U) {
        return amiga_chipset_hle_cia_read(&g_chipset, 0, off, size);
    }
    if (page == 0x00DC0000U) {
        return amiga_chipset_hle_rtc_read(&g_chipset, off, size);
    }
    if (page == PV_CHIPSET_BASE) {
        return amiga_chipset_hle_pv_read(&g_chipset, off);
    }
    (void)size;

    if (page == PV_SYS_BASE) {
        switch (off) {
            case PV_SYS_MAGIC:      return 0x414D3036U; /* "AM06" */
            case PV_SYS_RAM_SIZE:   return s->ram_size;
            case PV_SYS_ROM_BASE:   return ROM_BASE;
            case PV_SYS_ROM_SIZE:   return ROM_SIZE;
            case PV_SYS_EXT_BASE:   return EXT_BASE;
            case PV_SYS_EXT_SIZE:   return EXT_SIZE;
            case PV_SYS_KMOD_COUNT: return (uint32_t)kmod_count();
            case PV_SYS_RESULT:     return s->sys_res;
            case PV_SYS_CPU_COUNT:  return g_acpi.cpu_count ? g_acpi.cpu_count : 1;
            case PV_SYS_PCI_COUNT:  return (uint32_t)pci_dev_count();
        }
    } else if (page == PV_SER_BASE) {
        if (off == PV_SER_RX) {
            int ch = serial_try_getc();
            return (ch >= 0) ? (uint32_t)ch : 0xFFFFFFFFU;
        }
        if (off == PV_SER_STATUS) {
            return 2U; /* TX always ready */
        }
    } else if (page == PV_FB_BASE) {
        if (off == PV_FB_WIDTH)        return fb_width();
        if (off == PV_FB_HEIGHT)       return fb_height();
        if (off == PV_FB_PITCH)        return fb_pitch();
        if (off == PV_FB_LOGICAL_W)    return s->fb_logical_w;
        if (off == PV_FB_LOGICAL_H)    return s->fb_logical_h;
        if (off == PV_FB_DEPTH)        return s->fb_depth;
        if (off == PV_FB_MODE_FLAGS)   return s->fb_mode_flags;
        if (off == PV_FB_BORDER_COLOR) return s->fb_border_color;
        if (off == PV_FB_OVERSCAN_XY)  return s->fb_oscan_xy;
        if (off >= PV_FB_VIEW_X && off <= PV_FB_VIEW_H) {
            uint32_t vx = 0, vy = 0, vw = 0, vh = 0;
            fb_get_view_rect(&vx, &vy, &vw, &vh);
            if (off == PV_FB_VIEW_X) return vx;
            if (off == PV_FB_VIEW_Y) return vy;
            if (off == PV_FB_VIEW_W) return vw;
            if (off == PV_FB_VIEW_H) return vh;
        }
        if (off == PV_FB_SRC_PA)      return s->fb_src_pa;
        if (off == PV_FB_SRC_STRIDE)  return s->fb_src_stride;
        if (off == PV_FB_DST_PA)      return s->fb_dst_pa;
        if (off == PV_FB_DST_STRIDE)  return s->fb_dst_stride;
        if (off == PV_FB_OP_PARAM)    return s->fb_op_param;
        if (off == PV_FB_MASK_PA)     return s->fb_mask_pa;
        if (off == PV_FB_MASK_BPR)    return s->fb_mask_bpr;
        if (off == PV_FB_GPU_CAPS || off == PV_FB_GPU_VID_PID || off == PV_FB_GPU_VRAM_MB) {
            const gpu_hw_info_t *gi = gpu_hw_get_info();
            if (!gi) return 0U;
            if (off == PV_FB_GPU_CAPS)    return gi->caps;
            if (off == PV_FB_GPU_VID_PID) return ((uint32_t)gi->vendor_id << 16) | (uint32_t)gi->device_id;
            if (off == PV_FB_GPU_VRAM_MB) return gi->vram_mb;
        }
    } else if (page == PV_HID_BASE) {
        if (off == PV_HID_POLL) {
            hid_poll_drivers();
            if (hid_pop_event(&s->last_hid) == 0) {
                if (s->last_hid.type == 1U || s->last_hid.type == 2U) {
                    uint8_t rk = (uint8_t)(s->last_hid.amiga_rawkey & 0x7FU);
                    if (s->last_hid.type == 2U) rk |= 0x80U;
                    amiga_chipset_hle_feed_hid_key(&g_chipset, rk, (uint16_t)s->last_hid.modifiers);
                } else if (s->last_hid.type == 3U || s->last_hid.type == 4U) {
                    amiga_chipset_hle_feed_hid_mouse(&g_chipset, (int32_t)s->last_hid.dx,
                                                     (int32_t)s->last_hid.dy, (uint8_t)s->last_hid.buttons);
                }
                return 1U;
            }
            return 0U;
        }
        if (off == PV_HID_TYPE)     return s->last_hid.type;
        if (off == PV_HID_KEY)      return (uint32_t)s->last_hid.amiga_rawkey |
                                           ((uint32_t)s->last_hid.ascii << 8) |
                                           ((uint32_t)s->last_hid.modifiers << 16);
        if (off == PV_HID_MOUSE_XY) return ((uint32_t)(uint16_t)s->last_hid.dx) |
                                           ((uint32_t)(uint16_t)s->last_hid.dy << 16);
        if (off == PV_HID_BUTTONS)  return s->last_hid.buttons;
    } else if (page == PV_BLK_BASE) {
        uk_blk_dev_t *d = uk_blk_get((int)s->blk_sel);
        switch (off) {
            case PV_BLK_COUNT:    return (uint32_t)uk_blk_count();
            case PV_BLK_SEL:      return s->blk_sel;
            case PV_BLK_SEC_SIZE: return d ? d->sector_size : 0;
            case PV_BLK_TOTAL_LO: return d ? (uint32_t)d->total_sectors : 0;
            case PV_BLK_TOTAL_HI: return d ? (uint32_t)(d->total_sectors >> 32) : 0;
            case PV_BLK_STATUS:   return s->blk_status;
            case PV_BLK_FLAGS:
                if (!d) return 0U;
                return (d->read_only ? 1U : 0U) |
                       (d->removable ? 2U : 0U) |
                       (d->present ? 4U : 0U) |
                       ((uint32_t)d->dev_type << 8);
            case PV_BLK_GEN:      return uk_blk_generation();
        }
    } else if (page == PV_AUDIO_BASE) {
        if (off == PV_AUD_STATUS) return s->aud_status;
    } else if (page == PV_PRN_BASE) {
        const uk_printer_ops_t *p = uk_printer_get();
        if (off == PV_PRN_STATUS) return p ? (uint32_t)p->get_status() : 1U;
        if (off == PV_PRN_TOTAL_BYTES) return (p && p->total_bytes) ? p->total_bytes() : 0U;
        if (off == PV_PRN_JOBS) return (p && p->job_count) ? p->job_count() : 0U;
        if (off == PV_PRN_RES) return s->prn_res;
    } else if (page == PV_RTC_BASE) {
        uint64_t ms = timer_ms();
        uint64_t ep = s->boot_epoch + (ms / 1000ULL);
        if (off == PV_RTC_EPOCH_LO) return (uint32_t)ep;
        if (off == PV_RTC_EPOCH_HI) return (uint32_t)(ep >> 32);
        if (off == PV_RTC_MS_LO)    return (uint32_t)ms;
        if (off == PV_RTC_MS_HI)    return (uint32_t)(ms >> 32);
    } else if (page == PV_TIMER_BASE) {
        if (off == PV_TMR_PERIOD_MS) return s->tmr_period_ms;
    } else if (page == PV_NET_BASE) {
        const uk_net_ops_t *net = uk_net_get();
        if (off == PV_NET_STATUS) {
            if (!net) return 0;
            if (net->poll) net->poll();
            return 1U | (net->link_up ? 2U : 0U);
        }
        if (off == PV_NET_MAC_LO) {
            return net ? (((uint32_t)net->mac[0] << 24) | ((uint32_t)net->mac[1] << 16) |
                          ((uint32_t)net->mac[2] << 8)  |  (uint32_t)net->mac[3]) : 0U;
        }
        if (off == PV_NET_MAC_HI) {
            return net ? (((uint32_t)net->mac[4] << 8) | (uint32_t)net->mac[5]) : 0U;
        }
        if (off == PV_NET_TX_PA)  return s->net_tx_pa;
        if (off == PV_NET_TX_LEN) return s->net_tx_len;
        if (off == PV_NET_RX_PA)  return s->net_rx_pa;
        if (off == PV_NET_RX_MAX) return s->net_rx_max;
        if (off == PV_NET_RX_LEN) return s->net_rx_len;
        if (off == PV_NET_RESULT) return s->net_res;
    } else if (page == PV_MIDI_BASE) {
        const uk_midi_ops_t *m = uk_midi_get();
        if (off == PV_MIDI_STATUS)   return (m && m->get_status) ? (uint32_t)m->get_status() : 0U;
        if (off == PV_MIDI_RX_PKT) {
            uint32_t pkt = 0;
            if (m && m->recv_packet && m->recv_packet(&pkt) == 1) return pkt;
            return 0U;
        }
        if (off == PV_MIDI_ARG0)     return s->midi_arg0;
        if (off == PV_MIDI_BUF_PA)   return s->midi_buf_pa;
        if (off == PV_MIDI_LEN)      return s->midi_len;
        if (off == PV_MIDI_RES)      return s->midi_res;
        if (off == PV_MIDI_TX_CNT)   return (m && m->tx_count) ? m->tx_count() : 0U;
        if (off == PV_MIDI_RX_CNT)   return (m && m->rx_count) ? m->rx_count() : 0U;
        if (off == PV_MIDI_THRU_CNT) return (m && m->thru_count) ? m->thru_count() : 0U;
    } else if (page == PV_SCAN_BASE) {
        const uk_scanner_ops_t *sc = uk_scanner_get();
        if (off == PV_SCAN_STATUS)  return (sc && sc->get_status) ? (uint32_t)sc->get_status() : 0U;
        if (off == PV_SCAN_ARG0)    return s->scan_arg0;
        if (off == PV_SCAN_BUF_PA)  return s->scan_buf_pa;
        if (off == PV_SCAN_LEN)     return s->scan_len;
        if (off == PV_SCAN_RES)     return s->scan_res;
        if (off == PV_SCAN_VID_PID) return (sc && sc->get_vid_pid) ? sc->get_vid_pid() : 0U;
    } else if (page == PV_HMEM_BASE) {
        return pv_hmem_mmio_read(&g_hmem, off);
    } else if (page == PV_X64_BASE) {
        const uk_x64_ops_t *x64 = uk_x64_get();
        if (off == PV_X64_MAGIC)  return PV_X64_MAGIC_VAL;
        if (off == PV_X64_COUNT)  return (x64 && x64->get_count) ? (uint32_t)x64->get_count() : 0U;
        if (off == PV_X64_ARG0)   return s->x64_arg0;
        if (off == PV_X64_ARG1)   return s->x64_arg1;
        if (off == PV_X64_BUF_PA) return s->x64_buf_pa;
        if (off == PV_X64_LEN)    return s->x64_len;
        if (off == PV_X64_RES)    return s->x64_res;
    } else if (page == PV_CPUCTL_BASE) {
        switch (off) {
            case PV_CPUCTL_MAGIC:     return PV_CPUCTL_MAGIC_VAL;
            case PV_CPUCTL_PROFILE:   return g_cpu.cpu_profile;
            case PV_CPUCTL_COMPAT:    return g_cpu.compat_flags;
            case PV_CPUCTL_FPU_MODE:  return g_cpu.fpu_mode;
            case PV_CPUCTL_MMU_FLAGS: return g_cpu.mmu_ctl_flags;
            case PV_CPUCTL_CACR:      return g_cpu.cacr;
            case PV_CPUCTL_PCR:       return g_cpu.pcr;
            case PV_CPUCTL_JIT:       return g_cpu.jit_enabled ? 1U : 0U;
            case PV_CPUCTL_TC:        return g_cpu.tc;
            case PV_CPUCTL_URP:       return g_cpu.urp;
            case PV_CPUCTL_SRP:       return g_cpu.srp;
            case PV_CPUCTL_DTT0:      return g_cpu.dtt0;
            case PV_CPUCTL_FPCR:      return g_cpu.fpcr;
            case PV_CPUCTL_FPSR:      return g_cpu.fpsr;
            case PV_CPUCTL_ENF_HITS:  return g_cpu.enforcer_hits;
            case PV_CPUCTL_ENF_PC:    return g_cpu.enforcer_last_pc;
            case PV_CPUCTL_ENF_VA:    return g_cpu.enforcer_last_va;
            case PV_CPUCTL_CYCLES_LO: return (uint32_t)(g_cpu.cycles & 0xFFFFFFFFULL);
            case PV_CPUCTL_CYCLES_HI: return (uint32_t)(g_cpu.cycles >> 32);
            case PV_CPUCTL_INSNS_LO:  return (uint32_t)(g_cpu.insns & 0xFFFFFFFFULL);
            case PV_CPUCTL_INSNS_HI:  return (uint32_t)(g_cpu.insns >> 32);
            default: return 0U;
        }
    } else if (page == PV_USBSER_BASE) {
        const uk_usb_serial_ops_t *us = uk_usb_serial_get();
        uint32_t u = s->usbser_unit & 3U;
        switch (off) {
            case PV_USBSER_MAGIC:    return PV_USBSER_MAGIC_VAL;
            case PV_USBSER_STATUS:   return (us && us->get_status) ? (uint32_t)us->get_status(u) : 0U;
            case PV_USBSER_BAUD:     return s->usbser_baud;
            case PV_USBSER_LINE:     return s->usbser_line;
            case PV_USBSER_BUF_PA:   return s->usbser_buf_pa;
            case PV_USBSER_LEN:      return s->usbser_len;
            case PV_USBSER_ARG0:     return s->usbser_arg0;
            case PV_USBSER_RES:      return s->usbser_res;
            case PV_USBSER_TX_CNT:   return (us && us->tx_count) ? us->tx_count(u) : 0U;
            case PV_USBSER_RX_CNT:   return (us && us->rx_count) ? us->rx_count(u) : 0U;
            case PV_USBSER_RX_AVAIL: return (us && us->rx_avail) ? us->rx_avail(u) : 0U;
            case PV_USBSER_UNIT:     return u;
            default: return 0U;
        }
    } else if (page == PV_WIFI_BASE) {
        switch (off) {
            case PV_WIFI_MAGIC:   return PV_WIFI_MAGIC_VAL;
            case PV_WIFI_ARG0:    return s->wifi_arg0;
            case PV_WIFI_BUF_PA:  return s->wifi_buf_pa;
            case PV_WIFI_BUF_LEN: return s->wifi_buf_len;
            case PV_WIFI_RES:     return s->wifi_res;
            case PV_WIFI_DEV_CNT: return (uint32_t)wifi_dev_count();
            case PV_WIFI_AP_CNT:  return (uint32_t)wifi_scan_count();
            case PV_WIFI_STATE: {
                const wifi_dev_t *wd = wifi_get_dev((int)s->wifi_arg0);
                return wd ? (uint32_t)wd->state : (uint32_t)WIFI_STATE_ABSENT;
            }
            default: return 0U;
        }
    } else if (page == PV_MESA_BASE) {
        const mesa_bridge_state_t *ms = mesa_bridge_get_state();
        switch (off) {
            case PV_MESA_MAGIC:         return PV_MESA_MAGIC_VAL;
            case PV_MESA_VERSION:       return PV_MESA_ABI_VERSION;
            case PV_MESA_CAPS:          return ms->caps;
            case PV_MESA_GPU_VID_PID:   return (ms->gpu_vid << 16) | (ms->gpu_did & 0xFFFFU);
            case PV_MESA_ACTIVE_DRV:    return ms->active_drv;
            case PV_MESA_MODE:          return ms->mode;
            case PV_MESA_PREF_DRV:      return ms->pref_drv;
            case PV_MESA_FLAGS:         return ms->flags;
            case PV_MESA_RES:           return s->mesa_res;
            case PV_MESA_BUF_PA:        return s->mesa_buf_pa;
            case PV_MESA_ZBUF_PA:       return s->mesa_zbuf_pa;
            case PV_MESA_PKT_PA:        return s->mesa_pkt_pa;
            case PV_MESA_PKT_LEN:       return s->mesa_pkt_len;
            case PV_MESA_ARG0:          return s->mesa_arg0;
            case PV_MESA_ARG1:          return s->mesa_arg1;
            case PV_MESA_ARG2:          return s->mesa_arg2;
            case PV_MESA_ARG3:          return s->mesa_arg3;
            case PV_MESA_ARG4:          return s->mesa_arg4;
            case PV_MESA_ARG5:          return s->mesa_arg5;
            case PV_MESA_AUTH_STATE:    return ms->authorized ? 1U : 0U;
            case PV_MESA_FRAMES:        return (uint32_t)ms->frames;
            case PV_MESA_TRIS:          return (uint32_t)ms->tris;
            case PV_MESA_HW_OPS:        return (uint32_t)ms->hw_ops;
            case PV_MESA_SW_OPS:        return (uint32_t)ms->sw_ops;
            case PV_MESA_WB_OPS:        return (uint32_t)ms->wb_ops;
            case PV_MESA_W3D_OPS:       return (uint32_t)ms->w3d_ops;
            case PV_MESA_VK_OPS:        return (uint32_t)ms->vk_ops;
            case PV_MESA_LAST_BENCH_US: return ms->last_bench_us;
            case PV_MESA_LAST_TRIS_S:   return ms->last_tris_s;
            case PV_MESA_X11WL_CFG:     return ms->x11wl_cfg;
            case PV_MESA_X11WL_AUTH:    return ms->x11wl_authorized ? 1U : 0U;
            case PV_MESA_X11_OPS:       return (uint32_t)ms->x11_ops;
            case PV_MESA_WL_OPS:        return (uint32_t)ms->wl_ops;
            default: return 0U;
        }
    } else if (page == PV_XEXP_BASE) {
        const xexp_bridge_state_t *xs = xexp_bridge_get_state();
        switch (off) {
            case PV_XEXP_MAGIC:         return PV_XEXP_MAGIC_VAL;
            case PV_XEXP_VERSION:       return PV_XEXP_ABI_VERSION;
            case PV_XEXP_CAPS:          return XEXP_CAP_ALL;
            case PV_XEXP_SRC_PA:        return s->xexp_src_pa;
            case PV_XEXP_DST_PA:        return s->xexp_dst_pa;
            case PV_XEXP_ARG0:          return s->xexp_arg[0];
            case PV_XEXP_ARG1:          return s->xexp_arg[1];
            case PV_XEXP_ARG2:          return s->xexp_arg[2];
            case PV_XEXP_ARG3:          return s->xexp_arg[3];
            case PV_XEXP_ARG4:          return s->xexp_arg[4];
            case PV_XEXP_ARG5:          return s->xexp_arg[5];
            case PV_XEXP_ARG6:          return s->xexp_arg[6];
            case PV_XEXP_ARG7:          return s->xexp_arg[7];
            case PV_XEXP_RES:           return s->xexp_res;
            case PV_XEXP_FLAGS:         return xs->flags;
            case PV_XEXP_CNT_INTUITION: return xs->cnt_intuition;
            case PV_XEXP_CNT_DATATYPES: return xs->cnt_datatypes;
            case PV_XEXP_CNT_WEB:       return xs->cnt_web;
            case PV_XEXP_PX_TOTAL_LO:   return (uint32_t)(xs->px_total & 0xFFFFFFFFULL);
            case PV_XEXP_BYTES_TOTAL_LO:return (uint32_t)(xs->bytes_total & 0xFFFFFFFFULL);
            case PV_XEXP_SMP_CORES:     { smp_pool_stats_t st; smp_pool_get_stats(&st); return st.online_cpus; }
            case PV_XEXP_SMP_WORKERS:   { smp_pool_stats_t st; smp_pool_get_stats(&st); return st.worker_cpus; }
            case PV_XEXP_SMP_PAR_JOBS:  { smp_pool_stats_t st; smp_pool_get_stats(&st); return st.parallel_jobs; }
            case PV_XEXP_SMP_ASYNC_FB:  { smp_pool_stats_t st; smp_pool_get_stats(&st); return st.async_fb_jobs; }
            case PV_XEXP_SMP_SLICES:    { smp_pool_stats_t st; smp_pool_get_stats(&st); return st.ap_slices; }
            default: return 0U;
        }
    }
    return 0;
}

static void pv_blk_cache_invalidate(pv_state_t *s, uint32_t sel, uint64_t lba, uint32_t nsec) {
    if (!s->blk_cache_tags || s->blk_cache_slots == 0 || nsec == 0) return;
    uint64_t b0 = lba >> 3;
    uint64_t b1 = (lba + (uint64_t)nsec - 1ULL) >> 3;
    for (uint64_t b = b0; b <= b1; b++) {
        uint32_t slot = (uint32_t)((b ^ ((uint64_t)sel * 2654435761ULL)) & (s->blk_cache_slots - 1U));
        if (s->blk_cache_tags[slot].valid_secs &&
            s->blk_cache_tags[slot].sel == sel &&
            s->blk_cache_tags[slot].blk == b) {
            s->blk_cache_tags[slot].valid_secs = 0;
        }
    }
}

static void pv_blk_cache_invalidate_dev(pv_state_t *s, uint32_t sel) {
    if (!s->blk_cache_tags || s->blk_cache_slots == 0) return;
    for (uint32_t slot = 0; slot < s->blk_cache_slots; slot++) {
        if (s->blk_cache_tags[slot].valid_secs && s->blk_cache_tags[slot].sel == sel) {
            s->blk_cache_tags[slot].valid_secs = 0;
        }
    }
    if (s->blk_last_sel == sel) {
        s->blk_last_sel = ~0U;
        s->blk_last_blk = ~0ULL;
        s->blk_seq_streak = 0U;
    }
}

static void pv_blk_cache_update(pv_state_t *s, uint32_t sel, uint64_t lba, uint32_t nsec, const uint8_t *src) {
    if (!s->blk_cache_data || !s->blk_cache_tags || s->blk_cache_slots == 0 || !src || nsec == 0) return;
    uint32_t done = 0;
    while (done < nsec) {
        uint64_t cur = lba + (uint64_t)done;
        uint64_t blk = cur >> 3;
        uint32_t sub = (uint32_t)(cur & 7ULL);
        uint32_t take = 8U - sub;
        if (take > nsec - done) take = nsec - done;
        uint32_t slot = (uint32_t)((blk ^ ((uint64_t)sel * 2654435761ULL)) & (s->blk_cache_slots - 1U));
        pv_blk_tag_t *t = &s->blk_cache_tags[slot];
        uint8_t *cbuf = s->blk_cache_data + (size_t)slot * 4096U;
        if (take == 8U && sub == 0U) {
            kmemcpy(cbuf, src + (size_t)done * 512U, 4096U);
            t->blk = blk;
            t->sel = sel;
            t->valid_secs = 8U;
        } else if (t->valid_secs > 0 && t->sel == sel && t->blk == blk && (sub + take) <= t->valid_secs) {
            kmemcpy(cbuf + (size_t)sub * 512U, src + (size_t)done * 512U, (size_t)take * 512U);
        } else if (t->valid_secs > 0 && t->sel == sel && t->blk == blk) {
            t->valid_secs = 0;
        }
        done += take;
    }
}

static int pv_blk_cached_read(pv_state_t *s, uk_blk_dev_t *d, uint32_t sel, uint64_t lba, uint32_t nsec, uint8_t *dst) {
    if (!s->blk_cache_data || !s->blk_cache_tags || s->blk_cache_slots == 0 ||
        d->sector_size != 512U || nsec == 0) {
        return d->read(d, lba, nsec, dst);
    }
    uint32_t done = 0;
    while (done < nsec) {
        uint64_t cur = lba + (uint64_t)done;
        uint64_t blk = cur >> 3;
        uint32_t sub = (uint32_t)(cur & 7ULL);
        uint32_t take = 8U - sub;
        if (take > nsec - done) take = nsec - done;
        uint32_t slot = (uint32_t)((blk ^ ((uint64_t)sel * 2654435761ULL)) & (s->blk_cache_slots - 1U));
        pv_blk_tag_t *t = &s->blk_cache_tags[slot];
        uint8_t *cbuf = s->blk_cache_data + (size_t)slot * 4096U;
        if (!(t->valid_secs > 0 && t->sel == sel && t->blk == blk && (sub + take) <= t->valid_secs)) {
            uint64_t base_lba = blk << 3;
            if (base_lba >= d->total_sectors) {
                return d->read(d, cur, nsec - done, dst + (size_t)done * 512U);
            }
            if (sel == s->blk_last_sel && blk == s->blk_last_blk + 1ULL) {
                if (s->blk_seq_streak < 64U) s->blk_seq_streak++;
            } else if (sel == s->blk_last_sel && blk == s->blk_last_blk) {
                /* keep streak */
            } else {
                s->blk_seq_streak = 0U;
            }
            /* Adaptive read-ahead: 16 KiB cold/random, ramp 64 KiB -> 128 KiB -> 256 KiB sequential */
            uint32_t want_blks = 4U;
            if (s->blk_seq_streak >= 16U)     want_blks = 64U;
            else if (s->blk_seq_streak >= 6U) want_blks = 32U;
            else if (s->blk_seq_streak >= 1U) want_blks = 16U;
            uint32_t rem_blks = (uint32_t)((nsec - done + sub + 7U) >> 3);
            if (rem_blks > want_blks) want_blks = rem_blks;
            if (want_blks > s->blk_ra_blks) want_blks = s->blk_ra_blks;

            if (s->blk_ra_buf && want_blks > 1U && base_lba + (uint64_t)want_blks * 8ULL <= d->total_sectors) {
                uint32_t ra_secs = want_blks * 8U;
                if (d->read(d, base_lba, ra_secs, s->blk_ra_buf) != 0) return -1;
                for (uint32_t k = 0; k < want_blks; k++) {
                    uint64_t bk = blk + (uint64_t)k;
                    uint32_t sl = (uint32_t)((bk ^ ((uint64_t)sel * 2654435761ULL)) & (s->blk_cache_slots - 1U));
                    kmemcpy(s->blk_cache_data + (size_t)sl * 4096U, s->blk_ra_buf + (size_t)k * 4096U, 4096U);
                    s->blk_cache_tags[sl].blk = bk;
                    s->blk_cache_tags[sl].sel = sel;
                    s->blk_cache_tags[sl].valid_secs = 8U;
                }
                s->blk_last_blk = blk + (uint64_t)(want_blks - 1U);
                s->blk_last_sel = sel;
            } else {
                uint32_t fetch = 8U;
                if (base_lba + fetch > d->total_sectors) fetch = (uint32_t)(d->total_sectors - base_lba);
                if (d->read(d, base_lba, fetch, cbuf) != 0) return -1;
                t->blk = blk;
                t->sel = sel;
                t->valid_secs = fetch;
                s->blk_last_blk = blk;
                s->blk_last_sel = sel;
            }
        } else {
            s->blk_last_blk = blk;
            s->blk_last_sel = sel;
        }
        kmemcpy(dst + (size_t)done * 512U, cbuf + (size_t)sub * 512U, (size_t)take * 512U);
        done += take;
    }
    return 0;
}

static inline uint32_t pv_fb_read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static inline void pv_fb_write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFU);
    p[1] = (uint8_t)((v >> 16) & 0xFFU);
    p[2] = (uint8_t)((v >> 8)  & 0xFFU);
    p[3] = (uint8_t)(v & 0xFFU);
}

static void pv_fb_jit_invalidate(uint32_t pa, uint32_t bytes) {
    if (!g_cpu.jit || bytes == 0U) return;
    uint32_t pg0 = pa >> 12;
    uint32_t pg1 = (pa + bytes - 1U) >> 12;
    for (uint32_t pg = pg0; pg <= pg1; pg++) {
        if (m68060_jit_page_has_code(&g_cpu, pg << 12)) {
            m68060_jit_on_write(&g_cpu, pg << 12, 4096U);
        }
    }
}

static uint32_t pv_fb_apply_minterm(uint32_t spx, uint32_t dpx, uint32_t mt) {
    uint32_t r = 0U;
    if (mt & 0x80U) r |= (spx & dpx);
    if (mt & 0x40U) r |= (spx & ~dpx);
    if (mt & 0x20U) r |= (~spx & dpx);
    if (mt & 0x10U) r |= (~spx & ~dpx);
    return (r & 0x00FFFFFFU) | (dpx & 0xFF000000U);
}

static void pv_fb_accel_fill(pv_state_t *s) {
    uint32_t w = s->fb_w, h = s->fb_h;
    if (w == 0U || h == 0U) return;
    if (s->fb_dst_pa == 0U) {
        if (mesa_bridge_wb_should_route() && mesa_bridge_fb_fill(s->fb_x, s->fb_y, w, h, s->fb_fg) == 0) {
            gpu_hw_record_op(0U, (uint64_t)w * (uint64_t)h, true);
            return;
        }
        fb_fill_rect(s->fb_x, s->fb_y, w, h, s->fb_fg);
        gpu_hw_record_op(0U, (uint64_t)w * (uint64_t)h, false);
        return;
    }
    uint32_t dstride = s->fb_dst_stride ? s->fb_dst_stride : w;
    uint64_t span = (uint64_t)(h - 1U) * (uint64_t)dstride * 4ULL + (uint64_t)w * 4ULL;
    if ((uint64_t)s->fb_dst_pa + span > (uint64_t)s->ram_size) return;
    uint32_t fg_be = ((s->fb_fg & 0x000000FFU) << 24) |
                     ((s->fb_fg & 0x0000FF00U) << 8)  |
                     ((s->fb_fg & 0x00FF0000U) >> 8)  |
                     ((s->fb_fg & 0xFF000000U) >> 24);
    uint64_t fg64 = ((uint64_t)fg_be << 32) | (uint64_t)fg_be;
    for (uint32_t row = 0; row < h; row++) {
        uint8_t *dst = s->ram + s->fb_dst_pa + (size_t)row * (size_t)dstride * 4U;
        uint32_t x = 0;
        if (((uintptr_t)dst & 7U) == 0U) {
            uint64_t *d64 = (uint64_t *)dst;
            while (x + 2U <= w) { d64[x >> 1] = fg64; x += 2U; }
        }
        while (x < w) {
            pv_fb_write_be32(dst + (size_t)x * 4U, s->fb_fg);
            x++;
        }
    }
    pv_fb_jit_invalidate(s->fb_dst_pa, (uint32_t)span);
    gpu_hw_record_op(0U, (uint64_t)w * (uint64_t)h, true);
}

static void pv_fb_accel_blit(pv_state_t *s) {
    uint32_t w = s->fb_w, h = s->fb_h;
    if (w == 0U || h == 0U || s->fb_src_pa >= s->ram_size) return;
    uint32_t sstride = s->fb_src_stride ? s->fb_src_stride : w;
    uint64_t sspan = (uint64_t)(h - 1U) * (uint64_t)sstride * 4ULL + (uint64_t)w * 4ULL;
    if ((uint64_t)s->fb_src_pa + sspan > (uint64_t)s->ram_size) return;

    if (s->fb_dst_pa == 0U) {
        fb_blit_rgb32_be(s->fb_x, s->fb_y, w, h, s->ram + s->fb_src_pa, sstride);
        gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
        return;
    }
    uint32_t dstride = s->fb_dst_stride ? s->fb_dst_stride : w;
    uint64_t dspan = (uint64_t)(h - 1U) * (uint64_t)dstride * 4ULL + (uint64_t)w * 4ULL;
    if ((uint64_t)s->fb_dst_pa + dspan > (uint64_t)s->ram_size) return;

    uint32_t op = s->fb_op_param;
    bool rev_y = (s->fb_dst_pa > s->fb_src_pa) &&
                 ((uint64_t)s->fb_src_pa + sspan > (uint64_t)s->fb_dst_pa);
    uint32_t row_bytes = w * 4U;

    for (uint32_t ri = 0; ri < h; ri++) {
        uint32_t row = rev_y ? (h - 1U - ri) : ri;
        const uint8_t *sr = s->ram + s->fb_src_pa + (size_t)row * (size_t)sstride * 4U;
        uint8_t *dr       = s->ram + s->fb_dst_pa + (size_t)row * (size_t)dstride * 4U;
        if (op == 0xC0U) {
            if (dr == sr) continue;
            if (dr > sr && dr < sr + row_bytes) {
                for (uint32_t x = w; x > 0U; x--) {
                    pv_fb_write_be32(dr + (size_t)(x - 1U) * 4U,
                                     pv_fb_read_be32(sr + (size_t)(x - 1U) * 4U));
                }
            } else {
                kmemcpy(dr, sr, row_bytes);
            }
        } else if (op >= 0x100U && op <= 0x1FFU) {
            uint32_t a = op & 0xFFU;
            uint32_t ia = 255U - a;
            for (uint32_t x = 0; x < w; x++) {
                uint32_t sp = pv_fb_read_be32(sr + (size_t)x * 4U);
                uint32_t dp = pv_fb_read_be32(dr + (size_t)x * 4U);
                uint32_t r = (((sp >> 16) & 0xFFU) * a + ((dp >> 16) & 0xFFU) * ia) / 255U;
                uint32_t g = (((sp >> 8)  & 0xFFU) * a + ((dp >> 8)  & 0xFFU) * ia) / 255U;
                uint32_t b = (( sp        & 0xFFU) * a + ( dp        & 0xFFU) * ia) / 255U;
                pv_fb_write_be32(dr + (size_t)x * 4U, 0xFF000000U | (r << 16) | (g << 8) | b);
            }
        } else if (op == 0x200U) {
            uint32_t key = s->fb_bg & 0x00FFFFFFU;
            for (uint32_t x = 0; x < w; x++) {
                uint32_t sp = pv_fb_read_be32(sr + (size_t)x * 4U);
                if ((sp & 0x00FFFFFFU) != key) {
                    pv_fb_write_be32(dr + (size_t)x * 4U, sp);
                }
            }
        } else {
            uint32_t mt = op & 0xF0U;
            for (uint32_t x = 0; x < w; x++) {
                uint32_t sp = pv_fb_read_be32(sr + (size_t)x * 4U);
                uint32_t dp = pv_fb_read_be32(dr + (size_t)x * 4U);
                pv_fb_write_be32(dr + (size_t)x * 4U, pv_fb_apply_minterm(sp, dp, mt));
            }
        }
    }
    pv_fb_jit_invalidate(s->fb_dst_pa, (uint32_t)dspan);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, true);
}

static void pv_fb_accel_mask_blit(pv_state_t *s) {
    uint32_t w = s->fb_w, h = s->fb_h;
    if (w == 0U || h == 0U || s->fb_src_pa == 0U || s->fb_dst_pa == 0U || s->fb_mask_pa == 0U) return;
    uint32_t sstride = s->fb_src_stride ? s->fb_src_stride : w;
    uint32_t dstride = s->fb_dst_stride ? s->fb_dst_stride : w;
    uint32_t mbpr    = s->fb_mask_bpr   ? s->fb_mask_bpr   : ((w + 7U) >> 3);
    uint64_t sspan = (uint64_t)(h - 1U) * (uint64_t)sstride * 4ULL + (uint64_t)w * 4ULL;
    uint64_t dspan = (uint64_t)(h - 1U) * (uint64_t)dstride * 4ULL + (uint64_t)w * 4ULL;
    uint64_t mspan = (uint64_t)(h - 1U) * (uint64_t)mbpr + (uint64_t)((w + 7U) >> 3);
    if ((uint64_t)s->fb_src_pa + sspan > (uint64_t)s->ram_size) return;
    if ((uint64_t)s->fb_dst_pa + dspan > (uint64_t)s->ram_size) return;
    if ((uint64_t)s->fb_mask_pa + mspan > (uint64_t)s->ram_size) return;

    for (uint32_t row = 0; row < h; row++) {
        const uint8_t *sr = s->ram + s->fb_src_pa  + (size_t)row * (size_t)sstride * 4U;
        uint8_t       *dr = s->ram + s->fb_dst_pa  + (size_t)row * (size_t)dstride * 4U;
        const uint8_t *mr = s->ram + s->fb_mask_pa + (size_t)row * (size_t)mbpr;
        for (uint32_t x = 0; x < w; ) {
            uint8_t mbyte = mr[x >> 3];
            if (mbyte == 0U && (x & 7U) == 0U) {
                x += 8U;
                continue;
            }
            if (mbyte == 0xFFU && (x & 7U) == 0U && (x + 8U) <= w) {
                kmemcpy(dr + (size_t)x * 4U, sr + (size_t)x * 4U, 32U);
                x += 8U;
                continue;
            }
            if (mbyte & (uint8_t)(0x80U >> (x & 7U))) {
                pv_fb_write_be32(dr + (size_t)x * 4U, pv_fb_read_be32(sr + (size_t)x * 4U));
            }
            x++;
        }
    }
    pv_fb_jit_invalidate(s->fb_dst_pa, (uint32_t)dspan);
    gpu_hw_record_op(3U, (uint64_t)w * (uint64_t)h, true);
}

/* Non-faulting MC68060 3-level page-table walk for PV_MESA DMA copies.
 * Unlike m68060_translate(), never raises an access fault on miss, and lets
 * syscall-dispatched commands walk URP even while the CPU is in supervisor mode. */
static bool mesa_walk_va(uint32_t va, bool is_write, bool is_super,
                         uint32_t *out_pa, uint8_t **out_hp) {
    uint32_t page_va = va & 0xFFFFF000U;
    uint32_t off = va & 0xFFFU;
    if (!(g_cpu.tc & 0x8000U)) {
        bool ro = false;
        uint8_t *hp = g_cpu.host.phys_to_host
            ? g_cpu.host.phys_to_host(g_cpu.host.ctx, page_va, 4096U, &ro) : NULL;
        if (!hp || (is_write && ro)) return false;
        *out_pa = va;
        *out_hp = hp + off;
        return true;
    }
    uint32_t page_8k = (g_cpu.tc & 0x4000U) != 0U;
    uint32_t root_base = (is_super ? g_cpu.srp : g_cpu.urp) & 0xFFFFFE00U;
    if (!root_base) return false;
    uint32_t ri  = (va >> 25) & 0x7FU;
    uint32_t pi  = (va >> 18) & 0x7FU;
    uint32_t pgi = page_8k ? ((va >> 13) & 0x1FU) : ((va >> 12) & 0x3FU);
    uint32_t rd  = m68k_phys_read32(&g_cpu, root_base + ri * 4U);
    if ((rd & 3U) < 2U) return false;
    bool wp = (rd & 0x04U) != 0U;
    uint32_t pd  = m68k_phys_read32(&g_cpu, (rd & 0xFFFFFE00U) + pi * 4U);
    if ((pd & 3U) < 2U) return false;
    if (pd & 0x04U) wp = true;
    uint32_t pg_base = pd & (page_8k ? 0xFFFFFF80U : 0xFFFFFF00U);
    uint32_t pte_addr = pg_base + pgi * 4U;
    uint32_t pte = m68k_phys_read32(&g_cpu, pte_addr);
    uint32_t udt = pte & 3U;
    if (udt == 0U || udt == 2U) return false;
    if (((pte & (1U << 7)) != 0U) && !is_super) return false;
    if (is_write && (wp || ((pte & (1U << 2)) != 0U))) return false;
    uint32_t new_pte = pte | (1U << 3) | (is_write ? (1U << 4) : 0U);
    if (new_pte != pte) m68k_phys_write32(&g_cpu, pte_addr, new_pte);
    uint32_t pa_page = pte & 0xFFFFF000U;
    bool ro = false;
    uint8_t *hp = g_cpu.host.phys_to_host
        ? g_cpu.host.phys_to_host(g_cpu.host.ctx, pa_page, 4096U, &ro) : NULL;
    if (!hp || (is_write && ro)) return false;
    *out_pa = pa_page | off;
    *out_hp = hp + off;
    return true;
}

static void pv_mmio_write(void *ctx, uint32_t paddr, int size, uint32_t val) {
    pv_state_t *s = (pv_state_t *)ctx;
    uint32_t page = paddr & 0xFFFFF000U;
    uint32_t off  = paddr & 0xFFFU;

    if (page == 0x00DFF000U) {
        amiga_chipset_hle_custom_write(&g_chipset, off, size, val);
        return;
    }
    if (page == 0x00BFD000U) {
        amiga_chipset_hle_cia_write(&g_chipset, 1, off, size, val);
        return;
    }
    if (page == 0x00BFE000U) {
        amiga_chipset_hle_cia_write(&g_chipset, 0, off, size, val);
        return;
    }
    if (page == 0x00DC0000U) {
        amiga_chipset_hle_rtc_write(&g_chipset, off, size, val);
        return;
    }
    if (page == PV_CHIPSET_BASE) {
        amiga_chipset_hle_pv_write(&g_chipset, off, val);
        return;
    }
    (void)size;

    if (page == PV_SYS_BASE) {
        if (off == PV_SYS_ARG0) s->sys_arg0 = val;
        else if (off == PV_SYS_ARG1) s->sys_arg1 = val;
        else if (off == PV_SYS_CMD) {
            if (val == 1) { s->explicit_poweroff = true; g_cpu.halted = true; acpi_poweroff(); }
            else if (val == 2) { acpi_reboot(); }
            else if (val == 3) { /* copy kmod info string into guest RAM addr sys_arg1 */
                const uk_kmod_info_t *ki = kmod_get((int)s->sys_arg0);
                if (ki && s->sys_arg1 < s->ram_size - 128) {
                    char *dst = (char *)(s->ram + s->sys_arg1);
                    ksnprintf(dst, 128, "%s|%u|%s", ki->name, ki->active ? 1U : 0U, ki->desc);
                    s->sys_res = 0;
                } else s->sys_res = 1;
            } else if (val == 4) { /* unload kmod by name at sys_arg0 */
                if (s->sys_arg0 < s->ram_size - 32) {
                    s->sys_res = (uint32_t)kmod_unload((const char *)(s->ram + s->sys_arg0));
                }
            } else if (val == 5) { /* cpu_info: copy JIT accelerator stats to guest RAM sys_arg0 */
                if ((uint64_t)s->sys_arg0 + 128ULL <= (uint64_t)s->ram_size) {
                    m68k_jit_stats_t js;
                    m68060_jit_get_stats(&g_cpu, &js);
                    char *dst = (char *)(s->ram + s->sys_arg0);
                    ksnprintf(dst, 128, "x86_64-JIT %s | blocks=%lu hits=%lu jit_insns=%lu interp=%lu flushes=%lu",
                              js.active ? "ON" : "OFF",
                              (unsigned long)js.blocks_compiled,
                              (unsigned long)js.jit_hits,
                              (unsigned long)js.jit_insns,
                              (unsigned long)js.interp_insns,
                              (unsigned long)js.flushes);
                    s->sys_res = 0;
                } else {
                    s->sys_res = 1;
                }
            }
        }
    } else if (page == PV_SER_BASE) {
        if (off == PV_SER_TX) serial_putc((char)(val & 0xFF));
    } else if (page == PV_FB_BASE) {
        switch (off) {
            case PV_FB_X:    s->fb_x = val; break;
            case PV_FB_Y:    s->fb_y = val; break;
            case PV_FB_W:    s->fb_w = val; break;
            case PV_FB_H:    s->fb_h = val; break;
            case PV_FB_FG:   s->fb_fg = val; break;
            case PV_FB_BG:   s->fb_bg = val; break;
            case PV_FB_DATA:         s->fb_data = val; break;
            case PV_FB_STRIDE:       s->fb_stride = val; break;
            case PV_FB_LOGICAL_W:    s->fb_logical_w = val; break;
            case PV_FB_LOGICAL_H:    s->fb_logical_h = val; break;
            case PV_FB_DEPTH:        s->fb_depth = val; break;
            case PV_FB_MODE_FLAGS:   s->fb_mode_flags = val; break;
            case PV_FB_BORDER_COLOR: s->fb_border_color = val; break;
            case PV_FB_OVERSCAN_XY:  s->fb_oscan_xy = val; break;
            case PV_FB_SRC_PA:       s->fb_src_pa = val; break;
            case PV_FB_SRC_STRIDE:   s->fb_src_stride = val; break;
            case PV_FB_DST_PA:       s->fb_dst_pa = val; break;
            case PV_FB_DST_STRIDE:   s->fb_dst_stride = val; break;
            case PV_FB_OP_PARAM:     s->fb_op_param = val; break;
            case PV_FB_MASK_PA:      s->fb_mask_pa = val; break;
            case PV_FB_MASK_BPR:     s->fb_mask_bpr = val; break;
            case PV_FB_CMD:
                if (val == 1) fb_clear(s->fb_bg);
                else if (val == 2) fb_fill_rect(s->fb_x, s->fb_y, s->fb_w, s->fb_h, s->fb_fg);
                else if (val == 3) fb_draw_char(s->fb_x, s->fb_y, (char)(s->fb_data & 0xFF), s->fb_fg, s->fb_bg);
                else if (val == 4 && s->fb_w > 0 && s->fb_h > 0 && s->fb_data < s->ram_size) {
                    uint32_t stride = s->fb_stride ? s->fb_stride : s->fb_w;
                    uint64_t end = (uint64_t)s->fb_data +
                                   (uint64_t)(s->fb_h - 1U) * (uint64_t)stride * 4ULL +
                                   (uint64_t)s->fb_w * 4ULL;
                    if (end <= (uint64_t)s->ram_size) {
                        fb_blit_rgb32_be(s->fb_x, s->fb_y, s->fb_w, s->fb_h,
                                         s->ram + s->fb_data, stride);
                    }
                } else if (val == 5) {
                    fb_console_set_colors(s->fb_fg ? s->fb_fg : 0xFFFFFFFFU,
                                          s->fb_bg ? s->fb_bg : 0xFF0055AAU);
                    fb_console_putc((char)(s->fb_data & 0xFF));
                } else if (val == 6) {
                    fb_set_emulated_mode(s->fb_logical_w, s->fb_logical_h, s->fb_depth,
                                         s->fb_mode_flags, s->fb_border_color,
                                         (int16_t)(s->fb_oscan_xy & 0xFFFFU),
                                         (int16_t)(s->fb_oscan_xy >> 16));
                } else if (val == 7 && s->fb_w > 0 && s->fb_h > 0 && s->fb_data < s->ram_size) {
                    uint32_t stride = s->fb_stride ? s->fb_stride : s->fb_w;
                    uint64_t end = (uint64_t)s->fb_data +
                                   (uint64_t)(s->fb_h - 1U) * (uint64_t)stride * 4ULL +
                                   (uint64_t)s->fb_w * 4ULL;
                    if (end <= (uint64_t)s->ram_size) {
                        fb_blit_scaled_be(s->ram + s->fb_data, s->fb_w, s->fb_h, stride);
                    }
                } else if (val == 8) {
                    pv_fb_accel_fill(s);
                } else if (val == 9) {
                    pv_fb_accel_blit(s);
                } else if (val == 10) {
                    pv_fb_accel_mask_blit(s);
                } else if (val == 11) {
                    if ((uint64_t)s->fb_data + 64ULL <= (uint64_t)s->ram_size) {
                        const gpu_hw_info_t *gi = gpu_hw_get_info();
                        char *dst = (char *)(s->ram + s->fb_data);
                        if (gi && gi->chip_name[0]) {
                            ksnprintf(dst, 64, "%s [%s]", gi->chip_name,
                                      gi->active_driver[0] ? gi->active_driver : "gop");
                        } else {
                            ksnprintf(dst, 64, "UEFI GOP Linear Framebuffer");
                        }
                    }
                } else if (val == 12) {
                    fb_wait_vblank();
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
                if (val == 7) { /* poll_hotplug */
                    xhci_poll_hotplug();
                    s->blk_status = 0;
                    break;
                }
                uk_blk_dev_t *d = uk_blk_get((int)s->blk_sel);
                if (!d) { s->blk_status = 1; break; }
                uint64_t lba = ((uint64_t)s->blk_lba_hi << 32) | s->blk_lba_lo;
                uint32_t bytes = s->blk_nsec * d->sector_size;
                if (val == 1) {
                    if (!d->present) { s->blk_status = 3; break; }
                    if (s->blk_buf_pa + bytes <= s->ram_size) {
                        s->blk_status = (uint32_t)pv_blk_cached_read(s, d, s->blk_sel, lba, s->blk_nsec, s->ram + s->blk_buf_pa);
                        if (s->blk_status == 0 && bytes > 0 && g_cpu.jit) {
                            uint32_t pg0 = s->blk_buf_pa >> 12;
                            uint32_t pg1 = (s->blk_buf_pa + bytes - 1U) >> 12;
                            for (uint32_t pg = pg0; pg <= pg1; pg++) {
                                if (m68060_jit_page_has_code(&g_cpu, pg << 12)) {
                                    m68060_jit_on_write(&g_cpu, pg << 12, 4096U);
                                }
                            }
                        }
                    } else s->blk_status = 2;
                } else if (val == 2) {
                    if (!d->present) { s->blk_status = 3; break; }
                    if (d->read_only) { s->blk_status = 4; break; }
                    if (s->blk_buf_pa + bytes <= s->ram_size) {
                        uint32_t rc = (uint32_t)d->write(d, lba, s->blk_nsec, s->ram + s->blk_buf_pa);
                        s->blk_status = rc;
                        if (rc == 0 && d->sector_size == 512U) {
                            pv_blk_cache_update(s, s->blk_sel, lba, s->blk_nsec, s->ram + s->blk_buf_pa);
                        } else {
                            pv_blk_cache_invalidate(s, s->blk_sel, lba, s->blk_nsec);
                        }
                    } else s->blk_status = 2;
                } else if (val == 3) {
                    s->blk_status = (uint32_t)(d->flush ? d->flush(d) : 0);
                } else if (val == 4 && s->blk_buf_pa + 32 <= s->ram_size) {
                    kstrncpy((char *)(s->ram + s->blk_buf_pa), d->name, 32);
                    s->blk_status = 0;
                } else if (val == 5 && s->blk_buf_pa + 40 <= s->ram_size) {
                    kstrncpy((char *)(s->ram + s->blk_buf_pa), d->model, 40);
                    s->blk_status = 0;
                } else if (val == 6) { /* safe eject: flush + purge cache + SCSI eject */
                    if (d->flush && !d->read_only) (void)d->flush(d);
                    pv_blk_cache_invalidate_dev(s, s->blk_sel);
                    if (d->eject) {
                        s->blk_status = (uint32_t)d->eject(d);
                    } else {
                        if (d->removable) d->present = false;
                        uk_blk_notify_change();
                        s->blk_status = 0;
                    }
                }
                break;
            }
        }
    } else if (page == PV_AUDIO_BASE) {
        const uk_audio_ops_t *a = uk_audio_get();
        if (off == PV_AUD_RATE) s->aud_rate = val;
        else if (off == PV_AUD_FMT) s->aud_fmt = val;
        else if (off == PV_AUD_BUF_PA) s->aud_buf_pa = val;
        else if (off == PV_AUD_LEN) s->aud_len = val;
        else if (off == PV_AUD_CMD) {
            if (!a) { s->aud_status = 1; return; }
            if (val == 1) { s->paula_aud_open = false; s->aud_status = (uint32_t)a->open(s->aud_rate, (uint8_t)(s->aud_fmt >> 8), (uint8_t)s->aud_fmt); }
            else if (val == 2 && s->aud_buf_pa + s->aud_len <= s->ram_size)
                s->aud_status = (uint32_t)a->write_pcm(s->ram + s->aud_buf_pa, s->aud_len);
            else if (val == 3) { s->paula_aud_open = false; a->close(); s->aud_status = 0; }
            else if (val == 4) { s->paula_aud_open = false; if (a->stop) a->stop(); s->aud_status = 0; }
        }
    } else if (page == PV_PRN_BASE) {
        const uk_printer_ops_t *p = uk_printer_get();
        static uint8_t s_prn_dma[4096];
        if (off == PV_PRN_DATA && p) {
            uint8_t b = (uint8_t)(val & 0xFF);
            p->write_bytes(&b, 1);
        } else if (off == PV_PRN_BUF_PA) {
            s->prn_buf_pa = val;
        } else if (off == PV_PRN_LEN) {
            s->prn_len = val;
        } else if (off == PV_PRN_CMD) {
            if (!p) { s->prn_res = 1; return; }
            bool sup = (g_cpu.sr & 0x2000U) != 0U;
            if (val == 1) {
                uint32_t rem = (s->prn_len > 65536U) ? 65536U : s->prn_len;
                uint32_t va = s->prn_buf_pa;
                uint32_t done = 0U;
                int ok = 1;
                while (done < rem) {
                    uint32_t ch = rem - done;
                    if (ch > sizeof(s_prn_dma)) ch = sizeof(s_prn_dma);
                    uint32_t copied = 0U;
                    while (copied < ch) {
                        uint32_t pgoff = (va + copied) & 0xFFFU;
                        uint32_t seg = ch - copied;
                        if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                        uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                        if (m68060_translate(&g_cpu, va + copied, false, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                            kmemcpy(s_prn_dma + copied, hp, seg);
                        } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                            kmemcpy(s_prn_dma + copied, s->ram + va + copied, seg);
                        } else {
                            ok = 0; break;
                        }
                        copied += seg;
                    }
                    if (!ok) break;
                    int rc = p->write_bytes(s_prn_dma, ch);
                    if (rc < 0) { ok = 0; break; }
                    done += ch;
                    va += ch;
                }
                s->prn_res = ok ? done : 0xFFFFFFFFU;
            } else if (val == 2) {
                s->prn_res = (uint32_t)(p->reset ? p->reset() : 0);
            } else if (val == 3) {
                s->prn_res = (uint32_t)(p->flush_job ? p->flush_job() : 0);
            } else if (val == 4 || val == 5) {
                uint32_t lim = (val == 4) ? 512U : 4096U;
                uint32_t maxb = (s->prn_len > lim) ? lim : s->prn_len;
                int rc = 0;
                if (maxb == 0U) { s->prn_res = 0U; }
                else if (val == 4) {
                    rc = p->get_device_info ? p->get_device_info((char *)s_prn_dma, maxb) : 0;
                } else {
                    rc = p->read_bytes ? p->read_bytes(s_prn_dma, maxb) : 0;
                }
                if (rc > 0) {
                    uint32_t va = s->prn_buf_pa;
                    uint32_t to_copy = ((uint32_t)rc > maxb) ? maxb : (uint32_t)rc;
                    uint32_t copied = 0U;
                    int ok = 1;
                    while (copied < to_copy) {
                        uint32_t pgoff = (va + copied) & 0xFFFU;
                        uint32_t seg = to_copy - copied;
                        if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                        uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                        if (m68060_translate(&g_cpu, va + copied, true, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                            kmemcpy(hp, s_prn_dma + copied, seg);
                            if (g_cpu.jit && m68060_jit_page_has_code(&g_cpu, pa & ~0xFFFU)) {
                                m68060_jit_on_write(&g_cpu, pa & ~0xFFFU, 4096U);
                            }
                        } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                            kmemcpy(s->ram + va + copied, s_prn_dma + copied, seg);
                        } else {
                            ok = 0; break;
                        }
                        copied += seg;
                    }
                    s->prn_res = ok ? to_copy : 0U;
                } else {
                    s->prn_res = (rc == 0) ? 0U : 0xFFFFFFFFU;
                }
            } else {
                s->prn_res = 1;
            }
        }
    } else if (page == PV_TIMER_BASE) {
        if (off == PV_TMR_PERIOD_MS) { s->tmr_period_ms = val; s->tmr_last_ms = timer_ms(); }
    } else if (page == PV_NET_BASE) {
        const uk_net_ops_t *net = uk_net_get();
        if (off == PV_NET_TX_PA)  s->net_tx_pa = val;
        else if (off == PV_NET_TX_LEN) s->net_tx_len = val;
        else if (off == PV_NET_RX_PA)  s->net_rx_pa = val;
        else if (off == PV_NET_RX_MAX) s->net_rx_max = val;
        else if (off == PV_NET_TX_CMD && val == 1) {
            if (!net || !net->send || s->net_tx_len == 0 || s->net_tx_len > 1518U ||
                (uint64_t)s->net_tx_pa + s->net_tx_len > s->ram_size) {
                s->net_res = 1;
            } else {
                s->net_res = (uint32_t)(net->send(s->ram + s->net_tx_pa, s->net_tx_len) == 0 ? 0 : 2);
            }
        } else if (off == PV_NET_RX_CMD && val == 1) {
            s->net_rx_len = 0;
            if (!net || !net->recv || s->net_rx_max == 0 ||
                (uint64_t)s->net_rx_pa + s->net_rx_max > s->ram_size) {
                s->net_res = 1;
            } else {
                uint32_t maxb = (s->net_rx_max > 1518U) ? 1518U : s->net_rx_max;
                int got = net->recv(s->ram + s->net_rx_pa, maxb);
                if (got > 0) {
                    s->net_rx_len = (uint32_t)got;
                    s->net_res = 0;
                    if (g_cpu.jit) {
                        uint32_t pg0 = s->net_rx_pa >> 12;
                        uint32_t pg1 = (s->net_rx_pa + (uint32_t)got - 1U) >> 12;
                        for (uint32_t pg = pg0; pg <= pg1; pg++) {
                            if (m68060_jit_page_has_code(&g_cpu, pg << 12)) {
                                m68060_jit_on_write(&g_cpu, pg << 12, 4096U);
                            }
                        }
                    }
                } else {
                    s->net_res = (got < 0) ? 2 : 0;
                }
            }
        }
    } else if (page == PV_MIDI_BASE) {
        const uk_midi_ops_t *m = uk_midi_get();
        if (off == PV_MIDI_TX_PKT) {
            if (m && m->send_packet) {
                s->midi_res = (uint32_t)(m->send_packet(val) == 0 ? 0 : 1);
            } else s->midi_res = 1;
        } else if (off == PV_MIDI_ARG0) {
            s->midi_arg0 = val;
        } else if (off == PV_MIDI_BUF_PA) {
            s->midi_buf_pa = val;
        } else if (off == PV_MIDI_LEN) {
            s->midi_len = val;
        } else if (off == PV_MIDI_CMD) {
            if (!m) { s->midi_res = 1; return; }
            if (val == 1) { /* RESET */
                s->midi_res = (uint32_t)(m->reset ? m->reset() : 0);
            } else if (val == 2) { /* FLUSH_RX */
                uint32_t tmp = 0;
                while (m->recv_packet && m->recv_packet(&tmp) == 1) {}
                s->midi_res = 0;
            } else if (val == 3) { /* SET_THRU */
                if (m->set_thru) m->set_thru(s->midi_arg0 != 0);
                s->midi_res = 0;
            } else if (val == 4) { /* GET_DEV_INFO */
                uint32_t maxb = (s->midi_len > 256U) ? 256U : s->midi_len;
                if (maxb == 0 || (uint64_t)s->midi_buf_pa + maxb > s->ram_size) s->midi_res = 0;
                else if (m->get_device_info) {
                    int rc = m->get_device_info((char *)(s->ram + s->midi_buf_pa), maxb);
                    s->midi_res = (rc > 0) ? (uint32_t)rc : 0U;
                } else s->midi_res = 0;
            } else if (val == 5) { /* INJECT_RX_PKT */
                s->midi_res = (uint32_t)((m->inject_rx && m->inject_rx(s->midi_arg0) == 0) ? 0 : 1);
            } else if (val == 6) { /* SET_LOOPBACK */
                if (m->set_loopback) m->set_loopback(s->midi_arg0 != 0);
                s->midi_res = 0;
            } else if (val == 7) { /* READ_TX_CAPTURE */
                uint32_t maxp = s->midi_len / 4U;
                if (maxp > 256U) maxp = 256U;
                if (maxp == 0 || (uint64_t)s->midi_buf_pa + (uint64_t)maxp * 4ULL > s->ram_size) s->midi_res = 0;
                else if (m->read_tx_capture) {
                    uint32_t *dst = (uint32_t *)(s->ram + s->midi_buf_pa);
                    uint32_t got = m->read_tx_capture(dst, maxp);
                    /* Store big-endian for 68060 guest */
                    for (uint32_t i = 0; i < got; i++) {
                        uint32_t p = dst[i];
                        uint8_t *b = (uint8_t *)&dst[i];
                        b[0] = (uint8_t)((p >> 24) & 0xFFU);
                        b[1] = (uint8_t)((p >> 16) & 0xFFU);
                        b[2] = (uint8_t)((p >> 8) & 0xFFU);
                        b[3] = (uint8_t)(p & 0xFFU);
                    }
                    s->midi_res = got;
                } else s->midi_res = 0;
            } else {
                s->midi_res = 1;
            }
        }
    } else if (page == PV_SCAN_BASE) {
        const uk_scanner_ops_t *sc = uk_scanner_get();
        if (off == PV_SCAN_ARG0)        s->scan_arg0 = val;
        else if (off == PV_SCAN_BUF_PA) s->scan_buf_pa = val;
        else if (off == PV_SCAN_LEN)    s->scan_len = val;
        else if (off == PV_SCAN_CMD) {
            if (!sc) { s->scan_res = 0xFFFFFFFFU; return; }
            if (val == 1U) { /* RESET */
                s->scan_res = (uint32_t)(sc->reset ? sc->reset() : 0);
            } else if (val == 2U) { /* GET_INFO */
                uint32_t maxb = (s->scan_len > 256U) ? 256U : s->scan_len;
                if (maxb == 0U || (uint64_t)s->scan_buf_pa + maxb > s->ram_size) s->scan_res = 0U;
                else if (sc->get_info) {
                    int rc = sc->get_info((char *)(s->ram + s->scan_buf_pa), maxb);
                    s->scan_res = (rc > 0) ? (uint32_t)rc : 0U;
                } else s->scan_res = 0U;
            } else if (val == 3U) { /* XFER_OUT */
                if (s->scan_len == 0U || (uint64_t)s->scan_buf_pa + s->scan_len > s->ram_size) s->scan_res = 0U;
                else if (sc->xfer_out) {
                    int rc = sc->xfer_out(s->ram + s->scan_buf_pa, s->scan_len, s->scan_arg0);
                    s->scan_res = (rc >= 0) ? (uint32_t)rc : 0xFFFFFFFFU;
                } else s->scan_res = 0xFFFFFFFFU;
            } else if (val == 4U) { /* XFER_IN */
                if (s->scan_len == 0U || (uint64_t)s->scan_buf_pa + s->scan_len > s->ram_size) s->scan_res = 0U;
                else if (sc->xfer_in) {
                    int rc = sc->xfer_in(s->ram + s->scan_buf_pa, s->scan_len, s->scan_arg0);
                    if (rc > 0 && g_cpu.jit) {
                        uint32_t pg0 = s->scan_buf_pa >> 12;
                        uint32_t pg1 = (s->scan_buf_pa + (uint32_t)rc - 1U) >> 12;
                        for (uint32_t pg = pg0; pg <= pg1; pg++) {
                            if (m68060_jit_page_has_code(&g_cpu, pg << 12)) {
                                m68060_jit_on_write(&g_cpu, pg << 12, 4096U);
                            }
                        }
                    }
                    s->scan_res = (rc >= 0) ? (uint32_t)rc : 0xFFFFFFFFU;
                } else s->scan_res = 0xFFFFFFFFU;
            } else {
                s->scan_res = 0xFFFFFFFFU;
            }
        }
    } else if (page == PV_HMEM_BASE) {
        pv_hmem_mmio_write(&g_hmem, off, val);
    } else if (page == PV_X64_BASE) {
        const uk_x64_ops_t *x64 = uk_x64_get();
        if (off == PV_X64_ARG0)        s->x64_arg0 = val;
        else if (off == PV_X64_ARG1)   s->x64_arg1 = val;
        else if (off == PV_X64_BUF_PA) s->x64_buf_pa = val;
        else if (off == PV_X64_LEN)    s->x64_len = val;
        else if (off == PV_X64_CMD) {
            if (!x64) { s->x64_res = 0xFFFFFFFFU; return; }
            int idx = (int)s->x64_arg0;
            uint32_t req_len = s->x64_len & 0xFFFFU;
            uint32_t max_len = (s->x64_len >> 16) & 0xFFFFU;
            if (max_len == 0U) max_len = req_len;
            if (val == 1U) { /* GET_INFO */
                if (max_len == 0U || (uint64_t)s->x64_buf_pa + max_len > s->ram_size) s->x64_res = 0xFFFFFFFFU;
                else {
                    int rc = x64->get_info ? x64->get_info(idx, (char *)(s->ram + s->x64_buf_pa), max_len) : -1;
                    s->x64_res = (rc >= 0) ? (uint32_t)rc : 0xFFFFFFFFU;
                }
            } else if (val == 2U) { /* SET_AUTH */
                int rc = x64->set_auth ? x64->set_auth(idx, (s->x64_arg1 & 1U) != 0) : -1;
                s->x64_res = (rc >= 0) ? 0U : 0xFFFFFFFFU;
            } else if (val == 3U) { /* SET_CAPS */
                int rc = x64->set_caps ? x64->set_caps(idx, s->x64_arg1) : -1;
                s->x64_res = (rc >= 0) ? 0U : 0xFFFFFFFFU;
            } else if (val == 4U) { /* SET_SUSPEND */
                int rc = x64->set_suspend ? x64->set_suspend(idx, (s->x64_arg1 & 1U) != 0) : -1;
                s->x64_res = (rc >= 0) ? 0U : 0xFFFFFFFFU;
            } else if (val == 5U || val == 6U) { /* SEND_MSG / AREXX_CMD */
                if (max_len == 0U || (uint64_t)s->x64_buf_pa + max_len > s->ram_size) s->x64_res = 0xFFFFFFFFU;
                else {
                    char *buf = (char *)(s->ram + s->x64_buf_pa);
                    int rc = (val == 5U)
                        ? (x64->send_msg ? x64->send_msg(idx, s->x64_arg1, buf, req_len, max_len) : -1)
                        : (x64->arexx_cmd ? x64->arexx_cmd(idx, buf, req_len, max_len) : -1);
                    if (rc > 0 && g_cpu.jit) {
                        uint32_t pg0 = s->x64_buf_pa >> 12;
                        uint32_t pg1 = (s->x64_buf_pa + (uint32_t)rc - 1U) >> 12;
                        for (uint32_t pg = pg0; pg <= pg1; pg++) {
                            if (m68060_jit_page_has_code(&g_cpu, pg << 12)) {
                                m68060_jit_on_write(&g_cpu, pg << 12, 4096U);
                            }
                        }
                    }
                    s->x64_res = (uint32_t)rc;
                }
            } else {
                s->x64_res = 0xFFFFFFFFU;
            }
        }
    } else if (page == PV_CPUCTL_BASE) {
        switch (off) {
            case PV_CPUCTL_PROFILE:   m68060_set_compat_profile(&g_cpu, val); break;
            case PV_CPUCTL_COMPAT:
                g_cpu.compat_flags = val;
                m68060_atc_flush_all(&g_cpu);
                m68060_jit_flush(&g_cpu);
                break;
            case PV_CPUCTL_FPU_MODE:
                g_cpu.fpu_mode = val;
                m68060_jit_flush(&g_cpu);
                break;
            case PV_CPUCTL_MMU_FLAGS:
                g_cpu.mmu_ctl_flags = val;
                m68060_atc_flush_all(&g_cpu);
                m68060_jit_flush(&g_cpu);
                break;
            case PV_CPUCTL_CACR:
                g_cpu.cacr = val;
                m68060_jit_flush(&g_cpu);
                break;
            case PV_CPUCTL_PCR:       g_cpu.pcr = val; break;
            case PV_CPUCTL_JIT:       m68060_jit_set_enabled(&g_cpu, val != 0U); break;
            case PV_CPUCTL_FPCR:      g_cpu.fpcr = val; break;
            case PV_CPUCTL_FPSR:      g_cpu.fpsr = val; break;
            case PV_CPUCTL_ENF_HITS:
                if (val == 0U) {
                    g_cpu.enforcer_hits = 0U;
                    g_cpu.enforcer_last_pc = 0U;
                    g_cpu.enforcer_last_va = 0U;
                }
                break;
            case PV_CPUCTL_FLUSH:
                if (val & 1U) m68060_atc_flush_all(&g_cpu);
                if (val & 2U) m68060_jit_flush(&g_cpu);
                break;
            case PV_CPUCTL_INV_PAGE:
                m68060_jit_invalidate_page(&g_cpu, val);
                break;
            default: break;
        }
    } else if (page == PV_USBSER_BASE) {
        const uk_usb_serial_ops_t *us = uk_usb_serial_get();
        static uint8_t s_us_dma[4096];
        switch (off) {
            case PV_USBSER_UNIT:   s->usbser_unit = val & 3U; break;
            case PV_USBSER_BAUD:   s->usbser_baud = val; break;
            case PV_USBSER_LINE:   s->usbser_line = val; break;
            case PV_USBSER_BUF_PA: s->usbser_buf_pa = val; break;
            case PV_USBSER_LEN:    s->usbser_len = val; break;
            case PV_USBSER_ARG0:   s->usbser_arg0 = val; break;
            case PV_USBSER_CMD: {
                if (!us) { s->usbser_res = 0xFFFFFFFFU; break; }
                uint32_t u = s->usbser_unit & 3U;
                uint32_t len = (s->usbser_len > 16384U) ? 16384U : s->usbser_len;
                bool sup = (g_cpu.sr & 0x2000U) != 0U;
                if (val == 1U) { /* WRITE_BUF */
                    uint32_t va = s->usbser_buf_pa, done = 0U;
                    int ok = 1;
                    while (done < len) {
                        uint32_t ch = len - done;
                        if (ch > sizeof(s_us_dma)) ch = sizeof(s_us_dma);
                        uint32_t copied = 0U;
                        while (copied < ch) {
                            uint32_t pgoff = (va + copied) & 0xFFFU;
                            uint32_t seg = ch - copied;
                            if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                            uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                            if (m68060_translate(&g_cpu, va + copied, false, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                                kmemcpy(s_us_dma + copied, hp, seg);
                            } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                                kmemcpy(s_us_dma + copied, s->ram + va + copied, seg);
                            } else { ok = 0; break; }
                            copied += seg;
                        }
                        if (!ok) break;
                        int rc = us->write_bytes ? us->write_bytes(u, s_us_dma, ch) : -1;
                        if (rc < 0) { ok = 0; break; }
                        done += ch; va += ch;
                    }
                    s->usbser_res = ok ? done : 0xFFFFFFFFU;
                } else if (val == 2U || val == 7U || val == 9U) { /* READ_BUF / GET_INFO / READ_TX_CAP */
                    uint32_t maxb = (val == 7U && len > 256U) ? 256U : (len > sizeof(s_us_dma) ? (uint32_t)sizeof(s_us_dma) : len);
                    int rc = 0;
                    if (maxb > 0U) {
                        if (val == 2U) rc = us->read_bytes ? us->read_bytes(u, s_us_dma, maxb) : 0;
                        else if (val == 7U) rc = us->get_device_info ? us->get_device_info(u, (char *)s_us_dma, maxb) : 0;
                        else rc = us->read_tx_capture ? (int)us->read_tx_capture(u, s_us_dma, maxb) : 0;
                    }
                    if (rc > 0) {
                        uint32_t va = s->usbser_buf_pa;
                        uint32_t to_copy = ((uint32_t)rc > maxb) ? maxb : (uint32_t)rc;
                        uint32_t copied = 0U; int ok = 1;
                        while (copied < to_copy) {
                            uint32_t pgoff = (va + copied) & 0xFFFU;
                            uint32_t seg = to_copy - copied;
                            if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                            uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                            if (m68060_translate(&g_cpu, va + copied, true, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                                kmemcpy(hp, s_us_dma + copied, seg);
                                if (g_cpu.jit && m68060_jit_page_has_code(&g_cpu, pa & ~0xFFFU)) {
                                    m68060_jit_on_write(&g_cpu, pa & ~0xFFFU, 4096U);
                                }
                            } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                                kmemcpy(s->ram + va + copied, s_us_dma + copied, seg);
                            } else { ok = 0; break; }
                            copied += seg;
                        }
                        s->usbser_res = ok ? to_copy : 0U;
                    } else {
                        s->usbser_res = (rc == 0) ? 0U : 0xFFFFFFFFU;
                    }
                } else if (val == 3U) { /* SET_LINE */
                    uint8_t bits  = (uint8_t)(s->usbser_line & 0xFFU);
                    uint8_t par   = (uint8_t)((s->usbser_line >> 8) & 0xFFU);
                    uint8_t stop  = (uint8_t)((s->usbser_line >> 16) & 0xFFU);
                    uint8_t modem = (uint8_t)((s->usbser_line >> 24) & 0xFFU);
                    int rc = us->set_line_coding ? us->set_line_coding(u, s->usbser_baud, bits, par, stop, modem) : -1;
                    s->usbser_res = (rc == 0) ? 0U : 0xFFFFFFFFU;
                } else if (val == 4U) { /* RESET */
                    s->usbser_res = (us->reset && us->reset(u) == 0) ? 0U : 0xFFFFFFFFU;
                } else if (val == 5U) { /* FLUSH */
                    s->usbser_res = (us->flush && us->flush(u) == 0) ? 0U : 0xFFFFFFFFU;
                } else if (val == 6U) { /* BREAK */
                    s->usbser_res = (us->send_break && us->send_break(u, s->usbser_arg0 ? s->usbser_arg0 : 250U) == 0) ? 0U : 0xFFFFFFFFU;
                } else if (val == 8U) { /* SET_LOOPBACK */
                    if (us->set_loopback) us->set_loopback(u, (s->usbser_arg0 & 1U) != 0U);
                    s->usbser_res = 0U;
                } else if (val == 10U) { /* POLL */
                    if (us->poll) us->poll();
                    s->usbser_res = 0U;
                } else {
                    s->usbser_res = 0xFFFFFFFFU;
                }
                break;
            }
            default: break;
        }
    } else if (page == PV_WIFI_BASE) {
        switch (off) {
            case PV_WIFI_ARG0:    s->wifi_arg0 = val; break;
            case PV_WIFI_BUF_PA:  s->wifi_buf_pa = val; break;
            case PV_WIFI_BUF_LEN: s->wifi_buf_len = val; break;
            case PV_WIFI_CMD: {
                bool sup = (g_cpu.sr & 0x2000U) != 0U;
                uint32_t va = s->wifi_buf_pa;
                uint32_t len = s->wifi_buf_len;
                int32_t res = WIFI_ERR_BAD_ARG;
                if (val == 1U) { /* GET_STATUS -> key=value text */
                    wifi_status_t st;
                    wifi_get_status((int)s->wifi_arg0, &st);
                    char out[512];
                    out[0] = '\0';
                    ksnprintf(out, sizeof(out),
                        "dev_count=%d\ndev_idx=%d\nbus=%d\nstate=%d\npresent=%d\n"
                        "fw_loaded=%d\nrfkill=%d\nradio=%d\nconnected=%d\n"
                        "fw_size=%u\nfw_tlvs=%u\nchannel=%u\nrssi=%d\nqual=%u\n"
                        "proto=%d\npairwise=%d\ngroup=%d\nap_count=%d\nlast_err=%d\n"
                        "name=%s\nhwid=%s\nfw_name=%s\nssid=%s\n"
                        "bssid=%02X:%02X:%02X:%02X:%02X:%02X\nmsg=%s\n",
                        st.dev_count, st.dev_idx, (int)st.bus, (int)st.state, st.present ? 1 : 0,
                        st.fw_loaded ? 1 : 0, st.rfkill_hw ? 1 : 0, st.hw_radio_ready ? 1 : 0, st.connected ? 1 : 0,
                        (unsigned)st.fw_size, (unsigned)st.fw_tlv_count, (unsigned)st.channel, (int)st.rssi_dbm, (unsigned)st.quality_pct,
                        (int)st.active_proto, (int)st.active_pairwise, (int)st.active_group, st.ap_count, st.last_err,
                        st.name, st.hwid, st.fw_name, st.ssid,
                        st.bssid[0], st.bssid[1], st.bssid[2], st.bssid[3], st.bssid[4], st.bssid[5],
                        st.last_msg);
                    int n = (int)kstrlen(out);
                    if ((uint32_t)n >= sizeof(out)) n = (int)sizeof(out) - 1;
                    uint32_t cp = (len > 0U && (uint32_t)n + 1U > len) ? (len - 1U) : (uint32_t)n;
                    uint32_t copied = 0U; int ok = (len > 0U) ? 1 : 0;
                    while (ok && copied < cp + 1U) {
                        uint32_t pgoff = (va + copied) & 0xFFFU;
                        uint32_t seg = (cp + 1U) - copied;
                        if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                        uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                        if (m68060_translate(&g_cpu, va + copied, true, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                            for (uint32_t i = 0; i < seg; i++) hp[i] = (copied + i < cp) ? (uint8_t)out[copied + i] : 0U;
                        } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                            for (uint32_t i = 0; i < seg; i++) s->ram[va + copied + i] = (copied + i < cp) ? (uint8_t)out[copied + i] : 0U;
                        } else { ok = 0; break; }
                        copied += seg;
                    }
                    res = ok ? (int32_t)cp : WIFI_ERR_BAD_ARG;
                } else if (val == 2U) { /* SCAN */
                    res = (int32_t)wifi_scan_start((int)s->wifi_arg0);
                } else if (val == 3U) { /* GET_AP -> key=value text */
                    const wifi_ap_t *ap = wifi_scan_get((int)s->wifi_arg0);
                    if (!ap) {
                        res = WIFI_ERR_AP_NOT_FOUND;
                    } else {
                        char out[320];
                        out[0] = '\0';
                        ksnprintf(out, sizeof(out),
                            "ssid=%s\nbssid=%02X:%02X:%02X:%02X:%02X:%02X\n"
                            "channel=%u\nrssi=%d\nqual=%u\nhidden=%d\n"
                            "wpa1=%d\nwpa2=%d\nwep=%d\nwpa3=%d\n"
                            "proto=%d\npairwise=%d\ngroup=%d\nsec=%s\n",
                            ap->ssid, ap->bssid[0], ap->bssid[1], ap->bssid[2],
                            ap->bssid[3], ap->bssid[4], ap->bssid[5],
                            (unsigned)ap->channel, (int)ap->rssi_dbm, (unsigned)ap->quality_pct,
                            ap->hidden ? 1 : 0, ap->has_wpa1 ? 1 : 0, ap->has_wpa2 ? 1 : 0,
                            ap->has_wep ? 1 : 0, ap->has_wpa3 ? 1 : 0,
                            (int)ap->best_proto, (int)ap->pairwise, (int)ap->group, ap->sec_label);
                        int n = (int)kstrlen(out);
                        if ((uint32_t)n >= sizeof(out)) n = (int)sizeof(out) - 1;
                        uint32_t cp = (len > 0U && (uint32_t)n + 1U > len) ? (len - 1U) : (uint32_t)n;
                        uint32_t copied = 0U; int ok = (len > 0U) ? 1 : 0;
                        while (ok && copied < cp + 1U) {
                            uint32_t pgoff = (va + copied) & 0xFFFU;
                            uint32_t seg = (cp + 1U) - copied;
                            if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                            uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                            if (m68060_translate(&g_cpu, va + copied, true, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                                for (uint32_t i = 0; i < seg; i++) hp[i] = (copied + i < cp) ? (uint8_t)out[copied + i] : 0U;
                            } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                                for (uint32_t i = 0; i < seg; i++) s->ram[va + copied + i] = (copied + i < cp) ? (uint8_t)out[copied + i] : 0U;
                            } else { ok = 0; break; }
                            copied += seg;
                        }
                        res = ok ? (int32_t)cp : WIFI_ERR_BAD_ARG;
                    }
                } else if (val == 4U) { /* CONNECT: buf = "ssid\npsk\nsec_mode\n" */
                    char req[256];
                    uint32_t want = (len < sizeof(req) - 1U) ? len : (uint32_t)(sizeof(req) - 1U);
                    uint32_t copied = 0U; int ok = 1;
                    while (copied < want) {
                        uint32_t pgoff = (va + copied) & 0xFFFU;
                        uint32_t seg = want - copied;
                        if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                        uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                        if (m68060_translate(&g_cpu, va + copied, false, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                            kmemcpy(req + copied, hp, seg);
                        } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                            kmemcpy(req + copied, s->ram + va + copied, seg);
                        } else { ok = 0; break; }
                        copied += seg;
                    }
                    if (ok) {
                        req[want] = '\0';
                        char ssid[33], psk[65];
                        ssid[0] = '\0'; psk[0] = '\0';
                        int sec = 0;
                        const char *p = req;
                        size_t k = 0;
                        while (*p && *p != '\n' && k + 1U < sizeof(ssid)) ssid[k++] = *p++;
                        ssid[k] = '\0'; if (*p == '\n') p++;
                        k = 0;
                        while (*p && *p != '\n' && k + 1U < sizeof(psk)) psk[k++] = *p++;
                        psk[k] = '\0'; if (*p == '\n') p++;
                        if (*p >= '0' && *p <= '9') sec = (int)(*p - '0');
                        res = (int32_t)wifi_connect((int)s->wifi_arg0, ssid, psk, (wifi_sec_mode_t)sec);
                    }
                } else if (val == 5U) { /* DISCONNECT */
                    res = (int32_t)wifi_disconnect((int)s->wifi_arg0);
                } else if (val == 6U) { /* LOAD_FW (up to 4 MiB) */
                    static uint8_t *s_fw_buf = NULL;
                    static uint32_t s_fw_cap = 0U;
                    if (len >= 16U && len <= 4U * 1024U * 1024U) {
                        if (len > s_fw_cap) {
                            uint8_t *nb = (uint8_t *)kmalloc(len);
                            if (nb) { s_fw_buf = nb; s_fw_cap = len; }
                        }
                        if (s_fw_buf && s_fw_cap >= len) {
                            uint32_t copied = 0U; int ok = 1;
                            while (copied < len) {
                                uint32_t pgoff = (va + copied) & 0xFFFU;
                                uint32_t seg = len - copied;
                                if (seg > 4096U - pgoff) seg = 4096U - pgoff;
                                uint32_t pa = 0U; uint8_t *hp = NULL; bool mmio = false;
                                if (m68060_translate(&g_cpu, va + copied, false, false, sup, &pa, &hp, &mmio) && !mmio && hp) {
                                    kmemcpy(s_fw_buf + copied, hp, seg);
                                } else if ((uint64_t)(va + copied) + seg <= s->ram_size) {
                                    kmemcpy(s_fw_buf + copied, s->ram + va + copied, seg);
                                } else { ok = 0; break; }
                                copied += seg;
                            }
                            if (ok) res = (int32_t)wifi_load_firmware((int)s->wifi_arg0, s_fw_buf, len);
                        }
                    }
                }
                s->wifi_res = (uint32_t)res;
                break;
            }
            default: break;
        }
    } else if (page == PV_MESA_BASE) {
        enum { MESA_COL_BYTES = 1024U * 768U * 4U, MESA_SRC_BYTES = 1024U * 768U * 4U };
        static uint8_t *s_mesa_col = NULL;
        static uint8_t *s_mesa_src = NULL;
        static uint8_t s_mesa_z[512U * 512U * 4U];
        static uint8_t s_mesa_pkt[256U * 1024U];
        if (!s_mesa_col) {
            uint64_t pa = pmm_alloc_pages((MESA_COL_BYTES + 4095U) / 4096U);
            if (pa) s_mesa_col = (uint8_t *)(uintptr_t)pa;
        }
        if (!s_mesa_src) {
            uint64_t pa = pmm_alloc_pages((MESA_SRC_BYTES + 4095U) / 4096U);
            if (pa) s_mesa_src = (uint8_t *)(uintptr_t)pa;
        }
        const mesa_bridge_state_t *ms = mesa_bridge_get_state();
        bool sup = (g_cpu.sr & 0x2000U) != 0U;
        switch (off) {
            case PV_MESA_MODE:
                mesa_bridge_set_config(val, ms->pref_drv, ms->flags);
                break;
            case PV_MESA_PREF_DRV:
                mesa_bridge_set_config(ms->mode, val, ms->flags);
                break;
            case PV_MESA_FLAGS:
                mesa_bridge_set_config(ms->mode, ms->pref_drv, val);
                break;
            case PV_MESA_X11WL_CFG:
                mesa_bridge_set_x11wl_cfg(val);
                break;
            case PV_MESA_BUF_PA:  s->mesa_buf_pa  = val; break;
            case PV_MESA_ZBUF_PA: s->mesa_zbuf_pa = val; break;
            case PV_MESA_PKT_PA:  s->mesa_pkt_pa  = val; break;
            case PV_MESA_PKT_LEN: s->mesa_pkt_len = val; break;
            case PV_MESA_ARG0:    s->mesa_arg0    = val; break;
            case PV_MESA_ARG1:    s->mesa_arg1    = val; break;
            case PV_MESA_ARG2:    s->mesa_arg2    = val; break;
            case PV_MESA_ARG3:    s->mesa_arg3    = val; break;
            case PV_MESA_ARG4:    s->mesa_arg4    = val; break;
            case PV_MESA_ARG5:    s->mesa_arg5    = val; break;
            case PV_MESA_CMD: {
                int rc = -1;
                bool dma_sup = (val & 0x80000000U) ? false : sup;
                val &= 0x7FFFFFFFU;
                /* Non-faulting guest <-> host copy via URP (user syscall) or SRP (kernel) */
                #define MESA_CP_FROM(dst_buf, gva, nbytes, ok_var) do { \
                    uint32_t _d = 0U; (ok_var) = 1; \
                    while (_d < (nbytes)) { \
                        uint32_t _po = ((gva) + _d) & 0xFFFU; \
                        uint32_t _sg = (nbytes) - _d; \
                        if (_sg > 4096U - _po) _sg = 4096U - _po; \
                        uint32_t _pa = 0U; uint8_t *_hp = NULL; \
                        if (mesa_walk_va((gva) + _d, false, dma_sup, &_pa, &_hp) && _hp) { \
                            kmemcpy((dst_buf) + _d, _hp, _sg); \
                        } else if (dma_sup && (uint64_t)((gva) + _d) + _sg <= s->ram_size) { \
                            kmemcpy((dst_buf) + _d, s->ram + (gva) + _d, _sg); \
                        } else { (ok_var) = 0; break; } \
                        _d += _sg; \
                    } \
                } while (0)
                #define MESA_CP_TO(gva, src_buf, nbytes, ok_var) do { \
                    uint32_t _d = 0U; (ok_var) = 1; \
                    while (_d < (nbytes)) { \
                        uint32_t _po = ((gva) + _d) & 0xFFFU; \
                        uint32_t _sg = (nbytes) - _d; \
                        if (_sg > 4096U - _po) _sg = 4096U - _po; \
                        uint32_t _pa = 0U; uint8_t *_hp = NULL; \
                        if (mesa_walk_va((gva) + _d, true, dma_sup, &_pa, &_hp) && _hp) { \
                            kmemcpy(_hp, (src_buf) + _d, _sg); \
                            if (g_cpu.jit && m68060_jit_page_has_code(&g_cpu, _pa & ~0xFFFU)) { \
                                m68060_jit_on_write(&g_cpu, _pa & ~0xFFFU, 4096U); \
                            } \
                        } else if (dma_sup && (uint64_t)((gva) + _d) + _sg <= s->ram_size) { \
                            kmemcpy(s->ram + (gva) + _d, (src_buf) + _d, _sg); \
                        } else { (ok_var) = 0; break; } \
                        _d += _sg; \
                    } \
                } while (0)

                if (val == MESA_CMD_QUERY_INFO || val == MESA_CMD_GET_STATS) {
                    uint32_t cap = s->mesa_pkt_len;
                    if (cap > 1024U) cap = 1024U;
                    if (cap >= 32U && s->mesa_pkt_pa) {
                        rc = (val == MESA_CMD_QUERY_INFO)
                             ? mesa_bridge_query_info((char *)s_mesa_pkt, cap)
                             : mesa_bridge_get_stats((char *)s_mesa_pkt, cap);
                        if (rc > 0) {
                            int ok = 0;
                            MESA_CP_TO(s->mesa_pkt_pa, s_mesa_pkt, (uint32_t)rc, ok);
                            if (!ok) rc = -1;
                        }
                    }
                } else if (val == MESA_CMD_BENCH) {
                    if (!ms->authorized && !(ms->flags & MESA_FLAG_SW_FALLBACK)) {
                        rc = -2;
                    } else {
                        uint32_t us = 0, ts = 0;
                        rc = mesa_bridge_run_bench(&us, &ts);
                    }
                } else if (val == MESA_CMD_FILL_RECT && s->mesa_buf_pa == 0U) {
                    if (!ms->authorized) { rc = -2; }
                    else { rc = mesa_bridge_fb_fill(s->mesa_arg0, s->mesa_arg1, s->mesa_arg2, s->mesa_arg3, s->mesa_arg5); }
                } else if (val == MESA_CMD_COPY_RECT) {
                    if (!ms->authorized) { rc = -2; }
                    else { rc = mesa_bridge_fb_copy(s->mesa_arg0, s->mesa_arg1, s->mesa_arg2, s->mesa_arg3, s->mesa_arg4, s->mesa_arg5); }
                } else if (val == MESA_CMD_CLEAR || val == MESA_CMD_VK_CLEAR ||
                           val == MESA_CMD_DRAW_TRIS || val == MESA_CMD_VK_DRAW_TRIS ||
                           val == MESA_CMD_DRAW_LINES || val == MESA_CMD_PRESENT_FB ||
                           val == MESA_CMD_FILL_RECT) {
                    if (!ms->authorized) {
                        rc = -2;
                    } else if (val == MESA_CMD_CLEAR || val == MESA_CMD_VK_CLEAR) {
                        uint32_t w = s->mesa_arg0, h = s->mesa_arg1;
                        uint32_t stride = s->mesa_arg2 ? s->mesa_arg2 : w;
                        uint32_t bytes = stride * h * 4U;
                        if (w && h && bytes <= (s_mesa_col ? MESA_COL_BYTES : 0U) && s->mesa_buf_pa) {
                            int ok = 0;
                            rc = mesa_bridge_clear_argb_be(s_mesa_col, s->mesa_zbuf_pa ? s_mesa_z : NULL,
                                                           w, h, stride, s->mesa_arg5, s->mesa_arg4,
                                                           (val == MESA_CMD_VK_CLEAR));
                            if (rc == 0) {
                                MESA_CP_TO(s->mesa_buf_pa, s_mesa_col, bytes, ok);
                                if (ok && s->mesa_zbuf_pa && bytes <= sizeof(s_mesa_z)) {
                                    MESA_CP_TO(s->mesa_zbuf_pa, s_mesa_z, bytes, ok);
                                }
                                if (!ok) rc = -1;
                            }
                        }
                    } else if (val == MESA_CMD_FILL_RECT) {
                        uint32_t bw = s->mesa_arg4, bh = s->mesa_pkt_len;
                        uint32_t bytes = bw * bh * 4U;
                        if (bw && bh && bytes <= (s_mesa_col ? MESA_COL_BYTES : 0U) && s->mesa_buf_pa) {
                            int ok = 0;
                            MESA_CP_FROM(s_mesa_col, s->mesa_buf_pa, bytes, ok);
                            if (ok) {
                                rc = mesa_bridge_fill_rect_be(s_mesa_col, bw, bh,
                                                              (int32_t)s->mesa_arg0, (int32_t)s->mesa_arg1,
                                                              s->mesa_arg2, s->mesa_arg3, s->mesa_arg5);
                                if (rc == 0) {
                                    MESA_CP_TO(s->mesa_buf_pa, s_mesa_col, bytes, ok);
                                    if (!ok) rc = -1;
                                }
                            }
                        }
                    } else if (val == MESA_CMD_DRAW_TRIS || val == MESA_CMD_VK_DRAW_TRIS) {
                        uint32_t w = s->mesa_arg0, h = s->mesa_arg1;
                        uint32_t st = s->mesa_arg2;
                        uint32_t n_tris = s->mesa_pkt_len;
                        uint32_t stride = s->mesa_arg3 ? s->mesa_arg3 : w;
                        uint32_t cbytes = stride * h * 4U;
                        uint32_t pbytes = n_tris * (uint32_t)sizeof(mesa_tri_pkt_t);
                        if (w && h && n_tris && cbytes <= (s_mesa_col ? MESA_COL_BYTES : 0U) &&
                            pbytes <= sizeof(s_mesa_pkt) && s->mesa_buf_pa && s->mesa_pkt_pa) {
                            int ok = 0, ok_p = 0, ok_z = 1;
                            MESA_CP_FROM(s_mesa_col, s->mesa_buf_pa, cbytes, ok);
                            MESA_CP_FROM(s_mesa_pkt, s->mesa_pkt_pa, pbytes, ok_p);
                            if (s->mesa_zbuf_pa && cbytes <= sizeof(s_mesa_z)) {
                                MESA_CP_FROM(s_mesa_z, s->mesa_zbuf_pa, cbytes, ok_z);
                            }
                            if (ok && ok_p && ok_z) {
                                rc = mesa_bridge_draw_tris_be(s_mesa_col,
                                                              s->mesa_zbuf_pa ? s_mesa_z : NULL,
                                                              w, h, stride, s_mesa_pkt, n_tris, st,
                                                              (val == MESA_CMD_VK_DRAW_TRIS),
                                                              ((s->mesa_arg4 & 1U) != 0U));
                                if (rc >= 0) {
                                    MESA_CP_TO(s->mesa_buf_pa, s_mesa_col, cbytes, ok);
                                    if (ok && s->mesa_zbuf_pa && cbytes <= sizeof(s_mesa_z)) {
                                        MESA_CP_TO(s->mesa_zbuf_pa, s_mesa_z, cbytes, ok);
                                    }
                                    if (!ok) rc = -1;
                                }
                            }
                        }
                    } else if (val == MESA_CMD_DRAW_LINES) {
                        uint32_t w = s->mesa_arg0, h = s->mesa_arg1;
                        uint32_t stride = s->mesa_arg3 ? s->mesa_arg3 : w;
                        uint32_t n_lines = s->mesa_pkt_len;
                        uint32_t cbytes = stride * h * 4U;
                        uint32_t pbytes = n_lines * (uint32_t)sizeof(mesa_line_pkt_t);
                        if (w && h && n_lines && cbytes <= (s_mesa_col ? MESA_COL_BYTES : 0U) &&
                            pbytes <= sizeof(s_mesa_pkt) && s->mesa_buf_pa && s->mesa_pkt_pa) {
                            int ok = 0, ok_p = 0;
                            MESA_CP_FROM(s_mesa_col, s->mesa_buf_pa, cbytes, ok);
                            MESA_CP_FROM(s_mesa_pkt, s->mesa_pkt_pa, pbytes, ok_p);
                            if (ok && ok_p) {
                                rc = mesa_bridge_draw_lines_be(s_mesa_col, w, h, stride, s_mesa_pkt, n_lines);
                                if (rc >= 0) {
                                    MESA_CP_TO(s->mesa_buf_pa, s_mesa_col, cbytes, ok);
                                    if (!ok) rc = -1;
                                }
                            }
                        }
                    } else if (val == MESA_CMD_PRESENT_FB) {
                        uint32_t sw = s->mesa_arg0, sh = s->mesa_arg1;
                        uint32_t stride = s->mesa_arg4 ? s->mesa_arg4 : sw;
                        uint32_t cbytes = stride * sh * 4U;
                        if (sw && sh && cbytes <= (s_mesa_col ? MESA_COL_BYTES : 0U) && s->mesa_buf_pa) {
                            int ok = 0;
                            MESA_CP_FROM(s_mesa_col, s->mesa_buf_pa, cbytes, ok);
                            if (ok) {
                                rc = mesa_bridge_present_be(s_mesa_col, sw, sh, stride,
                                                            (int32_t)s->mesa_arg2, (int32_t)s->mesa_arg3);
                            }
                        }
                    }
                } else if (val == MESA_CMD_X11WL_BLIT) {
                    if (!ms->x11wl_authorized) {
                        rc = -2;
                    } else {
                        uint32_t dw = (s->mesa_arg0 >> 16) & 0xFFFFU, dh = s->mesa_arg0 & 0xFFFFU;
                        uint32_t sw = (s->mesa_arg1 >> 16) & 0xFFFFU, sh = s->mesa_arg1 & 0xFFFFU;
                        int32_t  dx = (int32_t)(int16_t)((s->mesa_arg2 >> 16) & 0xFFFFU);
                        int32_t  dy = (int32_t)(int16_t)(s->mesa_arg2 & 0xFFFFU);
                        uint32_t bw = (s->mesa_arg3 >> 16) & 0xFFFFU, bh = s->mesa_arg3 & 0xFFFFU;
                        int32_t  sx = (int32_t)(int16_t)((s->mesa_arg4 >> 16) & 0xFFFFU);
                        int32_t  sy = (int32_t)(int16_t)(s->mesa_arg4 & 0xFFFFU);
                        uint32_t bflags = s->mesa_arg5;
                        uint32_t solid_argb = s->mesa_pkt_len;
                        uint32_t dbytes = dw * dh * 4U;
                        uint32_t sbytes = sw * sh * 4U;
                        if (dw && dh && bw && bh && dbytes <= (s_mesa_col ? MESA_COL_BYTES : 0U) && s->mesa_buf_pa) {
                            int ok_d = 0, ok_s = 1;
                            MESA_CP_FROM(s_mesa_col, s->mesa_buf_pa, dbytes, ok_d);
                            if (!(bflags & MESA_BLIT_SOLID)) {
                                if (!sw || !sh || !s->mesa_pkt_pa || !s_mesa_src || sbytes > MESA_SRC_BYTES) {
                                    ok_s = 0;
                                } else {
                                    MESA_CP_FROM(s_mesa_src, s->mesa_pkt_pa, sbytes, ok_s);
                                }
                            }
                            if (ok_d && ok_s) {
                                rc = mesa_bridge_x11wl_blit_be(
                                    s_mesa_col, dw, dh,
                                    (bflags & MESA_BLIT_SOLID) ? NULL : s_mesa_src, sw, sh,
                                    dx, dy, bw, bh, sx, sy, bflags, solid_argb);
                                if (rc == 0) {
                                    MESA_CP_TO(s->mesa_buf_pa, s_mesa_col, dbytes, ok_d);
                                    if (!ok_d) rc = -1;
                                }
                            }
                        }
                    }
                }
                #undef MESA_CP_FROM
                #undef MESA_CP_TO
                s->mesa_res = (uint32_t)rc;
                break;
            }
            default: break;
        }
    } else if (page == PV_XEXP_BASE) {
        bool sup = (g_cpu.sr & 0x2000U) != 0U;
        switch (off) {
            case PV_XEXP_SRC_PA: s->xexp_src_pa = val; break;
            case PV_XEXP_DST_PA: s->xexp_dst_pa = val; break;
            case PV_XEXP_ARG0:   s->xexp_arg[0] = val; break;
            case PV_XEXP_ARG1:   s->xexp_arg[1] = val; break;
            case PV_XEXP_ARG2:   s->xexp_arg[2] = val; break;
            case PV_XEXP_ARG3:   s->xexp_arg[3] = val; break;
            case PV_XEXP_ARG4:   s->xexp_arg[4] = val; break;
            case PV_XEXP_ARG5:   s->xexp_arg[5] = val; break;
            case PV_XEXP_ARG6:   s->xexp_arg[6] = val; break;
            case PV_XEXP_ARG7:   s->xexp_arg[7] = val; break;
            case PV_XEXP_FLAGS:  xexp_bridge_set_flags(val); break;
            case PV_XEXP_CMD: {
                uint32_t op = val & 0x7FFFFFFFU;
                bool dma_sup = (val & 0x80000000U) ? false : sup;
                const xexp_bridge_state_t *xs = xexp_bridge_get_state();
                uint32_t res = 0xFFFFFFFFU;

                /* Zero-copy contiguous guest VA -> host pointer resolver */
                #define XEXP_PTR(gva, nbytes, is_wr, out_p) do { \
                    (out_p) = NULL; \
                    if ((gva) != 0U && (nbytes) > 0U) { \
                        uint32_t _p0 = 0U; uint8_t *_h0 = NULL; \
                        if (mesa_walk_va((gva), (is_wr), dma_sup, &_p0, &_h0) && _h0) { \
                            int _ok = 1; \
                            if ((nbytes) > 4096U - ((gva) & 0xFFFU)) { \
                                uint32_t _off = 4096U - ((gva) & 0xFFFU); \
                                while (_off < (nbytes)) { \
                                    uint32_t _px = 0U; uint8_t *_hx = NULL; \
                                    if (!mesa_walk_va((gva) + _off, (is_wr), dma_sup, &_px, &_hx) || \
                                        _hx != _h0 + _off) { _ok = 0; break; } \
                                    _off += 4096U; \
                                } \
                            } \
                            if (_ok) (out_p) = _h0; \
                        } else if (dma_sup && (uint64_t)(gva) + (nbytes) <= s->ram_size) { \
                            (out_p) = s->ram + (gva); \
                        } \
                    } \
                } while (0)

                /* Safe page-walk copy fallback for non-contiguous user buffers */
                #define XEXP_CP_FROM(dst_b, gva, nbytes, ok_v) do { \
                    uint32_t _d = 0U; (ok_v) = 1; \
                    while (_d < (nbytes)) { \
                        uint32_t _po = ((gva) + _d) & 0xFFFU; \
                        uint32_t _sg = (nbytes) - _d; \
                        if (_sg > 4096U - _po) _sg = 4096U - _po; \
                        uint32_t _pa = 0U; uint8_t *_hp = NULL; \
                        if (mesa_walk_va((gva) + _d, false, dma_sup, &_pa, &_hp) && _hp) { \
                            kmemcpy((dst_b) + _d, _hp, _sg); \
                        } else if (dma_sup && (uint64_t)((gva) + _d) + _sg <= s->ram_size) { \
                            kmemcpy((dst_b) + _d, s->ram + (gva) + _d, _sg); \
                        } else { (ok_v) = 0; break; } \
                        _d += _sg; \
                    } \
                } while (0)
                #define XEXP_CP_TO(gva, src_b, nbytes, ok_v) do { \
                    uint32_t _d = 0U; (ok_v) = 1; \
                    while (_d < (nbytes)) { \
                        uint32_t _po = ((gva) + _d) & 0xFFFU; \
                        uint32_t _sg = (nbytes) - _d; \
                        if (_sg > 4096U - _po) _sg = 4096U - _po; \
                        uint32_t _pa = 0U; uint8_t *_hp = NULL; \
                        if (mesa_walk_va((gva) + _d, true, dma_sup, &_pa, &_hp) && _hp) { \
                            kmemcpy(_hp, (src_b) + _d, _sg); \
                        } else if (dma_sup && (uint64_t)((gva) + _d) + _sg <= s->ram_size) { \
                            kmemcpy(s->ram + (gva) + _d, (src_b) + _d, _sg); \
                        } else { (ok_v) = 0; break; } \
                        _d += _sg; \
                    } \
                } while (0)

                static uint8_t *s_xexp_s = NULL, *s_xexp_d = NULL;
                enum { XEXP_SCR_SZ = 4U * 1024U * 1024U };

                uint32_t *a = s->xexp_arg;
                if (op == XEXP_OP_PING) {
                    res = PV_XEXP_MAGIC_VAL;
                } else if (op == XEXP_OP_RESET_STATS) {
                    xexp_bridge_reset_stats();
                    res = 0U;
                } else if (op == XEXP_OP_FENCE) {
                    fb_async_wait();
                    res = 0U;
                } else if (op == XEXP_OP_SMP_BENCH) {
                    enum { BENCH_W = 512U, BENCH_H = 512U, BENCH_SZ = BENCH_W * BENCH_H * 4U };
                    static uint8_t *s_ba = NULL, *s_bb = NULL;
                    if (!s_ba) { uint64_t pa = pmm_alloc_pages(BENCH_SZ / 4096U); if (pa) s_ba = (uint8_t *)(uintptr_t)pa; }
                    if (!s_bb) { uint64_t pa = pmm_alloc_pages(BENCH_SZ / 4096U); if (pa) s_bb = (uint8_t *)(uintptr_t)pa; }
                    uint32_t s_us = 1U, m_us = 1U;
                    uint32_t ratio = (s_ba && s_bb) ? xexp_exec_smp_bench(s_ba, s_bb, BENCH_W, BENCH_H, &s_us, &m_us) : 100U;
                    if (s->xexp_dst_pa) {
                        uint8_t out_be[16];
                        uint32_t vals[4] = { smp_online_cpus(), s_us, m_us, ratio };
                        for (int i = 0; i < 4; i++) {
                            out_be[i * 4 + 0] = (uint8_t)(vals[i] >> 24);
                            out_be[i * 4 + 1] = (uint8_t)(vals[i] >> 16);
                            out_be[i * 4 + 2] = (uint8_t)(vals[i] >> 8);
                            out_be[i * 4 + 3] = (uint8_t)(vals[i]);
                        }
                        int okb = 0;
                        XEXP_CP_TO(s->xexp_dst_pa, out_be, 16U, okb);
                        (void)okb;
                    }
                    res = ratio;
                } else if (op >= 0x10U && op <= 0x1FU && (xs->flags & XEXP_CAP_INTUITION)) {
                    uint8_t *dp = NULL, *sp = NULL;
                    if (op == XEXP_OP_FILL_RECT || op == XEXP_OP_GRAD_RECT ||
                        op == XEXP_OP_BLEND_RECT || op == XEXP_OP_XOR_RECT) {
                        uint32_t pitch = a[0], h = a[4];
                        int32_t y = (int32_t)a[2];
                        if (pitch && h && y >= 0) {
                            uint64_t span = (uint64_t)((uint32_t)y + h) * (uint64_t)pitch * 4ULL;
                            if (span <= 64ULL * 1024ULL * 1024ULL) {
                                XEXP_PTR(s->xexp_dst_pa, (uint32_t)span, true, dp);
                                if (dp) {
                                    if (op == XEXP_OP_FILL_RECT)
                                        res = (uint32_t)xexp_exec_fill_rect(dp, pitch, (int32_t)a[1], y, a[3], h, a[5]);
                                    else if (op == XEXP_OP_GRAD_RECT)
                                        res = (uint32_t)xexp_exec_grad_rect(dp, pitch, (int32_t)a[1], y, a[3], h, a[5], a[6]);
                                    else if (op == XEXP_OP_BLEND_RECT)
                                        res = (uint32_t)xexp_exec_blend_rect(dp, pitch, (int32_t)a[1], y, a[3], h, a[5]);
                                    else
                                        res = (uint32_t)xexp_exec_xor_rect(dp, pitch, (int32_t)a[1], y, a[3], h, a[5]);
                                } else if (a[3] > 0U && a[3] <= 4096U && (int32_t)a[1] >= 0) {
                                    static uint8_t s_row[4096U * 4U];
                                    uint32_t rbytes = a[3] * 4U;
                                    int all_ok = 1;
                                    int32_t x = (int32_t)a[1];
                                    uint32_t w = a[3];
                                    for (uint32_t row = 0; row < h; row++) {
                                        uint32_t rva = s->xexp_dst_pa + ((uint32_t)(y + (int32_t)row) * pitch + (uint32_t)x) * 4U;
                                        if (op == XEXP_OP_BLEND_RECT || op == XEXP_OP_XOR_RECT) {
                                            int okf = 0; XEXP_CP_FROM(s_row, rva, rbytes, okf);
                                            if (!okf) { all_ok = 0; break; }
                                        }
                                        if (op == XEXP_OP_FILL_RECT)
                                            (void)xexp_exec_fill_rect(s_row, w, 0, 0, w, 1, a[5]);
                                        else if (op == XEXP_OP_GRAD_RECT) {
                                            uint32_t tr = (a[5] >> 16) & 255U, tg = (a[5] >> 8) & 255U, tb = a[5] & 255U;
                                            uint32_t br = (a[6] >> 16) & 255U, bg = (a[6] >> 8) & 255U, bb = a[6] & 255U;
                                            uint32_t den = h > 1U ? (h - 1U) : 1U;
                                            uint32_t rr = (uint32_t)((int32_t)tr + (((int32_t)br - (int32_t)tr) * (int32_t)row) / (int32_t)den);
                                            uint32_t rg = (uint32_t)((int32_t)tg + (((int32_t)bg - (int32_t)tg) * (int32_t)row) / (int32_t)den);
                                            uint32_t rb = (uint32_t)((int32_t)tb + (((int32_t)bb - (int32_t)tb) * (int32_t)row) / (int32_t)den);
                                            (void)xexp_exec_fill_rect(s_row, w, 0, 0, w, 1, 0xFF000000U | (rr << 16) | (rg << 8) | rb);
                                        } else if (op == XEXP_OP_BLEND_RECT)
                                            (void)xexp_exec_blend_rect(s_row, w, 0, 0, w, 1, a[5]);
                                        else
                                            (void)xexp_exec_xor_rect(s_row, w, 0, 0, w, 1, a[5]);
                                        int okt = 0; XEXP_CP_TO(rva, s_row, rbytes, okt);
                                        if (!okt) { all_ok = 0; break; }
                                    }
                                    if (all_ok) res = 0U;
                                }
                            }
                        }
                    } else if (op == XEXP_OP_BLIT_COPY || op == XEXP_OP_BLIT_ALPHA) {
                        uint32_t spitch = a[0], dpitch = a[1], w = a[2], h = a[3];
                        uint32_t sx = a[4], sy = a[5], dx = a[6], dy = a[7];
                        if (spitch && dpitch && w && h) {
                            uint64_t sspan = (uint64_t)(sy + h) * (uint64_t)spitch * 4ULL;
                            uint64_t dspan = (uint64_t)(dy + h) * (uint64_t)dpitch * 4ULL;
                            if (sspan <= 64ULL * 1024ULL * 1024ULL && dspan <= 64ULL * 1024ULL * 1024ULL) {
                                XEXP_PTR(s->xexp_src_pa, (uint32_t)sspan, false, sp);
                                XEXP_PTR(s->xexp_dst_pa, (uint32_t)dspan, true, dp);
                                if (sp && dp) {
                                    if (op == XEXP_OP_BLIT_COPY)
                                        res = (uint32_t)xexp_exec_blit_copy(sp, dp, spitch, dpitch, w, h, sx, sy, dx, dy);
                                    else
                                        res = (uint32_t)xexp_exec_blit_alpha(sp, dp, spitch, dpitch, w, h, sx, sy, dx, dy);
                                }
                            }
                        }
                    }
                } else if (op >= 0x20U && op <= 0x2FU && (xs->flags & XEXP_CAP_DATATYPES)) {
                    uint8_t *sp = NULL, *dp = NULL;
                    uint32_t sbytes = 0U, dbytes = 0U;
                    if (op == XEXP_OP_DT_RGB24_TO_ARGB) { sbytes = a[0] * 3U; dbytes = a[0] * 4U; }
                    else if (op == XEXP_OP_DT_RGBA32_TO_ARGB || op == XEXP_OP_DT_BGRA32_TO_ARGB) { sbytes = a[0] * 4U; dbytes = a[0] * 4U; }
                    else if (op == XEXP_OP_DT_GRAY8_TO_ARGB) { sbytes = a[0]; dbytes = a[0] * 4U; }
                    else if (op == XEXP_OP_DT_CLUT8_TO_ARGB) { sbytes = 1024U + a[0]; dbytes = a[0] * 4U; }
                    else if (op == XEXP_OP_DT_BYTERUN1) { sbytes = a[0]; dbytes = a[1]; }
                    else if (op == XEXP_OP_DT_PLANAR_TO_CHUNKY) { sbytes = a[1] * a[2]; dbytes = a[0]; }
                    else if (op == XEXP_OP_DT_SCALE_BILINEAR || op == XEXP_OP_DT_SCALE_NEAREST) {
                        sbytes = a[0] * a[1] * 4U; dbytes = a[2] * a[3] * 4U;
                    } else if (op == XEXP_OP_DT_ADLER32 || op == XEXP_OP_DT_CRC32) {
                        sbytes = a[0]; dbytes = 0U;
                    } else if (op == XEXP_OP_DT_MEMCPY_FAST) {
                        sbytes = a[0]; dbytes = a[0];
                    }
                    if (sbytes > 0U && sbytes <= 16U * 1024U * 1024U && dbytes <= 16U * 1024U * 1024U) {
                        int copied_s = 0, copied_d = 0;
                        XEXP_PTR(s->xexp_src_pa, sbytes, false, sp);
                        if (dbytes) XEXP_PTR(s->xexp_dst_pa, dbytes, true, dp);
                        if (!sp && sbytes <= XEXP_SCR_SZ) {
                            if (!s_xexp_s) {
                                uint64_t pa = pmm_alloc_pages(XEXP_SCR_SZ / 4096U);
                                if (pa) s_xexp_s = (uint8_t *)(uintptr_t)pa;
                            }
                            if (s_xexp_s) {
                                int ok = 0; XEXP_CP_FROM(s_xexp_s, s->xexp_src_pa, sbytes, ok);
                                if (ok) { sp = s_xexp_s; copied_s = 1; }
                            }
                        }
                        if (dbytes && !dp && dbytes <= XEXP_SCR_SZ) {
                            if (!s_xexp_d) {
                                uint64_t pa = pmm_alloc_pages(XEXP_SCR_SZ / 4096U);
                                if (pa) s_xexp_d = (uint8_t *)(uintptr_t)pa;
                            }
                            if (s_xexp_d) { dp = s_xexp_d; copied_d = 1; }
                        }
                        (void)copied_s;
                        if (sp && (!dbytes || dp)) {
                            if (op == XEXP_OP_DT_RGB24_TO_ARGB) res = (uint32_t)xexp_exec_dt_rgb24_to_argb(sp, dp, a[0]);
                            else if (op == XEXP_OP_DT_RGBA32_TO_ARGB) res = (uint32_t)xexp_exec_dt_rgba32_to_argb(sp, dp, a[0]);
                            else if (op == XEXP_OP_DT_BGRA32_TO_ARGB) res = (uint32_t)xexp_exec_dt_bgra32_to_argb(sp, dp, a[0]);
                            else if (op == XEXP_OP_DT_GRAY8_TO_ARGB) res = (uint32_t)xexp_exec_dt_gray8_to_argb(sp, dp, a[0]);
                            else if (op == XEXP_OP_DT_CLUT8_TO_ARGB) res = (uint32_t)xexp_exec_dt_clut8_to_argb(sp, dp, a[0]);
                            else if (op == XEXP_OP_DT_BYTERUN1) res = xexp_exec_dt_byterun1(sp, a[0], dp, a[1]);
                            else if (op == XEXP_OP_DT_PLANAR_TO_CHUNKY) res = (uint32_t)xexp_exec_dt_planar_to_chunky(sp, dp, a[0], a[1], a[2]);
                            else if (op == XEXP_OP_DT_SCALE_BILINEAR) res = (uint32_t)xexp_exec_dt_scale_bilinear(sp, dp, a[0], a[1], a[2], a[3]);
                            else if (op == XEXP_OP_DT_SCALE_NEAREST) res = (uint32_t)xexp_exec_dt_scale_nearest(sp, dp, a[0], a[1], a[2], a[3]);
                            else if (op == XEXP_OP_DT_ADLER32) res = xexp_exec_dt_adler32(sp, a[0], a[1]);
                            else if (op == XEXP_OP_DT_CRC32) res = xexp_exec_dt_crc32(sp, a[0], a[1]);
                            else if (op == XEXP_OP_DT_MEMCPY_FAST) {
                                kmemcpy(dp, sp, a[0]);
                                res = a[0];
                            }
                            if (copied_d && dbytes) {
                                uint32_t wb = (op == XEXP_OP_DT_BYTERUN1 && res < dbytes) ? res : dbytes;
                                int ok = 0; XEXP_CP_TO(s->xexp_dst_pa, dp, wb, ok);
                                if (!ok) res = 0xFFFFFFFFU;
                            }
                        }
                    }
                } else if (op >= 0x30U && op <= 0x3FU && (xs->flags & XEXP_CAP_WEB)) {
                    uint8_t *sp = NULL, *dp = NULL;
                    uint32_t sbytes = 0U, dbytes = 0U;
                    int dst_is_wr = 1;
                    if (op == XEXP_OP_WEB_HASH_FNV1A || op == XEXP_OP_WEB_FIND_CHAR) { sbytes = a[0]; dbytes = 0U; }
                    else if (op == XEXP_OP_WEB_LOWER_ASCII) { sbytes = a[0]; dbytes = a[0]; }
                    else if (op == XEXP_OP_WEB_FIND_SUBSTR) { sbytes = a[0]; dbytes = a[1]; dst_is_wr = 0; }
                    else if (op == XEXP_OP_WEB_BLIT_ALPHA_OP) { sbytes = a[0] * 4U; dbytes = a[0] * 4U; }
                    else if (op == XEXP_OP_WEB_BOX_BLUR_H) { sbytes = a[0] * a[1] * 4U; dbytes = sbytes; }
                    if (sbytes > 0U && sbytes <= 16U * 1024U * 1024U && dbytes <= 16U * 1024U * 1024U) {
                        int copied_d = 0;
                        XEXP_PTR(s->xexp_src_pa, sbytes, false, sp);
                        if (dbytes) XEXP_PTR(s->xexp_dst_pa, dbytes, dst_is_wr != 0, dp);
                        if (!sp && sbytes <= XEXP_SCR_SZ) {
                            if (!s_xexp_s) {
                                uint64_t pa = pmm_alloc_pages(XEXP_SCR_SZ / 4096U);
                                if (pa) s_xexp_s = (uint8_t *)(uintptr_t)pa;
                            }
                            if (s_xexp_s) {
                                int ok = 0; XEXP_CP_FROM(s_xexp_s, s->xexp_src_pa, sbytes, ok);
                                if (ok) sp = s_xexp_s;
                            }
                        }
                        if (dbytes && !dp && dbytes <= XEXP_SCR_SZ) {
                            if (!s_xexp_d) {
                                uint64_t pa = pmm_alloc_pages(XEXP_SCR_SZ / 4096U);
                                if (pa) s_xexp_d = (uint8_t *)(uintptr_t)pa;
                            }
                            if (s_xexp_d) {
                                int ok = 1;
                                if (!dst_is_wr || op == XEXP_OP_WEB_BLIT_ALPHA_OP) {
                                    XEXP_CP_FROM(s_xexp_d, s->xexp_dst_pa, dbytes, ok);
                                }
                                if (ok) { dp = s_xexp_d; copied_d = dst_is_wr; }
                            }
                        }
                        if (sp && (!dbytes || dp)) {
                            if (op == XEXP_OP_WEB_HASH_FNV1A) res = xexp_exec_web_fnv1a(sp, a[0], a[1]);
                            else if (op == XEXP_OP_WEB_LOWER_ASCII) { xexp_exec_web_lower_ascii(sp, dp, a[0]); res = a[0]; }
                            else if (op == XEXP_OP_WEB_FIND_CHAR) res = xexp_exec_web_find_char(sp, a[0], (uint8_t)a[1]);
                            else if (op == XEXP_OP_WEB_FIND_SUBSTR) res = xexp_exec_web_find_substr(sp, a[0], dp, a[1], (int)a[2]);
                            else if (op == XEXP_OP_WEB_BLIT_ALPHA_OP) res = (uint32_t)xexp_exec_web_blit_alpha_op(sp, dp, a[0], a[1]);
                            else if (op == XEXP_OP_WEB_BOX_BLUR_H) res = (uint32_t)xexp_exec_web_box_blur_h(sp, dp, a[0], a[1], a[2]);
                            if (copied_d && dbytes) {
                                int ok = 0; XEXP_CP_TO(s->xexp_dst_pa, dp, dbytes, ok);
                                if (!ok) res = 0xFFFFFFFFU;
                            }
                        }
                    }
                }
                #undef XEXP_PTR
                #undef XEXP_CP_FROM
                #undef XEXP_CP_TO
                s->xexp_res = res;
                break;
            }
            default: break;
        }
    }
}

static void pv_on_halt(void *ctx, uint32_t reason) {
    (void)ctx;
    char msg[160];
    ksnprintf(msg, sizeof(msg),
              "[68060] CPU halted (reason=0x%x pc=0x%08x sr=0x%04x fa=0x%08x fslw=0x%08x)\n",
              reason, g_cpu.pc, g_cpu.sr, g_cpu.bus_error_addr, g_cpu.bus_error_fslw);
    kprintf("%s", msg);
    fb_console_puts(msg);
}

bool m68060_was_explicit_poweroff(void) {
    return g_pv.explicit_poweroff;
}

static bool pv_is_qemu_tcg(void) {
    uint32_t eax = 1U, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    if (!(ecx & (1U << 31))) return false;
    eax = 0x40000000U; ebx = ecx = edx = 0;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    return (ebx == 0x54474354U && ecx == 0x43544743U && edx == 0x47435447U);
}

/* PV_HMEM backend: 2 MiB chunks from the ukernel high-memory pool (identity mapped) */
static void *pv_hm_chunk_alloc(void *ctx) { (void)ctx; return (void *)(uintptr_t)hmem_alloc_chunk(); }
static void  pv_hm_chunk_free(void *ctx, void *c) { (void)ctx; hmem_free_chunk((uint64_t)(uintptr_t)c); }
static uint64_t pv_hm_total(void *ctx) { (void)ctx; return hmem_total_bytes(); }
static uint64_t pv_hm_free(void *ctx)  { (void)ctx; return hmem_free_bytes(); }
static void *pv_hm_meta_alloc(void *ctx, size_t n) { (void)ctx; return kzalloc(n); }
static void  pv_hm_meta_free(void *ctx, void *p) { (void)ctx; kfree(p); }

static void *pv_alloc_exec(void *ctx, size_t size) {
    (void)ctx;
    uint64_t phys = pmm_alloc_pages((size + 4095U) / 4096U);
    return phys ? (void *)(uintptr_t)phys : NULL;
}

static uint32_t g_cs_row_buf[2048];

static void cs_cb_rtg_present(void *ctx, const uint32_t *argb32, uint32_t w, uint32_t h) {
    (void)ctx;
    if (!argb32 || w == 0U || h == 0U) return;
    uint32_t fw = fb_width();
    uint32_t fh = fb_height();
    if (fw == 0U || fh == 0U) return;
    if (fw > 2048U) fw = 2048U;
    for (uint32_t dy = 0; dy < fh; dy++) {
        uint32_t sy = (dy * h) / fh;
        if (sy >= h) sy = h - 1U;
        const uint32_t *srow = argb32 + (size_t)sy * (size_t)w;
        for (uint32_t dx = 0; dx < fw; dx++) {
            uint32_t sx = (dx * w) / fw;
            if (sx >= w) sx = w - 1U;
            g_cs_row_buf[dx] = srow[sx];
        }
        fb_blit_rgb32(0U, dy, fw, 1U, g_cs_row_buf, fw);
    }
}

static void cs_cb_audio_pcm(void *ctx, const int16_t *pcm, uint32_t frames, uint32_t rate) {
    pv_state_t *s = (pv_state_t *)ctx;
    const uk_audio_ops_t *a = uk_audio_get();
    if (!a || !pcm || frames == 0U) return;
    if (!s->paula_aud_open) {
        if (a->open(rate, 2U, 16U) != 0) return;
        s->paula_aud_open = true;
    }
    (void)a->write_pcm((const uint8_t *)pcm, frames * 4U);
}

static void cs_cb_serial_tx(void *ctx, uint8_t ch) {
    (void)ctx;
    serial_putc((char)ch);
}

static int cs_cb_serial_rx(void *ctx) {
    (void)ctx;
    return serial_try_getc();
}

static void cs_cb_rtc_read(void *ctx, uint16_t *year, uint8_t *month, uint8_t *day,
                           uint8_t *hour, uint8_t *min, uint8_t *sec, uint8_t *wday) {
    (void)ctx;
    uk_rtc_time_t rt;
    rtc_read_time(&rt);
    if (year)  *year  = rt.year;
    if (month) *month = rt.month;
    if (day)   *day   = rt.day;
    if (hour)  *hour  = rt.hour;
    if (min)   *min   = rt.minute;
    if (sec)   *sec   = rt.second;
    if (wday)  *wday  = 0U;
}

static void cs_cb_jit_invalidate(void *ctx, uint32_t pa, uint32_t bytes) {
    (void)ctx;
    pv_fb_jit_invalidate(pa, bytes);
}

static void cs_cb_irq_level(void *ctx, int ipl) {
    (void)ctx;
    if (ipl >= 1 && ipl <= 6) m68060_set_irq(&g_cpu, (uint8_t)ipl);
}

static uint32_t cs_cb_dma_translate(void *ctx, uint32_t va) {
    (void)ctx;
    uint32_t pa = va;
    uint8_t *hp = NULL;
    bool mmio = false;
    bool sup = (g_cpu.sr & 0x2000U) != 0U;
    if (m68060_translate(&g_cpu, va, false, false, sup, &pa, &hp, &mmio) && !mmio) {
        return pa;
    }
    return va;
}

void m68060_boot_and_run(const BootInfo *bi) {
    kmemset(&g_pv, 0, sizeof(g_pv));
    uint64_t avail = pmm_free_bytes();
    uint64_t target = 64ULL * 1024ULL * 1024ULL;
    if (avail > (768ULL * 1024ULL * 1024ULL)) {
        /* On high-RAM systems (>768 MiB free), give the 68060 guest up to 512 MiB direct RAM
         * while leaving >=75% of the host pool for PV_HMEM bank switching and RAD: drives. */
        target = (avail / 4ULL) & ~0xFFFFFFULL;
        if (target > (512ULL * 1024ULL * 1024ULL)) target = 512ULL * 1024ULL * 1024ULL;
        if (target < (256ULL * 1024ULL * 1024ULL)) target = 256ULL * 1024ULL * 1024ULL;
    } else if (avail > (96ULL * 1024ULL * 1024ULL)) {
        target = (avail - (64ULL * 1024ULL * 1024ULL)) & ~0xFFFFFFULL;
        if (target > (256ULL * 1024ULL * 1024ULL)) target = 256ULL * 1024ULL * 1024ULL;
        if (target < (64ULL * 1024ULL * 1024ULL)) target = 64ULL * 1024ULL * 1024ULL;
    }
    g_pv.ram_size = (uint32_t)target;
    uint64_t ram_phys = pmm_alloc_pages(target / 4096ULL);
    uint64_t rom_phys = pmm_alloc_pages(ROM_SIZE / 4096ULL);
    uint64_t ext_phys = pmm_alloc_pages(EXT_SIZE / 4096ULL);
    if (!ram_phys || !rom_phys || !ext_phys) kpanic("Cannot allocate 68060 guest RAM/ROM");
    kprintf("[68060] Allocated %u MiB guest RAM (from %lu MiB free PMM)\n",
            g_pv.ram_size / (1024U * 1024U), (unsigned long)(avail >> 20));
    g_pv.ram = (uint8_t *)(uintptr_t)ram_phys;
    g_pv.rom = (uint8_t *)(uintptr_t)rom_phys;
    g_pv.ext = (uint8_t *)(uintptr_t)ext_phys;

    uint64_t post_free = pmm_free_bytes();
    uint64_t sys_total = mm_total_ram_bytes();
    if (post_free > (64ULL * 1024ULL * 1024ULL)) {
        uint32_t slots = PV_BLK_CACHE_SLOTS; /* 16 MiB default */
        if (sys_total >= (7600ULL * 1024ULL * 1024ULL) && post_free >= (512ULL * 1024ULL * 1024ULL)) {
            slots = 32768U; /* 128 MiB on 8+ GiB systems */
        } else if (sys_total >= (3800ULL * 1024ULL * 1024ULL) && post_free >= (256ULL * 1024ULL * 1024ULL)) {
            slots = 16384U; /* 64 MiB on 4+ GiB systems */
        } else if (sys_total >= (1800ULL * 1024ULL * 1024ULL) && post_free >= (128ULL * 1024ULL * 1024ULL)) {
            slots = 8192U;  /* 32 MiB on 2+ GiB systems */
        }
        uint64_t data_phys = pmm_alloc_pages(slots);
        uint32_t tag_pages = (uint32_t)((slots * sizeof(pv_blk_tag_t) + 4095U) / 4096U);
        uint64_t tag_phys  = pmm_alloc_pages(tag_pages);
        uint32_t ra_blks   = 64U; /* 256 KiB adaptive read-ahead */
        uint64_t ra_phys   = pmm_alloc_pages(ra_blks);
        if (!ra_phys) { ra_blks = 4U; ra_phys = pmm_alloc_pages(ra_blks); }
        if (data_phys && tag_phys && ra_phys) {
            g_pv.blk_cache_data  = (uint8_t *)(uintptr_t)data_phys;
            g_pv.blk_cache_tags  = (pv_blk_tag_t *)(uintptr_t)tag_phys;
            g_pv.blk_ra_buf      = (uint8_t *)(uintptr_t)ra_phys;
            kmemset(g_pv.blk_cache_tags, 0, slots * sizeof(pv_blk_tag_t));
            g_pv.blk_cache_slots = slots;
            g_pv.blk_ra_blks     = ra_blks;
            g_pv.blk_last_blk    = ~0ULL;
            g_pv.blk_last_sel    = ~0U;
            g_pv.blk_seq_streak  = 0U;
            kprintf("[68060-BLK] Write-through block cache online (%u MiB, 4 KiB blocks + %u KiB adaptive RA)\n",
                    (slots * 4U) / 1024U, ra_blks * 4U);
        }
    }

    {
        uint64_t rtg_phys = pmm_alloc_pages(320); /* 640x512x4 = 1.25 MiB */
        uint32_t *rtg_surf = rtg_phys ? (uint32_t *)(uintptr_t)rtg_phys : NULL;
        amiga_chipset_host_ops_t cs_ops;
        kmemset(&cs_ops, 0, sizeof(cs_ops));
        cs_ops.on_rtg_present    = cs_cb_rtg_present;
        cs_ops.on_audio_pcm      = cs_cb_audio_pcm;
        cs_ops.on_serial_tx      = cs_cb_serial_tx;
        cs_ops.on_serial_rx      = cs_cb_serial_rx;
        cs_ops.on_rtc_read       = cs_cb_rtc_read;
        cs_ops.on_jit_invalidate = cs_cb_jit_invalidate;
        cs_ops.on_irq_level      = cs_cb_irq_level;
        cs_ops.on_dma_translate  = cs_cb_dma_translate;
        cs_ops.ctx               = &g_pv;
        amiga_chipset_hle_init(&g_chipset, g_pv.ram, g_pv.ram_size, rtg_surf, 640U, 512U, &cs_ops);
        kprintf("[68060-HLE] OCS/ECS/AGA Chipset + Dual CIA-8520 + Paula + Copper + Blitter -> RTG/AHI online\n");
    }

    g_pv.fb_fg = 0xFFFFFFFFU;
    g_pv.fb_bg = 0xFF0055AAU;
    g_pv.usbser_baud = 115200U;
    g_pv.usbser_line = 0x03010008U; /* DTR|RTS, 1 stop, no parity, 8 bits */

    uk_rtc_time_t rt;
    rtc_read_time(&rt);
    g_pv.boot_epoch = rtc_to_unix_epoch(&rt);

    if (bi->kickstart_rom.phys_addr && bi->kickstart_rom.size > 0) {
        size_t sz = bi->kickstart_rom.size < ROM_SIZE ? (size_t)bi->kickstart_rom.size : ROM_SIZE;
        kmemcpy(g_pv.rom, (const void *)(uintptr_t)bi->kickstart_rom.phys_addr, sz);
        kprintf("[68060] Loaded Kickstart 3.1 ROM (%lu bytes) -> $00F80000\n", (unsigned long)sz);
    } else {
        kpanic("Missing kickstart31.rom from UEFI boot volume!");
    }
    if (bi->kickstart_ext.phys_addr && bi->kickstart_ext.size > 0) {
        size_t sz = bi->kickstart_ext.size < EXT_SIZE ? (size_t)bi->kickstart_ext.size : EXT_SIZE;
        kmemcpy(g_pv.ext, (const void *)(uintptr_t)bi->kickstart_ext.phys_addr, sz);
        kprintf("[68060] Loaded Extended Kickstart 3.1 ROM (%lu bytes) -> $00E00000\n", (unsigned long)sz);
    }

    /* Copy initial reset vectors (SSP, PC) from Kickstart ROM into low RAM $00000000 */
    kmemcpy(g_pv.ram, g_pv.rom, 8);

    m68k_host_ops_t ops;
    kmemset(&ops, 0, sizeof(ops));
    ops.phys_to_host = pv_phys_to_host;
    ops.mmio_read    = pv_mmio_read;
    ops.mmio_write   = pv_mmio_write;
    ops.on_halt      = pv_on_halt;
    ops.ctx          = &g_pv;
    ops.alloc_exec   = pv_alloc_exec;

    m68060_init(&g_cpu, &ops);

    pv_hmem_backend_t hbe;
    kmemset(&hbe, 0, sizeof(hbe));
    hbe.chunk_alloc = pv_hm_chunk_alloc;
    hbe.chunk_free  = pv_hm_chunk_free;
    hbe.total_bytes = pv_hm_total;
    hbe.free_bytes  = pv_hm_free;
    hbe.meta_alloc  = pv_hm_meta_alloc;
    hbe.meta_free   = pv_hm_meta_free;
    pv_hmem_init(&g_hmem, &hbe, &g_cpu, g_pv.ram, g_pv.ram_size);
    kprintf("[68060] PV_HMEM @ $%08x: pool %lu MiB (%lu MiB free), %u bank(s) x %u MiB window @ $%08x\n",
            PV_HMEM_BASE, (unsigned long)(hmem_total_bytes() >> 20),
            (unsigned long)(pv_hmem_free_bytes(&g_hmem) >> 20), pv_hmem_bank_count(&g_hmem),
            PV_HMEM_WIN_BYTES >> 20, PV_HMEM_WIN_BASE_ADDR);
    if (m68060_jit_init(&g_cpu)) {
        uint32_t thresh = pv_is_qemu_tcg() ? 16U : 8U;
        m68060_jit_set_threshold(&g_cpu, thresh);
        m68k_jit_stats_t js;
        m68060_jit_get_stats(&g_cpu, &js);
        kprintf("[68060-JIT] x86_64 dynamic recompiler online (%lu KiB RWX arena, 4-way 32K cache, hot_thresh=%u%s)\n",
                (unsigned long)(js.code_bytes_cap / 1024ULL), thresh, thresh == 16U ? " [TCG]" : "");
    }
    kprintf("[68060] Cold boot! PCR=0x%08x SSP=0x%08x PC=0x%08x\n",
            g_cpu.pcr, g_cpu.a[7], g_cpu.pc);

    /* Main execution loop with cooperative timer IRQ delivery */
    while (!g_cpu.halted) {
        m68060_run(&g_cpu, 25000);
        uk_audio_poll();
        uk_midi_poll();
        amiga_chipset_hle_tick(&g_chipset, timer_ms());
        if (g_pv.tmr_period_ms > 0) {
            uint64_t now = timer_ms();
            if ((now - g_pv.tmr_last_ms) >= g_pv.tmr_period_ms) {
                g_pv.tmr_last_ms = now;
                m68060_set_irq(&g_cpu, 6);
            }
        }
        if (g_cpu.stopped && g_cpu.pending_irq == 0) {
            /* Wake on serial RX or HID event */
            __asm__ volatile("hlt");
        }
    }
}
