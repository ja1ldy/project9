/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdint.h>
#include <stdlib.h>

// compiler runtime division for 32 bit targets without a 64 bit divide
uint64_t __udivmoddi4(uint64_t n, uint64_t d, uint64_t *rem)
{
  uint64_t q=0, r=0;
  if (!d) abort();
  for (int i=63; i>=0; --i) {
    unsigned carry=(unsigned)(r>>63);
    r=(r<<1)|((n>>i)&1);
    if (carry || r>=d) { r-=d; q|=UINT64_C(1)<<i; }
  }
  if(rem) *rem=r;
  return q;
}

// weak definitions allow the older x11 runtime to supply its existing helpers
__attribute__((weak)) uint64_t __udivdi3(uint64_t n, uint64_t d)
{ return __udivmoddi4(n,d,0); }
__attribute__((weak)) uint64_t __umoddi3(uint64_t n, uint64_t d)
{ uint64_t r; __udivmoddi4(n,d,&r); return r; }
__attribute__((weak)) int64_t __divdi3(int64_t n, int64_t d)
{
  uint64_t a=n<0?0-(uint64_t)n:(uint64_t)n;
  uint64_t b=d<0?0-(uint64_t)d:(uint64_t)d;
  uint64_t q=__udivmoddi4(a,b,0);
  return (int64_t)((n<0)!=(d<0)?0-q:q);
}
__attribute__((weak)) int64_t __moddi3(int64_t n, int64_t d)
{
  uint64_t a=n<0?0-(uint64_t)n:(uint64_t)n;
  uint64_t b=d<0?0-(uint64_t)d:(uint64_t)d, r;
  __udivmoddi4(a,b,&r);
  return (int64_t)(n<0?0-r:r);
}

int64_t __divmoddi4(int64_t n, int64_t d, int64_t *rem)
{
  uint64_t a=n<0?0-(uint64_t)n:(uint64_t)n;
  uint64_t b=d<0?0-(uint64_t)d:(uint64_t)d, r;
  uint64_t q=__udivmoddi4(a,b,&r);
  if(rem) *rem=(int64_t)(n<0?0-r:r);
  return (int64_t)((n<0)!=(d<0)?0-q:q);
}

int __ctzdi2(uint64_t n)
{
  uint32_t low=(uint32_t)n;
  if(low) return __builtin_ctz(low);
  uint32_t high=(uint32_t)(n>>32);
  return high?32+__builtin_ctz(high):64;
}

int __popcountdi2(uint64_t n)
{
  int count=0;
  while(n){n&=n-1;count++;}
  return count;
}
