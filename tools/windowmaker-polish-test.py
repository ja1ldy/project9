import os
import pathlib
import shlex
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent
wm = root / 'usr/x11/windowmaker/vendor/WindowMaker-0.96.0'
cc = shlex.split(os.environ.get('HOSTCC', 'cc'))

with tempfile.TemporaryDirectory() as tmp:
    work = pathlib.Path(tmp)
    test = work / 'format-test.c'
    test.write_text(r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
char *__dtoa(double d, int m, int n, int *p, int *s, char **e) { abort(); }
void __freedtoa(char *p) { abort(); }
int main(void)
{
    char buf[64];
    short x = 0, y = 0;
    unsigned short u = 0;
    signed char a = 0;
    unsigned char b = 0;
    struct { short x, guard, y, end; } pos = {0, 1234, 0, 2345};
    assert(sscanf("-64,1", "%hi,%hi", &pos.x, &pos.y) == 2);
    assert(pos.x == -64 && pos.y == 1 && pos.guard == 1234 && pos.end == 2345);
    assert(snprintf(buf, sizeof(buf), "%hi,%hi", pos.x, pos.y) == 5);
    assert(!strcmp(buf, "-64,1"));
    assert(sscanf("65535 -128 ff", "%hu %hhd %hhx", &u, &a, &b) == 3);
    assert(u == 65535 && a == -128 && b == 255);
    assert(snprintf(buf, sizeof(buf), "%hu %hhd %hhx", u, a, b) == 13);
    assert(!strcmp(buf, "65535 -128 ff"));
    assert(snprintf(buf, sizeof(buf), "%hd %hu %hhd %hhu", 65535, 65536, 255, 256) == 9);
    assert(!strcmp(buf, "-1 0 -1 0"));
    assert(sscanf("0,0", "%hi,%hi", &x, &y) == 2 && x == 0 && y == 0);
    assert(sscanf("1,bad", "%hi,%hi", &x, &y) == 1 && x == 1);
    puts("libc narrow integer formatting and scanning tests passed");
}
''')
    funcs = ('vsscanf sscanf vsnprintf snprintf vsprintf sprintf vfprintf fprintf printf').split()
    subprocess.run(cc + ['-O2', '-fno-builtin', '-include', 'stdarg.h'] + ['-D' + f + '=p9_' + f for f in funcs] +
                   [str(test), str(root / 'usr/libc/format.c'), '-o', str(work / 'format-test')], check=True)
    subprocess.run([str(work / 'format-test')], check=True)

    kernel = (root / 'kernel/proc.c').read_text()
    snapshot = kernel[kernel.index('void\nsetprocimage('):kernel.index('//PAGEBREAK: 32', kernel.index('void\nsetprocimage('))]
    osdep = (wm / 'src/osdep_stub.c').read_text()
    osdep = osdep[osdep.index('Bool GetCommandForPid('):osdep.index('\n#else\nBool GetCommandForPid(')]
    (work / 'p9abi.h').write_text('\n'.join(line for line in (root / 'include/p9abi.h').read_text().splitlines() if line.startswith('#define P9_E')) + '\n')
    test = work / 'argv-test.c'
    test.write_text(r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "procinfo.h"
#include "p9abi.h"
#define NPROC 4
#define Bool int
#define True 1
#define False 0
#define wmalloc malloc
#define UNUSED 0
#define EMBRYO 1
#define RUNNING 2
#define ZOMBIE 3
struct proc { int pid, uid, state, argvlen; char argvdata[PROCARGV_MAX], name[16]; };
static struct { int lock; struct proc proc[NPROC]; } ptable;
static struct proc *current = &ptable.proc[0];
static struct proc *myproc(void) { return current; }
static void acquire(int *lock) { assert(!*lock); *lock = 1; }
static void release(int *lock) { assert(*lock); *lock = 0; }
static void safestrcpy(char *dst, const char *src, size_t n) { snprintf(dst, n, "%s", src); }
''' + snapshot + r'''
int getprocargv(int pid, char *buf, int size) { return procargvsnapshot(pid, buf, size); }
''' + osdep + r'''
int main(void)
{
    char *args[] = {"/usr/X11/bin/xterm", "-title", "hello world", "", NULL};
    char **got = NULL, buf[PROCARGV_MAX], too_long[PROCARGV_MAX + 1];
    int n = 0;
    current->pid = 10;
    current->uid = 2;
    current->state = RUNNING;
    setprocimage("xterm", args);
    int len = current->argvlen;
    assert(len > 0 && !strcmp(current->name, "xterm"));
    assert(getprocargv(10, buf, sizeof(buf)) == len);
    assert(getprocargv(10, buf, 1) == -P9_ERANGE);
    assert(getprocargv(11, buf, sizeof(buf)) == -P9_ESRCH);
    current = &ptable.proc[1];
    current->pid = 11;
    current->uid = 3;
    current->state = RUNNING;
    assert(getprocargv(10, buf, sizeof(buf)) == -P9_EACCES);
    assert(!GetCommandForPid(10, &got, &n) && !got && !n);
    current->uid = 2;
    assert(GetCommandForPid(10, &got, &n) && n == 4 && !got[n]);
    for (int i = 0; i < n; i++) assert(!strcmp(got[i], args[i]));
    free(got);
    ptable.proc[0].state = ZOMBIE;
    assert(!GetCommandForPid(10, &got, &n) && !got && !n);
    memset(too_long, 'a', sizeof(too_long) - 1);
    too_long[sizeof(too_long) - 1] = 0;
    char *large[] = {too_long, NULL};
    setprocimage("large", large);
    assert(current->argvlen == 0);
    assert(getprocargv(11, buf, sizeof(buf)) == -P9_ENOENT);
    puts("process argv snapshot and window maker command lookup tests passed");
}
''')
    subprocess.run(cc + ['-O2', '-I' + str(root / 'include'), str(test), '-o', str(work / 'argv-test')], check=True)
    subprocess.run([str(work / 'argv-test')], check=True)

    source = (wm / 'WINGs/wfont.c').read_text()
    draw = source[source.index('void WMDrawString('):source.index('WMFont *WMCopyFontWithStyle(')]
    test = work / 'draw-test.c'
    test.write_text(r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef REAL_XFT
#include <X11/Xft/Xft.h>
#else
typedef unsigned long Drawable;
typedef unsigned char XftChar8;
typedef struct { unsigned short red, green, blue, alpha; } XRenderColor;
typedef struct { unsigned long pixel; XRenderColor color; } XftColor;
typedef struct { unsigned long pixel; unsigned short red, green, blue; } XColor;
typedef struct { int unused; } XftFont;
typedef struct { Drawable drawable; int live; } XftDraw;
static void XftDrawChange(XftDraw *d, Drawable target) { d->drawable = target; d->live = 0; }
static void XftDrawStringUtf8(XftDraw *d, const XftColor *c, XftFont *f, int x, int y, const XftChar8 *s, int len) { d->live = 1; }
static void XftDrawRect(XftDraw *d, const XftColor *c, int x, int y, unsigned w, unsigned h) { d->live = 1; }
#endif
typedef struct { XftDraw *xftdraw; Drawable stable; } WMScreen;
typedef struct { XColor color; unsigned short alpha; } WMColor;
typedef struct { XftFont *font; int y, height; } WMFont;
#define W_DRAWABLE(s) ((s)->stable)
#define W_PIXEL(c) ((c)->color.pixel)
#define wassertr assert
static unsigned WMWidthOfString(WMFont *f, const char *text, int len) { return 32; }
''' + draw + r'''
#ifdef REAL_XFT
static int errors;
static int handler(Display *d, XErrorEvent *e) { errors++; fprintf(stderr, "X error %u request %u/%u\n", e->error_code, e->request_code, e->minor_code); return 0; }
int main(void)
{
    Display *d = XOpenDisplay(NULL); assert(d);
    int screen = DefaultScreen(d);
    Window root = RootWindow(d, screen);
    WMScreen s = { XftDrawCreate(d, root, DefaultVisual(d, screen), DefaultColormap(d, screen)), root };
    assert(s.xftdraw);
    WMFont f = { XftFontOpenName(d, screen, "monospace:size=12"), 12, 16 };
    assert(f.font);
    WMColor c = { .color = { .pixel = WhitePixel(d, screen), .red = 65535, .green = 65535, .blue = 65535 }, .alpha = 65535 };
    WMColor b = { .color = { .pixel = BlackPixel(d, screen) }, .alpha = 65535 };
    XSetErrorHandler(handler);
    for (int i = 0; i < 20; i++) {
        Window w = XCreateSimpleWindow(d, root, 0, 0, 100, 50, 0, 0, 0);
        XMapWindow(d, w);
        if (i % 2) WMDrawImageString(&s, w, &c, &b, &f, 0, 0, "hello", 5);
        else WMDrawString(&s, w, &c, &f, 0, 0, "hello", 5);
        XDestroyWindow(d, w);
        XSync(d, False);
    }
    XftDrawDestroy(s.xftdraw);
    XftFontClose(d, f.font);
    XSync(d, False);
    XCloseDisplay(d);
    assert(!errors);
    puts("real XRender window destruction regression passed");
}
#else
int main(void)
{
    XftDraw d = {1, 0}; WMScreen s = {&d, 1}; WMColor c = {0}; WMFont f = {0};
    WMDrawString(&s, 2, &c, &f, 0, 0, "a", 1);
    assert(d.drawable == 1 && !d.live);
    WMDrawImageString(&s, 3, &c, &c, &f, 0, 0, "a", 1);
    assert(d.drawable == 1 && !d.live);
    puts("WINGs drawing lifetime tests passed");
}
#endif
''')
    subprocess.run(cc + ['-O2', str(test), '-o', str(work / 'draw-test')], check=True)
    subprocess.run([str(work / 'draw-test')], check=True)
    if '--xrender' in sys.argv:
        deps = root / 'usr/x11/windowmaker/fontdeps/vendor'
        includes = [deps / 'libXft-2.3.9/include', deps / 'libXrender-0.9.12/include',
                    deps / 'fontconfig-2.15.0', root / 'usr/x11/vendor/freetype/include']
        subprocess.run(cc + ['-O2', '-DREAL_XFT'] + ['-I' + str(p) for p in includes] +
                       [str(test), '-l:libXft.so.2', '-lX11', '-o', str(work / 'real-draw-test')], check=True)
        subprocess.run(['xvfb-run', '-a', str(work / 'real-draw-test')], check=True)
