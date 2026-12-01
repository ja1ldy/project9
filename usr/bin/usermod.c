/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "account.h"
#include "mode.h"
#include "p9records.h"

int
main(int argc, char **argv)
{
  struct p9_pwrecord user;
  uint groups[ACCOUNT_GROUPS], n = 0;
  const char *s;
  if(argc != 4 || strcmp(argv[1], "-G")){
    printf(2, "usage: usermod -G gid[,gid...] user\n");
    return 2;
  }
  if(getuid()){
    printf(2, "usermod: root required\n");
    return 1;
  }
  s = argv[2];
  while(*s){
    uint gid = 0, digits = 0;
    while(*s >= '0' && *s <= '9'){
      uint d = *s++ - '0';
      if(gid > (ID_MAX-d)/10)
        goto invalid;
      gid = gid*10+d;
      digits++;
    }
    if(!digits || n == ACCOUNT_GROUPS || (*s && *s != ','))
      goto invalid;
    for(uint i = 0; i < n; i++)
      if(groups[i] == gid)
        goto invalid;
    groups[n++] = gid;
    if(*s && !*++s)
      goto invalid;
  }
  if(pwlookup(-1, argv[3], &user) < 0 || accountgroups(user.uid, n, groups, 1) < 0){
    printf(2, "usermod: cannot update account\n");
    return 1;
  }
  return 0;
invalid:
  printf(2, "usermod: invalid group list\n");
  return 2;
}
