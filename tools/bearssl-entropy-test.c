/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <bearssl.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
static int available, calls, updates;
int getentropy(void *p,size_t n)
{
  calls++;assert(n==32);
  if(!available){errno=EAGAIN;return -1;}
  memset(p,0x51,n);return 0;
}
static void update(const br_prng_class **ctx,const void *p,size_t n)
{
  (void)ctx;assert(n==32 && ((const unsigned char*)p)[0]==0x51);updates++;
}
int main(void)
{
  static const br_prng_class vt={.update=update};
  const br_prng_class *prng=&vt;const char *name=0;
  br_prng_seeder s=br_prng_seeder_system(&name);
  assert(s && !strcmp(name,"getentropy"));
  assert(!s(&prng) && calls==1 && !updates);
  available=1;assert(s(&prng) && calls==2 && updates==1);
  puts("bearssl uses kernel entropy interface without hardware fallback");
  return 0;
}
