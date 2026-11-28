/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_RE_RING_H
#define P9_RE_RING_H
#define RE_OWN 0x80000000U
#define RE_EOR 0x40000000U
#define RE_SOF 0x20000000U
#define RE_EOF 0x10000000U
struct re_desc { unsigned int status,vlan,lo,hi; };
_Static_assert(sizeof(struct re_desc)==16,"realtek descriptor size");
static inline unsigned int re_rx_owned(unsigned int i,unsigned int count,unsigned int size){return RE_OWN|(i==count-1?RE_EOR:0)|size;}
static inline unsigned int re_tx_owned(unsigned int i,unsigned int count,unsigned int size){return RE_OWN|RE_SOF|RE_EOF|(i==count-1?RE_EOR:0)|(size<60?60:size);}
static inline int re_rx_length(unsigned int s,int chain){
  unsigned int n=s&0x3fff;
  if(chain || (s&RE_OWN) || (s&(RE_SOF|RE_EOF))!=(RE_SOF|RE_EOF) || (s&0x01f80000U) || n<18 || n>1518)return -1;
  return n-4;
}
#endif
