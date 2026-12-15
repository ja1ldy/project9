/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned calls,vbe,good,vgood;
int gm45_attach(const struct boot_info *i,struct fb_mode *m){(void)i;++calls;m->width=1366;return good;}
int fb_attach(const struct fb_mode *m){++vbe;assert(m->width==1024);return vgood;}
int main(void){
    struct boot_info i={0};struct fb_mode f={.width=1024};
    good=1;vgood=1;assert(!strcmp(display_attach(&i,&f),"GM45") && f.width==1366 && calls==1 && !vbe);
    good=0;f.width=1024;assert(!strcmp(display_attach(&i,&f),"VBE") && f.width==1024 && calls==2 && vbe==1);
    i.reserved[1]=P9_DISPLAY_VBE;assert(!strcmp(display_attach(&i,&f),"VBE") && calls==2 && vbe==2);
    i.reserved[1]=P9_DISPLAY_TEXT;assert(!display_attach(&i,&f) && calls==2 && vbe==2);
    i.reserved[1]=P9_DISPLAY_NATIVE;vgood=0;assert(!display_attach(&i,&f) && calls==3 && vbe==3);
    assert(!p9_installed_root_write(0,0,0)&&p9_installed_root_write(0,P9_BOOT_WRITE_ROOT,0));
    assert(p9_installed_root_write(0,0,1)&&!p9_installed_root_write(1,P9_BOOT_WRITE_ROOT,1)&&!p9_installed_root_write(2,P9_BOOT_WRITE_ROOT,1));
    puts("display: auto probe fallback forced vbe and text passed");return 0;
}
