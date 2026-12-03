/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <math.h>
#include <pwd.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <project9/ip4.h>
#include <project9/random.h>
#include <project9/procinfo.h>
#include <project9/syscall.h>
#include <project9/param.h>
#include <sys/statvfs.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static void
check(int ok, const char *msg)
{
  if(!ok){
    fprintf(stderr, "libctest: %s (%s)\n", msg, strerror(errno));
    exit(1);
  }
}

static volatile sig_atomic_t caught;
static jmp_buf jump;
static const char sample[] = "/tmp/libctest.data";

static void
handler(int sig)
{
  char buf[16];
  if(snprintf(buf, sizeof(buf), "%d", sig) > 0)
    caught = sig;
}

static volatile sig_atomic_t deferred_ok;

static void
nested_stop(int sig)
{
  (void)sig;
  if(raise(SIGTSTP) == 0 && usleep(20000) == 0 && !caught)
    deferred_ok = 1;
}

static void
strings(void)
{
  char buf[80], str[8], ch;
  unsigned u, x;
  short sx, sy;
  unsigned short us;
  signed char sc;
  unsigned char uc;
  int d;
  char *p = calloc(4, 9), *q;

  check(p && memcmp(p, "\0\0\0\0", 4) == 0, "calloc");
  memcpy(p, "abcdef", 7);
  memmove(p+1, p, 7);
  check(strcmp(p, "aabcdef") == 0, "overlapping memmove");
  q = realloc(p, 1000);
  check(q && !strcmp(q, "aabcdef"), "realloc");
  free(q);
  free(NULL);
  check(snprintf(buf, 4, "%04x", 15U) == 4 && !strcmp(buf, "000"), "snprintf truncation");
  check(snprintf(buf, sizeof(buf), "%-4s %d %u %#x %c", "ok", -42, 73U, 30U, 'X') == 18,
        "printf formats");
  check(sscanf(" -21 37 0x1f hi Z", "%d %u %x %7s %c", &d, &u, &x, str, &ch) == 5 &&
        d == -21 && u == 37 && x == 31 && !strcmp(str, "hi") && ch == 'Z', "sscanf");
  check(sscanf("-64,1", "%hi,%hi", &sx, &sy) == 2 && sx == -64 && sy == 1,
        "sscanf short coordinates");
  check(snprintf(buf, sizeof(buf), "%hi,%hi", sx, sy) == 5 && !strcmp(buf, "-64,1"),
        "snprintf short coordinates");
  check(sscanf("65535 -128 ff", "%hu %hhd %hhx", &us, &sc, &uc) == 3 &&
        us == 65535 && sc == -128 && uc == 255, "sscanf narrow integers");
  check(snprintf(buf, sizeof(buf), "%hu %hhd %hhx", us, sc, uc) == 13 &&
        !strcmp(buf, "65535 -128 ff"), "snprintf narrow integers");
  check(strtol("  -0x2e", NULL, 0) == -46 && fnmatch("a/[A-Z]*", "a/Ab", FNM_PATHNAME) == 0,
        "numeric and pattern parsing");
  check(setenv("P9_SDK_TEST", "yes", 1) == 0 && !strcmp(getenv("P9_SDK_TEST"), "yes") &&
        unsetenv("P9_SDK_TEST") == 0 && !getenv("P9_SDK_TEST"), "environment");
}

static void
files(void)
{
  FILE *f;
  struct stat st;
  DIR *dir;
  struct dirent *one;
  char line[8];

  unlink(sample);
  f = fopen(sample, "w+");
  check(f && fprintf(f, "ok\n") == 3 && ftell(f) == 3 &&
        fseek(f, 0, SEEK_SET) == 0, "stdio write and seek");
  check(fgets(line, sizeof(line), f) && !strcmp(line, "ok\n") &&
        fread(line, 1, 1, f) == 0 && feof(f) && fclose(f) == 0, "stdio read and eof");
  check(stat(sample, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == 3, "file metadata");
  check(access(sample, R_OK) == 0, "file access");
  struct statvfs a, b;
  int fd = open(sample, O_RDONLY);
  check(fd >= 0 && statvfs(sample, &a) == 0 && fstatvfs(fd, &b) == 0 &&
        a.f_bsize == b.f_bsize && a.f_blocks == b.f_blocks &&
        a.f_fsid == b.f_fsid && a.f_bfree <= a.f_blocks &&
        a.f_bavail <= a.f_bfree && a.f_ffree <= a.f_files,
        "filesystem statistics");
  check(close(fd) == 0 && fstatvfs(fd, &b) < 0 && errno == EBADF,
        "invalid filesystem descriptor");
  struct passwd *pw = getpwuid(getuid());
  check(pw && pw->pw_uid == getuid() && !strcmp(pw->pw_shell, "/bin/pksh") &&
        !strcmp(pw->pw_passwd, "*"), "public account lookup");
  char pname[16];
  strcpy(pname, pw->pw_name);
  pw = getpwnam(pname);
  check(pw && pw->pw_uid == getuid(), "account lookup by name");
  dir = opendir("/tmp");
  check(dir && (one = readdir(dir)) && !strcmp(one->d_name, "."), "read directory");
  rewinddir(dir);
  check((one = readdir(dir)) && !strcmp(one->d_name, ".") && closedir(dir) == 0, "rewind directory");
  check(unlink(sample) == 0, "unlink");
}

static void
private_maps(void)
{
  const int page = P9_PAGE_SIZE;
  int fd, child, status;
  char *rw, *ro;

  fd = open(sample, O_CREAT | O_EXCL | O_RDWR, 0600);
  check(fd >= 0 && write(fd, "file", 4) == 4, "prepare private mapping");
  rw = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
  ro = mmap(NULL, 4, PROT_READ, MAP_PRIVATE, fd, 0);
  check(rw != MAP_FAILED && ro != MAP_FAILED && close(fd) == 0 &&
        !memcmp(rw, "file", 4) && !rw[4], "map file and zero fill its tail");
  rw[0] = 'F';
  child = fork();
  check(child >= 0, "fork with mapping");
  if(!child){
    if(rw[0] != 'F')
      _exit(1);
    rw[0] = 'G';
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
        WEXITSTATUS(status) == 0 && rw[0] == 'F' && ro[0] == 'f',
        "isolate writes to private mappings");
  fd = open("/dev/zero", O_RDONLY);
  check(fd >= 0 && read(fd, ro, 1) == -1 && read(fd, rw, 1) == 1 &&
        close(fd) == 0, "validate syscall buffers in private mappings");
  check(munmap(rw, page) == 0 && munmap(ro, 4) == 0 &&
        write(1, rw, 1) == -1 && unlink(sample) == 0, "unmap private pages");
}

static void
paths(void)
{
  int fd;
  char target[16], value, cwd[64];
  struct stat st;

  check(mkdir("/tmp/p9path", 0700) == 0 && mkdir("/tmp/p9path/sub", 0700) == 0,
        "create path fixtures");
  fd = open("/tmp/p9path/sub/data", O_CREAT | O_EXCL | O_RDWR, 0600U);
  check(fd >= 0 && write(fd, "x", 1) == 1 && fchmod(fd, 0640) == 0 &&
        fstat(fd, &st) == 0 && (st.st_mode & 0777) == 0640 && close(fd) == 0,
        "file mode and fchmod");
  check(symlink("sub", "/tmp/p9path/through") == 0 &&
        readlink("/tmp/p9path/through", target, sizeof(target)) == 3 &&
        memcmp(target, "sub", 3) == 0, "create and read relative symlink");
  check(symlink("/tmp/p9path/sub/data", "/tmp/p9path/absolute") == 0 &&
        stat("/tmp/p9path/absolute", &st) == 0 && st.st_size == 1, "absolute symlink");
  check((fd = open("/tmp/p9path/through/data", O_RDONLY)) >= 0 &&
        read(fd, &value, 1) == 1 && value == 'x' && close(fd) == 0, "follow symlink in path");
  check(symlink("cycle", "/tmp/p9path/cycle") == 0 &&
        open("/tmp/p9path/cycle", O_RDONLY) < 0, "bounded symlink traversal");
  check(rename("/tmp/p9path", "/tmp/p9path/sub/cycle") < 0, "reject rename into own subtree");
  check(rename("/tmp/p9path/sub", "/tmp/p9renamed") == 0 &&
        chdir("/tmp/p9renamed") == 0 && getcwd(cwd, sizeof(cwd)) &&
        !strcmp(cwd, "/tmp/p9renamed") && chdir("..") == 0 &&
        getcwd(cwd, sizeof(cwd)) && !strcmp(cwd, "/tmp"), "rename updates parent link");
  fd = open("p9path/replaced", O_CREAT | O_EXCL | O_WRONLY, 0600U);
  check(fd >= 0 && close(fd) == 0 && rename("p9renamed/data", "p9path/replaced") == 0 &&
        stat("p9path/replaced", &st) == 0 && st.st_size == 1, "atomic rename replacement");
  check(unlink("p9path/replaced") == 0 && unlink("p9path/through") == 0 &&
        unlink("p9path/absolute") == 0 && unlink("p9path/cycle") == 0 &&
        rmdir("p9renamed") == 0 && rmdir("p9path") == 0, "remove path fixtures");
}

static void
path_hardening(void)
{
  const char *dir = "/tmp/p9pathhard";
  const char *file = "/tmp/p9pathhard/data";
  const char *slash = "/tmp/p9pathhard/data/";
  char longpath[600];
  struct stat st;
  int fd;

  check(mkdir(dir, 0700) == 0 && mkdir("/tmp/p9pathhard/sub/", 0700) == 0,
        "create trailing slash directory");
  fd = open(file, O_CREAT | O_EXCL | O_WRONLY, 0600U);
  check(fd >= 0 && write(fd, "x", 1) == 1 && close(fd) == 0, "path fixture");
  check(stat(slash, &st) < 0 && open(slash, O_RDONLY) < 0 &&
        open(slash, O_CREAT | O_TRUNC | O_WRONLY, 0600U) < 0 &&
        unlink(slash) < 0 && rename(slash, "/tmp/p9pathhard/moved") < 0 &&
        rename(file, "/tmp/p9pathhard/moved/") < 0 &&
        link(file, "/tmp/p9pathhard/hard/") < 0 &&
        symlink(file, "/tmp/p9pathhard/link/") < 0 &&
        stat(file, &st) == 0 && st.st_size == 1,
        "reject trailing slash file operations without changing source");
  check(symlink("data/", "/tmp/p9pathhard/bad") == 0 &&
        stat("/tmp/p9pathhard/bad", &st) < 0 &&
        symlink("sub/", "/tmp/p9pathhard/good") == 0 &&
        stat("/tmp/p9pathhard/good/", &st) == 0 && S_ISDIR(st.st_mode),
        "respect final slash in symlink targets");
  memset(longpath, '/', sizeof(longpath)-1);
  longpath[sizeof(longpath)-1] = 0;
  check(stat(longpath, &st) < 0, "reject overlong path");
  check(unlink("/tmp/p9pathhard/good") == 0 && unlink("/tmp/p9pathhard/bad") == 0 &&
        unlink(file) == 0 && rmdir("/tmp/p9pathhard/sub/") == 0 && rmdir(dir) == 0,
        "remove path hardening fixtures");
  puts("PATH HARDENING TESTS PASSED");
}

static void
poll_snapshots(void)
{
  struct pollfd items[16];
  int fd[2];
  char byte;
  char *map;
  struct pollfd *cross;

  check(pipe(fd) == 0 && write(fd[1], "x", 1) == 1, "poll snapshot pipe");
  for(int i = 0; i < 16; i++){
    items[i].fd = -1;
    items[i].events = POLLIN;
    items[i].revents = 99;
  }
  items[0].fd = fd[0];
  items[15].fd = 2147483647;
  check(poll(items, 16, 0) == 2 && (items[0].revents & POLLIN) &&
        items[1].revents == 0 && items[15].revents == POLLNVAL,
        "page-backed poll results");
  map = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  check(map != MAP_FAILED, "cross-page poll mapping");
  cross = (struct pollfd*)(map+4096-sizeof(int));
  cross->fd = fd[0];
  cross->events = POLLIN;
  cross->revents = 0;
  check(poll(cross, 1, 0) == 1 && (cross->revents & POLLIN), "cross-page poll snapshot");
  check(munmap(map, 8192) == 0 && read(fd[0], &byte, 1) == 1 &&
        close(fd[0]) == 0 && close(fd[1]) == 0, "release poll fixtures");
  puts("POLL SNAPSHOT TESTS PASSED");
}

static void
signal_restart(void)
{
  struct sigaction action = { .sa_handler = handler }, old, saved;
  int fd[2], pid, status, result;
  char byte;
  static char block[4096];

  check(sigaction(SIGALRM, &action, &saved) == 0, "install interrupt handler");
  for(int restart = 0; restart <= 1; restart++){
    action.sa_flags = restart ? SA_RESTART : 0;
    check(sigaction(SIGALRM, &action, NULL) == 0 &&
          sigaction(SIGALRM, NULL, &old) == 0 && old.sa_flags == action.sa_flags &&
          old.sa_handler == handler && old.sa_mask == 0, "signal flags query");
    check(pipe(fd) == 0, "restart pipe");
    pid = fork();
    check(pid >= 0, "restart child");
    if(!pid){
      close(fd[0]);
      if(sigaction(SIGALRM, NULL, &old) || old.sa_flags != action.sa_flags)
        _exit(1);
      sleep(2);
      _exit(write(fd[1], "r", 1) != 1);
    }
    close(fd[1]);
    caught = 0;
    alarm(1);
    result = read(fd[0], &byte, 1);
    if(restart)
      check(result == 1 && byte == 'r' && caught == SIGALRM, "restart interrupted read");
    else {
      check(result == -1 && errno == EINTR && caught == SIGALRM, "pipe read EINTR");
      check(read(fd[0], &byte, 1) == 1 && byte == 'r', "read after EINTR");
    }
    alarm(0);
    check(close(fd[0]) == 0 && waitpid(pid, &status, 0) == pid &&
          WIFEXITED(status) && !WEXITSTATUS(status), "restart child exit and inherited flags");
  }
  action.sa_flags = SA_RESTART | 2;
  check(sigaction(SIGALRM, &action, NULL) == -1 && errno == EINVAL &&
        sigaction(SIGALRM, NULL, &old) == 0 && old.sa_flags == SA_RESTART,
        "unknown signal flags rejected without mutation");
  pid = fork();
  check(pid >= 0, "restart wait child");
  if(!pid){
    sleep(2);
    _exit(17);
  }
  caught = 0;
  alarm(1);
  check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
        WEXITSTATUS(status) == 17 && caught == SIGALRM, "restart waitpid");
  alarm(0);
  caught = 0;
  alarm(1);
  check(poll(NULL, 0, 3000) == -1 && errno == EINTR && caught == SIGALRM,
        "poll not restarted");
  alarm(0);
  check(pipe(fd) == 0, "partial write pipe");
  caught = 0;
  alarm(1);
  result = write(fd[1], block, sizeof(block));
  check(result > 0 && result < (int)sizeof(block) && caught == SIGALRM,
        "partial pipe write not replayed");
  alarm(0);
  check(close(fd[1]) == 0 && read(fd[0], block, sizeof(block)) == result &&
        read(fd[0], &byte, 1) == 0 && close(fd[0]) == 0, "partial write byte count");
  pid = fork();
  check(pid >= 0, "restart exec child");
  if(!pid){
    execl("/bin/libctest", "libctest", "sigrestart-exec-check", (char*)0);
    _exit(1);
  }
  check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
        !WEXITSTATUS(status), "exec resets caught signal flags");
  check(sigaction(SIGALRM, &saved, NULL) == 0, "restore alarm handler");
  puts("SIGNAL RESTART TESTS PASSED");
}

static void
events(void)
{
  struct sigaction action = { .sa_handler = handler }, old;
  sigset_t mask, pending, empty;
  fd_set rd;
  struct timeval before, after, timeout = {0, 0};
  int fds[2], status, pid;
  char byte;
  volatile double a = 1.5, x = 0.25;

  check(gettimeofday(&before, NULL) == 0 && before.tv_sec > 946684800L, "rtc time");
  check(usleep(30000) == 0 && gettimeofday(&after, NULL) == 0 &&
        (after.tv_sec > before.tv_sec || after.tv_usec > before.tv_usec), "sleep and clock");
  struct timespec mt0, mt1, resolution;
  check(clock_getres(CLOCK_MONOTONIC, &resolution) == 0 && resolution.tv_sec == 0 &&
        resolution.tv_nsec == 10000000, "clock resolution");
  check(clock_gettime(CLOCK_MONOTONIC, &mt0) == 0 && usleep(30000) == 0 &&
        clock_gettime(CLOCK_MONOTONIC, &mt1) == 0 &&
        (mt1.tv_sec > mt0.tv_sec || (mt1.tv_sec == mt0.tv_sec && mt1.tv_nsec > mt0.tv_nsec)), "monotonic clock");
  check(clock_gettime(CLOCK_REALTIME, &mt1) == 0 && mt1.tv_sec >= before.tv_sec, "realtime clock");
  check(clock_gettime(-1, &mt1) < 0 && errno == EINVAL, "invalid clock id");
  check(sigaction(SIGINT, &action, &old) == 0 && old.sa_handler == SIG_DFL &&
        sigaction(SIGINT, NULL, &old) == 0 && old.sa_handler == handler, "sigaction query");
  check(kill(getpid(), 0) == 0 && kill(2147483647, 0) == -1 && errno == ESRCH &&
        kill(getpid(), NSIG) == -1 && errno == EINVAL &&
        sigpending(NULL) == -1 && errno == EFAULT, "signal error codes");
  pid_t parent = getpid();
  pid = fork();
  check(pid >= 0, "signal permission child");
  if(!pid){
    if(getuid() == 0)
      _exit(setuid(1000) != 0 || kill(parent, 0) != -1 || errno != EPERM);
    _exit(0);
  }
  check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status),
        "signal permission enforcement");
  sigemptyset(&mask);
  sigaddset(&mask, SIGINT);
  check(sigprocmask(SIG_BLOCK, &mask, NULL) == 0 && raise(SIGINT) == 0 && !caught &&
        sigprocmask(SIG_UNBLOCK, &mask, NULL) == 0 && caught == SIGINT, "signal mask");
  caught = 0;
  check(sigprocmask(SIG_BLOCK, &mask, NULL) == 0 && raise(SIGINT) == 0 &&
        sigpending(&pending) == 0 && sigismember(&pending, SIGINT) == 1 && !caught,
        "blocked signal pending");
  sigemptyset(&empty);
  check(sigsuspend(&empty) == -1 && errno == EINTR && caught == SIGINT &&
        sigprocmask(SIG_BLOCK, NULL, &pending) == 0 && sigismember(&pending, SIGINT) == 1 &&
        sigpending(&pending) == 0 && sigismember(&pending, SIGINT) == 0 &&
        sigprocmask(SIG_UNBLOCK, &mask, NULL) == 0, "sigsuspend restores mask");
  pid = fork();
  check(pid >= 0, "deferred stop signal child");
  if(!pid){
    caught = deferred_ok = 0;
    if(signal(SIGTSTP, handler) == SIG_ERR || signal(SIGUSR1, nested_stop) == SIG_ERR ||
       raise(SIGUSR1) != 0)
      _exit(1);
    _exit(!deferred_ok || caught != SIGTSTP);
  }
  check(waitpid(pid, &status, WUNTRACED) == pid, "deferred stop signal wait");
  if(WIFSTOPPED(status)){
    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
    check(0, "caught stop signal must not stop an active handler");
  }
  check(WIFEXITED(status) && !WEXITSTATUS(status), "deferred stop signal delivery");
  if(!setjmp(jump))
    longjmp(jump, 1);
  check(pipe(fds) == 0 && fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0 &&
        read(fds[0], &byte, 1) == -1 && errno == EAGAIN, "nonblocking pipe");
  FD_ZERO(&rd);
  FD_SET(fds[0], &rd);
  check(select(fds[0]+1, &rd, NULL, NULL, &timeout) == 0 && !FD_ISSET(fds[0], &rd), "poll empty pipe");
  pid = fork();
  check(pid >= 0, "fork");
  if(!pid){
    close(fds[0]);
    usleep(20000);
    _exit(write(fds[1], "k", 1) != 1);
  }
  close(fds[1]);
  FD_SET(fds[0], &rd);
  timeout = (struct timeval){1,0};
  check(select(fds[0]+1, &rd, NULL, NULL, &timeout) == 1 && FD_ISSET(fds[0], &rd) &&
        read(fds[0], &byte, 1) == 1 && byte == 'k', "select readable pipe");
  check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status), "wait child");
  close(fds[0]);
  check(fabs(sin(x)*sin(x) + cos(x)*cos(x) - 1.0) < 1e-9 &&
        sqrt(9.0) == 3.0 && floor(-a) == -2.0 && ceil(-a) == -1.0 &&
        fabs(atan2(1.0, 0.0) - M_PI/2) < 1e-9, "x87 math");
}

static void
high_descriptors(void)
{
  struct rlimit original, lowered;
  int p[2], a, b, pid, status;
  char byte;
  fd_set readset;
  struct timeval timeout = {0, 0};

  check(getrlimit(RLIMIT_NOFILE, &original) == 0 && original.rlim_cur >= 42,
        "descriptor limit");
  check(pipe(p) == 0, "high descriptor pipe");
  a = fcntl(p[0], F_DUPFD, 40);
  b = fcntl(p[0], F_DUPFD_CLOEXEC, 41);
  check(a == 40 && b == 41 && fcntl(a, F_GETFD) == 0 &&
        fcntl(b, F_GETFD) == FD_CLOEXEC, "high descriptor flags");
  check(write(p[1], "q", 1) == 1, "high descriptor write");
  FD_ZERO(&readset);
  FD_SET(a, &readset);
  check(select(a+1, &readset, NULL, NULL, &timeout) == 1 &&
        FD_ISSET(a, &readset), "high descriptor select");
  struct pollfd item = {a, POLLIN, 0};
  check(poll(&item, 1, 0) == 1 && (item.revents & POLLIN), "high descriptor poll");
  lowered = original;
  lowered.rlim_cur = 8;
  check(setrlimit(RLIMIT_NOFILE, &lowered) == 0 &&
        fcntl(a, F_GETFD) == 0 && dup2(a, b+1) == -1 && errno == EBADF,
        "lowered limit preserves existing descriptors");
  pid = fork();
  check(pid >= 0, "high descriptor fork");
  if(!pid){
    char *args[] = {"libctest", "fd-exec-check", NULL};
    check(fcntl(a, F_GETFD) == 0 && fcntl(b, F_GETFD) == FD_CLOEXEC,
          "fork descriptor inheritance");
    execv("/bin/libctest", args);
    _exit(127);
  }
  check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
        WEXITSTATUS(status) == 0, "high descriptor exec inheritance");
  check(read(a, &byte, 1) == 1 && byte == 'q', "parent high descriptor");
  check(setrlimit(RLIMIT_NOFILE, &original) == 0, "restore descriptor limit");
  close(a); close(b); close(p[0]); close(p[1]);
}

static void
process_limits(void)
{
  struct rlimit limit, small = {2, 2};
  int runner, child, status;

  check(getrlimit(RLIMIT_NPROC, &limit) == 0 &&
        limit.rlim_cur <= limit.rlim_max, "process limit query");
  if(getuid()){
    puts("PROCESS LIMIT TEST SKIPPED (requires root)");
    return;
  }
  runner = fork();
  check(runner >= 0, "process limit runner");
  if(!runner){
    check(setrlimit(RLIMIT_NPROC, &small) == 0 && setuid(60000) == 0,
          "set process quota and drop privileges");
    check(getrlimit(RLIMIT_NPROC, &limit) == 0 &&
          limit.rlim_cur == 2 && limit.rlim_max == 2,
          "process quota retained after uid change");
    limit.rlim_cur = 3;
    check(setrlimit(RLIMIT_NPROC, &limit) == -1 && errno == EINVAL,
          "invalid process soft limit rejected");
    limit.rlim_cur = 2;
    limit.rlim_max = 3;
    check(setrlimit(RLIMIT_NPROC, &limit) == -1 && errno == EPERM,
          "unprivileged process hard limit increase rejected");
    check(getrlimit(RLIMIT_NPROC, &limit) == 0 &&
          limit.rlim_cur == 2 && limit.rlim_max == 2,
          "rejected process limit changes preserve quota");
    child = fork();
    check(child >= 0, "fork within uid quota");
    if(!child){
      check(getrlimit(RLIMIT_NPROC, &limit) == 0 &&
            limit.rlim_cur == 2 && limit.rlim_max == 2,
            "fork inherits process quota");
      _exit(0);
    }
    check(fork() == -1 && errno == EAGAIN, "uid quota includes unreaped child");
    check(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
          WEXITSTATUS(status) == 0, "reap child at uid quota");
    child = fork();
    check(child >= 0, "fork after quota recovery");
    if(!child)
      _exit(0);
    check(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
          WEXITSTATUS(status) == 0, "recovered child reaped");
    _exit(0);
  }
  check(waitpid(runner, &status, 0) == runner && WIFEXITED(status) &&
        WEXITSTATUS(status) == 0, "uid quota runner");
  puts("PROCESS LIMIT TESTS PASSED");
}

static void
inode_pressure(void)
{
  enum { workers = 6, files = 48 };
  char dir[64], path[96], byte;
  int ready[2], release[2], kids[workers], count = 0, ok = 1;

  snprintf(dir, sizeof(dir), "/tmp/p9-inodes-%d", getpid());
  check(mkdir(dir, 0700) == 0, "inode pressure directory");
  check(pipe(ready) == 0 && pipe(release) == 0, "inode pressure pipes");
  for(int i = 0; i < workers; i++){
    int pid = fork();
    if(pid < 0){
      ok = 0;
      break;
    }
    if(!pid){
      int fds[files], n = 0, good = 1;
      close(ready[0]);
      close(release[1]);
      for(int j = 0; j < files; j++){
        snprintf(path, sizeof(path), "%s/%d-%d", dir, i, j);
        int fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
        if(fd < 0){
          unlink(path);
          good = 0;
          break;
        }
        fds[n++] = fd;
      }
      byte = good ? 'y' : 'n';
      if(write(ready[1], &byte, 1) != 1)
        good = 0;
      close(ready[1]);
      if(read(release[0], &byte, 1) != 0)
        good = 0;
      close(release[0]);
      for(int j = 0; j < n; j++){
        snprintf(path, sizeof(path), "%s/%d-%d", dir, i, j);
        if(close(fds[j]) < 0 || unlink(path) < 0)
          good = 0;
      }
      _exit(good ? 0 : 1);
    }
    kids[count++] = pid;
  }
  close(ready[1]);
  close(release[0]);
  for(int i = 0; i < count; i++){
    if(read(ready[0], &byte, 1) != 1){
      ok = 0;
      break;
    }
    if(byte != 'y')
      ok = 0;
  }
  close(ready[0]);
  close(release[1]);
  for(int i = 0; i < count; i++){
    int status;
    if(waitpid(kids[i], &status, 0) != kids[i] || !WIFEXITED(status) || WEXITSTATUS(status))
      ok = 0;
  }
  check(rmdir(dir) == 0 && count == workers && ok, "288 simultaneous distinct open inodes");
  puts("INODE AND FILE POOL TESTS PASSED (288 simultaneous files)");
}

static void
graphics(void)
{
  struct fbinfo info;
  struct fbmode video;
  struct fbscanout scanout;
  struct fbpanel panel;
  struct fbedid edid;
  unsigned percent = 0;
  struct input_event event;
  int mode, status, pid, fd, kbd;
  size_t size;
  volatile unsigned *pixels;

  kbd = open("/dev/keyboard", O_RDONLY | O_NONBLOCK);
  check(kbd >= 0 && ioctl(kbd, KBDIOGETMODE, &mode) == 0 && mode == KBD_MODE_SET1,
        "keyboard mode");
  while(read(kbd, &event, sizeof(event)) > 0)
    check(event.type == INPUT_KEY, "keyboard record");
  check(errno == EAGAIN, "nonblocking keyboard");
  check(ioctl(kbd, FBIOGETSCANOUT, &scanout) < 0 && errno == ENOTTY,
        "scanout requires framebuffer descriptor");
  check(ioctl(kbd, FBIOGETPANEL, &panel) < 0 && errno == ENOTTY, "panel device boundary");
  check(ioctl(kbd, FBIOGETEDID, &edid) < 0 && errno == ENOTTY, "edid device boundary");
  check(ioctl(kbd, FBIOSETBRIGHTNESS, &percent) < 0 && errno == ENOTTY, "brightness device boundary");
  close(kbd);
  fd = open("/dev/fb0", O_RDWR);
  check(fd >= 0 && ioctl(fd, FBIOGETINFO, &info) == 0 && info.bits_per_pixel == 32 &&
        info.width && info.height && info.stride >= info.width*4, "framebuffer geometry");
  check(ioctl(fd, FBIOGETMODE, &video) == 0, "framebuffer backend");
  check(ioctl(fd, FBIOGETSCANOUT, (void*)0x80000000U) < 0 && errno == EFAULT,
        "scanout pointer boundary");
  if(video.backend == FB_MODE_GM45)
    check(ioctl(fd, FBIOGETSCANOUT, &scanout) == 0 && scanout.plane < 2 && scanout.pipe < 2,
          "gm45 scanout");
  else
    check(ioctl(fd, FBIOGETSCANOUT, &scanout) < 0 && errno == ENOTTY, "non-gm45 scanout rejection");
  check(ioctl(fd, FBIOGETPANEL, (void*)0x80000000U) < 0 && errno == EFAULT,
        "panel pointer boundary");
  check(ioctl(fd, FBIOGETEDID, (void*)0x80000000U) < 0 && errno == EFAULT,
        "edid pointer boundary");
  if(geteuid() == 0){
    check(ioctl(fd, FBIOSETBRIGHTNESS, (void*)0x80000000U) < 0 && errno == EFAULT,
          "brightness pointer boundary");
    check(ioctl(fd, FBIOSETBRIGHTNESS, &percent) < 0 && errno == EINVAL,
          "brightness zero rejection");
    int ro = open("/dev/fb0", O_RDONLY);
    check(ro >= 0 && ioctl(ro, FBIOSETBRIGHTNESS, &percent) < 0 && errno == EACCES && close(ro) == 0,
          "brightness requires writable framebuffer");
    for(int policy = 0; policy < 3; policy++){
      pid = fork();
      check(pid >= 0, "fork brightness policy");
      if(!pid){
        if(policy == 0)
          check(setresuid(62000, 62000, 62000) == 0, "drop brightness privilege");
        else if(policy == 1)
          check(pledge("stdio", NULL) == 0, "pledge brightness policy");
        else
          check(unveil(NULL, NULL) == 0, "unveil brightness policy");
        check(ioctl(fd, FBIOSETBRIGHTNESS, &percent) < 0 && errno == EACCES,
              "inherited framebuffer brightness denied");
        _exit(0);
      }
      check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status),
            "brightness policy child");
    }
  }
  if(video.backend == FB_MODE_GM45){
    check(ioctl(fd, FBIOGETPANEL, &panel) == 0, "gm45 panel query");
    if(panel.flags & FB_PANEL_EDID){
      unsigned sum = 0;
      check(ioctl(fd, FBIOGETEDID, &edid) == 0, "gm45 edid query");
      for(unsigned i = 0; i < FB_EDID_SIZE; i++)
        sum += edid.bytes[i];
      check(!(sum & 255), "edid checksum");
    }
  } else {
    check(ioctl(fd, FBIOGETPANEL, &panel) < 0 && errno == ENOTTY, "non-gm45 panel rejection");
    check(ioctl(fd, FBIOGETEDID, &edid) < 0 && errno == ENOTTY, "non-gm45 edid rejection");
  }
  size = info.stride * info.height;
  check(mmap(NULL, size+1, PROT_READ, MAP_SHARED, fd, 0) == MAP_FAILED && errno == EINVAL,
        "framebuffer size boundary");
  pixels = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  check(pixels != MAP_FAILED && close(fd) == 0, "map framebuffer");
  pixels[0] = 0x00ff0099U;
  pid = fork();
  check(pid >= 0, "fork with framebuffer");
  if(!pid){
    int valid = pixels[0] == 0x00ff0099U;
    pixels[1] = 0x0000ff66U;
    _exit(!valid);
  }
  check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && !WEXITSTATUS(status) &&
        pixels[1] == 0x0000ff66U, "shared pixels");
  check(munmap((void *)pixels, size) == 0, "unmap framebuffer");
}

static void
device_events(void)
{
  int kbd = open("/dev/keyboard", O_RDONLY | O_NONBLOCK);
  int mouse = open("/dev/mouse", O_RDONLY | O_NONBLOCK);
  int nfds = (kbd > mouse ? kbd : mouse) + 1;
  struct input_event event;
  int saw_key = 0, saw_pointer = 0;
  fd_set set;
  struct timeval tv = {3,0};

  check(kbd >= 0 && mouse >= 0, "open input devices");
  while(read(kbd, &event, sizeof(event)) > 0)
    ;
  while(read(mouse, &event, sizeof(event)) > 0)
    ;
  puts("INPUT WAIT");
  while(!saw_key || !saw_pointer){
    FD_ZERO(&set);
    if(!saw_key) FD_SET(kbd, &set);
    if(!saw_pointer) FD_SET(mouse, &set);
    check(select(nfds, &set, NULL, NULL, &tv) > 0, "select on input devices");
    if(FD_ISSET(kbd, &set) && read(kbd, &event, sizeof(event)) == sizeof(event))
      saw_key = event.type == INPUT_KEY;
    if(FD_ISSET(mouse, &set) && read(mouse, &event, sizeof(event)) == sizeof(event))
      saw_pointer = event.type == INPUT_RELATIVE && event.x == 13 && event.y == 7;
  }
  close(kbd);
  close(mouse);
  puts("INPUT TESTS PASSED");
}

static void
procargv_check(int argc, char **argv)
{
  char buf[PROCARGV_MAX];
  int size = getprocargv(getpid(), buf, sizeof(buf));
  int off = 0, status;
  check(size > 0, "read exec arguments");
  for(int i = 0; i < argc; i++){
    int n = strlen(argv[i]) + 1;
    check(off + n <= size && !memcmp(buf + off, argv[i], n), "exec argument contents");
    off += n;
  }
  check(off == size, "exec argument size");
  if(size > 1)
    check(getprocargv(getpid(), buf, 1) < 0, "short argument buffer rejected");
  check(getprocargv(-1, buf, sizeof(buf)) < 0, "invalid pid rejected");
  pid_t child = fork();
  check(child >= 0, "fork for argument snapshot");
  if(!child){
    check(getprocargv(getpid(), buf, sizeof(buf)) == size, "fork inherits arguments");
    check(getprocargv(getppid(), buf, sizeof(buf)) == size, "same uid lookup");
    if(!getuid()){
      check(setuid(1) == 0, "change uid for argument access test");
      check(getprocargv(getppid(), buf, sizeof(buf)) < 0, "cross uid lookup rejected");
      check(getprocargv(getpid(), buf, sizeof(buf)) < 0, "old uid arguments cleared");
    }
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "argument snapshot child");
  puts("PROCESS ARGUMENT TESTS PASSED");
}

extern int raw_doas(const char *, char *const [], const char *) __asm__("doas");

static void
credential_ids(void)
{
  const char *path = "/tmp/libctest-credentials";
  uid_t r, e, s;
  gid_t gr, ge, gs;
  int status, fd;
  pid_t child, grandchild;

  if(geteuid()){
    puts("CREDENTIAL ID TESTS SKIPPED (root required)");
    return;
  }
  fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
  check(fd >= 0, "create credential test file");
  check(close(fd) == 0, "close credential test file");
  child = fork();
  check(child >= 0, "fork credential test");
  if(!child){
    check(getresuid(&r, &e, &s) == 0 && !r && !e && !s, "initial user ids");
    check(getresgid(&gr, &ge, &gs) == 0 && !gr && !ge && !gs, "initial group ids");
    r = 123;
    check(getresuid(&r, NULL, &s) == -1 && errno == EFAULT && r == 123,
          "invalid credential output rejected before copying");
    check(setresgid(62000, 62001, 62002) == 0 &&
          getgid() == 62000 && getegid() == 62001, "split group ids");
    check(setresuid(62000, 0, 0) == 0 && getuid() == 62000 && !geteuid(),
          "split root identity");
    char *args[] = {"/bin/id", NULL};
    check(raw_doas(args[0], args, "") == -EPERM, "split identity denied by doas");
    check(access(path, R_OK) == -1 && errno == EACCES, "access uses real uid");
    fd = open(path, O_RDONLY);
    check(fd >= 0 && close(fd) == 0, "open uses effective uid");
    check(seteuid(62000) == 0 && geteuid() == 62000, "temporary uid drop");
    check(open(path, O_RDONLY) == -1, "effective uid denied root file");
    check(setresuid(-1, 62001, -1) == -1 && errno == EPERM,
          "unprivileged adoption of unrelated uid denied");
    check(setresgid(-1, 62003, -1) == -1 && errno == EPERM,
          "unprivileged adoption of unrelated gid denied");
    check(setegid(62002) == 0 && getegid() == 62002, "saved gid restoration");
    check(getresuid(&r, &e, &s) == 0 && r == 62000 && e == 62000 && !s,
          "denied transitions preserve uid state");
    check(setegid(62000) == 0, "switch to real gid");
    grandchild = fork();
    check(grandchild >= 0, "fork split identity");
    if(!grandchild){
      check(getresgid(&gr, &ge, &gs) == 0 && gr == 62000 && ge == 62000 && gs == 62002 &&
            getresuid(&r, &e, &s) == 0 && r == 62000 && e == 62000 && !s,
            "fork inherits all ids");
      execl("/bin/libctest", "libctest", "cred-exec-check", (char*)0);
      _exit(1);
    }
    check(waitpid(grandchild, &status, 0) == grandchild && WIFEXITED(status) && !WEXITSTATUS(status),
          "exec credential child");
    check(seteuid(0) == 0 && !geteuid(), "saved root uid restoration");
    check(setgid(62000) == 0 && getresgid(&gr, &ge, &gs) == 0 && gr == 62000 &&
          ge == 62000 && gs == 62000, "permanent gid drop");
    check(setuid(62000) == 0 && getresuid(&r, &e, &s) == 0 && r == 62000 && e == 62000 && s == 62000,
          "permanent uid drop");
    check(seteuid(0) == -1 && errno == EPERM && setegid(0) == -1 && errno == EPERM,
          "permanent drop cannot be reversed");
    check(setuid(65536) == -1 && errno == EINVAL && setgid(65536) == -1 && errno == EINVAL,
          "invalid uid and gid rejected");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "credential test child");
  check(unlink(path) == 0, "remove credential test file");
  puts("CREDENTIAL ID TESTS PASSED");
}

static void
credential_exec_check(void)
{
  uid_t r, e, s;
  gid_t gr, ge, gs;

  check(getresuid(&r, &e, &s) == 0 && r == 62000 && e == 62000 && s == 62000,
        "exec resets saved uid to effective uid");
  check(getresgid(&gr, &ge, &gs) == 0 && gr == 62000 && ge == 62000 && gs == 62000,
        "exec resets saved gid to effective gid");
  check(seteuid(0) == -1 && errno == EPERM, "exec cannot regain dropped root uid");
}

static void
pledge_exec_check(void)
{
  check(pledge("stdio rpath", NULL) == -1 && errno == EPERM,
        "exec cannot regain surrendered promises");
  check(open("/etc/hostname", O_RDONLY) == -1 && errno == EACCES,
        "exec promises deny path opens");
  check(fork() == -1 && errno == EACCES, "exec promises deny fork");
}

static void
sandbox(void)
{
  const char *path = "/tmp/libctest-pledge";
  const char *readonly = "/tmp/libctest-pledge-read";
  int status, fd;
  pid_t child, grandchild;
  char *args[] = {"/bin/id", NULL};
  extern int randomctl(int, void *, int);

  fd = open(readonly, O_WRONLY | O_CREAT | O_EXCL, 0600);
  check(fd >= 0 && write(fd, "x", 1) == 1 && close(fd) == 0,
        "create pledge test fixture");
  child = fork();
  check(child >= 0, "fork pledge test");
  if(!child){
    check(pledge((const char*)0x80000000U, NULL) == -1 && errno == EFAULT,
          "invalid pledge pointer rejected");
    check(pledge("stdio rpath unknown", NULL) == -1 && errno == EINVAL,
          "unknown pledge promise rejected");
    char *pages = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    check(pages != MAP_FAILED, "map pledge string pages");
    memset(pages + 8192 - 16, 'x', 16);
    check(pledge(pages + 8192 - 16, NULL) == -1 && errno == EFAULT,
          "unterminated pledge string at mapping boundary");
    memset(pages, 'x', 4096);
    check(pledge(pages, NULL) == -1 && errno == EFAULT,
          "unterminated oversized pledge string");
    strcpy(pages + 4093, "stdio rpath proc exec");
    check(pledge(pages + 4093, "stdio") == 0, "cross page pledge and exec promises");
    check(munmap(pages, 8192) == 0, "unmap pledge string pages");
    check(pledge(NULL, "stdio rpath") == -1 && errno == EPERM,
          "exec promises cannot expand");
    fd = open("/etc/hostname", O_RDONLY);
    check(fd >= 0 && close(fd) == 0, "rpath permits ordinary file open");
    check(open(readonly, O_WRONLY | O_TRUNC) == -1 && errno == EACCES,
          "rpath cannot truncate");
    check(open("/dev/console", O_RDONLY) == -1 && errno == EACCES,
          "pledge denies new device open");
    check(open(path, O_WRONLY | O_CREAT | O_EXCL, 0600) == -1 && errno == EACCES,
          "missing cpath and wpath deny creation");
    check(socket(AF_INET, SOCK_STREAM, 0) == -1 && errno == EACCES,
          "network syscall denied");
    check(raw_doas(args[0], args, "") == -EACCES,
          "doas denied before authorization");
    check(randomctl(RANDOM_SEED, NULL, 0) == -EACCES,
          "random seed operation denied");
    check(seteuid(geteuid()) == -1 && errno == EACCES, "id promise required");
    grandchild = fork();
    check(grandchild >= 0, "fork pledged child");
    if(!grandchild){
      check(pledge("stdio rpath proc exec wpath", NULL) == -1 && errno == EPERM,
            "fork inherits restrictions");
      check(execl("/tmp/libctest-pledge-missing", "missing", (char*)0) == -1,
            "failed exec returns");
      fd = open("/etc/hostname", O_RDONLY);
      check(fd >= 0 && close(fd) == 0, "failed exec preserves promises");
      execl("/bin/libctest", "libctest", "pledge-exec-check", (char*)0);
      _exit(1);
    }
    check(waitpid(grandchild, &status, 0) == grandchild && WIFEXITED(status) && !WEXITSTATUS(status),
          "exec promises child");
    fd = open("/etc/hostname", O_RDONLY);
    check(fd >= 0, "open before surrendering rpath");
    check(pledge("stdio", NULL) == 0, "reduce current promises");
    char byte;
    check(read(fd, &byte, 1) == 1 && close(fd) == 0, "inherited descriptor remains usable");
    check(open("/etc/hostname", O_RDONLY) == -1 && errno == EACCES, "rpath surrendered");
    check(pledge("stdio rpath", NULL) == -1 && errno == EPERM, "cannot regain rpath");
    check(fork() == -1 && errno == EACCES, "proc surrendered");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "pledge policy child");
  char byte;
  fd = open(readonly, O_RDONLY);
  check(fd >= 0 && read(fd, &byte, 1) == 1 && byte == 'x' && close(fd) == 0,
        "denied truncation preserved file");
  check(unlink(readonly) == 0, "remove pledge test fixture");
  child = fork();
  check(child >= 0, "fork pledge write test");
  if(!child){
    check(pledge("stdio wpath cpath", NULL) == 0, "write and create promises");
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    check(fd >= 0 && write(fd, "x", 1) == 1 && close(fd) == 0, "allowed create and write");
    check(open(path, O_RDONLY) == -1 && errno == EACCES, "write promise does not permit read open");
    check(unlink(path) == 0, "cpath permits unlink");
    check(pledge("", NULL) == 0, "empty promise set");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "pledge write child");
  puts("PLEDGE TESTS PASSED");
}

static void
network_sandbox(void)
{
  const char *path = "/tmp/libctest-pledge-socket";
  struct sockaddr_un un = { .sun_family = AF_UNIX };
  struct sockaddr_in in = { .sin_family = AF_INET };
  struct ip4config cfg;
  extern int p9_ip4config(int, struct ip4config *);
  int status, u, d, server, client, peer, opt = 1;
  char byte;
  pid_t child;

  strcpy(un.sun_path, path);
  in.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  in.sin_port = htons(49193);
  u = socket(AF_UNIX, SOCK_STREAM, 0);
  d = socket(AF_INET, SOCK_DGRAM, 0);
  check(u >= 0 && d >= 0, "create inherited network descriptors");
  child = fork();
  check(child >= 0, "fork inet pledge test");
  if(!child){
    check(pledge("stdio inet", NULL) == 0, "inet promise");
    check(socket(AF_UNIX, SOCK_STREAM, 0) == -1 && errno == EACCES, "inet cannot create Unix socket");
    check(bind(u, (struct sockaddr*)&un, sizeof(un)) == -1 && errno == EACCES, "inet cannot bind inherited Unix socket");
    check(connect(u, (struct sockaddr*)&un, sizeof(un)) == -1 && errno == EACCES, "inet cannot connect inherited Unix socket");
    check(setsockopt(d, SOL_SOCKET, SO_BROADCAST, &opt, sizeof(opt)) == 0, "inet UDP option");
    memset(&cfg, 0, sizeof(cfg));
    check(p9_ip4config(IP4_GET, &cfg) == 0 || errno == ENODEV, "inet read network configuration");
    check(p9_ip4config(IP4_SET, &cfg) == -1 && errno == EACCES, "inet cannot configure network");
    int udp = socket(AF_INET, SOCK_DGRAM, 0);
    check(udp >= 0 && bind(udp, (struct sockaddr*)&in, sizeof(in)) == 0, "inet UDP loopback bind");
    struct sockaddr_in source = in;
    /* local tests must work before trusted entropy is available */
    source.sin_port = htons(49194);
    check(bind(d, (struct sockaddr*)&source, sizeof(source)) == 0, "inet UDP source bind");
    check(sendto(d, "d", 1, 0, (struct sockaddr*)&in, sizeof(in)) == 1, "inet UDP send");
    check(recvfrom(udp, &byte, 1, MSG_DONTWAIT, NULL, NULL) == 1 && byte == 'd', "inet UDP receive");
    check(close(udp) == 0, "close UDP receiver");
    server = socket(AF_INET, SOCK_STREAM, 0);
    client = socket(AF_INET, SOCK_STREAM, 0);
    check(server >= 0 && client >= 0, "inet stream sockets");
    check(bind(server, (struct sockaddr*)&in, sizeof(in)) == 0 && listen(server, 1) == 0, "inet loopback listener");
    check(connect(client, (struct sockaddr*)&in, sizeof(in)) == 0, "inet loopback connect");
    peer = accept(server, NULL, NULL);
    check(peer >= 0 && send(client, "i", 1, 0) == 1 && recv(peer, &byte, 1, 0) == 1 && byte == 'i', "inet data transfer");
    check(pledge("stdio", NULL) == 0, "drop inet promise");
    check(send(client, "x", 1, 0) == -1 && errno == EACCES, "explicit send denied after drop");
    check(write(client, "s", 1) == 1 && read(peer, &byte, 1) == 1 && byte == 's', "existing descriptor I/O preserved");
    check(pledge("stdio inet", NULL) == -1 && errno == EPERM, "cannot regain inet");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child, "wait for inet pledge child");
  if(!WIFEXITED(status) || WEXITSTATUS(status)){
    fprintf(stderr, "libctest: inet pledge child failed (status 0x%x)\n", status);
    exit(1);
  }
  child = fork();
  check(child >= 0, "fork Unix pathname pledge test");
  if(!child){
    check(pledge("stdio unix", NULL) == 0, "Unix promise without paths");
    check(bind(u, (struct sockaddr*)&un, sizeof(un)) == -1 && errno == EACCES, "Unix bind requires cpath");
    check(connect(u, (struct sockaddr*)&un, sizeof(un)) == -1 && errno == EACCES, "Unix connect requires rpath");
    check(socket(AF_INET, SOCK_DGRAM, 0) == -1 && errno == EACCES, "Unix cannot create UDP socket");
    check(setsockopt(d, SOL_SOCKET, SO_BROADCAST, &opt, sizeof(opt)) == -1 && errno == EACCES, "Unix cannot configure inherited UDP socket");
    check(sendto(d, "x", 1, 0, (struct sockaddr*)&in, sizeof(in)) == -1 && errno == EACCES, "Unix cannot send to UDP destination");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status), "Unix pathname pledge child");
  child = fork();
  check(child >= 0, "fork Unix transfer pledge test");
  if(!child){
    check(pledge("stdio unix rpath cpath", NULL) == 0, "Unix and pathname promises");
    server = socket(AF_UNIX, SOCK_STREAM, 0);
    client = socket(AF_UNIX, SOCK_STREAM, 0);
    check(server >= 0 && client >= 0, "Unix sockets");
    check(bind(server, (struct sockaddr*)&un, sizeof(un)) == 0 && listen(server, 1) == 0, "Unix listener");
    check(connect(client, (struct sockaddr*)&un, sizeof(un)) == 0, "Unix connect");
    peer = accept(server, NULL, NULL);
    check(peer >= 0 && send(client, "u", 1, 0) == 1 && recv(peer, &byte, 1, 0) == 1 && byte == 'u', "Unix data transfer");
    check(unlink(path) == 0, "remove Unix fixture");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status), "Unix transfer pledge child");
  check(close(u) == 0 && close(d) == 0, "close inherited network fixtures");
  puts("NETWORK PLEDGE TESTS PASSED");
}

extern volatile unsigned int __stack_chk_guard;

static void
unveil_exec_check(void)
{
  int fd = open("/tmp/p9uv-a", O_RDONLY);
  check(fd >= 0 && close(fd) == 0, "unveiled file survives exec");
  check(open("/tmp/p9uv-b", O_RDONLY) < 0 && errno == EACCES,
        "exec keeps hidden file denied");
  check(unveil("/tmp/p9uv-b", "r") < 0 && errno == EPERM,
        "exec locks unveil configuration");
}

static void
unveil_tests(void)
{
  const char *a = "/tmp/p9uv-a", *b = "/tmp/p9uv-b", *alias = "/tmp/p9uv-link";
  int fd, status, ready[2], proceed[2];
  char byte;
  const char *old = "/tmp/p9uv-old", *sym = "/tmp/p9uv-sym";
  struct stat st;

  unlink(old);
  unlink(sym);
  unlink(a);
  unlink(b);
  unlink(alias);
  fd = open(a, O_WRONLY | O_CREAT | O_EXCL, 0600);
  check(fd >= 0 && write(fd, "a", 1) == 1 && close(fd) == 0, "unveil fixture a");
  fd = open(b, O_WRONLY | O_CREAT | O_EXCL, 0600);
  check(fd >= 0 && write(fd, "b", 1) == 1 && close(fd) == 0, "unveil fixture b");
  check(link(a, alias) == 0 && symlink(b, sym) == 0, "unveil link fixtures");
  pid_t child = fork();
  check(child >= 0, "fork unveil test");
  if(!child){
    check(unveil("/tmp", "r") < 0 && errno == EINVAL, "directory rule unsupported");
    check(unveil(a, "w") < 0 && errno == EINVAL, "write rule unsupported");
    check(unveil(a, "r") == 0 && unveil("/bin/libctest", "x") == 0,
          "add read and executable rules");
    check(unveil(NULL, NULL) == 0, "lock unveil");
    check(unveil(b, "r") < 0 && errno == EPERM, "locked unveil cannot widen");
    fd = open(a, O_RDONLY);
    check(fd >= 0 && close(fd) == 0 && stat(a, &st) == 0, "authorized file");
    fd = open(alias, O_RDONLY);
    check(fd >= 0 && close(fd) == 0, "same pinned object through hard link");
    check(open(b, O_RDONLY) < 0 && errno == EACCES, "hidden file open denied");
    check(stat(b, &st) < 0 && errno == EACCES, "hidden file stat denied");
    check(open(sym, O_RDONLY) < 0 && errno == EACCES, "symlink to hidden file denied");
    check(open("/tmp/../tmp/p9uv-b", O_RDONLY) < 0 && errno == EACCES, "dot dot cannot bypass unveil");
    check(open(a, O_WRONLY) < 0 && errno == EACCES, "unveil write open denied");
    check(unlink(a) < 0 && errno == EACCES, "unveil unlink denied");
    check(pledge("stdio rpath proc exec", NULL) == 0, "combine pledge and unveil");
    pid_t grandchild = fork();
    check(grandchild >= 0, "fork unveiled process");
    if(!grandchild){
      check(open(b, O_RDONLY) < 0 && errno == EACCES, "fork keeps hidden file denied");
      execl("/bin/libctest", "libctest", "unveil-exec-check", (char*)0);
      _exit(1);
    }
    check(waitpid(grandchild, &status, 0) == grandchild && WIFEXITED(status) &&
          !WEXITSTATUS(status), "exec inherits unveil");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "unveil test child");
  check(pipe(ready) == 0 && pipe(proceed) == 0, "unveil replacement synchronization");
  child = fork();
  check(child >= 0, "fork unveil replacement test");
  if(!child){
    close(ready[0]);
    close(proceed[1]);
    check(unveil(a, "r") == 0 && unveil(NULL, NULL) == 0, "pin original object");
    check(write(ready[1], "r", 1) == 1 && read(proceed[0], &byte, 1) == 1,
          "wait for pathname replacement");
    check(open(a, O_RDONLY) < 0 && errno == EACCES, "replacement inode not authorized");
    fd = open(old, O_RDONLY);
    check(fd >= 0 && read(fd, &byte, 1) == 1 && byte == 'a' && close(fd) == 0,
          "renamed pinned object remains authorized");
    _exit(0);
  }
  close(ready[1]);
  close(proceed[0]);
  check(read(ready[0], &byte, 1) == 1 && rename(a, old) == 0, "rename pinned object");
  fd = open(a, O_WRONLY | O_CREAT | O_EXCL, 0600);
  check(fd >= 0 && write(fd, "n", 1) == 1 && close(fd) == 0, "replace original path");
  check(write(proceed[1], "r", 1) == 1, "resume sandboxed child");
  close(ready[0]);
  close(proceed[1]);
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "unveil replacement child");
  child = fork();
  check(child >= 0, "fork empty unveil test");
  if(!child){
    check(unveil(NULL, NULL) == 0 && open(a, O_RDONLY) < 0 && errno == EACCES,
          "empty locked unveil denies all pathname opens");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "empty unveil child");
  check(unlink(sym) == 0 && unlink(old) == 0 && unlink(alias) == 0 &&
        unlink(a) == 0 && unlink(b) == 0, "remove unveil fixtures");
  puts("UNVEIL OBJECT TESTS PASSED");
}

static __attribute__((noinline)) int
canary_corrupt(void)
{
  volatile char local[32];
  local[0] = 7;
  __stack_chk_guard ^= 0x01010100U;
  return local[0];
}

static unsigned int
proc_size(pid_t pid)
{
  static struct procinfo snapshot[NPROC];
  int n = getprocs(snapshot, NPROC);

  check(n >= 0, "read process sizes");
  for(int i = 0; i < n; i++)
    if(snapshot[i].pid == pid)
      return snapshot[i].size;
  check(0, "find process in snapshot");
  return 0;
}

static void
proc_layout_privacy(void)
{
  int status;
  pid_t parent = getpid(), child;

  check(proc_size(parent) > 0, "own process size visible");
  if(geteuid()){
    puts("PROCESS LAYOUT PRIVACY TEST SKIPPED (root required)");
    return;
  }
  child = fork();
  check(child >= 0, "fork process layout test");
  if(!child){
    check(proc_size(parent) > 0, "root process size visible");
    check(setgid(62000) == 0 && setuid(62000) == 0, "drop credentials for layout test");
    check(proc_size(parent) == 0, "foreign process size hidden");
    check(proc_size(getpid()) > 0, "own size visible after credential change");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "process layout privacy child");
  puts("PROCESS LAYOUT PRIVACY TESTS PASSED");
}

static void
elf_fixture(unsigned flags, unsigned phnum, const unsigned char *prefix,
            unsigned prefixlen, int expected)
{
  char path[] = "/tmp/p9elf-XXXXXX";
  static const unsigned char exitcode[] = {
    0x6a, 0, 0x6a, 0, 0xb8, SYS_exitstatus, 0, 0, 0, 0xcd, 0x40, 0xf4
  };
  struct {
    unsigned char ident[16];
    uint16_t type, machine;
    uint32_t version, entry, phoff, shoff, flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
  } eh = { {0x7f, 'E', 'L', 'F', 1, 1, 1}, 2, 3, 1, 0x10000000U,
           52, 0, 0, 52, 32, phnum, 0, 0, 0 };
  uint32_t ph[8] = {1, 52 + 32*phnum, 0x10000000U, 0,
                    prefixlen + sizeof(exitcode), prefixlen + sizeof(exitcode), flags, 1};
  static const uint32_t empty[8];
  int status, fd = mkstemp(path);
  pid_t child;

  _Static_assert(sizeof(eh) == 52 && sizeof(ph) == 32, "elf32 fixture layout");
  check(fd >= 0 && write(fd, &eh, sizeof(eh)) == sizeof(eh) &&
        write(fd, ph, sizeof(ph)) == sizeof(ph), "write ELF fixture headers");
  for(unsigned i = 1; i < phnum; i++)
    check(write(fd, empty, sizeof(empty)) == sizeof(empty), "write empty ELF header");
  if(prefixlen)
    check(write(fd, prefix, prefixlen) == (int)prefixlen, "write ELF fixture prefix");
  check(write(fd, exitcode, sizeof(exitcode)) == sizeof(exitcode),
        "write ELF fixture code");
  /* open creation modes cannot grant execute permission */
  check(fchmod(fd, 0700) == 0 && close(fd) == 0, "make ELF fixture executable");
  child = fork();
  check(child >= 0, "fork ELF fixture");
  if(!child){
    execl(path, path, (char*)0);
    _exit(77);
  }
  check(waitpid(child, &status, 0) == child, "wait for ELF fixture");
  check(unlink(path) == 0, "remove ELF fixture");
  if(expected < 0)
    check(WIFSIGNALED(status) && WTERMSIG(status) == -expected, "ELF fixture protection fault");
  else
    check(WIFEXITED(status) && WEXITSTATUS(status) == expected, "ELF fixture exit status");
}

static void
elf_hardening_tests(void)
{
  static const unsigned char readhole[] = {0xa1, 0, 0x10, 0, 0};
  static const unsigned char writetext[] = {0xc6, 0x05, 0, 0, 0, 0x10, 0};

  elf_fixture(5, 1, NULL, 0, 0);
  elf_fixture(7, 1, NULL, 0, 77);
  elf_fixture(5, 129, NULL, 0, 77);
  elf_fixture(5, 1, readhole, sizeof(readhole), -SIGSEGV);
  elf_fixture(5, 1, writetext, sizeof(writetext), -SIGSEGV);
  puts("ELF LOADER HARDENING TESTS PASSED");
}

static void
exec_security_tests(void)
{
  unsigned int samples[8][3];
  int status, fds[2], varied_stack = 0, varied_guard = 0, varied_map = 0;
  unsigned int seed;
  int seeded = getentropy(&seed, sizeof seed) == 0;

  for(int i = 0; i < 8; i++){
    check(pipe(fds) == 0, "exec security pipe");
    pid_t child = fork();
    check(child >= 0, "fork exec security sample");
    if(!child){
      close(fds[0]);
      check(dup2(fds[1], 1) == 1, "redirect exec security sample");
      close(fds[1]);
      execl("/bin/libctest", "libctest", "exec-security-sample", (char*)0);
      _exit(1);
    }
    close(fds[1]);
    check(read(fds[0], samples[i], sizeof samples[i]) == sizeof samples[i], "read exec security sample");
    close(fds[0]);
    check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
          "exec security child");
    varied_stack |= samples[i][0] != samples[0][0];
    varied_guard |= samples[i][1] != samples[0][1];
    varied_map |= samples[i][2] != samples[0][2];
  }
  if(seeded){
    check(varied_stack && varied_guard && varied_map, "trusted execs randomize stack mappings and guard");
    puts("EXEC ASLR TESTS PASSED");
  } else {
    puts("EXEC ASLR ENTROPY TEST SKIPPED (unseeded)");
  }
  pid_t child = fork();
  check(child >= 0, "fork stack canary test");
  if(!child){
    check(pledge("stdio", NULL) == 0, "pledge before canary mismatch");
    canary_corrupt();
    _exit(1);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 134,
        "compiler canary mismatch terminates process");
  puts("COMPILER STACK CANARY TESTS PASSED");
}

extern int klogread(char *, int);
static char logbuf[8192];

static void
kernel_log_tests(void)
{
  int n, status;
  pid_t child;

  if(geteuid() != 0){
    check(klogread(logbuf, sizeof(logbuf)) == -EPERM, "nonroot log denied");
    puts("KERNEL LOG PERMISSION TEST PASSED (nonroot)");
    return;
  }
  n = klogread(logbuf, sizeof(logbuf));
  check(n > 0 && n <= (int)sizeof(logbuf), "kernel log snapshot");
  check(memchr(logbuf, '\n', n) != NULL, "kernel log text");
  check(klogread(NULL, sizeof(logbuf)) == -EFAULT &&
        klogread(logbuf, sizeof(logbuf)-1) == -EINVAL, "kernel log invalid buffers");
  child = fork();
  check(child >= 0, "fork log permission test");
  if(!child){
    check(setuid(1000) == 0 && klogread(logbuf, sizeof(logbuf)) == -EPERM,
          "dropped privilege log denied");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "log permission child");
  child = fork();
  check(child >= 0, "fork log pledge test");
  if(!child){
    check(pledge("stdio", NULL) == 0 && klogread(logbuf, sizeof(logbuf)) == -EACCES,
          "pledged root log denied");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "log pledge child");
  child = fork();
  check(child >= 0, "fork log unveil test");
  if(!child){
    check(unveil(NULL, NULL) == 0 && klogread(logbuf, sizeof(logbuf)) == -EACCES,
          "unveiled root log denied");
    _exit(0);
  }
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status),
        "log unveil child");
  puts("KERNEL LOG TESTS PASSED");
}

int
main(int argc, char **argv)
{
  if(argc > 1 && !strcmp(argv[1], "klog")){
    kernel_log_tests();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "unveil-exec-check")){
    unveil_exec_check();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "unveil")){
    unveil_tests();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "exec-security-sample")){
    void *mapping = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if(mapping == MAP_FAILED)
      return 1;
    unsigned int sample[3] = {(unsigned int)(uintptr_t)&argc, __stack_chk_guard, (unsigned int)(uintptr_t)mapping};
    return write(1, sample, sizeof sample) == sizeof sample ? 0 : 1;
  }
  if(argc > 1 && !strcmp(argv[1], "execsecurity")){
    elf_hardening_tests();
    proc_layout_privacy();
    exec_security_tests();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "pathhardening")){
    path_hardening();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "sigrestart-exec-check")){
    struct sigaction old;
    check(sigaction(SIGALRM, NULL, &old) == 0 && old.sa_handler == SIG_DFL &&
          !old.sa_flags && !old.sa_mask, "exec resets signal disposition");
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "sigrestart")){
    signal_restart();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "pollsnapshot")){
    poll_snapshots();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "netpledge")){
    network_sandbox();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "pledge")){
    sandbox();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "pledge-exec-check")){
    pledge_exec_check();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "credentials")){
    credential_ids();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "cred-exec-check")){
    credential_exec_check();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "inodepool")){
    inode_pressure();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "nproc")){
    process_limits();
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "fd-exec-check")){
    check(fcntl(40, F_GETFD) == 0 && fcntl(41, F_GETFD) == -1 && errno == EBADF,
          "exec close on exec high descriptor");
    return 0;
  }
  if(argc > 1 && !strcmp(argv[1], "argv-check")){
    procargv_check(argc, argv);
    return 0;
  }
  if(argc > 1 && strcmp(argv[1], "input") == 0){
    device_events();
    return 0;
  }
  kernel_log_tests();
  strings();
  files();
  private_maps();
  paths();
  path_hardening();
  poll_snapshots();
  events();
  signal_restart();
  high_descriptors();
  process_limits();
  credential_ids();
  sandbox();
  network_sandbox();
  unveil_tests();
  elf_hardening_tests();
  proc_layout_privacy();
  exec_security_tests();
  graphics();
  puts("LIBC TESTS PASSED");
  return 0;
}
