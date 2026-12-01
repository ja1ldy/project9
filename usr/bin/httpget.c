/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "netclient.h"
#include <poll.h>
#include <string.h>
static int clean(const char *s){if(!*s)return 0;for(;*s;s++)if((unsigned char)*s<=32 || (unsigned char)*s>=127)return 0;return 1;}
int main(int argc,char **argv)
{
  if(argc<2 || argc>4){fprintf(stderr,"usage: httpget host [path [port]]\n");return 2;}
  const char *host=argv[1],*path=argc>2?argv[2]:"/",*port=argc>3?argv[3]:"80";
  char request[1024];
  if(!clean(host) || !clean(path) || !clean(port) || *path!='/'){fprintf(stderr,"httpget: invalid request\n");return 2;}
  int n=snprintf(request,sizeof request,"GET %s HTTP/1.0\r\nHost: %s:%s\r\nUser-Agent: Project9-httpget/1.0\r\nConnection: close\r\n\r\n",path,host,port);
  if(n<0 || (unsigned int)n>=sizeof request){fprintf(stderr,"httpget: request too long\n");return 2;}
  int fd=netconnect(host,port);if(fd<0)return 1;
  int status=0;if(writeall(fd,request,n)<0){perror("httpget: write");close(fd);return 1;}
  unsigned int received=0;char buf[1024];
  for(;;){struct pollfd p={fd,POLLIN,0};int r=poll(&p,1,15000);
    if(r==0){fprintf(stderr,"httpget: response timeout\n");status=1;break;}
    if(r<0){if(errno==EINTR)continue;perror("httpget: poll");status=1;break;}
    r=read(fd,buf,sizeof buf);if(r<0){perror("httpget: read");status=1;break;}if(!r)break;
    if(writeall(1,buf,r)<0){perror("httpget: stdout");status=1;break;}received+=r;
  }
  close(fd);return status || !received;
}
