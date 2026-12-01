/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <unistd.h>
#include <stdlib.h>
#include <errno.h>
#include <stdint.h>
#include <project9/random.h>
extern int randomctl(int,void *,int);
int getentropy(void *p,size_t n)
{
  if(n>RANDOM_MAX){errno=EIO;return -1;}
  int r=randomctl(RANDOM_GET,p,(int)n);
  if(r<0){errno=-r;return -1;}
  return 0;
}
void arc4random_buf(void *p,size_t n)
{
  unsigned char *b=p;
  while(n){size_t c=n>RANDOM_MAX?RANDOM_MAX:n;if(getentropy(b,c)<0)abort();b+=c;n-=c;}
}
uint32_t arc4random(void)
{
  uint32_t n;arc4random_buf(&n,sizeof n);return n;
}
uint32_t arc4random_uniform(uint32_t bound)
{
  uint32_t r,minimum;
  if(bound<2)return 0;
  minimum=(uint32_t)(-bound)%bound;
  do {r=arc4random();} while(r<minimum);
  return r%bound;
}
