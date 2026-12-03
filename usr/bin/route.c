/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include "netif.h"
#include <string.h>
#include <arpa/inet.h>
#include <project9/ip4.h>
#include <project9/ip4wire.h>
int p9_ip4config(int,struct ip4config *);
static void ipstr(unsigned int ip,char *out){struct in_addr a={htonl(ip)};inet_ntop(AF_INET,&a,out,16);}
static int usage(void){fprintf(stderr,"usage: route [-n] [show | add default gateway | delete default]\n");return 2;}
int main(int argc,char **argv)
{
  struct ip4config c;
  if(p9_ip4config(IP4_GET,&c)<0){perror("route");return 1;}
  if(argc>1 && !strcmp(argv[1],"-n")){argc--;argv++;}
  if(argc==1 || (argc==2 && !strcmp(argv[1],"show"))){
    puts("Destination       Netmask          Gateway          Interface");
    puts("127.0.0.1         255.255.255.255  -                lo0");
    if(c.address){const char *name=0;struct netinfo n;if(netif_status(0,&name,&n)<0){perror("route: interface status");return 1;}char dst[16],mask[16],gw[16];ipstr(c.address&c.mask,dst);ipstr(c.mask,mask);printf("%-17s %-16s %-16s %s\n",dst,mask,"-",name);if(c.gateway){ipstr(c.gateway,gw);printf("%-17s %-16s %-16s %s\n","default","0.0.0.0",gw,name);}}
    return 0;
  }
  if(argc==4 && !strcmp(argv[1],"add") && !strcmp(argv[2],"default")){if(ip4parse(argv[3],&c.gateway)<0 || !c.gateway) return usage();}
  else if(argc==3 && !strcmp(argv[1],"delete") && !strcmp(argv[2],"default")) c.gateway=0;
  else return usage();
  if(p9_ip4config(IP4_SET,&c)<0){perror("route");return 1;}return 0;
}
