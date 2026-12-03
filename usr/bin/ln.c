/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"

int
main(int argc, char *argv[])
{
  if(argc != 3){
    printf(2, "usage: ln old new\n");
    return 2;
  }
  if(link(argv[1], argv[2]) < 0){
    printf(2, "ln: cannot link %s to %s\n", argv[1], argv[2]);
    return 1;
  }
  return 0;
}
