#include <stdio.h>
#include <X11/Xlib.h>
#include <X11/extensions/Xrender.h>

int main(void)
{
    Display *d = XOpenDisplay(NULL);
    if (!d) { puts("xrender: no display"); return 1; }
    int major, minor;
    if (!XRenderQueryVersion(d, &major, &minor)) {
        puts("xrender: extension unavailable");
        XCloseDisplay(d);
        return 1;
    }
    XRenderPictFormat *format = XRenderFindVisualFormat(d, DefaultVisual(d, DefaultScreen(d)));
    if (!format) { XCloseDisplay(d); return 1; }
    printf("xrender version %d.%d depth %d\n", major, minor, format->depth);
    XCloseDisplay(d);
    return 0;
}
