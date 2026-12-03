/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "diskuser.h"
#include "devices.h"
#include "fcntl.h"
#include "ioctl.h"

static void
name(struct diskinfo *disk)
{
  printf(1, "%s%d", disk->type == DC_USB ? "usb" : disk->type == DC_AHCI ? "sd" : "hd", disk->index);
}

static const char *
brightnessarg(const char *key)
{
  const char *prefix = "hw.brightness=";
  while(*prefix)
    if(*key++ != *prefix++)
      return 0;
  return key;
}

static int
panelquery(const char *key)
{
  struct fbpanel panel;
  struct fbedid edid;
  int fd, rc = 1;
  uint percent = 0;
  const char *value = brightnessarg(key);

  if(value && (parseuint(value, &percent) < 0 || percent < FB_BRIGHTNESS_MIN || percent > 100))
    goto invalid;
  fd = open("/dev/fb0", value ? O_RDWR : O_RDONLY);
  if(fd < 0){
    printf(2, "sysctl: cannot open framebuffer\n");
    return 1;
  }
  if(value && ioctl(fd, FBIOSETBRIGHTNESS, &percent) < 0){
    printf(2, "sysctl: brightness adjustment unavailable or denied\n");
    goto out;
  }
  if(!strcmp(key, "hw.edid")){
    static const char hex[] = "0123456789abcdef";
    char line[33];
    if(ioctl(fd, FBIOGETEDID, &edid) < 0){
      printf(2, "sysctl: panel EDID unavailable\n");
      goto out;
    }
    for(uint i = 0; i < FB_EDID_SIZE; i += 16){
      for(uint j = 0; j < 16; j++){
        line[j*2] = hex[edid.bytes[i+j] >> 4];
        line[j*2+1] = hex[edid.bytes[i+j] & 15];
      }
      line[32] = 0;
      printf(1, "%s\n", line);
    }
  } else {
    if(ioctl(fd, FBIOGETPANEL, &panel) < 0){
      printf(2, "sysctl: panel diagnostics unavailable\n");
      goto out;
    }
    if(!strcmp(key, "hw.panel")){
      printf(1, "hw.panel=%s power=%s timing=%ux%u edid=%s\n",
             panel.flags & FB_PANEL_LVDS ? "lvds" : "not-active",
             panel.flags & FB_PANEL_ON ? "on" : "unknown",
             panel.width, panel.height, panel.flags & FB_PANEL_EDID ? "valid" : "unavailable");
      if(panel.flags & FB_PANEL_EDID)
        printf(1, "hw.panel preferred=%ux%u\n", panel.preferred_width, panel.preferred_height);
      printf(1, "hw.panel pwm=%s combination=%u active_low=%u\n",
             panel.flags & FB_PANEL_PWM ? "enabled" : "unavailable",
             !!(panel.flags & FB_PANEL_COMBINATION), !!(panel.flags & FB_PANEL_ACTIVE_LOW));
    } else {
      if(!(panel.flags & FB_PANEL_PWM)){
        printf(2, "sysctl: panel PWM unavailable\n");
        goto out;
      }
      if(panel.flags & FB_PANEL_LBPC){
        uint lbpc = (panel.flags & FB_PANEL_LBPC_MASK) >> FB_PANEL_LBPC_SHIFT;
        printf(1, "hw.brightness=%u duty=%u period=%u lbpc=%u combination PWM\n",
               (lbpc * 100 + 127) / 255, panel.duty, panel.period, lbpc);
        rc = 0;
        goto out;
      }
      printf(1, "hw.brightness=%u duty=%u period=%u %s\n",
             (panel.duty * 100 + panel.period / 2) / panel.period,
             panel.duty, panel.period,
             panel.flags & FB_PANEL_COMBINATION ? "read-only combination PWM" : "PWM duty percent");
    }
  }
  rc = 0;
out:
  close(fd);
  return rc;
invalid:
  printf(2, "sysctl: brightness must be an integer from %u to 100\n", FB_BRIGHTNESS_MIN);
  return 1;
}

int
main(int argc, char **argv)
{
  struct diskinfo disk;
  struct diskboot boot;
  int i, first = 1;
  struct diskstats io;
  struct ext2stats cache;

  if(argc == 2 && !strcmp(argv[1], "hw.machine")){
    int width = cpuquery(3);
    if(width != 32)
      return 1;
    printf(1, "hw.machine=%s\n", "i386");
  } else if(argc == 2 && !strcmp(argv[1], "hw.ncpu")){
    int cpus = cpuquery(1);
    if(cpus < 1)
      return 1;
    printf(1, "hw.ncpu=%d\n", cpus);
  } else if(argc == 2 && !strcmp(argv[1], "hw.display")){
    struct fbinfo info;
    struct fbmode mode;
    struct fbscanout scanout;
    int fd = open("/dev/fb0", O_RDONLY);
    if(fd < 0)
      return 1;
    if(ioctl(fd, FBIOGETINFO, &info) < 0 || ioctl(fd, FBIOGETMODE, &mode) < 0){
      close(fd);
      return 1;
    }
    printf(1, "hw.display=%s %ux%u stride=%u\n",
           mode.backend == FB_MODE_GM45 ? "gm45" : mode.backend == FB_MODE_BOCHS ? "bochs" : "vbe",
           info.width, info.height, info.stride);
    if(ioctl(fd, FBIOGETSCANOUT, &scanout) == 0)
      printf(1, "hw.display plane=%u pipe=%u frame=%u\n", scanout.plane, scanout.pipe, scanout.frame);
    close(fd);
  } else if(argc == 2 && (!strcmp(argv[1], "hw.panel") || !strcmp(argv[1], "hw.edid") ||
                         !strcmp(argv[1], "hw.brightness") || brightnessarg(argv[1]))){
    return panelquery(argv[1]);
  } else if(argc == 2 && !strcmp(argv[1], "hw.usb")){
    int online = usbquery(1);
    if(online < 0)
      return 1;
    printf(1, "hw.usb=");
    for(i = 0; i < USB_DISK_COUNT; i++)
      if(online & (1U << i)){
        printf(1, "%susb%d", first ? "" : ",", i);
        first = 0;
      }
    printf(1, "\n");
  } else if(argc == 2 && !strcmp(argv[1], "kern.diskstats") &&
     diskctl(DC_STATS, 0, 0, 1, &io) == 0){
    printf(1, "kern.diskstats reads=%u read_sectors=%u writes=%u written_sectors=%u flushes=%u errors=%u\n",
           io.reads, io.read_sectors, io.writes, io.written_sectors, io.flushes, io.errors);
  } else if(argc == 2 && !strcmp(argv[1], "vfs.ext2.stats") &&
            diskctl(DC_EXT2_STATS, 0, 0, 1, &cache) == 0){
    printf(1, "vfs.ext2.stats cache_hits=%u cache_misses=%u skipped_writes=%u\n",
           cache.hits, cache.misses, cache.skipped_writes);
  } else if(argc == 2 && !strcmp(argv[1], "hw.disknames")){
    printf(1, "hw.disknames=");
    for(i = 0; i < DC_MAX; i++){
      if(diskctl(DC_INFO, i, 0, 1, &disk) < 0)
        continue;
      if(!first)
        printf(1, ",");
      first = 0;
      name(&disk);
      if(disk.flags & DC_BOOT_DISK)
        printf(1, ":boot");
      if(disk.flags & DC_ACTIVE)
        printf(1, ":active");
      if(disk.flags & DC_AUTHORIZED)
        printf(1, ":authorized");
    }
    printf(1, "\n");
  } else if(argc == 2 && (!strcmp(argv[1], "hw.bootdisk") || !strcmp(argv[1], "hw.live")) &&
            diskctl(DC_BOOT, 0, 0, 1, &boot) == 0){
    if(!strcmp(argv[1], "hw.live"))
      printf(1, "hw.live=%d\n", boot.live);
    else if(boot.identified == 1){
      for(i = 0; i < DC_MAX; i++)
        if(diskctl(DC_INFO, i, 0, 1, &disk) == 0 && disk.flags & DC_BOOT_DISK){
          printf(1, "hw.bootdisk=");
          name(&disk);
          printf(1, "\n");
          break;
        }
    } else
      printf(1, "hw.bootdisk=bios:0x%x\n", boot.drive);
  } else {
    printf(2, "usage: sysctl hw.machine | hw.ncpu | hw.display | hw.panel | hw.edid | hw.brightness[=20..100] | hw.usb | hw.disknames | hw.bootdisk | hw.live | kern.diskstats | vfs.ext2.stats\n");
    return 1;
  }
  return 0;
}
