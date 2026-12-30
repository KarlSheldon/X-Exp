#ifndef AMIGAOS68K_GPU_HW_H
#define AMIGAOS68K_GPU_HW_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Clean-room GPU hardware registry, vendor classifiers (Intel / AMD / NVIDIA),
 * 2D blitter command-packet encoders, and fast 64-bit paired-pixel VRAM helpers.
 * Strictly C11 / MSVC-compatible (zero VLAs, zero GNU attributes). */

#define GPU_VENDOR_UNKNOWN  0x0000U
#define GPU_VENDOR_INTEL    0x8086U
#define GPU_VENDOR_AMD      0x1002U
#define GPU_VENDOR_NVIDIA   0x10DEU
#define GPU_VENDOR_VMWARE   0x15ADU
#define GPU_VENDOR_QEMU     0x1234U
#define GPU_VENDOR_VBOX     0x80EEU
#define GPU_VENDOR_VIRTIO   0x1AF4U

#define GPU_CAP_WC_VRAM      (1U << 0)
#define GPU_CAP_HW_BLIT_2D   (1U << 1)
#define GPU_CAP_HW_FILL_2D   (1U << 2)
#define GPU_CAP_HW_VSYNC     (1U << 3)
#define GPU_CAP_HW_CURSOR    (1U << 4)
#define GPU_CAP_HW_MODESET   (1U << 5)
#define GPU_CAP_FAST_BE_BLIT (1U << 6)
#define GPU_CAP_HW_MASK_BLIT (1U << 7)
#define GPU_CAP_SHADOW_FB    (1U << 8)
#define GPU_CAP_NT_STREAM    (1U << 9)

typedef struct gpu_hw_info {
    uint16_t vendor_id;
    uint16_t device_id;
    uint32_t arch_code;
    uint32_t vram_mb;
    uint32_t caps;
    char     active_driver[32];
    char     chip_name[64];
    uint64_t fills;
    uint64_t blits;
    uint64_t copies;
    uint64_t hw_ops;
    uint64_t pixels;
} gpu_hw_info_t;

/* Intel GPU Register Offsets (Gen4..Xe/Arc) */
#define INTEL_BCS_BASE          0x22000U
#define INTEL_RING_TAIL         0x00030U
#define INTEL_RING_HEAD         0x00034U
#define INTEL_RING_START        0x00038U
#define INTEL_RING_CTL          0x0003CU
#define INTEL_PIPE_A_DSL        0x70000U
#define INTEL_PIPE_A_CONF       0x70008U
#define INTEL_XY_COLOR_BLT_CMD  ((2U << 29) | (0x50U << 22) | (3U << 20) | 4U)
#define INTEL_XY_SRC_COPY_CMD   ((2U << 29) | (0x53U << 22) | (3U << 20) | 6U)
#define INTEL_MI_FLUSH_DW_CMD   ((0x26U << 23) | 2U)

/* AMD GPU Register Offsets & SDMA Packet Opcodes */
#define AMD_RBBM_STATUS         0x0E40U
#define AMD_DP_GUI_MASTER_CNTL  0x146CU
#define AMD_CRTC_V_UPDATE_LOCK  0x6E80U
#define AMD_GRBM_STATUS         0x8010U
#define AMD_SDMA_OP_COPY        0x01U
#define AMD_SDMA_OP_CONST_FILL  0x0BU
#define AMD_SDMA_SUBOP_LINEAR   0x00U

/* NVIDIA GPU Register Offsets & NV2D Method Encodings */
#define NV_PMC_BOOT_0           0x000000U
#define NV_PCRTC_RASTER         0x600808U
#define NV_PDISP_RG_DPCA        0x616300U
#define NV2D_METHOD_SET_DST     0x0200U
#define NV2D_METHOD_SET_SRC     0x0230U
#define NV2D_METHOD_SOLID_FILL  0x0580U
#define NV2D_METHOD_BITBLT      0x0880U

/* Vendor Classifiers */
void gpu_classify_intel(uint16_t did, char *out, size_t cap, uint32_t *out_gen);
void gpu_classify_amd(uint16_t did, char *out, size_t cap, uint32_t *out_gen);
uint32_t gpu_nvidia_decode_pmc_boot0(uint32_t boot0);
void gpu_classify_nvidia(uint16_t did, uint32_t pmc_boot0, char *out, size_t cap, uint32_t *out_arch);

/* Clean-room 2D Command Packet Encoders (return number of DWORDs emitted) */
uint32_t gpu_intel_emit_xy_color_blt(uint32_t *ring, uint32_t dst_addr, uint32_t dst_pitch,
                                     uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2,
                                     uint32_t color_argb);
uint32_t gpu_intel_emit_xy_src_copy_blt(uint32_t *ring, uint32_t src_addr, uint32_t src_pitch,
                                        uint16_t sx, uint16_t sy, uint32_t dst_addr, uint32_t dst_pitch,
                                        uint16_t dx, uint16_t dy, uint16_t w, uint16_t h);
uint32_t gpu_intel_emit_mi_flush_dw(uint32_t *ring, uint32_t seq_addr, uint32_t seq_val);

uint32_t gpu_amd_dp_gui_master_cntl(uint32_t rop3, uint32_t brush_solid, uint32_t dst_32bpp);
uint32_t gpu_amd_emit_sdma_const_fill(uint32_t *ring, uint64_t dst_va, uint32_t byte_count, uint32_t pattern);
uint32_t gpu_amd_emit_sdma_copy(uint32_t *ring, uint64_t src_va, uint64_t dst_va, uint32_t byte_count);

uint32_t gpu_nvidia_emit_nv2d_fill(uint32_t *fifo, uint64_t dst_va, uint32_t dst_pitch,
                                   uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color_argb);
uint32_t gpu_nvidia_emit_nv2d_copy(uint32_t *fifo, uint64_t src_va, uint32_t src_pitch,
                                   uint32_t sx, uint32_t sy, uint64_t dst_va, uint32_t dst_pitch,
                                   uint32_t dx, uint32_t dy, uint32_t w, uint32_t h);

/* Fast 64-bit paired-pixel VRAM / WC primitives */
void gpu_fast_fill_argb(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                        uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb);
void gpu_fast_blit_argb(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                        uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                        const uint32_t *src, uint32_t src_pitch);
void gpu_fast_blit_argb_be(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                           uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                           const uint8_t *src_be, uint32_t src_stride);
void gpu_fast_copy_rect(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                        uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h);

/* Shadow-FB-backed zero-PCIe-read primitives (read/compose in cached RAM, stream write-only to WC VRAM) */
void gpu_shadow_fill_argb(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                          uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb);
void gpu_shadow_blit_argb(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                          uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          const uint32_t *src, uint32_t src_pitch);
void gpu_shadow_blit_argb_be(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                             uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                             const uint8_t *src_be, uint32_t src_stride);
void gpu_shadow_copy_rect(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                          uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h);

/* Global GPU info registry & telemetry */
void gpu_hw_set_info(const gpu_hw_info_t *info);
const gpu_hw_info_t *gpu_hw_get_info(void);
void gpu_hw_record_op(uint32_t op_kind, uint64_t pixels, bool hw_path);
/* op_kind: 0=fill, 1=blit, 2=copy */

#endif /* AMIGAOS68K_GPU_HW_H */
