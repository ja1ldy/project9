# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import os
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

os.umask(0o022)
root = Path(__file__).resolve().parent.parent
stage = Path(sys.argv[1]).resolve()
verifier = (stage / 'pkgverify-host').resolve(strict=True)
planner = (stage / 'pkgplan-host').resolve(strict=True)
packages = [('tinyx', '1.0'), ('xbase', '1.0'), ('fvwm', '1.0'), ('xapplications', '1.1')]

with tempfile.TemporaryDirectory(prefix='p9-desktop-') as tmp:
    work = Path(tmp)
    key = work / 'test.pem'
    subprocess.run(['openssl', 'genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072',
                    '-out', str(key)], check=True, stderr=subprocess.DEVNULL)
    old = work / 'old'
    subprocess.run(['sh', str(root/'tools/mkhello-package.sh'), str(key), '1', str(old)], check=True)
    public = old / 'current.pub'
    snapshot = work / 'snapshot'
    command = [sys.executable, str(root/'tools/pkg-publish.py'), str(old), str(key), str(snapshot),
               '--trusted-key', str(public), '--verifier', str(verifier), '--planner', str(planner)]
    owned = {}
    for name, version in packages:
        archive = stage / 'packages' / f'{name}-{version}-i386.tar.gz'
        command += ['--add', name, version, str(archive)]
        with tarfile.open(archive) as tar:
            owned[name] = {m.name for m in tar if m.isfile() and m.name != '+MANIFEST'}
        assert all(p.startswith('usr/local/') for p in owned[name])
    assert sum(map(len, owned.values())) == len(set.union(*owned.values()))
    subprocess.run(command, check=True)
    guest = work / 'guest'
    guest.mkdir()
    (guest/'usr').mkdir()
    for name, version in packages:
        archive = snapshot / 'packages' / f'{name}-{version}-i386.tar.gz'
        subprocess.run([str(planner), '-i', '-s', 'current', str(public), str(snapshot/'PACKAGES.sig'),
                        str(snapshot/'PACKAGES'), name, str(archive)], cwd=guest, check=True)
        assert all((guest/p).is_file() for p in owned[name])
    for name, _ in packages:
        subprocess.run([str(planner), '-c', name], cwd=guest, check=True)
    assert (guest/'usr/local/bin/startx').read_bytes().startswith(b'#!/bin/sh\n')
    assert (guest/'usr/local/bin/xinit').read_bytes().startswith(b'\x7fELF\x01\x01\x01')
    for name, _ in reversed(packages):
        subprocess.run([str(planner), '-d', name], cwd=guest, check=True)
        assert not any((guest/p).exists() for p in owned[name])
    assert not (guest/'state/install.lock').exists()
    print('real desktop archives signed, co-installed, checked and removed in host sandbox')
