/* SPDX-License-Identifier: ISC */
#ifndef P9_PTY_H
#define P9_PTY_H
#include <termios.h>
int openpty(int *,int *,char *,const struct termios *,const struct winsize *);
#endif
