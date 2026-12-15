/* SPDX-License-Identifier: ISC */
#include <X11/Intrinsic.h>
#include <stdio.h>
#include <time.h>

static unsigned callbacks;
static void tick(XtPointer data, XtIntervalId *id)
{
    (void)data;
    (void)id;
    ++callbacks;
}
static long milliseconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return -1;
    return ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
int main(int argc, char **argv)
{
    XtAppContext app;
    Widget top = XtAppInitialize(&app, "P9Timer", NULL, 0, &argc, argv,
                                 NULL, NULL, 0);
    Display *dpy = XtDisplay(top);
    long start = milliseconds();
    if (start < 0) return 1;
    for (unsigned i = 0; i < 8; ++i) {
        Window root, child;
        int rx, ry, x, y;
        unsigned mask;
        XtAppAddTimeOut(app, 25, tick, NULL);
        while (callbacks == i) XtAppProcessEvent(app, XtIMTimer);
        if (!XQueryPointer(dpy, DefaultRootWindow(dpy), &root, &child,
                           &rx, &ry, &x, &y, &mask)) return 2;
    }
    long elapsed = milliseconds() - start;
    printf("xttimer: 8 x 25 ms callbacks and pointer queries: %ld ms\n", elapsed);
    if (callbacks != 8 || elapsed < 200 || elapsed > 2000) return 3;
    puts("xttimer: subsecond Xt deadlines PASS");
    return 0;
}
