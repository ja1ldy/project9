/*	$OpenBSD: re.c,v 1.224 2026/08/05 08:05:43 bluhm Exp $	*/
/*	$FreeBSD: if_re.c,v 1.31 2004/09/04 07:54:05 ru Exp $	*/
/*
 * Copyright (c) 1997, 1998-2003
 *	Bill Paul <wpaul@windriver.com>.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *	This product includes software developed by Bill Paul.
 * 4. Neither the name of the author nor the names of any co-contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY Bill Paul AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL Bill Paul OR THE VOICES IN HIS HEAD
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
 * THE POSSIBILITY OF SUCH DAMAGE.
 */

/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "mmu.h"
#include "spinlock.h"
#include "pci.h"
#include "p9abi.h"
#include "netdev.h"
#ifndef P9_RE_TEST
#include "x86.h"
#endif
#include "re_ring.h"

#define RINGS 16
#define BUFSIZE 2048
static struct {
  volatile uchar *mmio;
  ushort io;
  volatile struct re_desc *rx,*tx;
  char *rbuf[RINGS], *tbuf[RINGS];
  uint rnext,tnext,chain;
  struct spinlock lock;
  struct netinfo info;
  int online;
} re;
static uint rd4(uint r){return re.io?inl(re.io+r):*(volatile uint*)(re.mmio+r);}
static uchar rd1(uint r){return re.io?inb(re.io+r):re.mmio[r];}
static void wr4(uint r,uint v){if(re.io)outl(re.io+r,v);else *(volatile uint*)(re.mmio+r)=v;}
static void wr2(uint r,ushort v){if(re.io)outw(re.io+r,v);else *(volatile ushort*)(re.mmio+r)=v;}
static void wr1(uint r,uchar v){if(re.io)outb(re.io+r,v);else re.mmio[r]=v;}
static int phywrite(uint r,uint v){
  wr4(0x60,0x80000000U|(r<<16)|(v&65535));
  for(int i=0;i<2000;i++){if(!(rd4(0x60)&0x80000000U)){lapicdelay(20);return 0;}lapicdelay(25);}
  return -1;
}
static int phyread(uint r){
  wr4(0x60,r<<16);
  for(int i=0;i<2000;i++){uint v=rd4(0x60);if(v&0x80000000U){lapicdelay(20);return v&65535;}lapicdelay(25);}
  return -1;
}
static int phyinit(uint rev){
  if(rev==0x28000000 || rev==0x2c000000)wr1(0x6f,rd1(0x6f)|0x80);
  if(phywrite(31,0)<0 || phywrite(14,0)<0 || phywrite(0,0x8000)<0)return -1;
  int v=-1;
  for(int i=0;i<1000;i++){v=phyread(0);if(v<0)return -1;if(!(v&0x8000))break;lapicdelay(1000);}
  if(v<0 || (v&0x8000))return -1;
  int id1=phyread(2),id2=phyread(3);
  if(id1<=0 || id1==65535 || id2<0 || id2==65535)return -1;
  cprintf("re0: phy id 0x%x 0x%x\n",id1,id2);
  // older phy revisions require dsp programming not yet ported
  if((id2&15)<2)return -1;
  return phywrite(4,0x01e1)<0 || phywrite(9,0x0300)<0 || phywrite(0,0x1200)<0?-1:0;
}
// disable interrupt delivery and pcie link power saving for the polled driver
static int pci_prepare(const struct pci_device *d){
  uint caps=pciread(d,4);
  if(!(caps&(1U<<20)))return 0;
  uint pos=pciread(d,0x34)&0xfc;
  for(int i=0;i<48 && pos>=0x40 && pos<=0xfc;i++){
    uint v=pciread(d,pos),id=v&255,next=(v>>8)&0xfc;
    if(id==1 && pos<=0xf8){uint pm=pciread(d,pos+4);pci_write16(d,pos+4,(pm&0x7ffc));lapicdelay(10000);}
    if(id==5)pci_write16(d,pos+2,(v>>16)&~1U);
    if(id==0x11)pci_write16(d,pos+2,(v>>16)&~0x8000U);
    if(id==0x10 && pos<=0xec)pci_write16(d,pos+0x10,pciread(d,pos+0x10)&~0x103U);
    if(next==pos)break;
    pos=next;
  }
  return 0;
}
int reonline(void){return re.online;}
int reinfo(struct netinfo *n){if(!re.online)return -P9_ENODEV;acquire(&re.lock);re.info.link=!!(rd1(0x6c)&2);*n=re.info;release(&re.lock);return 0;}
int reready(int write){if(!re.online)return 0;acquire(&re.lock);int v=write?!(re.tx[re.tnext].status&RE_OWN):!(re.rx[re.rnext].status&RE_OWN);release(&re.lock);return v;}
int rerecv(char *buf,int n){
  if(!re.online)return -P9_ENODEV;
  if(n<NET_MAX_FRAME)return -P9_EINVAL;
  acquire(&re.lock);
  int result=-P9_EAGAIN;
  for(int i=0;i<RINGS;i++){
    uint j=re.rnext,s=re.rx[j].status;
    if(s&RE_OWN)break;
    __sync_synchronize();
    int len=re_rx_length(s,re.chain);
    if(len>=0){memmove(buf,re.rbuf[j],len);re.info.rx++;result=len;}else re.info.drops++;
    re.chain=!(s&RE_EOF);
    re.rx[j].vlan=0;
    __sync_synchronize();
    re.rx[j].status=re_rx_owned(j,RINGS,BUFSIZE);
    re.rnext=(j+1)%RINGS;
    if(result>=0)break;
  }
  wr2(0x3e,0xffff);
  release(&re.lock);return result;
}
int resend(const char *buf,int n){
  if(!re.online)return -P9_ENODEV;
  if(n<NET_MIN_FRAME || n>NET_MAX_FRAME)return -P9_EINVAL;
  acquire(&re.lock);
  uint j=re.tnext;
  if(re.tx[j].status&RE_OWN){wr1(0x38,0x40);release(&re.lock);return -P9_EAGAIN;}
  __sync_synchronize();
  memmove(re.tbuf[j],buf,n);
  if(n<60)memset(re.tbuf[j]+n,0,60-n);
  re.tx[j].vlan=0;
  __sync_synchronize();
  re.tx[j].status=re_tx_owned(j,RINGS,n);
  __sync_synchronize();
  re.tnext=(j+1)%RINGS;
  wr1(0x38,0x40);re.info.tx++;
  release(&re.lock);return n;
}
void refound(const struct pci_device *d){
  if(re.online || netselected())return;
  if(d->id!=0x816810ec)return;
  pci_prepare(d);
  uint b=pciread(d,0x10);
  // use the port bar when assigned by firmware
  if((b&3)==1 && (b&~3U)>=0x100 && (b&~3U)<=0xff00){re.io=b&~3U;pci_enable(d,1);}
  else {
    b=pciread(d,0x18);
    if(!b || b==~0U || (b&1) || (b&6)==2 || ((b&6)==4 && pciread(d,0x1c)) || (b&~15U)<MMIO_MIN(physlimit))return;
    re.mmio=iomap(b&~15U,0x1000);if(!re.mmio)return;pci_enable(d,2);
  }
  uint rev=rd4(0x40)&0x7cc00000U;
  cprintf("re0: realtek 0x%x mac revision 0x%x\n",d->id>>16,rev);
  // limit attachment to the older revisions with known register layout
  switch(rev){case 0x30000000:case 0x38000000:case 0x38400000:case 0x3c000000:case 0x3c400000:case 0x3c800000:case 0x28000000:case 0x2c000000:break;default:cprintf("re0: unsupported mac revision\n");return;}
  pci_write16(d,4,(pciread(d,4)&0xffffU&~4U)|0x400);
  wr2(0x3c,0);wr1(0x37,0x10);
  for(int i=0;i<1000 && (rd1(0x37)&0x10);i++)lapicdelay(100);
  if(rd1(0x37)&0x10){cprintf("re0: reset timed out\n");return;}
  wr2(0x3c,0);wr2(0x3e,0xffff);
  wr1(0x50,0xc0);wr1(0x53,rd1(0x53)&~0x20U);wr1(0x50,0);
  uint a=rd4(0),z=rd4(4);uint any=0;
  for(int i=0;i<4;i++)re.info.mac[i]=a>>(8*i);
  re.info.mac[4]=z;re.info.mac[5]=z>>8;
  for(int i=0;i<6;i++)any|=re.info.mac[i];
  if(!any || (re.info.mac[0]&1)){cprintf("re0: invalid station address\n");return;}
  if(phyinit(rev)<0){cprintf("re0: phy initialization failed or unsupported revision\n");return;}
  re.rx=(void*)kalloc();re.tx=(void*)kalloc();
  if(!re.rx || !re.tx)goto fail;
  memset((void*)re.rx,0,PGSIZE);memset((void*)re.tx,0,PGSIZE);
  for(int i=0;i<RINGS;i+=2){
    re.rbuf[i]=kalloc();re.tbuf[i]=kalloc();if(!re.rbuf[i] || !re.tbuf[i])goto fail;
    re.rbuf[i+1]=re.rbuf[i]+BUFSIZE;re.tbuf[i+1]=re.tbuf[i]+BUFSIZE;
  }
  for(int i=0;i<RINGS;i++){
    re.rx[i].lo=V2P(re.rbuf[i]);re.tx[i].lo=V2P(re.tbuf[i]);
    re.rx[i].status=re_rx_owned(i,RINGS,BUFSIZE);re.tx[i].status=i==RINGS-1?RE_EOR:0;
  }
  initlock(&re.lock,"re");
  wr2(0xe0,0x89); // cplus mode without checksum offload
  wr1(0x50,0xc0);wr4(4,z&65535);wr4(0,a);wr1(0x50,0);
  wr4(0xe8,0);wr4(0xe4,V2P(re.rx));wr4(0x24,0);wr4(0x20,V2P(re.tx));
  wr4(0x40,0x03000700);wr4(0x44,0x0000ff00);wr1(0xec,16);wr2(0xda,BUFSIZE);
  wr4(8,0);wr4(12,0);wr4(0x4c,0);
  __sync_synchronize();pci_enable(d,4);
  wr1(0x37,0x0c);wr4(0x44,0x0000ff0a);
  wr1(0x52,rd1(0x52)|0x20);
  re.info.device=d->id>>16;re.online=1;netregister();
  cprintf("re0: realtek ethernet link %s\n",rd1(0x6c)&2?"up":"down");return;
fail:
  for(int i=0;i<RINGS;i+=2){if(re.rbuf[i])kfree(re.rbuf[i]);if(re.tbuf[i])kfree(re.tbuf[i]);re.rbuf[i]=re.tbuf[i]=0;}
  if(re.rx)kfree((char*)re.rx);
  if(re.tx)kfree((char*)re.tx);
  re.rx=re.tx=0;
  cprintf("re0: cannot allocate dma rings\n");
}
