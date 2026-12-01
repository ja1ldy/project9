# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import Mock, call

storage = runpy.run_path(str(Path(__file__).with_name("storage-test.py")))


class USBTests(unittest.TestCase):
    def test_disposable_disks(self):
        with tempfile.TemporaryDirectory() as directory:
            disks = storage["usbdisks"](Path(directory), "ohci")
            self.assertEqual(len(disks), 12)
            self.assertEqual(len({drive for drive, _ in disks}), 12)
            self.assertEqual(len({path for _, path in disks}), 12)
            for index, (_, path) in enumerate(disks):
                marker = (b"native usb first disk\n" if index == 0 else
                          b"native usb replacement disk\n")
                self.assertEqual(path.read_bytes(), marker.ljust(4096, b"\0"))

    def test_legacy_drive_lifetime(self):
        with tempfile.TemporaryDirectory() as directory:
            disks = storage["usbdisks"](Path(directory), "ehci")
            available = {drive for drive, _ in disks}
            attached = {"stick": disks[0][0]}
            used = [disks[0][0]]
            vm = Mock()

            def request(command, arguments):
                if command == "device_del":
                    available.remove(attached.pop(arguments["id"]))
                elif command == "device_add":
                    drive = arguments["drive"]
                    self.assertIn(drive, available)
                    self.assertNotIn(drive, used)
                    self.assertFalse(attached)
                    self.assertEqual(arguments["driver"], "usb-storage")
                    self.assertEqual(arguments["bus"], "host.0")
                    attached[arguments["id"]] = drive
                    used.append(drive)
                else:
                    self.fail(f"unexpected QMP command: {command}")

            storage["usbhotplug"](vm, request, disks)
            self.assertEqual(used, [drive for drive, _ in disks])
            self.assertEqual(attached, {"replacement11": disks[-1][0]})
            self.assertEqual(vm.send.call_args_list,
                             [call(b"stability usbhold /dev/usb0\n"), call(b"\n")])
            vm.see.assert_any_call(b"USB STALE HANDLE TEST PASSED")
            self.assertEqual(vm.see.call_args_list.count(call(b"usb: detached /dev/usb0")), 11)
            self.assertEqual(vm.run.call_args_list.count(
                call("sysctl hw.usb", rb"\nhw.usb=\r?\n")), 10)
            self.assertEqual(vm.run.call_args_list.count(
                call("sysctl hw.usb", rb"\nhw.usb=usb0\r?\n")), 11)
            self.assertEqual(vm.run.call_args_list.count(
                call("head -1 /dev/usb0", rb"\nnative usb replacement disk\r?\n")), 11)


if __name__ == "__main__":
    unittest.main()
