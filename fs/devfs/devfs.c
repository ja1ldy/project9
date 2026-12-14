/* SPDX-License-Identifier: ISC */
#include "devfs.h"
static int same(const char *a,const char *b) {while(*a && *a==*b){++a;++b;}return *a==*b;}
unsigned devfs_lookup(const char *path) {
    if(same(path,"/dev"))return DEV_DIR;
    if(same(path,"/dev/null"))return DEV_NULL_NODE;
    if(same(path,"/dev/zero"))return DEV_ZERO_NODE;
    if(same(path,"/dev/console"))return DEV_CONSOLE_NODE;
    if(same(path,"/dev/tty"))return DEV_TTY_NODE;
    return DEV_NONE;
}
int devfs_next(uint64_t *offset,struct fsdent *dent) {
    static const char *const names[]={".","..","null","zero","console","tty"};
    if(*offset>=sizeof(names)/sizeof(names[0]))return 0;
    const char *name=names[*offset];*dent=(struct fsdent){.ino=(uint32_t)(*offset+1)};
    for(unsigned i=0;(dent->name[i]=name[i]);++i){}
    ++*offset;return 1;
}
