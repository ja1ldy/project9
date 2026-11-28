/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "common.h"
#include <X11/Xmu/Drawing.h>
int main(int argc,char **argv)
{
  (void)argv;
  if(argc!=1){fprintf(stderr,"usage: xlogo\n");return 2;}
  struct app a;
  if(!appopen(&a,"xlogo",180,180,0))return 1;
  XEvent e;
  for(;;){XNextEvent(a.d,&e);if(appclose(&a,&e))break;appresize(&a,&e);
    if((e.type==Expose && !e.xexpose.count) || e.type==ConfigureNotify){
      XFillRectangle(a.d,a.w,a.bg,0,0,a.width,a.height);
      if(a.width>16 && a.height>16)XmuDrawLogo(a.d,a.w,a.fg,a.bg,8,8,a.width-16,a.height-16);
    }
  }
  append(&a);return 0;
}
