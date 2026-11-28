/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include "netif.h"
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <project9/netdev.h>
#include <project9/ip4.h>
#include <project9/ip4wire.h>
int p9_ip4config(int,struct ip4config *);
static void showip(const char *label,unsigned int ip){struct in_addr a={htonl(ip)};printf("\t%s %s\n",label,inet_ntoa(a));}
static int usage(void){fprintf(stderr,"usage: ifconfig [-a | interface [inet address netmask mask | dns address | down]]\n");return 2;}
int main(int argc,char **argv)
{
  struct ip4config c;
  if(argc>1 && !netif_name(argv[1]) && strcmp(argv[1],"-a")) return usage();
  if(p9_ip4config(IP4_GET,&c)<0){perror("ifconfig");return 1;}
  const char *name=0;struct netinfo n;int fd=netif_open(argc>1 && netif_name(argv[1])?argv[1]:0,&name,O_RDONLY|O_NONBLOCK);
  if(fd<0){perror("ifconfig: ethernet");return 1;}
  if(ioctl(fd,NETIOINFO,&n)<0){perror("ifconfig: NETIOINFO");close(fd);return 1;}
  close(fd);
  if(argc>2){
    if(!netif_name(argv[1])) return usage();
    if(argc==3 && !strcmp(argv[2],"down")) memset(&c,0,sizeof c);
    else if(argc==6 && !strcmp(argv[2],"inet") && !strcmp(argv[4],"netmask")){
      memset(&c,0,sizeof c);c.flags=IP4_ACTIVE;
      if(ip4parse(argv[3],&c.address)<0 || ip4parse(argv[5],&c.mask)<0) return usage();
    } else if(argc==4 && !strcmp(argv[2],"dns")){
      if(ip4parse(argv[3],&c.dns)<0) return usage();
    } else return usage();
    if(p9_ip4config(IP4_SET,&c)<0){perror("ifconfig");return 1;}
  }
  {
    printf("%s: mtu 1500 link %s (%s)\n\tether ",name,n.link?"up":"down",c.flags&IP4_ACTIVE?"ipv4":"raw ethernet");
    for(int i=0;i<6;i++) printf("%s%02x",i?":":"",n.mac[i]);
    printf("\n\trx %u tx queued %u drops %u\n",n.rx,n.tx,n.drops);
  }
  if(c.address){showip("inet",c.address);showip("netmask",c.mask);if(c.gateway)showip("gateway",c.gateway);if(c.dns)showip("nameserver",c.dns);if(c.lease)printf("\tlease %u seconds remaining\n",c.lease);}
  else if(c.flags&IP4_ACTIVE) puts("\tinet unconfigured");
  return 0;
}
