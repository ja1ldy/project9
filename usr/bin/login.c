/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "version.h"
#include "user.h"
#include "fcntl.h"
#include "account.h"
#include "tty.h"
#include "p9hostio.h"
#include "p9records.h"

int statvfs(const char *, struct p9_fsstat *);

static void
motd(void)
{
  char buf[128];
  int n, fd = open("/etc/motd", O_RDONLY);

  if(fd < 0)
    return;
  while((n = read(fd, buf, sizeof(buf))) > 0)
    write(1, buf, n);
  close(fd);
}

static void
login_prompt(void)
{
  char host[P9_HOSTNAME_MAX+1];
  p9_read_hostname(host);
  printf(1, "%s login: ", host);
}

int
main(void)
{
  struct account_info info;
  char user[ACCOUNT_NAME], password[ACCOUNT_PASSWORD] = {0};
  char *shell[] = {"-pksh", 0};
  int failures = 0, uid, gid, ngroups;
  uint groups[ACCOUNT_GROUPS];
  const struct termios defaults = TTY_DEFAULTS;

  if(getuid()!=0){
    printf(2, "login: exit your current session to sign in as another user\n");
    return 1;
  }

  // each login starts with line editing and echo enabled
  tcsetattr(0, TCSAFLUSH, &defaults);

  printf(1, "%s\n", PROJECT9_RELEASE);

  signal(SIGQUIT, SIG_IGN);
  signal(SIGINT, SIG_IGN);
  signal(SIGTSTP, SIG_IGN);

  if(accountinfo(0, &info) < 0){
    struct p9_fsstat fs;
    if(statvfs("/", &fs) == 0 && (fs.flags & P9_ST_RDONLY)){
      printf(2, "login: configure root password before read-only boot\n");
      sleep(100);
      exit();
    }
    printf(1, "First boot. Set the root password at the console.\nPassword input is hidden. Enter 12 to 96 characters.\n");
    if(newpassword(password) == 0 &&
       account(ACCOUNT_SETUP, "root", "", password) == 0){
      scrub(password, sizeof(password));
      printf(1, "Root password set. Sign in as root.\n");
    } else {
      scrub(password, sizeof(password));
      sleep(100);
      exit();
    }
  }

  for(;;){
    login_prompt();
    if(readline(user, sizeof(user)) <= 0)
      continue;
    uid = -1;
    if(readpassword("Password: ", password) >= 0)
      uid = account(ACCOUNT_VERIFY, user, password, "");
    scrub(password, sizeof(password));
    if(uid >= 0){
      gid = accountgid(uid);
      ngroups = accountgroups(uid, ACCOUNT_GROUPS, groups, 0);
      if(gid < 0 || ngroups < 0 || setgroups(ngroups, groups) < 0 || setgid(gid) < 0 || setuid(uid) < 0 || accountinfo(uid, &info) < 0 || chdir(info.home) < 0){
        printf(2, "login: cannot start session\n");
        exit();
      }
      motd();
      signal(SIGQUIT, SIG_DFL);
      signal(SIGINT, SIG_DFL);
      signal(SIGTSTP, SIG_DFL);
      exec("/bin/pksh", shell);
      printf(2, "login: cannot start /bin/pksh\n");
      exit();
    }
    printf(2, "Login incorrect\n");
    if(++failures >= 3){
      sleep(500);
      failures = 0;
    } else {
      sleep(100);
    }
  }
}
