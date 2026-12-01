# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
"""RockFS v2 primary metadata codec for offline images."""
import struct
import zlib


def u32(data, off):
    return struct.unpack_from('<I', data, off)[0]


def u16(data, off):
    return struct.unpack_from('<H', data, off)[0]


def checksum(data, index):
    return zlib.crc32(data) ^ index


def read_at(f, offset, size):
    f.seek(offset)
    data = f.read(size)
    if len(data) != size:
        raise ValueError('truncated RockFS metadata')
    return data


def write_at(f, offset, data):
    f.seek(offset)
    if f.write(data) != len(data):
        raise OSError('short metadata write')


def powerof(n, base):
    while n > 1 and n % base == 0:
        n //= base
    return n == 1


def scan(f, offset, sb, action='check'):
    """Verify, add or strip v2 checksums on a private offline copy.

    Geometry is checked before following metadata references. Conversion is
    allowed only after a separate ext2 consistency check has succeeded.
    """
    if action not in ('check', 'seal', 'strip'):
        raise ValueError('invalid metadata action')
    log = u32(sb, 24)
    if log > 2:
        raise ValueError('invalid block size')
    block = 1024 << log
    inodes, blocks, _, freeb, freei, first = struct.unpack_from('<6I', sb)
    bpg, fragpg, ipg = struct.unpack_from('<3I', sb, 32)
    ibytes = u16(sb, 88)
    if (first != int(block == 1024) or blocks <= first or u32(sb, 28) != log or
            not 8 <= bpg <= block*8 or fragpg != bpg or not 1 <= ipg <= block*8 or
            not 128 <= ibytes <= block or ibytes & (ibytes-1) or
            not 11 <= u32(sb, 84) <= inodes or freeb > blocks or freei > inodes):
        raise ValueError('invalid RockFS geometry')
    groups = (blocks-first+bpg-1)//bpg
    if not 1 <= groups <= 32768 or inodes != groups*ipg:
        raise ValueError('invalid RockFS group count')
    tableblocks = (ipg*ibytes+block-1)//block
    descblocks = (groups*32+block-1)//block
    if descblocks >= blocks-first-1:
        raise ValueError('invalid RockFS descriptor table')
    totals = [0, 0]
    for group in range(groups):
        loc = offset+(first+1)*block+group*32
        desc = bytearray(read_at(f, loc, 32))
        if action != 'seal' and u32(desc, 28) != checksum(desc[:28], group):
            raise ValueError(f'group {group}: descriptor checksum mismatch')
        if action == 'seal' and any(desc[20:32]):
            raise ValueError(f'group {group}: reserved descriptor fields in use')
        bmap, imap, table = struct.unpack_from('<3I', desc)
        base = first+group*bpg
        end = min(base+bpg, blocks)
        start = base
        if not u32(sb, 100)&1 or group < 2 or any(powerof(group, n) for n in (3, 5, 7)):
            start += 1+descblocks
        if not start <= bmap < imap < table < end or tableblocks > end-table:
            raise ValueError(f'group {group}: invalid metadata locations')
        maps = [read_at(f, offset+n*block, block) for n in (bmap, imap)]
        for i, bitmap in enumerate(maps):
            crc = checksum(bitmap, group)
            if action != 'seal' and u32(desc, 20+4*i) != crc:
                raise ValueError(f'group {group}: allocation bitmap checksum mismatch')
            count = end-base if i == 0 else ipg
            bits = int.from_bytes(bitmap, 'little')
            free = count-bin(bits & ((1 << count)-1)).count('1')
            if free != u16(desc, 12+2*i):
                raise ValueError(f'group {group}: allocation count mismatch')
            totals[i] += free
            if i == 0 and bits & ((1 << (table+tableblocks-base))-1) != (1 << (table+tableblocks-base))-1:
                raise ValueError(f'group {group}: unallocated metadata block')
            if i == 1:
                reserved = min(ipg, max(0, u32(sb, 84)-1-group*ipg))
                if bits & ((1 << reserved)-1) != (1 << reserved)-1:
                    raise ValueError('unallocated reserved inode')
            if action == 'seal':
                struct.pack_into('<I', desc, 20+4*i, crc)
        for index in range(ipg):
            if not maps[1][index//8] & (1 << (index%8)):
                continue
            inum = group*ipg+index+1
            pos = offset+table*block+index*ibytes
            raw = bytearray(read_at(f, pos, 128))
            crc = checksum(raw[:124], inum)
            if action != 'seal' and u32(raw, 124) != crc:
                raise ValueError(f'inode {inum}: checksum mismatch')
            if action == 'seal' and u32(raw, 124):
                raise ValueError(f'inode {inum}: reserved checksum field in use')
            if action != 'check':
                struct.pack_into('<I', raw, 124, crc if action == 'seal' else 0)
                write_at(f, pos, raw)
        if action != 'check':
            if action == 'seal':
                struct.pack_into('<I', desc, 28, checksum(desc[:28], group))
            else:
                desc[20:32] = bytes(12)
            write_at(f, loc, desc)
    if totals != [freeb, freei]:
        raise ValueError('RockFS aggregate allocation count mismatch')
    return groups
