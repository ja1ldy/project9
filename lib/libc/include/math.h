/* SPDX-License-Identifier: ISC */
#ifndef P9_MATH_H
#define P9_MATH_H
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
double sqrt(double);double fabs(double);double copysign(double,double);double trunc(double);double floor(double);double ceil(double);double fmod(double,double);
#endif
