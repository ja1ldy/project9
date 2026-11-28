/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "ioctl.h"
#include "termios.h"

int
main(int argc, char **argv)
{
  int quiet = argc == 2 && !strcmp(argv[1], "-s"), number;
  if(argc != 1 && !quiet){
    printf(2, "usage: tty [-s]\n"); return 2;
  }
  if(!isatty(0)){
    if(!quiet) printf(1, "not a tty\n");
    return 1;
  }
  if(!quiet){
    if(ioctl(0, TIOCGPTY, &number) == 0)
      printf(1, "/dev/%styp%c\n", number & 1 ? "p" : "t", '0' + number/2);
    else printf(1, "/dev/console\n");
  }
  return 0;
}
