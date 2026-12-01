/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_IP4WIRE_H
#define P9_IP4WIRE_H
static inline unsigned int ip4get16(const unsigned char *p) { return (unsigned int)p[0]<<8 | p[1]; }
static inline unsigned int ip4get32(const unsigned char *p) { return ip4get16(p)<<16 | ip4get16(p+2); }
static inline void ip4put16(unsigned char *p,unsigned int v) { p[0]=v>>8; p[1]=v; }
static inline void ip4put32(unsigned char *p,unsigned int v) { ip4put16(p,v>>16); ip4put16(p+2,v); }
static inline unsigned int ip4sumadd(unsigned int s,const unsigned char *p,unsigned int n) {
  while(n>=2){ s+=ip4get16(p); p+=2; n-=2; }
  if(n) s+=(unsigned int)*p<<8;
  return s;
}
static inline unsigned int ip4sumend(unsigned int s) {
  while(s>>16) s=(s&65535)+(s>>16);
  return (~s)&65535;
}
static inline unsigned int ip4sum(const unsigned char *p,unsigned int n) { return ip4sumend(ip4sumadd(0,p,n)); }
static inline unsigned int ip4udpsum(unsigned int src,unsigned int dst,const unsigned char *p,unsigned int n) {
  return ip4sumend(ip4sumadd((src>>16)+(src&65535)+(dst>>16)+(dst&65535)+17+n,p,n));
}
static inline int ip4unicast(unsigned int a) { return (a>>24)>0 && (a>>24)<224 && (a>>24)!=127; }
static inline int ip4mask(unsigned int a) { unsigned int b=~a; return a && !(b&(b+1)); }
static inline int ip4parse(const char *p,unsigned int *out) {
  unsigned int a=0;
  for(int i=0;i<4;i++){
    unsigned int v=0,n=0;
    while(*p>='0' && *p<='9') { if(++n>3 || (v=v*10+*p-'0')>255) return -1; p++; }
    if(!n || (i==3 ? *p!=0 : *p!='.')) return -1;
    a=(a<<8)|v; if(i!=3) p++;
  }
  *out=a; return 0;
}
static inline int ip4header(const unsigned char *p,unsigned int n) {
  if(n<20 || p[0]>>4!=4) return -1;
  unsigned int h=(p[0]&15)*4, total=ip4get16(p+2);
  if(h<20 || h>n || total<h || total>n || (ip4get16(p+6)&0xbfff) || !p[8] || ip4sum(p,h)) return -1;
  return h;
}
#endif
