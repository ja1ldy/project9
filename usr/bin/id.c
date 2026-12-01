/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "account.h"

int
main(void)
{
  struct account_info info;
  int uid = getuid();
  uint groups[ACCOUNT_GROUPS];
  int n = getgroups(ACCOUNT_GROUPS, groups);

  if(accountinfo(uid, &info) == 0)
    printf(1, "uid=%d(%s) gid=%d home=%s shell=/bin/sh", uid, info.name, getgid(), info.home);
  else
    printf(1, "uid=%d gid=%d", uid, getgid());
  if(getruid() != uid)
    printf(1, " ruid=%d", getruid());
  if(getrgid() != getgid())
    printf(1, " rgid=%d", getrgid());
  if(n > 0){
    printf(1, " groups=");
    for(int i = 0; i < n; i++)
      printf(1, "%s%d", i ? "," : "", groups[i]);
  }
  printf(1, "\n");
  exit();
}
