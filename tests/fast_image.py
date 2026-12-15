import gzip
from pathlib import Path
import subprocess
import sys
import tempfile

exe = str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp) / 'root.gz'
    pattern = bytes((i*17+3)&255 for i in range(256))
    data = pattern * 512
    good = gzip.compress(data, mtime=0)
    cases = [(good, len(data), True), (good[:-1], len(data), False),
             (good+b'x', len(data), False), (good+good, len(data), False),
             (good, len(data)-65536, False), (good, len(data)+65536, False),
             (good[:-8]+bytes(8), len(data), False),
             (gzip.compress(bytes(len(data))), len(data), False)]
    for content, size, ok in cases:
        p.write_bytes(content)
        assert (subprocess.run([exe, str(p), str(size)]).returncode == 0) == ok
print('fast image: chunking exact size crc truncation trailing data and consumer failure passed')
