import os
import pathlib
import shlex
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent
wm = root / 'usr/x11/windowmaker'
source = wm / 'vendor/WindowMaker-0.96.0/wrlib'
xlib = root / 'usr/x11/fvwm/vendor/libX11/src'
cc = shlex.split(os.environ.get('HOSTCC', 'cc'))
with tempfile.TemporaryDirectory() as tmp:
    work = pathlib.Path(tmp)
    (work / 'WINGs').mkdir()
    (work / 'WINGs/WUtil.h').write_text('const char *wusergnusteppath(void);\n')
    (work / 'config.h').write_text('')
    (work / 'wraster.h').write_text('\n'.join(line for line in (source / 'wraster.h.in').read_text().splitlines() if '@USE_XSHM@' not in line) + '\n')
    test = work / 'test.c'
    test.write_text(r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include "p9-rgb.h"
#include "wraster.h"
static size_t test_strlcpy(char *dst, const char *src, size_t size)
{
    size_t n = strlen(src);
    if (size) { size_t count = n < size - 1 ? n : size - 1; memcpy(dst, src, count); dst[count] = 0; }
    return n;
}
static int legacy_mkdir(const char *path, mode_t mode)
{
    int rc = mkdir(path, mode);
    if (rc < 0 && errno == EEXIST) errno = EACCES;
    return rc;
}
const char *wusergnusteppath(void) { return NULL; }
#define mkdir legacy_mkdir
#define strlcpy test_strlcpy
#define main installer_main
#include "wmaker-inst.c"
#undef main
#undef mkdir
int main(int argc, char **argv)
{
    XColor c = {0};
    assert(argc == 2);
    assert(p9_parse_rgb("rgb:a6/a6/b6", &c));
    assert(c.red == 0xa6a6 && c.green == 0xa6a6 && c.blue == 0xb6b6);
    assert(p9_parse_rgb("rgb:f/00/1234", &c));
    assert(c.red == 65535 && c.green == 0 && c.blue == 0x1234);
    assert(p9_parse_rgb("rgb:abc/DEF/0", &c));
    assert(c.red == (0xabcU * 65535U / 4095U) && c.blue == 0);
    assert(!p9_parse_rgb("rgb:00//00", &c));
    assert(!p9_parse_rgb("rgb:00000/0/0", &c));
    assert(!p9_parse_rgb("rgb:00/00/00/00", &c));
    assert(!p9_parse_rgb("rgb:zz/00/00", &c));
    char path[4096], file[4096];
    snprintf(path, sizeof(path), "%s/GNUstep/Defaults", argv[1]);
    assert(ensure_directory(path) == 0);
    assert(ensure_directory(path) == 0);
    snprintf(file, sizeof(file), "%s/DefaultsFile", argv[1]);
    FILE *f = fopen(file, "w"); assert(f); fclose(f);
    assert(ensure_directory(file) < 0 && errno == ENOTDIR);
    RReleaseImage(NULL);
    assert(RCloneImage(NULL) == NULL);
    RImage *img = RCreateImage(4, 4, 0);
    assert(img);
    RImage *copy = RCloneImage(img);
    assert(copy && copy->width == 4);
    RReleaseImage(copy); RReleaseImage(img);
    puts("window maker startup regression tests passed");
    return 0;
}
''')
    subprocess.run(cc + ['-O2', '-ffunction-sections', '-fdata-sections', '-I' + str(work), '-I' + str(wm), '-I' + str(xlib), '-I' + str(source), '-I' + str(root / 'usr/x11/fvwm/vendor/libX11/include'), '-I' + str(root / 'usr/x11/vendor/xorgproto/include'), str(test), str(source / 'raster.c'), '-Wl,--gc-sections', '-o', str(work / 'test')], check=True)
    subprocess.run([str(work / 'test'), str(work)], check=True)
