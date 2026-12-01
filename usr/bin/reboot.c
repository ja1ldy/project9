/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "reboot.h"
#include "p9abi.h"
#include "p9records.h"

int statvfs(const char *, struct p9_fsstat *);

int
main(int argc, char **argv)
{
  (void)argv;
  if(argc != 1){
    printf(2, "usage: reboot\n");
    return 2;
  }
  struct p9_fsstat fs;
  int status = getuid()==0 ? statvfs("/", &fs) : -P9_EPERM;
  if(status == -P9_ENOSYS || (status == 0 && !(fs.flags&P9_ST_RDONLY))){
    int pid=fork();
    if(pid==0){char *args[]={"randomseed","-s",0};exec("/bin/randomseed",args);exit();}
    if(pid>0)wait();
  }
  int error = reboot(RB_REBOOT);
  printf(2, "reboot: %s\n", error == -P9_EIO ?
         "disk I/O failed while synchronizing" : error == -P9_EBUSY ?
         "filesystem is busy" : "root permission required");
  return 1;
}
