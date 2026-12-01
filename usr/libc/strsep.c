/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <string.h>
char *strsep(char **s, const char *delim)
{
  char *first = *s;
  if(!first) return NULL;
  char *end = first + strcspn(first, delim);
  if(*end){ *end=0; *s=end+1; }
  else *s=NULL;
  return first;
}
