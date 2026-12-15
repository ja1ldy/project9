/* SPDX-License-Identifier: ISC */
#ifndef P9_TTYLINE_H
#define P9_TTYLINE_H
#include "p9tty.h"
#include <stddef.h>
#define TTY_CAP 1024u
#define TTY_LINE 256u
#define TTY_ECHO_MAX 6u
struct ttyline {
    struct termios attr;struct winsize win;
    unsigned head,count,used,eof,sid,fg;
    uint8_t data[TTY_CAP],ends[TTY_CAP],line[TTY_LINE];
};
void tty_init(struct ttyline *,int);
void tty_flush(struct ttyline *);
int tty_set(struct ttyline *,const struct termios *,int);
int tty_input(struct ttyline *,uint8_t,uint8_t [TTY_ECHO_MAX],unsigned *);
int tty_ready(const struct ttyline *);
size_t tty_read(struct ttyline *,uint8_t *,size_t);
#endif
