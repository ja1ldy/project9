/* SPDX-License-Identifier: ISC */
#include <time.h>
#include <stdio.h>
#include <string.h>
int p9_errno;
#define CHECK(x) do{if(!(x)){puts("calendar: failed: " #x);return 1;}}while(0)
int main(void){time_t t=0;struct tm tm;char b[64];CHECK(gmtime_r(&t,&tm)==&tm&&tm.tm_wday==4&&tm.tm_year==70&&tm.tm_mon==0&&tm.tm_mday==1);
    t=1709164800;CHECK(gmtime_r(&t,&tm)==&tm&&tm.tm_year==124&&tm.tm_mon==1&&tm.tm_mday==29&&tm.tm_yday==59);CHECK(strftime(b,sizeof(b),"%a %F %T %z",&tm)==29&&!strcmp(b,"Thu 2024-02-29 00:00:00 +0000"));
    CHECK(strftime(b,4,"%F",&tm)==0);t=-1;CHECK(!gmtime_r(&t,&tm));puts("calendar: UTC epoch leap day formatting and range checks PASS");return 0;}
