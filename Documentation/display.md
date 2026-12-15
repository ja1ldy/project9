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

the bios loader identifies intel gm45 at pci 00:02.0 and prefers the 1366x768 firmware mode when available. normal boot retains the existing vbe mode selection. boot -t bypasses graphics.

boot -g enables the experimental gm45 register level backend. it requires a working 32 bit linear firmware framebuffer and an already active 1366x768 lvds timing. the driver checks the active pipe and plane, reads the existing gtt mappings, validates contiguous stolen graphics backing outside usable ram, and refuses unsupported scanout configurations. it does not allocate or rewrite gtt entries. it preserves firmware clocks, lvds power and backlight settings. the source size and stride are changed and panel fitting is disabled after the plane is disabled. the new framebuffer is attached only after a frame boundary and register checks. a failed attempt restores the original register values and falls back to vbe.

this is not a complete independent modesetting driver. firmware must already configure the native panel timing and enough contiguous graphics memory. there is no edid or vbt parsing, new pll programming, panel power sequencing, gtt allocator, acceleration or external output setup. register restoration is best effort if hardware stops responding. use normal boot if the display is blank and boot -t if the firmware framebuffer is unusable. dmesg reports the timing and the reason for fallback.

make check-gm45 tests mocked register access, successful takeover, rejection and rollback on the host. the native backend requires physical gm45 testing. register definitions were checked against intel g45 display documentation and public i915 register definitions; no linux driver implementation was imported.
