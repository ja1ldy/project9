# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from mkpkg import identity, sha256, MAX_ARCHIVE, MAX_TEXT


def regular(path, limit):
    if path.is_symlink() or not path.is_file() or path.stat().st_size > limit:
        raise ValueError('missing, unsafe or oversized file: ' + str(path))
    return path


def number(value, limit):
    if not re.fullmatch(r'[1-9][0-9]{0,9}', value) or int(value) > limit:
        raise ValueError('invalid numeric field')
    return int(value)


def prepare(args):
    source = args.repository.resolve(strict=True)
    trusted = regular(args.trusted_key.resolve(strict=True), 384)
    if trusted.stat().st_size != 384:
        raise ValueError('invalid trusted key')
    public = regular(source / 'current.pub', 384)
    if public.read_bytes() != trusted.read_bytes():
        raise ValueError('published key differs from trusted key')
    index = regular(source / 'PACKAGES', MAX_TEXT)
    signature = regular(source / 'PACKAGES.sig', 384)
    verifier = args.verifier.resolve(strict=True)
    planner = args.planner.resolve(strict=True)
    subprocess.run([str(verifier), str(trusted), str(signature), str(index)], check=True)
    raw = index.read_bytes()
    if not raw.endswith(b'\n') or any(b not in (9, 10) and not 32 <= b <= 126 for b in raw):
        raise ValueError('invalid signed index encoding')
    lines = raw[:-1].decode('ascii').split('\n')
    if len(lines) < 2 or len(lines) > 4098 or lines[0] != 'P9PKG1' or any(len(s) > 4095 for s in lines):
        raise ValueError('invalid signed index header or bounds')
    header = lines[1].split('\t')
    if len(header) != 6 or header[:4] != ['repo', 'current', 'i386', 'p9-i386-1']:
        raise ValueError('only current i386 is supported')
    generation = number(header[4], 2147483646) + 1
    number(header[5], 2147483647)
    expires = int(time.time()) + 604800
    if not 1577836800 <= expires <= 2147483647:
        raise ValueError('invalid signing machine clock')
    records = {}
    archives = {}
    previous = ''
    for line in lines[2:]:
        fields = line.split('\t')
        if len(fields) != 6 or fields[0] != 'pkg' or fields[5] != '-':
            raise ValueError('only dependency-free records are supported')
        _, name, version, length, digest, _ = fields
        filename = identity(name, version)
        if name <= previous or not re.fullmatch(r'[0-9a-f]{64}', digest):
            raise ValueError('invalid signed package record: ' + name)
        previous = name
        path = regular(source / 'packages' / filename, MAX_ARCHIVE)
        if path.stat().st_size != number(length, MAX_ARCHIVE) or sha256(path) != digest:
            raise ValueError('existing archive differs from signed record: ' + filename)
        records[name] = line
        archives[name] = path
    for name, version, filename in args.add or ():
        filename = Path(filename)
        if name in records or filename.name != identity(name, version):
            raise ValueError('only new names may be added; upgrades are not implemented')
        path = regular(filename, MAX_ARCHIVE)
        length = path.stat().st_size
        if not length or len(records) >= 4096:
            raise ValueError('empty archive or too many packages')
        records[name] = f'pkg\t{name}\t{version}\t{length}\t{sha256(path)}\t-'
        archives[name] = path
    if not records:
        raise ValueError('repository has no packages')
    new = ('P9PKG1\nrepo\tcurrent\ti386\tp9-i386-1\t' + str(generation) + '\t' + str(expires) + '\n' +
           ''.join(records[n] + '\n' for n in sorted(records))).encode('ascii')
    if len(new) > MAX_TEXT:
        raise ValueError('new index too large')
    output = args.output.absolute()
    if output.exists() or output.is_symlink():
        raise ValueError('output directory must not exist')
    # do not modify the live repository until all archives validate
    with tempfile.TemporaryDirectory(prefix='.publish-', dir=output.parent) as temp:
        stage = Path(temp) / 'snapshot'
        packages = stage / 'packages'
        packages.mkdir(parents=True)
        (stage / 'PACKAGES').write_bytes(new)
        shutil.copyfile(trusted, stage / 'current.pub')
        for name, path in archives.items():
            shutil.copyfile(path, packages / path.name)
        subprocess.run(['openssl', 'dgst', '-sha256', '-sign', str(args.private_key.resolve(strict=True)),
                        '-sigopt', 'rsa_padding_mode:pkcs1', '-out', str(stage / 'PACKAGES.sig'),
                        str(stage / 'PACKAGES')], check=True)
        subprocess.run([str(verifier), str(trusted), str(stage / 'PACKAGES.sig'), str(stage / 'PACKAGES')], check=True)
        for name, path in sorted(archives.items()):
            subprocess.run([str(planner), 'current', str(trusted), str(stage / 'PACKAGES.sig'),
                            str(stage / 'PACKAGES'), name, str(packages / path.name)], check=True)
        os.rename(stage, output)
    print(f'prepared generation {generation}: {len(records)} packages, expires {expires}')


def main():
    parser = argparse.ArgumentParser(description='prepare a new signed current repository snapshot')
    parser.add_argument('repository', type=Path)
    parser.add_argument('private_key', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--trusted-key', type=Path, required=True)
    parser.add_argument('--verifier', type=Path, required=True)
    parser.add_argument('--planner', type=Path, required=True)
    parser.add_argument('--add', action='append', nargs=3, metavar=('NAME', 'VERSION', 'ARCHIVE'))
    args = parser.parse_args()
    try:
        prepare(args)
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        parser.exit(1, 'pkg-publish: ' + str(error) + '\n')


if __name__ == '__main__':
    main()
