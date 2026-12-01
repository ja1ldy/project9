/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef PROJECT9_E820_H
#define PROJECT9_E820_H

#include "memlayout.h"

struct e820 {
  uint base, basehi, size, sizehi, type, attr;
};

struct e820_range {
  uint usable_end, reserved_start;
};

static inline void
e820_record(struct e820_range *range, const struct e820 *info, uint length)
{
  uint end, base;

  if(info->basehi || (!info->size && !info->sizehi) ||
     (length >= sizeof(*info) && !(info->attr & 1)))
    return;
  base = info->base;
  end = info->sizehi || info->size > ~0U - base ? ~0U : base + info->size;
  if(end <= EXTMEM)
    return;
  if(info->type == 1){
    if(base <= EXTMEM && end > range->usable_end)
      range->usable_end = end;
  } else {
    if(base < EXTMEM)
      base = EXTMEM;
    if(base < range->reserved_start)
      range->reserved_start = base;
  }
}

static inline uint
e820_end(const struct e820_range *range)
{
  uint end = range->usable_end < range->reserved_start ?
             range->usable_end : range->reserved_start;
  return end > EXTMEM ? end : 0;
}

#endif
