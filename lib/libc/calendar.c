/* SPDX-License-Identifier: ISC */
#include <time.h>
#include <stdio.h>
#include <string.h>
static int leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
struct tm *gmtime_r(const time_t *p,struct tm *t){if(!p||!t||*p<0||*p>INT64_C(7258118399)){errno=EOVERFLOW;return 0;}long d=*p/86400,s=*p%86400;int y=1970;*t=(struct tm){0};t->tm_wday=(int)((d+4)%7);t->tm_hour=(int)(s/3600);t->tm_min=(int)(s/60%60);t->tm_sec=(int)(s%60);
    while(d>=365+leap(y)){d-=365+leap(y);++y;}t->tm_year=y-1900;t->tm_yday=(int)d;static const int md[]={31,28,31,30,31,30,31,31,30,31,30,31};int m=0;while(d>=md[m]+(m==1&&leap(y))){d-=md[m]+(m==1&&leap(y));++m;}t->tm_mon=m;t->tm_mday=(int)d+1;return t;}
struct tm *gmtime(const time_t *p){static struct tm t;return gmtime_r(p,&t);}struct tm *localtime(const time_t *p){return gmtime(p);}struct tm *localtime_r(const time_t *p,struct tm *t){return gmtime_r(p,t);}
size_t strftime(char *p,size_t n,const char *fmt,const struct tm *t){static const char *const wd[]={"Sun","Mon","Tue","Wed","Thu","Fri","Sat"},*const mo[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};size_t used=0;if(!n||t->tm_wday<0||t->tm_wday>6||t->tm_mon<0||t->tm_mon>11)return 0;
    for(;*fmt;++fmt){char b[64];const char *s=b;if(*fmt!='%'){b[0]=*fmt;b[1]=0;}else {if(!*++fmt)return 0;int h=t->tm_hour%12?t->tm_hour%12:12;switch(*fmt){
        case '%':s="%";break;case 'a':s=wd[t->tm_wday];break;case 'b':s=mo[t->tm_mon];break;case 'd':snprintf(b,sizeof(b),"%02d",t->tm_mday);break;
        case 'e':snprintf(b,sizeof(b),"%2d",t->tm_mday);break;case 'Y':snprintf(b,sizeof(b),"%04d",t->tm_year+1900);break;case 'y':snprintf(b,sizeof(b),"%02d",(t->tm_year+1900)%100);break;
        case 'm':snprintf(b,sizeof(b),"%02d",t->tm_mon+1);break;case 'H':snprintf(b,sizeof(b),"%02d",t->tm_hour);break;case 'M':snprintf(b,sizeof(b),"%02d",t->tm_min);break;case 'S':snprintf(b,sizeof(b),"%02d",t->tm_sec);break;
        case 'I':snprintf(b,sizeof(b),"%02d",h);break;case 'l':snprintf(b,sizeof(b),"%2d",h);break;case 'p':s=t->tm_hour<12?"AM":"PM";break;
        case 'T':snprintf(b,sizeof(b),"%02d:%02d:%02d",t->tm_hour,t->tm_min,t->tm_sec);break;case 'R':snprintf(b,sizeof(b),"%02d:%02d",t->tm_hour,t->tm_min);break;case 'r':snprintf(b,sizeof(b),"%02d:%02d:%02d %s",h,t->tm_min,t->tm_sec,t->tm_hour<12?"AM":"PM");break;
        case 'F':snprintf(b,sizeof(b),"%04d-%02d-%02d",t->tm_year+1900,t->tm_mon+1,t->tm_mday);break;case 'Z':s="UTC";break;case 'z':s="+0000";break;default:return 0;}}
        size_t k=strlen(s);if(k>=n-used)return 0;memcpy(p+used,s,k);used+=k;}p[used]=0;return used;}
unsigned sleep(unsigned n){struct timespec t={n,0},r={0,0};if(!nanosleep(&t,&r))return 0;return r.tv_sec+(r.tv_nsec!=0);}
char *ctime(const time_t *p){static char buf[32];struct tm *t=localtime(p);if(!t||!strftime(buf,sizeof buf,"%a %b %d %H:%M:%S %Y\n",t))return 0;return buf;}
