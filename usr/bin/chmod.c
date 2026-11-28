/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "stat.h"
#include "chmod-mode.h"

int
main(int argc, char **argv)
{
  uint mode, parsed, mask;
  int i, first = 1, numeric, failed = 0;
  struct statx st;

  if(argc > 1 && !strcmp(argv[1], "--"))
    first++;
  if(argc < first + 2)
    goto usage;
  numeric = parsemode(argv[first], &mode) == 0;
  mask = umask(-1);
  if(numeric ? (mode & ~M_VALID) : symbolicmode(argv[first], 0, mask, 0, &parsed) < 0)
    goto usage;
  for(i = first + 1; i < argc; i++){
    if(!numeric){
      if(statx(argv[i], &st) < 0){
        printf(2, "chmod: %s: cannot read mode\n", argv[i]);
        failed = 1;
        continue;
      }
      if(symbolicmode(argv[first], st.mode, mask, st.st.type == T_DIR, &mode) < 0){
        failed = 1;
        continue;
      }
    }
    if(chmod(argv[i], mode) < 0){
      printf(2, "chmod: %s: cannot change mode\n", argv[i]);
      failed = 1;
    }
  }
  exitstatus(failed);

usage:
  printf(2, "usage: chmod [--] mode file ...\n");
  exitstatus(1);
}
