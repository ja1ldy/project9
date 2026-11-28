/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <strings.h>
#include <ctype.h>
int strncasecmp(const char *a, const char *b, size_t n)
{
  while(n--){
    int x=tolower((unsigned char)*a++), y=tolower((unsigned char)*b++);
    if(x != y || !x) return x-y;
  }
  return 0;
}
