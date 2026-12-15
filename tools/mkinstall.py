#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
"""Create BIOS installer media with a RAM-resident FFS installation environment."""
import argparse
from pathlib import Path
import struct

BOOT = 16 * 1024 * 1024
ROOT = 32 * 1024 * 1024
MARK = b'P9RD'

def images(boot, root):
    if len(boot) != BOOT or boot[510:512] != b'\x55\xaa' or any(boot[440:510]):
        raise ValueError('expected unpartitioned Project9 BIOS boot image')
    if len(root) != ROOT:
        raise ValueError('expected a 32 MiB FFS image')
    # match the kernel probe including the alternate makefs primary location
    def ffs2_at(off):
        magic = struct.unpack_from('<I', root, off+1372)[0]
        location = struct.unpack_from('<Q', root, off+1000)[0]
        return magic == 0x19540119 and (location == off or (off == 65536 and location == 0))
    ffs2 = ffs2_at(65536) or ffs2_at(8192)
    ffs1 = struct.unpack_from('<I', root, 8192+1372)[0] == 0x11954 and struct.unpack_from('<I', root, 8192+1324)[0] == 2
    if not (ffs1 or ffs2):
        raise ValueError('expected a little-endian FFS1 or FFS2 image')
    mbr = bytearray(boot[:512])
    mbr[446:462] = struct.pack('<B3sB3sII', 0x80, b'\xfe\xff\xff', 0xa5, b'\xfe\xff\xff', BOOT//512, ROOT//512)
    installed = bytes(mbr) + boot[512:] + root
    medium = bytearray(boot)
    medium[440:444] = MARK
    # Hide the installer payload from ordinary root discovery. BIOS reads it directly.
    return bytes(medium) + installed, installed

def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('boot', 'root', 'output'):
        p.add_argument(name, type=Path)
    p.add_argument('--payload', '--installed', dest='installed', type=Path, help='optional reference ram payload image')
    a = p.parse_args()
    try:
        media, installed = images(a.boot.read_bytes(), a.root.read_bytes())
        with a.output.open('xb') as f:
            f.write(media)
        if a.installed:
            with a.installed.open('xb') as f:
                f.write(installed)
    except (OSError, ValueError) as exc:
        p.error(str(exc))
    print(f'{a.output}: {len(media)//1048576} MiB BIOS installer; {len(installed)//1048576} MiB RAM payload')

if __name__ == '__main__':
    main()
