#ifndef AMIGABASIC_MATH68060_H
#define AMIGABASIC_MATH68060_H

#ifdef __cplusplus
extern "C" {
#endif

#define AB_PI 3.14159265358979323846
#define AB_HALF_PI 1.57079632679489661923
#define AB_TWO_PI 6.28318530717958647692
#define AB_LN2 0.69314718055994530942
#define AB_LN10 2.30258509299404568402

/* 68060-safe IEEE 754 double-precision math using only basic hardware FPU
 * arithmetic (+, -, *, /, compare) — no 68881 transcendental instructions
 * (fsin/fcos/fatan/fetox/flogn) that trap on bare MC68060 or machine68k. */
double ab_fabs(double x);
double ab_floor(double x);
double ab_ceil(double x);
double ab_fmod(double x, double y);
double ab_sqrt(double x);
double ab_sin(double x);
double ab_cos(double x);
double ab_tan(double x);
double ab_atan(double x);
double ab_exp(double x);
double ab_log(double x);
double ab_log10(double x);
double ab_pow(double base, double ex);

#ifdef __cplusplus
}
#endif

#endif /* AMIGABASIC_MATH68060_H */
