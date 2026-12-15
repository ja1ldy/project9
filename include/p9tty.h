/* SPDX-License-Identifier: ISC */
#ifndef P9_TTY_H
#define P9_TTY_H
#include <stdint.h>
#define NCCS 8
#define ICRNL 1u
#define INLCR 2u
#define OPOST 1u
#define ONLCR 2u
#define ICANON 1u
#define ECHO 2u
#define ECHOE 4u
#define ISIG 8u
#define CREAD 1u
#define CS8 2u
#define VEOF 0
#define VERASE 1
#define VKILL 2
#define VMIN 3
#define VTIME 4
#define VINTR 5
#define VQUIT 6
#define VSUSP 7
#define TCSANOW 0
#define TCSADRAIN 1
#define TCSAFLUSH 2
#define TCIFLUSH 0
#define TCOFLUSH 1
#define TCIOFLUSH 2
#define B38400 38400u
#define TIOCGWINSZ 0x5413u
#define TIOCSWINSZ 0x5414u
#define P9_TTY_GET 1u
#define P9_TTY_SET 2u
#define P9_TTY_SETFLUSH 3u
#define P9_TTY_GETWIN 4u
#define P9_TTY_SETWIN 5u
#define P9_TTY_FLUSHIN 6u
#define P9_TTY_CTTY 7u
#define P9_TTY_GETPGRP 8u
#define P9_TTY_SETPGRP 9u
#define P9_TTY_SETDRAIN 10u
#define TIOCSCTTY 0x540eu
typedef uint32_t tcflag_t;
typedef uint32_t speed_t;
typedef unsigned char cc_t;
struct termios {tcflag_t c_iflag,c_oflag,c_cflag,c_lflag;cc_t c_cc[NCCS];speed_t c_ispeed,c_ospeed;};
struct winsize {uint16_t ws_row,ws_col,ws_xpixel,ws_ypixel;};
#endif
