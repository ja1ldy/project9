/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

ssize_t __real_write(int, const void *, size_t);

ssize_t
__wrap_write(int fd, const void *buf, size_t len)
{
  static int sent;
  ssize_t n=__real_write(fd,buf,len);
  if(n>0 && !sent && getenv("P9_TEST_CANCEL_STAGE")){
    char link[64], path[512];
    snprintf(link,sizeof link,"/proc/self/fd/%d",fd);
    ssize_t size=readlink(link,path,sizeof(path)-1);
    if(size>0){
      path[size]=0;
      if(strstr(path,"/install.lock/file-")){
        sent=1;
        raise(SIGINT);
      }
    }
  }
  return n;
}
