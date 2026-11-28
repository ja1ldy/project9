/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "libnsfb.h"
#include "libnsfb_event.h"
#include "libnsfb_plot.h"
#include "nsfb.h"
#include "surface.h"
#include "plot.h"

struct xlib_state {
    Display *display;
    Window window;
    Pixmap backing;
    GC gc;
    XImage *image;
    Atom protocols, close;
    bool destroyed;
    bool batching;
    unsigned int dirty;
    unsigned int buttons;
    nsfb_bbox_t damage[32];
};

static int
xlib_geometry(nsfb_t *fb, int w, int h, enum nsfb_format_e format)
{
    if (w < 1 || h < 1 || w > 4096 || h > 4096 ||
        format != NSFB_FMT_XRGB8888)
        return -1;
    if (fb->surface_priv)
        return (w == fb->width && h == fb->height) ? 0 : -1;
    fb->width = w;
    fb->height = h;
    fb->format = format;
    return select_plotters(fb) ? 0 : -1;
}

static int
xlib_defaults(nsfb_t *fb)
{
    return xlib_geometry(fb, 800, 600, NSFB_FMT_XRGB8888);
}

static int
xlib_finish(nsfb_t *fb)
{
    struct xlib_state *s = fb->surface_priv;
    if (!s) return 0;
    if (s->backing) XFreePixmap(s->display, s->backing);
    if (s->gc) XFreeGC(s->display, s->gc);
    if (s->window && !s->destroyed) XDestroyWindow(s->display, s->window);
    if (s->image) XDestroyImage(s->image);
    if (s->display) XCloseDisplay(s->display);
    free(s);
    fb->ptr = NULL;
    fb->surface_priv = NULL;
    return 0;
}

static void
xlib_put(struct xlib_state *s, const nsfb_bbox_t *b)
{
    XPutImage(s->display, s->backing, s->gc, s->image,
        b->x0, b->y0, b->x0, b->y0, b->x1-b->x0, b->y1-b->y0);
    XCopyArea(s->display, s->backing, s->window, s->gc,
        b->x0, b->y0, b->x1-b->x0, b->y1-b->y0, b->x0, b->y0);
}

static void
xlib_drain(struct xlib_state *s)
{
    for (unsigned i = 0; i < s->dirty; i++) xlib_put(s, &s->damage[i]);
    s->dirty = 0;
}

static int xlib_update(nsfb_t *, nsfb_bbox_t *);

bool
p9_nsfb_x_copy(nsfb_t *fb, nsfb_bbox_t *src, nsfb_bbox_t *dst)
{
    if (!fb || !fb->surface_rtns || fb->surface_rtns->update != xlib_update)
        return false;
    struct xlib_state *s = fb->surface_priv;
    int w = src->x1-src->x0, h = src->y1-src->y0;
    if (!s || s->destroyed || w <= 0 || h <= 0 ||
        w != dst->x1-dst->x0 || h != dst->y1-dst->y0 ||
        src->x0 < 0 || src->y0 < 0 || dst->x0 < 0 || dst->y0 < 0 ||
        src->x1 > fb->width || dst->x1 > fb->width ||
        src->y1 > fb->height || dst->y1 > fb->height)
        return false;
    xlib_drain(s);
    int start = dst->y0 > src->y0 ? h-1 : 0;
    int step = dst->y0 > src->y0 ? -1 : 1;
    for (int i = start, n = 0; n < h; i += step, n++) {
        memmove(fb->ptr+(dst->y0+i)*fb->linelen+dst->x0*4,
                fb->ptr+(src->y0+i)*fb->linelen+src->x0*4, w*4);
    }
    XCopyArea(s->display, s->backing, s->backing, s->gc,
        src->x0, src->y0, w, h, dst->x0, dst->y0);
    XCopyArea(s->display, s->backing, s->window, s->gc,
        dst->x0, dst->y0, w, h, dst->x0, dst->y0);
    if (!s->batching) XFlush(s->display);
    return true;
}

static int
xlib_area(const nsfb_bbox_t *b)
{
    return (b->x1-b->x0)*(b->y1-b->y0);
}

static void
xlib_damage(struct xlib_state *s, nsfb_bbox_t b)
{
    unsigned int i = 0;
    while (i < s->dirty) {
        nsfb_bbox_t *a = &s->damage[i];
        nsfb_bbox_t u = {
            a->x0 < b.x0 ? a->x0 : b.x0,
            a->y0 < b.y0 ? a->y0 : b.y0,
            a->x1 > b.x1 ? a->x1 : b.x1,
            a->y1 > b.y1 ? a->y1 : b.y1
        };
        /* do not turn sparse damage into a large pixel transfer */
        if (xlib_area(&u) <= xlib_area(a) + xlib_area(&b)) {
            b = u;
            *a = s->damage[--s->dirty];
            i = 0;
        } else {
            i++;
        }
    }
    if (s->dirty == sizeof(s->damage)/sizeof(s->damage[0])) {
        xlib_drain(s);
    }
    s->damage[s->dirty++] = b;
}

static int
xlib_update(nsfb_t *fb, nsfb_bbox_t *b)
{
    struct xlib_state *s = fb->surface_priv;
    nsfb_bbox_t box = {
        b->x0 < 0 ? 0 : b->x0, b->y0 < 0 ? 0 : b->y0,
        b->x1 > fb->width ? fb->width : b->x1,
        b->y1 > fb->height ? fb->height : b->y1
    };
    if (!s || s->destroyed) return -1;
    if (box.x0 >= box.x1 || box.y0 >= box.y1) return 0;
    if (s->batching) {
        xlib_damage(s, box);
    } else {
        xlib_put(s, &box);
        XFlush(s->display);
    }
    return 0;
}

void
p9_nsfb_x_batch(nsfb_t *fb, bool begin)
{
    struct xlib_state *s;
    if (!fb || !fb->surface_rtns || fb->surface_rtns->update != xlib_update)
        return;
    s = fb->surface_priv;
    if (!s || s->destroyed) return;
    s->batching = begin;
    if (!begin) {
        xlib_drain(s);
        XFlush(s->display);
    }
}

static int
xlib_init(nsfb_t *fb)
{
    struct xlib_state *s;
    Visual *v;
    int screen, depth;
    XSizeHints hints;
    if (fb->surface_priv || fb->format != NSFB_FMT_XRGB8888 || fb->bpp != 32)
        return -1;
    s = calloc(1, sizeof(*s));
    if (!s) return -1;
    fb->surface_priv = s;
    s->display = XOpenDisplay(NULL);
    if (!s->display) goto fail;
    screen = DefaultScreen(s->display);
    v = DefaultVisual(s->display, screen);
    depth = DefaultDepth(s->display, screen);
    if (depth != 24 || v->class != TrueColor ||
        v->red_mask != 0xff0000 || v->green_mask != 0xff00 || v->blue_mask != 0xff)
        goto fail;
    s->image = XCreateImage(s->display, v, depth, ZPixmap, 0, NULL,
        fb->width, fb->height, 32, 0);
    if (!s->image || s->image->bits_per_pixel != 32 ||
        s->image->byte_order != LSBFirst || s->image->bytes_per_line != fb->width*4)
        goto fail;
    s->image->data = calloc(fb->height, s->image->bytes_per_line);
    if (!s->image->data) goto fail;
    fb->ptr = (uint8_t *)s->image->data;
    fb->linelen = s->image->bytes_per_line;
    s->window = XCreateSimpleWindow(s->display, RootWindow(s->display,screen),
        0,0,fb->width,fb->height,0,0,0);
    if (!s->window) goto fail;
    s->gc = XCreateGC(s->display,s->window,0,NULL);
    if (!s->gc) goto fail;
    s->backing = XCreatePixmap(s->display, s->window, fb->width, fb->height, depth);
    if (!s->backing) goto fail;
    XSetGraphicsExposures(s->display, s->gc, False);
    XSetForeground(s->display, s->gc, 0);
    XFillRectangle(s->display, s->backing, s->gc, 0, 0, fb->width, fb->height);
    XStoreName(s->display,s->window,"NetSurf");
    memset(&hints,0,sizeof(hints));
    hints.flags = PMinSize | PMaxSize;
    hints.min_width = hints.max_width = fb->width;
    hints.min_height = hints.max_height = fb->height;
    XSetWMNormalHints(s->display,s->window,&hints);
    s->protocols = XInternAtom(s->display,"WM_PROTOCOLS",False);
    s->close = XInternAtom(s->display,"WM_DELETE_WINDOW",False);
    XSetWMProtocols(s->display,s->window,&s->close,1);
    XSelectInput(s->display,s->window,ExposureMask | StructureNotifyMask |
        KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask);
    XMapWindow(s->display,s->window);
    XFlush(s->display);
    return 0;
fail:
    xlib_finish(fb);
    return -1;
}

static enum nsfb_key_code_e
xlib_key(KeySym k)
{
    if (k >= XK_space && k <= XK_asciitilde) return (enum nsfb_key_code_e)k;
    if (k >= XK_F1 && k <= XK_F15) return NSFB_KEY_F1 + (k-XK_F1);
    switch (k) {
    case XK_BackSpace: return NSFB_KEY_BACKSPACE;
    case XK_Tab: return NSFB_KEY_TAB;
    case XK_Return: return NSFB_KEY_RETURN;
    case XK_Escape: return NSFB_KEY_ESCAPE;
    case XK_Delete: return NSFB_KEY_DELETE;
    case XK_Left: return NSFB_KEY_LEFT;
    case XK_Right: return NSFB_KEY_RIGHT;
    case XK_Up: return NSFB_KEY_UP;
    case XK_Down: return NSFB_KEY_DOWN;
    case XK_Home: return NSFB_KEY_HOME;
    case XK_End: return NSFB_KEY_END;
    case XK_Insert: return NSFB_KEY_INSERT;
    case XK_Page_Up: return NSFB_KEY_PAGEUP;
    case XK_Page_Down: return NSFB_KEY_PAGEDOWN;
    case XK_Shift_L: return NSFB_KEY_LSHIFT;
    case XK_Shift_R: return NSFB_KEY_RSHIFT;
    case XK_Control_L: return NSFB_KEY_LCTRL;
    case XK_Control_R: return NSFB_KEY_RCTRL;
    case XK_Alt_L: return NSFB_KEY_LALT;
    case XK_Alt_R: return NSFB_KEY_RALT;
    case XK_Caps_Lock: return NSFB_KEY_CAPSLOCK;
    case XK_Num_Lock: return NSFB_KEY_NUMLOCK;
    case XK_KP_Enter: return NSFB_KEY_KP_ENTER;
    default: return NSFB_KEY_UNKNOWN;
    }
}

static bool
xlib_input(nsfb_t *fb, nsfb_event_t *event, int timeout)
{
    struct xlib_state *s = fb->surface_priv;
    XEvent e;
    struct pollfd p;
    int n;
    if (!s || s->destroyed) return false;
    event->type = NSFB_EVENT_NONE;
    if (!XPending(s->display)) {
        if (!timeout) return false;
        p.fd = ConnectionNumber(s->display);
        p.events = POLLIN;
        p.revents = 0;
        n = poll(&p,1,timeout);
        if (n < 0) return false;
        if (!n) {
            event->type = NSFB_EVENT_CONTROL;
            event->value.controlcode = NSFB_CONTROL_TIMEOUT;
            return true;
        }
        if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) goto quit;
        if (!XPending(s->display)) return false;
    }
    XNextEvent(s->display,&e);
    switch (e.type) {
    case Expose: {
        nsfb_bbox_t box = {e.xexpose.x,e.xexpose.y,
            e.xexpose.x+e.xexpose.width,e.xexpose.y+e.xexpose.height};
        xlib_drain(s);
        XCopyArea(s->display, s->backing, s->window, s->gc,
            box.x0, box.y0, box.x1-box.x0, box.y1-box.y0, box.x0, box.y0);
        if (!s->batching) XFlush(s->display);
        break;
    }
    case MappingNotify:
        XRefreshKeyboardMapping(&e.xmapping);
        break;
    case DestroyNotify:
        if (e.xdestroywindow.window == s->window) { s->destroyed = true; goto quit; }
        break;
    case ClientMessage:
        if (e.xclient.message_type == s->protocols && e.xclient.format == 32 &&
            (Atom)e.xclient.data.l[0] == s->close) goto quit;
        break;
    case MotionNotify:
        for (unsigned i = 0; i < 31 && XEventsQueued(s->display, QueuedAlready); i++) {
            XEvent next;
            XPeekEvent(s->display, &next);
            if (next.type != MotionNotify || next.xmotion.window != e.xmotion.window)
                break;
            XNextEvent(s->display, &e);
        }
        event->type = NSFB_EVENT_MOVE_ABSOLUTE;
        event->value.vector.x = e.xmotion.x;
        event->value.vector.y = e.xmotion.y;
        event->value.vector.z = 0;
        break;
    case ButtonPress: case ButtonRelease:
        if (e.xbutton.button >= 1 && e.xbutton.button <= 5) {
            unsigned bit = 1U << (e.xbutton.button - 1);
            bool pressed = e.type == ButtonPress;
            if (!!(s->buttons & bit) == pressed) break;
            if (pressed) s->buttons |= bit;
            else s->buttons &= ~bit;
            event->type = pressed ? NSFB_EVENT_KEY_DOWN : NSFB_EVENT_KEY_UP;
            event->value.keycode = NSFB_KEY_MOUSE_1 + e.xbutton.button-1;
        }
        break;
    case KeyPress: case KeyRelease:
        event->type = e.type == KeyPress ? NSFB_EVENT_KEY_DOWN : NSFB_EVENT_KEY_UP;
        event->value.key.code = xlib_key(XLookupKeysym(&e.xkey,0));
        event->value.key.modifiers = NSFB_KEYMOD_VALID |
            ((e.xkey.state & ShiftMask) ? NSFB_KEYMOD_SHIFT : 0) |
            ((e.xkey.state & ControlMask) ? NSFB_KEYMOD_CTRL : 0) |
            ((e.xkey.state & LockMask) ? NSFB_KEYMOD_CAPS : 0);
        break;
    }
    return true;
quit:
    event->type = NSFB_EVENT_CONTROL;
    event->value.controlcode = NSFB_CONTROL_QUIT;
    return true;
}

static const nsfb_surface_rtns_t xlib_rtns = {
    .defaults = xlib_defaults, .initialise = xlib_init,
    .finalise = xlib_finish, .geometry = xlib_geometry,
    .input = xlib_input, .update = xlib_update
};

void p9_nsfb_register_x(void)
{
    _nsfb_register_surface(NSFB_SURFACE_X,&xlib_rtns,"x");
}
