#!/usr/bin/env python3
# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import os
import pathlib
import socket
import subprocess
import tempfile
import threading

root = pathlib.Path(__file__).resolve().parent.parent

with tempfile.TemporaryDirectory() as tmp:
    for program in ('nc', 'httpget'):
        subprocess.run([os.environ.get('HOSTCC', 'cc'), '-Wall', '-Wextra', '-O2',
                        str(root / 'usr/bin' / (program + '.c')), '-o', str(pathlib.Path(tmp) / program)], check=True)

    def run(program, handler, args, data=b''):
        with socket.socket() as server:
            server.bind(('127.0.0.1', 0))
            server.listen(1)
            server.settimeout(5)
            port = str(server.getsockname()[1])
            errors = []
            def serve():
                try:
                    with server.accept()[0] as peer:
                        peer.settimeout(5)
                        handler(peer)
                except Exception as e:
                    errors.append(e)
            thread = threading.Thread(target=serve)
            thread.start()
            result = subprocess.run([str(pathlib.Path(tmp) / program), '127.0.0.1', *args, port],
                                    input=data, capture_output=True, timeout=8)
            thread.join(6)
            assert not errors and not thread.is_alive(), errors
            assert result.returncode == 0, result.stderr
            return result.stdout

    def echo(peer):
        data = b''
        while True:
            part = peer.recv(1024)
            if not part:
                break
            data += part
        assert data == b'project9 network test\n'
        peer.sendall(data)

    assert run('nc', echo, [], b'project9 network test\n') == b'project9 network test\n'
    response = b'HTTP/1.0 200 OK\r\nContent-Length: 3\r\n\r\nyes'
    def http(peer):
        request = b''
        while b'\r\n\r\n' not in request:
            part = peer.recv(1024)
            assert part
            request += part
        assert request.startswith(b'GET /test HTTP/1.0\r\nHost: 127.0.0.1:')
        peer.sendall(response)
    assert run('httpget', http, ['/test']) == response
    bad = subprocess.run([str(pathlib.Path(tmp) / 'httpget'), '127.0.0.1', '/bad\r\n'], capture_output=True)
    assert bad.returncode == 2
print('nc half close and raw http request and response host tests passed')

with tempfile.TemporaryDirectory() as tmp:
    exe = pathlib.Path(tmp) / 'wget'
    subprocess.run([os.environ.get('HOSTCC', 'cc'), '-Wall', '-Wextra', '-O2',
                    str(root / 'usr/bin/wget.c'), '-o', str(exe)], check=True)
    def fetch(response, out='-'):
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0)); s.listen(1); s.settimeout(5)
            port = s.getsockname()[1]
            def serve():
                with s.accept()[0] as peer:
                    peer.settimeout(5)
                    request = b''
                    while b'\r\n\r\n' not in request:
                        data = peer.recv(1024)
                        if not data: return
                        request += data
                    assert request.startswith(b'GET /test HTTP/1.0\r\n')
                    peer.sendall(response)
            thread = threading.Thread(target=serve); thread.start()
            result = subprocess.run([str(exe), '-O', str(out), f'http://127.0.0.1:{port}/test'], capture_output=True, timeout=8)
            thread.join(6); assert not thread.is_alive()
            return result
    assert fetch(b'HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\na\x00b').stdout == b'a\x00b'
    assert fetch(b'HTTP/1.0 200 OK\r\n\r\nhello').stdout == b'hello'
    dest = pathlib.Path(tmp) / 'out'
    assert fetch(b'HTTP/1.0 200 OK\r\nContent-Length: 9\r\n\r\nshort', dest).returncode != 0 and not dest.exists()
    assert fetch(b'HTTP/1.0 200 OK\r\ncontent-length: 3\r\n\r\nyes', dest).returncode == 0 and dest.read_bytes() == b'yes'
    assert fetch(b'HTTP/1.0 200 OK\r\nContent-Length: 3\r\n\r\nnew', dest).returncode != 0 and dest.read_bytes() == b'yes'
    for response in (b'HTTP/1.1 301 Moved\r\n\r\n', b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n', b'HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Length: 3\r\n\r\nabc'):
        assert fetch(response).returncode != 0
    assert subprocess.run([str(exe), '-O', '-', 'https://example.com/'], capture_output=True).returncode == 2
print('wget host tests passed binary body content length truncation no overwrite and unsupported protocol rejection')

with tempfile.TemporaryDirectory() as tmp:
    exe = pathlib.Path(tmp) / 'ftp'
    subprocess.run([os.environ.get('HOSTCC', 'cc'), '-Wall', '-Wextra', '-O2',
                    str(root / 'usr/bin/ftp.c'), '-o', str(exe)], check=True)
    payload = b'project9\x00ftp\r\n' * 1000

    def ftpget(out='-', mode='epsv', completion=b'226 Transfer complete\r\n'):
        with socket.socket() as server, socket.socket() as data:
            for s in (server, data):
                s.bind(('127.0.0.1', 0)); s.listen(1); s.settimeout(5)
            errors = []
            def serve():
                try:
                    with server.accept()[0] as peer:
                        peer.settimeout(5)
                        f = peer.makefile('rb')
                        def exchange(expected, response):
                            assert f.readline() == expected
                            peer.sendall(response)
                        peer.sendall(b'220-Project9 test server\r\nother text\r\n220 Ready\r\n')
                        exchange(b'USER anonymous\r\n', b'331 Password required\r\n')
                        exchange(b'PASS anonymous@\r\n', b'230 Logged in\r\n')
                        exchange(b'TYPE I\r\n', b'200 Binary\r\n')
                        port = data.getsockname()[1]
                        if mode == 'malformed':
                            exchange(b'EPSV\r\n', b'229 Entering Extended Passive Mode (|||65536|)\r\n')
                            return
                        if mode == 'pasv':
                            exchange(b'EPSV\r\n', b'502 Unsupported\r\n')
                            # a bogus advertised address must never be used
                            exchange(b'PASV\r\n', f'227 Entering Passive Mode (192,0,2,1,{port//256},{port%256})\r\n'.encode())
                        else:
                            exchange(b'EPSV\r\n', f'229 Entering Extended Passive Mode (|||{port}|)\r\n'.encode())
                        with data.accept()[0] as conn:
                            conn.settimeout(5)
                            line = f.readline()
                            if not line: return
                            assert line == b'RETR /test.bin\r\n'
                            peer.sendall(b'150 Opening data connection\r\n')
                            conn.sendall(payload)
                        peer.sendall(completion)
                        if completion.startswith(b'226'): assert f.readline() == b'QUIT\r\n'
                except Exception as e:
                    errors.append(e)
            thread = threading.Thread(target=serve); thread.start()
            result = subprocess.run([str(exe), '-p', str(server.getsockname()[1]), '127.0.0.1', '/test.bin', str(out)],
                                    capture_output=True, timeout=10)
            thread.join(6); assert not thread.is_alive() and not errors, errors
            return result
    assert ftpget().stdout == payload
    assert ftpget(mode='pasv').stdout == payload
    assert ftpget(mode='malformed').returncode != 0
    dest = pathlib.Path(tmp) / 'file'
    assert ftpget(dest, completion=b'426 Transfer aborted\r\n').returncode != 0 and not dest.exists()
    assert ftpget(dest).returncode == 0 and dest.read_bytes() == payload
    assert ftpget(dest).returncode != 0 and dest.read_bytes() == payload
    assert subprocess.run([str(exe), '127.0.0.1', 'bad\r\nDELE x', '-'], capture_output=True).returncode == 2
    assert subprocess.run([str(exe), '-p', '65536', '127.0.0.1', 'file', '-'], capture_output=True).returncode == 2
print('ftp host tests passed passive binary transfer multiline replies address pinning failure cleanup and overwrite protection')
