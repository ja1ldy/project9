/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "p9hostio.h"

int
main(int argc, char *argv[])
{
  int fd;
  char buf[P9_HOSTNAME_MAX+1];

  if(argc > 2 || (argc == 2 && !p9_valid_hostname(argv[1]))){
    printf(2, "usage: hostname [name] (up to 63 letters, digits, hyphens and dots)\n");
    exitstatus(1);
  }
  if(argc > 1){
    if(getuid() != 0){
      printf(2, "hostname: permission denied (root required)\n");
      return 1;
    }
    if((fd = open("/etc/hostname", O_CREATE | O_WRONLY | O_TRUNC)) < 0){
      printf(2, "hostname: cannot write /etc/hostname\n");
      return 1;
    }
    if(write(fd, argv[1], strlen(argv[1])) != strlen(argv[1]) ||
       write(fd, "\n", 1) != 1){
      printf(2, "hostname: write failed\n");
      close(fd);
      return 1;
    }
    if(close(fd) < 0) return 1;
    return 0;
  }

  p9_read_hostname(buf);
  printf(1, "%s\n", buf);
  return 0;
}
