/* SPDX-License-Identifier: ISC */
#include "math.h"
#include <stdint.h>
union bits {double d;uint64_t u;};
double sqrt(double x){double r;__asm__("sqrtsd %1,%0":"=x"(r):"x"(x));return r;}
double fabs(double x){union bits v={.d=x};v.u&=UINT64_C(0x7fffffffffffffff);return v.d;}
double copysign(double x,double y){union bits a={.d=x},b={.d=y};a.u=(a.u&UINT64_C(0x7fffffffffffffff))|(b.u&UINT64_C(0x8000000000000000));return a.d;}
double trunc(double x){union bits a={.d=x};int e=(int)((a.u>>52)&2047)-1023;if(e<0)a.u&=UINT64_C(0x8000000000000000);else if(e<52)a.u&=~((UINT64_C(1)<<(52-e))-1);return a.d;}
double floor(double x){double t=trunc(x);return x<t?t-1:t;}
double ceil(double x){double t=trunc(x);return x>t?t+1:t;}
double fmod(double x,double y){double r;__asm__ volatile("fldl %2; fldl %1; 1: fprem; fnstsw %%ax; test $0x400,%%ax; jnz 1b; fstp %%st(1); fstpl %0":"=m"(r):"m"(x),"m"(y):"ax","cc","st","st(1)");return r;}
