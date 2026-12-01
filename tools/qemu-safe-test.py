# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
"""Test publication policy with simulated QEMU and fsck, not real ext2 I/O."""
import importlib.util
import os
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace
import subprocess
from installimage import create, partition, root_superblock

spec = importlib.util.spec_from_file_location('qemu_safe', Path(__file__).with_name('qemu-safe.py'))
safe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(safe)

class SafeTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        boot, root, self.disk = (self.dir / n for n in ('boot', 'root', 'disk.img'))
        boot.write_bytes(bytes(510) + b'\x55\xaa')
        data = bytearray(4096)
        struct.pack_into('<HH', data, 1080, 0xef53, 1)
        data[1128:1144] = bytes(range(16))
        root.write_bytes(data)
        create(self.disk, boot, root)
        self.before = self.disk.read_bytes()
        self.fail = False

    def simulate(self, args, check=False):
        status = 0
        if args[0] == 'fake-qemu':
            drive = Path(args[args.index('-drive')+1].split(',format=raw')[0][5:])
            offset, _ = partition(drive)
            with drive.open('r+b') as f:
                f.seek(offset + 1082)
                f.write(b'\x00\x00')
                f.seek(offset + 2048)
                f.write(b'test')
        else:
            root = Path(args[-1])
            if args[1] == '-pf':
                if self.fail:
                    status = 4
                else:
                    with root.open('r+b') as f:
                        f.seek(1082)
                        f.write(b'\x01\x00')
                    status = 1
        if status and check:
            raise subprocess.CalledProcessError(status, args)
        return SimpleNamespace(returncode=status)

    def run_session(self, mode):
        with patch('subprocess.run', side_effect=self.simulate):
            safe.launch(self.disk, mode, 'fake-qemu', 'fake-fsck', '512M', 3, 'max', 'tcg', None)

    def test_persistent_repair_and_backup(self):
        self.run_session('disk')
        offset, _ = partition(self.disk)
        self.assertEqual(root_superblock(self.disk, offset)[58:60], b'\x01\x00')
        self.assertEqual(self.disk.read_bytes()[offset+2048:offset+2052], b'test')
        self.assertEqual(next(self.dir.glob('.p9-session-*/previous.img')).read_bytes(), self.before)
        self.assertEqual(self.disk.stat().st_mode & 0o777, 0o600)

    def test_live_discard(self):
        self.run_session('live')
        self.assertEqual(self.disk.read_bytes(), self.before)
        self.assertFalse(list(self.dir.glob('.p9-session-*')))

    def test_failed_repair_preserves_original(self):
        self.fail = True
        with self.assertRaises(ValueError):
            self.run_session('disk')
        self.assertEqual(self.disk.read_bytes(), self.before)
        self.assertTrue(list(self.dir.glob('.p9-session-*/working.img')))

if __name__ == '__main__':
    unittest.main()
