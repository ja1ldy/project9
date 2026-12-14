/* SPDX-License-Identifier: ISC */
#include "p9.h"
struct sample {unsigned s,m,h,d,mo,y,c,b;};
static unsigned reg(unsigned r){out8(0x70,(uint8_t)r);return in8(0x71);}
static int sample(struct sample *s){unsigned i=100000;while((reg(10)&128)&&--i){}if(!i)return 0;
    s->s=reg(0);s->m=reg(2);s->h=reg(4);s->d=reg(7);s->mo=reg(8);s->y=reg(9);s->c=reg(0x32);s->b=reg(11);return !(reg(10)&128);}
static unsigned bcd(unsigned a){return (a&15)>9||(a>>4)>9?999:(a&15)+10*(a>>4);}
static int leap(unsigned y){return !(y%4)&&(y%100||!(y%400));}
uint64_t rtc_epoch(void){struct sample a,b;int good=0;
    for(unsigned i=0;i<8;++i){if(!sample(&a)||!sample(&b))continue;if(a.s==b.s&&a.m==b.m&&a.h==b.h&&a.d==b.d&&a.mo==b.mo&&a.y==b.y&&a.c==b.c&&a.b==b.b){good=1;break;}}
    if(!good)return 0;
    unsigned pm=a.h&128;a.h&=127;
    if(!(a.b&4)){a.s=bcd(a.s);a.m=bcd(a.m);a.h=bcd(a.h);a.d=bcd(a.d);a.mo=bcd(a.mo);a.y=bcd(a.y);a.c=bcd(a.c);}
    if(!(a.b&2)){if(a.h<1||a.h>12)return 0;a.h=a.h%12+(pm?12:0);}
    unsigned y=(a.c>=19&&a.c<=21?a.c:20)*100+a.y;
    static const unsigned days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(y<1970||y>2199||a.y>99||a.mo<1||a.mo>12||a.d<1||a.d>days[a.mo-1]+(a.mo==2&&leap(y))||a.h>23||a.m>59||a.s>59)return 0;
    uint64_t n=0;for(unsigned j=1970;j<y;++j)n+=365+leap(j);for(unsigned j=1;j<a.mo;++j)n+=days[j-1]+(j==2&&leap(y));return ((n+a.d-1)*24+a.h)*3600+a.m*60+a.s;
}
