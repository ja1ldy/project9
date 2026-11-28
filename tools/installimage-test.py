# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
"""Host tests for Project9 image state handling; no e2fsprogs needed."""
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from installimage import check, create, partition, refresh, root_superblock, require_clean_root


class ImageTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.directory = Path(self.tmp.name)
        self.boot = self.directory / "boot.img"
        self.root = self.directory / "root.img"
        self.image = self.directory / "install.img"
        mbr = bytearray(512)
        mbr[510:512] = b"\x55\xaa"
        self.boot.write_bytes(mbr)
        self.write_root()

    def write_root(self, state=1, creator=0):
        data = bytearray(4096)
        struct.pack_into("<HH", data, 1024 + 56, 0xef53, state)
        struct.pack_into("<I", data, 1024 + 72, creator)
        data[1024 + 104:1024 + 120] = bytes(range(16))
        self.root.write_bytes(data)

    def test_clean(self):
        create(self.image, self.boot, self.root)
        self.assertEqual(partition(self.image), (1048576, 4096))
        with patch("installimage.subprocess.run") as fsck:
            check(self.image, "e2fsck")
            fsck.assert_called_once()

    def test_dirty_and_foreign_creator(self):
        for state, creator in ((0, 0), (2, 0), (3, 0), (1, 1)):
            self.write_root(state, creator)
            with self.assertRaises(ValueError):
                create(self.image, self.boot, self.root)
            self.assertFalse(self.image.exists())

    def test_dirty_existing_image_not_replaced(self):
        create(self.image, self.boot, self.root)
        offset, _ = partition(self.image)
        with self.image.open("r+b") as f:
            f.seek(offset + 1024 + 58)
            f.write(b"\0\0")
        before = self.image.read_bytes()
        with patch("installimage.subprocess.run"):
            with self.assertRaisesRegex(ValueError, "not clean"):
                check(self.image, "e2fsck")
        with self.assertRaisesRegex(ValueError, "not clean"):
            refresh(self.image, self.boot)
        self.assertEqual(self.image.read_bytes(), before)

    def test_bad_superblock(self):
        self.root.write_bytes(bytes(1100))
        with self.assertRaises(ValueError):
            root_superblock(self.root)


if __name__ == "__main__":
    unittest.main()
