/* SPDX-License-Identifier: ISC */
#include "stdio.h"
#include "p9libc.h"
#include "string.h"
#include <assert.h>
#include <limits.h>
int p9_errno;
int main(void){char b[64];assert(snprintf(b,sizeof b,"%#08x %.3s %lld",42,"abcdef",-9223372036854775807LL)==33&&!strcmp(b,"0x00002a abc -9223372036854775807"));assert(snprintf(b,4,"abcdef")==6&&!strcmp(b,"abc"));assert(snprintf(0,0,"%+d",4)==2);assert(snprintf(b,sizeof b,"%#o %#.0o %.0d %*.*s",8,0,0,-5,2,"abc")==12&&!strcmp(b,"010 0  ab   "));assert(snprintf(b,sizeof b,"%ld",LONG_MIN)==20&&!strcmp(b,"-9223372036854775808"));puts("libc: integer formatting, widths, precision, overflow-safe truncation PASS");return 0;}
