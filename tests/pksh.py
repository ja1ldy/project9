#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import pathlib, subprocess, sys, tempfile, os
ksh=str(pathlib.Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as d:
    env=dict(os.environ, HOME=d, ENV='/dev/null', TERM='dumb')
    def run(s):
        return subprocess.check_output([ksh,'-c',s],cwd=d,env=env,text=True)
    assert run('print -r -- "$PKSH_VERSION"').strip()=='pksh 7.9 (Project9)'
    assert run('x=2; for i in 1 2 3; do (( x += i )); done; print "$x"')=='8\n'
    assert run('f() { print "<$1>"; }; f "a b"')=='<a b>\n'
    assert run('print alpha | /usr/bin/tr a-z A-Z')=='ALPHA\n'
    assert run('print hello > testfile; read x < testfile; print "$x"')=='hello\n'
    assert run('print "$(print nested)"; (exit 7); print $?')=='nested\n7\n'
    assert run('sleep 0.01 & wait $!; print $?')=='0\n'
    assert run('set -A a one two three; print "${a[1]}"')=='two\n'
    assert run('[[ -f testfile ]] && print yes')=='yes\n'
print('pksh: host version, arithmetic, loops, functions, quoting, pipes, redirections, subshells, background wait, arrays and tests PASS')

# Real host terminal, with a controlling PTY rather than a mocked read().
import pty, select, time, signal
pid, fd=pty.fork()
if pid==0:
    os.environ.update(TERM='vt100', ENV='/dev/null', PS1='P9TEST> ')
    os.execv(ksh,[ksh,'-i','-o','emacs'])
def receive(marker):
    out=b'';end=time.monotonic()+5
    while marker not in out:
        left=end-time.monotonic()
        assert left>0 and select.select([fd],[],[],left)[0], out
        out+=os.read(fd,4096)
    return out
try:
    receive(b'P9TEST> ')
    os.write(fd,b'print -r -- history-ok\n')
    assert b'\r\nhistory-ok\r\n' in receive(b'\r\nhistory-ok\r\nP9TEST> ')
    os.write(fd,b'\x1b[A\n')
    assert b'\r\nhistory-ok\r\n' in receive(b'\r\nhistory-ok\r\nP9TEST> ')
    os.write(fd,b'exit\n')
    print('pksh: interactive PTY and Up-arrow history PASS')
finally:
    os.close(fd)
    try: os.kill(pid,signal.SIGHUP)
    except ProcessLookupError: pass
    os.waitpid(pid,0)
