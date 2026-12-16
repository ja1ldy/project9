#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import argparse
import gzip
import os
from pathlib import Path
import shutil
import stat
import struct
import subprocess
import tempfile
from mksets import prepare_tree, archive


def mtree_name(name):
    return ''.join(chr(c) if 33 <= c <= 126 and c not in b'\\#*?[]' else f'\\{c:03o}'
                   for c in name.encode())


def prepare_image(source, kernel, raw_kernel, boot, fonts, output, fsck, mib):
    if not 32 <= mib <= 1024:
        raise ValueError('install root must be 32 to 1024 MiB')
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        temp = Path(tmp)
        root = temp / 'tree'
        prepare_tree(source, kernel, raw_kernel, boot, fonts, root)
        (root / 'etc/hostname').write_text('my.domain\n')
        (root / '.p9-installed').write_text('ffs2\n')
        (root / '.p9-installed').chmod(0o600)
        spec = temp / 'root.mtree'
        lines = []
        for path in [root, *sorted(root.rglob('*'))]:
            mode = path.lstat().st_mode
            kind = 'dir' if stat.S_ISDIR(mode) else 'link' if stat.S_ISLNK(mode) else 'file' if stat.S_ISREG(mode) else None
            if kind is None:
                raise ValueError(f'unsupported file {path}')
            name = '.' if path == root else './' + path.relative_to(root).as_posix()
            perms = stat.S_IMODE(mode) & (0o1777 if kind == 'dir' else 0o777)
            attrs = f'{mtree_name(name)} type={kind} uid=0 gid=0 mode={perms:04o}'
            if kind == 'link':
                attrs += ' link=' + mtree_name(os.readlink(path))
            lines.append(attrs)
        spec.write_text('\n'.join(lines) + '\n')
        image = temp / 'rootfs.img'
        subprocess.run(['makefs', '-t', 'ffs', '-f', '128', '-o', 'version=2,bsize=8192,fsize=1024',
                        '-s', f'{mib}m', '-F', str(spec), str(image), str(root)], check=True)
        if image.stat().st_size != mib * 1048576:
            raise ValueError('unexpected root image size')
        subprocess.run([str(fsck.absolute()), '-n', str(image)], check=True)
        with image.open('rb') as src, (temp / 'rootfs.img.gz').open('wb') as raw:
            with gzip.GzipFile(filename='', mode='wb', fileobj=raw, mtime=0, compresslevel=1) as gz:
                shutil.copyfileobj(src, gz, length=1024*1024)
        # verify the exact output length before packaging it into the installer
        (temp / 'rootfs.size').write_bytes(struct.pack('<Q', mib*1048576))
        shutil.copyfile(boot, temp / 'boot.bin')
        shutil.copyfile(raw_kernel, temp / 'kernel.bin')
        # a full capacity install formats the target then extracts this same tree
        archive(root, [p.relative_to(root).as_posix() for p in root.rglob('*')], temp / 'rootfs.tgz')
        for name in ('rootfs.img.gz', 'rootfs.size', 'boot.bin', 'kernel.bin', 'rootfs.tgz'):
            (temp / name).replace(output / name)
        print(f'fast root: {mib} MiB, {(output / "rootfs.img.gz").stat().st_size} compressed bytes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='prepare verified fast installation root')
    for name in ('source', 'kernel', 'raw_kernel', 'boot', 'fonts', 'output', 'fsck'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--mib', type=int, default=64)
    prepare_image(**vars(parser.parse_args()))
