/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "netclient.h"
#include <poll.h>
#include <string.h>
#include <arpa/inet.h>
#include <stdlib.h>
static int listenone(const char *address,const char *port)
{
  struct sockaddr_in local={.sin_family=AF_INET};
  char *end;unsigned long n=strtoul(port,&end,10);
  if(!*port || *end || !n || n>65535 || inet_pton(AF_INET,address,&local.sin_addr)!=1 || !local.sin_addr.s_addr){fprintf(stderr,"nc: explicit ipv4 address and port required\n");return -1;}
  local.sin_port=htons(n);
  int fd=socket(AF_INET,SOCK_STREAM,0);if(fd<0){perror("nc: socket");return -1;}
  if(bind(fd,(struct sockaddr*)&local,sizeof local)<0 || listen(fd,1)<0){perror("nc: listen");close(fd);return -1;}
  fprintf(stderr,"nc: listening on %s:%s\n",address,port);
  int peer=accept(fd,0,0);if(peer<0)perror("nc: accept");close(fd);return peer;
}
int main(int argc,char **argv)
{
  int fd;
  if(argc==4 && !strcmp(argv[1],"-l"))fd=listenone(argv[2],argv[3]);
  else if(argc==3 && argv[1][0]!='-')fd=netconnect(argv[1],argv[2]);
  else{fprintf(stderr,"usage: nc host port | nc -l local-ip port\n");return 2;}
  if(fd<0)return 1;
  char buf[1024];int input=1,status=0;
  for(;;){
    struct pollfd p[2]={{fd,POLLIN,0},{0,input?POLLIN:0,0}};
    int r=poll(p,input?2:1,-1);if(r<0){if(errno==EINTR)continue;status=1;break;}
    if(p[0].revents&(POLLIN|POLLHUP|POLLERR)){
      r=read(fd,buf,sizeof buf);if(r<0){status=1;break;}if(!r)break;
      if(writeall(1,buf,r)<0){status=1;break;}
    }
    if(input && p[1].revents&(POLLIN|POLLHUP|POLLERR)){
      r=read(0,buf,sizeof buf);if(r<0){status=1;break;}
      if(!r){input=0;if(shutdown(fd,SHUT_WR)<0){status=1;break;}}
      else if(writeall(fd,buf,r)<0){status=1;break;}
    }
  }
  if(status)perror("nc");
  close(fd);return status;
}
