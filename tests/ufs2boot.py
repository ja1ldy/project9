#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import subprocess
import sys

result = subprocess.run([sys.executable, 'tests/smoke.py', sys.argv[1]],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
sys.stdout.buffer.write(result.stdout)
if result.returncode:
    sys.exit(result.returncode)
if b'root file system type: ufs2' not in result.stdout:
    sys.exit('ufs2 root marker missing')
print('ufs2 root boot PASS')
