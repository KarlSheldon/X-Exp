#include "m68060.h"

/* Clean-room Motorola MC68060 -> x86_64 Dynamic Recompiler (JIT Fast-Path)
 * Freestanding-safe (zero libc calls, zero SSE/x87), supports System V AMD64,
 * Windows x64, and bare-metal UEFI x86_64 microkernel arenas. */

#if defined(__x86_64__) || defined(_M_X64)

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define JIT_ABI_WIN64 1
#elif defined(__STDC_HOSTED__) && (__STDC_HOSTED__ == 1) && (defined(__unix__) || defined(__APPLE__))
#include <sys/mman.h>
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
#define JIT_ABI_SYSV 1
#define JIT_USE_MMAP 1
#else
#define JIT_ABI_SYSV 1
#endif

#if defined(_MSC_VER) && !defined(__clang__)
static_assert(sizeof(m68k_atc_entry_t) == 24, "m68k_atc_entry_t must be 24 bytes");
static_assert(sizeof(fp80_t) == 16, "fp80_t must be 16 bytes");
static_assert(offsetof(fp80_t, mant) == 0, "fp80_t.mant must be at offset 0");
static_assert(offsetof(fp80_t, exp_sign) == 8, "fp80_t.exp_sign must be at offset 8");
#else
_Static_assert(sizeof(m68k_atc_entry_t) == 24, "m68k_atc_entry_t must be 24 bytes");
_Static_assert(sizeof(fp80_t) == 16, "fp80_t must be 16 bytes");
_Static_assert(offsetof(fp80_t, mant) == 0, "fp80_t.mant must be at offset 0");
_Static_assert(offsetof(fp80_t, exp_sign) == 8, "fp80_t.exp_sign must be at offset 8");
#endif

#define JIT_CACHE_SETS    8192U
#define JIT_CACHE_WAYS    4U
#define JIT_CACHE_SLOTS   (JIT_CACHE_SETS * JIT_CACHE_WAYS) /* 32768 */
#define JIT_MAX_CHAINS    2U
#define JIT_MAX_EDGES     (JIT_CACHE_SLOTS * JIT_MAX_CHAINS) /* 65536 */
#define JIT_NONE          0xFFFFU
#define JIT_NO_EDGE       0xFFFFFFFFU
#define JIT_MAX_PAGES     131072U /* 512 MiB physical range @ 4 KiB */
#define JIT_MAX_INSNS     64U
#define JIT_MAX_BAILS     256U
#define JIT_CODE_CAP_BIG  (64U * 1024U * 1024U)
#define JIT_CODE_CAP_MED  (16U * 1024U * 1024U)
#define JIT_CODE_CAP_SML  (4U * 1024U * 1024U)
#define JIT_CODE_HEADROOM 16384U
#define JIT_LOOP_BUDGET   65536ULL

typedef uint64_t (*jit_block_fn_t)(m68060_cpu_t *cpu, uint64_t max_insns);

typedef struct {
    uint32_t jmp_off;     /* offset of E9 rel32 operand from code_buf */
    uint32_t orig_rel32;  /* original rel32 to local exit stub */
    uint32_t target_va;   /* guest target VA */
    uint16_t target_slot; /* JIT_NONE if unpatched */
    uint8_t  cross_page;  /* 1 if (target_va>>12) != (src.va_pc>>12) */
    uint8_t  pad;
} jit_chain_out_t;

typedef struct {
    uint32_t        va_pc;
    uint32_t        pa_pc;
    uint32_t        pa_min;
    uint32_t        pa_end;
    uint16_t        insn_count;
    uint16_t        fpu_count;
    uint8_t         is_super;
    uint8_t         valid;
    uint8_t         chain_count;
    uint8_t         pad;
    jit_block_fn_t  fn;
    uint8_t        *body; /* chained entry (RBX/R12/R13/R14/R15 live, RSP aligned) */
    jit_chain_out_t chains[JIT_MAX_CHAINS];
} jit_slot_t;

typedef struct {
    uint32_t patch_off;   /* offset of rel32 inside code buffer */
    uint32_t cur_va;      /* faulting/bailing instruction VA */
    uint16_t insns_done;  /* instructions completed strictly prior */
} jit_bail_t;

typedef struct {
    uint32_t jmp_off;     /* offset of E9 rel32 operand inside em.buf */
    uint32_t target_va;
} emit_chain_t;

struct m68k_jit {
    uint8_t         *arena_base;
    size_t           arena_size;
    uint8_t         *code_buf;
    size_t           code_cap;
    size_t           code_pos;
    bool             owned_by_os;
    uint32_t         hot_thresh; /* default 1 so unit tests JIT immediately */
    uint32_t         active_user_urp;
    uint32_t         user_xpage_chains;
    uint16_t         last_slot_idx;
    uint8_t          last_slot_valid;
    uint8_t          pad0;
    m68k_jit_stats_t stats;
    jit_slot_t       slots[JIT_CACHE_SETS][JIT_CACHE_WAYS];
    uint8_t          way_rr[JIT_CACHE_SETS];
    uint8_t          hot_cnt[JIT_CACHE_SETS];
    uint32_t         bad_va[JIT_CACHE_SETS];
    uint32_t         bad_pa[JIT_CACHE_SETS];
    uint8_t          bad_sup[JIT_CACHE_SETS];
    uint8_t          bad_valid[JIT_CACHE_SETS];
    uint16_t         page_head[JIT_MAX_PAGES];
    uint16_t         slot_next[JIT_CACHE_SLOTS];
    uint16_t         slot_prev[JIT_CACHE_SLOTS];
    uint32_t         chain_in_head[JIT_CACHE_SLOTS];
    uint32_t         chain_in_prev[JIT_MAX_EDGES];
    uint32_t         chain_in_next[JIT_MAX_EDGES];
    uint32_t         xpage_edges[JIT_MAX_EDGES];
    uint32_t         xpage_pos[JIT_MAX_EDGES];
    uint8_t          code_page_bitmap[JIT_MAX_PAGES / 8U];
    struct { uint32_t va; uint32_t pad; uint8_t *body; } ibtc[2][256];
    jit_bail_t       bails[JIT_MAX_BAILS];
    uint8_t          tmp_code[JIT_CODE_HEADROOM];
};

static void jit_zero(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    while (n > 0 && ((uintptr_t)p & 7U)) { *p++ = 0; n--; }
    uint64_t *q = (uint64_t *)(void *)p;
    size_t nq = n >> 3;
    for (size_t i = 0; i < nq; i++) q[i] = 0ULL;
    p += nq << 3;
    for (size_t i = nq << 3; i < n; i++) *p++ = 0;
}

static void jit_fill_ff(void *dst, size_t n) {
    uint8_t *p = (uint8_t *)dst;
    while (n > 0 && ((uintptr_t)p & 7U)) { *p++ = 0xFFU; n--; }
    uint64_t *q = (uint64_t *)(void *)p;
    size_t nq = n >> 3;
    const uint64_t ff = 0xFFFFFFFFFFFFFFFFULL;
    for (size_t i = 0; i < nq; i++) q[i] = ff;
    p += nq << 3;
    for (size_t i = nq << 3; i < n; i++) *p++ = 0xFFU;
}

static inline void jit_icache_flush(void *addr, size_t n) {
#if defined(_WIN32)
    FlushInstructionCache(GetCurrentProcess(), addr, n);
#else
    (void)addr; (void)n;
#endif
}

static size_t align_4k(size_t v) {
    return (v + 4095U) & ~(size_t)4095U;
}

static inline uint32_t jit_hash(uint32_t va_pc, uint32_t pa_pc, uint8_t is_super) {
    uint32_t h = ((va_pc >> 1) * 2654435761U) ^
                 ((pa_pc >> 1) * 2246822519U) ^
                 (is_super ? 0x9E3779B9U : 0U);
    return (h ^ (h >> 13)) & (JIT_CACHE_SETS - 1U);
}

static inline uint32_t rd_be16(const uint8_t *p) {
    return ((uint32_t)p[0] << 8) | (uint32_t)p[1];
}

static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static inline uint32_t off_d(int r) {
    return (uint32_t)(offsetof(m68060_cpu_t, d) + (size_t)r * 4U);
}

static inline uint32_t off_a(int r) {
    return (uint32_t)(offsetof(m68060_cpu_t, a) + (size_t)r * 4U);
}

static inline uint32_t off_fp(int r) {
    return (uint32_t)(offsetof(m68060_cpu_t, fp) + (size_t)r * 16U);
}

#define OFF_PC       ((uint32_t)offsetof(m68060_cpu_t, pc))
#define OFF_SR       ((uint32_t)offsetof(m68060_cpu_t, sr))
#define OFF_FPSR     ((uint32_t)offsetof(m68060_cpu_t, fpsr))
#define OFF_FPIAR    ((uint32_t)offsetof(m68060_cpu_t, fpiar))
#define OFF_ATC_TAG  ((uint32_t)offsetof(m68k_atc_entry_t, va_tag))
#define OFF_ATC_PTR  ((uint32_t)offsetof(m68k_atc_entry_t, host_ptr))
#define OFF_ATC_FLG  ((uint32_t)offsetof(m68k_atc_entry_t, flags))

/* x86_64 registers */
enum {
    XR_RAX = 0, XR_RCX = 1, XR_RDX = 2, XR_RBX = 3,
    XR_RSP = 4, XR_RBP = 5, XR_RSI = 6, XR_RDI = 7,
    XR_R8  = 8, XR_R9  = 9, XR_R10 = 10, XR_R11 = 11,
    XR_R12 = 12, XR_R13 = 13, XR_R14 = 14, XR_R15 = 15
};

/* Code buffer emitter */
typedef struct {
    uint8_t      *buf;
    size_t        cap;
    size_t        pos;
    bool          overflow;
    jit_bail_t   *bails;
    uint32_t      bail_count;
    uint32_t      cur_va;
    uint16_t      insns_done;
    int8_t        hot_reg[3];     /* -1 or 0..7 (Dn) / 8..15 (An) mapped to EBP/ESI/EDI */
    uint8_t       hot_dirty_mask; /* bit k set if hot_reg[k] is written in this block */
    emit_chain_t  chains[JIT_MAX_CHAINS];
    uint8_t       chain_count;
} emit_t;

static inline void em8(emit_t *e, uint8_t v) {
    if (e->pos < e->cap) e->buf[e->pos++] = v;
    else e->overflow = true;
}

static inline void em32(emit_t *e, uint32_t v) {
    em8(e, (uint8_t)(v & 0xFFU));
    em8(e, (uint8_t)((v >> 8) & 0xFFU));
    em8(e, (uint8_t)((v >> 16) & 0xFFU));
    em8(e, (uint8_t)((v >> 24) & 0xFFU));
}

static inline void patch_rel32(emit_t *e, uint32_t patch_off, uint32_t target_off) {
    if ((size_t)patch_off + 4U > e->cap) return;
    int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(patch_off + 4U));
    uint32_t u = (uint32_t)rel;
    e->buf[patch_off + 0] = (uint8_t)(u & 0xFFU);
    e->buf[patch_off + 1] = (uint8_t)((u >> 8) & 0xFFU);
    e->buf[patch_off + 2] = (uint8_t)((u >> 16) & 0xFFU);
    e->buf[patch_off + 3] = (uint8_t)((u >> 24) & 0xFFU);
}

static inline void em_rex(emit_t *e, int w, int r, int x, int b) {
    uint8_t rex = (uint8_t)(0x40U | (w ? 8U : 0U) | ((r & 8) ? 4U : 0U) |
                            ((x & 8) ? 2U : 0U) | ((b & 8) ? 1U : 0U));
    if (rex != 0x40U) em8(e, rex);
}

static inline void em_rex_byte(emit_t *e, int r, int b) {
    uint8_t rex = (uint8_t)(0x40U | ((r & 8) ? 4U : 0U) | ((b & 8) ? 1U : 0U));
    if (rex != 0x40U || r >= 4 || b >= 4) em8(e, rex);
}

/* Only use base regs RBX/R10/R11/R14/R15 so (base & 7) is never 4 or 5 */
static void em_modrm_mem(emit_t *e, int reg, int base, int32_t disp) {
    int rm = base & 7;
    int rg = reg & 7;
    if (disp == 0) {
        em8(e, (uint8_t)((rg << 3) | rm));
    } else if (disp >= -128 && disp <= 127) {
        em8(e, (uint8_t)(0x40U | (rg << 3) | rm));
        em8(e, (uint8_t)(int8_t)disp);
    } else {
        em8(e, (uint8_t)(0x80U | (rg << 3) | rm));
        em32(e, (uint32_t)disp);
    }
}

static inline void em_push(emit_t *e, int r) {
    if (r >= 8) em8(e, 0x41);
    em8(e, (uint8_t)(0x50 + (r & 7)));
}

static inline void em_pop(emit_t *e, int r) {
    if (r >= 8) em8(e, 0x41);
    em8(e, (uint8_t)(0x58 + (r & 7)));
}

static void em_mov_rr64(emit_t *e, int dst, int src) {
    em_rex(e, 1, src, 0, dst);
    em8(e, 0x89);
    em8(e, (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7)));
}

static void em_mov_rr32(emit_t *e, int dst, int src) {
    em_rex(e, 0, src, 0, dst);
    em8(e, 0x89);
    em8(e, (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7)));
}

static void em_mov_r32_imm(emit_t *e, int dst, uint32_t imm) {
    if (imm == 0) {
        em_rex(e, 0, dst, 0, dst);
        em8(e, 0x31);
        em8(e, (uint8_t)(0xC0 | ((dst & 7) << 3) | (dst & 7)));
        return;
    }
    em_rex(e, 0, 0, 0, dst);
    em8(e, (uint8_t)(0xB8 + (dst & 7)));
    em32(e, imm);
}

static void em_load_mem(emit_t *e, int dst, int base, int32_t disp, int sz) {
    if (sz == 1) {
        em_rex(e, 0, dst, 0, base);
        em8(e, 0x0F); em8(e, 0xB6);
        em_modrm_mem(e, dst, base, disp);
    } else if (sz == 2) {
        em_rex(e, 0, dst, 0, base);
        em8(e, 0x0F); em8(e, 0xB7);
        em_modrm_mem(e, dst, base, disp);
    } else if (sz == 4) {
        em_rex(e, 0, dst, 0, base);
        em8(e, 0x8B);
        em_modrm_mem(e, dst, base, disp);
    } else {
        em_rex(e, 1, dst, 0, base);
        em8(e, 0x8B);
        em_modrm_mem(e, dst, base, disp);
    }
}

static void em_load_mem_s(emit_t *e, int dst, int base, int32_t disp, int sz) {
    if (sz == 1) {
        em_rex(e, 0, dst, 0, base);
        em8(e, 0x0F); em8(e, 0xBE);
        em_modrm_mem(e, dst, base, disp);
    } else if (sz == 2) {
        em_rex(e, 0, dst, 0, base);
        em8(e, 0x0F); em8(e, 0xBF);
        em_modrm_mem(e, dst, base, disp);
    } else {
        em_load_mem(e, dst, base, disp, 4);
    }
}

static void em_store_mem(emit_t *e, int base, int32_t disp, int src, int sz) {
    if (sz == 1) {
        em_rex_byte(e, src, base);
        em8(e, 0x88);
        em_modrm_mem(e, src, base, disp);
    } else if (sz == 2) {
        em8(e, 0x66);
        em_rex(e, 0, src, 0, base);
        em8(e, 0x89);
        em_modrm_mem(e, src, base, disp);
    } else {
        em_rex(e, 0, src, 0, base);
        em8(e, 0x89);
        em_modrm_mem(e, src, base, disp);
    }
}

static void em_store_mem_imm32(emit_t *e, int base, int32_t disp, uint32_t imm) {
    em_rex(e, 0, 0, 0, base);
    em8(e, 0xC7);
    em_modrm_mem(e, 0, base, disp);
    em32(e, imm);
}

static void em_add_mem32_imm(emit_t *e, int base, int32_t disp, int32_t imm) {
    if (imm == 0) return;
    em_rex(e, 0, 0, 0, base);
    if (imm >= -128 && imm <= 127) {
        em8(e, 0x83);
        em_modrm_mem(e, 0, base, disp);
        em8(e, (uint8_t)(int8_t)imm);
    } else {
        em8(e, 0x81);
        em_modrm_mem(e, 0, base, disp);
        em32(e, (uint32_t)imm);
    }
}

static void em_lea_base_disp(emit_t *e, int dst, int base, int32_t disp) {
    em_rex(e, 1, dst, 0, base);
    em8(e, 0x8D);
    em_modrm_mem(e, dst, base, disp);
}

static uint32_t em_jcc_rel32(emit_t *e, uint8_t cc2) {
    em8(e, 0x0F); em8(e, cc2);
    uint32_t p = (uint32_t)e->pos;
    em32(e, 0);
    return p;
}

static uint32_t em_jmp_rel32(emit_t *e) {
    em8(e, 0xE9);
    uint32_t p = (uint32_t)e->pos;
    em32(e, 0);
    return p;
}

static bool em_add_bail(emit_t *e, uint32_t patch_off) {
    if (e->bail_count >= JIT_MAX_BAILS) {
        e->overflow = true;
        return false;
    }
    e->bails[e->bail_count].patch_off = patch_off;
    e->bails[e->bail_count].cur_va = e->cur_va;
    e->bails[e->bail_count].insns_done = e->insns_done;
    e->bail_count++;
    return true;
}

/* Inline x86_64 ATC fast-path lookup.
 * Input: guest VA in EAX. Clobbers: EAX, R8, R9, R10, R11. Preserves: ECX, EDX.
 * Output: host RAM pointer in R10. Bails out cleanly before commit on miss/COW/MMIO/JIT_CODE. */
static void em_atc_lookup(emit_t *e, int sz, bool is_write, uint8_t is_super) {
    /* mov r9d, eax; and r9d, 0xFFF */
    em8(e, 0x41); em8(e, 0x89); em8(e, 0xC1);
    em8(e, 0x41); em8(e, 0x81); em8(e, 0xE1); em32(e, 0x00000FFFU);
    /* cross-page split check */
    if (sz > 1) {
        /* cmp r9d, (4096 - sz); ja bail */
        em8(e, 0x41); em8(e, 0x81); em8(e, 0xF9); em32(e, (uint32_t)(4096 - sz));
        em_add_bail(e, em_jcc_rel32(e, 0x87));
    }
    /* mov r10d, eax; and r10d, 0xFFFFF000 */
    em8(e, 0x41); em8(e, 0x89); em8(e, 0xC2);
    em8(e, 0x41); em8(e, 0x81); em8(e, 0xE2); em32(e, 0xFFFFF000U);
    /* shr eax, 12; and eax, 0xFFF; mov r11d, eax */
    em8(e, 0xC1); em8(e, 0xE8); em8(e, 12);
    em8(e, 0x25); em32(e, 0x00000FFFU);
    em8(e, 0x41); em8(e, 0x89); em8(e, 0xC3);
    /* r11 = &atc[sup][idx] (entry size == 24 = 3 * 8) */
    em8(e, 0x4F); em8(e, 0x8D); em8(e, 0x1C); em8(e, 0x5B); /* lea r11, [r11 + r11*2] */
    em8(e, 0x49); em8(e, 0xC1); em8(e, 0xE3); em8(e, 3);    /* shl r11, 3 */
    em8(e, 0x4D); em8(e, 0x01); em8(e, is_write ? 0xFB : 0xF3); /* add r11, r15/r14 */

    /* flags check */
    uint8_t mask = (uint8_t)(ATC_VALID | ATC_MMIO | (is_super ? 0U : ATC_SUPERV) |
                             (is_write ? (ATC_WP | ATC_JIT_CODE) : 0U));
    em_load_mem(e, XR_RAX, XR_R11, (int32_t)OFF_ATC_FLG, 1);
    em8(e, 0x24); em8(e, mask);            /* and al, mask */
    em8(e, 0x3C); em8(e, (uint8_t)ATC_VALID); /* cmp al, ATC_VALID */
    em_add_bail(e, em_jcc_rel32(e, 0x85)); /* jne bail */

    /* va_tag check: cmp dword ptr [r11 + OFF_ATC_TAG], r10d */
    em8(e, 0x45); em8(e, 0x39); em_modrm_mem(e, XR_R10, XR_R11, (int32_t)OFF_ATC_TAG);
    em_add_bail(e, em_jcc_rel32(e, 0x85)); /* jne bail */

    /* host_ptr is guaranteed non-NULL when (flags & (ATC_VALID | ATC_MMIO)) == ATC_VALID */
    em_load_mem(e, XR_R10, XR_R11, (int32_t)OFF_ATC_PTR, 8);
    /* add r10, r9 */
    em8(e, 0x4D); em8(e, 0x01); em8(e, 0xCA);
}

/* Load big-endian [r10 + disp] into dst (RAX/RCX), zero-extended */
static void em_be_read_r10_disp(emit_t *e, int dst, int32_t disp, int sz) {
    em_load_mem(e, dst, XR_R10, disp, sz);
    if (sz == 2) {
        /* rol dst16, 8 */
        em8(e, 0x66);
        em_rex(e, 0, 0, 0, dst);
        em8(e, 0xC1); em8(e, (uint8_t)(0xC0 | (dst & 7))); em8(e, 8);
    } else if (sz == 4) {
        /* bswap dst32 */
        em_rex(e, 0, 0, 0, dst);
        em8(e, 0x0F); em8(e, (uint8_t)(0xC8 + (dst & 7)));
    }
}

static void em_be_read_r10(emit_t *e, int dst, int sz) {
    em_be_read_r10_disp(e, dst, 0, sz);
}

/* Store big-endian ECX into [r10 + disp] (clobbers ECX for sz=2/4) */
static void em_be_write_r10_ecx_disp(emit_t *e, int32_t disp, int sz) {
    if (sz == 2) {
        em8(e, 0x66); em8(e, 0xC1); em8(e, 0xC1); em8(e, 8); /* rol cx, 8 */
    } else if (sz == 4) {
        em8(e, 0x0F); em8(e, 0xC9); /* bswap ecx */
    }
    em_store_mem(e, XR_R10, disp, XR_RCX, sz);
}

static void em_be_write_r10_ecx(emit_t *e, int sz) {
    em_be_write_r10_ecx_disp(e, 0, sz);
}

static void em_alu_rr(emit_t *e, int alu_op, int sz, int dst, int src);
static void em_alu_r_imm(emit_t *e, int alu_op, int sz, int dst, uint32_t imm);

/* Update cpu->sr from live x86 CF/OF/ZF/SF using single 1-byte load/store on [rbx+OFF_SR].
 * Clobbers RAX/RCX/RDX/R8/R9. */
static void em_ccr_from_flags(emit_t *e, bool set_x, bool keep_v_zero) {
    em8(e, 0x0F); em8(e, 0x92); em8(e, 0xC0);             /* setc al */
    if (!keep_v_zero) {
        em8(e, 0x0F); em8(e, 0x90); em8(e, 0xC1);         /* seto cl */
    }
    em8(e, 0x0F); em8(e, 0x94); em8(e, 0xC2);             /* setz dl */
    em8(e, 0x41); em8(e, 0x0F); em8(e, 0x98); em8(e, 0xC0); /* sets r8b */

    em8(e, 0x0F); em8(e, 0xB6); em8(e, 0xC0);             /* movzx eax, al */
    if (!keep_v_zero) {
        em8(e, 0x0F); em8(e, 0xB6); em8(e, 0xC9);         /* movzx ecx, cl */
    }
    em8(e, 0x0F); em8(e, 0xB6); em8(e, 0xD2);             /* movzx edx, dl */
    em8(e, 0x45); em8(e, 0x0F); em8(e, 0xB6); em8(e, 0xC0); /* movzx r8d, r8b */

    if (set_x) {
        em_mov_rr32(e, XR_R9, XR_RAX);                    /* mov r9d, eax */
        em8(e, 0x41); em8(e, 0xC1); em8(e, 0xE1); em8(e, 4); /* shl r9d, 4 (X) */
        em8(e, 0x44); em8(e, 0x09); em8(e, 0xC8);         /* or eax, r9d */
    }
    if (!keep_v_zero) {
        em8(e, 0x8D); em8(e, 0x04); em8(e, 0x48);         /* lea eax, [rax + rcx*2] (V) */
    }
    em8(e, 0x8D); em8(e, 0x04); em8(e, 0x90);             /* lea eax, [rax + rdx*4] (Z) */
    em8(e, 0x42); em8(e, 0x8D); em8(e, 0x04); em8(e, 0xC0); /* lea eax, [rax + r8*8] (N) */

    em_load_mem(e, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
    em_alu_r_imm(e, 4, 4, XR_RCX, set_x ? 0xE0U : 0xF0U);
    em_alu_rr(e, 1, 4, XR_RCX, XR_RAX);
    em_store_mem(e, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
}

/* Set N,Z from EAX (size sz), clear V,C, preserve X. Clobbers RAX, RCX, RDX. */
static void em_ccr_nz(emit_t *e, int sz) {
    if (sz == 1) { em8(e, 0x84); em8(e, 0xC0); }             /* test al, al */
    else if (sz == 2) { em8(e, 0x66); em8(e, 0x85); em8(e, 0xC0); } /* test ax, ax */
    else { em8(e, 0x85); em8(e, 0xC0); }                     /* test eax, eax */

    em8(e, 0x0F); em8(e, 0x94); em8(e, 0xC2);                /* setz dl */
    em8(e, 0x0F); em8(e, 0x98); em8(e, 0xC0);                /* sets al */
    em8(e, 0x0F); em8(e, 0xB6); em8(e, 0xD2);                /* movzx edx, dl */
    em8(e, 0x0F); em8(e, 0xB6); em8(e, 0xC0);                /* movzx eax, al */
    em8(e, 0xC1); em8(e, 0xE0); em8(e, 3);                   /* shl eax, 3 (N) */
    em8(e, 0x8D); em8(e, 0x04); em8(e, 0x90);                /* lea eax, [rax + rdx*4] (Z) */
    em_load_mem(e, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
    em_alu_r_imm(e, 4, 4, XR_RCX, 0xF0U);
    em_alu_rr(e, 1, 4, XR_RCX, XR_RAX);
    em_store_mem(e, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
}

static void em_ccr_clr_z(emit_t *e) {
    em_load_mem(e, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
    em_alu_r_imm(e, 4, 4, XR_RCX, 0xF0U);
    em_alu_r_imm(e, 1, 4, XR_RCX, M68K_SR_Z);
    em_store_mem(e, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
}

/* Add/sub/logic between registers (op: 0=add, 1=or, 2=adc, 3=sbb, 4=and, 5=sub, 6=xor, 7=cmp) */
static void em_alu_rr(emit_t *e, int alu_op, int sz, int dst, int src) {
    static const uint8_t opc32[8] = { 0x01, 0x09, 0x11, 0x19, 0x21, 0x29, 0x31, 0x39 };
    uint8_t op = opc32[alu_op & 7];
    if (sz == 1) {
        em_rex_byte(e, src, dst);
        em8(e, (uint8_t)(op - 1));
    } else if (sz == 2) {
        em8(e, 0x66);
        em_rex(e, 0, src, 0, dst);
        em8(e, op);
    } else {
        em_rex(e, 0, src, 0, dst);
        em8(e, op);
    }
    em8(e, (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7)));
}

/* Direct ALU with immediate (op: 0=add, 1=or, 4=and, 5=sub, 6=xor, 7=cmp) */
static void em_alu_r_imm(emit_t *e, int alu_op, int sz, int dst, uint32_t imm) {
    int ext = alu_op & 7;
    if (sz == 1) {
        em_rex_byte(e, 0, dst);
        em8(e, 0x80);
        em8(e, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
        em8(e, (uint8_t)(imm & 0xFFU));
    } else if (sz == 2) {
        em8(e, 0x66);
        em_rex(e, 0, 0, 0, dst);
        int16_t simm = (int16_t)(imm & 0xFFFFU);
        if (simm >= -128 && simm <= 127) {
            em8(e, 0x83);
            em8(e, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
            em8(e, (uint8_t)(int8_t)simm);
        } else {
            em8(e, 0x81);
            em8(e, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
            em8(e, (uint8_t)(imm & 0xFFU));
            em8(e, (uint8_t)((imm >> 8) & 0xFFU));
        }
    } else {
        em_rex(e, 0, 0, 0, dst);
        int32_t simm = (int32_t)imm;
        if (simm >= -128 && simm <= 127) {
            em8(e, 0x83);
            em8(e, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
            em8(e, (uint8_t)(int8_t)simm);
        } else {
            em8(e, 0x81);
            em8(e, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
            em32(e, imm);
        }
    }
}

static void em_neg_r(emit_t *e, int sz, int r) {
    if (sz == 1) {
        em_rex_byte(e, 0, r);
        em8(e, 0xF6);
    } else if (sz == 2) {
        em8(e, 0x66);
        em_rex(e, 0, 0, 0, r);
        em8(e, 0xF7);
    } else {
        em_rex(e, 0, 0, 0, r);
        em8(e, 0xF7);
    }
    em8(e, (uint8_t)(0xD8 | (r & 7)));
}

static void em_not_r(emit_t *e, int sz, int r) {
    if (sz == 1) {
        em_rex_byte(e, 0, r);
        em8(e, 0xF6);
    } else if (sz == 2) {
        em8(e, 0x66);
        em_rex(e, 0, 0, 0, r);
        em8(e, 0xF7);
    } else {
        em_rex(e, 0, 0, 0, r);
        em8(e, 0xF7);
    }
    em8(e, (uint8_t)(0xD0 | (r & 7)));
}

static void em_add_r32_imm(emit_t *e, int r, int32_t imm) {
    if (imm == 0) return;
    em_rex(e, 0, 0, 0, r);
    if (imm >= -128 && imm <= 127) {
        em8(e, 0x83); em8(e, (uint8_t)(0xC0 | (r & 7))); em8(e, (uint8_t)(int8_t)imm);
    } else {
        em8(e, 0x81); em8(e, (uint8_t)(0xC0 | (r & 7))); em32(e, (uint32_t)imm);
    }
}

/* Instruction decoder state inside a single 4 KiB page */
typedef struct {
    const uint8_t *page_ptr;
    uint32_t       page_va;
    uint32_t       cur_va;
} dec_t;

static bool dec_fetch16(dec_t *d, uint16_t *out) {
    if ((d->cur_va & 0xFFFFF000U) != d->page_va) return false;
    uint32_t off = d->cur_va - d->page_va;
    if (off > 4094U) return false;
    *out = (uint16_t)rd_be16(d->page_ptr + off);
    d->cur_va += 2;
    return true;
}

static bool dec_fetch32(dec_t *d, uint32_t *out) {
    if ((d->cur_va & 0xFFFFF000U) != d->page_va) return false;
    uint32_t off = d->cur_va - d->page_va;
    if (off > 4092U) return false;
    *out = rd_be32(d->page_ptr + off);
    d->cur_va += 4;
    return true;
}

typedef struct {
    int      kind;    /* 0=Dn, 1=An, 2=Mem, 3=Imm */
    int      mode;
    int      reg;
    int      sz;
    int32_t  disp;    /* d16 or abs.W/L or PC-rel resolved target */
    uint32_t imm;
    uint32_t abs_va;  /* valid if is_abs */
    bool     is_abs;
    bool     has_idx;
    bool     idx_is_a;
    bool     idx_is_long;
    int      idx_reg;
    int      idx_scale;
    int32_t  idx_disp;
    uint32_t pc_base; /* for mode 7/3 */
    bool     pc_rel;
    bool     base_suppress;
    bool     mem_indirect;
    int32_t  outer_disp;
} jea_t;

static bool dec_ea(dec_t *d, int mode, int reg, int sz, bool allow_write_only, jea_t *ea) {
    (void)allow_write_only;
    jit_zero(ea, sizeof(*ea));
    ea->mode = mode;
    ea->reg = reg;
    ea->sz = sz;
    switch (mode) {
        case 0: ea->kind = 0; return true;
        case 1: ea->kind = 1; return true;
        case 2:
        case 3:
        case 4: ea->kind = 2; return true;
        case 5: {
            uint16_t w;
            if (!dec_fetch16(d, &w)) return false;
            ea->kind = 2;
            ea->disp = (int32_t)(int16_t)w;
            return true;
        }
        case 6: {
            uint16_t ext;
            if (!dec_fetch16(d, &ext)) return false;
            if (!(ext & 0x0100U)) {
                ea->kind = 2;
                ea->has_idx = true;
                ea->idx_is_a = (ext & 0x8000U) != 0;
                ea->idx_reg = (ext >> 12) & 7;
                ea->idx_is_long = (ext & 0x0800U) != 0;
                ea->idx_scale = (ext >> 9) & 3;
                ea->idx_disp = (int32_t)(int8_t)(ext & 0xFFU);
                return true;
            }
            bool bs = (ext & 0x0080U) != 0;
            bool is = (ext & 0x0040U) != 0;
            int bd_sz = (ext >> 4) & 3;
            int iis = ext & 7;
            if (bd_sz == 0 || iis == 4) return false;
            int32_t bd = 0;
            if (bd_sz == 2) {
                uint16_t w;
                if (!dec_fetch16(d, &w)) return false;
                bd = (int32_t)(int16_t)w;
            } else if (bd_sz == 3) {
                uint32_t l;
                if (!dec_fetch32(d, &l)) return false;
                bd = (int32_t)l;
            }
            if (iis == 0) {
                if (bs && is) {
                    ea->kind = 2;
                    ea->is_abs = true;
                    ea->abs_va = (uint32_t)bd;
                    return true;
                }
                ea->kind = 2;
                ea->base_suppress = bs;
                ea->has_idx = !is;
                ea->idx_is_a = (ext & 0x8000U) != 0;
                ea->idx_reg = (ext >> 12) & 7;
                ea->idx_is_long = (ext & 0x0800U) != 0;
                ea->idx_scale = (ext >> 9) & 3;
                ea->idx_disp = bd;
                ea->disp = bd;
                return true;
            }
            if (is && (iis == 1 || iis == 2 || iis == 3)) {
                int32_t od = 0;
                if (iis == 2) {
                    uint16_t w;
                    if (!dec_fetch16(d, &w)) return false;
                    od = (int32_t)(int16_t)w;
                } else if (iis == 3) {
                    uint32_t l;
                    if (!dec_fetch32(d, &l)) return false;
                    od = (int32_t)l;
                }
                ea->kind = 2;
                ea->mem_indirect = true;
                ea->base_suppress = bs;
                ea->disp = bd;
                ea->idx_disp = bd;
                ea->outer_disp = od;
                return true;
            }
            return false;
        }
        case 7:
            switch (reg) {
                case 0: {
                    uint16_t w;
                    if (!dec_fetch16(d, &w)) return false;
                    ea->kind = 2; ea->is_abs = true; ea->abs_va = (uint32_t)(int32_t)(int16_t)w;
                    return true;
                }
                case 1: {
                    uint32_t l;
                    if (!dec_fetch32(d, &l)) return false;
                    ea->kind = 2; ea->is_abs = true; ea->abs_va = l;
                    return true;
                }
                case 2: {
                    uint32_t pc0 = d->cur_va;
                    uint16_t w;
                    if (!dec_fetch16(d, &w)) return false;
                    ea->kind = 2; ea->is_abs = true; ea->abs_va = pc0 + (uint32_t)(int32_t)(int16_t)w;
                    return true;
                }
                case 3: {
                    uint32_t pc0 = d->cur_va;
                    uint16_t ext;
                    if (!dec_fetch16(d, &ext)) return false;
                    if (!(ext & 0x0100U)) {
                        ea->kind = 2; ea->pc_rel = true; ea->pc_base = pc0; ea->has_idx = true;
                        ea->idx_is_a = (ext & 0x8000U) != 0;
                        ea->idx_reg = (ext >> 12) & 7;
                        ea->idx_is_long = (ext & 0x0800U) != 0;
                        ea->idx_scale = (ext >> 9) & 3;
                        ea->idx_disp = (int32_t)(int8_t)(ext & 0xFFU);
                        return true;
                    }
                    bool bs = (ext & 0x0080U) != 0;
                    bool is = (ext & 0x0040U) != 0;
                    int bd_sz = (ext >> 4) & 3;
                    int iis = ext & 7;
                    if (bd_sz == 0 || iis == 4) return false;
                    int32_t bd = 0;
                    if (bd_sz == 2) {
                        uint16_t w;
                        if (!dec_fetch16(d, &w)) return false;
                        bd = (int32_t)(int16_t)w;
                    } else if (bd_sz == 3) {
                        uint32_t l;
                        if (!dec_fetch32(d, &l)) return false;
                        bd = (int32_t)l;
                    }
                    if (iis == 0) {
                        if (!bs && is) {
                            ea->kind = 2;
                            ea->is_abs = true;
                            ea->abs_va = pc0 + (uint32_t)bd;
                            return true;
                        }
                        if (bs && is) {
                            ea->kind = 2;
                            ea->is_abs = true;
                            ea->abs_va = (uint32_t)bd;
                            return true;
                        }
                        ea->kind = 2;
                        ea->pc_rel = true;
                        ea->pc_base = pc0;
                        ea->base_suppress = bs;
                        ea->has_idx = !is;
                        ea->idx_is_a = (ext & 0x8000U) != 0;
                        ea->idx_reg = (ext >> 12) & 7;
                        ea->idx_is_long = (ext & 0x0800U) != 0;
                        ea->idx_scale = (ext >> 9) & 3;
                        ea->idx_disp = bd;
                        ea->disp = bd;
                        return true;
                    }
                    if (is && (iis == 1 || iis == 2 || iis == 3)) {
                        int32_t od = 0;
                        if (iis == 2) {
                            uint16_t w;
                            if (!dec_fetch16(d, &w)) return false;
                            od = (int32_t)(int16_t)w;
                        } else if (iis == 3) {
                            uint32_t l;
                            if (!dec_fetch32(d, &l)) return false;
                            od = (int32_t)l;
                        }
                        ea->kind = 2;
                        ea->mem_indirect = true;
                        ea->pc_rel = true;
                        ea->pc_base = pc0;
                        ea->base_suppress = bs;
                        ea->disp = bd;
                        ea->idx_disp = bd;
                        ea->outer_disp = od;
                        return true;
                    }
                    return false;
                }
                case 4: {
                    ea->kind = 3;
                    if (sz == 4) {
                        uint32_t l;
                        if (!dec_fetch32(d, &l)) return false;
                        ea->imm = l;
                    } else {
                        uint16_t w;
                        if (!dec_fetch16(d, &w)) return false;
                        ea->imm = (sz == 1) ? (w & 0xFFU) : w;
                    }
                    return true;
                }
                default: return false;
            }
        default: return false;
    }
}

static bool ea_is_writable(const jea_t *ea) {
    if (ea->kind == 0 || ea->kind == 1) return true;
    if (ea->kind == 2) return (ea->mode != 7) || (ea->reg <= 1);
    return false;
}

static bool ea_uses_an(const jea_t *ea, int an) {
    if (ea->kind == 1 && ea->reg == an) return true;
    if (ea->kind == 2) {
        if (!ea->is_abs && !ea->pc_rel && !ea->base_suppress && ea->reg == an) return true;
        if (ea->has_idx && ea->idx_is_a && ea->idx_reg == an) return true;
    }
    return false;
}

static uint32_t ea_step(const jea_t *ea) {
    return (uint32_t)((ea->sz == 1 && ea->reg == 7) ? 2 : ea->sz);
}

static void em_load_d(emit_t *e, int dst, int dn, int sz);
static void em_load_d_s(emit_t *e, int dst, int dn, int sz);
static void em_store_d(emit_t *e, int dn, int src, int sz);
static void em_load_a(emit_t *e, int dst, int an, int sz);
static void em_load_a_s(emit_t *e, int dst, int an, int sz);
static void em_store_a(emit_t *e, int an, int src);
static void em_add_a_imm(emit_t *e, int an, int32_t imm);

/* Compute memory EA address into EAX. Clobbers EAX, ECX (and R8-R11 if mem_indirect). Preserves EDX! */
static void em_ea_addr(emit_t *e, const jea_t *ea, uint8_t is_super) {
    if (ea->is_abs && !ea->mem_indirect) {
        em_mov_r32_imm(e, XR_RAX, ea->abs_va);
        return;
    }
    if (ea->has_idx || ea->pc_rel || ea->mode == 6) {
        if (ea->base_suppress) em_mov_r32_imm(e, XR_RAX, 0);
        else if (ea->pc_rel) em_mov_r32_imm(e, XR_RAX, ea->pc_base);
        else em_load_a(e, XR_RAX, ea->reg, 4);
        if (ea->has_idx) {
            if (ea->idx_is_a) {
                if (ea->idx_is_long) em_load_a(e, XR_RCX, ea->idx_reg, 4);
                else em_load_a_s(e, XR_RCX, ea->idx_reg, 2);
            } else {
                if (ea->idx_is_long) em_load_d(e, XR_RCX, ea->idx_reg, 4);
                else em_load_d_s(e, XR_RCX, ea->idx_reg, 2);
            }
            if (ea->idx_scale > 0) {
                em8(e, 0xC1); em8(e, 0xE1); em8(e, (uint8_t)ea->idx_scale);
            }
            em_alu_rr(e, 0, 4, XR_RAX, XR_RCX); /* add eax, ecx */
        }
        em_add_r32_imm(e, XR_RAX, ea->idx_disp);
    } else {
        em_load_a(e, XR_RAX, ea->reg, 4);
        if (ea->mode == 4) em_add_r32_imm(e, XR_RAX, -(int32_t)ea_step(ea));
        else if (ea->mode == 5) em_add_r32_imm(e, XR_RAX, ea->disp);
    }
    if (ea->mem_indirect) {
        em_atc_lookup(e, 4, false, is_super);
        em_be_read_r10(e, XR_RAX, 4);
        if (ea->outer_disp) em_add_r32_imm(e, XR_RAX, ea->outer_disp);
    }
}

static void em_commit_ea(emit_t *e, const jea_t *ea) {
    if (ea->kind != 2) return;
    if (ea->mode == 3) {
        em_add_a_imm(e, ea->reg, (int32_t)ea_step(ea));
    } else if (ea->mode == 4) {
        em_add_a_imm(e, ea->reg, -(int32_t)ea_step(ea));
    }
}

/* Read EA value into dst (RAX or RDX). If mem, performs inline ATC lookup first.
 * Does NOT commit (An)+/-(An) yet! */
static void em_read_ea(emit_t *e, const jea_t *ea, int dst, uint8_t is_super) {
    if (ea->kind == 0) {
        em_load_d(e, dst, ea->reg, ea->sz);
    } else if (ea->kind == 1) {
        em_load_a(e, dst, ea->reg, ea->sz == 2 ? 2 : 4);
    } else if (ea->kind == 3) {
        em_mov_r32_imm(e, dst, ea->imm);
    } else {
        em_ea_addr(e, ea, is_super);
        em_atc_lookup(e, ea->sz, false, is_super);
        em_be_read_r10(e, dst, ea->sz);
    }
}

/* Emit test of 68060 CC using cpu->sr in EAX; returns patch offset of jcc taken (or 0xFFFFFFFF for F). */
static uint32_t em_emit_branch_if_cc(emit_t *e, int cc, uint32_t *extra_skip_patch) {
    if (extra_skip_patch) *extra_skip_patch = 0xFFFFFFFFU;
    cc &= 0xF;
    if (cc == 0) return em_jmp_rel32(e); /* always */
    if (cc == 1) return 0xFFFFFFFFU;     /* never */
    em_load_mem(e, XR_RAX, XR_RBX, (int32_t)OFF_SR, 1);
    switch (cc) {
        case 2: /* HI: !C && !Z */
            em8(e, 0xA9); em32(e, 0x05); return em_jcc_rel32(e, 0x84);
        case 3: /* LS: C || Z */
            em8(e, 0xA9); em32(e, 0x05); return em_jcc_rel32(e, 0x85);
        case 4: /* CC: !C */
            em8(e, 0xA9); em32(e, 0x01); return em_jcc_rel32(e, 0x84);
        case 5: /* CS: C */
            em8(e, 0xA9); em32(e, 0x01); return em_jcc_rel32(e, 0x85);
        case 6: /* NE: !Z */
            em8(e, 0xA9); em32(e, 0x04); return em_jcc_rel32(e, 0x84);
        case 7: /* EQ: Z */
            em8(e, 0xA9); em32(e, 0x04); return em_jcc_rel32(e, 0x85);
        case 8: /* VC: !V */
            em8(e, 0xA9); em32(e, 0x02); return em_jcc_rel32(e, 0x84);
        case 9: /* VS: V */
            em8(e, 0xA9); em32(e, 0x02); return em_jcc_rel32(e, 0x85);
        case 10: /* PL: !N */
            em8(e, 0xA9); em32(e, 0x08); return em_jcc_rel32(e, 0x84);
        case 11: /* MI: N */
            em8(e, 0xA9); em32(e, 0x08); return em_jcc_rel32(e, 0x85);
        case 12: /* GE: N == V */
            em_mov_rr32(e, XR_RCX, XR_RAX);
            em8(e, 0xC1); em8(e, 0xE9); em8(e, 2); /* shr ecx, 2 */
            em_alu_rr(e, 6, 4, XR_RCX, XR_RAX);   /* xor ecx, eax */
            em8(e, 0xF7); em8(e, 0xC1); em32(e, 0x02); /* test ecx, 2 */
            return em_jcc_rel32(e, 0x84);
        case 13: /* LT: N != V */
            em_mov_rr32(e, XR_RCX, XR_RAX);
            em8(e, 0xC1); em8(e, 0xE9); em8(e, 2);
            em_alu_rr(e, 6, 4, XR_RCX, XR_RAX);
            em8(e, 0xF7); em8(e, 0xC1); em32(e, 0x02);
            return em_jcc_rel32(e, 0x85);
        case 14: { /* GT: !Z && (N == V) */
            em8(e, 0xA9); em32(e, 0x04);
            uint32_t skip = em_jcc_rel32(e, 0x85); /* if Z, not taken */
            if (extra_skip_patch) *extra_skip_patch = skip;
            em_mov_rr32(e, XR_RCX, XR_RAX);
            em8(e, 0xC1); em8(e, 0xE9); em8(e, 2);
            em_alu_rr(e, 6, 4, XR_RCX, XR_RAX);
            em8(e, 0xF7); em8(e, 0xC1); em32(e, 0x02);
            return em_jcc_rel32(e, 0x84);
        }
        case 15: { /* LE: Z || (N != V) */
            em8(e, 0xA9); em32(e, 0x04);
            uint32_t skip = em_jcc_rel32(e, 0x85); /* if Z, taken! */
            if (extra_skip_patch) *extra_skip_patch = skip;
            em_mov_rr32(e, XR_RCX, XR_RAX);
            em8(e, 0xC1); em8(e, 0xE9); em8(e, 2);
            em_alu_rr(e, 6, 4, XR_RCX, XR_RAX);
            em8(e, 0xF7); em8(e, 0xC1); em32(e, 0x02);
            return em_jcc_rel32(e, 0x85);
        }
    }
    return 0xFFFFFFFFU;
}

/* Emit r12 += add_n (using 64-bit add, compact imm8 when possible) */
static void em_mov_r64_imm(emit_t *e, int dst, uint64_t imm) {
    em8(e, (uint8_t)(0x48U | ((dst & 8) ? 1U : 0U)));
    em8(e, (uint8_t)(0xB8U + (dst & 7)));
    em32(e, (uint32_t)(imm & 0xFFFFFFFFU));
    em32(e, (uint32_t)(imm >> 32));
}

/* Emit inline IBTC lookup for target VA in EAX; jumps directly to target body on hit,
 * or falls through on miss. Caller must have already flushed hot regs & updated R12! */
static void em_ibtc_dispatch(emit_t *e, struct m68k_jit *jit, uint8_t is_super) {
    em_mov_r64_imm(e, XR_R8, (uint64_t)(uintptr_t)&jit->ibtc[is_super][0]);
    em_mov_rr32(e, XR_RCX, XR_RAX);
    em8(e, 0xC1); em8(e, 0xE9); em8(e, 1);         /* shr ecx, 1 */
    em_mov_rr32(e, XR_RDX, XR_RAX);
    em8(e, 0xC1); em8(e, 0xEA); em8(e, 9);         /* shr edx, 9 */
    em_alu_rr(e, 6, 4, XR_RCX, XR_RDX);            /* xor ecx, edx */
    em_alu_r_imm(e, 4, 4, XR_RCX, 0xFFU);          /* and ecx, 0xFF */
    em8(e, 0xC1); em8(e, 0xE1); em8(e, 4);         /* shl ecx, 4 (16B entry) */
    em8(e, 0x49); em8(e, 0x01); em8(e, 0xC8);      /* add r8, rcx */
    em8(e, 0x41); em8(e, 0x39); em8(e, 0x00);      /* cmp [r8], eax */
    uint32_t j_miss1 = em_jcc_rel32(e, 0x85);      /* jne miss */
    em8(e, 0x49); em8(e, 0x8B); em8(e, 0x48); em8(e, 0x08); /* mov rcx, [r8+8] */
    em8(e, 0x48); em8(e, 0x85); em8(e, 0xC9);      /* test rcx, rcx */
    uint32_t j_miss2 = em_jcc_rel32(e, 0x84);      /* jz miss */
    em8(e, 0xFF); em8(e, 0xE1);                    /* jmp rcx */
    uint32_t miss_off = (uint32_t)e->pos;
    patch_rel32(e, j_miss1, miss_off);
    patch_rel32(e, j_miss2, miss_off);
}

static void em_add_r12(emit_t *e, uint32_t add_n) {
    if (add_n == 0) return;
    if (add_n <= 127U) {
        em8(e, 0x49); em8(e, 0x83); em8(e, 0xC4); em8(e, (uint8_t)add_n);
    } else {
        em8(e, 0x49); em8(e, 0x81); em8(e, 0xC4); em32(e, add_n);
    }
}

/* Top-3 static write-back hot register cache in EBP/ESI/EDI (r16: 0..7=Dn, 8..15=An) */
static const int HOT_XREG[3] = { XR_RBP, XR_RSI, XR_RDI };

static inline uint32_t off_reg16(int r16) {
    return (r16 < 8) ? off_d(r16) : off_a(r16 - 8);
}

static inline int em_hot_find(const emit_t *e, int r16) {
    for (int k = 0; k < 3; k++) {
        if (e->hot_reg[k] == (int8_t)r16) return HOT_XREG[k];
    }
    return -1;
}

static inline void em_inval_d(emit_t *e, int dn) {
    (void)e; (void)dn; /* MOVEM/EXG targets are excluded from static hot_reg[] in Pass 1 */
}

static void em_load_hot_regs(emit_t *e) {
    for (int k = 0; k < 3; k++) {
        if (e->hot_reg[k] >= 0) {
            em_load_mem(e, HOT_XREG[k], XR_RBX, (int32_t)off_reg16(e->hot_reg[k]), 4);
        }
    }
}

static void em_flush_hot_regs(emit_t *e) {
    for (int k = 0; k < 3; k++) {
        if (e->hot_reg[k] >= 0 && (e->hot_dirty_mask & (uint8_t)(1U << k))) {
            em_store_mem(e, XR_RBX, (int32_t)off_reg16(e->hot_reg[k]), HOT_XREG[k], 4);
        }
    }
}

static void em_load_d(emit_t *e, int dst, int dn, int sz) {
    int hr = em_hot_find(e, dn);
    if (hr >= 0) {
        if (sz == 1) {
            em_rex_byte(e, dst, hr);
            em8(e, 0x0F); em8(e, 0xB6);
            em8(e, (uint8_t)(0xC0 | ((dst & 7) << 3) | (hr & 7)));
        } else if (sz == 2) {
            em_rex(e, 0, dst, 0, hr);
            em8(e, 0x0F); em8(e, 0xB7);
            em8(e, (uint8_t)(0xC0 | ((dst & 7) << 3) | (hr & 7)));
        } else {
            if (dst != hr) em_mov_rr32(e, dst, hr);
        }
        return;
    }
    em_load_mem(e, dst, XR_RBX, (int32_t)off_d(dn), sz);
}

static void em_load_d_s(emit_t *e, int dst, int dn, int sz) {
    int hr = em_hot_find(e, dn);
    if (hr >= 0) {
        if (sz == 1) {
            em_rex_byte(e, dst, hr);
            em8(e, 0x0F); em8(e, 0xBE);
            em8(e, (uint8_t)(0xC0 | ((dst & 7) << 3) | (hr & 7)));
        } else if (sz == 2) {
            em_rex(e, 0, dst, 0, hr);
            em8(e, 0x0F); em8(e, 0xBF);
            em8(e, (uint8_t)(0xC0 | ((dst & 7) << 3) | (hr & 7)));
        } else {
            if (dst != hr) em_mov_rr32(e, dst, hr);
        }
        return;
    }
    em_load_mem_s(e, dst, XR_RBX, (int32_t)off_d(dn), sz);
}

static void em_store_d(emit_t *e, int dn, int src, int sz) {
    int hr = em_hot_find(e, dn);
    if (hr >= 0) {
        e->hot_dirty_mask |= (uint8_t)(1U << (hr - XR_RBP));
        if (sz == 1) {
            em_rex_byte(e, src, hr);
            em8(e, 0x88);
            em8(e, (uint8_t)(0xC0 | ((src & 7) << 3) | (hr & 7)));
        } else if (sz == 2) {
            em8(e, 0x66);
            em_rex(e, 0, src, 0, hr);
            em8(e, 0x89);
            em8(e, (uint8_t)(0xC0 | ((src & 7) << 3) | (hr & 7)));
        } else {
            if (hr != src) em_mov_rr32(e, hr, src);
        }
        return;
    }
    em_store_mem(e, XR_RBX, (int32_t)off_d(dn), src, sz);
}

static void em_load_a(emit_t *e, int dst, int an, int sz) {
    int hr = em_hot_find(e, 8 + an);
    if (hr >= 0) {
        if (sz == 2) {
            em_rex(e, 0, dst, 0, hr);
            em8(e, 0x0F); em8(e, 0xB7);
            em8(e, (uint8_t)(0xC0 | ((dst & 7) << 3) | (hr & 7)));
        } else {
            if (dst != hr) em_mov_rr32(e, dst, hr);
        }
        return;
    }
    em_load_mem(e, dst, XR_RBX, (int32_t)off_a(an), sz);
}

static void em_load_a_s(emit_t *e, int dst, int an, int sz) {
    int hr = em_hot_find(e, 8 + an);
    if (hr >= 0) {
        if (sz == 2) {
            em_rex(e, 0, dst, 0, hr);
            em8(e, 0x0F); em8(e, 0xBF);
            em8(e, (uint8_t)(0xC0 | ((dst & 7) << 3) | (hr & 7)));
        } else {
            if (dst != hr) em_mov_rr32(e, dst, hr);
        }
        return;
    }
    em_load_mem_s(e, dst, XR_RBX, (int32_t)off_a(an), sz);
}

static void em_store_a(emit_t *e, int an, int src) {
    int hr = em_hot_find(e, 8 + an);
    if (hr >= 0) {
        e->hot_dirty_mask |= (uint8_t)(1U << (hr - XR_RBP));
        if (hr != src) em_mov_rr32(e, hr, src);
        return;
    }
    em_store_mem(e, XR_RBX, (int32_t)off_a(an), src, 4);
}

static void em_add_a_imm(emit_t *e, int an, int32_t imm) {
    if (imm == 0) return;
    int hr = em_hot_find(e, 8 + an);
    if (hr >= 0) {
        e->hot_dirty_mask |= (uint8_t)(1U << (hr - XR_RBP));
        em_add_r32_imm(e, hr, imm);
        return;
    }
    em_add_mem32_imm(e, XR_RBX, (int32_t)off_a(an), imm);
}

/* Native x87 helpers (all assume 16-byte scratch slot at [rsp+0..15]) */
static void em_x87_rsp(emit_t *e, uint8_t opcode, int ext) {
    em8(e, opcode);
    em8(e, (uint8_t)(((ext & 7) << 3) | 0x04U));
    em8(e, 0x24); /* SIB: [rsp] */
}

static void em_x87_fld_fp(emit_t *e, int r) {
    em8(e, 0xDB);
    em_modrm_mem(e, 5, XR_RBX, (int32_t)off_fp(r)); /* fld tbyte [rbx + off_fp(r)] */
}

static void em_x87_fstp_fp(emit_t *e, int r) {
    em8(e, 0xDB);
    em_modrm_mem(e, 7, XR_RBX, (int32_t)off_fp(r)); /* fstp tbyte [rbx + off_fp(r)] */
}

/* Store 68060 FPSR CC bits cleanly from ST(0) without popping ST(0). Clobbers RAX/RCX/RDX. */
static void em_fp_update_cc_st0(emit_t *e) {
    em8(e, 0xD9); em8(e, 0xE5); /* fxam */
    em8(e, 0xDF); em8(e, 0xE0); /* fnstsw ax */
    /* edx = ax & 0x4500 (C3, C2, C0) */
    em_mov_rr32(e, XR_RDX, XR_RAX);
    em8(e, 0x81); em8(e, 0xE2); em32(e, 0x4500U);
    /* Check NaN: 0x0100 -> 0x01000000 */
    em8(e, 0x81); em8(e, 0xFA); em32(e, 0x0100U);
    uint32_t j_nan = em_jcc_rel32(e, 0x84);
    /* Check Zero: 0x4000 -> 0x04000000 (no N bit for -0.0!) */
    em8(e, 0x81); em8(e, 0xFA); em32(e, 0x4000U);
    uint32_t j_zero = em_jcc_rel32(e, 0x84);
    /* Compute sign bit in ecx: (ax & 0x0200) ? 0x08000000 : 0 */
    em_mov_r32_imm(e, XR_RCX, 0);
    em8(e, 0xA9); em32(e, 0x0200U);
    uint32_t j_nonneg = em_jcc_rel32(e, 0x84);
    em_mov_r32_imm(e, XR_RCX, 0x08000000U);
    patch_rel32(e, j_nonneg, (uint32_t)e->pos);
    /* Check Inf: 0x0500 -> or ecx, 0x02000000 */
    em8(e, 0x81); em8(e, 0xFA); em32(e, 0x0500U);
    uint32_t j_fin = em_jcc_rel32(e, 0x85);
    em8(e, 0x81); em8(e, 0xC9); em32(e, 0x02000000U);
    uint32_t j_done1 = em_jmp_rel32(e);
    patch_rel32(e, j_fin, (uint32_t)e->pos);
    uint32_t j_done2 = em_jmp_rel32(e);
    /* NaN label */
    patch_rel32(e, j_nan, (uint32_t)e->pos);
    em_mov_r32_imm(e, XR_RCX, 0x01000000U);
    uint32_t j_done3 = em_jmp_rel32(e);
    /* Zero label */
    patch_rel32(e, j_zero, (uint32_t)e->pos);
    em_mov_r32_imm(e, XR_RCX, 0x04000000U);
    /* Merge and store FPSR */
    uint32_t m_off = (uint32_t)e->pos;
    patch_rel32(e, j_done1, m_off);
    patch_rel32(e, j_done2, m_off);
    patch_rel32(e, j_done3, m_off);
    em_load_mem(e, XR_RAX, XR_RBX, (int32_t)OFF_FPSR, 4);
    em8(e, 0x25); em32(e, 0xF0FFFFFFU); /* and eax, ~0x0F000000 */
    em_alu_rr(e, 1, 4, XR_RAX, XR_RCX); /* or eax, ecx */
    em_store_mem(e, XR_RBX, (int32_t)OFF_FPSR, XR_RAX, 4);
}

/* Emit test of 68060 FPSR CC for FBcc (cond & 0xF). Returns patch offset of jcc taken (or 0xFFFFFFFF for F). */
static uint32_t em_emit_fbranch_if_cc(emit_t *e, int cond, uint32_t *extra_skip) {
    if (extra_skip) *extra_skip = 0xFFFFFFFFU;
    int c = cond & 0xF;
    if (c == 0)  return 0xFFFFFFFFU;     /* F */
    if (c == 15) return em_jmp_rel32(e); /* T */
    em_load_mem(e, XR_RAX, XR_RBX, (int32_t)OFF_FPSR, 4);
    em8(e, 0xC1); em8(e, 0xE8); em8(e, 24); /* shr eax, 24 -> bit3=N, bit2=Z, bit1=I, bit0=NAN */
    em8(e, 0x25); em32(e, 0x0FU);
    /* Match fp_test_cc() from fline_060.c */
    switch (c) {
        case 1: /* EQ: Z && !NAN -> (eax & 5) == 4 */
            em8(e, 0x83); em8(e, 0xE0); em8(e, 5);
            em8(e, 0x83); em8(e, 0xF8); em8(e, 4);
            return em_jcc_rel32(e, 0x84);
        case 2: /* OGT: !NAN && !N && !Z -> (eax & 13) == 0 */
            em8(e, 0x83); em8(e, 0xE0); em8(e, 13);
            return em_jcc_rel32(e, 0x84);
        case 3: /* OGE: !NAN && (!N || Z) */
            em8(e, 0xA8); em8(e, 1); /* test al, NAN -> skip if NAN */
            if (extra_skip) *extra_skip = em_jcc_rel32(e, 0x85);
            em8(e, 0x83); em8(e, 0xE0); em8(e, 12);
            em8(e, 0x83); em8(e, 0xF8); em8(e, 8);
            return em_jcc_rel32(e, 0x85);
        case 4: /* OLT: !NAN && N && !Z -> (eax & 13) == 8 */
            em8(e, 0x83); em8(e, 0xE0); em8(e, 13);
            em8(e, 0x83); em8(e, 0xF8); em8(e, 8);
            return em_jcc_rel32(e, 0x84);
        case 5: /* OLE: !NAN && (N || Z) */
            em8(e, 0xA8); em8(e, 1); /* skip if NAN */
            if (extra_skip) *extra_skip = em_jcc_rel32(e, 0x85);
            em8(e, 0xA8); em8(e, 12);
            return em_jcc_rel32(e, 0x85);
        case 6: /* OGL: !NAN && !Z -> (eax & 5) == 0 */
            em8(e, 0x83); em8(e, 0xE0); em8(e, 5);
            return em_jcc_rel32(e, 0x84);
        case 7: /* OR: !NAN */
            em8(e, 0xA8); em8(e, 1);
            return em_jcc_rel32(e, 0x84);
        case 8: /* UN: NAN */
            em8(e, 0xA8); em8(e, 1);
            return em_jcc_rel32(e, 0x85);
        case 9: /* UEQ: NAN || Z */
            em8(e, 0xA8); em8(e, 5);
            return em_jcc_rel32(e, 0x85);
        case 10: { /* UGT: NAN || (!N && !Z) -> extra_skip is TAKEN if NAN! */
            em8(e, 0xA8); em8(e, 1);
            if (extra_skip) *extra_skip = em_jcc_rel32(e, 0x85);
            em8(e, 0xA8); em8(e, 12);
            return em_jcc_rel32(e, 0x84);
        }
        case 11: /* UGE: NAN || !N || Z -> !( !NAN && N && !Z ) */
            em8(e, 0x83); em8(e, 0xE0); em8(e, 13);
            em8(e, 0x83); em8(e, 0xF8); em8(e, 8);
            return em_jcc_rel32(e, 0x85);
        case 12: /* ULT: NAN || N */
            em8(e, 0xA8); em8(e, 9);
            return em_jcc_rel32(e, 0x85);
        case 13: /* ULE: NAN || N || Z */
            em8(e, 0xA8); em8(e, 13);
            return em_jcc_rel32(e, 0x85);
        case 14: /* NE: !Z */
            em8(e, 0xA8); em8(e, 4);
            return em_jcc_rel32(e, 0x84);
    }
    return 0xFFFFFFFFU;
}

/* Emit block exit storing next_va and jumping to epilogue (patched later) */
static uint32_t em_exit_to_pc(emit_t *e, uint32_t insns_add, uint32_t next_va) {
    em_add_r12(e, insns_add);
    em_store_mem_imm32(e, XR_RBX, (int32_t)OFF_PC, next_va);
    return em_jmp_rel32(e);
}

/* Emit chainable static exit: add r12, insns_add; jmp rel32 (records jmp_off if room) */
static uint32_t em_exit_chain_to_pc(emit_t *e, uint32_t insns_add, uint32_t next_va,
                                    uint32_t *out_stub_jmp, uint32_t *out_stub_va) {
    em_flush_hot_regs(e);
    em_add_r12(e, insns_add);
    uint32_t j = em_jmp_rel32(e);
    if (e->chain_count < JIT_MAX_CHAINS) {
        e->chains[e->chain_count].jmp_off = j;
        e->chains[e->chain_count].target_va = next_va;
        e->chain_count++;
    }
    if (out_stub_jmp) *out_stub_jmp = j;
    if (out_stub_va)  *out_stub_va = next_va;
    return j;
}

/* Emit budget-checked self-loop back to loop_top_off (assumes r12 already includes insns_add!) */
static uint32_t em_self_loop_or_exit(emit_t *e, uint32_t loop_top_off, uint32_t block_insns, uint32_t target_va) {
    if (block_insns <= 127U) {
        /* lea rax, [r12 + disp8] */
        em8(e, 0x49); em8(e, 0x8D); em8(e, 0x44); em8(e, 0x24); em8(e, (uint8_t)block_insns);
    } else {
        /* lea rax, [r12 + disp32] */
        em8(e, 0x49); em8(e, 0x8D); em8(e, 0x84); em8(e, 0x24); em32(e, block_insns);
    }
    /* cmp rax, r13 */
    em8(e, 0x4C); em8(e, 0x39); em8(e, 0xE8);
    /* jbe loop_top_off */
    uint32_t jb = em_jcc_rel32(e, 0x86);
    patch_rel32(e, jb, loop_top_off);
    em_store_mem_imm32(e, XR_RBX, (int32_t)OFF_PC, target_va);
    return em_jmp_rel32(e);
}

static bool em_push32_sp(emit_t *e, uint32_t val_imm, uint8_t is_super) {
    /* Pre-commit write to A7 - 4, then commit A7 -= 4 */
    em_load_a(e, XR_RAX, 7, 4);
    em_add_r32_imm(e, XR_RAX, -4);
    em_atc_lookup(e, 4, true, is_super);
    em_mov_r32_imm(e, XR_RCX, val_imm);
    em_be_write_r10_ecx(e, 4);
    em_add_a_imm(e, 7, -4);
    return true;
}

static void jit_mark_code_page(m68060_cpu_t *cpu, uint32_t pa_page) {
    struct m68k_jit *jit = cpu->jit;
    uint32_t pg = pa_page >> 12;
    if (!jit || pg >= JIT_MAX_PAGES) return;
    uint8_t mask = (uint8_t)(1U << (pg & 7U));
    if (jit->code_page_bitmap[pg >> 3] & mask) return;
    jit->code_page_bitmap[pg >> 3] |= mask;
    /* Tag any already-cached write ATC entries pointing to this physical page */
    for (int s = 0; s < 2; s++) {
        for (uint32_t i = 0; i < M68K_ATC_SIZE; i++) {
            m68k_atc_entry_t *ent = &cpu->atc_w[s][i];
            if ((ent->flags & ATC_VALID) && ent->pa_base == pa_page) {
                ent->flags |= ATC_JIT_CODE;
            }
        }
    }
}

static void jit_clear_page_atc_tag(m68060_cpu_t *cpu, uint32_t pa_page) {
    for (int s = 0; s < 2; s++) {
        for (uint32_t i = 0; i < M68K_ATC_SIZE; i++) {
            m68k_atc_entry_t *ent = &cpu->atc_w[s][i];
            if ((ent->flags & ATC_VALID) && ent->pa_base == pa_page) {
                ent->flags &= (uint8_t)~ATC_JIT_CODE;
            }
        }
    }
}

static void jit_wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void jit_unpatch_edge(struct m68k_jit *jit, uint32_t src_idx, uint32_t k) {
    jit_slot_t *s = &jit->slots[src_idx >> 2][src_idx & 3U];
    if (k >= s->chain_count) return;
    jit_chain_out_t *ch = &s->chains[k];
    if (ch->target_slot == JIT_NONE) return;
    uint32_t dst_idx = ch->target_slot;
    uint32_t edge = src_idx * JIT_MAX_CHAINS + k;

    /* Restore original rel32 jumping to local exit stub */
    jit_wr_u32(jit->code_buf + ch->jmp_off, ch->orig_rel32);
    jit_icache_flush(jit->code_buf + ch->jmp_off, 4);

    /* Unlink edge from dst's doubly-linked incoming chain list */
    uint32_t prev = jit->chain_in_prev[edge];
    uint32_t next = jit->chain_in_next[edge];
    if (prev != JIT_NO_EDGE) jit->chain_in_next[prev] = next;
    else if (dst_idx < JIT_CACHE_SLOTS && jit->chain_in_head[dst_idx] == edge) jit->chain_in_head[dst_idx] = next;
    if (next != JIT_NO_EDGE) jit->chain_in_prev[next] = prev;
    jit->chain_in_prev[edge] = JIT_NO_EDGE;
    jit->chain_in_next[edge] = JIT_NO_EDGE;

    if (!s->is_super && ch->cross_page && jit->xpage_pos[edge] != JIT_NO_EDGE) {
        uint32_t pos = jit->xpage_pos[edge];
        uint32_t last = jit->user_xpage_chains - 1U;
        if (pos < last) {
            uint32_t moved = jit->xpage_edges[last];
            jit->xpage_edges[pos] = moved;
            jit->xpage_pos[moved] = pos;
        }
        jit->xpage_pos[edge] = JIT_NO_EDGE;
        jit->user_xpage_chains = last;
    }
    ch->target_slot = JIT_NONE;
}

static void jit_patch_chain(struct m68k_jit *jit, uint32_t src_idx, uint32_t k, uint32_t dst_idx) {
    if (src_idx >= JIT_CACHE_SLOTS || dst_idx >= JIT_CACHE_SLOTS || k >= JIT_MAX_CHAINS) return;
    jit_slot_t *s = &jit->slots[src_idx >> 2][src_idx & 3U];
    jit_slot_t *d = &jit->slots[dst_idx >> 2][dst_idx & 3U];
    if (!s->valid || !d->valid || !d->body || k >= s->chain_count) return;
    jit_chain_out_t *ch = &s->chains[k];
    if (ch->target_slot != JIT_NONE) return;

    int64_t diff = (int64_t)(intptr_t)d->body - (int64_t)(intptr_t)(jit->code_buf + ch->jmp_off + 4U);
    if (diff < -2147483648LL || diff > 2147483647LL) return;

    jit_wr_u32(jit->code_buf + ch->jmp_off, (uint32_t)(int32_t)diff);
    jit_icache_flush(jit->code_buf + ch->jmp_off, 4);

    uint32_t edge = src_idx * JIT_MAX_CHAINS + k;
    uint32_t head = jit->chain_in_head[dst_idx];
    jit->chain_in_prev[edge] = JIT_NO_EDGE;
    jit->chain_in_next[edge] = head;
    if (head != JIT_NO_EDGE) jit->chain_in_prev[head] = edge;
    jit->chain_in_head[dst_idx] = edge;

    ch->target_slot = (uint16_t)dst_idx;
    if (!s->is_super && ch->cross_page && jit->xpage_pos[edge] == JIT_NO_EDGE) {
        uint32_t pos = jit->user_xpage_chains++;
        jit->xpage_edges[pos] = edge;
        jit->xpage_pos[edge] = pos;
    }
    jit->stats.chains_patched++;
}

static void jit_unpatch_slot(struct m68k_jit *jit, uint32_t idx) {
    if (idx >= JIT_CACHE_SLOTS) return;
    /* Unpatch outgoing edges */
    jit_slot_t *s = &jit->slots[idx >> 2][idx & 3U];
    for (uint32_t k = 0; k < s->chain_count; k++) {
        if (s->chains[k].target_slot != JIT_NONE) jit_unpatch_edge(jit, idx, k);
    }
    /* Unpatch all incoming edges pointing at idx */
    uint32_t edge = jit->chain_in_head[idx];
    while (edge != JIT_NO_EDGE) {
        uint32_t next = jit->chain_in_next[edge];
        jit_unpatch_edge(jit, edge / JIT_MAX_CHAINS, edge % JIT_MAX_CHAINS);
        edge = next;
    }
}

static void jit_unpatch_user_xpage_chains(struct m68k_jit *jit) {
    while (jit->user_xpage_chains > 0) {
        uint32_t edge = jit->xpage_edges[jit->user_xpage_chains - 1U];
        jit_unpatch_edge(jit, edge / JIT_MAX_CHAINS, edge % JIT_MAX_CHAINS);
    }
}

static void jit_slot_link(struct m68k_jit *jit, uint32_t idx, uint32_t pa_page) {
    uint32_t pg = pa_page >> 12;
    if (pg >= JIT_MAX_PAGES || idx >= JIT_CACHE_SLOTS) return;
    uint16_t head = jit->page_head[pg];
    jit->slot_prev[idx] = JIT_NONE;
    jit->slot_next[idx] = head;
    if (head != JIT_NONE) jit->slot_prev[head] = (uint16_t)idx;
    jit->page_head[pg] = (uint16_t)idx;
}

static void jit_slot_unlink(m68060_cpu_t *cpu, uint32_t idx) {
    struct m68k_jit *jit = cpu->jit;
    if (!jit || idx >= JIT_CACHE_SLOTS) return;
    jit_slot_t *s = &jit->slots[idx >> 2][idx & 3U];
    if (!s->valid) return;
    jit_unpatch_slot(jit, idx);
    if (jit->last_slot_valid && jit->last_slot_idx == (uint16_t)idx) {
        jit->last_slot_valid = 0;
    }
    if (s->body) {
        for (uint32_t i = 0; i < 256U; i++) {
            if (jit->ibtc[s->is_super][i].body == s->body) {
                jit->ibtc[s->is_super][i].va = 0;
                jit->ibtc[s->is_super][i].body = NULL;
            }
        }
    }
    uint32_t pg = s->pa_pc >> 12;
    if (pg < JIT_MAX_PAGES) {
        uint16_t prev = jit->slot_prev[idx];
        uint16_t next = jit->slot_next[idx];
        if (prev != JIT_NONE) jit->slot_next[prev] = next;
        else if (jit->page_head[pg] == (uint16_t)idx) jit->page_head[pg] = next;
        if (next != JIT_NONE) jit->slot_prev[next] = prev;
        if (jit->page_head[pg] == JIT_NONE) {
            jit->code_page_bitmap[pg >> 3] &= (uint8_t)~(1U << (pg & 7U));
            jit_clear_page_atc_tag(cpu, pg << 12);
        }
    }
    jit->slot_prev[idx] = JIT_NONE;
    jit->slot_next[idx] = JIT_NONE;
    s->valid = 0;
    s->body = NULL;
    s->chain_count = 0;
}

typedef struct {
    uint32_t va;
    uint8_t  ccr_read;
    uint8_t  ccr_write;
    uint8_t  can_bail;
    uint8_t  fp_cc_read;
    uint8_t  fp_cc_write;
    uint8_t  writes_fpiar;
    uint8_t  need_ccr;
    uint8_t  need_x;
    uint8_t  need_fp_cc;
    uint8_t  need_fpiar;
} jmeta_t;

static void pre_add_ea_uses(const jea_t *ea, uint16_t uses[16]) {
    if (ea->kind == 0) uses[ea->reg]++;
    else if (ea->kind == 1) uses[8 + ea->reg]++;
    else if (ea->kind == 2) {
        if (!ea->is_abs && !ea->pc_rel && !ea->base_suppress) uses[8 + ea->reg]++;
        if (ea->has_idx) uses[(ea->idx_is_a ? 8 : 0) + ea->idx_reg]++;
    }
}

static uint16_t jit_predecode_and_liveness(const uint8_t *host_page, uint32_t va_start,
                                           jmeta_t meta[JIT_MAX_INSNS], int8_t hot_reg[3]) {
    dec_t dec;
    dec.page_ptr = host_page;
    dec.page_va = va_start & 0xFFFFF000U;
    dec.cur_va = va_start;

    uint16_t uses[16];
    for (int i = 0; i < 16; i++) uses[i] = 0;
    uint16_t inelig = 0;
    uint16_t count = 0;
    int bra_follows = 0;
    bool terminated = false;

    while (count < JIT_MAX_INSNS && !terminated) {
        uint32_t saved_va = dec.cur_va;
        uint16_t op = 0;
        if (!dec_fetch16(&dec, &op)) break;

        jmeta_t *m = &meta[count];
        m->va = saved_va;
        m->ccr_read = 0; m->ccr_write = 0; m->can_bail = 0;
        m->fp_cc_read = 0; m->fp_cc_write = 0; m->writes_fpiar = 0;
        m->need_ccr = 1; m->need_x = 1; m->need_fp_cc = 1; m->need_fpiar = 1;

        uint16_t group = (op >> 12) & 0xFU;
        int rhi  = (op >> 9) & 7;
        int mode = (op >> 3) & 7;
        int reg  = op & 7;
        bool ok = false;

        if (op == 0x4E71U) { /* NOP */
            ok = true;
        } else if (group == 0x7 && !(op & 0x0100U)) { /* MOVEQ */
            uses[rhi]++; m->ccr_write = 0x0F; ok = true;
        } else if (group == 0x1 || group == 0x2 || group == 0x3) { /* MOVE / MOVEA */
            int sz = (group == 1) ? 1 : (group == 3 ? 2 : 4);
            int dmode = (op >> 6) & 7;
            jea_t src, dst;
            if (dec_ea(&dec, mode, reg, sz, false, &src) &&
                dec_ea(&dec, dmode, rhi, sz, true, &dst) &&
                !(dmode == 1 && sz == 1) && ea_is_writable(&dst)) {
                bool conflict = (src.kind == 2 && (src.mode == 3 || src.mode == 4) && ea_uses_an(&dst, src.reg));
                if (!conflict) {
                    pre_add_ea_uses(&src, uses);
                    pre_add_ea_uses(&dst, uses);
                    if (src.kind == 2 || dst.kind == 2) m->can_bail = 1;
                    if (dst.kind != 1) m->ccr_write = 0x0F;
                    ok = true;
                }
            }
        } else if (group == 0x4) {
            if (op == 0x4E75U) { /* RTS */
                uses[15]++; m->can_bail = 1; ok = true; terminated = true;
            } else if ((op & 0xFFC0U) == 0x4EC0U) { /* JMP */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind == 2 &&
                    (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) {
                    pre_add_ea_uses(&ea, uses);
                    if (ea.mem_indirect) m->can_bail = 1;
                    ok = true; terminated = true;
                }
            } else if ((op & 0xFFC0U) == 0x4E80U) { /* JSR */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind == 2 &&
                    (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) {
                    pre_add_ea_uses(&ea, uses); uses[15]++; m->can_bail = 1; ok = true; terminated = true;
                }
            } else if ((op & 0xFFF8U) == 0x4840U) { /* SWAP */
                uses[reg]++; m->ccr_write = 0x0F; ok = true;
            } else if ((op & 0xFFC0U) == 0x4840U && mode >= 2) { /* PEA */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind == 2 &&
                    (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) {
                    pre_add_ea_uses(&ea, uses); uses[15]++; m->can_bail = 1; ok = true;
                }
            } else if ((op & 0xFFF8U) == 0x4880U || (op & 0xFFF8U) == 0x48C0U || (op & 0xFFF8U) == 0x49C0U) {
                uses[reg]++; m->ccr_write = 0x0F; ok = true;
            } else if ((op & 0xFFC0U) == 0x4C00U) { /* MULU.L / MULS.L */
                uint16_t ext; jea_t ea;
                if (dec_fetch16(&dec, &ext) && dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind != 1) {
                    pre_add_ea_uses(&ea, uses); uses[(ext >> 12) & 7]++;
                    if (ext & 0x0400U) uses[ext & 7]++;
                    if (ea.kind == 2) m->can_bail = 1;
                    m->ccr_write = 0x0F; ok = true;
                }
            } else if ((op & 0xFFC0U) == 0x4C40U) { /* DIVU.L / DIVS.L */
                uint16_t ext; jea_t ea;
                if (dec_fetch16(&dec, &ext) && !(ext & 0x0400U) &&
                    dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind != 1) {
                    pre_add_ea_uses(&ea, uses); uses[(ext >> 12) & 7]++; uses[ext & 7]++;
                    m->can_bail = 1; m->ccr_write = 0x0F; ok = true;
                }
            } else if ((op & 0xFB80U) == 0x4880U && mode >= 2) { /* MOVEM */
                int dir = (op >> 10) & 1; int sz = (op & 0x0040U) ? 4 : 2; uint16_t mask;
                if (dec_fetch16(&dec, &mask)) {
                    if ((!dir && mode == 4) || (dir && mode == 3)) {
                        inelig |= (uint16_t)(1U << (8 + reg));
                        for (int i = 0; i < 16; i++) {
                            if (mask & (1U << i)) inelig |= (uint16_t)(1U << ((!dir && mode == 4) ? (15 - i) : i));
                        }
                        m->can_bail = 1; ok = true;
                    } else if (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && (dir ? reg <= 3 : reg <= 1))) {
                        jea_t ea;
                        if (dec_ea(&dec, mode, reg, sz, !dir, &ea) && ea.kind == 2) {
                            pre_add_ea_uses(&ea, uses);
                            for (int i = 0; i < 16; i++) if (mask & (1U << i)) inelig |= (uint16_t)(1U << i);
                            m->can_bail = 1; ok = true;
                        }
                    }
                }
            } else if ((op & 0xF1C0U) == 0x41C0U &&
                       (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) { /* LEA */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea)) {
                    pre_add_ea_uses(&ea, uses); uses[8 + rhi]++;
                    if (ea.mem_indirect) m->can_bail = 1;
                    ok = true;
                }
            } else if ((op & 0xFFF8U) == 0x4E50U) { /* LINK.W */
                uint16_t dw;
                if (dec_fetch16(&dec, &dw)) { uses[8 + reg]++; uses[15]++; m->can_bail = 1; ok = true; }
            } else if ((op & 0xFFF8U) == 0x4E58U) { /* UNLK */
                uses[8 + reg]++; uses[15]++; m->can_bail = 1; ok = true;
            } else if ((op & 0xFF00U) == 0x4200U || (op & 0xFF00U) == 0x4400U ||
                       (op & 0xFF00U) == 0x4600U || (op & 0xFF00U) == 0x4A00U) {
                uint32_t sub = (op >> 8) & 0xFU; int sz_code = (op >> 6) & 3;
                if (sz_code < 3) {
                    int sz = 1 << sz_code; jea_t ea;
                    if (dec_ea(&dec, mode, reg, sz, sub != 0xA, &ea) &&
                        (sub == 0xA || (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea))))) {
                        pre_add_ea_uses(&ea, uses);
                        if (ea.kind == 2) m->can_bail = 1;
                        m->ccr_write = (sub == 0x4) ? 0x1F : 0x0F; ok = true;
                    }
                }
            }
        } else if (group == 0x5) {
            if ((op & 0x00C0U) == 0x00C0U && mode == 1) { /* DBcc */
                uint16_t dw;
                if (dec_fetch16(&dec, &dw)) {
                    int cc = (op >> 8) & 0xF;
                    if (cc >= 2) m->ccr_read = 0x0F;
                    uses[reg] += 2; ok = true; terminated = true;
                }
            } else if ((op & 0x00C0U) == 0x00C0U && mode != 1 && !(mode == 7 && reg >= 2)) { /* Scc */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 1, true, &ea) &&
                    (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    int cc = (op >> 8) & 0xF;
                    if (cc >= 2) m->ccr_read = 0x0F;
                    pre_add_ea_uses(&ea, uses);
                    if (ea.kind == 2) m->can_bail = 1;
                    ok = true;
                }
            } else if ((op & 0x00C0U) != 0x00C0U) { /* ADDQ / SUBQ */
                int sz = 1 << ((op >> 6) & 3);
                if (mode == 1) { uses[8 + reg]++; ok = true; }
                else {
                    jea_t ea;
                    if (dec_ea(&dec, mode, reg, sz, true, &ea) &&
                        (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                        pre_add_ea_uses(&ea, uses);
                        if (ea.kind == 0) uses[ea.reg]++;
                        else m->can_bail = 1;
                        m->ccr_write = 0x1F; ok = true;
                    }
                }
            }
        } else if (group == 0x6) { /* Bcc / BRA / BSR */
            int cc = (op >> 8) & 0xF; int32_t disp = (int8_t)(op & 0xFFU); bool fetch_ok = true;
            if (disp == 0) { uint16_t w; fetch_ok = dec_fetch16(&dec, &w); disp = (int32_t)(int16_t)w; }
            else if (disp == -1) { uint32_t l; fetch_ok = dec_fetch32(&dec, &l); disp = (int32_t)l; }
            if (fetch_ok) {
                uint32_t target_va = saved_va + 2U + (uint32_t)disp;
                if (cc == 1) { uses[15]++; m->can_bail = 1; ok = true; terminated = true; }
                else if (cc == 0 && target_va != va_start && bra_follows < 2 &&
                         (target_va & 0xFFFFF000U) == dec.page_va && (count + 1U) < JIT_MAX_INSNS) {
                    dec.cur_va = target_va; bra_follows++; ok = true;
                } else {
                    if (cc >= 2) m->ccr_read = 0x0F;
                    ok = true; terminated = true;
                }
            }
        } else if (group == 0x0 && ((op & 0x0100U) || ((op & 0xFF00U) == 0x0800U)) &&
                   mode != 1 && (op & 0xFF00U) != 0x0E00U) { /* BTST/BCHG/BCLR/BSET */
            bool is_dyn = (op & 0x0100U) != 0; int bop = (op >> 6) & 3; uint16_t bw = 0;
            bool bit_ok = is_dyn || dec_fetch16(&dec, &bw); int bsz = (mode == 0) ? 4 : 1; jea_t ea;
            if (bit_ok && dec_ea(&dec, mode, reg, bsz, bop != 0, &ea) &&
                (ea.kind == 0 || (ea.kind == 3 && bop == 0) ||
                 (ea.kind == 2 && (bop == 0 || ea_is_writable(&ea))))) {
                if (is_dyn) uses[rhi]++;
                pre_add_ea_uses(&ea, uses);
                if (ea.kind == 2) m->can_bail = 1;
                m->ccr_write = 0x04; ok = true;
            }
        } else if (group == 0x0 && !((op & 0x0100U) || ((op & 0xFF00U) == 0x0800U)) &&
                   (op & 0xFF00U) != 0x0E00U && (op & 0x0138U) != 0x0108U &&
                   !(mode == 7 && reg == 4)) { /* ORI/ANDI/SUBI/ADDI/EORI/CMPI */
            int sub = (op >> 9) & 7; int sz_code = (op >> 6) & 3;
            if (sz_code < 3 && (sub == 0 || sub == 1 || sub == 2 || sub == 3 || sub == 5 || sub == 6)) {
                int sz = 1 << sz_code; uint32_t imm = 0; bool imm_ok = false;
                if (sz == 4) imm_ok = dec_fetch32(&dec, &imm);
                else { uint16_t w; imm_ok = dec_fetch16(&dec, &w); (void)w; }
                jea_t ea;
                if (imm_ok && dec_ea(&dec, mode, reg, sz, sub != 6, &ea) &&
                    (sub == 6 ? (ea.kind != 1) : (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea))))) {
                    pre_add_ea_uses(&ea, uses);
                    if (ea.kind == 2) m->can_bail = 1;
                    m->ccr_write = (sub == 2 || sub == 3) ? 0x1F : 0x0F; ok = true;
                }
            }
        } else if (group == 0x9 || group == 0xD) { /* ADD/ADDA/ADDX/SUB/SUBA/SUBX */
            int opm = (op >> 6) & 7;
            if (opm == 3 || opm == 7) {
                int sz = (opm == 3) ? 2 : 4; jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, false, &ea)) {
                    pre_add_ea_uses(&ea, uses); uses[8 + rhi]++;
                    if (ea.kind == 2) m->can_bail = 1;
                    ok = true;
                }
            } else if (!(opm >= 4 && mode <= 1)) {
                int sz = 1 << (opm & 3); jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, opm >= 4, &ea) &&
                    !(opm < 4 && ea.kind == 1 && sz == 1) &&
                    (opm < 4 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    pre_add_ea_uses(&ea, uses); uses[rhi]++;
                    if (ea.kind == 2) m->can_bail = 1;
                    m->ccr_write = 0x1F; ok = true;
                }
            } else if ((opm == 4 || opm == 5 || opm == 6) && mode == 0) {
                uses[rhi]++; uses[reg]++; m->ccr_read = 0x14; m->ccr_write = 0x1F; ok = true;
            }
        } else if (group == 0x8 || group == 0xC) { /* OR/AND/MUL*.W/DIV*.W/EXG */
            int opm = (op >> 6) & 7;
            if (group == 0x8 && (opm == 3 || opm == 7)) { /* DIVU.W / DIVS.W */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 2, false, &ea) && ea.kind != 1) {
                    pre_add_ea_uses(&ea, uses); uses[rhi]++;
                    m->can_bail = 1; m->ccr_write = 0x0F; ok = true;
                }
            } else if (group == 0xC && (opm == 3 || opm == 7)) {
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 2, false, &ea) && ea.kind != 1) {
                    pre_add_ea_uses(&ea, uses); uses[rhi]++;
                    if (ea.kind == 2) m->can_bail = 1;
                    m->ccr_write = 0x0F; ok = true;
                }
            } else if (group == 0xC && ((op & 0xF1F8U) == 0xC140U || (op & 0xF1F8U) == 0xC148U || (op & 0xF1F8U) == 0xC188U)) {
                int exm = (op >> 3) & 0x1F;
                inelig |= (uint16_t)(1U << ((exm == 0x09 ? 8 : 0) + rhi));
                inelig |= (uint16_t)(1U << ((exm == 0x08 ? 0 : 8) + reg));
                ok = true;
            } else if (opm != 3 && opm != 7 && (op & 0x01F0U) != 0x0100U) {
                int sz = 1 << (opm & 3); jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, opm >= 4, &ea) && ea.kind != 1 &&
                    (opm < 4 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    pre_add_ea_uses(&ea, uses); uses[rhi]++;
                    if (ea.kind == 2) m->can_bail = 1;
                    m->ccr_write = 0x0F; ok = true;
                }
            }
        } else if (group == 0xB) { /* CMP/CMPA/CMPM/EOR */
            int opm = (op >> 6) & 7;
            if (opm == 3 || opm == 7) {
                int sz = (opm == 3) ? 2 : 4; jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, false, &ea)) {
                    pre_add_ea_uses(&ea, uses); uses[8 + rhi]++;
                    if (ea.kind == 2) m->can_bail = 1;
                    m->ccr_write = 0x0F; ok = true;
                }
            } else if (opm >= 4 && opm <= 6 && mode == 1) { /* CMPM */
                uses[8 + reg]++; uses[8 + rhi]++;
                m->can_bail = 1; m->ccr_write = 0x0F; ok = true;
            } else if (!(opm >= 4 && mode == 1)) {
                int sz = 1 << (opm & 3); jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, opm >= 4, &ea) &&
                    !(opm < 4 && ea.kind == 1 && sz == 1) &&
                    (opm < 4 || (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea))))) {
                    pre_add_ea_uses(&ea, uses); uses[rhi]++;
                    if (ea.kind == 2) m->can_bail = 1;
                    m->ccr_write = 0x0F; ok = true;
                }
            }
        } else if (group == 0xE && (op & 0xF8C0U) != 0xE8C0U && (op & 0x00C0U) != 0x00C0U &&
                   !(op & 0x0020U)) { /* imm shifts */
            int sz = 1 << ((op >> 6) & 3); int kind = (op >> 3) & 3; int dir_left = (op & 0x0100U) != 0;
            int cnt = rhi ? rhi : 8;
            if (kind == 3 && sz == 4) { uses[reg] += 2; m->ccr_write = 0x0F; ok = true; }
            else if ((kind == 1 && cnt < sz * 8) || (kind == 0 && !dir_left && cnt < sz * 8) ||
                     (kind == 0 && dir_left && cnt == 1)) {
                uses[reg] += 2; m->ccr_write = 0x1F; ok = true;
            }
        } else if (group == 0xE && (op & 0xF8C0U) != 0xE8C0U && (op & 0x00C0U) != 0x00C0U &&
                   (op & 0x0020U)) { /* dyn shifts */
            int kind = (op >> 3) & 3; int dir_left = (op & 0x0100U) != 0;
            if (kind == 1 || (kind == 0 && !dir_left)) {
                uses[rhi]++; uses[reg] += 2; m->can_bail = 1; m->ccr_write = 0x1F; ok = true;
            }
        } else if (group == 0xE && (op & 0xF8C0U) != 0xE8C0U && (op & 0x00C0U) == 0x00C0U) { /* mem shift/rotate */
            int kind = (op >> 9) & 3;
            jea_t ea;
            if ((kind == 0 || kind == 1 || kind == 3) && mode >= 2 &&
                dec_ea(&dec, mode, reg, 2, true, &ea) && ea.kind == 2 && ea_is_writable(&ea)) {
                pre_add_ea_uses(&ea, uses);
                m->can_bail = 1;
                m->ccr_write = (kind == 3) ? 0x0F : 0x1F; ok = true;
            }
        } else if ((op & 0xF8C0U) == 0xE8C0U && mode == 0) { /* BF ops on Dn */
            int bfk = (op >> 8) & 7;
            uint16_t ext;
            if (bfk != 5 && dec_fetch16(&dec, &ext) && !(ext & 0x0800U) && !(ext & 0x0020U)) {
                uint32_t off = (ext >> 6) & 31U; uint32_t w = ext & 31U; if (w == 0) w = 32U;
                if (off + w <= 32U) {
                    uses[reg]++;
                    if (bfk == 1 || bfk == 3 || bfk == 7) uses[(ext >> 12) & 7]++;
                    m->ccr_write = 0x0F; ok = true;
                }
            }
        } else if (group == 0xF && (op & 0xFF00U) == 0xF200U) { /* FPU */
            int fsub = (op >> 6) & 7;
            if (fsub == 2 || fsub == 3) {
                bool fok = false;
                if (fsub == 2) { uint16_t w; fok = dec_fetch16(&dec, &w); }
                else { uint32_t l; fok = dec_fetch32(&dec, &l); }
                if (fok) {
                    int fc = op & 0xF;
                    if (fc != 0 && fc != 15) m->fp_cc_read = 1;
                    m->writes_fpiar = 1; ok = true; terminated = true;
                }
            } else if (fsub == 1 && mode != 1 && !(mode == 7 && reg >= 2)) { /* FScc */
                uint16_t cond; jea_t ea;
                if (dec_fetch16(&dec, &cond) && dec_ea(&dec, mode, reg, 1, true, &ea) &&
                    (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    int fc = cond & 0xF;
                    if (fc != 0 && fc != 15) m->fp_cc_read = 1;
                    pre_add_ea_uses(&ea, uses);
                    if (ea.kind == 2) m->can_bail = 1;
                    m->writes_fpiar = 1; ok = true;
                }
            } else if (fsub == 0) {
                uint16_t cmd;
                if (dec_fetch16(&dec, &cmd)) {
                    int ctype = (cmd >> 13) & 7; int fmt = (cmd >> 10) & 7; int fop = cmd & 0x7F;
                    if (ctype == 3 && (fmt == 0 || fmt == 1 || fmt == 2 || fmt == 5)) {
                        if (mode == 0 && (fmt == 0 || fmt == 1)) { uses[reg]++; m->writes_fpiar = 1; ok = true; }
                        else if (mode >= 2 && !(mode == 7 && reg >= 2)) {
                            int sz = (fmt == 2) ? 12 : (fmt == 5 ? 8 : 4); jea_t ea;
                            if (dec_ea(&dec, mode, reg, sz, true, &ea) && ea.kind == 2 && ea_is_writable(&ea)) {
                                pre_add_ea_uses(&ea, uses); m->can_bail = 1; m->writes_fpiar = 1; ok = true;
                            }
                        }
                    } else if (ctype == 2 && fmt == 7) { /* FMOVECR */
                        m->fp_cc_write = 1; m->writes_fpiar = 1; ok = true;
                    } else if (ctype == 0 || (ctype == 2 && fmt != 7)) {
                        int op_kind = -1;
                        switch (fop) {
                            case 0x00: case 0x40: case 0x44: case 0x04: case 0x41: case 0x45:
                            case 0x18: case 0x58: case 0x5C: case 0x1A: case 0x5A: case 0x5E:
                            case 0x20: case 0x60: case 0x64: case 0x24: case 0x22: case 0x62:
                            case 0x66: case 0x23: case 0x63: case 0x67: case 0x27: case 0x28:
                            case 0x68: case 0x6C: case 0x38: case 0x3A: op_kind = 1; break;
                            default: break;
                        }
                        if (op_kind >= 0) {
                            bool src_ok = false;
                            if (ctype == 0) src_ok = true;
                            else if (fmt == 0 || fmt == 1 || fmt == 2 || fmt == 4 || fmt == 5 || fmt == 6) {
                                if (mode == 7 && reg == 4) {
                                    if (fmt == 0 || fmt == 1) { uint32_t imm; src_ok = dec_fetch32(&dec, &imm); }
                                    else if (fmt == 4 || fmt == 6) { uint16_t w; src_ok = dec_fetch16(&dec, &w); }
                                    else if (fmt == 5) { uint32_t a, b; src_ok = dec_fetch32(&dec, &a) && dec_fetch32(&dec, &b); }
                                    else if (fmt == 2) { uint32_t a, b, c; src_ok = dec_fetch32(&dec, &a) && dec_fetch32(&dec, &b) && dec_fetch32(&dec, &c); }
                                } else if (mode == 0 && (fmt == 0 || fmt == 1 || fmt == 4 || fmt == 6)) {
                                    uses[reg]++; src_ok = true;
                                } else if (mode >= 2) {
                                    int sz = (fmt == 2) ? 12 : (fmt == 5 ? 8 : (fmt == 4 ? 2 : (fmt == 6 ? 1 : 4))); jea_t ea;
                                    if (dec_ea(&dec, mode, reg, sz, false, &ea) && ea.kind == 2) {
                                        pre_add_ea_uses(&ea, uses); m->can_bail = 1; src_ok = true;
                                    }
                                }
                            }
                            if (src_ok) { m->fp_cc_write = 1; m->writes_fpiar = 1; ok = true; }
                        }
                    }
                }
            }
        }
        if (!ok) break;
        count++;
    }

    /* Backward liveness sweep (bailouts are mandatory barriers!) */
    uint8_t live_ccr = 0x1FU;
    uint8_t live_fp_cc = 1U;
    uint8_t live_fpiar = 1U;
    for (int i = (int)count - 1; i >= 0; i--) {
        jmeta_t *m = &meta[i];
        m->need_ccr   = (uint8_t)((m->ccr_write & live_ccr) != 0);
        m->need_x     = (uint8_t)((m->ccr_write & live_ccr & 0x10U) != 0);
        m->need_fp_cc = (uint8_t)(m->fp_cc_write && live_fp_cc);
        m->need_fpiar = (uint8_t)(m->writes_fpiar && live_fpiar);
        live_ccr = (uint8_t)((live_ccr & (uint8_t)~m->ccr_write) | m->ccr_read);
        if (m->fp_cc_write) live_fp_cc = 0;
        if (m->fp_cc_read)  live_fp_cc = 1;
        if (m->writes_fpiar) live_fpiar = 0;
        if (m->can_bail) { live_ccr = 0x1FU; live_fp_cc = 1U; live_fpiar = 1U; }
    }

    /* Pick top-3 eligible registers with uses >= 2 */
    for (int k = 0; k < 3; k++) hot_reg[k] = -1;
    uint16_t picked = inelig;
    for (int k = 0; k < 3; k++) {
        int best = -1; uint16_t best_u = 1;
        for (int r = 0; r < 16; r++) {
            if (picked & (uint16_t)(1U << r)) continue;
            if (uses[r] > best_u) { best_u = uses[r]; best = r; }
        }
        if (best >= 0) {
            hot_reg[k] = (int8_t)best;
            picked |= (uint16_t)(1U << best);
        }
    }
    return count;
}

static bool jit_compile_block_inner(m68060_cpu_t *cpu, uint32_t va_start, uint32_t pa_start,
                                    uint8_t *host_page, uint8_t is_super, uint32_t slot_idx,
                                    bool use_opts) {
    struct m68k_jit *jit = cpu->jit;
    jit_slot_t *slot = &jit->slots[slot_idx >> 2][slot_idx & 3U];
    if (jit->code_pos + JIT_CODE_HEADROOM > jit->code_cap) {
        m68060_jit_flush(cpu);
        if (jit->code_pos + JIT_CODE_HEADROOM > jit->code_cap) return false;
    }

    size_t start_pos = (jit->code_pos + 15U) & ~(size_t)15U;
    if (start_pos + JIT_CODE_HEADROOM > jit->code_cap) {
        m68060_jit_flush(cpu);
        start_pos = 0;
    }

    jmeta_t meta[JIT_MAX_INSNS];
    int8_t hot_reg[3] = { -1, -1, -1 };
    uint16_t pre_count = 0;
    if (use_opts) {
        pre_count = jit_predecode_and_liveness(host_page, va_start, meta, hot_reg);
    }

    emit_t em;
    em.buf = jit->tmp_code;
    em.cap = JIT_CODE_HEADROOM;
    em.pos = 0;
    em.overflow = false;
    em.bails = jit->bails;
    em.bail_count = 0;
    em.cur_va = va_start;
    em.insns_done = 0;
    em.hot_reg[0] = hot_reg[0];
    em.hot_reg[1] = hot_reg[1];
    em.hot_reg[2] = hot_reg[2];
    em.hot_dirty_mask = 0;
    em.chain_count = 0;

    /* Prologue (fn): preserve callee-saved regs and reserve 24B scratch (16B aligned) */
    em_push(&em, XR_RBX);
    em_push(&em, XR_RBP);
#if defined(JIT_ABI_WIN64)
    em_push(&em, XR_RSI);
    em_push(&em, XR_RDI);
#endif
    em_push(&em, XR_R12);
    em_push(&em, XR_R13);
    em_push(&em, XR_R14);
    em_push(&em, XR_R15);
    em8(&em, 0x48); em8(&em, 0x83); em8(&em, 0xEC); em8(&em, 0x18); /* sub rsp, 24 */
#if defined(JIT_ABI_WIN64)
    em_mov_rr64(&em, XR_RBX, XR_RCX); /* cpu */
    em_mov_rr64(&em, XR_R13, XR_RDX); /* max_insns */
#else
    em_mov_rr64(&em, XR_RBX, XR_RDI); /* cpu */
    em_mov_rr64(&em, XR_R13, XR_RSI); /* max_insns */
#endif
    /* xor r12d, r12d */
    em8(&em, 0x45); em8(&em, 0x31); em8(&em, 0xE4);
    /* r14 = &cpu->atc_r[is_super][0], r15 = &cpu->atc_w[is_super][0] */
    int32_t atc_r_off = (int32_t)(offsetof(m68060_cpu_t, atc_r) + (is_super ? sizeof(cpu->atc_r[0]) : 0U));
    int32_t atc_w_off = (int32_t)(offsetof(m68060_cpu_t, atc_w) + (is_super ? sizeof(cpu->atc_w[0]) : 0U));
    em_lea_base_disp(&em, XR_R14, XR_RBX, atc_r_off);
    em_lea_base_disp(&em, XR_R15, XR_RBX, atc_w_off);
    /* C entry already verified max_insns >= insn_count -> skip chained budget guard */
    uint32_t j_skip_guard = em_jmp_rel32(&em);

    /* Chained entry (body): verify remaining budget >= insn_count before entering block */
    uint32_t body_off = (uint32_t)em.pos;
    /* lea rax, [r12 + insn_count_disp32] */
    em8(&em, 0x49); em8(&em, 0x8D); em8(&em, 0x84); em8(&em, 0x24);
    uint32_t guard_disp_off = (uint32_t)em.pos;
    em32(&em, 0);
    /* cmp rax, r13 */
    em8(&em, 0x4C); em8(&em, 0x39); em8(&em, 0xE8);
    /* ja budget_exit */
    uint32_t j_budget_exit = em_jcc_rel32(&em, 0x87);

    uint32_t load_hot_off = (uint32_t)em.pos;
    patch_rel32(&em, j_skip_guard, load_hot_off);
    em_load_hot_regs(&em);

    uint32_t loop_top_off = (uint32_t)em.pos;

    dec_t dec;
    dec.page_ptr = host_page;
    dec.page_va = va_start & 0xFFFFF000U;
    dec.cur_va = va_start;

    uint32_t va_min = va_start;
    uint32_t va_max = va_start;
    int bra_follows = 0;

    uint32_t exit_patches[8];
    int exit_patch_count = 0;
    uint16_t insn_count = 0;
    uint16_t fpu_count = 0;
    bool terminated = false;

    while (insn_count < JIT_MAX_INSNS && !terminated && !em.overflow) {
        if (em.pos + 1024U > em.cap) break;
        uint32_t saved_va = dec.cur_va;
        uint32_t insn_end_va = saved_va;
        bool followed_bra = false;
        size_t saved_pos = em.pos;
        uint32_t saved_bails = em.bail_count;
        uint8_t saved_chains = em.chain_count;
        uint8_t saved_dirty_mask = em.hot_dirty_mask;
        bool is_fpu_insn = false;
        bool need_ccr = true, need_x = true, need_fp_cc = true, need_fpiar = true;
        if (use_opts && insn_count < pre_count) {
            need_ccr   = meta[insn_count].need_ccr != 0;
            need_x     = meta[insn_count].need_x != 0;
            need_fp_cc = meta[insn_count].need_fp_cc != 0;
            need_fpiar = meta[insn_count].need_fpiar != 0;
        }
        em.cur_va = saved_va;
        em.insns_done = insn_count;

        uint16_t op = 0;
        if (!dec_fetch16(&dec, &op)) break;

        uint16_t group = (op >> 12) & 0xFU;
        int rhi  = (op >> 9) & 7;
        int mode = (op >> 3) & 7;
        int reg  = op & 7;
        bool ok = false;

        /* 0x4E71: NOP */
        if (op == 0x4E71U) {
            ok = true;
        }
        /* 0x7xxx: MOVEQ (bit 8 == 0) */
        else if (group == 0x7 && !(op & 0x0100U)) {
            uint32_t v = (uint32_t)(int32_t)(int8_t)(op & 0xFFU);
            em_mov_r32_imm(&em, XR_RAX, v);
            em_store_d(&em, rhi, XR_RAX, 4);
            if (need_ccr) em_ccr_nz(&em, 4);
            ok = true;
        }
        /* 0x1, 0x2, 0x3: MOVE / MOVEA */
        else if (group == 0x1 || group == 0x2 || group == 0x3) {
            int sz = (group == 1) ? 1 : (group == 3 ? 2 : 4);
            int dmode = (op >> 6) & 7;
            jea_t src, dst;
            if (dec_ea(&dec, mode, reg, sz, false, &src) &&
                dec_ea(&dec, dmode, rhi, sz, true, &dst) &&
                !(dmode == 1 && sz == 1) &&
                ea_is_writable(&dst)) {
                bool conflict = (src.kind == 2 && (src.mode == 3 || src.mode == 4) &&
                                 ea_uses_an(&dst, src.reg));
                if (!conflict) {
                    if (src.kind == 0) em_load_d(&em, XR_RDX, src.reg, sz);
                    else em_read_ea(&em, &src, XR_RDX, is_super);
                    if (dst.kind == 0) {
                        em_commit_ea(&em, &src);
                        em_store_d(&em, dst.reg, XR_RDX, sz);
                        if (need_ccr) {
                            em_mov_rr32(&em, XR_RAX, XR_RDX);
                            em_ccr_nz(&em, sz);
                        }
                    } else if (dst.kind == 1) {
                        em_commit_ea(&em, &src);
                        if (sz == 2) {
                            /* movsx edx, dx */
                            em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xD2);
                        }
                        em_store_a(&em, dst.reg, XR_RDX);
                        /* MOVEA does not modify CCR */
                    } else {
                        em_ea_addr(&em, &dst, is_super);
                        em_atc_lookup(&em, sz, true, is_super);
                        em_mov_rr32(&em, XR_RCX, XR_RDX);
                        em_be_write_r10_ecx(&em, sz);
                        em_commit_ea(&em, &src);
                        em_commit_ea(&em, &dst);
                        if (need_ccr) {
                            em_mov_rr32(&em, XR_RAX, XR_RDX);
                            em_ccr_nz(&em, sz);
                        }
                    }
                    ok = true;
                }
            }
        }
        /* 0x4: SWAP, EXT.W, EXT.L, EXTB.L, LEA, PEA, LINK.W, UNLK, CLR, NEG, NOT, TST, JMP, JSR, RTS */
        else if (group == 0x4) {
            if (op == 0x4E75U) { /* RTS */
                em_load_a(&em, XR_RAX, 7, 4);
                em_atc_lookup(&em, 4, false, is_super);
                em_be_read_r10(&em, XR_RAX, 4);
                em_store_mem(&em, XR_RBX, (int32_t)OFF_PC, XR_RAX, 4);
                em_add_a_imm(&em, 7, 4);
                em_flush_hot_regs(&em);
                em_add_r12(&em, (uint32_t)insn_count + 1U);
                em_ibtc_dispatch(&em, jit, is_super);
                if (exit_patch_count < 8) exit_patches[exit_patch_count++] = em_jmp_rel32(&em);
                ok = true;
                terminated = true;
            } else if ((op & 0xFFC0U) == 0x4EC0U) { /* JMP */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind == 2 &&
                    (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) {
                    em_ea_addr(&em, &ea, is_super);
                    em_store_mem(&em, XR_RBX, (int32_t)OFF_PC, XR_RAX, 4);
                    em_flush_hot_regs(&em);
                    em_add_r12(&em, (uint32_t)insn_count + 1U);
                    if (!ea.is_abs) em_ibtc_dispatch(&em, jit, is_super);
                    if (exit_patch_count < 8) exit_patches[exit_patch_count++] = em_jmp_rel32(&em);
                    ok = true;
                    terminated = true;
                }
            } else if ((op & 0xFFC0U) == 0x4E80U) { /* JSR */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind == 2 &&
                    (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) {
                    if (ea.is_abs && em.chain_count < JIT_MAX_CHAINS) {
                        em_push32_sp(&em, dec.cur_va, is_super);
                        em_exit_chain_to_pc(&em, (uint32_t)insn_count + 1U, ea.abs_va, NULL, NULL);
                    } else {
                        em_ea_addr(&em, &ea, is_super);
                        em_mov_rr32(&em, XR_RDX, XR_RAX); /* save target in EDX */
                        em_push32_sp(&em, dec.cur_va, is_super);
                        em_store_mem(&em, XR_RBX, (int32_t)OFF_PC, XR_RDX, 4);
                        em_flush_hot_regs(&em);
                        em_add_r12(&em, (uint32_t)insn_count + 1U);
                        em_mov_rr32(&em, XR_RAX, XR_RDX);
                        em_ibtc_dispatch(&em, jit, is_super);
                        if (exit_patch_count < 8) exit_patches[exit_patch_count++] = em_jmp_rel32(&em);
                    }
                    ok = true;
                    terminated = true;
                }
            } else if ((op & 0xFFF8U) == 0x4840U) { /* SWAP */
                em_load_d(&em, XR_RAX, reg, 4);
                em8(&em, 0xC1); em8(&em, 0xC0); em8(&em, 16); /* rol eax, 16 */
                em_store_d(&em, reg, XR_RAX, 4);
                if (need_ccr) em_ccr_nz(&em, 4);
                ok = true;
            } else if ((op & 0xFFC0U) == 0x4840U && mode >= 2) { /* PEA */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind == 2 &&
                    (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) {
                    em_ea_addr(&em, &ea, is_super);
                    em_mov_rr32(&em, XR_RDX, XR_RAX);
                    em_load_a(&em, XR_RAX, 7, 4);
                    em_add_r32_imm(&em, XR_RAX, -4);
                    em_atc_lookup(&em, 4, true, is_super);
                    em_mov_rr32(&em, XR_RCX, XR_RDX);
                    em_be_write_r10_ecx(&em, 4);
                    em_add_a_imm(&em, 7, -4);
                    ok = true;
                }
            } else if ((op & 0xFFF8U) == 0x4880U || (op & 0xFFF8U) == 0x48C0U || (op & 0xFFF8U) == 0x49C0U) {
                /* EXT.W / EXT.L / EXTB.L (MUST precede LEA!) */
                if ((op & 0xFFF8U) == 0x4880U) {
                    em_load_d_s(&em, XR_RAX, reg, 1);
                    em_store_d(&em, reg, XR_RAX, 2);
                    if (need_ccr) em_ccr_nz(&em, 2);
                } else if ((op & 0xFFF8U) == 0x48C0U) {
                    em_load_d_s(&em, XR_RAX, reg, 2);
                    em_store_d(&em, reg, XR_RAX, 4);
                    if (need_ccr) em_ccr_nz(&em, 4);
                } else {
                    em_load_d_s(&em, XR_RAX, reg, 1);
                    em_store_d(&em, reg, XR_RAX, 4);
                    if (need_ccr) em_ccr_nz(&em, 4);
                }
                ok = true;
            } else if ((op & 0xFFC0U) == 0x4C00U) { /* MULU.L / MULS.L */
                uint16_t ext;
                jea_t ea;
                if (dec_fetch16(&dec, &ext) && dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind != 1) {
                    bool sz64 = (ext & 0x0400U) != 0;
                    bool is_signed = (ext & 0x0800U) != 0;
                    int dq = (ext >> 12) & 7;
                    int dh = ext & 7;
                    em_read_ea(&em, &ea, XR_RCX, is_super);
                    em_commit_ea(&em, &ea);
                    em_load_d(&em, XR_RAX, dq, 4);
                    em8(&em, 0xF7); em8(&em, is_signed ? 0xE9 : 0xE1); /* imul/mul ecx -> edx:eax */
                    em_store_d(&em, dq, XR_RAX, 4);
                    if (sz64) em_store_d(&em, dh, XR_RDX, 4);
                    if (need_ccr) {
                    /* Z = ((eax | edx) == 0) << 2 into r8d */
                    em8(&em, 0x41); em8(&em, 0x89); em8(&em, 0xC1);             /* mov r9d, eax */
                    em8(&em, 0x41); em8(&em, 0x09); em8(&em, 0xD1);             /* or r9d, edx */
                    em8(&em, 0x41); em8(&em, 0x0F); em8(&em, 0x94); em8(&em, 0xC0); /* setz r8b */
                    em8(&em, 0x45); em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC0); /* movzx r8d, r8b */
                    em8(&em, 0x41); em8(&em, 0xC1); em8(&em, 0xE0); em8(&em, 2);    /* shl r8d, 2 */
                    /* N = bit 31 of edx (signed or 64-bit) else bit 31 of eax */
                    if (is_signed || sz64) { em8(&em, 0x85); em8(&em, 0xD2); }  /* test edx, edx */
                    else { em8(&em, 0x85); em8(&em, 0xC0); }                    /* test eax, eax */
                    em8(&em, 0x41); em8(&em, 0x0F); em8(&em, 0x98); em8(&em, 0xC1); /* sets r9b */
                    em8(&em, 0x45); em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC9); /* movzx r9d, r9b */
                    em8(&em, 0x41); em8(&em, 0xC1); em8(&em, 0xE1); em8(&em, 3);    /* shl r9d, 3 */
                    em8(&em, 0x45); em8(&em, 0x09); em8(&em, 0xC8);             /* or r8d, r9d */
                    /* V = 0 (64-bit), edx != 0 (unsigned 32-bit), edx != (eax>>31) (signed 32-bit) */
                    if (!sz64) {
                        if (!is_signed) {
                            em8(&em, 0x85); em8(&em, 0xD2);                     /* test edx, edx */
                        } else {
                            em8(&em, 0x41); em8(&em, 0x89); em8(&em, 0xC1);     /* mov r9d, eax */
                            em8(&em, 0x41); em8(&em, 0xC1); em8(&em, 0xF9); em8(&em, 31); /* sar r9d, 31 */
                            em8(&em, 0x44); em8(&em, 0x39); em8(&em, 0xCA);     /* cmp edx, r9d */
                        }
                        em8(&em, 0x41); em8(&em, 0x0F); em8(&em, 0x95); em8(&em, 0xC1); /* setnz r9b */
                        em8(&em, 0x45); em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC9); /* movzx r9d, r9b */
                        em8(&em, 0x41); em8(&em, 0xC1); em8(&em, 0xE1); em8(&em, 1);    /* shl r9d, 1 */
                        em8(&em, 0x45); em8(&em, 0x09); em8(&em, 0xC8);         /* or r8d, r9d */
                    }
                    em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
                    em_alu_r_imm(&em, 4, 4, XR_RCX, 0xF0U);
                    em8(&em, 0x44); em8(&em, 0x09); em8(&em, 0xC1);             /* or ecx, r8d */
                    em_store_mem(&em, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
                    }
                    ok = true;
                }
            } else if ((op & 0xFFC0U) == 0x4C40U) { /* DIVU.L / DIVS.L (32-bit) */
                uint16_t ext;
                jea_t ea;
                if (dec_fetch16(&dec, &ext) && !(ext & 0x0400U) &&
                    dec_ea(&dec, mode, reg, 4, false, &ea) && ea.kind != 1) {
                    bool is_signed = (ext & 0x0800U) != 0;
                    int dq = (ext >> 12) & 7;
                    int dr = ext & 7;
                    em_read_ea(&em, &ea, XR_RCX, is_super);
                    /* Div-by-zero bailout BEFORE committing EA or registers */
                    em8(&em, 0x85); em8(&em, 0xC9); /* test ecx, ecx */
                    em_add_bail(&em, em_jcc_rel32(&em, 0x84));
                    em_load_d(&em, XR_RAX, dq, 4);
                    if (is_signed) {
                        /* Overflow bailout if dividend == INT32_MIN && divisor == -1 */
                        em8(&em, 0x3D); em32(&em, 0x80000000U); /* cmp eax, 0x80000000 */
                        uint32_t j_no_ovf = em_jcc_rel32(&em, 0x85);
                        em8(&em, 0x83); em8(&em, 0xF9); em8(&em, 0xFF); /* cmp ecx, -1 */
                        em_add_bail(&em, em_jcc_rel32(&em, 0x84));
                        patch_rel32(&em, j_no_ovf, (uint32_t)em.pos);
                    }
                    em_commit_ea(&em, &ea);
                    if (is_signed) {
                        em8(&em, 0x99);             /* cdq */
                        em8(&em, 0xF7); em8(&em, 0xF9); /* idiv ecx */
                    } else {
                        em8(&em, 0x31); em8(&em, 0xD2); /* xor edx, edx */
                        em8(&em, 0xF7); em8(&em, 0xF1); /* div ecx */
                    }
                    if (dr != dq) em_store_d(&em, dr, XR_RDX, 4);
                    em_store_d(&em, dq, XR_RAX, 4);
                    if (need_ccr) em_ccr_nz(&em, 4);
                    ok = true;
                }
            } else if ((op & 0xFB80U) == 0x4880U && mode >= 2) { /* MOVEM.W / MOVEM.L */
                int dir = (op >> 10) & 1; /* 0=reg->mem, 1=mem->reg */
                int sz  = (op & 0x0040U) ? 4 : 2;
                uint16_t mask;
                if (dec_fetch16(&dec, &mask)) {
                    int nregs = 0;
                    for (int i = 0; i < 16; i++) if (mask & (1U << i)) nregs++;
                    int32_t tot = nregs * sz;
                    if (!dir && mode == 4) {
                        if (nregs > 0) {
                            em_load_mem(&em, XR_RAX, XR_RBX, (int32_t)off_a(reg), 4);
                            em_add_r32_imm(&em, XR_RAX, -tot);
                            em_atc_lookup(&em, tot, true, is_super);
                            int32_t off = tot;
                            for (int i = 0; i < 16; i++) {
                                if (mask & (1U << i)) {
                                    off -= sz;
                                    int rn = 15 - i;
                                    int32_t roff = (int32_t)(rn >= 8 ? off_a(rn - 8) : off_d(rn));
                                    em_load_mem(&em, XR_RCX, XR_RBX, roff, sz);
                                    em_be_write_r10_ecx_disp(&em, off, sz);
                                }
                            }
                            em_add_mem32_imm(&em, XR_RBX, (int32_t)off_a(reg), -tot);
                        }
                        ok = true;
                    } else if (dir && mode == 3) {
                        if (nregs > 0) {
                            em_load_mem(&em, XR_RAX, XR_RBX, (int32_t)off_a(reg), 4);
                            em_mov_rr32(&em, XR_RDX, XR_RAX);
                            em_add_r32_imm(&em, XR_RDX, tot);
                            em_atc_lookup(&em, tot, false, is_super);
                            int32_t off = 0;
                            for (int i = 0; i < 16; i++) {
                                if (mask & (1U << i)) {
                                    em_be_read_r10_disp(&em, XR_RAX, off, sz);
                                    if (sz == 2) { em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC0); } /* movsx eax, ax */
                                    int32_t roff = (int32_t)(i >= 8 ? off_a(i - 8) : off_d(i));
                                    em_store_mem(&em, XR_RBX, roff, XR_RAX, 4);
                                    off += sz;
                                }
                            }
                            em_store_mem(&em, XR_RBX, (int32_t)off_a(reg), XR_RDX, 4);
                            em_inval_d(&em, -1);
                        }
                        ok = true;
                    } else if (mode == 2 || mode == 5 || mode == 6 ||
                               (mode == 7 && (dir ? reg <= 3 : reg <= 1))) {
                        jea_t ea;
                        if (dec_ea(&dec, mode, reg, sz, !dir, &ea) && ea.kind == 2) {
                            if (nregs > 0) {
                                em_ea_addr(&em, &ea, is_super);
                                em_atc_lookup(&em, tot, !dir, is_super);
                                int32_t off = 0;
                                for (int i = 0; i < 16; i++) {
                                    if (mask & (1U << i)) {
                                        int32_t roff = (int32_t)(i >= 8 ? off_a(i - 8) : off_d(i));
                                        if (!dir) {
                                            em_load_mem(&em, XR_RCX, XR_RBX, roff, sz);
                                            em_be_write_r10_ecx_disp(&em, off, sz);
                                        } else {
                                            em_be_read_r10_disp(&em, XR_RAX, off, sz);
                                            if (sz == 2) { em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC0); }
                                            em_store_mem(&em, XR_RBX, roff, XR_RAX, 4);
                                        }
                                        off += sz;
                                    }
                                }
                                if (dir) em_inval_d(&em, -1);
                            }
                            ok = true;
                        }
                    }
                }
            } else if ((op & 0xF1C0U) == 0x41C0U &&
                       (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) { /* LEA */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 4, false, &ea)) {
                    em_ea_addr(&em, &ea, is_super);
                    em_store_a(&em, rhi, XR_RAX);
                    ok = true;
                }
            } else if ((op & 0xFFF8U) == 0x4E50U) { /* LINK.W */
                uint16_t dw;
                if (dec_fetch16(&dec, &dw)) {
                    int32_t disp = (int32_t)(int16_t)dw;
                    em_load_a(&em, XR_RDX, reg, 4);
                    em_load_a(&em, XR_RAX, 7, 4);
                    em_add_r32_imm(&em, XR_RAX, -4);
                    em_atc_lookup(&em, 4, true, is_super);
                    em_mov_rr32(&em, XR_RCX, XR_RDX);
                    em_be_write_r10_ecx(&em, 4);
                    if (reg != 7) {
                        em_load_a(&em, XR_RCX, 7, 4);
                        em_add_r32_imm(&em, XR_RCX, -4);
                        em_store_a(&em, reg, XR_RCX);
                        em_add_r32_imm(&em, XR_RCX, disp);
                        em_store_a(&em, 7, XR_RCX);
                    } else {
                        em_add_a_imm(&em, 7, disp - 4);
                    }
                    ok = true;
                }
            } else if ((op & 0xFFF8U) == 0x4E58U) { /* UNLK */
                em_load_a(&em, XR_RAX, reg, 4);
                em_atc_lookup(&em, 4, false, is_super);
                em_be_read_r10(&em, XR_RDX, 4);
                em_load_a(&em, XR_RCX, reg, 4);
                em_add_r32_imm(&em, XR_RCX, 4);
                em_store_a(&em, 7, XR_RCX);
                em_store_a(&em, reg, XR_RDX);
                ok = true;
            } else if ((op & 0xFF00U) == 0x4200U || (op & 0xFF00U) == 0x4400U ||
                       (op & 0xFF00U) == 0x4600U || (op & 0xFF00U) == 0x4A00U) {
                /* CLR (42), NEG (44), NOT (46), TST (4A) */
                uint32_t sub = (op >> 8) & 0xFU;
                int sz_code = (op >> 6) & 3;
                if (sz_code < 3) {
                    int sz = 1 << sz_code;
                    jea_t ea;
                    if (dec_ea(&dec, mode, reg, sz, sub != 0xA, &ea) &&
                        (sub == 0xA || (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea))))) {
                        if (sub == 0x2) { /* CLR */
                            if (ea.kind == 0) {
                                em_mov_r32_imm(&em, XR_RAX, 0);
                                em_store_d(&em, ea.reg, XR_RAX, sz);
                            } else {
                                em_ea_addr(&em, &ea, is_super);
                                em_atc_lookup(&em, sz, true, is_super);
                                em_mov_r32_imm(&em, XR_RCX, 0);
                                em_store_mem(&em, XR_R10, 0, XR_RCX, sz);
                                em_commit_ea(&em, &ea);
                            }
                            if (need_ccr) em_ccr_clr_z(&em);
                            ok = true;
                        } else if (sub == 0xA) { /* TST */
                            if (ea.kind == 0) {
                                if (need_ccr) { em_load_d(&em, XR_RAX, ea.reg, sz); em_ccr_nz(&em, sz); }
                            } else {
                                em_read_ea(&em, &ea, XR_RAX, is_super);
                                em_commit_ea(&em, &ea);
                                if (need_ccr) em_ccr_nz(&em, sz);
                            }
                            ok = true;
                        } else { /* NEG / NOT */
                            if (ea.kind == 0) {
                                em_load_d(&em, XR_RAX, ea.reg, sz);
                                if (sub == 0x4) {
                                    em_neg_r(&em, sz, XR_RAX);
                                    em_store_d(&em, ea.reg, XR_RAX, sz);
                                    if (need_ccr) em_ccr_from_flags(&em, need_x, false);
                                } else {
                                    em_not_r(&em, sz, XR_RAX);
                                    em_store_d(&em, ea.reg, XR_RAX, sz);
                                    if (need_ccr) em_ccr_nz(&em, sz);
                                }
                            } else {
                                em_ea_addr(&em, &ea, is_super);
                                em_atc_lookup(&em, sz, true, is_super);
                                em_be_read_r10(&em, XR_RAX, sz);
                                if (sub == 0x4) {
                                    em_neg_r(&em, sz, XR_RAX);
                                    em_mov_rr32(&em, XR_R11, XR_RAX);
                                    if (need_ccr) em_ccr_from_flags(&em, need_x, false);
                                    em_mov_rr32(&em, XR_RCX, XR_R11);
                                    em_be_write_r10_ecx(&em, sz);
                                    em_commit_ea(&em, &ea);
                                } else {
                                    em_not_r(&em, sz, XR_RAX);
                                    em_mov_rr32(&em, XR_RDX, XR_RAX);
                                    em_mov_rr32(&em, XR_RCX, XR_RAX);
                                    em_be_write_r10_ecx(&em, sz);
                                    em_commit_ea(&em, &ea);
                                    if (need_ccr) { em_mov_rr32(&em, XR_RAX, XR_RDX); em_ccr_nz(&em, sz); }
                                }
                            }
                            ok = true;
                        }
                    }
                }
            }
        }
        /* 0x5: ADDQ / SUBQ / DBcc */
        else if (group == 0x5) {
            if ((op & 0x00C0U) == 0x00C0U && mode == 1) { /* DBcc */
                uint16_t dw;
                if (dec_fetch16(&dec, &dw)) {
                    int cc = (op >> 8) & 0xF;
                    uint32_t target_va = saved_va + 2U + (uint32_t)(int32_t)(int16_t)dw;
                    uint32_t next_va = dec.cur_va;
                    uint32_t block_insns = (uint32_t)insn_count + 1U;
                    uint32_t skip_cc = 0xFFFFFFFFU;
                    uint32_t cc_taken = em_emit_branch_if_cc(&em, cc, &skip_cc);
                    uint32_t ft_p1 = cc_taken;
                    uint32_t ft_p2 = skip_cc;
                    if (cc == 14) {
                        patch_rel32(&em, skip_cc, (uint32_t)em.pos);
                        ft_p2 = 0xFFFFFFFFU;
                    }
                    em_load_d(&em, XR_RAX, reg, 2);
                    em_alu_r_imm(&em, 5, 2, XR_RAX, 1);
                    em_store_d(&em, reg, XR_RAX, 2);
                    em8(&em, 0x66); em8(&em, 0x83); em8(&em, 0xF8); em8(&em, 0xFF); /* cmp ax, -1 */
                    uint32_t cnt_done = em_jcc_rel32(&em, 0x84); /* je fallthrough */

                    /* Loop taken! */
                    em_add_r12(&em, block_insns);
                    if (target_va == va_start) {
                        if (exit_patch_count < 8)
                            exit_patches[exit_patch_count++] = em_self_loop_or_exit(&em, loop_top_off, block_insns, target_va);
                    } else if (em.chain_count < JIT_MAX_CHAINS) {
                        em_exit_chain_to_pc(&em, 0, target_va, NULL, NULL);
                    } else {
                        em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_PC, target_va);
                        if (exit_patch_count < 8) exit_patches[exit_patch_count++] = em_jmp_rel32(&em);
                    }

                    /* Fallthrough target */
                    uint32_t ft_off = (uint32_t)em.pos;
                    if (ft_p1 != 0xFFFFFFFFU) patch_rel32(&em, ft_p1, ft_off);
                    if (ft_p2 != 0xFFFFFFFFU) patch_rel32(&em, ft_p2, ft_off);
                    patch_rel32(&em, cnt_done, ft_off);
                    if (em.chain_count < JIT_MAX_CHAINS) {
                        em_exit_chain_to_pc(&em, block_insns, next_va, NULL, NULL);
                    } else if (exit_patch_count < 8) {
                        exit_patches[exit_patch_count++] = em_exit_to_pc(&em, block_insns, next_va);
                    }
                    ok = true;
                    terminated = true;
                }
            } else if ((op & 0x00C0U) == 0x00C0U && mode != 1 && !(mode == 7 && reg >= 2)) { /* Scc */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 1, true, &ea) &&
                    (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    int cc = (op >> 8) & 0xF;
                    if (cc == 0) {
                        em_mov_r32_imm(&em, XR_RDX, 0xFFU);
                    } else if (cc == 1) {
                        em_mov_r32_imm(&em, XR_RDX, 0U);
                    } else {
                        em_mov_r32_imm(&em, XR_RDX, 0U);
                        uint32_t skip_cc = 0xFFFFFFFFU;
                        uint32_t cc_taken = em_emit_branch_if_cc(&em, cc, &skip_cc);
                        uint32_t j_done = em_jmp_rel32(&em);
                        uint32_t set_off = (uint32_t)em.pos;
                        if (cc_taken != 0xFFFFFFFFU) patch_rel32(&em, cc_taken, set_off);
                        if (cc == 15 && skip_cc != 0xFFFFFFFFU) patch_rel32(&em, skip_cc, set_off);
                        em_mov_r32_imm(&em, XR_RDX, 0xFFU);
                        uint32_t done_off = (uint32_t)em.pos;
                        patch_rel32(&em, j_done, done_off);
                        if (cc == 14 && skip_cc != 0xFFFFFFFFU) patch_rel32(&em, skip_cc, done_off);
                    }
                    if (ea.kind == 0) {
                        em_store_d(&em, ea.reg, XR_RDX, 1);
                    } else {
                        em_ea_addr(&em, &ea, is_super);
                        em_atc_lookup(&em, 1, true, is_super);
                        em_mov_rr32(&em, XR_RCX, XR_RDX);
                        em_be_write_r10_ecx(&em, 1);
                        em_commit_ea(&em, &ea);
                    }
                    ok = true;
                }
            } else if ((op & 0x00C0U) != 0x00C0U) { /* ADDQ / SUBQ */
                uint32_t q = rhi ? (uint32_t)rhi : 8U;
                int sz = 1 << ((op >> 6) & 3);
                int is_sub = (op & 0x0100U) != 0;
                if (mode == 1) {
                    em_add_a_imm(&em, reg, is_sub ? -(int32_t)q : (int32_t)q);
                    ok = true;
                } else {
                    jea_t ea;
                    if (dec_ea(&dec, mode, reg, sz, true, &ea) &&
                        (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                        if (ea.kind == 0) {
                            em_load_d(&em, XR_RAX, ea.reg, sz);
                            em_alu_r_imm(&em, is_sub ? 5 : 0, sz, XR_RAX, q);
                            em_store_d(&em, ea.reg, XR_RAX, sz);
                            if (need_ccr) em_ccr_from_flags(&em, need_x, false);
                        } else {
                            em_ea_addr(&em, &ea, is_super);
                            em_atc_lookup(&em, sz, true, is_super);
                            em_be_read_r10(&em, XR_RAX, sz);
                            em_alu_r_imm(&em, is_sub ? 5 : 0, sz, XR_RAX, q);
                            em_mov_rr32(&em, XR_R11, XR_RAX);
                            if (need_ccr) em_ccr_from_flags(&em, need_x, false);
                            em_mov_rr32(&em, XR_RCX, XR_R11);
                            em_be_write_r10_ecx(&em, sz);
                            em_commit_ea(&em, &ea);
                        }
                        ok = true;
                    }
                }
            }
        }
        /* 0x6: Bcc / BRA / BSR */
        else if (group == 0x6) {
            int cc = (op >> 8) & 0xF;
            int32_t disp = (int8_t)(op & 0xFFU);
            bool fetch_ok = true;
            if (disp == 0) {
                uint16_t w;
                fetch_ok = dec_fetch16(&dec, &w);
                disp = (int32_t)(int16_t)w;
            } else if (disp == -1) {
                uint32_t l;
                fetch_ok = dec_fetch32(&dec, &l);
                disp = (int32_t)l;
            }
            if (fetch_ok) {
                uint32_t target_va = saved_va + 2U + (uint32_t)disp;
                uint32_t next_va = dec.cur_va;
                uint32_t block_insns = (uint32_t)insn_count + 1U;
                if (cc == 1) { /* BSR */
                    em_push32_sp(&em, next_va, is_super);
                    if (em.chain_count < JIT_MAX_CHAINS) {
                        em_exit_chain_to_pc(&em, block_insns, target_va, NULL, NULL);
                    } else if (exit_patch_count < 8) {
                        exit_patches[exit_patch_count++] = em_exit_to_pc(&em, block_insns, target_va);
                    }
                    ok = true;
                    terminated = true;
                } else if (cc == 0 && target_va != va_start && bra_follows < 2 &&
                           (target_va & 0xFFFFF000U) == dec.page_va &&
                           (insn_count + 1U) < JIT_MAX_INSNS) {
                    /* Superblock optimization: follow same-page BRA into GCC rotated loop headers */
                    insn_end_va = dec.cur_va;
                    dec.cur_va = target_va;
                    bra_follows++;
                    followed_bra = true;
                    ok = true;
                } else {
                    uint32_t skip_cc = 0xFFFFFFFFU;
                    uint32_t taken_p = em_emit_branch_if_cc(&em, cc, &skip_cc);
                    if (cc == 14 && skip_cc != 0xFFFFFFFFU) {
                        patch_rel32(&em, skip_cc, (uint32_t)em.pos);
                        skip_cc = 0xFFFFFFFFU;
                    }
                    /* Not-taken path */
                    if (cc != 0) {
                        if (em.chain_count < JIT_MAX_CHAINS) {
                            em_exit_chain_to_pc(&em, block_insns, next_va, NULL, NULL);
                        } else if (exit_patch_count < 8) {
                            exit_patches[exit_patch_count++] = em_exit_to_pc(&em, block_insns, next_va);
                        }
                    }
                    /* Taken path */
                    if (taken_p != 0xFFFFFFFFU) {
                        uint32_t t_off = (uint32_t)em.pos;
                        patch_rel32(&em, taken_p, t_off);
                        if (cc == 15 && skip_cc != 0xFFFFFFFFU) patch_rel32(&em, skip_cc, t_off);
                        em_add_r12(&em, block_insns);
                        if (target_va == va_start) {
                            if (exit_patch_count < 8)
                                exit_patches[exit_patch_count++] = em_self_loop_or_exit(&em, loop_top_off, block_insns, target_va);
                        } else if (em.chain_count < JIT_MAX_CHAINS) {
                            em_exit_chain_to_pc(&em, 0, target_va, NULL, NULL);
                        } else {
                            em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_PC, target_va);
                            if (exit_patch_count < 8) exit_patches[exit_patch_count++] = em_jmp_rel32(&em);
                        }
                    }
                    ok = true;
                    terminated = true;
                }
            }
        }
        /* 0x0: Bit ops (BTST/BCHG/BCLR/BSET) */
        else if (group == 0x0 && ((op & 0x0100U) || ((op & 0xFF00U) == 0x0800U)) &&
                 mode != 1 && (op & 0xFF00U) != 0x0E00U) {
            bool is_dyn = (op & 0x0100U) != 0;
            int bop = (op >> 6) & 3;
            uint16_t bw = 0;
            bool bit_ok = is_dyn || dec_fetch16(&dec, &bw);
            int bsz = (mode == 0) ? 4 : 1;
            jea_t ea;
            if (bit_ok && dec_ea(&dec, mode, reg, bsz, bop != 0, &ea) &&
                (ea.kind == 0 || (ea.kind == 3 && bop == 0) ||
                 (ea.kind == 2 && (bop == 0 || ea_is_writable(&ea))))) {
                if (is_dyn) {
                    em_load_d(&em, XR_RCX, rhi, 4);
                    if (bsz == 1) { em8(&em, 0x83); em8(&em, 0xE1); em8(&em, 7); } /* and ecx, 7 */
                    em_mov_r32_imm(&em, XR_RDX, 1U);
                    em8(&em, 0xD3); em8(&em, 0xE2); /* shl edx, cl */
                } else {
                    uint32_t bmod = (bsz == 4) ? ((uint32_t)bw & 31U) : ((uint32_t)bw & 7U);
                    em_mov_r32_imm(&em, XR_RDX, 1U << bmod);
                }
                if (ea.kind == 0) {
                    em_load_d(&em, XR_RAX, ea.reg, 4);
                } else if (ea.kind == 3) {
                    em_mov_r32_imm(&em, XR_RAX, ea.imm);
                } else {
                    em_ea_addr(&em, &ea, is_super);
                    em_atc_lookup(&em, 1, bop != 0, is_super);
                    em_be_read_r10(&em, XR_RAX, 1);
                }
                /* Update ONLY M68K_SR_Z (bit 2), preserving N/V/C/X and upper SR */
                if (need_ccr) {
                    em8(&em, 0x85); em8(&em, 0xD0);                                 /* test eax, edx */
                    em8(&em, 0x0F); em8(&em, 0x94); em8(&em, 0xC1);                 /* setz cl */
                    em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC9);                 /* movzx ecx, cl */
                    em8(&em, 0xC1); em8(&em, 0xE1); em8(&em, 2);                    /* shl ecx, 2 */
                    em_load_mem(&em, XR_R8, XR_RBX, (int32_t)OFF_SR, 1);
                    em_alu_r_imm(&em, 4, 4, XR_R8, 0xFBU);
                    em8(&em, 0x41); em8(&em, 0x09); em8(&em, 0xC8);                 /* or r8d, ecx */
                    em_store_mem(&em, XR_RBX, (int32_t)OFF_SR, XR_R8, 1);
                }
                if (bop != 0) {
                    if (bop == 1) { em8(&em, 0x31); em8(&em, 0xD0); }           /* xor eax, edx */
                    else if (bop == 2) { em8(&em, 0xF7); em8(&em, 0xD2); em8(&em, 0x21); em8(&em, 0xD0); } /* not edx; and eax, edx */
                    else { em8(&em, 0x09); em8(&em, 0xD0); }                    /* or eax, edx */
                    if (ea.kind == 0) {
                        em_store_d(&em, ea.reg, XR_RAX, 4);
                    } else {
                        em_mov_rr32(&em, XR_RCX, XR_RAX);
                        em_be_write_r10_ecx(&em, 1);
                    }
                }
                em_commit_ea(&em, &ea);
                ok = true;
            }
        }
        /* 0x0: Immediate ops (ORI, ANDI, SUBI, ADDI, EORI, CMPI) */
        else if (group == 0x0 && !((op & 0x0100U) || ((op & 0xFF00U) == 0x0800U)) &&
                 (op & 0xFF00U) != 0x0E00U && (op & 0x0138U) != 0x0108U &&
                 !(mode == 7 && reg == 4)) {
            int sub = (op >> 9) & 7;
            int sz_code = (op >> 6) & 3;
            if (sz_code < 3 && (sub == 0 || sub == 1 || sub == 2 || sub == 3 || sub == 5 || sub == 6)) {
                int sz = 1 << sz_code;
                uint32_t imm = 0;
                bool imm_ok = false;
                if (sz == 4) imm_ok = dec_fetch32(&dec, &imm);
                else {
                    uint16_t w;
                    imm_ok = dec_fetch16(&dec, &w);
                    imm = (sz == 1) ? (w & 0xFFU) : w;
                }
                jea_t ea;
                if (imm_ok && dec_ea(&dec, mode, reg, sz, sub != 6, &ea) &&
                    (sub == 6 ? (ea.kind != 1) : (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea))))) {
                    int alu = (sub == 0) ? 1 : (sub == 1) ? 4 : (sub == 2) ? 5 :
                              (sub == 3) ? 0 : (sub == 5) ? 6 : 7;
                    bool is_log = (sub == 0 || sub == 1 || sub == 5);
                    if (sub == 6) { /* CMPI */
                        if (ea.kind == 0) {
                            if (need_ccr) {
                                em_load_d(&em, XR_RAX, ea.reg, sz);
                                em_alu_r_imm(&em, 7, sz, XR_RAX, imm);
                                em_ccr_from_flags(&em, false, false);
                            }
                        } else {
                            em_read_ea(&em, &ea, XR_RAX, is_super);
                            if (need_ccr) {
                                em_alu_r_imm(&em, 7, sz, XR_RAX, imm);
                                em_ccr_from_flags(&em, false, false);
                            }
                            em_commit_ea(&em, &ea);
                        }
                    } else if (ea.kind == 0) {
                        em_load_d(&em, XR_RAX, ea.reg, sz);
                        em_alu_r_imm(&em, alu, sz, XR_RAX, imm);
                        em_store_d(&em, ea.reg, XR_RAX, sz);
                        if (need_ccr) {
                            if (is_log) em_ccr_nz(&em, sz);
                            else em_ccr_from_flags(&em, need_x, false);
                        }
                    } else {
                        em_ea_addr(&em, &ea, is_super);
                        em_atc_lookup(&em, sz, true, is_super);
                        em_be_read_r10(&em, XR_RAX, sz);
                        em_alu_r_imm(&em, alu, sz, XR_RAX, imm);
                        if (is_log) {
                            em_mov_rr32(&em, XR_RDX, XR_RAX);
                            em_mov_rr32(&em, XR_RCX, XR_RAX);
                            em_be_write_r10_ecx(&em, sz);
                            if (need_ccr) { em_mov_rr32(&em, XR_RAX, XR_RDX); em_ccr_nz(&em, sz); }
                        } else {
                            em_mov_rr32(&em, XR_R11, XR_RAX);
                            if (need_ccr) em_ccr_from_flags(&em, need_x, false);
                            em_mov_rr32(&em, XR_RCX, XR_R11);
                            em_be_write_r10_ecx(&em, sz);
                        }
                        em_commit_ea(&em, &ea);
                    }
                    ok = true;
                }
            }
        }
        /* 0x9 / 0xD: SUB / SUBA / ADD / ADDA (excluding ADDX/SUBX) */
        else if (group == 0x9 || group == 0xD) {
            int is_add = (group == 0xD);
            int opm = (op >> 6) & 7;
            if (opm == 3 || opm == 7) { /* SUBA / ADDA */
                int sz = (opm == 3) ? 2 : 4;
                jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, false, &ea)) {
                    if (ea.kind == 0) em_load_d(&em, XR_RAX, ea.reg, sz);
                    else em_read_ea(&em, &ea, XR_RAX, is_super);
                    if (sz == 2) { em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC0); } /* movsx eax, ax */
                    em_commit_ea(&em, &ea);
                    em_load_a(&em, XR_RCX, rhi, 4);
                    em_alu_rr(&em, is_add ? 0 : 5, 4, XR_RCX, XR_RAX);
                    em_store_a(&em, rhi, XR_RCX);
                    ok = true;
                }
            } else if (!(opm >= 4 && mode <= 1)) {
                int sz = 1 << (opm & 3);
                jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, opm >= 4, &ea) &&
                    !(opm < 4 && ea.kind == 1 && sz == 1) &&
                    (opm < 4 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    if (opm < 4) {
                        if (ea.kind == 0) em_load_d(&em, XR_RCX, ea.reg, sz);
                        else em_read_ea(&em, &ea, XR_RCX, is_super);
                        em_load_d(&em, XR_RAX, rhi, sz);
                        em_alu_rr(&em, is_add ? 0 : 5, sz, XR_RAX, XR_RCX);
                        em_store_d(&em, rhi, XR_RAX, sz);
                        if (need_ccr) em_ccr_from_flags(&em, need_x, false);
                        em_commit_ea(&em, &ea);
                    } else {
                        em_ea_addr(&em, &ea, is_super);
                        em_atc_lookup(&em, sz, true, is_super);
                        em_be_read_r10(&em, XR_RAX, sz);
                        em_load_d(&em, XR_RCX, rhi, sz);
                        em_alu_rr(&em, is_add ? 0 : 5, sz, XR_RAX, XR_RCX);
                        em_mov_rr32(&em, XR_R11, XR_RAX);
                        if (need_ccr) em_ccr_from_flags(&em, need_x, false);
                        em_mov_rr32(&em, XR_RCX, XR_R11);
                        em_be_write_r10_ecx(&em, sz);
                        em_commit_ea(&em, &ea);
                    }
                    ok = true;
                }
            } else if ((opm == 4 || opm == 5 || opm == 6) && mode == 0) { /* ADDX / SUBX Dn, Dn */
                int sz = 1 << (opm & 3);
                em_load_d(&em, XR_RAX, rhi, sz);
                em_load_d(&em, XR_RCX, reg, sz);
                em_load_mem(&em, XR_R9, XR_RBX, (int32_t)OFF_SR, 2);
                /* bt r9d, 4 -> CF = X */
                em8(&em, 0x41); em8(&em, 0x0F); em8(&em, 0xBA); em8(&em, 0xE1); em8(&em, 4);
                em_alu_rr(&em, is_add ? 2 : 3, sz, XR_RAX, XR_RCX); /* adc/sbb */
                em_store_d(&em, rhi, XR_RAX, sz);
                if (need_ccr) {
                em8(&em, 0x0F); em8(&em, 0x92); em8(&em, 0xC0);             /* setc al */
                em8(&em, 0x0F); em8(&em, 0x90); em8(&em, 0xC1);             /* seto cl */
                em8(&em, 0x0F); em8(&em, 0x94); em8(&em, 0xC2);             /* setz dl */
                em8(&em, 0x41); em8(&em, 0x0F); em8(&em, 0x98); em8(&em, 0xC0); /* sets r8b */
                em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC0);             /* movzx eax, al */
                em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC9);             /* movzx ecx, cl */
                em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xD2);             /* movzx edx, dl */
                em8(&em, 0x45); em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC0); /* movzx r8d, r8b */
                em_mov_rr32(&em, XR_R10, XR_RAX);
                em8(&em, 0x41); em8(&em, 0xC1); em8(&em, 0xE2); em8(&em, 4); /* X = C << 4 */
                em8(&em, 0x44); em8(&em, 0x09); em8(&em, 0xD0);             /* or eax, r10d */
                em8(&em, 0xC1); em8(&em, 0xE1); em8(&em, 1);                /* V = cl << 1 */
                em8(&em, 0x09); em8(&em, 0xC8);                             /* or eax, ecx */
                em8(&em, 0xC1); em8(&em, 0xE2); em8(&em, 2);                /* Z = (dl << 2) & old_sr */
                em8(&em, 0x44); em8(&em, 0x21); em8(&em, 0xCA);             /* and edx, r9d */
                em8(&em, 0x09); em8(&em, 0xD0);                             /* or eax, edx */
                em8(&em, 0x41); em8(&em, 0xC1); em8(&em, 0xE0); em8(&em, 3); /* N = r8b << 3 */
                em8(&em, 0x44); em8(&em, 0x09); em8(&em, 0xC0);             /* or eax, r8d */
                em8(&em, 0x41); em8(&em, 0x81); em8(&em, 0xE1); em32(&em, 0xFFE0U);
                em8(&em, 0x41); em8(&em, 0x09); em8(&em, 0xC1);             /* or r9d, eax */
                em_store_mem(&em, XR_RBX, (int32_t)OFF_SR, XR_R9, 2);
                }
                ok = true;
            }
        }
        /* 0x8 / 0xC: OR / AND / MULU.W / MULS.W / DIVU.W / DIVS.W / EXG */
        else if (group == 0x8 || group == 0xC) {
            int opm = (op >> 6) & 7;
            if (group == 0x8 && (opm == 3 || opm == 7)) { /* DIVU.W / DIVS.W */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 2, false, &ea) && ea.kind != 1) {
                    bool is_signed = (opm == 7);
                    em_read_ea(&em, &ea, XR_RCX, is_super);
                    if (is_signed) { em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC9); }
                    em8(&em, 0x85); em8(&em, 0xC9);
                    em_add_bail(&em, em_jcc_rel32(&em, 0x84));
                    em_commit_ea(&em, &ea);
                    em_load_d(&em, XR_RAX, rhi, 4);
                    if (is_signed) {
                        em8(&em, 0x3D); em32(&em, 0x80000000U);
                        uint32_t j_ok1 = em_jcc_rel32(&em, 0x85);
                        em8(&em, 0x83); em8(&em, 0xF9); em8(&em, 0xFF);
                        uint32_t j_ovf1 = em_jcc_rel32(&em, 0x84);
                        patch_rel32(&em, j_ok1, (uint32_t)em.pos);
                        em8(&em, 0x99);
                        em8(&em, 0xF7); em8(&em, 0xF9);
                        em8(&em, 0x44); em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC0);
                        em8(&em, 0x44); em8(&em, 0x39); em8(&em, 0xC0);
                        uint32_t j_ovf2 = em_jcc_rel32(&em, 0x85);
                        em8(&em, 0x25); em32(&em, 0x0000FFFFU);
                        em8(&em, 0xC1); em8(&em, 0xE2); em8(&em, 16);
                        em_alu_rr(&em, 1, 4, XR_RAX, XR_RDX);
                        em_store_d(&em, rhi, XR_RAX, 4);
                        if (need_ccr) em_ccr_nz(&em, 2);
                        uint32_t j_done = em_jmp_rel32(&em);
                        uint32_t ovf_off = (uint32_t)em.pos;
                        patch_rel32(&em, j_ovf1, ovf_off);
                        patch_rel32(&em, j_ovf2, ovf_off);
                        if (need_ccr) {
                            em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
                            em_alu_r_imm(&em, 4, 4, XR_RCX, 0xF0U);
                            em_alu_r_imm(&em, 1, 4, XR_RCX, M68K_SR_V);
                            em_store_mem(&em, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
                        }
                        patch_rel32(&em, j_done, (uint32_t)em.pos);
                    } else {
                        em_mov_rr32(&em, XR_RDX, XR_RAX);
                        em8(&em, 0xC1); em8(&em, 0xEA); em8(&em, 16);
                        em_alu_rr(&em, 7, 4, XR_RDX, XR_RCX);
                        uint32_t j_ovf = em_jcc_rel32(&em, 0x83);
                        em8(&em, 0x31); em8(&em, 0xD2);
                        em8(&em, 0xF7); em8(&em, 0xF1);
                        em8(&em, 0xC1); em8(&em, 0xE2); em8(&em, 16);
                        em_alu_rr(&em, 1, 4, XR_RAX, XR_RDX);
                        em_store_d(&em, rhi, XR_RAX, 4);
                        if (need_ccr) em_ccr_nz(&em, 2);
                        uint32_t j_done = em_jmp_rel32(&em);
                        patch_rel32(&em, j_ovf, (uint32_t)em.pos);
                        if (need_ccr) {
                            em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
                            em_alu_r_imm(&em, 4, 4, XR_RCX, 0xF0U);
                            em_alu_r_imm(&em, 1, 4, XR_RCX, M68K_SR_V);
                            em_store_mem(&em, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
                        }
                        patch_rel32(&em, j_done, (uint32_t)em.pos);
                    }
                    ok = true;
                }
            } else if (group == 0xC && (opm == 3 || opm == 7)) { /* MULU.W / MULS.W */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, 2, false, &ea) && ea.kind != 1) {
                    em_read_ea(&em, &ea, XR_RCX, is_super);
                    em_commit_ea(&em, &ea);
                    em_load_d(&em, XR_RAX, rhi, 2);
                    if (opm == 7) {
                        em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC0);
                        em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC9);
                    }
                    em8(&em, 0x0F); em8(&em, 0xAF); em8(&em, 0xC1);
                    em_store_d(&em, rhi, XR_RAX, 4);
                    if (need_ccr) em_ccr_nz(&em, 4);
                    ok = true;
                }
            } else if (group == 0xC && ((op & 0xF1F8U) == 0xC140U || (op & 0xF1F8U) == 0xC148U || (op & 0xF1F8U) == 0xC188U)) {
                int exm = (op >> 3) & 0x1F;
                int32_t o1 = (exm == 0x09) ? (int32_t)off_a(rhi) : (int32_t)off_d(rhi);
                int32_t o2 = (exm == 0x08) ? (int32_t)off_d(reg) : (int32_t)off_a(reg);
                em_load_mem(&em, XR_RAX, XR_RBX, o1, 4);
                em_load_mem(&em, XR_RCX, XR_RBX, o2, 4);
                em_store_mem(&em, XR_RBX, o1, XR_RCX, 4);
                em_store_mem(&em, XR_RBX, o2, XR_RAX, 4);
                em_inval_d(&em, -1);
                ok = true;
            } else if (opm != 3 && opm != 7 && (op & 0x01F0U) != 0x0100U) {
                int sz = 1 << (opm & 3);
                int alu = (group == 0x8) ? 1 : 4; /* OR / AND */
                jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, opm >= 4, &ea) && ea.kind != 1 &&
                    (opm < 4 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    if (opm < 4) {
                        if (ea.kind == 0) em_load_d(&em, XR_RCX, ea.reg, sz);
                        else em_read_ea(&em, &ea, XR_RCX, is_super);
                        em_load_d(&em, XR_RAX, rhi, sz);
                        em_alu_rr(&em, alu, sz, XR_RAX, XR_RCX);
                        em_store_d(&em, rhi, XR_RAX, sz);
                        em_commit_ea(&em, &ea);
                        if (need_ccr) em_ccr_nz(&em, sz);
                    } else {
                        em_ea_addr(&em, &ea, is_super);
                        em_atc_lookup(&em, sz, true, is_super);
                        em_be_read_r10(&em, XR_RAX, sz);
                        em_load_d(&em, XR_RCX, rhi, sz);
                        em_alu_rr(&em, alu, sz, XR_RAX, XR_RCX);
                        em_mov_rr32(&em, XR_RDX, XR_RAX);
                        em_mov_rr32(&em, XR_RCX, XR_RAX);
                        em_be_write_r10_ecx(&em, sz);
                        em_commit_ea(&em, &ea);
                        if (need_ccr) { em_mov_rr32(&em, XR_RAX, XR_RDX); em_ccr_nz(&em, sz); }
                    }
                    ok = true;
                }
            }
        }
        /* 0xB: CMP / CMPA / CMPM / EOR */
        else if (group == 0xB) {
            int opm = (op >> 6) & 7;
            if (opm == 3 || opm == 7) { /* CMPA (must precede CMPM since CMPA.L An,Am has opm==7 && mode==1) */
                int sz = (opm == 3) ? 2 : 4;
                jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, false, &ea)) {
                    if (ea.kind == 0) em_load_d(&em, XR_RCX, ea.reg, sz);
                    else em_read_ea(&em, &ea, XR_RCX, is_super);
                    if (sz == 2) { em8(&em, 0x0F); em8(&em, 0xBF); em8(&em, 0xC9); }
                    if (need_ccr) {
                        em_load_a(&em, XR_RAX, rhi, 4);
                        em_alu_rr(&em, 7, 4, XR_RAX, XR_RCX);
                        em_ccr_from_flags(&em, false, false);
                    }
                    em_commit_ea(&em, &ea);
                    ok = true;
                }
            } else if (opm >= 4 && opm <= 6 && mode == 1) { /* CMPM */
                int sz = 1 << (opm & 3);
                int32_t step_s = (sz == 1 && reg == 7) ? 2 : sz;
                int32_t step_d = (sz == 1 && rhi == 7) ? 2 : sz;
                em_load_a(&em, XR_RAX, reg, 4);
                em_atc_lookup(&em, sz, false, is_super);
                em_be_read_r10(&em, XR_RDX, sz);
                em_load_a(&em, XR_RAX, rhi, 4);
                if (reg == rhi) em_add_r32_imm(&em, XR_RAX, step_s);
                em_atc_lookup(&em, sz, false, is_super);
                em_be_read_r10(&em, XR_RAX, sz);
                if (need_ccr) {
                    em_alu_rr(&em, 7, sz, XR_RAX, XR_RDX);
                    em_ccr_from_flags(&em, false, false);
                }
                em_add_a_imm(&em, reg, step_s);
                em_add_a_imm(&em, rhi, step_d);
                ok = true;
            } else if (!(opm >= 4 && mode == 1)) {
                int sz = 1 << (opm & 3);
                jea_t ea;
                if (dec_ea(&dec, mode, reg, sz, opm >= 4, &ea) &&
                    !(opm < 4 && ea.kind == 1 && sz == 1) &&
                    (opm < 4 || (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea))))) {
                    if (opm < 4) { /* CMP */
                        if (ea.kind == 0) {
                            if (need_ccr) {
                                em_load_d(&em, XR_RCX, ea.reg, sz);
                                em_load_d(&em, XR_RAX, rhi, sz);
                                em_alu_rr(&em, 7, sz, XR_RAX, XR_RCX);
                                em_ccr_from_flags(&em, false, false);
                            }
                        } else {
                            em_read_ea(&em, &ea, XR_RCX, is_super);
                            if (need_ccr) {
                                em_load_d(&em, XR_RAX, rhi, sz);
                                em_alu_rr(&em, 7, sz, XR_RAX, XR_RCX);
                                em_ccr_from_flags(&em, false, false);
                            }
                            em_commit_ea(&em, &ea);
                        }
                    } else if (ea.kind == 0) { /* EOR Dn, Dn */
                        em_load_d(&em, XR_RCX, rhi, sz);
                        em_load_d(&em, XR_RAX, ea.reg, sz);
                        em_alu_rr(&em, 6, sz, XR_RAX, XR_RCX);
                        em_store_d(&em, ea.reg, XR_RAX, sz);
                        if (need_ccr) em_ccr_nz(&em, sz);
                    } else { /* EOR Dn, mem */
                        em_ea_addr(&em, &ea, is_super);
                        em_atc_lookup(&em, sz, true, is_super);
                        em_be_read_r10(&em, XR_RAX, sz);
                        em_load_d(&em, XR_RCX, rhi, sz);
                        em_alu_rr(&em, 6, sz, XR_RAX, XR_RCX);
                        em_mov_rr32(&em, XR_RDX, XR_RAX);
                        em_mov_rr32(&em, XR_RCX, XR_RAX);
                        em_be_write_r10_ecx(&em, sz);
                        em_commit_ea(&em, &ea);
                        if (need_ccr) { em_mov_rr32(&em, XR_RAX, XR_RDX); em_ccr_nz(&em, sz); }
                    }
                    ok = true;
                }
            }
        }
        /* 0xE: LSL / LSR / ASR / ASL(#1) / ROL.L / ROR.L immediate on Dn */
        else if (group == 0xE && (op & 0xF8C0U) != 0xE8C0U && (op & 0x00C0U) != 0x00C0U &&
                 !(op & 0x0020U)) {
            int sz = 1 << ((op >> 6) & 3);
            int kind = (op >> 3) & 3;
            int dir_left = (op & 0x0100U) != 0;
            int cnt = rhi ? rhi : 8;
            if (kind == 3 && sz == 4) {
                em_load_d(&em, XR_RAX, reg, 4);
                em8(&em, 0xC1); em8(&em, (uint8_t)(dir_left ? 0xC0 : 0xC8)); em8(&em, (uint8_t)cnt);
                if (need_ccr) {
                    em8(&em, 0x0F); em8(&em, 0x92); em8(&em, 0xC2);                 /* setc dl */
                    em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xD2);                 /* movzx edx, dl */
                }
                em_store_d(&em, reg, XR_RAX, 4);
                if (need_ccr) {
                    em8(&em, 0x85); em8(&em, 0xC0);                                 /* test eax, eax */
                    em8(&em, 0x0F); em8(&em, 0x94); em8(&em, 0xC1);                 /* setz cl */
                    em8(&em, 0x41); em8(&em, 0x0F); em8(&em, 0x98); em8(&em, 0xC0); /* sets r8b */
                    em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC9);                 /* movzx ecx, cl */
                    em8(&em, 0x45); em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC0); /* movzx r8d, r8b */
                    em8(&em, 0xC1); em8(&em, 0xE1); em8(&em, 2);                    /* shl ecx, 2 (Z) */
                    em8(&em, 0x41); em8(&em, 0xC1); em8(&em, 0xE0); em8(&em, 3);    /* shl r8d, 3 (N) */
                    em8(&em, 0x09); em8(&em, 0xCA);                                 /* or edx, ecx */
                    em8(&em, 0x44); em8(&em, 0x09); em8(&em, 0xC2);                 /* or edx, r8d */
                    em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
                    em_alu_r_imm(&em, 4, 4, XR_RCX, 0xF0U);
                    em8(&em, 0x09); em8(&em, 0xD1);                                 /* or ecx, edx */
                    em_store_mem(&em, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
                }
                ok = true;
            } else {
                bool safe_flags = false;
                uint8_t sh_ext = 0; /* /4=shl, /5=shr, /7=sar */
                if (kind == 1 && dir_left && cnt < sz * 8) { safe_flags = true; sh_ext = 4; }
                else if (kind == 1 && !dir_left && cnt < sz * 8) { safe_flags = true; sh_ext = 5; }
                else if (kind == 0 && !dir_left && cnt < sz * 8) { safe_flags = true; sh_ext = 7; }
                else if (kind == 0 && dir_left && cnt == 1) { safe_flags = true; sh_ext = 4; }
                if (safe_flags) {
                    em_load_d(&em, XR_RAX, reg, sz);
                    if (sz == 1) { em8(&em, 0xC0); }
                    else if (sz == 2) { em8(&em, 0x66); em8(&em, 0xC1); }
                    else { em8(&em, 0xC1); }
                    em8(&em, (uint8_t)(0xC0 | (sh_ext << 3) | XR_RAX));
                    em8(&em, (uint8_t)cnt);
                    em_store_d(&em, reg, XR_RAX, sz);
                    if (need_ccr) em_ccr_from_flags(&em, need_x, !(kind == 0 && dir_left));
                    ok = true;
                }
            }
        }
        /* 0xE: Dynamic register shifts LSL / LSR / ASR Dn, Dm (1 <= (Dm & 63) < bits; else bail/zero) */
        else if (group == 0xE && (op & 0xF8C0U) != 0xE8C0U && (op & 0x00C0U) != 0x00C0U &&
                 (op & 0x0020U)) {
            int sz = 1 << ((op >> 6) & 3);
            int kind = (op >> 3) & 3;
            int dir_left = (op & 0x0100U) != 0;
            if (kind == 1 || (kind == 0 && !dir_left)) {
                uint8_t sh_ext = (kind == 0) ? 7 : (dir_left ? 4 : 5);
                em_load_d(&em, XR_RCX, rhi, 4);
                em8(&em, 0x83); em8(&em, 0xE1); em8(&em, 63); /* and ecx, 63 */
                em8(&em, 0x83); em8(&em, 0xF9); em8(&em, (uint8_t)(sz * 8)); /* cmp ecx, bits */
                em_add_bail(&em, em_jcc_rel32(&em, 0x83)); /* jae bail (edge C/X) */
                em_load_d(&em, XR_RAX, reg, sz);
                em8(&em, 0x85); em8(&em, 0xC9); /* test ecx, ecx */
                uint32_t j_zero = em_jcc_rel32(&em, 0x84);
                if (sz == 1) { em8(&em, 0xD2); }
                else if (sz == 2) { em8(&em, 0x66); em8(&em, 0xD3); }
                else { em8(&em, 0xD3); }
                em8(&em, (uint8_t)(0xC0 | (sh_ext << 3) | XR_RAX));
                em_store_d(&em, reg, XR_RAX, sz);
                if (need_ccr) em_ccr_from_flags(&em, need_x, true);
                uint32_t j_done = em_jmp_rel32(&em);
                patch_rel32(&em, j_zero, (uint32_t)em.pos);
                if (need_ccr) em_ccr_nz(&em, sz); /* count==0: N,Z from val, V=0, C=0, X preserved */
                patch_rel32(&em, j_done, (uint32_t)em.pos);
                ok = true;
            }
        }
        /* 0xE: Memory word shift/rotate by 1 (ASL/ASR/LSL/LSR/ROL/ROR) */
        else if (group == 0xE && (op & 0xF8C0U) != 0xE8C0U && (op & 0x00C0U) == 0x00C0U) {
            int kind = (op >> 9) & 3;
            int dir_left = (op & 0x0100U) != 0;
            jea_t ea;
            if ((kind == 0 || kind == 1 || kind == 3) && mode >= 2 &&
                dec_ea(&dec, mode, reg, 2, true, &ea) && ea.kind == 2 && ea_is_writable(&ea)) {
                em_ea_addr(&em, &ea, is_super);
                em_atc_lookup(&em, 2, true, is_super);
                em_be_read_r10(&em, XR_RAX, 2);
                uint8_t sh_ext = (kind == 0) ? (dir_left ? 4 : 7) :
                                 (kind == 1) ? (dir_left ? 4 : 5) :
                                               (dir_left ? 0 : 1);
                em8(&em, 0x66); em8(&em, 0xD1); em8(&em, (uint8_t)(0xC0 | (sh_ext << 3) | XR_RAX));
                em_mov_rr32(&em, XR_R11, XR_RAX);
                if (need_ccr) {
                    if (kind == 3) {
                        em8(&em, 0x0F); em8(&em, 0x92); em8(&em, 0xC2);
                        em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xD2);
                        em8(&em, 0x66); em8(&em, 0x85); em8(&em, 0xC0);
                        em8(&em, 0x0F); em8(&em, 0x94); em8(&em, 0xC1);
                        em8(&em, 0x41); em8(&em, 0x0F); em8(&em, 0x98); em8(&em, 0xC0);
                        em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC9);
                        em8(&em, 0x45); em8(&em, 0x0F); em8(&em, 0xB6); em8(&em, 0xC0);
                        em8(&em, 0x8D); em8(&em, 0x14); em8(&em, 0x8A);
                        em8(&em, 0x42); em8(&em, 0x8D); em8(&em, 0x14); em8(&em, 0xC2);
                        em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)OFF_SR, 1);
                        em_alu_r_imm(&em, 4, 4, XR_RCX, 0xF0U);
                        em_alu_rr(&em, 1, 4, XR_RCX, XR_RDX);
                        em_store_mem(&em, XR_RBX, (int32_t)OFF_SR, XR_RCX, 1);
                    } else {
                        em_ccr_from_flags(&em, need_x, !(kind == 0 && dir_left));
                    }
                }
                em_mov_rr32(&em, XR_RCX, XR_R11);
                em_be_write_r10_ecx(&em, 2);
                em_commit_ea(&em, &ea);
                ok = true;
            }
        }
        /* 0xE8C0..0xEFC0: BFTST/BFEXTU/BFCHG/BFEXTS/BFCLR/BFSET/BFINS on Dn (imm off+w <= 32) */
        else if ((op & 0xF8C0U) == 0xE8C0U && mode == 0) {
            int bfk = (op >> 8) & 7;
            uint16_t ext;
            if (bfk != 5 && dec_fetch16(&dec, &ext) && !(ext & 0x0800U) && !(ext & 0x0020U)) {
                int dst_r = (ext >> 12) & 7;
                uint32_t off = (ext >> 6) & 31U;
                uint32_t w = ext & 31U;
                if (w == 0) w = 32U;
                if (off + w <= 32U) {
                    uint32_t low_mask = (w == 32U) ? 0xFFFFFFFFU : ((1U << w) - 1U);
                    uint32_t fmask = low_mask << (32U - off - w);
                    if (bfk == 1 || bfk == 3) {
                        int is_signed = (bfk == 3);
                        em_load_d(&em, XR_RAX, reg, 4);
                        if (off > 0) { em8(&em, 0xC1); em8(&em, 0xE0); em8(&em, (uint8_t)off); }
                        if (32U - w > 0) {
                            em8(&em, 0xC1); em8(&em, (uint8_t)(is_signed ? 0xF8 : 0xE8)); em8(&em, (uint8_t)(32U - w));
                        }
                        em_store_d(&em, dst_r, XR_RAX, 4);
                        if (need_ccr) {
                            if (!is_signed && 32U - w > 0) {
                                em8(&em, 0xC1); em8(&em, 0xE0); em8(&em, (uint8_t)(32U - w));
                            }
                            em_ccr_nz(&em, 4);
                        }
                    } else if (bfk == 0 || bfk == 2 || bfk == 4 || bfk == 6) {
                        em_load_d(&em, XR_RAX, reg, 4);
                        if (need_ccr) {
                            em_mov_rr32(&em, XR_RDX, XR_RAX);
                            if (off > 0) { em8(&em, 0xC1); em8(&em, 0xE2); em8(&em, (uint8_t)off); }
                            em_alu_r_imm(&em, 4, 4, XR_RDX, (w == 32U) ? 0xFFFFFFFFU : (low_mask << (32U - w)));
                            em_mov_rr32(&em, XR_RAX, XR_RDX);
                            em_ccr_nz(&em, 4);
                            em_load_d(&em, XR_RAX, reg, 4);
                        }
                        if (bfk == 2) { em_alu_r_imm(&em, 6, 4, XR_RAX, fmask); em_store_d(&em, reg, XR_RAX, 4); }
                        else if (bfk == 4) { em_alu_r_imm(&em, 4, 4, XR_RAX, ~fmask); em_store_d(&em, reg, XR_RAX, 4); }
                        else if (bfk == 6) { em_alu_r_imm(&em, 1, 4, XR_RAX, fmask); em_store_d(&em, reg, XR_RAX, 4); }
                    } else {
                        em_load_d(&em, XR_RDX, dst_r, 4);
                        em_alu_r_imm(&em, 4, 4, XR_RDX, low_mask);
                        em_mov_rr32(&em, XR_RCX, XR_RDX);
                        if (32U - off - w > 0) { em8(&em, 0xC1); em8(&em, 0xE1); em8(&em, (uint8_t)(32U - off - w)); }
                        em_load_d(&em, XR_RAX, reg, 4);
                        em_alu_r_imm(&em, 4, 4, XR_RAX, ~fmask);
                        em_alu_rr(&em, 1, 4, XR_RAX, XR_RCX);
                        em_store_d(&em, reg, XR_RAX, 4);
                        if (need_ccr) {
                            em_mov_rr32(&em, XR_RAX, XR_RDX);
                            if (32U - w > 0) { em8(&em, 0xC1); em8(&em, 0xE0); em8(&em, (uint8_t)(32U - w)); }
                            em_ccr_nz(&em, 4);
                        }
                    }
                    ok = true;
                }
            }
        }
        /* 0xF2xx: Native x87 80-bit FPU lowering (stack depth always 0 between insns & before bailouts) */
        else if (group == 0xF && (op & 0xFF00U) == 0xF200U) {
            int fsub = (op >> 6) & 7;
            if (fsub == 2 || fsub == 3) { /* FBcc.W / FBcc.L */
                int32_t disp = 0;
                bool fok = false;
                if (fsub == 2) {
                    uint16_t w;
                    fok = dec_fetch16(&dec, &w);
                    disp = (int32_t)(int16_t)w;
                } else {
                    uint32_t l;
                    fok = dec_fetch32(&dec, &l);
                    disp = (int32_t)l;
                }
                if (fok) {
                    int fcond = op & 0x3F;
                    uint32_t target_va = saved_va + 2U + (uint32_t)disp;
                    uint32_t next_va = dec.cur_va;
                    uint32_t block_insns = (uint32_t)insn_count + 1U;
                    if (need_fpiar) em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_FPIAR, saved_va);
                    uint32_t extra = 0xFFFFFFFFU;
                    uint32_t taken_p = em_emit_fbranch_if_cc(&em, fcond, &extra);
                    int fc = fcond & 0xF;
                    /* For OGE (3) and OLE (5), extra is NAN skip -> fall through */
                    if ((fc == 3 || fc == 5) && extra != 0xFFFFFFFFU) {
                        patch_rel32(&em, extra, (uint32_t)em.pos);
                        extra = 0xFFFFFFFFU;
                    }
                    /* Not-taken path (unless unconditional T) */
                    if (fc != 15) {
                        if (em.chain_count < JIT_MAX_CHAINS) {
                            em_exit_chain_to_pc(&em, block_insns, next_va, NULL, NULL);
                        } else if (exit_patch_count < 8) {
                            exit_patches[exit_patch_count++] = em_exit_to_pc(&em, block_insns, next_va);
                        }
                    }
                    /* Taken path (unless F) */
                    if (taken_p != 0xFFFFFFFFU) {
                        uint32_t t_off = (uint32_t)em.pos;
                        patch_rel32(&em, taken_p, t_off);
                        if (fc == 10 && extra != 0xFFFFFFFFU) patch_rel32(&em, extra, t_off);
                        em_add_r12(&em, block_insns);
                        if (target_va == va_start) {
                            if (exit_patch_count < 8)
                                exit_patches[exit_patch_count++] = em_self_loop_or_exit(&em, loop_top_off, block_insns, target_va);
                        } else if (em.chain_count < JIT_MAX_CHAINS) {
                            em_exit_chain_to_pc(&em, 0, target_va, NULL, NULL);
                        } else {
                            em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_PC, target_va);
                            if (exit_patch_count < 8) exit_patches[exit_patch_count++] = em_jmp_rel32(&em);
                        }
                    }
                    is_fpu_insn = true;
                    ok = true;
                    terminated = true;
                }
            } else if (fsub == 1 && mode != 1 && !(mode == 7 && reg >= 2)) { /* FScc */
                uint16_t cond; jea_t ea;
                if (dec_fetch16(&dec, &cond) && dec_ea(&dec, mode, reg, 1, true, &ea) &&
                    (ea.kind == 0 || (ea.kind == 2 && ea_is_writable(&ea)))) {
                    if (need_fpiar) em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_FPIAR, saved_va);
                    int fc = cond & 0xF;
                    if (fc == 15) {
                        em_mov_r32_imm(&em, XR_RDX, 0xFFU);
                    } else if (fc == 0) {
                        em_mov_r32_imm(&em, XR_RDX, 0U);
                    } else {
                        em_mov_r32_imm(&em, XR_RDX, 0U);
                        uint32_t extra = 0xFFFFFFFFU;
                        uint32_t taken_p = em_emit_fbranch_if_cc(&em, fc, &extra);
                        uint32_t j_done = em_jmp_rel32(&em);
                        uint32_t set_off = (uint32_t)em.pos;
                        if (taken_p != 0xFFFFFFFFU) patch_rel32(&em, taken_p, set_off);
                        if (fc == 10 && extra != 0xFFFFFFFFU) patch_rel32(&em, extra, set_off);
                        em_mov_r32_imm(&em, XR_RDX, 0xFFU);
                        uint32_t done_off = (uint32_t)em.pos;
                        patch_rel32(&em, j_done, done_off);
                        if ((fc == 3 || fc == 5) && extra != 0xFFFFFFFFU) patch_rel32(&em, extra, done_off);
                    }
                    if (ea.kind == 0) {
                        em_store_d(&em, ea.reg, XR_RDX, 1);
                    } else {
                        em_ea_addr(&em, &ea, is_super);
                        em_atc_lookup(&em, 1, true, is_super);
                        em_mov_rr32(&em, XR_RCX, XR_RDX);
                        em_be_write_r10_ecx(&em, 1);
                        em_commit_ea(&em, &ea);
                    }
                    is_fpu_insn = true;
                    ok = true;
                }
            } else if (fsub == 0) {
                uint16_t cmd;
                if (dec_fetch16(&dec, &cmd)) {
                    int ctype = (cmd >> 13) & 7;
                    int fmt   = (cmd >> 10) & 7;
                    int fdst  = (cmd >> 7) & 7;
                    int fop   = cmd & 0x7F;
                    if (ctype == 3 && (fmt == 0 || fmt == 1 || fmt == 2 || fmt == 5)) {
                        /* FMOVE FPn -> <ea> (does NOT modify FPSR) */
                        if (mode == 0 && (fmt == 0 || fmt == 1)) {
                            if (need_fpiar) em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_FPIAR, saved_va);
                            em_x87_fld_fp(&em, fdst);
                            em_x87_rsp(&em, (fmt == 0) ? 0xDB : 0xD9, 3); /* fistp/fstp dword [rsp] */
                            em8(&em, 0x8B); em8(&em, 0x04); em8(&em, 0x24); /* mov eax, [rsp] */
                            em_store_d(&em, reg, XR_RAX, 4);
                            is_fpu_insn = true;
                            ok = true;
                        } else if (mode >= 2 && !(mode == 7 && reg >= 2)) {
                            int sz = (fmt == 2) ? 12 : (fmt == 5 ? 8 : 4);
                            jea_t ea;
                            if (dec_ea(&dec, mode, reg, sz, true, &ea) && ea.kind == 2 && ea_is_writable(&ea)) {
                                if (need_fpiar) em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_FPIAR, saved_va);
                                if (fmt == 0 || fmt == 1) {
                                    /* Convert to [rsp] BEFORE ATC lookup so bailout has x87 depth 0 */
                                    em_x87_fld_fp(&em, fdst);
                                    em_x87_rsp(&em, (fmt == 0) ? 0xDB : 0xD9, 3);
                                    em_ea_addr(&em, &ea, is_super);
                                    em_atc_lookup(&em, 4, true, is_super);
                                    em8(&em, 0x8B); em8(&em, 0x0C); em8(&em, 0x24); /* mov ecx, [rsp] */
                                    em_be_write_r10_ecx(&em, 4);
                                } else if (fmt == 5) {
                                    em_x87_fld_fp(&em, fdst);
                                    em_x87_rsp(&em, 0xDD, 3); /* fstp qword [rsp] */
                                    em_ea_addr(&em, &ea, is_super);
                                    em_atc_lookup(&em, 8, true, is_super);
                                    /* Write BE high dword ([rsp+4]) to [r10+0], low ([rsp+0]) to [r10+4] */
                                    em8(&em, 0x8B); em8(&em, 0x4C); em8(&em, 0x24); em8(&em, 0x04);
                                    em8(&em, 0x0F); em8(&em, 0xC9); /* bswap ecx */
                                    em_store_mem(&em, XR_R10, 0, XR_RCX, 4);
                                    em8(&em, 0x8B); em8(&em, 0x0C); em8(&em, 0x24);
                                    em8(&em, 0x0F); em8(&em, 0xC9); /* bswap ecx */
                                    em_store_mem(&em, XR_R10, 4, XR_RCX, 4);
                                } else { /* fmt == 2 (96-bit X) */
                                    em_ea_addr(&em, &ea, is_super);
                                    em_atc_lookup(&em, 12, true, is_super);
                                    em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)(off_fp(fdst) + 8U), 2);
                                    em8(&em, 0x66); em8(&em, 0xC1); em8(&em, 0xC1); em8(&em, 8);
                                    em_store_mem(&em, XR_R10, 0, XR_RCX, 2);
                                    em_mov_r32_imm(&em, XR_RCX, 0);
                                    em_store_mem(&em, XR_R10, 2, XR_RCX, 2);
                                    em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)(off_fp(fdst) + 4U), 4);
                                    em8(&em, 0x0F); em8(&em, 0xC9);
                                    em_store_mem(&em, XR_R10, 4, XR_RCX, 4);
                                    em_load_mem(&em, XR_RCX, XR_RBX, (int32_t)off_fp(fdst), 4);
                                    em8(&em, 0x0F); em8(&em, 0xC9);
                                    em_store_mem(&em, XR_R10, 8, XR_RCX, 4);
                                }
                                em_commit_ea(&em, &ea);
                                is_fpu_insn = true;
                                ok = true;
                            }
                        }
                    } else if (ctype == 2 && fmt == 7) { /* FMOVECR */
                        fp80_t cst = fp80_const(cmd & 0x7F);
                        if (need_fpiar) em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_FPIAR, saved_va);
                        em_store_mem_imm32(&em, XR_RBX, (int32_t)off_fp(fdst), (uint32_t)(cst.mant & 0xFFFFFFFFU));
                        em_store_mem_imm32(&em, XR_RBX, (int32_t)(off_fp(fdst) + 4U), (uint32_t)(cst.mant >> 32));
                        em_store_mem_imm32(&em, XR_RBX, (int32_t)(off_fp(fdst) + 8U), (uint32_t)cst.exp_sign);
                        em_store_mem_imm32(&em, XR_RBX, (int32_t)(off_fp(fdst) + 12U), 0U);
                        if (need_fp_cc) {
                            uint32_t fcc = fp80_is_nan(cst) ? 0x01000000U :
                                           fp80_is_zero(cst) ? 0x04000000U :
                                           ((fp80_is_neg(cst) ? 0x08000000U : 0U) |
                                            (fp80_is_inf(cst) ? 0x02000000U : 0U));
                            em_load_mem(&em, XR_RAX, XR_RBX, (int32_t)OFF_FPSR, 4);
                            em8(&em, 0x25); em32(&em, 0xF0FFFFFFU);
                            if (fcc) em_alu_r_imm(&em, 1, 4, XR_RAX, fcc);
                            em_store_mem(&em, XR_RBX, (int32_t)OFF_FPSR, XR_RAX, 4);
                        }
                        is_fpu_insn = true;
                        ok = true;
                    } else if (ctype == 0 || (ctype == 2 && fmt != 7)) {
                        int op_kind = -1; /* 0=mov,1=sqrt,2=abs,3=neg,4=div,5=add,6=mul,7=sub,8=cmp,9=tst */
                        switch (fop) {
                            case 0x00: case 0x40: case 0x44: op_kind = 0; break;
                            case 0x04: case 0x41: case 0x45: op_kind = 1; break;
                            case 0x18: case 0x58: case 0x5C: op_kind = 2; break;
                            case 0x1A: case 0x5A: case 0x5E: op_kind = 3; break;
                            case 0x20: case 0x60: case 0x64: case 0x24: op_kind = 4; break;
                            case 0x22: case 0x62: case 0x66: op_kind = 5; break;
                            case 0x23: case 0x63: case 0x67: case 0x27: op_kind = 6; break;
                            case 0x28: case 0x68: case 0x6C: op_kind = 7; break;
                            case 0x38: op_kind = 8; break;
                            case 0x3A: op_kind = 9; break;
                            default: break;
                        }
                        if (op_kind >= 0) {
                            bool src_ok = false;
                            int src_fp_reg = fmt;
                            int mem_fmt = fmt;
                            if (ctype == 0) {
                                src_ok = true;
                            } else if (fmt == 0 || fmt == 1 || fmt == 2 || fmt == 4 || fmt == 5 || fmt == 6) {
                                /* Pre-load <ea> into [rsp] scratch BEFORE pushing anything onto x87 stack */
                                if (mode == 7 && reg == 4) {
                                    if (fmt == 0 || fmt == 1) {
                                        uint32_t imm;
                                        if (dec_fetch32(&dec, &imm)) {
                                            em_mov_r32_imm(&em, XR_RAX, imm);
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24); /* mov [rsp], eax */
                                            src_ok = true;
                                        }
                                    } else if (fmt == 4 || fmt == 6) {
                                        uint16_t w;
                                        if (dec_fetch16(&dec, &w)) {
                                            uint32_t imm = (fmt == 6) ? (uint32_t)(int32_t)(int8_t)(w & 0xFFU) : w;
                                            em_mov_r32_imm(&em, XR_RAX, imm);
                                            if (fmt == 4) { em8(&em, 0x66); }
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                            src_ok = true;
                                        }
                                    } else if (fmt == 5) {
                                        uint32_t hi, lo;
                                        if (dec_fetch32(&dec, &hi) && dec_fetch32(&dec, &lo)) {
                                            em_mov_r32_imm(&em, XR_RAX, hi);
                                            em8(&em, 0x89); em8(&em, 0x44); em8(&em, 0x24); em8(&em, 0x04);
                                            em_mov_r32_imm(&em, XR_RAX, lo);
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                            src_ok = true;
                                        }
                                    } else if (fmt == 2) {
                                        uint32_t w0, hi, lo;
                                        if (dec_fetch32(&dec, &w0) && dec_fetch32(&dec, &hi) && dec_fetch32(&dec, &lo)) {
                                            em_mov_r32_imm(&em, XR_RAX, (w0 >> 16) & 0xFFFFU);
                                            em8(&em, 0x66); em8(&em, 0x89); em8(&em, 0x44); em8(&em, 0x24); em8(&em, 0x08);
                                            em_mov_r32_imm(&em, XR_RAX, hi);
                                            em8(&em, 0x89); em8(&em, 0x44); em8(&em, 0x24); em8(&em, 0x04);
                                            em_mov_r32_imm(&em, XR_RAX, lo);
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                            src_ok = true;
                                        }
                                    }
                                } else if (mode == 0 && (fmt == 0 || fmt == 1 || fmt == 4 || fmt == 6)) {
                                    int lsz = (fmt == 6) ? 1 : (fmt == 4 ? 2 : 4);
                                    if (lsz == 1) {
                                        em_load_d_s(&em, XR_RAX, reg, 1);
                                        em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                    } else {
                                        em_load_d(&em, XR_RAX, reg, lsz);
                                        if (fmt == 4) em8(&em, 0x66);
                                        em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                    }
                                    src_ok = true;
                                } else if (mode >= 2) {
                                    int sz = (fmt == 2) ? 12 : (fmt == 5 ? 8 : (fmt == 4 ? 2 : (fmt == 6 ? 1 : 4)));
                                    jea_t ea;
                                    if (dec_ea(&dec, mode, reg, sz, false, &ea) && ea.kind == 2) {
                                        em_ea_addr(&em, &ea, is_super);
                                        em_atc_lookup(&em, sz, false, is_super);
                                        if (fmt == 0 || fmt == 1) {
                                            em_be_read_r10(&em, XR_RAX, 4);
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                        } else if (fmt == 4) {
                                            em_be_read_r10(&em, XR_RAX, 2);
                                            em8(&em, 0x66); em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                        } else if (fmt == 6) {
                                            em_load_mem_s(&em, XR_RAX, XR_R10, 0, 1);
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                        } else if (fmt == 5) {
                                            em_load_mem(&em, XR_RAX, XR_R10, 0, 4);
                                            em8(&em, 0x0F); em8(&em, 0xC8);
                                            em8(&em, 0x89); em8(&em, 0x44); em8(&em, 0x24); em8(&em, 0x04);
                                            em_load_mem(&em, XR_RAX, XR_R10, 4, 4);
                                            em8(&em, 0x0F); em8(&em, 0xC8);
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                        } else { /* fmt == 2 (X) */
                                            em_load_mem(&em, XR_RAX, XR_R10, 0, 2);
                                            em8(&em, 0x66); em8(&em, 0xC1); em8(&em, 0xC0); em8(&em, 8);
                                            em8(&em, 0x66); em8(&em, 0x89); em8(&em, 0x44); em8(&em, 0x24); em8(&em, 0x08);
                                            em_load_mem(&em, XR_RAX, XR_R10, 4, 4);
                                            em8(&em, 0x0F); em8(&em, 0xC8);
                                            em8(&em, 0x89); em8(&em, 0x44); em8(&em, 0x24); em8(&em, 0x04);
                                            em_load_mem(&em, XR_RAX, XR_R10, 8, 4);
                                            em8(&em, 0x0F); em8(&em, 0xC8);
                                            em8(&em, 0x89); em8(&em, 0x04); em8(&em, 0x24);
                                        }
                                        em_commit_ea(&em, &ea);
                                        src_ok = true;
                                    }
                                }
                            }
                            if (src_ok) {
                                if (need_fpiar) em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_FPIAR, saved_va);
                                if (op_kind >= 4 && op_kind <= 7) {
                                    /* Binary: push dst (ST1), push src (ST0) */
                                    em_x87_fld_fp(&em, fdst);
                                }
                                /* Push src onto ST(0) */
                                if (ctype == 0) {
                                    em_x87_fld_fp(&em, src_fp_reg);
                                } else if (mem_fmt == 0 || mem_fmt == 6) {
                                    em_x87_rsp(&em, 0xDB, 0); /* fild dword [rsp] */
                                } else if (mem_fmt == 4) {
                                    em_x87_rsp(&em, 0xDF, 0); /* fild word [rsp] */
                                } else if (mem_fmt == 1) {
                                    em_x87_rsp(&em, 0xD9, 0); /* fld dword [rsp] */
                                } else if (mem_fmt == 5) {
                                    em_x87_rsp(&em, 0xDD, 0); /* fld qword [rsp] */
                                } else { /* mem_fmt == 2 (X) */
                                    em_x87_rsp(&em, 0xDB, 5); /* fld tbyte [rsp] */
                                }
                                if (op_kind == 8) { /* FCMP: ST(0)=dst, ST(1)=src -> fucomip + fstp */
                                    if (!need_fp_cc) {
                                        em8(&em, 0xDD); em8(&em, 0xD8); /* fstp st0 */
                                    } else {
                                    em_x87_fld_fp(&em, fdst);
                                    em8(&em, 0xDF); em8(&em, 0xE9); /* fucomip st0, st1 */
                                    em8(&em, 0xDD); em8(&em, 0xD8); /* fstp st0 (preserves EFLAGS!) */
                                    uint32_t j_nan = em_jcc_rel32(&em, 0x8A); /* jp NaN */
                                    uint32_t j_eq  = em_jcc_rel32(&em, 0x84); /* je Z */
                                    uint32_t j_lt  = em_jcc_rel32(&em, 0x82); /* jb N */
                                    em_mov_r32_imm(&em, XR_RCX, 0);
                                    uint32_t jc0 = em_jmp_rel32(&em);
                                    patch_rel32(&em, j_nan, (uint32_t)em.pos);
                                    em_mov_r32_imm(&em, XR_RCX, 0x01000000U);
                                    uint32_t jc1 = em_jmp_rel32(&em);
                                    patch_rel32(&em, j_eq, (uint32_t)em.pos);
                                    em_mov_r32_imm(&em, XR_RCX, 0x04000000U);
                                    uint32_t jc2 = em_jmp_rel32(&em);
                                    patch_rel32(&em, j_lt, (uint32_t)em.pos);
                                    em_mov_r32_imm(&em, XR_RCX, 0x08000000U);
                                    uint32_t jcm = (uint32_t)em.pos;
                                    patch_rel32(&em, jc0, jcm);
                                    patch_rel32(&em, jc1, jcm);
                                    patch_rel32(&em, jc2, jcm);
                                    em_load_mem(&em, XR_RAX, XR_RBX, (int32_t)OFF_FPSR, 4);
                                    em8(&em, 0x25); em32(&em, 0xF0FFFFFFU);
                                    em_alu_rr(&em, 1, 4, XR_RAX, XR_RCX);
                                    em_store_mem(&em, XR_RBX, (int32_t)OFF_FPSR, XR_RAX, 4);
                                    }
                                } else {
                                    if (op_kind == 1)      { em8(&em, 0xD9); em8(&em, 0xFA); } /* fsqrt */
                                    else if (op_kind == 2) { em8(&em, 0xD9); em8(&em, 0xE1); } /* fabs */
                                    else if (op_kind == 3) { em8(&em, 0xD9); em8(&em, 0xE0); } /* fchs */
                                    else if (op_kind == 4) { em8(&em, 0xDE); em8(&em, 0xF9); } /* fdivp st1/st0 */
                                    else if (op_kind == 5) { em8(&em, 0xDE); em8(&em, 0xC1); } /* faddp */
                                    else if (op_kind == 6) { em8(&em, 0xDE); em8(&em, 0xC9); } /* fmulp */
                                    else if (op_kind == 7) { em8(&em, 0xDE); em8(&em, 0xE9); } /* fsubp st1-st0 */
                                    if (need_fp_cc) em_fp_update_cc_st0(&em);
                                    if (op_kind == 9) { em8(&em, 0xDD); em8(&em, 0xD8); } /* FTST: pop */
                                    else em_x87_fstp_fp(&em, fdst);
                                }
                                is_fpu_insn = true;
                                ok = true;
                            }
                        }
                    }
                }
            }
        }

        if (!ok || em.overflow) {
            dec.cur_va = saved_va;
            em.pos = saved_pos;
            em.bail_count = saved_bails;
            em.chain_count = saved_chains;
            em.hot_dirty_mask = saved_dirty_mask;
            break;
        }
        if (!followed_bra) insn_end_va = dec.cur_va;
        if (saved_va < va_min) va_min = saved_va;
        if (insn_end_va > va_max) va_max = insn_end_va;
        if (is_fpu_insn) fpu_count++;
        insn_count++;
    }

    /* Soundness guard: if Pass 2 truncated before pre_count, recompile conservatively */
    if (use_opts && insn_count < pre_count) {
        return jit_compile_block_inner(cpu, va_start, pa_start, host_page, is_super, slot_idx, false);
    }

    if (insn_count == 0 || em.overflow) {
        if (insn_count == 0 && !em.overflow) {
            uint32_t set = slot_idx >> 2;
            jit->bad_va[set] = va_start;
            jit->bad_pa[set] = pa_start;
            jit->bad_sup[set] = is_super;
            jit->bad_valid[set] = 1U;
        }
        return false;
    }

    if (!terminated) {
        if (em.chain_count < JIT_MAX_CHAINS) {
            em_exit_chain_to_pc(&em, insn_count, dec.cur_va, NULL, NULL);
        } else if (exit_patch_count < 8) {
            exit_patches[exit_patch_count++] = em_exit_to_pc(&em, insn_count, dec.cur_va);
        } else {
            return false;
        }
    }

    /* Patch chained-entry budget guard disp32 = insn_count */
    jit_wr_u32(em.buf + guard_disp_off, (uint32_t)insn_count);

    /* Flush-and-exit epilogue (for normal exits & pre-commit bailouts after load_hot_off) */
    uint32_t flush_epilogue_off = (uint32_t)em.pos;
    em_flush_hot_regs(&em);

    /* Common epilogue (for budget_exit before load_hot_off and already-flushed chain stubs) */
    uint32_t epilogue_off = (uint32_t)em.pos;
    em_mov_rr64(&em, XR_RAX, XR_R12);
    em8(&em, 0x48); em8(&em, 0x83); em8(&em, 0xC4); em8(&em, 0x18); /* add rsp, 24 */
    em_pop(&em, XR_R15);
    em_pop(&em, XR_R14);
    em_pop(&em, XR_R13);
    em_pop(&em, XR_R12);
#if defined(JIT_ABI_WIN64)
    em_pop(&em, XR_RDI);
    em_pop(&em, XR_RSI);
#endif
    em_pop(&em, XR_RBP);
    em_pop(&em, XR_RBX);
    em8(&em, 0xC3); /* ret */

    /* Budget-exceeded exit for chained entry (hot regs NOT loaded yet -> epilogue_off) */
    uint32_t budget_exit_off = (uint32_t)em.pos;
    patch_rel32(&em, j_budget_exit, budget_exit_off);
    em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_PC, va_start);
    uint32_t j_bep = em_jmp_rel32(&em);
    patch_rel32(&em, j_bep, epilogue_off);

    for (int i = 0; i < exit_patch_count; i++) {
        patch_rel32(&em, exit_patches[i], flush_epilogue_off);
    }

    /* Emit local exit stubs for chainable static exits (hot regs already flushed before jmp!) */
    uint32_t chain_orig_rel32[JIT_MAX_CHAINS];
    for (uint8_t k = 0; k < em.chain_count; k++) {
        uint32_t stub_off = (uint32_t)em.pos;
        em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_PC, em.chains[k].target_va);
        uint32_t jep = em_jmp_rel32(&em);
        patch_rel32(&em, jep, epilogue_off);
        patch_rel32(&em, em.chains[k].jmp_off, stub_off);
        chain_orig_rel32[k] = (uint32_t)(int32_t)((int64_t)stub_off - (int64_t)(em.chains[k].jmp_off + 4U));
    }

    /* Emit pre-commit bailout stubs (deduplicating identical cur_va + insns_done) */
    for (uint32_t i = 0; i < em.bail_count; i++) {
        uint32_t stub_off = 0;
        bool found = false;
        for (uint32_t j = 0; j < i; j++) {
            if (em.bails[j].cur_va == em.bails[i].cur_va &&
                em.bails[j].insns_done == em.bails[i].insns_done) {
                int32_t rel_j = (int32_t)((uint32_t)em.buf[em.bails[j].patch_off] |
                                          ((uint32_t)em.buf[em.bails[j].patch_off + 1] << 8) |
                                          ((uint32_t)em.buf[em.bails[j].patch_off + 2] << 16) |
                                          ((uint32_t)em.buf[em.bails[j].patch_off + 3] << 24));
                stub_off = (uint32_t)((int64_t)(em.bails[j].patch_off + 4U) + (int64_t)rel_j);
                found = true;
                break;
            }
        }
        if (!found) {
            stub_off = (uint32_t)em.pos;
            em_add_r12(&em, em.bails[i].insns_done);
            em_store_mem_imm32(&em, XR_RBX, (int32_t)OFF_PC, em.bails[i].cur_va);
            uint32_t jep = em_jmp_rel32(&em);
            patch_rel32(&em, jep, flush_epilogue_off);
        }
        patch_rel32(&em, em.bails[i].patch_off, stub_off);
    }

    if (em.overflow || start_pos + em.pos > jit->code_cap) return false;

    /* Evict victim slot ONLY after compilation succeeded */
    if (slot->valid) jit_slot_unlink(cpu, slot_idx);
    {
        uint32_t set = slot_idx >> 2;
        if (jit->bad_valid[set] && jit->bad_va[set] == va_start &&
            jit->bad_pa[set] == pa_start && jit->bad_sup[set] == is_super) {
            jit->bad_valid[set] = 0U;
        }
    }

    /* Bulk-copy finished machine code from non-exec scratch buffer to RWX arena */
    uint8_t *dst = jit->code_buf + start_pos;
    size_t n = em.pos;
    size_t qwords = n >> 3;
    const uint64_t *src64 = (const uint64_t *)(const void *)jit->tmp_code;
    uint64_t *dst64 = (uint64_t *)(void *)dst;
    for (size_t i = 0; i < qwords; i++) dst64[i] = src64[i];
    for (size_t i = qwords << 3; i < n; i++) dst[i] = jit->tmp_code[i];
    jit_icache_flush(dst, n);

    jit->code_pos = start_pos + em.pos;
    jit->stats.code_bytes_used = jit->code_pos;
    jit->stats.blocks_compiled++;

    uint32_t pa_page = pa_start & 0xFFFFF000U;
    slot->va_pc = va_start;
    slot->pa_pc = pa_start;
    slot->pa_min = pa_page + (va_min - dec.page_va);
    slot->pa_end = pa_page + (va_max - dec.page_va);
    slot->insn_count = insn_count;
    slot->fpu_count = fpu_count;
    slot->is_super = is_super;
    slot->valid = 1;
    slot->fn = (jit_block_fn_t)(void *)(jit->code_buf + start_pos);
    slot->body = jit->code_buf + start_pos + body_off;
    slot->chain_count = em.chain_count;
    for (uint8_t k = 0; k < em.chain_count; k++) {
        slot->chains[k].jmp_off = (uint32_t)start_pos + em.chains[k].jmp_off;
        slot->chains[k].orig_rel32 = chain_orig_rel32[k];
        slot->chains[k].target_va = em.chains[k].target_va;
        slot->chains[k].target_slot = JIT_NONE;
        slot->chains[k].cross_page = ((em.chains[k].target_va >> 12) != (va_start >> 12)) ? 1U : 0U;
    }

    jit_slot_link(jit, slot_idx, pa_page);
    jit_mark_code_page(cpu, pa_page);

    /* Eagerly chain outgoing same-page edges to already-compiled slots */
    for (uint8_t k = 0; k < slot->chain_count; k++) {
        if (slot->chains[k].cross_page) continue;
        uint32_t tva = slot->chains[k].target_va;
        uint32_t tpa = pa_page | (tva & 0xFFFU);
        uint32_t tset = jit_hash(tva, tpa, is_super);
        for (uint32_t w = 0; w < JIT_CACHE_WAYS; w++) {
            jit_slot_t *ds = &jit->slots[tset][w];
            uint32_t didx = tset * JIT_CACHE_WAYS + w;
            if (ds->valid && ds->va_pc == tva && ds->pa_pc == tpa && ds->is_super == is_super && didx != slot_idx) {
                jit_patch_chain(jit, slot_idx, k, didx);
                break;
            }
        }
    }
    return true;
}

static bool jit_compile_block(m68060_cpu_t *cpu, uint32_t va_start, uint32_t pa_start,
                              uint8_t *host_page, uint8_t is_super, uint32_t slot_idx) {
    return jit_compile_block_inner(cpu, va_start, pa_start, host_page, is_super, slot_idx, true);
}

bool m68060_jit_init(m68060_cpu_t *cpu) {
    if (!cpu) return false;
    if (cpu->jit) {
        cpu->jit_enabled = true;
        return true;
    }

    size_t hdr_sz = align_4k(sizeof(struct m68k_jit));
    size_t caps[3] = { JIT_CODE_CAP_BIG, JIT_CODE_CAP_MED, JIT_CODE_CAP_SML };
    uint8_t *base = NULL;
    size_t chosen_cap = 0;
    size_t chosen_total = 0;
    bool owned = false;

    for (int i = 0; i < 3; i++) {
        size_t total = hdr_sz + caps[i];
        if (cpu->host.alloc_exec) {
            base = (uint8_t *)cpu->host.alloc_exec(cpu->host.ctx, total);
            owned = false;
        } else {
#if defined(_WIN32)
            base = (uint8_t *)VirtualAlloc(NULL, total, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            owned = true;
#elif defined(JIT_USE_MMAP)
            void *p = mmap(NULL, total, PROT_READ | PROT_WRITE | PROT_EXEC,
                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (p != MAP_FAILED) {
                base = (uint8_t *)p;
                owned = true;
            }
#else
            base = NULL;
#endif
        }
        if (base) {
            chosen_cap = caps[i];
            chosen_total = total;
            break;
        }
    }
    if (!base) return false;

    jit_zero(base, hdr_sz);
    struct m68k_jit *jit = (struct m68k_jit *)(void *)base;
    jit_fill_ff(jit->page_head, sizeof(jit->page_head));
    jit_fill_ff(jit->slot_next, sizeof(jit->slot_next));
    jit_fill_ff(jit->slot_prev, sizeof(jit->slot_prev));
    jit_fill_ff(jit->chain_in_head, sizeof(jit->chain_in_head));
    jit_fill_ff(jit->chain_in_prev, sizeof(jit->chain_in_prev));
    jit_fill_ff(jit->chain_in_next, sizeof(jit->chain_in_next));
    jit_fill_ff(jit->xpage_pos, sizeof(jit->xpage_pos));
    jit->arena_base = base;
    jit->arena_size = chosen_total;
    jit->code_buf = base + hdr_sz;
    jit->code_cap = chosen_cap;
    jit->code_pos = 0;
    jit->owned_by_os = owned;
    jit->hot_thresh = 1U;
    jit->active_user_urp = 0;
    jit->user_xpage_chains = 0;
    jit->last_slot_idx = 0;
    jit->last_slot_valid = 0;
    jit->stats.code_bytes_cap = chosen_cap;
    jit->stats.active = true;

    cpu->jit = jit;
    cpu->jit_enabled = true;
    return true;
}

void m68060_jit_destroy(m68060_cpu_t *cpu) {
    if (!cpu || !cpu->jit) return;
    struct m68k_jit *jit = cpu->jit;
    m68060_jit_flush(cpu);
    cpu->jit = NULL;
    cpu->jit_enabled = false;
    if (jit->owned_by_os) {
#if defined(_WIN32)
        VirtualFree(jit->arena_base, 0, MEM_RELEASE);
#elif defined(JIT_USE_MMAP)
        munmap(jit->arena_base, jit->arena_size);
#endif
    }
}

void m68060_jit_flush(m68060_cpu_t *cpu) {
    if (!cpu || !cpu->jit) return;
    struct m68k_jit *jit = cpu->jit;
    jit_zero(jit->slots, sizeof(jit->slots));
    jit_zero(jit->way_rr, sizeof(jit->way_rr));
    jit_zero(jit->hot_cnt, sizeof(jit->hot_cnt));
    jit_zero(jit->bad_valid, sizeof(jit->bad_valid));
    jit_fill_ff(jit->page_head, sizeof(jit->page_head));
    jit_fill_ff(jit->slot_next, sizeof(jit->slot_next));
    jit_fill_ff(jit->slot_prev, sizeof(jit->slot_prev));
    jit_fill_ff(jit->chain_in_head, sizeof(jit->chain_in_head));
    jit_fill_ff(jit->chain_in_prev, sizeof(jit->chain_in_prev));
    jit_fill_ff(jit->chain_in_next, sizeof(jit->chain_in_next));
    jit_fill_ff(jit->xpage_pos, sizeof(jit->xpage_pos));
    jit_zero(jit->code_page_bitmap, sizeof(jit->code_page_bitmap));
    jit_zero(jit->ibtc, sizeof(jit->ibtc));
    jit->code_pos = 0;
    jit->user_xpage_chains = 0;
    jit->last_slot_valid = 0;
    jit->stats.code_bytes_used = 0;
    jit->stats.flushes++;
    for (int s = 0; s < 2; s++) {
        for (uint32_t i = 0; i < M68K_ATC_SIZE; i++) {
            cpu->atc_w[s][i].flags &= (uint8_t)~ATC_JIT_CODE;
        }
    }
}

void m68060_jit_set_enabled(m68060_cpu_t *cpu, bool enabled) {
    if (!cpu) return;
    cpu->jit_enabled = (cpu->jit != NULL) && enabled;
    if (cpu->jit) cpu->jit->stats.active = cpu->jit_enabled;
}

void m68060_jit_set_threshold(m68060_cpu_t *cpu, uint32_t thresh) {
    if (!cpu || !cpu->jit) return;
    if (thresh < 1U) thresh = 1U;
    if (thresh > 255U) thresh = 255U;
    cpu->jit->hot_thresh = thresh;
}

void m68060_jit_get_stats(const m68060_cpu_t *cpu, m68k_jit_stats_t *out) {
    if (!out) return;
    jit_zero(out, sizeof(*out));
    if (!cpu || !cpu->jit) return;
    *out = cpu->jit->stats;
    out->active = cpu->jit_enabled;
}

bool m68060_jit_page_has_code(const m68060_cpu_t *cpu, uint32_t pa_page) {
    if (!cpu || !cpu->jit) return false;
    uint32_t pg = pa_page >> 12;
    if (pg >= JIT_MAX_PAGES) return false;
    return (cpu->jit->code_page_bitmap[pg >> 3] & (uint8_t)(1U << (pg & 7U))) != 0;
}

void m68060_jit_on_write(m68060_cpu_t *cpu, uint32_t pa, uint32_t size) {
    if (!cpu || !cpu->jit || size == 0) return;
    struct m68k_jit *jit = cpu->jit;
    uint32_t pg0 = pa >> 12;
    uint32_t pg1 = (pa + size - 1U) >> 12;
    bool hit0 = (pg0 < JIT_MAX_PAGES) && ((jit->code_page_bitmap[pg0 >> 3] & (uint8_t)(1U << (pg0 & 7U))) != 0);
    bool hit1 = (pg1 != pg0) && (pg1 < JIT_MAX_PAGES) && ((jit->code_page_bitmap[pg1 >> 3] & (uint8_t)(1U << (pg1 & 7U))) != 0);
    if (!hit0 && !hit1) return;

    uint64_t w_end = (uint64_t)pa + (uint64_t)size;
    bool invalidated = false;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 0 && !hit0) continue;
        if (pass == 1 && !hit1) continue;
        uint32_t pg = (pass == 0) ? pg0 : pg1;
        uint16_t idx = jit->page_head[pg];
        while (idx != JIT_NONE) {
            uint16_t next = jit->slot_next[idx];
            jit_slot_t *s = &jit->slots[idx >> 2][idx & 3U];
            if (s->valid && (uint64_t)s->pa_min < w_end && (uint64_t)pa < (uint64_t)s->pa_end) {
                jit_slot_unlink(cpu, idx);
                invalidated = true;
            }
            idx = next;
        }
    }
    if (invalidated) {
        jit_zero(jit->bad_valid, sizeof(jit->bad_valid));
        jit->stats.flushes++;
    }
}

void m68060_jit_invalidate_page(m68060_cpu_t *cpu, uint32_t pa) {
    if (!cpu || !cpu->jit) return;
    struct m68k_jit *jit = cpu->jit;
    uint32_t pg = pa >> 12;
    if (pg >= JIT_MAX_PAGES) return;
    jit_zero(jit->bad_valid, sizeof(jit->bad_valid));
    if (!(jit->code_page_bitmap[pg >> 3] & (uint8_t)(1U << (pg & 7U)))) return;
    uint16_t idx = jit->page_head[pg];
    while (idx != JIT_NONE) {
        uint16_t next = jit->slot_next[idx];
        jit_slot_unlink(cpu, idx);
        idx = next;
    }
}

void m68060_jit_on_pflush(m68060_cpu_t *cpu) {
    if (!cpu || !cpu->jit) return;
    struct m68k_jit *jit = cpu->jit;
    if (jit->user_xpage_chains > 0) jit_unpatch_user_xpage_chains(jit);
    jit_zero(jit->ibtc, sizeof(jit->ibtc));
    jit->active_user_urp = 0;
    jit->last_slot_valid = 0;
}

void m68060_jit_note_interp(m68060_cpu_t *cpu) {
    if (cpu && cpu->jit) {
        cpu->jit->last_slot_valid = 0;
        cpu->jit->stats.interp_insns++;
    }
}

uint64_t m68060_jit_exec_block(m68060_cpu_t *cpu, uint64_t max_insns) {
    if (!cpu || !cpu->jit || !cpu->jit_enabled || max_insns == 0) return 0;
    struct m68k_jit *jit = cpu->jit;

    uint8_t sup = (cpu->sr & M68K_SR_S) ? 1U : 0U;
    if (!sup && (cpu->tc & 0x8000U) && cpu->urp != jit->active_user_urp) {
        if (jit->user_xpage_chains > 0) jit_unpatch_user_xpage_chains(jit);
        jit_zero(jit->ibtc[0], sizeof(jit->ibtc[0]));
        jit->active_user_urp = cpu->urp;
        jit->last_slot_valid = 0;
    }

    uint32_t va = cpu->pc;
    uint32_t page_va = va & 0xFFFFF000U;
    uint32_t idx = (va >> 12) & (M68K_ATC_SIZE - 1U);
    const m68k_atc_entry_t *ent = &cpu->atc_r[sup][idx];

    /* Require warm RAM-backed ATC entry with zero side effects */
    if ((ent->flags & (ATC_VALID | ATC_MMIO)) != ATC_VALID) {
        jit->last_slot_valid = 0;
        return 0;
    }
    if (!sup && (ent->flags & ATC_SUPERV)) {
        jit->last_slot_valid = 0;
        return 0;
    }
    if (ent->va_tag != page_va || !ent->host_ptr) {
        jit->last_slot_valid = 0;
        return 0;
    }

    uint32_t pa = ent->pa_base | (va & 0xFFFU);
    /* Code outside the tracked physical range (e.g. the PV_HMEM bank window at
     * $80000000+) is interpreter-only: self-modifying writes there could not be
     * detected through code_page_bitmap. */
    if ((pa >> 12) >= JIT_MAX_PAGES) {
        jit->last_slot_valid = 0;
        return 0;
    }
    uint32_t set = jit_hash(va, pa, sup);
    uint32_t slot_idx = 0;
    jit_slot_t *slot = NULL;
    for (uint32_t w = 0; w < JIT_CACHE_WAYS; w++) {
        jit_slot_t *s = &jit->slots[set][w];
        if (s->valid && s->va_pc == va && s->pa_pc == pa && s->is_super == sup) {
            slot = s;
            slot_idx = set * JIT_CACHE_WAYS + w;
            break;
        }
    }
    if (!slot) {
        if (jit->bad_valid[set] && jit->bad_va[set] == va &&
            jit->bad_pa[set] == pa && jit->bad_sup[set] == sup) {
            jit->last_slot_valid = 0;
            return 0;
        }
        if (jit->hot_thresh > 1U) {
            if (jit->hot_cnt[set] < 255U) jit->hot_cnt[set]++;
            if ((uint32_t)jit->hot_cnt[set] < jit->hot_thresh) {
                jit->last_slot_valid = 0;
                return 0;
            }
        }
        uint32_t victim = JIT_CACHE_WAYS;
        for (uint32_t w = 0; w < JIT_CACHE_WAYS; w++) {
            if (!jit->slots[set][w].valid) { victim = w; break; }
        }
        if (victim == JIT_CACHE_WAYS) {
            victim = jit->way_rr[set];
            jit->way_rr[set] = (uint8_t)((victim + 1U) & (JIT_CACHE_WAYS - 1U));
        }
        slot_idx = set * JIT_CACHE_WAYS + victim;
        slot = &jit->slots[set][victim];
        if (!jit_compile_block(cpu, va, pa, ent->host_ptr, sup, slot_idx)) {
            jit->last_slot_valid = 0;
            return 0;
        }
    }

    if (max_insns < (uint64_t)slot->insn_count) {
        jit->last_slot_valid = 0;
        return 0;
    }

    /* Lazily chain outgoing exit edge of previously executed block to this slot */
    if (jit->last_slot_valid) {
        uint32_t pidx = jit->last_slot_idx;
        jit_slot_t *ps = &jit->slots[pidx >> 2][pidx & 3U];
        if (ps->valid && ps->is_super == sup && pidx != slot_idx) {
            for (uint8_t k = 0; k < ps->chain_count; k++) {
                if (ps->chains[k].target_va == va && ps->chains[k].target_slot == JIT_NONE) {
                    if (sup && (cpu->tc & 0x8000U) && ps->chains[k].cross_page) continue;
                    if (!ps->chains[k].cross_page && ((ps->pa_pc ^ pa) & 0xFFFFF000U) != 0) continue;
                    jit_patch_chain(jit, pidx, k, slot_idx);
                    break;
                }
            }
        }
    }

    if (slot->body && !(sup && (cpu->tc & 0x8000U))) {
        uint32_t ih = ((va >> 1) ^ (va >> 9)) & 0xFFU;
        jit->ibtc[sup][ih].va = va;
        jit->ibtc[sup][ih].body = slot->body;
    }
    uint64_t budget = (max_insns > JIT_LOOP_BUDGET) ? JIT_LOOP_BUDGET : max_insns;
    uint64_t ran = slot->fn(cpu, budget);
    if (ran > 0) {
        jit->stats.jit_hits++;
        jit->stats.jit_insns += ran;
        jit->stats.fpu_insns += slot->fpu_count;
        jit->last_slot_idx = (uint16_t)slot_idx;
        jit->last_slot_valid = 1;
    } else {
        jit->last_slot_valid = 0;
    }
    return ran;
}

#else /* Non-x86_64 fallback stubs */

bool     m68060_jit_init(m68060_cpu_t *cpu) { (void)cpu; return false; }
void     m68060_jit_destroy(m68060_cpu_t *cpu) { (void)cpu; }
void     m68060_jit_flush(m68060_cpu_t *cpu) { (void)cpu; }
void     m68060_jit_set_enabled(m68060_cpu_t *cpu, bool enabled) { (void)cpu; (void)enabled; }
void     m68060_jit_set_threshold(m68060_cpu_t *cpu, uint32_t thresh) { (void)cpu; (void)thresh; }
void     m68060_jit_get_stats(const m68060_cpu_t *cpu, m68k_jit_stats_t *out) {
    (void)cpu;
    if (out) {
        uint8_t *p = (uint8_t *)out;
        for (size_t i = 0; i < sizeof(*out); i++) p[i] = 0;
    }
}
bool     m68060_jit_page_has_code(const m68060_cpu_t *cpu, uint32_t pa_page) { (void)cpu; (void)pa_page; return false; }
void     m68060_jit_on_write(m68060_cpu_t *cpu, uint32_t pa, uint32_t size) { (void)cpu; (void)pa; (void)size; }
void     m68060_jit_invalidate_page(m68060_cpu_t *cpu, uint32_t pa) { (void)cpu; (void)pa; }
void     m68060_jit_on_pflush(m68060_cpu_t *cpu) { (void)cpu; }
void     m68060_jit_note_interp(m68060_cpu_t *cpu) { (void)cpu; }
uint64_t m68060_jit_exec_block(m68060_cpu_t *cpu, uint64_t max_insns) { (void)cpu; (void)max_insns; return 0; }

#endif
