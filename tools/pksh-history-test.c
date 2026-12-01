/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "sh.h"
#include "user.h"
#include "account.h"
#include "fcntl.h"
#include "stat.h"

static char file[1024], recalled[4][SH_INPUT];
static int exists, mode, mask = 022, pos, length, flags, badlink, home_mode = 0700;
static int count, wrote, fd_open;
int getuid(void) { return 42; }
int accountinfo(int uid, struct account_info *a) {
  if(uid != 42) return -1;
  strcpy(a->home, "/home/test"); return 0;
}
int statx(const char *p, struct statx *s) {
  if(strcmp(p,"/home/test")) return -1;
  s->st.type = T_DIR; s->uid = 42; s->mode = home_mode; return 0;
}
int umask(int m) { int old = mask; mask = m; return old; }
int open(const char *p, int f) {
  if(strcmp(p,"/home/test/.pksh_history") || !(f & O_NOFOLLOW) || !(f & O_CLOEXEC) || badlink) return -1;
  if(f & O_CREATE) {
    if(exists || !(f & O_EXCL)) return -1;
    exists = 1; mode = 0666 & ~mask;
  } else if(!exists) return -1;
  flags = f; pos = 0; fd_open = 1; return 3;
}
int close(int fd) { if(fd != 3 || !fd_open) return -1; fd_open = 0; return 0; }
int fstatx(int fd, struct statx *s) {
  if(fd != 3 || !fd_open) return -1;
  s->st.type = T_FILE; s->uid = 42; s->mode = mode; s->st.nlink = 1; return 0;
}
int lseek(int fd, int off, int whence) {
  if(fd != 3 || !fd_open) return -1;
  pos = (whence == SEEK_END ? length : 0) + off; return pos;
}
int read(int fd, void *s, int n) {
  if(fd != 3 || !fd_open || (flags & 3) != O_RDONLY) return -1;
  if(n > length-pos) n = length-pos;
  memmove(s,file+pos,n); pos += n; return n;
}
int write(int fd, const void *s, int n) {
  if(fd != 3 || !fd_open || !(flags & O_APPEND) || length+n > (int)sizeof(file)) return -1;
  memmove(file+length,s,n); length += n; wrote++; return n;
}
int pksh_history_add(const char *s) {
  if(count >= 4) return 0;
  strcpy(recalled[count++],s); return 1;
}
int main(void) {
  pksh_history_init();
  if(!exists || mode != 0600 || mask != 022 || fd_open) return 1;
  pksh_history_save("echo hello"); pksh_history_save("pwd");
  if(wrote != 2 || length != 15 || strcmp(file,"echo hello\npwd\n")) return 2;
  pksh_history_init();
  if(count != 2 || strcmp(recalled[0],"echo hello") || strcmp(recalled[1],"pwd")) return 3;
  mode = 0644; pksh_history_init(); pksh_history_save("no");
  if(wrote != 2 || fd_open) return 4;
  mode = 0600; badlink = 1; pksh_history_init(); pksh_history_save("no");
  if(wrote != 2 || fd_open) return 5;
  badlink = 0; home_mode = 0777; pksh_history_init(); pksh_history_save("no");
  if(wrote != 2 || fd_open) return 6;
  return 0;
}
