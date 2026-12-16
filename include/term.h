/* SPDX-License-Identifier: ISC */
#ifndef P9_TERM_H
#define P9_TERM_H
struct term {
    unsigned state,a,b,second,ignore,private_mode,nparams,params[8];
    unsigned saved_row,saved_col,saved_attr,top,bottom,hidden,nowrap,origin,attr,base;
    unsigned g0,g1,shift,application,reverse,saved_reverse;
    unsigned insert,newline,keypad,saved_g0,saved_g1,saved_shift,saved_origin,saved_nowrap;
    unsigned char tabs[32],reply[128];unsigned reply_at,reply_len;
};
static inline void term_init(struct term *t,unsigned base) {
    *t=(struct term){.attr=base,.base=base,.saved_attr=base,.newline=1};
    for(unsigned i=1;i<sizeof(t->tabs);++i)t->tabs[i]=1;
}
static inline void term_tab_set(struct term *t,unsigned col,int set){if(col<256){unsigned mask=1u<<(col%8);if(set)t->tabs[col/8]|=mask;else t->tabs[col/8]&=(unsigned char)~mask;}}
static inline unsigned term_tab(const struct term *t,unsigned col,unsigned cols,int backwards){
    if(backwards){while(col){--col;if(col<256&&(t->tabs[col/8]&(1u<<(col%8))))break;}}
    else while(col+1<cols){++col;if(col<256&&(t->tabs[col/8]&(1u<<(col%8))))break;}
    return col;
}
static inline void term_reply(struct term *t,const char *s){
    unsigned n=0;while(s[n])++n;
    unsigned left=t->reply_len-t->reply_at;
    if(n>sizeof(t->reply)-left)return;
    for(unsigned i=0;i<left;++i)t->reply[i]=t->reply[t->reply_at+i];
    t->reply_at=0;t->reply_len=left;while(*s)t->reply[t->reply_len++]=(unsigned char)*s++;
}
static inline int term_reply_get(struct term *t){return t->reply_at<t->reply_len?t->reply[t->reply_at++]:-1;}
static inline unsigned term_decimal(char *s,unsigned n){char b[10];unsigned i=0,k=0;do{b[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)s[k++]=b[--i];return k;}
static inline void term_report(struct term *t,unsigned row,unsigned col){
    char s[32]="\033[";unsigned n=2;n+=term_decimal(s+n,row+1);s[n++]=';';n+=term_decimal(s+n,col+1);s[n++]='R';s[n]=0;term_reply(t,s);
}

static inline char term_console_byte(unsigned char c) {
    return c==0 || c==24 || c==26 || c==127 || c==7 || c==8 || c==9 || c==10 || c==11 || c==12 || c==13 || c==14 || c==15 || c==27 || (c>=32 && c<127)?(char)c:'?';
}
// return one for consumed input and two for a terminal operation
static inline int term_byte(struct term *t,unsigned c) {
    if(c==7 || c==0 || c==127)return 1;
    if(c==24||c==26){t->state=0;return 1;}
    if(c==14 || c==15){t->shift=c==14;return 1;}
    if(c==27){t->state=1;t->a=t->b=t->second=t->ignore=t->private_mode=0;t->nparams=1;for(unsigned i=0;i<8;++i)t->params[i]=0;return 1;}
    if(!t->state)return 0;
    if(t->state==5){t->state=0;return 1;}
    if(t->state==3 || t->state==4){if(t->state==3)t->g0=c=='0';else t->g1=c=='0';t->state=0;return 1;}
    if(t->state==1){
        if(c=='['){t->state=2;return 1;}
        if(c=='#'){t->state=5;return 1;}
        if(c=='(' || c==')'){t->state=c=='('?3:4;return 1;}
        t->state=0;t->private_mode=2;
        return c=='7'||c=='8'||c=='D'||c=='E'||c=='M'||c=='c'||c=='H'||c=='='||c=='>'||c=='Z'?2:1;
    }
    if(c=='?' && !t->a && t->nparams==1){t->private_mode=1;return 1;}
    if(c>='0' && c<='9'){unsigned *n=&t->params[t->nparams-1];if(*n<1000)*n=*n*10+c-'0';t->a=t->params[0];t->b=t->params[1];return 1;}
    if(c==';'){if(t->nparams==8)t->ignore=1;else ++t->nparams;t->second=1;return 1;}
    if(c>=0x40 && c<=0x7e){t->state=0;return t->ignore?1:2;}
    if(c<0x20)return 0;
    t->ignore=1;return 1;
}
static inline unsigned term_min(unsigned a,unsigned b){return a<b?a:b;}
static inline unsigned term_bottom(const struct term *t,unsigned rows){return t->bottom?t->bottom:rows-1;}
static inline unsigned term_color(unsigned n){static const unsigned ansi[8]={0,4,2,6,1,5,3,7};return ansi[n&7];}
static inline void term_sgr(struct term *t){
    for(unsigned i=0;i<t->nparams;++i){unsigned n=t->params[i];
        if(!n){t->attr=t->base;t->reverse=0;}
        else if(n==1)t->attr|=8;
        else if(n==22)t->attr&=~8u;
        else if(n==7)t->reverse=1;
        else if(n==27)t->reverse=0;
        else if(n>=30&&n<=37)t->attr=(t->attr&0xf8)|term_color(n-30);
        else if(n>=40&&n<=47)t->attr=(t->attr&15)|(term_color(n-40)<<4);
        else if(n==39)t->attr=(t->attr&0xf0)|(t->base&15);
        else if(n==49)t->attr=(t->attr&15)|(t->base&0x70);
    }
}
static inline unsigned term_attr(const struct term *t){return t->reverse?((t->attr&7)<<4)|((t->attr>>4)&7):t->attr;}
// return one for a forward scroll and minus one for a reverse scroll
static inline int term_index(struct term *t,unsigned *row,unsigned rows,int reverse){
    unsigned bottom=term_bottom(t,rows);
    if(reverse){if(*row==t->top)return -1;if(*row)--*row;}
    else {if(*row==bottom)return 1;if(*row+1<rows)++*row;}
    return 0;
}
static inline int term_move(struct term *t,unsigned c,unsigned *row,unsigned *col,unsigned rows,unsigned cols){
    unsigned n=t->a?t->a:1,top=t->origin?t->top:0,bottom=t->origin?term_bottom(t,rows):rows-1;
    if(t->private_mode==2){
        if(c=='7'){t->saved_row=*row;t->saved_col=*col;t->saved_attr=t->attr;t->saved_reverse=t->reverse;t->saved_g0=t->g0;t->saved_g1=t->g1;t->saved_shift=t->shift;t->saved_origin=t->origin;t->saved_nowrap=t->nowrap;}
        else if(c=='8'){*row=term_min(t->saved_row,rows-1);*col=term_min(t->saved_col,cols-1);t->attr=t->saved_attr;t->reverse=t->saved_reverse;t->g0=t->saved_g0;t->g1=t->saved_g1;t->shift=t->saved_shift;t->origin=t->saved_origin;t->nowrap=t->saved_nowrap;}
        else if(c=='D'||c=='E'||c=='M'){if(c=='E')*col=0;return term_index(t,row,rows,c=='M');}
        else if(c=='H')term_tab_set(t,*col,1);
        else if(c=='='||c=='>')t->keypad=c=='=';
        else if(c=='Z')term_reply(t,"\033[?1;0c");
        else if(c=='c'){term_init(t,t->base);t->private_mode=2;*row=*col=0;}
        return 0;
    }
    if(t->private_mode==1){
        if(c=='h'||c=='l')for(unsigned i=0;i<t->nparams;++i){unsigned p=t->params[i];if(p==1)t->application=c=='h';else if(p==25)t->hidden=c=='l';else if(p==7)t->nowrap=c=='l';else if(p==6){t->origin=c=='h';*row=t->origin?t->top:0;*col=0;}}
        return 0;
    }
    switch(c){
    case 'A': *row=*row<top||n>*row-top?top:*row-n;break;
    case 'B': *row=term_min(*row+n,bottom);break;
    case 'C': *col=term_min(*col+n,cols-1);break;
    case 'D': *col=n>*col?0:*col-n;break;
    case 'G': *col=term_min(n-1,cols-1);break;
    case 'd': *row=term_min(top+n-1,bottom);break;
    case 'H':case 'f': *row=term_min(top+n-1,bottom);*col=term_min(t->b?t->b-1:0,cols-1);break;
    case 's': t->saved_row=*row;t->saved_col=*col;t->saved_attr=t->attr;t->saved_reverse=t->reverse;break;
    case 'u': *row=term_min(t->saved_row,rows-1);*col=term_min(t->saved_col,cols-1);t->attr=t->saved_attr;t->reverse=t->saved_reverse;break;
    case 'm': term_sgr(t);break;
    case 'h':case 'l':for(unsigned i=0;i<t->nparams;++i){if(t->params[i]==4)t->insert=c=='h';else if(t->params[i]==20)t->newline=c=='h';}break;
    case 'I':case 'Z':for(unsigned i=0;i<n&&i<cols;++i)*col=term_tab(t,*col,cols,c=='Z');break;
    case 'g':if(t->a==0)term_tab_set(t,*col,0);else if(t->a==3)for(unsigned i=0;i<sizeof(t->tabs);++i)t->tabs[i]=0;break;
    case 'c':if(!t->a)term_reply(t,"\033[?1;0c");break;
    case 'n':if(t->a==5)term_reply(t,"\033[0n");else if(t->a==6)term_report(t,*row-(t->origin&&*row>=t->top?t->top:0),*col);break;
    case 'r': {unsigned end=t->b?t->b:rows;if(n<end&&end<=rows){t->top=n-1;t->bottom=end-1;*row=t->origin?t->top:0;*col=0;}break;}
    }
    return 0;
}
static inline int term_erase(struct term *t,unsigned c,unsigned y,unsigned x,unsigned row,unsigned col){
    if(t->private_mode==2)return c=='c';
    if(t->private_mode)return 0;
    if(c=='J')return t->a==2 || (t->a==0 && (y>row || (y==row && x>=col))) || (t->a==1 && (y<row || (y==row && x<=col)));
    if(c=='X'&&y==row)return x>=col&&x-col<(t->a?t->a:1);
    if(c=='K' && y==row)return t->a==2 || (t->a==0 && x>=col) || (t->a==1 && x<=col);
    return 0;
}
// shared cell editing preserves glyph and attributes in either backend
// a source row equal to rows requests a blank cell
static inline void term_edit(const struct term *t,unsigned c,unsigned row,unsigned col,unsigned rows,unsigned cols,void (*cell)(unsigned,unsigned,unsigned,unsigned)){
    if(t->private_mode)return;
    unsigned n=t->a?t->a:1;
    if(c=='@'||c=='P'){
        n=term_min(n,cols-col);
        if(c=='@'){for(unsigned x=cols;x>col+n;--x)cell(row,x-1,row,x-1-n);for(unsigned x=col;x<col+n;++x)cell(row,x,rows,0);}
        else {for(unsigned x=col;x<cols-n;++x)cell(row,x,row,x+n);for(unsigned x=cols-n;x<cols;++x)cell(row,x,rows,0);}
    }else if(c=='L'||c=='M'||c=='S'||c=='T'){
        unsigned bottom=term_bottom(t,rows);if(c=='S'||c=='T')row=t->top;
        if(row<t->top||row>bottom)return;
        n=term_min(n,bottom-row+1);
        if(c=='L'||c=='T'){for(unsigned y=bottom+1;y>row+n;--y)for(unsigned x=0;x<cols;++x)cell(y-1,x,y-1-n,x);for(unsigned y=row;y<row+n;++y)for(unsigned x=0;x<cols;++x)cell(y,x,rows,0);}
        else {for(unsigned y=row;y+n<=bottom;++y)for(unsigned x=0;x<cols;++x)cell(y,x,y+n,x);for(unsigned y=bottom+1-n;y<=bottom;++y)for(unsigned x=0;x<cols;++x)cell(y,x,rows,0);}
    }
}
static inline unsigned term_glyph(const struct term *t,unsigned c,int vga){
    if(!(t->shift?t->g1:t->g0))return c;
    switch(c){case 'j':return vga?217:'+';case 'k':return vga?191:'+';case 'l':return vga?218:'+';case 'm':return vga?192:'+';case 'n':return vga?197:'+';case 'q':return vga?196:'-';case 't':return vga?195:'+';case 'u':return vga?180:'+';case 'v':return vga?193:'+';case 'w':return vga?194:'+';case 'x':return vga?179:'|';default:return c;}
}
#endif
