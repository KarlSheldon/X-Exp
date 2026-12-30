#ifndef BP7_SDK_COMMON_H
#define BP7_SDK_COMMON_H

/* Common declarations for clean-room Borland Pascal 7 / Free Pascal SDK archives.
 * Strict C11, MC68060, zero 64-bit libgcc div/mod helpers for Hunk purity. */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "bp7_rtl.h"

#ifdef BP7_TARGET_AMIGA
extern void *SysBase;
extern void *DOSBase;
extern void *GfxBase;
extern void *IntuitionBase;
extern unsigned long __amiga_lvo_call(void *base, long neg_lvo, const unsigned long *regs14);
#else
#include "amigaos68k/amiga_lvo.h"
#endif

static inline uint32_t bp7sdk_call_lvo(uint32_t base, int32_t neg_lvo, uint32_t *regs14) {
    if (!base) return 0;
    return (uint32_t)__amiga_lvo_call((void *)(uintptr_t)base, (long)neg_lvo, (const unsigned long *)regs14);
}

static inline void bp7sdk_zero_regs(uint32_t r[14]) {
    for (int i = 0; i < 14; i++) r[i] = 0;
}

static inline uint32_t bp7sdk_abs_i32(int32_t v) {
    return (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
}

static inline int32_t bp7sdk_clamp_i32(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline uint32_t bp7sdk_pack_argb(uint8_t a, uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t bp7sdk_lerp_argb(uint32_t dst, uint32_t src, uint32_t alpha) {
    uint32_t inv = 255U - alpha;
    uint32_t r = (((src >> 16) & 0xFFU) * alpha + ((dst >> 16) & 0xFFU) * inv + 127U) / 255U;
    uint32_t g = (((src >> 8) & 0xFFU) * alpha + ((dst >> 8) & 0xFFU) * inv + 127U) / 255U;
    uint32_t b = ((src & 0xFFU) * alpha + (dst & 0xFFU) * inv + 127U) / 255U;
    return 0xFF000000U | (r << 16) | (g << 8) | b;
}

/* Shared GFX LVO wrappers (used by Wave 1 & Wave 2) */
void    *bp7_gfx_open_base(void);
void     bp7_gfx_close_base(void);

#endif /* BP7_SDK_COMMON_H */
