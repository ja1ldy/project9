/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <unistd.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <signal.h>
#include <string.h>
#include <errno.h>
static pid_t pipechild[32];

static int
reap(pid_t child)
{
  int status;
  int got;
  do {
    got = waitpid(child, &status, 0);
  } while(got < 0 && errno == EINTR);
  return got == child ? status : -1;
}

FILE *
popen(const char *command, const char *mode)
{
  int channel[2];
  if(strcmp(mode, "r")){
    errno = EINVAL;
    return NULL;
  }
  if(pipe(channel) < 0)
    return NULL;
  if(fcntl(channel[0], F_SETFD, FD_CLOEXEC) < 0 ||
     fcntl(channel[1], F_SETFD, FD_CLOEXEC) < 0){
    close(channel[0]);
    close(channel[1]);
    return NULL;
  }
  pid_t child = fork();
  if(child == 0){
    close(channel[0]);
    if(channel[1] == 1){
      if(fcntl(1, F_SETFD, 0) < 0)
        _exit(126);
    } else {
      if(dup2(channel[1], 1) < 0)
        _exit(126);
      close(channel[1]);
    }
    char *argv[] = {"/bin/ksh", "-c", (char *)command, NULL};
    execve(argv[0], argv, environ);
    _exit(127);
  }
  close(channel[1]);
  if(child < 0){
    close(channel[0]);
    return NULL;
  }
  FILE *stream = fdopen(channel[0], "r");
  if(!stream){
    close(channel[0]);
    kill(child, SIGKILL);
    reap(child);
    return NULL;
  }
  pipechild[channel[0]] = child;
  return stream;
}

int
pclose(FILE *stream)
{
  int fd = fileno(stream);
  if(fd < 0 || fd >= 32 || !pipechild[fd]){
    errno = EINVAL;
    return -1;
  }
  pid_t child = pipechild[fd];
  pipechild[fd] = 0;
  fclose(stream);
  return reap(child);
}
