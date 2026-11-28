import os
import pathlib
import shlex
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent
source = (root / 'usr/x11/windowmaker/vendor/WindowMaker-0.96.0/src/session.c').read_text()
save = source[source.index('static WMPropList *sApplications'):source.index('static int getBool')]
save += source[source.index('static WMPropList *makeWindowState'):source.index('void wSessionClearState')]

with tempfile.TemporaryDirectory() as tmp:
    work = pathlib.Path(tmp)
    test = work / 'session.c'
    test.write_text(r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
typedef uintptr_t Window;
#define None 0
#define True 1
#define MAX_WINDOW_SHORTCUTS 4
#define WANotFound -1
#define WFLAGP(w, field) ((w)->flags.field)
#define wmalloc malloc
#define wfree free
typedef struct { int n; void *items[16]; } WMArray;
typedef struct { char text[512]; int n; } WMPropList;
typedef struct { char *wm_instance; char *command; void *dock; } WAppIcon;
typedef struct { WAppIcon *app_icon; } WApplication;
typedef struct { WAppIcon *icon_array[1]; } Dock;
typedef struct WDrawerChain { struct WDrawerChain *next; Dock *adrawer; } WDrawerChain;
typedef struct { char *name; void *clip; } Workspace;
typedef struct { int workspace; } Frame;
typedef struct WWindow WWindow;
typedef struct {
    Window root_win; WWindow *focused_window;
    WMPropList *session_state; Workspace **workspaces;
    int current_workspace, workspace_count;
    WMArray *shortcutWindows[MAX_WINDOW_SHORTCUTS];
    void *dock; WDrawerChain *drawers;
} WScreen;
struct WWindow {
    WScreen *screen_ptr; Window orig_main_window, client_win, main_window, transient_for;
    WWindow *prev; Frame *frame; int frame_x, frame_y;
    struct { int width, height; } client;
    struct { unsigned shaded, miniaturized, maximized, hidden, shared_appicon, dont_save_session; } flags;
};
static WMPropList pool[256];
static unsigned used;
static int saved;
static char commands[16][512];
static WMPropList *new_pl(void) { assert(used < 256); return &pool[used++]; }
static WMPropList *WMCreatePLString(const char *s) { WMPropList *p = new_pl(); snprintf(p->text, sizeof(p->text), "%s", s); return p; }
static WMPropList *WMCreatePLDictionary(WMPropList *k, ...) {
    WMPropList *p = new_pl(); va_list ap; va_start(ap, k);
    while (k) { WMPropList *v = va_arg(ap, WMPropList *); if (!strcmp(k->text, "Command")) snprintf(p->text, sizeof(p->text), "%s", v->text); k = va_arg(ap, WMPropList *); }
    va_end(ap); return p;
}
static WMPropList *WMCreatePLArray(void *unused) { return new_pl(); }
static void WMReleasePropList(WMPropList *p) {}
static void WMPutInPLDictionary(WMPropList *p, WMPropList *k, WMPropList *v) { if (!strcmp(k->text, "Applications")) saved = v->n; }
static void WMRemoveFromPLDictionary(WMPropList *p, WMPropList *k) {}
static void WMAddToPLArray(WMPropList *p, WMPropList *v) { assert(p->n < 16); strcpy(commands[p->n++], v->text); }
static WMArray *WMCreateArray(int n) { return calloc(1, sizeof(WMArray)); }
static int WMGetFirstInArray(WMArray *a, void *v) { for (int i = 0; i < a->n; i++) if (a->items[i] == v) return i; return WANotFound; }
static void WMAddToArray(WMArray *a, void *v) { assert(a->n < 16); a->items[a->n++] = v; }
static void WMFreeArray(WMArray *a) { free(a); }
static WAppIcon icon = { .command = "dock-command" };
static WApplication app = { &icon };
static WApplication *wApplicationOf(Window win) { return win == 10 ? &app : NULL; }
static char *GetCommandForWindow(Window win) { return win == 2 ? strdup("xterm") : win == 3 ? strdup("netsurf") : NULL; }
static int PropGetWMClass(Window win, char **c, char **i) { *c = strdup("class"); *i = strdup("instance"); return 1; }
''' + save + r'''
int main(void)
{
    Workspace ws = { "Workspace 1", NULL }, *workspaces[] = { &ws };
    WScreen scr = { .root_win = 1, .workspaces = workspaces, .workspace_count = 1 };
    Frame frame = { 0 };
    WWindow missing = { .screen_ptr = &scr, .client_win = 4, .frame = &frame };
    WWindow first = { .screen_ptr = &scr, .client_win = 2, .frame = &frame, .prev = &missing };
    WWindow second = { .screen_ptr = &scr, .client_win = 3, .frame = &frame, .prev = &first };
    WWindow grouped = { .screen_ptr = &scr, .client_win = 5, .orig_main_window = 10, .main_window = 10, .frame = &frame, .prev = &second };
    WWindow duplicate = grouped;
    duplicate.client_win = 6;
    duplicate.prev = &grouped;
    scr.focused_window = &duplicate;
    make_keys();
    assert(makeWindowState(&missing, NULL) == NULL);
    assert(!strcmp(makeWindowState(&first, NULL)->text, "xterm"));
    first.orig_main_window = 11;
    assert(!strcmp(makeWindowState(&first, NULL)->text, "xterm"));
    first.orig_main_window = None;
    assert(!strcmp(makeWindowState(&grouped, &app)->text, "dock-command"));
    wSessionSaveState(&scr);
    assert(saved == 3);
    assert(!strcmp(commands[0], "dock-command"));
    assert(!strcmp(commands[1], "netsurf"));
    assert(!strcmp(commands[2], "xterm"));
    puts("window maker session save tests passed");
    return 0;
}
''')
    cc = shlex.split(os.environ.get('HOSTCC', 'cc'))
    subprocess.run(cc + ['-O2', '-Wall', str(test), '-o', str(work / 'session')], check=True)
    subprocess.run([str(work / 'session')], check=True)
