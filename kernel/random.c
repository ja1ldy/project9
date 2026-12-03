/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "spinlock.h"
#include "mmu.h"
#include "param.h"
#include "proc.h"
#ifndef P9_RANDOM_TEST
#include "cpufeatures.h"
#endif
#include "p9abi.h"
#include "disk.h"
#include "sha256.h"
#define P9_RANDOM_KERNEL
#include "random.h"

static struct {
  struct spinlock lock;
  uchar key[32], pool[32];
  uint events, dirty;
  int ready, tsc, rdrand;
} rng;

static void wipe(void *p, uint n)
{
  volatile uchar *q=p;
  while(n--) *q++=0;
}

static uint load32(const uchar *p)
{
  return (uint)p[0]|(uint)p[1]<<8|(uint)p[2]<<16|(uint)p[3]<<24;
}
static void store32(uchar *p, uint v)
{
  for(uint i=0;i<4;i++) p[i]=v>>(8*i);
}
static uint rot(uint x, uint n) { return (x<<n)|(x>>(32-n)); }
#define QR(a,b,c,d) do { \
  a+=b; d=rot(d^a,16); c+=d; b=rot(b^c,12); \
  a+=b; d=rot(d^a,8); c+=d; b=rot(b^c,7); \
} while(0)

// chacha20 block as specified in rfc8439
static void block(const uchar key[32], uint count, const uchar nonce[12], uchar out[64])
{
  uint s[16]={0x61707865,0x3320646e,0x79622d32,0x6b206574}, x[16];
  for(int i=0;i<8;i++) s[4+i]=load32(key+4*i);
  s[12]=count;
  for(int i=0;i<3;i++) s[13+i]=load32(nonce+4*i);
  memmove(x,s,sizeof x);
  for(int i=0;i<10;i++){
    QR(x[0],x[4],x[8],x[12]); QR(x[1],x[5],x[9],x[13]);
    QR(x[2],x[6],x[10],x[14]); QR(x[3],x[7],x[11],x[15]);
    QR(x[0],x[5],x[10],x[15]); QR(x[1],x[6],x[11],x[12]);
    QR(x[2],x[7],x[8],x[13]); QR(x[3],x[4],x[9],x[14]);
  }
  for(int i=0;i<16;i++) store32(out+4*i,x[i]+s[i]);
  wipe(x,sizeof x); wipe(s,sizeof s);
}
#undef QR

static void hashmix(uchar out[32], uchar domain, const void *a, uint an,
                    const void *b, uint bn)
{
  SHA256_CTX c;
  uchar digest[32];
  sha256_init(&c); sha256_update(&c,&domain,1);
  sha256_update(&c,a,an); sha256_update(&c,b,bn);
  sha256_final(&c,digest); memmove(out,digest,32);
  wipe(digest,sizeof digest); wipe(&c,sizeof c);
}

#ifndef P9_RANDOM_TEST
static void random_cpu_features(int *tsc, int *rdrand)
{
  uint f[4];
  *tsc=0; *rdrand=0;
  if(x86_has_cpuid()){
    x86_cpuid(0,0,f);
    if(f[0]>=1){
      x86_cpuid(1,0,f); *tsc=!!(f[3]&(1U<<4));
      *rdrand=!!(f[2]&(1U<<30));
    }
  }
}

static void random_timestamp(uint *lo, uint *hi)
{
  asm volatile("rdtsc":"=a"(*lo),"=d"(*hi));
}

static int random_hardware_word(uint *word)
{
  uchar ok;
  asm volatile("rdrand %0; setc %1":"=r"(*word),"=qm"(ok)::"cc");
  return ok;
}
#else
static void random_cpu_features(int *, int *);
static void random_timestamp(uint *, uint *);
static int random_hardware_word(uint *);
#endif

void randominit(void)
{
  initlock(&rng.lock,"random");
  random_cpu_features(&rng.tsc,&rng.rdrand);
  cprintf("random: chacha20 awaiting trusted seed; rdrand %s (opt in only)\n",rng.rdrand?"available":"unavailable");
}

// timing samples are mixed but never credited as trusted entropy
void randomevent(uint source,uint detail)
{
  uint e[5]={source,detail,0,0,0};
  if(rng.tsc) random_timestamp(&e[2],&e[3]);
  acquire(&rng.lock);
  e[4]=++rng.events;
  hashmix(rng.pool,1,rng.pool,32,e,sizeof e);
  rng.dirty=1;
  release(&rng.lock);
}

void randomseedtrusted(const uchar input[32])
{
  acquire(&rng.lock);
  hashmix(rng.pool,2,rng.pool,32,input,32);
  hashmix(rng.key,3,rng.key,32,rng.pool,32);
  hashmix(rng.pool,4,rng.pool,32,rng.key,32);
  rng.dirty=0; rng.ready=1;
  release(&rng.lock);
  selectnotify();
}

int randomready(void)
{
  int r;
  acquire(&rng.lock); r=rng.ready; release(&rng.lock);
  return r;
}

int randombytes(void *dst,int n)
{
  uchar out[64], nonce[12]={0};
  uchar *p=dst;
  if(n<0 || n>RANDOM_MAX) return -P9_EINVAL;
  if(!n)return 0;
  acquire(&rng.lock);
  if(!rng.ready){ release(&rng.lock); return -P9_EAGAIN; }
  if(rng.dirty){
    hashmix(rng.key,5,rng.key,32,rng.pool,32);
    hashmix(rng.pool,6,rng.pool,32,rng.key,32);
    rng.dirty=0;
  }
  // replace the key before releasing any output
  while(n){
    int count=n>32?32:n;
    block(rng.key,0,nonce,out);
    memmove(rng.key,out,32); memmove(p,out+32,count);
    p+=count; n-=count;
  }
  wipe(out,sizeof out);
  release(&rng.lock);
  return 0;
}

static int hardwareseed(void)
{
  uint words[8];
  if(!rng.rdrand) return -P9_ENODEV;
  for(int i=0;i<8;i++){
    uchar ok=0;
    for(int j=0;j<16 && !ok;j++)
      ok=random_hardware_word(&words[i]);
    if(!ok){ wipe(words,sizeof words); return -P9_EIO; }
  }
  randomseedtrusted((uchar*)words); wipe(words,sizeof words);
  return 0;
}

int sys_randomctl(void)
{
  int op,n;
  char *p;
  uchar input[32];
  if(argint(0,&op)<0 || argint(2,&n)<0) return -P9_EINVAL;
  if(op==RANDOM_STATUS) return randomready();
  if(op==RANDOM_GET){
    if(n<0 || n>RANDOM_MAX) return -P9_EINVAL;
    if(!n) return 0;
    if(argptrwrite(1,&p,n)<0) return -P9_EFAULT;
    return randombytes(p,n);
  }
  if(myproc()->uid) return -P9_EPERM;
  if(op==RANDOM_VOLATILE) return diskisram()!=0;
  // never accept a persistent seed from a copied ram root
  if(op==RANDOM_SEED && diskisram()) return -P9_EPERM;
  if(op==RANDOM_HARDWARE) return hardwareseed();
  if((op!=RANDOM_SEED && op!=RANDOM_FRESH_SEED) || n!=32 ||
     argptr(1,&p,n)<0) return -P9_EINVAL;
  memmove(input,p,32); randomseedtrusted(input); wipe(input,sizeof input);
  return 0;
}
