#ifndef P9_XRENDER_COMPAT_H
#define P9_XRENDER_COMPAT_H
#include <X11/Xlibint.h>
static inline void
p9_xeatdatawords(Display *dpy, unsigned long words)
{
    while (words > 16384) {
        _XEatData(dpy, 65536);
        words -= 16384;
    }
    _XEatData(dpy, words * 4);
}
#define _XEatDataWords p9_xeatdatawords
#endif
