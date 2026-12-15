#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import sys, struct
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from mkinstall import images, BOOT, ROOT
boot=bytearray(BOOT);boot[510:512]=b'\x55\xaa';boot[512:520]=b'kernel!!'
root=bytearray(ROOT);struct.pack_into('<I',root,8192+1372,0x11954);struct.pack_into('<I',root,8192+1324,2)
media, installed=images(boot,root)
assert len(media)==64*1048576 and len(installed)==48*1048576
assert media[440:444]==b'P9RD' and not any(installed[440:446])
assert media[BOOT:]==installed and installed[BOOT:]==root
assert installed[512:BOOT]==boot[512:]
assert struct.unpack_from('<II',installed,454)==(32768,65536)
try: images(media,root)
except ValueError: pass
else: raise AssertionError('recursive installer accepted')
root2=bytearray(ROOT);struct.pack_into('<I',root2,65536+1372,0x19540119)
assert images(boot,root2)[1][BOOT:]==root2
# makefs can place the ffs2 primary at the traditional ffs1 offset
struct.pack_into('<Q',root2,65536+1000,65536)
assert images(boot,root2)[1][BOOT:]==root2
root2=bytearray(ROOT)
struct.pack_into('<I',root2,8192+1372,0x19540119)
struct.pack_into('<Q',root2,8192+1000,8192)
assert images(boot,root2)[1][BOOT:]==root2
# a backup or unrelated magic at the alternate offset is not a primary
for location in (0,65536):
    struct.pack_into('<Q',root2,8192+1000,location)
    try: images(boot,root2)
    except ValueError: pass
    else: raise AssertionError('invalid alternate ffs2 primary accepted')
print('installer image: ffs1, standard and alternate ffs2, marker, MBR, root placement and rejection PASS')
