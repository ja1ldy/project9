/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_BOOTHW_H
#define PROJECT9_BOOTHW_H

#define BOOTHW_ADDR 0x30000
#define BOOTHW_MAGIC 0x50394857U
#define BOOTHW_TEXT_OFFSET 136
#define BOOTHW_TEXT_MAGIC 0x50395458

#ifndef __ASSEMBLER__
#include "bootopts.h"
#define BOOT_FB_MAX_WIDTH 1024
#define BOOT_FB_MAX_HEIGHT 768
#define BOOT_FB_MAX_STRIDE 8192

struct boothw {
  unsigned int magic, memend;
  unsigned int fbaddr, width, height, stride;
  unsigned int root_tag, root_lba, root_sectors, ram_root_bytes, bios_drive;
  unsigned int live_media;
  unsigned int vbe_version, vbe_mode;
  char vbe_oem[80];
  unsigned int text_boot;
  struct bootopts options;
};

_Static_assert(__builtin_offsetof(struct boothw, options) == 140, "bad boot options offset");
_Static_assert(__builtin_offsetof(struct boothw, text_boot) == BOOTHW_TEXT_OFFSET, "bad text boot offset");
#endif

#endif
