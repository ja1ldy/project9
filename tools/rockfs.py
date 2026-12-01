# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
"""Offline RockFS image creation, checking and copy-only recovery."""
import argparse
import fcntl
import os
from pathlib import Path
import shutil
import stat
import struct
import subprocess
import tempfile
import zlib

from installimage import partition, extract
from p9journal import state, geometry, read_sector, write_sector, flush, header, RECORD, RESERVED
from rfsmeta import scan

MAGIC = 0x3952
TAG = 0x31534652
VERSION = 1
METADATA_VERSION = 2
BACKUP = 1
BLOCKCRC = 2
CRC_ENTRIES = 127


def crc_sectors(home):
    return (home+CRC_ENTRIES-1)//CRC_ENTRIES


def home_sectors(sb, limit):
    blocks, log = struct.unpack_from('<I', sb, 4)[0], struct.unpack_from('<I', sb, 24)[0]
    if log > 2 or not blocks:
        raise ValueError('invalid filesystem geometry')
    home = blocks*(2 << log)
    flags = struct.unpack_from('<I', sb, 504)[0]
    if home < 4 or home > limit or (flags & BLOCKCRC and crc_sectors(home) > limit-home) or (not flags & BLOCKCRC and home != limit):
        raise ValueError('invalid RockFS checksum table geometry')
    return home


def sector_crc(data, sector):
    return zlib.crc32(data) ^ sector


def sector_scan(f, base, home, action='check', reference=None):
    """Check every home sector; repair only against an stored and independently validated CRC."""
    if action not in ('check', 'seal', 'repair') or (action == 'repair' and reference is None):
        raise ValueError('invalid sector scan action')
    repaired = 0
    for index in range(crc_sectors(home)):
        start = index*CRC_ENTRIES
        count = min(CRC_ENTRIES, home-start)
        data = read_sector(f, base+start, count)
        if action == 'seal':
            table = bytearray(512)
            for i in range(count):
                if start+i != 2:
                    struct.pack_into('<I', table, i*4, sector_crc(data[i*512:(i+1)*512], start+i))
            struct.pack_into('<I', table, 508, sector_crc(table[:508], index))
            write_sector(f, base+home+index, table)
            continue
        table = read_sector(f, base+home+index)
        if struct.unpack_from('<I', table, 508)[0] != sector_crc(table[:508], index):
            if action != 'repair':
                raise ValueError(f'checksum table sector {index} invalid')
            ref, refbase = reference
            candidate = read_sector(ref, refbase+home+index)
            if (struct.unpack_from('<I', candidate, 508)[0] != sector_crc(candidate[:508], index) or
                    (table[:508] != candidate[:508] and table[508:] != candidate[508:])):
                raise ValueError(f'checksum table sector {index}: no matching recovery information')
            # require the current home sectors to agree before restoring a damaged table
            for i in range(CRC_ENTRIES):
                want = sector_crc(data[i*512:(i+1)*512], start+i) if i < count and start+i != 2 else 0
                if struct.unpack_from('<I', candidate, i*4)[0] != want:
                    raise ValueError(f'checksum table sector {index}: ambiguous home data')
            write_sector(f, base+home+index, candidate)
            repaired += 1
            continue
        for i in range(CRC_ENTRIES):
            sector = start+i
            want = struct.unpack_from('<I', table, i*4)[0]
            if i >= count or sector == 2:
                if want:
                    raise ValueError('invalid reserved checksum entry')
                continue
            if sector_crc(data[i*512:(i+1)*512], sector) == want:
                continue
            if action != 'repair':
                raise ValueError(f'filesystem sector {sector} checksum mismatch')
            ref, refbase = reference
            candidate = read_sector(ref, refbase+sector)
            if sector_crc(candidate, sector) != want:
                raise ValueError(f'filesystem sector {sector}: reference does not match expected checksum')
            write_sector(f, base+sector, candidate)
            repaired += 1
    return repaired


def seal(sb, version=VERSION, flags=0):
    sb = bytearray(sb)
    if len(sb) != 512:
        raise ValueError('invalid primary superblock sector length')
    struct.pack_into('<H', sb, 56, MAGIC)
    struct.pack_into('<III', sb, 496, TAG, version, flags)
    struct.pack_into('<I', sb, 508, zlib.crc32(sb[:508]))
    return sb


def supported_features(sb):
    compat, incompat, ro = struct.unpack_from('<III', sb, 92)
    return not compat and not incompat & ~2 and not ro & ~3


def validate(sb, limit):
    if (len(sb) != 512 or struct.unpack_from('<H', sb, 56)[0] != MAGIC or
            struct.unpack_from('<III', sb, 496) not in ((TAG, VERSION, 0), (TAG, METADATA_VERSION, 0), (TAG, METADATA_VERSION, BACKUP), (TAG, METADATA_VERSION, BACKUP|BLOCKCRC)) or
            struct.unpack_from('<I', sb, 508)[0] != zlib.crc32(sb[:508])):
        raise ValueError('invalid RockFS primary signature, version, flags or checksum')
    if (sb[58:60] != b'\x01\x00' or struct.unpack_from('<II', sb, 72) != (0, 1)
            or not supported_features(sb)):
        raise ValueError('invalid RockFS clean state or journal geometry')
    home_sectors(sb, limit)


def has_backup(sb):
    return bool(struct.unpack_from('<I', sb, 504)[0] & BACKUP)


def has_blockcrc(sb):
    return bool(struct.unpack_from('<I', sb, 504)[0] & BLOCKCRC)


def verify_backup(f, base, limit, sb):
    if has_backup(sb) and read_sector(f, base+limit+RESERVED-1) != sb:
        raise ValueError('RockFS redundant primary mismatch; use repair-header on an offline copy')


def read_image(image):
    if not image.is_file() or image.is_symlink():
        raise ValueError('requires a regular offline image file')
    part = partition(image)
    if part is None:
        raise ValueError('requires a Project9 boot disk image')
    offset, size = part
    with image.open('rb') as f:
        sb = read_sector(f, offset // 512 + 2)
        log = state(f, offset, size)
        f.seek(440)
        if f.read(4) != struct.pack('<I', zlib.crc32(sb[104:120])):
            raise ValueError('root UUID does not match boot disk tag')
        if not log or log[1]:
            raise ValueError('requires an idle native undo journal; boot to recover pending records')
        if sb[56:58] == b"\x52\x39":
            validate(sb, log[0])
            verify_backup(f, offset//512, log[0], sb)
    return offset, sb, log[0]


def inspect(image):
    _, sb, limit = read_image(image)
    validate(sb, limit)
    return {'version': struct.unpack_from('<I', sb, 500)[0], 'block_size': 1024 << struct.unpack_from('<I', sb, 24)[0],
            'blocks': struct.unpack_from('<I', sb, 4)[0], 'journal_sectors': RESERVED,
            'redundant_primary': 'enabled' if has_backup(sb) else 'not present',
            'sector_checksums': 'enabled' if has_blockcrc(sb) else 'not present',
            'primary_crc32': f'{struct.unpack_from("<I", sb, 508)[0]:08x}'}


def create(source, output, e2fsck='e2fsck', version=METADATA_VERSION, block_checksums=False):
    if version not in (VERSION, METADATA_VERSION) or (block_checksums and version != METADATA_VERSION):
        raise ValueError('unsupported RockFS version')
    if output.exists() or output.is_symlink():
        raise ValueError('output already exists; refusing overwrite')
    with tempfile.TemporaryDirectory(prefix='.rockfs-', dir=output.parent) as directory:
        copy = Path(directory) / 'disk.img'
        root = Path(directory) / 'root.img'
        fd = os.open(source, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with os.fdopen(fd, 'rb') as f, copy.open('xb') as target:
            if not stat.S_ISREG(os.fstat(f.fileno()).st_mode):
                raise ValueError('source must be an offline regular image file')
            fcntl.lockf(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
            shutil.copyfileobj(f, target, 1024 * 1024)
        offset, sb, limit = read_image(copy)
        if (sb[56:60] != b'\x53\xef\x01\x00' or
                struct.unpack_from('<II', sb, 72) != (0, 1) or any(sb[496:512]) or
                not geometry(sb, limit) or not supported_features(sb)):
            raise ValueError('requires clean revision-1 ext2 with unused RockFS extension fields')
        extract(copy, root)
        subprocess.run([e2fsck, '-fn', root], check=True)
        with copy.open('r+b') as f:
            if version == METADATA_VERSION:
                scan(f, offset, sb, 'seal')
            flags = BACKUP if version == METADATA_VERSION else 0
            if block_checksums:
                # only grow a terminal partition in the private regular image
                home = limit
                limit += crc_sectors(home)
                count = limit+RESERVED
                base = offset//512
                if base+count >= 2**32 or copy.stat().st_size != offset+(home+RESERVED)*512:
                    raise ValueError('checksum format requires a terminal partition within the MBR range')
                f.truncate(offset+count*512)
                f.seek(458)
                f.write(struct.pack('<I', count))
                flags |= BLOCKCRC
                sector_scan(f, base, home, 'seal')
                write_sector(f, base+limit, header(limit))
            primary = seal(sb, version, flags)
            if flags:
                write_sector(f, offset//512+limit+RESERVED-1, primary)
            write_sector(f, offset//512+2, primary)
            flush(f)
        inspect(copy)
        if version == METADATA_VERSION:
            with copy.open('rb') as f:
                scan(f, offset, sb)
                if block_checksums:
                    sector_scan(f, offset//512, home)
        os.link(copy, output)
    directory = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(directory)
    finally:
        os.close(directory)


def offline_copy(source, output):
    fd = os.open(source, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, 'rb') as f, output.open('xb') as target:
        if not stat.S_ISREG(os.fstat(f.fileno()).st_mode):
            raise ValueError('source must be an offline regular image file')
        fcntl.lockf(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
        shutil.copyfileobj(f, target, 1024*1024)


def check(image, e2fsck='e2fsck'):
    """Check all enabled CRCs, then ext2 structure on a neutralized scratch partition."""
    with tempfile.TemporaryDirectory(prefix='.rfscheck-', dir=image.parent) as tmp:
        copy = Path(tmp) / 'disk.img'
        root = Path(tmp) / 'root.img'
        offline_copy(image, copy)
        offset, sb, limit = read_image(copy)
        validate(sb, limit)
        home = home_sectors(sb, limit)
        if has_blockcrc(sb):
            with copy.open('rb') as f:
                sector_scan(f, offset//512, home)
        extract(copy, root)
        with root.open('r+b') as f:
            if struct.unpack_from('<I', sb, 500)[0] == METADATA_VERSION:
                scan(f, 0, sb, 'strip')
            plain = bytearray(sb)
            struct.pack_into('<H', plain, 56, 0xef53)
            plain[496:512] = bytes(16)
            write_sector(f, 2, plain)
            f.truncate(home*512)
        subprocess.run([e2fsck, '-fn', root], check=True)


def recover(source, output, e2fsck='e2fsck'):
    """Replay a validated native journal on a private copy, never the source."""
    if os.path.lexists(output):
        raise ValueError('output already exists; refusing overwrite')
    with tempfile.TemporaryDirectory(prefix='.rfsrecover-', dir=output.parent) as tmp:
        copy = Path(tmp) / 'disk.img'
        offline_copy(source, copy)
        bounds = partition(copy)
        if bounds is None:
            raise ValueError('requires a Project9 boot disk image')
        offset, size = bounds
        base = offset//512
        with copy.open('r+b') as f:
            log = state(f, offset, size)
            if not log:
                raise ValueError('missing RockFS journal')
            limit, count = log
            saved, seen = [], set()
            for i in range(count):
                raw = read_sector(f, base+limit+1+2*i, 2)
                desc, data = raw[:512], raw[512:]
                magic, index, target, crc = struct.unpack_from('<IIII', desc)
                if (magic != RECORD or index != i or target >= limit or target in seen or
                        crc != zlib.crc32(data) or zlib.crc32(desc[:508]) != struct.unpack_from('<I', desc, 508)[0]):
                    raise ValueError('invalid RockFS undo record')
                if i == 0:
                    if target != 2:
                        raise ValueError('first undo record is not the primary superblock')
                    validate(data, limit)
                    f.seek(440)
                    if f.read(4) != struct.pack('<I', zlib.crc32(data[104:120])):
                        raise ValueError('journal root UUID does not match boot tag')
                saved.append((target, data))
                seen.add(target)
            for target, data in reversed(saved):
                write_sector(f, base+target, data)
            flush(f)
            if count:
                if has_backup(saved[0][1]):
                    write_sector(f, base+limit+RESERVED-1, saved[0][1])
                    flush(f)
                write_sector(f, base+limit, header(limit))
                flush(f)
        check(copy, e2fsck)
        os.link(copy, output)
    fd = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def repair_header(source, output, e2fsck='e2fsck'):
    """Restore one damaged primary copy only if the other validates.

    A pending transaction must use recover instead. Two valid but unequal
    headers are ambiguous; neither is chosen. All other metadata must pass
    the normal consistency check before the recovered copy is published.
    """
    if os.path.lexists(output):
        raise ValueError('output already exists; refusing overwrite')
    with tempfile.TemporaryDirectory(prefix='.rfsheader-', dir=output.parent) as tmp:
        copy = Path(tmp) / 'disk.img'
        offline_copy(source, copy)
        bounds = partition(copy)
        if bounds is None:
            raise ValueError('requires a Project9 boot disk image')
        offset, size = bounds
        base = offset//512
        with copy.open('r+b') as f:
            log = state(f, offset, size)
            if not log or log[1]:
                raise ValueError('header repair requires an idle valid journal')
            limit = log[0]
            tail = base+limit+RESERVED-1
            f.seek(440)
            tag = f.read(4)
            primary, backup = read_sector(f, base+2), read_sector(f, tail)

            def candidate(sb):
                try:
                    validate(sb, limit)
                except ValueError:
                    return False
                return has_backup(sb) and tag == struct.pack('<I', zlib.crc32(sb[104:120]))

            p, b = candidate(primary), candidate(backup)
            if p == b:
                raise ValueError('expected exactly one valid redundant primary copy')
            # an intact non-backup format is not a damaged backup-enabled header
            if not p:
                if primary[56:60] == b"\x53\xef\x01\x00" and primary[496:500] != b"RFS1":
                    raise ValueError('primary identifies an ext2 filesystem')
                try:
                    validate(primary, limit)
                except ValueError:
                    pass
                else:
                    raise ValueError('primary is valid but does not match redundant format or identity')
            write_sector(f, tail if p else base+2, primary if p else backup)
            flush(f)
        check(copy, e2fsck)
        os.link(copy, output)
    fd = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def repair_blocks(source, reference, output, e2fsck='e2fsck'):
    """Restore only sectors whose trusted on-disk CRC matches a verified same-volume copy."""
    if os.path.lexists(output):
        raise ValueError('output already exists; refusing overwrite')
    with tempfile.TemporaryDirectory(prefix='.rfsblocks-', dir=output.parent) as tmp:
        copy = Path(tmp) / 'disk.img'
        ref = Path(tmp) / 'reference.img'
        offline_copy(source, copy)
        offline_copy(reference, ref)
        offset, sb, limit = read_image(copy)
        roffset, rsb, rlimit = read_image(ref)
        if (not has_blockcrc(sb) or not has_blockcrc(rsb) or sb[104:120] != rsb[104:120] or
                home_sectors(sb, limit) != home_sectors(rsb, rlimit) or sb[20:44] != rsb[20:44]):
            raise ValueError('requires a matching checksummed RockFS reference volume')
        check(ref, e2fsck)
        with copy.open('r+b') as f, ref.open('rb') as r:
            repaired = sector_scan(f, offset//512, home_sectors(sb, limit), 'repair', (r, roffset//512))
            flush(f)
        check(copy, e2fsck)
        os.link(copy, output)
    fd = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)
    return repaired


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    new = sub.add_parser('create', help='create a separate experimental RockFS boot image')
    new.add_argument('source', type=Path)
    new.add_argument('output', type=Path)
    new.add_argument('--e2fsck', default='e2fsck')
    new.add_argument('--version', type=int, choices=(1, 2), default=2)
    new.add_argument('--block-checksums', action='store_true', help='enable full sector CRC table (grows partition)')
    info = sub.add_parser('info', help='validate the primary header and idle journal (not full fsck)')
    info.add_argument('image', type=Path)
    verify = sub.add_parser('check', help='check metadata and filesystem structure on a scratch copy')
    verify.add_argument('image', type=Path)
    verify.add_argument('--e2fsck', default='e2fsck')
    restore = sub.add_parser('recover', help='replay journal into a new validated image')
    restore.add_argument('source', type=Path)
    restore.add_argument('output', type=Path)
    restore.add_argument('--e2fsck', default='e2fsck')
    repair = sub.add_parser('repair-header', help='restore one corrupt redundant header into a new validated image')
    repair.add_argument('source', type=Path)
    repair.add_argument('output', type=Path)
    repair.add_argument('--e2fsck', default='e2fsck')
    blocks = sub.add_parser('repair-blocks', help='restore bad sectors from a verified same-volume reference')
    blocks.add_argument('source', type=Path)
    blocks.add_argument('reference', type=Path)
    blocks.add_argument('output', type=Path)
    blocks.add_argument('--e2fsck', default='e2fsck')
    args = parser.parse_args()
    try:
        if args.command == 'create':
            create(args.source, args.output, args.e2fsck, args.version, args.block_checksums)
            print(f'RockFS v{args.version} experimental image created:', args.output)
        elif args.command == 'check':
            check(args.image, args.e2fsck)
            print('RockFS offline consistency check passed')
        elif args.command == 'recover':
            recover(args.source, args.output, args.e2fsck)
            print('RockFS recovery copy validated:', args.output)
        elif args.command == 'repair-blocks':
            n = repair_blocks(args.source, args.reference, args.output, args.e2fsck)
            print(f'RockFS restored {n} sectors:', args.output)
        elif args.command == 'repair-header':
            repair_header(args.source, args.output, args.e2fsck)
            print('RockFS repaired header copy validated:', args.output)
        else:
            for key, value in inspect(args.image).items():
                print(f'{key}: {value}')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'rockfs: {error}\n')


if __name__ == '__main__':
    main()
