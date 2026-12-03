/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_NETIF_USER_H
#define P9_NETIF_USER_H
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <project9/netdev.h>
static inline int netif_name(const char *s){return !strcmp(s,"em0") || !strcmp(s,"re0");}
static inline int netif_open(const char *requested,const char **name,int flags){
  int fd=-1;
  if(!requested || !strcmp(requested,"em0")){
    fd=open("/dev/em0",flags);
    if(fd>=0){*name="em0";return fd;}
  }
  if(!requested || !strcmp(requested,"re0")){
    fd=open("/dev/re0",flags);
    if(fd>=0){*name="re0";return fd;}
  }
  return fd;
}
static inline int netif_status(const char *requested,const char **name,struct netinfo *info){
  if(!requested || !strcmp(requested,"em0")){
    if(p9_netinfo(0,info)==0){*name="em0";return 0;}
    if(errno!=ENODEV || requested)return -1;
  }
  if(!requested || !strcmp(requested,"re0")){
    if(p9_netinfo(1,info)==0){*name="re0";return 0;}
    return -1;
  }
  errno=ENODEV;
  return -1;
}
#endif
