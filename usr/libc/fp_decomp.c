/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <math.h>
// ieee binary64 decomposition including subnormal inputs
#include <stdint.h>
double
frexp(double x, int *ep)
{
  union { double d; uint64_t u; } v = { .d = x };
  unsigned e = (v.u >> 52) & 2047;
  int adjust = 0;
  *ep = 0;
  if (!e) {
    if ((v.u & UINT64_C(0x7fffffffffffffff)) == 0) return x;
    v.d = x * 0x1p54;
    e = (v.u >> 52) & 2047;
    adjust = -54;
  }
  if (e == 2047) return x;
  *ep = (int)e - 1022 + adjust;
  v.u = (v.u & UINT64_C(0x800fffffffffffff)) | UINT64_C(0x3fe0000000000000);
  return v.d;
}

double
modf(double x, double *ip)
{
  union { double d; uint64_t u; } v = { .d = x }, z;
  int e = (int)((v.u >> 52) & 2047) - 1023;
  z.u = v.u & UINT64_C(0x8000000000000000);
  if (e < 0) { *ip = z.d; return x; }
  if (e >= 52) { *ip = x; return isnan(x) ? x : z.d; }
  v.u &= ~( (UINT64_C(1) << (52-e)) - 1 );
  *ip = v.d;
  return x == v.d ? z.d : x - v.d;
}

