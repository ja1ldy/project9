# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
import struct
import tempfile
import unittest
import zlib
from pathlib import Path
from unittest.mock import patch

from installimage import create as install, partition
from p9journal import provision, require_idle, replay, header, write_sector, record
from rockfs import create, inspect, seal, validate, check, recover, repair_header, repair_blocks, crc_sectors, sector_scan, home_sectors, BACKUP, BLOCKCRC
from p9journal import RESERVED
from rfsmeta import scan


class RockTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / 'root.img'
        self.source = self.root.with_name('ext2.img')
        self.output = self.root.with_name('rfs.img')
        root = bytearray(32 * 512)
        struct.pack_into('<I', root, 1028, 16)
        struct.pack_into('<HH', root, 1080, 0xef53, 1)
        struct.pack_into('<I', root, 1100, 1)
        self.root.write_bytes(root)
        provision(self.root)
        boot = self.root.with_name('boot.img')
        boot.write_bytes(bytes(510) + b'\x55\xaa')
        install(self.source, boot, self.root)
        self.offset, self.size = partition(self.source)

    def test_create(self):
        original = self.source.read_bytes()
        with patch('rockfs.subprocess.run') as fsck:
            create(self.source, self.output, version=1)
            fsck.assert_called_once()
        self.assertEqual(self.source.read_bytes(), original)
        self.assertEqual(inspect(self.output)['version'], 1)
        with self.assertRaises(ValueError):
            create(self.source, self.output, version=1)
        with self.assertRaises(ValueError):
            inspect(self.source)
        with self.output.open('r+b') as f:
            f.seek(self.offset + 1024 + 20)
            f.write(b'\xff')
        with self.assertRaises(ValueError):
            inspect(self.output)

    def test_fields(self):
        sb = seal(self.root.read_bytes()[1024:1536])
        validate(sb, 32)
        for offset in (56, 76, 496, 500, 504, 508):
            damaged = bytearray(sb)
            damaged[offset] ^= 1
            with self.assertRaises(ValueError):
                validate(damaged, 32)
            if offset != 508:
                struct.pack_into('<I', damaged, 508, zlib.crc32(damaged[:508]))
                with self.assertRaises(ValueError):
                    validate(damaged, 32)
        with self.root.open('r+b') as f:
            write_sector(f, 2, sb)
        with self.assertRaisesRegex(ValueError, 'RockFS'):
            require_idle(self.root)
        with self.assertRaisesRegex(ValueError, 'RockFS'):
            replay(self.root)

    def test_pending_and_failed_check(self):
        with patch('rockfs.subprocess.run', side_effect=OSError('failed check')):
            with self.assertRaises(OSError):
                create(self.source, self.output, version=1)
        self.assertFalse(self.output.exists())
        with self.source.open('r+b') as f:
            write_sector(f, self.offset // 512 + 32, header(32, 1))
        with self.assertRaisesRegex(ValueError, 'idle'):
            create(self.source, self.output, version=1)
        self.assertFalse(self.output.exists())


class MetadataTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / 'root.img'
        self.source = self.root.with_name('ext2.img')
        self.output = self.root.with_name('rfs.img')
        # one 1 KiB group with eleven allocated inode records and root data
        root = bytearray(64*1024)
        sb = memoryview(root)[1024:1536]
        struct.pack_into('<11I', sb, 0, 32, 64, 0, 54, 21, 1, 0, 0, 8192, 8192, 32)
        struct.pack_into('<HH', sb, 56, 0xef53, 1)
        struct.pack_into('<II', sb, 72, 0, 1)
        struct.pack_into('<IH', sb, 84, 11, 128)
        struct.pack_into('<IIIHHH', root, 2048, 3, 4, 5, 54, 21, 1)
        root[3072:4096] = ((1 << 9)-1 | (((1 << (8192-63))-1)<<63)).to_bytes(1024,'little')
        root[4096:5120] = ((1 << 11)-1 | (((1 << (8192-32))-1)<<32)).to_bytes(1024,'little')
        struct.pack_into('<H', root, 5*1024+128, 0o40755)
        self.root.write_bytes(root)
        provision(self.root)
        boot = self.root.with_name('boot.img')
        boot.write_bytes(bytes(510)+b'\x55\xaa')
        install(self.source, boot, self.root)
        self.offset, self.size = partition(self.source)
        self.limit = 128

    def make_image(self):
        with patch('rockfs.subprocess.run'):
            create(self.source,self.output,version=2)
        self.assertEqual(inspect(self.output)['version'],2)

    def test_v2_metadata(self):
        original=self.source.read_bytes()
        self.make_image()
        self.assertEqual(self.source.read_bytes(),original)
        sealed=self.output.read_bytes()
        with patch('rockfs.subprocess.run') as fsck:
            check(self.output)
            fsck.assert_called_once()
        self.assertEqual(self.output.read_bytes(),sealed)
        for rel in (2048+28,3072+2,4096+1,5*1024+128+4):
            with self.output.open('r+b') as f:
                f.seek(self.offset+rel)
                byte=f.read(1)
                f.seek(self.offset+rel)
                f.write(bytes([byte[0]^1]))
            with patch('rockfs.subprocess.run') as fsck:
                with self.assertRaises(ValueError):
                    check(self.output)
                fsck.assert_not_called()
            self.output.write_bytes(sealed)

    def test_header_repair(self):
        self.make_image()
        original = self.output.read_bytes()
        base = self.offset//512
        tail = base+self.limit+RESERVED-1
        primary = original[self.offset+1024:self.offset+1536]
        self.assertEqual(original[tail*512:(tail+1)*512], primary)
        for sector in (base+2, tail):
            with self.output.open('r+b') as f:
                write_sector(f, sector, bytes(512))
            damaged = self.output.read_bytes()
            restored = self.root.with_name(f'repaired-{sector}.img')
            with patch('rockfs.subprocess.run') as fsck:
                with self.assertRaises(ValueError):
                    inspect(self.output)
                repair_header(self.output, restored)
                fsck.assert_called_once()
            self.assertEqual(restored.read_bytes(), original)
            self.assertEqual(self.output.read_bytes(), damaged)
            self.output.write_bytes(original)
        # both copies valid but inconsistent cannot be resolved by guessing
        other = bytearray(primary)
        other[44] ^= 1
        with self.output.open('r+b') as f:
            write_sector(f, tail, seal(other, 2, BACKUP))
        with patch('rockfs.subprocess.run') as fsck:
            with self.assertRaises(ValueError):
                repair_header(self.output, self.root.with_name('ambiguous.img'))
            fsck.assert_not_called()
        self.output.write_bytes(original)
        with self.output.open('r+b') as f:
            write_sector(f, base+2, bytes(512))
            f.seek(self.offset+3072)
            f.write(b'\x00')
        with patch('rockfs.subprocess.run') as fsck:
            with self.assertRaises(ValueError):
                repair_header(self.output, self.root.with_name('metadata-bad.img'))
            fsck.assert_not_called()
        self.assertFalse(self.root.with_name('metadata-bad.img').exists())
        self.output.write_bytes(original)
        with self.output.open('r+b') as f:
            write_sector(f, base+self.limit, header(self.limit, 1))
        with self.assertRaises(ValueError):
            repair_header(self.output, self.root.with_name('pending.img'))

    def test_full_sector_integrity_and_repair(self):
        original = self.source.read_bytes()
        with patch('rockfs.subprocess.run'):
            create(self.source, self.output, block_checksums=True)
        self.assertEqual(self.source.read_bytes(), original)
        self.assertEqual(inspect(self.output)['sector_checksums'], 'enabled')
        base = self.offset//512
        limit = self.limit+crc_sectors(self.limit)
        self.assertEqual(partition(self.output), (self.offset, (limit+RESERVED)*512))
        reference = self.root.with_name('reference.img')
        sealed = self.output.read_bytes()
        reference.write_bytes(sealed)
        # data and metadata sectors, a checksum table payload and its footer
        for pos in (self.offset+20*512+5, self.offset+60*512+17,
                    self.offset+self.limit*512+7, self.offset+self.limit*512+508):
            broken = bytearray(sealed)
            broken[pos] ^= 1
            self.output.write_bytes(broken)
            restored = self.root.with_name(f'restored-{pos}.img')
            with patch('rockfs.subprocess.run') as fsck:
                with self.assertRaises(ValueError):
                    check(self.output)
                fsck.assert_not_called()
                self.assertEqual(repair_blocks(self.output, reference, restored), 1)
                self.assertEqual(fsck.call_count, 2)
            self.assertEqual(restored.read_bytes(), sealed)
            self.assertEqual(self.output.read_bytes(), broken)
        # a table with both its payload and footer damaged is not authoritative
        broken = bytearray(sealed)
        broken[self.offset+self.limit*512+7] ^= 1
        broken[self.offset+self.limit*512+508] ^= 1
        self.output.write_bytes(broken)
        with patch('rockfs.subprocess.run'):
            with self.assertRaisesRegex(ValueError, 'no matching recovery information'):
                repair_blocks(self.output, reference, self.root.with_name('unsafe.img'))
        self.assertFalse(self.root.with_name('unsafe.img').exists())
        # a valid but older reference cannot supply a sector with different content
        self.output.write_bytes(sealed)
        with self.output.open('r+b') as f:
            write_sector(f, base+60, b'X'*512)
            sector_scan(f, base, self.limit, 'seal')
            write_sector(f, base+60, bytes(512))
        with patch('rockfs.subprocess.run'):
            with self.assertRaisesRegex(ValueError, 'reference does not match'):
                repair_blocks(self.output, reference, self.root.with_name('stale.img'))
        self.assertFalse(self.root.with_name('stale.img').exists())
        # recovery of the primary, data and checksum sector in the same undo transaction
        self.output.write_bytes(sealed)
        with self.output.open('r+b') as f:
            for i, sector in enumerate((2, 60, self.limit)):
                before = sealed[(base+sector)*512:(base+sector+1)*512]
                write_sector(f, base+limit+1+2*i, record(i, sector, before))
                write_sector(f, base+sector, bytes(512))
            write_sector(f, base+limit, header(limit, 3))
        restored = self.root.with_name('rolled-back.img')
        with patch('rockfs.subprocess.run'):
            recover(self.output, restored)
            check(restored)
        self.assertEqual(restored.read_bytes()[self.offset:self.offset+limit*512], sealed[self.offset:self.offset+limit*512])
        # a full checksum image still supports redundant primary repair
        self.output.write_bytes(sealed)
        with self.output.open('r+b') as f:
            write_sector(f, base+2, bytes(512))
        restored = self.root.with_name('repaired-primary.img')
        with patch('rockfs.subprocess.run'):
            repair_header(self.output, restored)
        self.assertEqual(restored.read_bytes(), sealed)

    def test_recovery(self):
        self.make_image()
        original=self.output.read_bytes()
        base=self.offset//512
        with self.output.open('r+b') as f:
            before=original[self.offset+1024:self.offset+1536]
            write_sector(f,base+self.limit+1,record(0,2,before))
            write_sector(f,base+self.limit,header(self.limit,1))
            write_sector(f,base+2,bytes(512))
        damaged=self.output.read_bytes()
        recovered=self.root.with_name('recovered.img')
        with patch('rockfs.subprocess.run'):
            recover(self.output,recovered)
        self.assertEqual(self.output.read_bytes(),damaged)
        self.assertEqual(inspect(recovered)['version'],2)
        self.assertEqual(recovered.read_bytes()[self.offset:self.offset+self.limit*512], original[self.offset:self.offset+self.limit*512])
        with self.output.open('r+b') as f:
            f.seek(self.offset+(self.limit+1)*512+12)
            f.write(b'\xff')
        with patch('rockfs.subprocess.run') as fsck:
            with self.assertRaises(ValueError):
                recover(self.output,self.root.with_name('bad.img'))
            fsck.assert_not_called()
        self.assertFalse(self.root.with_name('bad.img').exists())


if __name__ == '__main__':
    unittest.main()
