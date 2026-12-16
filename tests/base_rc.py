import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    top = Path(tmp)
    exe = Path(sys.argv[1]).resolve()
    for name in ('yes', 'head', 'wc', 'tee', 'basename', 'dirname', 'printenv', 'sleep', 'printf', 'tail', 'sort', 'uniq', 'grep', 'fgrep', 'tr', 'cmp', 'tty', 'stty', 'ln'):
        (top / name).symlink_to(exe)
    def run(name, *args, data=None):
        return subprocess.check_output([str(top/name), *args], input=data)
    assert run('printf', r'\033[2J\033[H') == b'\x1b[2J\x1b[H'
    assert run('printf', r'%s:%04d\n', 'a', '7', 'b', '9') == b'a:0007\nb:0009\n'
    assert run('printf', '%b', r'\033(0lqqk\cignored', 'extra') == b'\x1b(0lqqk'
    assert run('printf', r'%% %s %x\n', 'hello', '0xff') == b'% hello ff\n'
    assert run('head', '-n2', data=b'a\nb\nc\n') == b'a\nb\n'
    assert run('head', '-c', '3', data=b'abcdef') == b'abc'
    assert run('wc', '-lwc', data=b'a b\nc\n') == b'2 3 6\n'
    assert run('tee', str(top/'out'), data=b'abc') == b'abc'
    assert run('tee', '-a', str(top/'out'), data=b'd') == b'd'
    assert (top/'out').read_bytes() == b'abcd'
    assert run('basename', '/a/b.txt', '.txt') == b'b\n'
    assert run('dirname', '/a/b/') == b'/a\n'
    p = subprocess.Popen([str(top/'yes'), 'hello', 'world'], stdout=subprocess.PIPE)
    try:
        assert p.stdout.readline() == b'hello world\n'
    finally:
        p.stdout.close(); p.terminate(); p.wait()
    assert run('tail', '-n', '2', data=b'a\nb\nc\n') == b'b\nc\n'
    assert run('tail', '-c3', data=b'abcdef') == b'def'
    assert run('sort', '-u', data=b'b\na\nb\nc') == b'a\nb\nc\n'
    assert run('sort', '-r', data=b'b\na\nc\n') == b'c\nb\na\n'
    assert run('uniq', '-c', data=b'a\na\nb\n') == b'   2 a\n   1 b\n'
    assert run('grep', '-Fin', 'a.b', data=b'A.B\naxb\na.b\n') == b'1:A.B\n3:a.b\n'
    assert run('fgrep', '-v', 'foo', data=b'foo\nbar\n') == b'bar\n'
    assert run('tr', 'a-z', 'A-Z', data=b'aBc\n') == b'ABC\n'
    assert run('tr', '-s', ' ', data=b'a   b\n') == b'a b\n'
    assert run('tr', '-d', 'x', data=b'axbx') == b'ab'
    (top/'same').write_bytes(b'abcd')
    assert run('cmp', '-s', str(top/'out'), str(top/'same')) == b''
    assert subprocess.run([str(top/'cmp'), '-s', str(top/'out'), '-'], input=b'abc').returncode == 1
    run('ln', '-s', 'out', str(top/'link'))
    assert (top/'link').read_bytes() == b'abcd'
    assert subprocess.run([str(top/'tty'), '-s'], input=b'').returncode == 1
    rc = top/'rc'; etc = top/'etc'; etc.mkdir(); (etc/'rc.d').mkdir()
    rc.write_text(Path('rootfs/etc/rc').read_text().replace('/etc/rc', str(etc/'rc')).replace('/bin/ksh', '/bin/sh'))
    (etc/'rc.conf').write_text('rc_services="alpha beta"\n')
    for name in ('alpha','beta'):
        (etc/'rc.d'/name).write_text(f'echo {name}:$1 >> "{top}/trace"\n')
    for action in ('start','stop'):
        subprocess.run(['/bin/sh',str(rc),action],check=True)
    assert (top/'trace').read_text().splitlines() == ['alpha:start','beta:start','beta:stop','alpha:stop']
    assert subprocess.run(['/bin/sh',str(rc),'start','../bad']).returncode != 0
print('base utilities and rc startup shutdown ordering PASS')
