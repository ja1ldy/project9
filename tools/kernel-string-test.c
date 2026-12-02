/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
extern int p9_memcmp(const void *, const void *, uint);
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("kernel comparison test failed at " #x); abort(); } } while(0)

int
main(void)
{
  uchar a[520], b[520];
  for(uint x = 0; x < 4; x++)
    for(uint y = 0; y < 4; y++){
      for(uint n = 0; n <= 512; n++){
        for(uint i = 0; i < n; i++)
          a[x+i] = b[y+i] = (uchar)(i*37+0x80);
        CHECK(!p9_memcmp(a+x,b+y,n));
        for(uint i = 0; i < n; i++){
          uchar old = b[y+i];
          b[y+i] ^= 0xff;
          CHECK(p9_memcmp(a+x,b+y,n) == (int)old-b[y+i]);
          CHECK(p9_memcmp(b+y,a+x,n) == (int)b[y+i]-old);
          b[y+i] = old;
        }
      }
    }
  CHECK(!p9_memcmp(0,0,0));
  puts("kernel word comparison alignment length and unsigned byte ordering passed");
  return 0;
}
