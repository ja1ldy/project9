/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"
#include "tty.h"
#include "devices.h"
#include "p9records.h"

int statvfs(const char *, struct p9_fsstat *);

char *argv[] = { "sh", 0 };

int readlink(const char *, char *, int);

// remove only the stale socket before any login can start a server
static void
clear_x11_socket(void)
{
  struct statx info, parent;
  char target[1];
  const char *dir = "/tmp/.X11-unix";
  const char *path = "/tmp/.X11-unix/X0";
  if(readlink("/tmp", target, sizeof target) >= 0 ||
     readlink(dir, target, sizeof target) >= 0 ||
     statx("/tmp", &parent) < 0 || parent.st.type != T_DIR || parent.uid ||
     (parent.mode & 07777) != 01777)
    return;
  if(statx(dir, &info) < 0){
    if(mkdir(dir) < 0 || statx(dir, &info) < 0)
      return;
  }
  if(readlink(dir, target, sizeof target) >= 0 ||
     info.st.type != T_DIR || info.uid ||
     ((info.mode & 07777) != 0755 && (info.mode & 07777) != 01777))
    return;
  if((info.mode & 07777) == 0755 && chmod(dir, 01777) < 0){
    printf(2, "init: cannot prepare X11 socket directory\n");
    return;
  }
  if(readlink(path, target, sizeof target) >= 0 ||
     statx(path, &info) < 0 || info.st.type != T_SOCKET)
    return;
  if(unlink(path) < 0)
    printf(2, "init: cannot remove stale X11 socket %s\n", path);
  else
    printf(1, "init: removed stale X11 socket %s\n", path);
}


static int
service_log(void)
{
  const char *path = "/var/rc.log";
  struct statx st;
  char target[1];
  int fd, mask;

  if(readlink("/var", target, sizeof target) >= 0 ||
     statx("/var", &st) < 0 || st.st.type != T_DIR || st.uid || (st.mode & 022))
    return -1;
  fd = open(path, O_WRONLY | O_APPEND | O_NOFOLLOW | O_NONBLOCK);
  if(fd < 0){
    mask = umask(077);
    fd = open(path, O_WRONLY | O_APPEND | O_CREATE | O_EXCL | O_NOFOLLOW);
    umask(mask);
  }
  if(fd < 0)
    return -1;
  if(fstatx(fd, &st) < 0 || st.st.type != T_FILE || st.uid ||
     st.st.nlink != 1 || (st.mode & 077)){
    close(fd);
    return -1;
  }
  return fd;
}

static int
service_stdio(int input, int output)
{
  int ok = dup2(input, 0) == 0 && dup2(output, 1) == 1 &&
           dup2(output, 2) == 2;
  close(input);
  if(output != input)
    close(output);
  return ok ? 0 : -1;
}

static void
start_services(void)
{
  int input = open("/dev/null", O_RDWR | O_NOFOLLOW);
  int output, pid;

  if(input < 0){
    printf(2, "init: cannot detach startup services from console\n");
    return;
  }
  output = service_log();
  if(output < 0){
    printf(2, "init: cannot open secure /var/rc.log, discarding service output\n");
    output = input;
  }
  /* dhcp may stay alive for the entire boot */
  pid = fork();
  if(pid == 0){
    char *rcargv[]={"sh","/etc/rc",0};
    char *netargv[]={"netstart",0};
    int fd;

    if(service_stdio(input, output) < 0)
      exit();
    fd = open("/etc/rc", O_RDONLY);
    if(fd >= 0){
      close(fd);
      exec("/bin/sh",rcargv);
      printf(2, "init: cannot start /etc/rc\n");
    }
    exec("/bin/netstart",netargv);
    exit();
  }
  close(input);
  if(output != input)
    close(output);
  if(pid < 0)
    printf(2, "init: cannot fork startup services\n");
}

int
main(void)
{
  int pid;
  struct p9_fsstat info;
  int readonly = statvfs("/", &info) == 0 && (info.flags & P9_ST_RDONLY);

  if(!readonly)
    mkdir("/dev");
  if(open("/dev/console", O_RDWR) < 0){
    if(!readonly){
      mknod("/dev/console", 1, 1);
      open("/dev/console", O_RDWR);
    } else {
      for(;;) sleep(100);
    }
  }
  dup(0);
  dup(0);
  if(readonly){
    printf(1, "init: read-only root, skipping seed persistence and services\n");
    goto login;
  }
  if(fork()==0){
    char *args[]={"randomseed","-b",0};
    exec("/bin/randomseed",args);
    exit();
  }
  wait();

  mknod("/dev/keyboard", DEV_KEYBOARD, 0);
  mknod("/dev/mouse", DEV_POINTER, POINTER_MOUSE);
  mknod("/dev/touchpad", DEV_POINTER, POINTER_TOUCHPAD);
  mknod("/dev/fb0", DEV_FB, 0);
  for(int i = 0; i < P9_NPTY; i++){
    char master[] = "/dev/ptyp0", slave[] = "/dev/ttyp0";
    master[9] = slave[9] = '0' + i;
    mknod(master, DEV_PTY_MASTER, i);
    mknod(slave, DEV_PTY_SLAVE, i);
  }
  mknod("/dev/null", DEV_MEMORY, MEMORY_NULL);
  mknod("/dev/zero", DEV_MEMORY, MEMORY_ZERO);
  mknod("/dev/random", DEV_MEMORY, MEMORY_RANDOM);
  mknod("/dev/urandom", DEV_MEMORY, MEMORY_RANDOM);
  chmod("/dev/random",0444);
  chmod("/dev/urandom",0444);
  mknod("/dev/rtc", DEV_RTC, 0);
  mknod("/dev/em0", DEV_NET, 0);
  chmod("/dev/em0", 0600);
  mknod("/dev/re0", DEV_NET, 1);
  chmod("/dev/re0", 0600);
  start_services();

  if(usbquery(0) > 0){
    char path[] = "/dev/usb0";
    for(int i = 0; i < USB_DISK_COUNT; i++){
      path[8] = '0'+i;
      mknod(path, DEV_USB, i);
      chmod(path, 0600);
    }
    if(fork() == 0){
      // keep automatic enumeration in process context
      for(;;){
        sleep(100);
        usbquery(0);
      }
    }
  }

login:
  for(;;){
    if(!readonly)
      clear_x11_socket();
    printf(1, "init: starting /bin/login\n");
    pid = forkjob(JOB_SESSION);
    if(pid < 0){
      printf(1, "init: fork failed\n");
      exit();
    }
    if(pid == 0){
      exec("/bin/login", argv);
      printf(1, "init: exec /bin/login failed\n");
      exit();
    }
    while(jobctl(pid, JOB_FOREGROUND) == JOB_STOPPED)
      jobctl(pid, JOB_RESUME);
  }
}
