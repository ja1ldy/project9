/* SPDX-License-Identifier: ISC */
#ifndef P9_DISPLAY_H
#define P9_DISPLAY_H
#include <stdint.h>
/* Pixels passed by clients are 0x00RRGGBB, independent of the hardware layout. */
struct p9_fbinfo {uint32_t width,height,pitch,depth,red,green,blue;};
/* Bounded RGB888 rectangle; stride is in pixels, not bytes. */
struct p9_fbrect {uint32_t x,y,width,height,stride;uint32_t reserved;uint64_t pixels;};
#define P9_FB_RECT_ROWS 32u
#define P9_FB_RECT_WIDTH 2048u
enum {P9_INPUT_KEY=1,P9_INPUT_POINTER=2};
/* key code: set 1, bit 8 = E0; value: 1 press, 0 release.
 * pointer code: button mask (left/right/middle), dx/dy in screen coordinates. */
struct p9_input {uint32_t type,code,value;int32_t dx,dy;};
#endif
