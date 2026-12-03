# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

import os
from pathlib import Path
import resource
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
cc = shlex.split(os.environ.get('HOSTCC', 'cc'))
with tempfile.TemporaryDirectory(prefix='p9-pksh-') as tmp:
    work = Path(tmp)
    shell = work / 'pksh'
    sources = ['usr/bin/pksh.c', 'usr/shell/parse.c', 'usr/shell/scan.c',
               'usr/shell/vars.c', 'usr/shell/eval.c', 'usr/shell/glob.c', 'usr/shell/complete.c', 'usr/lib/execpath.c']
    names = ['printf', 'getcwd', 'getruid', 'getrgid', 'read', 'waitpid', 'isatty',
             'open', 'close', 'fcntl', 'umask', 'statx', 'lstatx', 'fstatx']
    flags = ['-O2', '-g', '-Wall', '-Werror', '-fno-builtin', '-iquote', str(root/'include'),
             '-iquote', str(root/'usr/shell')]
    sanitize = ['-fsanitize=undefined', '-fno-sanitize-recover=all'] if os.environ.get('P9_PKSH_UBSAN') else []
    flags += sanitize
    objects = []
    for i, source in enumerate(sources):
        obj = work / f'{i}.o'
        subprocess.run(cc + flags + ['-DP9_PKSH_HOST'] +
                       [f'-D{name}=p9_host_{name}' for name in names] +
                       (['-Dmain=p9_host_shell_main'] if i == 0 else []) +
                       ['-c', str(root/source), '-o', str(obj)], check=True)
        objects.append(str(obj))
    subprocess.run(cc + flags + ['-c', str(root/'tools/pksh-host.c'), '-o', str(work/'host.o')], check=True)
    subprocess.run(cc + sanitize + objects + [str(work/'host.o'), '-o', str(shell)], check=True)
    env = {'PATH': '/bin:/usr/bin', 'HOME': tmp, 'TERM': 'dumb', 'LC_ALL': 'C'}
    count = 0

    def run(script, expected='', code=0, extra=(), **kwargs):
        global count
        child_env = dict(env, **kwargs.pop('extra_env', {}))
        result = subprocess.run([shell, '-c', script, 'test', *extra], cwd=work, env=child_env,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=12, **kwargs)
        assert (result.returncode, result.stdout.decode()) == (code, expected), (script, result)
        count += 1
        return result

    # exercise the real package frontend with isolated transport fixtures
    commands = work / 'pkg-bin'
    commands.mkdir()
    private = work / 'pkg-root'
    private.mkdir()
    (private / 'current.pub').touch()
    for name, body in {
        'whoami': 'echo root',
        'pkgfetch': 'if test "$1" = -v; then shift; fi; test "$1" = -o || exit 1; printf "data" > "$2"',
        'pkgplan': 'if test "$1" = -q; then echo hello-1.0; exit 0; fi; if test "$1" = -i; then shift; fi; test "$1" = -s && test "$6" = hello || exit 1; echo hello-1.0-i386.tar.gz',
    }.items():
        command = commands / name
        command.write_text('#!/bin/sh\n' + body + '\n')
        command.chmod(0o755)
    frontend = (root / 'usr/pkg/pkg_add').read_text().replace(
        'PATH=/bin:/usr/bin', f'PATH={commands}:/bin:/usr/bin').replace(
        '/etc/pkg/keys/current.pub', str(private / 'current.pub')).replace(
        '/root', str(private))
    result = run(frontend, 'hello-1.0-i386.tar.gz\npkg_add: hello-1.0-i386.tar.gz verified only; no files installed\n',
                 extra=('-n', 'hello'))
    assert b'fetching repository index for hello' in result.stderr
    assert b'authenticating repository index' in result.stderr
    assert b'downloading hello-1.0-i386.tar.gz' in result.stderr
    assert not (private / '.pkg-check').exists()
    run(frontend, code=1, extra=('-n', 'missing'))
    assert not (private / '.pkg-check').exists()
    (private / '.pkg-check').mkdir()
    run(frontend, code=1, extra=('-n', 'hello'))
    assert (private / '.pkg-check').is_dir()
    (private / '.pkg-check').rmdir()
    run(frontend, 'hello-1.0-i386.tar.gz\npkg_add: hello-1.0-i386.tar.gz installed successfully\n', extra=('hello',))
    run(frontend, code=2, extra=())
    info = (root / 'usr/pkg/pkg_info').read_text().replace(
        'PATH=/bin:/usr/bin', f'PATH={commands}:/bin:/usr/bin')
    run(info, 'hello-1.0\n')

    run('echo "$(printf \'one\\n\\n\')"', 'one\n')
    run('echo "$(echo "$(echo inner)")"', 'inner\n')
    run('echo "$(echo \'a)b\'; echo c)"', 'a)b\nc\n')
    run('echo "$( (echo grouped) | cat)"', 'grouped\n')
    run('echo "$(echo a # )\necho b)"', 'a\nb\n')
    run('x=outer; echo "$(x=inner; echo "$x")"; echo "$x"', 'inner\nouter\n')
    run('echo "$(echo once >> count; echo value)"; cat count', 'value\nonce\n')
    run('x=$(false); echo "$?"', '1\n')
    run('x=$(exit 125); echo "$?"', '125\n')
    run('echo "$(echo $1)"; echo "$1"', 'space word\nspace word\n', extra=('space word',))
    run('x=$(echo $$); test "$x" = "$$"')
    run('echo "$(printf \'a\\000b\')"', code=1)
    run('echo "$(head -c 3000 /dev/zero)"', code=1)
    run('echo "$(printf \'%2048s\' x)"', code=1)
    run('echo "$(if true; then echo bad)"', code=1)
    run('echo "$(echo unfinished"', code=2)
    run('echo $((1+2))', code=2)
    run('echo ' + '$('*9 + 'echo deep' + ')'*9, code=2)
    run('echo one \\\n two', 'one two\n')
    run('v=" a  b "; printf "<%s>\\n" $v', '<a>\n<b>\n')
    run('v=" a  b "; printf "<%s>\\n" "$v"', '< a  b >\n')
    run('IFS=,; v=,a,,b,; printf "<%s>\\n" $v', '<>\n<a>\n<>\n<b>\n')
    run('IFS=" ,"; v="  a , , b  "; printf "<%s>\\n" $v', '<a>\n<>\n<b>\n')
    run('IFS=; v="a b"; printf "<%s>\\n" $v', '<a b>\n')
    run('IFS=,; printf "<%s>\\n" a,b', '<a,b>\n')
    run('set -- "a b" "" c; printf "<%s>\\n" "$@"', '<a b>\n<>\n<c>\n')
    run('set -- "a b" "" c; printf "<%s>\\n" $@', '<a>\n<b>\n<c>\n')
    run('set -- a "" b; printf "<%s>\\n" "pre$@post"', '<prea>\n<>\n<bpost>\n')
    run('set -- a b; IFS=,; printf "<%s>\\n" "$*"', '<a,b>\n')
    run('set -- a b c; shift 2; printf "%s:%s\\n" "$#" "$1"; set --; echo "$#"', '1:c\n0\n')
    run('set -- a; shift 2; echo "$? $1"', '1 a\n')
    run('set --; for i in "$@"; do echo bad; done; echo done', 'done\n')
    run('v=""; printf "<%s>\\n" $v "" "$v"', '<>\n<>\n')
    run('v=" a"; printf "<%s>\\n" ""$v', '<>\n<a>\n')
    run('v="a "; printf "<%s>\\n" $v""', '<a>\n<>\n')
    (work/'g').mkdir()
    for name in ('z.txt', 'a.txt', 'b.txt', '.hidden.txt', 'with space.txt', 'literal*'):
        (work/'g'/name).touch()
    (work/'g'/'nest').mkdir()
    (work/'g'/'nest'/'leaf').touch()
    (work/'g'/'dangling').symlink_to('missing')
    def complete(line, want, code=0):
        global count
        r = subprocess.run([shell], cwd=work, env=dict(env,P9_TEST_COMPLETE=line),
                           capture_output=True, timeout=5)
        assert (r.returncode, r.stdout.decode()) == (code, want), (line, r)
        count += 1
    complete('echo g/with', r'\ space.txt ')
    complete('echo g/n', 'est/')
    complete('echo g/literal', r'\* ')
    complete('echo g/.hid', 'den.txt ')
    complete('echo g/z', '.txt ')
    complete('echo g/', '')
    complete('echo g/no-match', '')
    complete('echo "g/z', '')
    complete('echo g/z ', '')
    complete('wai', 't ')
    complete('echo g/z; wai', 't ')
    run('printf "<%s>\\n" g/*.txt', '<g/a.txt>\n<g/b.txt>\n<g/with space.txt>\n<g/z.txt>\n')
    run('printf "<%s>\\n" g/[a-b].txt g/?.txt', '<g/a.txt>\n<g/b.txt>\n<g/a.txt>\n<g/b.txt>\n<g/z.txt>\n')
    run('echo g/.[h]*.txt; echo g/[!az].txt', 'g/.hidden.txt\ng/b.txt\n')
    run('echo g/*/leaf; echo g/n*/; echo g/dang*', 'g/nest/leaf\ng/nest/\ng/dangling\n')
    run('echo "g/*.txt" g/\\*.txt g/no-match* g/\'[\' g/literal\\*', 'g/*.txt g/*.txt g/no-match* g/[ g/literal*\n')
    run('v="g/?.txt"; printf "<%s>\\n" $v "$v"', '<g/a.txt>\n<g/b.txt>\n<g/z.txt>\n<g/?.txt>\n')
    run('set -f; echo g/*.txt; set +f; echo g/[ab].txt', 'g/*.txt\ng/a.txt g/b.txt\n')
    (work/'large').mkdir()
    for i in range(35):
        (work/'large'/str(i)).touch()
    run('echo large/*', code=1)
    run('echo a > saved; : > other; echo after; cat saved', 'after\na\n')
    run(': > restored 2>/not-a-directory/file; echo restored', 'restored\n')
    run(': 1>&-; echo restored', 'restored\n')
    run('exec > permanent; echo permanent; echo second', '')
    assert (work/'permanent').read_text() == 'permanent\nsecond\n'
    run('false & wait "$!"; echo "$?"', '1\n')
    run('true & p=$!; sleep 0.02; wait "$p"; echo "$?"; wait "$p"; echo "$?"', '0\n127\n')
    run('false & p=$!; echo inherited > "$!"; cat "$p"; wait "$p"; echo "$?"', 'inherited\n1\n')
    run('true & false & wait; echo "$?"', '0\n')
    run('printf "pipe\\n" | cat', 'pipe\n')
    run('if false; then echo bad; else echo ok; fi; for i in a b; do echo "$i"; done', 'ok\na\nb\n')
    run('echo should-not-run', code=126, extra_env={'P9_TEST_MISMATCH_UID': '1'})
    run('printf "  a  b  \\n" > readfile; read v < readfile; printf "<%s>\\n" "$v"', '<a  b>\n')
    (work/'readfile').write_bytes(b'a\\b\n')
    run('read -r v < readfile; printf "<%s>\\n" "$v"; read v < readfile; printf "<%s>\\n" "$v"', '<a\\b>\n<ab>\n')
    (work/'readfile').write_bytes(b'a\\\nb\n')
    run('read v < readfile; echo "$v"', 'ab\n')
    (work/'readfile').write_bytes(b'x'*2048 + b'\n')
    run('v=unchanged; read v < readfile; echo "$? $v"', '1 unchanged\n')
    run('cd g; cd -; test "$PWD" = "$1"', str(work)+'\n', extra=(str(work),))
    run('cd -', code=1)
    # real saved descriptor exhaustion after the dynamic loader has started
    def limited():
        resource.setrlimit(resource.RLIMIT_NOFILE, (4,4))
    run(': > exhausted; echo "$?"', '1\n', preexec_fn=limited)
    assert not (work/'exhausted').exists()
    run(': 1>&- 2>&-; echo "$?"', '1\n', preexec_fn=limited)
    run('if true; then sh -c \'test ! -e /proc/self/fd/3\'; fi > noleak; echo "$?"', '0\n')
    script = work/'input'
    script.write_bytes(b'#' + b'a'*262143)
    result = subprocess.run([shell, script], cwd=work, env=env, capture_output=True, timeout=5)
    assert result.returncode == 0, result
    script.write_bytes(b'#' + b'a'*262144)
    result = subprocess.run([shell, script], cwd=work, env=env, capture_output=True, timeout=5)
    assert result.returncode == 2, result
    script.write_bytes(b'echo unsafe\0\n')
    result = subprocess.run([shell, script], cwd=work, env=env, capture_output=True, timeout=5)
    assert result.returncode == 2 and not result.stdout, result
    count += 3
    result = subprocess.run([shell, root/'rootfs/usr/share/doc/pksh/smoke.sh'], cwd=work,
                            env=env, capture_output=True, timeout=15)
    assert result.returncode == 0 and result.stdout == b'PKSH SMOKE TESTS PASSED\n', result
    count += 1
    print(f'pksh full interpreter: {count} host cases passed (host syscall adapters, not native tty qualification)')
