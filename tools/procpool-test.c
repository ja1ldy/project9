/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("procpool test failed at " #x);abort();} } while(0)
#define TEST_PAGES (NPROC * 2)
static char storage[TEST_PAGES][PGSIZE] __attribute__((aligned(PGSIZE)));
static int busy[TEST_PAGES], used, failafter = -1;
static struct proc *slots[NPROC];
static int limit;

void kassert_fail(const char *s, const char *file, int line)
{
  (void)file; (void)line;
  puts(s); abort();
}

char *kalloc(void)
{
  if(!failafter) return 0;
  if(failafter > 0) failafter--;
  for(int i=0;i<TEST_PAGES;i++) if(!busy[i]){
    busy[i]=1; used++;
    memset(storage[i], 0xa5, PGSIZE);
    return storage[i];
  }
  return 0;
}

void kfree(char *v)
{
  for(int i=0;i<TEST_PAGES;i++) if(v==storage[i]){
    CHECK(busy[i]); busy[i]=0; used--; return;
  }
  abort();
}

int main(void)
{
  struct proc *root, *user, *p, *q;
  int cursor, seen;

  failafter=0; CHECK(!procreserve(slots,&limit,0)&&!used&&!slots[0]);
  failafter=1; CHECK(!procreserve(slots,&limit,0)&&!used&&!slots[0]&&!limit);
  failafter=-1;
  root=procreserve(slots,&limit,0);
  CHECK(root&&used==2&&root->state==EMBRYO&&root->uid==0&&root->slot==0);
  CHECK(root->procsoft==NPROC_UID&&root->prochard==NPROC_UID);
  CHECK(!root->argvdata[0]&&!root->argvdata[PROCARGV_MAX-1]&&!root->fpstate[0]);
  CHECK((uptr)root->fpstate%XSTATE_ALIGN==0&&(uptr)root->fpsignal%XSTATE_ALIGN==0);
  user=procreserve(slots,&limit,root);
  CHECK(user&&used==4&&limit==2);
  user->uid=user->ruid=user->suid=1000; user->gid=user->rgid=user->sgid=1001; user->procsoft=2; user->prochard=3;
  p=procreserve(slots,&limit,user);
  CHECK(p&&p->uid==1000&&p->ruid==1000&&p->suid==1000&&p->gid==1001&&p->rgid==1001&&p->sgid==1001&&p->procsoft==2&&p->prochard==3);
  CHECK(!procreserve(slots,&limit,user)&&used==6);
  user->uid = 1002;
  CHECK(!procreserve(slots,&limit,user)&&used==6);
  user->uid = 1000;
  p->state=ZOMBIE;
  CHECK(!procreserve(slots,&limit,user));
  procslotfree(slots,&limit,p);
  q=procreserve(slots,&limit,user); CHECK(q&&q->slot==2&&used==6);
  procslotfree(slots,&limit,q);
  CHECK(limit==2);
  cursor=2; CHECK(!procslotnext(slots,&cursor,limit)&&cursor==2);
  user->procsoft=NPROC; user->prochard=NPROC;
  for(int i=2;i<NPROC-NPROC_RESERVE;i++) CHECK(procreserve(slots,&limit,user));
  CHECK(!procreserve(slots,&limit,user)&&used==2*(NPROC-NPROC_RESERVE));
  for(int i=NPROC-NPROC_RESERVE;i<NPROC;i++) CHECK(procreserve(slots,&limit,root));
  CHECK(!procreserve(slots,&limit,root)&&used==TEST_PAGES);
  CHECK(limit==NPROC);
  procslotfree(slots,&limit,slots[2]);
  CHECK(limit==NPROC);
  q=procreserve(slots,&limit,root);
  CHECK(q&&q->slot==2&&limit==NPROC);
  cursor=0; seen=0;
  while((p=procslotnext(slots,&cursor,limit))){
    CHECK(p->slot==seen++);
    procslotfree(slots,&limit,p);
  }
  CHECK(seen==NPROC&&!used&&!limit);
  cursor=0; CHECK(!procslotnext(slots,&cursor,limit));
  puts("process pool allocation rollback uid quotas root reserve bounded iteration and reclamation tests passed");
  return 0;
}
