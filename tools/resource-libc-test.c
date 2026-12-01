/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <errno.h>
#include <sys/resource.h>

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("resource libc test failed at " #x);abort();} } while(0)

int errno;
static int result;
static struct p9_rlimit last;

/* model the legacy libc result translator and inject raw syscall returns */
int
p9_result(int value, int legacy_error)
{
  if(value >= 0)
    return value;
  errno = value == -1 ? legacy_error : -value;
  return -1;
}

int
rlimit(int resource, int set, void *arg)
{
  struct p9_rlimit *r = arg;
  CHECK(resource == RLIMIT_NPROC || resource == RLIMIT_NOFILE);
  if(set)
    last = *r;
  else if(result == 0)
    *r = last;
  return result;
}

int
main(void)
{
  struct rlimit r = {2, 3};
  int resources[] = {RLIMIT_NPROC, RLIMIT_NOFILE};

  for(unsigned i = 0; i < sizeof(resources)/sizeof(resources[0]); i++){
    int resource = resources[i];
    result = -P9_EPERM;
    CHECK(setrlimit(resource, &r) == -1 && errno == EPERM);
    result = -P9_EINVAL;
    CHECK(setrlimit(resource, &r) == -1 && errno == EINVAL);
    result = -P9_EFAULT;
    CHECK(setrlimit(resource, &r) == -1 && errno == EFAULT);
    CHECK(setrlimit(resource, 0) == -1 && errno == EFAULT);
    result = 0;
    CHECK(setrlimit(resource, &r) == 0 && last.cur == 2 && last.max == 3);
    struct rlimit out = {0, 0};
    CHECK(getrlimit(resource, &out) == 0 && out.rlim_cur == 2 && out.rlim_max == 3);
    result = -P9_EINVAL;
    CHECK(getrlimit(resource, &out) == -1 && errno == EINVAL);
    result = -P9_EFAULT;
    CHECK(getrlimit(resource, &out) == -1 && errno == EFAULT);
    CHECK(getrlimit(resource, 0) == -1 && errno == EFAULT);
  }
  puts("libc resource limit errno translation tests passed");
  return 0;
}
