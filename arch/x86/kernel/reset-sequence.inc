/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

static void
resetwait(void)
{
  for(int i = 0; i < 10; i++)
    lapicdelay(10000);
}

static void
resetsequence(void)
{
  /* prefer the legacy reset line over firmware and chipset fallbacks */
  for(int attempt = 0; attempt < 3; attempt++){
    int i;
    for(i = 0; i < 100 && (inb(0x64) & 2); i++)
      lapicdelay(1000);
    if(i == 100){
      cprintf("reboot: keyboard controller busy\n");
      break;
    }
    if(!attempt)
      cprintf("reboot: keyboard controller reset\n");
    outb(0x64, 0xfe);
    resetwait();
  }
  if(acpireset())
    resetwait();
  cprintf("reboot: chipset reset\n");
  outb(0xcf9, 0x02);
  lapicdelay(1000);
  outb(0xcf9, 0x06);
  resetwait();
}
