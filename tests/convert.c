/* SPDX-License-Identifier: ISC */
#include "stdlib.h"
#include "p9libc.h"
#include <limits.h>
#include <assert.h>
#include <stdio.h>
int p9_errno;
int main(void){char *end;assert(strtol(" -0x2a!",&end,0)==-42&&*end=='!');assert(strtol("077",&end,0)==63&&!*end);assert(strtol("-9223372036854775808",&end,10)==LONG_MIN&&!*end);p9_errno=0;assert(strtoll("9223372036854775808",&end,10)==LLONG_MAX&&p9_errno==ERANGE);p9_errno=0;assert(strtoull("-18446744073709551616",&end,10)==ULLONG_MAX&&p9_errno==ERANGE);const char *s="  -xyz";assert(!strtol(s,&end,10)&&end==s);puts("libc: integer conversion bases boundaries overflow and end pointers PASS");return 0;}
