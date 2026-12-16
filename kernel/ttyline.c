/* SPDX-License-Identifier: ISC */
#include "ttyline.h"
void tty_flush(struct ttyline *t){t->head=t->count=t->used=t->eof=0;}
void tty_init(struct ttyline *t,int canonical){
    tty_flush(t);t->sid=t->fg=0;t->attr=(struct termios){.c_iflag=ICRNL,.c_oflag=canonical?OPOST|ONLCR:0,.c_cflag=CREAD|CS8,.c_lflag=canonical?ICANON|ECHO|ECHOE|ISIG:0,.c_cc={4,127,21,1,0,3,28,26},.c_ispeed=B38400,.c_ospeed=B38400};
    t->win=(struct winsize){25,80,0,0};
}
int tty_set(struct ttyline *t,const struct termios *a,int flush){
    if((a->c_iflag&~(ICRNL|INLCR))||(a->c_oflag&~(OPOST|ONLCR))||(a->c_cflag&~(CREAD|CS8))||(a->c_lflag&~(ICANON|ECHO|ECHOE|ISIG))||a->c_cc[VMIN]>1||a->c_cc[VTIME])return 0;
    if(!flush && ((a->c_lflag^t->attr.c_lflag)&ICANON) && (t->used||t->count||t->eof))return 0;
    if(flush)tty_flush(t);
    t->attr=*a;return 1;
}
static void push(struct ttyline *t,uint8_t c,int end){unsigned i=(t->head+t->count++)%TTY_CAP;t->data[i]=c;t->ends[i]=(uint8_t)end;}
/* Never interpret echoed input as terminal escape sequences. */
static int control_echo(uint8_t c){return c<32 || c==127;}
int tty_input(struct ttyline *t,uint8_t c,uint8_t echo[TTY_ECHO_MAX],unsigned *n){
    *n=0;if(t->eof)return 0;
    if(c=='\r' && (t->attr.c_iflag&ICRNL))c='\n';
    else if(c=='\n'&&(t->attr.c_iflag&INLCR))c='\r';
    unsigned flags=t->attr.c_lflag;
    if(!(flags&ICANON)){if(t->count==TTY_CAP)return 0;push(t,c,0);}
    else if(c==t->attr.c_cc[VERASE] || c==8){if(t->used){unsigned width=control_echo(t->line[--t->used])?2:1;if((flags&(ECHO|ECHOE))==(ECHO|ECHOE)){for(unsigned i=0;i<width;++i){echo[3*i]=8;echo[3*i+1]=' ';echo[3*i+2]=8;}*n=3*width;}}return 1;}
    else if(c==t->attr.c_cc[VKILL]){t->used=0;return 1;}
    else if(c=='\n'||c==t->attr.c_cc[VEOF]){
        unsigned newline=c=='\n',len=t->used+newline;if(len>TTY_CAP-t->count)return 0;
        if(!len)t->eof=1;
        else {for(unsigned i=0;i<t->used;++i)push(t,t->line[i],!newline && i+1==t->used);if(newline)push(t,c,1);}
        t->used=0;if(!newline)return 1;
    }else {if(t->used==TTY_LINE-1)return 1;t->line[t->used++]=c;}
    if(flags&ECHO){
        if(c=='\n'){echo[0]=c;*n=1;if((t->attr.c_oflag&(OPOST|ONLCR))==(OPOST|ONLCR)){echo[0]='\r';echo[1]='\n';*n=2;}}
        else if(control_echo(c)){echo[0]='^';echo[1]=c==127?'?':(uint8_t)(c+'@');*n=2;}
        else {echo[0]=c;*n=1;}
    }
    return 1;
}
int tty_ready(const struct ttyline *t){return t->count||t->eof;}
size_t tty_read(struct ttyline *t,uint8_t *p,size_t n){
    size_t i=0;while(i<n && t->count){unsigned end=t->ends[t->head];p[i++]=t->data[t->head];t->head=(t->head+1)%TTY_CAP;--t->count;if(end && (t->attr.c_lflag&ICANON))break;}
    if(!i && n && t->eof)t->eof=0;
    return i;
}
