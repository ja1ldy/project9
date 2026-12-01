# Project9 contributions are under ISC
from pathlib import Path
import os
import pwd
import shutil
import subprocess
import tempfile
import pty
import select
import time
import signal
import termios

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='p9-oksh-') as tmp:
    work = Path(tmp) / 'src'
    shutil.copytree(root / 'usr/oksh/vendor/oksh-7.9', work)
    log = Path(tmp) / 'build.log'
    with log.open('w') as output:
        build_env = {k:v for k,v in os.environ.items() if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL")}
        result = subprocess.run(['sh', 'configure', '--disable-curses'], cwd=work,
                                stdout=output, stderr=subprocess.STDOUT, env=build_env)
        if result.returncode:
            raise RuntimeError(log.read_text())
        # Exercise Project9 shell startup with the host's libc and job control.
        with (work / 'Makefile').open('a') as makefile:
            makefile.write('\nmain.o: CFLAGS += -D__project9__\n')
        result = subprocess.run(['make', '-j2'], cwd=work, stdout=output,
                                stderr=subprocess.STDOUT, env=build_env)
        if result.returncode:
            raise RuntimeError(log.read_text())
    shell = work / 'oksh'
    account = pwd.getpwuid(os.getuid())
    env_command = shutil.which('env')
    defaults = dict(HOME=account.pw_dir, USER=account.pw_name, LOGNAME=account.pw_name,
                    SHELL='/bin/pksh', TERM='project9')
    for inherited in ({}, dict(HOME=tmp, USER='alice', LOGNAME='bob', SHELL='/bin/sh', TERM='xterm')):
        child_env = subprocess.check_output([shell, '-c', 'exec "$1"', 'oksh', env_command],
                                            cwd=tmp, env=inherited, text=True, timeout=5)
        entries = child_env.splitlines()
        for key, value in (defaults | inherited).items():
            assert f'{key}={value}' in entries, (key, entries)
    print('oksh default and inherited environment tests passed')
    env = dict(os.environ, HOME=tmp, ENV='', TERM='xterm', PS1='p9test$ ')
    subprocess.run([shell, root / 'usr/oksh/smoke.sh'], env=env, cwd=tmp, check=True, timeout=15)
    pid, fd = pty.fork()
    if pid == 0:
        os.chdir(tmp)
        attrs = termios.tcgetattr(0)
        attrs[6][termios.VERASE] = b'\x08'
        termios.tcsetattr(0, termios.TCSANOW, attrs)
        os.execve(shell, ['oksh', '-i'], env)
    pending = b''
    def expect(word, timeout=8):
        global pending
        deadline = time.monotonic() + timeout
        while word not in pending:
            left = deadline - time.monotonic()
            if left <= 0 or not select.select([fd], [], [], max(0, left))[0]:
                raise RuntimeError(f'expected {word!r}, received {pending!r}')
            pending += os.read(fd, 4096)
        end = pending.index(word) + len(word)
        pending = pending[end:]
    def send(data):
        os.write(fd, data)
    try:
        expect(b'p9test$ ')
        send(b'sleep 30\n')
        time.sleep(.3)
        send(b'\x1a')
        expect(b'p9test$ ')
        send(b'jobs\n')
        expect(b'Stopped')
        expect(b'p9test$ ')
        send(b'bg\n')
        expect(b'p9test$ ')
        send(b'fg\n')
        time.sleep(.3)
        send(b'\x03')
        expect(b'p9test$ ')
        send(b'set -o emacs\n')
        expect(b'p9test$ ')
        send(b'print arrow-history\n')
        expect(b'\r\narrow-history\r\n')
        expect(b'p9test$ ')
        send(b'\x1b[A\n')
        expect(b'\r\narrow-history\r\n')
        expect(b'p9test$ ')
        send(b'print editor-okX\x7fY\x08\x01\x05\n')
        expect(b'\r\neditor-ok\r\n')
        expect(b'p9test$ ')
        send(b'set -o vi\n')
        expect(b'p9test$ ')
        send(b'print vi-okX\x7fY\x08\n')
        expect(b'\r\nvi-ok\r\n')
        expect(b'p9test$ ')
        send(b'print history-erase-ok\n')
        expect(b'\r\nhistory-erase-ok\r\n')
        expect(b'p9test$ ')
        send(b'\x1b/history-erase-okX\x7fY\x08\n\n')
        expect(b'\r\nhistory-erase-ok\r\n')
        expect(b'p9test$ ')
        send(b'exit\n')
        _, status = os.waitpid(pid, 0)
        pid = 0
        assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0, status
    finally:
        os.close(fd)
        if pid:
            os.kill(pid, signal.SIGKILL)
            os.waitpid(pid, 0)
    print('oksh host scripting and interactive job-control tests passed')
