/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "account.h"
#include "fcntl.h"
#include "p9abi.h"
#include "version.h"
#include "p9hostio.h"
#include "textout.h"

static void
field(int row)
{
  struct account_info info;
  char host[P9_HOSTNAME_MAX+1];
  int n, total, avail, ticks;
  char *shell;
  switch(row){
  case 0:
    p9_read_hostname(host);
    if(accountinfo(getuid(), &info) == 0)
      printf(1, "  %s@%s", info.name, host);
    else printf(1, "  %d@%s", getuid(), host);
    break;
  case 2: printf(1, "  os      %s", PROJECT9_RELEASE); break;
  case 3: printf(1, "  arch    %s", PROJECT9_MACHINE); break;
  case 4:
    n = cpuquery(1);
    if(n > 0) printf(1, "  cpu     %d", n);
    break;
  case 5:
    ticks = uptime() / P9_HZ;
    printf(1, "  uptime  %d min", ticks / 60);
    break;
  case 6:
    shell = getenv("SHELL");
    if(shell && *shell) printf(1, "  shell   %s", shell);
    else printf(1, "  shell   pksh");
    break;
  case 7:
    total = memlimit() / 1024;
    avail = freemem() / 1024;
    printf(1, "  memory  %d / %d MiB", (total-avail)/1024, total/1024);
    break;
  }
}

int
main(int argc, char **argv)
{
  char buf[128];
  int column = 0;
  int fd, n, row = 0, only = argc == 2 && !strcmp(argv[1], "-l");
  if(argc > 2 || (argc == 2 && !only)){
    printf(2, "usage: pfetch [-l]\n");
    return 2;
  }
  fd = open("/usr/share/doc/pfetch/logo.txt", O_RDONLY);
  if(fd < 0) goto bad;
  while((n = read(fd, buf, sizeof(buf))) > 0){
    if(only){
      if(textwrite(buf, n) < 0) goto bad;
    } else {
      int start = 0;
      for(int i = 0; i < n; i++){
        if(buf[i] != '\n') continue;
        if(textwrite("\033[32m", 5) < 0) goto bad;
        if(textwrite(buf+start, i-start) < 0) goto bad;
        if(textwrite("\033[0m", 4) < 0) goto bad;
        column += i-start;
        if(row == 0 || (row >= 2 && row <= 7)){
          while(column < 30){
            if(textwrite(" ", 1) < 0) goto bad;
            column++;
          }
        }
        column = 0;
        field(row++);
        if(textwrite("\n", 1) < 0) goto bad;
        start = i+1;
      }
      if(textwrite(buf+start, n-start) < 0) goto bad;
      column += n-start;
    }
  }
  if(n < 0) goto bad;
  close(fd);
  return 0;
bad:
  if(fd >= 0) close(fd);
  printf(2, "pfetch: cannot display logo\n");
  return 1;
}
