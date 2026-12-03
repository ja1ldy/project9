# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import gzip
import hashlib
import io
import pathlib
import subprocess
import sys
import tarfile
import tempfile
import time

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

    def check(label, idx, data=None, ok=False, tamper=False, channel='current'):
        (root / 'PACKAGES').write_bytes(idx)
        openssl('dgst', '-sha256', '-sign', 'private.pem', '-out', 'PACKAGES.sig', 'PACKAGES')
        if tamper:
            (root / 'PACKAGES').write_bytes(idx + b'\n')
        args = [str(plan), channel, 'current.pub', 'PACKAGES.sig', 'PACKAGES', 'hello']
        if data is not None:
            (root / 'archive').write_bytes(data)
            args.append('archive')
        proc = subprocess.run(args, cwd=root, capture_output=True, timeout=10)
        assert (proc.returncode == 0) == ok, (label, proc.returncode, proc.stdout, proc.stderr)
        assert proc.stdout == (b'hello-1.0-i386.tar.gz\n' if ok else b''), label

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
