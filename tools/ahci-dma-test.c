/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../drivers/block/ahci.c"
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)) { puts("ahci dma test failed at " #x); abort(); } } while(0)
static struct dma area;
int main(void)
{
  struct port p={.dma=&area,.lba48=1};
  for(uint i=0;i<DMA_ENTRIES;i++) p.data[i]=P2V(0x1000000+i*8192);
  for(uint n=0;n<=AHCI_BATCH;n++){
    uint entries=(n+DMA_SECTORS-1)/DMA_SECTORS, bytes=0;
    prepare(&p,n?0x35:0xea,0x23456789,n,!!n);
    CHECK(area.headers[0]==(5U|(n?0x40U:0)|(entries<<16)));
    CHECK(area.command[2]==(n?0x35:0xea));
    if(n) CHECK(area.command[4]==0x89 && area.command[8]==0x23 && area.command[12]==n);
    for(uint i=0;i<entries;i++){
      CHECK(area.prdt[i][0]==0x1000000+i*8192 && !area.prdt[i][1] && !area.prdt[i][2]);
      CHECK(area.prdt[i][3]<4096);
      bytes+=area.prdt[i][3]+1;
    }
    CHECK(bytes==n*512);
  }
  p.lba48=0;
  prepare(&p,0xc8,0x0abcdef0,128,0);
  CHECK(area.command[7]==0x4a && !area.command[8] && area.command[12]==128);
  puts("ahci dma command and scatter gather bounds tests passed");
  return 0;
}
