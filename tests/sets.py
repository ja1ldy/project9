import hashlib
from pathlib import Path
import sys
import tarfile
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from mksets import SETS, make_sets, owner

with tempfile.TemporaryDirectory() as temp:
    top = Path(temp)
    root = top / 'root'
    files = ['bin/sh', 'bin/ksh', 'bin/startx', 'etc/hostname', 'etc/X11/xinitrc',
             'usr/share/man/man1/man.1', 'usr/X11/bin/xbase', 'usr/X11/bin/xterm',
             'usr/X11/share/licenses/Xlib.txt']
    for name in files:
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(name)
    fonts = top / 'fonts' / 'family'
    fonts.mkdir(parents=True)
    (fonts / 'fixed.bdf').write_text('FONT fixed\n')
    (fonts / 'COPYING').write_text('test license\n')
    kernel = top / 'kernel'
    kernel.write_bytes(b'kernel')
    out = top / 'sets'
    make_sets(root, kernel, kernel, kernel, fonts.parent, out)
    seen = set()
    for name in SETS:
        with tarfile.open(out / (name + '.tgz')) as archive:
            for member in archive.getmembers():
                assert member.name not in seen, member.name
                assert owner(member.name) == name
                assert member.uid == member.gid == 0
                seen.add(member.name)
            if name == 'base':
                assert archive.getmember('bin/sh').linkname == 'ksh'
                assert archive.extractfile('bin/p9sh').read() == b'bin/sh'
    assert set(files) <= seen
    assert 'p9' in seen and 'usr/X11/share/fonts/fonts.dir' in seen
    for line in (out / 'SHA256').read_text().splitlines():
        checksum, name = line.split()
        assert hashlib.sha256((out / name).read_bytes()).hexdigest() == checksum
    first = (out / 'SHA256').read_bytes()
    make_sets(root, kernel, kernel, kernel, fonts.parent, out)
    assert (out / 'SHA256').read_bytes() == first
print('sets: ownership symlinks font index checksums and reproducibility PASS')
