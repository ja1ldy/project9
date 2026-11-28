/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"
#include "tty.h"
#include "devices.h"

char *argv[] = { "sh", 0 };

int readlink(const char *, char *, int);

// remove only the stale socket before any login can start a server
static void
clear_x11_socket(void)
{
  struct statx info;
  char target[1];
  const char *dir = "/tmp/.X11-unix";
  const char *path = "/tmp/.X11-unix/X0";
  if(readlink("/tmp", target, sizeof target) >= 0 ||
     readlink(dir, target, sizeof target) >= 0 ||
     statx(dir, &info) < 0 || info.st.type != T_DIR || info.uid || (info.mode & 022))
    return;
  if(readlink(path, target, sizeof target) >= 0 ||
     statx(path, &info) < 0 || info.st.type != T_SOCKET)
    return;
  if(unlink(path) < 0)
    printf(2, "init: cannot remove stale X11 socket %s\n", path);
  else
    printf(1, "init: removed stale X11 socket %s\n", path);
}


int
main(void)
{
  int pid;

  mkdir("/dev");
  if(open("/dev/console", O_RDWR) < 0){
    mknod("/dev/console", 1, 1);
    open("/dev/console", O_RDWR);
  }
  dup(0);
  dup(0);
  clear_x11_socket();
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
  if(fork()==0){
    char *rcargv[]={"sh","/etc/rc",0};
    char *netargv[]={"netstart",0};
    int fd = open("/etc/rc", O_RDONLY);
    if(fd >= 0){
      close(fd);
      exec("/bin/sh",rcargv);
      printf(2, "init: cannot start /etc/rc\n");
    }
    exec("/bin/netstart",netargv);
    exit();
  }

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

  for(;;){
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
