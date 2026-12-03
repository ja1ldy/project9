/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_NETCLIENT_H
#define P9_NETCLIENT_H
#include <sys/socket.h>
#include <netdb.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
static int netconnect(const char *host,const char *port)
{
  struct addrinfo hint={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM},*list;
  int e=getaddrinfo(host,port,&hint,&list);
  if(e){fprintf(stderr,"%s: %s\n",host,gai_strerror(e));return -1;}
  int fd=-1;
  for(struct addrinfo *p=list;p;p=p->ai_next){
    fd=socket(p->ai_family,p->ai_socktype,p->ai_protocol);
    if(fd<0)break;
    if(connect(fd,p->ai_addr,p->ai_addrlen)==0)break;
    int saved=errno;close(fd);errno=saved;fd=-1;
  }
  freeaddrinfo(list);if(fd<0)perror(host);return fd;
}
static inline int writeall(int fd,const char *p,int n)
{
  while(n){int r=write(fd,p,n);if(r<0 && errno==EINTR)continue;if(r<=0)return -1;p+=r;n-=r;}return 0;
}
#endif
