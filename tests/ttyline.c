/* SPDX-License-Identifier: ISC */
#include "ttyline.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(struct ttyline *t,uint8_t c){uint8_t echo[TTY_ECHO_MAX];unsigned n;assert(tty_input(t,c,echo,&n));}
int main(void){struct ttyline t;uint8_t buf[1024],e[TTY_ECHO_MAX];unsigned n;
    tty_init(&t,1);assert((t.attr.c_lflag&ISIG)&&t.attr.c_cc[VINTR]==3&&t.attr.c_cc[VSUSP]==26);put(&t,'a');put(&t,'b');assert(!tty_ready(&t));assert(tty_input(&t,127,e,&n)&&n==3&&!memcmp(e,"\b \b",3));put(&t,'c');assert(tty_input(&t,'\r',e,&n)&&n==2&&!memcmp(e,"\r\n",2));
    put(&t,'z');put(&t,'\n');assert(tty_read(&t,buf,sizeof(buf))==3&&!memcmp(buf,"ac\n",3));assert(tty_read(&t,buf,sizeof(buf))==2&&!memcmp(buf,"z\n",2));
    put(&t,'x');put(&t,4);put(&t,'y');put(&t,'\n');assert(tty_read(&t,buf,sizeof(buf))==1&&buf[0]=='x');assert(tty_read(&t,buf,sizeof(buf))==2&&!memcmp(buf,"y\n",2));
    put(&t,4);assert(tty_ready(&t));assert(!tty_input(&t,'q',e,&n));assert(tty_read(&t,buf,sizeof(buf))==0&&!tty_ready(&t));
    put(&t,'a');put(&t,21);put(&t,'b');put(&t,'\n');assert(tty_read(&t,buf,sizeof(buf))==2&&!memcmp(buf,"b\n",2));
    assert(tty_input(&t,27,e,&n)&&n==2&&!memcmp(e,"^[",2));
    assert(tty_input(&t,127,e,&n)&&n==6&&!memcmp(e,"\b \b\b \b",6));
    assert(tty_input(&t,'\n',e,&n)&&tty_read(&t,buf,sizeof(buf))==1&&buf[0]=='\n');
    struct termios a=t.attr;a.c_lflag=0;a.c_iflag=0;a.c_oflag=0;put(&t,'p');assert(!tty_set(&t,&a,0));assert(tty_set(&t,&a,1));
    for(unsigned i=0;i<TTY_CAP;++i)put(&t,(uint8_t)i);
    assert(!tty_input(&t,5,e,&n));assert(tty_read(&t,buf,17)==17);for(unsigned i=0;i<17;++i)put(&t,(uint8_t)(i+1));
    assert(tty_read(&t,buf,sizeof(buf))==TTY_CAP);for(unsigned i=0;i<TTY_CAP-17;++i)assert(buf[i]==(uint8_t)(i+17));for(unsigned i=0;i<17;++i)assert(buf[TTY_CAP-17+i]==i+1);
    a.c_lflag=ISIG;assert(tty_set(&t,&a,1));a.c_lflag=0x80000000u;assert(!tty_set(&t,&a,1));a.c_lflag=0;a.c_cc[VTIME]=1;assert(!tty_set(&t,&a,1));
    puts("ttyline: canonical editing, EOF, line boundaries, echo, raw bytes, ring wrap, flush and unsupported flags PASS");return 0;
}
