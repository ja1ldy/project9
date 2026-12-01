/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "common.h"
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <time.h>
#include <errno.h>
#include <sys/select.h>
#include <unistd.h>
extern int freemem(void), memlimit(void);

#define SAMPLES 120
static unsigned history[SAMPLES];
static unsigned count, next;

static void
sample(void)
{
  int total=memlimit(), free=freemem();
  if(total<=0 || free<0 || free>total) return;
  history[next]=(unsigned)(((unsigned long long)(total-free)*1000)/total);
  next=(next+1)%SAMPLES;
  if(count<SAMPLES) count++;
}

static void
redraw(struct app *a)
{
  char text[96];
  int total=memlimit(), free=freemem(), w=a->width-24, h=a->height-62;
  if(w<2 || h<2) return;
  XFillRectangle(a->d,a->w,a->bg,0,0,a->width,a->height);
  if(total<=0 || free<0 || free>total) strcpy(text,"Memory information unavailable");
  else snprintf(text,sizeof(text),"RAM: %d / %d MiB used",(total-free)/1048576,total/1048576);
  XDrawString(a->d,a->w,a->fg,12,20,text,strlen(text));
  XDrawRectangle(a->d,a->w,a->fg,12,32,w,h);
  int px=0,py=0;
  for(unsigned i=0;i<count;i++){
    unsigned value=history[(next+SAMPLES-count+i)%SAMPLES];
    int x=12+(int)((SAMPLES-count+i)*w/(SAMPLES-1)), y=32+h-(int)(value*h/1000);
    if(i) XDrawLine(a->d,a->w,a->fg,px,py,x,y);
    px=x;py=y;
  }
  XDrawString(a->d,a->w,a->fg,12,a->height-10,"120 seconds   0-100% RAM",24);
  XFlush(a->d);
}

int
main(void)
{
  struct app a;
  XEvent e;
  if(!appopen(&a,"xmem",400,200,KeyPressMask)) return 1;
  XSizeHints hints={0};hints.flags=PMinSize;hints.min_width=240;hints.min_height=120;
  XSetWMNormalHints(a.d,a.w,&hints);
  sample();
  int fd=ConnectionNumber(a.d);
  struct timespec last,now;
  if(fd<0 || fd>=FD_SETSIZE || clock_gettime(CLOCK_MONOTONIC,&last)<0) goto done;
  for(;;){
    while(XPending(a.d)){
      XNextEvent(a.d,&e);
      if(appclose(&a,&e) || (e.type==KeyPress && XLookupKeysym(&e.xkey,0)==XK_Escape)) goto done;
      appresize(&a,&e);
      if(e.type==ConfigureNotify || (e.type==Expose && !e.xexpose.count)) redraw(&a);
    }
    if(clock_gettime(CLOCK_MONOTONIC,&now)<0) break;
    long long elapsed=((long long)now.tv_sec-last.tv_sec)*1000+(now.tv_nsec-last.tv_nsec)/1000000;
    if(elapsed>=1000 || elapsed<0){ sample();redraw(&a);last=now;elapsed=0; }
    fd_set fds;FD_ZERO(&fds);FD_SET(fd,&fds);
    struct timeval timeout={0,(1000-elapsed)*1000};
    if(timeout.tv_usec>=1000000){timeout.tv_sec=1;timeout.tv_usec=0;}
    if(select(fd+1,&fds,0,0,&timeout)<0 && errno!=EINTR) break;
  }
done:
  append(&a);
  return 0;
}
