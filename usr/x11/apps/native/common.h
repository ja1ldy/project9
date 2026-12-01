/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_XAPP_COMMON
#define P9_XAPP_COMMON
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <stdio.h>
#include <string.h>
struct app { Display *d; Window w; Atom close; GC fg,bg; int width,height; };
static int appopen(struct app *a,const char *name,int width,int height,long mask)
{
  a->d=XOpenDisplay(0);
  if(!a->d){fprintf(stderr,"%s: cannot open display\n",name);return 0;}
  int screen=DefaultScreen(a->d);
  unsigned long black=BlackPixel(a->d,screen),white=WhitePixel(a->d,screen);
  a->width=width;a->height=height;
  a->w=XCreateSimpleWindow(a->d,RootWindow(a->d,screen),0,0,width,height,1,black,white);
  XStoreName(a->d,a->w,name);
  a->close=XInternAtom(a->d,"WM_DELETE_WINDOW",False);
  XSetWMProtocols(a->d,a->w,&a->close,1);
  XSelectInput(a->d,a->w,mask|ExposureMask|StructureNotifyMask);
  a->fg=XCreateGC(a->d,a->w,0,0);a->bg=XCreateGC(a->d,a->w,0,0);
  XSetForeground(a->d,a->fg,black);XSetBackground(a->d,a->fg,white);
  XSetForeground(a->d,a->bg,white);
  XMapWindow(a->d,a->w);return 1;
}
static int appclose(struct app *a,XEvent *e)
{
  if(e->type==DestroyNotify)return 1;
  return e->type==ClientMessage && e->xclient.message_type==XInternAtom(a->d,"WM_PROTOCOLS",False) && e->xclient.format==32 && (Atom)e->xclient.data.l[0]==a->close;
}
static void appresize(struct app *a,XEvent *e){if(e->type==ConfigureNotify){a->width=e->xconfigure.width;a->height=e->xconfigure.height;}}
static void append(struct app *a){XCloseDisplay(a->d);}
#endif
