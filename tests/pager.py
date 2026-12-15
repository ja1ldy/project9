import pathlib
import subprocess
import sys
import tempfile

exe = pathlib.Path(sys.argv[1]).resolve()
data = bytes(range(256)) * 300
with tempfile.TemporaryDirectory() as temp:
    path = pathlib.Path(temp) / 'text'
    path.write_bytes(data)
    assert subprocess.check_output([exe, path]) == data
    assert subprocess.check_output([exe], input=data) == data
    assert subprocess.check_output([exe, '-'], input=data) == data
    assert subprocess.run([exe, path.with_name('missing')], capture_output=True).returncode != 0
print('pager: file input pipe input and error handling PASS')

import os
import pty
import select
import signal
import time

with tempfile.TemporaryDirectory() as temp:
    path = pathlib.Path(temp) / 'rows'
    path.write_text(''.join(f'row {i:03}\n' for i in range(80)))
    pid, master = pty.fork()
    if pid == 0:
        os.execv(str(exe), [str(exe), str(path)])
    def waitfor(marker):
        buf = b''
        deadline = time.monotonic() + 5
        while marker not in buf:
            left = deadline - time.monotonic()
            if left <= 0 or not select.select([master], [], [], left)[0]:
                raise AssertionError(f'missing pager marker {marker!r}')
            buf += os.read(master, 4096)
    try:
        waitfor(b'arrows scroll  q quit')
        os.write(master, b' ')
        waitfor(b'row 023')
        os.write(master, b'b')
        waitfor(b'row 000')
        os.write(master, b'q')
        deadline = time.monotonic() + 5
        while True:
            done, status = os.waitpid(pid, os.WNOHANG)
            if done:
                pid = 0
                assert os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0
                break
            if time.monotonic() > deadline:
                raise AssertionError('pager did not exit')
            time.sleep(0.02)
    finally:
        if pid:
            os.kill(pid, signal.SIGKILL)
            os.waitpid(pid, 0)
        os.close(master)
print('pager: interactive page forward backward and quit PASS')
