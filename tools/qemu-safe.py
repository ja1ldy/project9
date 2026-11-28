# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
"""Run QEMU with offline preen and transactional host-side image publication."""
import argparse
import fcntl
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile

from installimage import check, partition, recover


def fsync_directory(directory):
    fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def checked_copy(image, destination, e2fsck):
    """Return a verified image; repair only on a new copy, never force clean."""
    if partition(image) is None:
        raise ValueError("expected a Project9 install disk")
    try:
        check(image, e2fsck)
        return image
    except (ValueError, subprocess.CalledProcessError):
        print(f"Project9: preening offline copy {image}", flush=True)
        recover(image, destination, e2fsck)
        check(destination, e2fsck)
        return destination


def launch(image, mode, qemu, e2fsck, memory, cpus, cpu, accel, display):
    image = Path(os.path.abspath(image))
    # do not let a symlink or another cooperating/raw qemu writer change
    # the base disk while preparing the private copy or publishing it
    fd = os.open(image, os.O_RDWR | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, "r+b") as source:
        original = os.fstat(source.fileno())
        if not stat.S_ISREG(original.st_mode):
            raise ValueError("expected a regular disk image")
        try:
            fcntl.lockf(source, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as error:
            raise ValueError("stop all QEMU sessions using this disk first") from error
        session = Path(tempfile.mkdtemp(prefix=".p9-session-", dir=image.parent))
        work = session / "working.img"
        try:
            with work.open("xb") as target:
                os.fchmod(target.fileno(), 0o600)
                shutil.copyfileobj(source, target, 1024 * 1024)
                target.flush()
                os.fsync(target.fileno())
            candidate = checked_copy(work, session / "preened-before.img", e2fsck)
            command = [qemu, "-accel", accel, "-cpu", cpu, "-m", memory,
                       "-smp", str(cpus), "-serial", "mon:stdio", "-vga", "std",
                       "-drive", f"file={str(candidate).replace(',', ',,')},format=raw,cache=writethrough"]
            if os.path.exists("/dev/urandom"):
                command += ["-object", "rng-random,filename=/dev/urandom,id=p9rng",
                            "-device", "virtio-rng-pci,rng=p9rng,disable-modern=on"]
            if display:
                command += ["-display", display]
            if mode == "live":
                print("Project9: disposable session; all disk changes will be discarded.", flush=True)
            else:
                print("Project9: persistent session; changes published only after offline verification.", flush=True)
            # the subprocess call waits for qemu to exit including gui window close
            result = subprocess.run(command)
            if result.returncode:
                raise RuntimeError(f"QEMU exited with status {result.returncode}")
            if mode == "live":
                shutil.rmtree(session)
                print("Project9: original disk unchanged.", flush=True)
                return
            candidate = checked_copy(candidate, session / "preened-after.img", e2fsck)
            # publication is same filesystem and atomic retain the exact
            # previous disk in a private directory even when preen succeeds
            current = os.lstat(image)
            if (current.st_dev, current.st_ino, current.st_size, current.st_mtime_ns) != (
                    original.st_dev, original.st_ino, original.st_size, original.st_mtime_ns):
                raise ValueError("base image changed during the session; refusing to publish")
            previous = session / "previous.img"
            os.link(image, previous, follow_symlinks=False)
            fsync_directory(session)
            os.chmod(candidate, 0o600)
            with candidate.open("rb") as checked:
                os.fsync(checked.fileno())
            os.replace(candidate, image)
            fsync_directory(image.parent)
            fsync_directory(session)
            # only remove our private temporary images never remove backup
            for path in session.glob("*.img"):
                if path != previous:
                    path.unlink()
            print(f"Project9: checked disk saved to {image}\nPrevious image: {previous}", flush=True)
        except BaseException:
            print(f"Project9: session files retained at {session}; inspect them before retrying.",
                  file=sys.stderr, flush=True)
            raise


def main():
    p = argparse.ArgumentParser(description=__doc__)
    mode = p.add_mutually_exclusive_group(required=True)
    mode.add_argument("--disk", dest="mode", action="store_const", const="disk")
    mode.add_argument("--live", dest="mode", action="store_const", const="live")
    p.add_argument("image", type=Path)
    p.add_argument("--qemu", default="qemu-system-i386")
    p.add_argument("--e2fsck", default="e2fsck")
    p.add_argument("--memory", default="512M")
    p.add_argument("--cpus", type=int, choices=range(1, 9), default=3)
    p.add_argument("--cpu", default="max")
    p.add_argument("--accel", default="tcg")
    p.add_argument("--display")
    args = p.parse_args()
    try:
        launch(args.image, args.mode, args.qemu, args.e2fsck, args.memory,
               args.cpus, args.cpu, args.accel, args.display)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        p.exit(1, f"project9: {error}\n")


if __name__ == "__main__":
    main()
