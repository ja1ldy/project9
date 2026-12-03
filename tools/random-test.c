/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#define P9_RANDOM_TEST
#include "../kernel/random.c"
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do{if(!(x)){puts("random test failed: " #x);abort();}}while(0)
static int mock_tsc, mock_rdrand, mock_fail, hardware_calls;
static uint timestamp;
static void random_cpu_features(int *tsc,int *rdrand){*tsc=mock_tsc;*rdrand=mock_rdrand;}
static void random_timestamp(uint *lo,uint *hi){*lo=++timestamp;*hi=0;}
static int random_hardware_word(uint *word){hardware_calls++;*word=(uint)hardware_calls;return !mock_fail;}
void initlock(struct spinlock *l,char *name){l->locked=0;l->name=name;}
void cprintf(char *fmt,...){(void)fmt;}
void acquire(struct spinlock *l){CHECK(!l->locked);l->locked=1;}
void release(struct spinlock *l){CHECK(l->locked);l->locked=0;}
void selectnotify(void){}
static int op, length, badptr, ram;
static char userbuf[256];
static struct proc testproc;
struct proc *myproc(void){return &testproc;}
int argint(int n,int *p){if(n==0)*p=op;else if(n==2)*p=length;else return -1;return 0;}
int argptr(int n,char **p,int size){if(n!=1 || badptr || size>256)return -1;*p=userbuf;return 0;}
int argptrwrite(int n,char **p,int size){return argptr(n,p,size);}
int diskisram(void){return ram;}
int main(void)
{
  uchar k[32],out[64],a[256],b[256],old[32];
  uchar nonce[12]={0,0,0,9,0,0,0,0x4a,0,0,0,0};
  const uchar expected[64]={
    0x10,0xf1,0xe7,0xe4,0xd1,0x3b,0x59,0x15,0x50,0x0f,0xdd,0x1f,0xa3,0x20,0x71,0xc4,
    0xc7,0xd1,0xf4,0xc7,0x33,0xc0,0x68,0x03,0x04,0x22,0xaa,0x9a,0xc3,0xd4,0x6c,0x4e,
    0xd2,0x82,0x64,0x46,0x07,0x9f,0xaa,0x09,0x14,0xc2,0xd7,0x05,0xd9,0x8b,0x02,0xa2,
    0xb5,0x12,0x9c,0xd1,0xde,0x16,0x4e,0xb9,0xcb,0xd0,0x83,0xe8,0xa2,0x50,0x3c,0x4e};
  for(int i=0;i<32;i++)k[i]=i;
  block(k,1,nonce,out);CHECK(!memcmp(out,expected,64));
  mock_tsc=1;randominit();
  CHECK(rng.tsc && !rng.rdrand && !randomready());memset(a,0xa5,sizeof a);
  CHECK(randombytes(a,32)==-P9_EAGAIN && a[0]==0xa5);
  for(int i=0;i<1000;i++)randomevent(RANDOM_EVENT_IRQ,i);
  CHECK(timestamp==1000 && !randomready() && randombytes(a,32)==-P9_EAGAIN);
  CHECK(hardwareseed()==-P9_ENODEV && !hardware_calls);
  mock_rdrand=1;randominit();mock_fail=1;
  CHECK(rng.rdrand && !randomready() && !hardware_calls);
  CHECK(hardwareseed()==-P9_EIO && hardware_calls==16 && !randomready());
  mock_rdrand=0;randominit();
  CHECK(randombytes(a,257)==-P9_EINVAL && randombytes(a,-1)==-P9_EINVAL);
  op=RANDOM_GET;length=32;CHECK(sys_randomctl()==-P9_EAGAIN);
  badptr=1;CHECK(sys_randomctl()==-P9_EFAULT);badptr=0;
  op=RANDOM_SEED;testproc.uid=1;CHECK(sys_randomctl()==-P9_EPERM);
  testproc.uid=0;ram=1;CHECK(sys_randomctl()==-P9_EPERM);
  op=RANDOM_VOLATILE;length=0;CHECK(sys_randomctl()==1);
  testproc.uid=1;CHECK(sys_randomctl()==-P9_EPERM);
  op=RANDOM_FRESH_SEED;length=32;CHECK(sys_randomctl()==-P9_EPERM);
  testproc.uid=0;length=31;CHECK(sys_randomctl()==-P9_EINVAL);
  length=32;badptr=1;CHECK(sys_randomctl()==-P9_EINVAL);badptr=0;
  CHECK(!randomready());memmove(userbuf,k,32);
  CHECK(!sys_randomctl() && randomready());
  CHECK(!randombytes(a,32));
  ram=0;op=RANDOM_VOLATILE;length=0;CHECK(sys_randomctl()==0);
  memset(&rng,0,sizeof rng);randominit();
  op=RANDOM_SEED;length=31;CHECK(sys_randomctl()==-P9_EINVAL);length=32;
  memmove(userbuf,k,32);CHECK(!sys_randomctl() && randomready());
  memmove(old,rng.key,32);
  CHECK(!randombytes(a,256) && memcmp(old,rng.key,32));
  CHECK(!randombytes(b,256) && memcmp(a,b,256));
  memmove(old,rng.key,32);randomevent(RANDOM_EVENT_NET,64);
  CHECK(!randombytes(b,1) && memcmp(old,rng.key,32));
  CHECK(!rng.dirty && !rng.lock.locked);
  CHECK(hardwareseed()==-P9_ENODEV);
  mock_rdrand=1;randominit();mock_fail=0;hardware_calls=0;
  ram=1;op=RANDOM_HARDWARE;length=0;
  testproc.uid=1;CHECK(sys_randomctl()==-P9_EPERM && !hardware_calls);
  testproc.uid=0;CHECK(!sys_randomctl() && hardware_calls==8 && randomready());
  puts("chacha20 rfc vector and random generator readiness and rekey tests passed");
  return 0;
}
