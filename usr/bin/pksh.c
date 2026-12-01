/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "../shell/sh.h"
#include "user.h"
#include "stat.h"
#include "fs.h"
#include "fcntl.h"
#include "tty.h"
#include "ioctl.h"
#include "p9abi.h"

int sh_interactive;
volatile int sh_interrupted;
int sh_status;
int sh_substatus;
int sh_lastjob;
int sh_pid;
int sh_noglob;
char **sh_positionals;
int sh_poscount;

static void
interrupt(int sig)
{
  (void)sig;
  sh_interrupted = 1;
}

void
sh_chdir(void)
{
  char pwd[512];

  if(getcwd(pwd, sizeof(pwd)) >= 0)
    setvar("PWD", pwd, 1);
}

static int
runtext(const char *text, int final)
{
  struct command *head;
  const char *message = 0;
  int status = parse(text, &head, &message);

  if(status == 2 && !final)
    return 1;
  if(status){
    printf(2, "pksh: syntax: %s\n", message);
    sh_status = 2;
  } else {
    if(head)
      sh_status = evaluate(head);
    discard_parse();
  }
  return 0;
}

static int
script(int fd, int owned)
{
  char *text, *larger;
  int used = 0, n, i, cap = 4096, status = 2;
  const int limit = 256 * 1024;

  if(!(text = malloc(cap+1))){
    printf(2, "pksh: cannot allocate script buffer\n");
    if(owned)
      close(fd);
    return 2;
  }
  for(;;){
    if(used == cap && cap < limit){
      larger = malloc(cap*2+1);
      if(!larger){
        printf(2, "pksh: cannot grow script buffer\n");
        goto done;
      }
      memmove(larger, text, used);
      free(text);
      text = larger;
      cap *= 2;
    }
    n = read(fd, text+used, used == cap ? 1 : cap-used);
    if(n == -P9_EINTR && !sh_interrupted)
      continue;
    if(n == 0)
      break;
    if(n < 0 || used == limit){
      printf(2, "pksh: cannot read script or script is too large\n");
      goto done;
    }
    for(i = 0; i < n; i++)
      if(!text[used+i]){
        printf(2, "pksh: script contains a NUL byte\n");
        goto done;
      }
    used += n;
  }
  if(owned){
    close(fd);
    owned = 0;
  }
  text[used] = 0;
  runtext(text, 1);
  status = sh_status;
done:
  if(owned)
    close(fd);
  free(text);
  return status;
}

static void
interactive(int login)
{
  static char input[SH_INPUT];
  int fd, used = 0, n, overflow;

  while((fd = open("/dev/console", O_RDWR)) >= 0){
    if(fd >= 3){
      close(fd);
      break;
    }
  }
  signal(SIGINT, interrupt);
  signal(SIGQUIT, SIG_IGN);
  signal(SIGTSTP, SIG_IGN);
  sh_interactive = 1;
  if(login){
    char path[512];
    const char *home;
    fd = open("/etc/profile", O_RDONLY | O_CLOEXEC);
    if(fd >= 0) script(fd, 1);
    home = lookvar("HOME");
    if(home && strlen(home)+sizeof("/.profile") <= sizeof(path)){
      strcpy(path, home);
      strcpy(path+strlen(path), "/.profile");
      fd = open(path, O_RDONLY | O_CLOEXEC);
      if(fd >= 0) script(fd, 1);
    }
  }
  pksh_history_init();
  for(;;){
    sh_interrupted = 0;
    overflow = 0;
    report_jobs(0);
    n = pksh_readline(input + used, sizeof(input) - used, used != 0);
    if(n == -2){
      overflow = 1;
      n = 1;
    } else if(n > 0){
      used += n;
    }
    if(sh_interrupted){
      used = 0;
      sh_status = 130;
      continue;
    }
    if(n < 0){
      printf(2, "pksh: terminal input failed\n");
      exitstatus(1);
    }
    if(overflow){
      printf(2, "pksh: input is too long or contains a NUL byte\n");
      used = 0;
      sh_status = 2;
    } else if(used){
      input[used] = 0;
      if(!runtext(input, n == 0))
        used = 0;
    }
    if(n <= 0)
      exitstatus(sh_status);
  }
}

int
main(int argc, char **argv)
{
  int fd;

  if(geteuid() != getruid() || getegid() != getrgid()){
    printf(2, "pksh: refusing mismatched real and effective credentials\n");
    return 126;
  }
  sh_pid = getpid();
  if(initvars() < 0){
    printf(2, "pksh: could not initialize variables\n");
    return 2;
  }
  sh_positionals = argv;
  sh_poscount = 1;
  if(argc > 1 && !strcmp(argv[1], "-c")){
    if(argc < 3){
      printf(2, "usage: pksh -c command [name [argument ...]]\n");
      return 2;
    }
    if(argc > 3){
      sh_positionals = argv + 3;
      sh_poscount = argc - 3;
    }
    runtext(argv[2], 1);
    return sh_status;
  }
  if(argc > 1){
    sh_positionals = argv + 1;
    sh_poscount = argc - 1;
    if((fd = open(argv[1], O_RDONLY | O_CLOEXEC)) < 0){
      printf(2, "pksh: cannot open %s\n", argv[1]);
      return 126;
    }
    return script(fd, 1);
  }
  if(isatty(0))
    interactive(argv[0] && argv[0][0] == '-');
  return script(0, 0);
}
