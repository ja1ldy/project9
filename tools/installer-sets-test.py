# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tarfile
import tempfile
from unittest.mock import patch

import release
from installer_sets import SETS, split_sets
from osimage import root_executable

pax = Path(sys.argv[1]).resolve()


def fixture(stage, manifest, base):
    listing = {}
    for line in manifest.read_text().splitlines():
        if not line or line.startswith('#'):
            continue
        kind, name = line.split(' ', 1)
        listing[name] = kind
        path = stage / name
        path.parent.mkdir(parents=True, exist_ok=True)
        if kind == 'd':
            path.mkdir(exist_ok=True)
        elif kind == 'l':
            path.symlink_to(release.LINKS[name])
        elif name.startswith('usr/libexec/pkg/'):
            path.write_bytes(Path('usr/pkg', Path(name).name).read_bytes())
        elif base and root_executable(name):
            if name == 'usr/X11/bin/startx':
                path.write_bytes(b'#!/bin/sh\n')
            else:
                data = bytearray(52)
                data[:7] = b'\x7fELF\x01\x01\x01'
                struct.pack_into('<HHI', data, 16, 2, 3, 1)
                path.write_bytes(data)
        else:
            path.write_bytes((name+'\n').encode())
    return listing


with tempfile.TemporaryDirectory(prefix='p9-sets-') as temporary:
    work = Path(temporary)
    stage = work / 'stage'
    base = fixture(stage/'rootfs', Path('tools/sets/base.list'), True)
    sdk = fixture(stage/'sdk', Path('tools/sets/sdk.list'), False)
    (stage/'sdk'/'stale.d').write_text('obsolete dependency\n')
    sdk = {n:k for n,k in sdk.items() if n != 'include/.ready' and not n.endswith('.d')}
    groups = split_sets(base)
    groups['sdk'] = sdk
    assert sum(map(len, list(groups.values())[:-1])) == len(base)
    for required in ('bin/init','bin/login','bin/pksh','bin/sh','bin/passwd','bin/ed',
                     'usr/share/doc/pksh/smoke.sh',
                     'bin/halt','bin/netstart','bin/dhclient','bin/randomseed','etc/rc',
                     'etc/net.conf','bin/pfctl','etc/pf.conf','etc/doas.conf','usr/share/terminfo/p/project9',
                     'bin/pfetch','bin/ifconfig','bin/route','bin/ping','bin/host',
                     'tmp/.X11-unix','bin/pkgverify','bin/pkgfetch','bin/pkg_add','bin/pkgplan','bin/pkg_info','bin/pkg_check','bin/pkg_delete','etc/pkg/keys/current.pub'):
        assert required in groups['base'], required
    for optional in ('bin/oksh','usr/bin/nvi','usr/X11/bin/tinyx',
                     'usr/X11/bin/wmaker','usr/X11/bin/fvwm','usr/X11/bin/xterm',
                     'bin/ftp','usr/share/man/man.1'):
        assert optional not in groups['base'], optional
    assert 'usr/X11/bin/fvwm' in groups['x11'] and 'etc/fvwmrc' in groups['x11']
    assert {path for path in groups['x11'] if path.startswith('usr/X11/bin/')} == {
        'usr/X11/bin/' + name for name in ('tinyx', 'fvwm', 'startx', 'xinit', 'xsetroot', 'xset', 'xmodmap',
                                     'xhost', 'xrdb', 'xeyes', 'xclock', 'xlogo', 'xmessage',
                                     'xev', 'xcalc', 'xmem', 'xdpyinfo', 'xprop', 'xwininfo',
                                     'xkill', 'xrandr', 'p9font')}
    assert 'usr/X11/bin/xterm' in groups['xterm']
    assert not any(path.startswith('usr/X11/') for path in groups['base'])
    assert not any('WindowMaker' in path or '/wmaker' in path or '/WPrefs' in path for path in base)
    assert 'wmaker' not in SETS and 'fvwm' not in SETS
    assert 'bin/pkgfetch' in groups['base']
    assert 'browser' not in SETS
    assert not any(p == 'bin/netsurf' or p.startswith('usr/share/netsurf') for p in base)
    assert 'usr/share/man/pkgfetch.1' in groups['manuals']
    assert 'usr/share/man/pkgverify.1' in groups['manuals']
    for name, data, message in (
            ('bin/pkg_add', b'#!/bin/sh\n', 'must contain a valid i386 ELF32 executable'),
            ('bin/pkg_delete', b'#!/bin/sh\n', 'must contain a valid i386 ELF32 executable'),
            ('usr/libexec/pkg/pkg_add', b'#!/bin/bash\n', 'not a Project9 shell script'),
            ('usr/X11/bin/startx', b'#!/bin/bash\n', 'not a Project9 shell script'),
            ('bin/pkgplan', b'#!/bin/sh\n', 'must contain a valid i386 ELF32 executable'),
            ('bin/pkgverify', b'#!/bin/sh\n', 'must contain a valid i386 ELF32 executable'),
            ('bin/pkgfetch', b'#!/bin/sh\n', 'must contain a valid i386 ELF32 executable')):
        path = stage/'rootfs'/name
        original = path.read_bytes()
        path.write_bytes(data)
        try:
            release.package(stage/'rootfs', {name: 'f'}, work/'invalid.tar.gz', True, 0)
        except ValueError as error:
            assert message in str(error), error
        else:
            raise AssertionError(f'invalid executable accepted: {name}')
        finally:
            path.write_bytes(original)
    boot = work/'boot.img'
    data = bytearray(129*512)
    struct.pack_into('<II', data,127*512,0x4B395050,52)
    data[128*512:128*512+7] = b'\x7fELF\x01\x01\x01'
    struct.pack_into('<HHI',data,128*512+16,2,3,1)
    boot.write_bytes(data)
    output = work/'release'
    output.mkdir()
    for retired in ('wmaker.tar.gz', 'fvwm.tar.gz', 'browser.tar.gz'):
        (output/retired).touch()

    # exercise real release packaging; the disk image backend is stubbed in this fixture test
    def image(dest, root, *args, **kwargs):
        for name in SETS:
            assert (root/'sets'/f'{name}.tar.gz').is_file()
        lines = (root/'sets'/'SHA256SUMS').read_text().splitlines()
        assert len(lines) == len(SETS)+2
        for path in ('sets.info','xv6.img',*(f'{n}.tar.gz' for n in SETS)):
            digest = hashlib.sha256((root/'sets'/path).read_bytes()).hexdigest()
            assert f'SHA256 ({path}) = {digest}' in lines
        dest.write_bytes(b'fixture image')

    def create(dest, boot, root):
        dest.write_bytes(root.read_bytes())

    with patch.object(release,'build_image',image), patch.object(release,'create',create):
        release.generate(output,stage,boot,None,None,None)
    assert not any((output/name).exists() for name in ('wmaker.tar.gz', 'fvwm.tar.gz', 'browser.tar.gz'))
    for line in (output/'SHA256SUMS').read_text().splitlines():
        digest,name = line.split('  ')
        assert hashlib.sha256((output/name).read_bytes()).hexdigest() == digest
    info = (output/'sets.info').read_text().splitlines()
    assert info[0]=='P9SETS3' and len(info)==len(SETS)+1
    for i,name in enumerate(SETS):
        assert info[i+1].split()[0]==name
        assert int(info[i+1].split()[2])==len(groups[name])
        with tarfile.open(output/f'{name}.tar.gz') as archive:
            assert {m.name.removeprefix('./').rstrip('/') for m in archive} == set(groups[name])
            if name == 'base':
                for command in ('pkg_add', 'pkg_info', 'pkg_check', 'pkg_delete'):
                    member = archive.getmember('./bin/'+command)
                    assert member.isfile() and member.mode == 0o755
                    assert archive.extractfile(member).read().startswith(b'\x7fELF')
                    script = archive.getmember('./usr/libexec/pkg/'+command)
                    assert script.isfile() and script.mode == 0o644
                    assert archive.extractfile(script).read() == Path('usr/pkg', command).read_bytes()
                assert archive.getmember('./etc/pkg/keys/current.pub').mode == 0o644
            if name == 'x11':
                assert archive.getmember('./usr/X11/bin/startx').mode == 0o755

    selections = [('minimal',('base',)), ('desktop',SETS[:-1]), ('development',SETS),
                  ('server',('base','editors','network','utilities','manuals')),
                  ('custom',('base','x11','xterm','oksh')),
                  ('network',('base','network'))]
    for label,names in selections:
        target=work/label
        target.mkdir()
        expected={}
        for name in names:
            dest = '/mnt/usr' if name=='sdk' else '/mnt'
            result=subprocess.run([pax,'-rzf',output/f'{name}.tar.gz','-C',dest],
                                  env=dict(os.environ,P9_TEST_MOUNT=str(target)),capture_output=True)
            assert result.returncode==0,(label,name,result.stderr)
            for path,kind in groups[name].items():
                expected[('usr/' if name=='sdk' else '')+path]=kind
        actual={p.relative_to(target).as_posix():('l' if p.is_symlink() else 'd' if p.is_dir() else 'f')
                for p in target.rglob('*')}
        assert actual==expected,(label,actual.keys()^expected.keys())
        for path,kind in expected.items():
            source=stage/'sdk'/path[4:] if 'sdk' in names and path.startswith('usr/') and path[4:] in sdk else stage/'rootfs'/path
            dest=target/path
            if kind=='f': assert dest.read_bytes()==source.read_bytes(),path
            if kind=='l': assert os.readlink(dest)==os.readlink(source),path
        print(f'installer {label}: {len(actual)} fixture paths extracted and compared')
print('installer set packaging, checksums and optional file exclusion passed')
