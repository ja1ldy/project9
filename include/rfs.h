/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef PROJECT9_RFS_H
#define PROJECT9_RFS_H

#include "p9journal.h"

#define RFS_MAGIC 0x3952U
#define RFS_TAG 0x31534652U
#define RFS_VERSION 1U
#define RFS_METADATA_VERSION 2U
#define RFS_TAG_OFFSET 496U
#define RFS_CRC_OFFSET 508U
#define RFS_BACKUP 1U
#define RFS_BLOCKCRC 2U
#define RFS_CRC_ENTRIES 127U

static inline unsigned int
rfs_magic(const unsigned char *p)
{
  return p[56] | (unsigned int)p[57]<<8;
}

static inline int
rfs_marked(const unsigned char *p)
{
  return rfs_magic(p)==RFS_MAGIC || p9j_get(p+RFS_TAG_OFFSET)==RFS_TAG;
}

static inline int
rfs_valid(const unsigned char *p)
{
  return rfs_magic(p)==RFS_MAGIC && !p9j_get(p+72) && p9j_get(p+76)==1 &&
    !p9j_get(p+92) && !(p9j_get(p+96)&~2U) && !(p9j_get(p+100)&~3U) &&
    p9j_get(p+RFS_TAG_OFFSET)==RFS_TAG &&
    ((p9j_get(p+500)==RFS_VERSION && !p9j_get(p+504)) ||
     (p9j_get(p+500)==RFS_METADATA_VERSION && !(p9j_get(p+504)&~(RFS_BACKUP|RFS_BLOCKCRC)) &&
      (!(p9j_get(p+504)&RFS_BLOCKCRC) || (p9j_get(p+504)&RFS_BACKUP)))) &&
    p9j_get(p+RFS_CRC_OFFSET)==p9j_crc(p,RFS_CRC_OFFSET);
}

static inline void
rfs_seal_flags(unsigned char *p, unsigned int version, unsigned int flags)
{
  p[56]=RFS_MAGIC&255;
  p[57]=RFS_MAGIC>>8;
  p9j_put(p+RFS_TAG_OFFSET,RFS_TAG);
  p9j_put(p+500,version);
  p9j_put(p+504,flags);
  p9j_put(p+RFS_CRC_OFFSET,p9j_crc(p,RFS_CRC_OFFSET));
}

static inline void
rfs_seal_version(unsigned char *p, unsigned int version)
{
  rfs_seal_flags(p,version,0);
}

static inline int
rfs_backup(const unsigned char *p)
{
  return rfs_valid(p) && (p9j_get(p+504)&RFS_BACKUP);
}

static inline unsigned int
rfs_crc_sectors(unsigned int home)
{
  return home/RFS_CRC_ENTRIES + !!(home%RFS_CRC_ENTRIES);
}

static inline unsigned int
rfs_home(const unsigned char *p, unsigned int limit)
{
  unsigned int log=p9j_get(p+24), blocks=p9j_get(p+4), home;
  if(log>2 || !blocks || blocks>limit/(2U<<log)) return 0;
  home=blocks*(2U<<log);
  if(home<4) return 0;
  if(rfs_marked(p) && (p9j_get(p+504)&RFS_BLOCKCRC)){
    if(rfs_crc_sectors(home)>limit-home) return 0;
  } else if(home!=limit) return 0;
  return home;
}

static inline unsigned int
rfs_sector_crc(const unsigned char *p, unsigned int sector)
{
  return p9j_crc(p,512)^sector;
}

static inline unsigned int
rfs_table_crc(const unsigned char *p, unsigned int index)
{
  return p9j_crc(p,508)^index;
}

static inline void
rfs_seal(unsigned char *p)
{
  rfs_seal_version(p,RFS_VERSION);
}

/* bind metadata to its position within the filesystem */
static inline unsigned int
rfs_metadata_crc(const unsigned char *p, unsigned int n, unsigned int index)
{
  return p9j_crc(p,n) ^ index;
}

#endif
