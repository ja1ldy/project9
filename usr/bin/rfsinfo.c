/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "user.h"
#include "p9records.h"

int statvfs(const char *, struct p9_fsstat *);

int
main(int argc, char **argv)
{
  struct p9_fsstat s;
  const char *path = argc == 2 ? argv[1] : "/";

  if(argc > 2){
    printf(2, "usage: rfsinfo [path]\n");
    return 2;
  }
  if(statvfs(path, &s) < 0 || !(s.flags & P9_ST_RFS)){
    printf(2, "rfsinfo: %s: not an accessible RockFS volume\n", path);
    return 1;
  }
  printf(1, "RockFS version: %d\n", s.flags & P9_ST_RFS_METADATA ? 2 : 1);
  printf(1, "block size: %u\nblocks: %u\nfree blocks: %u\n", s.bsize, s.blocks, s.bfree);
  printf(1, "inodes: %u\nfree inodes: %u\n", s.files, s.ffree);
  printf(1, "metadata checksums: %s\n", s.flags & P9_ST_RFS_METADATA ? "enabled" : "primary only");
  printf(1, "redundant primary: %s\n", s.flags & P9_ST_RFS_BACKUP ? "enabled" : "not present");
  printf(1, "sector checksums: %s\n", s.flags & P9_ST_RFS_BLOCKCRC ? "enabled" : "not present");
  printf(1, "mount: %s%s%s%s\n", s.flags & P9_ST_RDONLY ? "read-only" : "read-write",
         s.flags & P9_ST_NOSUID ? " nosuid" : "", s.flags & P9_ST_NODEV ? " nodev" : "",
         s.flags & P9_ST_NOEXEC ? " noexec" : "");
  return 0;
}
