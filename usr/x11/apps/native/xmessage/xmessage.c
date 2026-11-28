/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "common.h"
#include <X11/keysym.h>
int main(int argc,char **argv)
{
  char text[2048];int n=0;
  if(argc<2){fprintf(stderr,"usage: xmessage text ...\n");return 2;}
  for(int i=1;i<argc;i++){
    int len=strlen(argv[i]);if(len>(int)sizeof text-n-2){fprintf(stderr,"xmessage: message too long\n");return 2;}
    if(i>1)text[n++]=' ';
    memcpy(text+n,argv[i],len);n+=len;
  }
  text[n]=0;
  struct app a;if(!appopen(&a,"xmessage",440,180,ButtonPressMask|KeyPressMask))return 1;
  XFontStruct *font=XLoadQueryFont(a.d,"fixed");if(font)XSetFont(a.d,a.fg,font->fid);
  XEvent e;
  for(;;){XNextEvent(a.d,&e);if(appclose(&a,&e))break;appresize(&a,&e);
    int bx=a.width/2-30,by=a.height-34;
    if(e.type==ButtonPress && e.xbutton.button==Button1 && e.xbutton.x>=bx && e.xbutton.x<=bx+60 && e.xbutton.y>=by && e.xbutton.y<=by+24)break;
    if(e.type==KeyPress){KeySym k=XLookupKeysym(&e.xkey,0);if(k==XK_Return || k==XK_Escape)break;}
    if((e.type==Expose && !e.xexpose.count) || e.type==ConfigureNotify){
      XFillRectangle(a.d,a.w,a.bg,0,0,a.width,a.height);
      int pos=0,y=22,max=a.width>24?(a.width-24)/(font && font->max_bounds.width>0?font->max_bounds.width:8):1;
      if(max<1)max=1;
      while(pos<n && y<by-3){int k=0;while(pos+k<n && text[pos+k]!='\n' && k<max)k++;
        if(k)XDrawString(a.d,a.w,a.fg,12,y,text+pos,k);
        pos+=k;if(pos<n && text[pos]=='\n')pos++;y+=16;}
      XDrawRectangle(a.d,a.w,a.fg,bx,by,60,24);XDrawString(a.d,a.w,a.fg,bx+22,by+16,"OK",2);
    }
  }
  if(font)XFreeFont(a.d,font);
  append(&a);return 0;
}
