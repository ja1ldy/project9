#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import os, selectors, shutil, subprocess, sys, time
qemu = shutil.which('qemu-system-x86_64')
if not qemu:
    sys.exit('SKIP: qemu-system-x86_64 not installed')
args=[qemu, '-m','512','-smp','2','-display','none','-monitor','none','-serial','stdio','-no-reboot','-no-shutdown','-drive',f'file={sys.argv[1]},format=raw,if=ide,index=0,snapshot=on']
root=os.environ.get('P9_ROOT_IMAGE')
if root:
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
    assert b'starting native bootstrap shell (pid 2)\r\n\r\n\r\nProject9/amd64 0.7 bootstrap shell\r\n' in output, 'missing shell banner spacing'
    if os.environ.get('P9_REQUIRE_FB')=='1':
        assert b'fb0 at mainbus0: VBE ' in output and b'10x20 bitmap font' in output, 'VBE framebuffer attach missing'
    for marker in (b'Project9/amd64 0.7',b'zeroing and release passed',b'interrupt delivery passed',b'dynamic map, protect, lookup and unmap passed',b'cooperative test passed',b'one-shot timer interrupt passed',b'cpu: 2 processors online',b'hello from native ELF64 ring 3',b'BSS and stack passed',b'invalid instruction terminated process',b'all physical pages released',b'starting native bootstrap shell'):
        assert marker in output, f'missing boot marker: {marker!r}'
    for line, marker in ((b'help\r',b'help uname echo uptime free pid bootmode ls cat exit'),(b'uname -m\r',b'\r\namd64\r\n'),(b'echo hello\r',b'\r\nhello\r\n'),(b'free\r',b'KiB managed'),(b'uptime\r',b' seconds'),(b'pid\r',b'\r\n2\r\n'),(b'bootmode\r',b'\r\nnormal\r\n'),(b'echo xy\x08Z\r',b'\r\nxZ\r\n')):
        start=send(line);await_marker(marker,start);await_marker(b'# ',start)
    if root:
        assert b'root on wd1' in output and b'root file system type: ' in output
        start=send(b'ls /\r');await_marker(b'\r\nhello\r\n',start);await_marker(b'# ',start)
        start=send(b'cat /hello\r');await_marker(b'\r\nhello\r\n',start);await_marker(b'# ',start)
    start=send(b'exit\r');await_marker(b'kernel halted',start)
    assert b'user: shell exited; all physical pages released' in output
    assert b'panic:' not in output
    print('QEMU interactive shell smoke PASS')
finally:
    p.terminate()
    try:p.wait(timeout=5)
    except subprocess.TimeoutExpired:p.kill();p.wait()
    print(output.decode(errors='replace'))
