#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import os, selectors, shutil, subprocess, sys, time
qemu = shutil.which('qemu-system-x86_64')
if not qemu:
    sys.exit('SKIP: qemu-system-x86_64 not installed')
args=[qemu, '-m','512','-smp','2','-display','none','-monitor','none','-serial','stdio','-no-reboot','-no-shutdown','-drive',f'file={sys.argv[1]},format=raw,if=ide,index=0,snapshot=on']
root=os.environ.get('P9_ROOT_IMAGE')
write_test=os.environ.get("P9_WRITE_TEST")=="1"
meta_test=os.environ.get("P9_META_TEST")=="1"
alloc_test=os.environ.get("P9_FSALLOC_TEST")=="1"
if (meta_test or alloc_test) and not write_test:sys.exit("metadata test requires disposable write test mode")
snapshot="off" if write_test else "on"
if write_test and (not root or os.path.basename(root)!="rootfs-rw.img"):sys.exit("write test requires disposable rootfs-rw.img")
if root and os.environ.get("P9_AHCI")=="1":
    args += ["-device","ich9-ahci,id=ahci","-drive",f"file={root},format=raw,if=none,id=rootdisk,snapshot={snapshot}","-device","ide-hd,drive=rootdisk,bus=ahci.0"]
elif root:
    args += ['-drive',f'file={root},format=raw,if=ide,index=1,snapshot={snapshot}']
p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
sel=selectors.DefaultSelector();sel.register(p.stdout,selectors.EVENT_READ)
output=bytearray()
def await_marker(marker, start=0, timeout=30):
    end=time.monotonic()+timeout
    while marker not in output[start:]:
        left=end-time.monotonic()
        if left<=0 or not sel.select(left): raise AssertionError(f'missing marker: {marker!r}')
        data=os.read(p.stdout.fileno(),4096)
        if not data: raise AssertionError('QEMU exited early')
        output.extend(data)
def send(line):
    # pace bytes to avoid overflowing the emulated UART FIFO
    start=len(output)
    for c in line:
        p.stdin.write(bytes([c]));p.stdin.flush();time.sleep(.035)
    return start
try:
    await_marker(b'# ', timeout=180)
    assert b'Project9/amd64 0.14c\r\n# ' in output
    if os.environ.get('P9_REQUIRE_FB')=='1':
        assert b'fb0 at mainbus0: VBE 1024x768' in output
        assert output.index(b'console: vga 80x25 text') < output.index(b'display: selecting graphics console') < output.index(b'fb0 at mainbus0:')
    for marker in (b'zeroing and release passed',b'interrupt delivery passed',b'dynamic map, protect, lookup and unmap passed',b'cooperative test passed',b'one-shot timer interrupt passed',b'cpu: 2 processors online',b'hello from native ELF64 ring 3',b'BSS and stack passed',b'invalid instruction terminated process',b'all physical pages released'):
        assert marker in output, f'missing boot marker: {marker!r}'
    if root:
        assert b'root file system type: ' in output and b'starting /sbin/init' in output
        if os.environ.get('P9_AHCI')=='1': assert b'root on sd' in output and b'polled dma' in output
        for line,marker in ((b'uname -m\r',b'\r\namd64\r\n'),(b'echo hello world\r',b'\r\nhello world\r\n'),(b'ls /\r',b'\r\nhello\r\n'),(b'cat /hello\r',b'\r\nhello\r\n'),(b'cd /etc\r',b'\r\n# '),(b'pwd\r',b'\r\n/etc\r\n'),(b'cat hostname\r',b'\r\nproject9\r\n'),(b'env\r',b'TERM=vt100\r\n'),(b'false\r',b'status 1\r\n'),(b'/usr/libexec/p9-fdtest check\r',b'fdguest: argv env dup dup2 fstat seek and close PASS\r\n'),(b'echo xy\x08Z\r',b'\r\nxZ\r\n'),(b'missing\r',b'missing: cannot execute\r\n')):
            start=send(line);await_marker(marker,start);await_marker(b'# ',start)
        for line,marker in ((b'ls /dev\r',b'\r\ntty\r\n'),(b'ps\r',b'pid ppid state\r\n'),(b'/usr/libexec/p9-proctest\r',b'procguest: fork exec wait pipe isolation preemption signal and devfs PASS\r\n')):
            start=send(line);await_marker(marker,start);await_marker(b'# ',start)
        start=send(b'/usr/libexec/p9-libctest\r');await_marker(b'libcguest: allocation coalescing overflow strings and stdio PASS\r\n',start);await_marker(b'# ',start)
        if os.environ.get("P9_CURSES_TEST")=="1":
            start=send(b'/usr/libexec/p9-cursestest\r');await_marker(b'cursesguest: OpenBSD curses terminal rendering and input PASS',start,timeout=120);await_marker(b'# ',start)
        if os.environ.get("P9_CAPACITY_TEST")=="1":
            start=send(b'/usr/libexec/p9-capacitytest\r');await_marker(b'capacityguest: 24 processes and PTYs PASS',start,timeout=180);await_marker(b'# ',start)
        if os.environ.get("P9_PLATFORM_TEST")=="1":
            start=send(b'/usr/libexec/p9-platformtest\r');await_marker(b'platformguest: large ELF VM heap protection SSE fork local sockets poll select PASS',start,timeout=180);await_marker(b'# ',start)
        if os.environ.get("P9_TERMINAL_TEST")=="1":
            start=send(b'/usr/libexec/p9-terminaltest\r');await_marker(b'terminalguest: brk large VM sessions process groups termios PTY ioctl poll and fork PASS',start,timeout=180);await_marker(b'# ',start)
        if os.environ.get("P9_SIGNAL_TEST")=="1":
            start=send(b'/usr/libexec/p9-signaltest\r');await_marker(b'signalguest: handlers masks child events stop continue PTY foreground and signals PASS',start,timeout=180);await_marker(b'# ',start)
            start=send(b'/usr/libexec/p9-compattest check\r');await_marker(b'compatguest: native crt environment strings getopt dirent setjmp libm PASS',start,timeout=120);await_marker(b'# ',start)
        if os.environ.get("P9_PKSH_TEST")=="1":
            start=send(b'/usr/libexec/p9-applicationtest\r');await_marker(b'applicationguest: accounts stat links streams RTC locks resource and X transport PASS',start,timeout=180);await_marker(b'# ',start)
            start=send(b'/usr/libexec/p9-pkshtest\r');await_marker(b'pkshguest: native ksh arithmetic functions substitutions pipelines and status PASS',start,timeout=180);await_marker(b'# ',start)
            start=send(b'ksh -i -o emacs\r');await_marker(b'# ',start)
            start=send(b'\x08\x7f\x1b[A\x1b[B\x1b[D\x1b[C')
            send(b'print -r -- p9-bell-ok\r');await_marker(b'\np9-bell-ok\r',start)
            after=output.index(b'\np9-bell-ok\r',start);await_marker(b'# ',after)
            assert b'\x07' in output[start:after], 'expected terminal bell'
            assert b'?' not in output[start:after], 'bell printed as a question mark'
            start=send(b'\x1b[A\r');await_marker(b'\np9-bell-ok\r',start)
            await_marker(b'# ',output.index(b'\np9-bell-ok\r',start))
            start=send(b'print -r -- p9-edit-ox\x08k\r');await_marker(b'\np9-edit-ok\r',start)
            await_marker(b'# ',output.index(b'\np9-edit-ok\r',start))
            start=send(b'exit\r');await_marker(b'# ',start)
            print('pksh: terminal bell, history and backspace PASS')
        if os.environ.get("P9_XBASE_TEST")=="1":
            start=send(b'/usr/X11/bin/xbase --check\r');await_marker(b'xbase: X11 setup PASS',start,timeout=180);await_marker(b'# ',start)
            start=send(b'/usr/X11/bin/xinit /usr/X11/bin/xbase-client --check -- /usr/X11/bin/xbase :0 --headless\r');await_marker(b'xbase-client: Xlib window rendering and pixel readback PASS',start,timeout=180);await_marker(b'# ',start,timeout=180)
        if os.environ.get("P9_XSTRESS_TEST")=="1":
            start=send(b'/usr/X11/bin/xinit /usr/X11/bin/xbase-client --stress -- /usr/X11/bin/xbase :0\r')
            await_marker(b'xbase-client: full framebuffer pixmaps fonts and multi-client PASS',start,timeout=240)
            await_marker(b'# ',start,timeout=180)
            assert b'xbase: present x=' not in output[start:] and b'xbase: damage query failed' not in output[start:] and b'xbase: framebuffer presentation failed' not in output[start:]
        if os.environ.get("P9_XT_TIMER_TEST")=="1":
            start=send(b'/usr/X11/bin/xinit /usr/libexec/p9-xttimertest -- /usr/X11/bin/xbase :0 --headless\r')
            await_marker(b'xttimer: subsecond Xt deadlines PASS',start,timeout=120)
            await_marker(b'# ',start,timeout=120)
        if os.environ.get("P9_XTERM_TEST")=="1":
            start=send(b'/usr/X11/bin/xterm -version\r');await_marker(b'XTerm(412)',start,timeout=120);await_marker(b'# ',start)
            start=send(b'/usr/X11/bin/xinit /usr/X11/bin/xterm -fn fixed -e /usr/libexec/p9-xtermtest -- /usr/X11/bin/xbase :0 --headless\r')
            await_marker(b'xtermguest: native xterm child PTY termios winsize and session PASS',start,timeout=180)
            await_marker(b'# ',start,timeout=180)
        if os.environ.get("P9_FVWM_TEST")=="1":
            start=send(b'/usr/X11/bin/xinit /usr/X11/bin/fvwm -f /etc/X11/xinit/fvwm-exec-test.rc -- /usr/X11/bin/xbase :0 --headless\r')
            await_marker(b'fvwm: native shell command PASS',start,timeout=180)
            await_marker(b'fvwm: startup complete',start,timeout=180)
            await_marker(b'# ',start,timeout=180)
        if os.environ.get("P9_DISPLAY_TEST")=="1":
            start=send(b'stat /hello\r');await_marker(b'/hello: size 6 inode ',start);await_marker(b'# ',start)
            start=send(b'ls -l /hello\r');await_marker(b' 6 /hello\r\n',start);await_marker(b'# ',start)
            start=send(b'/usr/libexec/p9-displaytest\r');await_marker(b'displayguest: stat seek anonymous mapping fork display ownership and cleanup PASS',start,timeout=120);await_marker(b'# ',start)
        for line,marker in ((b'echo pipeline | cat\r',b'\r\npipeline\r\n'),(b'cat < /hello\r',b'\r\nhello\r\n'),(b'echo hidden > /dev/null\r',b'\r\n# '),(b'echo bad > /hello\r',b'redirection: cannot open\r\n' if alloc_test else b'regular file truncation not supported\r\n')):
            start=send(line);await_marker(marker,start);await_marker(b'# ',start)
        if write_test:
            assert b'experimental overwrite' in output
            if not alloc_test:start=send(b'/usr/libexec/p9-writetest\r');await_marker(b'writeguest: overwrite permissions bounds and flush PASS\r\n',start);await_marker(b'# ',start)
            if meta_test:
                assert b'ufs1: metadata audit passed' in output
                for line,marker in ((b'df\r',b'ufs1 free blocks '),(b'/usr/libexec/p9-metatest\r',b'metaguest: append resize permissions rename descriptor refresh PASS'),(b'echo >> /tmp/meta-new\r',b'\r\n# '),(b'cat /tmp/meta-new\r',b'\r\nhelloXYZ\r\n')):
                    start=send(line);await_marker(marker,start);await_marker(b'# ',start)
            if alloc_test:
                assert b'ufs1: allocation experiment enabled' in output
                for line,marker in ((b'/usr/libexec/p9-fsalloctest\r',b'fsallocguest: create truncate mkdir unlink rmdir and open flags PASS'),(b'mkdir /tmp/demo\r',b'\r\n# '),(b'echo project9 > /tmp/demo/hello.txt\r',b'\r\n# '),(b'cat /tmp/demo/hello.txt\r',b'\r\nproject9\r\n'),(b'cp /tmp/demo/hello.txt /tmp/demo/copy.txt\r',b'\r\n# '),(b'cat /tmp/demo/copy.txt\r',b'\r\nproject9\r\n'),(b'rm /tmp/demo/copy.txt\r',b'\r\n# '),(b'touch /tmp/demo/empty\r',b'\r\n# '),(b'sync\r',b'\r\n# ')):
                    start=send(line);await_marker(marker,start,timeout=120);await_marker(b'# ',start)
        else: assert b'read-only)' in output
        start=send(b'sh\r');await_marker(b'Project9/amd64 0.14c\r\n# ',start)
        for line,marker in ((b'pwd\r',b'\r\n/etc\r\n'),(b'cd /bin\r',b'\r\n# '),(b'./pwd\r',b'\r\n/bin\r\n'),(b'sh\r',b'Project9/amd64 0.14c\r\n# '),(b'echo nested shell\r',b'\r\nnested shell\r\n'),(b'missing\r',b'missing: cannot execute\r\n')):
            start=send(line);await_marker(marker,start);await_marker(b'# ',start)
        start=send(b'\x04');await_marker(b'# ',start)
        start=send(b'pwd\r');await_marker(b'\r\n/bin\r\n',start);await_marker(b'# ',start)
        start=send(b'\x04');await_marker(b'# ',start)
        start=send(b'pwd\r');await_marker(b'\r\n/etc\r\n',start);await_marker(b'# ',start)
    else:
        assert b'starting recovery shell' in output
    start=send(b'\x04');await_marker(b'kernel halted',start)
    assert b'user: init exited; all physical pages released' in output
    assert b'panic:' not in output
    print('QEMU interactive shell smoke PASS')
finally:
    p.terminate()
    try:p.wait(timeout=5)
    except subprocess.TimeoutExpired:p.kill();p.wait()
    print(output.decode(errors='replace'))
