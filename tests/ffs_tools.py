# SPDX-License-Identifier: ISC
import pathlib
import struct
import subprocess
import sys
import tempfile

bindir = pathlib.Path(sys.argv[1]).resolve()

def run(cmd, *args, ok=True):
    p = subprocess.run([str(bindir / cmd), *map(str, args)], capture_output=True, text=True)
    assert (p.returncode == 0) == ok, (p.args, p.returncode, p.stdout, p.stderr)
    return p.stdout

with tempfile.TemporaryDirectory() as tmp:
    for fmt, mib in [(1, 16), (2, 16), (2, 48)]:
        path = pathlib.Path(tmp) / 'fs.img'
        with path.open('wb') as f:
            f.truncate(mib * 1024 * 1024)
        run('newfs', path, ok=False)
        args = ['-O', '1'] if fmt == 1 else []
        assert f'ffs{fmt}:' in run('newfs', *args, '-y', path)
        assert f'ffs{fmt}:' in run('fsck_ffs', '-n', path)
        if fmt == 2:
            assert 'full check deferred' in run('newfs', '-I', '-y', path)
            assert f'ffs{fmt}:' in run('fsck_ffs', '-n', path)
        sb = 8192 if fmt == 1 else 65536
        with path.open('r+b') as f:
            f.seek(sb + 1372)
            assert struct.unpack('<I', f.read(4))[0] == (0x11954 if fmt == 1 else 0x19540119)
            f.seek(sb + 1008)
            f.write(struct.pack('<Q', 123456))
            f.seek(sb + 209)
            f.write(b'\0')
        run('fsck_ffs', '-n', path, ok=False)
        run('fsck_ffs', '-y', path)
        run('fsck_ffs', '-n', path)
        with path.open('r+b') as f:
            f.seek(sb + 1372)
            f.write(b'\0' * 4)
        run('fsck_ffs', '-y', path, ok=False)
print('ffs tools: explicit formatting confirmation ffs1 ffs2 multi group accounting repair and ambiguous corruption refusal PASS')
