/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
static uchar inb(ushort);
static uint inl(ushort);
static void outb(ushort,uchar);
static void outw(ushort,ushort);
static void outl(ushort,uint);
#define P9_RE_TEST
#include "../drivers/net/re.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do{if(!(x)){puts("realtek driver test failed " #x);abort();}}while(0)
static uchar registers[256], pages[18][4096] __attribute__((aligned(4096)));
static uint config[64],phy[32];
static int allocs,registered,masters,fail_alloc=-1;
uint physlimit = 256U*1024*1024;
static uint readreg(uint r){return registers[r]|(uint)registers[r+1]<<8|(uint)registers[r+2]<<16|(uint)registers[r+3]<<24;}
static void write_reg(uint r,uint v){for(int i=0;i<4;i++)registers[r+i]=v>>(8*i);}
static uchar inb(ushort p){return registers[p-0x1000];}
static uint inl(ushort p){return readreg(p-0x1000);}
static void outb(ushort p,uchar v){uint r=p-0x1000;registers[r]=r==0x37&&v==0x10?0:v;}
static void outw(ushort p,ushort v){uint r=p-0x1000;registers[r]=v;registers[r+1]=v>>8;}
static void outl(ushort p,uint v){uint r=p-0x1000;
  if(r==0x60){uint index=(v>>16)&31;if(v&0x80000000U){phy[index]=v&65535;if(index==0)phy[0]&=~0x8000U;write_reg(r,0);}else write_reg(r,0x80000000U|phy[index]);}
  else if(r==0x40)write_reg(r,(readreg(r)&0x7cc00000U)|(v&0x033fffffU));
  else write_reg(r,v);
}
void cprintf(char *s,...){(void)s;}
void lapicdelay(uint n){(void)n;}
void initlock(struct spinlock *l,char *name){(void)l;(void)name;}
void acquire(struct spinlock *l){(void)l;}
void release(struct spinlock *l){(void)l;}
char *kalloc(void){if(allocs==fail_alloc)return 0;CHECK(allocs<18);return (char*)pages[allocs++];}
void kfree(char *p){(void)p;}
uint pciread(const struct pci_device *d,uint r){(void)d;return config[r/4];}
void pci_write16(const struct pci_device *d,uint r,ushort v){(void)d;uint shift=(r&2)*8;config[r/4]=(config[r/4]&~(0xffffU<<shift))|((uint)v<<shift);}
void pci_enable(const struct pci_device *d,ushort bits){if(bits&4){CHECK(allocs==18);masters++;}pci_write16(d,4,config[1]|bits);}
void *iomap(uint pa,uint size){(void)pa;(void)size;return 0;}
int netselected(void){return 0;}
void netregister(void){registered++;}
static void reset(void){memset(&re,0,sizeof re);memset(registers,0,sizeof registers);memset(config,0,sizeof config);memset(phy,0,sizeof phy);allocs=registered=masters=0;fail_alloc=-1;config[4]=0x1001;write_reg(0,0x12000002);write_reg(4,0x5634);write_reg(0x40,0x28000000);phy[2]=0x1c;phy[3]=0xc913;registers[0x6c]=2;}
int main(void){
  struct pci_device d={0,0x816810ec,0x020000};reset();refound(&d);
  CHECK(reonline()&&registered==1&&masters==1&&allocs==18);
  CHECK(readreg(0xe4)==V2P(re.rx)&&readreg(0x20)==V2P(re.tx));
  CHECK(registers[0x37]==0x0c&&registers[0x3c]==0&&phy[0]==0x1200);
  struct netinfo n;CHECK(reinfo(&n)==0&&n.link&&n.mac[0]==2&&n.mac[5]==0x56);
  char data[1514],frame[1514];memset(data,0x5a,sizeof data);
  for(int j=0;j<RINGS;j++){CHECK(resend(data,42)==42);CHECK((re.tx[j].status&0xffff)==60);CHECK(re.tbuf[j][41]==0x5a&&re.tbuf[j][42]==0&&re.tbuf[j][59]==0);}
  CHECK(resend(data,60)==-P9_EAGAIN);re.tx[0].status=0;CHECK(resend(data,1514)==1514);
  memmove(re.rbuf[0],data,1514);re.rx[0].status=RE_SOF|RE_EOF|1518;CHECK(rerecv(frame,sizeof frame)==1514&&frame[1513]==0x5a);
  re.rx[1].status=RE_SOF|RE_EOF|0x00200000|64;re.rx[2].status=RE_SOF|64;re.rx[3].status=RE_EOF|64;re.rx[4].status=RE_SOF|RE_EOF|64;
  CHECK(rerecv(frame,sizeof frame)==60&&re.info.drops==3&&re.rnext==5);
  CHECK(re.rx[0].status==re_rx_owned(0,RINGS,BUFSIZE));
  reset();write_reg(0x40,0x54000000);refound(&d);CHECK(!reonline()&&!masters&&!allocs);
  reset();phy[3]=0xc910;refound(&d);CHECK(!reonline()&&!masters);
  reset();fail_alloc=5;refound(&d);CHECK(!reonline()&&!masters&&!registered);
  puts("realtek simulated attach tx rx ring errors unsupported revision and allocation failure passed");return 0;
}
