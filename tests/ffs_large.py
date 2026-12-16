# SPDX-License-Identifier: ISC
import pathlib
import struct
import subprocess
import sys
import tempfile

bindir = pathlib.Path(sys.argv[1]).resolve()
storage_test = pathlib.Path(sys.argv[2]).resolve()

def run(cmd, *args, ok=True):
    p = subprocess.run([str(bindir / cmd), *map(str, args)], capture_output=True, text=True)
    assert (p.returncode == 0) == ok, (p.args, p.returncode, p.stdout, p.stderr)
    return p.stdout

def get32(data, at):
    return struct.unpack_from('<I', data, at)[0]

def read(f, at, size):
    f.seek(at)
    data = f.read(size)
    assert len(data) == size
    return data

def write(f, at, data):
    f.seek(at)
    f.write(data)

with tempfile.TemporaryDirectory() as tmp:
    path = pathlib.Path(tmp) / 'large.img'
    sectors = 625142448
    with path.open('wb') as f:
        f.truncate(sectors * 512)
    assert f'{sectors // 2} fragments' in run('newfs', '-y', path)
    run('fsck_ffs', '-n', path)
    with path.open('r+b') as f:
        sb = read(f, 65536, 8192)
        groups, ipg, fpg = (get32(sb, n) for n in (44, 184, 188))
        assert groups > 512 and get32(sb, 156) > 8192
        assert struct.unpack_from('<Q', sb, 1080)[0] == sectors // 2
        last = groups - 1
        base = last * fpg
        iblk, dblk = get32(sb, 16), get32(sb, 20)
        ino = last * ipg
        root = read(f, iblk * 1024 + 512, 256)
        root_data = struct.unpack_from('<Q', root, 112)[0] * 1024
        inode_off = (base + iblk) * 1024
        data_frag = base + dblk
        assert data_frag * 1024 > 300_000_000_000
        # a file in the last group with a root directory entry
        inode = bytearray(256)
        struct.pack_into('<HH', inode, 0, 0o100644, 1)
        struct.pack_into('<QQ', inode, 16, 5, 2)
        struct.pack_into('<Q', inode, 112, data_frag)
        write(f, inode_off, inode)
        write(f, data_frag * 1024, b'hello')
        directory = bytearray(read(f, root_data, 512))
        struct.pack_into('<H', directory, 16, 12)
        struct.pack_into('<IHBB', directory, 24, ino, 488, 8, 4)
        directory[32:37] = b'late\0'
        write(f, root_data, directory)
    run('fsck_ffs', '-n', path, ok=False)
    assert '2 inodes, 1 directories, 1 files' in run('fsck_ffs', '-y', path)
    run('fsck_ffs', '-n', path)
    subprocess.run([str(storage_test), '--large-ffs', str(path)], check=True)
    run('fsck_ffs', '-n', path)
    # refuse an ambiguous shared data extent without repairing the image
    with path.open('r+b') as f:
        write(f, inode_off + 256, inode)
        struct.pack_into('<H', directory, 28, 16)
        struct.pack_into('<IHBB', directory, 40, ino + 1, 472, 8, 4)
        directory[48:53] = b'dupe\0'
        write(f, root_data, directory)
        before = read(f, 65536, 8192)
    run('fsck_ffs', '-y', path, ok=False)
    with path.open('rb') as f:
        assert read(f, 65536, 8192) == before
    # cross the previous fixed ceiling using a sparse one tib image
    with path.open('wb') as f:
        f.truncate(1024 * 1024**3)
    assert f'{1024**3} fragments' in run('newfs', '-y', path)
    run('fsck_ffs', '-n', path)
print('ffs2 large: 320 gb late group repair shared ownership and 1 tib geometry PASS')
