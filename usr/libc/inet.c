/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <project9/ip4wire.h>
int inet_pton(int family,const char *s,void *out)
{
  unsigned int ip;
  if(family!=AF_INET){ errno=EAFNOSUPPORT; return -1; }
  if(ip4parse(s,&ip)<0) return 0;
  ip4put32(out,ip);return 1;
}
const char *inet_ntop(int family,const void *in,char *out,socklen_t n)
{
  const unsigned char *p=in; char buf[16];
  if(family!=AF_INET){ errno=EAFNOSUPPORT; return 0; }
  int k=snprintf(buf,sizeof buf,"%u.%u.%u.%u",p[0],p[1],p[2],p[3]);
  if(k<0 || (unsigned int)k>=n){ errno=ENOSPC; return 0; }
  for(int i=0;i<=k;i++) out[i]=buf[i];
  return out;
}
int inet_aton(const char *s,struct in_addr *out) { return inet_pton(AF_INET,s,out)==1; }
uint32_t inet_addr(const char *s) { struct in_addr a; return inet_aton(s,&a)?a.s_addr:0xffffffffU; }
char *inet_ntoa(struct in_addr a) { static char buf[16]; return (char*)inet_ntop(AF_INET,&a,buf,sizeof buf); }
