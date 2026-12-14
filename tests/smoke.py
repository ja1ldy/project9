#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import os, selectors, shutil, subprocess, sys, time
qemu = shutil.which('qemu-system-x86_64')
if not qemu:
    sys.exit('SKIP: qemu-system-x86_64 not installed')
args=[qemu, '-m','512','-smp','2','-display','none','-monitor','none','-serial','stdio','-no-reboot','-no-shutdown','-drive',f'file={sys.argv[1]},format=raw,if=ide,index=0,snapshot=on']
root=os.environ.get('P9_ROOT_IMAGE')
if root and os.environ.get("P9_AHCI")=="1":
    args += ["-device","ich9-ahci,id=ahci","-drive",f"file={root},format=raw,if=none,id=rootdisk,snapshot=on","-device","ide-hd,drive=rootdisk,bus=ahci.0"]
elif root:
    args += ['-drive',f'file={root},format=raw,if=ide,index=1,snapshot=on']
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
    await_marker(b'# ')
    assert b'Project9/amd64 0.9a\r\n# ' in output
    if os.environ.get('P9_REQUIRE_FB')=='1':
        assert b'fb0 at mainbus0: VBE ' in output
    for marker in (b'zeroing and release passed',b'interrupt delivery passed',b'dynamic map, protect, lookup and unmap passed',b'cooperative test passed',b'one-shot timer interrupt passed',b'cpu: 2 processors online',b'hello from native ELF64 ring 3',b'BSS and stack passed',b'invalid instruction terminated process',b'all physical pages released'):
        assert marker in output, f'missing boot marker: {marker!r}'
    if root:
        assert b'root file system type: ' in output and b'starting /sbin/init' in output
        if os.environ.get('P9_AHCI')=='1': assert b'root on sd' in output and b'polled dma' in output
        for line,marker in ((b'uname -m\r',b'\r\namd64\r\n'),(b'echo hello world\r',b'\r\nhello world\r\n'),(b'ls /\r',b'\r\nhello\r\n'),(b'cat /hello\r',b'\r\nhello\r\n'),(b'cd /etc\r',b'\r\n# '),(b'pwd\r',b'\r\n/etc\r\n'),(b'cat hostname\r',b'\r\nproject9\r\n'),(b'env\r',b'TERM=vt100\r\n'),(b'false\r',b'status 1\r\n'),(b'/usr/libexec/p9-fdtest check\r',b'fdguest: argv env dup dup2 fstat seek and close PASS\r\n'),(b'echo xy\x08Z\r',b'\r\nxZ\r\n'),(b'missing\r',b'missing: cannot execute\r\n')):
            start=send(line);await_marker(marker,start);await_marker(b'# ',start)
        for line,marker in ((b'ls /dev\r',b'\r\ntty\r\n'),(b'ps\r',b'pid ppid state\r\n'),(b'/usr/libexec/p9-proctest\r',b'procguest: fork exec wait pipe isolation preemption signal and devfs PASS\r\n')):
            start=send(line);await_marker(marker,start);await_marker(b'# ',start)
        start=send(b'sh\r');await_marker(b'Project9/amd64 0.9a\r\n# ',start)
        for line,marker in ((b'pwd\r',b'\r\n/etc\r\n'),(b'cd /bin\r',b'\r\n# '),(b'./pwd\r',b'\r\n/bin\r\n'),(b'sh\r',b'Project9/amd64 0.9a\r\n# '),(b'echo nested shell\r',b'\r\nnested shell\r\n'),(b'missing\r',b'missing: cannot execute\r\n')):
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
