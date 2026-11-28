/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <errno.h>
#include <sys/resource.h>
extern int p9_result(int,int);
extern int raw_rlimit(int,int,void *) __asm__("rlimit");
int getrlimit(int resource, struct rlimit *r)
{
  if(!r){errno=EFAULT;return -1;}
  struct p9_rlimit value;
  if(p9_result(raw_rlimit(resource,0,&value),EINVAL)<0)return -1;
  r->rlim_cur=value.cur;r->rlim_max=value.max;return 0;
}
int setrlimit(int resource, const struct rlimit *r)
{
  if(!r){errno=EFAULT;return -1;}
  struct p9_rlimit value={r->rlim_cur,r->rlim_max};
  return p9_result(raw_rlimit(resource,1,&value),EINVAL);
}
int getdtablesize(void)
{
  struct rlimit r;
  return getrlimit(RLIMIT_NOFILE,&r)<0?-1:(int)r.rlim_cur;
}
