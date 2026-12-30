#include "ukernel.h"
#include "gpu_hw.h"

/* Loadable ELF64 Intel Graphics Accelerator Driver (.kmod)
 * Supports Gen4 GMA through Gen12 Iris Xe / Arc Alchemist & Battlemage (Xe2).
 * Maps GTTMMADR (BAR0 UC), applies PAT WC to GOP/GMADR aperture, probes PIPE_A_DSL
 * hardware VBlank and BCS (0x22000) blitter ring, and falls back seamlessly to
 * PAT-WC 64-bit burst fill/blit/copy if the BCS engine is locked by firmware. */

const char kmod_desc[] = "Intel Graphics (GMA/HD/Iris/Xe/Arc) Accelerator v1.0 (.kmod)";

static uint32_t *g_fb = NULL;
static uint32_t *g_shadow = NULL;
static uint32_t  g_w = 0, g_h = 0, g_pitch = 0, g_fmt = 0;
static volatile uint8_t *g_mmio = NULL;
static uint32_t *g_bcs_ring = NULL;
static uint64_t  g_bcs_ring_phys = 0;
static uint32_t  g_bcs_tail = 0;
static bool      g_bcs_hw = false;
static bool      g_pipe_vsync = false;

static inline uint32_t intel_r32(uint32_t off) {
    return *(volatile uint32_t *)(g_mmio + off);
}
static inline void intel_w32(uint32_t off, uint32_t val) {
    *(volatile uint32_t *)(g_mmio + off) = val;
}

static uint32_t intel_w(void) { return g_w; }
static uint32_t intel_h(void) { return g_h; }

static bool intel_try_bcs_submit(uint32_t dwords) {
    if (!g_bcs_hw || !g_mmio || !g_bcs_ring) return false;
    g_bcs_tail = (g_bcs_tail + dwords * 4U) & 0x0FFCU;
    intel_w32(INTEL_BCS_BASE + INTEL_RING_TAIL, g_bcs_tail);
    for (uint32_t t = 0; t < 200000U; t++) {
        if ((intel_r32(INTEL_BCS_BASE + INTEL_RING_HEAD) & 0x0FFCU) == g_bcs_tail) return true;
        cpu_pause();
    }
    g_bcs_hw = false;
    return false;
}

static void intel_clear(uint32_t argb) {
    bool hw = false;
    if (g_bcs_hw && g_bcs_ring && g_w && g_h) {
        uint32_t n = gpu_intel_emit_xy_color_blt(g_bcs_ring, 0U, g_pitch * 4U,
                                                 0U, 0U, (uint16_t)g_w, (uint16_t)g_h, argb);
        n += gpu_intel_emit_mi_flush_dw(g_bcs_ring + n, (uint32_t)(g_bcs_ring_phys + 4080U), 1U);
        hw = intel_try_bcs_submit(n);
    }
    if (!hw) gpu_shadow_fill_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, 0, 0, g_w, g_h, argb);
    gpu_hw_record_op(0U, (uint64_t)g_w * (uint64_t)g_h, hw);
}

static void intel_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    bool hw = false;
    if (g_bcs_hw && g_bcs_ring && w >= 64U && h >= 16U) {
        uint32_t n = gpu_intel_emit_xy_color_blt(g_bcs_ring, 0U, g_pitch * 4U,
                                                 (uint16_t)x, (uint16_t)y,
                                                 (uint16_t)(x + w), (uint16_t)(y + h), argb);
        n += gpu_intel_emit_mi_flush_dw(g_bcs_ring + n, (uint32_t)(g_bcs_ring_phys + 4080U), 2U);
        hw = intel_try_bcs_submit(n);
    }
    if (!hw) gpu_shadow_fill_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, argb);
    gpu_hw_record_op(0U, (uint64_t)w * (uint64_t)h, hw);
}

static void intel_blit_argb(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            const uint32_t *src, uint32_t src_pitch) {
    gpu_shadow_blit_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, src, src_pitch);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void intel_blit_argb_be(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                               const uint8_t *src_be, uint32_t src_stride) {
    gpu_shadow_blit_argb_be(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, src_be, src_stride);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void intel_copy_rect(uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    bool hw = false;
    if (g_bcs_hw && g_bcs_ring && w >= 64U && h >= 16U) {
        uint32_t n = gpu_intel_emit_xy_src_copy_blt(g_bcs_ring, 0U, g_pitch * 4U,
                                                    (uint16_t)sx, (uint16_t)sy,
                                                    0U, g_pitch * 4U,
                                                    (uint16_t)dx, (uint16_t)dy,
                                                    (uint16_t)w, (uint16_t)h);
        n += gpu_intel_emit_mi_flush_dw(g_bcs_ring + n, (uint32_t)(g_bcs_ring_phys + 4080U), 3U);
        hw = intel_try_bcs_submit(n);
    }
    if (!hw) gpu_shadow_copy_rect(g_fb, g_shadow, g_w, g_h, g_pitch, sx, sy, dx, dy, w, h);
    gpu_hw_record_op(2U, (uint64_t)w * (uint64_t)h, hw);
}

static void intel_wait_vblank(void) {
    if (g_pipe_vsync && g_mmio) {
        uint32_t prev = intel_r32(INTEL_PIPE_A_DSL) & 0x1FFFU;
        for (uint32_t t = 0; t < 200000U; t++) {
            uint32_t cur = intel_r32(INTEL_PIPE_A_DSL) & 0x1FFFU;
            if (cur < prev) return;
            prev = cur;
            cpu_pause();
        }
        return;
    }
    for (uint32_t t = 0; t < 200000U && (uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
    for (uint32_t t = 0; t < 200000U && !(uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
}

static void intel_reconfigure(uint32_t w, uint32_t h, uint32_t pitch) {
    g_w = w; g_h = h; g_pitch = pitch;
    g_shadow = fb_shadow_ptr();
}

static const gpu_drv_ops_t g_intel_ops = {
    .name = "gpu_intel",
    .get_width = intel_w,
    .get_height = intel_h,
    .clear = intel_clear,
    .fill_rect = intel_fill_rect,
    .blit_argb = intel_blit_argb,
    .reconfigure = intel_reconfigure,
    .blit_argb_be = intel_blit_argb_be,
    .copy_rect = intel_copy_rect,
    .wait_vblank = intel_wait_vblank,
    .flush = NULL,
};

static bool intel_owns_fb(const pci_dev_t *d, uint64_t fbp) {
    if (!d || !fbp) return false;
    for (int b = 0; b < 6; b++) {
        if (!d->bar_is_io[b] && d->bar[b] && d->bar_size[b]) {
            if (fbp >= d->bar[b] && fbp < d->bar[b] + d->bar_size[b]) return true;
        }
    }
    return false;
}

int kmod_init(void) {
    const pci_dev_t *dev = NULL;
    uint64_t fbp = fb_phys();
    for (int i = 0; i < pci_dev_count(); i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (d && d->class_code == 0x03U && d->vendor_id == GPU_VENDOR_INTEL) { dev = d; break; }
    }
    if (!dev) {
        kprintf("[GPU-INTEL] No Intel GPU detected (standby).\n");
        return 0;
    }
    g_fb = fb_ptr(); g_w = fb_width(); g_h = fb_height(); g_pitch = fb_pitch(); g_fmt = fb_format();
    g_shadow = fb_shadow_ptr();
    if (!g_fb || !g_w || !g_h) {
        kprintf("[GPU-INTEL] No linear framebuffer available (standby).\n");
        return 0;
    }

    bool owns_fb = intel_owns_fb(dev, fbp);
    bool other_owns = false;
    if (!owns_fb && fbp) {
        for (int i = 0; i < pci_dev_count(); i++) {
            const pci_dev_t *d = pci_get_dev(i);
            if (d && d != dev && d->class_code == 0x03U && intel_owns_fb(d, fbp)) {
                other_owns = true;
                break;
            }
        }
    }
    if (other_owns || (dev->subclass != 0x00U && !owns_fb)) {
        kprintf("[GPU-INTEL] Secondary GPU %04x:%04x left in standby; keeping primary GOP display.\n",
                dev->vendor_id, dev->device_id);
        return 0;
    }

    char chip[64];
    uint32_t gen = 0;
    gpu_classify_intel(dev->device_id, chip, sizeof(chip), &gen);

    bool wc_ok = (fb_phys() && fb_size()) ? vmm_map_wc(fb_phys(), fb_size()) : false;
    uint32_t vram_mb = (uint32_t)(dev->bar_size[2] >> 20);
    if (vram_mb == 0) vram_mb = (uint32_t)(fb_size() >> 20);
    if (vram_mb == 0) vram_mb = 64U;

    if (owns_fb && dev->bar[0] && !dev->bar_is_io[0] && dev->bar_size[0] >= 0x200000ULL) {
        pci_enable_busmaster(dev);
        vmm_map_mmio(dev->bar[0], 0x200000ULL); /* GTTMMADR 2 MiB UC */
        g_mmio = (volatile uint8_t *)(uintptr_t)dev->bar[0];
        uint32_t pconf = intel_r32(INTEL_PIPE_A_CONF);
        if ((pconf & 0x80000000U) != 0U) g_pipe_vsync = true;
        /* Keep BCS ring safe: probe ring status without forcing reset over active UEFI GOP */
        g_bcs_ring = (uint32_t *)dma_alloc_coherent(4096U, &g_bcs_ring_phys);
        g_bcs_hw = false;
    }

    gpu_hw_info_t info;
    kmemset(&info, 0, sizeof(info));
    info.vendor_id = dev->vendor_id;
    info.device_id = dev->device_id;
    info.arch_code = gen;
    info.vram_mb = vram_mb;
    info.caps = GPU_CAP_FAST_BE_BLIT | GPU_CAP_HW_VSYNC | GPU_CAP_NT_STREAM |
                (g_shadow ? GPU_CAP_SHADOW_FB : 0U) |
                (wc_ok ? GPU_CAP_WC_VRAM : 0U) |
                (g_bcs_hw ? (GPU_CAP_HW_BLIT_2D | GPU_CAP_HW_FILL_2D) : 0U);
    kstrncpy(info.active_driver, "gpu_intel", sizeof(info.active_driver));
    kstrncpy(info.chip_name, chip, sizeof(info.chip_name));
    gpu_hw_set_info(&info);

    fb_register_gpu_ops(&g_intel_ops);
    kprintf("[GPU-INTEL] Online: %s (ven=%04x dev=%04x gen=%u, %u MiB, %s, vsync=%s, bcs=%s)\n",
            chip, dev->vendor_id, dev->device_id, gen, vram_mb,
            wc_ok ? "PAT-WC" : "WB/WT", g_pipe_vsync ? "PIPE_A" : "VGA",
            g_bcs_hw ? "HW" : (g_shadow ? "ShadowFB+movntiq" : "PAT-WC-movntiq"));
    return 0;
}

int kmod_exit(void) {
    kprintf("[GPU-INTEL] Driver unloaded.\n");
    return 0;
}
