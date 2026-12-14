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
/* x87 transcendental primitives, range reduction for sin/cos. */
double sin(double x){double r;if(!isfinite(x))return NAN;x=fmod(x,2*M_PI);__asm__("fsin":"=t"(r):"0"(x));return r;}
double cos(double x){double r;if(!isfinite(x))return NAN;x=fmod(x,2*M_PI);__asm__("fcos":"=t"(r):"0"(x));return r;}
double atan2(double y,double x){double r;__asm__("fpatan":"=t"(r):"0"(x),"u"(y):"st(1)");return r;}
double asin(double x){return atan2(x,sqrt((1-x)*(1+x)));}
double acos(double x){return atan2(sqrt((1-x)*(1+x)),x);}
double hypot(double x,double y){x=fabs(x);y=fabs(y);if(isinf(x)||isinf(y))return INFINITY;if(x<y){double t=x;x=y;y=t;}if(x==0)return y;y/=x;return x*sqrt(1+y*y);}
double scalbn(double x,int n){double r;__asm__("fscale; fstp %%st(1)":"=t"(r):"0"(x),"u"((double)n):"st(1)");return r;}
double cbrt(double x){if(x==0||!isfinite(x))return x;double v=fabs(x);int s=0;while(v>=8){v*=0.125;++s;}while(v<1){v*=8;--s;}double a=2;for(int i=0;i<9;++i)a=(2*a+v/(a*a))/3;return copysign(scalbn(a,s),x);}
