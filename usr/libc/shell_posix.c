/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
#include <time.h>

extern int p9_result(int, int);
extern int filelock(int, int), filetruncate(int, int);

pid_t tcgetpgrp(int fd)
{
  int group;
  return ioctl(fd, TIOCGPGRP, &group) < 0 ? -1 : group;
}
int tcsetpgrp(int fd, pid_t group) { return ioctl(fd, TIOCSPGRP, &group); }

int ftruncate(int fd, off_t length)
{
  if(length != 0) return p9_result(-1, EINVAL);
  return p9_result(filetruncate(fd, length), EIO);
}

int flock(int fd, int operation)
{
  if(operation != 2 && operation != 6 && operation != 8)
    return p9_result(-1, EINVAL);
  if(operation != 2) return p9_result(filelock(fd, operation), EIO);
  for(;;){
    int result = filelock(fd, 6);
    if(result != -EAGAIN) return p9_result(result, EIO);
    if(usleep(10000) < 0) return -1;
  }
}

void rewind(FILE *stream)
{
  (void)fseek(stream, 0, SEEK_SET);
  clearerr(stream);
}

int mkstemp(char *name)
{
  static const char alphabet[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  size_t n = strlen(name);
  if(n < 6 || strcmp(name+n-6, "XXXXXX")) return p9_result(-1, EINVAL);
  static unsigned sequence;
  for(unsigned tries = 0; tries < 256; tries++){
    unsigned char bytes[6];
    if(getentropy(bytes, sizeof(bytes)) < 0){
      uint32_t x = (uint32_t)getpid() * 2654435761U ^ (uint32_t)time(0) ^ ++sequence;
      for(unsigned i = 0; i < sizeof(bytes); i++){
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        bytes[i] = x;
      }
    }
    for(unsigned i = 0; i < 6; i++) name[n-6+i] = alphabet[bytes[i] % (sizeof(alphabet)-1)];
    int fd = open(name, O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if(fd >= 0 || errno != EEXIST) return fd;
  }
  return p9_result(-1, EEXIST);
}

char *basename(char *path)
{
  if(!path || !*path) return ".";
  size_t n = strlen(path);
  while(n > 1 && path[n-1] == '/') path[--n] = 0;
  if(n == 1 && path[0] == '/') return path;
  char *last = strrchr(path, '/');
  return last ? last+1 : path;
}
