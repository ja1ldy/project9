/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include "netif.h"
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <project9/netdev.h>

int main(int argc,char **argv)
{
  if(argc==2 && (!strcmp(argv[1],"-r") || !strcmp(argv[1],"-rn") || !strcmp(argv[1],"-nr"))){
    execl("/bin/route","route","-n",(char*)0);
    perror("netstat: route");return 1;
  }
  if(argc>2 || (argc==2 && strcmp(argv[1],"-i"))){fprintf(stderr,"usage: netstat [-i | -rn]\n");return 2;}
  struct netinfo n;
  const char *name=0;int fd=netif_open(0,&name,O_RDONLY);
  if(fd<0){perror("netstat: ethernet");return 1;}
  if(ioctl(fd,NETIOINFO,&n)<0){perror("netstat: NETIOINFO");close(fd);return 1;}
  close(fd);
  puts("Name     Mtu   Link       RX frames    TX queued     RX drops");
  printf("%-8s 1500  %-4s   %12u %12u %12u\n",name,n.link?"up":"down",n.rx,n.tx,n.drops);
  return 0;
}
