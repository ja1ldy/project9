/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../drivers/net/ip4.c"
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)){puts("ipv4 test failed at " #x);abort();} } while(0)
void randomevent(unsigned int a,unsigned int b){(void)a;(void)b;}
static uint randomword=0x12345678;
static int seeded=1;
int randombytes(void *dst,int n){
  uint *out=dst;
  CHECK(n==4 || n==8);
  if(!seeded)return -P9_EAGAIN;
  for(int i=0;i<n/4;i++)out[i]=randomword++;
  return 0;
}
uint ticks;
struct spinlock tickslock;
static uchar queued[NET_MAX_FRAME],sent[NET_MAX_FRAME];
static int qlen,slen,notify,tcpdrop,tcprst,tracebad;
static uint peer_seq=1000,client_port,client_seq;
static const uchar station[6]={2,0,0,0,0,1},peer[6]={2,0,0,0,0,2};
static const uint addr=0x0a00020f,gateway=0x0a000202,remote=0x08080808;
void initlock(struct spinlock *l,char *s){l->locked=0;l->name=s;}
void acquire(struct spinlock *l){CHECK(!l->locked);l->locked=1;}
void release(struct spinlock *l){CHECK(l->locked);l->locked=0;}
void wakeup(void *p){(void)p;}
void selectnotify(void){notify++;}
int sleepintr(void *p,struct spinlock *l){(void)p;release(l);ticks++;ip4tick();acquire(l);return 0;}
int eminfo(struct netinfo *i){memset(i,0,sizeof *i);memmove(i->mac,station,6);i->link=1;return 0;}
int emrecv(char *b,int n){if(!qlen) return -P9_EAGAIN;CHECK(n>=qlen);int r=qlen;memmove(b,queued,r);qlen=0;return r;}
static void frame(uint src,uint dst,uint proto,uint len){
  memset(queued,0,sizeof queued);memmove(queued,station,6);memmove(queued+6,peer,6);ip4put16(queued+12,0x800);
  uchar *p=queued+14;p[0]=0x45;ip4put16(p+2,len+20);p[8]=64;p[9]=proto;ip4put32(p+12,src);ip4put32(p+16,dst);ip4put16(p+10,ip4sum(p,20));qlen=len+34;
}
static void injectudp(uint src,uint dst,uint sport,uint dport,const char *data,uint n){
  frame(src,dst,17,n+8);uchar *p=queued+34;ip4put16(p,sport);ip4put16(p+2,dport);ip4put16(p+4,n+8);memmove(p+8,data,n);uint sum=ip4udpsum(src,dst,p,n+8);ip4put16(p+6,sum?sum:65535);
}
static void injecttcp(uint seq,uint ack,uint flags,const char *data,uint n,uint win){
  frame(remote,addr,6,n+20);uchar *p=queued+34;ip4put16(p,80);ip4put16(p+2,client_port);ip4put32(p+4,seq);ip4put32(p+8,ack);p[12]=0x50;p[13]=flags;ip4put16(p+14,win);if(n)memmove(p+20,data,n);ip4put16(p+16,tcpchecksum(remote,addr,p,n+20));
}
int emsend(const char *b,int n){
  CHECK(n<=NET_MAX_FRAME);memmove(sent,b,n);slen=n;
  const uchar *f=(const uchar*)b;
  if(ip4get16(f+12)==0x806 && ip4get16(f+20)==1){
    CHECK(ip4get32(f+38)==gateway);
    memset(queued,0,42);memmove(queued,station,6);memmove(queued+6,peer,6);ip4put16(queued+12,0x806);
    ip4put16(queued+14,1);ip4put16(queued+16,0x800);queued[18]=6;queued[19]=4;ip4put16(queued+20,2);memmove(queued+22,peer,6);ip4put32(queued+28,gateway);memmove(queued+32,station,6);ip4put32(queued+38,addr);qlen=42;
  } else if(ip4get16(f+12)==0x800 && f[23]==1 && f[34]==8){
    if(f[22]==1){
      frame(gateway,addr,1,36);queued[34]=11;memmove(queued+42,f+14,28);
      if(tracebad)queued[47]^=1;
      ip4put16(queued+36,ip4sum(queued+34,36));
    } else {
      frame(ip4get32(f+30),ip4get32(f+26),1,64);memmove(queued+34,f+34,64);queued[34]=0;ip4put16(queued+36,0);ip4put16(queued+36,ip4sum(queued+34,64));
    }
  } else if(ip4get16(f+12)==0x800 && f[23]==6){
    const uchar *p=f+34;uint h=(p[12]>>4)*4,flags=p[13],len=n-34-h;
    CHECK(!tcpchecksum(addr,remote,p,n-34));client_port=ip4get16(p);client_seq=ip4get32(p+4)+len+!!(flags&TCP_SYN)+!!(flags&TCP_FIN);
    if(tcpdrop){tcpdrop--;return n;}
    if((flags&(TCP_SYN|TCP_ACK))==TCP_SYN){CHECK(h==24 && ip4get16(p+22)==TCP_MSS && ip4get16(p+14)==TCP_RX);injecttcp(peer_seq,client_seq,tcprst?TCP_RST|TCP_ACK:TCP_SYN|TCP_ACK,0,0,4096);peer_seq++;}
    else if(len || flags&TCP_FIN)injecttcp(peer_seq,client_seq,TCP_ACK,0,0,4096);
  }
  return n;
}
int main(void){
  initlock(&tickslock,"ticks");ip4init();
  struct ip4config c={.flags=IP4_ACTIVE,.address=addr,.mask=0xffffff00,.gateway=gateway,.dns=0x0a000203};
  struct ip4config bad=c;bad.mask=0xff00ff00;CHECK(ip4configure(IP4_SET,&bad)==-P9_EINVAL);
  CHECK(!ip4configure(IP4_SET,&c));CHECK(ip4active());CHECK(ip4rawsend("x",1)==-P9_EBUSY);
  struct tcp *unseeded=0;
  struct file fresh={0};
  CHECK(!udpalloc(&fresh));
  seeded=0;
  CHECK(udpbind(fresh.udp,addr,0,0)==-P9_EAGAIN && !fresh.udp->port && !fresh.udp->address);
  CHECK(udpconnect(fresh.udp,remote,53)==-P9_EAGAIN && !fresh.udp->rport);
  CHECK(tcpopen(&unseeded,remote,80,1)==-P9_EAGAIN && !unseeded);
  for(int i=0;i<TCP_COUNT;i++)CHECK(!tcpconn[i].state);
  struct ip4echo early={.address=remote};
  CHECK(ip4ping(&early)==-P9_EAGAIN && !net.ping.busy);
  CHECK(!udpbind(fresh.udp,0,68,1));
  udpclose(fresh.udp);
  /* explicit loopback ports work without entropy or an interface lease */
  struct file localtx={0},localrx={0};
  CHECK(!udpalloc(&localtx) && !udpalloc(&localrx));
  CHECK(!udpbind(localtx.udp,LOOP,49194,0) && !udpbind(localrx.udp,0,49193,0));
  CHECK(udpsend(localtx.udp,"d",1,LOOP,49193,1,0)==1);
  CHECK(udpsend(localtx.udp,"d",1,remote,53,1,0)==-P9_EADDRNOTAVAIL);
  char localbyte;uint localaddr,localport;
  CHECK(!ip4configure(IP4_SET,&c));
  CHECK(udprecv(localrx.udp,&localbyte,1,&localaddr,&localport,1)==1 &&
        localbyte=='d' && localaddr==LOOP && localport==49194);
  /* a wrapped mixed queue drops stale non-loopback traffic only */
  CHECK(deliver(addr,addr,49195,49193,(const uchar*)"x",1,0));
  CHECK(udpsend(localtx.udp,"e",1,LOOP,49193,1,0)==1);
  c.lease=1;CHECK(!ip4configure(IP4_SET,&c));
  ticks+=P9_HZ;ip4tick();
  CHECK(udprecv(localrx.udp,&localbyte,1,0,0,1)==1 && localbyte=='e');
  CHECK(!net.cfg.address && !net.cfg.lease);
  CHECK(udprecv(localrx.udp,&localbyte,1,0,0,1)==-P9_EAGAIN);
  c.lease=0;CHECK(!ip4configure(IP4_SET,&c));
  udpclose(localtx.udp);udpclose(localrx.udp);
  seeded=1;
  CHECK(!udpalloc(&fresh));
  uint startport=49152+(randomword&16383);
  CHECK(!udpbind(fresh.udp,0,0,0) && fresh.udp->port==startport);
  udpclose(fresh.udp);
  struct file f={0},g={0};CHECK(!udpalloc(&f) && !udpalloc(&g));
  CHECK(udpbind(f.udp,0,53,0)==-P9_EACCES);CHECK(!udpbind(f.udp,0,50001,0));CHECK(udpbind(g.udp,0,50001,0)==-P9_EADDRINUSE);
  CHECK(!udpconnect(f.udp,remote,53));CHECK(udpsend(f.udp,"abc",3,0,0,0,0)==3);
  CHECK(slen==45 && equal(sent,peer,6) && ip4get32(sent+26)==addr && ip4get32(sent+30)==remote && !ip4sum(sent+14,20) && !ip4udpsum(addr,remote,sent+34,11));
  char buf[16];uint a,p;CHECK(udprecv(f.udp,buf,sizeof buf,&a,&p,1)==-P9_EAGAIN);
  injectudp(remote,addr,54,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(remote,addr,53,50001,"abc",3);queued[44]^=1;ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(remote,addr,53,50001,"abc",3);ip4put16(queued+20,0x2000);ip4put16(queued+24,0);ip4put16(queued+24,ip4sum(queued+14,20));ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(addr,addr,53,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(0x0a0002ff,addr,53,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(remote,addr,53,50001,"bad",3);queued[6]|=1;ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(remote,addr,53,50001,"bad",3);memset(queued+6,0,6);ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(remote,addr,53,50001,"bad",3);memmove(queued+6,station,6);ip4tick();CHECK(!udpready(f.udp,0));
  CHECK(!input(NET_MAX_FRAME+1));
  injectudp(remote,addr,53,50001,"abc",3);ip4tick();CHECK(udpready(f.udp,0) && notify);
  /* an arp request must not overwrite an unexpired conflicting mapping */
  uchar othermac[6]={2,0,0,0,0,3};
  memset(queued,0,42);memmove(queued,station,6);memmove(queued+6,othermac,6);
  ip4put16(queued+12,0x806);ip4put16(queued+14,1);ip4put16(queued+16,0x800);
  queued[18]=6;queued[19]=4;ip4put16(queued+20,1);memmove(queued+22,othermac,6);
  ip4put32(queued+28,gateway);ip4put32(queued+38,addr);qlen=42;
  ip4tick();CHECK(equal(neighbor(gateway,0)->mac,peer,6));
  CHECK(udprecv(f.udp,buf,2,&a,&p,1)==2 && a==remote && p==53 && buf[0]=='a' && buf[1]=='b');CHECK(!udpready(f.udp,0));
  struct tcp *t=0;tcpdrop=2;uint before=ticks, expectedport=49152+(randomword&16383), expectedseq=randomword+1;
  CHECK(!tcpopen(&t,remote,80,0) && t && ticks-before>=3*TCP_RETRY);
  CHECK(t->port==expectedport && t->snd==expectedseq+1);
  CHECK(tcpready(t,1) && !tcpready(t,0));CHECK(tcpio(t,buf,5,1,0)==-P9_EAGAIN);
  tcpdrop=1;CHECK(tcpio(t,"hello",5,0,1)==5);CHECK(!tcpready(t,1));
  injecttcp(peer_seq,client_seq-3,TCP_ACK,0,0,4096);ip4tick();CHECK(t->txlen==3 && !tcpready(t,1));
  ticks+=TCP_RETRY;ip4tick();ip4tick();CHECK(tcpready(t,1));
  injecttcp(peer_seq,client_seq,TCP_ACK,"bad",3,4096);queued[54]^=1;ip4tick();CHECK(!tcpready(t,0));
  injecttcp(peer_seq+3,client_seq,TCP_ACK,"out",3,4096);ip4tick();CHECK(!tcpready(t,0));
  injecttcp(peer_seq,client_seq,TCP_ACK,"world",5,4096);ip4tick();peer_seq+=5;
  CHECK(tcpqueued(t)==5 && tcpio(t,buf,2,0,0)==2 && buf[0]=='w' && buf[1]=='o');
  CHECK(tcpio(t,buf,3,0,0)==3 && buf[0]=='r' && buf[2]=='d');
  {
    static char pattern[TCP_MSS], large[TCP_RX];
    for(uint i=0;i<TCP_MSS;i++)pattern[i]=(char)i;
    t->head=TCP_RX-100;
    for(uint i=0;i<8;i++){
      injecttcp(peer_seq,client_seq,TCP_ACK,pattern,TCP_MSS,4096);ip4tick();peer_seq+=TCP_MSS;
    }
    CHECK(tcpqueued(t)==8*TCP_MSS && ip4get16(sent+48)==TCP_RX-8*TCP_MSS);
    CHECK(tcpio(t,large,8*TCP_MSS,1,0)==8*TCP_MSS);
    for(uint i=0;i<8;i++)CHECK(equal((uchar*)large+i*TCP_MSS,(uchar*)pattern,TCP_MSS));
    CHECK(ip4get16(sent+48)==TCP_RX);
  }
  // duplicate and partially overlapping data must not be delivered twice
  injecttcp(peer_seq-3,client_seq,TCP_ACK,"rld!",4,4096);ip4tick();peer_seq++;
  CHECK(tcpio(t,buf,1,1,0)==1 && buf[0]=='!');
  injecttcp(peer_seq-1,client_seq,TCP_ACK,"!",1,4096);ip4tick();CHECK(!tcpready(t,0));
  // malformed options and illegal flag combinations must not change state
  uchar opt[24]={0};opt[12]=0x60;opt[13]=TCP_SYN;opt[20]=2;opt[21]=4;
  uint mss=TCP_MSS;CHECK(!tcpoptions(opt,20,&mss) && mss==TCP_DEFAULT_MSS);CHECK(tcpoptions(opt,24,&mss)<0);
  ip4put16(opt+22,300);CHECK(!tcpoptions(opt,24,&mss) && mss==300);
  opt[13]=TCP_ACK;CHECK(tcpoptions(opt,24,&mss)<0);opt[13]=TCP_SYN;opt[21]=1;CHECK(tcpoptions(opt,24,&mss)<0);
  injecttcp(peer_seq,client_seq,TCP_SYN|TCP_FIN|TCP_ACK,0,0,4096);ip4tick();CHECK(!tcpready(t,0));
  injecttcp(peer_seq,client_seq,TCP_ACK|TCP_FIN,0,0,4096);ip4tick();peer_seq++;
  CHECK(tcpio(t,buf,1,0,0)==0 && (tcpevents(t)&POLLHUP));
  CHECK(!tcpshutdown(t,SHUT_WR));ip4tick();CHECK(t->finacked);tcpclose(t);
  uint oldport=t->port, oldrcv=t->rcv, oldsnd=t->snd;
  ip4tick();CHECK(!t->state && tcpwaitbusy(oldport));
  client_port=oldport;
  injecttcp(oldrcv-1,oldsnd,TCP_ACK|TCP_FIN,0,0,4096);ip4tick();
  CHECK(sent[47]==TCP_ACK && ip4get32(sent+42)==oldrcv);
  for(int i=0;i<TCP_COUNT+5;i++){
    CHECK(!tcpopen(&t,remote,80,0));
    injecttcp(peer_seq,client_seq,TCP_ACK|TCP_FIN,0,0,4096);ip4tick();peer_seq++;
    tcpclose(t);ip4tick();CHECK(!t->state);
  }
  tcprst=1;CHECK(tcpopen(&t,remote,80,0)==-P9_ECONNREFUSED);tcprst=0;
  CHECK(!tcpopen(&t,remote,80,0));
  injecttcp(peer_seq,client_seq,TCP_ACK,0,0,0);ip4tick();CHECK(!tcpready(t,1));CHECK(tcpio(t,"x",1,1,1)==-P9_EAGAIN);
  injecttcp(peer_seq,client_seq,TCP_ACK,0,0,4096);ip4tick();CHECK(tcpready(t,1));
  injecttcp(peer_seq,client_seq,TCP_RST,0,0,4096);ip4tick();CHECK(tcpio(t,buf,1,0,0)==-P9_ECONNRESET);tcpclose(t);
  // use the actual passive open path with synthetic frames
  struct tcplistener *l=0,*duplicate=0;CHECK(tcpbind(&l,remote,8080)==-P9_EADDRNOTAVAIL);
  CHECK(!tcpbind(&l,addr,8080) && l);CHECK(tcpbind(&duplicate,addr,8080)==-P9_EADDRINUSE);
  CHECK(!tcplisten(l,1) && !tcpacceptready(l));CHECK(tcpaccept(l,&t,1)==-P9_EAGAIN);
  client_port=8080;peer_seq=2000;
  injecttcp(peer_seq,0,TCP_SYN,0,0,4096);ip4tick();
  for(int i=0;i<TCP_COUNT;i++)CHECK(!tcpconn[i].listener);
  struct pf_status policy={.config={.version=PF_VERSION,.enabled=1,.count=2,
    .rules={{PF_IN,PF_PASS,PF_TCP,8080},{PF_IN,PF_PASS,PF_TCP,8081}}}};
  CHECK(!pfconfigure(PF_SET,&policy));
  seeded=0;injecttcp(peer_seq,0,TCP_SYN,0,0,4096);ip4tick();
  for(int i=0;i<TCP_COUNT;i++)CHECK(!tcpconn[i].listener);
  seeded=1;uint expectedpassive=randomword;
  injecttcp(peer_seq,0,TCP_SYN,0,0,4096);ip4tick();
  CHECK(sent[47]==(TCP_SYN|TCP_ACK) && ip4get32(sent+42)==peer_seq+1 && !tcpacceptready(l));
  uint server_seq=ip4get32(sent+38)+1;CHECK(server_seq==expectedpassive+1);
  // invalid acknowledgment and duplicate syn must not establish a child
  injecttcp(peer_seq+1,server_seq+1,TCP_ACK,0,0,4096);ip4tick();CHECK(!tcpacceptready(l));
  injecttcp(peer_seq,0,TCP_SYN,0,0,4096);ip4tick();CHECK(!tcpacceptready(l));
  injecttcp(peer_seq+1,server_seq,TCP_ACK,"request",7,4096);ip4tick();peer_seq+=8;
  CHECK(tcpacceptready(l) && !tcpaccept(l,&t,1));CHECK(!tcpacceptready(l));
  uint pa,pp;tcppeer(t,&pa,&pp);CHECK(pa==remote && pp==80);
  CHECK(tcpio(t,buf,7,1,0)==7 && equal((uchar*)buf,(const uchar*)"request",7));
  tcpunlisten(l);CHECK(t->state==TCP_ESTABLISHED);
  injecttcp(peer_seq,server_seq,TCP_RST,0,0,0);ip4tick();CHECK(tcpio(t,buf,1,1,0)==-P9_ECONNRESET);tcpclose(t);
  // a listener that closes before accept releases its pending connection
  CHECK(!tcpbind(&l,addr,8081) && !tcplisten(l,1));client_port=8081;
  injecttcp(3000,0,TCP_SYN,0,0,4096);ip4tick();tcpunlisten(l);
  for(int j=0;j<TCP_COUNT;j++)CHECK(!tcpconn[j].listener);
  struct ip4echo e={.address=remote,.sequence=2};CHECK(!ip4ping(&e) && e.ttl==64);
  struct ip4trace tr={.address=remote,.hops=1,.sequence=3};
  CHECK(!ip4trace(&tr) && tr.type==11 && tr.responder==gateway);
  tracebad=1;CHECK(ip4trace(&tr)==-P9_ETIMEDOUT);tracebad=0;
  tr.hops=2;CHECK(!ip4trace(&tr) && tr.type==0 && tr.responder==remote);
  tr.hops=0;CHECK(ip4trace(&tr)==-P9_EINVAL);
  CHECK(udpsend(g.udp,"x",1,IP4_BROADCAST,67,1,0)==-P9_EACCES);
  udpclose(f.udp);udpclose(g.udp);
  c.gateway=0;CHECK(!ip4configure(IP4_SET,&c));CHECK(!udpalloc(&f));
  CHECK(udpsend(f.udp,"x",1,remote,53,1,0)==-P9_ENETUNREACH);udpclose(f.udp);
  c=(struct ip4config){.flags=IP4_ACTIVE};CHECK(!ip4configure(IP4_SET,&c));
  CHECK(!udpalloc(&f) && !udpbind(f.udp,0,68,1) && !udpbroadcast(f.udp,1));
  injectudp(gateway,addr,67,68,"fake",4);ip4tick();CHECK(!udpready(f.udp,0));
  CHECK(udpsend(f.udp,"discover",8,IP4_BROADCAST,67,1,0)==8 && equal(sent,broadcast,6) && !ip4get32(sent+26));
  injectudp(gateway,addr,67,68,"offer",5);ip4tick();CHECK(udprecv(f.udp,buf,sizeof buf,&a,&p,1)==5 && a==gateway && p==67);
  udpclose(f.udp);CHECK(!udpalloc(&f) && !udpalloc(&g));
  CHECK(!udpbind(f.udp,LOOP,50002,0));CHECK(!udpconnect(g.udp,LOOP,50002));CHECK(udpsend(g.udp,"local",5,0,0,0,0)==5);CHECK(udprecv(f.udp,buf,sizeof buf,&a,&p,1)==5 && a==LOOP);
  udpclose(f.udp);udpclose(g.udp);
  c=(struct ip4config){.flags=IP4_ACTIVE,.address=addr,.mask=0xffffff00,.lease=1};CHECK(!ip4configure(IP4_SET,&c));ticks+=P9_HZ;ip4tick();CHECK(!ip4configure(IP4_GET,&c) && !c.address && !c.lease);
  c=(struct ip4config){.flags=IP4_ACTIVE,.address=addr,.mask=0xffffff00,.gateway=gateway};
  CHECK(!ip4configure(IP4_SET,&c));
  policy.config=(struct pf_config){.version=PF_VERSION,.enabled=1};
  CHECK(!pfconfigure(PF_SET,&policy));
  CHECK(!udpalloc(&f) && !udpbind(f.udp,0,50001,0));
  injectudp(remote,addr,53,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  for(uint i=0;i<UDP_STATES;i++)CHECK(udpsend(f.udp,"x",1,remote,53+i,1,0)==1);
  CHECK(udpsend(f.udp,"x",1,remote,100,1,0)==-P9_EAGAIN);
  injectudp(remote,addr,100,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(remote+1,addr,53,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  injectudp(remote,addr,53,50001,"ok",2);ip4tick();CHECK(udprecv(f.udp,buf,sizeof buf,&a,&p,1)==2);
  CHECK(!pfconfigure(PF_GET,&policy) && policy.udp_states==UDP_STATES && policy.full);
  ticks+=UDP_STATE_TTL;
  injectudp(remote,addr,53,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  CHECK(udpsend(f.udp,"x",1,remote,100,1,0)==1);
  policy.config.count=PF_MAX_RULES+1;CHECK(pfconfigure(PF_SET,&policy)==-P9_EINVAL);
  CHECK(!pfconfigure(PF_GET,&policy) && !policy.config.count && policy.udp_states==1);
  policy.config.count=4;
  policy.config.rules[0]=(struct pf_rule){PF_IN,PF_PASS,PF_UDP,50001};
  policy.config.rules[1]=(struct pf_rule){PF_OUT,PF_BLOCK,PF_ANY,0};
  policy.config.rules[2]=(struct pf_rule){PF_OUT,PF_PASS,PF_UDP,53};
  policy.config.rules[3]=(struct pf_rule){PF_IN,PF_BLOCK,PF_UDP,50002};
  CHECK(!pfconfigure(PF_SET,&policy) && !policy.udp_states);
  CHECK(udpsend(f.udp,"x",1,remote,54,1,0)==-P9_EACCES);
  CHECK(tcpopen(&t,remote,80,1)==-P9_EACCES);
  CHECK(ip4ping(&e)==-P9_EACCES);
  CHECK(udpsend(f.udp,"x",1,remote,53,1,0)==1);
  injectudp(remote,addr,100,50001,"ok",2);ip4tick();CHECK(udprecv(f.udp,buf,sizeof buf,&a,&p,1)==2);
  policy.config.rules[0].protocol=PF_ICMP;CHECK(pfconfigure(PF_SET,&policy)==-P9_EINVAL);
  CHECK(!pfconfigure(PF_GET,&policy) && policy.config.rules[0].protocol==PF_UDP);
  policy.config.count=0;policy.config.enabled=0;CHECK(!pfconfigure(PF_SET,&policy));
  injectudp(remote,addr,100,50001,"ok",2);ip4tick();CHECK(udprecv(f.udp,buf,sizeof buf,&a,&p,1)==2);
  policy.config.enabled=1;CHECK(!pfconfigure(PF_SET,&policy));
  injectudp(remote,addr,100,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  ticks=0xffffffffU-UDP_STATE_TTL/2;CHECK(!ip4configure(IP4_SET,&c));
  CHECK(udpsend(f.udp,"x",1,remote,53,1,0)==1);
  ticks+=UDP_STATE_TTL/2+1;
  injectudp(remote,addr,53,50001,"ok",2);ip4tick();CHECK(udprecv(f.udp,buf,sizeof buf,&a,&p,1)==2);
  ticks+=UDP_STATE_TTL;
  injectudp(remote,addr,53,50001,"bad",3);ip4tick();CHECK(!udpready(f.udp,0));
  udpclose(f.udp);
  puts("firewall defaults, rules, UDP tuple state, expiration, capacity and atomic replacement passed");
  puts("ipv4 trusted randomness, pre-seed rejection, spoofed frame rejection and ARP conflict tests passed");
  puts("kernel ipv4 arp icmp udp tcp active and passive open retransmission data fin reset traceroute and lease tests passed");return 0;
}
