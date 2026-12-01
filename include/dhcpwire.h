/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_DHCPWIRE_H
#define P9_DHCPWIRE_H
#include "ip4wire.h"
#define DHCP_DISCOVER 1
#define DHCP_OFFER 2
#define DHCP_REQUEST 3
#define DHCP_ACK 5
#define DHCP_NAK 6
struct dhcp_offer { unsigned int type,address,mask,router,dns,server,lease; };
static inline int dhcpbuild(unsigned char *p,unsigned int xid,const unsigned char *mac,unsigned int type,const struct dhcp_offer *offer) {
  for(int i=0;i<300;i++) p[i]=0;
  p[0]=1;p[1]=1;p[2]=6;ip4put32(p+4,xid);ip4put16(p+10,0x8000);
  for(int i=0;i<6;i++) p[28+i]=mac[i];
  ip4put32(p+236,0x63825363U);
  unsigned int i=240;p[i++]=53;p[i++]=1;p[i++]=type;
  p[i++]=61;p[i++]=7;p[i++]=1;for(int j=0;j<6;j++) p[i++]=mac[j];
  if(type==DHCP_REQUEST){p[i++]=50;p[i++]=4;ip4put32(p+i,offer->address);i+=4;p[i++]=54;p[i++]=4;ip4put32(p+i,offer->server);i+=4;}
  p[i++]=55;p[i++]=5;p[i++]=1;p[i++]=3;p[i++]=6;p[i++]=51;p[i++]=54;
  p[i++]=255;
  return 300;
}
// renew or rebind an existing lease using its current address
static inline int dhcprenew(unsigned char *p,unsigned int xid,const unsigned char *mac,unsigned int address) {
  dhcpbuild(p,xid,mac,DHCP_DISCOVER,0);
  p[242]=DHCP_REQUEST;ip4put32(p+12,address);ip4put16(p+10,0);
  return 300;
}
static inline int dhcpparse(const unsigned char *p,unsigned int n,unsigned int xid,const unsigned char *mac,struct dhcp_offer *o) {
  if(n<241 || p[0]!=2 || p[1]!=1 || p[2]!=6 || ip4get32(p+4)!=xid || ip4get32(p+236)!=0x63825363U) return -1;
  for(int i=0;i<6;i++) if(p[28+i]!=mac[i]) return -1;
  struct dhcp_offer a={0};a.address=ip4get32(p+16);
  unsigned int i=240,seen=0; int end=0;
  while(i<n){
    unsigned int tag=p[i++]; if(!tag) continue;
    if(tag==255){end=1;break;}
    if(i==n) return -1;
    unsigned int len=p[i++];if(i+len>n) return -1;
    unsigned int bit=0,*field=0;
    switch(tag){
    case 53: if(len!=1 || (seen&1)) return -1;a.type=p[i];seen|=1;break;
    case 1: bit=2;field=&a.mask;break;
    case 3: bit=4;field=&a.router;break;
    case 6: bit=8;field=&a.dns;break;
    case 54: bit=16;field=&a.server;break;
    case 51: bit=32;field=&a.lease;break;
    default:break;
    }
    if(field){ if((seen&bit) || len<4 || len%4 || ((tag!=3 && tag!=6) && len!=4)) return -1; *field=ip4get32(p+i);seen|=bit; }
    i+=len;
  }
  if(!end || !ip4unicast(a.server)) return -1;
  if(a.type!=DHCP_NAK && (a.type!=DHCP_OFFER && a.type!=DHCP_ACK)) return -1;
  if(a.type!=DHCP_NAK && (!ip4unicast(a.address) || !ip4mask(a.mask) || !a.lease || (a.router && (!ip4unicast(a.router) || ((a.router^a.address)&a.mask))) || (a.dns && !ip4unicast(a.dns)))) return -1;
  *o=a;return 0;
}
#endif
