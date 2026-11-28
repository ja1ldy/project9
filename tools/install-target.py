# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import argparse
import os
from pathlib import Path

parser = argparse.ArgumentParser(description="Create a blank disposable Project9 installer disk")
parser.add_argument("file", type=Path)
parser.add_argument("--mib", type=int, default=40)
args = parser.parse_args()
if not 16 <= args.mib <= 2097151:
    parser.error("size must fit the 32 bit sector address range and be at least 16 MiB")
fd = os.open(args.file, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
with os.fdopen(fd, "wb") as disk:
    disk.truncate(args.mib * 1024 * 1024)
