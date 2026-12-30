#include "ukernel.h"
#include "gpu_hw.h"

/* Loadable ELF64 NVIDIA GeForce/RTX Accelerator Driver (.kmod)
 * Supports NV04 through Blackwell: maps BAR0 (1 MiB UC), decodes PMC_BOOT_0,
 * applies PAT WC to BAR1/GOP VRAM aperture, probes raster VBlank, and falls back
 * cleanly to PAT-WC 64-bit burst ops on GSP-locked Turing+ GPUs. */

const char kmod_desc[] = "NVIDIA GeForce/RTX (NV04-Blackwell) Accelerator v1.0 (.kmod)";

static uint32_t *g_fb = NULL;
static uint32_t *g_shadow = NULL;
static uint32_t  g_w = 0, g_h = 0, g_pitch = 0, g_fmt = 0;
static volatile uint8_t *g_mmio = NULL;
static bool      g_nv_vsync = false;

static inline uint32_t nv_r32(uint32_t off) {
    return *(volatile uint32_t *)(g_mmio + off);
}

static uint32_t nv_w(void) { return g_w; }
static uint32_t nv_h(void) { return g_h; }

static void nv_clear(uint32_t argb) {
    gpu_shadow_fill_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, 0, 0, g_w, g_h, argb);
    gpu_hw_record_op(0U, (uint64_t)g_w * (uint64_t)g_h, false);
}

static void nv_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    gpu_shadow_fill_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, argb);
    gpu_hw_record_op(0U, (uint64_t)w * (uint64_t)h, false);
}

static void nv_blit_argb(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                         const uint32_t *src, uint32_t src_pitch) {
    gpu_shadow_blit_argb(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, src, src_pitch);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void nv_blit_argb_be(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                            const uint8_t *src_be, uint32_t src_stride) {
    gpu_shadow_blit_argb_be(g_fb, g_shadow, g_w, g_h, g_pitch, g_fmt, x, y, w, h, src_be, src_stride);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void nv_copy_rect(uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    gpu_shadow_copy_rect(g_fb, g_shadow, g_w, g_h, g_pitch, sx, sy, dx, dy, w, h);
    gpu_hw_record_op(2U, (uint64_t)w * (uint64_t)h, false);
}

static void nv_wait_vblank(void) {
    if (g_nv_vsync && g_mmio) {
        uint32_t prev = nv_r32(NV_PCRTC_RASTER) & 0xFFFFU;
        for (uint32_t t = 0; t < 200000U; t++) {
            uint32_t cur = nv_r32(NV_PCRTC_RASTER) & 0xFFFFU;
            if (cur < prev) return;
            prev = cur;
            cpu_pause();
        }
        return;
    }
    for (uint32_t t = 0; t < 200000U && (uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
    for (uint32_t t = 0; t < 200000U && !(uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
}

static void nv_reconfigure(uint32_t w, uint32_t h, uint32_t pitch) {
    g_w = w; g_h = h; g_pitch = pitch;
    g_shadow = fb_shadow_ptr();
}

static const gpu_drv_ops_t g_nv_ops = {
    .name = "gpu_nvidia",
    .get_width = nv_w,
    .get_height = nv_h,
    .clear = nv_clear,
    .fill_rect = nv_fill_rect,
    .blit_argb = nv_blit_argb,
    .reconfigure = nv_reconfigure,
    .blit_argb_be = nv_blit_argb_be,
    .copy_rect = nv_copy_rect,
    .wait_vblank = nv_wait_vblank,
    .flush = NULL,
};

static bool nv_owns_fb(const pci_dev_t *d, uint64_t fbp) {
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
        if (d && d->class_code == 0x03U && d->vendor_id == GPU_VENDOR_NVIDIA) { dev = d; break; }
    }
    if (!dev) {
        kprintf("[GPU-NVIDIA] No NVIDIA GPU detected (standby).\n");
        return 0;
    }
    g_fb = fb_ptr(); g_w = fb_width(); g_h = fb_height(); g_pitch = fb_pitch(); g_fmt = fb_format();
    g_shadow = fb_shadow_ptr();
    if (!g_fb || !g_w || !g_h) {
        kprintf("[GPU-NVIDIA] No linear framebuffer available (standby).\n");
        return 0;
    }

    /* Optimus/hybrid safety: do NOT touch BAR0 or enable busmaster on a secondary/headless dGPU
     * (e.g., GTX 1650 paired with Intel iGPU). Only bind if this GPU owns the GOP framebuffer
     * or is a primary VGA controller (subclass 0x00) and no other GPU owns fb_phys(). */
    bool owns_fb = nv_owns_fb(dev, fbp);
    bool other_owns = false;
    if (!owns_fb && fbp) {
        for (int i = 0; i < pci_dev_count(); i++) {
            const pci_dev_t *d = pci_get_dev(i);
            if (d && d != dev && d->class_code == 0x03U && nv_owns_fb(d, fbp)) {
                other_owns = true;
                break;
            }
        }
    }
    const gpu_hw_info_t *cur = gpu_hw_get_info();
    if (other_owns || (dev->subclass != 0x00U && !owns_fb) ||
        (!owns_fb && cur && cur->active_driver[0] != '\0')) {
        kprintf("[GPU-NVIDIA] Secondary/Optimus GPU %04x:%04x (sub=0x%02x) left in standby; keeping primary GOP display.\n",
                dev->vendor_id, dev->device_id, dev->subclass);
        return 0;
    }

    uint32_t boot0 = 0U;
    if (owns_fb && dev->bar[0] && !dev->bar_is_io[0] && dev->bar_size[0] >= 0x100000ULL) {
        pci_enable_busmaster(dev);
        vmm_map_mmio(dev->bar[0], 0x100000ULL); /* BAR0 first 1 MiB UC for PMC_BOOT_0 */
        g_mmio = (volatile uint8_t *)(uintptr_t)dev->bar[0];
        boot0 = nv_r32(NV_PMC_BOOT_0);
        if (boot0 == 0xFFFFFFFFU) boot0 = 0U;
        if (boot0 != 0U) {
            uint32_t raster = nv_r32(NV_PCRTC_RASTER);
            if (raster != 0xFFFFFFFFU && raster != 0U) g_nv_vsync = true;
        }
    }

    char chip[64];
    uint32_t arch = 0;
    gpu_classify_nvidia(dev->device_id, boot0, chip, sizeof(chip), &arch);

    bool wc_ok = (fb_phys() && fb_size()) ? vmm_map_wc(fb_phys(), fb_size()) : false;
    uint32_t vram_mb = (uint32_t)(dev->bar_size[1] >> 20);
    if (vram_mb == 0) vram_mb = (uint32_t)(fb_size() >> 20);
    if (vram_mb == 0) vram_mb = 256U;

    gpu_hw_info_t info;
    kmemset(&info, 0, sizeof(info));
    info.vendor_id = dev->vendor_id;
    info.device_id = dev->device_id;
    info.arch_code = arch;
    info.vram_mb = vram_mb;
    info.caps = GPU_CAP_FAST_BE_BLIT | GPU_CAP_HW_VSYNC | GPU_CAP_NT_STREAM |
                (g_shadow ? GPU_CAP_SHADOW_FB : 0U) |
                (wc_ok ? GPU_CAP_WC_VRAM : 0U);
    kstrncpy(info.active_driver, "gpu_nvidia", sizeof(info.active_driver));
    kstrncpy(info.chip_name, chip, sizeof(info.chip_name));
    gpu_hw_set_info(&info);

    fb_register_gpu_ops(&g_nv_ops);
    kprintf("[GPU-NVIDIA] Online: %s (ven=%04x dev=%04x arch=0x%x boot0=0x%08x, %u MiB, %s, path=%s, owns_fb=%d)\n",
            chip, dev->vendor_id, dev->device_id, arch, boot0, vram_mb,
            wc_ok ? "PAT-WC" : "WB/WT",
            g_shadow ? "ShadowFB+movntiq" : "PAT-WC-movntiq",
            owns_fb ? 1 : 0);
    return 0;
}

int kmod_exit(void) {
    kprintf("[GPU-NVIDIA] Driver unloaded.\n");
    return 0;
}
