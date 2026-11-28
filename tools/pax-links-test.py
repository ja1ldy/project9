import io
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile

from release import LINKS

pax = str(Path(sys.argv[1]).resolve())

with tempfile.TemporaryDirectory(prefix="p9-pax-links-") as tmp:
    work = Path(tmp)
    archive = work / "links.tar.gz"

    def extract(root, links, destination="/mnt", files=()):
        root.mkdir()
        (root / "usr").mkdir()
        with tarfile.open(archive, "w:gz", format=tarfile.USTAR_FORMAT) as tar:
            for name in ("bin", "usr/bin") if destination == "/mnt" else ("bin", "usr", "usr/bin"):
                entry = tarfile.TarInfo("./" + name)
                entry.type, entry.mode = tarfile.DIRTYPE, 0o755
                tar.addfile(entry)
            for name in files:
                entry = tarfile.TarInfo("./" + name)
                entry.mode, entry.size = 0o755, 4
                tar.addfile(entry, io.BytesIO(b"test"))
            for name, target in links.items():
                entry = tarfile.TarInfo("./" + name)
                entry.type, entry.mode, entry.linkname = tarfile.SYMTYPE, 0o777, target
                tar.addfile(entry)
        return subprocess.run([pax, "-rzf", str(archive), "-C", destination],
                              env=dict(os.environ, P9_TEST_MOUNT=str(root)),
                              capture_output=True)

    root = work / "valid"
    targets = sorted({str(Path(name).parent / target) for name, target in LINKS.items()})
    result = extract(root, LINKS, files=targets)
    assert result.returncode == 0, result.stderr
    for name, target in LINKS.items():
        assert (root / name).is_symlink(), name
        assert os.readlink(root / name) == target, name
        assert (root / name).read_bytes() == b"test", name
    print(f"pax: all {len(LINKS)} release symbolic links verified")

    for i, (name, target, dest) in enumerate((
        ("usr/bin/ex", "/etc/shadow", "/mnt"),
        ("usr/bin/vi", "../nvi", "/mnt"),
        ("usr/bin/view", "pksh", "/mnt"),
        ("usr/bin/oops", "nvi", "/mnt"),
        ("bin/ex", "nvi", "/mnt"),
        ("bin/sh", "nvi", "/mnt"),
        ("usr/bin/ex", "nvi", "/mnt/usr"),
    )):
        root = work / f"bad-{i}"
        result = extract(root, {name: target}, dest)
        assert result.returncode == 1 and b"unsupported symbolic link" in result.stderr, result.stderr
        assert not (root / ("usr" if dest == "/mnt/usr" else "") / name).is_symlink(), name
    print("pax: unauthorized symbolic links rejected")
