/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "version.h"
#include "p9hostio.h"

#define SYS 1
#define NODE 2
#define REL 4
#define VER 8
#define MACHINE 16
#define PROC 32

int
main(int argc, char **argv)
{
  int flags = 0, i, j, printed = 0;
  char node[P9_HOSTNAME_MAX+1];
  const char *fields[] = {PROJECT9_SYSNAME, node, PROJECT9_VERSION,
                         PROJECT9_RELEASE, PROJECT9_MACHINE, PROJECT9_MACHINE};
  for(i = 1; i < argc; i++){
    if(!strcmp(argv[i], "--") && i == argc-1) break;
    if(argv[i][0] != '-' || !argv[i][1]) goto usage;
    for(j = 1; argv[i][j]; j++)
      switch(argv[i][j]){
      case 'a': flags |= SYS|NODE|REL|VER|MACHINE|PROC; break;
      case 's': flags |= SYS; break;
      case 'n': flags |= NODE; break;
      case 'r': flags |= REL; break;
      case 'v': flags |= VER; break;
      case 'm': flags |= MACHINE; break;
      case 'p': flags |= PROC; break;
      default: goto usage;
      }
  }
  if(!flags) flags = SYS;
  if(flags & NODE) p9_read_hostname(node);
  for(i = 0; i < 6; i++)
    if(flags & (1 << i)){
      printf(1, "%s%s", printed ? " " : "", fields[i]);
      printed = 1;
    }
  printf(1, "\n");
  return 0;
usage:
  printf(2, "usage: uname [-amnprsv]\n");
  return 1;
}
