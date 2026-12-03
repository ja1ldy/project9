# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

source = Path('usr/x11/main.c').read_text()
limits = source[source.index('enum { client_limit'):source.index('static int\nlistener(')]
admission = source[source.index('static void\nacceptpeer('):source.index('static int\nmultiplex(')]
program = r'''
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#define FD_SETSIZE 64
#define TINYX_OK 0
typedef int tinyx_server;
typedef int tinyx_client;
struct queue { int unused; };
static int nextfd = 10, rejected, fail_open, fail_nonblock, fail_accept, opened;
static int accept(int fd, void *a, void *b) {
    assert(fd == 1 && !a && !b);
    return fail_accept ? -1 : nextfd++;
}
static int nonblock(int fd) { assert(fd >= 10); return fail_nonblock ? -1 : 0; }
static int tinyx_client_open(tinyx_server *s, void *config, tinyx_client **c) {
    assert(s && !config);
    if (fail_open) return 1;
    *c = s; opened++; return TINYX_OK;
}
static int close(int fd) { assert(fd >= 10); rejected++; return 0; }
''' + limits + admission + r'''
int main(void) {
    tinyx_server server = 1;
    struct link peers[client_limit] = {0};
    assert(client_limit == 32 && listener_backlog == 8);
    for (int i = 0; i < client_limit; i++) peers[i].fd = -1;
    for (int i = 0; i < client_limit; i++) {
        acceptpeer(&server, 1, peers);
        assert(peers[i].fd == 10+i && peers[i].client == &server);
    }
    assert(opened == 32 && rejected == 0);
    acceptpeer(&server, 1, peers);
    assert(opened == 32 && rejected == 1);
    for (int i = 0; i < client_limit; i++) assert(peers[i].fd == 10+i);
    peers[7].fd = -1; peers[7].client = NULL;
    fail_nonblock = 1;
    acceptpeer(&server, 1, peers);
    assert(peers[7].fd == -1 && rejected == 2);
    fail_nonblock = 0; fail_open = 1;
    acceptpeer(&server, 1, peers);
    assert(peers[7].fd == -1 && rejected == 3);
    fail_open = 0; fail_accept = 1;
    acceptpeer(&server, 1, peers);
    assert(peers[7].fd == -1 && rejected == 3);
    fail_accept = 0;
    acceptpeer(&server, 1, peers);
    assert(peers[7].fd == 45 && opened == 33 && rejected == 3);
    puts("x11 bridge admission, saturation, rejection and slot reuse passed");
}
'''
with tempfile.TemporaryDirectory(prefix='p9-x11-clients-') as td:
    path = Path(td)
    (path / 'test.c').write_text(program)
    cc = shlex.split(os.environ.get('HOSTCC') or 'cc')
    subprocess.run(cc + ['-std=c11', '-Wall', '-Wextra', '-Werror',
                         str(path / 'test.c'), '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)
