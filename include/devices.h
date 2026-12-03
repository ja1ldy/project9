/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_DEVICES_H
#define PROJECT9_DEVICES_H

#define CONSOLE 1
#define DEV_KEYBOARD 2
#define DEV_POINTER 3
#define DEV_FB 4
#define DEV_MEMORY 5
#define DEV_RTC 6
#define DEV_USB 7
#define DEV_PTY_MASTER 8
#define DEV_PTY_SLAVE 9
#define DEV_NET 10
#define P9_NPTY 8
#define USB_DISK_COUNT 8

#define POINTER_MOUSE 0
#define POINTER_TOUCHPAD 1
static inline int
console_raw_device(int major, int minor)
{
  return (major == DEV_FB && minor == 0) ||
         (major == DEV_KEYBOARD && minor == 0) ||
         (major == DEV_POINTER && (minor == POINTER_MOUSE || minor == POINTER_TOUCHPAD));
}

#define MEMORY_NULL 0
#define MEMORY_ZERO 1
#define MEMORY_RANDOM 2

#define INPUT_KEY 1
#define INPUT_RELATIVE 2

// raw keyboard bytes use the controller translated set one stream
struct input_event {
  unsigned int type;
  int x, y;
  unsigned int buttons;
  unsigned int code;
};

#define KBDIOGETMODE 0x6b01
#define KBD_MODE_SET1 1

#define FBIOGETINFO 0x6601
#define FBIOGETMODE 0x6602
#define FBIOGETSCANOUT 0x6603
#define FBIOGETPANEL 0x6610
#define FBIOGETEDID 0x6611
#define FBIOSETBRIGHTNESS 0x6612
#define FB_PANEL_LVDS 1U
#define FB_PANEL_ON 2U
#define FB_PANEL_EDID 4U
#define FB_PANEL_PWM 8U
#define FB_PANEL_COMBINATION 16U
#define FB_PANEL_ACTIVE_LOW 32U
#define FB_PANEL_LBPC 64U
#define FB_PANEL_LBPC_SHIFT 8U
#define FB_PANEL_LBPC_MASK (255U << FB_PANEL_LBPC_SHIFT)
#define FB_BRIGHTNESS_MIN 20U
#define FB_EDID_SIZE 128
#define FB_MODE_BOCHS 1
#define FB_MODE_VBE 2
#define FB_MODE_GM45 3

struct fbmode {
  unsigned int backend, version, mode;
  char oem[80];
};

struct fbscanout {
  unsigned int plane, pipe, frame;
};

struct fbpanel {
  unsigned int flags, width, height;
  unsigned int preferred_width, preferred_height;
  unsigned int duty, period;
};

struct fbedid {
  unsigned char bytes[FB_EDID_SIZE];
};

struct fbinfo {
  unsigned int width, height, stride, bits_per_pixel;
};

#endif
