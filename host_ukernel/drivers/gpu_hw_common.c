#include "gpu_hw.h"

/* Clean-room shared GPU hardware core (host-testable, strict C11, zero VLAs, zero GNU attributes).
 * Provides:
 *  - Intel (Gen4..Xe/Arc/Battlemage), AMD (R300..RDNA4/APUs), NVIDIA (NV04..Blackwell) classifiers
 *  - Hardware 2D blitter command-packet encoders (Intel BCS, AMD SDMA/RBBM, NVIDIA NV2D)
 *  - Fast 64-bit paired-pixel VRAM / Write-Combining fill, blit, direct BE blit, and overlap copy
 *  - Singleton GPU info & telemetry registry */

static gpu_hw_info_t g_gpu_info;

static void gpu_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    size_t i = 0;
    if (src) {
        while (i + 1 < cap && src[i]) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static inline uint32_t gpu_bswap32(uint32_t x) {
    return ((x & 0x000000FFU) << 24) |
           ((x & 0x0000FF00U) << 8)  |
           ((x & 0x00FF0000U) >> 8)  |
           ((x & 0xFF000000U) >> 24);
}

static inline uint32_t gpu_pack_px(uint32_t argb, uint32_t fmt) {
    /* BI_FB_FMT_RGBX8888 == 1, BI_FB_FMT_BGRX8888 == 0 */
    if (fmt == 1U) {
        uint32_t r = (argb >> 16) & 0xFFU;
        uint32_t g = (argb >> 8)  & 0xFFU;
        uint32_t b = argb & 0xFFU;
        return r | (g << 8) | (b << 16);
    }
    return argb & 0x00FFFFFFU;
}

/* ==================== Vendor Silicon Classifiers ==================== */

void gpu_classify_intel(uint16_t did, char *out, size_t cap, uint32_t *out_gen) {
    const char *name = "Intel Graphics";
    uint32_t gen = 0;
    uint16_t hi = (uint16_t)(did >> 8);
    if (hi == 0x29U || hi == 0x2AU) {
        name = "Intel GMA X3100/4500"; gen = 4;
    } else if (hi == 0x00U && (did == 0x0042U || did == 0x0046U)) {
        name = "Intel HD Graphics (Ironlake)"; gen = 5;
    } else if (hi == 0x01U) {
        if ((did & 0xF0U) <= 0x20U) { name = "Intel HD 2000/3000 (Sandy Bridge)"; gen = 6; }
        else { name = "Intel HD 2500/4000 (Ivy Bridge)"; gen = 7; }
    } else if (hi == 0x04U || hi == 0x0AU || hi == 0x0CU || hi == 0x0DU) {
        name = "Intel HD/Iris (Haswell)"; gen = 7;
    } else if (hi == 0x16U || hi == 0x22U) {
        name = "Intel HD/Iris (Broadwell)"; gen = 8;
    } else if (hi == 0x19U) {
        name = "Intel HD 510-580 (Skylake)"; gen = 9;
    } else if (hi == 0x59U || hi == 0x3EU || hi == 0x9BU || hi == 0x31U || hi == 0x5AU) {
        name = "Intel UHD/Iris (Gen9.5)"; gen = 9;
    } else if (hi == 0x8AU || hi == 0x45U || hi == 0x4EU) {
        name = "Intel Iris Plus (Ice Lake)"; gen = 11;
    } else if (hi == 0x9AU || hi == 0x4CU || hi == 0x46U || hi == 0xA7U || hi == 0x7DU) {
        name = "Intel Iris Xe / UHD (Gen12)"; gen = 12;
    } else if (did >= 0x5690U && did <= 0x56BFU) {
        name = "Intel Arc Alchemist (DG2)"; gen = 12;
    } else if (hi == 0xE2U) {
        name = "Intel Arc Battlemage (Xe2)"; gen = 14;
    } else if (hi == 0x64U) {
        name = "Intel Arc Lunar Lake (Xe2)"; gen = 14;
    } else {
        name = "Intel Graphics (Generic)"; gen = 9;
    }
    gpu_copy_str(out, cap, name);
    if (out_gen) *out_gen = gen;
}

void gpu_classify_amd(uint16_t did, char *out, size_t cap, uint32_t *out_gen) {
    const char *name = "AMD Radeon";
    uint32_t gen = 0;
    uint16_t hi = (uint16_t)(did >> 8);
    if (hi >= 0x41U && hi <= 0x5EU) {
        name = "AMD Radeon R300-R500"; gen = 3;
    } else if (hi >= 0x71U && hi <= 0x72U) {
        name = "AMD Radeon X1000 (R500)"; gen = 5;
    } else if (hi == 0x94U || hi == 0x95U || hi == 0x96U || hi == 0x97U) {
        name = "AMD Radeon HD 2000-4000 (TeraScale)"; gen = 6;
    } else if (hi == 0x67U && (did & 0xF0U) >= 0x80U) {
        name = "AMD Radeon Polaris (GCN 4)"; gen = 14;
    } else if (hi == 0x67U || hi == 0x68U || hi == 0x66U || hi == 0x69U) {
        name = "AMD Radeon GCN 1-3 (SI/CI/VI)"; gen = 12;
    } else if (hi == 0x68U || hi == 0x15U) {
        name = "AMD Radeon Vega APU (GCN 5)"; gen = 15;
    } else if (hi == 0x73U) {
        if ((did & 0xF0U) <= 0x1FU) { name = "AMD Radeon RX 5000 (RDNA 1)"; gen = 20; }
        else { name = "AMD Radeon RX 6000 (RDNA 2)"; gen = 21; }
    } else if (hi == 0x74U) {
        name = "AMD Radeon RX 7000 (RDNA 3)"; gen = 23;
    } else if (hi == 0x75U) {
        name = "AMD Radeon RX 9000 (RDNA 4)"; gen = 24;
    } else if (hi == 0x16U || hi == 0x19U) {
        name = "AMD Radeon Ryzen APU (RDNA 2/3)"; gen = 22;
    } else {
        name = "AMD Radeon (Generic)"; gen = 12;
    }
    gpu_copy_str(out, cap, name);
    if (out_gen) *out_gen = gen;
}

uint32_t gpu_nvidia_decode_pmc_boot0(uint32_t boot0) {
    /* PMC_BOOT_0 bits [28:20] hold architecture/chipset ID (e.g. 0x130 Pascal, 0x170 Ampere, 0x190 Ada) */
    uint32_t arch = (boot0 >> 20) & 0x1FFU;
    if (arch == 0U && boot0 != 0U) {
        /* Older pre-NV50 layout: bits [23:20] */
        arch = (boot0 >> 20) & 0x0FU;
    }
    return arch;
}

void gpu_classify_nvidia(uint16_t did, uint32_t pmc_boot0, char *out, size_t cap, uint32_t *out_arch) {
    uint32_t arch = gpu_nvidia_decode_pmc_boot0(pmc_boot0);
    const char *name = "NVIDIA GeForce";
    if (arch != 0U && arch != 0x1FFU) {
        if (arch >= 0x1B0U)      name = "NVIDIA Blackwell (NV1B0)";
        else if (arch >= 0x190U) name = "NVIDIA Ada Lovelace (NV190)";
        else if (arch >= 0x170U) name = "NVIDIA Ampere (NV170)";
        else if (arch >= 0x160U) name = "NVIDIA Turing (NV160)";
        else if (arch >= 0x140U) name = "NVIDIA Volta (NV140)";
        else if (arch >= 0x130U) name = "NVIDIA Pascal (NV130)";
        else if (arch >= 0x110U) name = "NVIDIA Maxwell (NV110)";
        else if (arch >= 0x0E0U) name = "NVIDIA Kepler (NVE0)";
        else if (arch >= 0x0C0U) name = "NVIDIA Fermi (NVC0)";
        else if (arch >= 0x050U) name = "NVIDIA Tesla (NV50)";
        else if (arch >= 0x040U) name = "NVIDIA Curie (NV40)";
        else                     name = "NVIDIA Legacy (NV04-30)";
    } else {
        uint16_t hi = (uint16_t)(did >> 8);
        if (hi == 0x2CU || hi == 0x2BU)      { name = "NVIDIA GeForce RTX 50 (Blackwell)"; arch = 0x1B0U; }
        else if (hi >= 0x26U && hi <= 0x28U) { name = "NVIDIA GeForce RTX 40 (Ada)";       arch = 0x190U; }
        else if (hi >= 0x22U && hi <= 0x25U) { name = "NVIDIA GeForce RTX 30 (Ampere)";    arch = 0x170U; }
        else if (hi >= 0x1EU && hi <= 0x21U) { name = "NVIDIA GeForce RTX 20 / GTX 16";    arch = 0x160U; }
        else if (hi >= 0x1BU && hi <= 0x1DU) { name = "NVIDIA GeForce GTX 10 (Pascal)";    arch = 0x130U; }
        else if (hi >= 0x13U && hi <= 0x17U) { name = "NVIDIA GeForce GTX 900 (Maxwell)";  arch = 0x110U; }
        else if (hi >= 0x0FU && hi <= 0x12U) { name = "NVIDIA GeForce GTX 600-700 (Kepler)"; arch = 0x0E0U; }
        else                                 { name = "NVIDIA GeForce (Generic)";          arch = 0x050U; }
    }
    gpu_copy_str(out, cap, name);
    if (out_arch) *out_arch = arch;
}

/* ==================== Clean-Room 2D Hardware Packet Encoders ==================== */

uint32_t gpu_intel_emit_xy_color_blt(uint32_t *ring, uint32_t dst_addr, uint32_t dst_pitch,
                                     uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2,
                                     uint32_t color_argb) {
    if (!ring) return 0;
    /* Gen6+ XY_COLOR_BLT (6 DWORDs): BR00 cmd, BR13 format/ROP/pitch, BR22 y1:x1, BR23 y2:x2, BR09 dst, BR16 color */
    ring[0] = INTEL_XY_COLOR_BLT_CMD;
    ring[1] = (3U << 24) | (0xF0U << 16) | (dst_pitch & 0xFFFFU); /* 32bpp | PATCOPY ROP 0xF0 | pitch */
    ring[2] = ((uint32_t)y1 << 16) | (uint32_t)x1;
    ring[3] = ((uint32_t)y2 << 16) | (uint32_t)x2;
    ring[4] = dst_addr;
    ring[5] = color_argb;
    return 6U;
}

uint32_t gpu_intel_emit_xy_src_copy_blt(uint32_t *ring, uint32_t src_addr, uint32_t src_pitch,
                                        uint16_t sx, uint16_t sy, uint32_t dst_addr, uint32_t dst_pitch,
                                        uint16_t dx, uint16_t dy, uint16_t w, uint16_t h) {
    if (!ring) return 0;
    /* Gen6+ XY_SRC_COPY_BLT (8 DWORDs): BR00, BR13, BR22 dstTL, BR23 dstBR, BR09 dst, BR26 srcTL, BR11 srcPitch, BR12 src */
    ring[0] = INTEL_XY_SRC_COPY_CMD;
    ring[1] = (3U << 24) | (0xCCU << 16) | (dst_pitch & 0xFFFFU); /* 32bpp | SRCCOPY ROP 0xCC | dst pitch */
    ring[2] = ((uint32_t)dy << 16) | (uint32_t)dx;
    ring[3] = ((uint32_t)(dy + h) << 16) | (uint32_t)(dx + w);
    ring[4] = dst_addr;
    ring[5] = ((uint32_t)sy << 16) | (uint32_t)sx;
    ring[6] = src_pitch & 0xFFFFU;
    ring[7] = src_addr;
    return 8U;
}

uint32_t gpu_intel_emit_mi_flush_dw(uint32_t *ring, uint32_t seq_addr, uint32_t seq_val) {
    if (!ring) return 0;
    ring[0] = INTEL_MI_FLUSH_DW_CMD | (1U << 14); /* post-sync write immediate dword */
    ring[1] = seq_addr & ~3U;
    ring[2] = 0U;
    ring[3] = seq_val;
    return 4U;
}

uint32_t gpu_amd_dp_gui_master_cntl(uint32_t rop3, uint32_t brush_solid, uint32_t dst_32bpp) {
    uint32_t v = ((rop3 & 0xFFU) << 16);
    if (dst_32bpp) v |= (6U << 8);      /* GMC_DST_32BPP */
    else           v |= (4U << 8);      /* GMC_DST_16BPP */
    if (brush_solid) v |= (13U << 4);   /* GMC_BRUSH_SOLID_COLOR */
    v |= (3U << 24);                    /* GMC_SRC_DATATYPE_COLOR */
    v |= (1U << 30);                    /* GMC_CLR_CMP_CNTL_DIS */
    return v;
}

uint32_t gpu_amd_emit_sdma_const_fill(uint32_t *ring, uint64_t dst_va, uint32_t byte_count, uint32_t pattern) {
    if (!ring || byte_count == 0) return 0;
    /* SDMA v2+ constant fill packet (5 DWORDs): hdr, dst_lo, dst_hi, src_data, count_bytes */
    ring[0] = AMD_SDMA_OP_CONST_FILL | (2U << 30); /* 32-bit fill size = 2 */
    ring[1] = (uint32_t)(dst_va & 0xFFFFFFFFULL);
    ring[2] = (uint32_t)(dst_va >> 32);
    ring[3] = pattern;
    ring[4] = byte_count;
    return 5U;
}

uint32_t gpu_amd_emit_sdma_copy(uint32_t *ring, uint64_t src_va, uint64_t dst_va, uint32_t byte_count) {
    if (!ring || byte_count == 0) return 0;
    /* SDMA v2+ linear copy packet (7 DWORDs): hdr, count-1, 0, src_lo, src_hi, dst_lo, dst_hi */
    ring[0] = AMD_SDMA_OP_COPY | (AMD_SDMA_SUBOP_LINEAR << 8);
    ring[1] = byte_count - 1U;
    ring[2] = 0U;
    ring[3] = (uint32_t)(src_va & 0xFFFFFFFFULL);
    ring[4] = (uint32_t)(src_va >> 32);
    ring[5] = (uint32_t)(dst_va & 0xFFFFFFFFULL);
    ring[6] = (uint32_t)(dst_va >> 32);
    return 7U;
}

static inline uint32_t nv_mthd_hdr(uint32_t method, uint32_t count, uint32_t subch) {
    /* Increasing-method GPFIFO pushbuffer header (type 2 = 0x20000000) */
    return 0x20000000U | ((count & 0x1FFFU) << 16) | ((subch & 7U) << 13) | (method & 0x1FFCU);
}

uint32_t gpu_nvidia_emit_nv2d_fill(uint32_t *fifo, uint64_t dst_va, uint32_t dst_pitch,
                                   uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color_argb) {
    if (!fifo) return 0;
    uint32_t n = 0;
    fifo[n++] = nv_mthd_hdr(NV2D_METHOD_SET_DST, 4U, 3U);
    fifo[n++] = (uint32_t)(dst_va >> 32);
    fifo[n++] = (uint32_t)(dst_va & 0xFFFFFFFFULL);
    fifo[n++] = dst_pitch;
    fifo[n++] = 0xCF; /* A8R8G8B8 */
    fifo[n++] = nv_mthd_hdr(NV2D_METHOD_SOLID_FILL, 5U, 3U);
    fifo[n++] = color_argb;
    fifo[n++] = x;
    fifo[n++] = y;
    fifo[n++] = w;
    fifo[n++] = h;
    return n;
}

uint32_t gpu_nvidia_emit_nv2d_copy(uint32_t *fifo, uint64_t src_va, uint32_t src_pitch,
                                   uint32_t sx, uint32_t sy, uint64_t dst_va, uint32_t dst_pitch,
                                   uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    if (!fifo) return 0;
    uint32_t n = 0;
    fifo[n++] = nv_mthd_hdr(NV2D_METHOD_SET_SRC, 3U, 3U);
    fifo[n++] = (uint32_t)(src_va >> 32);
    fifo[n++] = (uint32_t)(src_va & 0xFFFFFFFFULL);
    fifo[n++] = src_pitch;
    fifo[n++] = nv_mthd_hdr(NV2D_METHOD_SET_DST, 3U, 3U);
    fifo[n++] = (uint32_t)(dst_va >> 32);
    fifo[n++] = (uint32_t)(dst_va & 0xFFFFFFFFULL);
    fifo[n++] = dst_pitch;
    fifo[n++] = nv_mthd_hdr(NV2D_METHOD_BITBLT, 6U, 3U);
    fifo[n++] = dx;
    fifo[n++] = dy;
    fifo[n++] = w;
    fifo[n++] = h;
    fifo[n++] = sx;
    fifo[n++] = sy;
    return n;
}

/* ==================== Fast 64-Bit / Non-Temporal WC VRAM Primitives ==================== */

#if defined(__x86_64__) && !defined(_MSC_VER)
static inline void gpu_nt_store64(uint64_t *dst, uint64_t val) {
    __asm__ volatile("movntiq %1, (%0)" : : "r"(dst), "r"(val) : "memory");
}
static inline void gpu_nt_fence(void) {
    __asm__ volatile("sfence" : : : "memory");
}
#define GPU_USE_NT 1
#else
#define GPU_USE_NT 0
#endif

static void fast_fill_span(uint32_t *dst, uint32_t count, uint32_t px, int use_nt) {
    uint64_t p64 = ((uint64_t)px << 32) | (uint64_t)px;
    if (count > 0 && (((uintptr_t)dst) & 7U)) {
        *dst++ = px;
        count--;
    }
    uint64_t *d64 = (uint64_t *)dst;
#if GPU_USE_NT
    if (use_nt && count >= 16U) {
        while (count >= 8U) {
            gpu_nt_store64(d64 + 0, p64);
            gpu_nt_store64(d64 + 1, p64);
            gpu_nt_store64(d64 + 2, p64);
            gpu_nt_store64(d64 + 3, p64);
            d64 += 4;
            count -= 8U;
        }
    }
#else
    (void)use_nt;
#endif
    while (count >= 8U) {
        d64[0] = p64;
        d64[1] = p64;
        d64[2] = p64;
        d64[3] = p64;
        d64 += 4;
        count -= 8U;
    }
    while (count >= 4U) {
        d64[0] = p64;
        d64[1] = p64;
        d64 += 2;
        count -= 4U;
    }
    while (count >= 2U) {
        *d64++ = p64;
        count -= 2U;
    }
    if (count) *((uint32_t *)d64) = px;
}

static void fast_stream_copy_row(uint32_t *dst, const uint32_t *src, uint32_t w, int use_nt) {
    uint32_t c = 0;
    if (c < w && (((uintptr_t)dst) & 7U)) {
        dst[c] = src[c];
        c++;
    }
#if GPU_USE_NT
    if (use_nt && (w - c) >= 16U) {
        while (c + 8U <= w) {
            uint64_t v0 = (uint64_t)src[c]      | ((uint64_t)src[c + 1U] << 32);
            uint64_t v1 = (uint64_t)src[c + 2U] | ((uint64_t)src[c + 3U] << 32);
            uint64_t v2 = (uint64_t)src[c + 4U] | ((uint64_t)src[c + 5U] << 32);
            uint64_t v3 = (uint64_t)src[c + 6U] | ((uint64_t)src[c + 7U] << 32);
            gpu_nt_store64((uint64_t *)(dst + c), v0);
            gpu_nt_store64((uint64_t *)(dst + c + 2U), v1);
            gpu_nt_store64((uint64_t *)(dst + c + 4U), v2);
            gpu_nt_store64((uint64_t *)(dst + c + 6U), v3);
            c += 8U;
        }
    }
#else
    (void)use_nt;
#endif
    while (c + 2U <= w) {
        uint64_t v = (uint64_t)src[c] | ((uint64_t)src[c + 1U] << 32);
        *(uint64_t *)(dst + c) = v;
        c += 2U;
    }
    if (c < w) dst[c] = src[c];
}

void gpu_fast_fill_argb(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                        uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    if (!fb || x >= fb_w || y >= fb_h || w == 0 || h == 0) return;
    if (x + w > fb_w) w = fb_w - x;
    if (y + h > fb_h) h = fb_h - y;
    uint32_t px = gpu_pack_px(argb, fmt);
    if (x == 0 && w == fb_w && fb_pitch == fb_w) {
        fast_fill_span(fb + (size_t)y * fb_pitch, w * h, px, 1);
    } else {
        for (uint32_t r = 0; r < h; r++) {
            fast_fill_span(fb + (size_t)(y + r) * fb_pitch + x, w, px, 1);
        }
    }
#if GPU_USE_NT
    if (w >= 16U) gpu_nt_fence();
#endif
}

void gpu_fast_blit_argb(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                        uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                        const uint32_t *src, uint32_t src_pitch) {
    if (!fb || !src || x >= fb_w || y >= fb_h || w == 0 || h == 0) return;
    if (src_pitch == 0) src_pitch = w;
    if (x + w > fb_w) w = fb_w - x;
    if (y + h > fb_h) h = fb_h - y;
    for (uint32_t r = 0; r < h; r++) {
        uint32_t *dst = fb + (size_t)(y + r) * fb_pitch + x;
        const uint32_t *sr = src + (size_t)r * src_pitch;
        if (fmt != 1U) {
            uint32_t c = 0;
            if (c < w && (((uintptr_t)dst) & 7U)) { dst[c] = sr[c] & 0x00FFFFFFU; c++; }
#if GPU_USE_NT
            if ((w - c) >= 16U) {
                while (c + 8U <= w) {
                    uint64_t v0 = (uint64_t)(sr[c] & 0x00FFFFFFU)      | ((uint64_t)(sr[c + 1U] & 0x00FFFFFFU) << 32);
                    uint64_t v1 = (uint64_t)(sr[c + 2U] & 0x00FFFFFFU) | ((uint64_t)(sr[c + 3U] & 0x00FFFFFFU) << 32);
                    uint64_t v2 = (uint64_t)(sr[c + 4U] & 0x00FFFFFFU) | ((uint64_t)(sr[c + 5U] & 0x00FFFFFFU) << 32);
                    uint64_t v3 = (uint64_t)(sr[c + 6U] & 0x00FFFFFFU) | ((uint64_t)(sr[c + 7U] & 0x00FFFFFFU) << 32);
                    gpu_nt_store64((uint64_t *)(dst + c), v0);
                    gpu_nt_store64((uint64_t *)(dst + c + 2U), v1);
                    gpu_nt_store64((uint64_t *)(dst + c + 4U), v2);
                    gpu_nt_store64((uint64_t *)(dst + c + 6U), v3);
                    c += 8U;
                }
            }
#endif
            for (; c + 1U < w; c += 2U) {
                uint64_t v = ((uint64_t)(sr[c] & 0x00FFFFFFU)) |
                             ((uint64_t)(sr[c + 1U] & 0x00FFFFFFU) << 32);
                *(uint64_t *)(dst + c) = v;
            }
            if (c < w) dst[c] = sr[c] & 0x00FFFFFFU;
        } else {
            for (uint32_t c = 0; c < w; c++) dst[c] = gpu_pack_px(sr[c], fmt);
        }
    }
#if GPU_USE_NT
    if (fmt != 1U && w >= 16U) gpu_nt_fence();
#endif
}

void gpu_fast_blit_argb_be(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                           uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                           const uint8_t *src_be, uint32_t src_stride) {
    if (!fb || !src_be || x >= fb_w || y >= fb_h || w == 0 || h == 0) return;
    if (src_stride == 0) src_stride = w;
    if (x + w > fb_w) w = fb_w - x;
    if (y + h > fb_h) h = fb_h - y;
    for (uint32_t r = 0; r < h; r++) {
        uint32_t *dst = fb + (size_t)(y + r) * fb_pitch + x;
        const uint8_t *sb = src_be + (size_t)r * (size_t)src_stride * 4U;
        if (fmt != 1U) {
            uint32_t c = 0;
            if (c < w && (((uintptr_t)dst) & 7U)) {
                uint32_t raw;
                raw = *(const uint32_t *)sb;
                dst[c++] = gpu_bswap32(raw) & 0x00FFFFFFU;
                sb += 4;
            }
#if GPU_USE_NT
            if ((w - c) >= 16U) {
                while (c + 8U <= w) {
                    const uint32_t *s32 = (const uint32_t *)sb;
                    uint64_t v0 = (uint64_t)(gpu_bswap32(s32[0]) & 0x00FFFFFFU) | ((uint64_t)(gpu_bswap32(s32[1]) & 0x00FFFFFFU) << 32);
                    uint64_t v1 = (uint64_t)(gpu_bswap32(s32[2]) & 0x00FFFFFFU) | ((uint64_t)(gpu_bswap32(s32[3]) & 0x00FFFFFFU) << 32);
                    uint64_t v2 = (uint64_t)(gpu_bswap32(s32[4]) & 0x00FFFFFFU) | ((uint64_t)(gpu_bswap32(s32[5]) & 0x00FFFFFFU) << 32);
                    uint64_t v3 = (uint64_t)(gpu_bswap32(s32[6]) & 0x00FFFFFFU) | ((uint64_t)(gpu_bswap32(s32[7]) & 0x00FFFFFFU) << 32);
                    gpu_nt_store64((uint64_t *)(dst + c), v0);
                    gpu_nt_store64((uint64_t *)(dst + c + 2U), v1);
                    gpu_nt_store64((uint64_t *)(dst + c + 4U), v2);
                    gpu_nt_store64((uint64_t *)(dst + c + 6U), v3);
                    c += 8U;
                    sb += 32;
                }
            }
#endif
            for (; c + 1U < w; c += 2U) {
                const uint32_t *s32 = (const uint32_t *)sb;
                uint32_t p0 = gpu_bswap32(s32[0]) & 0x00FFFFFFU;
                uint32_t p1 = gpu_bswap32(s32[1]) & 0x00FFFFFFU;
                *(uint64_t *)(dst + c) = (uint64_t)p0 | ((uint64_t)p1 << 32);
                sb += 8;
            }
            if (c < w) {
                dst[c] = gpu_bswap32(*(const uint32_t *)sb) & 0x00FFFFFFU;
            }
        } else {
            for (uint32_t c = 0; c < w; c++) {
                uint32_t v = ((uint32_t)sb[0] << 24) | ((uint32_t)sb[1] << 16) |
                             ((uint32_t)sb[2] << 8)  | (uint32_t)sb[3];
                dst[c] = gpu_pack_px(v, fmt);
                sb += 4;
            }
        }
    }
#if GPU_USE_NT
    if (fmt != 1U && w >= 16U) gpu_nt_fence();
#endif
}

void gpu_fast_copy_rect(uint32_t *fb, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                        uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    if (!fb || w == 0 || h == 0) return;
    if (sx >= fb_w || sy >= fb_h || dx >= fb_w || dy >= fb_h) return;
    if (sx + w > fb_w) w = fb_w - sx;
    if (dx + w > fb_w) w = fb_w - dx;
    if (sy + h > fb_h) h = fb_h - sy;
    if (dy + h > fb_h) h = fb_h - dy;
    if (sx == dx && sy == dy) return;
    int rev_y = (dy > sy);
    int rev_x = (dy == sy && dx > sx);
    for (uint32_t i = 0; i < h; i++) {
        uint32_t r = rev_y ? (h - 1U - i) : i;
        const uint32_t *sr = fb + (size_t)(sy + r) * fb_pitch + sx;
        uint32_t *dr = fb + (size_t)(dy + r) * fb_pitch + dx;
        if (rev_x) {
            for (uint32_t j = w; j > 0; j--) dr[j - 1U] = sr[j - 1U];
        } else {
            fast_stream_copy_row(dr, sr, w, 0);
        }
    }
}

/* ==================== Shadow-FB Zero-PCIe-Read Primitives ==================== */

void gpu_shadow_fill_argb(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                          uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t argb) {
    if (!shadow) {
        gpu_fast_fill_argb(fb, fb_w, fb_h, fb_pitch, fmt, x, y, w, h, argb);
        return;
    }
    if (x >= fb_w || y >= fb_h || w == 0 || h == 0) return;
    if (x + w > fb_w) w = fb_w - x;
    if (y + h > fb_h) h = fb_h - y;
    uint32_t px = gpu_pack_px(argb, fmt);
    if (x == 0 && w == fb_w && fb_pitch == fb_w) {
        fast_fill_span(shadow + (size_t)y * fb_pitch, w * h, px, 0);
    } else {
        for (uint32_t r = 0; r < h; r++) {
            fast_fill_span(shadow + (size_t)(y + r) * fb_pitch + x, w, px, 0);
        }
    }
    if (fb) gpu_fast_fill_argb(fb, fb_w, fb_h, fb_pitch, fmt, x, y, w, h, argb);
}

void gpu_shadow_blit_argb(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                          uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          const uint32_t *src, uint32_t src_pitch) {
    if (!shadow) {
        gpu_fast_blit_argb(fb, fb_w, fb_h, fb_pitch, fmt, x, y, w, h, src, src_pitch);
        return;
    }
    if (!src || x >= fb_w || y >= fb_h || w == 0 || h == 0) return;
    if (src_pitch == 0) src_pitch = w;
    if (x + w > fb_w) w = fb_w - x;
    if (y + h > fb_h) h = fb_h - y;
    for (uint32_t r = 0; r < h; r++) {
        uint32_t *sd = shadow + (size_t)(y + r) * fb_pitch + x;
        const uint32_t *sr = src + (size_t)r * src_pitch;
        if (fmt != 1U) {
            fast_stream_copy_row(sd, sr, w, 0);
        } else {
            for (uint32_t c = 0; c < w; c++) sd[c] = gpu_pack_px(sr[c], fmt);
        }
        if (fb) fast_stream_copy_row(fb + (size_t)(y + r) * fb_pitch + x, sd, w, 1);
    }
#if GPU_USE_NT
    if (fb && w >= 16U) gpu_nt_fence();
#endif
}

void gpu_shadow_blit_argb_be(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                             uint32_t fmt, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                             const uint8_t *src_be, uint32_t src_stride) {
    if (!shadow) {
        gpu_fast_blit_argb_be(fb, fb_w, fb_h, fb_pitch, fmt, x, y, w, h, src_be, src_stride);
        return;
    }
    if (!src_be || x >= fb_w || y >= fb_h || w == 0 || h == 0) return;
    if (src_stride == 0) src_stride = w;
    if (x + w > fb_w) w = fb_w - x;
    if (y + h > fb_h) h = fb_h - y;
    for (uint32_t r = 0; r < h; r++) {
        uint32_t *sd = shadow + (size_t)(y + r) * fb_pitch + x;
        const uint8_t *sb = src_be + (size_t)r * (size_t)src_stride * 4U;
        if (fmt != 1U) {
            const uint32_t *s32 = (const uint32_t *)sb;
            uint32_t c = 0;
            for (; c + 1U < w; c += 2U) {
                uint32_t p0 = gpu_bswap32(s32[c]) & 0x00FFFFFFU;
                uint32_t p1 = gpu_bswap32(s32[c + 1U]) & 0x00FFFFFFU;
                *(uint64_t *)(sd + c) = (uint64_t)p0 | ((uint64_t)p1 << 32);
            }
            if (c < w) sd[c] = gpu_bswap32(s32[c]) & 0x00FFFFFFU;
        } else {
            for (uint32_t c = 0; c < w; c++) {
                uint32_t v = ((uint32_t)sb[0] << 24) | ((uint32_t)sb[1] << 16) |
                             ((uint32_t)sb[2] << 8)  | (uint32_t)sb[3];
                sd[c] = gpu_pack_px(v, fmt);
                sb += 4;
            }
        }
        if (fb) fast_stream_copy_row(fb + (size_t)(y + r) * fb_pitch + x, sd, w, 1);
    }
#if GPU_USE_NT
    if (fb && w >= 16U) gpu_nt_fence();
#endif
}

void gpu_shadow_copy_rect(uint32_t *fb, uint32_t *shadow, uint32_t fb_w, uint32_t fb_h, uint32_t fb_pitch,
                          uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h) {
    if (!shadow) {
        gpu_fast_copy_rect(fb, fb_w, fb_h, fb_pitch, sx, sy, dx, dy, w, h);
        return;
    }
    if (w == 0 || h == 0) return;
    if (sx >= fb_w || sy >= fb_h || dx >= fb_w || dy >= fb_h) return;
    if (sx + w > fb_w) w = fb_w - sx;
    if (dx + w > fb_w) w = fb_w - dx;
    if (sy + h > fb_h) h = fb_h - sy;
    if (dy + h > fb_h) h = fb_h - dy;
    if (sx == dx && sy == dy) return;
    int rev_y = (dy > sy);
    int rev_x = (dy == sy && dx > sx);
    /* 1. Copy strictly inside L1/L2/L3-cached system RAM (ZERO PCIe VRAM reads!) */
    for (uint32_t i = 0; i < h; i++) {
        uint32_t r = rev_y ? (h - 1U - i) : i;
        const uint32_t *sr = shadow + (size_t)(sy + r) * fb_pitch + sx;
        uint32_t *dr = shadow + (size_t)(dy + r) * fb_pitch + dx;
        if (rev_x) {
            for (uint32_t j = w; j > 0; j--) dr[j - 1U] = sr[j - 1U];
        } else {
            fast_stream_copy_row(dr, sr, w, 0);
        }
    }
    /* 2. Stream ONLY the dirty destination rectangle write-only to PAT-WC GPU BAR */
    if (fb) {
        for (uint32_t r = 0; r < h; r++) {
            const uint32_t *sr = shadow + (size_t)(dy + r) * fb_pitch + dx;
            uint32_t *vr = fb + (size_t)(dy + r) * fb_pitch + dx;
            fast_stream_copy_row(vr, sr, w, 1);
        }
#if GPU_USE_NT
        if (w >= 16U) gpu_nt_fence();
#endif
    }
}

/* ==================== Singleton Registry & Telemetry ==================== */

void gpu_hw_set_info(const gpu_hw_info_t *info) {
    if (!info) return;
    uint64_t fills = g_gpu_info.fills;
    uint64_t blits = g_gpu_info.blits;
    uint64_t copies = g_gpu_info.copies;
    uint64_t hw_ops = g_gpu_info.hw_ops;
    uint64_t pixels = g_gpu_info.pixels;
    g_gpu_info = *info;
    if (info->fills == 0 && fills)   g_gpu_info.fills = fills;
    if (info->blits == 0 && blits)   g_gpu_info.blits = blits;
    if (info->copies == 0 && copies) g_gpu_info.copies = copies;
    if (info->hw_ops == 0 && hw_ops) g_gpu_info.hw_ops = hw_ops;
    if (info->pixels == 0 && pixels) g_gpu_info.pixels = pixels;
}

const gpu_hw_info_t *gpu_hw_get_info(void) {
    return &g_gpu_info;
}

void gpu_hw_record_op(uint32_t op_kind, uint64_t pixels, bool hw_path) {
    if (op_kind == 0U)      g_gpu_info.fills++;
    else if (op_kind == 1U) g_gpu_info.blits++;
    else if (op_kind == 2U) g_gpu_info.copies++;
    if (hw_path) g_gpu_info.hw_ops++;
    g_gpu_info.pixels += pixels;
}
