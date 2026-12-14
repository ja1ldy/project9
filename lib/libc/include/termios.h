/* SPDX-License-Identifier: ISC */
#ifndef P9_TERMIOS_H
#define P9_TERMIOS_H
#include <p9tty.h>
int tcgetattr(int,struct termios *);
int tcsetattr(int,int,const struct termios *);
int tcflush(int,int);
void cfmakeraw(struct termios *);
speed_t cfgetispeed(const struct termios *);
speed_t cfgetospeed(const struct termios *);
int cfsetispeed(struct termios *,speed_t);
int cfsetospeed(struct termios *,speed_t);
#endif
