# project9 contributions are under isc see license for scope and upstream terms
import pathlib
import gzip
import hashlib
import io
import tarfile
import socket
import ssl
import subprocess
import sys
import tempfile
import threading

client = pathlib.Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as td:
    p = pathlib.Path(td)
    def openssl(*args):
        subprocess.run(['openssl', *args], cwd=p, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    openssl('req','-x509','-newkey','rsa:2048','-nodes','-days','2','-subj','/CN=Test Root', '-addext','basicConstraints=critical,CA:TRUE', '-keyout','ca.key','-out','ca.pem')
    openssl('req','-newkey','rsa:2048','-nodes','-subj','/CN=localhost','-keyout','server.key','-out','server.csr')
    (p/'ext').write_text('basicConstraints=critical,CA:FALSE\nsubjectAltName=DNS:localhost\nextendedKeyUsage=serverAuth\n')
    openssl('x509','-req','-in','server.csr','-CA','ca.pem','-CAkey','ca.key','-CAcreateserial','-days','2','-extfile','ext','-out','server.pem')
    openssl('req','-x509','-newkey','rsa:2048','-nodes','-days','2','-subj','/CN=Other Root','-addext','basicConstraints=critical,CA:TRUE','-keyout','other.key','-out','other.pem')
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.maximum_version=ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(p/'server.pem',p/'server.key')
    response=b'HTTP/1.0 200 OK\r\nContent-Length: 3\r\n\r\nabc'
    def run(host,ca,success,truncate=False):
        with socket.socket() as listener:
            listener.bind(('127.0.0.1',0)); listener.listen(); listener.settimeout(8)
            port=listener.getsockname()[1]
            def serve():
                try:
                    c,_=listener.accept();c.settimeout(5)
                    with ctx.wrap_socket(c,server_side=True) as s:
                        request=b''
                        while b'\r\n\r\n' not in request:
                            b=s.recv(1024)
                            if not b:return
                            request+=b
                        s.sendall(response)
                        if not truncate:
                            try:s.unwrap().close()
                            except (OSError,ssl.SSLError):pass
                except (OSError,ssl.SSLError):pass
            t=threading.Thread(target=serve);t.start()
            r=subprocess.run([str(client),host,'/',str(port),str(p/ca)],capture_output=True,timeout=12)
            t.join(10)
            assert (r.returncode==0)==success,(r.returncode,r.stderr,r.stdout)
            if success:assert r.stdout==response,r.stdout
            elif not truncate:assert not r.stdout,r.stdout
            print(host,ca,'accepted' if success else 'rejected')
    run('localhost','ca.pem',True)
    run('127.0.0.1','ca.pem',False)
    run('localhost','other.pem',False)
    run('localhost','ca.pem',False,True)
    (p/'bad.pem').write_text('-----BEGIN CERTIFICATE-----\ninvalid\n')
    r=subprocess.run([str(client),'localhost','/','1',str(p/'bad.pem')],capture_output=True,timeout=5)
    assert r.returncode and b'CA bundle' in r.stderr
    print('malformed bundle rejected')

    if len(sys.argv) == 4:
        fetch = pathlib.Path(sys.argv[2]).resolve()
        verify = pathlib.Path(sys.argv[3]).resolve()
        payload = b'\x00\xfftest\r\n\x00'
        good = b'HTTP/1.0 200 OK\r\nContent-Length: 9\r\n\r\n' + payload
        assert len(payload) == 9

        def download(label, response, success, host='localhost', ca='ca.pem',
                     existing=False, partial=False, expected=payload, diagnostic=None, split=False, verbose=False):
            dest = p / (label + '.out')
            part = p / (label + '.out.part')
            if existing:
                dest.write_bytes(b'original')
            if partial:
                part.write_bytes(b'untouched')
            with socket.socket() as listener:
                listener.bind(('127.0.0.1', 0))
                listener.listen()
                listener.settimeout(3)
                port = listener.getsockname()[1]

                def serve():
                    try:
                        c, _ = listener.accept()
                        c.settimeout(5)
                        with ctx.wrap_socket(c, server_side=True) as s:
                            request = b''
                            while b'\r\n\r\n' not in request:
                                data = s.recv(1024)
                                if not data:
                                    return
                                request += data
                            # exercise framing across TLS reads
                            assert b" HTTP/1.1\r\n" in request
                            assert b"Accept-Encoding: identity\r\n" in request
                            if split:
                                for b in response:
                                    s.sendall(bytes([b]))
                            else:
                                s.sendall(response[:17])
                                s.sendall(response[17:])
                            try:
                                s.unwrap().close()
                            except (OSError, ssl.SSLError):
                                pass
                    except (OSError, ssl.SSLError):
                        pass

                thread = threading.Thread(target=serve)
                thread.start()
                r = subprocess.run([str(fetch), *(['-v'] if verbose else []), '-C', str(p / ca), '-o', str(dest),
                                    f'https://{host}:{port}/package.tar.gz'],
                                   capture_output=True, timeout=12)
                thread.join(10)
                assert not thread.is_alive()
            assert (r.returncode == 0) == success, (label, r.stderr)
            assert not r.stdout
            if diagnostic:
                assert diagnostic in r.stderr, (label, r.stderr)
            if existing:
                assert dest.read_bytes() == b'original'
            elif success:
                assert dest.read_bytes() == expected
                assert dest.stat().st_mode & 0o777 == 0o600
            else:
                assert not dest.exists(), label
            if partial:
                assert part.read_bytes() == b'untouched'
            else:
                assert not part.exists(), label
            return dest

        download('binary', good, True)
        download('verbose', good, True, verbose=True, diagnostic=b'9 / 9 bytes received')
        download('wrong-host', good, False, host='127.0.0.1')
        download('wrong-ca', good, False, ca='other.pem', diagnostic=b'TLS error')
        download('existing', good, False, existing=True)
        download('partial', good, False, partial=True)
        download('truncated', good[:-1], False)
        download('excess', good + b'extra', False)
        download('redirect', b'HTTP/1.1 302 Found\r\nLocation: http://localhost/\r\nContent-Length: 0\r\n\r\n', False)
        download('404', good.replace(b'200 OK', b'404 Not Found'), False, diagnostic=b'expected HTTP 200')
        download('missing-length', good.replace(b'Content-Length: 9', b'X-Header: yes'), False, diagnostic=b'missing response length')
        download('duplicate-length', good.replace(b'Content-Length: 9', b'Content-Length: 9\r\ncontent-length: 9'), False)
        download('transfer-encoding', good.replace(b'Content-Length: 9', b'Content-Length: 9\r\nTransfer-Encoding: chunked'), False)
        chunk_header = b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n'
        chunk_body = b'3\r\n' + payload[:3] + b'\r\n6\r\n' + payload[3:] + b'\r\n0\r\n\r\n'
        download('chunked', chunk_header + chunk_body, True, split=True)
        download('verbose-chunked', chunk_header + chunk_body, True, verbose=True, diagnostic=b'9 bytes received')
        download('empty-chunked', chunk_header + b'0\r\n\r\n', True, expected=b'')
        download('chunked-hex', chunk_header + b'A\r\n0123456789\r\n0\r\n\r\n', True, expected=b'0123456789')
        for i, bad in enumerate((chunk_body[:-1], b'0\r\n', b'1\r\nx\n0\r\n\r\n',
                                 b'4000001\r\n', b'FFFFFFFFFFFFFFFF\r\n', b'G\r\n',
                                 b'\r\n', b'0;ext=1\r\n\r\n', b'0\r\nX-Trailer: yes\r\n\r\n',
                                 chunk_body + b'extra')):
            download(f'bad-chunk-{i}', chunk_header + bad, False, diagnostic=b'chunked body')
        download('chunked-conflict', chunk_header.replace(b'\r\n\r\n', b'\r\nContent-Length: 9\r\n\r\n') + chunk_body, False, diagnostic=b'conflicting')
        download('chunked-duplicate', chunk_header.replace(b'\r\n\r\n', b'\r\nTransfer-Encoding: chunked\r\n\r\n') + chunk_body, False)
        download('chunked-http10', chunk_header.replace(b'HTTP/1.1', b'HTTP/1.0') + chunk_body, False)
        download('content-encoding', good.replace(b'Content-Length: 9', b'Content-Length: 9\r\nContent-Encoding: gzip'), False)
        download('oversize', good.replace(b'Length: 9', b'Length: 67108865'), False)
        download('bad-length', good.replace(b'Length: 9', b'Length: 9x'), False)
        download('embedded-nul', good.replace(b'OK', b'O\x00K'), False)
        download('folded', good.replace(b'Length: 9', b'Length: 9\r\n x'), False)
        download('header-limit', good.replace(b'Content-Length', b'X-Long: ' + b'a' * 8192 + b'\r\nContent-Length'), False)
        for url in ('http://localhost/', 'file:///etc/passwd', 'https://u@localhost/',
                    'https://localhost:0/', 'https://localhost:65536/', 'https://localhost/#fragment',
                    'https://localhost/\r\nInjected: yes'):
            dest = p / 'invalid-url'
            r = subprocess.run([str(fetch), '-o', str(dest), url], capture_output=True, timeout=5)
            assert r.returncode == 2 and not dest.exists() and not (p / 'invalid-url.part').exists(), url
        print('pkgfetch TLS hostname, CA, framing, size limits, URL and exclusive publication tests passed')

        openssl('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072',
                '-pkeyopt', 'rsa_keygen_pubexp:65537', '-out', 'sign.key')
        openssl('genpkey', '-algorithm', 'RSA', '-pkeyopt', 'rsa_keygen_bits:3072',
                '-pkeyopt', 'rsa_keygen_pubexp:65537', '-out', 'wrong.key')
        for key in ('sign', 'wrong'):
            modulus = subprocess.check_output(['openssl', 'rsa', '-in', key + '.key', '-modulus', '-noout'], cwd=p)
            (p / (key + '.pub')).write_bytes(bytes.fromhex(modulus.decode().strip().split('=')[1]))
        index = p / 'PACKAGES'
        sig = p / 'PACKAGES.sig'
        text = b'Project9 package format fixture\n'
        digest = hashlib.sha256(text).hexdigest()
        manifest = (f'P9META1\npkg\thello\t1.0\ti386\tp9-i386-1\t-\n'
                    f'd\t0755\tusr/local\nd\t0755\tusr/local/share\n'
                    f'f\t0644\t{len(text)}\t{digest}\tusr/local/share/hello.txt\n').encode()
        stream = io.BytesIO()
        with tarfile.open(fileobj=stream, mode='w', format=tarfile.USTAR_FORMAT) as archive:
            for name, contents in (('+MANIFEST', manifest), ('usr/local', None),
                                   ('usr/local/share', None), ('usr/local/share/hello.txt', text)):
                member = tarfile.TarInfo(name)
                member.mode = 0o644 if contents is not None else 0o755
                if contents is None:
                    member.type = tarfile.DIRTYPE
                    archive.addfile(member)
                else:
                    member.size = len(contents)
                    archive.addfile(member, io.BytesIO(contents))
        package = gzip.compress(stream.getvalue(), mtime=0)
        package_digest = hashlib.sha256(package).hexdigest()
        index.write_bytes((f'P9PKG1\nrepo\tcurrent\ti386\tp9-i386-1\t1\t1893456000\n'
                           f'pkg\thello\t1.0\t{len(package)}\t{package_digest}\t-\n').encode())
        openssl('dgst', '-sha256', '-sign', 'sign.key', '-out', sig.name, index.name)

        def signature(key='sign.pub', signature=sig, data=index, success=False):
            r = subprocess.run([str(verify), str(p / key), str(signature), str(data)],
                               capture_output=True, timeout=5)
            assert (r.returncode == 0) == success, (key, signature, data, r.stderr)

        signature(success=True)
        def response_for(data):
            return f'HTTP/1.0 200 OK\r\nContent-Length: {len(data)}\r\n\r\n'.encode() + data

        received_index = download('signed-index', response_for(index.read_bytes()), True,
                                  expected=index.read_bytes())
        received_sig = download('index-signature', response_for(sig.read_bytes()), True,
                                expected=sig.read_bytes())
        signature(signature=received_sig, data=received_index, success=True)
        received_archive = download('package-archive', response_for(package), True, expected=package)
        assert hashlib.sha256(received_archive.read_bytes()).hexdigest() == package_digest
        print('signed index and gzip USTAR package transport fixture passed')
        signature(key='wrong.pub')
        modified = p / 'modified'
        modified.write_bytes(index.read_bytes() + b'\n')
        signature(data=modified)
        wrongsig = p / 'wrong.sig'
        original = sig.read_bytes()
        for changed in (original[:-1], original + b'\x00', bytes([original[0] ^ 1]) + original[1:], b'\x00' * 384):
            wrongsig.write_bytes(changed)
            signature(signature=wrongsig)
        malformed = p / 'malformed.pub'
        modulus = (p / 'sign.pub').read_bytes()
        for changed in (modulus[:-1], modulus + b'\x00', b'\x00' + modulus[1:], modulus[:-1] + b'\x00'):
            malformed.write_bytes(changed)
            signature(key=malformed.name)
        badindex = p / 'bad-index'
        for contents in (b'OTHER\n', b'P9PKG1\n' + b'x' * (1024 * 1024)):
            badindex.write_bytes(contents)
            openssl('dgst', '-sha256', '-sign', 'sign.key', '-out', wrongsig.name, badindex.name)
            signature(signature=wrongsig, data=badindex)
        openssl('dgst', '-sha512', '-sign', 'sign.key', '-out', wrongsig.name, index.name)
        signature(signature=wrongsig)
        openssl('dgst', '-sha256', '-sign', 'sign.key', '-sigopt', 'rsa_padding_mode:pss',
                '-out', wrongsig.name, index.name)
        signature(signature=wrongsig)
        symlink = p / 'symlink'
        symlink.symlink_to(index)
        signature(data=symlink)
        print('pkgverify independent RSA signatures, tampering, wrong keys, bounds and symlink rejection passed')
