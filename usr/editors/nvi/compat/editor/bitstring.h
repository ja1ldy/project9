#ifndef P9_NVI_BITS_H
#define P9_NVI_BITS_H
typedef unsigned char bitstr_t;
#define bit_decl(n,s) n[((s)+7)/8]
#define bit_test(n,b) ((n)[(b)/8] & (1u<<((b)%8)))
#define bit_set(n,b) ((n)[(b)/8] |= (1u<<((b)%8)))
#endif
