# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
"""Host codec for Project9's private native ext2 undo-log partition tail."""
import os
import struct
import zlib

SECTOR = 512
RESERVED = 8192
MAX_PART = 0xffffffff
MAX_RECORDS = (RESERVED - 1) // 2
MAGIC = 0x314A3950
RECORD = 0x31523950


def crc(data):
    return zlib.crc32(data)


def header(limit, count=0):
    data = bytearray(SECTOR)
    struct.pack_into('<III', data, 0, MAGIC, limit, count)
    struct.pack_into('<I', data, 508, crc(data[:508]))
    return data


def record(index, target, before):
    if len(before) != SECTOR:
        raise ValueError("undo record must contain exactly one sector")
    desc = bytearray(SECTOR)
    struct.pack_into('<IIII', desc, 0, RECORD, index, target, crc(before))
    struct.pack_into('<I', desc, 508, crc(desc[:508]))
    return bytes(desc) + before


def read_sector(f, sector, count=1):
    f.seek(sector * SECTOR)
    data = f.read(count * SECTOR)
    if len(data) != count * SECTOR:
        raise ValueError('truncated undo journal')
    return data


def write_sector(f, sector, data):
    f.seek(sector * SECTOR)
    if f.write(data) != len(data):
        raise OSError('short undo journal write')


def flush(f):
    f.flush()
    os.fsync(f.fileno())


def geometry(sb, limit):
    blocks, = struct.unpack_from('<I', sb, 4)
    log, = struct.unpack_from('<I', sb, 24)
    return log <= 2 and limit % (2 << log) == 0 and blocks == limit // (2 << log)


def clean_super(sb, limit):
    return (sb[56:60] == b'\x53\xef\x01\x00' and not any(sb[72:76])
            and geometry(sb, limit))


def state(f, offset=0, size=None):
    if size is None:
        f.seek(0, os.SEEK_END)
        size = f.tell() - offset
    capacity, rest = divmod(size, SECTOR)
    base = offset // SECTOR
    if offset % SECTOR:
        raise ValueError("unaligned journal partition")
    if rest or not RESERVED < capacity <= MAX_PART:
        return None
    limit = capacity - RESERVED
    data = read_sector(f, base + limit)
    magic, recorded_limit, count = struct.unpack_from('<III', data)
    if magic != MAGIC:
        if geometry(read_sector(f, base + 2), limit):
            raise ValueError('reserved journal header missing; do not mount or repair blindly')
        return None
    if (recorded_limit != limit or count > MAX_RECORDS or
            crc(data[:508]) != struct.unpack_from('<I', data, 508)[0]):
        raise ValueError('invalid undo journal header')
    return limit, count


def provision(path):
    """Append an initialized log to a newly created clean, exact-size ext2 image."""
    with path.open('r+b') as f:
        f.seek(0, os.SEEK_END)
        limit, rest = divmod(f.tell(), SECTOR)
        if rest or not 4 <= limit <= MAX_PART - RESERVED or not clean_super(read_sector(f, 2), limit):
            raise ValueError('journal requires a clean exact-size ext2 image within the 32-bit sector range')
        f.truncate((limit + RESERVED) * SECTOR)
        write_sector(f, limit, header(limit))
        flush(f)


def reject_rockfs(f):
    f.seek(1024)
    sb = f.read(SECTOR)
    if sb[56:58] == b"\x52\x39" or sb[496:500] == b"RFS1":
        raise ValueError("RockFS requires its own offline tools; do not use ext2 repair")


def require_idle(path):
    with path.open('rb') as f:
        reject_rockfs(f)
        info = state(f)
        if info and info[1]:
            raise ValueError('native undo journal pending; boot Project9 or use --recover-to on an offline copy')
        if info and not geometry(read_sector(f, 2), info[0]):
            raise ValueError("native undo journal does not match ext2 geometry")
        return info is not None


def replay(path):
    """Replay only on a private, offline copy; validate every record before writes."""
    with path.open('r+b') as f:
        reject_rockfs(f)
        info = state(f)
        if not info or not info[1]:
            return False
        limit, count = info
        saved = []
        seen = set()
        for i in range(count):
            raw = read_sector(f, limit + 1 + 2*i, 2)
            desc, data = raw[:SECTOR], raw[SECTOR:]
            magic, index, target, checksum = struct.unpack_from('<IIII', desc)
            if (magic != RECORD or index != i or target >= limit or target in seen or
                    checksum != crc(data) or crc(desc[:508]) != struct.unpack_from('<I', desc, 508)[0] or
                    (i == 0 and (target != 2 or not clean_super(data, limit)))):
                raise ValueError('invalid undo journal record; refusing automatic recovery')
            saved.append((target, data))
            seen.add(target)
        for target, data in reversed(saved):
            write_sector(f, target, data)
        flush(f)
        write_sector(f, limit, header(limit))
        flush(f)
        return True
