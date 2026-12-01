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
  assert(!text && !o.flags && o.loglevel == BOOT_LOG_DEFAULT);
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
  before = o;
  const char *bad[] = {"boot quiet verbose", "ram smp=off smp=off", "live debug quiet",
    "boot loglevel=8", "boot loglevel=-1", "boot loglevel=", "boot loglevel=00",
    "boot ro ro", "boot data=noexec data=noexec", "boot smp=on", "boot single", "boot root=/dev/sd0", "boot mitigations=off"};
  for(unsigned i = 0; i < sizeof(bad)/sizeof(bad[0]); i++){
    assert(bootparse(bad[i], &o, &text) == -1);
    assert(!memcmp(&before, &o, sizeof(o)) && !text);
  }
  assert(bootparse("bootleg", &o, &text) == 0 && !memcmp(&before, &o, sizeof(o)));
  o.magic = 0; assert(!bootoptsvalid(&o));
  o = before; o.flags = 16; assert(!bootoptsvalid(&o));
  o = before; o.loglevel = 8; assert(!bootoptsvalid(&o));
  o = before; o.flags = BOOT_DEBUG; o.loglevel = 6; assert(!bootoptsvalid(&o));
  puts("boot options mode defaults levels conflicts and handoff validation tests passed");
  return 0;
}
