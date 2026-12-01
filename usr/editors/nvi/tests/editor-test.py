import fcntl
import os
import pathlib
import pty
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time

editor = pathlib.Path(sys.argv[1]).resolve()
simulator = pathlib.Path(sys.argv[2]).resolve()
terminfo = pathlib.Path("rootfs/usr/share/terminfo").resolve()
with tempfile.TemporaryDirectory() as d:
    root = pathlib.Path(d)
    recover = root / 'recover'
    recover.mkdir(mode=0o700)
    for name in ('vi', 'ex', 'view'):
        (root / name).symlink_to(editor)
    env = dict(os.environ, TERM='project9', TERMINFO=str(terminfo), HOME=d, EXINIT=f'set recdir={recover}')
    env.pop('LINES', None)
    env.pop('COLUMNS', None)
    path = root / 'file'

    def ex(commands, *args):
        return subprocess.run([str(root / 'ex'), '-s', *args, str(path)],
                              input=commands, text=True, capture_output=True,
                              cwd=d, env=env, timeout=10)

    path.write_text('alpha\nbeta\ngamma\n')
    result = ex('2s/beta/BETA/\n1d\nwq\n')
    assert result.returncode == 0, result
    assert path.read_text() == 'BETA\ngamma\n'
    result = ex('1d\nu\nwq\n')
    assert result.returncode == 0, result
    assert path.read_text() == 'BETA\ngamma\n'
    with path.open('rb') as held:
        fcntl.flock(held, fcntl.LOCK_EX | fcntl.LOCK_NB)
        result = ex('1d\nw!\nq!\n')
        assert path.read_text() == 'BETA\ngamma\n', result
    print('nvi ex writes undo and locked file protection passed')

    def interactive(name, actions, rows=24, cols=80, kill=False, args=(), console=False):
        master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
        before = termios.tcgetattr(slave)
        if console:
            before[1] = 0
            termios.tcsetattr(slave, termios.TCSANOW, before)
        child = subprocess.Popen([str(root / name), *args, str(path)], stdin=slave,
                                 stdout=slave, stderr=slave, cwd=d, env=env)
        output = bytearray()

        def collect(duration):
            end = time.monotonic() + duration
            while time.monotonic() < end:
                if select.select([master], [], [], max(0, end - time.monotonic()))[0]:
                    output.extend(os.read(master, 65536))

        try:
            collect(1.0)
            if console:
                assert child.poll() is None, output
                assert termios.tcgetattr(slave)[1] == 0, output
                assert b":" in output, output
            if name in ("vi", "view"):
                screen = subprocess.check_output([str(simulator), str(rows), str(cols)], input=output)
                first = path.read_bytes().splitlines()[0]
                assert screen[:len(first)] == first, (rows, cols, screen, bytes(output))
                assert b"~" in screen, (screen, bytes(output))
            for action in actions:
                if action is None:
                    child.send_signal(signal.SIGINT)
                else:
                    os.write(master, action)
                collect(0.5)
            if kill:
                child.kill()
                child.wait(timeout=3)
            else:
                try:
                    assert child.wait(timeout=3) == 0, output
                except subprocess.TimeoutExpired:
                    raise AssertionError(output)
                assert termios.tcgetattr(slave) == before, output
            return output
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
            os.close(master)
            os.close(slave)

    path.write_text('hello from project9\n')
    interactive('ex', [b'%s/project9/bsd/\r', b'wq\r'], console=True)
    assert path.read_text() == 'hello from bsd\n'
    print('nvi interactive ex with console output flags passed')

    for rows, cols in ((24, 80), (32, 85)):
        path.write_text('alpha\nbeta\ngamma\n')
        interactive('vi', [None, b'dd', b'OPROJECT9\x1b', b':wq\r'], rows, cols)
        assert path.read_text() == 'PROJECT9\nbeta\ngamma\n'
    interactive('view', [b'dd', b':w\r', b':q!\r'])
    assert path.read_text() == 'PROJECT9\nbeta\ngamma\n'
    print('nvi visual editing and view write protection passed')
    path.write_text('original\n')
    interactive('vi', [b'ONEW\x1b', b':preserve\r'], kill=True)
    assert path.read_text() == 'original\n'
    assert any(recover.glob('recover.*')), list(recover.iterdir())
    output = interactive('ex', [b'\r', b'wq\r'], args=('-r',))
    assert path.read_text() == 'NEW\noriginal\n', (path.read_text(), output)
    print('nvi preserved recovery and original file safety passed')
