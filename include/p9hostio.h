#ifndef P9_HOSTIO_H
#define P9_HOSTIO_H
#include "p9hostname.h"
#include <user.h>
#include <fcntl.h>

static inline void
p9_read_hostname(char host[P9_HOSTNAME_MAX+1])
{
  char data[512];
  int fd = open("/etc/hostname", O_RDONLY), n = 0, got = -1;
  if(fd >= 0){
    while(n < (int)sizeof(data) && (got = read(fd, data+n, sizeof(data)-n)) > 0)
      n += got;
    close(fd);
  }
  if(got != 0 || n == (int)sizeof(data) || !p9_parse_hostname(data, n, host))
    strcpy(host, P9_DEFAULT_HOSTNAME);
}
#endif
