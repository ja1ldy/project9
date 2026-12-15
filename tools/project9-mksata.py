#!/usr/bin/env python3
"""Combine a Project9 BIOS boot image and UFS1 desktop image for a spare SATA disk."""
import argparse
from pathlib import Path
import struct

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('boot', type=Path)
p.add_argument('root', type=Path)
p.add_argument('output', type=Path)
a = p.parse_args()
boot = a.boot.read_bytes()
root = a.root.read_bytes()
if len(boot) != 16 * 1024 * 1024 or boot[510:512] != b'\x55\xaa':
    p.error('expected a 16 MiB Project9 BIOS boot image')
if any(boot[446:510]):
    p.error('boot image already contains an MBR partition table')
if len(root) < 16384 or len(root) % 512:
    p.error('root image must contain whole 512-byte sectors')
if struct.unpack_from('<I', root, 8192 + 1372)[0] != 0x11954 or struct.unpack_from('<I', root, 8192 + 1324)[0] != 2:
    p.error('expected little-endian UFS1 root image with 4.4BSD inode format')
start = len(boot) // 512
count = len(root) // 512
if start + count > 0xffffffff:
    p.error('image exceeds MBR LBA capacity')
mbr = bytearray(boot[:512])
# Active BSD-type partition; BIOS bootstrap loads kernel directly from LBA 1.
# Saturated CHS values; actual addressing uses LBA.
mbr[446:462] = struct.pack('<B3sB3sII', 0x80, b'\xfe\xff\xff', 0xa5, b'\xfe\xff\xff', start, count)
# Exclusive creation prevents accidentally overwriting an existing file or disk.
with a.output.open('xb') as f:
    f.write(mbr)
    f.write(boot[512:])
    f.write(root)
print(f'{a.output}: {len(boot)+len(root)} bytes; UFS1 at LBA {start}, {count} sectors')
