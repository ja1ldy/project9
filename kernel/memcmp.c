/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"

int
memcmp(const void *v1, const void *v2, uint n)
{
  const uchar *s1, *s2;

  s1 = v1;
  s2 = v2;
  /* compare complete words without reading beyond either input */
  while(n >= sizeof(uint)){
    uint a, b;
    __builtin_memcpy(&a, s1, sizeof(a));
    __builtin_memcpy(&b, s2, sizeof(b));
    if(a != b)
      break;
    s1 += sizeof(a);
    s2 += sizeof(b);
    n -= sizeof(a);
  }
  while(n-- > 0){
    if(*s1 != *s2)
      return *s1 - *s2;
    s1++, s2++;
  }

  return 0;
}
