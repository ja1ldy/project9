# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

import fcntl
import os
from pathlib import Path
import pty
import re
import select
import shlex
import shutil
import struct
import subprocess
import tempfile
import termios
import time

from installer_sets import SETS

ROOT = Path(__file__).resolve().parent.parent
CC = shlex.split(os.environ.get("HOSTCC", "cc"))


def build(target, includes, sources, *flags):
    subprocess.run(CC + ["-Wall", "-Wextra", "-Werror", "-D_GNU_SOURCE",
                         "-I" + str(includes), "-idirafter", str(ROOT / "include"),
                         *map(str, sources), *flags, "-o", str(target)], check=True)


def hostnames(work):
    source = work / "hostname-test.c"
    source.write_text(r'''#include <assert.h>
#include <string.h>
#include "p9hostname.h"
int main(void) {
    const char *valid[] = {P9_DEFAULT_HOSTNAME, "sl510.home.arpa", "testhost", "a-1.B2", 0};
    const char *invalid[] = {"", ".host", "host.", "a..b", "-host", "host-", "a.-b", "a-.b", "a b", "a_b", "a/b", "a\n", 0};
    for (int i = 0; valid[i]; i++) assert(p9_valid_hostname(valid[i]));
    for (int i = 0; invalid[i]; i++) assert(!p9_valid_hostname(invalid[i]));
    char longname[65];
    for (int i = 0; i < 64; i++) longname[i] = 'a';
    longname[64] = 0;
    assert(!p9_valid_hostname(longname));
    longname[63] = 0;
    assert(p9_valid_hostname(longname));
    char host[P9_HOSTNAME_MAX+1];
    const char cfg[] = "# host\n  sl510.home.arpa\r\n";
    assert(p9_parse_hostname(cfg, sizeof(cfg)-1, host));
    assert(!strcmp(host, "sl510.home.arpa"));
    assert(!p9_parse_hostname("a\nb\n", 4, host));
    assert(!p9_parse_hostname("a\0b", 3, host));
    return 0;
}
''')
    target = work / "hostname-test"
    build(target, ROOT / "include", [source])
    subprocess.run([target], check=True)
    assert (ROOT / "rootfs/etc/hostname").read_text().splitlines()[-1] == "my.domain"
    print("default and dotted hostname validation tests passed")


def installer(work):
    inc = ROOT / "usr/curses/openbsd"
    target = work / "install"
    lib = work / "libopenbsd-curses.a"
    from concurrent.futures import ThreadPoolExecutor
    def compile_curses(source):
        obj = work / (source.replace("/", "_") + ".o")
        subprocess.run(CC + ["-D_DEFAULT_SOURCE", "-I" + str(inc),
                        "-I" + str(inc / "generated"), "-DNDEBUG", "-DNCURSES_WIDECHAR=0",
                        "-ffunction-sections", "-fdata-sections", "-fno-pie", "-Os", "-w",
                        "-c", str(inc / source), "-o", str(obj)], check=True)
        return str(obj)
    with ThreadPoolExecutor(max_workers=4) as pool:
        objs = list(pool.map(compile_curses, (inc / "sources.list").read_text().splitlines()))
    subprocess.run(["ar", "rcs", str(lib), *objs], check=True)
    build(target, inc, [ROOT / "usr/install/main.c", ROOT / "tools/installer-test.c", lib],
          "-no-pie", "-Wl,--gc-sections", "-Wl,--wrap=getuid,--wrap=chdir,--wrap=fopen,--wrap=execve,--wrap=newterm")
    cases = [("", b"erase hd1\n", 0, b"y\n"), ("", b"erase hd1\n", 0, b"\n"),
             ("", b"yes\n", 1, b"n\n"), ("newfs", b"erase hd1\n", 1, b"n\n"),
             ("pax", b"erase hd1\n", 1, b"y\n"), ("sha256", None, 1, b"n\n"),
             ("", b"\x1b", 1, b"n\n"),
             ("", b"erase hd1\n", 0, b"n\n"),
             ("", b"erase hd1\n", 0, b"y\n"),
             ("", b"erase hd1\n", 0, b"n\n"), ("", b"erase hd1\n", 1, b"n\n"),
             ("", b"\x1b", 1, b"n\n"), ("", b"\x1b", 1, b"n\n"),
             ("", None, 1, b"n\n"), ("", None, 1, b"n\n"),
             ("", b"erase hd1\n", 0, b"n\n"), ("", b"erase hd1\n", 0, b"n\n"),
             ("mkfs.rfs", b"erase hd1\n", 1, b"n\n"), ("fsck.rfs", b"erase hd1\n", 1, b"n\n")]
    cases += [("", b"erase hd1\n", 0, b"custom\n"),
              ("", b"erase hd1\n", 0, b"server\n"),
              ("xterm.tar.gz", b"erase hd1\n", 1, b"y\n"),
              ("", None, 1, b"n\n"),
              ("", b"erase hd1\n", 1, b"n\n"),
              ("", b"\x1b", 1, b"n\n"),
              ("installboot", b"erase hd1\n", 1, b"n\n"),
              ("", b"erase hd1\n", 0, b"n\n"),
              ("cancel", b"erase hd1\n", 1, b"n\n"),
              ("", b"erase hd1\n", 0, b"n\n")]
    for i, (fail, confirm, expected, sdk) in enumerate(cases):
        master, slave = pty.openpty()
        process = None
        try:
            rows, cols = (17, 59) if i == 14 else (18, 60) if i == 28 else (24, 80)
            fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
            original = termios.tcgetattr(slave)
            host = work / f"hostname-{i}"
            env = dict(os.environ, P9_TEST_HOST=str(host), P9_TEST_FAIL=fail, TERM="project9", P9_TEST_TERMINFO=str(ROOT / "rootfs/usr/share/terminfo"), TERMINFO="/nonexistent-p9-test-terminfo", TERMINFO_DIRS="/nonexistent-p9-test-terminfo")
            sizes = work / f"sets-{i}"
            sizes.write_text("P9SETS3\n" + "".join(f"{name} 1000 10\n" for name in SETS)
                             + ("unexpected 1 1\n" if i == 22 else ""))
            net = work / f"net-{i}"
            env.update(P9_TEST_SETS=str(sizes), P9_TEST_NET=str(net))
            if i == 23: env["P9_TEST_CHANGED"] = "1"
            if i == 11:
                del env["TERM"]
            elif i == 12:
                env.update(TERM="", LINES="5", COLUMNS="12")
            elif i == 13:
                env["TERM"] = "p9-invalid-terminal"
            elif i == 14:
                env.update(LINES="24", COLUMNS="80")
            large = i in (7, 8, 16)
            rockfs = i in (15,16,17,18,26)
            provision = i in (9, 10)
            env["P9_TEST_POLICY"] = str(work / f"policy-{i}")
            name = b"" if i == 1 else b"sl510.home.arpa" if i == 0 else b"a"*63 if i == 28 else b"testhost"
            if large: env["P9_TEST_LARGE"] = "1"
            process = subprocess.Popen([target], stdin=slave, stdout=slave, stderr=slave, env=env)
            output = bytearray()

            def see(marker):
                deadline = time.monotonic() + 5
                while marker not in output and time.monotonic() < deadline:
                    if select.select([master], [], [], 0.1)[0]:
                        output.extend(os.read(master, 65536))
                assert marker in output, (marker, bytes(output[-800:]))

            chosen = ("development" if sdk == b"y\n" else "desktop" if sdk == b"\n" else
                      "minimal" if sdk == b"n\n" else sdk.decode().strip())
            if i == 8: chosen = "server"
            if confirm is not None:
                for marker, value in ((b"disk:", b"\n" if large else b"hd1\n"),
                                      (b"filesystem:", b"rfs 64\n" if i == 26 else b"ext2 16\n" if i == 24 else b"rfs-small\n" if i == 16 else b"\x1b[B\n" if i == 15 else b"rfs\n" if rockfs else b"\n" if i == 7 else b"\x1b[B\n" if large else b"ext2\n"),
                                      (b"hostname:", name+b"\n"), (b"profile:", b"\x1b[B\n" if i == 8 else b"development\n" if i == 24 else chosen.encode()+b"\n")):
                    see(marker)
                    os.write(master, value)
                if i == 24:
                    see(b"Selected sets do not fit")
                    os.write(master, b"\x1b")
                else:
                    if i == 19:
                        see(b"component:")
                        os.write(master,b"\x1b[B xterm\nnetwork\nnetwork\n\n")
                        # toggle x11 with the keyboard then xterm with its name
                    see(b"network:")
                    os.write(master,b"static\n" if i == 20 else b"\x1b[B\n" if i == 19 else b"\n")
                    if i == 20:
                        for marker,value in ((b"address:",b"10.0.2.15\n"),(b"netmask:",b"255.255.255.0\n"),(b"gateway:",b"10.0.2.2\n"),(b"nameserver:",b"10.0.2.3\n")):
                            see(marker); os.write(master,value)
                    see(b"accounts:")
                    os.write(master,b"p\n" if provision else b"n\n")
                if provision:
                    see(b"input hidden")
                    os.write(master, b"root-test-password\n")
                    see(b"Retype password:")
                    os.write(master, b"wrong-password\n")
                    see(b"Passwords do not match")
                    if i == 10:
                        os.write(master,b"\x1b")
                    if i == 9:
                        os.write(master,b"\nroot-test-password\nroot-test-password\n")
                        see(b"user:")
                        os.write(master, b"alice\n")
                        see(b"Primary numeric group")
                        os.write(master, b"7350\n")
                        see(b"Set the local user password")
                        os.write(master, b"user-test-password\nuser-test-password\n")
                        see(b"administrator (y/n):")
                        os.write(master, b"y\n")
                if i not in (10,24):
                    see(b"review:")
                    os.write(master,b"\n")
                    see(b"confirmation:")
                    os.write(master, confirm)
            if expected == 0:
                see(b"Press Enter to exit")
                os.write(master,b"\n")
            process.wait(5)
            while select.select([master], [], [], 0.05)[0]:
                output.extend(os.read(master, 65536))
            assert process.returncode == expected, bytes(output[-800:])
            assert termios.tcgetattr(slave) == original, "terminal state was not restored"
            if i == 13:
                assert b"terminal type 'p9-invalid-terminal'" in output
            if i == 14:
                assert b"terminal must be at least 60 by 18" in output
            if provision:
                assert b"root-test-password" not in output and b"user-test-password" not in output
                if i == 9:
                    assert b"ACCOUNT ROOT" in output and b"ACCOUNT USER" in output
                    assert (work / f"policy-{i}").read_text() == "permit alice as root\n"
                else:
                    assert b"ACCOUNT ROOT" not in output
            commands = re.findall(rb"EXEC /bin/([\w.]+)", output)
            if expected == 0:
                assert b"\x1b[44m" in output and b"[  OK  ]" in output
                expected_sets = (SETS if chosen == "development" else SETS[:-1] if chosen == "desktop" else
                                 ("base","editors","network","utilities","manuals") if chosen == "server" else
                                 ("base","x11","xterm") if chosen == "custom" else ("base",))
                assert commands == ([b"sha256",b"fdisk",b"mkfs.rfs" if rockfs else b"newfs",b"mount"] +
                                    [b"pax"]*len(expected_sets) + [b"sync",b"umount",b"fsck.rfs" if rockfs else b"fsck",b"installboot",b"sync"])
                assert re.findall(rb"EXEC /bin/pax -rzf /sets/([a-z0-9]+)\.tar.gz",output) == [n.encode() for n in expected_sets]
                assert net.read_text() == ("dhcp\n" if i == 19 else "static 10.0.2.15 255.255.255.0 10.0.2.2 10.0.2.3\n" if i == 20 else "manual\n")
                assert host.read_bytes() == (name or b"my.domain") + b"\n"
                assert b"[1/" in output and b"Total disk installation time:" in output
                if i in (7,16):
                    assert b"EXEC /bin/fdisk -iy -m 2048 hd1" in output
                elif i == 26:
                    assert b"EXEC /bin/fdisk -iy -m 64 hd1" in output
                else:
                    assert b"EXEC /bin/fdisk -iy hd1" in output
            elif fail in ("pax", "xterm.tar.gz", "cancel"):
                assert commands[-1] == b"umount" and b"installboot" not in commands
            elif fail in ("newfs", "mkfs.rfs"):
                assert commands[-1] == fail.encode() and b"mount" not in commands
            elif fail == "fsck.rfs":
                assert commands[-1] == b"fsck.rfs" and b"installboot" not in commands
            elif fail == "installboot":
                assert commands[-1] == b"installboot" and commands[-2] == b"fsck"
            else:
                assert commands == [b"sha256"]
            if expected and fail not in ("fsck.rfs", "installboot"):
                assert not host.exists()
        finally:
            if process and process.poll() is None:
                process.kill()
                process.wait()
            os.close(master)
            os.close(slave)
    print(f"installer {len(cases)} terminal and command order tests passed")


def utilities(work):
    inc = work / "native"
    inc.mkdir()
    (inc / "types.h").write_text("typedef unsigned int uint; typedef unsigned char uchar;\n")
    (inc / "user.h").write_text('''#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#define printf dprintf
static inline int parseuint(const char *s, unsigned *v) {
  char *end; unsigned long n;
  if(!*s || *s == '-') return -1;
  errno = 0; n = strtoul(s, &end, 10);
  if(errno || *end || n > UINT_MAX) return -1;
  *v = n; return 0;
}
''')
    # use the host libc to exercise the same native text routines
    for name in ("rev", "expand", "fold", "comm"):
        src = [ROOT / "usr/bin" / (name + ".c")]
        if name == "comm":
            src.append(ROOT / "usr/lib/text.c")
        build(work / name, inc, src, "-Wno-sign-compare")

    def output(name, data, *args):
        return subprocess.run([work / name, *args], input=data, capture_output=True, check=True).stdout

    assert output("rev", b"hello\n\nworld") == b"olleh\n\ndlrow"
    data = bytes(range(32, 127)) * 1024
    assert output("rev", data) == data[::-1]
    assert output("expand", b"a\tb\n\tX", "-t", "4") == b"a   b\n    X"
    assert output("expand", b"ab\b\t!") == b"ab\b       !"
    assert output("fold", b"abcdef\n1234567", "-w", "3") == b"abc\ndef\n123\n456\n7"
    assert output("fold", b"a\tb", "-b", "-w", "2") == b"a\t\nb"
    a, b = work / "a", work / "b"
    a.write_bytes(b"a\nb\nd\n")
    b.write_bytes(b"b\nc\nd\n")
    assert output("comm", b"", a, b) == b"a\n\t\tb\n\tc\n\t\td\n"
    assert output("comm", b"", "-12", a, b) == b"b\nd\n"
    assert subprocess.run([work / "expand", "-t", "0"], capture_output=True).returncode == 2
    build(work / "cksum", inc, [ROOT / "usr/bin/cksum.c"], "-Wno-sign-compare")
    if shutil.which("cksum"):
        for data in (b"", b"123456789", bytes(range(256))*100):
            assert output("cksum", data) == subprocess.check_output(["cksum"], input=data)
    else:
        assert output("cksum", b"123456789") == b"930766865 9\n"
    print("native text utility and cksum tests passed")

    # use host adapters for legacy command error handling and short writes
    legacy = work / "legacy"
    shutil.copytree(inc, legacy)
    (legacy / "param.h").write_text("#define NOFILE 64\n")
    (legacy / "fcntl.h").write_text("#include_next <fcntl.h>\n#define O_CREATE O_CREAT\n")
    with (legacy / "user.h").open("a") as out:
        out.write("#define exitstatus exit\n#define unlinkdir rmdir\nstatic inline int pledge(const char *a, const char *b) { (void)a; (void)b; return 0; }\n")
        out.write("#include <fcntl.h>\n#include <sys/stat.h>\n#define open(path, flags) open(path, flags, 0644)\n")
    short = work / "short-write.c"
    short.write_text("#include <unistd.h>\nssize_t __real_write(int, const void *, size_t);\nssize_t __wrap_write(int fd, const void *buf, size_t n) { return __real_write(fd, buf, n > 7 ? 7 : n); }\n")
    for name in ("head", "tee", "seq", "basename", "dirname", "ln", "rmdir"):
        src = [ROOT / "usr/bin" / (name + ".c")]
        flags = []
        if name in ("head", "tee"):
            src.append(short)
            flags.append("-Wl,--wrap=write")
        build(work / name, legacy, src, *flags)
    assert output("head", b"a\nb\nc\n", "-n", "2") == b"a\nb\n"
    assert output("head", b"a\n", "-0") == b""
    assert output("head", b"a\x00b\n", "-1", "-") == b"a\x00b\n"
    assert subprocess.run([work/"head", "-n", "bad"], capture_output=True).returncode == 2
    assert subprocess.run([work/"head", work/"missing"], capture_output=True).returncode == 1
    assert subprocess.run([work/"head", work], capture_output=True).returncode == 1
    dest = work / "tee-output"
    data = bytes(range(256))*20
    assert output("tee", data, dest) == data and dest.read_bytes() == data
    assert output("tee", b"end", "-a", dest) == b"end" and dest.read_bytes() == data+b"end"
    result = subprocess.run([work/"tee", work/"missing"/"file", dest], input=data, capture_output=True)
    assert result.returncode == 1 and result.stdout == data and dest.read_bytes() == data
    if Path("/dev/full").exists():
        assert subprocess.run([work/"tee", "/dev/full"], input=data, capture_output=True).returncode == 1
    assert output("basename", b"", "/a/test.txt", ".txt") == b"test\n"
    assert output("dirname", b"", "/a/test") == b"/a\n"
    assert output("seq", b"", "2", "4") == b"2\n3\n4\n"
    for name in ("basename", "dirname", "seq", "ln", "rmdir"):
        assert subprocess.run([work/name], capture_output=True).returncode == 2
    assert subprocess.run([work/"ln", work/"missing", work/"link"], capture_output=True).returncode == 1
    subprocess.run([work/"ln", dest, work/"link"], check=True)
    assert (work/"link").stat().st_ino == dest.stat().st_ino
    assert subprocess.run([work/"rmdir", work/"missing"], capture_output=True).returncode == 1
    empty = work/"empty-dir"
    empty.mkdir()
    subprocess.run([work/"rmdir", empty], check=True)
    assert not empty.exists()
    print("legacy utility exit status, head count and short write tests passed")


    (inc / "p9abi.h").write_text("#define P9_HZ 100\n")
    with (inc / "user.h").open("a") as out:
        out.write("int cpuquery(int); int uptime(void); int memlimit(void); int freemem(void);\n")
    shim = work / "pfetch-host.c"
    shim.write_text(r'''#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "account.h"
int cpuquery(int q) { (void)q; return 2; }
int uptime(void) { return 6000; }
int memlimit(void) { return 512*1024*1024; }
int freemem(void) { return 500*1024*1024; }
int accountinfo(int uid, struct account_info *a) {
  (void)uid; strcpy(a->name, "root"); return 0;
}
int __real_open(const char *, int, ...);
int __wrap_open(const char *path, int flags, ...) {
  if(!strcmp(path, "/usr/share/doc/pfetch/logo.txt")) path = getenv("P9_LOGO");
  return __real_open(path, flags);
}
''')
    build(work / "pfetch", inc, [ROOT / "usr/bin/pfetch.c", shim],
          "-Wno-sign-compare", "-Wl,--wrap=open")
    logo = ROOT / "rootfs/usr/share/doc/pfetch/logo.txt"
    env = dict(os.environ, P9_LOGO=str(logo))
    raw = subprocess.check_output([work / "pfetch", "-l"], env=env)
    assert raw == logo.read_bytes()
    rendered = subprocess.check_output([work / "pfetch"], env=env)
    plain = rendered.replace(b"\033[32m", b"").replace(b"\033[0m", b"")
    original = raw.splitlines()
    rows = plain.splitlines()
    assert len(rows) == len(original)
    assert [row[:len(art)] for row, art in zip(rows, original)] == original
    assert rendered.count(b"\033[32m") == len(original)
    assert rendered.count(b"\033[0m") == len(original)
    assert b"Project9 dev" in rendered and b"12 / 512 MiB" in rendered
    print("pfetch exact logo and system data tests passed")



def vmstat(work):
    inc = work / "native"
    shim = work / "vmstat-host.c"
    shim.write_text(r'''#include <stdlib.h>
#include <limits.h>
#include <errno.h>
#include "procinfo.h"
#include "diskctl.h"
int parseuint(const char *s, unsigned *v) { char *end; unsigned long n; if(!*s || *s=='-') return -1; errno=0; n=strtoul(s,&end,10); if(errno || *end || n>UINT_MAX) return -1; *v=n; return 0; }
static int t=500;
int uptime(void) { return t; }
unsigned int sleep(unsigned int ticks) { t+=ticks; return 0; }
int freemem(void) { return 24*1024*1024; }
int memlimit(void) { return 32*1024*1024; }
int getprocs(struct procinfo *p,int n) { if(n<2) return -1; p[0].state='R'; p[1].state='S'; return 2; }
int diskctl(int op,int id,int start,int n,void *buf) {
  (void)id; (void)start; (void)n;
  if(op!=DC_STATS) return -1;
  *(struct diskstats*)buf=(struct diskstats){t/10,t/20,t/5,t/10,t/100,0};
  return 0;
}
''')
    build(work / "vmstat", inc, [ROOT / "usr/bin/vmstat.c", shim], "-Wno-type-limits", "-Dprintf=dprintf")
    result=subprocess.check_output([work/"vmstat","2","2"]).splitlines()
    assert [line.split() for line in result[1:]] == [b"1 1 8192 24576 10 5 20 10 1 0".split()]*2
    assert len(result[0].split()) == 10
    assert subprocess.run([work/"vmstat","0"],capture_output=True).returncode==2
    print("vmstat counter and interval tests passed")


def fdisk_layout(work):
    inc = work / "native"
    shutil.copyfile(ROOT / "include/diskuser.h", inc / "diskuser.h")
    shim = work / "fdisk-host.c"
    shim.write_text(r'''#include <stdio.h>
#include <stdlib.h>
#include "diskctl.h"
#include "p9newfs.h"
int diskctl(int op, int id, int start, int n, void *buf) {
  if(id != 1 || start || n != 1) return -1;
  unsigned int capacity = 20000000U;
  unsigned int flags = DC_READY | (getenv("P9_PROTECTED") ? DC_BOOT_DISK : 0);
  if(op == DC_INFO){
    *(struct diskinfo*)buf = (struct diskinfo){capacity, 0, 0, flags, DC_ATA, 1};
    return 0;
  }
  if(op == DC_AUTHORIZE){ puts("authorize"); return flags == DC_READY ? 0 : -1; }
  if(op == DC_MBR){
    unsigned char *p = buf;
    unsigned int first = p9j_get(p+454), count = p9j_get(p+458);
    if(first != DC_START || count < DC_MIN || count > capacity-DC_START-1 ||
       p[450] != 0x83 || p[510] != 0x55 || p[511] != 0xaa) return -1;
    printf("layout %u %u\n", first, count);
    return 0;
  }
  return -1;
}
''')
    build(work / "fdisk", inc, [ROOT / "usr/bin/fdisk.c", shim])
    def run(*args, protected=False):
        env = dict(os.environ)
        if protected: env["P9_PROTECTED"] = "1"
        return subprocess.run([work / "fdisk", *args], capture_output=True, env=env)
    quick = run("-iy", "-m", "2048", "hd1")
    assert quick.returncode == 0 and b"layout 10240 4194304" in quick.stdout
    full = run("-iy", "hd1")
    assert full.returncode == 0 and b"layout 10240 4194304" not in full.stdout
    for args in (("-iy", "-m", "0", "hd1"), ("-iy", "-m", "999999", "hd1"),
                 ("-iy", "-m", "not-a-number", "hd1"), ("-iy", "-m", "1", "hd1")):
        result = run(*args)
        assert result.returncode != 0 and b"authorize" not in result.stdout
    result = run("-iy", "-m", "2048", "hd1", protected=True)
    assert result.returncode != 0 and b"authorize" not in result.stdout
    print("fdisk fast and full disk layouts and protected target rejection passed")


def filesystem_tools(work):
    inc = work / "native"
    shim = work / "df-host.c"
    shim.write_text(r'''#include <string.h>
#include "p9records.h"
int p9_test_statvfs(const char *path, struct p9_fsstat *s) {
  if(!strcmp(path, "/missing")) return -1;
  *s = (struct p9_fsstat){4096, 1000, 700, 650, 100, 80, 80, 1, 2, 255};
  if(!strcmp(path, "/ext2") || !strcmp(path, "/data")) s->fsid = 2;
  return 0;
}
''')
    build(work / "df", inc, [ROOT / "usr/bin/df.c", shim], "-Dstatvfs=p9_test_statvfs")
    def df(*args):
        return subprocess.run([work / "df", *args], capture_output=True)
    r = df()
    assert r.returncode == 0 and [line.split() for line in r.stdout.splitlines()[1:]] == [
        b"root 4000 1200 2600 32% /".split(), b"ext2 4000 1200 2600 32% /ext2".split()]
    assert df("-l").stdout == r.stdout
    assert df("-P", "/").stdout.splitlines()[1].split() == b"root 8000 2400 5200 32% /".split()
    assert df("-i", "/data").stdout.splitlines()[1].split() == b"ext2 100 20 80 20% /ext2".split()
    assert df("-h", "/").stdout.splitlines()[1].split() == b"root 3.9M 1.1M 2.5M 32% /".split()
    assert df("/missing").returncode == 1 and df("-z").returncode == 2
    print("df unit selection, human sizes and filesystem deduplication tests passed")
    shutil.copyfile(ROOT / "include/diskuser.h", inc / "diskuser.h")
    mountshim = work / "mount-host.c"
    mountshim.write_text('int installmount(int id, int flags) { return id==1 && flags==0 ? 0 : -1; }\n')
    build(work / "mount", inc, [ROOT / "usr/bin/mount.c", shim, mountshim], "-Dstatvfs=p9_test_statvfs")
    def mount(*args):
        return subprocess.run([work / "mount", *args], capture_output=True)
    assert mount().stdout.splitlines() == [b"root on / (ext2, read-write)", b"ext2 on /ext2 (ext2, read-write)"]
    assert mount("hd1p1", "/mnt").returncode == 0
    assert mount("hd0p1", "/mnt").returncode == 1
    assert mount("hd1p1", "/bad").returncode == 2
    print("mount listing and invalid target tests passed")
    (inc / "diskuser.h").unlink()

    inc = work / "passwd-headers"
    inc.mkdir()
    shutil.copyfile(ROOT / "usr/libc/include/pwd.h", inc / "pwd.h")
    (inc / "project9").mkdir()
    shutil.copyfile(ROOT / "include/p9records.h", inc / "project9/p9records.h")
    test = work / "passwd-test.c"
    test.write_text(r'''#include <assert.h>
#include <errno.h>
#include <pwd.h>
#include <string.h>
#include <project9/p9records.h>
int pwlookup(int uid, const char *name, struct p9_pwrecord *r) {
  if(uid == 1) return -EIO;
  if(uid != 0 && (uid != -1 || strcmp(name,"root"))) return -ENOENT;
  *r = (struct p9_pwrecord){0, 0, "root", "/root"};
  return 0;
}
int main(void) {
  struct passwd *p = getpwnam("root"), e, *r;
  char buf[64];
  assert(p && p->pw_uid == 0 && !strcmp(p->pw_dir,"/root") && !strcmp(p->pw_passwd,"*"));
  assert(getpwuid_r(0,&e,buf,sizeof(buf),&r) == 0 && r == &e && !strcmp(r->pw_shell,"/bin/pksh"));
  assert(getpwuid_r(0,&e,buf,1,&r) == ERANGE && !r);
  assert(getpwnam_r("missing",&e,buf,sizeof(buf),&r) == 0 && !r);
  assert(getpwuid_r(1,&e,buf,sizeof(buf),&r) == EIO && !r);
  assert(getpwuid_r(65536,&e,buf,sizeof(buf),&r) == 0 && !r);
  return 0;
}
''')
    build(work / "passwd-test", inc, [ROOT / "usr/libc/passwd.c", test])
    subprocess.run([work / "passwd-test"], check=True)
    print("public account lookup wrapper tests passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="p9-userland-") as temp:
        work = Path(temp)
        hostnames(work)
        installer(work)
        utilities(work)
        filesystem_tools(work)
        vmstat(work)
        fdisk_layout(work)
