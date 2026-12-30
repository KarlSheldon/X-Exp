#include "ukernel.h"
#include "gpu_hw.h"

/* Loadable ELF64 RTG GOP Accelerated Graphics Driver v2.0 (.kmod)
 * Enables PAT write-combining (PAT4=WC) on the linear framebuffer, provides
 * 64-bit paired-pixel fill/blit/copy and direct big-endian bswap32 blit,
 * VGA VBlank synchronization, and publishes GPU info/telemetry. */

const char kmod_desc[] = "RTG GOP PAT-WC Accelerated Graphics Driver v2.0 (.kmod)";

static uint32_t *g_rtg_fb = NULL;
static uint32_t *g_rtg_shadow = NULL;
static uint32_t  g_rtg_w = 0, g_rtg_h = 0, g_rtg_pitch = 0, g_rtg_fmt = 0;

static uint32_t rtg_w(void) { return g_rtg_w; }
static uint32_t rtg_h(void) { return g_rtg_h; }

static void rtg_clear(uint32_t argb) {
    gpu_shadow_fill_argb(g_rtg_fb, g_rtg_shadow, g_rtg_w, g_rtg_h, g_rtg_pitch, g_rtg_fmt, 0, 0, g_rtg_w, g_rtg_h, argb);
    gpu_hw_record_op(0U, (uint64_t)g_rtg_w * (uint64_t)g_rtg_h, false);
}

static void rtg_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    gpu_shadow_fill_argb(g_rtg_fb, g_rtg_shadow, g_rtg_w, g_rtg_h, g_rtg_pitch, g_rtg_fmt, x, y, w, h, argb);
    gpu_hw_record_op(0U, (uint64_t)w * (uint64_t)h, false);
}

static void rtg_blit_argb(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          const uint32_t *src, uint32_t src_pitch) {
    gpu_shadow_blit_argb(g_rtg_fb, g_rtg_shadow, g_rtg_w, g_rtg_h, g_rtg_pitch, g_rtg_fmt, x, y, w, h, src, src_pitch);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void rtg_blit_argb_be(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                             const uint8_t *src_be, uint32_t src_stride) {
    gpu_shadow_blit_argb_be(g_rtg_fb, g_rtg_shadow, g_rtg_w, g_rtg_h, g_rtg_pitch, g_rtg_fmt, x, y, w, h, src_be, src_stride);
    gpu_hw_record_op(1U, (uint64_t)w * (uint64_t)h, false);
}

static void rtg_copy_rect(uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    gpu_shadow_copy_rect(g_rtg_fb, g_rtg_shadow, g_rtg_w, g_rtg_h, g_rtg_pitch, sx, sy, dx, dy, w, h);
    gpu_hw_record_op(2U, (uint64_t)w * (uint64_t)h, false);
}

static void rtg_wait_vblank(void) {
    for (uint32_t t = 0; t < 200000U && (uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
    for (uint32_t t = 0; t < 200000U && !(uk_inb(0x3DA) & 0x08U); t++) cpu_pause();
}

static void rtg_reconfigure(uint32_t w, uint32_t h, uint32_t pitch) {
    g_rtg_w = w;
    g_rtg_h = h;
    g_rtg_pitch = pitch;
    g_rtg_shadow = fb_shadow_ptr();
}

static const gpu_drv_ops_t g_rtg_ops = {
    .name = "gfx_rtg",
    .get_width = rtg_w,
    .get_height = rtg_h,
    .clear = rtg_clear,
    .fill_rect = rtg_fill_rect,
    .blit_argb = rtg_blit_argb,
    .reconfigure = rtg_reconfigure,
    .blit_argb_be = rtg_blit_argb_be,
    .copy_rect = rtg_copy_rect,
    .wait_vblank = rtg_wait_vblank,
    .flush = NULL,
};

int kmod_init(void) {
    g_rtg_fb     = fb_ptr();
    g_rtg_shadow = fb_shadow_ptr();
    g_rtg_w      = fb_width();
    g_rtg_h      = fb_height();
    g_rtg_pitch  = fb_pitch();
    g_rtg_fmt    = fb_format();
    if (!g_rtg_fb || g_rtg_w == 0 || g_rtg_h == 0) {
        kprintf("[KMOD-GFX] No linear framebuffer available (standby).\n");
        return 0;
    }

    uint64_t fbp = fb_phys();
    uint64_t fbs = fb_size();
    bool wc_ok = (fbp && fbs) ? vmm_map_wc(fbp, fbs) : false;

    const char *adapter = "Generic UEFI GOP";
    uint16_t vid = 0, did = 0;
    uint32_t vram_mb = (uint32_t)(fbs >> 20);
    for (int i = 0; i < pci_dev_count(); i++) {
        const pci_dev_t *d = pci_get_dev(i);
        if (!d || d->class_code != 0x03U) continue;
        vid = d->vendor_id;
        did = d->device_id;
        if (d->bar_size[0] > (1ULL << 20)) vram_mb = (uint32_t)(d->bar_size[0] >> 20);
        if (vid == GPU_VENDOR_QEMU && did == 0x1111U)      adapter = "QEMU/Bochs VGA";
        else if (vid == GPU_VENDOR_VMWARE && did == 0x0405U) adapter = "VMware SVGA II";
        else if (vid == GPU_VENDOR_VBOX && did == 0xBEEFU)   adapter = "VirtualBox VGA";
        else if (vid == GPU_VENDOR_VIRTIO)                   adapter = "VirtIO-GPU";
        else if (vid == GPU_VENDOR_INTEL)                    adapter = "Intel Graphics (GOP)";
        else if (vid == GPU_VENDOR_AMD)                      adapter = "AMD Radeon (GOP)";
        else if (vid == GPU_VENDOR_NVIDIA)                   adapter = "NVIDIA GeForce (GOP)";
        break;
    }
    if (vram_mb == 0) vram_mb = 16U;

    gpu_hw_info_t info;
    kmemset(&info, 0, sizeof(info));
    info.vendor_id = vid;
    info.device_id = did;
    info.vram_mb = vram_mb;
    info.caps = GPU_CAP_FAST_BE_BLIT | GPU_CAP_HW_VSYNC | GPU_CAP_NT_STREAM |
                (g_rtg_shadow ? GPU_CAP_SHADOW_FB : 0U) |
                (wc_ok ? GPU_CAP_WC_VRAM : 0U);
    kstrncpy(info.active_driver, "gfx_rtg", sizeof(info.active_driver));
    kstrncpy(info.chip_name, adapter, sizeof(info.chip_name));
    gpu_hw_set_info(&info);

    fb_register_gpu_ops(&g_rtg_ops);
    kprintf("[KMOD-GFX] RTG v2.0 online (%s, %ux%u pitch=%u, %s, %s, %u MiB)\n",
            adapter, g_rtg_w, g_rtg_h, g_rtg_pitch, wc_ok ? "PAT-WC" : "WB/WT",
            g_rtg_shadow ? "ShadowFB+movntiq" : "PAT-WC-movntiq", vram_mb);
    return 0;
}

int kmod_exit(void) {
    fb_register_gpu_ops(NULL);
    kprintf("[KMOD-GFX] RTG accelerated framebuffer ops unloaded.\n");
    return 0;
}
