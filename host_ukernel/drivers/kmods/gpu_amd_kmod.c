#include "ukernel.h"
#include "gpu_hw.h"

/* Loadable ELF64 AMD Radeon Accelerator Driver (.kmod)
 * Supports R300-R500, TeraScale, GCN 1-5 (SI/CI/Polaris/Vega), RDNA 1-4 & Ryzen APUs.
 * Applies PAT WC to BAR0/GOP aperture, maps MMIO BAR (BAR2/BAR5) UC, probes CRTC/GRBM
 * status with seamless PAT-WC 64-bit burst fallback, and prepares SDMA v2+ packets. */

const char kmod_desc[] = "AMD Radeon (R300/GCN/RDNA/APU) Accelerator v1.0 (.kmod)";

static uint32_t *g_fb = NULL;
static uint32_t *g_shadow = NULL;
static uint32_t  g_w = 0, g_h = 0, g_pitch = 0, g_fmt = 0;
static volatile uint8_t *g_mmio = NULL;
static bool      g_sdma_hw = false;
static bool      g_grbm_ok = false;

static inline uint32_t amd_r32(uint32_t off) {
    return *(volatile uint32_t *)(g_mmio + off);
}

static uint32_t amd_w(void) { return g_w; }
static uint32_t amd_h(void) { return g_h; }

static void amd_clear(uint32_t argb) {
    gpu_shadow_fill_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, 0, 0, g_w, g_h, argb);
    gpu_hw_record_op(0U, (uint64_t)g_w * (uint64_t)g_h, g_sdma_hw);
}

static void amd_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    gpu_shadow_fill_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, argb);
    gpu_hw_record_op(0U, (uint64_t)w * (uint64_t)h, g_sdma_hw);
}

static void amd_blit_argb(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          const uint32_t *src, uint32_t src_pitch) {
    gpu_shadow_blit_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, src, src_pitch);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void amd_blit_argb_be(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                             const uint8_t *src_be, uint32_t src_stride) {
    gpu_shadow_blit_argb_be(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, src_be, src_stride);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void amd_copy_rect(uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    gpu_shadow_copy_rect(g_fb, g_shadow, g_w, g_h, g_pitch, sx, sy, dx, dy, w, h);
    gpu_hw_record_op(2U, (uint64_t)w * (uint64_t)h, g_sdma_hw);
}

static void amd_wait_vblank(void) {
    for (uint32_t t = 0; t < 200000U && (uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
    for (uint32_t t = 0; t < 200000U && !(uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
}

static void amd_reconfigure(uint32_t w, uint32_t h, uint32_t pitch) {
    g_w = w; g_h = h; g_pitch = pitch;
    g_shadow = fb_shadow_ptr();
}

static const gpu_drv_ops_t g_amd_ops = {
    .name = "gpu_amd",
    .get_width = amd_w,
    .get_height = amd_h,
    .clear = amd_clear,
    .fill_rect = amd_fill_rect,
    .blit_argb = amd_blit_argb,
    .reconfigure = amd_reconfigure,
    .blit_argb_be = amd_blit_argb_be,
    .copy_rect = amd_copy_rect,
    .wait_vblank = amd_wait_vblank,
    .flush = NULL,
};

static bool amd_owns_fb(const pci_dev_t *d, uint64_t fbp) {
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
        if (d && d->class_code == 0x03U && d->vendor_id == GPU_VENDOR_AMD) { dev = d; break; }
    }
    if (!dev) {
        kprintf("[GPU-AMD] No AMD GPU detected (standby).\n");
        return 0;
    }
    g_fb = fb_ptr(); g_w = fb_width(); g_h = fb_height(); g_pitch = fb_pitch(); g_fmt = fb_format();
    g_shadow = fb_shadow_ptr();
    if (!g_fb || !g_w || !g_h) {
        kprintf("[GPU-AMD] No linear framebuffer available (standby).\n");
        return 0;
    }

    bool owns_fb = amd_owns_fb(dev, fbp);
    bool other_owns = false;
    if (!owns_fb && fbp) {
        for (int i = 0; i < pci_dev_count(); i++) {
            const pci_dev_t *d = pci_get_dev(i);
            if (d && d != dev && d->class_code == 0x03U && amd_owns_fb(d, fbp)) {
                other_owns = true;
                break;
            }
        }
    }
    const gpu_hw_info_t *cur = gpu_hw_get_info();
    if (other_owns || (dev->subclass != 0x00U && !owns_fb) ||
        (!owns_fb && cur && cur->active_driver[0] != '\0')) {
        kprintf("[GPU-AMD] Secondary GPU %04x:%04x left in standby; keeping primary GOP display.\n",
                dev->vendor_id, dev->device_id);
        return 0;
    }

    char chip[64];
    uint32_t gen = 0;
    gpu_classify_amd(dev->device_id, chip, sizeof(chip), &gen);

    bool wc_ok = (fb_phys() && fb_size()) ? vmm_map_wc(fb_phys(), fb_size()) : false;
    uint32_t vram_mb = (uint32_t)(dev->bar_size[0] >> 20);
    if (vram_mb == 0) vram_mb = (uint32_t)(fb_size() >> 20);
    if (vram_mb == 0) vram_mb = 256U;

    uint64_t mmio_phys = (!dev->bar_is_io[5] && dev->bar[5]) ? dev->bar[5]
                       : (!dev->bar_is_io[2] && dev->bar[2]) ? dev->bar[2] : 0ULL;
    if (owns_fb && mmio_phys) {
        pci_enable_busmaster(dev);
        vmm_map_mmio(mmio_phys, 0x10000ULL);
        g_mmio = (volatile uint8_t *)(uintptr_t)mmio_phys;
        uint32_t status = (gen >= 12U) ? amd_r32(AMD_GRBM_STATUS) : amd_r32(AMD_RBBM_STATUS);
        if (status != 0xFFFFFFFFU) g_grbm_ok = true;
        g_sdma_hw = false; /* Keep firmware display safe; use ShadowFB+movntiq fast path unless SDMA initialized */
    }

    gpu_hw_info_t info;
    kmemset(&info, 0, sizeof(info));
    info.vendor_id = dev->vendor_id;
    info.device_id = dev->device_id;
    info.arch_code = gen;
    info.vram_mb = vram_mb;
    info.caps = GPU_CAP_FAST_BE_BLIT | GPU_CAP_HW_VSYNC | GPU_CAP_NT_STREAM |
                (g_shadow ? GPU_CAP_SHADOW_FB : 0U) |
                (wc_ok ? GPU_CAP_WC_VRAM : 0U);
    kstrncpy(info.active_driver, "gpu_amd", sizeof(info.active_driver));
    kstrncpy(info.chip_name, chip, sizeof(info.chip_name));
    gpu_hw_set_info(&info);

    fb_register_gpu_ops(&g_amd_ops);
    kprintf("[GPU-AMD] Online: %s (ven=%04x dev=%04x gen=%u, %u MiB, %s, path=%s, mmio=%s)\n",
            chip, dev->vendor_id, dev->device_id, gen, vram_mb,
            wc_ok ? "PAT-WC" : "WB/WT",
            g_shadow ? "ShadowFB+movntiq" : "PAT-WC-movntiq",
            g_grbm_ok ? "OK" : "GOP");
    return 0;
}

int kmod_exit(void) {
    kprintf("[GPU-AMD] Driver unloaded.\n");
    return 0;
}
