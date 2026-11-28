/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "common.h"
int main(int argc,char **argv)
{
  (void)argv;if(argc!=1){fprintf(stderr,"usage: xev\n");return 2;}
  struct app a;if(!appopen(&a,"xev",240,160,KeyPressMask|KeyReleaseMask|ButtonPressMask|ButtonReleaseMask|PointerMotionMask|EnterWindowMask|LeaveWindowMask|FocusChangeMask))return 1;
  XEvent e;
  for(;;){XNextEvent(a.d,&e);if(appclose(&a,&e))break;appresize(&a,&e);
    switch(e.type){
    case KeyPress:case KeyRelease:printf("%s keycode %u state 0x%x\n",e.type==KeyPress?"KeyPress":"KeyRelease",e.xkey.keycode,e.xkey.state);break;
    case ButtonPress:case ButtonRelease:printf("%s button %u x %d y %d state 0x%x\n",e.type==ButtonPress?"ButtonPress":"ButtonRelease",e.xbutton.button,e.xbutton.x,e.xbutton.y,e.xbutton.state);break;
    case MotionNotify:printf("MotionNotify x %d y %d state 0x%x\n",e.xmotion.x,e.xmotion.y,e.xmotion.state);break;
    case EnterNotify:case LeaveNotify:puts(e.type==EnterNotify?"EnterNotify":"LeaveNotify");break;
    case FocusIn:case FocusOut:puts(e.type==FocusIn?"FocusIn":"FocusOut");break;
    case ConfigureNotify:printf("ConfigureNotify %dx%d\n",a.width,a.height);break;
    case Expose:if(!e.xexpose.count)XDrawString(a.d,a.w,a.fg,12,24,"X event monitor",15);break;
    default:printf("event %d\n",e.type);break;
    }fflush(stdout);
  }
  append(&a);return 0;
}
