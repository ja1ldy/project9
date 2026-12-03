/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "loader.h"
#include "boothw.h"

int
main(void)
{
  struct bootopts o, before;
  int text = -1;
  char line[] = "boot loglevel=0";

  assert(bootparse("boot", &o, &text) == BOOT_DISK+1 && bootoptsvalid(&o));
  assert(!text && !o.flags && o.loglevel == BOOT_LOG_DEFAULT && bootgm45requested(&o));
  assert(bootparse("live", &o, &text) == BOOT_LIVE+1 && !text && bootgm45requested(&o));
  assert(bootparse("ram", &o, &text) == BOOT_RAM+1 && !text && bootgm45requested(&o));
  assert(bootparse("boot fb=vesa", &o, &text) == BOOT_DISK+1 &&
         bootoptsvalid(&o) && !bootgm45requested(&o) && o.flags == BOOT_FB_VESA);
  assert(bootparse("ram fb=vesa", &o, &text) == BOOT_RAM+1 && !bootgm45requested(&o));
  assert(bootparse("  textram  smp=off debug  ", &o, &text) == BOOT_RAM+1);
  assert(text && bootoptsvalid(&o) && o.flags == (BOOT_NOSMP | BOOT_DEBUG));
  assert(bootparse("live quiet", &o, &text) == BOOT_LIVE+1 && !text && o.loglevel == 4);
  assert(bootparse("text verbose", &o, &text) == BOOT_DISK+1 && text && o.loglevel == 7);
  for(int i = 0; i <= 7; i++){
    line[sizeof(line)-2] = '0'+i;
    assert(bootparse(line, &o, &text) == BOOT_DISK+1 && o.loglevel == (unsigned)i);
  }
  assert(bootparse("boot ro data=noexec smp=off debug", &o, &text) == BOOT_DISK+1);
  assert(bootoptsvalid(&o) && o.flags == (BOOT_ROOT_RO | BOOT_DATA_NOEXEC | BOOT_NOSMP | BOOT_DEBUG));
  assert(bootparse("boot fb=native ro", &o, &text) == BOOT_DISK+1 &&
         bootoptsvalid(&o) && o.flags == (BOOT_FB_NATIVE | BOOT_ROOT_RO) && !text && !bootgm45requested(&o));
  assert(bootparse("ram fb=native", &o, &text) == BOOT_RAM+1 && o.flags == BOOT_FB_NATIVE);
  assert(bootparse("boot ro data=noexec smp=off debug", &o, &text) == BOOT_DISK+1);
  assert(bootparse("boot fb=gm45", &o, &text) == BOOT_DISK+1 && bootoptsvalid(&o) && o.flags == BOOT_FB_GM45);
  assert(bootparse("ram fb=gm45", &o, &text) == BOOT_RAM+1 && o.flags == BOOT_FB_GM45);
  assert(bootparse("boot ro data=noexec smp=off debug", &o, &text) == BOOT_DISK+1);
  before = o;
  const char *bad[] = {"boot quiet verbose", "ram smp=off smp=off", "live debug quiet",
    "boot loglevel=8", "boot loglevel=-1", "boot loglevel=", "boot loglevel=00",
    "boot fb=native fb=native", "boot fb=native fb=gm45", "boot fb=gm45 fb=gm45", "text fb=gm45", "text fb=native", "textram fb=native", "boot fb=wide", "boot fb=vesa fb=gm45", "boot fb=native fb=vesa", "boot fb=vesa fb=vesa", "textram fb=vesa", "boot ro ro", "boot data=noexec data=noexec", "boot smp=on", "boot single", "boot root=/dev/sd0", "boot mitigations=off"};
  for(unsigned i = 0; i < sizeof(bad)/sizeof(bad[0]); i++){
    assert(bootparse(bad[i], &o, &text) == -1);
    assert(!memcmp(&before, &o, sizeof(o)) && !text);
  }
  assert(bootparse("bootleg", &o, &text) == 0 && !memcmp(&before, &o, sizeof(o)));
  o.magic = 0; assert(!bootoptsvalid(&o));
  o = before; o.flags = 128; assert(!bootoptsvalid(&o));
  o = before; o.flags = BOOT_FB_NATIVE | BOOT_FB_VESA; assert(!bootoptsvalid(&o));
  o = before; o.flags = BOOT_FB_GM45 | BOOT_FB_VESA; assert(!bootoptsvalid(&o));
  o = before; o.loglevel = 8; assert(!bootoptsvalid(&o));
  o = before; o.flags = BOOT_DEBUG; o.loglevel = 6; assert(!bootoptsvalid(&o));
  puts("boot options mode defaults levels conflicts and handoff validation tests passed");
  return 0;
}
