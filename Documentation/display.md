# display backend

this is the initial project9 graphics platform for xbase. it is not an x server.

## userspace abi

include p9display.h and link libc.a. p9_fb_info reports dimensions, pitch, depth and channel shifts, not the physical address. p9_fb_claim acquires the display for the caller pid, returning 1 if a three button ps/2 mouse was enabled and 0 otherwise. p9_fb_span writes up to 1024 consecutive rgb888 pixels using a logical row-major pixel index. the kernel converts colors to the hardware format, respects pitch and rejects out of bounds spans. p9_input_poll is nonblocking: 1 event, 0 no event, -1 error. key events carry set 1 scan codes and press/release state. pointer events carry relative motion and button state. pause and print screen are not fully decoded. the ps/2 controller is polled; usb input is not supported. serial console remains available. only the owner can draw or read graphical input. release, exit, kill, fault and successful exec restore the text console; ownership is not inherited by fork.

anonymous mmap supports private read/write non-executable pages in a reserved arena; addresses, flags and lengths are checked. munmap requires all pages to be mapped. mappings are copied by fork and removed on exec or exit. total user pages are limited to 48 (192 kib), including executable, data and stack. native elf file loading is limited to 64 kib. this is not sufficient for tinyx or x clients. there is no shared mmap or direct mmio mapping. clock_gettime supports CLOCK_MONOTONIC only; stat and seek relative to current offset or eof are available.

## testing

make check tests pixel formats, pitch, ownership, console restore and input decoding on the host. make smoke-display tests the guest syscall abi, page isolation and cleanup. make run and execute fbdemo in the qemu graphical window. move the mouse and press escape or q to return to the shell. serial output alone cannot verify the on-screen result.

## remaining xbase prerequisites

larger user virtual address spaces, dynamic page tables and elf loading; fpu/simd context; local stream sockets and poll/select; signal handlers and termios; fuller libc and file allocation; fonts and x protocol libraries; tinyx source port and native xbase build. no x protocol or x clients are included here. full block allocation is still deferred.

## gm45 panel support

boot begins with the bios 80x25 vga text console. after early cpu and memory logs, the bootstrap returns to firmware before permanent interrupt and memory setup, selects a 1024x768 linear mode, and resumes the kernel. boot messages are replayed on the selected console without duplicating serial output. if no usable framebuffer exists, bios text mode is restored. boot -t bypasses the firmware transition and boot -v forces vbe.

normal boot attempts the gm45 register level backend automatically. it uses a working 32 bit linear firmware framebuffer as a seed for the already active 1366x768 lvds timing. the driver validates active pipe and plane, gtt mappings and contiguous stolen memory outside usable ram. it does not rewrite gtt entries or program new clocks. after verified takeover the native framebuffer becomes the console. a failed attempt restores the original registers and falls back to the 1024x768 seed.

this is not a complete independent modesetting driver. firmware must already configure the native panel timing and enough contiguous graphics memory. there is no edid or vbt parsing, new pll programming, panel power sequencing, gtt allocator, acceleration or external output setup. register restoration is best effort if hardware stops responding. use boot -v to bypass native graphics and boot -t if the firmware framebuffer is unusable. dmesg reports the timing and the reason for fallback.

make check-gm45 tests mocked register access, successful takeover, rejection and rollback on the host. the native backend requires physical gm45 testing. register definitions were checked against intel g45 display documentation and public i915 register definitions; no linux driver implementation was imported.

## boot console

the kernel uses white text on blue vga through cpu memory acpi and pci discovery

legacy firmware video initialization still precedes permanent mappings interrupts and smp

boot log lines have no elapsed time prefix and the user console returns to the normal palette

forced text mode uses a full height hardware cursor

## terminal emulation

text and framebuffer consoles share a vt100 compatible escape parser with ansi color and character editing extensions

supported features include cursor positioning save restore margins origin mode reverse index insert delete line and character operations custom tabs dec line drawing application cursor and keypad modes and device status replies

boot messages use blue character cells with black unused cells

this is not a complete vt100 hardware implementation blink double height double width and printer modes are not supported

make check-vt100 exercises the shared parser and framebuffer rendering
