/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "p9records.h"
#include "param.h"
#include "ext2.h"

int statvfs(const char *, struct p9_fsstat *);

static int inodes, kib = 1, portable;
static uint seen;

static uint
percent(uint used, uint avail)
{
  uint total = used+avail;
  if(!total) return 0;
  // avoid overflow when scaling large counters
  uint q = total/100, r = total%100;
  for(uint p = 0; p < 100; p++)
    if(used <= q*p+(r*p)/100) return p;
  return 100;
}

static int
show(const char *path, int automatic)
{
  struct p9_fsstat s;
  if(statvfs(path, &s) < 0){
    if(automatic && strcmp(path, "/")) return 0;
    printf(2, "df: %s: cannot read filesystem statistics\n", path);
    return 1;
  }
  if(automatic && s.fsid < 32 && (seen & (1U<<s.fsid))) return 0;
  if(s.fsid < 32) seen |= 1U<<s.fsid;
  const char *name = s.fsid == ROOTDEV ? "root" :
                     s.fsid == EXT2DEV ? "ext2" :
                     s.fsid == INSTALLDEV ? "install" : "unknown";
  const char *mount = s.fsid == ROOTDEV ? "/" :
                      s.fsid == EXT2DEV ? "/ext2" :
                      s.fsid == INSTALLDEV ? "/mnt" : path;
  uint total = inodes ? s.files : s.blocks;
  uint free = inodes ? s.ffree : s.bfree;
  uint avail = inodes ? s.favail : s.bavail;
  uint used = total-free;
  uint scale = inodes ? 1 : s.bsize/(kib ? 1024 : 512);
  printf(1, "%s\t%u\t%u\t%u\t%u%%\t%s\n", name,
         total*scale, used*scale, avail*scale, percent(used, avail), mount);
  return 0;
}

int
main(int argc, char **argv)
{
  int i = 1, bad = 0, units = 0;
  for(; i < argc && argv[i][0] == '-' && argv[i][1]; i++){
    if(!strcmp(argv[i], "--")){ i++; break; }
    for(char *p = argv[i]+1; *p; p++){
      if(*p == 'i') inodes = 1;
      else if(*p == 'l') { /* all mounted filesystems are local */ }
      else if(*p == 'k'){ kib = 1; units = 1; }
      else if(*p == 'P') portable = 1;
      else if(*p == 'b'){ kib = 0; units = 1; }
      else { printf(2, "usage: df [-biklP] [path ...]\n"); return 2; }
    }
  }
  if(portable && !units) kib = 0;
  printf(1, "Filesystem\t%s\tUsed\tAvailable\t%s\tMounted on\n",
         inodes ? "Inodes" : kib ? "1024-blocks" : "512-blocks",
         inodes ? "IUse%" : "Capacity");
  if(i == argc){
    bad |= show("/", 1);
    bad |= show("/ext2", 1);
    bad |= show("/mnt", 1);
  } else for(; i < argc; i++) bad |= show(argv[i], 0);
  return bad;
}
