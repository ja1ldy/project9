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
# retained demo directory and hello take one fragment each and empty file has no data
assert 8*(before[0]-after[0])+before[1]-after[1] == 2 and before[2]-after[2] == 3, (before, after)
print('persistent allocation deltas PASS (2 fragments, 3 inodes)')
