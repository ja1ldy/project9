/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <string.h>
#include <netdb.h>
#include <arpa/inet.h>
int main(int argc,char **argv)
{
  if(argc!=2){fprintf(stderr,"usage: host name\n");return 2;}
  struct hostent *h=gethostbyname(argv[1]);
  if(!h){fprintf(stderr,"host: %s: %s\n",argv[1],h_errno==HOST_NOT_FOUND?"not found":h_errno==NO_DATA?"no IPv4 address":"lookup failed");return 1;}
  for(char **p=h->h_addr_list;*p;p++){char addr[16];if(inet_ntop(AF_INET,*p,addr,sizeof addr))printf("%s has address %s\n",h->h_name,addr);}
  return 0;
}
