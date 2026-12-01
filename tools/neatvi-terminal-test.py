import fcntl
import os
import pathlib
import pty
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time

sim, editor = map(lambda p: str(pathlib.Path(p).resolve()), sys.argv[1:])

for rows, cols, override in ((24, 80, False), (32, 85, False), (24, 80, True)):
    with tempfile.TemporaryDirectory() as tmp:
        path = pathlib.Path(tmp) / 'xinitrc'
        lines = [f'line {i:02d}' for i in range(1, 61)]
        lines[0] = 'line 01 ' + 'x' * (cols - 8)
        original = '\n'.join(lines) + '\n'
        path.write_text(original)
        master, slave = pty.openpty()
        actual_rows, actual_cols = (32, 85) if override else (rows, cols)
        fcntl.ioctl(slave, termios.TIOCSWINSZ,
                    struct.pack('HHHH', actual_rows, actual_cols, 0, 0))
        before = termios.tcgetattr(slave)
        env = dict(os.environ, TERM='xterm', HOME=tmp)
        for key in ('LINES', 'COLUMNS', 'EXINIT', 'VIMINIT'):
            env.pop(key, None)
        if override:
            env.update(LINES=str(rows), COLUMNS=str(cols))
        child = subprocess.Popen([editor, str(path)], stdin=slave, stdout=slave,
                                 stderr=slave, cwd=tmp, env=env)
        output = bytearray()

        def collect(duration=0.35):
            end = time.monotonic() + duration
            while time.monotonic() < end:
                if select.select([master], [], [], max(0, end-time.monotonic()))[0]:
                    output.extend(os.read(master, 65536))

        def screen():
            collect()
            data = subprocess.check_output([sim, str(rows), str(cols)], input=output)
            return [data[i:i+cols].rstrip() for i in range(0, len(data), cols)]

        def send(keys):
            os.write(master, keys)
            return screen()

        try:
            initial = screen()
            assert initial[0] == lines[0].encode(), initial
            assert initial[1] == b'line 02', initial
            assert initial[rows-2] == lines[rows-2].encode(), initial
            scrolled = send(b'G')
            assert b'line 60' in scrolled, scrolled
            assert scrolled.count(b'line 60') == 1, scrolled
            top = send(b'1G')
            assert top[0] == lines[0].encode(), top
            removed = send(b'dd')
            assert removed[0] == b'line 02' and removed[1] == b'line 03', removed
            inserted = send(b'OPROJECT9\x1b')
            assert inserted[0] == b'PROJECT9' and inserted[1] == b'line 02', inserted
            os.write(master, b':wq\r')
            collect()
            assert child.wait(timeout=3) == 0
            assert path.read_text() == 'PROJECT9\n' + '\n'.join(lines[1:]) + '\n'
            assert termios.tcgetattr(slave) == before
            assert b'\x1b[?7l' in output and b'\x1b[?7h' in output
            print(f'neatvi terminal {cols}x{rows} override={override} passed')
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
            os.close(master)
            os.close(slave)
