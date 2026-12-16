#!/usr/bin/env python3
# SPDX-License-Identifier: ISC
import os, pathlib, struct, subprocess, sys
b = pathlib.Path(sys.argv[1])
e = (b/'kernel.elf').read_bytes()
assert e[:6] == b'\x7fELF\x02\x01'
assert struct.unpack_from('<H', e, 18)[0] == 62
assert struct.unpack_from('<Q', e, 24)[0] == 0x10000
phoff = struct.unpack_from('<Q',e,32)[0]
phsize, phnum = struct.unpack_from('<HH',e,54)
for i in range(phnum):
    typ, flags = struct.unpack_from('<II',e,phoff+i*phsize)
    if typ == 1: assert flags & 3 != 3, 'writable executable ELF segment'
assert not subprocess.check_output([os.environ.get('NM', 'nm'),'-u',b/'kernel.elf']).strip(), 'undefined symbols'
k = (b/'kernel.bin').read_bytes()
img = (b/'project9.img').read_bytes()
assert len(img) == 16*1024*1024 and img[510:512] == b'\x55\xaa'
assert img[512:512+len(k)] == k and not any(img[512+len(k):512+1024*512])
assert len(k) <= 1024*512
syms = {s[2]:int(s[0],16) for l in subprocess.check_output([os.environ.get('NM', 'nm'),b/'kernel.elf'],text=True).splitlines() if len(s:=l.split())==3}
assert syms['boot16_start'] == 0x10000
for s in ('video_pm16','video_real','enter_protected','vbe_setup'):
    assert 0 <= syms[s]-syms['boot16_start'] < 65536, 'bios transition exceeds real mode segment'
assert syms['__text_end'] % 4096 == syms['__data_start'] % 4096 == 0
assert syms['__load_end'] <= 0x90000
assert syms['__bss_start'] == 0x100000 and syms['__bss_end'] <= 0x1ff000
for s in ('dfstack','nmistack'):
    assert syms[s]%4096==0 and syms[s]>=syms['__data_start'] and syms[s]+12288<=syms['__bss_end']
assert abs(syms['dfstack']-syms['nmistack'])>=12288
assert syms['vector255']<syms['__text_end']
assert 0 < syms['ap_end']-syms['ap_start'] <= 4096
assert syms['ap_start']>=syms['__text_end'] and syms['ap_end']<=syms['__data_start']
assert syms['tables']%4096==0 and syms['tables']+12*4096<=syms['__bss_end']
assert syms['stacks']%4096==0 and syms['stacks']+2*12288<=syms['__bss_end']
assert syms['user_tables'] % 4096 == 0 and syms['user_tables'] + 3*4096 <= syms['__bss_end']
assert syms['syscall_stack'] % 4096 == 0 and syms['syscall_stack'] + 17*4096 <= syms['__bss_end']
sizes = {s[3]:int(s[1],16) for l in subprocess.check_output([os.environ.get('NM', 'nm'),'-S',b/'kernel.elf'],text=True).splitlines() if len(s:=l.split())==4}
assert sizes['syscall_stack'] == 17*4096
assert syms['user_elf_end']-syms['user_elf_start'] == (b/'user/init.elf').stat().st_size
assert syms['shell_elf_end']-syms['shell_elf_start'] == (b/'user/shell.elf').stat().st_size
print('ELF64 architecture, entry, segment permissions, symbols and disk layout PASS')
