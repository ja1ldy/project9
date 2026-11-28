/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "textout.h"

static int
expand(int fd, uint width)
{
  char buf[512];
  struct text_output out = {0};
  uint col = 0;
  int n;
  while((n = read(fd, buf, sizeof(buf))) > 0){
    for(int i = 0; i < n; i++){
      char c = buf[i];
      if(c == '\t'){
        uint count = width - col % width;
        for(uint j = 0; j < count; j++)
          if(textput(&out, ' ') < 0) return 1;
        col += count;
      } else {
        if(textput(&out, c) < 0) return 1;
        if(c == '\n' || c == '\r') col = 0;
        else if(c == '\b'){ if(col) col--; }
        else col++;
      }
    }
  }
  return n < 0 || textflush(&out) < 0;
}

int
main(int argc, char **argv)
{
  uint width = 8;
  int i = 1, rc = 0;
  if(i < argc && !strcmp(argv[i], "-t")){
    if(++i == argc || parseuint(argv[i++], &width) < 0 || !width || width > 4096){
      printf(2, "usage: expand [-t tabwidth] [file ...]\n"); return 2;
    }
  }
  if(i < argc && !strcmp(argv[i], "--")) i++;
  if(i == argc) return expand(0, width);
  for(; i < argc; i++){
    int fd = !strcmp(argv[i], "-") ? 0 : open(argv[i], O_RDONLY);
    if(fd < 0 || expand(fd, width)){
      printf(2, "expand: %s: input or output error\n", argv[i]); rc = 1;
    }
    if(fd >= 0 && strcmp(argv[i], "-")) close(fd);
  }
  return rc;
}
