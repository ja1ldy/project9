/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <setjmp.h>
#define main init_main
#define open mock_open
#define close mock_close
#define dup2 mock_dup2
#define fork mock_fork
#define exec mock_exec
#define exit mock_exit
#define umask mock_umask
#define printf mock_printf
#define readlink mock_readlink
#define statx mock_statx
#define fstatx mock_fstatx
#include "../usr/init/init.c"
#undef main
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
extern int dprintf(int, const char *, ...);
#define CHECK(x) do { if(!(x)){ dprintf(2, "scenario %d child %d line %d: %s\n", scenario, child, __LINE__, #x); abort(); } } while(0)

static int scenario, child, created, mask, warnings, closed, redirects, started;
static jmp_buf done;

int mock_readlink(const char *path, char *buf, int n)
{
  (void)buf; (void)n;
  CHECK(!strcmp(path, "/var"));
  return scenario == 4 ? 1 : -1;
}
int statx(const char *path, struct statx *st)
{
  CHECK(!strcmp(path, "/var"));
  memset(st, 0, sizeof *st);
  st->st.type = T_DIR;
  st->mode = scenario == 5 ? 0777 : 0755;
  return 0;
}
int fstatx(int fd, struct statx *st)
{
  CHECK(fd == 4);
  memset(st, 0, sizeof *st);
  st->st.type = scenario == 6 ? T_DEV : T_FILE;
  st->st.nlink = scenario == 7 ? 2 : 1;
  st->uid = scenario == 8 ? 1000 : 0;
  st->mode = scenario == 9 ? 0644 : 0600;
  return scenario == 10 ? -1 : 0;
}
int mock_open(const char *path, int flags)
{
  if(!strcmp(path, "/dev/null")){
    CHECK(flags == (O_RDWR | O_NOFOLLOW));
    return scenario == 11 ? -1 : 3;
  }
  if(!strcmp(path, "/etc/rc")){
    CHECK(child && redirects == 3 && flags == O_RDONLY);
    return scenario == 12 ? -1 : 5;
  }
  CHECK(!strcmp(path, "/var/rc.log"));
  CHECK(scenario != 4 && scenario != 5);
  if(flags & O_CREATE){
    CHECK(flags == (O_WRONLY | O_APPEND | O_CREATE | O_EXCL | O_NOFOLLOW));
    CHECK(mask == 077);
    created++;
    return scenario == 3 ? -1 : 4;
  }
  CHECK(flags == (O_WRONLY | O_APPEND | O_NOFOLLOW | O_NONBLOCK));
  return scenario == 2 || scenario == 3 ? -1 : 4;
}
int mock_umask(int next)
{
  int old = mask;
  mask = next;
  return old;
}
int mock_close(int fd)
{
  CHECK(fd >= 3 && fd <= 5 && !(closed & (1 << fd)));
  closed |= 1 << fd;
  return 0;
}
int mock_dup2(int old, int new)
{
  CHECK(child && new == redirects && old == (new == 0 || (scenario >= 3 && scenario <= 10) ? 3 : 4));
  if(scenario == 13 && new == 1)
    return -1;
  redirects++;
  return new;
}
int mock_fork(void) { return scenario == 14 ? -1 : child ? 0 : 99; }
int mock_exec(char *path, char **args)
{
  CHECK(child && redirects == 3 && (closed & 8));
  if(scenario == 12)
    CHECK(!strcmp(path, "/bin/netstart") && !strcmp(args[0], "netstart"));
  else
    CHECK(!strcmp(path, "/bin/sh") && !strcmp(args[1], "/etc/rc") && (closed & 32));
  started++;
  longjmp(done, 1);
}
int mock_exit(void) { longjmp(done, 2); }
void mock_printf(int fd, const char *fmt, ...) { (void)fmt; CHECK(!redirects && fd == 2); warnings++; }

int main(void)
{
  for(scenario = 1; scenario <= 14; scenario++){
    for(child = 0; child <= 1; child++){
      if(child && (scenario == 11 || scenario == 14))
        continue;
      created = warnings = closed = redirects = started = 0;
      mask = 022;
      int result = setjmp(done);
      if(!result)
        start_services();
      CHECK(mask == 022 && created == (scenario == 2 || scenario == 3));
      CHECK(warnings == ((scenario >= 3 && scenario <= 11) || scenario == 14));
      if(scenario == 11){
        CHECK(!closed && !redirects && !started && !result);
        continue;
      }
      CHECK(closed & 8);
      CHECK(!!(closed & 16) == (scenario != 3 && scenario != 4 && scenario != 5));
      CHECK(started == (child && scenario != 13));
      CHECK(result == (child ? scenario == 13 ? 2 : 1 : 0));
      CHECK(redirects == (child ? scenario == 13 ? 1 : 3 : 0));
    }
  }
  puts("startup service log safety and console detachment tests passed");
  return 0;
}
