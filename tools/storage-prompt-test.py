# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

import io
import os
from pathlib import Path
import runpy
from types import SimpleNamespace
import unittest
from unittest.mock import Mock

Guest = runpy.run_path(str(Path(__file__).with_name("storage-test.py")))["Guest"]


class PromptTests(unittest.TestCase):
    def guest(self, initial, remaining=b""):
        readfd, writefd = os.pipe()
        with os.fdopen(writefd, "wb") as writer:
            writer.write(remaining)
        reader = os.fdopen(readfd, "rb")
        self.addCleanup(reader.close)
        vm = Guest.__new__(Guest)
        vm.label = "prompt-test"
        vm.buffer = initial
        vm.tail = initial
        vm.timeout = 1
        vm.serial = False
        vm.second_cpu = False
        vm.process = SimpleNamespace(stdout=reader)
        vm.log = io.BytesIO()
        self.addCleanup(vm.log.close)
        vm.send = Mock()
        vm.say = Mock()
        return vm

    def test_marker_and_prompt(self):
        for newline in (b"\n", b"\r\n"):
            with self.subTest(newline=newline):
                marker = b"\nhw.usb=usb0" + newline
                vm = self.guest(b"sysctl hw.usb" + marker + b"my# ")
                self.assertEqual(vm.run("sysctl hw.usb", rb"\nhw\.usb=usb0\r?\n"), marker)
                self.assertEqual(vm.buffer, b"")
                vm.send.assert_called_once_with(b"sysctl hw.usb\n")

    def test_split_prompt(self):
        vm = self.guest(b"head -1 /dev/usb0\r\nnative usb first disk\r\nmy", b"# ")
        self.assertEqual(vm.run("head -1 /dev/usb0", rb"\nnative usb first disk\r?\n"),
                         b"\nnative usb first disk\r\n")
        self.assertEqual(vm.buffer, b"")

    def test_prompt_in_next_read(self):
        vm = self.guest(b"sysctl hw.usb\nhw.usb=usb0\n", b"my# ")
        self.assertEqual(vm.run("sysctl hw.usb", rb"\nhw\.usb=usb0\r?\n"), b"\nhw.usb=usb0\n")

    def test_missing_marker(self):
        vm = self.guest(b"sysctl hw.usb\nhw.usb=\nmy# ")
        with self.assertRaisesRegex(RuntimeError, "without its success marker"):
            vm.run("sysctl hw.usb", rb"\nhw\.usb=usb0\r?\n")

    def test_marker_without_newline(self):
        vm = self.guest(b"stability\nSTABILITY TESTS PASSED\nmy# ")
        self.assertEqual(vm.run("stability", b"STABILITY TESTS PASSED"), b"STABILITY TESTS PASSED")

    def test_not_a_prompt(self):
        vm = self.guest(b"stability\nSTABILITY TESTS PASSEDmy# ")
        with self.assertRaisesRegex(RuntimeError, "closed its serial output"):
            vm.run("stability", b"STABILITY TESTS PASSED")


if __name__ == "__main__":
    unittest.main()
