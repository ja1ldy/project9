/* SPDX-License-Identifier: ISC */
#include "devfs.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    assert(devfs_lookup("/dev")==DEV_DIR && devfs_lookup("/dev/null")==DEV_NULL_NODE);
    assert(devfs_lookup("/dev/zero")==DEV_ZERO_NODE && devfs_lookup("/dev/console")==DEV_CONSOLE_NODE && devfs_lookup("/dev/tty")==DEV_CONSOLE_NODE);
    assert(devfs_lookup("/dev/null/x")==DEV_NONE && devfs_lookup("/dev/unknown")==DEV_NONE);
    uint64_t off=0;struct fsdent d;const char *names[]={".","..","null","zero","console","tty"};
    for(unsigned i=0;i<6;++i)assert(devfs_next(&off,&d)==1 && !strcmp(d.name,names[i]) && d.ino==i+1);
    assert(!devfs_next(&off,&d));off=UINT64_MAX;assert(!devfs_next(&off,&d));puts("devfs: lookup and enumeration PASS");
}
