/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_DNSWIRE_H
#define P9_DNSWIRE_H
#include "ip4wire.h"
#define DNS_MAX_NAME 253
#define DNS_MAX_PACKET 512
#define DNS_MAX_ADDR 4
static inline int dnslower(int c) { return c>='A' && c<='Z'?c+'a'-'A':c; }
static inline int dnschar(int c) { return (c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-' || c=='_'; }
static inline int dnssame(const char *a,const char *b) {
  while(*a && *b && dnslower(*a)==dnslower(*b)){a++;b++;} return *a==0 && *b==0;
}
static inline int dnsname(const unsigned char *p,unsigned int n,unsigned int *off,char *name) {
  unsigned int i=*off,out=0,jumps=0,after=0; int jumped=0;
  for(;;){
    if(i>=n) return -1;
    unsigned int len=p[i++];
    if((len&0xc0)==0xc0){
      if(i>=n || ++jumps>32) return -1;
      unsigned int ptr=((len&63)<<8)|p[i++];
      if(ptr>=i-2) return -1;
      if(!jumped){ after=i; jumped=1; } i=ptr;continue;
    }
    if(len&0xc0 || len>63 || i+len>n) return -1;
    if(!len) break;
    if(out+len+!!out>DNS_MAX_NAME) return -1;
    if(out) name[out++]='.';
    while(len--){ if(!dnschar(p[i])) return -1; name[out++]=dnslower(p[i++]); }
  }
  name[out]=0; *off=jumped?after:i; return 0;
}
static inline int dnsquery(unsigned char *p,const char *name,unsigned int id) {
  unsigned int i=12,total=0;
  for(unsigned int j=0;j<12;j++) p[j]=0;
  ip4put16(p,id);ip4put16(p+2,0x0100);ip4put16(p+4,1);
  while(*name){
    unsigned int pos=i++,len=0;
    while(*name && *name!='.'){
      if(!dnschar(*name) || ++len>63 || ++total>DNS_MAX_NAME) return -1;
      p[i++]=dnslower(*name++);
    }
    if(!len) return -1;
    p[pos]=len;
    if(*name=='.'){name++; if(*name && ++total>DNS_MAX_NAME) return -1;}
  }
  if(i==12) return -1;
  p[i++]=0;ip4put16(p+i,1);ip4put16(p+i+2,1);return i+4;
}
/* return zero for no address and minus one for malformed data */
static inline int dnsanswer(const unsigned char *p,unsigned int n,unsigned int id,const char *query,unsigned int *ips,char *canonical,int *rcode) {
  if(n<12 || n>DNS_MAX_PACKET || ip4get16(p)!=id || !(p[2]&0x80) || (p[2]&0x7a) || ip4get16(p+4)!=1) return -1;
  unsigned int off=12,answers=ip4get16(p+6),start;
  char owner[DNS_MAX_NAME+1],target[DNS_MAX_NAME+1];
  if(dnsname(p,n,&off,owner)<0 || !dnssame(owner,query) || off+4>n || ip4get16(p+off)!=1 || ip4get16(p+off+2)!=1) return -1;
  *rcode=p[3]&15; start=off+4;
  if(*rcode) return 0;
  for(unsigned int i=0;;i++){ canonical[i]=owner[i]; if(!owner[i]) break; }
  for(int depth=0;depth<8;depth++){
    int count=0,alias=0; off=start;
    for(unsigned int a=0;a<answers;a++){
      if(dnsname(p,n,&off,owner)<0 || off+10>n) return -1;
      unsigned int type=ip4get16(p+off),cl=ip4get16(p+off+2),len=ip4get16(p+off+8); off+=10;
      if(off+len>n) return -1;
      if(cl==1 && dnssame(owner,canonical)){
        if(type==1){
          if(len!=4) return -1;
          if(count<DNS_MAX_ADDR) ips[count++]=ip4get32(p+off);
        } else if(type==5){
          unsigned int q=off;char next[DNS_MAX_NAME+1];
          if(dnsname(p,n,&q,next)<0 || q!=off+len || !next[0] || (alias && !dnssame(next,target))) return -1;
          for(unsigned int i=0;;i++){target[i]=next[i];if(!next[i]) break;}
          alias=1;
        }
      }
      off+=len;
    }
    if(count && alias) return -1;
    if(count || !alias) return count;
    if(dnssame(canonical,target)) return -1;
    for(unsigned int i=0;;i++){ canonical[i]=target[i];if(!target[i]) break; }
  }
  return -1;
}
#endif
