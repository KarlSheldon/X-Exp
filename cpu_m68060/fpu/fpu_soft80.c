#include "m68060.h"

/* Clean-room pure-integer 80-bit IEEE-754 extended float (zero SSE/x87!)
 * Uses uint128 (__uint128_t on GCC/Clang 64-bit; portable fallback for MSVC). */

#ifdef _MSC_VER
#include <intrin.h>
static void mul64x64(uint64_t a, uint64_t b, uint64_t *hi, uint64_t *lo) {
    *lo = _umul128(a, b, hi);
}
#elif defined(__SIZEOF_INT128__)
static void mul64x64(uint64_t a, uint64_t b, uint64_t *hi, uint64_t *lo) {
    __uint128_t p = (__uint128_t)a * (__uint128_t)b;
    *lo = (uint64_t)p;
    *hi = (uint64_t)(p >> 64);
}
#else
static void mul64x64(uint64_t a, uint64_t b, uint64_t *hi, uint64_t *lo) {
    uint64_t a0 = a & 0xFFFFFFFFULL, a1 = a >> 32;
    uint64_t b0 = b & 0xFFFFFFFFULL, b1 = b >> 32;
    uint64_t p00 = a0 * b0;
    uint64_t p01 = a0 * b1;
    uint64_t p10 = a1 * b0;
    uint64_t p11 = a1 * b1;
    uint64_t mid = (p00 >> 32) + (p01 & 0xFFFFFFFFULL) + (p10 & 0xFFFFFFFFULL);
    *lo = (p00 & 0xFFFFFFFFULL) | (mid << 32);
    *hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}
#endif

static int clz64(uint64_t v) {
    if (v == 0) return 64;
    int n = 0;
    if ((v >> 32) == 0) { n += 32; v <<= 32; }
    if ((v >> 48) == 0) { n += 16; v <<= 16; }
    if ((v >> 56) == 0) { n += 8;  v <<= 8; }
    if ((v >> 60) == 0) { n += 4;  v <<= 4; }
    if ((v >> 62) == 0) { n += 2;  v <<= 2; }
    if ((v >> 63) == 0) { n += 1; }
    return n;
}

static inline fp80_t fp80_pack(int sign, int exp, uint64_t mant) {
    fp80_t r = { 0, 0, { 0, 0, 0 } };
    if (mant == 0) {
        r.exp_sign = (uint16_t)(sign ? 0x8000 : 0);
        r.mant = 0;
        return r;
    }
    int shift = clz64(mant);
    mant <<= shift;
    exp -= shift;
    if (exp >= 0x7FFF) {
        r.exp_sign = (uint16_t)((sign ? 0x8000 : 0) | 0x7FFF);
        r.mant = 0x8000000000000000ULL; /* canonical x87 infinity */
        return r;
    }
    if (exp <= 0) {
        r.exp_sign = (uint16_t)(sign ? 0x8000 : 0);
        r.mant = 0;
        return r;
    }
    r.exp_sign = (uint16_t)((sign ? 0x8000 : 0) | (exp & 0x7FFF));
    r.mant = mant;
    return r;
}

static inline fp80_t fp80_zero(int sign) {
    fp80_t r = { .mant = 0, .exp_sign = (uint16_t)(sign ? 0x8000 : 0), .pad = { 0, 0, 0 } };
    return r;
}
static inline fp80_t fp80_inf(int sign) {
    fp80_t r = { .mant = 0x8000000000000000ULL, .exp_sign = (uint16_t)((sign ? 0x8000 : 0) | 0x7FFF), .pad = { 0, 0, 0 } };
    return r;
}
static inline fp80_t fp80_nan(void) {
    fp80_t r = { .mant = 0xC000000000000000ULL, .exp_sign = 0x7FFF, .pad = { 0, 0, 0 } };
    return r;
}

int fp80_is_neg(fp80_t a)  { return (a.exp_sign & 0x8000U) != 0; }
int fp80_is_zero(fp80_t a) { return ((a.exp_sign & 0x7FFFU) == 0) && a.mant == 0; }
int fp80_is_inf(fp80_t a)  { return ((a.exp_sign & 0x7FFFU) == 0x7FFFU) && ((a.mant & 0x7FFFFFFFFFFFFFFFULL) == 0); }
int fp80_is_nan(fp80_t a)  { return ((a.exp_sign & 0x7FFFU) == 0x7FFFU) && ((a.mant & 0x7FFFFFFFFFFFFFFFULL) != 0); }

fp80_t fp80_abs(fp80_t a) { a.exp_sign &= 0x7FFFU; return a; }
fp80_t fp80_neg(fp80_t a) { a.exp_sign ^= 0x8000U; return a; }

fp80_t fp80_from_int32(int32_t v) {
    if (v == 0) return fp80_zero(0);
    int sign = v < 0;
    uint64_t mag = sign ? (uint64_t)(-(int64_t)v) : (uint64_t)v;
    return fp80_pack(sign, 16383 + 63, mag);
}

int32_t fp80_to_int32(fp80_t x, int trunc) {
    if (fp80_is_zero(x) || fp80_is_nan(x)) return 0;
    int sign = fp80_is_neg(x);
    int exp  = (int)(x.exp_sign & 0x7FFFU) - 16383;
    if (exp >= 31) return sign ? (-2147483647 - 1) : 2147483647;
    if (exp < -1) return 0;
    uint64_t r;
    if (exp < 0) {
        r = (!trunc && x.mant >= 0x8000000000000000ULL) ? 1 : 0;
    } else {
        int rshift = 63 - exp;
        r = x.mant >> rshift;
        if (!trunc && rshift > 0) {
            uint64_t rem = x.mant & ((1ULL << rshift) - 1ULL);
            uint64_t half = 1ULL << (rshift - 1);
            if (rem > half || (rem == half && (r & 1))) r++;
        }
    }
    if (r > 0x7FFFFFFFULL && !sign) return 2147483647;
    return sign ? -(int32_t)r : (int32_t)r;
}

fp80_t fp80_from_f32(uint32_t bits) {
    int sign = (int)(bits >> 31);
    int exp  = (int)((bits >> 23) & 0xFF);
    uint32_t frac = bits & 0x7FFFFFU;
    if (exp == 0 && frac == 0) return fp80_zero(sign);
    if (exp == 0xFF) return frac ? fp80_nan() : fp80_inf(sign);
    if (exp == 0) return fp80_pack(sign, 16383 - 126, ((uint64_t)frac) << 41);
    fp80_t r;
    r.exp_sign = (uint16_t)((sign ? 0x8000 : 0) | (exp - 127 + 16383));
    r.mant = 0x8000000000000000ULL | (((uint64_t)frac) << 40);
    return r;
}

uint32_t fp80_to_f32(fp80_t x) {
    uint32_t sign = fp80_is_neg(x) ? 0x80000000U : 0;
    if (fp80_is_zero(x)) return sign;
    if (fp80_is_inf(x))  return sign | 0x7F800000U;
    if (fp80_is_nan(x))  return sign | 0x7FC00000U;
    int exp = (int)(x.exp_sign & 0x7FFFU) - 16383 + 127;
    uint32_t frac = (uint32_t)((x.mant >> 40) & 0x7FFFFFU);
    if (exp >= 0xFF) return sign | 0x7F800000U;
    if (exp <= 0) return sign;
    return sign | ((uint32_t)exp << 23) | frac;
}

fp80_t fp80_from_f64(uint64_t bits) {
    int sign = (int)(bits >> 63);
    int exp  = (int)((bits >> 52) & 0x7FF);
    uint64_t frac = bits & 0x000FFFFFFFFFFFFFULL;
    if (exp == 0 && frac == 0) return fp80_zero(sign);
    if (exp == 0x7FF) return frac ? fp80_nan() : fp80_inf(sign);
    if (exp == 0) return fp80_pack(sign, 16383 - 1022, frac << 12);
    fp80_t r;
    r.exp_sign = (uint16_t)((sign ? 0x8000 : 0) | (exp - 1023 + 16383));
    r.mant = 0x8000000000000000ULL | (frac << 11);
    return r;
}

uint64_t fp80_to_f64(fp80_t x) {
    uint64_t sign = fp80_is_neg(x) ? (1ULL << 63) : 0;
    if (fp80_is_zero(x)) return sign;
    if (fp80_is_inf(x))  return sign | 0x7FF0000000000000ULL;
    if (fp80_is_nan(x))  return sign | 0x7FF8000000000000ULL;
    int exp = (int)(x.exp_sign & 0x7FFFU) - 16383 + 1023;
    uint64_t frac = (x.mant >> 11) & 0x000FFFFFFFFFFFFFULL;
    if (exp >= 0x7FF) return sign | 0x7FF0000000000000ULL;
    if (exp <= 0) return sign;
    return sign | ((uint64_t)exp << 52) | frac;
}

fp80_t fp80_add(fp80_t a, fp80_t b) {
    if (fp80_is_nan(a) || fp80_is_nan(b)) return fp80_nan();
    if (fp80_is_zero(a)) return b;
    if (fp80_is_zero(b)) return a;
    if (fp80_is_inf(a)) {
        if (fp80_is_inf(b) && (fp80_is_neg(a) != fp80_is_neg(b))) return fp80_nan();
        return a;
    }
    if (fp80_is_inf(b)) return b;

    int sa = fp80_is_neg(a), sb = fp80_is_neg(b);
    int ea = (int)(a.exp_sign & 0x7FFFU), eb = (int)(b.exp_sign & 0x7FFFU);
    uint64_t ma = a.mant, mb = b.mant;

    if (ea < eb || (ea == eb && ma < mb)) {
        int ts = sa; sa = sb; sb = ts;
        int te = ea; ea = eb; eb = te;
        uint64_t tm = ma; ma = mb; mb = tm;
    }
    int diff = ea - eb;
    if (diff >= 64) mb = 0;
    else if (diff > 0) mb >>= diff;

    if (sa == sb) {
        uint64_t sum = ma + mb;
        if (sum < ma) { /* carry */
            sum = 0x8000000000000000ULL | (sum >> 1);
            ea++;
        }
        return fp80_pack(sa, ea, sum);
    } else {
        uint64_t d = ma - mb;
        if (d == 0) return fp80_zero(0);
        return fp80_pack(sa, ea, d);
    }
}

fp80_t fp80_sub(fp80_t a, fp80_t b) { return fp80_add(a, fp80_neg(b)); }

fp80_t fp80_mul(fp80_t a, fp80_t b) {
    if (fp80_is_nan(a) || fp80_is_nan(b)) return fp80_nan();
    int sign = fp80_is_neg(a) ^ fp80_is_neg(b);
    if ((fp80_is_inf(a) && fp80_is_zero(b)) || (fp80_is_zero(a) && fp80_is_inf(b))) return fp80_nan();
    if (fp80_is_inf(a) || fp80_is_inf(b)) return fp80_inf(sign);
    if (fp80_is_zero(a) || fp80_is_zero(b)) return fp80_zero(sign);

    uint64_t hi, lo;
    mul64x64(a.mant, b.mant, &hi, &lo);
    int exp = (int)(a.exp_sign & 0x7FFFU) + (int)(b.exp_sign & 0x7FFFU) - 16383 + 1;
    if (hi < 0x8000000000000000ULL) {
        hi = (hi << 1) | (lo >> 63);
        exp--;
    }
    return fp80_pack(sign, exp, hi);
}

fp80_t fp80_div(fp80_t a, fp80_t b) {
    if (fp80_is_nan(a) || fp80_is_nan(b)) return fp80_nan();
    int sign = fp80_is_neg(a) ^ fp80_is_neg(b);
    if (fp80_is_zero(b)) return fp80_is_zero(a) ? fp80_nan() : fp80_inf(sign);
    if (fp80_is_zero(a)) return fp80_zero(sign);
    if (fp80_is_inf(a))  return fp80_is_inf(b) ? fp80_nan() : fp80_inf(sign);
    if (fp80_is_inf(b))  return fp80_zero(sign);

    int exp = (int)(a.exp_sign & 0x7FFFU) - (int)(b.exp_sign & 0x7FFFU) + 16383;
    uint64_t rem = a.mant;
    uint64_t div = b.mant;
    uint64_t q = 0;
    if (rem >= div) { rem -= div; q = 1; }
    for (int i = 0; i < 63; i++) {
        uint64_t carry = rem >> 63;
        rem <<= 1;
        q <<= 1;
        if (carry || rem >= div) {
            rem -= div;
            q |= 1;
        }
    }
    return fp80_pack(sign, exp, q);
}

int fp80_cmp(fp80_t a, fp80_t b) {
    if (fp80_is_nan(a) || fp80_is_nan(b)) return 2;
    if (fp80_is_zero(a) && fp80_is_zero(b)) return 0;
    int sa = fp80_is_neg(a), sb = fp80_is_neg(b);
    if (sa != sb) return sa ? -1 : 1;
    int ea = (int)(a.exp_sign & 0x7FFFU), eb = (int)(b.exp_sign & 0x7FFFU);
    int r = 0;
    if (ea != eb) r = (ea < eb) ? -1 : 1;
    else if (a.mant != b.mant) r = (a.mant < b.mant) ? -1 : 1;
    return sa ? -r : r;
}

/* Well-known 68881/68060 FMOVECR constants */
static const fp80_t FP80_PI     = { .mant = 0xC90FDAA22168C235ULL, .exp_sign = 0x4000, .pad = { 0, 0, 0 } };
static const fp80_t FP80_TWO_PI = { .mant = 0xC90FDAA22168C235ULL, .exp_sign = 0x4001, .pad = { 0, 0, 0 } };
static const fp80_t FP80_LOG10_2= { .mant = 0x9A209A84FBCFF799ULL, .exp_sign = 0x3FFD, .pad = { 0, 0, 0 } };
static const fp80_t FP80_E      = { .mant = 0xADF85458A2BB4A9AULL, .exp_sign = 0x4000, .pad = { 0, 0, 0 } };
static const fp80_t FP80_LOG2_E = { .mant = 0xB8AA3B295C17F0BCULL, .exp_sign = 0x3FFF, .pad = { 0, 0, 0 } };
static const fp80_t FP80_LN2    = { .mant = 0xB17217F7D1CF79ACULL, .exp_sign = 0x3FFE, .pad = { 0, 0, 0 } };
static const fp80_t FP80_LN10   = { .mant = 0x935D8DDDAAA8AC17ULL, .exp_sign = 0x4000, .pad = { 0, 0, 0 } };
static const fp80_t FP80_LOG10_E = { .mant = 0xDE5BD8A937287195ULL, .exp_sign = 0x3FFD, .pad = { 0, 0, 0 } };
static const fp80_t FP80_ONE    = { .mant = 0x8000000000000000ULL, .exp_sign = 0x3FFF, .pad = { 0, 0, 0 } };
static const fp80_t FP80_HALF   = { .mant = 0x8000000000000000ULL, .exp_sign = 0x3FFE, .pad = { 0, 0, 0 } };
static const fp80_t FP80_TEN    = { .mant = 0xA000000000000000ULL, .exp_sign = 0x4002, .pad = { 0, 0, 0 } };

fp80_t fp80_const(int rom_offset) {
    switch (rom_offset) {
        case 0x00: return FP80_PI;
        case 0x0B: return FP80_LOG10_2;
        case 0x0C: return FP80_E;
        case 0x0D: return FP80_LOG2_E;
        case 0x0E: return FP80_LOG10_E;
        case 0x0F: return fp80_zero(0);
        case 0x30: return FP80_LN2;
        case 0x31: return FP80_LN10;
        case 0x32: return FP80_ONE;
        case 0x33: return FP80_TEN; /* 10^1 */
        case 0x34: case 0x35: case 0x36: case 0x37: case 0x38:
        case 0x39: case 0x3A: case 0x3B: case 0x3C: case 0x3D:
        case 0x3E: case 0x3F: {
            fp80_t p = FP80_TEN;
            int sq = rom_offset - 0x33; /* 10^(2^sq) for 0x34..0x3F: 10^2..10^4096 */
            for (int i = 0; i < sq; i++) p = fp80_mul(p, p);
            return p;
        }
        default:   return FP80_ONE;
    }
}

/* Newton-Raphson sqrt + clean-room Taylor/range-reduced 060FPSP transcendentals */
fp80_t fp80_sqrt(fp80_t a) {
    if (fp80_is_nan(a) || (fp80_is_neg(a) && !fp80_is_zero(a))) return fp80_nan();
    if (fp80_is_zero(a) || fp80_is_inf(a)) return a;
    int exp = (int)(a.exp_sign & 0x7FFFU) - 16383;
    fp80_t x = fp80_pack(0, 16383 + (exp / 2), a.mant);
    for (int i = 0; i < 10; i++) {
        x = fp80_mul(FP80_HALF, fp80_add(x, fp80_div(a, x)));
    }
    return x;
}

static fp80_t fp80_reduce_pi(fp80_t a) {
    fp80_t k = fp80_from_int32(fp80_to_int32(fp80_div(a, FP80_TWO_PI), 0));
    return fp80_sub(a, fp80_mul(k, FP80_TWO_PI));
}

fp80_t fp80_sin(fp80_t a) {
    if (fp80_is_nan(a) || fp80_is_inf(a)) return fp80_nan();
    a = fp80_reduce_pi(a);
    fp80_t x2 = fp80_mul(a, a);
    fp80_t term = a, sum = a;
    for (int n = 1; n <= 16; n++) {
        term = fp80_neg(fp80_mul(term, fp80_div(x2, fp80_from_int32((2*n)*(2*n+1)))));
        sum = fp80_add(sum, term);
    }
    return sum;
}

fp80_t fp80_cos(fp80_t a) {
    if (fp80_is_nan(a) || fp80_is_inf(a)) return fp80_nan();
    a = fp80_reduce_pi(a);
    fp80_t x2 = fp80_mul(a, a);
    fp80_t term = FP80_ONE, sum = FP80_ONE;
    for (int n = 1; n <= 16; n++) {
        term = fp80_neg(fp80_mul(term, fp80_div(x2, fp80_from_int32((2*n-1)*(2*n)))));
        sum = fp80_add(sum, term);
    }
    return sum;
}

fp80_t fp80_tan(fp80_t a) { return fp80_div(fp80_sin(a), fp80_cos(a)); }

fp80_t fp80_exp(fp80_t a) {
    if (fp80_is_nan(a)) return fp80_nan();
    int k = fp80_to_int32(fp80_mul(a, FP80_LOG2_E), 0);
    fp80_t r = fp80_sub(a, fp80_mul(fp80_from_int32(k), FP80_LN2));
    fp80_t term = FP80_ONE, sum = FP80_ONE;
    for (int n = 1; n <= 20; n++) {
        term = fp80_mul(term, fp80_div(r, fp80_from_int32(n)));
        sum = fp80_add(sum, term);
    }
    int exp = (int)(sum.exp_sign & 0x7FFFU) + k;
    return fp80_pack(fp80_is_neg(sum), exp, sum.mant);
}

fp80_t fp80_log(fp80_t a) {
    if (fp80_is_nan(a) || fp80_is_neg(a)) return fp80_nan();
    if (fp80_is_zero(a)) return fp80_inf(1);
    int k = (int)(a.exp_sign & 0x7FFFU) - 16383;
    fp80_t m = { .mant = a.mant, .exp_sign = 0x3FFF, .pad = { 0, 0, 0 } }; /* [1, 2) */
    fp80_t y = fp80_div(fp80_sub(m, FP80_ONE), fp80_add(m, FP80_ONE));
    fp80_t y2 = fp80_mul(y, y);
    fp80_t p = y, sum = y;
    for (int n = 1; n <= 16; n++) {
        p = fp80_mul(p, y2);
        sum = fp80_add(sum, fp80_div(p, fp80_from_int32(2 * n + 1)));
    }
    return fp80_add(fp80_mul(fp80_from_int32(2), sum), fp80_mul(fp80_from_int32(k), FP80_LN2));
}

fp80_t fp80_log10(fp80_t a) { return fp80_div(fp80_log(a), FP80_LN10); }

fp80_t fp80_atan(fp80_t a) {
    if (fp80_is_nan(a)) return fp80_nan();
    int neg = fp80_is_neg(a);
    fp80_t x = fp80_abs(a);
    int inv = (fp80_cmp(x, FP80_ONE) > 0);
    if (inv) x = fp80_div(FP80_ONE, x);
    /* Two half-angle reductions: |x| <= tan(pi/16) ~= 0.1989 -> 18-digit accuracy */
    x = fp80_div(x, fp80_add(FP80_ONE, fp80_sqrt(fp80_add(FP80_ONE, fp80_mul(x, x)))));
    x = fp80_div(x, fp80_add(FP80_ONE, fp80_sqrt(fp80_add(FP80_ONE, fp80_mul(x, x)))));
    fp80_t x2 = fp80_mul(x, x);
    fp80_t p = x, sum = x;
    for (int n = 1; n <= 16; n++) {
        p = fp80_neg(fp80_mul(p, x2));
        sum = fp80_add(sum, fp80_div(p, fp80_from_int32(2 * n + 1)));
    }
    sum = fp80_mul(fp80_from_int32(4), sum);
    if (inv) sum = fp80_sub(fp80_mul(FP80_HALF, FP80_PI), sum);
    return neg ? fp80_neg(sum) : sum;
}

fp80_t fp80_scale(fp80_t dst, int32_t s) {
    if (fp80_is_nan(dst) || fp80_is_zero(dst) || fp80_is_inf(dst)) return dst;
    int exp = (int)(dst.exp_sign & 0x7FFFU) + (int)s;
    return fp80_pack(fp80_is_neg(dst), exp, dst.mant);
}

fp80_t fp80_getexp(fp80_t x) {
    if (fp80_is_nan(x) || fp80_is_inf(x)) return fp80_nan();
    if (fp80_is_zero(x)) return fp80_zero(0);
    return fp80_from_int32((int32_t)(x.exp_sign & 0x7FFFU) - 16383);
}

fp80_t fp80_getman(fp80_t x) {
    if (fp80_is_nan(x) || fp80_is_zero(x)) return x;
    if (fp80_is_inf(x)) return fp80_nan();
    fp80_t r = { .mant = x.mant, .exp_sign = (uint16_t)((x.exp_sign & 0x8000U) | 0x3FFFU), .pad = { 0, 0, 0 } };
    return r;
}

fp80_t fp80_fmod(fp80_t dst, fp80_t src) {
    if (fp80_is_nan(dst) || fp80_is_nan(src) || fp80_is_zero(src) || fp80_is_inf(dst)) return fp80_nan();
    if (fp80_is_zero(dst) || fp80_is_inf(src)) return dst;
    int neg = fp80_is_neg(dst);
    fp80_t a = fp80_abs(dst), b = fp80_abs(src);
    if (fp80_cmp(a, b) < 0) return dst;
    /* Reduce large exponent gaps safely before int32 quotient step */
    while ((int)(a.exp_sign & 0x7FFFU) - (int)(b.exp_sign & 0x7FFFU) > 28) {
        int shift = (int)(a.exp_sign & 0x7FFFU) - (int)(b.exp_sign & 0x7FFFU) - 1;
        fp80_t bs = fp80_scale(b, shift);
        if (fp80_cmp(a, bs) >= 0) a = fp80_sub(a, bs);
        else a = fp80_sub(a, fp80_scale(b, shift - 1));
    }
    fp80_t q = fp80_from_int32(fp80_to_int32(fp80_div(a, b), 1));
    fp80_t r = fp80_sub(a, fp80_mul(q, b));
    if (fp80_is_neg(r)) r = fp80_add(r, b);
    else if (fp80_cmp(r, b) >= 0) r = fp80_sub(r, b);
    return neg ? fp80_neg(r) : r;
}

fp80_t fp80_frem(fp80_t dst, fp80_t src) {
    if (fp80_is_nan(dst) || fp80_is_nan(src) || fp80_is_zero(src) || fp80_is_inf(dst)) return fp80_nan();
    if (fp80_is_zero(dst) || fp80_is_inf(src)) return dst;
    fp80_t r = fp80_fmod(dst, src);
    fp80_t half_b = fp80_scale(fp80_abs(src), -1);
    if (fp80_cmp(fp80_abs(r), half_b) > 0) {
        if (fp80_is_neg(r)) r = fp80_add(r, fp80_abs(src));
        else r = fp80_sub(r, fp80_abs(src));
    }
    return r;
}

