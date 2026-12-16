/* SPDX-License-Identifier: ISC */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static int errors;
static int xerror(Display *d,XErrorEvent *e){(void)d;fprintf(stderr,"xbase-client: X error %u request %u\n",e->error_code,e->request_code);++errors;return 0;}
static int stress(Display *d){
    int screen=DefaultScreen(d);unsigned width=DisplayWidth(d,screen),height=DisplayHeight(d,screen);
    if(width<640||height<400){puts("xbase-client: stress requires graphical framebuffer");return 1;}
    XSetErrorHandler(xerror);
    Display *other=XOpenDisplay(0);if(!other)return 1;
    Window root=RootWindow(d,screen),w=XCreateSimpleWindow(d,root,0,0,width,height,0,0,0);
    Pixmap pix[3];GC g=XCreateGC(d,w,0,0);XFontStruct *font=XLoadQueryFont(d,"fixed");if(!font)return 1;
    XSetFont(d,g,font->fid);XMapWindow(d,w);
    for(unsigned i=0;i<3;++i)pix[i]=XCreatePixmap(d,w,width,height,DefaultDepth(d,screen));
    XSync(d,False);if(errors)return 1;
    struct timespec start,end;clock_gettime(CLOCK_MONOTONIC,&start);
    for(unsigned i=0;i<12;++i){unsigned long color=(i&1)?0x204060:0x90a0b0;
        XSetForeground(d,g,color);XFillRectangle(d,pix[i%3],g,0,0,width,height);
        XCopyArea(d,pix[i%3],w,g,0,0,width,height,0,0);XSync(d,False);
        XImage *im=XGetImage(d,w,width/2,height/2,1,1,AllPlanes,ZPixmap);
        if(!im||(XGetPixel(im,0,0)&0xffffff)!=color){if(im)XDestroyImage(im);return 1;}XDestroyImage(im);
        XSync(other,False);if(errors)return 1;
    }
    clock_gettime(CLOCK_MONOTONIC,&end);long elapsed=(end.tv_sec-start.tv_sec)*1000+(end.tv_nsec-start.tv_nsec)/1000000;
    for(unsigned i=0;i<3;++i)XFreePixmap(d,pix[i]);XFreeFont(d,font);XFreeGC(d,g);XDestroyWindow(d,w);XSync(d,False);XCloseDisplay(other);if(errors)return 1;
    printf("xbase-client: %ux%u 12 full redraws %ld ms\n",width,height,elapsed);puts("xbase-client: full framebuffer pixmaps fonts and multi-client PASS");return 0;
}
static int fonts(Display *d){
    XSetErrorHandler(xerror);
    const char *names[]={"fixed","6x13","-*-helvetica-medium-r-normal-*-14*iso8859-1","-*-lucidatypewriter-medium-r-normal-*-14*iso8859-1","fixed"};
    XFontStruct *opened[32]={0};int ok=1;
    for(unsigned round=0;round<4&&ok;++round){
        for(unsigned i=0;i<32;++i){opened[i]=XLoadQueryFont(d,names[i%5]);if(!opened[i]){fprintf(stderr,"xbase-client: cannot open %s\n",names[i%5]);ok=0;break;}}
        for(unsigned i=0;i<32;++i)if(opened[i]){XFreeFont(d,opened[i]);opened[i]=0;}
        XSync(d,False);if(errors)ok=0;
    }
    puts(ok?"xbase-client: repeated font opens and closes PASS":"xbase-client: repeated font opens failed");return !ok;
}
int main(int argc,char **argv){Display *d=XOpenDisplay(0);if(!d){puts("xbase-client: cannot open display");return 1;}if(argc==2&&!strcmp(argv[1],"--fonts")){int r=fonts(d);XCloseDisplay(d);return r;}if(argc==2&&!strcmp(argv[1],"--stress")){int r=stress(d);XCloseDisplay(d);return r;}int s=DefaultScreen(d);Window w=XCreateSimpleWindow(d,RootWindow(d,s),40,40,280,140,1,WhitePixel(d,s),0x214762);XStoreName(d,w,"project9 xbase");XSelectInput(d,w,ExposureMask|KeyPressMask|ButtonPressMask);GC g=XCreateGC(d,w,0,0);XMapWindow(d,w);XSync(d,False);
 if(argc==2&&!strcmp(argv[1],"--check")){XSetForeground(d,g,0x50d6ad);XFillRectangle(d,w,g,16,16,64,32);XSync(d,False);XImage *im=XGetImage(d,w,17,17,1,1,AllPlanes,ZPixmap);int ok=im&&(XGetPixel(im,0,0)&0xffffff)==0x50d6ad;if(im)XDestroyImage(im);XFreeGC(d,g);XDestroyWindow(d,w);XCloseDisplay(d);puts(ok?"xbase-client: Xlib window rendering and pixel readback PASS":"xbase-client: pixel readback failed");return !ok;}
 puts("xbase-client: window ready");
 for(;;){XEvent e;XNextEvent(d,&e);if(e.type==KeyPress||e.type==ButtonPress)break;if(e.type==Expose){XSetForeground(d,g,0x50d6ad);XFillRectangle(d,w,g,16,16,248,8);XSetForeground(d,g,WhitePixel(d,s));XDrawString(d,w,g,16,60,"project9 / xbase",16);XDrawString(d,w,g,16,90,"press a key to close",20);}}XFreeGC(d,g);XDestroyWindow(d,w);XCloseDisplay(d);return 0;}
