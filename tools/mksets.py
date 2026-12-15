#!/usr/bin/env python3
import argparse
import gzip
import hashlib
import os
from pathlib import Path
import shutil
import tarfile
import tempfile

SETS = ('base', 'etc', 'man', 'xbase', 'xfont', 'xserv', 'xshare', 'kern')


def owner(name):
    if name == 'p9' or name.startswith('usr/mdec/') or name == 'usr/mdec':
        return 'kern'
    if name == 'usr/share/man' or name.startswith('usr/share/man/'):
        return 'man'
    if name == 'usr/X11/share/fonts' or name.startswith('usr/X11/share/fonts/'):
        return 'xfont'
    if name == 'usr/X11/bin/xbase':
        return 'xserv'
    if name == 'etc/system.fvwmrc' or name == 'etc/X11' or name.startswith('etc/X11/') or name == 'usr/X11/share' or name.startswith('usr/X11/share/'):
        return 'xshare'
    if name == 'bin/startx' or name == 'usr/X11' or name.startswith('usr/X11/') or name == 'tmp/.X11-unix':
        return 'xbase'
    if name == 'etc' or name.startswith('etc/'):
        return 'etc'
    return 'base'


def font_files(fonts, target):
    target.mkdir(parents=True, exist_ok=True)
    entries = []
    for src in sorted(fonts.glob('*/*.bdf')):
        lines = src.read_text(encoding='ascii').splitlines()
        names = [line[5:] for line in lines if line.startswith('FONT ')]
        if len(names) != 1:
            raise ValueError(f'invalid font name in {src}')
        dest = target / src.name
        if dest.exists():
            raise ValueError(f'duplicate font file {src.name}')
        shutil.copy2(src, dest)
        entries.append(f'{src.name} {names[0]}')
        license_file = src.parent / 'COPYING'
        if not license_file.is_file():
            raise ValueError(f'missing font license {src}')
        (target / 'licenses').mkdir(exist_ok=True)
        shutil.copy2(license_file, target / 'licenses' / (src.parent.name + '.txt'))
    if not entries:
        raise ValueError('no bitmap fonts found')
    (target / 'fonts.dir').write_text(str(len(entries)) + '\n' + '\n'.join(entries) + '\n')


def archive(root, members, output):
    with output.open('wb') as raw:
        with gzip.GzipFile(filename='', mode='wb', fileobj=raw, mtime=0) as gz:
            with tarfile.open(fileobj=gz, mode='w', format=tarfile.USTAR_FORMAT) as tar:
                for name in sorted(members):
                    path = root / name
                    info = tar.gettarinfo(str(path), arcname=name)
                    info.uid = info.gid = 0
                    info.uname = 'root'
                    info.gname = 'wheel'
                    info.mtime = 0
                    # do not inherit host setgid bits into the target
                    info.mode &= 0o1777 if info.isdir() else 0o777
                    if info.isreg():
                        with path.open('rb') as src:
                            tar.addfile(info, src)
                    elif info.isdir() or info.issym():
                        tar.addfile(info)
                    else:
                        raise ValueError(f'unsupported release file {name}')


def prepare_tree(source, kernel, raw_kernel, boot, fonts, root):
    shutil.copytree(source, root, symlinks=True)
    shutil.copy2(kernel, root / 'p9')
    mdec = root / 'usr/mdec'
    mdec.mkdir(parents=True, exist_ok=True)
    shutil.copy2(raw_kernel, mdec / 'kernel.bin')
    shutil.copy2(boot, mdec / 'boot.bin')
    # use the native shell in release sets
    sh = root / 'bin/sh'
    if sh.is_file() and not sh.is_symlink():
        sh.rename(root / 'bin/p9sh')
        sh.symlink_to('ksh')
    if not (root / 'bin/ksh').is_file():
        raise ValueError('native ksh missing')
    (root / 'etc/p9-desktop').write_text('desktop\n')
    font_files(fonts, root / 'usr/X11/share/fonts')
    # do not ship guest regression executables as normal commands
    for path in (root / 'usr/libexec').glob('p9-*test'):
        if path.is_file():
            path.unlink()


def make_sets(source, kernel, raw_kernel, boot, fonts, output):
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temp:
        root = Path(temp) / 'tree'
        prepare_tree(source, kernel, raw_kernel, boot, fonts, root)
        groups = {name: [] for name in SETS}
        for path in root.rglob('*'):
            name = path.relative_to(root).as_posix()
            groups[owner(name)].append(name)
        hashes = []
        for name in SETS:
            if not groups[name]:
                raise ValueError(f'empty set {name}')
            path = Path(temp) / (name + '.tgz')
            archive(root, groups[name], path)
            hashes.append(hashlib.sha256(path.read_bytes()).hexdigest() + '  ' + path.name)
        for name in SETS:
            os.replace(Path(temp) / (name + '.tgz'), output / (name + '.tgz'))
        (output / 'SHA256').write_text('\n'.join(hashes) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='build project9 distribution sets')
    for name in ('source', 'kernel', 'raw_kernel', 'boot', 'fonts', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    make_sets(**vars(args))
