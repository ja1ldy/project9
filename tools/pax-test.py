# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile

from release import manifest, package, verify_boot

stage = Path(sys.argv[1])
pax = str(Path(sys.argv[2]).resolve())
verify_boot(stage / "xv6.img")
with tempfile.TemporaryDirectory(prefix="p9-pax-") as temp:
    work = Path(temp)
    archives = {}
    for name, prefix in (("base", "rootfs"), ("sdk", "sdk")):
        tree = stage / prefix
        entries = manifest(tree, Path("tools/sets") / (name + ".list"))
        if name == "sdk":
            entries = {p: k for p, k in entries.items()
                       if p != "include/.ready" and not p.endswith(".d")}
        archives[name] = work / (name + ".tar.gz")
        package(tree, entries, archives[name], name == "base", 0)

    def extract(archive, root, destination="/mnt"):
        return subprocess.run([pax, "-rzf", str(archive), "-C", destination],
                              env=dict(os.environ, P9_TEST_MOUNT=str(root)),
                              capture_output=True)

    root = work / "target"
    (root / "etc").mkdir(parents=True)
    (root / "etc/shadow").write_bytes(b"preserved")
    for name, target, dest in (("base", root, "/mnt"),
                               ("sdk", root / "usr", "/mnt/usr")):
        result = extract(archives[name], root, dest)
        assert result.returncode == 0, result.stderr
        with tarfile.open(archives[name]) as archive:
            members = archive.getmembers()
            for member in members:
                path = target / member.name
                if member.isfile():
                    assert path.read_bytes() == archive.extractfile(member).read(), member.name
                elif member.issym():
                    assert path.is_symlink() and os.readlink(path) == member.linkname, member.name
                elif member.isdir():
                    assert path.is_dir() and not path.is_symlink(), member.name
                else:
                    raise AssertionError(member)
            print(f"pax {name}: {len(members)} entries verified with short writes")
    assert (root / "etc/shadow").read_bytes() == b"preserved"

    bad = work / "bad.tar.gz"
    data = bytearray(archives["base"].read_bytes())
    data[-8] ^= 1
    bad.write_bytes(data)
    root = work / "bad-crc"
    root.mkdir()
    result = extract(bad, root)
    assert result.returncode == 1 and b"invalid gzip trailer" in result.stderr, result.stderr

    with tarfile.open(bad, "w:gz", format=tarfile.USTAR_FORMAT) as archive:
        entry = tarfile.TarInfo("./bin")
        entry.type, entry.mode = tarfile.DIRTYPE, 0o755
        archive.addfile(entry)
        entry = tarfile.TarInfo("./bin/oops")
        entry.type, entry.mode, entry.linkname = tarfile.SYMTYPE, 0o777, "/etc/shadow"
        archive.addfile(entry)
    root = work / "bad-link"
    root.mkdir()
    result = extract(bad, root)
    assert result.returncode == 1 and b"unsupported symbolic link" in result.stderr, result.stderr
    print("pax gzip checksum and unauthorized symbolic link rejection passed")
