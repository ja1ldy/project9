#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import re
import sys
from pathlib import Path

def counts(path):
    match = re.fullmatch(r'ufs1 audit: (\d+) free blocks, (\d+) free fragments, (\d+) free inodes PASS\s*', Path(path).read_text())
    if not match:
        raise ValueError('invalid audit output')
    return tuple(map(int, match.groups()))

before, after = map(counts, sys.argv[1:])
# retained demo directory and hello.txt take one fragment each; empty file no data
assert tuple(a-b for a,b in zip(before, after)) == (0, 2, 3), (before, after)
print('persistent allocation deltas PASS (2 fragments, 3 inodes)')
