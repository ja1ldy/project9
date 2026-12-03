# project9 contributions are under isc see license for scope and upstream terms
import fcntl, os, pathlib, pty, select, struct, subprocess, sys, termios, time

sim, demo = sys.argv[1:]
for rows, cols in ((24,80),(32,85)):
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack('HHHH',rows,cols,0,0))
    env = dict(os.environ, TERM='project9', TERMINFO=str(pathlib.Path('rootfs/usr/share/terminfo').resolve()))
    before=termios.tcgetattr(slave)
    child=subprocess.Popen([demo],stdin=slave,stdout=slave,stderr=slave,env=env)
    output=bytearray()
    def collect():
        end=time.monotonic()+0.5
        while time.monotonic()<end:
            if select.select([master],[],[],max(0,end-time.monotonic()))[0]:
                output.extend(os.read(master,4096))
    def check(x,y):
        collect()
        screen=subprocess.check_output([sim,str(rows),str(cols)],input=output)
        assert screen.count(b'@')==1, (rows, cols, screen.count(b'@'), bytes(output))
        assert screen[y*cols+x:y*cols+x+1]==b'@', (x,y,screen.find(b'@'), bytes(output))
    try:
        check(1,5)
        assert b'OpenBSD curses: ncurses 6.4' in output, bytes(output)
        assert b'\x1b[44m' in output, bytes(output)
        for key,x,y in [(b'\x1b[C',2,5),(b'\x1b[B',2,6),(b'\x1b[D',1,6),(b'\x1b[A',1,5)]:
            os.write(master,key);check(x,y)
        os.write(master,b'q');collect();assert child.wait(timeout=3)==0
        assert termios.tcgetattr(slave)==before
        print(f'curses console replay {cols}x{rows} passed one marker and four directions')
    finally:
        if child.poll() is None:child.kill();child.wait()
        os.close(master);os.close(slave)
