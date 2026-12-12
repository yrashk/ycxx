/* Clean-room ISO C23 <math.h> (#3680). */
#ifndef __YCXX_CROSS_MATH_H
#define __YCXX_CROSS_MATH_H

#include <ycxx_abi/target_abi.h>

#ifndef HUGE_VAL
#  define HUGE_VAL (__builtin_huge_val())
#endif
#ifndef HUGE_VALF
#  define HUGE_VALF (__builtin_huge_valf())
#endif
#ifndef HUGE_VALL
#  define HUGE_VALL (__builtin_huge_vall())
#endif
#ifndef INFINITY
#  define INFINITY (__builtin_inff())
#endif
#ifndef NAN
#  define NAN (__builtin_nanf(""))
#endif

#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define FP_ILOGB0 (-2147483647 - 1)
#define FP_ILOGBNAN (-2147483647 - 1)

__YCXX_EXTERN_C_BEGIN

double fabs(double);
float fabsf(float);
long double fabsl(long double);
double fmod(double, double);
float fmodf(float, float);
double floor(double);
float floorf(float);
double ceil(double);
float ceilf(float);
double trunc(double);
float truncf(float);
double round(double);
float roundf(float);
double sqrt(double);
float sqrtf(float);
double cbrt(double);
double pow(double, double);
float powf(float, float);
double hypot(double, double);
double exp(double);
float expf(float);
double exp2(double);
double expm1(double);
double log(double);
float logf(float);
double log2(double);
double log10(double);
double log1p(double);
double sin(double);
float sinf(float);
double cos(double);
float cosf(float);
double tan(double);
float tanf(float);
double asin(double);
double acos(double);
double atan(double);
double atan2(double, double);
double sinh(double);
double cosh(double);
double tanh(double);
double ldexp(double, int);
double frexp(double, int*);
double modf(double, double*);
double copysign(double, double);
double nan(const char*);

__YCXX_EXTERN_C_END

#endif /* __YCXX_CROSS_MATH_H */
