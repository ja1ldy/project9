/* SPDX-License-Identifier: ISC */
#ifndef P9_TERM_H
#define P9_TERM_H
struct term {unsigned state,a,b,second,ignore;};
/* keep terminal bell as a control byte on the serial console */
static inline char term_console_byte(unsigned char c) {
    return c==7 || c==8 || c==10 || c==13 || c==27 || (c>=32 && c<127)?(char)c:(c==9?' ':'?');
}
/* returns 0 for ordinary character, 1 for consumed, 2 for complete CSI */
static inline int term_byte(struct term *t,unsigned c) {
    /* silent local bell; do not move the cursor or interrupt a CSI */
    if(c==7)return 1;
    if(c==27) {*t=(struct term){1,0,0,0,0};return 1;}
    if(!t->state)return 0;
    if(t->state==1) {t->state=c=='['?2:0;return 1;}
    if(c>='0' && c<='9') {unsigned *n=t->second?&t->b:&t->a;if(*n<1000)*n=*n*10+c-'0';return 1;}
    if(c==';') {if(t->second)t->ignore=1;t->second=1;return 1;}
    if(c>=0x40 && c<=0x7e) {t->state=0;return t->ignore?1:2;}
    if(c<0x20) {t->state=0;return 0;}
    t->ignore=1;return 1;
}
static inline unsigned term_min(unsigned a,unsigned b) {return a<b?a:b;}
static inline void term_move(struct term *t,unsigned c,unsigned *row,unsigned *col,unsigned rows,unsigned cols) {
    unsigned n=t->a?t->a:1;
    switch(c) {
    case 'A': *row=n>*row?0:*row-n;break;
    case 'B': *row=term_min(*row+n,rows-1);break;
    case 'C': *col=term_min(*col+n,cols-1);break;
    case 'D': *col=n>*col?0:*col-n;break;
    case 'H':case 'f': *row=term_min(n-1,rows-1);*col=term_min(t->b?t->b-1:0,cols-1);break;
    }
}
static inline int term_erase(struct term *t,unsigned c,unsigned y,unsigned x,unsigned row,unsigned col) {
    if(c=='J') return t->a==2 || (t->a==0 && (y>row || (y==row && x>=col))) || (t->a==1 && (y<row || (y==row && x<=col)));
    if(c=='K' && y==row) return t->a==2 || (t->a==0 && x>=col) || (t->a==1 && x<=col);
    return 0;
}
#endif
