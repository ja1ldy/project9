# project9 contributions are under isc see license for scope and upstream terms
import fcntl
import os
import pathlib
import pty
import select
import struct
import subprocess
import sys
import termios
import time

master,slave=pty.openpty()
fcntl.ioctl(slave,termios.TIOCSWINSZ,struct.pack('HHHH',24,80,0,0))
before=termios.tcgetattr(slave)
env=dict(os.environ,TERM='project9',TERMINFO=str(pathlib.Path('rootfs/usr/share/terminfo').resolve()))
child=subprocess.Popen([sys.argv[1]],stdin=slave,stdout=slave,stderr=slave,env=env)
def collect(duration=0.7):
    out=b''; end=time.monotonic()+duration
    while time.monotonic()<end:
        if select.select([master],[],[],max(0,end-time.monotonic()))[0]:
            out+=os.read(master,4096)
    return out
try:
    first=collect(1.0)
    assert b'OpenBSD curses: ncurses 6.4' in first and b'@' in first,first
    assert b'\x1b[44m' in first
    os.write(master,b'\x1b[C')
    assert b'@' in collect()
    os.write(master,b'\x1b[B')
    assert b'@' in collect()
    os.write(master,b'q')
    collect();assert child.wait(timeout=3)==0
    assert termios.tcgetattr(slave)==before
    print('OpenBSD curses rendering arrow keys color and tty restore passed')
finally:
    if child.poll() is None:child.kill();child.wait()
    os.close(master);os.close(slave)
