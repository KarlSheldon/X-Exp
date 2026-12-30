/* Clean-room AmigaOS 3.1/3.2 Math Libraries (all 6 libraries, freestanding, MSVC C11 clean):
 *   1. mathffp.library           (12 LVOs, Motorola FFP 32-bit format)
 *   2. mathtrans.library         (17 LVOs, Motorola FFP transcendentals)
 *   3. mathieeesingbas.library   (12 LVOs, IEEE-754 binary32 in D0/D1)
 *   4. mathieeesingtrans.library (17 LVOs, IEEE-754 binary32 transcendentals)
 *   5. mathieeedoubbas.library   (12 LVOs, IEEE-754 binary64 in D0:D1 / D2:D3)
 *   6. mathieeedoubtrans.library (17 LVOs, IEEE-754 binary64 transcendentals)
 *
 * IMPORTANT m68k ABI RULE:
 *   All exported functions take/return uint32_t / int32_t / uint64_t — NEVER float/double —
 *   so m68k-linux-gnu-gcc passes/returns strictly in D0/D1/D2/D3 instead of FP0!
 */
#include <stdint.h>
#include "exec/types.h"

/* ---------------- Bit-level IEEE-754 helpers ---------------- */
static uint32_t f32_to_bits(float f) {
    union { float f; uint32_t u; } v;
    v.f = f;
    return v.u;
}
static float bits_to_f32(uint32_t u) {
    union { float f; uint32_t u; } v;
    v.u = u;
    return v.f;
}
static uint64_t f64_to_bits(double d) {
    union { double d; uint64_t u; } v;
    v.d = d;
    return v.u;
}
static double bits_to_f64(uint64_t u) {
    union { double d; uint64_t u; } v;
    v.u = u;
    return v.d;
}

/* ---------------- Motorola Fast Floating Point (FFP) ----------------
 * Bit 31..8: 24-bit normalized mantissa (bit 31 is implied-present MSB = 1 for nonzero)
 * Bit 7:     sign (0 = positive, 1 = negative)
 * Bit 6..0:  exponent in excess-64, value = (mantissa / 2^24) * 2^(exp - 64)
 * Zero:      0x00000000
 */
static float ffp_to_f32(uint32_t ffp) {
    if (ffp == 0 || (ffp & 0xFFFFFF00U) == 0) return 0.0f;
    uint32_t mant = (ffp >> 8) & 0x00FFFFFFU;
    uint32_t sign = (ffp >> 7) & 1U;
    int32_t  exp  = (int32_t)(ffp & 0x7FU) - 64;
    /* Normalize mant so bit 23 is 1 */
    while (mant && !(mant & 0x00800000U)) { mant <<= 1; exp--; }
    /* value = mant * 2^(exp - 24); IEEE single = (1 + frac/2^23) * 2^(e - 127) */
    int32_t ieee_e = (exp - 1) + 127;
    if (ieee_e <= 0) return 0.0f;
    if (ieee_e >= 255) return sign ? bits_to_f32(0xFF800000U) : bits_to_f32(0x7F800000U);
    uint32_t bits = (sign << 31) | ((uint32_t)ieee_e << 23) | (mant & 0x007FFFFFU);
    return bits_to_f32(bits);
}

static uint32_t f32_to_ffp(float x) {
    uint32_t b = f32_to_bits(x);
    uint32_t sign = (b >> 31) & 1U;
    int32_t  ieee_e = (int32_t)((b >> 23) & 0xFFU);
    uint32_t frac = b & 0x007FFFFFU;
    if (ieee_e == 0) return 0; /* zero / denorm */
    if (ieee_e == 255) {
        return 0xFFFFFF00U | (sign << 7) | 0x7FU;
    }
    int32_t exp = (ieee_e - 127) + 1 + 64;
    if (exp <= 0) return 0;
    if (exp > 127) return 0xFFFFFF00U | (sign << 7) | 0x7FU;
    uint32_t mant = 0x00800000U | frac;
    return (mant << 8) | (sign << 7) | ((uint32_t)exp & 0x7FU);
}

/* ---------------- Self-contained IEEE-754 double transcendentals ---------------- */
#define M_PI_D     3.14159265358979323846
#define M_HALFPI_D 1.57079632679489661923
#define M_LN2_D    0.69314718055994530942
#define M_LN10_D   2.30258509299404568402
#define M_TWOPI_D  6.28318530717958647692

static double md_abs(double x) { return x < 0.0 ? -x : x; }
static int    md_isnan(double x) { uint64_t u = f64_to_bits(x); return ((u >> 52) & 0x7FFU) == 0x7FFU && (u & 0x000FFFFFFFFFFFFFULL) != 0; }
static int    md_isinf(double x) { uint64_t u = f64_to_bits(x); return ((u >> 52) & 0x7FFU) == 0x7FFU && (u & 0x000FFFFFFFFFFFFFULL) == 0; }
static double md_nan(void) { return bits_to_f64(0x7FF8000000000000ULL); }
static double md_inf(int neg) { return bits_to_f64(neg ? 0xFFF0000000000000ULL : 0x7FF0000000000000ULL); }

static double md_floor(double x) {
    if (md_isnan(x) || md_isinf(x) || md_abs(x) >= 4503599627370496.0) return x;
    int64_t i = (int64_t)x;
    double d = (double)i;
    return (d > x) ? (d - 1.0) : d;
}

static double md_ceil(double x) {
    if (md_isnan(x) || md_isinf(x) || md_abs(x) >= 4503599627370496.0) return x;
    int64_t i = (int64_t)x;
    double d = (double)i;
    return (d < x) ? (d + 1.0) : d;
}

static double md_ldexp_i(double x, int e) {
    if (x == 0.0 || md_isnan(x) || md_isinf(x)) return x;
    while (e > 512) { x *= 1.3407807929942597e154; e -= 512; }
    while (e < -512) { x *= 7.458340731200207e-155; e += 512; }
    uint64_t u = f64_to_bits(x);
    int64_t exp = (int64_t)((u >> 52) & 0x7FFU) + e;
    if (exp <= 0) return 0.0;
    if (exp >= 2047) return md_inf((u >> 63) != 0);
    u = (u & 0x800FFFFFFFFFFFFFULL) | ((uint64_t)exp << 52);
    return bits_to_f64(u);
}

static double md_sqrt(double x) {
    if (md_isnan(x) || x < 0.0) return md_nan();
    if (x == 0.0 || md_isinf(x)) return x;
    uint64_t u = f64_to_bits(x);
    int e = (int)((u >> 52) & 0x7FFU) - 1023;
    int shift = 0;
    if (e < -1000) { x = md_ldexp_i(x, 102); shift = -51; }
    u = f64_to_bits(x);
    /* Initial guess by halving exponent */
    uint64_t gbits = ((u - 0x3FF0000000000000ULL) >> 1) + 0x3FF0000000000000ULL;
    double g = bits_to_f64(gbits);
    if (g <= 0.0) g = 1.0;
    for (int i = 0; i < 6; i++) g = 0.5 * (g + x / g);
    return shift ? md_ldexp_i(g, shift) : g;
}

static double md_reduce_pi(double x, int *quad) {
    double k_d = md_floor(x / M_HALFPI_D + 0.5);
    int64_t k = (int64_t)k_d;
    *quad = (int)(k & 3);
    /* Cody-Waite reduction for good accuracy */
    return (x - k_d * 1.57079632673412561417) - k_d * 6.07710050650619224932e-11;
}

static double md_sin_poly(double x) {
    double x2 = x * x;
    double t = x;
    double s = x;
    for (int n = 1; n <= 10; n++) {
        t *= -x2 / (double)((2 * n) * (2 * n + 1));
        s += t;
    }
    return s;
}

static double md_cos_poly(double x) {
    double x2 = x * x;
    double t = 1.0;
    double s = 1.0;
    for (int n = 1; n <= 10; n++) {
        t *= -x2 / (double)((2 * n - 1) * (2 * n));
        s += t;
    }
    return s;
}

static double md_sin(double x) {
    if (md_isnan(x) || md_isinf(x)) return md_nan();
    int q = 0;
    double r = md_reduce_pi(x, &q);
    switch (q) {
        case 0: return md_sin_poly(r);
        case 1: return md_cos_poly(r);
        case 2: return -md_sin_poly(r);
        default: return -md_cos_poly(r);
    }
}

static double md_cos(double x) {
    if (md_isnan(x) || md_isinf(x)) return md_nan();
    int q = 0;
    double r = md_reduce_pi(x, &q);
    switch (q) {
        case 0: return md_cos_poly(r);
        case 1: return -md_sin_poly(r);
        case 2: return -md_cos_poly(r);
        default: return md_sin_poly(r);
    }
}

static double md_tan(double x) {
    double c = md_cos(x);
    if (c == 0.0) return md_inf(0);
    return md_sin(x) / c;
}

static double md_exp(double x) {
    if (md_isnan(x)) return x;
    if (x > 709.0) return md_inf(0);
    if (x < -745.0) return 0.0;
    double k_d = md_floor(x / M_LN2_D + 0.5);
    int k = (int)k_d;
    double r = x - k_d * M_LN2_D;
    double t = 1.0, s = 1.0;
    for (int n = 1; n <= 16; n++) {
        t *= r / (double)n;
        s += t;
    }
    return md_ldexp_i(s, k);
}

static double md_log(double x) {
    if (md_isnan(x) || x < 0.0) return md_nan();
    if (x == 0.0) return md_inf(1);
    if (md_isinf(x)) return x;
    uint64_t u = f64_to_bits(x);
    int e = (int)((u >> 52) & 0x7FFU) - 1023;
    if (e < -1000) { x = md_ldexp_i(x, 60); u = f64_to_bits(x); e = (int)((u >> 52) & 0x7FFU) - 1023 - 60; }
    else { e = (int)((u >> 52) & 0x7FFU) - 1023; }
    double m = bits_to_f64((u & 0x800FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL);
    if (m > 1.4142135623730951) { m *= 0.5; e++; }
    /* atanh series: ln(m) = 2 * (y + y^3/3 + y^5/5 + ...) where y = (m-1)/(m+1) */
    double y = (m - 1.0) / (m + 1.0);
    double y2 = y * y;
    double t = y, s = y;
    for (int n = 1; n <= 16; n++) {
        t *= y2;
        s += t / (double)(2 * n + 1);
    }
    return 2.0 * s + (double)e * M_LN2_D;
}

static double md_log10(double x) { return md_log(x) / M_LN10_D; }

static double md_pow(double a, double b) {
    if (b == 0.0) return 1.0;
    if (a == 1.0) return 1.0;
    if (a == 0.0) return (b > 0.0) ? 0.0 : md_inf(0);
    double bi = md_floor(b);
    if (b == bi && md_abs(bi) <= 1024.0) {
        int n = (int)bi;
        int neg_exp = (n < 0);
        unsigned int e = (unsigned int)(neg_exp ? -n : n);
        double res = 1.0, base = a;
        while (e > 0) {
            if (e & 1U) res *= base;
            e >>= 1;
            if (e > 0) base *= base;
        }
        return neg_exp ? (1.0 / res) : res;
    }
    if (a < 0.0) {
        if (b != bi) return md_nan();
        int64_t n = (int64_t)bi;
        double r = md_exp(b * md_log(-a));
        return (n & 1) ? -r : r;
    }
    return md_exp(b * md_log(a));
}

static double md_atan_small(double x) {
    double x2 = x * x;
    double t = x, s = x;
    for (int n = 1; n <= 20; n++) {
        t *= -x2;
        s += t / (double)(2 * n + 1);
    }
    return s;
}

static double md_atan(double x) {
    if (md_isnan(x)) return x;
    int neg = 0;
    if (x < 0.0) { neg = 1; x = -x; }
    if (md_isinf(x)) return neg ? -M_HALFPI_D : M_HALFPI_D;
    double r;
    if (x > 2.4142135623730950) {
        r = M_HALFPI_D - md_atan_small(1.0 / x);
    } else if (x > 0.4142135623730950) {
        r = (M_HALFPI_D * 0.5) + md_atan_small((x - 1.0) / (x + 1.0));
    } else {
        r = md_atan_small(x);
    }
    return neg ? -r : r;
}

static double md_asin(double x) {
    if (md_isnan(x) || md_abs(x) > 1.0) return md_nan();
    if (x == 1.0) return M_HALFPI_D;
    if (x == -1.0) return -M_HALFPI_D;
    return md_atan(x / md_sqrt(1.0 - x * x));
}

static double md_acos(double x) {
    if (md_isnan(x) || md_abs(x) > 1.0) return md_nan();
    return M_HALFPI_D - md_asin(x);
}

static double md_sinh(double x) {
    double ex = md_exp(x);
    double em = md_exp(-x);
    return 0.5 * (ex - em);
}
static double md_cosh(double x) {
    double ex = md_exp(x);
    double em = md_exp(-x);
    return 0.5 * (ex + em);
}
static double md_tanh(double x) {
    if (x > 20.0) return 1.0;
    if (x < -20.0) return -1.0;
    double e2 = md_exp(2.0 * x);
    return (e2 - 1.0) / (e2 + 1.0);
}

/* ==================== 1. mathffp.library (LVOs -30..-96) ==================== */
LONG     ffp_SPFix(uint32_t a)             { return (LONG)ffp_to_f32(a); }
uint32_t ffp_SPFlt(LONG a)                 { return f32_to_ffp((float)a); }
LONG     ffp_SPCmp(uint32_t a, uint32_t b) { float fa = ffp_to_f32(a), fb = ffp_to_f32(b); return (fa < fb) ? -1 : (fa > fb ? 1 : 0); }
LONG     ffp_SPTst(uint32_t a)             { float fa = ffp_to_f32(a); return (fa < 0.0f) ? -1 : (fa > 0.0f ? 1 : 0); }
uint32_t ffp_SPAbs(uint32_t a)             { float fa = ffp_to_f32(a); return f32_to_ffp(fa < 0.0f ? -fa : fa); }
uint32_t ffp_SPNeg(uint32_t a)             { return f32_to_ffp(-ffp_to_f32(a)); }
uint32_t ffp_SPAdd(uint32_t a, uint32_t b) { return f32_to_ffp(ffp_to_f32(a) + ffp_to_f32(b)); }
uint32_t ffp_SPSub(uint32_t fnum1, uint32_t fnum2) { return f32_to_ffp(ffp_to_f32(fnum2) - ffp_to_f32(fnum1)); } /* NDK: D0 - D1 */
uint32_t ffp_SPMul(uint32_t a, uint32_t b) { return f32_to_ffp(ffp_to_f32(a) * ffp_to_f32(b)); }
uint32_t ffp_SPDiv(uint32_t fnum1, uint32_t fnum2) { float d = ffp_to_f32(fnum1); return (d == 0.0f) ? 0 : f32_to_ffp(ffp_to_f32(fnum2) / d); } /* NDK: D0 / D1 */
uint32_t ffp_SPFloor(uint32_t a)           { return f32_to_ffp((float)md_floor((double)ffp_to_f32(a))); }
uint32_t ffp_SPCeil(uint32_t a)            { return f32_to_ffp((float)md_ceil((double)ffp_to_f32(a))); }

/* ==================== 2. mathtrans.library (LVOs -30..-126) ==================== */
uint32_t mt_SPAtan(uint32_t a)                    { return f32_to_ffp((float)md_atan(ffp_to_f32(a))); }
uint32_t mt_SPSin(uint32_t a)                     { return f32_to_ffp((float)md_sin(ffp_to_f32(a))); }
uint32_t mt_SPCos(uint32_t a)                     { return f32_to_ffp((float)md_cos(ffp_to_f32(a))); }
uint32_t mt_SPTan(uint32_t a)                     { return f32_to_ffp((float)md_tan(ffp_to_f32(a))); }
uint32_t mt_SPSincos(uint32_t *cos_p, uint32_t a) { double d = ffp_to_f32(a); if (cos_p) *cos_p = f32_to_ffp((float)md_cos(d)); return f32_to_ffp((float)md_sin(d)); }
uint32_t mt_SPSinh(uint32_t a)                    { return f32_to_ffp((float)md_sinh(ffp_to_f32(a))); }
uint32_t mt_SPCosh(uint32_t a)                    { return f32_to_ffp((float)md_cosh(ffp_to_f32(a))); }
uint32_t mt_SPTanh(uint32_t a)                    { return f32_to_ffp((float)md_tanh(ffp_to_f32(a))); }
uint32_t mt_SPExp(uint32_t a)                     { return f32_to_ffp((float)md_exp(ffp_to_f32(a))); }
uint32_t mt_SPLog(uint32_t a)                     { return f32_to_ffp((float)md_log(ffp_to_f32(a))); }
uint32_t mt_SPPow(uint32_t b, uint32_t a)         { return f32_to_ffp((float)md_pow(ffp_to_f32(a), ffp_to_f32(b))); } /* NDK: pow(D1=exp, D0=base) */
uint32_t mt_SPSqrt(uint32_t a)                    { return f32_to_ffp((float)md_sqrt(ffp_to_f32(a))); }
uint32_t mt_SPTieee(uint32_t a)                   { return f32_to_bits(ffp_to_f32(a)); }
uint32_t mt_SPFieee(uint32_t a)                   { return f32_to_ffp(bits_to_f32(a)); }
uint32_t mt_SPAsin(uint32_t a)                    { return f32_to_ffp((float)md_asin(ffp_to_f32(a))); }
uint32_t mt_SPAcos(uint32_t a)                    { return f32_to_ffp((float)md_acos(ffp_to_f32(a))); }
uint32_t mt_SPLog10(uint32_t a)                   { return f32_to_ffp((float)md_log10(ffp_to_f32(a))); }

/* ==================== 3. mathieeesingbas.library (LVOs -30..-96) ==================== */
LONG     isb_IEEESPFix(uint32_t a)             { return (LONG)bits_to_f32(a); }
uint32_t isb_IEEESPFlt(LONG a)                 { return f32_to_bits((float)a); }
LONG     isb_IEEESPCmp(uint32_t a, uint32_t b) { float fa = bits_to_f32(a), fb = bits_to_f32(b); return (fa < fb) ? -1 : (fa > fb ? 1 : 0); }
LONG     isb_IEEESPTst(uint32_t a)             { float fa = bits_to_f32(a); return (fa < 0.0f) ? -1 : (fa > 0.0f ? 1 : 0); }
uint32_t isb_IEEESPAbs(uint32_t a)             { return a & 0x7FFFFFFFU; }
uint32_t isb_IEEESPNeg(uint32_t a)             { return a ^ 0x80000000U; }
uint32_t isb_IEEESPAdd(uint32_t a, uint32_t b) { return f32_to_bits(bits_to_f32(a) + bits_to_f32(b)); }
uint32_t isb_IEEESPSub(uint32_t a, uint32_t b) { return f32_to_bits(bits_to_f32(a) - bits_to_f32(b)); }
uint32_t isb_IEEESPMul(uint32_t a, uint32_t b) { return f32_to_bits(bits_to_f32(a) * bits_to_f32(b)); }
uint32_t isb_IEEESPDiv(uint32_t a, uint32_t b) { return f32_to_bits(bits_to_f32(a) / bits_to_f32(b)); }
uint32_t isb_IEEESPFloor(uint32_t a)           { return f32_to_bits((float)md_floor(bits_to_f32(a))); }
uint32_t isb_IEEESPCeil(uint32_t a)            { return f32_to_bits((float)md_ceil(bits_to_f32(a))); }

/* ==================== 4. mathieeesingtrans.library (LVOs -30..-126) ==================== */
uint32_t ist_IEEESPAtan(uint32_t a)                    { return f32_to_bits((float)md_atan(bits_to_f32(a))); }
uint32_t ist_IEEESPSin(uint32_t a)                     { return f32_to_bits((float)md_sin(bits_to_f32(a))); }
uint32_t ist_IEEESPCos(uint32_t a)                     { return f32_to_bits((float)md_cos(bits_to_f32(a))); }
uint32_t ist_IEEESPTan(uint32_t a)                     { return f32_to_bits((float)md_tan(bits_to_f32(a))); }
uint32_t ist_IEEESPSincos(uint32_t *cos_p, uint32_t a) { double d = bits_to_f32(a); if (cos_p) *cos_p = f32_to_bits((float)md_cos(d)); return f32_to_bits((float)md_sin(d)); }
uint32_t ist_IEEESPSinh(uint32_t a)                    { return f32_to_bits((float)md_sinh(bits_to_f32(a))); }
uint32_t ist_IEEESPCosh(uint32_t a)                    { return f32_to_bits((float)md_cosh(bits_to_f32(a))); }
uint32_t ist_IEEESPTanh(uint32_t a)                    { return f32_to_bits((float)md_tanh(bits_to_f32(a))); }
uint32_t ist_IEEESPExp(uint32_t a)                     { return f32_to_bits((float)md_exp(bits_to_f32(a))); }
uint32_t ist_IEEESPLog(uint32_t a)                     { return f32_to_bits((float)md_log(bits_to_f32(a))); }
uint32_t ist_IEEESPPow(uint32_t b, uint32_t a)         { return f32_to_bits((float)md_pow(bits_to_f32(a), bits_to_f32(b))); } /* NDK: pow(D1=exp, D0=base) */
uint32_t ist_IEEESPSqrt(uint32_t a)                    { return f32_to_bits((float)md_sqrt(bits_to_f32(a))); }
uint32_t ist_IEEESPTieee(uint32_t a)                   { return a; }
uint32_t ist_IEEESPFieee(uint32_t a)                   { return a; }
uint32_t ist_IEEESPAsin(uint32_t a)                    { return f32_to_bits((float)md_asin(bits_to_f32(a))); }
uint32_t ist_IEEESPAcos(uint32_t a)                    { return f32_to_bits((float)md_acos(bits_to_f32(a))); }
uint32_t ist_IEEESPLog10(uint32_t a)                   { return f32_to_bits((float)md_log10(bits_to_f32(a))); }

/* ==================== 5. mathieeedoubbas.library (LVOs -30..-96, D0:D1 / D2:D3) ==================== */
static uint64_t pack64(uint32_t hi, uint32_t lo) { return ((uint64_t)hi << 32) | lo; }

LONG     idb_IEEEDPFix(uint32_t hi, uint32_t lo)                               { return (LONG)bits_to_f64(pack64(hi, lo)); }
uint64_t idb_IEEEDPFlt(LONG a)                                                 { return f64_to_bits((double)a); }
LONG     idb_IEEEDPCmp(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl)     { double da = bits_to_f64(pack64(ah, al)), db = bits_to_f64(pack64(bh, bl)); return (da < db) ? -1 : (da > db ? 1 : 0); }
LONG     idb_IEEEDPTst(uint32_t hi, uint32_t lo)                               { double da = bits_to_f64(pack64(hi, lo)); return (da < 0.0) ? -1 : (da > 0.0 ? 1 : 0); }
uint64_t idb_IEEEDPAbs(uint32_t hi, uint32_t lo)                               { return pack64(hi & 0x7FFFFFFFU, lo); }
uint64_t idb_IEEEDPNeg(uint32_t hi, uint32_t lo)                               { return pack64(hi ^ 0x80000000U, lo); }
uint64_t idb_IEEEDPAdd(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl)     { return f64_to_bits(bits_to_f64(pack64(ah, al)) + bits_to_f64(pack64(bh, bl))); }
uint64_t idb_IEEEDPSub(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl)     { return f64_to_bits(bits_to_f64(pack64(ah, al)) - bits_to_f64(pack64(bh, bl))); }
uint64_t idb_IEEEDPMul(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl)     { return f64_to_bits(bits_to_f64(pack64(ah, al)) * bits_to_f64(pack64(bh, bl))); }
uint64_t idb_IEEEDPDiv(uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl)     { return f64_to_bits(bits_to_f64(pack64(ah, al)) / bits_to_f64(pack64(bh, bl))); }
uint64_t idb_IEEEDPFloor(uint32_t hi, uint32_t lo)                             { return f64_to_bits(md_floor(bits_to_f64(pack64(hi, lo)))); }
uint64_t idb_IEEEDPCeil(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_ceil(bits_to_f64(pack64(hi, lo)))); }

/* ==================== 6. mathieeedoubtrans.library (LVOs -30..-126, D0:D1 / D2:D3) ==================== */
uint64_t idt_IEEEDPAtan(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_atan(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPSin(uint32_t hi, uint32_t lo)                               { return f64_to_bits(md_sin(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPCos(uint32_t hi, uint32_t lo)                               { return f64_to_bits(md_cos(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPTan(uint32_t hi, uint32_t lo)                               { return f64_to_bits(md_tan(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPSincos(uint64_t *cos_p, uint32_t hi, uint32_t lo)           { double d = bits_to_f64(pack64(hi, lo)); if (cos_p) *cos_p = f64_to_bits(md_cos(d)); return f64_to_bits(md_sin(d)); }
uint64_t idt_IEEEDPSinh(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_sinh(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPCosh(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_cosh(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPTanh(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_tanh(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPExp(uint32_t hi, uint32_t lo)                               { return f64_to_bits(md_exp(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPLog(uint32_t hi, uint32_t lo)                               { return f64_to_bits(md_log(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPPow(uint32_t eh, uint32_t el, uint32_t bh, uint32_t bl)     { return f64_to_bits(md_pow(bits_to_f64(pack64(bh, bl)), bits_to_f64(pack64(eh, el)))); } /* NDK: pow(D2:D3=exp, D0:D1=base) */
uint64_t idt_IEEEDPSqrt(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_sqrt(bits_to_f64(pack64(hi, lo)))); }
uint32_t idt_IEEEDPTieee(uint32_t hi, uint32_t lo)                             { return f32_to_bits((float)bits_to_f64(pack64(hi, lo))); }
uint64_t idt_IEEEDPFieee(uint32_t single_bits)                                 { return f64_to_bits((double)bits_to_f32(single_bits)); }
uint64_t idt_IEEEDPAsin(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_asin(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPAcos(uint32_t hi, uint32_t lo)                              { return f64_to_bits(md_acos(bits_to_f64(pack64(hi, lo)))); }
uint64_t idt_IEEEDPLog10(uint32_t hi, uint32_t lo)                             { return f64_to_bits(md_log10(bits_to_f64(pack64(hi, lo)))); }
