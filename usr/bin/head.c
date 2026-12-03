/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"

static int
head(int fd, uint lines)
{
  char buf[512];
  int n = 0, i, off, wrote;

  while(lines && (n = read(fd, buf, sizeof(buf))) > 0){
    for(i = 0; i < n; i++)
      if(buf[i] == '\n' && --lines == 0){
        i++;
        break;
      }
    for(off = 0; off < i; off += wrote){
      wrote = write(1, buf + off, i - off);
      if(wrote <= 0){
        printf(2, "head: write failed\n");
        return 1;
      }
    }
  }
  if(lines && n < 0){
    printf(2, "head: read failed\n");
    return 1;
  }
  return 0;
}

int
main(int argc, char **argv)
{
  int fd, i = 1, status = 0;
  uint lines = 10;

  if(i < argc && !strcmp(argv[i], "-n")){
    if(++i == argc || parseuint(argv[i++], &lines) < 0)
      goto usage;
  } else if(i < argc && argv[i][0] == '-' && argv[i][1] >= '0' && argv[i][1] <= '9'){
    if(parseuint(argv[i++] + 1, &lines) < 0)
      goto usage;
  }
  if(i < argc && !strcmp(argv[i], "--"))
    i++;
  else if(i < argc && argv[i][0] == '-' && argv[i][1])
    goto usage;
  if(i == argc)
    return head(0, lines);
  for(; i < argc; i++){
    if(!strcmp(argv[i], "-")){
      status |= head(0, lines);
      continue;
    }
    fd = open(argv[i], 0);
    if(fd < 0){
      printf(2, "head: cannot open %s\n", argv[i]);
      status = 1;
      continue;
    }
    status |= head(fd, lines);
    close(fd);
  }
  return status;

usage:
  printf(2, "usage: head [-n count | -count] [file ...]\n");
  return 2;
}
