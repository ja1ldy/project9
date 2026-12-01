# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from p9journal import (header, record, provision, require_idle, replay,
                       RESERVED, read_sector, write_sector, state)
from installimage import create, recover, extract, refresh


class JournalTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / 'root.img'
        self.limit = 32
        self.clean = bytearray(self.limit * 512)
        self.clean[1028:1032] = (self.limit//2).to_bytes(4, 'little')
        self.clean[1080:1084] = b'\x53\xef\x01\x00'
        self.root.write_bytes(self.clean)
        self.boot = self.root.with_name('boot.img')
        self.boot.write_bytes(bytes(510)+b'\x55\xaa')
        provision(self.root)

    def interrupt(self, bad=False):
        with self.root.open('r+b') as f:
            sb = read_sector(f, 2)
            data = read_sector(f, 8)
            write_sector(f, self.limit+1, record(0, 2, sb))
            write_sector(f, self.limit+3, record(1, self.limit if bad else 8, data))
            write_sector(f, self.limit, header(self.limit, 2))
            write_sector(f, 2, bytes(512))
            write_sector(f, 8, b'X'*512)

    def test_provision_and_replay(self):
        self.assertEqual(self.root.stat().st_size, (self.limit+RESERVED)*512)
        self.assertTrue(require_idle(self.root))
        self.interrupt()
        with self.assertRaisesRegex(ValueError, 'pending'):
            require_idle(self.root)
        self.assertTrue(replay(self.root))
        self.assertEqual(self.root.read_bytes()[:len(self.clean)], self.clean)
        self.assertTrue(require_idle(self.root))
        self.assertFalse(replay(self.root))

    def test_invalid_record_no_mutation(self):
        self.interrupt(bad=True)
        before = self.root.read_bytes()
        with self.assertRaises(ValueError):
            replay(self.root)
        self.assertEqual(self.root.read_bytes(), before)

    def test_recovery_preserves_input(self):
        disk = self.root.with_name('disk.img')
        create(disk, self.boot, self.root)
        self.interrupt()
        # copy the intentionally interrupted partition into a private disk fixture
        from installimage import partition
        offset, _ = partition(disk)
        with disk.open('r+b') as f:
            f.seek(offset)
            f.write(self.root.read_bytes())
        before = disk.read_bytes()
        recovered = disk.with_name('recovered.img')
        with patch('installimage.subprocess.run') as fsck:
            fsck.return_value.returncode = 0
            recover(disk, recovered, 'mock-e2fsck')
        self.assertEqual(disk.read_bytes(), before)
        out = disk.with_name('out.img')
        extract(recovered, out)
        self.assertTrue(require_idle(out))
        self.assertEqual(out.read_bytes()[:len(self.clean)], self.clean)

    def test_missing_header_not_legacy(self):
        with self.root.open('r+b') as f:
            write_sector(f, self.limit, bytes(512))
        with self.assertRaisesRegex(ValueError, 'missing'):
            require_idle(self.root)

    def test_legacy_refresh_refused(self):
        raw = self.root.with_name('legacy.img')
        raw.write_bytes(self.clean)
        disk = self.root.with_name('disk.img')
        create(disk, self.boot, raw)
        before = disk.read_bytes()
        with self.assertRaisesRegex(ValueError, 'lacks native journal'):
            refresh(disk, self.boot, require_journal=True)
        self.assertEqual(disk.read_bytes(), before)


if __name__ == '__main__':
    unittest.main()
