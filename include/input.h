/* SPDX-License-Identifier: ISC */
#ifndef P9_INPUT_H
#define P9_INPUT_H
#include "display.h"
struct ps2_decode {unsigned extended,skip,count;uint8_t packet[3];};
int ps2_decode_byte(struct ps2_decode *,unsigned,unsigned,struct p9_input *);
int ps2_graphics_start(void);
void ps2_graphics_stop(void);
int ps2_graphics_event(struct p9_input *);
#endif
