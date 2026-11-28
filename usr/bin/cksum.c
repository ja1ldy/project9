/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "user.h"
#include "fcntl.h"

static uint table[256];
static uchar buf[8192];

static void
number(unsigned long long n)
{
  char digits[24];
  int i=sizeof digits;
  do {
    unsigned long long q=0;
    uint r=0;
    for(int bit=63;bit>=0;bit--){
      r=(r<<1)|((n>>bit)&1);
      if(r>=10){ r-=10; q|=1ULL<<bit; }
    }
    digits[--i]='0'+r;
    n=q;
  } while(n);
  write(1,digits+i,sizeof digits-i);
}

static int
checksum(int fd,const char *name)
{
  unsigned long long bytes=0;
  uint crc=0;
  int n;
  while((n=read(fd,buf,sizeof buf))>0){
    bytes+=n;
    for(int i=0;i<n;i++) crc=(crc<<8)^table[((crc>>24)^buf[i])&255];
  }
  if(n<0){ printf(2,"cksum: %s: read failed\n",name?name:"stdin"); return 1; }
  for(unsigned long long k=bytes;k;k>>=8) crc=(crc<<8)^table[((crc>>24)^k)&255];
  printf(1,"%u ",~crc);
  number(bytes);
  if(name) printf(1," %s",name);
  printf(1,"\n");
  return 0;
}

int
main(int argc,char **argv)
{
  int i=1,bad=0;
  for(uint k=0;k<256;k++){
    uint crc=k<<24;
    for(int bit=0;bit<8;bit++) crc=(crc<<1)^((crc&0x80000000U)?0x04c11db7U:0);
    table[k]=crc;
  }
  if(i<argc && !strcmp(argv[i],"--")) i++;
  if(i==argc) return checksum(0,0);
  for(;i<argc;i++){
    if(!strcmp(argv[i],"-")){ bad|=checksum(0,argv[i]); continue; }
    int fd=open(argv[i],O_RDONLY);
    if(fd<0){ printf(2,"cksum: %s: cannot open\n",argv[i]); bad=1; continue; }
    bad|=checksum(fd,argv[i]);
    close(fd);
  }
  return bad;
}
