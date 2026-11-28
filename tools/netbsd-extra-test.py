# project9 contributions are under isc see license for scope and upstream terms
import os
import pathlib
import shlex
import subprocess
import tempfile
root = pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory() as d:
    work = pathlib.Path(d)
    header = work / 'host.h'
    header.write_text('''#include <sys/cdefs.h>
#include <stddef.h>
#include <wchar.h>
#define __RCSID(s)
#define _DIAGASSERT(x) ((void)0)
#define __UNCONST(p) ((void *)(const void *)(p))
#define __weak_alias(a,b)
#define __arraycount(a) (sizeof(a)/sizeof((a)[0]))
size_t wcslcpy(wchar_t *,const wchar_t *,size_t),wcslcat(wchar_t *,const wchar_t *,size_t);
char *strnstr(const char *,const char *,size_t);
''')
    vendor = root / 'usr/libc/vendor/netbsd'
    strings = 'memccpy memrchr stpcpy stpncpy strnstr strcasestr strpbrk memmem strchrnul ffs wcscat wcschr wcscmp wcscpy wcscspn wcslcat wcslcpy wcslen wcsncat wcsncmp wcsncpy wcsnlen wcspbrk wcsrchr wcsspn wcsstr wcstok wmemchr wmemcmp wmemcpy wmemmove wmemset'.split()
    stdlib = 'bsearch div ldiv labs'.split()
    target = work / 'bsdextra'
    subprocess.run(shlex.split(os.environ.get('HOSTCC','cc')) + ['-O2','-D_GNU_SOURCE','-fno-builtin','-include',str(header),'-idirafter',str(root/'usr/libc/compat'),str(root/'usr/libc/tests/bsdextra.c')] + [str(vendor/'string'/(x+'.c')) for x in strings] + [str(vendor/'stdlib'/(x+'.c')) for x in stdlib] + ['-o',str(target)],check=True)
    subprocess.run([str(target)],check=True)
    print('additional netbsd libc routine tests passed')
