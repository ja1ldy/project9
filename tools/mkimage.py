#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import pathlib
import sys
boot, kernel, _, out = map(pathlib.Path, sys.argv[1:])
b, k = boot.read_bytes(), kernel.read_bytes()
assert len(b) == 512 and b[-2:] == b'\x55\xaa', 'invalid bootstrap'
assert 0 < len(k) <= 1024*512, 'kernel exceeds BIOS transfer window'
with out.open('wb') as f:
    f.write(b)
    f.write(k)
    f.truncate(16*1024*1024)
