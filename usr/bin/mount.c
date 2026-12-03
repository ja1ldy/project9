/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "diskuser.h"
#include "p9records.h"

int statvfs(const char *, struct p9_fsstat *);

static int
show(void)
{
  const char *paths[]={"/","/ext2","/mnt"};
  struct p9_fsstat fs;
  uint seen=0;
  for(int i=0;i<3;i++){
    if(statvfs(paths[i],&fs)<0){
      if(!i){printf(2,"mount: cannot read root filesystem statistics\n");return 1;}
      continue;
    }
    if(fs.fsid<32){
      if(seen&(1U<<fs.fsid))continue;
      seen|=1U<<fs.fsid;
    }
    printf(1,"%s on %s (%s, %s)\n",i?i==1?"ext2":"install":"root",paths[i],
      fs.flags&P9_ST_RFS?"rockfs":"ext2",fs.flags&P9_ST_RDONLY?"read-only":"read-write");
  }
  return 0;
}

int
main(int argc, char **argv)
{
  int id;

  if(argc==1)return show();
  if(argc != 3 || (id = diskid(argv[1], 1)) < 0 || strcmp(argv[2], "/mnt")){
    printf(2, "usage: mount [partition /mnt]\n");
    return 2;
  }
  if(installmount(id, 0) < 0){
    printf(2, "mount: requires an unused /mnt and a clean authorized partition in the live session\n");
    return 1;
  }
  return 0;
}
