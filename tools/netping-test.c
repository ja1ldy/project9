/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#define main netping_main
#include "../usr/bin/netping.c"
#undef main
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)) abort(); } while(0)
int main(void)
{
  uchar src[4],dst[4],mac[6]={2,0,0,0,0,1},peer[6]={2,0,0,0,0,2},f[64];
  CHECK(!ipaddr("10.0.2.15",src) && !ipaddr("10.0.2.2",dst));
  CHECK(ipaddr("10.0.2.256",dst)<0 && ipaddr("10.0.2",dst)<0 && ipaddr("224.0.0.1",dst)<0);
  CHECK(!ipaddr("10.0.2.2",dst));
  arp(f,peer,dst,mac,src,1);
  CHECK(arpvalid(f,42) && !arpvalid(f,41) && get16(f+20)==2);
  f[22]^=1; CHECK(!arpvalid(f,42));
  CHECK(echo(f,peer,mac,dst,src,123,456)==46);
  CHECK(!sum16(f+14,20) && !sum16(f+34,12));
  f[34]=0; put16(f+36,0); put16(f+36,sum16(f+34,12));
  CHECK(echoreply(f,46,mac,src,dst,123,456));
  CHECK(!echoreply(f,45,mac,src,dst,123,456) && !echoreply(f,46,mac,src,dst,123,457));
  f[40]^=1; CHECK(!echoreply(f,46,mac,src,dst,123,456));
  puts("arp and icmp packet validation tests passed");
  return 0;
}
