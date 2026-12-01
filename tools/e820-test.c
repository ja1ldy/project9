/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "e820.h"
#include "loader.h"
#include "boothw.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("e820 test failed at " #x);abort();} } while(0)

struct bios_regs __v86;
int boot_text_mode;
static struct boothw handoff;
static struct e820 buffer;
static struct e820 records[2];
static int calls, fallback, scenario;

void *physical(uint address)
{
  if(address == BOOTHW_ADDR) return &handoff;
  if(address == 0x8000) return &buffer;
  abort();
}

void bios(uint interrupt, uint ax, uint bx, uint dx)
{
  CHECK(interrupt == 0x15);
  __v86.eax = ax;
  __v86.ebx = bx;
  __v86.edx = dx;
  __v86.efl = 0;
}

void __v86int(void)
{
  if(__v86.eax == 0x8800){
    fallback++;
    __v86.eax = 0xfc00;
    return;
  }
  CHECK(__v86.eax == 0xe820 && __v86.ecx == 24 && __v86.edi == 0x8000);
  calls++;
  if(scenario == 1 || (scenario == 5 && calls > 1)){
    __v86.efl = BIOS_CARRY;
    return;
  }
  __v86.eax = 0x534d4150;
  if(scenario == 2 && calls > 1){
    __v86.ecx = 19;
    return;
  }
  buffer = records[calls == 1 ? 0 : 1];
  if(scenario == 4){
    __v86.ebx = 0;
    buffer.type = 2;
  } else if(scenario == 3)
    __v86.ebx = 1;
  else
    __v86.ebx = calls == 1 ? 1 : 0;
}

static void scan_test(void)
{
  records[0] = (struct e820){EXTMEM, 0, 0x7fee0000, 0, 1, 1};
  records[1] = (struct e820){0x70000000, 0, 0x100000, 0, 2, 1};
  for(uint i = 0; i < sizeof(handoff); i++)
    ((uchar*)&handoff)[i] = 0xff;
  CHECK(boot_hardware() == 0 && handoff.memend == records[1].base && calls == 2 && !fallback);
  CHECK(handoff.magic == BOOTHW_MAGIC);
  for(uint i = 2 * sizeof(uint); i < sizeof(handoff); i++)
    CHECK(((uchar*)&handoff)[i] == 0);
  scenario = 1; calls = fallback = 0;
  CHECK(boot_hardware() == 0 && handoff.memend == EXTMEM + 0xfc00U*1024 && fallback == 1);
  scenario = 2; calls = fallback = 0;
  CHECK(boot_hardware() == -1 && !fallback && !handoff.magic);
  scenario = 3; calls = 0;
  CHECK(boot_hardware() == -1 && calls == 2 && !fallback);
  scenario = 4; calls = 0;
  CHECK(boot_hardware() == -1 && calls == 1 && !fallback);
  scenario = 5; calls = 0;
  CHECK(boot_hardware() == 0 && handoff.memend == 0x7ffe0000 && calls == 2 && !fallback);
}

int main(void)
{
  struct e820_range range = {0, ~0U};
  struct e820 usable = {EXTMEM, 0, 0x7fee0000, 0, 1, 1};
  struct e820 reserved = {0x70000000, 0, 0x100000, 0, 2, 1};

  CHECK(!e820_end(&range));
  e820_record(&range, &usable, 24);
  CHECK(e820_end(&range) == 0x7ffe0000);
  CHECK(PHYSTOP == IO_VIRT - KERNBASE && PHYSTOP == 0x7c000000);
  CHECK(MMIO_MIN(0x10000000U) == 0x40000000 && MMIO_MIN(PHYSTOP) == PHYSTOP);
  e820_record(&range, &reserved, 24);
  CHECK(e820_end(&range) == reserved.base);
  range = (struct e820_range){0, ~0U};
  e820_record(&range, &reserved, 24);
  e820_record(&range, &usable, 24);
  CHECK(e820_end(&range) == reserved.base);
  reserved.attr = 0;
  range = (struct e820_range){0, ~0U};
  e820_record(&range, &usable, 24);
  e820_record(&range, &reserved, 24);
  CHECK(e820_end(&range) == 0x7ffe0000);
  e820_record(&range, &reserved, 20);
  CHECK(e820_end(&range) == reserved.base);
  reserved.base = 0x90000;
  reserved.size = 0x80000;
  reserved.attr = 1;
  e820_record(&range, &reserved, 24);
  CHECK(!e820_end(&range));
  range = (struct e820_range){0, ~0U};
  usable.size = ~0U;
  e820_record(&range, &usable, 24);
  CHECK(e820_end(&range) == ~0U);
  reserved.basehi = 1;
  e820_record(&range, &reserved, 24);
  CHECK(e820_end(&range) == ~0U);
  range = (struct e820_range){0, ~0U};
  usable.size = 0;
  e820_record(&range, &usable, 24);
  CHECK(!e820_end(&range));
  usable.sizehi = 1;
  e820_record(&range, &usable, 24);
  CHECK(e820_end(&range) == ~0U);
  scan_test();
  puts("e820 reserved overlap disabled record overflow scan errors fallback and direct map boundary tests passed");
  return 0;
}
