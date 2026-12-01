/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef PROJECT9_BOOT_LOADER_H
#define PROJECT9_BOOT_LOADER_H

#include "types.h"
#include "bootopts.h"

#define BIOS_FLAGS 0x40000
#define BIOS_CARRY 0x0001
#define BIOS_ZERO  0x0040

enum boot_action { BOOT_DISK, BOOT_LIVE, BOOT_RAM };

struct bios_regs {
  uint ctl, addr, es, ds, fs, gs;
  uint eax, ecx, edx, ebx, efl, ebp, esi, edi;
};

extern struct bios_regs __v86;
extern uint __base, __args;

void __v86int(void);
void __exit(void) __attribute__((noreturn));
void __exec(uint, uint) __attribute__((noreturn));
void kernel_jump(void);
void *physical(uint);
void bios(uint, uint, uint, uint);
void serial_init(void);
void puts_serial(const char *);
void puts_screen(const char *);
void text_mode(void);
enum boot_action menu(uint);
int boot_video_menu(const char *const *, int, int);
void boot_video_selection(const char *const *, int, int);
void boot_video_status(const char *);
uint load_kernel(uint);
int boot_root(uint, int);
extern int boot_text_mode;
extern struct bootopts boot_options;
int bootparse(const char *, struct bootopts *, int *);
int boot_hardware(void);
void boot_graphics(void);

#endif
