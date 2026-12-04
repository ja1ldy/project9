# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import importlib.util
from pathlib import Path
import struct
import subprocess
import tarfile
import tempfile

spec = importlib.util.spec_from_file_location('desktop_package', Path(__file__).with_name('desktop-package.py'))
desktop = importlib.util.module_from_spec(spec)
spec.loader.exec_module(desktop)

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    stage = work / 'build'
    output = work / 'packages'
    output.mkdir()
    elf = bytearray(52)
    elf[:7] = b'\x7fELF\x01\x01\x01'
    struct.pack_into('<HHI', elf, 16, 2, 3, 1)
    for name in ('x11/tinyx', 'x11/fvwm', 'xbase/xinit', 'x11/NOTICES'):
        path = stage / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(elf if not name.endswith('NOTICES') else b'notices\n')
    owned = set()
    for name in ('tinyx', 'fvwm', 'xbase'):
        desktop.package(name, stage, 'fixture', output)
        path = output / f'{name}-1.0-i386.tar.gz'
        data = path.read_bytes()
        desktop.package(name, stage, 'fixture', output)
        assert path.read_bytes() == data
        with tarfile.open(path) as archive:
            files = {m.name for m in archive if m.isfile() and m.name != '+MANIFEST'}
            assert all(p.startswith('usr/local/') for p in files), files
            assert not owned & files, owned & files
            owned.update(files)
            for dest, src in desktop.payload(name, stage).items():
                member = archive.getmember('usr/local/' + dest)
                assert member.mode == (0o755 if dest.startswith('bin/') else 0o644)
                assert archive.extractfile(member).read() == src.read_bytes()
    assert not {'usr/local/bin/xterm', 'usr/local/bin/xsetroot'} & owned
    (stage / 'x11/tinyx').write_bytes(b'invalid elf')
    try:
        desktop.package('tinyx', stage, 'fixture', output)
    except ValueError:
        pass
    else:
        raise AssertionError('invalid executable packaged')
    assert (output / 'tinyx-1.0-i386.tar.gz').is_file()
    bindir = work / 'bin'
    bindir.mkdir()
    for name in ('tinyx', 'fvwm', 'xinit'):
        stub = bindir / name
        stub.write_text('#!/bin/sh\nprintf "%s\\n" ' + name + ' "$@"\n')
        stub.chmod(0o755)
    for script, args, expected in (
            ('startx', ['xterm', 'two words', '--', ':0'], ['xinit', 'xterm', 'two words', '--', ':0']),
            ('xserverrc', [':0', 'two words'], ['tinyx', ':0', 'two words']),
            ('xinitrc', [], ['fvwm', '-f', '/usr/local/share/fvwm/fvwmrc'])):
        source = Path('usr/x11/packages') / script
        text = source.read_text().replace('/usr/local/bin', str(bindir))
        result = subprocess.run(['/bin/sh', '-c', text, script, *args], capture_output=True, text=True)
        assert result.returncode == 0 and result.stdout.splitlines() == expected, result
    (bindir / 'fvwm').unlink()
    result = subprocess.run(['/bin/sh', '-c', text], capture_output=True)
    assert result.returncode != 0
print('desktop package ownership, deterministic archives, invalid ELF and session scripts passed')
