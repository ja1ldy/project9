import gzip
from pathlib import Path
import shutil
import struct
import sys
import tempfile
import tarfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from mkfastroot import prepare_image

if not shutil.which('makefs'):
    print('fast root: makefs not installed; skipping host image build test')
    sys.exit(0)
with tempfile.TemporaryDirectory() as tmp:
    top = Path(tmp)
    root = top / 'root'
    for name in ('bin/sh', 'bin/ksh', 'etc/hostname', 'usr/X11/bin/xterm'):
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(name)
    fonts = top / 'fonts' / 'family'
    fonts.mkdir(parents=True)
    (fonts / 'fixed.bdf').write_text('FONT fixed\n')
    (fonts / 'COPYING').write_text('test license\n')
    kernel = top / 'kernel'
    kernel.write_bytes(b'kernel')
    boot = top / 'boot'
    boot.write_bytes(bytes(510) + b'\x55\xaa')
    out = top / 'payload'
    prepare_image(root, kernel, kernel, boot, fonts.parent, out, Path(sys.argv[1]), 32)
    assert struct.unpack('<Q', (out / 'rootfs.size').read_bytes()) == (32*1048576,)
    with gzip.open(out / 'rootfs.img.gz', 'rb') as fp:
        data = fp.read()
    assert len(data) == 32*1048576
    assert b'ffs2\n' in data and b'bin/ksh' in data and b'my.domain\n' in data
    assert (out / 'boot.bin').read_bytes() == boot.read_bytes()
    assert (out / 'kernel.bin').read_bytes() == kernel.read_bytes()
    with tarfile.open(out / 'rootfs.tgz') as tar:
        assert tar.extractfile('.p9-installed').read() == b'ffs2\n'
        assert tar.extractfile('etc/hostname').read() == b'my.domain\n'
        assert tar.getmember('bin/sh').issym()
print('fast root: host staging ffs2 checker compressed image and boot files passed')
