/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <stdio.h>
static int report(const char *s,int code){int fd=open("/dev/console",O_WRONLY);if(fd>=0){write(fd,s,strlen(s));close(fd);}return code;}
int main(void){struct winsize w;struct termios a;const char *term=getenv("TERM"),*display=getenv("DISPLAY");
    if(!isatty(0)||!isatty(1)||!isatty(2)||!term||strncmp(term,"xterm",5)||!display||ioctl(0,TIOCGWINSZ,&w)<0||!w.ws_row||!w.ws_col||tcgetattr(0,&a)<0||!(a.c_lflag&ISIG)||a.c_cc[VINTR]!=3||a.c_cc[VSUSP]!=26||tcgetpgrp(0)!=getpgrp())return report("xtermguest: PTY setup FAILED\n",1);
    int fd=open("/dev/tty",O_RDWR);if(fd<0||!isatty(fd))return report("xtermguest: controlling tty FAILED\n",1);close(fd);
    if(write(1,"native xterm\n",13)!=13)return report("xtermguest: terminal output FAILED\n",1);
    return report("xtermguest: native xterm child PTY termios winsize and session PASS\n",0);
}
