/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "user.h"
#include "p9records.h"
#include "param.h"
#include "ext2.h"

int statvfs(const char *, struct p9_fsstat *);

static int inodes, kib = 1, portable, human;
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

static char *
number(char *end, uint n)
{
  *--end=0;
  do { *--end='0'+n%10; n/=10; } while(n);
  return end;
}

static void
column(const char *s, int width)
{
  char padding[14];
  int n=width-(int)strlen(s)+1;
  if(n<1)n=1;
  memset(padding,' ',n);
  padding[n]=0;
  printf(1,"%s%s",s,padding);
}

static void
amount(uint n, uint scale)
{
  char buf[20], *p;
  if(human && !inodes){
    const char *units="KMGTPE";
    unsigned long long value=(unsigned long long)n*scale;
    unsigned int unit=0, remainder=0;
    while(value>=1024 && unit<5){
      remainder=value&1023;
      value>>=10;
      unit++;
    }
    char *end=buf+sizeof(buf);
    *--end=0;
    *--end=units[unit];
    if(unit && value<10){
      *--end='0'+(remainder*10)/1024;
      *--end='.';
    }
    char digits[12];
    char *start=number(digits+sizeof(digits),(uint)value);
    p=start+strlen(start);
    while(p>start) *--end=*--p;
    column(end,12);
    return;
  }
  column(number(buf+sizeof(buf),n*scale),12);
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
  char capacity[12];
  char *p=number(capacity+sizeof(capacity)-1,percent(used,avail));
  capacity[sizeof(capacity)-2]='%';
  capacity[sizeof(capacity)-1]=0;
  column(name,10);
  amount(total,scale);
  amount(used,scale);
  amount(avail,scale);
  column(p,8);
  printf(1,"%s\n",mount);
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
      else if(*p == 'k'){ kib = 1; units = 1; human=0; }
      else if(*p == 'h'){ human=1; kib=1; units=1; }
      else if(*p == 'P') portable = 1;
      else if(*p == 'b'){ kib = 0; units = 1; human=0; }
      else { printf(2, "usage: df [-bhiklP] [path ...]\n"); return 2; }
    }
  }
  if(portable){human=0;if(!units)kib=0;}
  column("Filesystem",10);
  column(inodes ? "Inodes" : human ? "Size" : kib ? "1024-blocks" : "512-blocks",12);
  column("Used",12);
  column("Available",12);
  column(inodes ? "IUse%" : "Capacity",8);
  printf(1,"Mounted on\n");
  if(i == argc){
    bad |= show("/", 1);
    bad |= show("/ext2", 1);
    bad |= show("/mnt", 1);
  } else for(; i < argc; i++) bad |= show(argv[i], 0);
  return bad;
}
