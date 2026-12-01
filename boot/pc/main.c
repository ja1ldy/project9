/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "loader.h"
#include "bootargs.h"
#include "boothw.h"

int
main(void)
{
  const struct boot_args *args = (const struct boot_args*)__args;
  uint entry;
  enum boot_action action;

  serial_init();
  action = menu(args->bios_disk);
  text_mode();
  puts_screen("Loading Project9 i386\n");
  puts_serial("Loading Project9 i386\n");
  entry = load_kernel(args->bios_disk);
  if(entry){
    puts_screen("Kernel loaded; checking BIOS memory\n");
    puts_serial("Kernel loaded; checking BIOS memory\n");
    if(boot_hardware() == 0){
      ((struct boothw*)physical(BOOTHW_ADDR))->options = boot_options;
      puts_screen("BIOS memory ready; preparing boot root\n");
      puts_serial("BIOS memory ready; preparing boot root\n");
      if(boot_root(args->bios_disk, action) == 0){
        puts_screen(boot_text_mode ? "Entering kernel in VGA text mode\n" : "Boot root ready; setting VESA mode\n");
        puts_serial(boot_text_mode ? "Entering kernel in VGA text mode\n" : "Boot root ready; setting VESA mode\n");
        boot_graphics();
        puts_serial("Entering kernel\n");
        __exec(__base + (uint)kernel_jump, entry);
      }
      goto root_failed;
    } else {
      puts_screen("Project9 needs at least 8 MiB of contiguous extended memory\n");
      puts_serial("Project9 needs at least 8 MiB of contiguous extended memory\n");
    }
  } else {
    puts_screen("Cannot load the Project9 kernel\n");
    puts_serial("Cannot load the Project9 kernel\n");
  }
  for(;;)
    ;

root_failed:
  puts_screen("Cannot load the Project9 boot root\n");
  puts_serial("Cannot load the Project9 boot root\n");
  for(;;)
    ;
}

void
exit(void)
{
  __exit();
}
