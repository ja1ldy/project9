/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <project9/ip4.h>
int p9_ip4echo(struct ip4echo *);
static volatile sig_atomic_t interrupted;
static void stop(int sig){(void)sig;interrupted=1;}
static int usage(void){fprintf(stderr,"usage: ping [-c count] host\n");return 2;}
int main(int argc,char **argv)
{
  unsigned int count=0,sent=0,received=0;const char *name;
  if(argc==4 && !strcmp(argv[1],"-c")){
    char *end;unsigned long n=strtoul(argv[2],&end,10);
    if(*end || !n || n>65535) return usage();
    count=n;name=argv[3];
  } else if(argc==2) name=argv[1]; else return usage();
  struct in_addr a;
  if(!inet_aton(name,&a)){
    struct hostent *h=gethostbyname(name);
    if(!h){fprintf(stderr,"ping: cannot resolve %s\n",name);return 1;}
    memcpy(&a,h->h_addr,4);
  }
  char address[16];inet_ntop(AF_INET,&a,address,sizeof address);
  printf("PING %s (%s): 56 data bytes\n",name,address);
  signal(SIGINT,stop);
  while(!interrupted && (!count || sent<count)){
    struct ip4echo e={.address=ntohl(a.s_addr),.sequence=++sent};
    if(p9_ip4echo(&e)==0){received++;printf("64 bytes from %s: icmp_seq=%u ttl=%u time=%u ms\n",address,sent,e.ttl,e.milliseconds);}
    else if(!interrupted){fprintf(stderr,"ping: seq %u: %s\n",sent,strerror(errno));if(errno==ENETUNREACH || errno==EINVAL) break;}
    if(!interrupted && (!count || sent<count)) sleep(1);
  }
  printf("--- %s ping statistics ---\n%u packets transmitted, %u received\n",name,sent,received);
  return received?0:1;
}
