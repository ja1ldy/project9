/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "param.h"

static int
copyout(int fd, const char *buf, int n)
{
  int wrote;

  while(n > 0){
    wrote = write(fd, buf, n);
    if(wrote <= 0)
      return -1;
    buf += wrote;
    n -= wrote;
  }
  return 0;
}

int
main(int argc, char **argv)
{
  int i, n, first = 1, mode = O_WRONLY | O_CREATE | O_TRUNC;
  int fd[NOFILE], count = 0, status = 0;
  char buf[512];

  if(argc > 1 && strcmp(argv[1], "-a") == 0){
    first++;
    mode = O_WRONLY | O_CREATE | O_APPEND;
  }
  if(first < argc && !strcmp(argv[first], "--"))
    first++;
  if(argc - first > NOFILE - 3){
    printf(2, "tee: too many output files\n");
    return 2;
  }
  for(i = first; i < argc; i++){
    fd[count] = open(argv[i], mode);
    if(fd[count] < 0){
      printf(2, "tee: cannot open %s\n", argv[i]);
      status = 1;
    }
    count++;
  }
  while((n = read(0, buf, sizeof(buf))) > 0){
    if(copyout(1, buf, n) < 0){
      printf(2, "tee: stdout write failed\n");
      status = 1;
      break;
    }
    for(i = 0; i < count; i++){
      if(fd[i] >= 0 && copyout(fd[i], buf, n) < 0){
        printf(2, "tee: cannot write %s\n", argv[first+i]);
        close(fd[i]);
        fd[i] = -1;
        status = 1;
      }
    }
  }
  if(n < 0){
    printf(2, "tee: read failed\n");
    status = 1;
  }
  for(i = 0; i < count; i++)
    if(fd[i] >= 0 && close(fd[i]) < 0)
      status = 1;
  return status;
}
