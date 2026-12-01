#!/usr/bin/env python3
"""Verify compiler-generated userspace and kernel stack checks."""
import subprocess
import sys

objdump, user, shell, kernel = sys.argv[1:]
for path in (user, shell):
    output = subprocess.check_output([objdump, "-r", path], text=True)
    if "__stack_chk_guard" not in output or "__stack_chk_fail" not in output:
        raise SystemExit(f"missing compiler stack checks in {path}")
output = subprocess.check_output([objdump, "-dr", kernel], text=True)
if "%gs:" not in output or "__stack_chk_fail" not in output:
    raise SystemExit(f"missing kernel segment-based stack checks in {kernel}")
print("compiler-generated userspace and kernel stack checks verified")
