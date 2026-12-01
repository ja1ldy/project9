/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "textout.h"

static int
fold(int fd, uint width, int bytes)
{
  char buf[512];
  struct text_output out = {0};
  uint col = 0, next;
  int n;
  while((n = read(fd, buf, sizeof(buf))) > 0){
    for(int i = 0; i < n; i++){
      char c = buf[i];
      if(c == '\n') next = 0;
      else if(!bytes && c == '\r') next = 0;
      else if(!bytes && c == '\b') next = col ? col-1 : 0;
      else if(!bytes && c == '\t') next = col + 8-col%8;
      else next = col+1;
      if(next > width && col){
        if(textput(&out, '\n') < 0) return 1;
        next = !bytes && c == '\t' ? 8 : 1;
      }
      if(textput(&out, c) < 0) return 1;
      col = next;
    }
  }
  return n < 0 || textflush(&out) < 0;
}

int
main(int argc, char **argv)
{
  uint width = 80;
  int i = 1, bytes = 0, rc = 0;
  while(i < argc){
    if(!strcmp(argv[i], "-b")){ bytes = 1; i++; }
    else if(!strcmp(argv[i], "-w")){
      if(++i == argc || parseuint(argv[i++], &width) < 0 || !width || width > 0x7fffffffU){
        printf(2, "usage: fold [-b] [-w width] [file ...]\n"); return 2;
      }
    } else { if(!strcmp(argv[i], "--")) i++; break; }
  }
  if(i == argc) return fold(0, width, bytes);
  for(; i < argc; i++){
    int fd = !strcmp(argv[i], "-") ? 0 : open(argv[i], O_RDONLY);
    if(fd < 0 || fold(fd, width, bytes)){
      printf(2, "fold: %s: input or output error\n", argv[i]); rc = 1;
    }
    if(fd >= 0 && strcmp(argv[i], "-")) close(fd);
  }
  return rc;
}
