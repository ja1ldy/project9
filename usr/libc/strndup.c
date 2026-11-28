/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
char *strndup(const char *s, size_t max)
{
  size_t n = strnlen(s,max);
  if(n == (size_t)-1){ errno=ENOMEM; return NULL; }
  char *out = malloc(n+1);
  if(!out){ errno=ENOMEM; return NULL; }
  memcpy(out,s,n);
  out[n]=0;
  return out;
}
