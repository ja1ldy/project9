#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
"""Create BIOS installer media with a RAM-resident, installable UFS1 base."""
import argparse
from pathlib import Path
import struct

BOOT = 16 * 1024 * 1024
ROOT = 8 * 1024 * 1024
MARK = b'P9RD'

def images(boot, root):
    if len(boot) != BOOT or boot[510:512] != b'\x55\xaa' or any(boot[440:510]):
        raise ValueError('expected unpartitioned Project9 BIOS boot image')
    if len(root) != ROOT or struct.unpack_from('<I', root, 8192+1372)[0] != 0x11954:
        raise ValueError('expected an 8 MiB little-endian UFS1 image')
    if struct.unpack_from('<I', root, 8192+1324)[0] != 2:
        raise ValueError('expected 4.4BSD inode format')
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
    p.add_argument('--installed', type=Path, help='optional reference installed disk image')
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
