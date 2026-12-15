/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
struct display_driver {
    const char *name;
    int (*attach)(const struct boot_info *,struct fb_mode *);
};
static const struct display_driver drivers[]={
    {"GM45",gm45_attach},
};
const char *display_attach(const struct boot_info *info,struct fb_mode *fb){
    unsigned policy=info->reserved[1];
    if(policy==P9_DISPLAY_TEXT)return 0;
    if(policy==P9_DISPLAY_AUTO || policy==P9_DISPLAY_NATIVE){
        for(unsigned i=0;i<sizeof(drivers)/sizeof(drivers[0]);++i){
            struct fb_mode candidate=*fb;
            if(drivers[i].attach(info,&candidate)){*fb=candidate;return drivers[i].name;}
        }
    }
    return fb_attach(fb)?"VBE":0;
}
