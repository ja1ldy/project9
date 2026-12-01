/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../fs/fs.c"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("inodepool test failed at " #x);abort();} } while(0)
#define PER_PAGE NELEM(((struct inodepage*)0)->entries)
#define TEST_PAGES ((NINODE_ACTIVE + PER_PAGE - 1) / PER_PAGE)
static char storage[TEST_PAGES][PGSIZE] __attribute__((aligned(PGSIZE)));
static int busy[TEST_PAGES], used, fail;
static int allocations, drops, inserts, lookup_result;
static uint nextinum, lookup_inum;

void initlock(struct spinlock *l,char *name){l->name=name;l->locked=0;}
void acquire(struct spinlock *l){CHECK(!l->locked);l->locked=1;}
void release(struct spinlock *l){CHECK(l->locked);l->locked=0;}
void initsleeplock(struct sleeplock *l,char *name){l->name=name;l->locked=0;}
void acquiresleep(struct sleeplock *l){CHECK(!l->locked);l->locked=1;}
void releasesleep(struct sleeplock *l){CHECK(l->locked);l->locked=0;}
int holdingsleep(struct sleeplock *l){return l->locked;}
void panic(const char *s){puts(s);abort();}
void kassert_fail(const char *s,const char *file,int line){(void)file;(void)line;panic(s);}
char *kalloc(void)
{
  if(fail) return 0;
  for(int i=0;i<TEST_PAGES;i++) if(!busy[i]){
    busy[i]=1;used++;memset(storage[i],0xa5,PGSIZE);return storage[i];
  }
  return 0;
}
void kfree(char *v)
{
  for(int i=0;i<TEST_PAGES;i++) if(v==storage[i]){
    CHECK(busy[i]);busy[i]=0;used--;return;
  }
  abort();
}
uint ext2host(uint dev){(void)dev;return 0;}
static uint alloc(uint dev,short type)
{
  (void)type;
  CHECK(icache.lifetime.locked&&inodebusy(dev));
  allocations++;
  return nextinum;
}
static void drop(struct inode *ip)
{
  CHECK(ip->retiring&&ip->lock.locked&&icache.lifetime.locked);
  CHECK(!iget(ip->dev,ip->inum));
  drops++;
}
static int lookup(struct inode *dp,const char *name,uint *inum,uint *off)
{
  (void)dp;(void)name;(void)off;
  *inum=lookup_inum;
  return lookup_result;
}
static int insert(struct inode *dp,const char *name,uint inum)
{
  (void)dp;(void)name;(void)inum;inserts++;return 0;
}
static const struct fsops ops={.alloc=alloc,.drop=drop,.lookup=lookup,.insert=insert};
const struct fsops *vfs_ops(uint dev){(void)dev;return &ops;}

int main(void)
{
  struct inode *ip,*out,*nodes[NINODE_ACTIVE];
  struct inode dir={.dev=ROOTDEV,.inum=99,.type=T_DIR};
  iinit();
  fail=1;CHECK(!iget(ROOTDEV,2)&&!used);
  CHECK(!ialloc(ROOTDEV,T_FILE)&&!allocations&&!icache.lifetime.locked);
  lookup_result=1;lookup_inum=5;
  CHECK(dirlookup_checked(&dir,"exists",0,&out)==-P9_ENOMEM&&!out);
  CHECK(dirlink(&dir,"exists",7)<0&&!inserts);
  lookup_result=-1;
  CHECK(dirlookup_checked(&dir,"bad",0,&out)==-P9_EIO&&!out);
  CHECK(dirlink(&dir,"bad",7)<0&&!inserts);
  lookup_result=0;
  CHECK(dirlookup_checked(&dir,"absent",0,&out)==0&&!out);
  CHECK(dirlink(&dir,"absent",7)==0&&inserts==1);
  fail=0;
  nextinum=0;CHECK(!ialloc(ROOTDEV,T_FILE)&&allocations==1&&!used);
  nextinum=2;ip=ialloc(ROOTDEV,T_FILE);
  CHECK(ip&&ip->ref==1&&ip->inum==2&&!ip->valid&&inodebusy(ROOTDEV));
  CHECK(iget(ROOTDEV,2)==ip&&idup(ip)==ip&&ip->ref==3);
  iput(ip);iput(ip);CHECK(ip->ref==1&&used==1);
  ip->valid=1;ip->nlink=0;iput(ip);
  CHECK(drops==1&&!used&&!inodebusy(ROOTDEV)&&!icache.lifetime.locked);
  ip=ialloc(ROOTDEV,T_FILE);CHECK(ip&&ip->ref==1&&!ip->valid&&!ip->retiring);
  iput(ip);CHECK(!used);
  for(int i=0;i<NINODE_ACTIVE;i++){
    nodes[i]=iget(ROOTDEV,i+1);CHECK(nodes[i]&&nodes[i]->inum==i+1);
  }
  CHECK(icache.used==NINODE_ACTIVE&&!iget(ROOTDEV,NINODE_ACTIVE+1));
  int before=allocations;
  CHECK(!ialloc(ROOTDEV,T_FILE)&&allocations==before);
  CHECK(iget(ROOTDEV,1)==nodes[0]&&nodes[0]->ref==2);
  iput(nodes[0]);
  lookup_result=1;lookup_inum=NINODE_ACTIVE+1;
  CHECK(dirlookup_checked(&dir,"exists",0,&out)==-P9_ENOMEM&&!out);
  CHECK(dirlink(&dir,"exists",7)<0&&inserts==1);
  for(int i=0;i<NINODE_ACTIVE;i++) iput(nodes[i]);
  CHECK(!used&&!icache.used&&!icache.pages&&!inodebusy(ROOTDEV));
  ip=iget(ROOTDEV,2);CHECK(ip);iput(ip);CHECK(!used);
  puts("inode pool allocation failure lookup errors disk reservation reference reuse and reclamation tests passed");
  return 0;
}
