/* SPDX-License-Identifier: ISC */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
int shell_main(void) {
    unsigned char *a=malloc(1024),*b=calloc(64,16);if(!a || !b || (uintptr_t)a%16 || (uintptr_t)b%16)return 1;
    for(unsigned i=0;i<1024;++i)if(b[i])return 2;
    memset(a,0xa5,1024);a=realloc(a,2048);if(!a)return 3;
    for(unsigned i=0;i<1024;++i)if(a[i]!=0xa5)return 4;
    memmove(a+1,a,1023);if(a[1023]!=0xa5)return 5;
    free(b);free(a);a=malloc(30000);if(!a)return 6;free(a);
    volatile size_t large=SIZE_MAX;if(calloc(large,2) || errno!=ENOMEM)return 7;
    if(strcmp("abc","abc") || strncmp("abc","abd",2) || strlen("abc")!=3 || !strchr("abc",'c'))return 8;
    return puts("libcguest: allocation coalescing overflow strings and stdio PASS")<0;
}
