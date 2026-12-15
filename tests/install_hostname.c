/* SPDX-License-Identifier: ISC */
#include "../usr/sbin/ffs/install_hostname.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    assert(hostname_valid(INSTALL_HOSTNAME)&&hostname_valid("sl510.local")&&hostname_valid("a-1"));
    assert(!hostname_valid("")&&!hostname_valid(".a")&&!hostname_valid("a.")&&!hostname_valid("a..b")&&!hostname_valid("-a")&&!hostname_valid("a-")&&!hostname_valid("a/b")&&!hostname_valid("a b"));
    char label[65];memset(label,'a',64);label[64]=0;assert(!hostname_valid(label));label[63]=0;assert(hostname_valid(label));
    puts("installer hostname: valid labels and bounds passed");return 0;
}
