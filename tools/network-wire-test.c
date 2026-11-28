/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../include/dhcpwire.h"
#include "../include/dnswire.h"
#define CHECK(x) do { if(!(x)){fprintf(stderr,"network wire test failed at %s\n",#x);abort();} } while(0)
int main(void){
  unsigned int a;CHECK(!ip4parse("10.0.2.15",&a) && a==0x0a00020f);CHECK(ip4parse("1.2.3.256",&a)<0);CHECK(ip4mask(0xffffff00) && !ip4mask(0xff00ff00));
  unsigned char p[512],mac[6]={2,1,2,3,4,5};struct dhcp_offer o={0};
  CHECK(dhcpbuild(p,123,mac,DHCP_DISCOVER,&o)==300 && p[0]==1 && p[242]==1);
  memset(p+240,0,60);p[0]=2;ip4put32(p+16,0x0a00020f);unsigned int i=240;
  p[i++]=53;p[i++]=1;p[i++]=2;
  const unsigned int tags[]={1,3,6,54,51},values[]={0xffffff00,0x0a000202,0x0a000203,0x0a000202,86400};
  for(int j=0;j<5;j++){p[i++]=tags[j];p[i++]=4;ip4put32(p+i,values[j]);i+=4;}p[i++]=255;
  CHECK(!dhcpparse(p,i,123,mac,&o) && o.type==DHCP_OFFER && o.address==0x0a00020f && o.dns==0x0a000203 && o.lease==86400);
  CHECK(dhcpparse(p,i-1,123,mac,&o)<0 && dhcpparse(p,i,124,mac,&o)<0);p[244]=250;CHECK(dhcpparse(p,i,123,mac,&o)<0);
  CHECK(dhcpbuild(p,123,mac,DHCP_REQUEST,&o)==300 && p[242]==3);
  CHECK(dhcprenew(p,456,mac,0x0a00020f)==300 && p[242]==DHCP_REQUEST && ip4get32(p+12)==0x0a00020f && !ip4get16(p+10));
  for(unsigned int off=240;p[off]!=255;){unsigned int tag=p[off++],length=p[off++];CHECK(tag!=50 && tag!=54 && off+length<300);off+=length;}
  int n=dnsquery(p,"Example.COM",42);CHECK(n>0);p[2]=0x81;p[3]=0x80;ip4put16(p+6,1);i=n;
  p[i++]=0xc0;p[i++]=12;ip4put16(p+i,1);ip4put16(p+i+2,1);ip4put32(p+i+4,60);ip4put16(p+i+8,4);i+=10;ip4put32(p+i,0xc0000201);i+=4;
  char canonical[254];unsigned int ips[4];int code;
  CHECK(dnsanswer(p,i,42,"example.com",ips,canonical,&code)==1 && ips[0]==0xc0000201 && !strcmp(canonical,"example.com"));
  CHECK(dnsanswer(p,i-1,42,"example.com",ips,canonical,&code)<0 && dnsanswer(p,i,43,"example.com",ips,canonical,&code)<0);
  p[2]|=2;CHECK(dnsanswer(p,i,42,"example.com",ips,canonical,&code)<0);p[2]&=~2;
  p[n+1]=n;CHECK(dnsanswer(p,i,42,"example.com",ips,canonical,&code)<0);
  n=dnsquery(p,"alias.example",17);p[2]=0x81;p[3]=0x80;ip4put16(p+6,2);i=n;
  p[i++]=0xc0;p[i++]=12;ip4put16(p+i,5);ip4put16(p+i+2,1);ip4put32(p+i+4,30);ip4put16(p+i+8,9);i+=10;unsigned int alias=i;p[i++]=6;memcpy(p+i,"target",6);i+=6;p[i++]=0xc0;p[i++]=18;
  p[i++]=0xc0;p[i++]=alias;ip4put16(p+i,1);ip4put16(p+i+2,1);ip4put32(p+i+4,30);ip4put16(p+i+8,4);i+=10;ip4put32(p+i,0xc6336401);i+=4;
  CHECK(dnsanswer(p,i,17,"alias.example",ips,canonical,&code)==1 && ips[0]==0xc6336401 && !strcmp(canonical,"target.example"));
  unsigned int seed=1;
  for(int t=0;t<20000;t++){
    unsigned char f[512];seed=seed*1664525U+1013904223U;unsigned int len=seed%513;
    for(unsigned int j=0;j<len;j++){seed=seed*1664525U+1013904223U;f[j]=seed>>24;}
    (void)dnsanswer(f,len,42,"example.com",ips,canonical,&code);
    (void)dhcpparse(f,len,123,mac,&o);
    if(len){unsigned int off=0;(void)dnsname(f,len,&off,canonical);}
  }
  puts("dhcp and dns wire validation tests passed");return 0;
}
