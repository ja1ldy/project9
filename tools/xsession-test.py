import os
import shlex
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory() as directory:
    work = pathlib.Path(directory)
    bindir = work / 'bin'
    bindir.mkdir()
    config = work / 'fvwmrc'
    config.touch()

    def stub(name):
        path = bindir / name
        path.write_text('#!/bin/sh\nprintf "%s\\n" "' + name + '" "$@"\n')
        path.chmod(0o755)
        return path

    for name in ('fvwm', 'wmaker', 'tinyx', 'xinit', 'xterm', 'xclock'):
        stub(name)

    def run(source, args=(), wm=None):
        script = work / 'script'
        text = source.read_text().replace('/usr/X11/bin', str(bindir)).replace('/etc/fvwmrc', str(config))
        if wm is not None:
            text = text.replace('wm=wmaker', 'wm=' + wm)
        script.write_text(text)
        return subprocess.run(['/bin/sh', str(script), *args], capture_output=True, text=True)

    rc = root / 'usr/x11/apps/.xinitrc'
    shim = work / 'shim'
    shim.mkdir()
    (shim / 'user.h').write_text('#include <stdlib.h>\n#include <string.h>\n')
    parser_test = work / 'parse-test.c'
    parser_test.write_text(r'''#include <stdio.h>
#include <stdlib.h>
#include "sh.h"
int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "r");
    if (!f) return 2;
    char buf[SH_INPUT];
    size_t n = fread(buf, 1, sizeof(buf)-1, f);
    if (ferror(f) || !feof(f)) { fclose(f); return 2; }
    fclose(f);
    buf[n] = 0;
    const char *error = NULL;
    struct command *tree = NULL;
    int status = parse(buf, &tree, &error);
    if (status) fprintf(stderr, "%s\n", error);
    discard_parse();
    return status;
}
''')
    parser = work / 'pksh-parser'
    subprocess.run(shlex.split(os.environ.get('HOSTCC', 'cc')) + [
        '-O2', '-I' + str(shim), '-I' + str(root / 'usr/shell'),
        '-idirafter', str(root / 'include'), str(parser_test),
        str(root / 'usr/shell/parse.c'), str(root / 'usr/shell/scan.c'),
        '-o', str(parser)], check=True)
    for source in (rc, root / 'rootfs/etc/profile', root / 'rootfs/etc/rc'):
        subprocess.run([str(parser), str(source)], check=True)
    bad_rc = work / 'old-xinitrc'
    bad_rc.write_text('case "$wm" in\nfvwm) exec fvwm ;;\nesac\n')
    assert subprocess.run([str(parser), str(bad_rc)], capture_output=True).returncode == 1
    result = run(rc)
    assert result.returncode == 0 and result.stdout.strip() == 'wmaker', result
    result = run(rc, wm='fvwm')
    assert result.returncode == 0 and result.stdout.splitlines() == ['fvwm', '-f', str(config)], result
    (bindir / 'wmaker').unlink()
    result = run(rc, wm='wmaker')
    assert result.returncode == 0 and result.stdout.splitlines() == ['fvwm', '-f', str(config)], result
    (bindir / 'fvwm').unlink()
    assert run(rc).stdout.strip() == 'xterm'
    (bindir / 'xterm').unlink()
    assert run(rc).stdout.strip() == 'xclock'
    result = run(rc, wm='invalid')
    assert result.returncode == 1 and 'unknown window manager' in result.stderr, result
    result = run(root / 'usr/x11/apps/.xserverrc', (':0', 'arg with spaces'))
    assert result.returncode == 0 and result.stdout.splitlines() == ['tinyx', ':0', 'arg with spaces'], result
    result = run(root / 'build/i386/x11-upstream/bin/startx', ('xterm', '-name', 'two words', '--', ':0'))
    assert result.returncode == 0 and result.stdout.splitlines() == ['xinit', 'xterm', '-name', 'two words', '--', ':0'], result
print('x session script tests passed')
