/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_JOURNAL_H
#define P9_JOURNAL_H
/* private undo log outside ext2 in the reserved partition tail */
#define P9J_SECTOR 512U
#define P9J_RESERVED 8192U
#define P9J_HASH_SIZE 8192U
#define P9J_MAX_RECORDS ((P9J_RESERVED-1)/2)
#define P9J_BACKUP_OFFSET (P9J_RESERVED-1)
#define P9J_MAGIC 0x314a3950U
#define P9J_RECORD 0x31523950U
static inline unsigned int p9j_get(const unsigned char *p)
{
  return (unsigned int)p[0] | (unsigned int)p[1]<<8 |
    (unsigned int)p[2]<<16 | (unsigned int)p[3]<<24;
}
static inline void p9j_put(unsigned char *p, unsigned int n)
{
  for(unsigned int i=0; i<4; i++) p[i]=(unsigned char)(n>>(8*i));
}
static inline unsigned int p9j_crc(const unsigned char *p, unsigned int n)
{
  static const unsigned int tab[16] = {
    0x00000000U, 0x1db71064U, 0x3b6e20c8U, 0x26d930acU,
    0x76dc4190U, 0x6b6b51f4U, 0x4db26158U, 0x5005713cU,
    0xedb88320U, 0xf00f9344U, 0xd6d6a3e8U, 0xcb61b38cU,
    0x9b64c2b0U, 0x86d3d2d4U, 0xa00ae278U, 0xbdbdf21cU
  };
  unsigned int c=~0U;
  while(n--){
    c ^= *p++;
    c = (c>>4) ^ tab[c&15];
    c = (c>>4) ^ tab[c&15];
  }
  return ~c;
}
static inline void p9j_header(unsigned char *p, unsigned int limit, unsigned int n)
{
  for(unsigned int i=0; i<P9J_SECTOR; i++) p[i]=0;
  p9j_put(p, P9J_MAGIC); p9j_put(p+4, limit); p9j_put(p+8, n);
  p9j_put(p+508, p9j_crc(p, 508));
}
static inline int p9j_valid(const unsigned char *p, unsigned int limit)
{
  return p9j_get(p)==P9J_MAGIC && p9j_get(p+4)==limit &&
    p9j_get(p+8)<=P9J_MAX_RECORDS && p9j_get(p+508)==p9j_crc(p,508);
}
struct p9journal {
  unsigned int limit, count;
  int backup;
  unsigned int seen[P9J_HASH_SIZE];
};
/* the ext2 lock serializes all journal operations */
/* open reports absent present replayed or unsafe in that order with unsafe negative */
int p9journal_open(struct p9journal *, unsigned int dev, unsigned int capacity);
int p9journal_open_mode(struct p9journal *, unsigned int dev, unsigned int capacity, int readonly);
int p9journal_before(struct p9journal *, unsigned int dev, unsigned int sector, unsigned int n);
int p9journal_beforev(struct p9journal *, unsigned int dev, const unsigned int *, unsigned int n);
int p9journal_commit(struct p9journal *, unsigned int dev);
#endif
