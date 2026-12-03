/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#define P9_RANDOM_KERNEL
#include "random.h"
#include "types.h"
#include "defs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "p9abi.h"
#include "local.h"
#include "netdev.h"
#include "ip4kern.h"
#include "ip4wire.h"
#include "p9pf.h"

#define NSOCK 8
#define NQUEUE 2
#define NARP 8
#define UDP_STATES 8
#define UDP_STATE_TTL (30*P9_HZ)
struct udpstate { uint local, remote, port, until; };
#define LOOP 0x7f000001U
#define ARP_TTL (60*P9_HZ)
#define ARP_WAIT P9_HZ
struct datagram { uint address, port, length; uchar data[IP4_MAX_UDP]; };
struct udp {
  int used, broadcast, head, count;
  uint address, port, remote, rport;
  struct datagram q[NQUEUE];
  struct udpstate states[UDP_STATES];
  uint dhcp_until;
  int dhcp_active;
};
struct neighbor { uint address, stamp; int valid; uchar mac[6]; };
static struct {
  struct spinlock lock;
  struct ip4config cfg;
  uint deadline, serial;
  struct udp sockets[NSOCK];
  struct neighbor arp[NARP];
  struct { int busy, done, trace; uint address, id, seq, cookie, start, elapsed, ttl, packetid, responder, type, code; } ping;
  uchar rx[NET_MAX_FRAME], tx[NET_MAX_FRAME], mac[6];
} net;
static const uchar broadcast[6]={255,255,255,255,255,255};

static int equal(const uchar *a,const uchar *b,uint n) {
  while(n--) if(*a++!=*b++) return 0;
  return 1;
}
static int usable(uint a,uint mask) {
  return ip4unicast(a) && (mask>=0xfffffffeU || ((a&~mask)!=0 && (a&~mask)!=~mask));
}
static int expired(uint now,uint end) { return (int)(now-end)>=0; }
#include "pf.inc"

static int pause_tick(void) {
  acquire(&tickslock);
  int r=sleepintr(&ticks,&tickslock);
  release(&tickslock);
  return r;
}
void ip4init(void) {
  initlock(&net.lock,"ipv4");
}
int ip4active(void) {
  acquire(&net.lock);
  int active=!!(net.cfg.flags&IP4_ACTIVE);
  release(&net.lock);
  return active;
}
int ip4rawrecv(char *buf,int n) {
  acquire(&net.lock);
  int r=net.cfg.flags&IP4_ACTIVE?-P9_EBUSY:emrecv(buf,n);
  release(&net.lock);return r;
}
int ip4rawsend(const char *buf,int n) {
  acquire(&net.lock);
  int r=net.cfg.flags&IP4_ACTIVE?-P9_EBUSY:emsend(buf,n);
  release(&net.lock);return r;
}
/* loopback datagrams do not depend on the ethernet lease */
static void flushnetqueues(void) {
  for(int i=0;i<NSOCK;i++){
    struct udp *s=&net.sockets[i];
    int keep=0;
    for(int j=0;j<s->count;j++){
      struct datagram *d=&s->q[(s->head+j)%NQUEUE];
      if(d->address==LOOP){
        struct datagram *dst=&s->q[(s->head+keep)%NQUEUE];
        if(dst!=d)*dst=*d;
        keep++;
      }
    }
    s->count=keep;
    if(!keep)s->head=0;
  }
}
static void expire(void) {
  if(net.cfg.lease && expired(ticks,net.deadline)){
    net.cfg.address=net.cfg.mask=net.cfg.gateway=net.cfg.dns=net.cfg.lease=0;
    memset(net.arp,0,sizeof net.arp);
    pfclearudp();
    flushnetqueues();
  }
}
int ip4configure(int cmd,struct ip4config *cfg) {
  struct netinfo ni;
  if(eminfo(&ni)<0) return -P9_ENODEV;
  if(cmd==IP4_SET && ((cfg->flags&~IP4_ACTIVE) ||
     (!(cfg->flags&IP4_ACTIVE) && (cfg->address || cfg->mask || cfg->gateway || cfg->dns || cfg->lease)) ||
     (!cfg->address && (cfg->mask || cfg->gateway || cfg->dns || cfg->lease)) ||
     (cfg->address && (!ip4mask(cfg->mask) || !usable(cfg->address,cfg->mask))) ||
     (cfg->gateway && (!usable(cfg->gateway,cfg->mask) || cfg->gateway==cfg->address ||
      ((cfg->gateway^cfg->address)&cfg->mask))) || (cfg->dns && !ip4unicast(cfg->dns)) ||
     cfg->lease>0x7fffffffU/P9_HZ)) return -P9_EINVAL;
  acquire(&net.lock);
  expire();
  if(cmd==IP4_GET){
    *cfg=net.cfg;
    if(cfg->lease){ uint now=ticks; cfg->lease=expired(now,net.deadline)?1:(net.deadline-now+P9_HZ-1)/P9_HZ; }
  } else if(cmd==IP4_SET){
    net.cfg=*cfg;
    net.deadline=ticks+cfg->lease*P9_HZ;
    memmove(net.mac,ni.mac,6);
    memset(net.arp,0,sizeof net.arp);
    pfclearudp();
    flushnetqueues();
  } else { release(&net.lock); return -P9_EINVAL; }
  release(&net.lock);
  return 0;
}
static void ethernet(const uchar *dst,uint type) {
  memmove(net.tx,dst,6); memmove(net.tx+6,net.mac,6); ip4put16(net.tx+12,type);
}
static int arpsend(uint target,const uchar *mac,int reply) {
  uchar *p=net.tx+14;
  ethernet(reply?mac:broadcast,0x806);
  ip4put16(p,1); ip4put16(p+2,0x800); p[4]=6;p[5]=4; ip4put16(p+6,reply?2:1);
  memmove(p+8,net.mac,6); ip4put32(p+14,net.cfg.address);
  if(reply) memmove(p+18,mac,6); else memset(p+18,0,6);
  ip4put32(p+24,target);
  return emsend((char*)net.tx,42);
}
static struct neighbor *neighbor(uint address,int create) {
  struct neighbor *old=&net.arp[0];
  for(int i=0;i<NARP;i++){
    struct neighbor *p=&net.arp[i];
    if(p->address==address) return p;
    if(!p->address || (old->address && (uint)(ticks-p->stamp)>(uint)(ticks-old->stamp))) old=p;
  }
  if(!create) return 0;
  memset(old,0,sizeof *old); old->address=address; old->stamp=ticks-ARP_WAIT;
  return old;
}
static int route(uint dst,uchar *mac) {
  if(dst==IP4_BROADCAST || (net.cfg.address && net.cfg.mask<0xfffffffeU && dst==(net.cfg.address|~net.cfg.mask))){
    memmove(mac,broadcast,6); return 0;
  }
  if(!net.cfg.address || !ip4unicast(dst)) return -P9_ENETUNREACH;
  uint hop=((dst^net.cfg.address)&net.cfg.mask)?net.cfg.gateway:dst;
  if(!hop) return -P9_ENETUNREACH;
  struct neighbor *p=neighbor(hop,1);
  if(p->valid && (uint)(ticks-p->stamp)<ARP_TTL){ memmove(mac,p->mac,6); return 0; }
  p->valid=0;
  if((uint)(ticks-p->stamp)>=ARP_WAIT && arpsend(hop,0,0)>=0) p->stamp=ticks;
  return -P9_EAGAIN;
}
static int ipoutttl(const uchar *mac,uint dst,uint proto,const uchar *data,uint n,uint ttl) {
  uchar *p=net.tx+14;
  ethernet(mac,0x800);
  memset(p,0,20); p[0]=0x45; ip4put16(p+2,n+20); ip4put16(p+4,++net.serial);
  ip4put16(p+6,0x4000); p[8]=ttl;p[9]=proto;
  ip4put32(p+12,net.cfg.address); ip4put32(p+16,dst); ip4put16(p+10,ip4sum(p,20));
  if(data!=p+20) memmove(p+20,data,n);
  return emsend((char*)net.tx,n+34);
}
static int ipout(const uchar *mac,uint dst,uint proto,const uchar *data,uint n) {
  return ipoutttl(mac,dst,proto,data,n,64);
}
#include "tcp.inc"

static int deliver(uint src,uint dst,uint sport,uint dport,const uchar *data,uint n,int external) {
  for(int i=0;i<NSOCK;i++){
    struct udp *s=&net.sockets[i];
    if(!s->used || s->port!=dport || (s->address && s->address!=dst) ||
       (s->rport && (s->rport!=sport || s->remote!=src))) continue;
    if(external && !pfudpinput(s,src,dst,sport)) return 0;
    if(s->count==NQUEUE) return 0;
    struct datagram *d=&s->q[(s->head+s->count)%NQUEUE];
    d->address=src;d->port=sport;d->length=n;memmove(d->data,data,n);
    s->count++; wakeup(s); return 1;
  }
  return 0;
}
static int input(int n) {
  uchar *f=net.rx,*p=f+14;
  static const uchar zero[6];
  if(n<14 || (uint)n>sizeof net.rx || (!equal(f,net.mac,6) && !equal(f,broadcast,6)) ||
     (f[6]&1) || equal(f+6,zero,6) || equal(f+6,net.mac,6)) return 0;
  if(ip4get16(f+12)==0x806){
    if(n<42 || !net.cfg.address || ip4get16(p)!=1 || ip4get16(p+2)!=0x800 || p[4]!=6 || p[5]!=4 ||
       !equal(f+6,p+8,6) || (p[8]&1) || equal(p+8,net.mac,6)) return 0;
    uint src=ip4get32(p+14), dst=ip4get32(p+24),op=ip4get16(p+6);
    if(dst!=net.cfg.address || !ip4unicast(src) || ((src^net.cfg.address)&net.cfg.mask) || src==dst) return 0;
    struct neighbor *a=neighbor(src,0);
    if(op==1 || (op==2 && a && !a->valid && equal(p+18,net.mac,6) && equal(f,net.mac,6))){
      if(!a) a=neighbor(src,1);
      /* do not replace a live mapping from an unsolicited conflicting request */
      if(!a->valid || (uint)(ticks-a->stamp)>=ARP_TTL || equal(a->mac,p+8,6)){
        a->valid=1; a->stamp=ticks;memmove(a->mac,p+8,6);
      }
      if(op==1) arpsend(src,p+8,1);
    }
    return 0;
  }
  if(ip4get16(f+12)!=0x800) return 0;
  int h=ip4header(p,n-14);
  if(h<0) return 0;
  uint src=ip4get32(p+12),dst=ip4get32(p+16),len=ip4get16(p+2)-h;
  int ours=net.cfg.address && dst==net.cfg.address;
  int bcast=dst==IP4_BROADCAST || (net.cfg.address && net.cfg.mask<0xfffffffeU && dst==(net.cfg.address|~net.cfg.mask));
  if(!ip4unicast(src) || (net.cfg.address && (src==net.cfg.address ||
     (!((src^net.cfg.address)&net.cfg.mask) && !usable(src,net.cfg.mask))))) return 0;
  uchar *data=p+h;
  if(p[9]==17 && len>=8){
    uint sport=ip4get16(data), dport=ip4get16(data+2), ulen=ip4get16(data+4);
    if(!sport || !dport || ulen!=len || len>IP4_MAX_UDP+8 ||
       (ip4get16(data+6) && ip4udpsum(src,dst,data,len))) return 0;
    if(!ours && !bcast && (net.cfg.address || sport!=67 || dport!=68 || !equal(f,net.mac,6))) return 0;
    if(!net.cfg.address && (sport!=67 || dport!=68)) return 0;
    return deliver(src,dst,sport,dport,data+8,len-8,1);
  }
  if(p[9]==6 && ours && equal(f,net.mac,6)) return tcpinput(src,dst,data,len);
  if(p[9]!=1 || !ours || !equal(f,net.mac,6) || len<8 || ip4sum(data,len)) return 0;
  if(data[0]==8 && !data[1]){
    if(!pfallow(PF_IN,PF_ICMP,0)) return 0;
    memmove(net.tx+34,data,len); net.tx[34]=0; ip4put16(net.tx+36,0); ip4put16(net.tx+36,ip4sum(net.tx+34,len));
    ipout(f+6,src,1,net.tx+34,len);
  } else if(data[0]==0 && !data[1] && len==64 && net.ping.busy && !net.ping.done && src==net.ping.address &&
     ip4get16(data+4)==net.ping.id && ip4get16(data+6)==net.ping.seq && ip4get32(data+8)==net.ping.cookie){
    net.ping.done=1; net.ping.elapsed=ticks-net.ping.start; net.ping.ttl=p[8];
    net.ping.responder=src;net.ping.type=0;net.ping.code=0;
  } else if(net.ping.busy && net.ping.trace && !net.ping.done &&
            ((data[0]==11 && !data[1]) || (data[0]==3 && data[1]<=15)) && len>=36){
    const uchar *q=data+8;uint qlen=len-8,hq=(q[0]&15)*4;
    if(q[0]>>4!=4 || hq<20 || hq+8>qlen || ip4get16(q+2)<hq+8 ||
       q[9]!=1 || (ip4get16(q+6)&0xbfff) || ip4get16(q+4)!=net.ping.packetid ||
       ip4get32(q+12)!=net.cfg.address || ip4get32(q+16)!=net.ping.address) return 0;
    const uchar *icmp=q+hq;
    if(icmp[0]!=8 || icmp[1] || ip4get16(icmp+4)!=net.ping.id || ip4get16(icmp+6)!=net.ping.seq ||
       (qlen>=hq+12 && ip4get32(icmp+8)!=net.ping.cookie))return 0;
    net.ping.done=1;net.ping.elapsed=ticks-net.ping.start;net.ping.ttl=p[8];
    net.ping.responder=src;net.ping.type=data[0];net.ping.code=data[1];
  }
  return 0;
}
void ip4tick(void) {
  int notify=0;
  acquire(&net.lock);
  expire();
  pfexpire();
  if(net.cfg.flags&IP4_ACTIVE){
    for(int i=0;i<64;i++){
      int n=emrecv((char*)net.rx,sizeof net.rx);
      if(n<0) break;
      randomevent(RANDOM_EVENT_NET,n);
      notify|=input(n);
    }
  }
  notify|=tcpclock();
  release(&net.lock);
  if(notify) selectnotify();
}
static int ip4probe(struct ip4echo *e,uint hops,struct ip4trace *trace) {
  if(e->address==LOOP){ e->milliseconds=0; e->ttl=64; if(trace){trace->responder=e->address;trace->milliseconds=trace->type=trace->code=0;} return 0; }
  if(!ip4unicast(e->address)) return -P9_EINVAL;
  acquire(&net.lock);
  if(net.cfg.address && e->address==net.cfg.address){ release(&net.lock);e->milliseconds=0;e->ttl=64;if(trace){trace->responder=e->address;trace->milliseconds=trace->type=trace->code=0;}return 0; }
  if(net.cfg.address && net.cfg.mask<0xfffffffeU && e->address==(net.cfg.address|~net.cfg.mask)){release(&net.lock);return -P9_EINVAL;}
  if(net.ping.busy){ release(&net.lock); return -P9_EBUSY; }
  if(!pfallow(PF_OUT,PF_ICMP,0)){release(&net.lock);return -P9_EACCES;}
  uint nonce[2];
  if(randombytes(nonce,sizeof nonce)<0){release(&net.lock);return -P9_EAGAIN;}
  net.ping.busy=1; net.ping.done=0;net.ping.trace=!!trace; net.ping.address=e->address;
  net.ping.id=nonce[0]&65535; net.ping.seq=e->sequence&65535;
  net.ping.cookie=nonce[1];
  uint start=ticks; int result=-P9_ETIMEDOUT;
  for(;;){
    uchar mac[6],data[64]={8,0};
    int r=route(e->address,mac);
    if(!r){
      ip4put16(data+4,net.ping.id); ip4put16(data+6,net.ping.seq); ip4put32(data+8,net.ping.cookie); for(int i=12;i<64;i++)data[i]=i; ip4put16(data+2,ip4sum(data,sizeof data));
      net.ping.start=ticks;
      net.ping.packetid=(net.serial+1)&65535;
      r=ipoutttl(mac,e->address,1,data,sizeof data,hops);
      if(r>=0) break;
    }
    if(r!=-P9_EAGAIN){ result=r; goto out; }
    if(ticks-start>=3*P9_HZ){ result=-P9_EHOSTUNREACH; goto out; }
    release(&net.lock); r=pause_tick(); acquire(&net.lock);
    if(r<0){ result=-P9_EINTR; goto out; }
  }
  while(!net.ping.done && ticks-net.ping.start<3*P9_HZ){
    release(&net.lock); int r=pause_tick(); acquire(&net.lock);
    if(r<0){ result=-P9_EINTR; goto out; }
  }
  if(net.ping.done){ e->milliseconds=net.ping.elapsed*(1000/P9_HZ); e->ttl=net.ping.ttl;
    if(trace){trace->responder=net.ping.responder;trace->milliseconds=e->milliseconds;trace->type=net.ping.type;trace->code=net.ping.code;}
    result=0; }
out:
  net.ping.busy=0;
  release(&net.lock);
  return result;
}
int ip4ping(struct ip4echo *e){return ip4probe(e,64,0);}
int ip4trace(struct ip4trace *t){
  if(!t->hops || t->hops>255)return -P9_EINVAL;
  struct ip4echo e={.address=t->address,.sequence=t->sequence};
  return ip4probe(&e,t->hops,t);
}
int udpalloc(struct file *f) {
  acquire(&net.lock);
  for(int i=0;i<NSOCK;i++) if(!net.sockets[i].used){
    struct udp *s=&net.sockets[i]; memset(s,0,sizeof *s); s->used=1;
    f->udp=s; f->type=FD_UDP;f->readable=f->writable=1;
    release(&net.lock); return 0;
  }
  release(&net.lock); return -P9_ENFILE;
}
void udpclose(struct udp *s) {
  acquire(&net.lock); s->used=0; wakeup(s); release(&net.lock);
}
static int portfree(struct udp *s,uint address,uint port) {
  for(int i=0;i<NSOCK;i++){
    struct udp *p=&net.sockets[i];
    if(p!=s && p->used && p->port==port && (!address || !p->address || address==p->address)) return 0;
  }
  return 1;
}
static int autobind(struct udp *s) {
  if(s->port) return 0;
  uint start;
  if(randombytes(&start,sizeof start)<0) return -P9_EAGAIN;
  for(int i=0;i<NSOCK+1;i++){
    uint port=49152+((start+i)&16383);
    if(portfree(s,s->address,port)){ s->port=port; return 0; }
  }
  return -P9_EADDRINUSE;
}
int udpbind(struct udp *s,uint address,uint port,int root) {
  acquire(&net.lock);
  int r=0;
  if(s->port) r=-P9_EINVAL;
  else if(address && address!=LOOP && address!=net.cfg.address) r=-P9_EADDRNOTAVAIL;
  else if(port && port<1024 && !root) r=-P9_EACCES;
  else if(port && !portfree(s,address,port)) r=-P9_EADDRINUSE;
  else {
    uint old=s->address;
    s->address=address; s->port=port; r=autobind(s);
    if(r<0) s->address=old;
  }
  release(&net.lock); return r;
}
int udpconnect(struct udp *s,uint address,uint port) {
  if(!port || (!ip4unicast(address) && address!=LOOP && address!=IP4_BROADCAST)) return -P9_EINVAL;
  acquire(&net.lock); int r=autobind(s);
  if(!r){ s->remote=address; s->rport=port; s->head=s->count=0; memset(s->states,0,sizeof s->states); s->dhcp_active=0; }
  release(&net.lock); return r;
}
int udpbroadcast(struct udp *s,int enabled) {
  acquire(&net.lock); s->broadcast=!!enabled; release(&net.lock); return 0;
}
int udpsend(struct udp *s,const char *data,int n,uint dst,uint port,int explicit,int nonblock) {
  if(n<0 || n>IP4_MAX_UDP) return -P9_EMSGSIZE;
  acquire(&net.lock);
  int r=autobind(s); if(r<0) goto out;
  if(!explicit){ dst=s->remote; port=s->rport; }
  if(!port || !dst){ r=-P9_ENOTCONN; goto out; }
  if((dst==IP4_BROADCAST || (net.cfg.address && net.cfg.mask<0xfffffffeU && dst==(net.cfg.address|~net.cfg.mask))) && !s->broadcast){ r=-P9_EACCES; goto out; }
  if(dst==LOOP || (net.cfg.address && dst==net.cfg.address)){
    if(s->address && s->address!=dst){ r=-P9_EADDRNOTAVAIL; goto out; }
    int notify=deliver(dst,dst,s->port,port,(const uchar*)data,n,0);
    release(&net.lock); if(notify) selectnotify(); return n;
  }
  if(s->address && s->address!=net.cfg.address){ r=-P9_EADDRNOTAVAIL; goto out; }
  if(!(net.cfg.flags&IP4_ACTIVE) || (!net.cfg.address && (s->port!=68 || port!=67 || dst!=IP4_BROADCAST))){ r=-P9_ENETUNREACH; goto out; }
  uint start=ticks;
  for(;;){
    int dhcp=pfdhcp(s->port,port);
    if(!dhcp && !pfallow(PF_OUT,PF_UDP,port)){r=-P9_EACCES;break;}
    uchar mac[6]; r=route(dst,mac);
    if(!r){
      struct udpstate *state=0;
      if(pf.config.enabled && !dhcp && ip4unicast(dst) &&
         !(net.cfg.mask<0xfffffffeU && dst==(net.cfg.address|~net.cfg.mask))){
        state=pfudpslot(s,dst,port);
        if(!state){pf.full++;r=-P9_EAGAIN;break;}
      }
      uchar *p=net.tx+34;
      ip4put16(p,s->port); ip4put16(p+2,port); ip4put16(p+4,n+8); ip4put16(p+6,0); memmove(p+8,data,n);
      uint sum=ip4udpsum(net.cfg.address,dst,p,n+8); ip4put16(p+6,sum?sum:65535);
      r=ipout(mac,dst,17,p,n+8);
      if(r>=0){
        if(dhcp){s->dhcp_active=1;s->dhcp_until=ticks+UDP_STATE_TTL;}
        if(state)*state=(struct udpstate){net.cfg.address,dst,port,ticks+UDP_STATE_TTL};
        r=n;break;
      }
    }
    if(r!=-P9_EAGAIN || nonblock) break;
    if(ticks-start>=3*P9_HZ){ r=-P9_EHOSTUNREACH; break; }
    release(&net.lock); r=pause_tick(); acquire(&net.lock);
    if(r<0){ r=-P9_EINTR; break; }
    if(!(net.cfg.flags&IP4_ACTIVE) || (s->address && s->address!=net.cfg.address) ||
       (!net.cfg.address && (s->port!=68 || port!=67 || dst!=IP4_BROADCAST))){ r=-P9_ENETUNREACH; break; }
  }
out:
  release(&net.lock); return r;
}
int udprecv(struct udp *s,char *buf,int n,uint *address,uint *port,int nonblock) {
  acquire(&net.lock);
  if(!s->port){ int r=autobind(s); if(r<0){ release(&net.lock);return r; } }
  while(!s->count){
    if(nonblock){ release(&net.lock); return -P9_EAGAIN; }
    if(sleepintr(s,&net.lock)<0){ release(&net.lock);return -P9_EINTR; }
  }
  struct datagram *d=&s->q[s->head];
  if((uint)n>d->length) n=d->length;
  memmove(buf,d->data,n); if(address) *address=d->address; if(port) *port=d->port;
  s->head=(s->head+1)%NQUEUE;s->count--;
  release(&net.lock); return n;
}
int udpready(struct udp *s,int writing) {
  acquire(&net.lock); int r=writing || s->count; release(&net.lock);return r;
}
