/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "user.h"
#include "fcntl.h"
#include "ioctl.h"
#include "netdev.h"
#include "p9abi.h"

static uchar rx[NET_MAX_FRAME], tx[NET_MAX_FRAME];
static int same(const uchar *a,const uchar *b,uint n)
{
  while(n--) if(*a++!=*b++) return 0;
  return 1;
}
static uint get16(const uchar *p) { return (uint)p[0]<<8|p[1]; }
static void put16(uchar *p,uint v) { p[0]=v>>8; p[1]=v; }
static uint sum16(const uchar *p,uint n)
{
  uint s=0;
  while(n>=2){ s+=get16(p); p+=2; n-=2; }
  if(n) s+=(uint)*p<<8;
  while(s>>16) s=(s&65535)+(s>>16);
  return (~s)&65535;
}
static int ipaddr(const char *s,uchar *ip)
{
  for(int i=0;i<4;i++){
    uint v=0,n=0;
    while(*s>='0' && *s<='9'){
      if(++n>3 || (v=v*10+*s-'0')>255) return -1;
      s++;
    }
    if(!n || (i==3?*s!=0:*s!='.')) return -1;
    ip[i]=v;
    if(i!=3) s++;
  }
  if(!ip[0] || ip[0]>=224 || ip[0]==127) return -1;
  return 0;
}
static void eth(uchar *f,const uchar *to,const uchar *mac,uint proto)
{
  memmove(f,to,6); memmove(f+6,mac,6); put16(f+12,proto);
}
static void arp(uchar *f,const uchar *mac,const uchar *src,const uchar *targetmac,const uchar *dst,int reply)
{
  uchar broadcast[6]={255,255,255,255,255,255};
  eth(f,reply?targetmac:broadcast,mac,0x806);
  put16(f+14,1); put16(f+16,0x800); f[18]=6; f[19]=4;
  put16(f+20,reply?2:1); memmove(f+22,mac,6); memmove(f+28,src,4);
  if(reply) memmove(f+32,targetmac,6); else memset(f+32,0,6);
  memmove(f+38,dst,4);
}
static int arpvalid(const uchar *f,int n)
{
  return n>=42 && get16(f+12)==0x806 && get16(f+14)==1 && get16(f+16)==0x800 && f[18]==6 && f[19]==4 && same(f+6,f+22,6) && !(f[22]&1);
}
static uint echo(uchar *f,const uchar *mac,const uchar *remote,const uchar *src,const uchar *dst,uint id,uint cookie)
{
  eth(f,remote,mac,0x800);
  uchar *ip=f+14,*icmp=ip+20;
  memset(ip,0,32); ip[0]=0x45; put16(ip+2,32); put16(ip+4,id); ip[8]=64; ip[9]=1;
  memmove(ip+12,src,4); memmove(ip+16,dst,4); put16(ip+10,sum16(ip,20));
  icmp[0]=8; put16(icmp+4,id); put16(icmp+6,1); put16(icmp+8,cookie>>16); put16(icmp+10,cookie);
  put16(icmp+2,sum16(icmp,12));
  return 46;
}
static int echoreply(const uchar *f,int n,const uchar *mac,const uchar *src,const uchar *dst,uint id,uint cookie)
{
  if(n<46 || !same(f,mac,6) || get16(f+12)!=0x800) return 0;
  const uchar *ip=f+14; uint h=(ip[0]&15)*4,total=get16(ip+2);
  if((ip[0]>>4)!=4 || h<20 || total!=h+12 || total>(uint)n-14 ||
     ip[9]!=1 || (get16(ip+6)&0x3fff) || !same(ip+12,dst,4) || !same(ip+16,src,4) || sum16(ip,h)) return 0;
  const uchar *icmp=ip+h;
  return !icmp[0] && !icmp[1] && get16(icmp+4)==id && get16(icmp+6)==1 &&
         get16(icmp+8)==(cookie>>16) && get16(icmp+10)==(cookie&65535) && !sum16(icmp,12);
}
static int sendframe(int fd,const uchar *f,int n)
{
  for(int i=0;i<100;i++){
    int r=write(fd,f,n);
    if(r==n) return 0;
    if(r!=-P9_EAGAIN || sleep(1)<0) break;
  }
  return -1;
}
static void answerarp(int fd,const uchar *mac,const uchar *src,int n)
{
  if(arpvalid(rx,n) && get16(rx+20)==1 && same(rx+38,src,4)){
    arp(tx,mac,src,rx+22,rx+28,1);
    sendframe(fd,tx,42);
  }
}
int main(int argc,char **argv)
{
  uchar src[4],dst[4],hop[4],remote[6];
  struct netinfo info;
  if((argc!=3 && argc!=4) || ipaddr(argv[1],src)<0 || ipaddr(argv[2],dst)<0 ||
     (argc==4 && ipaddr(argv[3],hop)<0) || same(src,dst,4)){
    printf(2,"usage: netping source-ip destination-ip [next-hop-ip]\n"); return 2;
  }
  if(argc==3) memmove(hop,dst,4);
  int fd=open("/dev/em0",O_RDWR|O_NONBLOCK);
  if(fd<0)fd=open("/dev/re0",O_RDWR|O_NONBLOCK);
  if(fd<0 || ioctl(fd,NETIOINFO,&info)<0 || !info.link){
    printf(2,"netping: ethernet unavailable or link down\n"); if(fd>=0) close(fd); return 1;
  }
  uint start=uptime(), id=(uint)getpid()&65535, cookie=start^((uint)getpid()<<16);
  int found=0;
  for(int attempt=0;attempt<3 && !found;attempt++){
    arp(tx,info.mac,src,0,hop,0);
    if(sendframe(fd,tx,42)<0) goto fail;
    uint until=uptime();
    while((uint)uptime()-until<P9_HZ){
      int n=read(fd,rx,sizeof(rx));
      if(n<0 && n!=-P9_EAGAIN) goto fail;
      if(n>0 && arpvalid(rx,n) && get16(rx+20)==2 && same(rx,info.mac,6) &&
         same(rx+28,hop,4) && same(rx+32,info.mac,6) && same(rx+38,src,4)){
        memmove(remote,rx+22,6); found=1; break;
      }
      answerarp(fd,info.mac,src,n);
      if(sleep(1)<0) goto fail;
    }
  }
  if(!found){ printf(2,"netping: no arp response\n"); close(fd); return 1; }
  int len=echo(tx,info.mac,remote,src,dst,id,cookie);
  start=uptime();
  if(sendframe(fd,tx,len)<0) goto fail;
  while((uint)uptime()-start<3*P9_HZ){
    int n=read(fd,rx,sizeof(rx));
    if(n<0 && n!=-P9_EAGAIN) goto fail;
    if(n>0 && echoreply(rx,n,info.mac,src,dst,id,cookie)){
      printf(1,"reply from %s: time %u ms\n",argv[2],((uint)uptime()-start)*(1000/P9_HZ)); close(fd); return 0;
    }
    answerarp(fd,info.mac,src,n);
    if(sleep(1)<0) goto fail;
  }
  printf(2,"netping: echo reply timed out\n"); close(fd); return 1;
fail:
  printf(2,"netping: device input or output failed\n"); close(fd); return 1;
}
