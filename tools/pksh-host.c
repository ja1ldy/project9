/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

/* translate the small shell's raw ABI to host libc for interpreter tests */
#define _GNU_SOURCE
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <pwd.h>
#include "account.h"
#include "p9records.h"

static DIR *directories[1024];

void
p9_host_printf(int fd, const char *format, ...)
{
  va_list args;
  va_start(args, format);
  vdprintf(fd, format, args);
  va_end(args);
}

int p9_host_getcwd(char *out, int size) { return getcwd(out, size) ? 0 : -errno; }
int p9_host_getruid(void) { return getenv("P9_TEST_MISMATCH_UID") ? (getuid() ^ 1) : getuid(); }
int p9_host_getrgid(void) { return getgid(); }
int p9_host_read(int fd, void *buf, int n) { ssize_t r = read(fd, buf, n); return r < 0 ? -errno : (int)r; }
int p9_host_waitpid(int pid, int *status, int options) { int r = waitpid(pid, status, options); return r < 0 ? -errno : r; }
int p9_host_isatty(int fd) { (void)fd; return 0; }
void exitstatus(int status) { _exit(status & 255); }
int send_signal(int pid, int sig) { return kill(pid, sig); }
int forkjob(int mode) { (void)mode; return fork(); }
int jobctlx(int pid, int mode, int *status)
{
  int value, result;
  if(mode == 1 || mode == 3)
    kill(pid, SIGCONT);
  result = waitpid(pid, &value, WUNTRACED | ((mode == -1 || mode == 3) ? WNOHANG : 0));
  if(result < 0) return -1;
  if(result == 0) return 2;
  if(status) *status = value;
  return WIFSTOPPED(value) ? 1 : 0;
}

int p9_host_open(const char *name, int flags)
{
  int mode = flags & 3, fd;
  if(flags & 0x200) mode |= O_CREAT;
  if(flags & 0x400) mode |= O_TRUNC;
  if(flags & 0x800) mode |= O_EXCL;
  if(flags & 0x1000) mode |= O_APPEND;
  if(flags & 0x2000) mode |= O_NONBLOCK;
  if(flags & 0x4000) mode |= O_CLOEXEC;
  if(flags & 0x8000) mode |= O_NOFOLLOW;
  fd = open(name, mode, 0666);
  return fd < 0 ? -errno : fd;
}

int p9_host_close(int fd)
{
  if(fd >= 0 && fd < (int)(sizeof(directories)/sizeof(directories[0])) && directories[fd]){
    closedir(directories[fd]);
    directories[fd] = NULL;
  }
  return close(fd);
}

int p9_host_fcntl(int fd, int request, int arg)
{
  int cmd, result;
  switch(request){
  case 1: cmd = F_GETFD; break;
  case 2: cmd = F_SETFD; break;
  case 5: cmd = F_DUPFD; break;
  case 6: cmd = F_DUPFD_CLOEXEC; break;
  default: return -EINVAL;
  }
  result = fcntl(fd, cmd, arg);
  return result < 0 ? -errno : result;
}

int p9_host_umask(int mode)
{
  mode_t old = umask(mode < 0 ? 0 : (mode_t)mode);
  if(mode < 0) umask(old);
  return old;
}

static int
record(const struct stat *st, struct p9_statx_record *out)
{
  memset(out, 0, sizeof(*out));
  out->st.type = S_ISDIR(st->st_mode) ? P9_T_DIR : S_ISREG(st->st_mode) ? P9_T_FILE :
    S_ISLNK(st->st_mode) ? P9_T_SYMLINK : P9_T_DEV;
  out->uid = st->st_uid;
  out->gid = st->st_gid;
  out->mode = st->st_mode & 07777;
  out->st.size = st->st_size;
  out->st.nlink = st->st_nlink;
  return 0;
}
int p9_host_statx(const char *name, struct p9_statx_record *out) { struct stat st; return stat(name,&st) < 0 ? -errno : record(&st,out); }
int p9_host_lstatx(const char *name, struct p9_statx_record *out) { struct stat st; return lstat(name,&st) < 0 ? -errno : record(&st,out); }
int p9_host_fstatx(int fd, struct p9_statx_record *out) { struct stat st; return fstat(fd,&st) < 0 ? -errno : record(&st,out); }
int getdent(int fd, struct p9_direntx *out)
{
  struct dirent *entry;
  int copy;
  if(fd < 0 || fd >= (int)(sizeof(directories)/sizeof(directories[0]))) return -1;
  if(!directories[fd]){
    copy = fcntl(fd, F_DUPFD_CLOEXEC, 3);
    if(copy < 0) return -errno;
    directories[fd] = fdopendir(copy);
    if(!directories[fd]){ close(copy); return -1; }
  }
  errno = 0;
  entry = readdir(directories[fd]);
  if(!entry) return errno ? -errno : 0;
  if(strlen(entry->d_name) >= sizeof(out->name)) return -1;
  strcpy(out->name, entry->d_name);
  out->inum = 1;
  return 1;
}

int accountinfo(int uid, struct account_info *out)
{
  (void)uid; (void)out;
  return -1;
}
int pwlookup(int uid, const char *name, struct p9_pwrecord *out)
{
  struct passwd *pw = uid < 0 ? getpwnam(name) : getpwuid(uid);
  if(!pw || strlen(pw->pw_name) >= sizeof(out->name) || strlen(pw->pw_dir) >= sizeof(out->home)) return -1;
  strcpy(out->name, pw->pw_name);
  strcpy(out->home, pw->pw_dir);
  out->uid = pw->pw_uid;
  out->gid = pw->pw_gid;
  return 0;
}

int parseuint(const char *s, unsigned int *out)
{
  unsigned int n = 0, digit;
  if(!*s) return -1;
  while(*s){
    digit = *s++ - '0';
    if(digit > 9 || n > (2147483647U-digit)/10) return -1;
    n = n*10+digit;
  }
  *out = n;
  return 0;
}
int parsemode(const char *s, unsigned int *out)
{
  unsigned int n = 0;
  int count = 0;
  while(*s >= '0' && *s <= '7' && count < 4){ n = n*8 + *s++-'0'; count++; }
  if(!count || *s) return -1;
  *out = n;
  return 0;
}
void formatmode(unsigned int mode, char out[5]) { snprintf(out, 5, "%04o", mode & 07777); }
void pksh_history_init(void) { }
int pksh_readline(char *s, int cap, int more) { (void)s; (void)cap; (void)more; return -1; }

extern int p9_host_shell_main(int, char **);
extern int initvars(void);
extern int sh_complete(const char *, int, char *, int);

int main(int argc, char **argv)
{
  const char *line = getenv("P9_TEST_COMPLETE");
  char result[4096];
  int n;
  if(!line)
    return p9_host_shell_main(argc, argv);
  if(initvars() < 0)
    return 1;
  n = sh_complete(line, strlen(line), result, sizeof(result));
  if(n < 0)
    return 1;
  fwrite(result, 1, n, stdout);
  return 0;
}
