# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
source = (root / 'usr/x11/vendor/tinyx/dix/dispatch.c').read_text()
body = source[source.index('int\nDoGetImage('):source.index('\nint\nProcGetImage(')]
program = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned int Mask, Drawable;
typedef void *pointer;
typedef struct { int errorValue, sequence, noClientException; } Client, *ClientPtr;
typedef struct draw *DrawablePtr;
typedef struct screen {
    int width, height;
    void (*GetImage)(DrawablePtr, int, int, int, int, int, Mask, pointer);
} Screen;
struct draw { int type, x, y, width, height, depth; Screen *pScreen; };
typedef struct { struct draw draw; int realized; } Window, *WindowPtr;
typedef struct { unsigned type, sequenceNumber, depth, visual, length; char pad[12]; } xGetImageReply;
#define sz_xGetImageReply 32
#define DRAWABLE_WINDOW 1
#define XYPixmap 1
#define ZPixmap 2
#define BadValue 2
#define BadMatch 8
#define BadAlloc 11
#define None 0
#define X_Reply 1
#define IMAGE_BUFSIZE (64*1024)
#define LOG2_BYTES_PER_SCANLINE_PAD 2
#define wBorderWidth(w) (0)
#define wVisual(w) (1)
#define SECURITY_VERIFY_DRAWABLE(p,id,c,a) do { (void)(id); (p) = &window.draw; } while(0)
#define SET_DBE_SRCBUF(p,id) ((void)0)
#define PixmapBytePad(w,d) (((w)*(d)+31)/32*4)
#define BitmapBytePad(w) (((w)+31)/32*4)
#define Ones(v) __builtin_popcount(v)
#define BitsPerPixel(d) (d)
#define ClientOrder(c) ((void)(c),0)
#define min(a,b) ((a)<(b)?(a):(b))
#define ALLOCATE_LOCAL(n) __builtin_alloca(n)
#define DEALLOCATE_LOCAL(p) ((void)(p))
static unsigned allocations, frees, replies, images, writes;
static size_t allocated, written;
static int fail;
static char *live;
static void *checked_malloc(size_t n) {
    assert(!live && n > 0);
    allocations++;
    allocated=n;
    if(fail) return NULL;
    live=malloc(n);
    assert(live);
    return live;
}
static void checked_free(void *p) { assert(p && p==live); free(p); live=NULL; frees++; }
static void get_image(DrawablePtr p, int x, int y, int w, int h, int fmt, Mask mask, pointer buf) {
    size_t n=(fmt==ZPixmap?PixmapBytePad(w,p->depth):BitmapBytePad(w))*h;
    (void)x; (void)y; (void)mask;
    assert(live && (char*)buf>=live && (char*)buf+n<=live+allocated);
    memset(buf,0x5a,n); images++;
}
static Screen screen={1024,768,get_image};
static Window window={{0,0,0,1024,768,32,&screen},1};
static void WriteReplyToClient(ClientPtr c, size_t n, void *buf) {
    (void)c; (void)buf; assert(n==sizeof(xGetImageReply)); replies++;
}
static void ReformatImage(char *buf,int n,int bpp,int order) {
    (void)bpp; (void)order; assert(buf==live && n>=0 && (size_t)n<=allocated);
}
static int WriteToClient(ClientPtr c,int n,char *buf) {
    (void)c; assert(buf==live && n>=0 && (size_t)n<=allocated); written+=n; writes++; return n;
}
#define malloc checked_malloc
#define free checked_free
''' + body + r'''
#undef malloc
#undef free
static void reset(void) {
    assert(!live); allocations=frees=replies=images=writes=0; allocated=written=0; fail=0;
}
int main(void) {
    Client storage={0};
    ClientPtr c=&storage;
    xGetImageReply *reply=NULL;
    reset();
    assert(DoGetImage(c,ZPixmap,1,0,0,256,128,~0U,NULL)==0);
    assert(allocations==1 && allocated==65536 && frees==1 && replies==1 && images==2 && writes==2 && written==131072);
    reset(); fail=1;
    assert(DoGetImage(c,ZPixmap,1,0,0,256,128,~0U,NULL)==BadAlloc);
    assert(allocations==1 && !frees && !replies && !images && !writes);
    reset();
    assert(DoGetImage(c,ZPixmap,1,0,0,0,128,~0U,NULL)==0);
    assert(allocated==1 && frees==1 && replies==1 && !images && !writes);
    reset();
    assert(DoGetImage(c,XYPixmap,1,0,0,256,128,3,NULL)==0);
    assert(allocated==4096 && frees==1 && images==2 && written==8192);
    reset();
    assert(DoGetImage(c,ZPixmap,1,0,0,256,128,~0U,&reply)==0);
    assert((char*)reply==live && allocated==131104 && !frees && !replies && images==1 && !writes);
    checked_free(reply);
    reset(); fail=1;
    assert(DoGetImage(c,ZPixmap,1,0,0,256,128,~0U,&reply)==BadAlloc);
    assert(!replies && !images && !writes);
    puts("TinyX GetImage heap buffer, allocation failure, zero-size, planar and caller ownership tests passed");
    return 0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'test.c'
    path.write_text(program)
    exe = path.with_suffix('')
    subprocess.run(shlex.split(os.environ.get('HOSTCC', 'cc')) +
                   ['-std=gnu99', '-O2', '-Wall', '-Wextra', '-Werror', str(path), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
