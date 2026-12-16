/* SPDX-License-Identifier: ISC */
#ifndef P9_FB_H
#define P9_FB_H
#include <stdint.h>
#include <stddef.h>
#include "display.h"
struct fb_mode {
    uint64_t base, bytes;
    unsigned width, height, pitch, depth;
    unsigned red, green, blue;
};
int fb_parse(const uint8_t *, struct fb_mode *);
struct boot_info;
const char *display_attach(const struct boot_info *,struct fb_mode *);
int gm45_attach(const struct boot_info *,struct fb_mode *);
int fb_attach(const struct fb_mode *);
void fb_put(char);
void fb_boot_palette(int);
int fb_active(void);
int fb_cursor_application(void);
int fb_keypad_application(void);
int fb_reply_get(void);
int fb_info(struct p9_fbinfo *);
int fb_claim(unsigned);
int fb_owned(unsigned);
int fb_release(unsigned);
int fb_span(unsigned,uint64_t,const uint32_t *,unsigned);
int fb_rect(unsigned,const struct p9_fbrect *,const uint32_t *);
#endif
