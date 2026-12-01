import re
import struct
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
layout = (root / 'include/memlayout.h').read_text()
install = (root / 'include/install.h').read_text()

def define(source, name):
    return int(re.search(r'^#define\s+' + name + r'\s+(0x[0-9a-fA-F]+)', source, re.M)[1], 16)

base = define(layout, 'KERNBASE')
limit = define(layout, 'BOOT_MAP_LIMIT')
physstop = define(layout, 'PHYSTOP')
devspace = define(layout, 'DEVSPACE')
io_virt = define(layout, 'IO_VIRT')
stack_end = define(layout, 'KSTACK_END')
assert stack_end == io_virt + 4 * 1024 * 1024
assert physstop == io_virt - base and physstop <= 0x7fffffff
ram_base = define(install, 'INSTALL_RAM_BASE')
page = 4096
large = 4 * 1024 * 1024
elf = Path(sys.argv[1] if len(sys.argv) > 1 else root / 'build/i386/kernel.elf').read_bytes()
assert elf[:6] == b'\x7fELF\x01\x01', 'expected little endian elf32'
eh = struct.unpack_from('<16sHHIIIIIHHHHHH', elf)
sections = [struct.unpack_from('<10I', elf, eh[6] + i * eh[11]) for i in range(eh[12])]
symbols = {}
for section in sections:
    if section[1] != 2:
        continue
    strings = sections[section[6]]
    names = elf[strings[4]:strings[4] + strings[5]]
    for offset in range(section[4], section[4] + section[5], section[9]):
        name, value, size, _, _, index = struct.unpack_from('<IIIBBH', elf, offset)
        key = names[name:names.index(0, name)].decode('ascii')
        if key in ('end', 'entrypgdir', 'stacks'):
            symbols[key] = (value, size, index)
end = symbols['end'][0] - base
stack_address, stack_size, stack_index = symbols['stacks']
assert stack_address % page == 0 and stack_size == page
stack_section = sections[stack_index]
assert stack_section[1] == 8 and stack_section[2] & 1, 'stack table must be zeroed writable bss'
assert stack_address + stack_size <= base + end, 'stack table outside reserved kernel image'
address, size, index = symbols['entrypgdir']
assert size == page and address % page == 0
section = sections[index]
offset = section[4] + address - section[3]
pdes = struct.unpack_from('<1024I', elf, offset)
assert limit % large == 0 and limit <= ram_base
for i in range(limit // large):
    expected = i * large | 0x83
    assert pdes[i] == expected and pdes[base // large + i] == expected, 'bootstrap mapping missing'
assert pdes[limit // large] == 0 and pdes[(base + limit) // large] == 0, 'unexpected bootstrap mapping'
free = (limit - ((end + page - 1) // page * page)) // page
# one directory plus ram device and worst case framebuffer page tables
needed = 1 + (physstop + large - 1) // large + ((1 << 32) - devspace) // large + 3
assert free >= needed + 8, 'bootstrap allocator cannot map maximum ram and start other cpus'
print(f'bootstrap mapping: {limit // (1024 * 1024)} MiB, {free} free pages, {needed} needed for maximum mappings')
print('boot memory budget and linked page directory tests passed')
