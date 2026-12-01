/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdint.h>
#include <math.h>
#include <assert.h>
#include <stdio.h>
uint64_t __udivmoddi4(uint64_t,uint64_t,uint64_t *);
int64_t __divdi3(int64_t,int64_t);
int64_t __moddi3(int64_t,int64_t);
int main(void)
{
  uint64_t x=UINT64_C(0x0123456789abcdef), y=1, r;
  for(int i=0;i<10000;i++){
    x=x*UINT64_C(6364136223846793005)+1;
    y=y*UINT64_C(2862933555777941757)+1;
    uint64_t d=(i&1)?y:(y>>32); if(!d)d=1;
    assert(__udivmoddi4(x,d,&r)==x/d && r==x%d);
    int64_t a=(int64_t)x,b=(int64_t)d;
    if(b && !(a==INT64_MIN && b==-1)){
      assert(__divdi3(a,b)==a/b); assert(__moddi3(a,b)==a%b);
    }
  }
  int e; double ip;
  assert(frexp(8.0,&e)==0.5 && e==4);
  assert(frexp(-0x1p-1074,&e)==-0.5 && e==-1073);
  assert(frexp(0.0,&e)==0.0 && e==0);
  assert(modf(-2.5,&ip)==-0.5 && ip==-2.0);
  assert(signbit(modf(-2.0,&ip)) && ip==-2.0);
  assert(isnan(modf(NAN,&ip)) && isnan(ip));
  assert(modf(INFINITY,&ip)==0 && isinf(ip));
  puts("browser libc: division and binary64 decomposition passed");
  return 0;
}
