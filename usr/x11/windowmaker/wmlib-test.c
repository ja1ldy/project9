#include <stdio.h>
#include <stdlib.h>
#include <X11/Xlib.h>
#include "WMaker.h"

int main(void)
{
  Display *dpy = XOpenDisplay(NULL);
  if(!dpy){
    fprintf(stderr, "wmlib-test: no X display\n");
    return 1;
  }
  int screen = DefaultScreen(dpy);
  Window win = XCreateSimpleWindow(dpy, RootWindow(dpy, screen), 0, 0, 100, 100, 0, 0, 0);
  WMAppContext *app = WMAppCreateWithMain(dpy, screen, win);
  if(!app){
    XCloseDisplay(dpy);
    return 1;
  }
  GNUstepWMAttributes attr = {0};
  attr.flags = GSWindowStyleAttr | GSWindowLevelAttr;
  attr.window_style = WMTitledWindowMask;
  attr.window_level = WMNormalWindowLevel;
  WMSetWindowAttributes(dpy, win, &attr);
  Atom atom = XInternAtom(dpy, "_GNUSTEP_WM_ATTR", False), actual;
  int format;
  unsigned long count, remaining;
  unsigned char *value = NULL;
  int status = XGetWindowProperty(dpy, win, atom, 0, 9, False, atom,
                                  &actual, &format, &count, &remaining, &value);
  int ok = status == Success && actual == atom && format == 32 && count == 9 && !remaining && value &&
           ((unsigned long *)value)[0] == attr.flags && ((unsigned long *)value)[1] == attr.window_style;
  if(value) XFree(value);
  XDestroyWindow(dpy, win);
  XCloseDisplay(dpy);
  puts(ok ? "Window Maker client property test passed" : "Window Maker client property test failed");
  return ok ? 0 : 1;
}
