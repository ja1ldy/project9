/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include "netif.h"
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <project9/ip4.h>
#include <project9/netdev.h>
#include <project9/dhcpwire.h>
int p9_ip4config(int,struct ip4config *);
extern int uptime(void);
static int exchange(int fd,unsigned int xid,const unsigned char *mac,unsigned int type,struct dhcp_offer *offer,unsigned int current,unsigned int server)
{
  unsigned char packet[300],reply[IP4_MAX_UDP];
  struct sockaddr_in dest={.sin_family=AF_INET,.sin_port=htons(67),.sin_addr={htonl(server?server:INADDR_BROADCAST)}};
  int size=current?dhcprenew(packet,xid,mac,current):dhcpbuild(packet,xid,mac,type,offer);
  for(int attempt=0;attempt<4;attempt++){
    if(sendto(fd,packet,size,0,(struct sockaddr*)&dest,sizeof dest)!=size){perror("dhclient: send");return -1;}
    unsigned int start=uptime(),wait=(1U<<attempt)*P9_HZ;
    for(;;){
      unsigned int elapsed=(unsigned int)uptime()-start;
      if(elapsed>=wait) break;
      struct pollfd p={fd,POLLIN,0};int r=poll(&p,1,(wait-elapsed)*(1000/P9_HZ));
      if(r<0){perror("dhclient: poll");return -1;}
      if(!r) break;
      if(!(p.revents&POLLIN)) return -1;
      struct sockaddr_in source;socklen_t len=sizeof source;
      r=recvfrom(fd,reply,sizeof reply,MSG_DONTWAIT,(struct sockaddr*)&source,&len);
      if(r<0){if(errno==EAGAIN) continue;perror("dhclient: receive");return -1;}
      struct dhcp_offer a;
      if(len!=sizeof source || source.sin_family!=AF_INET || ntohs(source.sin_port)!=67 || dhcpparse(reply,r,xid,mac,&a)<0) continue;
      if(type==DHCP_DISCOVER && a.type==DHCP_OFFER){*offer=a;return 0;}
      if(type==DHCP_REQUEST && (current?(!server || a.server==server):a.server==offer->server)){
        if(a.type==DHCP_NAK){fprintf(stderr,"dhclient: server rejected request\n");return -2;}
        if(a.type==DHCP_ACK && a.address==(current?current:offer->address)){*offer=a;return 0;}
      }
    }
  }
  fprintf(stderr,"dhclient: no %s received\n",type==DHCP_DISCOVER?"offer":"acknowledgment");return -1;
}
static void printip(const char *label,unsigned int a)
{
  struct in_addr addr={htonl(a)};printf("%s%s\n",label,inet_ntoa(addr));
}
static unsigned int server_id;
static int configure(const char *requested)
{
  if(getuid()){fprintf(stderr,"dhclient: root required\n");return 1;}
  const char *name=0;struct netinfo ni;int dev=netif_open(requested,&name,O_RDONLY);
  if(dev<0){perror("dhclient: ethernet");return 1;}
  if(ioctl(dev,NETIOINFO,&ni)<0){perror("dhclient: NETIOINFO");close(dev);return 1;}
  if(!ni.link){fprintf(stderr,"dhclient: %s link down\n",name);close(dev);return 1;}
  close(dev);
  struct ip4config old,cfg={.flags=IP4_ACTIVE};
  if(p9_ip4config(IP4_GET,&old)<0){perror("dhclient");return 1;}
  unsigned int saved_at=uptime();
  int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
  if(fd<0){perror("dhclient: socket");return 1;}
  struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(68)};int yes=1;
  if(bind(fd,(struct sockaddr*)&local,sizeof local)<0 || setsockopt(fd,SOL_SOCKET,SO_BROADCAST,&yes,sizeof yes)<0){perror("dhclient: socket setup");close(fd);return 1;}
  if(!old.lease && p9_ip4config(IP4_SET,&cfg)<0){perror("dhclient: configure");close(fd);return 1;}
  unsigned int xid=(unsigned int)time(0)^(unsigned int)uptime()*2654435761U^((unsigned int)getpid()<<16)^ip4get32(ni.mac+2);
  /* explicit dhcp bootstrap remains available before trusted entropy */
  unsigned int nonce;
  if(getentropy(&nonce,sizeof nonce)==0)xid=nonce;
  struct dhcp_offer offer={0};
  int result=-1;
  if(old.lease && old.address){
    printf("dhclient: renewing lease on %s\n",name);
    result=exchange(fd,xid,ni.mac,DHCP_REQUEST,&offer,old.address,server_id);
    if(result==-1 && server_id)result=exchange(fd,xid,ni.mac,DHCP_REQUEST,&offer,old.address,0);
    if(result<0)goto fail;
  } else {
    printf("dhclient: sending discover on %s\n",name);
    if(exchange(fd,xid,ni.mac,DHCP_DISCOVER,&offer,0,0)<0) goto fail;
    printip("dhclient: offered ",offer.address);
    result=exchange(fd,xid,ni.mac,DHCP_REQUEST,&offer,0,0);
    if(result<0) goto fail;
  }
  server_id=offer.server;
  cfg.address=offer.address;cfg.mask=offer.mask;cfg.gateway=offer.router;cfg.dns=offer.dns;
  cfg.lease=offer.lease>0x7fffffffU/P9_HZ?0x7fffffffU/P9_HZ:offer.lease;
  if(p9_ip4config(IP4_SET,&cfg)<0){perror("dhclient: apply lease");goto fail;}
  close(fd);
  printip("inet ",cfg.address);printip("netmask ",cfg.mask);printip("gateway ",cfg.gateway);printip("nameserver ",cfg.dns);
  printf("lease %u seconds\n",cfg.lease);
  return 0;
fail:
  close(fd);
  if(old.lease && result!=-2)return 1;
  if(result==-2){memset(&old,0,sizeof old);old.flags=IP4_ACTIVE;server_id=0;}
  if(old.lease){
    unsigned int elapsed=((unsigned int)uptime()-saved_at+P9_HZ-1)/P9_HZ;
    if(elapsed>=old.lease){ memset(&old,0,sizeof old);old.flags=IP4_ACTIVE; }
    else old.lease-=elapsed;
  }
  if(p9_ip4config(IP4_SET,&old)<0) perror("dhclient: restore configuration");
  return 1;
}

int main(int argc,char **argv)
{
  int background=0;
  if(argc>1 && !strcmp(argv[1],"-b")){background=1;argc--;argv++;}
  if(argc>2 || (argc==2 && !netif_name(argv[1]))){fprintf(stderr,"usage: dhclient [-b] [em0 | re0]\n");return 2;}
  if(getuid()){fprintf(stderr,"dhclient: root required\n");return 1;}
  const char *requested=argc==2?argv[1]:0;
  if(!background)return configure(requested);
  for(;;){
    int r=configure(requested);fflush(stdout);fflush(stderr);struct ip4config c;unsigned int delay=30;
    if(!r && !p9_ip4config(IP4_GET,&c) && c.lease)delay=c.lease>2?c.lease/2:1;
    while(delay){unsigned int part=delay>60?60:delay;sleep(part);delay-=part;}
  }
}
