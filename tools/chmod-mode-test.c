#include <assert.h>
#include <stdio.h>
#include "../usr/bin/chmod-mode.h"

static void
check(const char *s, unsigned int start, unsigned int mask, int dir, unsigned int expected)
{
  unsigned int mode;
  assert(symbolicmode(s, start, mask, dir, &mode) == 0);
  if(mode != expected){
    fprintf(stderr, "%s: %o != %o\n", s, mode, expected);
    assert(mode == expected);
  }
}

int main(void)
{
  unsigned int mode;
  check("+x", 0644, 022, 0, 0755);
  check("u+x", 0640, 022, 0, 0740);
  check("a+r", 0200, 077, 0, 0644);
  check("go-w", 0777, 022, 0, 0755);
  check("u=rw,go=r", 0777, 022, 0, 0644);
  check("g=u,o=g", 0700, 022, 0, 0777);
  check("a-x+X", 0755, 022, 0, 0644);
  check("a+X", 0644, 022, 1, 0755);
  check("a+X", 0644, 022, 0, 0644);
  check("+w", 0444, 022, 0, 0644);
  check("-w", 0777, 022, 0, 0577);
  check("=rw", 0777, 022, 0, 0644);
  check("g+s,o+t", 0755, 022, 1, 03755);
  check("g-s,o-t", 03755, 022, 1, 0755);
  check("u=", 0755, 022, 0, 0055);
  assert(symbolicmode("u+z", 0644, 022, 0, &mode) < 0);
  assert(symbolicmode("u+s", 0644, 022, 0, &mode) < 0);
  assert(symbolicmode("a+x,", 0644, 022, 0, &mode) < 0);
  assert(symbolicmode("u+gr", 0644, 022, 0, &mode) < 0);
  assert(symbolicmode("", 0644, 022, 0, &mode) < 0);
  puts("symbolic chmod tests passed");
  return 0;
}
