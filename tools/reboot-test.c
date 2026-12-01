/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "mmu.h"
#include "param.h"
#include "proc.h"
#include "reboot.h"
#include "p9abi.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
extern void _Exit(int) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("reboot test failed at " #x);abort();} } while(0)

static struct proc proc;
static int mode, badarg, syncerror, syncs, expected;
static int busy, acpi, reads, attempts, stages, delays;
static uint elapsed, last_reset;

struct proc *myproc(void){return &proc;}
int argint(int i, int *n){CHECK(i==0);*n=mode;return badarg?-1:0;}
int fsfreeze(void){syncs++;return syncerror;}
void cprintf(char *fmt, ...){CHECK(fmt!=0);}
void pcreset(void){CHECK(expected==RB_REBOOT&&syncs==1&&!syncerror);_Exit(0);}
void pcpoweroff(void){CHECK(expected==RB_POWEROFF&&syncs==1&&!syncerror);_Exit(0);}

static uchar
inb(ushort port)
{
  CHECK(port==0x64);
  reads++;
  return busy ? 2 : 0;
}

static void
outb(ushort port, uchar value)
{
  if(port==0x64){
    CHECK(value==0xfe&&!busy&&!stages);
    CHECK(!attempts||elapsed-last_reset>=100000);
    attempts++;
  } else {
    CHECK(port==0xcf9);
    CHECK((stages==1&&value==0x02)||(stages==2&&value==0x06));
    CHECK(elapsed-last_reset >= (stages==1 ? (attempts||acpi?100000U:0U) : 1000U));
    stages++;
  }
  last_reset=elapsed;
}

void
lapicdelay(uint us)
{
  CHECK(us==1000||us==10000);
  delays++;
  elapsed+=us;
}

int
acpireset(void)
{
  CHECK(!stages&&(!attempts||elapsed-last_reset>=100000));
  stages=1;
  if(acpi)
    last_reset=elapsed;
  return acpi;
}

#include "../arch/x86/kernel/reset-sequence.inc"
extern int sys_reboot(void);

int
main(int argc, char **argv)
{
  if(argc==2){
    expected=mode=argv[1][0]=='r'?RB_REBOOT:RB_POWEROFF;
    sys_reboot();
    abort();
  }
  proc.uid=1000;
  CHECK(sys_reboot()==-P9_EPERM&&!syncs);
  proc.uid=0;mode=9;
  CHECK(sys_reboot()==-P9_EINVAL&&!syncs);
  mode=RB_REBOOT;badarg=1;
  CHECK(sys_reboot()==-P9_EINVAL&&!syncs);
  badarg=0;syncerror=-P9_EIO;
  CHECK(sys_reboot()==-P9_EIO&&syncs==1);
  mode=RB_POWEROFF;syncerror=-P9_EBUSY;
  CHECK(sys_reboot()==-P9_EBUSY&&syncs==2);
  for(busy=0;busy<2;busy++)
    for(acpi=0;acpi<2;acpi++){
      reads=attempts=stages=delays=elapsed=last_reset=0;
      resetsequence();
      CHECK(attempts==(busy?0:3)&&reads==(busy?100:3)&&stages==3);
      CHECK(elapsed-last_reset>=100000&&delays<=151);
    }
  puts("reboot mode permission synchronization and bounded reset fallback tests passed");
  return 0;
}
