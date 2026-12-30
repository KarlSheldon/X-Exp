#ifndef XEXP_GUEST_H
#define XEXP_GUEST_H

#include <stdint.h>

#define KPV_XEXP_BASE            0xFF012000U
#define KPV_XEXP_MAGIC_VAL       0x58455850U
#define KPV_XEXP_MAGIC           0x00U
#define KPV_XEXP_VERSION         0x04U
#define KPV_XEXP_CAPS            0x08U
#define KPV_XEXP_CMD             0x0CU
#define KPV_XEXP_SRC_PA          0x10U
#define KPV_XEXP_DST_PA          0x14U
#define KPV_XEXP_ARG0            0x18U
#define KPV_XEXP_ARG1            0x1CU
#define KPV_XEXP_ARG2            0x20U
#define KPV_XEXP_ARG3            0x24U
#define KPV_XEXP_ARG4            0x28U
#define KPV_XEXP_ARG5            0x2CU
#define KPV_XEXP_ARG6            0x30U
#define KPV_XEXP_ARG7            0x34U
#define KPV_XEXP_RES             0x38U
#define KPV_XEXP_FLAGS           0x3CU
#define KPV_XEXP_CNT_INTUITION   0x40U
#define KPV_XEXP_CNT_DATATYPES   0x44U
#define KPV_XEXP_CNT_WEB         0x48U
#define KPV_XEXP_PX_TOTAL_LO     0x4CU
#define KPV_XEXP_BYTES_TOTAL_LO  0x50U
#define KPV_XEXP_SMP_CORES       0x54U
#define KPV_XEXP_SMP_WORKERS     0x58U
#define KPV_XEXP_SMP_PAR_JOBS    0x5CU
#define KPV_XEXP_SMP_ASYNC_FB    0x60U
#define KPV_XEXP_SMP_SLICES      0x64U

#define XEXP_CAP_INTUITION       (1U << 0)
#define XEXP_CAP_DATATYPES       (1U << 1)
#define XEXP_CAP_WEB             (1U << 2)
#define XEXP_CAP_STATS           (1U << 3)
#define XEXP_CAP_SMP             (1U << 4)
#define XEXP_CAP_ASYNC_FB        (1U << 5)

#define XEXP_OP_PING             0x01U
#define XEXP_OP_RESET_STATS      0x02U
#define XEXP_OP_FENCE            0x03U
#define XEXP_OP_SMP_BENCH        0x04U

#define XEXP_OP_FILL_RECT        0x10U
#define XEXP_OP_GRAD_RECT        0x11U
#define XEXP_OP_BLIT_COPY        0x12U
#define XEXP_OP_BLIT_ALPHA       0x13U
#define XEXP_OP_BLEND_RECT       0x14U
#define XEXP_OP_XOR_RECT         0x16U

#define XEXP_OP_DT_RGB24_TO_ARGB    0x20U
#define XEXP_OP_DT_RGBA32_TO_ARGB   0x21U
#define XEXP_OP_DT_BGRA32_TO_ARGB   0x22U
#define XEXP_OP_DT_GRAY8_TO_ARGB    0x23U
#define XEXP_OP_DT_CLUT8_TO_ARGB    0x24U
#define XEXP_OP_DT_BYTERUN1         0x25U
#define XEXP_OP_DT_PLANAR_TO_CHUNKY 0x26U
#define XEXP_OP_DT_SCALE_BILINEAR   0x27U
#define XEXP_OP_DT_ADLER32          0x28U
#define XEXP_OP_DT_CRC32            0x29U
#define XEXP_OP_DT_MEMCPY_FAST      0x2AU
#define XEXP_OP_DT_SCALE_NEAREST    0x2BU

#define XEXP_OP_WEB_HASH_FNV1A      0x30U
#define XEXP_OP_WEB_LOWER_ASCII     0x31U
#define XEXP_OP_WEB_FIND_CHAR       0x32U
#define XEXP_OP_WEB_FIND_SUBSTR     0x33U
#define XEXP_OP_WEB_BLIT_ALPHA_OP   0x34U
#define XEXP_OP_WEB_BOX_BLUR_H      0x35U

static inline uint32_t xexp_r32(uint32_t off) {
    return *(volatile uint32_t *)(KPV_XEXP_BASE + off);
}
static inline void xexp_w32(uint32_t off, uint32_t val) {
    *(volatile uint32_t *)(KPV_XEXP_BASE + off) = val;
}

static inline int xexp_ready(uint32_t need_cap) {
    if (xexp_r32(KPV_XEXP_MAGIC) != KPV_XEXP_MAGIC_VAL) return 0;
    return (xexp_r32(KPV_XEXP_FLAGS) & need_cap) == need_cap;
}

/* Kernel-side helper: issue a synchronous X-Exp x86_64 op on kernel pointers */
static inline uint32_t xexp_k_call(uint32_t op, const void *src, void *dst,
                                   uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3,
                                   uint32_t a4, uint32_t a5, uint32_t a6, uint32_t a7) {
    xexp_w32(KPV_XEXP_SRC_PA, (uint32_t)(uintptr_t)src);
    xexp_w32(KPV_XEXP_DST_PA, (uint32_t)(uintptr_t)dst);
    xexp_w32(KPV_XEXP_ARG0, a0);
    xexp_w32(KPV_XEXP_ARG1, a1);
    xexp_w32(KPV_XEXP_ARG2, a2);
    xexp_w32(KPV_XEXP_ARG3, a3);
    xexp_w32(KPV_XEXP_ARG4, a4);
    xexp_w32(KPV_XEXP_ARG5, a5);
    xexp_w32(KPV_XEXP_ARG6, a6);
    xexp_w32(KPV_XEXP_ARG7, a7);
    xexp_w32(KPV_XEXP_CMD, op);
    return xexp_r32(KPV_XEXP_RES);
}

#endif /* XEXP_GUEST_H */
