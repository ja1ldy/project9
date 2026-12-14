# user platform

amd64 user processes have a 16 mib virtual window at 0x40000000 with up to 1024 resident pages per process. the first 4 mib is reserved for static elf segments, the remaining range is available for anonymous mappings except the stack and guard. executable files up to 1 mib can be staged from the root filesystem. the supervisor workspace is backed by allocator pages and released on scheduler shutdown. user page tables are reused by the bsp scheduler, with private physical pages copied on fork. this is not copy on write or demand paging.

anonymous mappings support read/write and nx pages. mprotect supports read-only or read/write anonymous pages. libc uses a small coalescing arena and anonymous mappings for larger allocations. x87 and sse2 state are restored and saved on dispatch using fxrstor64 and fxsave64, and reset on exec. avx and extended xsave state are not supported. the kernel continues to use general registers only.

local stream sockets support socket, bind, listen, connect, accept, socketpair, read, write, close, dup and fork inheritance. the namespace is in memory, limited to paths starting with /tmp/, and does not create filesystem socket inodes. endpoints are limited to 12, backlog to 4, receive buffers to 1024 bytes and descriptors to 16 per process. connect returns eagain on a full backlog. fcntl supports f_getfl and f_setfl with o_nonblock on sockets. accept supports a null peer address, or returns a zero peer address length through the libc wrapper. no ancillary data, credentials, shutdown, socket options or internet sockets yet.

poll and select support stream sockets, pipes, ordinary files and null/zero device readiness. tty input readiness and exceptional conditions are not implemented. blocking operations use scheduler retries rather than wait queues. no dynamic linking, full posix signal handling, termios, pty or x server port yet.

make smoke-platform and make smoke-platform-ahci exercise a large static elf, mappings spanning two leaf tables, heap growth, protection faults, sse state across fork, socketpairs, named sockets and readiness. use only disposable images for the existing allocation tests.

physical allocation tracking starts with 256 bootstrap entries and expands to 16384 entries in 128 kib of permanently mapped supervisor-only memory. this permits the multi-megabyte mappings above without growing the boot bss. the extent table is still bounded.
