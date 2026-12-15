#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import sys, struct
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from mkinstall import images, BOOT, ROOT
boot=bytearray(BOOT);boot[510:512]=b'\x55\xaa';boot[512:520]=b'kernel!!'
root=bytearray(ROOT);struct.pack_into('<I',root,8192+1372,0x11954);struct.pack_into('<I',root,8192+1324,2)
media, installed=images(boot,root)
assert len(media)==40*1048576 and len(installed)==24*1048576
assert media[440:444]==b'P9RD' and not any(installed[440:446])
assert media[BOOT:]==installed and installed[BOOT:]==root
assert installed[512:BOOT]==boot[512:]
assert struct.unpack_from('<II',installed,454)==(32768,16384)
try: images(media,root)
except ValueError: pass
else: raise AssertionError('recursive installer accepted')
print('installer image: marker, boot payload, MBR, root placement and rejection PASS')
