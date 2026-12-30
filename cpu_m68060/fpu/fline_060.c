#include "m68060.h"

/* Clean-room MC68060 FPU F-Line (0xF2xx) Instruction Decoder */
static uint32_t fp_mem_ea(m68060_cpu_t *c, int mode, int reg, int bsz) {
    switch (mode) {
        case 2: return c->a[reg];
        case 3: { uint32_t a = c->a[reg]; c->a[reg] += (uint32_t)bsz; return a; }
        case 4: c->a[reg] -= (uint32_t)bsz; return c->a[reg];
        case 5: return c->a[reg] + (uint32_t)(int32_t)(int16_t)m68k_fetch16(c);
        case 6: return m68060_ea_index(c, c->a[reg], false, 0);
        case 7:
            if (reg == 0) return (uint32_t)(int32_t)(int16_t)m68k_fetch16(c);
            if (reg == 1) return m68k_fetch32(c);
            if (reg == 2) { uint32_t p = c->pc; return p + (uint32_t)(int32_t)(int16_t)m68k_fetch16(c); }
            if (reg == 3) { uint32_t p = c->pc; return m68060_ea_index(c, 0, true, p); }
            break;
    }
    return 0;
}

static fp80_t read_fp_src(m68060_cpu_t *c, int mode, int reg, int fmt) {
    /* fmt: 0=L, 1=S, 2=X, 3=P, 4=W, 5=D, 6=B */
    if (mode == 0) {
        if (fmt == 0) return fp80_from_int32((int32_t)c->d[reg]);
        if (fmt == 1) return fp80_from_f32(c->d[reg]);
        if (fmt == 4) return fp80_from_int32((int32_t)(int16_t)c->d[reg]);
        if (fmt == 6) return fp80_from_int32((int32_t)(int8_t)c->d[reg]);
    }
    if (mode == 7 && reg == 4) {
        if (fmt == 0 || fmt == 1) {
            uint32_t v = m68k_fetch32(c);
            return (fmt == 0) ? fp80_from_int32((int32_t)v) : fp80_from_f32(v);
        }
        if (fmt == 4) return fp80_from_int32((int32_t)(int16_t)m68k_fetch16(c));
        if (fmt == 6) return fp80_from_int32((int32_t)(int8_t)m68k_fetch16(c));
        if (fmt == 5) {
            uint32_t hi = m68k_fetch32(c), lo = m68k_fetch32(c);
            return fp80_from_f64(((uint64_t)hi << 32) | lo);
        }
        if (fmt == 2) {
            fp80_t x;
            x.exp_sign = (uint16_t)(m68k_fetch32(c) >> 16);
            uint32_t hi = m68k_fetch32(c), lo = m68k_fetch32(c);
            x.mant = ((uint64_t)hi << 32) | lo;
            return x;
        }
    }
    int bsz = (fmt == 0 || fmt == 1) ? 4 : (fmt == 4 ? 2 : (fmt == 6 ? 1 : (fmt == 5 ? 8 : 12)));
    uint32_t addr = fp_mem_ea(c, mode, reg, bsz);
    if (fmt == 0) return fp80_from_int32((int32_t)m68k_read32(c, addr));
    if (fmt == 1) return fp80_from_f32(m68k_read32(c, addr));
    if (fmt == 4) return fp80_from_int32((int32_t)(int16_t)m68k_read16(c, addr));
    if (fmt == 6) return fp80_from_int32((int32_t)(int8_t)m68k_read8(c, addr));
    if (fmt == 5) {
        uint32_t hi = m68k_read32(c, addr), lo = m68k_read32(c, addr + 4);
        return fp80_from_f64(((uint64_t)hi << 32) | lo);
    }
    fp80_t x;
    x.exp_sign = m68k_read16(c, addr);
    uint32_t hi = m68k_read32(c, addr + 4), lo = m68k_read32(c, addr + 8);
    x.mant = ((uint64_t)hi << 32) | lo;
    return x;
}

static void write_fp_dst(m68060_cpu_t *c, int mode, int reg, int fmt, fp80_t v) {
    if (mode == 0) {
        if (fmt == 0) c->d[reg] = (uint32_t)fp80_to_int32(v, 0);
        else if (fmt == 1) c->d[reg] = fp80_to_f32(v);
        else if (fmt == 4) c->d[reg] = (c->d[reg] & ~0xFFFFU) | ((uint16_t)fp80_to_int32(v, 0));
        else if (fmt == 6) c->d[reg] = (c->d[reg] & ~0xFFU) | ((uint8_t)fp80_to_int32(v, 0));
        return;
    }
    int bsz = (fmt == 0 || fmt == 1) ? 4 : (fmt == 4 ? 2 : (fmt == 6 ? 1 : (fmt == 5 ? 8 : 12)));
    uint32_t addr = fp_mem_ea(c, mode, reg, bsz);

    if (fmt == 0) m68k_write32(c, addr, (uint32_t)fp80_to_int32(v, 0));
    else if (fmt == 1) m68k_write32(c, addr, fp80_to_f32(v));
    else if (fmt == 4) m68k_write16(c, addr, (uint16_t)fp80_to_int32(v, 0));
    else if (fmt == 6) m68k_write8(c, addr, (uint8_t)fp80_to_int32(v, 0));
    else if (fmt == 5) {
        uint64_t b = fp80_to_f64(v);
        m68k_write32(c, addr, (uint32_t)(b >> 32));
        m68k_write32(c, addr + 4, (uint32_t)b);
    } else {
        m68k_write16(c, addr, v.exp_sign);
        m68k_write16(c, addr + 2, 0);
        m68k_write32(c, addr + 4, (uint32_t)(v.mant >> 32));
        m68k_write32(c, addr + 8, (uint32_t)v.mant);
    }
}

static void fp_set_cc(m68060_cpu_t *c, fp80_t v) {
    c->fpsr &= ~0x0F000000U;
    if (fp80_is_nan(v)) c->fpsr |= (1U << 24);
    else {
        if (fp80_is_neg(v) && !fp80_is_zero(v)) c->fpsr |= (1U << 27);
        if (fp80_is_zero(v)) c->fpsr |= (1U << 26);
        if (fp80_is_inf(v)) c->fpsr |= (1U << 25);
    }
}

static bool fp_test_cc(const m68060_cpu_t *c, int cond) {
    int n = (c->fpsr >> 27) & 1;
    int z = (c->fpsr >> 26) & 1;
    int nan = (c->fpsr >> 24) & 1;
    switch (cond & 0xF) {
        case 0: return false;
        case 1: return z && !nan;         /* EQ */
        case 2: return !nan && !n && !z;  /* OGT */
        case 3: return !nan && (!n || z); /* OGE */
        case 4: return !nan && n && !z;   /* OLT */
        case 5: return !nan && (n || z);  /* OLE */
        case 6: return !nan && !z;        /* OGL */
        case 7: return !nan;              /* OR */
        case 8: return nan;               /* UN */
        case 9: return nan || z;          /* UEQ */
        case 10: return nan || (!n && !z);
        case 11: return nan || !n || z;
        case 12: return nan || n;
        case 13: return nan || n || z;
        case 14: return !z;               /* NE */
        case 15: return true;             /* T */
    }
    return false;
}

static fp80_t fp80_round_int_exact(fp80_t x, int trunc, uint32_t fpcr) {
    if (fp80_is_nan(x) || fp80_is_inf(x) || fp80_is_zero(x)) return x;
    int sign = fp80_is_neg(x);
    int exp = (int)(x.exp_sign & 0x7FFFU) - 16383;
    if (exp >= 63) return x; /* all 64 mantissa bits are already integer */
    int rnd = trunc ? 1 : (int)((fpcr >> 4) & 3U); /* 0=RN,1=RZ,2=RM,3=RP */
    if (exp < 0) {
        int up = 0;
        if (rnd == 0) up = (exp == -1 && (x.mant & 0x7FFFFFFFFFFFFFFFULL) != 0);
        else if (rnd == 2) up = sign;
        else if (rnd == 3) up = !sign;
        if (!up) { fp80_t z = { 0ULL, (uint16_t)(sign ? 0x8000U : 0U), { 0, 0, 0 } }; return z; }
        fp80_t one = fp80_const(0x32);
        return sign ? fp80_neg(one) : one;
    }
    int frac_bits = 63 - exp;
    uint64_t mask = (frac_bits >= 64) ? ~0ULL : ((1ULL << frac_bits) - 1ULL);
    uint64_t frac = x.mant & mask;
    uint64_t m = x.mant & ~mask;
    if (frac != 0) {
        int inc = 0;
        if (rnd == 0) {
            uint64_t half_b = 1ULL << (frac_bits - 1);
            uint64_t lsb = 1ULL << frac_bits;
            if (frac > half_b || (frac == half_b && (m & lsb))) inc = 1;
        } else if (rnd == 2) inc = sign;
        else if (rnd == 3) inc = !sign;
        if (inc) {
            uint64_t step = 1ULL << frac_bits;
            if (m + step < m) {
                m = 0x8000000000000000ULL;
                exp++;
            } else {
                m += step;
            }
        }
    }
    fp80_t out;
    out.mant = m;
    out.exp_sign = (uint16_t)((sign ? 0x8000U : 0U) | (uint16_t)(exp + 16383));
    out.pad[0] = out.pad[1] = out.pad[2] = 0;
    return out;
}

static void apply_prec_round(int fop, fp80_t *res) {
    if (fop == 0x24 || fop == 0x27 || fop == 0x40 || fop == 0x41 ||
        fop == 0x58 || fop == 0x5A || fop == 0x60 || fop == 0x62 ||
        fop == 0x63 || fop == 0x68) {
        *res = fp80_from_f32(fp80_to_f32(*res));
    } else if (fop == 0x44 || fop == 0x45 || fop == 0x5C || fop == 0x5E ||
               fop == 0x64 || fop == 0x66 || fop == 0x67 || fop == 0x6C) {
        *res = fp80_from_f64(fp80_to_f64(*res));
    }
}

void m68060_exec_fline(m68060_cpu_t *c, uint16_t op) {
    int sub  = (op >> 6) & 7;
    int mode = (op >> 3) & 7;
    int reg  = op & 7;
    c->fpiar = c->fault_pc;

    if (sub == 2 || sub == 3) { /* FBcc.W / FBcc.L */
        uint32_t base = c->pc;
        int32_t disp = (sub == 2) ? (int16_t)m68k_fetch16(c) : (int32_t)m68k_fetch32(c);
        if (fp_test_cc(c, op & 0x3F)) c->pc = base + (uint32_t)disp;
        return;
    }
    if (sub == 4) { /* FSAVE */
        uint32_t addr = (mode == 4) ? (c->a[reg] -= 4) : fp_mem_ea(c, mode, reg, 4);
        m68k_write32(c, addr, 0x00000000U); /* NULL frame (4 bytes) */
        return;
    }
    if (sub == 5) { /* FRESTORE */
        uint32_t addr = (mode == 2 || mode == 3) ? c->a[reg] : fp_mem_ea(c, mode, reg, 4);
        uint32_t hdr = m68k_read32(c, addr);
        uint32_t sz = 4U;
        if (hdr == 0U) {
            c->fpcr = 0;
            c->fpsr = 0;
            c->fpiar = 0;
            sz = 4U;
        } else if (((hdr >> 8) & 0xFFU) == 0x60U || ((hdr >> 8) & 0xFFU) == 0xE0U) {
            sz = 12U; /* MC68060 IDLE/EXCP state frame */
        } else {
            sz = 4U + ((hdr >> 16) & 0xFFU); /* MC68881/68882/68040 state frame */
        }
        if (mode == 3) c->a[reg] += sz;
        return;
    }
    if (sub == 1) { /* FScc / FDBcc / FTRAPcc */
        uint16_t cond = m68k_fetch16(c) & 0x3F;
        if (mode == 7 && (reg == 2 || reg == 3 || reg == 4)) {
            if (reg == 2) (void)m68k_fetch16(c);
            else if (reg == 3) (void)m68k_fetch32(c);
            if (fp_test_cc(c, cond)) m68060_raise_exception(c, VEC_TRAPV, c->fault_pc);
            return;
        }
        if (mode == 1) {
            int16_t disp = (int16_t)m68k_fetch16(c);
            if (!fp_test_cc(c, cond)) {
                uint16_t cnt = (uint16_t)(c->d[reg] - 1);
                c->d[reg] = (c->d[reg] & ~0xFFFFU) | cnt;
                if (cnt != 0xFFFFU) c->pc = c->fault_pc + 4 + (uint32_t)(int32_t)disp;
            }
        } else if (mode == 0) {
            c->d[reg] = (c->d[reg] & ~0xFFU) | (fp_test_cc(c, cond) ? 0xFFU : 0x00U);
        } else {
            uint32_t addr = fp_mem_ea(c, mode, reg, 1);
            m68k_write8(c, addr, fp_test_cc(c, cond) ? 0xFFU : 0x00U);
        }
        return;
    }
    if (sub != 0) { m68060_raise_exception(c, VEC_LINE_F, c->fault_pc); return; }

    uint16_t cmd = m68k_fetch16(c);
    int ctype = (cmd >> 13) & 7;
    int dst = (cmd >> 7) & 7;
    int fop = cmd & 0x7F;

    if (ctype == 3) { /* FMOVE FPn -> <ea> */
        write_fp_dst(c, mode, reg, (cmd >> 10) & 7, c->fp[dst]);
        return;
    }
    if (ctype == 4 || ctype == 5) { /* FMOVE / FMOVEM.L FPCR/FPSR/FPIAR */
        uint32_t sel = (cmd >> 10) & 7U;
        int cnt = ((sel >> 2) & 1U) + ((sel >> 1) & 1U) + (sel & 1U);
        if (cnt <= 1) {
            uint32_t val = 0;
            if (ctype == 4) {
                if (mode == 0) val = c->d[reg];
                else if (mode == 1) val = c->a[reg];
                else if (mode == 7 && reg == 4) val = m68k_fetch32(c);
                else val = m68k_read32(c, fp_mem_ea(c, mode, reg, 4));
                if (sel & 4) c->fpcr = val;
                if (sel & 2) c->fpsr = val;
                if (sel & 1) c->fpiar = val;
            } else {
                if (sel & 4) val = c->fpcr;
                else if (sel & 2) val = c->fpsr;
                else val = c->fpiar;
                if (mode == 0) c->d[reg] = val;
                else if (mode == 1) c->a[reg] = val;
                else m68k_write32(c, fp_mem_ea(c, mode, reg, 4), val);
            }
        } else if (ctype == 4) { /* mem -> multiple control regs (ascending: FPCR, FPSR, FPIAR) */
            uint32_t a = (mode == 3) ? c->a[reg] : fp_mem_ea(c, mode, reg, 4);
            if (sel & 4) { c->fpcr  = m68k_read32(c, a); a += 4; }
            if (sel & 2) { c->fpsr  = m68k_read32(c, a); a += 4; }
            if (sel & 1) { c->fpiar = m68k_read32(c, a); a += 4; }
            if (mode == 3) c->a[reg] = a;
        } else { /* multiple control regs -> mem */
            if (mode == 4) {
                if (sel & 1) { c->a[reg] -= 4; m68k_write32(c, c->a[reg], c->fpiar); }
                if (sel & 2) { c->a[reg] -= 4; m68k_write32(c, c->a[reg], c->fpsr); }
                if (sel & 4) { c->a[reg] -= 4; m68k_write32(c, c->a[reg], c->fpcr); }
            } else {
                uint32_t a = fp_mem_ea(c, mode, reg, 4);
                if (sel & 4) { m68k_write32(c, a, c->fpcr);  a += 4; }
                if (sel & 2) { m68k_write32(c, a, c->fpsr);  a += 4; }
                if (sel & 1) { m68k_write32(c, a, c->fpiar); a += 4; }
            }
        }
        return;
    }
    if (ctype == 6 || ctype == 7) { /* FMOVEM FPx (static or dynamic register list, all memory EAs) */
        int mode_bits = (cmd >> 11) & 3;
        bool predec = (mode_bits == 0 || mode_bits == 1);
        uint8_t list = (mode_bits & 1) ? (uint8_t)(c->d[(cmd >> 4) & 7] & 0xFFU)
                                       : (uint8_t)(cmd & 0xFFU);
        if (ctype == 7) { /* reg -> mem */
            if (mode == 4) {
                for (int i = 7; i >= 0; i--) {
                    if (list & (1U << i)) {
                        int fp_i = predec ? i : (7 - i);
                        c->a[reg] -= 12;
                        m68k_write16(c, c->a[reg], c->fp[fp_i].exp_sign);
                        m68k_write16(c, c->a[reg] + 2, 0);
                        m68k_write32(c, c->a[reg] + 4, (uint32_t)(c->fp[fp_i].mant >> 32));
                        m68k_write32(c, c->a[reg] + 8, (uint32_t)c->fp[fp_i].mant);
                    }
                }
            } else {
                uint32_t a = fp_mem_ea(c, mode, reg, 12);
                for (int i = 0; i < 8; i++) {
                    if (list & (0x80U >> i)) {
                        m68k_write16(c, a, c->fp[i].exp_sign);
                        m68k_write16(c, a + 2, 0);
                        m68k_write32(c, a + 4, (uint32_t)(c->fp[i].mant >> 32));
                        m68k_write32(c, a + 8, (uint32_t)c->fp[i].mant);
                        a += 12;
                    }
                }
            }
        } else { /* mem -> reg */
            uint32_t a = (mode == 3) ? c->a[reg] : fp_mem_ea(c, mode, reg, 12);
            for (int i = 0; i < 8; i++) {
                if (list & (0x80U >> i)) {
                    uint16_t es = m68k_read16(c, a);
                    uint32_t hi = m68k_read32(c, a + 4), lo = m68k_read32(c, a + 8);
                    if (c->faulted) return;
                    c->fp[i].exp_sign = es;
                    c->fp[i].mant = ((uint64_t)hi << 32) | lo;
                    a += 12;
                }
            }
            if (mode == 3) c->a[reg] = a;
        }
        return;
    }

    /* Arithmetic & 060FPSP Transcendentals */
    fp80_t src;
    if (ctype == 0) {
        src = c->fp[(cmd >> 10) & 7];
    } else if (ctype == 2 && ((cmd >> 10) & 7) == 7) { /* FMOVECR */
        src = fp80_const(cmd & 0x7F);
        c->fp[dst] = src;
        fp_set_cc(c, src);
        return;
    } else {
        src = read_fp_src(c, mode, reg, (cmd >> 10) & 7);
        if (c->faulted) return;
    }

    fp80_t one = fp80_const(0x32);
    fp80_t half = fp80_scale(one, -1);
    fp80_t res = src;
    switch (fop) {
        case 0x00: case 0x40: case 0x44: res = src; break; /* FMOVE */
        case 0x01: res = fp80_round_int_exact(src, 0, c->fpcr); break; /* FINT */
        case 0x02: { /* FSINH */
            fp80_t ep = fp80_exp(src), em = fp80_exp(fp80_neg(src));
            res = fp80_mul(half, fp80_sub(ep, em));
            break;
        }
        case 0x03: res = fp80_round_int_exact(src, 1, c->fpcr); break; /* FINTRZ */
        case 0x04: case 0x41: case 0x45: res = fp80_sqrt(src); break;
        case 0x06: res = fp80_log(fp80_add(one, src)); break; /* FLOGNP1 */
        case 0x08: res = fp80_sub(fp80_exp(src), one); break; /* FETOXM1 */
        case 0x09: { /* FTANH */
            fp80_t ep = fp80_exp(src), em = fp80_exp(fp80_neg(src));
            res = fp80_div(fp80_sub(ep, em), fp80_add(ep, em));
            break;
        }
        case 0x0A: res = fp80_atan(src); break;
        case 0x0C: { /* FASIN */
            fp80_t d = fp80_sub(one, fp80_mul(src, src));
            if (fp80_is_zero(d)) res = fp80_scale(fp80_const(0x00), -1), res = fp80_is_neg(src) ? fp80_neg(res) : res;
            else res = fp80_atan(fp80_div(src, fp80_sqrt(d)));
            break;
        }
        case 0x0D: /* FATANH */
            res = fp80_mul(half, fp80_log(fp80_div(fp80_add(one, src), fp80_sub(one, src))));
            break;
        case 0x0E: res = fp80_sin(src); break;
        case 0x0F: res = fp80_tan(src); break;
        case 0x10: res = fp80_exp(src); break;
        case 0x11: res = fp80_exp(fp80_mul(src, fp80_const(0x30))); break; /* FTWOTOX */
        case 0x12: res = fp80_exp(fp80_mul(src, fp80_const(0x31))); break; /* FTENTOX */
        case 0x14: res = fp80_log(src); break;
        case 0x15: res = fp80_log10(src); break;
        case 0x16: res = fp80_div(fp80_log(src), fp80_const(0x30)); break; /* FLOG2 */
        case 0x18: case 0x58: case 0x5C: res = fp80_abs(src); break;
        case 0x19: { /* FCOSH */
            fp80_t ep = fp80_exp(src), em = fp80_exp(fp80_neg(src));
            res = fp80_mul(half, fp80_add(ep, em));
            break;
        }
        case 0x1A: case 0x5A: case 0x5E: res = fp80_neg(src); break;
        case 0x1C: { /* FACOS */
            fp80_t d = fp80_sub(one, fp80_mul(src, src));
            fp80_t asn = fp80_is_zero(d) ? (fp80_is_neg(src) ? fp80_neg(fp80_scale(fp80_const(0x00), -1))
                                                             : fp80_scale(fp80_const(0x00), -1))
                                         : fp80_atan(fp80_div(src, fp80_sqrt(d)));
            res = fp80_sub(fp80_scale(fp80_const(0x00), -1), asn);
            break;
        }
        case 0x1D: res = fp80_cos(src); break;
        case 0x1E: res = fp80_getexp(src); break;
        case 0x1F: res = fp80_getman(src); break;
        case 0x20: case 0x60: case 0x64: case 0x24: res = fp80_div(c->fp[dst], src); break; /* FDIV / FSGLDIV */
        case 0x21: res = fp80_fmod(c->fp[dst], src); break;
        case 0x22: case 0x62: case 0x66: res = fp80_add(c->fp[dst], src); break;
        case 0x23: case 0x63: case 0x67: case 0x27: res = fp80_mul(c->fp[dst], src); break; /* FMUL / FSGLMUL */
        case 0x25: res = fp80_frem(c->fp[dst], src); break;
        case 0x26: res = fp80_scale(c->fp[dst], fp80_to_int32(src, 1)); break;
        case 0x28: case 0x68: case 0x6C: res = fp80_sub(c->fp[dst], src); break;
        case 0x30: case 0x31: case 0x32: case 0x33:
        case 0x34: case 0x35: case 0x36: case 0x37: /* FSINCOS */
            c->fp[fop & 7] = fp80_cos(src);
            res = fp80_sin(src);
            break;
        case 0x38: { /* FCMP */
            int cmp = fp80_cmp(c->fp[dst], src);
            c->fpsr &= ~0x0F000000U;
            if (cmp == 2) c->fpsr |= (1U << 24);
            else if (cmp == 0) c->fpsr |= (1U << 26);
            else if (cmp < 0) c->fpsr |= (1U << 27);
            return;
        }
        case 0x3A: fp_set_cc(c, src); return; /* FTST */
        default: res = src; break;
    }
    apply_prec_round(fop, &res);
    c->fp[dst] = res;
    fp_set_cc(c, res);
}

