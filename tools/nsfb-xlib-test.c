/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "libnsfb.h"
#include "libnsfb_plot.h"
#include "libnsfb_event.h"
#include "netsurf/keypress.h"
#include "framebuffer/gui.h"
#include "framebuffer/fbtk.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"nsfbtest: %s failed\n",#c); return 1; } } while (0)
int main(void)
{
    nsfb_t *fb;
    nsfb_bbox_t rect = {0,0,160,120};
    nsfb_event_t event;
    Display *d;
    Window root,parent,*children,window=0;
    unsigned int count,i;
    XImage *image;
    XEvent e;
    bool motion=false,key=false,quit=false;
    unsigned presses=0,releases=0,lockkeys=0;
    CHECK(fbtk_keycode_to_ucs4(NSFB_KEY_a, FBTK_MOD_CAPS)=='A');
    CHECK(fbtk_keycode_to_ucs4(NSFB_KEY_a, FBTK_MOD_CAPS|FBTK_MOD_LSHIFT)=='a');
    CHECK(fbtk_keycode_to_ucs4(NSFB_KEY_1, FBTK_MOD_CAPS)=='1');
    CHECK(fbtk_keycode_to_ucs4(NSFB_KEY_1, FBTK_MOD_CAPS|FBTK_MOD_LSHIFT)=='!');
    CHECK(fbtk_keycode_to_ucs4(NSFB_KEY_a, FBTK_MOD_CAPS|FBTK_MOD_LCTRL)==NS_KEY_SELECT_ALL);
    CHECK(nsfb_type_from_name("x")==NSFB_SURFACE_X);
    fb=nsfb_new(NSFB_SURFACE_X);
    CHECK(fb!=NULL);
    CHECK(nsfb_set_geometry(fb,160,120,NSFB_FMT_XRGB8888)==0);
    CHECK(nsfb_init(fb)==0);
    CHECK(nsfb_plot_clg(fb,0xff332211));
    CHECK(nsfb_update(fb,&rect)==0);
    for(i=0;i<20;i++) if(!nsfb_event(fb,&event,10)) break;
    d=XOpenDisplay(NULL);
    CHECK(d!=NULL);
    CHECK(XQueryTree(d,DefaultRootWindow(d),&root,&parent,&children,&count));
    for(i=0;i<count;i++) {
        char *name=NULL;
        if(XFetchName(d,children[i],&name)&&name) {
            if(strcmp(name,"NetSurf")==0) window=children[i];
            XFree(name);
        }
    }
    if(children) XFree(children);
    CHECK(window!=0);
    image=XGetImage(d,window,0,0,1,1,AllPlanes,ZPixmap);
    CHECK(image!=NULL);
    CHECK((XGetPixel(image,0,0)&0xffffff)==0x112233);
    XDestroyImage(image);
    {
        nsfb_bbox_t a = {0,0,20,20}, b = {120,80,160,120};
        p9_nsfb_x_batch(fb, true);
        CHECK(nsfb_plot_rectangle_fill(fb,&a,0xff0000ff));
        CHECK(nsfb_update(fb,&a)==0);
        CHECK(nsfb_plot_rectangle_fill(fb,&b,0xffff0000));
        CHECK(nsfb_update(fb,&b)==0);
        p9_nsfb_x_batch(fb, false);
        for(i=0;i<20;i++) if(!nsfb_event(fb,&event,10)) break;
        image=XGetImage(d,window,0,0,160,120,AllPlanes,ZPixmap);
        CHECK(image!=NULL);
        CHECK((XGetPixel(image,5,5)&0xffffff)==0xff0000);
        CHECK((XGetPixel(image,140,100)&0xffffff)==0x0000ff);
        CHECK((XGetPixel(image,60,60)&0xffffff)==0x112233);
        XDestroyImage(image);
    }
    {
        nsfb_bbox_t a = {0,0,80,80}, b = {20,20,100,100};
        p9_nsfb_x_batch(fb, true);
        CHECK(nsfb_plot_rectangle_fill(fb,&a,0xff00ff00));
        CHECK(nsfb_update(fb,&a)==0);
        CHECK(p9_nsfb_x_copy(fb,&a,&b));
        p9_nsfb_x_batch(fb, false);
        for(i=0;i<20;i++) if(!nsfb_event(fb,&event,10)) break;
        image=XGetImage(d,window,0,0,160,120,AllPlanes,ZPixmap);
        CHECK(image!=NULL);
        CHECK((XGetPixel(image,95,95)&0xffffff)==0x00ff00);
        CHECK((XGetPixel(image,105,105)&0xffffff)==0x112233);
        XDestroyImage(image);
        p9_nsfb_x_batch(fb, true);
        CHECK(p9_nsfb_x_copy(fb,&b,&a));
        p9_nsfb_x_batch(fb, false);
        for(i=0;i<20;i++) if(!nsfb_event(fb,&event,10)) break;
        image=XGetImage(d,window,0,0,160,120,AllPlanes,ZPixmap);
        CHECK(image!=NULL);
        CHECK((XGetPixel(image,5,5)&0xffffff)==0x00ff00);
        XDestroyImage(image);
        CHECK(!p9_nsfb_x_copy(fb,&a,&(nsfb_bbox_t){100,100,180,180}));
        XClearArea(d,window,10,10,10,10,True);
        XSync(d,False);
        for(i=0;i<20;i++) if(!nsfb_event(fb,&event,10)) break;
        image=XGetImage(d,window,10,10,1,1,AllPlanes,ZPixmap);
        CHECK(image!=NULL);
        CHECK((XGetPixel(image,0,0)&0xffffff)==0x00ff00);
        XDestroyImage(image);
    }
    memset(&e,0,sizeof(e));
    e.xmotion.type=MotionNotify; e.xmotion.display=d; e.xmotion.window=window;
    e.xmotion.x=25; e.xmotion.y=40;
    CHECK(XSendEvent(d,window,False,PointerMotionMask,&e));
    memset(&e,0,sizeof(e));
    e.xbutton.display=d; e.xbutton.window=window; e.xbutton.button=1;
    e.xbutton.x=25; e.xbutton.y=40;
    for(i=0;i<2;i++) {
        e.xbutton.type=ButtonPress;
        CHECK(XSendEvent(d,window,False,ButtonPressMask,&e));
    }
    for(i=0;i<2;i++) {
        e.xbutton.type=ButtonRelease;
        CHECK(XSendEvent(d,window,False,ButtonReleaseMask,&e));
    }
    memset(&e,0,sizeof(e));
    e.xkey.type=KeyPress; e.xkey.display=d; e.xkey.window=window;
    e.xkey.keycode=XKeysymToKeycode(d,XK_Left);
    CHECK(XSendEvent(d,window,False,KeyPressMask,&e));
    for(i=0;i<4;i++) {
        e.xkey.keycode=XKeysymToKeycode(d,XK_a);
        e.xkey.state=(i&1?LockMask:0)|(i&2?ShiftMask:0);
        CHECK(XSendEvent(d,window,False,KeyPressMask,&e));
    }
    memset(&e,0,sizeof(e));
    e.xclient.type=ClientMessage; e.xclient.display=d; e.xclient.window=window;
    e.xclient.message_type=XInternAtom(d,"WM_PROTOCOLS",False);
    e.xclient.format=32; e.xclient.data.l[0]=XInternAtom(d,"WM_DELETE_WINDOW",False);
    CHECK(XSendEvent(d,window,False,NoEventMask,&e));
    XSync(d,False);
    for(i=0;i<40 && !quit;i++) if(nsfb_event(fb,&event,50)) {
        if(event.type==NSFB_EVENT_MOVE_ABSOLUTE && event.value.vector.x==25 && event.value.vector.y==40) motion=true;
        if(event.type==NSFB_EVENT_KEY_DOWN && event.value.keycode==NSFB_KEY_LEFT) key=true;
        if(event.type==NSFB_EVENT_KEY_DOWN && event.value.keycode==NSFB_KEY_a) {
            CHECK(lockkeys<4);
            CHECK(event.value.key.modifiers==(NSFB_KEYMOD_VALID |
                (lockkeys&1?NSFB_KEYMOD_CAPS:0) | (lockkeys&2?NSFB_KEYMOD_SHIFT:0)));
            CHECK(fbtk_keycode_to_ucs4(event.value.keycode,
                fbtk_event_modifiers(&event, FBTK_MOD_CLEAR))==
                ((lockkeys==1 || lockkeys==2)?'A':'a'));
            lockkeys++;
        }
        if(event.type==NSFB_EVENT_KEY_DOWN && event.value.keycode==NSFB_KEY_MOUSE_1) presses++;
        if(event.type==NSFB_EVENT_KEY_UP && event.value.keycode==NSFB_KEY_MOUSE_1) releases++;
        if(event.type==NSFB_EVENT_CONTROL && event.value.controlcode==NSFB_CONTROL_QUIT) quit=true;
    }
    CHECK(motion && key && quit && presses==1 && releases==1 && lockkeys==4);
    XCloseDisplay(d);
    CHECK(nsfb_free(fb)==0);
    puts("libnsfb Xlib tests passed");
    return 0;
}
