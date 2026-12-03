<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Troubleshooting

## USB flashing

On the Linux host, first identify the removable device:

```sh
lsblk -o NAME,SIZE,MODEL,TRAN,RM,MOUNTPOINTS
```

The device name may change. If the intended disposable USB is `/dev/sdb`,
verify it is a block device and check its capacity:

```sh
ls -l /dev/sdb
sudo blockdev --getsize64 /dev/sdb
```

A regular file at `/dev/sdb` is not the USB, even if sysfs makes `lsblk`
list a device with that name. Earlier SL510 testing encountered this exact
failure: writing and comparing a regular file produced a false success.
Unplug the USB, remove only the erroneous regular file (`sudo test -f
/dev/sdb && sudo rm -- /dev/sdb`), reconnect and identify it again. Do not
manually create block devices or guess major/minor numbers.

After confirming the target and unmounting all its partitions, write the
SDK test image. **This overwrites the selected USB.**

```sh
sudo test -b /dev/sdb && sudo dd if=build/i386/libc-install.img \
  of=/dev/sdb bs=4M status=progress conv=fsync,nocreat
```

If the write succeeds, run `sync` and `sudo blockdev --flushbufs /dev/sdb`.
Ensure the partitions remain unmounted, unplug/reconnect and reidentify the
device before comparison. If it is still the intended `/dev/sdb`:

```sh
sudo test -b /dev/sdb && sudo cmp \
  -n "$(stat -c%s build/i386/libc-install.img)" \
  build/i386/libc-install.img /dev/sdb && echo 'USB VERIFIED'
```

Flush with `sync` and safely remove the unmounted device. If a USB reports
zero capacity, repeatedly disconnects or returns read errors, inspect host
`dmesg` and try another port or known-good disposable USB. Do not use
unverified media to diagnose a driver regression. Never flash the host
system disk.

## Symptom map

| Symptom | Check first | Guide |
| --- | --- | --- |
| No boot menu | BIOS boot device, correctly flashed image | [Boot](boot.md) |
| Black screen after menu | `boot fb=vesa` or `text` | [Graphics](graphics.md) |
| Still 1024x768 | `sysctl hw.display`, exact GM45 diagnostic | [Graphics](graphics.md) |
| No backlight adjustment | `hw.panel`, `hw.brightness`, effective root | [Hardware](hardware.md) |
| UDP `EAGAIN` or pledge child failure | `randomseed`, `libctest netpledge`, first child error | [Networking](networking.md) |
| Network link down | `ifconfig -a`, supported adapter, cable | [Networking](networking.md) |
| TLS fails | trusted entropy, clock, DNS, CA and certificate validation | [Entropy/TLS](entropy-tls.md) |
| Cannot start X11 | `hw.display`, console session, server diagnostics | [TinyX](tinyx.md) |
| Boot root unavailable | correct root mode and storage controller | [Hardware](hardware.md), [recovery](../NATIVE-RECOVERY.md) |
| Build fails after copying source | stale generated dependency paths or toolchain | [Build warnings](build-warnings.md) |

## Report a reproducible failure

Save the exact command and first error, source revision (`git rev-parse
HEAD` on the host), boot mode, GPU or NIC identification, root filesystem
and whether the problem occurs in QEMU or on physical hardware. Collect
`dmesg` as root when the system remains usable. Do not disclose passwords,
private keys, entropy seeds, or real user data. Use one change at a time
and retain a known-good boot path. See [testing](testing.md).
