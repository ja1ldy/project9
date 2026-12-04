# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import gzip
import hashlib
import io
import os
import pathlib
import subprocess
import sys
import tarfile
import tempfile
import time

os.umask(0o022)
plan = pathlib.Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)

    def openssl(*args):
        return subprocess.check_output(['openssl', *args], cwd=root,
                                       stderr=subprocess.DEVNULL)

    openssl('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072',
            '-out', 'private.pem')
    modulus = openssl('rsa', '-in', 'private.pem', '-modulus', '-noout')
    (root / 'current.pub').write_bytes(bytes.fromhex(modulus.decode().split('=')[1]))
    body = b'hello project9\n'
    digest = hashlib.sha256(body).hexdigest()
    meta = (f'P9META1\npkg\thello\t1.0\ti386\tp9-i386-1\t-\n'
            f'd\t0755\tusr/local\nd\t0755\tusr/local/bin\n'
            f'f\t0755\t{len(body)}\t{digest}\tusr/local/bin/hello\n').encode()

    def archive(manifest=meta, path='usr/local/bin/hello', data=body,
                kind=tarfile.REGTYPE, mode=0o755, extra=False):
        out = io.BytesIO()
        with tarfile.open(fileobj=out, mode='w', format=tarfile.USTAR_FORMAT) as tar:
            def add(name, contents, typ, perm):
                member = tarfile.TarInfo(name)
                member.type, member.mode, member.size = typ, perm, len(contents)
                if typ == tarfile.SYMTYPE:
                    member.linkname = '/etc/passwd'
                tar.addfile(member, io.BytesIO(contents))
            add('+MANIFEST', manifest, tarfile.REGTYPE, 0o644)
            add('usr/local', b'', tarfile.DIRTYPE, 0o755)
            add('usr/local/bin', b'', tarfile.DIRTYPE, 0o755)
            add(path, data, kind, mode)
            if extra:
                add('usr/local/bin/extra', b'x', tarfile.REGTYPE, 0o644)
        return gzip.compress(out.getvalue(), mtime=0)

    good = archive()
    expires = int(time.time()) + 86400

    def index(data, deps='-', version='1.0', name='hello', expiry=expires,
              generation='1', channel='current', tail=''):
        return (f'P9PKG1\nrepo\t{channel}\ti386\tp9-i386-1\t{generation}\t{expiry}\n'
                f'pkg\t{name}\t{version}\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{deps}\n'
                + tail).encode()

    def check(label, idx, data=None, ok=False, tamper=False, channel='current', state=False, install=False, name='hello'):
        (root / 'PACKAGES').write_bytes(idx)
        openssl('dgst', '-sha256', '-sign', 'private.pem', '-out', 'PACKAGES.sig', 'PACKAGES')
        if tamper:
            (root / 'PACKAGES').write_bytes(idx + b'\n')
        args = [str(plan)] + (['-i'] if install else []) + (['-s'] if state else []) + [
            channel, 'current.pub', 'PACKAGES.sig', 'PACKAGES', name]
        if data is not None:
            (root / 'archive').write_bytes(data)
            args.append('archive')
        proc = subprocess.run(args, cwd=root, capture_output=True, timeout=10)
        assert (proc.returncode == 0) == ok, (label, proc.returncode, proc.stdout, proc.stderr)
        assert proc.stdout == (f'{name}-1.0-i386.tar.gz\n'.encode() if ok else b''), label

    check('signed index', index(good), ok=True)
    check('signed archive', index(good), good, ok=True)
    check('tampered index', index(good), tamper=True)
    check('expired index', index(good, expiry=1))
    check('bad channel', index(good, channel='stable'))
    check('bad generation', index(good, generation='01'))
    check('bad name', index(good, name='../hello'))
    check('wrong length', index(good), good[:-1])
    check('changed archive', index(good), good[:-1]+bytes([good[-1]^1]))
    check('missing dependency', index(good, deps='missing=1'))
    other = f'pkg\tother\t1\t1\t{"0"*64}\t hello=1.0\n'.replace('\t ', '\t')
    check('cycle', index(good, deps='other=1', tail=other))
    check('dependency not implemented', index(good, deps='other=1', tail=other.replace('hello=1.0','-')))
    check('duplicate package', index(good, tail=index(good).decode().splitlines()[2]+'\n'))
    check('invalid character', index(good).replace(b'hello', b'he\x00llo'))
    check('missing final newline', index(good)[:-1])
    for label, bad in (
        ('manifest mismatch', archive(manifest=meta.replace(b'1.0', b'2.0'))),
        ('payload mismatch', archive(data=b'x'*len(body))),
        ('traversal', archive(path='usr/local/../hello')),
        ('symlink', archive(kind=tarfile.SYMTYPE, data=b'')),
        ('special bits', archive(mode=0o4755)),
        ('extra member', archive(extra=True)),
        ('concatenated gzip', good+gzip.compress(b'')),
        ('trailing bytes', good+b'\0'),
        ('bad gzip crc', good[:-8]+bytes([good[-8]^1])+good[-7:]),
        ('invalid parent', archive(manifest=meta.replace(b'd\t0755\tusr/local/bin\n',b''))),
    ):
        check(label, index(bad), bad)
    print('pkgplan signed index schema expiry dependency graph and gzip ustar validation passed')

    state_dir = root / 'state'
    record = state_dir / 'current'
    first = index(good)
    second = index(good, generation='2')
    third = index(good, generation='3')
    check('bad signature does not create state', first, tamper=True, state=True)
    assert not state_dir.exists()
    check('first generation', first, ok=True, state=True)
    fingerprint = hashlib.sha256((root / 'current.pub').read_bytes()).hexdigest()
    assert record.read_text() == (f'P9STATE1\t1\t{hashlib.sha256(first).hexdigest()}'
                                  f'\t{fingerprint}\n')
    assert record.stat().st_mode & 0o777 == 0o600
    assert state_dir.stat().st_mode & 0o777 == 0o700
    check('same index', first, good, ok=True, state=True)
    check('same generation changed bytes', index(good, expiry=expires+1), state=True)
    check('higher generation', second, ok=True, state=True)
    saved = record.read_bytes()
    check('rollback', first, state=True)
    check('expired higher generation', index(good, generation='3', expiry=1), state=True)
    check('tampered higher generation', third, tamper=True, state=True)
    assert record.read_bytes() == saved
    check('stateless diagnostic', first, ok=True)
    assert record.read_bytes() == saved
    check('separate channel', index(good, channel='stable'), ok=True, channel='stable', state=True)
    assert (state_dir / 'stable').exists() and record.read_bytes() == saved
    # simulate an interrupted writer without discarding its state
    lock = state_dir / 'lock'
    lock.mkdir()
    check('stale lock', third, state=True)
    assert lock.is_dir() and record.read_bytes() == saved
    lock.rmdir()
    temp = state_dir / 'current.new'
    temp.write_bytes(b'incomplete')
    check('stale temporary state', third, state=True)
    assert temp.read_bytes() == b'incomplete' and record.read_bytes() == saved
    temp.unlink()
    record.write_bytes(b'broken\n')
    check('corrupt state', third, state=True)
    assert record.read_bytes() == b'broken\n'
    record.write_bytes(saved)
    record.chmod(0o644)
    check('insecure state permissions', third, state=True)
    record.chmod(0o600)
    state_dir.chmod(0o755)
    check('insecure directory permissions', third, state=True)
    state_dir.chmod(0o700)
    alias = state_dir / 'alias'
    alias.hardlink_to(record)
    check('hard-linked state', third, state=True)
    alias.unlink()
    record.rename(alias)
    record.symlink_to(alias)
    check('symlink state', third, state=True)
    assert record.is_symlink() and alias.read_bytes() == saved
    record.unlink()
    alias.rename(record)
    public = (root / 'current.pub').read_bytes()
    (root / 'private.pem').rename(root / 'old.pem')
    openssl('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072',
            '-out', 'private.pem')
    modulus = openssl('rsa', '-in', 'private.pem', '-modulus', '-noout')
    (root / 'current.pub').write_bytes(bytes.fromhex(modulus.decode().split('=')[1]))
    check('changed signing key', third, state=True)
    assert record.read_bytes() == saved
    (root / 'old.pem').replace(root / 'private.pem')
    (root / 'current.pub').write_bytes(public)
    check('advance state despite rejected archive', third, good[:-1], state=True)
    assert record.read_text().split('\t')[1] == '3'
    check('previous generation after archive failure', second, state=True)
    check('retry authenticated index', third, good, ok=True, state=True)
    assert not lock.exists() and not temp.exists()
    print('pkgplan generation rollback equivocation key binding and persistent state rejection passed')

    def info(*args, ok=True):
        proc = subprocess.run([str(plan), '-q', *args], cwd=root, capture_output=True, timeout=10)
        assert (proc.returncode == 0) == ok, (args, proc.stdout, proc.stderr)
        return proc.stdout

    (root / 'usr').mkdir()
    prefix = root / 'usr/local'
    installed = state_dir / 'installed'
    transaction = state_dir / 'install.lock'
    assert info() == b''
    check('install requires state', third, good, install=True)
    assert not prefix.exists()
    check('install rejects unsigned modification', third, good, state=True, install=True, tamper=True)
    check('install rejects rollback', second, good, state=True, install=True)
    check('install rejects changed archive', third, good[:-1], state=True, install=True)
    assert not prefix.exists() and not transaction.exists()
    invalid = archive(data=b'x'*len(body))
    fourth = index(invalid, generation='4')
    check('install rejects signed invalid payload', fourth, invalid, state=True, install=True)
    assert not prefix.exists() and not transaction.exists()
    fifth = index(good, generation='5')
    (root / 'usr').chmod(0o775)
    check('install rejects group-writable usr', fifth, good, state=True, install=True)
    assert not prefix.exists() and not transaction.exists()
    (root / 'usr').chmod(0o755)
    outside = root / 'outside'
    outside.mkdir()
    prefix.symlink_to(outside, target_is_directory=True)
    check('install rejects symlink parent', fifth, good, state=True, install=True)
    assert not list(outside.iterdir()) and not transaction.exists()
    prefix.unlink()
    (prefix / 'bin').mkdir(parents=True)
    target = prefix / 'bin/hello'
    target.write_bytes(b'local file')
    check('install rejects existing file', fifth, good, state=True, install=True)
    assert target.read_bytes() == b'local file' and not transaction.exists()
    target.unlink()
    prefix.chmod(0o775)
    check('install rejects group-writable prefix', fifth, good, state=True, install=True)
    assert not target.exists() and not transaction.exists()
    prefix.chmod(0o755)
    (prefix / 'bin').chmod(0o777)
    check('install rejects writable directory', fifth, good, state=True, install=True)
    (prefix / 'bin').chmod(0o755)
    transaction.mkdir()
    check('install refuses interrupted transaction', fifth, good, state=True, install=True)
    assert transaction.exists() and not target.exists()
    info(ok=False)
    transaction.rmdir()
    check('install verified package', fifth, good, state=True, install=True, ok=True)
    assert target.read_bytes() == body and target.stat().st_mode & 0o777 == 0o755
    assert target.stat().st_nlink == 1 and not transaction.exists()
    entry = installed / 'hello'
    assert entry.read_bytes() == meta and entry.stat().st_mode & 0o777 == 0o600
    assert entry.stat().st_nlink == 1
    assert info() == b'hello-1.0\n' and info('-m', 'hello') == meta
    summary=info('hello')
    assert b'name: hello\nversion: 1.0\n' in summary and b'files: 1\n' in summary
    info('missing', ok=False)
    check('duplicate install rejected', fifth, good, state=True, install=True)
    assert target.read_bytes() == body and entry.read_bytes() == meta
    target.unlink()
    other_archive = archive(manifest=meta.replace(b'pkg\thello\t', b'pkg\tother\t'))
    sixth = index(other_archive, generation='6', name='other')
    check('registered ownership survives missing file', sixth, other_archive, state=True, install=True, name='other')
    assert not target.exists() and not (installed / 'other').exists()
    target.write_bytes(body)
    target.chmod(0o755)
    entry.write_bytes(b'\ninvalid\n')
    info('hello', ok=False)
    entry.write_bytes(meta)
    separate = 'usr/local/bin/other'
    other_archive = archive(manifest=meta.replace(b'pkg\thello\t', b'pkg\tother\t').replace(b'usr/local/bin/hello', separate.encode()), path=separate)
    seventh = index(other_archive, generation='7', name='other')
    check('shared directories with distinct files', seventh, other_archive, state=True, install=True, name='other', ok=True)
    assert (root / separate).read_bytes() == body
    assert sorted(info().splitlines()) == [b'hello-1.0', b'other-1.0']
    print('pkgplan staged installation, conflict rejection and installed manifest database passed')
    def operate(flag, *args, ok=True):
        proc = subprocess.run([str(plan), flag, *args], cwd=root, capture_output=True, timeout=10)
        assert (proc.returncode == 0) == ok, (args, proc.stdout, proc.stderr)
        return proc

    transaction.mkdir()
    pending = subprocess.run([str(plan), '-q', 'hello'], cwd=root, capture_output=True, timeout=10)
    assert pending.returncode == 0 and b'name: hello' in pending.stdout and b'transaction active or interrupted' in pending.stderr
    info(ok=False)
    operate('-c', 'hello', ok=False)
    transaction.rmdir()
    if len(sys.argv)>2:
        cancelled_plan = pathlib.Path(sys.argv[2]).resolve()
        cancelpath = 'usr/local/bin/cancelled'
        cancelled = archive(manifest=meta.replace(b'pkg\thello\t', b'pkg\tcancelled\t').replace(b'usr/local/bin/hello', cancelpath.encode()), path=cancelpath)
        eighth = index(cancelled, generation='8', name='cancelled')
        (root/'PACKAGES').write_bytes(eighth)
        (root/'archive').write_bytes(cancelled)
        openssl('dgst', '-sha256', '-sign', 'private.pem', '-out', 'PACKAGES.sig', 'PACKAGES')
        args = [str(cancelled_plan), '-i', '-s', 'current', 'current.pub', 'PACKAGES.sig', 'PACKAGES', 'cancelled', 'archive']
        proc = subprocess.run(args, cwd=root, env=dict(os.environ, P9_TEST_CANCEL_STAGE='1'), capture_output=True, timeout=10)
        assert proc.returncode == 130 and b'interrupted' in proc.stderr, (proc.returncode, proc.stderr)
        assert not transaction.exists() and not lock.exists() and not (root/cancelpath).exists() and not (installed/'cancelled').exists()
        assert record.read_text().split('\t')[1] == '8' and info('hello').startswith(b'name: hello')
        check('retry cancelled package', eighth, cancelled, state=True, install=True, name='cancelled', ok=True)
        operate('-d', 'cancelled')
        print('package stage interrupt, rollback state preservation, lock cleanup and retry passed')
    assert b'hello-1.0: 1 files verified' in operate('-c', 'hello').stdout
    assert b'other-1.0' in operate('-c').stdout
    operate('-c', 'missing', ok=False)
    target.unlink()
    operate('-d', 'hello', ok=False)
    assert entry.exists() and not transaction.exists()
    target.write_bytes(b'local changes')
    target.chmod(0o755)
    operate('-c', 'hello', ok=False)
    operate('-d', 'hello', ok=False)
    assert target.read_bytes() == b'local changes' and entry.exists() and not transaction.exists()
    target.write_bytes(body)
    target.chmod(0o644)
    operate('-d', 'hello', ok=False)
    target.chmod(0o755)
    alias = root / 'outside' / 'alias'
    alias.hardlink_to(target)
    operate('-d', 'hello', ok=False)
    alias.unlink()
    target.unlink()
    target.symlink_to(root / separate)
    operate('-d', 'hello', ok=False)
    assert target.is_symlink()
    target.unlink()
    target.write_bytes(body)
    target.chmod(0o755)
    transaction.mkdir()
    operate('-d', 'hello', ok=False)
    transaction.rmdir()
    assert b'hello-1.0: 1 files removed' in operate('-d', 'hello').stdout
    assert not target.exists() and not entry.exists() and not transaction.exists()
    assert (root / separate).read_bytes() == body and (prefix / 'bin').is_dir()
    operate('-d', 'hello', ok=False)
    operate('-d', 'other')
    assert info() == b'' and not (root / separate).exists()
    print('pkgplan integrity checks, guarded removal and shared directory preservation passed')
