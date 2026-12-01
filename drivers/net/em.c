/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "mmu.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "pci.h"
#include "p9abi.h"
#include "netdev.h"

#define NRING 64
#define BUFSIZE 2048
#define CTRL 0x0000
#define STATUS 0x0008
#define ICR 0x00c0
#define IMC 0x00d8
#define RCTL 0x0100
#define TCTL 0x0400
#define TIPG 0x0410
#define RDBAL 0x2800
#define RDBAH 0x2804
#define RDLEN 0x2808
#define RDH 0x2810
#define RDT 0x2818
#define TDBAL 0x3800
#define TDBAH 0x3804
#define TDLEN 0x3808
#define TDH 0x3810
#define TDT 0x3818
#define RAL 0x5400
#define RAH 0x5404
#define DD 1
#define EOP 2

struct rxdesc { uint lo, hi; ushort length, checksum; uchar status, errors; ushort special; };
struct txdesc { uint lo, hi; ushort length; uchar cso, cmd, status, css; ushort special; };
_Static_assert(sizeof(struct rxdesc)==16 && sizeof(struct txdesc)==16, "em descriptor size");
static struct {
  volatile uint *reg;
  volatile struct rxdesc *rx;
  volatile struct txdesc *tx;
  char *rbuf[NRING], *tbuf[NRING];
  uint rnext, tnext, dropped_chain;
  struct spinlock lock;
  struct netinfo info;
  int online;
} em;

static uint rd(uint r) { return em.reg[r/4]; }
static void wr(uint r, uint v) { em.reg[r/4]=v; }
static int validmac(const uchar *m)
{
  uint any=0;
  for(int i=0;i<6;i++) any |= m[i];
  return any && !(m[0]&1);
}

int netselected(void) { return em.online || reonline(); }
static int available(int minor) { return (minor==0 && em.online) || (minor==1 && reonline()); }
static int ready(struct inode *ip, int writing)
{
  int r=0;
  if(!available(ip->minor)) return 0;
  if(ip->minor==1)return reready(writing);
  acquire(&em.lock);
  r=writing ? ((em.tnext+1)%NRING != rd(TDH) && !!(em.tx[em.tnext].status&DD)) : !!(em.rx[em.rnext].status&DD);
  release(&em.lock);
  return r;
}

int emrecv(char *buf, int n)
{
  if(!em.online) return rerecv(buf,n);
  if(n<NET_MAX_FRAME) return -P9_EINVAL;
  acquire(&em.lock);
  int result=-P9_EAGAIN;
  for(int i=0;i<NRING;i++){
    uint j=em.rnext;
    volatile struct rxdesc *d=&em.rx[j];
    uchar status=d->status;
    if(!(status&DD)) break;
    __sync_synchronize();
    uint len=d->length;
    if(!em.dropped_chain && (status&EOP) && !d->errors && len>=NET_MIN_FRAME && len<=NET_MAX_FRAME){
      memmove(buf,em.rbuf[j],len);
      em.info.rx++;
      result=len;
    } else em.info.drops++;
    em.dropped_chain=!(status&EOP);
    d->status=0;
    __sync_synchronize();
    wr(RDT,j);
    em.rnext=(j+1)%NRING;
    if(result>=0) break;
  }
  release(&em.lock);
  return result;
}

int emsend(const char *buf, int n)
{
  if(!em.online) return resend(buf,n);
  if(n<NET_MIN_FRAME || n>NET_MAX_FRAME) return -P9_EINVAL;
  acquire(&em.lock);
  uint j=em.tnext;
  volatile struct txdesc *d=&em.tx[j];
  if((j+1)%NRING == rd(TDH) || !(d->status&DD)){
    release(&em.lock);
    return -P9_EAGAIN;
  }
  __sync_synchronize();
  memmove(em.tbuf[j],buf,n);
  d->length=n;
  d->cmd=0x0b;
  d->status=0;
  __sync_synchronize();
  em.tnext=(j+1)%NRING;
  wr(TDT,em.tnext);
  em.info.tx++;
  release(&em.lock);
  return n;
}

static int receive(struct inode *ip, char *buf, int n, uint off, int nonblock)
{
  (void)off; (void)nonblock;
  if(!available(ip->minor)) return -P9_ENODEV;
  return ip4rawrecv(buf,n);
}

static int transmit(struct inode *ip, char *buf, int n, int nonblock)
{
  (void)nonblock;
  if(!available(ip->minor)) return -P9_ENODEV;
  return ip4rawsend(buf,n);
}

int eminfo(struct netinfo *info)
{
  if(!em.online) return reinfo(info);
  acquire(&em.lock);
  em.info.link=!!(rd(STATUS)&2);
  *info=em.info;
  release(&em.lock);
  return 0;
}

int netminorinfo(int minor,struct netinfo *info){if(!available(minor))return -P9_ENODEV;return eminfo(info);}
void netregister(void){
  devsw[DEV_NET].available=available;
  devsw[DEV_NET].ready=ready;
  devsw[DEV_NET].read=receive;
  devsw[DEV_NET].write=transmit;
}
void emfound(const struct pci_device *dev)
{
  uint bar, a, b;
  if(netselected()) return;
  bar=pciread(dev,0x10);
  if(!bar || bar==~0U || (bar&7) || (bar&~15U)<MMIO_MIN(physlimit)) return;
  em.reg=iomap(bar&~15U,0x6000);
  if(!em.reg) return;
  pci_write16(dev,4,(pciread(dev,4)&0xffffU&~4U)|2U);
  wr(IMC,~0U);
  wr(CTRL,rd(CTRL)|(1U<<26));
  for(int i=0;i<100;i++){
    if(!(rd(CTRL)&(1U<<26))) break;
    lapicdelay(1000);
  }
  if(rd(CTRL)&(1U<<26)){
    cprintf("em: reset timed out\n");
    return;
  }
  lapicdelay(10000);
  wr(IMC,~0U);
  (void)rd(ICR);
  wr(RCTL,0);
  wr(TCTL,0);
  a=rd(RAL); b=rd(RAH);
  for(int i=0;i<4;i++) em.info.mac[i]=a>>(8*i);
  em.info.mac[4]=b; em.info.mac[5]=b>>8;
  if(!validmac(em.info.mac)){
    cprintf("em: no valid station address\n");
    return;
  }
  em.rx=(void*)kalloc(); em.tx=(void*)kalloc();
  if(!em.rx || !em.tx) goto fail;
  memset((void*)em.rx,0,PGSIZE); memset((void*)em.tx,0,PGSIZE);
  for(int i=0;i<NRING;i+=2){
    em.rbuf[i]=kalloc(); em.tbuf[i]=kalloc();
    if(!em.rbuf[i] || !em.tbuf[i]) goto fail;
    em.rbuf[i+1]=em.rbuf[i]+BUFSIZE; em.tbuf[i+1]=em.tbuf[i]+BUFSIZE;
  }
  for(int i=0;i<NRING;i++){
    em.rx[i].lo=V2P(em.rbuf[i]);
    em.tx[i].lo=V2P(em.tbuf[i]);
    em.tx[i].status=DD;
  }
  initlock(&em.lock,"em");
  wr(RDBAL,V2P(em.rx)); wr(RDBAH,0); wr(RDLEN,NRING*16);
  wr(RDH,0); wr(RDT,NRING-1);
  wr(TDBAL,V2P(em.tx)); wr(TDBAH,0); wr(TDLEN,NRING*16);
  wr(TDH,0); wr(TDT,0);
  wr(RAL,a); wr(RAH,(b&0xffff)|(1U<<31));
  for(int i=0;i<128;i++) wr(0x5200+4*i,0);
  wr(CTRL,rd(CTRL)|(1U<<6));
  wr(TIPG,10|(8U<<10)|(6U<<20));
  __sync_synchronize();
  pci_enable(dev,6);
  wr(TCTL,2|8|(16U<<4)|(64U<<12));
  wr(RCTL,2|(1U<<15)|(1U<<26));
  em.info.device=dev->id>>16;
  em.online=1;
  netregister();
  cprintf("em0: intel 0x%x raw ethernet link %s\n",em.info.device,rd(STATUS)&2?"up":"down");
  return;
fail:
  for(int i=0;i<NRING;i+=2){
    if(em.rbuf[i]) kfree(em.rbuf[i]);
    if(em.tbuf[i]) kfree(em.tbuf[i]);
    em.rbuf[i]=em.tbuf[i]=0;
  }
  if(em.rx) kfree((char*)em.rx);
  if(em.tx) kfree((char*)em.tx);
  em.rx=0; em.tx=0;
  cprintf("em: cannot allocate dma rings\n");
}
