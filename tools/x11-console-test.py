# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import os
import pathlib
import shlex
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent
cc = shlex.split(os.environ.get('HOSTCC', 'cc'))


def section(path, start, end):
    source = (root / path).read_text()
    pos = source.index(start)
    return source[pos:source.index(end, pos)]


with tempfile.TemporaryDirectory() as td:
    work = pathlib.Path(td)

    def run(name, text):
        source = work / (name + '.c')
        target = work / name
        source.write_text(text)
        subprocess.run(cc + ['-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-sign-compare',
                             '-idirafter', str(root / 'include'), str(source),
                             '-o', str(target)], check=True)
        subprocess.run([str(target)], check=True)

    for path in ('fs/fs.c', 'fs/legacy/fs.c'):
        run('access', r'''
#include <assert.h>
#include <stdio.h>
#include "devices.h"
#include "mode.h"
#include "stat.h"
typedef unsigned int uint;
#define I_SHADOW 0x8000
struct proc { unsigned uid; int console_session; unsigned gid; };
struct inode { unsigned mode, uid, gid, type, flags; int major, minor; };
static struct proc p = {1000, 0, 1000};
static struct proc *myproc(void) { return &p; }
static int procgroup(struct proc *pr, uint gid) { return pr->gid == gid; }
''' + section(path, 'int\ninodeaccess(', '\n}\n') + r'''
}
int main(void)
{
    struct inode i = {.type=T_DEV, .mode=0600, .major=DEV_FB};
    assert(!inodeaccess(&i, M_READ | M_WRITE));
    p.console_session=42;
    assert(inodeaccess(&i, M_READ | M_WRITE));
    i.major=DEV_KEYBOARD;
    assert(inodeaccess(&i, M_READ));
    i.major=DEV_POINTER; i.minor=POINTER_TOUCHPAD;
    assert(inodeaccess(&i, M_READ));
    i.minor=9; assert(!inodeaccess(&i, M_READ));
    i.major=DEV_USB; i.minor=0; assert(!inodeaccess(&i, M_READ));
    i.major=DEV_NET; assert(!inodeaccess(&i, M_READ));
    i.major=DEV_FB; i.mode=0400;
    assert(inodeaccess(&i, M_READ) && !inodeaccess(&i, M_WRITE));
    i.mode=0; assert(!inodeaccess(&i, M_READ));
    i.mode=0600; i.uid=1001; assert(!inodeaccess(&i, M_READ));
    i.uid=0; i.type=T_FILE; assert(!inodeaccess(&i, M_READ));
    i.flags=I_SHADOW; p.uid=0; assert(!inodeaccess(&i, M_READ));
    i.flags=0; i.type=T_DEV; assert(inodeaccess(&i, M_READ));
    puts("console device permissions passed");
    return 0;
}
''')

    run('raw-input', r'''
#include <assert.h>
#include <stdio.h>
#include "devices.h"
typedef unsigned int uint;
struct spinlock { int locked; };
static void acquire(struct spinlock *l) { assert(!l->locked); l->locked=1; }
static void release(struct spinlock *l) { assert(l->locked); l->locked=0; }
static void wakeup(void *p) { (void)p; }
static void selectnotify(void) {}
#define QUEUE_SIZE 64
''' + section('drivers/input/ps2.c', 'struct queue {', 'void\nps2key(') + r'''
int main(void)
{
    struct input_event e = {.type=INPUT_KEY, .code=42};
    (void)mouse; (void)touchpad; (void)usb_pointer;
    enqueue(&keyboard, &e);
    assert(keyboard.r == keyboard.w);
    ps2graphics(1);
    for(int n=0;n<70;n++) enqueue(&keyboard, &e);
    assert(keyboard.w-keyboard.r == QUEUE_SIZE);
    assert(keyboard.data[keyboard.r%QUEUE_SIZE].code==42);
    enqueue(&pointer, &e); enqueue(&touch, &e);
    ps2graphics(0);
    assert(keyboard.r == keyboard.w && pointer.r == pointer.w && touch.r == touch.w);
    enqueue(&keyboard, &e);
    assert(keyboard.r == keyboard.w);
    ps2graphics(1);
    assert(keyboard.r == keyboard.w);
    enqueue(&keyboard, &e);
    assert(keyboard.w-keyboard.r==1);
    puts("raw input graphics transitions and text mode isolation passed");
    return 0;
}
''')

    run('logout', r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define NPROC 8
#include "tty.h"
enum { UNUSED, EMBRYO, SLEEPING, STOPPED, RUNNABLE, RUNNING, ZOMBIE };
struct proc { int pid, sid, pgid, console_session, state, xstatus, killed; struct proc *parent; };
struct { int lock; struct proc proc[NPROC]; } ptable;
static struct proc *initproc = &ptable.proc[0];
static int ttyfg, sleeps;
static struct proc *myproc(void) { return initproc; }
static void acquire(int *l) { assert(!*l); *l=1; }
static void release(int *l) { assert(*l); *l=0; }
static int *foreground_slot(struct proc *p) { (void)p; return &ttyfg; }
static void reap(struct proc *p) { assert(p->state==ZOMBIE); p->state=UNUSED; }
static void sendsignal(struct proc *p, int sig) {
    assert(sig==SIGKILL); p->killed=1; p->state=RUNNABLE;
}
static int interrupted(struct proc *p) { (void)p; return 0; }
static void sleep(void *p, int *l) {
    assert(p==&ttyfg && *l); sleeps++;
    for(int i=1;i<NPROC;i++) if(ptable.proc[i].killed) ptable.proc[i].state=ZOMBIE;
}
''' + section('kernel/proc.c', 'int\njobctl(', '\nint\nsetsignalx(') + r'''
int main(void)
{
    struct proc *leader = &ptable.proc[1], *detached = &ptable.proc[2], *service=&ptable.proc[3];
    *initproc=(struct proc){.pid=1,.pgid=1,.state=RUNNING};
    *leader=(struct proc){.pid=20,.pgid=20,.sid=20,.console_session=20,.state=ZOMBIE,.parent=initproc};
    *detached=(struct proc){.pid=21,.pgid=21,.sid=21,.console_session=20,.state=STOPPED,.parent=initproc};
    *service=(struct proc){.pid=22,.pgid=22,.sid=22,.console_session=0,.state=RUNNABLE,.parent=initproc};
    ttyfg=20;
    assert(jobctl(20, JOB_FOREGROUND, 0)==0);
    assert(sleeps==1 && detached->killed && detached->state==UNUSED);
    assert(leader->state==UNUSED && !service->killed && ttyfg==1);
    puts("detached console descendants cleaned before next login passed");
    return 0;
}
''')

    run('xinit-socket', r'''
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define PROJECT9 1
#define Bool int
#define TRUE 1
#define FALSE 0
#define lstat mock_stat
#define getuid mock_uid
#define usleep mock_sleep
#define XOpenDisplay mock_display
static int gotSignal, scenario, probes;
static const char *displayNum=":0";
static void *xd;
static int mock_uid(void) { return 1000; }
static void mock_sleep(int n) { (void)n; }
static int mock_stat(const char *p, struct stat *s) {
    assert(!strcmp(p,"/tmp/.X11-unix/X0"));
    if(scenario==0) return -1;
    s->st_uid=scenario==1?0:1000;
    s->st_mode=(scenario==2?0140000|0777:scenario==3?0120000|0700:0140000|0700);
    return 0;
}
static void *mock_display(const char *p) { assert(!strcmp(p,":0")); probes++; return &probes; }
static int processTimeout(int n, char *p) { (void)n; (void)p; return scenario!=0; }
#ifndef S_ISSOCK
#define S_ISSOCK(m) (((m)&0170000)==0140000)
#endif
''' + section('usr/x11/apps/vendor/xinit/xinit.c', 'static Bool\nwaitforserver(', '\n/*\n * return TRUE') + r'''
int main(void)
{
    for(scenario=0;scenario<5;scenario++) {
        probes=0;
        assert(waitforserver()==(scenario==4));
        assert(probes==(scenario==4));
    }
    puts("xinit private socket ownership checks passed");
    return 0;
}
''')
