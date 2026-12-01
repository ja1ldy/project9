/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../drivers/tty/screen.h"
#define NELEM(a) (sizeof(a)/sizeof((a)[0]))
static char cells[85*32];
static int rows=32,cols=85,x,y,sx,sy,wrap=1,pending;
static void erase(int start,int end) { memset(cells+start,' ',end-start); }
static void displayctl(int cmd,int a,int b)
{
  int pos=y*cols+x, first,last,n;
  if(cmd!=SCREEN_SAVE && cmd!=SCREEN_CURSOR)pending=0;
  switch(cmd){
  case SCREEN_SET: if(a>=0)x=screenbound(a,cols);if(b>=0)y=screenbound(b,rows);break;
  case SCREEN_MOVE: x=screenbound(x+a,cols);y=screenbound(y+b,rows);break;
  case SCREEN_SAVE: sx=x;sy=y;break;
  case SCREEN_RESTORE: x=sx;y=sy;break;
  case SCREEN_CURSOR: break;
  case SCREEN_WRAP: wrap=!!a;break;
  case SCREEN_INSERT_LINES: case SCREEN_DELETE_LINES:
    n=a<rows-y?a:rows-y;first=y*cols;last=rows*cols;
    if(cmd==SCREEN_INSERT_LINES){
      memmove(cells+first+n*cols,cells+first,last-first-n*cols);
      erase(first,first+n*cols);
    }else{
      memmove(cells+first,cells+first+n*cols,last-first-n*cols);
      erase(last-n*cols,last);
    }
    x=0;break;
  case SCREEN_ERASE: erase(pos,pos+(a<cols-x?a:cols-x));break;
  case SCREEN_LINE: case SCREEN_DISPLAY:
    if(a<0||a>2)break;
    first=cmd==SCREEN_LINE?y*cols:0;
    last=cmd==SCREEN_LINE?first+cols:rows*cols;
    erase(a==0?pos:first,a==1?pos+1:last);break;
  }
}
static void style(int code) {(void)code;}
static int fbactive(void) {return 1;}
static void nextline(void)
{
  x=0;
  if(++y==rows){memmove(cells,cells+cols,(rows-1)*cols);erase((rows-1)*cols,rows*cols);y--;}
}
static void fbputc(int c)
{
  int was_pending=pending;
  pending=0;
  if(c==12){erase(0,rows*cols);x=y=0;}
  else if(c=='\r') x=0;
  else if(c=='\n') nextline();
  else if(c==BACKSPACE){if(was_pending)cells[y*cols+x]=' ';else if(x>0)cells[y*cols+--x]=' ';}
  else if(c=='\t'){
    int n=8-x%8;if(n>cols-x)n=cols-x;
    pending=was_pending;while(n--)fbputc(' ');return;
  }else{
    if(was_pending)nextline();
    cells[y*cols+x]=c;
    if(x==cols-1)pending=wrap;else x++;
  }
}
static void cgaputc(int c){fbputc(c);}
#include "../drivers/tty/console-escape.inc"
static void feed(const char *s){while(*s)displayputc((unsigned char)*s++);}
int main(int argc,char **argv)
{
  if(argc==3){
    rows=atoi(argv[1]);cols=atoi(argv[2]);
    assert(rows>0&&rows<=32&&cols>0&&cols<=85);
    erase(0,rows*cols);
    for(int c;(c=getchar())!=EOF;)displayputc(c);
    fwrite(cells,1,rows*cols,stdout);return 0;
  }
  erase(0,rows*cols);
  feed("abc\bX"); assert(!memcmp(cells,"abX",3)&&x==3);
  feed("\033[1;2H\033[2X"); assert(!memcmp(cells,"a  ",3)&&x==1);
  feed("\033(B\033)0\016\017\007\177Z");assert(cells[1]=='Z'&&x==2);
  feed("\033[5;6H@\033[D \033[5;7H@");
  assert(cells[4*cols+5]==' '&&cells[4*cols+6]=='@');
  feed("\033[999X"); assert(x==7);
  feed("\033[H\033[2J"); for(int i=0;i<rows*cols;i++)assert(cells[i]==' ');
  feed("\033[1;1HA\033[2;1HB\033[3;1HC\033[4;1HD\033[2;3H\033[2L");
  assert(cells[0]=='A'&&cells[cols]==' '&&cells[2*cols]==' '&&cells[3*cols]=='B'&&cells[4*cols]=='C'&&x==0&&y==1);
  feed("\033[2M");assert(cells[cols]=='B'&&cells[2*cols]=='C'&&cells[3*cols]=='D');
  feed("\033[2;1H\033[999M");assert(cells[0]=='A'&&cells[cols]==' '&&cells[rows*cols-1]==' ');
  feed("\033[1;85HZ\033[31m");assert(x==84&&y==0&&pending&&cells[84]=='Z');
  feed("X");assert(x==1&&y==1&&cells[cols]=='X');
  feed("\033[32;85HZ");assert(y==31&&x==84&&cells[0]=='A');
  feed("\033[32;1HY");assert(cells[0]=='A'&&cells[31*cols]=='Y');
  feed("\033[?7l\033[32;85HXYZ");assert(!pending&&cells[rows*cols-1]=='Z'&&cells[0]=='A');
  feed("\033[?7h\033[32;85HXY");assert(cells[0]=='X'&&cells[31*cols]=='Y');
  feed("\033[32;85H\t");assert(pending&&x==84&&y==31);
  puts("console escape movement erase line editing and wrap tests passed");
}
