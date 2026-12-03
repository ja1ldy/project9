/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "loader.h"
#include "boothw.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("boot video check failed: " #x); abort(); } } while(0)

struct bios_regs __v86;
int boot_text_mode;
static struct boothw hw;
static uchar buffer[768];
static uint scenario, selected, attempts, text_calls, messages, queries;

void *
physical(uint address)
{
  if(address == BOOTHW_ADDR)
    return &hw;
  CHECK(address >= 0x8000 && address < 0x8000 + sizeof(buffer));
  return buffer + address - 0x8000;
}

static void
putword(uint off, uint value)
{
  buffer[off] = value;
  buffer[off+1] = value >> 8;
}

void
bios(uint interrupt, uint ax, uint bx, uint dx)
{
  CHECK(interrupt == 0x10 && dx == 0);
  __v86 = (struct bios_regs){0};
  __v86.eax = ax;
  __v86.ebx = bx;
}

void
__v86int(void)
{
  uint ax = __v86.eax;
  __v86.eax = 0x004f;
  if(ax == 0x4f00){
    CHECK(__v86.edi == 0x8000);
    CHECK(buffer[0] == 'V' && buffer[1] == 'B' && buffer[2] == 'E' && buffer[3] == '2');
    buffer[0] = 'V'; buffer[1] = 'E'; buffer[2] = 'S'; buffer[3] = 'A';
    putword(4, 0x300);
    putword(14, 0x8100);
    putword(16, 0);
    putword(0x100, 0x118);
    putword(0x102, scenario == 1 ? 0xffff : 0x160);
    putword(0x104, 0xffff);
  } else if(ax == 0x4f01){
    CHECK(__v86.edi == 0x8200);
    uint wide = __v86.ecx == 0x160;
    CHECK(wide || __v86.ecx == 0x118);
    uint base = 512;
    queries++;
    putword(base, 0x91);
    putword(base+18, wide ? (scenario == 8 ? 1360 : 1366) : 1024);
    putword(base+20, 768);
    putword(base+50, wide ? (scenario == 2 ? 5464 : 5504) : 4096);
    putword(base+40, wide && scenario == 3 ? 1 : 0);
    putword(base+42, wide && scenario == 4 ? 0xffff : 0xc010);
    buffer[base+25] = 32;
    buffer[base+27] = 6;
    buffer[base+54] = 8; buffer[base+55] = 16;
    buffer[base+56] = 8; buffer[base+57] = 8;
    buffer[base+58] = 8; buffer[base+59] = 0;
    if(wide && scenario == 7 && selected == 0x160)
      putword(base+50, 4096);
    if(scenario == 10 || (wide && scenario == 9))
      buffer[base+25] = 24;
  } else if(ax == 0x4f02){
    CHECK(__v86.ebx & 0x4000);
    selected = __v86.ebx & 0x3fff;
    attempts++;
    if((selected == 0x160 && scenario == 5) || scenario == 11)
      __v86.eax = 0x014f;
  } else if(ax == 0x4f03){
    __v86.ebx = 0x4000 | (scenario == 6 ? 0x118 : selected);
  } else
    abort();
}

void
text_mode(void)
{
  text_calls++;
}

void
puts_serial(const char *s)
{
  CHECK(*s);
  messages++;
}

static void
reset(uint which, uint flags)
{
  hw = (struct boothw){0};
  hw.magic = BOOTHW_MAGIC;
  hw.memend = 256U << 20;
  hw.options = (struct bootopts){BOOTOPTS_MAGIC, flags, BOOT_LOG_DEFAULT};
  scenario = which;
  selected = attempts = text_calls = messages = queries = 0;
  boot_text_mode = 0;
}

int
main(void)
{
  reset(0, 0);
  boot_graphics();
  CHECK(hw.width == 1024 && hw.stride == 4096 && selected == 0x118 && attempts == 1 && !messages);
  for(uint flags=BOOT_FB_GM45; flags<=BOOT_FB_VESA; flags+=BOOT_FB_GM45){
    reset(0, flags);
    boot_graphics();
    CHECK(hw.width == 1024 && hw.stride == 4096 && selected == 0x118 && attempts == 1 && !messages);
  }
  reset(0, BOOT_FB_NATIVE);
  boot_graphics();
  CHECK(hw.width == 1366 && hw.height == 768 && hw.stride == 5504 && hw.fbaddr == 0xc0100000U);
  CHECK(hw.vbe_mode == 0x160 && attempts == 1 && messages == 1 && queries == 3 && !text_calls);
  for(uint i = 1; i <= 9; i++){
    reset(i, BOOT_FB_NATIVE);
    boot_graphics();
    CHECK(hw.width == 1024 && hw.height == 768 && hw.stride == 4096 && hw.vbe_mode == 0x118);
    CHECK(selected == 0x118 && messages == 1 && !text_calls);
    CHECK(attempts == ((i >= 5 && i <= 7) ? 2U : 1U));
  }
  reset(10, BOOT_FB_NATIVE);
  boot_graphics();
  CHECK(!hw.fbaddr && !attempts && text_calls == 1);
  reset(11, BOOT_FB_NATIVE);
  boot_graphics();
  CHECK(!hw.fbaddr && attempts == 2 && text_calls == 1);
  reset(0, BOOT_FB_NATIVE);
  hw.options.magic = 0;
  boot_graphics();
  CHECK(hw.width == 1024 && attempts == 1 && !messages);
  reset(0, BOOT_FB_NATIVE);
  boot_text_mode = 1;
  boot_graphics();
  CHECK(!attempts && !queries && !hw.fbaddr);
  CHECK(bootfbsizevalid(1366, 768, 5504, 1));
  CHECK(!bootfbsizevalid(1366, 768, 5504, 0));
  CHECK(!bootfbsizevalid(1366, 768, 5464, 1));
  CHECK(!bootfbsizevalid(1366, 769, 5504, 1));
  CHECK(!bootfbsizevalid(1360, 768, 5504, 1));
  CHECK(!bootfbsizevalid(~0U, ~0U, ~0U, 1));
  puts("boot video exact wide mode selection readback fallback and bounds tests passed");
  return 0;
}
