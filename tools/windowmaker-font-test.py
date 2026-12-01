# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
source = (root / 'usr/x11/windowmaker/vendor/WindowMaker-0.96.0/WPrefs.app/FontSimple.c').read_text()
records = source[source.index('typedef struct {\n\tint weight;'):source.index('typedef struct _Panel')]
lookup = source[source.index('static int compare_family('):source.index('static char *getSelectedFont(')]
program = r'''
#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define FC_FAMILY "family"
#define FC_WEIGHT "weight"
#define FC_WIDTH "width"
#define FC_SLANT "slant"
#define FC_WEIGHT_MEDIUM 100
#define FC_WEIGHT_BOLD 200
#define FC_WIDTH_NORMAL 100
#define FC_SLANT_ROMAN 0
#define FcResultMatch 0
typedef unsigned char FcChar8;
typedef struct { const char *name; } FcPattern;
typedef struct { int nfont; FcPattern **fonts; } FcFontSet;
typedef int FcObjectSet;
static FcPattern patterns[] = {{"mono"}, {"serif test"}, {"mono"}, {NULL}};
static FcPattern *entries[] = {patterns, patterns+1, patterns+2, patterns+3};
static FcFontSet result = {0, entries};
static int mode, released;
static FcPattern *FcPatternCreate(void) { return mode == 2 ? NULL : patterns; }
static FcObjectSet *FcObjectSetBuild(const char *first, ...) { static int object; (void)first; return mode == 3 ? NULL : &object; }
static FcFontSet *FcFontList(void *config, FcPattern *pat, FcObjectSet *os) { assert(!config && pat && os); return mode == 1 ? NULL : &result; }
static int FcPatternGetString(FcPattern *p, const char *key, int i, FcChar8 **name) { (void)key; (void)i; if(!p->name) return 1; *name=(FcChar8*)p->name; return 0; }
static int FcPatternGetInteger(FcPattern *p, const char *key, int i, int *value) { (void)p; (void)key; (void)i; (void)value; return 1; }
static void FcFontSetDestroy(FcFontSet *s) { assert(s==&result); released++; }
static void FcObjectSetDestroy(FcObjectSet *o) { assert(o); }
static void FcPatternDestroy(FcPattern *p) { assert(p); }
static void *wmalloc(size_t n) { void *p=calloc(1,n+32); assert(p && n); memset((char*)p+n,0xa5,32); return p; }
static void *wrealloc(void *p,size_t n) { p=realloc(p,n); assert(p); return p; }
static char *wstrdup(const char *s) { char *p=strdup(s); assert(p); return p; }
''' + records + r'''
typedef struct { FontList *fonts; } _Panel;
''' + lookup + r'''
int main(void) {
    for (mode=0;mode<4;mode++) {
        for (int n=0;n<=4;n++) {
            _Panel p={0};
            result.nfont=n;
            released=0;
            lookup_available_fonts(&p);
            int real=mode ? 0 : n>1 ? 2 : n;
            int capacity=mode ? 2 : n+2;
            assert(p.fonts && p.fonts->familyn==real+2);
            assert(!strcmp(p.fonts->families[real].name,"sans serif"));
            assert(!strcmp(p.fonts->families[real+1].name,"serif"));
            unsigned char *end=(unsigned char *)(p.fonts->families+capacity);
            for(int i=0;i<32;i++) assert(end[i]==0xa5);
            assert(released==(mode==0));
            for(int i=0;i<p.fonts->familyn;i++) {
                free(p.fonts->families[i].name);
                free(p.fonts->families[i].styles);
            }
            free(p.fonts->families);
            free(p.fonts);
        }
    }
    puts("WPrefs font enumeration capacity and unavailable-font fallback tests passed");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'test.c'
    path.write_text(program)
    executable = path.with_suffix('')
    subprocess.run(shlex.split(os.environ.get('HOSTCC', 'cc')) +
                   ['-std=gnu99', '-O2', '-Wall', '-Wextra', str(path), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
