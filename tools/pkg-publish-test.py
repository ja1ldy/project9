# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
from pathlib import Path
import os
import subprocess
import sys
import tempfile

os.umask(0o022)
root = Path(__file__).resolve().parent.parent
verifier, planner = (Path(p).resolve(strict=True) for p in sys.argv[1:3])
extra = Path(sys.argv[3]).resolve(strict=True) if len(sys.argv) == 4 else None
with tempfile.TemporaryDirectory(prefix='p9-publish-') as tmp:
    work = Path(tmp)
    key = work / 'key.pem'
    subprocess.run(['openssl', 'genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072',
                    '-out', str(key)], check=True, stderr=subprocess.DEVNULL)
    old = work / 'old'
    subprocess.run(['sh', str(root/'tools/mkhello-package.sh'), str(key), '1', str(old)], check=True)
    public = old / 'current.pub'
    stage = work / 'stage'
    payload = stage / 'usr/local/bin/second'
    payload.parent.mkdir(parents=True)
    payload.write_text('#!/bin/sh\necho second\n')
    payload.chmod(0o755)
    archive = work / 'second-1.0-i386.tar.gz'

    def mkpkg(out, ok=True):
        proc = subprocess.run([sys.executable, str(root/'tools/mkpkg.py'), str(stage), 'second', '1.0', str(out)], capture_output=True)
        assert (proc.returncode == 0) == ok, (proc.stdout, proc.stderr)

    mkpkg(archive)
    mkpkg(archive, False)
    other = work / 'other'
    other.mkdir()
    mkpkg(other / archive.name)
    assert archive.read_bytes() == (other / archive.name).read_bytes()
    (stage / 'usr/local/unsafe').symlink_to(payload)
    (other / archive.name).unlink()
    mkpkg(other / archive.name, False)
    (stage / 'usr/local/unsafe').unlink()
    (stage / 'usr/local/unsafe').hardlink_to(payload)
    mkpkg(other / archive.name, False)
    (stage / 'usr/local/unsafe').unlink()
    (stage / 'etc').mkdir()
    mkpkg(other / archive.name, False)
    (stage / 'etc').rmdir()

    def publish(source, out, addition=(), ok=True, signing_key=key):
        proc = subprocess.run([sys.executable, str(root/'tools/pkg-publish.py'), str(source), str(signing_key), str(out),
                               '--trusted-key', str(public), '--verifier', str(verifier), '--planner', str(planner), *addition],
                              capture_output=True, timeout=60)
        assert (proc.returncode == 0) == ok, (proc.stdout, proc.stderr)
        return proc

    new = work / 'new'
    original = (old / 'PACKAGES').read_bytes()
    publish(old, new, ['--add', 'second', '1.0', str(archive)])
    assert (old / 'PACKAGES').read_bytes() == original
    rows = (new / 'PACKAGES').read_text().splitlines()
    assert rows[1].split('\t')[4] == '2'
    assert rows[2] == original.decode().splitlines()[2] and rows[3].startswith('pkg\tsecond\t1.0\t')
    assert (new / 'packages/hello-1.0-i386.tar.gz').read_bytes() == (old / 'packages/hello-1.0-i386.tar.gz').read_bytes()
    assert (new / 'packages' / archive.name).read_bytes() == archive.read_bytes()
    third = work / 'third-1.0-i386.tar.gz'
    payload.rename(payload.with_name('third'))
    subprocess.run([sys.executable, str(root/'tools/mkpkg.py'), str(stage), 'third', '1.0', str(third)], check=True)
    batch = work / 'batch'
    additions = ['--add', 'second', '1.0', str(archive), '--add', 'third', '1.0', str(third)]
    publish(old, batch, additions)
    batch_rows = (batch/'PACKAGES').read_text().splitlines()
    assert batch_rows[1].split('\t')[4] == '2' and len(batch_rows) == 5
    assert batch_rows[3].startswith('pkg\tsecond\t') and batch_rows[4].startswith('pkg\tthird\t')
    publish(old, work/'batch-duplicate', additions + additions[:4], False)
    assert not (work/'batch-duplicate').exists()
    publish(new, work/'duplicate', ['--add', 'second', '1.0', str(archive)], False)
    assert not (work/'duplicate').exists()
    renew = work / 'renew'
    publish(new, renew)
    assert (renew/'PACKAGES').read_text().splitlines()[1].split('\t')[4] == '3'
    bad = work / 'bad.pem'
    subprocess.run(['openssl', 'genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072', '-out', str(bad)],
                   check=True, stderr=subprocess.DEVNULL)
    publish(new, work/'wrong-key', ok=False, signing_key=bad)
    assert not (work/'wrong-key').exists()
    target = new / 'packages' / archive.name
    target.write_bytes(b'tampered')
    publish(new, work/'tampered', ok=False)
    assert not (work/'tampered').exists()
    target.write_bytes(archive.read_bytes())
    if extra:
        bundles = {
            'netsurf-3.11-i386.tar.gz': ('netsurf', '3.11', ('netsurf',)),
            'windowmaker-0.96.0-i386.tar.gz': ('windowmaker', '0.96.0', ('wmaker',)),
            'xapplications-1.0-i386.tar.gz': ('xapplications', '1.0', (
                'xdpyinfo', 'xprop', 'xwininfo', 'xkill', 'xrandr', 'p9font',
                'xsetroot', 'xset', 'xmodmap', 'xhost', 'xrdb', 'xeyes', 'xclock',
                'xlogo', 'xmessage', 'xev', 'xcalc', 'xmem', 'xterm')),
        }
        bundles['xapplications-1.1-i386.tar.gz'] = ('xapplications', '1.1', bundles['xapplications-1.0-i386.tar.gz'][2])
        name, version, programs = bundles[extra.name]
        snapshot = work / 'bundle'
        publish(new, snapshot, ['--add', name, version, str(extra)])
        guest = work / 'guest'
        guest.mkdir()
        (guest/'usr').mkdir()
        args = [str(planner), '-i', '-s', 'current', str(public), str(snapshot/'PACKAGES.sig'),
                str(snapshot/'PACKAGES'), name, str(snapshot/'packages'/extra.name)]
        subprocess.run(args, cwd=guest, check=True)
        bindir = guest/'usr/local/bin'
        for program in programs:
            assert (bindir/program).read_bytes()[:7] == b'\x7fELF\x01\x01\x01'
        if name == 'xapplications':
            assert {p.name for p in bindir.iterdir()} == set(programs)
            assert all((guest/'usr/local/share/doc/xapplications'/p).is_file()
                       for p in ('LICENSE', 'NOTICES', 'SOURCE'))
        if name == 'netsurf':
            resources = guest/'usr/local/share/netsurf'
            assert b'file:///usr/local/share/netsurf/welcome.html' in (resources/'Choices').read_bytes()
            assert all((resources/p).is_file() for p in ('Messages', 'welcome.html', 'default.css', 'COPYING'))
            assert all((guest/'usr/local/share/doc/netsurf'/p).is_file() for p in ('COPYING', 'SOURCE', 'OpenSSL-LICENSE.txt', 'libcurl-COPYING'))
        subprocess.run([str(planner), '-c', name], cwd=guest, check=True)
        subprocess.run([str(planner), '-d', name], cwd=guest, check=True)
        assert not any((bindir/program).exists() for program in programs)
        assert not (guest/'state/install.lock').exists()
        print(f'real {name} archive validated, installed, checked and removed in host sandbox')
    print('package creation determinism, signed addition, renewal and rejection tests passed')
