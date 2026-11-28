/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <project9/ip4.h>
static int usage(void){fprintf(stderr,"usage: traceroute [-m max-hops] host\n");return 2;}
int main(int argc,char **argv)
{
  unsigned int max=30;const char *name;
  if(argc==4 && !strcmp(argv[1],"-m")){char *end;unsigned long v=strtoul(argv[2],&end,10);if(!*argv[2] || *end || !v || v>255)return usage();max=v;name=argv[3];}
  else if(argc==2)name=argv[1];else return usage();
  struct in_addr a;
  if(!inet_aton(name,&a)){struct hostent *h=gethostbyname(name);if(!h){fprintf(stderr,"traceroute: cannot resolve %s\n",name);return 1;}memcpy(&a,h->h_addr,4);}
  char addr[16];inet_ntop(AF_INET,&a,addr,sizeof addr);
  printf("traceroute to %s (%s), %u hops max, ICMP echo probes\n",name,addr,max);
  for(unsigned int i=1;i<=max;i++){
    struct ip4trace t={.address=ntohl(a.s_addr),.hops=i,.sequence=i};
    printf("%2u  ",i);fflush(stdout);
    if(p9_ip4trace(&t)<0){if(errno==ETIMEDOUT){puts("*");continue;}perror("traceroute");return 1;}
    struct in_addr r={htonl(t.responder)};inet_ntop(AF_INET,&r,addr,sizeof addr);
    printf("%s  %u ms",addr,t.milliseconds);
    if(t.type==3){printf(" ! unreachable code %u\n",t.code);return 1;}
    putchar('\n');if(t.type==0)return 0;
  }
  return 1;
}
