/* SPDX-License-Identifier: ISC */
#include "user.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void le(uint8_t *p,uint64_t v,unsigned n) {for(unsigned i=0;i<n;++i) p[i]=(uint8_t)(v>>(8*i));}
int main(int argc,char **argv) {
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);
    static uint8_t b[2*1024*1024+1],copy[2*1024*1024+1];size_t n=fread(b,1,sizeof(b),f);assert(feof(f));fclose(f);
    struct user_image im;assert(elf_user_parse(b,n,&im));assert(im.count==2 && im.entry==USER_BASE);
    for(size_t i=0;i<64;++i) assert(!elf_user_parse(b,i,&im));
    memcpy(copy,b,n);copy[4]=1;assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+18,3,2);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+32,UINT64_MAX,8);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+24,USER_STACK,8);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+68,7,4);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+80,USER_BASE-4096,8);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+96,UINT64_MAX,8);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+104,UINT64_MAX,8);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+136,USER_BASE,8);assert(!elf_user_parse(copy,n,&im));
    memcpy(copy,b,n);le(copy+120,3,4);assert(!elf_user_parse(copy,n,&im));
    puts("elf: native executable, truncation, architecture, overflow, W^X, entry, overlap and interpreter rejection PASS");
}
