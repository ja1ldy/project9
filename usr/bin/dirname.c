/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"

int
main(int argc, char **argv)
{
  char *path, *end;

  if(pledge("stdio", 0) < 0){
    printf(2, "dirname: pledge failed\n");
    exitstatus(1);
  }

  if(argc != 2){
    printf(2, "usage: dirname path\n");
    return 2;
  }
  path = argv[1];
  end = path + strlen(path);
  while(end > path && end[-1] == '/')
    end--;
  while(end > path && end[-1] != '/')
    end--;
  if(end == path){
    printf(1, "%s\n", *path == '/' ? "/" : ".");
    return 0;
  }
  while(end > path+1 && end[-1] == '/')
    end--;
  *end = 0;
  printf(1, "%s\n", path);
  return 0;
}
