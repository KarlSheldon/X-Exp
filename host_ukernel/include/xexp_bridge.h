#ifndef XEXP_BRIDGE_H
#define XEXP_BRIDGE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * X-Exp Native x86_64 Acceleration Bridge
 * Paravirtual MMIO register page: PV_XEXP_BASE (0xFF012000)
 *
 * Accelerates three core subsystems natively on the x86_64 host while
 * preserving 100% MC68060 / AmigaOS system-level compatibility via automatic
 * transparent fallback whenever a flag bit is disabled or the bridge is absent.
 */
#define PV_XEXP_BASE            0xFF012000U
#define PV_XEXP_MAGIC_VAL       0x58455850U /* 'XEXP' */
#define PV_XEXP_ABI_VERSION     0x00010000U

/* Register offsets from PV_XEXP_BASE */
#define PV_XEXP_MAGIC           0x00U
#define PV_XEXP_VERSION         0x04U
#define PV_XEXP_CAPS            0x08U
#define PV_XEXP_CMD             0x0CU
#define PV_XEXP_SRC_PA          0x10U
#define PV_XEXP_DST_PA          0x14U
#define PV_XEXP_ARG0            0x18U
#define PV_XEXP_ARG1            0x1CU
#define PV_XEXP_ARG2            0x20U
#define PV_XEXP_ARG3            0x24U
#define PV_XEXP_ARG4            0x28U
#define PV_XEXP_ARG5            0x2CU
#define PV_XEXP_ARG6            0x30U
#define PV_XEXP_ARG7            0x34U
#define PV_XEXP_RES             0x38U
#define PV_XEXP_FLAGS           0x3CU
#define PV_XEXP_CNT_INTUITION   0x40U
#define PV_XEXP_CNT_DATATYPES   0x44U
#define PV_XEXP_CNT_WEB         0x48U
#define PV_XEXP_PX_TOTAL_LO     0x4CU
#define PV_XEXP_BYTES_TOTAL_LO  0x50U
#define PV_XEXP_SMP_CORES       0x54U
#define PV_XEXP_SMP_WORKERS     0x58U
#define PV_XEXP_SMP_PAR_JOBS    0x5CU
#define PV_XEXP_SMP_ASYNC_FB    0x60U
#define PV_XEXP_SMP_SLICES      0x64U

/* Capability / runtime enable bits */
#define XEXP_CAP_INTUITION      (1U << 0)
#define XEXP_CAP_DATATYPES      (1U << 1)
#define XEXP_CAP_WEB            (1U << 2)
#define XEXP_CAP_STATS          (1U << 3)
#define XEXP_CAP_SMP            (1U << 4)
#define XEXP_CAP_ASYNC_FB       (1U << 5)
#define XEXP_CAP_ALL            (XEXP_CAP_INTUITION | XEXP_CAP_DATATYPES | XEXP_CAP_WEB | \
                                 XEXP_CAP_STATS | XEXP_CAP_SMP | XEXP_CAP_ASYNC_FB)

/* Command opcodes */
#define XEXP_OP_PING            0x01U
#define XEXP_OP_RESET_STATS     0x02U
#define XEXP_OP_FENCE           0x03U
#define XEXP_OP_SMP_BENCH       0x04U /* dst=optional 4x u32[cores,single_us,multi_us,ratio_x100] -> res=ratio_x100 */

/* Intuition / Graphics acceleration */
#define XEXP_OP_FILL_RECT       0x10U /* dst=argb_fb, a0=pitch_px, a1=x, a2=y, a3=w, a4=h, a5=color */
#define XEXP_OP_GRAD_RECT       0x11U /* dst=argb_fb, a0=pitch_px, a1=x, a2=y, a3=w, a4=h, a5=top, a6=bot */
#define XEXP_OP_BLIT_COPY       0x12U /* src, dst, a0=src_pitch, a1=dst_pitch, a2=w, a3=h, a4=sx, a5=sy, a6=dx, a7=dy */
#define XEXP_OP_BLIT_ALPHA      0x13U /* src, dst, a0=src_pitch, a1=dst_pitch, a2=w, a3=h, a4=sx, a5=sy, a6=dx, a7=dy */
#define XEXP_OP_BLEND_RECT      0x14U /* dst=argb_fb, a0=pitch_px, a1=x, a2=y, a3=w, a4=h, a5=argb_color */
#define XEXP_OP_XOR_RECT        0x16U /* dst=argb_fb, a0=pitch_px, a1=x, a2=y, a3=w, a4=h, a5=mask */
#define XEXP_OP_BLIT_OPAQUE_XY  0x18U /* src=argb, dst=argb_fb, a0=src_pitch, a1=dst_pitch, a2=w, a3=h, a4=dx, a5=dy */

/* DataTypes pixel/codec acceleration */
#define XEXP_OP_DT_RGB24_TO_ARGB   0x20U /* src=rgb24, dst=argb_be, a0=npixels */
#define XEXP_OP_DT_RGBA32_TO_ARGB  0x21U /* src=rgba32, dst=argb_be, a0=npixels */
#define XEXP_OP_DT_BGRA32_TO_ARGB  0x22U /* src=bgra32, dst=argb_be, a0=npixels */
#define XEXP_OP_DT_GRAY8_TO_ARGB   0x23U /* src=gray8, dst=argb_be, a0=npixels */
#define XEXP_OP_DT_CLUT8_TO_ARGB   0x24U /* src=[pal256*4|indices], dst=argb_be, a0=npixels */
#define XEXP_OP_DT_BYTERUN1        0x25U /* src=packed, dst=unpacked, a0=src_len, a1=dst_len -> res=dst_written */
#define XEXP_OP_DT_PLANAR_TO_CHUNKY 0x26U /* src=planar_rows, dst=chunky_u8, a0=width, a1=depth, a2=rowbytes */
#define XEXP_OP_DT_SCALE_BILINEAR  0x27U /* src=argb_be, dst=argb_be, a0=sw, a1=sh, a2=dw, a3=dh */
#define XEXP_OP_DT_ADLER32         0x28U /* src=bytes, a0=len, a1=init -> res=adler32 */
#define XEXP_OP_DT_CRC32           0x29U /* src=bytes, a0=len, a1=init -> res=crc32 */
#define XEXP_OP_DT_MEMCPY_FAST     0x2AU /* src, dst, a0=len -> res=len */
#define XEXP_OP_DT_SCALE_NEAREST   0x2BU /* src=argb_be, dst=argb_be, a0=sw, a1=sh, a2=dw, a3=dh */

/* Web Browser (AmigaWeb) acceleration */
#define XEXP_OP_WEB_HASH_FNV1A     0x30U /* src=bytes, a0=len, a1=seed -> res=hash */
#define XEXP_OP_WEB_LOWER_ASCII    0x31U /* src=in, dst=out (may alias), a0=len -> res=len */
#define XEXP_OP_WEB_FIND_CHAR      0x32U /* src=bytes, a0=len, a1=ch -> res=offset or 0xFFFFFFFF */
#define XEXP_OP_WEB_FIND_SUBSTR    0x33U /* src=hay, dst=needle, a0=hay_len, a1=needle_len, a2=ci -> res=offset or 0xFFFFFFFF */
#define XEXP_OP_WEB_BLIT_ALPHA_OP  0x34U /* src=argb_be, dst=argb_be, a0=npixels, a1=global_opacity_0_255 */
#define XEXP_OP_WEB_BOX_BLUR_H     0x35U /* src=argb_be, dst=argb_be, a0=w, a1=h, a2=radius */

typedef struct xexp_bridge_state {
    uint32_t flags;
    uint32_t cnt_intuition;
    uint32_t cnt_datatypes;
    uint32_t cnt_web;
    uint64_t px_total;
    uint64_t bytes_total;
} xexp_bridge_state_t;

void xexp_bridge_init(void);
const xexp_bridge_state_t *xexp_bridge_get_state(void);
void xexp_bridge_set_flags(uint32_t flags);
void xexp_bridge_reset_stats(void);

/* Pure host-side accelerated kernels operating directly on BE guest RAM pointers */
int xexp_exec_fill_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t argb);
int xexp_exec_grad_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t c_top, uint32_t c_bot);
int xexp_exec_blend_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t argb);
int xexp_exec_xor_rect(uint8_t *dst, uint32_t pitch_px, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t mask);
int xexp_exec_blit_copy(const uint8_t *src, uint8_t *dst, uint32_t src_pitch, uint32_t dst_pitch,
                        uint32_t w, uint32_t h, uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy);
int xexp_exec_blit_alpha(const uint8_t *src, uint8_t *dst, uint32_t src_pitch, uint32_t dst_pitch,
                         uint32_t w, uint32_t h, uint32_t sx, uint32_t sy, uint32_t dx, uint32_t dy);
int xexp_exec_dt_rgb24_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix);
int xexp_exec_dt_rgba32_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix);
int xexp_exec_dt_bgra32_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix);
int xexp_exec_dt_gray8_to_argb(const uint8_t *src, uint8_t *dst, uint32_t npix);
int xexp_exec_dt_clut8_to_argb(const uint8_t *pal_and_idx, uint8_t *dst, uint32_t npix);
uint32_t xexp_exec_dt_byterun1(const uint8_t *src, uint32_t slen, uint8_t *dst, uint32_t dlen);
int xexp_exec_dt_planar_to_chunky(const uint8_t *src, uint8_t *dst, uint32_t width, uint32_t depth, uint32_t rowbytes);
int xexp_exec_dt_scale_bilinear(const uint8_t *src, uint8_t *dst, uint32_t sw, uint32_t sh, uint32_t dw, uint32_t dh);
int xexp_exec_dt_scale_nearest(const uint8_t *src, uint8_t *dst, uint32_t sw, uint32_t sh, uint32_t dw, uint32_t dh);
uint32_t xexp_exec_dt_adler32(const uint8_t *src, uint32_t len, uint32_t init);
uint32_t xexp_exec_dt_crc32(const uint8_t *src, uint32_t len, uint32_t init);
uint32_t xexp_exec_web_fnv1a(const uint8_t *src, uint32_t len, uint32_t seed);
void xexp_exec_web_lower_ascii(const uint8_t *src, uint8_t *dst, uint32_t len);
uint32_t xexp_exec_web_find_char(const uint8_t *src, uint32_t len, uint8_t ch);
uint32_t xexp_exec_web_find_substr(const uint8_t *hay, uint32_t hay_len, const uint8_t *needle, uint32_t nlen, int ci);
int xexp_exec_web_blit_alpha_op(const uint8_t *src, uint8_t *dst, uint32_t npix, uint32_t opacity);
int xexp_exec_web_box_blur_h(const uint8_t *src, uint8_t *dst, uint32_t w, uint32_t h, uint32_t radius);
uint32_t xexp_exec_smp_bench(uint8_t *buf_a, uint8_t *buf_b, uint32_t w, uint32_t h,
                             uint32_t *out_single_us, uint32_t *out_multi_us);

#ifdef __cplusplus
}
#endif

#endif /* XEXP_BRIDGE_H */
