/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "p9abi.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("credential test failed at " #x);abort();} } while(0)

int main(void)
{
  static struct proc p, other;
  static char args[PROCARGV_MAX];
  p.argvdata = args;
  p.argvlen = 5;
  memset(args, 'x', sizeof(args));
  CHECK(creduniform(&p));
  CHECK(credset(&p, 1, 10, 11, 12, CRED_RES) == 0);
  CHECK(p.rgid == 10 && p.gid == 11 && p.sgid == 12);
  CHECK(credset(&p, 0, 100, 101, 0, CRED_RES) == 0);
  CHECK(p.ruid == 100 && p.uid == 101 && p.suid == 0);
  CHECK(p.credchanged && !p.argvlen && !args[0] && !args[sizeof(args)-1]);
  CHECK(!creduniform(&p));
  CHECK(credset(&p, 0, 100, 102, 0, CRED_RES) == -P9_EPERM);
  CHECK(p.ruid == 100 && p.uid == 101 && p.suid == 0);
  CHECK(credset(&p, 0, -1, -1, -2, CRED_RES) == -P9_EINVAL);
  CHECK(credset(&p, 0, -1, 0, -1, CRED_RES) == 0 && !p.uid);
  CHECK(credset(&p, 0, -1, 100, -1, CRED_POSIX) == 0);
  CHECK(p.ruid == 100 && p.uid == 100 && p.suid == 100 && p.gid == 11);
  CHECK(credset(&p, 0, -1, 0, -1, CRED_POSIX) == -P9_EPERM);
  CHECK(credset(&p, 1, -1, 12, -1, CRED_POSIX) == 0 && p.gid == 12);
  CHECK(credset(&p, 1, -1, 0, -1, CRED_RES) == -P9_EPERM);
  CHECK(credset(&p, 1, 10, 10, 10, CRED_RES) == 0 && creduniform(&p));
  CHECK(credset(&p, 0, -1, -1, -1, CRED_RES) == 0);
  other.ruid = 200; other.uid = 300; other.suid = 100;
  CHECK(credsignal(&p, &other));
  other.suid = 200; other.uid = 100;
  CHECK(!credsignal(&p, &other));
  p.ruid = 200;
  CHECK(credsignal(&p, &other));
  p.ruid = p.uid = p.suid = 0;
  p.rgid = p.gid = p.sgid = 0;
  CHECK(credset(&p, 0, -1, 123, -1, CRED_LEGACY) == 0);
  CHECK(p.ruid == 123 && p.uid == 123 && p.suid == 123 && p.gid == 123 &&
        p.rgid == 123 && p.sgid == 123);
  other = p;
  other.credchanged = 0;
  CHECK(credinspect(&p, &other) && credinspect(&p, &p));
  other.credchanged = 1;
  CHECK(!credinspect(&p, &other) && credinspect(&other, &other));
  other.credchanged = 0;
  other.suid = 0;
  CHECK(!credinspect(&p, &other));
  other.suid = other.uid = other.ruid = 124;
  CHECK(!credinspect(&p, &other));
  other = p;
  other.credchanged = 0;
  other.ngroups = 1;
  other.groups[0] = 9;
  CHECK(!credinspect(&p, &other));
  p.ngroups = 1;
  p.groups[0] = 9;
  CHECK(credinspect(&p, &other));
  other.groups[0] = 10;
  CHECK(!credinspect(&p, &other));
  other.groups[0] = 9;
  other.gid = 1;
  CHECK(!credinspect(&p, &other));
  puts("credential inspection isolation and same-identity tests passed");
  puts("credential transitions atomic rejection signal permissions and legacy compatibility tests passed");
  return 0;
}
