/* SPDX-License-Identifier: ISC */
#ifndef P9_DISPLAY_LIBC_H
#define P9_DISPLAY_LIBC_H
#include <p9libc.h>
#include <display.h>
int p9_fb_info(struct p9_fbinfo *);
int p9_fb_claim(void); /* 0 keyboard, 1 keyboard and mouse */
int p9_fb_release(void);
ssize_t p9_fb_span(uint64_t,const uint32_t *,size_t);
int p9_fb_rect(const struct p9_fbrect *);
int p9_input_poll(struct p9_input *);
#endif
