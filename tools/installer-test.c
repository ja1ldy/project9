/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <stdio.h>
#include <curses.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "diskctl.h"

int
diskctl(int op, int id, int sector, int n, void *buf)
{
  (void)sector;
  (void)n;
  if(op == DC_BOOT){
    *(struct diskboot *)buf = (struct diskboot){128, 1, 1};
    return 0;
  }
  if(op != DC_INFO || id > 2) return -1;
  unsigned int sectors = id == 1 && getenv("P9_TEST_LARGE") ? 20000000U : 262144U;
  *(struct diskinfo *)buf = (struct diskinfo){sectors, 0, 0,
    id == 0 ? DC_BOOT_DISK | DC_READY : id == 1 ? DC_READY : 0, DC_ATA, id};
  return 0;
}

extern void _nc_keep_tic_dir(const char *);
SCREEN *__real_newterm(const char *, FILE *, FILE *);
SCREEN *__wrap_newterm(const char *type, FILE *out, FILE *in)
{
  const char *dir = getenv("P9_TEST_TERMINFO");
  if(!dir || !*dir) abort();
  _nc_keep_tic_dir(dir);
  return __real_newterm(type, out, in);
}

uid_t __wrap_getuid(void) { return 0; }
int __wrap_chdir(const char *path) { (void)path; return 0; }

FILE *__real_fopen(const char *, const char *);
FILE *
__wrap_fopen(const char *path, const char *mode)
{
  if(!strcmp(path, "/mnt/etc/doas.conf")) return __real_fopen(getenv("P9_TEST_POLICY"), mode);
  if(strcmp(path, "/mnt/etc/hostname")){
    if(!strcmp(mode,"r") || !strcmp(mode,"rb"))return __real_fopen(path,mode);
    abort();
  }
  return __real_fopen(getenv("P9_TEST_HOST"), mode);
}

int
__wrap_execve(const char *path, char *const args[], char *const env[])
{
  const char *fail = getenv("P9_TEST_FAIL");
  (void)env;
  dprintf(1, "EXEC %s", path);
  for(int i = 1; args[i]; i++) dprintf(1, " %s", args[i]);
  dprintf(1, "\n");
  _exit(fail && *fail && strstr(path, fail) ? 1 : 0);
}

#include "account.h"
int account(int op, const char *name, const char *gid, const char *password)
{
  if(!(op & ACCOUNT_TARGET) || strlen(password) < ACCOUNT_MIN_PASSWORD) abort();
  if((op & ~ACCOUNT_TARGET) == ACCOUNT_SETUP && !strcmp(name, "root") && !strcmp(password, "root-test-password")) { puts("ACCOUNT ROOT"); return 0; }
  if((op & ~ACCOUNT_TARGET) == ACCOUNT_ADD && !strcmp(name, "alice") && !strcmp(gid, "7350") && !strcmp(password, "user-test-password")) { puts("ACCOUNT USER"); return 0; }
  abort();
}
