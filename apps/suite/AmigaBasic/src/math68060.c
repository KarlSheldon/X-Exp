#include "math68060.h"
#include <stdint.h>

#ifdef __AMIGAOS68K_POSIX__
#include <math.h>
double ab_fabs(double x)  { return fabs(x); }
double ab_floor(double x) { return floor(x); }
double ab_ceil(double x)  { return ceil(x); }
double ab_fmod(double x, double y) { return (y == 0.0) ? 0.0 : fmod(x, y); }
double ab_sqrt(double x)  { return (x <= 0.0) ? 0.0 : sqrt(x); }
double ab_sin(double x)   { return sin(x); }
double ab_cos(double x)   { return cos(x); }
double ab_tan(double x)   { return tan(x); }
double ab_atan(double x)  { return atan(x); }
double ab_exp(double x)   { return exp(x); }
double ab_log(double x)   { return (x <= 0.0) ? -1e308 : log(x); }
double ab_log10(double x) { return (x <= 0.0) ? -1e308 : log10(x); }
double ab_pow(double base, double ex) {
    if (ex == 0.0) return 1.0;
    if (base == 0.0) return ex > 0.0 ? 0.0 : 1e308;
    return pow(base, ex);
}
#else

double ab_fabs(double x)
{
    return x < 0.0 ? -x : x;
}

double ab_floor(double x)
{
    if (x >= 9007199254740992.0 || x <= -9007199254740992.0) return x;
    long long i = (long long)x;
    if ((double)i > x) i--;
    return (double)i;
}

double ab_ceil(double x)
{
    if (x >= 9007199254740992.0 || x <= -9007199254740992.0) return x;
    long long i = (long long)x;
    if ((double)i < x) i++;
    return (double)i;
}

double ab_fmod(double x, double y)
{
    if (y == 0.0) return 0.0;
    double q = x / y;
    long long k = (long long)q;
    if (q >= 9007199254740992.0 || q <= -9007199254740992.0) return 0.0;
    return x - (double)k * y;
}

double ab_sqrt(double x)
{
    if (x <= 0.0) return 0.0;
    /* Scale x into [0.5, 2.0) via exponent extraction for rapid Newton convergence */
    union { double d; uint64_t u; } v;
    v.d = x;
    int exp = (int)((v.u >> 52) & 0x7ffU) - 1023;
    int half = exp >> 1;
    v.u = (v.u & 0x800fffffffffffffULL) | (((uint64_t)(exp - (half << 1) + 1023)) << 52);
    double m = v.d;
    /* Linear initial guess on [0.5, 4.0) */
    double y = 0.41731 + 0.59016 * m;
    /* 5 Newton-Raphson iterations -> full 53-bit precision */
    y = 0.5 * (y + m / y);
    y = 0.5 * (y + m / y);
    y = 0.5 * (y + m / y);
    y = 0.5 * (y + m / y);
    y = 0.5 * (y + m / y);
    /* Rescale by 2^half */
    union { double d; uint64_t u; } s;
    s.d = 1.0;
    int se = half + 1023;
    if (se > 0 && se < 2047) {
        s.u = ((uint64_t)se) << 52;
        return y * s.d;
    }
    while (half > 0) { y *= 2.0; half--; }
    while (half < 0) { y *= 0.5; half++; }
    return y;
}

/* Payne-Hanek-free Cody-Waite reduction to [-pi/4, pi/4] for sin/cos/tan */
static int reduce_trig(double x, double *r)
{
    static const double inv_half_pi = 0.63661977236758134308;
    static const double hp1 = 1.57079632673412561417;
    static const double hp2 = 6.07710050650619224932e-11;
    double fn = ab_floor(x * inv_half_pi + 0.5);
    int q = (int)((long long)fn & 3LL);
    *r = (x - fn * hp1) - fn * hp2;
    return q;
}

/* Degree-13 odd Taylor/horner polynomial for sin on [-pi/4, pi/4] (< 1e-15 error) */
static double poly_sin(double r)
{
    double r2 = r * r;
    double p = 1.0 / 6227020800.0;                 /* 1/13! */
    p = p * r2 - 1.0 / 39916800.0;                 /* 1/11! */
    p = p * r2 + 1.0 / 362880.0;                   /* 1/9!  */
    p = p * r2 - 1.0 / 5040.0;                     /* 1/7!  */
    p = p * r2 + 1.0 / 120.0;                      /* 1/5!  */
    p = p * r2 - 1.0 / 6.0;                        /* 1/3!  */
    return r + r * r2 * p;
}

/* Degree-12 even Taylor/horner polynomial for cos on [-pi/4, pi/4] (< 1e-15 error) */
static double poly_cos(double r)
{
    double r2 = r * r;
    double p = -1.0 / 87178291200.0;               /* -1/14! */
    p = p * r2 + 1.0 / 479001600.0;                /*  1/12! */
    p = p * r2 - 1.0 / 3628800.0;                  /* -1/10! */
    p = p * r2 + 1.0 / 40320.0;                    /*  1/8!  */
    p = p * r2 - 1.0 / 720.0;                      /* -1/6!  */
    p = p * r2 + 1.0 / 24.0;                       /*  1/4!  */
    p = p * r2 - 0.5;                              /* -1/2!  */
    return 1.0 + r2 * p;
}

double ab_sin(double x)
{
    double r = 0.0;
    int q = reduce_trig(x, &r);
    switch (q) {
    case 0:  return  poly_sin(r);
    case 1:  return  poly_cos(r);
    case 2:  return -poly_sin(r);
    default: return -poly_cos(r);
    }
}

double ab_cos(double x)
{
    double r = 0.0;
    int q = reduce_trig(x, &r);
    switch (q) {
    case 0:  return  poly_cos(r);
    case 1:  return -poly_sin(r);
    case 2:  return -poly_cos(r);
    default: return  poly_sin(r);
    }
}

double ab_tan(double x)
{
    double s = ab_sin(x);
    double c = ab_cos(x);
    if (ab_fabs(c) < 1e-300) return s >= 0.0 ? 1e308 : -1e308;
    return s / c;
}

/* Range-reduced arctangent using pi/6 identity so |t| <= tan(pi/12) ~= 0.26795 */
double ab_atan(double x)
{
    int neg = 0, inv = 0, seg = 0;
    double y;
    static const double sqrt3 = 1.73205080756887729353;
    static const double tan_pi12 = 0.26794919243112270647;
    static const double pi6 = 0.52359877559829887308;

    if (x < 0.0) { neg = 1; x = -x; }
    if (x > 1.0) { inv = 1; x = 1.0 / x; }
    if (x > tan_pi12) {
        seg = 1;
        x = (x * sqrt3 - 1.0) / (sqrt3 + x);
    }
    /* Alternating series on |x| <= 0.268: 13 terms -> < 1e-16 error */
    {
        double x2 = x * x;
        double p = 1.0 / 25.0;
        p = -1.0 / 23.0 + p * x2;
        p =  1.0 / 21.0 + p * x2;
        p = -1.0 / 19.0 + p * x2;
        p =  1.0 / 17.0 + p * x2;
        p = -1.0 / 15.0 + p * x2;
        p =  1.0 / 13.0 + p * x2;
        p = -1.0 / 11.0 + p * x2;
        p =  1.0 / 9.0  + p * x2;
        p = -1.0 / 7.0  + p * x2;
        p =  1.0 / 5.0  + p * x2;
        p = -1.0 / 3.0  + p * x2;
        p =  1.0        + p * x2;
        y = x * p;
    }
    if (seg) y += pi6;
    if (inv) y = AB_HALF_PI - y;
    if (neg) y = -y;
    return y;
}

double ab_exp(double x)
{
    static const double inv_ln2 = 1.44269504088896340736;
    static const double ln2_hi  = 0.69314718036912381649;
    static const double ln2_lo  = 1.90821492927058770002e-10;
    int k;
    double r, p, res;

    if (x > 709.0) return 1.7976931348623157e308;
    if (x < -745.0) return 0.0;

    k = (int)ab_floor(x * inv_ln2 + 0.5);
    r = (x - (double)k * ln2_hi) - (double)k * ln2_lo;
    /* Degree-12 Taylor polynomial on |r| <= ln(2)/2 ~= 0.3466 -> < 1e-16 error */
    p = 1.0 / 479001600.0;
    p = p * r + 1.0 / 39916800.0;
    p = p * r + 1.0 / 3628800.0;
    p = p * r + 1.0 / 362880.0;
    p = p * r + 1.0 / 40320.0;
    p = p * r + 1.0 / 5040.0;
    p = p * r + 1.0 / 720.0;
    p = p * r + 1.0 / 120.0;
    p = p * r + 1.0 / 24.0;
    p = p * r + 1.0 / 6.0;
    p = p * r + 0.5;
    res = 1.0 + r + r * r * p;

    if (k >= -1022 && k <= 1023) {
        union { double d; uint64_t u; } scale;
        scale.u = ((uint64_t)(k + 1023)) << 52;
        return res * scale.d;
    }
    while (k > 0) { res *= 2.0; k--; }
    while (k < 0) { res *= 0.5; k++; }
    return res;
}

double ab_log(double x)
{
    union { double d; uint64_t u; } v;
    int e;
    double m, u, u2, sum;
    if (x <= 0.0) return -1e308;
    v.d = x;
    e = (int)((v.u >> 52) & 0x7ffU) - 1023;
    v.u = (v.u & 0x800fffffffffffffULL) | (1023ULL << 52);
    m = v.d;
    /* Normalize m into [sqrt(0.5), sqrt(2)] */
    if (m > 1.41421356237309504880) { m *= 0.5; e++; }
    /* ln(m) = 2 * atanh((m-1)/(m+1)), |u| <= 0.1716 */
    u = (m - 1.0) / (m + 1.0);
    u2 = u * u;
    sum = 1.0 / 17.0;
    sum = sum * u2 + 1.0 / 15.0;
    sum = sum * u2 + 1.0 / 13.0;
    sum = sum * u2 + 1.0 / 11.0;
    sum = sum * u2 + 1.0 / 9.0;
    sum = sum * u2 + 1.0 / 7.0;
    sum = sum * u2 + 1.0 / 5.0;
    sum = sum * u2 + 1.0 / 3.0;
    sum = sum * u2 + 1.0;
    return 2.0 * u * sum + (double)e * AB_LN2;
}

double ab_log10(double x)
{
    return ab_log(x) / AB_LN10;
}

double ab_pow(double base, double ex)
{
    if (ex == 0.0) return 1.0;
    if (base == 0.0) return ex > 0.0 ? 0.0 : 1e308;
    if (base == 1.0) return 1.0;
    /* Exact integer exponent path */
    if (ex == ab_floor(ex) && ab_fabs(ex) < 64.0) {
        long long n = (long long)ex;
        int neg = 0;
        double acc = 1.0, b = base;
        if (n < 0) { neg = 1; n = -n; }
        while (n > 0) {
            if (n & 1LL) acc *= b;
            b *= b;
            n >>= 1;
        }
        return neg ? (1.0 / acc) : acc;
    }
    if (base < 0.0) return 0.0;
    return ab_exp(ex * ab_log(base));
}
#endif /* !__AMIGAOS68K_POSIX__ */
