# project9 contributions are under isc see license for scope and upstream terms
import pathlib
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
