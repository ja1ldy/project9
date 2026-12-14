/* SPDX-License-Identifier: ISC */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){Display *d=XOpenDisplay(0);if(!d){puts("xbase-client: cannot open display");return 1;}int s=DefaultScreen(d);Window w=XCreateSimpleWindow(d,RootWindow(d,s),40,40,280,140,1,WhitePixel(d,s),0x214762);XStoreName(d,w,"project9 xbase");XSelectInput(d,w,ExposureMask|KeyPressMask|ButtonPressMask);GC g=XCreateGC(d,w,0,0);XMapWindow(d,w);XSync(d,False);
 if(argc==2&&!strcmp(argv[1],"--check")){XSetForeground(d,g,0x50d6ad);XFillRectangle(d,w,g,16,16,64,32);XSync(d,False);XImage *im=XGetImage(d,w,17,17,1,1,AllPlanes,ZPixmap);int ok=im&&(XGetPixel(im,0,0)&0xffffff)==0x50d6ad;if(im)XDestroyImage(im);XFreeGC(d,g);XDestroyWindow(d,w);XCloseDisplay(d);puts(ok?"xbase-client: Xlib window rendering and pixel readback PASS":"xbase-client: pixel readback failed");return !ok;}
 puts("xbase-client: window ready");
 for(;;){XEvent e;XNextEvent(d,&e);if(e.type==KeyPress||e.type==ButtonPress)break;if(e.type==Expose){XSetForeground(d,g,0x50d6ad);XFillRectangle(d,w,g,16,16,248,8);XSetForeground(d,g,WhitePixel(d,s));XDrawString(d,w,g,16,60,"project9 / xbase",16);XDrawString(d,w,g,16,90,"press a key to close",20);}}XFreeGC(d,g);XDestroyWindow(d,w);XCloseDisplay(d);return 0;}
