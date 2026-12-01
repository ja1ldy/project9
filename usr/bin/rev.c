/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "textout.h"

static int
reverse(int fd)
{
  char buf[512], *line = 0;
  uint cap = 0, len = 0;
  int n, rc = 1;
  while((n = read(fd, buf, sizeof(buf))) > 0){
    for(int i = 0; i < n; i++){
      if(buf[i] == '\n'){
        for(uint j = 0; j < len/2; j++){
          char c = line[j]; line[j] = line[len-1-j]; line[len-1-j] = c;
        }
        if((len && textwrite(line, len) < 0) || textwrite("\n", 1) < 0)
          goto done;
        len = 0;
      } else {
        if(len == cap){
          uint size = cap ? cap*2 : 256;
          char *p = size > cap && size <= 0x7fffffffU ? malloc(size) : 0;
          if(!p) goto done;
          if(len) memmove(p, line, len);
          if(line) free(line);
          line = p; cap = size;
        }
        line[len++] = buf[i];
      }
    }
  }
  if(n < 0) goto done;
  for(uint j = 0; j < len/2; j++){
    char c = line[j]; line[j] = line[len-1-j]; line[len-1-j] = c;
  }
  if(len && textwrite(line, len) < 0) goto done;
  rc = 0;
done:
  if(line) free(line);
  return rc;
}

int
main(int argc, char **argv)
{
  int rc = 0, i = 1;
  if(argc > 1 && !strcmp(argv[1], "--")) i++;
  if(i == argc) return reverse(0);
  for(; i < argc; i++){
    int fd = !strcmp(argv[i], "-") ? 0 : open(argv[i], O_RDONLY);
    if(fd < 0 || reverse(fd)){
      printf(2, "rev: %s: input or output error\n", argv[i]);
      rc = 1;
    }
    if(fd >= 0 && strcmp(argv[i], "-")) close(fd);
  }
  return rc;
}
