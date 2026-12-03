/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_BOOTOPTS_H
#define P9_BOOTOPTS_H

#define BOOTOPTS_MAGIC 0x5039424fU
#define BOOT_NOSMP 1U
#define BOOT_DEBUG 2U
#define BOOT_ROOT_RO 4U
#define BOOT_DATA_NOEXEC 8U
#define BOOT_FB_NATIVE 16U
#define BOOT_FB_GM45 32U
#define BOOT_FB_VESA 64U
#define BOOT_FB_MASK (BOOT_FB_NATIVE | BOOT_FB_GM45 | BOOT_FB_VESA)
#define BOOT_LOG_DEFAULT 6U

struct bootopts {
  unsigned int magic, flags, loglevel;
};

static inline int
bootoptsvalid(const struct bootopts *o)
{
  unsigned int fb = o->flags & BOOT_FB_MASK;
  return o->magic == BOOTOPTS_MAGIC && !(o->flags & ~(BOOT_NOSMP | BOOT_DEBUG | BOOT_ROOT_RO | BOOT_DATA_NOEXEC | BOOT_FB_MASK)) &&
         !(fb & (fb - 1)) &&
         o->loglevel <= 7 && (!(o->flags & BOOT_DEBUG) || o->loglevel == 7);
}

static inline int
bootgm45requested(const struct bootopts *o)
{
  return bootoptsvalid(o) && !(o->flags & (BOOT_FB_NATIVE | BOOT_FB_VESA));
}
#endif
