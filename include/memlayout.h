/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

// memory layout

#define BOOT_MAP_LIMIT 0x800000

#define EXTMEM  0x100000            // start of extended memory
#define PHYSTOP 0x7C000000         // maximum contiguous RAM supported (1984 MiB)
#define MMIO_PHYS_FLOOR 0x40000000
#define MMIO_MIN(limit) ((limit) > MMIO_PHYS_FLOOR ? (limit) : MMIO_PHYS_FLOOR)
#define IO_VIRT 0xFC000000          // end of physical direct map
#define KSTACK_VIRT IO_VIRT
#define KSTACK_END 0xFC400000       // start of dynamic mmio virtual window
#define DEVSPACE 0xFE000000         // other devices are at high addresses

// Key addresses for address space layout (see kmap in vm.c for layout)
#define KERNBASE 0x80000000         // first kernel virtual address
#define KERNVIRT KERNBASE
#define MMIOVIRT(pa) (pa)
#define KERNLINK (KERNVIRT+EXTMEM)

#define V2P(a) ((uint)((uptr)(a) - KERNVIRT))
#define P2V(a) ((void *)((uptr)(a) + KERNVIRT))

#define V2P_WO(x) ((x) - KERNVIRT)    // same as V2P, but without casts
#define P2V_WO(x) ((x) + KERNVIRT)    // same as p2v but without casts
#define FB_VIRT MMIOVIRT(0xFD000000U)

#define FB_NATIVE_VIRT (FB_VIRT + 0x800000U)
#define FB_USER 0x7f000000
