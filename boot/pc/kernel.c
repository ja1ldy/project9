/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "loader.h"
#include "elf.h"
#include "layout.h"
#include "memlayout.h"
#include "boothw.h"
#include "install.h"

#define PACKET_ADDR 0x8000
#define BOUNCE_ADDR 0x8200
#define BOUNCE_BLOCKS 7
#define RAM_BOUNCE_ADDR 0x40000
#define RAM_BOUNCE_BLOCKS 127
#define RAM_BOUNCE_MIN_KIB 384
#define MAX_SEGMENTS 16

struct packet {
  uchar size, reserved;
  ushort sectors, offset, segment;
  uint lba, high;
};

struct kernel_info {
  uint magic, bytes;
};

_Static_assert(sizeof(struct packet) == 16, "bad bios packet layout");
_Static_assert((RAM_BOUNCE_ADDR & 0xffff) == 0 && RAM_BOUNCE_BLOCKS*BOOT_SECTOR_SIZE <= 65536,
               "ram bounce buffer crosses a bios boundary");
_Static_assert(RAM_BOUNCE_ADDR >= BOOTHW_ADDR+sizeof(struct boothw) &&
               RAM_BOUNCE_ADDR+RAM_BOUNCE_BLOCKS*BOOT_SECTOR_SIZE+65536 <= RAM_BOUNCE_MIN_KIB*1024,
               "ram bounce buffer overlaps boot state or stack reserve");
static int
read_at(uint disk, uint lba, uint blocks, uint address)
{
  struct packet *packet = physical(PACKET_ADDR);
  int tries;

  for(tries = 0; tries < 3; tries++){
    packet->size = sizeof(*packet);
    packet->reserved = 0;
    packet->sectors = blocks;
    packet->offset = 0;
    packet->segment = address >> 4;
    packet->lba = lba;
    packet->high = 0;
    bios(0x13, 0x4200, 0, disk);
    __v86.esi = PACKET_ADDR;
    __v86int();
    if(!(__v86.efl & BIOS_CARRY))
      return 0;
    bios(0x13, 0, 0, disk);
    __v86int();
  }
  return -1;
}

static int
read_blocks(uint disk, uint lba, uint blocks)
{
  return read_at(disk, lba, blocks, BOUNCE_ADDR);
}

static void
copy_sectors(uchar *dst, const uchar *src, uint sectors)
{
  uint words = sectors * (BOOT_SECTOR_SIZE / 4);
#ifdef __i386__
  asm volatile("cld; rep movsl" : "+D"(dst), "+S"(src), "+c"(words) : : "memory", "cc");
#else
  for(uint i = 0; i < words * 4; i++)
    dst[i] = src[i];
#endif
}

static void
ram_progress(uint percent)
{
  char message[] = "RAM root: 000%\n";
  message[10] = '0' + percent / 100;
  message[11] = '0' + percent / 10 % 10;
  message[12] = '0' + percent % 10;
  puts_screen(message);
  puts_serial(message);
}

static int
read_bytes(uint disk, void *where, uint offset, uint count)
{
  const uchar *buffer = physical(BOUNCE_ADDR);
  uchar *out = where;
  uint skip, n, sectors, i;

  // work in a low memory buffer so the bios can reach it
  while(count){
    skip = offset % BOOT_SECTOR_SIZE;
    n = BOUNCE_BLOCKS * BOOT_SECTOR_SIZE - skip;
    if(n > count)
      n = count;
    sectors = (skip + n + BOOT_SECTOR_SIZE - 1) / BOOT_SECTOR_SIZE;
    if(read_blocks(disk, BOOT_KERNEL_LBA + offset / BOOT_SECTOR_SIZE, sectors) < 0)
      return -1;
    for(i = 0; i < n; i++)
      *out++ = buffer[skip+i];
    offset += n;
    count -= n;
  }
  return 0;
}

static int
in_file(uint offset, uint count, uint limit)
{
  return offset <= limit && count <= limit - offset;
}

static int
payloads(uint disk, struct kernel_info *result)
{
  const struct kernel_info *info = physical(BOUNCE_ADDR);

  if(read_blocks(disk, BOOT_KERNEL_LBA-1, 1) < 0 ||
     info->magic != BOOT_KERNEL_MAGIC || !info->bytes || info->bytes > BOOT_PAYLOAD_MAX)
    return 0;
  *result = *info;
  return 1;
}

static int
check_segments(const struct elfhdr *elf, const struct proghdr *ph, uint bytes)
{
  uint i, j, end, other_end;
  int found = 0;

  for(i = 0; i < elf->phnum; i++){
    const struct proghdr *seg = &ph[i];

    if(seg->type != ELF_PROG_LOAD)
      continue;
    if(seg->paddr < EXTMEM || seg->paddr >= BOOT_KERNEL_LIMIT ||
       seg->memsz > BOOT_KERNEL_LIMIT - seg->paddr ||
       seg->filesz > seg->memsz || !in_file(seg->off, seg->filesz, bytes))
      return 0;
    end = seg->paddr + seg->memsz;
    if((seg->flags & ELF_PROG_FLAG_EXEC) &&
       elf->entry >= seg->paddr && elf->entry < seg->paddr + seg->filesz)
      found = 1;
    for(j = 0; j < i; j++){
      if(ph[j].type != ELF_PROG_LOAD || !ph[j].memsz)
        continue;
      other_end = ph[j].paddr + ph[j].memsz;
      if(seg->memsz && seg->paddr < other_end && ph[j].paddr < end)
        return 0;
    }
  }
  return found;
}

uint
load_kernel(uint disk)
{
  struct kernel_info info;
  struct elfhdr elf;
  struct proghdr ph[MAX_SEGMENTS];
  uint bytes, count, i, j;
  uchar *dst;

  if(!payloads(disk, &info))
    return 0;
  bytes = info.bytes;
  if(bytes < sizeof(elf) ||
     read_bytes(disk, &elf, 0, sizeof(elf)) < 0)
    return 0;
  if(elf.magic != ELF_MAGIC || elf.elf[0] != 1 || elf.elf[1] != 1 ||
     elf.type != 2 || elf.machine != 3 || elf.phentsize != sizeof(ph[0]) ||
     !elf.phnum || elf.phnum > MAX_SEGMENTS)
    return 0;
  count = elf.phnum * sizeof(ph[0]);
  if(!in_file(elf.phoff, count, bytes) || read_bytes(disk, ph, elf.phoff, count) < 0 ||
     !check_segments(&elf, ph, bytes))
    return 0;

  for(i = 0; i < elf.phnum; i++){
    if(ph[i].type != ELF_PROG_LOAD)
      continue;
    dst = physical(ph[i].paddr);
    if(read_bytes(disk, dst, ph[i].off, ph[i].filesz) < 0)
      return 0;
    for(j = ph[i].filesz; j < ph[i].memsz; j++)
      dst[j] = 0;
  }
  return elf.entry;
}

int
boot_root(uint disk, int mode)
{
  struct boothw *hw = physical(BOOTHW_ADDR);
  const uchar *buffer = physical(BOUNCE_ADDR);
  uint tag, first, count, copied, n;
  uint address, maximum, next_report = 10;
  uchar *dst;

  hw->bios_drive = disk;
  hw->live_media = mode != BOOT_DISK;
  hw->ram_root_bytes = 0;
  if(read_blocks(disk, 0, 1) < 0){
    puts_serial("Cannot read boot disk partition table\n");
    puts_screen("Cannot read boot disk partition table\n");
    return -1;
  }
  if(!install_partition(buffer, &tag, &first, &count)){
    if(mode != BOOT_DISK || (buffer[INSTALL_MARK_OFFSET] == (INSTALL_MARK & 255) &&
                buffer[INSTALL_MARK_OFFSET+1] == (INSTALL_MARK >> 8))){
      puts_serial("Missing or invalid Project9 ext2 install partition\n");
      puts_screen("Missing or invalid Project9 ext2 install partition\n");
      return -1;
    }
    return 0; // legacy disk boot has no install partition
  }
  hw->root_tag = tag;
  hw->root_lba = first;
  hw->root_sectors = count;
  if(mode != BOOT_RAM){
    puts_serial("Booting directly from storage\n");
    puts_screen("Booting directly from storage\n");
    return 0;
  }
  if(count > INSTALL_RAM_MAX / BOOT_SECTOR_SIZE){
    puts_serial("RAM root exceeds 128 MiB; use disk boot or rebuild with ROOT_MIB=128\n");
    puts_screen("RAM root exceeds 128 MiB; use disk boot or rebuild with ROOT_MIB=128\n");
    return -1;
  }
  // the kernel cannot use memory above phystop even if bios reports more
  uint limit = hw->memend < PHYSTOP ? hw->memend : PHYSTOP;
  if(limit < INSTALL_RAM_BASE + count * BOOT_SECTOR_SIZE + 8U*1024*1024){
    puts_serial("Not enough contiguous RAM for root and kernel; increase guest RAM\n");
    puts_screen("Not enough contiguous RAM for root and kernel; increase guest RAM\n");
    return -1;
  }

  puts_serial("Loading filesystem into memory\n");
  puts_screen("Loading filesystem into memory\n");
  const uchar *bda = physical(0x413);
  uint conventional = bda[0] | (uint)bda[1] << 8;
  maximum = conventional >= RAM_BOUNCE_MIN_KIB ? RAM_BOUNCE_BLOCKS : BOUNCE_BLOCKS;
  address = maximum == BOUNCE_BLOCKS ? BOUNCE_ADDR : RAM_BOUNCE_ADDR;
  dst = physical(INSTALL_RAM_BASE);
  ram_progress(0);
  for(copied = 0; copied < count; copied += n){
    for(;;){
      n = count - copied;
      if(n > maximum)
        n = maximum;
      if(read_at(disk, first + copied, n, address) == 0)
        break;
      if(maximum == BOUNCE_BLOCKS){
        puts_serial("BIOS read failed while copying RAM root\n");
        puts_screen("BIOS read failed while copying RAM root\n");
        return -1;
      }
      maximum = maximum > 64 ? 64 : maximum > 32 ? 32 : BOUNCE_BLOCKS;
      if(maximum == BOUNCE_BLOCKS)
        address = BOUNCE_ADDR;
      puts_screen("BIOS transfer fallback\n");
      puts_serial("BIOS transfer fallback\n");
    }
    copy_sectors(dst, physical(address), n);
    dst += n * BOOT_SECTOR_SIZE;
    uint percent = (copied + n) * 100 / count;
    if(percent >= next_report){
      ram_progress(percent);
      next_report = (percent / 10 + 1) * 10;
    }
  }
  hw->ram_root_bytes = count * BOOT_SECTOR_SIZE;
  return 0;
}
