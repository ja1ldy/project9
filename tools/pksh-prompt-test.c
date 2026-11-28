#include "sh.h"
#include "user.h"

static const char *config, *ps1, *ps2;
static int uid, offset;
int open(const char *path, int flags) {
  (void)flags;
  offset = 0;
  return config && !strcmp(path, "/etc/hostname") ? 3 : -1;
}
int close(int fd) { return fd == 3 ? 0 : -1; }
int read(int fd, void *data, int n) {
  if(fd != 3) return -1;
  int left = strlen(config)-offset;
  if(n > left) n = left;
  memmove(data, config+offset, n);
  offset += n;
  return n;
}
int getuid(void) { return uid; }
const char *lookvar(const char *name) { return !strcmp(name, "PS1") ? ps1 : ps2; }
static int expect(const char *want, int size, int more) {
  char buf[128];
  int n = sh_prompt(buf, size, more);
  return n == (int)strlen(want) && !strcmp(buf, want);
}
int main(void) {
  if(!expect("my# ", 128, 0)) return 1;
  config = "# comment\nsl510.home.arpa\n";
  if(!expect("sl510# ", 128, 0)) return 2;
  uid = 1000;
  if(!expect("sl510$ ", 128, 0)) return 3;
  if(!expect("sl$ ", 5, 0)) return 4;
  config = "bad..host\n";
  if(!expect("my$ ", 128, 0)) return 5;
  ps1 = "custom prompt> ";
  if(!expect(ps1, 128, 0)) return 6;
  ps1 = "";
  if(!expect("", 128, 0)) return 7;
  if(!expect("> ", 128, 1)) return 8;
  ps2 = "continue: ";
  if(!expect(ps2, 128, 1)) return 9;
  ps1 = "bad\033prompt";
  if(!expect("bad?prompt", 128, 0)) return 10;
  return 0;
}
