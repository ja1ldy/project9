/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

// bounded active open tcp transport using the internet lock
#define TCP_COUNT 24
#define TCP_MSS 1460
#define TCP_DEFAULT_MSS 536
#define TCP_RX 16384
#define TCP_SYN 2
#define TCP_FIN 1
#define TCP_RST 4
#define TCP_ACK 16
#define TCP_PSH 8
#define TCP_RETRY (P9_HZ)
#define TCP_TIMEOUT (30*P9_HZ)
enum { TCP_OPENING=1, TCP_ESTABLISHED, TCP_DEAD, TCP_SYN_RECEIVED };
#define TCP_LISTENERS 4
struct tcplistener { uint address, port, limit; };
static struct tcplistener tcplisteners[TCP_LISTENERS];
struct tcp {
  int state, detached, error, soerror, eof, rdclosed, wrclosed, finqueued, finacked;
  struct tcplistener *listener;
  uint local, remote, port, rport, snd, rcv, window, mss;
  uint head, count, txlen, flags, sent, next, limit, closeat, ack, retry;
  uchar data[TCP_RX], tx[TCP_MSS];
};
static struct tcp tcpconn[TCP_COUNT];
#define TCP_WAIT_COUNT 128
static struct tcpwait {
  uint local, remote, port, rport, snd, rcv, until;
} tcpwait[TCP_WAIT_COUNT];

static int tcpwaitbusy(uint port)
{
  for(int i=0;i<TCP_WAIT_COUNT;i++)
    if(tcpwait[i].port==port && !expired(ticks,tcpwait[i].until))return 1;
  return 0;
}

static int tcpwaitsave(struct tcp *s)
{
  for(int i=0;i<TCP_WAIT_COUNT;i++){
    struct tcpwait *w=&tcpwait[i];
    if(!w->port || expired(ticks,w->until)){
      *w=(struct tcpwait){s->local,s->remote,s->port,s->rport,s->snd,s->rcv,ticks+60*P9_HZ};
      return 1;
    }
  }
  return 0;
}

static uint tcpchecksum(uint src,uint dst,const uchar *p,uint n)
{
  return ip4sumend(ip4sumadd((src>>16)+(src&65535)+(dst>>16)+(dst&65535)+6+n,p,n));
}
static void tcpfail(struct tcp *s,int error)
{
  s->state=TCP_DEAD;s->error=error;s->soerror=error;s->flags=0;s->txlen=0;wakeup(s);
  if(s->listener)wakeup(s->listener);
}
static int tcpsegment(struct tcp *s,uint flags,uint seq,const uchar *data,uint n)
{
  uchar mac[6];int r=route(s->remote,mac);
  if(r<0) return r;
  uchar *p=net.tx+34;uint h=flags&TCP_SYN?24:20;
  memset(p,0,h);ip4put16(p,s->port);ip4put16(p+2,s->rport);
  ip4put32(p+4,seq);ip4put32(p+8,s->rcv);p[12]=(h/4)<<4;p[13]=flags;
  ip4put16(p+14,s->rdclosed?TCP_RX:TCP_RX-s->count);
  if(h==24){p[20]=2;p[21]=4;ip4put16(p+22,TCP_MSS);}
  if(n) memmove(p+h,data,n);
  ip4put16(p+16,tcpchecksum(s->local,s->remote,p,h+n));
  return ipout(mac,s->remote,6,p,h+n);
}
static void tcpqueue(struct tcp *s,uint flags,uint n)
{
  s->flags=flags;s->txlen=n;s->sent=0;s->next=ticks;s->limit=ticks+TCP_TIMEOUT;s->retry=TCP_RETRY;
}
static void tcpschedule(struct tcp *s)
{
  if(s->state==TCP_DEAD) return;
  if(s->listener && s->state==TCP_ESTABLISHED && expired(ticks,s->closeat)){tcpfail(s,P9_ETIMEDOUT);return;}
  if(s->local!=net.cfg.address || !(net.cfg.flags&IP4_ACTIVE)){tcpfail(s,P9_ENETUNREACH);return;}
  if(s->state==TCP_ESTABLISHED && s->wrclosed && !s->flags && !s->finqueued && s->window){
    s->finqueued=1;tcpqueue(s,TCP_FIN|TCP_ACK,0);
  }
  if(s->flags){
    if(expired(ticks,s->limit)){tcpfail(s,P9_ETIMEDOUT);return;}
    if(expired(ticks,s->next)){
      int r=tcpsegment(s,s->flags,s->snd,s->tx,s->txlen);
      if(r>=0){s->sent=1;s->next=ticks+s->retry;if(s->retry<8*TCP_RETRY)s->retry*=2;if(s->flags&TCP_ACK)s->ack=0;}
      else if(r!=-P9_EAGAIN){tcpfail(s,-r);return;}
      else s->next=ticks+1;
    }
  }
  if(s->ack && s->state==TCP_ESTABLISHED){
    uint seq=s->snd+(s->sent?(s->txlen+!!(s->flags&TCP_FIN)):0);
    if(tcpsegment(s,TCP_ACK,seq,0,0)>=0)s->ack=0;
  }
}
static int tcpclock(void)
{
  int notify=0;
  for(int i=0;i<TCP_COUNT;i++){
    struct tcp *s=&tcpconn[i];if(!s->state)continue;
    int old=s->state;
    tcpschedule(s);
    if(s->state!=old)notify=1;
    if((s->listener && s->state==TCP_DEAD) ||
       (s->detached && (s->state==TCP_DEAD || expired(ticks,s->closeat) ||
        (s->eof && s->finacked && !s->ack && tcpwaitsave(s)))))memset(s,0,sizeof *s);
  }
  for(int i=0;i<TCP_WAIT_COUNT;i++)
    if(tcpwait[i].port && expired(ticks,tcpwait[i].until))tcpwait[i].port=0;
  return notify;
}
// validate options before changing connection state
static int tcpoptions(const uchar *p,uint h,uint *mss)
{
  uint limit=TCP_MSS,seen=0;
  for(uint i=20;i<h;){
    uint kind=p[i++];if(!kind)break;if(kind==1)continue;
    if(i>=h)return -1;
    uint size=p[i++];if(size<2 || size-2>h-i)return -1;
    if(kind==2){
      if(size!=4 || seen || !(p[13]&TCP_SYN))return -1;
      uint m=ip4get16(p+i);if(!m)return -1;
      if(m<limit)limit=m;
      seen=1;
    }
    i+=size-2;
  }
  *mss=seen?limit:TCP_DEFAULT_MSS;
  return 0;
}
static int tcpsyn(uint src,uint dst,uint sport,uint dport,uint seq,const uchar *p,uint mss)
{
  struct tcplistener *l=0;
  for(int i=0;i<TCP_LISTENERS;i++)if(tcplisteners[i].limit && tcplisteners[i].address==dst && tcplisteners[i].port==dport){l=&tcplisteners[i];break;}
  if(!l)return 0;
  uint count=0;struct tcp *s=0;
  for(int i=0;i<TCP_COUNT;i++){
    if(tcpconn[i].listener==l)count++;
    if(!tcpconn[i].state && !s)s=&tcpconn[i];
  }
  if(!s || count>=l->limit || !pfallow(PF_IN,PF_TCP,dport))return 0;
  uint sequence;
  if(randombytes(&sequence,sizeof sequence)<0)return 0;
  memset(s,0,sizeof *s);s->state=TCP_SYN_RECEIVED;s->listener=l;
  s->local=dst;s->remote=src;s->port=dport;s->rport=sport;s->mss=mss;
  s->window=ip4get16(p+14);s->rcv=seq+1;
  s->snd=sequence;
  tcpqueue(s,TCP_SYN|TCP_ACK,0);tcpschedule(s);return 1;
}
static int tcpinput(uint src,uint dst,const uchar *p,uint n)
{
  if(n<20 || tcpchecksum(src,dst,p,n))return 0;
  uint h=(p[12]>>4)*4;if(h<20 || h>n)return 0;
  uint sport=ip4get16(p),dport=ip4get16(p+2),seq=ip4get32(p+4),ack=ip4get32(p+8),flags=p[13];
  uint mss;
  if((flags&TCP_SYN) && (flags&(TCP_RST|TCP_FIN)))return 0;
  if(tcpoptions(p,h,&mss)<0)return 0;
  struct tcp *s=0;
  for(int i=0;i<TCP_COUNT;i++)if(tcpconn[i].state && tcpconn[i].state!=TCP_DEAD && tcpconn[i].local==dst && tcpconn[i].remote==src && tcpconn[i].port==dport && tcpconn[i].rport==sport){s=&tcpconn[i];break;}
  if(!sport || !dport)return 0;
  if(!s){
    for(int i=0;i<TCP_WAIT_COUNT;i++){
      struct tcpwait *w=&tcpwait[i];
      if(w->port!=dport || w->rport!=sport || w->local!=dst || w->remote!=src ||
         expired(ticks,w->until))continue;
      if((flags&(TCP_FIN|TCP_ACK|TCP_SYN|TCP_RST))==(TCP_FIN|TCP_ACK) &&
         seq+(n-h)+1==w->rcv && ack==w->snd){
        uchar mac[6];
        if(route(src,mac)>=0){
          uchar *q=net.tx+34;
          memset(q,0,20);ip4put16(q,dport);ip4put16(q+2,sport);
          ip4put32(q+4,w->snd);ip4put32(q+8,w->rcv);q[12]=0x50;q[13]=TCP_ACK;
          ip4put16(q+16,tcpchecksum(dst,src,q,20));ipout(mac,src,6,q,20);
        }
        w->until=ticks+60*P9_HZ;
      }
      return 0;
    }
    if((flags&(TCP_SYN|TCP_ACK|TCP_RST|TCP_FIN))==TCP_SYN && n==h)
      return tcpsyn(src,dst,sport,dport,seq,p,mss);
    return 0;
  }
  if(s->state==TCP_SYN_RECEIVED){
    if(flags&TCP_RST){if(seq==s->rcv){tcpfail(s,P9_ECONNRESET);return 1;}return 0;}
    if((flags&(TCP_SYN|TCP_ACK|TCP_FIN))==TCP_SYN && seq+1==s->rcv){tcpschedule(s);return 0;}
    if(!(flags&TCP_ACK) || (flags&TCP_SYN) || !s->sent || ack!=s->snd+1 || seq!=s->rcv)return 0;
    s->snd=ack;s->flags=0;s->sent=0;s->state=TCP_ESTABLISHED;
    s->closeat=ticks+TCP_TIMEOUT;wakeup(s->listener);
  }
  if(s->state==TCP_OPENING){
    if(!s->sent || !(flags&TCP_ACK) || ack!=s->snd+1)return 0;
    if(flags&TCP_RST){tcpfail(s,P9_ECONNREFUSED);return 1;}
    if(!(flags&TCP_SYN) || (flags&TCP_FIN))return 0;
    s->mss=mss;
    s->snd=ack;s->rcv=seq+1;s->flags=0;s->sent=0;s->window=ip4get16(p+14);s->state=TCP_ESTABLISHED;s->ack=1;
    tcpschedule(s);wakeup(s);return 1;
  }
  if(flags&TCP_RST){if(seq==s->rcv){tcpfail(s,P9_ECONNRESET);return 1;}return 0;}
  if(!(flags&TCP_ACK))return 0;
  if(flags&TCP_SYN){s->ack=1;tcpschedule(s);return 0;}
  uint end=s->snd+(s->sent?(s->txlen+!!(s->flags&TCP_FIN)):0);
  if((int)(ack-end)>0 || (int)(ack-s->snd)<0){s->ack=1;tcpschedule(s);return 0;}
  // reject out of window segments before accepting acknowledgments
  uint len=n-h,skip=0;
  // trim retransmitted bytes before processing new stream data
  if(seq!=s->rcv){
    int delta=(int)(s->rcv-seq);
    if(delta<=0 || (uint)delta>len || ((uint)delta==len && !(flags&TCP_FIN))){s->ack=1;tcpschedule(s);return 0;}
    skip=delta;len-=skip;
  }
  if(s->sent && ack==end && end!=s->snd){
    if(s->flags&TCP_FIN)s->finacked=1;
    s->snd=end;s->flags=0;s->txlen=0;s->sent=0;
  }
  else if(s->sent && s->txlen && (int)(ack-s->snd)>0){
    uint advance=ack-s->snd;
    memmove(s->tx,s->tx+advance,s->txlen-advance);s->txlen-=advance;s->snd=ack;s->retry=TCP_RETRY;s->next=ticks+TCP_RETRY;
  }
  s->window=ip4get16(p+14);
  uint space=s->rdclosed?TCP_RX:TCP_RX-s->count;
  if(!s->eof && len<=space){
    if(!s->rdclosed && len){
      uint tail=(s->head+s->count)%TCP_RX;
      uint first=TCP_RX-tail;if(first>len)first=len;
      memmove(s->data+tail,p+h+skip,first);
      if(first<len)memmove(s->data,p+h+skip+first,len-first);
      s->count+=len;
    }
    s->rcv+=len;
    if((flags&TCP_FIN) && len<space){s->rcv++;s->eof=1;}
  }
  if(len || (flags&TCP_FIN))s->ack=1;
  tcpschedule(s);wakeup(s);return 1;
}
int tcpopen(struct tcp **out,uint dst,uint port,int nonblock)
{
  if(!ip4unicast(dst) || !port)return -P9_EINVAL;
  acquire(&net.lock);struct tcp *s=0;
  if(!net.cfg.address || dst==net.cfg.address){release(&net.lock);return -P9_ENETUNREACH;}
  if(!pfallow(PF_OUT,PF_TCP,port)){release(&net.lock);return -P9_EACCES;}
  for(int i=0;i<TCP_COUNT;i++)if(!tcpconn[i].state){s=&tcpconn[i];break;}
  if(!s){release(&net.lock);return -P9_ENFILE;}
  uint nonce[2],candidate=0;
  if(randombytes(nonce,sizeof nonce)<0){release(&net.lock);return -P9_EAGAIN;}
  for(uint i=0;i<TCP_COUNT+TCP_LISTENERS+TCP_WAIT_COUNT+1;i++){
    int busy=0;candidate=49152+((nonce[0]+i)&16383);
    for(int i=0;i<TCP_COUNT;i++)if(tcpconn[i].state && tcpconn[i].port==candidate)busy=1;
    for(int i=0;i<TCP_LISTENERS;i++)if(tcplisteners[i].port==candidate)busy=1;
    if(!busy && !tcpwaitbusy(candidate))break;
    candidate=0;
  }
  if(!candidate){release(&net.lock);return -P9_EADDRINUSE;}
  memset(s,0,sizeof *s);s->state=TCP_OPENING;s->local=net.cfg.address;s->remote=dst;s->port=candidate;s->rport=port;s->mss=TCP_DEFAULT_MSS;
  s->snd=nonce[1];
  tcpqueue(s,TCP_SYN,0);tcpschedule(s);
  if(nonblock && s->state==TCP_OPENING){*out=s;release(&net.lock);return -P9_EINPROGRESS;}
  while(s->state==TCP_OPENING){release(&net.lock);int r=pause_tick();acquire(&net.lock);if(r<0){tcpfail(s,P9_EINTR);break;}}
  if(s->state!=TCP_ESTABLISHED){int r=-s->error;memset(s,0,sizeof *s);release(&net.lock);return r;}
  *out=s;release(&net.lock);return 0;
}
void tcpclose(struct tcp *s)
{
  acquire(&net.lock);
  if(s->state==TCP_DEAD || s->state==TCP_OPENING){memset(s,0,sizeof *s);release(&net.lock);return;}
  s->detached=1;s->closeat=ticks+60*P9_HZ;s->wrclosed=1;s->rdclosed=1;s->count=0;
  tcpschedule(s);release(&net.lock);
}
int tcpshutdown(struct tcp *s,int how)
{
  if(how<0 || how>2)return -P9_EINVAL;
  acquire(&net.lock);if(how!=SHUT_WR){s->rdclosed=1;s->count=0;s->ack=1;}if(how!=SHUT_RD)s->wrclosed=1;
  tcpschedule(s);wakeup(s);release(&net.lock);selectnotify();return 0;
}
int tcpio(struct tcp *s,char *data,int n,int nonblock,int writing)
{
  if(!n)return 0;
  acquire(&net.lock);int r;uint start=ticks;
  for(;;){
    if(!writing && s->count){uint k=n;if(k>s->count)k=s->count;uint first=TCP_RX-s->head;if(first>k)first=k;memmove(data,s->data+s->head,first);if(first<k)memmove(data+first,s->data,k-first);s->head=(s->head+k)%TCP_RX;s->count-=k;s->ack=1;tcpschedule(s);r=k;break;}
    if(s->error){r=-s->error;break;}
    if(!writing && (s->eof || s->rdclosed)){r=0;break;}
    if(writing && s->wrclosed){r=-P9_EPIPE;break;}
    if(writing && s->state==TCP_ESTABLISHED && !s->flags && s->window){uint k=n;if(k>s->mss)k=s->mss;if(k>s->window)k=s->window;memmove(s->tx,data,k);tcpqueue(s,TCP_ACK|TCP_PSH,k);tcpschedule(s);r=s->error?-s->error:(int)k;break;}
    if(nonblock){r=-P9_EAGAIN;break;}
    if(writing){
      if(ticks-start>=TCP_TIMEOUT){r=-P9_ETIMEDOUT;break;}
      release(&net.lock);r=pause_tick();acquire(&net.lock);
      if(r<0){r=-P9_EINTR;break;}
    } else if(sleepintr(s,&net.lock)<0){r=-P9_EINTR;break;}
  }
  release(&net.lock);return r;
}
int tcpready(struct tcp *s,int writing){acquire(&net.lock);int r=s->state!=TCP_OPENING && (s->error || (writing?(s->wrclosed || (!s->flags && s->window)):(s->eof || s->rdclosed || s->count)));release(&net.lock);return r;}
int tcpqueued(struct tcp *s){acquire(&net.lock);int r=s->count;release(&net.lock);return r;}
int tcpevents(struct tcp *s){acquire(&net.lock);int r=(s->error?POLLERR:0)|(s->eof?POLLHUP:0);release(&net.lock);return r;}

int tcpbind(struct tcplistener **out,uint address,uint port)
{
  acquire(&net.lock);
  int r=-P9_EADDRNOTAVAIL;
  if(address && address==net.cfg.address && (net.cfg.flags&IP4_ACTIVE) && port && port<=65535){
    struct tcplistener *l=0;r=-P9_ENFILE;
    for(int i=0;i<TCP_LISTENERS;i++){
      if(tcplisteners[i].port==port){r=-P9_EADDRINUSE;goto done;}
      if(!tcplisteners[i].port && !l)l=&tcplisteners[i];
    }
    for(int i=0;i<TCP_COUNT;i++)if(tcpconn[i].state && tcpconn[i].port==port){r=-P9_EADDRINUSE;goto done;}
    if(tcpwaitbusy(port)){r=-P9_EADDRINUSE;goto done;}
    if(l){l->address=address;l->port=port;l->limit=0;*out=l;r=0;}
  }
done:
  release(&net.lock);return r;
}
int tcplisten(struct tcplistener *l,int limit)
{
  acquire(&net.lock);
  int r=l->port && l->address==net.cfg.address?0:-P9_EADDRNOTAVAIL;
  if(!r)l->limit=limit<1?1:limit>TCP_COUNT?TCP_COUNT:limit;
  release(&net.lock);return r;
}
void tcpunlisten(struct tcplistener *l)
{
  acquire(&net.lock);
  for(int i=0;i<TCP_COUNT;i++)if(tcpconn[i].listener==l)memset(&tcpconn[i],0,sizeof tcpconn[i]);
  memset(l,0,sizeof *l);wakeup(l);release(&net.lock);selectnotify();
}
static struct tcp *tcpnext(struct tcplistener *l)
{
  for(int i=0;i<TCP_COUNT;i++)if(tcpconn[i].listener==l && tcpconn[i].state==TCP_ESTABLISHED)return &tcpconn[i];
  return 0;
}
int tcpacceptready(struct tcplistener *l)
{
  acquire(&net.lock);int r=tcpnext(l)!=0 || !l->limit || l->address!=net.cfg.address;release(&net.lock);return r;
}
int tcpaccept(struct tcplistener *l,struct tcp **out,int nonblock)
{
  acquire(&net.lock);
  int r;struct tcp *s;
  for(;;){
    if(!l->limit || l->address!=net.cfg.address){r=-P9_EADDRNOTAVAIL;break;}
    if((s=tcpnext(l))){s->listener=0;s->closeat=0;*out=s;r=0;break;}
    if(nonblock){r=-P9_EAGAIN;break;}
    // poll the configuration so address changes cannot strand an accept
    release(&net.lock);r=pause_tick();acquire(&net.lock);if(r<0){r=-P9_EINTR;break;}
  }
  release(&net.lock);return r;
}
void tcppeer(struct tcp *s,uint *address,uint *port)
{
  acquire(&net.lock);*address=s->remote;*port=s->rport;release(&net.lock);
}

int tcpaddress(struct tcp *s,int peer,uint *address,uint *port)
{
  acquire(&net.lock);
  int r=peer && s->state!=TCP_ESTABLISHED ? -P9_ENOTCONN : 0;
  if(!r){*address=peer?s->remote:s->local;*port=peer?s->rport:s->port;}
  release(&net.lock);return r;
}
int tcpsoerror(struct tcp *s)
{
  acquire(&net.lock);int e=s->soerror;s->soerror=0;release(&net.lock);return e;
}
