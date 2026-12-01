/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "text.h"
#include "textout.h"

static char left[TEXT_LINE], right[TEXT_LINE];

static int
column(const char *line, int col, int skip)
{
  if(skip & (1 << col)) return 0;
  for(int i = 0; i < col; i++)
    if(!(skip & (1 << i)) && textwrite("\t", 1) < 0) return -1;
  return textwrite(line, strlen(line)) || textwrite("\n", 1) ? -1 : 0;
}

int
main(int argc, char **argv)
{
  struct text_input a = {0}, b = {0};
  int i = 1, skip = 0, rc = 1, x, y, order;
  while(i < argc && argv[i][0] == '-' && argv[i][1]){
    if(!strcmp(argv[i], "--")){ i++; break; }
    for(const char *p = argv[i]+1; *p; p++){
      if(*p < '1' || *p > '3') goto usage;
      skip |= 1 << (*p-'1');
    }
    i++;
  }
  if(argc-i != 2 || (!strcmp(argv[i], "-") && !strcmp(argv[i+1], "-"))) goto usage;
  a.fd = !strcmp(argv[i], "-") ? 0 : open(argv[i], O_RDONLY);
  b.fd = !strcmp(argv[i+1], "-") ? 0 : open(argv[i+1], O_RDONLY);
  if(a.fd < 0 || b.fd < 0) goto done;
  x = textline(&a, left, sizeof(left));
  y = textline(&b, right, sizeof(right));
  while(x >= 0 && y >= 0 && (x || y)){
    order = !x ? 1 : !y ? -1 : strcmp(left, right);
    if(column(order > 0 ? right : left, order < 0 ? 0 : order > 0 ? 1 : 2, skip) < 0) goto done;
    if(order <= 0) x = textline(&a, left, sizeof(left));
    if(order >= 0) y = textline(&b, right, sizeof(right));
  }
  rc = x < 0 || y < 0;
done:
  if(a.fd >= 0 && strcmp(argv[i], "-")) close(a.fd);
  if(b.fd >= 0 && strcmp(argv[i+1], "-")) close(b.fd);
  if(rc) printf(2, "comm: input or output error\n");
  return rc;
usage:
  printf(2, "usage: comm [-123] file1 file2\n");
  return 2;
}
