/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "loader.h"
#include "boothw.h"
#include "memlayout.h"
#include "e820.h"

#define BIOS_BUFFER 0x8000
#define SMAP 0x534d4150U

static void
clear_bytes(void *addr, uint count)
{
  uchar *p = addr;

  while(count--)
    *p++ = 0;
}

static uint
memory_end(void)
{
  struct e820 *info = physical(BIOS_BUFFER);
  struct e820_range range = {0, ~0U};
  uint next = 0;
  int found = 0;

  /* reserved records can occur after the usable range */
  for(int i = 0; i < 128; i++){
    bios(0x15, 0xe820, next, SMAP);
    __v86.ecx = sizeof(*info);
    __v86.edi = BIOS_BUFFER;
    info->attr = 1;
    __v86int();
    if(__v86.efl & BIOS_CARRY){
      if(found)
        return e820_end(&range);
      break;
    }
    if(__v86.eax != SMAP || (__v86.ecx != 20 && __v86.ecx != sizeof(*info))){
      if(found)
        return 0;
      break;
    }
    found = 1;
    e820_record(&range, info, __v86.ecx);
    if(!__v86.ebx)
      return e820_end(&range);
    if(next == __v86.ebx)
      return 0;
    next = __v86.ebx;
  }
  if(found)
    return 0;

  // older bioses can report the contiguous extended memory directly
  bios(0x15, 0x8800, 0, 0);
  __v86int();
  return (__v86.efl & BIOS_CARRY) ? 0 : EXTMEM + (__v86.eax & 0xffff) * 1024;
}

static uint
word(const uchar *p)
{
  return p[0] | ((uint)p[1] << 8);
}

static uint
dword(const uchar *p)
{
  return word(p) | (word(p+2) << 16);
}

struct video_choice {
  uint mode, width, height, stride, fbaddr;
};

static int
modeinfo(uint mode, uint version, uint limit, int native, struct video_choice *v)
{
  uchar *info = physical(BIOS_BUFFER + 512);
  uint format;

  if(!mode || mode >= 0x4000)
    return 0;
  clear_bytes(info, 256);
  bios(0x10, 0x4f01, 0, 0);
  __v86.ecx = mode;
  __v86.edi = BIOS_BUFFER + 512;
  __v86int();
  if((__v86.eax & 0xffff) != 0x004f || (word(info) & 0x91) != 0x91 ||
     info[25] != 32 || info[27] != 6)
    return 0;
  v->mode = mode;
  v->width = word(info+18);
  v->height = word(info+20);
  v->fbaddr = dword(info+40);
  v->stride = version >= 0x0300 ? word(info+50) : 0;
  format = v->stride ? 54 : 31;
  if(!v->stride)
    v->stride = word(info+16);
  if(!bootfbsizevalid(v->width, v->height, v->stride, native) ||
     v->fbaddr < MMIO_MIN(limit) || (v->fbaddr & 4095) ||
     v->stride * v->height > ~0U - v->fbaddr)
    return 0;
  return info[format] == 8 && info[format+1] == 16 &&
         info[format+2] == 8 && info[format+3] == 8 &&
         info[format+4] == 8 && info[format+5] == 0;
}

static int
setmode(struct boothw *hw, const struct video_choice *v, uint limit, int native)
{
  struct video_choice current = *v;

  if(!v->mode)
    return 0;
  bios(0x10, 0x4f02, v->mode | 0x4000, 0);
  __v86int();
  if((__v86.eax & 0xffff) != 0x004f)
    return 0;
  if(native){
    bios(0x10, 0x4f03, 0, 0);
    __v86int();
    if((__v86.eax & 0xffff) != 0x004f || (__v86.ebx & 0x3fff) != v->mode ||
       !(__v86.ebx & 0x4000) ||
       !modeinfo(v->mode, hw->vbe_version, limit, 1, &current) ||
       current.width != v->width || current.height != v->height)
      return 0;
  }
  hw->fbaddr = current.fbaddr;
  hw->width = current.width;
  hw->height = current.height;
  hw->stride = current.stride;
  hw->vbe_mode = current.mode;
  return 1;
}

static void
video_mode(struct boothw *hw)
{
  uchar *info = physical(BIOS_BUFFER);
  struct video_choice best = {0}, wide = {0}, candidate;
  uint modes, mode, i, version;
  uint limit = hw->memend < PHYSTOP ? hw->memend : PHYSTOP;
  int native = bootoptsvalid(&hw->options) && (hw->options.flags & BOOT_FB_NATIVE);

  clear_bytes(info, 512);
  info[0] = 'V'; info[1] = 'B'; info[2] = 'E'; info[3] = '2';
  bios(0x10, 0x4f00, 0, 0);
  __v86.edi = BIOS_BUFFER;
  __v86int();
  if((__v86.eax & 0xffff) != 0x004f || dword(info) != 0x41534556)
    return;
  version = word(info+4);
  modes = (word(info+16) << 4) + word(info+14);
  if(version < 0x0200 || modes < 0x400 || modes >= 0x100000)
    return;

  hw->vbe_version = version;
  uint oem = (word(info+8) << 4) + word(info+6);
  for(i = 0; oem >= 0x400 && oem < 0x100000 && i+1 < sizeof(hw->vbe_oem); i++, oem++){
    uchar c = *(uchar*)physical(oem);
    if(c < 32 || c > 126) break;
    hw->vbe_oem[i] = c;
  }
  /* keep the controller block intact in case the mode list lives inside it */
  for(i = 0; i < 256 && modes < 0xfffff; i++, modes += 2){
    mode = word(physical(modes));
    if(mode == 0xffff)
      break;
    if(!modeinfo(mode, version, limit, native, &candidate))
      continue;
    if(candidate.width == BOOT_FB_NATIVE_WIDTH){
      if(!wide.mode || candidate.stride < wide.stride)
        wide = candidate;
    } else if(candidate.width * candidate.height > best.width * best.height)
      best = candidate;
  }
  if(native){
    if(setmode(hw, &wide, limit, 1)){
      puts_serial("video: firmware 1366x768 mode selected\n");
      return;
    }
    puts_serial(wide.mode ? "video: firmware 1366x768 rejected; using legacy mode\n" :
                "video: no supported firmware 1366x768 mode; using legacy mode\n");
  }
  if(!setmode(hw, &best, limit, 0))
    text_mode();
}

int
boot_hardware(void)
{
  struct boothw *hw = physical(BOOTHW_ADDR);

  clear_bytes(hw, sizeof(*hw));
  hw->memend = memory_end();
  if(hw->memend < 8 * 1024 * 1024)
    return -1;
  if(boot_text_mode)
    hw->text_boot = BOOTHW_TEXT_MAGIC;
  hw->magic = BOOTHW_MAGIC;
  return 0;
}

void
boot_graphics(void)
{
  struct boothw *hw = physical(BOOTHW_ADDR);

  if(!boot_text_mode)
    video_mode(hw);
}
