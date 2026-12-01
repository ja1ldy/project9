/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "common.h"
#include "calc.h"
#include <X11/Xutil.h>
#include <X11/keysym.h>

static const char keys[] = "789/456*123-0.=+Cs\b=";
static const char *const labels[] = {"7","8","9","/","4","5","6","*","1","2","3","-","0",".","=","+","C","+/-","Del","="};

static void
redraw(struct app *a, struct calculator *c, XFontStruct *font)
{
  int w = a->width/4, h = (a->height-44)/5;
  XFillRectangle(a->d,a->w,a->bg,0,0,a->width,a->height);
  XDrawRectangle(a->d,a->w,a->fg,4,4,a->width-9,34);
  int n = strlen(c->entry), tw = font ? XTextWidth(font,c->entry,n) : n*8;
  XDrawString(a->d,a->w,a->fg,a->width-12-tw,26,c->entry,n);
  for(int i=0;i<20;i++){
    int x=i%4*w, y=44+i/4*h, len=strlen(labels[i]);
    int lw=font ? XTextWidth(font,labels[i],len) : len*8;
    XDrawRectangle(a->d,a->w,a->fg,x+2,y+2,w-5,h-5);
    XDrawString(a->d,a->w,a->fg,x+(w-lw)/2,y+h/2+5,labels[i],len);
  }
}

int
main(void)
{
  struct app a;
  struct calculator c;
  XEvent e;
  if(!appopen(&a,"xcalc",320,300,ButtonPressMask|KeyPressMask)) return 1;
  XSizeHints hints = {0}; hints.flags=PMinSize; hints.min_width=240; hints.min_height=220;
  XSetWMNormalHints(a.d,a.w,&hints);
  XFontStruct *font=XLoadQueryFont(a.d,"fixed");
  if(font) XSetFont(a.d,a.fg,font->fid);
  calc_reset(&c);
  for(;;){
    XNextEvent(a.d,&e);
    if(appclose(&a,&e)) break;
    appresize(&a,&e);
    if(e.type==KeyPress){
      char buf[8]; KeySym sym;
      int n=XLookupString(&e.xkey,buf,sizeof(buf),&sym,0);
      if(sym==XK_Escape) break;
      if(sym==XK_Return || sym==XK_KP_Enter) calc_key(&c,'=');
      else if(sym==XK_BackSpace || sym==XK_Delete) calc_key(&c,'\b');
      else if(n==1) calc_key(&c,buf[0]);
    } else if(e.type==ButtonPress && e.xbutton.button==Button1){
      int w=a.width/4,h=(a.height-44)/5;
      if(w>0 && h>0 && e.xbutton.y>=44 && e.xbutton.x>=0){
        int col=e.xbutton.x/w,row=(e.xbutton.y-44)/h;
        if(col<4 && row<5) calc_key(&c,keys[row*4+col]);
      }
    } else if(e.type!=ConfigureNotify && (e.type!=Expose || e.xexpose.count)) continue;
    if(a.width>=240 && a.height>=220) redraw(&a,&c,font);
  }
  if(font) XFreeFont(a.d,font);
  append(&a);
  return 0;
}
