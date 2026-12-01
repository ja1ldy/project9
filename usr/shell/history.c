/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "sh.h"
#include "user.h"
#include "account.h"
#include "fcntl.h"
#include "stat.h"

static char path[sizeof(((struct account_info*)0)->home) + sizeof("/.pksh_history")];
static int enabled;

static int
history_open(int flags)
{
  int fd = open(path, flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  struct statx st;
  if(fd < 0) return -1;
  if(fstatx(fd, &st) < 0 || st.st.type != T_FILE || st.st.nlink != 1 ||
     st.uid != (uint)getuid() || (st.mode & 0777) != 0600){
    close(fd);
    return -1;
  }
  return fd;
}

void
pksh_history_init(void)
{
  struct account_info info;
  struct statx st;
  int fd, old, n, i, used = 0, skip = 0, size;
  char buf[512], line[SH_INPUT];
  enabled = 0;
  if(accountinfo(getuid(), &info) < 0 || statx(info.home, &st) < 0 ||
     st.st.type != T_DIR || st.uid != (uint)getuid() || (st.mode & 022))
    return;
  strcpy(path, info.home);
  strcpy(path + strlen(path), "/.pksh_history");
  fd = history_open(O_RDONLY);
  if(fd < 0){
    old = umask(077);
    fd = history_open(O_WRONLY | O_CREATE | O_EXCL);
    umask(old);
    if(fd < 0) return;
    close(fd);
    enabled = 1;
    return;
  }
  /* skip the partial line after seeking to the history limit */
  size = lseek(fd, 0, SEEK_END);
  if(size < 0 || lseek(fd, size > 64*SH_INPUT ? size-64*SH_INPUT : 0, SEEK_SET) < 0){
    close(fd);
    return;
  }
  skip = size > 64*SH_INPUT;
  int remaining = size > 64*SH_INPUT ? 64*SH_INPUT : size;
  while(remaining > 0 && (n = read(fd, buf, remaining < (int)sizeof(buf) ? remaining : (int)sizeof(buf))) > 0){
    remaining -= n;
    for(i = 0; i < n; i++){
      unsigned char c = buf[i];
      if(c == '\n'){
        if(!skip && used){
          line[used] = 0;
          pksh_history_add(line);
        }
        used = skip = 0;
      } else if(c < 32 || c >= 127 || used >= SH_INPUT-2){
        skip = 1;
      } else if(!skip){
        line[used++] = c;
      }
    }
  }
  close(fd);
  enabled = remaining == 0;
}

void
pksh_history_save(const char *s)
{
  char line[SH_INPUT];
  int n, fd;
  if(!enabled) return;
  n = strlen(s);
  if(n <= 0 || n >= SH_INPUT-1) return;
  fd = history_open(O_WRONLY | O_APPEND);
  if(fd < 0) return;
  memmove(line, s, n);
  line[n++] = '\n';
  /* append each line and its newline in one write */
  if(write(fd, line, n) != n) enabled = 0;
  close(fd);
}
