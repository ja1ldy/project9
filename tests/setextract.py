#!/usr/bin/env python3
import io
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile

extract = str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as temp:
    root = Path(temp) / 'root'
    root.mkdir()
    archive = Path(temp) / 'test.tgz'
    payload = bytes(range(251)) * 80
    def pack(members):
        with tarfile.open(archive, 'w:gz', format=tarfile.USTAR_FORMAT) as t:
            for name, kind, data, mode in members:
                h = tarfile.TarInfo(name)
                h.type = kind
                h.mode = mode
                if kind == tarfile.REGTYPE:
                    h.size = len(data)
                    t.addfile(h, io.BytesIO(data))
                else:
                    if kind == tarfile.SYMTYPE:
                        h.linkname = data
                    t.addfile(h)
    def run(ok):
        r = subprocess.run([extract, str(archive), str(root)], capture_output=True)
        assert (r.returncode == 0) == ok, r.stderr
    pack([('bin',tarfile.DIRTYPE,b'',0o755), ('bin/file',tarfile.REGTYPE,payload,0o755), ('bin/readonly',tarfile.REGTYPE,b'readonly',0o444), ('bin/link',tarfile.SYMTYPE,'file',0o777), ('tmp',tarfile.DIRTYPE,b'',0o1777)])
    run(True)
    assert (root/'bin/file').read_bytes() == payload
    assert (root/'bin/file').stat().st_mode & 0o777 == 0o755
    assert (root/'bin/readonly').read_bytes() == b'readonly'
    assert (root/'bin/readonly').stat().st_mode & 0o777 == 0o444
    assert os.readlink(root/'bin/link') == 'file'
    assert (root/'tmp').stat().st_mode & 0o7777 == 0o1777
    run(False)
    pack([('../escape',tarfile.REGTYPE,b'bad',0o644)])
    run(False)
    assert not (Path(temp)/'escape').exists()
    pack([('badlink',tarfile.SYMTYPE,'../escape',0o777)])
    run(False)
    pack([('bin/link/child',tarfile.REGTYPE,b'bad',0o644)])
    run(False)
    pack([('crc',tarfile.REGTYPE,b'test',0o644)])
    b=bytearray(archive.read_bytes());b[-8]^=1;archive.write_bytes(b)
    run(False)
print('setextract: gzip crc ustar data modes symlinks traversal and overwrite rejection PASS')
