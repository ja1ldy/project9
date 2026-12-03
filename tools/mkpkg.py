# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import argparse
import gzip
import hashlib
import io
import os
from pathlib import Path
import re
import stat
import tarfile
import tempfile

NAME = re.compile(r'[a-z0-9][a-z0-9-]{0,63}\Z')
VERSION = re.compile(r'[0-9][a-zA-Z0-9._+-]{0,63}\Z')
COMPONENT = re.compile(r'[a-zA-Z0-9][a-zA-Z0-9._+-]*\Z')
MAX_TEXT = 1024 * 1024
MAX_ARCHIVE = 64 * 1024 * 1024
MAX_EXPANDED = 128 * 1024 * 1024


def sha256(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for data in iter(lambda: f.read(65536), b''):
            h.update(data)
    return h.hexdigest()


def identity(name, version):
    if not NAME.fullmatch(name) or not VERSION.fullmatch(version):
        raise ValueError('invalid package name or version')
    return f'{name}-{version}-i386.tar.gz'


def blocksize(size):
    return 512 + ((size + 511) // 512) * 512


def member(name, mode, size, directory=False):
    info = tarfile.TarInfo(name)
    info.mode = mode
    info.uid = info.gid = info.mtime = 0
    info.size = size
    if directory:
        info.type = tarfile.DIRTYPE
    return info


def build(stage, name, version, out):
    filename = identity(name, version)
    if out.name != filename or out.exists() or out.is_symlink():
        raise ValueError('output must be a new file named ' + filename)
    if stage.is_symlink() or not stage.is_dir() or {p.name for p in stage.iterdir()} != {'usr'}:
        raise ValueError('staging root must contain only usr/local')
    usr = stage / 'usr'
    if usr.is_symlink() or not usr.is_dir() or {p.name for p in usr.iterdir()} != {'local'}:
        raise ValueError('staging root must contain only usr/local')
    local = usr / 'local'
    if local.is_symlink() or not local.is_dir():
        raise ValueError('usr/local must be a real directory')
    paths = [local]
    for path in local.rglob('*'):
        if len(paths) == 4096:
            raise ValueError('too many payload entries')
        paths.append(path)
    paths.sort(key=lambda p: p.relative_to(stage).as_posix())
    rows = ['P9META1', f'pkg\t{name}\t{version}\ti386\tp9-i386-1\t-']
    entries = []
    expanded = 1024
    for path in paths:
        relative = path.relative_to(stage).as_posix()
        if not all(COMPONENT.fullmatch(p) for p in relative.split('/')):
            raise ValueError('invalid package path: ' + relative)
        st = path.lstat()
        directory = stat.S_ISDIR(st.st_mode)
        if len(relative) > (99 if directory else 100) or st.st_mode & 0o7000:
            raise ValueError('unsupported path length or mode: ' + relative)
        if directory:
            rows.append(f'd\t0755\t{relative}')
            info = member(relative, 0o755, 0, True)
        elif stat.S_ISREG(st.st_mode) and st.st_nlink == 1:
            if st.st_size > MAX_EXPANDED:
                raise ValueError('oversized file: ' + relative)
            mode = 0o755 if st.st_mode & 0o111 else 0o644
            rows.append(f'f\t{mode:04o}\t{st.st_size}\t{sha256(path)}\t{relative}')
            info = member(relative, mode, st.st_size)
        else:
            raise ValueError('unsupported staging entry: ' + relative)
        expanded += blocksize(info.size)
        if expanded > MAX_EXPANDED:
            raise ValueError('expanded package too large')
        entries.append((path, info))
    manifest = ('\n'.join(rows) + '\n').encode('ascii')
    if len(manifest) > MAX_TEXT:
        raise ValueError('manifest too large')
    expanded += blocksize(len(manifest))
    if ((expanded + 10239) // 10240) * 10240 > MAX_EXPANDED:
        raise ValueError('expanded package too large')
    fd, temp = tempfile.mkstemp(prefix='.pkg-', dir=out.parent)
    try:
        with os.fdopen(fd, 'wb') as f, gzip.GzipFile(filename='', fileobj=f, mode='wb', mtime=0) as gz:
            with tarfile.open(fileobj=gz, mode='w|', format=tarfile.USTAR_FORMAT) as tar:
                tar.addfile(member('+MANIFEST', 0o644, len(manifest)), io.BytesIO(manifest))
                for path, info in entries:
                    if info.isdir():
                        tar.addfile(info)
                    else:
                        with path.open('rb') as payload:
                            tar.addfile(info, payload)
        if os.stat(temp).st_size > MAX_ARCHIVE:
            raise ValueError('compressed package too large')
        os.chmod(temp, 0o644)
        os.link(temp, out)
    finally:
        os.unlink(temp)
    print(f'{out}: {len(entries)} entries, {out.stat().st_size} bytes, sha256 {sha256(out)}')


def main():
    parser = argparse.ArgumentParser(description='build a deterministic dependency-free Project9 package')
    parser.add_argument('stage', type=Path)
    parser.add_argument('name')
    parser.add_argument('version')
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    try:
        build(args.stage, args.name, args.version, args.output)
    except (ValueError, OSError, tarfile.TarError) as error:
        parser.exit(1, 'mkpkg: ' + str(error) + '\n')


if __name__ == '__main__':
    main()
