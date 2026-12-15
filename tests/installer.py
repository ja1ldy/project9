#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
"""Exercise the actual BIOS loader and installer, only against temporary files."""
import struct, os, selectors, shutil, subprocess, sys, tempfile, time
from pathlib import Path
qemu=shutil.which('qemu-system-x86_64')
if not qemu:
    sys.exit('SKIP: qemu-system-x86_64 not installed')
media,reference,fsck=map(lambda x: str(Path(x).absolute()),sys.argv[1:])
menu=b'(I)nstall, (U)pgrade, (A)utoinstall or (S)hell? '
base=[qemu,'-m','512','-smp','2','-display','none','-monitor','none','-serial','stdio','-no-reboot']
class VM:
    def __init__(self,args):
        self.p=subprocess.Popen(base+args,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        self.s=selectors.DefaultSelector();self.s.register(self.p.stdout,selectors.EVENT_READ);self.buf=bytearray()
    def wait(self,marker,start=0,timeout=180,fail=None):
        print(f"\n[installer test: waiting for {marker!r}]",file=sys.stderr,flush=True)
        until=time.monotonic()+timeout
        while marker not in self.buf[start:]:
            remaining=until-time.monotonic()
            if remaining<=0 or not self.s.select(remaining):raise AssertionError(f'missing {marker!r}')
            d=os.read(self.p.stdout.fileno(),4096)
            if not d:raise AssertionError(f'QEMU exited before {marker!r}')
            self.buf.extend(d)
            sys.stdout.buffer.write(d);sys.stdout.buffer.flush()
            if b"panic:" in self.buf[start:]:raise AssertionError("guest kernel panic")
            if fail and fail in self.buf[start:]:raise AssertionError(f"guest reported {fail!r}")
        return self.buf.find(marker,start)+len(marker)
    def send(self,cmd):
        start=len(self.buf)
        for c in cmd:
            self.p.stdin.write(bytes([c]));self.p.stdin.flush();time.sleep(.035)
        return start
    def close(self):
        if self.p.poll() is None:self.p.kill()
        self.p.wait();self.s.close()
with tempfile.TemporaryDirectory(prefix='p9-install-') as tmp:
    target=Path(tmp)/'blank.img'
    with target.open('wb') as f:f.truncate(128*1048576)
    usb=os.environ.get('P9_INSTALL_USB')=='1'
    if usb:
        args=['-device','qemu-xhci,id=usb','-drive',f'file={media},format=raw,if=none,id=installer,snapshot=on','-device','usb-storage,bus=usb.0,drive=installer,bootindex=1','-drive',f'file={target},format=raw,if=ide,index=0']
        disk=b'wd0\r'
    else:
        args=['-drive',f'file={media},format=raw,if=ide,index=0,snapshot=on','-drive',f'file={target},format=raw,if=ide,index=1']
        disk=b'wd1\r'
    vm=VM(args)
    try:
        vm.wait(menu,timeout=240);assert b'root on rd0 (read-only)' in vm.buf
        n=vm.send(b'S\r');vm.wait(b'# ',n)
        n=vm.send(b'echo "$PKSH_VERSION"\r');vm.wait(b'\r\npksh 7.9 (Project9)\r\n',n);vm.wait(b'# ',n)
        n=vm.send(b'echo p9-edt-ok'+b'\x1b[D'*4+b'i\r');vm.wait(b'\r\np9-edit-ok\r\n',n);vm.wait(b'# ',n)
        n=vm.send(b'\x1b[A\r');vm.wait(b'\r\np9-edit-ok\r\n',n);vm.wait(b'# ',n)
        n=vm.send(b'echo p9-backspacx\x08e\r');vm.wait(b'\r\np9-backspace\r\n',n);vm.wait(b'# ',n)
        n=vm.send(b'bootmode\r');vm.wait(b'\r\nramdisk\r\n',n);vm.wait(b'# ',n)
        n=vm.send(b'exit\r');vm.wait(menu,n)
        assert b'Choose I, U, A or S.' not in vm.buf, 'spurious menu choice'
        n=vm.send(b'U\r');vm.wait(b'Upgrade is not implemented.',n);vm.wait(menu,n)
        n=vm.send(b'I\r');vm.wait(b'Target disk (or return to cancel): ',n);n=vm.send(disk);vm.wait(b'Type ERASE to continue: ',n);n=vm.send(b'ERASE\r');vm.wait(b'System hostname? [my.domain] ',n);n=vm.send(b'sl510.test\r');vm.wait(b'Installation complete.',n,timeout=1800,fail=b'Installation failed.');vm.wait(menu,n)
    finally:vm.close()
    expected=Path(reference).read_bytes()
    with target.open('rb') as f:
        mbr=f.read(512)
        assert mbr[:440]==expected[:440] and mbr[446]==0x80 and mbr[450]==0xa5 and mbr[510:512]==b'\x55\xaa'
        first,count=struct.unpack_from('<II',mbr,454)
        assert first==32768 and count>65536
        assert f.read(512*1024)==expected[512:512+512*1024]
        f.seek(first*512)
        part=Path(tmp)/'root.img';part.write_bytes(f.read(count*512))
    subprocess.run([fsck,'-n',str(part)],check=True)
    vm=VM(['-drive',f'file={target},format=raw,if=ide,index=0,snapshot=on'])
    try:
        vm.wait(b'# ');assert b'root on wd0 (sector 32768, experimental overwrite)' in vm.buf and b'root file system type: ufs2' in vm.buf
        n=vm.send(b'bootmode\r');vm.wait(b'\r\nnormal\r\n',n)
        n=vm.send(b'cat /etc/hostname\r');vm.wait(b'\r\nsl510.test\r\n',n)
        n=vm.send(b'echo "$PKSH_VERSION"\r');vm.wait(b'pksh 7.9 (Project9)',n)
        n=vm.send(b'ls /usr/X11/bin\r');vm.wait(b'xterm',n)
        n=vm.send(b'echo installed > /root/test\r');vm.wait(b'# ',n)
        n=vm.send(b'cat /root/test\r');vm.wait(b'\r\ninstalled\r\n',n)
    finally:vm.close()
print('installer: BIOS ramdisk, native rescue shell, confirmed installation and installed boot PASS')
