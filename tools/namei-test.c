/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "stat.h"
#include "mode.h"
#include "file.h"
#include "ext2.h"
#ifdef P9_LEGACY_ROOT
#define ROOTINO 1
#endif

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("namei test failed at " #x);abort();} } while(0)

enum { ROOT, DIR, FILE, REL, ABS, LOOP, MALFORMED, SLASH, MOUNT, LONG, COUNT };
static struct inode nodes[COUNT];
static int locked[COUNT];
static struct proc p;
static char scratch[PGSIZE], longname[P9_NAME_BUFSIZE];
static int allocated, failalloc, failread;

struct proc *myproc(void){return &p;}
struct inode *idup(struct inode *ip){CHECK(ip);ip->ref++;return ip;}
struct inode *iget(uint dev,uint inum){CHECK(dev==ROOTDEV&&inum==ROOTINO);return idup(&nodes[ROOT]);}
void iput(struct inode *ip){CHECK(ip->ref>0&&!locked[ip-nodes]);ip->ref--;}
void ilock(struct inode *ip){CHECK(ip->ref>0&&!locked[ip-nodes]);locked[ip-nodes]=1;}
void iunlock(struct inode *ip){CHECK(locked[ip-nodes]);locked[ip-nodes]=0;}
void iunlockput(struct inode *ip){iunlock(ip);iput(ip);}
int inodeaccessid(struct inode *ip,int need,int real){CHECK(locked[ip-nodes]&&need==M_EXEC);return !(real&&ip==&nodes[DIR]);}
char *kalloc(void){CHECK(!allocated);if(failalloc)return 0;allocated=1;return scratch;}
void kfree(char *page){CHECK(page==scratch&&allocated);allocated=0;}

static int
eq(const char *a,const char *b)
{
  return strlen(a)==strlen(b)&&!memcmp(a,b,strlen(a));
}

struct inode *
dirlookup(struct inode *dp,char *name,uint *off)
{
  (void)off;
  CHECK(locked[dp-nodes]);
  if(eq(name,"."))return idup(dp);
  if(eq(name,".."))return idup(&nodes[ROOT]);
  if(dp==&nodes[ROOT]){
    if(eq(name,"dir"))return idup(&nodes[DIR]);
    if(eq(name,"rel"))return idup(&nodes[REL]);
    if(eq(name,"abs"))return idup(&nodes[ABS]);
    if(eq(name,"loop"))return idup(&nodes[LOOP]);
    if(eq(name,"bad"))return idup(&nodes[MALFORMED]);
    if(eq(name,"slash"))return idup(&nodes[SLASH]);
    if(eq(name,"ext2"))return idup(&nodes[MOUNT]);
    /* simulate the legacy directory comparison truncating long input */
    if(!memcmp(name,"abcdefghijklmn",14))return idup(&nodes[FILE]);
  }
  if(dp==&nodes[DIR]&&eq(name,"file"))return idup(&nodes[FILE]);
  if(dp==&nodes[MOUNT]&&eq(name,longname))return idup(&nodes[LONG]);
  return 0;
}

static const char malformed[]={'d','i','r',0,'x'};
static const char *targets[COUNT]={[REL]="dir",[ABS]="/dir/file",[LOOP]="loop",[MALFORMED]=malformed,[SLASH]="dir/file/"};
int
readi(struct inode *ip,char *dst,uint off,uint n)
{
  CHECK(locked[ip-nodes]&&!off&&n==ip->size&&targets[ip-nodes]);
  if(failread)return -1;
  memmove(dst,targets[ip-nodes],n);
  return n;
}

#include "../fs/namei.inc"

static void
expect(struct inode *ip,int index)
{
  CHECK(ip==(index<0?0:&nodes[index]));
  if(ip)iput(ip);
  for(int i=0;i<COUNT;i++)CHECK(nodes[i].ref==(i==ROOT)&&!locked[i]);
  CHECK(!allocated);
}

int
main(void)
{
  char name[P9_NAME_BUFSIZE], path[P9_PATH_MAX+1];
  for(int i=0;i<COUNT;i++){
    nodes[i].dev=ROOTDEV;
    nodes[i].type=T_FILE;
    if(targets[i]){
      nodes[i].flags=I_SYMLINK;
      nodes[i].size=i==MALFORMED?sizeof(malformed):strlen(targets[i]);
    }
  }
  nodes[ROOT].type=nodes[DIR].type=nodes[MOUNT].type=T_DIR;
  nodes[MOUNT].dev=nodes[LONG].dev=EXT2DEV;
  nodes[ROOT].ref=1;p.cwd=&nodes[ROOT];
  memset(longname,'a',P9_NAME_MAX);longname[P9_NAME_MAX]=0;
  expect(namei("/"),ROOT);
  expect(namei("//dir///file"),FILE);
  expect(namei("rel/file"),FILE);
  expect(namei("abs"),FILE);
  expect(nameinofollow("abs"),ABS);
  expect(namei("dir/../rel/"),DIR);
  expect(namei("dir/file/"),-1);
  expect(namei("abs/"),-1);
  expect(namei("slash"),-1);
  expect(nameinofollow("abs/"),-1);
  expect(namei("loop"),-1);
  expect(namei("bad"),-1);
  expect(nameireal("dir/file"),-1);
  failalloc=1;expect(namei("rel/file"),-1);failalloc=0;
  failread=1;expect(namei("rel/file"),-1);failread=0;
  expect(nameiparent("rel/file/",name),DIR);CHECK(eq(name,"file"));
  expect(namei(""),-1);
  memset(path,'/',P9_PATH_MAX-1);path[P9_PATH_MAX-1]=0;
  expect(namei(path),ROOT);
  path[P9_PATH_MAX-1]='/';path[P9_PATH_MAX]=0;
  expect(namei(path),-1);
  memmove(path,"/ext2/",6);memmove(path+6,longname,P9_NAME_MAX+1);
  expect(namei(path),LONG);
  path[6+P9_NAME_MAX]='a';path[7+P9_NAME_MAX]=0;
  expect(namei(path),-1);
#ifdef P9_LEGACY_ROOT
  expect(namei("abcdefghijklmn"),FILE);
  expect(namei("abcdefghijklmno"),-1);
  expect(nameiparent("abcdefghijklmno",name),-1);
#endif
  puts("path resolver length boundaries malformed links trailing slashes and failure cleanup tests passed");
  return 0;
}
