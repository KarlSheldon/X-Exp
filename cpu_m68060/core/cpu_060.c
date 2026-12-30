#include "m68060.h"

/* Clean-room Motorola MC68060 Integer CPU Emulator (68000-68060 ISA)
 * Pure freestanding C11 with zero libc/SSE dependencies. */

static inline uint32_t mask_sz(uint32_t v, int sz) {
    if (sz == 1) return v & 0xFFU;
    if (sz == 2) return v & 0xFFFFU;
    return v;
}
static inline uint32_t msb_sz(int sz) {
    return (sz == 1) ? 0x80U : (sz == 2 ? 0x8000U : 0x80000000U);
}
static inline int32_t sext_sz(uint32_t v, int sz) {
    if (sz == 1) return (int32_t)(int8_t)(v & 0xFFU);
    if (sz == 2) return (int32_t)(int16_t)(v & 0xFFFFU);
    return (int32_t)v;
}

static inline void set_nz(m68060_cpu_t *c, uint32_t v, int sz) {
    v = mask_sz(v, sz);
    c->sr &= (uint16_t)~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
    if (v == 0) c->sr |= M68K_SR_Z;
    else if (v & msb_sz(sz)) c->sr |= M68K_SR_N;
}

static inline void set_nz_keep_c(m68060_cpu_t *c, uint32_t v, int sz) {
    v = mask_sz(v, sz);
    c->sr &= (uint16_t)~(M68K_SR_N | M68K_SR_Z);
    if (v == 0) c->sr |= M68K_SR_Z;
    else if (v & msb_sz(sz)) c->sr |= M68K_SR_N;
}

static bool test_cc(const m68060_cpu_t *c, int cc) {
    int C = (c->sr & M68K_SR_C) != 0;
    int V = (c->sr & M68K_SR_V) != 0;
    int Z = (c->sr & M68K_SR_Z) != 0;
    int N = (c->sr & M68K_SR_N) != 0;
    switch (cc & 0xF) {
        case 0:  return true;
        case 1:  return false;
        case 2:  return !C && !Z;          /* HI */
        case 3:  return C || Z;            /* LS */
        case 4:  return !C;                /* CC */
        case 5:  return C;                 /* CS */
        case 6:  return !Z;                /* NE */
        case 7:  return Z;                 /* EQ */
        case 8:  return !V;                /* VC */
        case 9:  return V;                 /* VS */
        case 10: return !N;                /* PL */
        case 11: return N;                 /* MI */
        case 12: return (N == V);          /* GE */
        case 13: return (N != V);          /* LT */
        case 14: return !Z && (N == V);    /* GT */
        case 15: return Z || (N != V);     /* LE */
    }
    return false;
}

/* Stack / SR management */
void m68060_set_sr(m68060_cpu_t *cpu, uint16_t new_sr) {
    new_sr &= 0xF71FU; /* mask unimplemented bits */
    uint16_t old_sr = cpu->sr;
    if ((old_sr & (M68K_SR_S | M68K_SR_M)) != (new_sr & (M68K_SR_S | M68K_SR_M))) {
        if (old_sr & M68K_SR_S) {
            if (old_sr & M68K_SR_M) cpu->msp = cpu->a[7];
            else cpu->isp = cpu->a[7];
        } else {
            cpu->usp = cpu->a[7];
        }
        if (new_sr & M68K_SR_S) {
            cpu->a[7] = (new_sr & M68K_SR_M) ? cpu->msp : cpu->isp;
        } else {
            cpu->a[7] = cpu->usp;
        }
        /* Flush ATC on supervisor/user switch? ATC stores S bit, so no flush needed! */
    }
    cpu->sr = new_sr;
}

static void push16(m68060_cpu_t *c, uint16_t v) { c->a[7] -= 2; m68k_write16(c, c->a[7], v); }
static void push32(m68060_cpu_t *c, uint32_t v) { c->a[7] -= 4; m68k_write32(c, c->a[7], v); }
static uint16_t pop16(m68060_cpu_t *c) { uint16_t v = m68k_read16(c, c->a[7]); c->a[7] += 2; return v; }
static uint32_t pop32(m68060_cpu_t *c) { uint32_t v = m68k_read32(c, c->a[7]); c->a[7] += 4; return v; }

void m68060_raise_exception(m68060_cpu_t *cpu, int vec, uint32_t pc_frame) {
    uint16_t old_sr = cpu->sr;
    uint16_t new_sr = (uint16_t)((old_sr & ~(M68K_SR_T0 | M68K_SR_T1 | M68K_SR_M)) | M68K_SR_S);
    if (vec >= VEC_AUTO_IRQ_BASE + 1 && vec <= VEC_AUTO_IRQ_BASE + 7) {
        uint16_t lvl = (uint16_t)(vec - VEC_AUTO_IRQ_BASE);
        new_sr = (uint16_t)((new_sr & ~M68K_SR_IPL) | (lvl << 8));
    }
    m68060_set_sr(cpu, new_sr);
    uint16_t vo = (uint16_t)((vec * 4) & 0x0FFFU);
    if (vec == VEC_CHK || vec == VEC_TRAPV || vec == VEC_DIV_ZERO) {
        /* Format $2 frame: FA=fault_pc */
        push32(cpu, cpu->fault_pc);
        push16(cpu, (uint16_t)(0x2000U | vo));
    } else {
        /* Format $0 frame */
        push16(cpu, vo);
    }
    push32(cpu, pc_frame);
    push16(cpu, old_sr);
    cpu->stopped = false;
    cpu->pc = m68k_read32(cpu, cpu->vbr + (uint32_t)(vec * 4));
}

void m68060_raise_access_fault(m68060_cpu_t *cpu, uint32_t fa, uint32_t fslw) {
    if (cpu->faulted) return; /* avoid nested fault inside same instruction */
    cpu->faulted = true;
    cpu->bus_error_addr = fa;
    cpu->bus_error_fslw = fslw;
    if (cpu->in_exc_frame) {
        cpu->halted = true;
        if (cpu->host.on_halt) cpu->host.on_halt(cpu->host.ctx, 0xDEAD0002U);
        return;
    }
    cpu->in_exc_frame = true;
    for (int i = 0; i < 8; i++) cpu->d[i] = cpu->save_d[i];
    for (int i = 0; i < 8; i++) cpu->a[i] = cpu->save_a[i];
    cpu->sr = cpu->save_sr;
    uint16_t old_sr = cpu->save_sr;
    uint16_t new_sr = (uint16_t)((old_sr & ~(M68K_SR_T0 | M68K_SR_T1 | M68K_SR_M)) | M68K_SR_S);
    m68060_set_sr(cpu, new_sr);
    /* Temporarily bypass MMU? Supervisor tables must be valid; use phys_write if needed */
    /* MC68060 Format $4 Access Fault frame (16 bytes): SR, PC, Format/VO=0x4008, FA, FSLW */
    push32(cpu, fslw);
    push32(cpu, fa);
    push16(cpu, 0x4008U);
    push32(cpu, cpu->fault_pc);
    push16(cpu, old_sr);
    cpu->stopped = false;
    cpu->pc = m68k_read32(cpu, cpu->vbr + (uint32_t)(VEC_ACCESS_FAULT * 4));
    cpu->exc_pc  = cpu->pc;
    cpu->exc_sr  = cpu->sr;
    cpu->exc_isp = cpu->a[7];
    cpu->in_exc_frame = false;
}

void m68060_init(m68060_cpu_t *cpu, const m68k_host_ops_t *ops) {
    uint8_t *p = (uint8_t *)cpu;
    for (size_t i = 0; i < sizeof(*cpu); i++) p[i] = 0;
    if (ops) cpu->host = *ops;
    cpu->pcr = M68060_PCR_DEFAULT;
    m68060_reset(cpu);
}

void m68060_reset(m68060_cpu_t *cpu) {
    cpu->sr = 0x2700U;
    cpu->vbr = 0;
    cpu->tc = 0;
    cpu->itt0 = cpu->itt1 = cpu->dtt0 = cpu->dtt1 = 0;
    cpu->cacr = 0;
    cpu->pcr = M68060_PCR_DEFAULT;
    cpu->stopped = false;
    cpu->halted = false;
    cpu->faulted = false;
    cpu->in_exc_frame = false;
    cpu->pending_irq = 0;
    cpu->cpu_profile = 6U;
    cpu->compat_flags = CPUCTL_COMPAT_MOVESR | CPUCTL_COMPAT_ISP | CPUCTL_COMPAT_FPSP;
    cpu->fpu_mode = 6U;
    cpu->mmu_ctl_flags = 0U;
    cpu->enforcer_hits = 0U;
    cpu->enforcer_last_pc = 0U;
    cpu->enforcer_last_va = 0U;
    m68060_atc_flush_all(cpu);
    m68060_jit_flush(cpu);
    /* Reset vector: SSP at $00000000, PC at $00000004 (or $00F80000 fallback) */
    uint32_t ssp = m68k_phys_read32(cpu, 0x00000000U);
    uint32_t pc  = m68k_phys_read32(cpu, 0x00000004U);
    if (pc == 0) {
        ssp = m68k_phys_read32(cpu, 0x00F80000U);
        pc  = m68k_phys_read32(cpu, 0x00F80004U);
    }
    cpu->a[7] = cpu->isp = ssp;
    cpu->pc = pc;
}

void m68060_set_compat_profile(m68060_cpu_t *cpu, uint32_t profile) {
    if (!cpu) return;
    if (profile > 6U || profile == 5U) profile = 6U;
    cpu->cpu_profile = profile;
    if (profile == 6U) cpu->pcr = M68060_PCR_DEFAULT;
    else if (profile == 4U) cpu->pcr = 0x04300000U;
    else cpu->pcr = (0x04000000U | (profile << 16));
    m68060_atc_flush_all(cpu);
    m68060_jit_flush(cpu);
}

void m68060_set_irq(m68060_cpu_t *cpu, uint8_t level) {
    if (level > 7) level = 7;
    if (level > cpu->pending_irq) cpu->pending_irq = level;
}

/* Full MC68020-68060 Extension Word Effective Address Decoder */
typedef struct {
    int      kind; /* 0=Dn, 1=An, 2=Mem, 3=Imm */
    int      reg;
    uint32_t addr;
    uint32_t imm;
} ea_t;

uint32_t m68060_ea_index(m68060_cpu_t *c, uint32_t base, bool is_pc_base, uint32_t ext_pc) {
    uint16_t ext = m68k_fetch16(c);
    int xreg = (ext >> 12) & 7;
    uint32_t xval = (ext & 0x8000U) ? c->a[xreg] : c->d[xreg];
    if (!(ext & 0x0800U)) xval = (uint32_t)(int32_t)(int16_t)(xval & 0xFFFFU);
    int scale = (ext >> 9) & 3;
    xval <<= scale;

    if (!(ext & 0x0100U)) {
        /* Brief extension word */
        int8_t disp = (int8_t)(ext & 0xFFU);
        return (is_pc_base ? ext_pc : base) + (uint32_t)(int32_t)disp + xval;
    }

    /* Full extension word (68020/030/040/060) */
    int bs = (ext >> 7) & 1;
    int is = (ext >> 6) & 1;
    int bd_sz = (ext >> 4) & 3;
    int iis = ext & 7;

    uint32_t baddr = bs ? 0 : (is_pc_base ? ext_pc : base);
    int32_t bd = 0;
    if (bd_sz == 2) bd = (int32_t)(int16_t)m68k_fetch16(c);
    else if (bd_sz == 3) bd = (int32_t)m68k_fetch32(c);
    uint32_t ix = is ? 0 : xval;

    if (iis == 0) {
        return baddr + (uint32_t)bd + ix;
    }
    int od_sz = iis & 3;
    int32_t od = 0;
    if (od_sz == 2) od = (int32_t)(int16_t)m68k_fetch16(c);
    else if (od_sz == 3) od = (int32_t)m68k_fetch32(c);

    if (iis & 4) {
        /* Post-indexed memory indirect */
        uint32_t ptr = m68k_read32(c, baddr + (uint32_t)bd);
        return ptr + ix + (uint32_t)od;
    } else {
        /* Pre-indexed memory indirect */
        uint32_t ptr = m68k_read32(c, baddr + (uint32_t)bd + ix);
        return ptr + (uint32_t)od;
    }
}

static ea_t decode_ea(m68060_cpu_t *c, int mode, int reg, int sz, bool is_write) {
    (void)is_write;
    ea_t ea = {0, 0, 0, 0};
    switch (mode) {
        case 0: ea.kind = 0; ea.reg = reg; return ea;
        case 1: ea.kind = 1; ea.reg = reg; return ea;
        case 2: ea.kind = 2; ea.addr = c->a[reg]; return ea;
        case 3: {
            uint32_t step = (uint32_t)((sz == 1 && reg == 7) ? 2 : sz);
            ea.kind = 2; ea.addr = c->a[reg];
            c->a[reg] += step;
            return ea;
        }
        case 4: {
            uint32_t step = (uint32_t)((sz == 1 && reg == 7) ? 2 : sz);
            c->a[reg] -= step;
            ea.kind = 2; ea.addr = c->a[reg];
            return ea;
        }
        case 5: {
            int16_t disp = (int16_t)m68k_fetch16(c);
            ea.kind = 2; ea.addr = c->a[reg] + (uint32_t)(int32_t)disp;
            return ea;
        }
        case 6: {
            ea.kind = 2;
            ea.addr = m68060_ea_index(c, c->a[reg], false, 0);
            return ea;
        }
        case 7:
            switch (reg) {
                case 0: ea.kind = 2; ea.addr = (uint32_t)(int32_t)(int16_t)m68k_fetch16(c); return ea;
                case 1: ea.kind = 2; ea.addr = m68k_fetch32(c); return ea;
                case 2: {
                    uint32_t pc0 = c->pc;
                    int16_t disp = (int16_t)m68k_fetch16(c);
                    ea.kind = 2; ea.addr = pc0 + (uint32_t)(int32_t)disp;
                    return ea;
                }
                case 3: {
                    uint32_t pc0 = c->pc;
                    ea.kind = 2; ea.addr = m68060_ea_index(c, 0, true, pc0);
                    return ea;
                }
                case 4: {
                    ea.kind = 3;
                    if (sz == 1) ea.imm = m68k_fetch16(c) & 0xFFU;
                    else if (sz == 2) ea.imm = m68k_fetch16(c);
                    else ea.imm = m68k_fetch32(c);
                    return ea;
                }
            }
            break;
    }
    return ea;
}

static uint32_t read_ea(m68060_cpu_t *c, const ea_t *ea, int sz) {
    if (ea->kind == 0) return mask_sz(c->d[ea->reg], sz);
    if (ea->kind == 1) return (sz == 2) ? (c->a[ea->reg] & 0xFFFFU) : c->a[ea->reg];
    if (ea->kind == 3) return mask_sz(ea->imm, sz);
    if (sz == 1) return m68k_read8(c, ea->addr);
    if (sz == 2) return m68k_read16(c, ea->addr);
    return m68k_read32(c, ea->addr);
}

static void write_ea(m68060_cpu_t *c, const ea_t *ea, int sz, uint32_t val) {
    val = mask_sz(val, sz);
    if (ea->kind == 0) {
        if (sz == 1) c->d[ea->reg] = (c->d[ea->reg] & 0xFFFFFF00U) | val;
        else if (sz == 2) c->d[ea->reg] = (c->d[ea->reg] & 0xFFFF0000U) | val;
        else c->d[ea->reg] = val;
        return;
    }
    if (ea->kind == 1) {
        c->a[ea->reg] = (sz == 2) ? (uint32_t)(int32_t)(int16_t)val : val;
        return;
    }
    if (ea->kind == 2) {
        if (sz == 1) m68k_write8(c, ea->addr, (uint8_t)val);
        else if (sz == 2) m68k_write16(c, ea->addr, (uint16_t)val);
        else m68k_write32(c, ea->addr, val);
    }
}

/* Arithmetic helpers with exact CCR updates */
static uint32_t do_add(m68060_cpu_t *c, uint32_t dst, uint32_t src, int sz, int carry_in, int set_x) {
    uint64_t mask = (sz == 1) ? 0xFFULL : (sz == 2 ? 0xFFFFULL : 0xFFFFFFFFULL);
    uint64_t msb  = msb_sz(sz);
    uint64_t res64 = (uint64_t)(dst & mask) + (uint64_t)(src & mask) + (uint64_t)(carry_in ? 1 : 0);
    uint32_t res = (uint32_t)(res64 & mask);
    int carry = (res64 > mask);
    int ovf   = (((dst ^ res) & (src ^ res)) & msb) != 0;
    uint16_t clr = (uint16_t)(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C | (set_x ? M68K_SR_X : 0));
    c->sr &= (uint16_t)~clr;
    if (carry) { c->sr |= M68K_SR_C; if (set_x) c->sr |= M68K_SR_X; }
    if (ovf) c->sr |= M68K_SR_V;
    if (res & msb) c->sr |= M68K_SR_N;
    if (res == 0) { if (!set_x || !carry_in || (c->sr & M68K_SR_Z)) c->sr |= M68K_SR_Z; }
    return res;
}

static uint32_t do_sub(m68060_cpu_t *c, uint32_t dst, uint32_t src, int sz, int borrow_in, int set_x, int is_cmp) {
    uint64_t mask = (sz == 1) ? 0xFFULL : (sz == 2 ? 0xFFFFULL : 0xFFFFFFFFULL);
    uint64_t msb  = msb_sz(sz);
    uint64_t udst = dst & mask, usrc = src & mask;
    uint64_t res64 = udst - usrc - (uint64_t)(borrow_in ? 1 : 0);
    uint32_t res = (uint32_t)(res64 & mask);
    int borrow = (udst < usrc + (uint64_t)(borrow_in ? 1 : 0));
    int ovf    = (((dst ^ src) & (dst ^ res)) & msb) != 0;
    uint16_t clr = (uint16_t)(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C | ((set_x && !is_cmp) ? M68K_SR_X : 0));
    c->sr &= (uint16_t)~clr;
    if (borrow) { c->sr |= M68K_SR_C; if (set_x && !is_cmp) c->sr |= M68K_SR_X; }
    if (ovf) c->sr |= M68K_SR_V;
    if (res & msb) c->sr |= M68K_SR_N;
    if (res == 0) c->sr |= M68K_SR_Z;
    return res;
}

static uint32_t do_addx(m68060_cpu_t *c, uint32_t dst, uint32_t src, int sz) {
    int old_z = (c->sr & M68K_SR_Z) != 0;
    int x = (c->sr & M68K_SR_X) != 0;
    uint32_t r = do_add(c, dst, src, sz, x, 1);
    if (r == 0) { if (!old_z) c->sr &= (uint16_t)~M68K_SR_Z; else c->sr |= M68K_SR_Z; }
    return r;
}

static uint32_t do_subx(m68060_cpu_t *c, uint32_t dst, uint32_t src, int sz) {
    int old_z = (c->sr & M68K_SR_Z) != 0;
    int x = (c->sr & M68K_SR_X) != 0;
    uint32_t r = do_sub(c, dst, src, sz, x, 1, 0);
    if (r == 0) { if (!old_z) c->sr &= (uint16_t)~M68K_SR_Z; else c->sr |= M68K_SR_Z; }
    return r;
}

static uint32_t do_abcd(m68060_cpu_t *c, uint32_t dst, uint32_t src) {
    uint32_t x = (c->sr & M68K_SR_X) ? 1 : 0;
    uint32_t lo = (dst & 0xF) + (src & 0xF) + x;
    uint32_t hi = ((dst >> 4) & 0xF) + ((src >> 4) & 0xF);
    if (lo > 9) { lo -= 10; hi++; }
    uint32_t carry = 0;
    if (hi > 9) { hi -= 10; carry = 1; }
    uint32_t r = ((hi & 0xF) << 4) | (lo & 0xF);
    c->sr &= (uint16_t)~(M68K_SR_C | M68K_SR_X);
    if (carry) c->sr |= (M68K_SR_C | M68K_SR_X);
    if (r != 0) c->sr &= (uint16_t)~M68K_SR_Z;
    return r;
}

static uint32_t do_sbcd(m68060_cpu_t *c, uint32_t dst, uint32_t src) {
    int x = (c->sr & M68K_SR_X) ? 1 : 0;
    int lo = (int)(dst & 0xF) - (int)(src & 0xF) - x;
    int hi = (int)((dst >> 4) & 0xF) - (int)((src >> 4) & 0xF);
    if (lo < 0) { lo += 10; hi--; }
    int borrow = 0;
    if (hi < 0) { hi += 10; borrow = 1; }
    uint32_t r = (uint32_t)(((hi & 0xF) << 4) | (lo & 0xF));
    c->sr &= (uint16_t)~(M68K_SR_C | M68K_SR_X);
    if (borrow) c->sr |= (M68K_SR_C | M68K_SR_X);
    if (r != 0) c->sr &= (uint16_t)~M68K_SR_Z;
    return r;
}

static uint32_t do_shift(m68060_cpu_t *c, uint32_t val, int count, int sz, int kind, int dir_left) {
    /* kind: 0=AS, 1=LS, 2=ROX, 3=RO */
    int bits = sz * 8;
    uint32_t mask = (sz == 1) ? 0xFFU : (sz == 2 ? 0xFFFFU : 0xFFFFFFFFU);
    uint32_t msb  = msb_sz(sz);
    val &= mask;
    count &= 63;

    if (count == 0) {
        c->sr &= (uint16_t)~(M68K_SR_C | M68K_SR_V);
        if (kind == 2 && (c->sr & M68K_SR_X)) c->sr |= M68K_SR_C;
        set_nz_keep_c(c, val, sz);
        return val;
    }

    int last_c = 0;
    int ovf = 0;
    int x = (c->sr & M68K_SR_X) ? 1 : 0;
    for (int i = 0; i < count; i++) {
        if (dir_left) {
            int out_b = (val & msb) != 0;
            val = (val << 1) & mask;
            if (kind == 2) { val |= (uint32_t)x; x = out_b; }
            else if (kind == 3) { val |= (uint32_t)out_b; }
            else if (kind == 0) { if (((val & msb) != 0) != out_b) ovf = 1; x = out_b; }
            else { x = out_b; }
            last_c = out_b;
        } else {
            int out_b = (val & 1U) != 0;
            int sign_b = (val & msb) != 0;
            val >>= 1;
            if (kind == 0) { if (sign_b) val |= msb; x = out_b; }
            else if (kind == 2) { if (x) val |= msb; x = out_b; }
            else if (kind == 3) { if (out_b) val |= msb; }
            else { x = out_b; }
            last_c = out_b;
        }
    }
    (void)bits;
    c->sr &= (uint16_t)~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
    if (last_c) c->sr |= M68K_SR_C;
    if (ovf) c->sr |= M68K_SR_V;
    if (kind != 3) { c->sr &= (uint16_t)~M68K_SR_X; if (x) c->sr |= M68K_SR_X; }
    if (val == 0) c->sr |= M68K_SR_Z;
    if (val & msb) c->sr |= M68K_SR_N;
    return val;
}

/* MOVEC control registers */
static bool movec_read(m68060_cpu_t *c, uint16_t reg, uint32_t *out) {
    switch (reg) {
        case 0x000: *out = c->sfc; return true;
        case 0x001: *out = c->dfc; return true;
        case 0x002: *out = c->cacr; return true;
        case 0x003: *out = c->tc; return true;
        case 0x004: *out = c->itt0; return true;
        case 0x005: *out = c->itt1; return true;
        case 0x006: *out = c->dtt0; return true;
        case 0x007: *out = c->dtt1; return true;
        case 0x008: *out = 0; return true; /* BUSCR */
        case 0x800: *out = c->usp; return true;
        case 0x801: *out = c->vbr; return true;
        case 0x803: *out = c->msp; return true;
        case 0x804: *out = c->isp; return true;
        case 0x805: *out = c->mmusr; return true;
        case 0x806: *out = c->urp; return true;
        case 0x807: *out = c->srp; return true;
        case 0x808: *out = c->pcr; return true;
    }
    return false;
}

static bool movec_write(m68060_cpu_t *c, uint16_t reg, uint32_t val) {
    switch (reg) {
        case 0x000: c->sfc = val & 7; return true;
        case 0x001: c->dfc = val & 7; return true;
        case 0x002: c->cacr = val; m68060_jit_flush(c); return true;
        case 0x003: c->tc = val; m68060_atc_flush_all(c); m68060_jit_on_pflush(c); return true;
        case 0x004: c->itt0 = val; m68060_atc_flush_all(c); m68060_jit_on_pflush(c); return true;
        case 0x005: c->itt1 = val; m68060_atc_flush_all(c); m68060_jit_on_pflush(c); return true;
        case 0x006: c->dtt0 = val; m68060_atc_flush_all(c); m68060_jit_on_pflush(c); return true;
        case 0x007: c->dtt1 = val; m68060_atc_flush_all(c); m68060_jit_on_pflush(c); return true;
        case 0x008: return true; /* BUSCR */
        case 0x800: c->usp = val; return true;
        case 0x801: c->vbr = val; return true;
        case 0x803: c->msp = val; return true;
        case 0x804: c->isp = val; return true;
        case 0x806: c->urp = val; m68060_atc_flush_user(c); m68060_jit_on_pflush(c); return true;
        case 0x807: c->srp = val; m68060_atc_flush_all(c); m68060_jit_on_pflush(c); return true;
        case 0x808: c->pcr = (c->pcr & 0xFFFF0000U) | (val & 0x0000FFFFU); return true;
    }
    return false;
}

/* Bitfield instructions (68020-68060) */
static void exec_bitfield(m68060_cpu_t *c, uint16_t op) {
    int kind = (op >> 8) & 7; /* 0=BFTST,1=BFEXTU,2=BFCHG,3=BFEXTS,4=BFCLR,5=BFFFO,6=BFSET,7=BFINS */
    uint16_t ext = m68k_fetch16(c);
    int dst_reg = (ext >> 12) & 7;
    int32_t offset = (ext & 0x0800U) ? (int32_t)c->d[(ext >> 6) & 7] : (int32_t)((ext >> 6) & 31);
    uint32_t width = (ext & 0x0020U) ? (c->d[ext & 7] & 31U) : (uint32_t)(ext & 31U);
    if (width == 0) width = 32;

    int mode = (op >> 3) & 7;
    int reg  = op & 7;
    uint32_t val = 0;

    if (mode == 0) {
        uint32_t bit = (uint32_t)offset & 31U;
        uint32_t d = c->d[reg];
        uint32_t f = 0;
        for (uint32_t i = 0; i < width; i++) {
            uint32_t b = (bit + i) & 31U;
            f = (f << 1) | ((d >> (31U - b)) & 1U);
        }
        val = f;
        set_nz(c, val << (32 - width), 4);
        if (kind == 1) c->d[dst_reg] = val;
        else if (kind == 3) c->d[dst_reg] = (uint32_t)(((int32_t)(val << (32 - width))) >> (32 - width));
        else if (kind == 5) {
            uint32_t pos = 0;
            while (pos < width && !((val >> (width - 1 - pos)) & 1U)) pos++;
            c->d[dst_reg] = (uint32_t)(offset + (int32_t)pos);
        } else if (kind == 2 || kind == 4 || kind == 6 || kind == 7) {
            uint32_t ins = c->d[dst_reg];
            for (uint32_t i = 0; i < width; i++) {
                uint32_t b = 31U - ((bit + i) & 31U);
                if (kind == 2) d ^= (1U << b);
                else if (kind == 4) d &= ~(1U << b);
                else if (kind == 6) d |= (1U << b);
                else {
                    uint32_t ib = (ins >> (width - 1 - i)) & 1U;
                    if (ib) d |= (1U << b); else d &= ~(1U << b);
                }
            }
            c->d[reg] = d;
            if (kind == 7) set_nz(c, (ins & ((width == 32) ? 0xFFFFFFFFU : ((1U << width) - 1U))) << (32 - width), 4);
        }
    } else {
        ea_t ea = decode_ea(c, mode, reg, 1, false);
        int32_t byte_off = offset >> 3;
        if (offset < 0 && (offset & 7)) byte_off--;
        uint32_t base_addr = ea.addr + (uint32_t)byte_off;
        uint32_t bit_off = (uint32_t)(offset - byte_off * 8);
        uint32_t f = 0;
        for (uint32_t i = 0; i < width; i++) {
            uint32_t tbit = bit_off + i;
            uint8_t byte = m68k_read8(c, base_addr + (tbit >> 3));
            uint32_t bval = (byte >> (7 - (tbit & 7))) & 1U;
            f = (f << 1) | bval;
        }
        val = f;
        set_nz(c, val << (32 - width), 4);
        if (kind == 1) c->d[dst_reg] = val;
        else if (kind == 3) c->d[dst_reg] = (uint32_t)(((int32_t)(val << (32 - width))) >> (32 - width));
        else if (kind == 5) {
            uint32_t pos = 0;
            while (pos < width && !((val >> (width - 1 - pos)) & 1U)) pos++;
            c->d[dst_reg] = (uint32_t)(offset + (int32_t)pos);
        } else if (kind == 2 || kind == 4 || kind == 6 || kind == 7) {
            uint32_t ins = c->d[dst_reg];
            for (uint32_t i = 0; i < width; i++) {
                uint32_t tbit = bit_off + i;
                uint32_t addr = base_addr + (tbit >> 3);
                uint8_t bm = (uint8_t)(1U << (7 - (tbit & 7)));
                uint8_t byte = m68k_read8(c, addr);
                if (kind == 2) byte ^= bm;
                else if (kind == 4) byte &= (uint8_t)~bm;
                else if (kind == 6) byte |= bm;
                else {
                    if ((ins >> (width - 1 - i)) & 1U) byte |= bm; else byte &= (uint8_t)~bm;
                }
                m68k_write8(c, addr, byte);
            }
            if (kind == 7) set_nz(c, (ins & ((width == 32) ? 0xFFFFFFFFU : ((1U << width) - 1U))) << (32 - width), 4);
        }
    }
}

static int m68060_exec_op(m68060_cpu_t *c, uint16_t op);

/* Primary single-instruction MC68060 executor */
int m68060_step(m68060_cpu_t *c) {
    if (c->halted) return 0;
    c->faulted = false;

    /* Check pending interrupt against IPL mask */
    uint8_t ipl = (uint8_t)((c->sr >> 8) & 7U);
    if (c->pending_irq && (c->pending_irq > ipl || c->pending_irq == 7)) {
        uint8_t lvl = c->pending_irq;
        c->pending_irq = 0;
        m68060_raise_exception(c, VEC_AUTO_IRQ_BASE + lvl, c->pc);
    }
    if (c->stopped) {
        c->cycles += 4;
        return 1;
    }

    c->faulted = false;
    c->fault_pc = c->pc;
    for (int i = 0; i < 8; i++) {
        c->save_d[i] = c->d[i];
        c->save_a[i] = c->a[i];
    }
    c->save_sr = c->sr;
    uint16_t op = m68k_fetch16(c);
    if (c->faulted) {
        if (!c->halted) {
            for (int i = 0; i < 8; i++) c->d[i] = c->save_d[i];
            for (int i = 0; i < 7; i++) c->a[i] = c->save_a[i];
            if (!(c->save_sr & M68K_SR_S)) c->usp = c->save_a[7];
            c->a[7] = c->exc_isp;
            c->sr   = c->exc_sr;
            c->pc   = c->exc_pc;
        }
        c->faulted = false;
        return 1;
    }
    c->insns++;
    c->cycles += 2;

    int rc = m68060_exec_op(c, op);
    if (c->faulted && !c->halted) {
        for (int i = 0; i < 8; i++) c->d[i] = c->save_d[i];
        for (int i = 0; i < 7; i++) c->a[i] = c->save_a[i];
        if (!(c->save_sr & M68K_SR_S)) c->usp = c->save_a[7];
        c->a[7] = c->exc_isp;
        c->sr   = c->exc_sr;
        c->pc   = c->exc_pc;
    }
    c->faulted = false;
    return rc;
}

static int m68060_exec_op(m68060_cpu_t *c, uint16_t op) {
    int group = (op >> 12) & 0xF;
    int mode = (op >> 3) & 7;
    int reg  = op & 7;
    int rhi  = (op >> 9) & 7;

    switch (group) {
    /* ==================== 0x0: Bit/Imm/MOVEP/CAS/CMP2 ==================== */
    case 0x0: {
        if (op == 0x0CFCU || op == 0x0EFCU) { /* CAS2.W / CAS2.L */
            int sz = (op == 0x0CFCU) ? 2 : 4;
            uint16_t e1 = m68k_fetch16(c), e2 = m68k_fetch16(c);
            uint32_t a1 = (e1 & 0x8000U) ? c->a[(e1>>12)&7] : c->d[(e1>>12)&7];
            uint32_t a2 = (e2 & 0x8000U) ? c->a[(e2>>12)&7] : c->d[(e2>>12)&7];
            uint32_t m1 = (sz == 2) ? m68k_read16(c, a1) : m68k_read32(c, a1);
            uint32_t m2 = (sz == 2) ? m68k_read16(c, a2) : m68k_read32(c, a2);
            do_sub(c, m1, mask_sz(c->d[e1&7], sz), sz, 0, 0, 1);
            if (c->sr & M68K_SR_Z) {
                do_sub(c, m2, mask_sz(c->d[e2&7], sz), sz, 0, 0, 1);
                if (c->sr & M68K_SR_Z) {
                    if (sz == 2) {
                        m68k_write16(c, a1, (uint16_t)c->d[(e1>>6)&7]);
                        m68k_write16(c, a2, (uint16_t)c->d[(e2>>6)&7]);
                    } else {
                        m68k_write32(c, a1, c->d[(e1>>6)&7]);
                        m68k_write32(c, a2, c->d[(e2>>6)&7]);
                    }
                    return 1;
                }
            }
            if (sz == 2) {
                c->d[e1&7] = (c->d[e1&7] & ~0xFFFFU) | m1;
                c->d[e2&7] = (c->d[e2&7] & ~0xFFFFU) | m2;
            } else {
                c->d[e1&7] = m1; c->d[e2&7] = m2;
            }
            return 1;
        }
        if ((op & 0xF9C0U) == 0x08C0U && ((op >> 9) & 3U) != 0U) { /* CAS */
            int sz = ((op >> 9) & 3) == 1 ? 1 : (((op >> 9) & 3) == 2 ? 2 : 4);
            uint16_t ext = m68k_fetch16(c);
            int dc = ext & 7, du = (ext >> 6) & 7;
            ea_t ea = decode_ea(c, mode, reg, sz, true);
            uint32_t mem = read_ea(c, &ea, sz);
            do_sub(c, mem, mask_sz(c->d[dc], sz), sz, 0, 0, 1);
            if (c->sr & M68K_SR_Z) write_ea(c, &ea, sz, c->d[du]);
            else {
                if (sz == 1) c->d[dc] = (c->d[dc] & ~0xFFU) | mem;
                else if (sz == 2) c->d[dc] = (c->d[dc] & ~0xFFFFU) | mem;
                else c->d[dc] = mem;
            }
            return 1;
        }
        if ((op & 0xF9C0U) == 0x00C0U && ((op >> 9) & 3U) <= 2U) { /* CMP2 / CHK2 */
            int sz = ((op >> 9) & 3) == 0 ? 1 : (((op >> 9) & 3) == 1 ? 2 : 4);
            uint16_t ext = m68k_fetch16(c);
            ea_t ea = decode_ea(c, mode, reg, sz, false);
            uint32_t ulo = mask_sz(read_ea(c, &ea, sz), sz);
            ea.addr += (uint32_t)sz;
            uint32_t uhi = mask_sz(read_ea(c, &ea, sz), sz);
            uint32_t urv = mask_sz((ext & 0x8000U) ? c->a[(ext>>12)&7] : c->d[(ext>>12)&7], sz);
            int32_t lo = sext_sz(ulo, sz), hi = sext_sz(uhi, sz), rv = sext_sz(urv, sz);
            bool in_bounds;
            if (lo <= hi) in_bounds = (rv >= lo && rv <= hi);
            else          in_bounds = (urv >= ulo || urv <= uhi);
            c->sr &= (uint16_t)~(M68K_SR_Z | M68K_SR_C);
            if (urv == ulo || urv == uhi) c->sr |= M68K_SR_Z;
            if (!in_bounds) {
                c->sr |= M68K_SR_C;
                if (ext & 0x0800U) m68060_raise_exception(c, VEC_CHK, c->pc);
            }
            return 1;
        }
        if ((op & 0xFF00U) == 0x0E00U) { /* MOVES */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            int sz = 1 << ((op >> 6) & 3);
            uint16_t ext = m68k_fetch16(c);
            ea_t ea = decode_ea(c, mode, reg, sz, (ext & 0x0800U) != 0);
            int rn = (ext >> 12) & 7;
            if (ext & 0x0800U) {
                uint32_t v = (ext & 0x8000U) ? c->a[rn] : c->d[rn];
                write_ea(c, &ea, sz, v);
            } else {
                uint32_t v = read_ea(c, &ea, sz);
                if (ext & 0x8000U) c->a[rn] = (sz == 2) ? (uint32_t)(int32_t)(int16_t)v : v;
                else if (sz == 1) c->d[rn] = (c->d[rn] & ~0xFFU) | v;
                else if (sz == 2) c->d[rn] = (c->d[rn] & ~0xFFFFU) | v;
                else c->d[rn] = v;
            }
            return 1;
        }
        if ((op & 0x0138U) == 0x0108U) { /* MOVEP */
            int16_t disp = (int16_t)m68k_fetch16(c);
            uint32_t addr = c->a[reg] + (uint32_t)(int32_t)disp;
            int opm = (op >> 6) & 3;
            if (opm == 0) {
                uint32_t v = ((uint32_t)m68k_read8(c, addr) << 8) | m68k_read8(c, addr + 2);
                c->d[rhi] = (c->d[rhi] & ~0xFFFFU) | v;
            } else if (opm == 1) {
                c->d[rhi] = ((uint32_t)m68k_read8(c, addr) << 24) | ((uint32_t)m68k_read8(c, addr + 2) << 16) |
                            ((uint32_t)m68k_read8(c, addr + 4) << 8) | m68k_read8(c, addr + 6);
            } else if (opm == 2) {
                m68k_write8(c, addr, (uint8_t)(c->d[rhi] >> 8));
                m68k_write8(c, addr + 2, (uint8_t)c->d[rhi]);
            } else {
                m68k_write8(c, addr, (uint8_t)(c->d[rhi] >> 24));
                m68k_write8(c, addr + 2, (uint8_t)(c->d[rhi] >> 16));
                m68k_write8(c, addr + 4, (uint8_t)(c->d[rhi] >> 8));
                m68k_write8(c, addr + 6, (uint8_t)c->d[rhi]);
            }
            return 1;
        }
        if ((op & 0x0100U) || ((op & 0xFF00U) == 0x0800U)) { /* BTST/BCHG/BCLR/BSET */
            uint32_t bit = (op & 0x0100U) ? c->d[rhi] : (m68k_fetch16(c) & 0xFFU);
            int bsz = (mode == 0) ? 4 : 1;
            uint32_t bmod = (mode == 0) ? (bit & 31U) : (bit & 7U);
            ea_t ea = decode_ea(c, mode, reg, bsz, true);
            uint32_t v = read_ea(c, &ea, bsz);
            uint32_t bm = 1U << bmod;
            if (v & bm) c->sr &= (uint16_t)~M68K_SR_Z; else c->sr |= M68K_SR_Z;
            int bop = (op >> 6) & 3;
            if (bop == 1) write_ea(c, &ea, bsz, v ^ bm);
            else if (bop == 2) write_ea(c, &ea, bsz, v & ~bm);
            else if (bop == 3) write_ea(c, &ea, bsz, v | bm);
            return 1;
        }
        /* Immediate ops: ORI, ANDI, SUBI, ADDI, EORI, CMPI */
        int sub = (op >> 9) & 7;
        int sz = 1 << ((op >> 6) & 3);
        if (sz == 8) { m68060_raise_exception(c, VEC_ILLEGAL, c->fault_pc); return 1; }
        uint32_t imm = (sz == 4) ? m68k_fetch32(c) : mask_sz(m68k_fetch16(c), sz);
        if (mode == 7 && reg == 4) { /* CCR / SR immediate */
            if (sz == 2 && !(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            uint16_t cur = (sz == 1) ? (c->sr & 0xFFU) : c->sr;
            if (sub == 0) cur |= (uint16_t)imm;
            else if (sub == 1) cur &= (uint16_t)imm;
            else if (sub == 5) cur ^= (uint16_t)imm;
            if (sz == 1) c->sr = (uint16_t)((c->sr & 0xFF00U) | (cur & 0x1FU));
            else m68060_set_sr(c, cur);
            return 1;
        }
        ea_t ea = decode_ea(c, mode, reg, sz, sub != 6);
        uint32_t dst = read_ea(c, &ea, sz);
        uint32_t res = dst;
        switch (sub) {
            case 0: res = dst | imm; set_nz(c, res, sz); break;
            case 1: res = dst & imm; set_nz(c, res, sz); break;
            case 2: res = do_sub(c, dst, imm, sz, 0, 1, 0); break;
            case 3: res = do_add(c, dst, imm, sz, 0, 1); break;
            case 5: res = dst ^ imm; set_nz(c, res, sz); break;
            case 6: do_sub(c, dst, imm, sz, 0, 0, 1); return 1;
            default: m68060_raise_exception(c, VEC_ILLEGAL, c->fault_pc); return 1;
        }
        write_ea(c, &ea, sz, res);
        return 1;
    }

    /* ==================== 0x1, 0x2, 0x3: MOVE / MOVEA ==================== */
    case 0x1: case 0x2: case 0x3: {
        int sz = (group == 1) ? 1 : (group == 3 ? 2 : 4);
        ea_t src = decode_ea(c, mode, reg, sz, false);
        uint32_t v = read_ea(c, &src, sz);
        if (c->faulted) return 1;
        int dmode = (op >> 6) & 7;
        ea_t dst = decode_ea(c, dmode, rhi, sz, true);
        write_ea(c, &dst, sz, v);
        if (dmode != 1 && !c->faulted) set_nz(c, v, sz);
        return 1;
    }

    /* ==================== 0x4: Misc ==================== */
    case 0x4: {
        if ((op & 0xFFC0U) == 0x4E80U) { /* JSR */
            ea_t ea = decode_ea(c, mode, reg, 4, false);
            push32(c, c->pc);
            c->pc = ea.addr;
            return 1;
        }
        if ((op & 0xFFC0U) == 0x4EC0U) { /* JMP */
            ea_t ea = decode_ea(c, mode, reg, 4, false);
            c->pc = ea.addr;
            return 1;
        }
        if ((op & 0xFFC0U) == 0x4840U) { /* SWAP / PEA / BKPT */
            if (mode == 0) {
                c->d[reg] = (c->d[reg] >> 16) | (c->d[reg] << 16);
                set_nz(c, c->d[reg], 4);
                return 1;
            }
            if (mode == 1) { m68060_raise_exception(c, VEC_ILLEGAL, c->fault_pc); return 1; }
            ea_t ea = decode_ea(c, mode, reg, 4, false);
            push32(c, ea.addr);
            return 1;
        }
        if ((op & 0xFFF8U) == 0x4880U || (op & 0xFFF8U) == 0x48C0U || (op & 0xFFF8U) == 0x49C0U) {
            /* EXT.W / EXT.L / EXTB.L (must precede LEA because 0x49C0..0x49C7 match 0x41C0 mask!) */
            if ((op & 0xFFF8U) == 0x4880U) c->d[reg] = (c->d[reg] & ~0xFFFFU) | (uint16_t)(int16_t)(int8_t)c->d[reg];
            else if ((op & 0xFFF8U) == 0x48C0U) c->d[reg] = (uint32_t)(int32_t)(int16_t)c->d[reg];
            else c->d[reg] = (uint32_t)(int32_t)(int8_t)c->d[reg];
            set_nz(c, c->d[reg], ((op & 0xFFF8U) == 0x4880U) ? 2 : 4);
            return 1;
        }
        if ((op & 0xF1C0U) == 0x41C0U && (mode == 2 || mode == 5 || mode == 6 || (mode == 7 && reg <= 3))) { /* LEA */
            ea_t ea = decode_ea(c, mode, reg, 4, false);
            c->a[rhi] = ea.addr;
            return 1;
        }
        if ((op & 0xF1C0U) == 0x4180U || (op & 0xF1C0U) == 0x4100U) { /* CHK.W / CHK.L */
            int sz = (op & 0x0080U) ? 2 : 4;
            ea_t ea = decode_ea(c, mode, reg, sz, false);
            int32_t bound = sext_sz(read_ea(c, &ea, sz), sz);
            int32_t val = sext_sz(c->d[rhi], sz);
            if (val < 0) { c->sr |= M68K_SR_N; m68060_raise_exception(c, VEC_CHK, c->pc); }
            else if (val > bound) { c->sr &= (uint16_t)~M68K_SR_N; m68060_raise_exception(c, VEC_CHK, c->pc); }
            return 1;
        }
        if ((op & 0xFFF8U) == 0x4E50U) { /* LINK.W */
            int16_t disp = (int16_t)m68k_fetch16(c);
            push32(c, c->a[reg]);
            c->a[reg] = c->a[7];
            c->a[7] += (uint32_t)(int32_t)disp;
            return 1;
        }
        if ((op & 0xFFF8U) == 0x4808U) { /* LINK.L */
            int32_t disp = (int32_t)m68k_fetch32(c);
            push32(c, c->a[reg]);
            c->a[reg] = c->a[7];
            c->a[7] += (uint32_t)disp;
            return 1;
        }
        if ((op & 0xFFF8U) == 0x4E58U) { /* UNLK */
            c->a[7] = c->a[reg];
            c->a[reg] = pop32(c);
            return 1;
        }
        if ((op & 0xFFF0U) == 0x4E40U) { /* TRAP #n */
            m68060_raise_exception(c, VEC_TRAP_BASE + (op & 0xF), c->pc);
            return 1;
        }
        if ((op & 0xFFF0U) == 0x4E60U) { /* MOVE USP */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            if (op & 8) c->a[reg] = c->usp;
            else c->usp = c->a[reg];
            return 1;
        }
        if (op == 0x4E70U) { /* RESET */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            if (c->host.on_reset) c->host.on_reset(c->host.ctx);
            return 1;
        }
        if (op == 0x4E71U) return 1; /* NOP */
        if (op == 0x4E72U) { /* STOP #imm */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            uint16_t nsr = m68k_fetch16(c);
            m68060_set_sr(c, nsr);
            c->stopped = true;
            return 1;
        }
        if (op == 0x4E73U) { /* RTE */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            uint16_t nsr = pop16(c);
            uint32_t npc = pop32(c);
            uint16_t fvo = pop16(c);
            int fmt = (fvo >> 12) & 0xF;
            if (fmt == 2) pop32(c);
            else if (fmt == 4) { pop32(c); pop32(c); } /* FA + FSLW */
            else if (fmt == 7) { c->a[7] += 52; }
            m68060_set_sr(c, nsr);
            c->pc = npc;
            return 1;
        }
        if (op == 0x4E74U) { /* RTD #disp */
            int16_t disp = (int16_t)m68k_fetch16(c);
            c->pc = pop32(c);
            c->a[7] += (uint32_t)(int32_t)disp;
            return 1;
        }
        if (op == 0x4E75U) { c->pc = pop32(c); return 1; } /* RTS */
        if (op == 0x4E76U) { if (c->sr & M68K_SR_V) m68060_raise_exception(c, VEC_TRAPV, c->pc); return 1; }
        if (op == 0x4E77U) { /* RTR */
            uint16_t ccr = pop16(c);
            c->sr = (uint16_t)((c->sr & 0xFF00U) | (ccr & 0x1FU));
            c->pc = pop32(c);
            return 1;
        }
        if (op == 0x4E7AU || op == 0x4E7BU) { /* MOVEC */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            uint16_t ext = m68k_fetch16(c);
            int rn = (ext >> 12) & 7;
            uint16_t creg = ext & 0x0FFFU;
            if (op == 0x4E7AU) {
                uint32_t v = 0;
                if (!movec_read(c, creg, &v)) { m68060_raise_exception(c, VEC_ILLEGAL, c->fault_pc); return 1; }
                if (ext & 0x8000U) c->a[rn] = v; else c->d[rn] = v;
            } else {
                uint32_t v = (ext & 0x8000U) ? c->a[rn] : c->d[rn];
                if (!movec_write(c, creg, v)) { m68060_raise_exception(c, VEC_ILLEGAL, c->fault_pc); return 1; }
            }
            return 1;
        }
        if ((op & 0xFFC0U) == 0x4C00U) { /* MULU.L / MULS.L */
            uint16_t ext = m68k_fetch16(c);
            int sz64 = (ext & 0x0400U) != 0;
            int dq = (ext >> 12) & 7, dh = ext & 7;
            ea_t ea = decode_ea(c, mode, reg, 4, false);
            uint32_t src = read_ea(c, &ea, 4);
            c->sr &= (uint16_t)~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
            if (ext & 0x0800U) {
                int64_t p = (int64_t)(int32_t)c->d[dq] * (int64_t)(int32_t)src;
                c->d[dq] = (uint32_t)p;
                if (sz64) c->d[dh] = (uint32_t)((uint64_t)p >> 32);
                else if (p != (int64_t)(int32_t)p) c->sr |= M68K_SR_V;
                if (p == 0) c->sr |= M68K_SR_Z;
                if (p < 0) c->sr |= M68K_SR_N;
            } else {
                uint64_t p = (uint64_t)c->d[dq] * (uint64_t)src;
                c->d[dq] = (uint32_t)p;
                if (sz64) c->d[dh] = (uint32_t)(p >> 32);
                else if (p > 0xFFFFFFFFULL) c->sr |= M68K_SR_V;
                if (p == 0) c->sr |= M68K_SR_Z;
                if ((sz64 ? (p >> 63) : (p >> 31)) & 1) c->sr |= M68K_SR_N;
            }
            return 1;
        }
        if ((op & 0xFFC0U) == 0x4C40U) { /* DIVU.L / DIVS.L / DIVUL.L / DIVSL.L */
            uint16_t ext = m68k_fetch16(c);
            int dq = (ext >> 12) & 7, dr = ext & 7;
            int sz64 = (ext & 0x0400U) != 0;
            ea_t ea = decode_ea(c, mode, reg, 4, false);
            uint32_t div = read_ea(c, &ea, 4);
            if (div == 0) { m68060_raise_exception(c, VEC_DIV_ZERO, c->pc); return 1; }
            c->sr &= (uint16_t)~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
            if (ext & 0x0800U) {
                int64_t num = sz64 ? (((int64_t)(int32_t)c->d[dr] << 32) | c->d[dq]) : (int64_t)(int32_t)c->d[dq];
                int64_t d = (int64_t)(int32_t)div;
                if (num == (-9223372036854775807LL - 1LL) && d == -1) { c->sr |= M68K_SR_V; return 1; }
                int64_t q = num / d, r = num % d;
                if (q < (-2147483647LL - 1LL) || q > 2147483647LL) { c->sr |= M68K_SR_V; return 1; }
                c->d[dr] = (uint32_t)r; c->d[dq] = (uint32_t)q;
                set_nz_keep_c(c, c->d[dq], 4);
            } else {
                uint64_t num = sz64 ? (((uint64_t)c->d[dr] << 32) | c->d[dq]) : (uint64_t)c->d[dq];
                uint64_t q = num / (uint64_t)div, r = num % (uint64_t)div;
                if (q > 0xFFFFFFFFULL) { c->sr |= M68K_SR_V; return 1; }
                c->d[dr] = (uint32_t)r; c->d[dq] = (uint32_t)q;
                set_nz_keep_c(c, c->d[dq], 4);
            }
            return 1;
        }
        if ((op & 0xFB80U) == 0x4880U && mode >= 2) { /* MOVEM */
            int dir = (op >> 10) & 1; /* 0=reg->mem, 1=mem->reg */
            int sz  = (op & 0x0040U) ? 4 : 2;
            uint16_t mask = m68k_fetch16(c);
            if (!dir && mode == 4) {
                uint32_t addr = c->a[reg];
                for (int i = 0; i < 16; i++) {
                    if (mask & (1U << i)) {
                        int rn = 15 - i;
                        uint32_t v = (rn >= 8) ? c->a[rn - 8] : c->d[rn];
                        addr -= (uint32_t)sz;
                        if (sz == 2) m68k_write16(c, addr, (uint16_t)v);
                        else m68k_write32(c, addr, v);
                    }
                }
                c->a[reg] = addr;
            } else if (dir && mode == 3) {
                uint32_t addr = c->a[reg];
                for (int i = 0; i < 16; i++) {
                    if (mask & (1U << i)) {
                        uint32_t v = (sz == 2) ? (uint32_t)(int32_t)(int16_t)m68k_read16(c, addr) : m68k_read32(c, addr);
                        addr += (uint32_t)sz;
                        if (i >= 8) c->a[i - 8] = v; else c->d[i] = v;
                    }
                }
                c->a[reg] = addr;
            } else {
                ea_t ea = decode_ea(c, mode, reg, sz, !dir);
                uint32_t addr = ea.addr;
                for (int i = 0; i < 16; i++) {
                    if (mask & (1U << i)) {
                        if (!dir) {
                            uint32_t v = (i >= 8) ? c->a[i - 8] : c->d[i];
                            if (sz == 2) m68k_write16(c, addr, (uint16_t)v);
                            else m68k_write32(c, addr, v);
                        } else {
                            uint32_t v = (sz == 2) ? (uint32_t)(int32_t)(int16_t)m68k_read16(c, addr) : m68k_read32(c, addr);
                            if (i >= 8) c->a[i - 8] = v; else c->d[i] = v;
                        }
                        addr += (uint32_t)sz;
                    }
                }
            }
            return 1;
        }
        if ((op & 0xFFC0U) == 0x40C0U) { /* MOVE from SR */
            uint16_t val = c->sr;
            if (!(c->sr & M68K_SR_S)) {
                if (c->cpu_profile == 0U) {
                    val = c->sr; /* Authentic 68000 allows user MOVE SR,<ea> */
                } else if (c->compat_flags & CPUCTL_COMPAT_MOVESR) {
                    val = (uint16_t)(c->sr & 0x001FU); /* Compat patch: behave like MOVE CCR */
                } else {
                    m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc);
                    return 1;
                }
            }
            ea_t ea = decode_ea(c, mode, reg, 2, true);
            write_ea(c, &ea, 2, val); return 1;
        }
        if ((op & 0xFFC0U) == 0x42C0U) { /* MOVE from CCR */
            ea_t ea = decode_ea(c, mode, reg, 2, true);
            write_ea(c, &ea, 2, c->sr & 0x1FU); return 1;
        }
        if ((op & 0xFFC0U) == 0x44C0U) { /* MOVE to CCR */
            ea_t ea = decode_ea(c, mode, reg, 2, false);
            c->sr = (uint16_t)((c->sr & 0xFF00U) | (read_ea(c, &ea, 2) & 0x1FU)); return 1;
        }
        if ((op & 0xFFC0U) == 0x46C0U) { /* MOVE to SR */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            ea_t ea = decode_ea(c, mode, reg, 2, false);
            m68060_set_sr(c, (uint16_t)read_ea(c, &ea, 2)); return 1;
        }
        if ((op & 0xFFC0U) == 0x4AC0U) { /* TAS / ILLEGAL */
            if (op == 0x4AFCU) { m68060_raise_exception(c, VEC_ILLEGAL, c->fault_pc); return 1; }
            ea_t ea = decode_ea(c, mode, reg, 1, true);
            uint32_t v = read_ea(c, &ea, 1);
            set_nz(c, v, 1);
            write_ea(c, &ea, 1, v | 0x80U);
            return 1;
        }
        if ((op & 0xFF00U) == 0x4000U || (op & 0xFF00U) == 0x4200U ||
            (op & 0xFF00U) == 0x4400U || (op & 0xFF00U) == 0x4600U ||
            (op & 0xFF00U) == 0x4A00U || (op & 0xFFC0U) == 0x4800U) {
            /* NEGX, CLR, NEG, NOT, TST, NBCD */
            int sz = 1 << ((op >> 6) & 3);
            if ((op & 0xFFC0U) == 0x4800U) { /* NBCD */
                ea_t ea = decode_ea(c, mode, reg, 1, true);
                write_ea(c, &ea, 1, do_sbcd(c, 0, read_ea(c, &ea, 1)));
                return 1;
            }
            ea_t ea = decode_ea(c, mode, reg, sz, (op & 0xFF00U) != 0x4A00U);
            uint32_t v = read_ea(c, &ea, sz);
            uint32_t sub = (op >> 8) & 0xFU;
            if (sub == 0x0) write_ea(c, &ea, sz, do_subx(c, 0, v, sz));
            else if (sub == 0x2) { write_ea(c, &ea, sz, 0); set_nz(c, 0, sz); }
            else if (sub == 0x4) write_ea(c, &ea, sz, do_sub(c, 0, v, sz, 0, 1, 0));
            else if (sub == 0x6) { v = mask_sz(~v, sz); write_ea(c, &ea, sz, v); set_nz(c, v, sz); }
            else if (sub == 0xA) set_nz(c, v, sz);
            return 1;
        }
        m68060_raise_exception(c, VEC_ILLEGAL, c->fault_pc);
        return 1;
    }

    /* ==================== 0x5: ADDQ/SUBQ/Scc/DBcc/TRAPcc ==================== */
    case 0x5: {
        if ((op & 0x00C0U) == 0x00C0U) {
            int cc = (op >> 8) & 0xF;
            if (mode == 1) { /* DBcc */
                int16_t disp = (int16_t)m68k_fetch16(c);
                if (!test_cc(c, cc)) {
                    uint16_t cnt = (uint16_t)(c->d[reg] & 0xFFFFU);
                    cnt = (uint16_t)(cnt - 1);
                    c->d[reg] = (c->d[reg] & 0xFFFF0000U) | cnt;
                    if (cnt != 0xFFFFU) c->pc = c->fault_pc + 2 + (uint32_t)(int32_t)disp;
                }
                return 1;
            }
            if (mode == 7 && reg >= 2) { /* TRAPcc */
                if (reg == 2) m68k_fetch16(c);
                else if (reg == 3) m68k_fetch32(c);
                if (test_cc(c, cc)) m68060_raise_exception(c, VEC_TRAPV, c->pc);
                return 1;
            }
            ea_t ea = decode_ea(c, mode, reg, 1, true);
            write_ea(c, &ea, 1, test_cc(c, cc) ? 0xFFU : 0x00U);
            return 1;
        }
        uint32_t q = (uint32_t)rhi;
        if (q == 0) q = 8;
        int sz = 1 << ((op >> 6) & 3);
        int is_sub = (op & 0x0100U) != 0;
        ea_t ea = decode_ea(c, mode, reg, sz, true);
        if (mode == 1) { /* ADDQ/SUBQ to An: no flags, full 32-bit */
            c->a[reg] = is_sub ? (c->a[reg] - q) : (c->a[reg] + q);
            return 1;
        }
        uint32_t dst = read_ea(c, &ea, sz);
        uint32_t res = is_sub ? do_sub(c, dst, q, sz, 0, 1, 0) : do_add(c, dst, q, sz, 0, 1);
        write_ea(c, &ea, sz, res);
        return 1;
    }

    /* ==================== 0x6: Bcc / BRA / BSR ==================== */
    case 0x6: {
        int cc = (op >> 8) & 0xF;
        int32_t disp = (int8_t)(op & 0xFFU);
        uint32_t base = c->pc;
        if (disp == 0) disp = (int16_t)m68k_fetch16(c);
        else if (disp == -1) disp = (int32_t)m68k_fetch32(c);
        if (cc == 1) { /* BSR */
            push32(c, c->pc);
            c->pc = base + (uint32_t)disp;
        } else if (test_cc(c, cc)) {
            c->pc = base + (uint32_t)disp;
        }
        return 1;
    }

    /* ==================== 0x7: MOVEQ ==================== */
    case 0x7: {
        uint32_t v = (uint32_t)(int32_t)(int8_t)(op & 0xFFU);
        c->d[rhi] = v;
        set_nz(c, v, 4);
        return 1;
    }

    /* ==================== 0x8: OR / DIVU / DIVS / SBCD ==================== */
    case 0x8: {
        int opm = (op >> 6) & 7;
        if (opm == 3 || opm == 7) { /* DIVU.W / DIVS.W */
            ea_t ea = decode_ea(c, mode, reg, 2, false);
            uint32_t d = read_ea(c, &ea, 2);
            if (d == 0) { m68060_raise_exception(c, VEC_DIV_ZERO, c->pc); return 1; }
            c->sr &= (uint16_t)~(M68K_SR_N | M68K_SR_Z | M68K_SR_V | M68K_SR_C);
            if (opm == 7) {
                int32_t num = (int32_t)c->d[rhi], den = (int16_t)d;
                if (num == (-2147483647 - 1) && den == -1) { c->sr |= M68K_SR_V; return 1; }
                int32_t q = num / den, r = num % den;
                if (q < -32768 || q > 32767) { c->sr |= M68K_SR_V; return 1; }
                c->d[rhi] = ((uint32_t)(uint16_t)r << 16) | (uint16_t)q;
                set_nz_keep_c(c, (uint16_t)q, 2);
            } else {
                uint32_t q = c->d[rhi] / d, r = c->d[rhi] % d;
                if (q > 0xFFFFU) { c->sr |= M68K_SR_V; return 1; }
                c->d[rhi] = (r << 16) | q;
                set_nz_keep_c(c, q, 2);
            }
            return 1;
        }
        if ((op & 0x01F0U) == 0x0100U) { /* SBCD */
            if (op & 8) {
                c->a[reg] -= (reg == 7) ? 2U : 1U;
                c->a[rhi] -= (rhi == 7) ? 2U : 1U;
                uint32_t s = m68k_read8(c, c->a[reg]), d = m68k_read8(c, c->a[rhi]);
                m68k_write8(c, c->a[rhi], (uint8_t)do_sbcd(c, d, s));
            } else {
                c->d[rhi] = (c->d[rhi] & ~0xFFU) | do_sbcd(c, c->d[rhi] & 0xFFU, c->d[reg] & 0xFFU);
            }
            return 1;
        }
        if ((op & 0x01F0U) == 0x0140U) { /* PACK */
            uint16_t adj = m68k_fetch16(c);
            uint16_t src;
            if (op & 8) {
                c->a[reg] -= 2U;
                src = m68k_read16(c, c->a[reg]);
                uint16_t v = (uint16_t)(src + adj);
                uint8_t dst = (uint8_t)(((v >> 4) & 0xF0U) | (v & 0x0FU));
                c->a[rhi] -= (rhi == 7) ? 2U : 1U;
                m68k_write8(c, c->a[rhi], dst);
            } else {
                src = (uint16_t)(c->d[reg] & 0xFFFFU);
                uint16_t v = (uint16_t)(src + adj);
                uint8_t dst = (uint8_t)(((v >> 4) & 0xF0U) | (v & 0x0FU));
                c->d[rhi] = (c->d[rhi] & ~0xFFU) | dst;
            }
            return 1;
        }
        if ((op & 0x01F0U) == 0x0180U) { /* UNPK */
            uint16_t adj = m68k_fetch16(c);
            uint8_t b;
            if (op & 8) {
                c->a[reg] -= (reg == 7) ? 2U : 1U;
                b = m68k_read8(c, c->a[reg]);
                uint16_t v = (uint16_t)((((uint16_t)(b & 0xF0U) << 4) | (b & 0x0FU)) + adj);
                c->a[rhi] -= 2U;
                m68k_write16(c, c->a[rhi], v);
            } else {
                b = (uint8_t)(c->d[reg] & 0xFFU);
                uint16_t v = (uint16_t)((((uint16_t)(b & 0xF0U) << 4) | (b & 0x0FU)) + adj);
                c->d[rhi] = (c->d[rhi] & ~0xFFFFU) | v;
            }
            return 1;
        }
        int sz = 1 << (opm & 3);
        ea_t ea = decode_ea(c, mode, reg, sz, opm >= 4);
        if (opm < 4) {
            uint32_t v = read_ea(c, &ea, sz) | mask_sz(c->d[rhi], sz);
            ea_t dr = {0, rhi, 0, 0}; write_ea(c, &dr, sz, v); set_nz(c, v, sz);
        } else {
            uint32_t v = read_ea(c, &ea, sz) | mask_sz(c->d[rhi], sz);
            write_ea(c, &ea, sz, v); set_nz(c, v, sz);
        }
        return 1;
    }

    /* ==================== 0x9 / 0xD: SUB / SUBA / SUBX / ADD / ADDA / ADDX ==================== */
    case 0x9: case 0xD: {
        int is_add = (group == 0xD);
        int opm = (op >> 6) & 7;
        if (opm == 3 || opm == 7) { /* SUBA / ADDA */
            int sz = (opm == 3) ? 2 : 4;
            ea_t ea = decode_ea(c, mode, reg, sz, false);
            int32_t s = sext_sz(read_ea(c, &ea, sz), sz);
            c->a[rhi] = is_add ? (c->a[rhi] + (uint32_t)s) : (c->a[rhi] - (uint32_t)s);
            return 1;
        }
        if (opm >= 4 && mode <= 1) { /* ADDX / SUBX */
            int sz = 1 << (opm & 3);
            if (mode == 0) {
                uint32_t r = is_add ? do_addx(c, c->d[rhi], c->d[reg], sz) : do_subx(c, c->d[rhi], c->d[reg], sz);
                ea_t dr = {0, rhi, 0, 0}; write_ea(c, &dr, sz, r);
            } else {
                uint32_t step = (uint32_t)((sz == 1 && (reg == 7 || rhi == 7)) ? 2 : sz);
                ea_t src = {2, 0, (c->a[reg] -= step), 0};
                ea_t dst = {2, 0, (c->a[rhi] -= step), 0};
                uint32_t s = read_ea(c, &src, sz), d = read_ea(c, &dst, sz);
                write_ea(c, &dst, sz, is_add ? do_addx(c, d, s, sz) : do_subx(c, d, s, sz));
            }
            return 1;
        }
        int sz = 1 << (opm & 3);
        ea_t ea = decode_ea(c, mode, reg, sz, opm >= 4);
        uint32_t s = read_ea(c, &ea, sz);
        if (opm < 4) {
            uint32_t r = is_add ? do_add(c, c->d[rhi], s, sz, 0, 1) : do_sub(c, c->d[rhi], s, sz, 0, 1, 0);
            ea_t dr = {0, rhi, 0, 0}; write_ea(c, &dr, sz, r);
        } else {
            uint32_t r = is_add ? do_add(c, s, c->d[rhi], sz, 0, 1) : do_sub(c, s, c->d[rhi], sz, 0, 1, 0);
            write_ea(c, &ea, sz, r);
        }
        return 1;
    }

    /* ==================== 0xA: Line-A ==================== */
    case 0xA:
        m68060_raise_exception(c, VEC_LINE_A, c->fault_pc);
        return 1;

    /* ==================== 0xB: CMP / CMPA / CMPM / EOR ==================== */
    case 0xB: {
        int opm = (op >> 6) & 7;
        if (opm == 3 || opm == 7) { /* CMPA */
            int sz = (opm == 3) ? 2 : 4;
            ea_t ea = decode_ea(c, mode, reg, sz, false);
            int32_t s = sext_sz(read_ea(c, &ea, sz), sz);
            do_sub(c, c->a[rhi], (uint32_t)s, 4, 0, 0, 1);
            return 1;
        }
        if (opm >= 4 && mode == 1) { /* CMPM */
            int sz = 1 << (opm & 3);
            uint32_t step = (uint32_t)((sz == 1 && (reg == 7 || rhi == 7)) ? 2 : sz);
            ea_t s = {2, 0, c->a[reg], 0}; c->a[reg] += step;
            ea_t d = {2, 0, c->a[rhi], 0}; c->a[rhi] += step;
            do_sub(c, read_ea(c, &d, sz), read_ea(c, &s, sz), sz, 0, 0, 1);
            return 1;
        }
        int sz = 1 << (opm & 3);
        ea_t ea = decode_ea(c, mode, reg, sz, opm >= 4);
        uint32_t v = read_ea(c, &ea, sz);
        if (opm < 4) do_sub(c, c->d[rhi], v, sz, 0, 0, 1);
        else { v ^= mask_sz(c->d[rhi], sz); write_ea(c, &ea, sz, v); set_nz(c, v, sz); }
        return 1;
    }

    /* ==================== 0xC: AND / MUL.W / ABCD / EXG ==================== */
    case 0xC: {
        int opm = (op >> 6) & 7;
        if (opm == 3 || opm == 7) { /* MULU.W / MULS.W */
            ea_t ea = decode_ea(c, mode, reg, 2, false);
            uint32_t s = read_ea(c, &ea, 2);
            uint32_t r = (opm == 7) ? (uint32_t)((int32_t)(int16_t)c->d[rhi] * (int32_t)(int16_t)s)
                                    : ((c->d[rhi] & 0xFFFFU) * (s & 0xFFFFU));
            c->d[rhi] = r; set_nz(c, r, 4); return 1;
        }
        if ((op & 0x01F0U) == 0x0100U) { /* ABCD */
            if (op & 8) {
                c->a[reg] -= (reg == 7) ? 2U : 1U;
                c->a[rhi] -= (rhi == 7) ? 2U : 1U;
                uint32_t s = m68k_read8(c, c->a[reg]), d = m68k_read8(c, c->a[rhi]);
                m68k_write8(c, c->a[rhi], (uint8_t)do_abcd(c, d, s));
            } else {
                c->d[rhi] = (c->d[rhi] & ~0xFFU) | do_abcd(c, c->d[rhi] & 0xFFU, c->d[reg] & 0xFFU);
            }
            return 1;
        }
        if ((op & 0xF1F8U) == 0xC140U || (op & 0xF1F8U) == 0xC148U || (op & 0xF1F8U) == 0xC188U) { /* EXG */
            int exm = (op >> 3) & 0x1F;
            uint32_t tmp;
            if (exm == 0x08) { tmp = c->d[rhi]; c->d[rhi] = c->d[reg]; c->d[reg] = tmp; }
            else if (exm == 0x09) { tmp = c->a[rhi]; c->a[rhi] = c->a[reg]; c->a[reg] = tmp; }
            else { tmp = c->d[rhi]; c->d[rhi] = c->a[reg]; c->a[reg] = tmp; }
            return 1;
        }
        int sz = 1 << (opm & 3);
        ea_t ea = decode_ea(c, mode, reg, sz, opm >= 4);
        uint32_t v = read_ea(c, &ea, sz) & mask_sz(c->d[rhi], sz);
        if (opm < 4) { ea_t dr = {0, rhi, 0, 0}; write_ea(c, &dr, sz, v); }
        else write_ea(c, &ea, sz, v);
        set_nz(c, v, sz);
        return 1;
    }

    /* ==================== 0xE: Shifts/Rotates & Bitfields ==================== */
    case 0xE: {
        if ((op & 0xF8C0U) == 0xE8C0U) { exec_bitfield(c, op); return 1; }
        int dir_left = (op & 0x0100U) != 0;
        if ((op & 0x00C0U) == 0x00C0U) {
            int kind = (op >> 9) & 3;
            ea_t ea = decode_ea(c, mode, reg, 2, true);
            write_ea(c, &ea, 2, do_shift(c, read_ea(c, &ea, 2), 1, 2, kind, dir_left));
            return 1;
        }
        int sz = 1 << ((op >> 6) & 3);
        int kind = (op >> 3) & 3;
        int cnt = (op & 0x0020U) ? (int)(c->d[rhi] & 63U) : (rhi ? rhi : 8);
        ea_t dr = {0, reg, 0, 0};
        write_ea(c, &dr, sz, do_shift(c, read_ea(c, &dr, sz), cnt, sz, kind, dir_left));
        return 1;
    }

    /* ==================== 0xF: FPU (F2xx), Cache (F4xx), MMU (F5xx), MOVE16 (F6xx), LPSTOP (F800) ==================== */
    case 0xF: {
        uint16_t cpid = (op >> 9) & 7;
        if (cpid == 1) { /* MC68060 FPU */
            if (c->fpu_mode == 0U) { m68060_raise_exception(c, VEC_LINE_F, c->fault_pc); return 1; }
            m68060_exec_fline(c, op);
            return 1;
        }
        if ((op & 0xFF00U) == 0xF400U) { /* CINVL/CINVP/CINVA/CPUSHL/CPUSHP/CPUSHA (F4xx) */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            m68060_jit_flush(c);
            return 1; /* clean software coherence */
        }
        if ((op & 0xFF00U) == 0xF500U) { /* PFLUSH / PFLUSHA / PFLUSHN / PFLUSHAN / PLPA */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            if ((op & 0xFFC0U) == 0xF580U || (op & 0xFFC0U) == 0xF5C0U) { /* PLPA */
                uint32_t pa = 0; uint8_t *hp = NULL; bool mm = false;
                m68060_translate(c, c->a[reg], (op & 0x0040U) == 0, false, false, &pa, &hp, &mm);
                c->a[reg] = pa;
            } else if ((op & 0x0018U) == 0x0018U || (op & 0x0018U) == 0x0010U) {
                m68060_atc_flush_all(c);
                m68060_jit_on_pflush(c);
            } else {
                m68060_atc_flush_page(c, c->a[reg]);
                m68060_jit_on_pflush(c);
            }
            return 1;
        }
        if ((op & 0xFF00U) == 0xF600U) { /* MOVE16 */
            uint32_t sa = 0, da = 0;
            if ((op & 0xFFF8U) == 0xF620U) {
                uint16_t ext = m68k_fetch16(c);
                sa = c->a[reg] & ~15U; da = c->a[(ext >> 12) & 7] & ~15U;
                c->a[reg] += 16; c->a[(ext >> 12) & 7] += 16;
            } else {
                uint32_t abs = m68k_fetch32(c) & ~15U;
                if (op & 0x0010U) { da = c->a[reg] & ~15U; sa = abs; }
                else { sa = c->a[reg] & ~15U; da = abs; }
                if (!(op & 0x0008U)) c->a[reg] += 16;
            }
            for (int i = 0; i < 4; i++) m68k_write32(c, da + (uint32_t)(i * 4), m68k_read32(c, sa + (uint32_t)(i * 4)));
            return 1;
        }
        if (op == 0xF800U) { /* LPSTOP #imm */
            if (!(c->sr & M68K_SR_S)) { m68060_raise_exception(c, VEC_PRIV_VIOL, c->fault_pc); return 1; }
            m68k_fetch16(c); /* 0x01C0 */
            uint16_t nsr = m68k_fetch16(c);
            m68060_set_sr(c, nsr);
            c->stopped = true;
            return 1;
        }
        m68060_raise_exception(c, VEC_LINE_F, c->fault_pc);
        return 1;
    }
    }
    return 1;
}

uint64_t m68060_run(m68060_cpu_t *cpu, uint64_t max_insns) {
    uint64_t n = 0;
    while (n < max_insns && !cpu->halted) {
        if (cpu->jit && cpu->jit_enabled && !cpu->stopped &&
            !(cpu->sr & (M68K_SR_T0 | M68K_SR_T1)) &&
            !(cpu->compat_flags & (CPUCTL_COMPAT_ADDR24 | CPUCTL_COMPAT_SELFMOD)) &&
            !(cpu->mmu_ctl_flags & CPUCTL_MMU_ENFORCER) &&
            (cpu->fpu_mode != 0U) &&
            (cpu->compat_flags & CPUCTL_COMPAT_MOVESR) &&
            (cpu->cpu_profile != 0U)) {
            uint8_t ipl = (uint8_t)((cpu->sr >> 8) & 7U);
            bool irq_ready = cpu->pending_irq && (cpu->pending_irq > ipl || cpu->pending_irq == 7);
            if (!irq_ready) {
                uint64_t ran = m68060_jit_exec_block(cpu, max_insns - n);
                if (ran > 0) {
                    cpu->insns  += ran;
                    cpu->cycles += ran * 2ULL;
                    n += ran;
                    continue;
                }
            }
        }
        if (!m68060_step(cpu)) break;
        if (cpu->jit) m68060_jit_note_interp(cpu);
        n++;
        if (cpu->stopped && !cpu->pending_irq) break;
    }
    return n;
}
