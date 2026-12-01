/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../fs/file.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("filepool test failed at " #x);abort();} } while(0)
#define FILES_PER_PAGE (sizeof(((struct filepage*)0)->files) / sizeof(struct file))
#define TEST_PAGES ((NFILE + FILES_PER_PAGE - 1) / FILES_PER_PAGE)
static char storage[TEST_PAGES][PGSIZE] __attribute__((aligned(PGSIZE)));
static int busy[TEST_PAGES], used, fail;
static struct inode node;
void acquire(struct spinlock *l){CHECK(!l->locked);l->locked=1;}
void release(struct spinlock *l){CHECK(l->locked);l->locked=0;}
void panic(const char *s){puts(s);abort();}
char *kalloc(void){
  if(fail)return 0;
  for(int i=0;i<TEST_PAGES;i++)if(!busy[i]){busy[i]=1;used++;return storage[i];}
  return 0;
}
void kfree(char *v){
  for(int i=0;i<TEST_PAGES;i++)if(v==storage[i]){CHECK(busy[i]);busy[i]=0;used--;return;}
  abort();
}
void pipeclose(struct pipe *p,int w){(void)p;(void)w;abort();}
void ptyclose(struct pty *p,int m){(void)p;(void)m;abort();}
void udpclose(struct udp *p){(void)p;abort();}
void localclose(struct local *p){(void)p;abort();}
void begin_op(void){}
void end_op(void){}
void iput(struct inode *p){CHECK(p==&node);}
int main(void)
{
  struct file *f[NFILE];
  fail=1;CHECK(!filealloc()&&!used&&!ftable.used);
  fail=0;
  for(int i=0;i<NFILE;i++){
    f[i]=filealloc();CHECK(f[i]&&f[i]->ref==1&&f[i]->type==FD_NONE);
    for(int j=0;j<i;j++)CHECK(f[j]!=f[i]);
  }
  CHECK(used>1&&ftable.used==NFILE&&!filealloc());
  int pages=used;
  f[0]->type=f[1]->type=FD_INODE;f[0]->ip=f[1]->ip=&node;
  CHECK(filelock(f[0],6)==0&&filelock(f[1],6)==-P9_EAGAIN);
  CHECK(filelock(f[0],8)==0&&filelock(f[1],6)==0);
  CHECK(filedup(f[0])==f[0]&&f[0]->ref==2);
  fileclose(f[0]);CHECK(used==pages&&ftable.used==NFILE&&f[0]->ref==1);
  fileclose(f[0]);CHECK(ftable.used==NFILE-1);
  f[0]=filealloc();CHECK(f[0]&&f[0]->type==FD_NONE&&!f[0]->editlock&&!f[0]->ip);
  for(int i=0;i<NFILE;i++)fileclose(f[i]);
  CHECK(!used&&!ftable.used&&!ftable.pages);
  fail=1;CHECK(!filealloc()&&!used);
  fail=0;f[0]=filealloc();CHECK(f[0]&&used==1);fileclose(f[0]);CHECK(!used);
  puts("file pool allocation exhaustion reference locking and page reclamation tests passed");return 0;
}
