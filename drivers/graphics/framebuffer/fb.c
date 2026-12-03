/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "mmu.h"
#ifndef P9_FB_HOST_TEST
#include "x86.h"
#endif
#include "../../tty/screen.h"
#include "tty.h"
#include "devices.h"
#include "boothw.h"
#include "gm45.h"

#define BOCHS_WIDTH BOOT_FB_LEGACY_WIDTH
#define BOCHS_HEIGHT BOOT_FB_MAX_HEIGHT
#define FB_BPP 32
#define CELL_W 12
#define CELL_H 24
#define COLS (width / CELL_W)
#define ROWS (height / CELL_H)
#define PAD_X ((width - COLS * CELL_W) / 2)
#define FG_COLOR 0x00FFFFFF
#define BG_COLOR 0x00000000

_Static_assert(BOOT_FB_MAX_WIDTH / CELL_W <= TTY_MAX_COLS &&
               BOOT_FB_MAX_HEIGHT / CELL_H <= TTY_MAX_ROWS,
               "terminal size exceeds pager limits");
_Static_assert(BOOT_FB_MAX_STRIDE * BOOT_FB_MAX_HEIGHT <= KERNBASE - FB_USER,
               "framebuffer exceeds user mapping window");
_Static_assert(BOOT_FB_MAX_STRIDE * BOOT_FB_MAX_HEIGHT <= DEVSPACE - FB_VIRT &&
               BOCHS_WIDTH * BOCHS_HEIGHT * 8U <= DEVSPACE - FB_VIRT,
               "framebuffer exceeds kernel mapping window");
_Static_assert(GM45_NATIVE_BYTES <= DEVSPACE - FB_NATIVE_VIRT &&
               BOOT_FB_MAX_STRIDE * BOOT_FB_MAX_HEIGHT <= FB_NATIVE_VIRT - FB_VIRT,
               "native framebuffer overlaps another mapping");

static int width, height, pitch;

static uint fb_phys = 0;
static uint *fb_mem = (uint*)FB_VIRT;
static int fb_ready = 0;
static int fb_backend;
static int native_requested;
static int mirror;
static int initialized;
static int graphics;
static int cursor_drawn;
static int top;
static int cur_col = 0;
static int cur_row = 0;
static uint cur_fg = FG_COLOR;
static uint cur_bg;
static uint cursor_pixels[CELL_H][CELL_W];
static int saved_col, saved_row, cursor_visible = 1;
static int autowrap = 1, wrap_pending;

static struct cell {
  uint fg, bg, ch;
} text[BOOT_FB_MAX_HEIGHT / CELL_H][BOOT_FB_MAX_WIDTH / CELL_W];
static struct cell shown[NELEM(text)][NELEM(text[0])];
static uint padding[NELEM(text)], shown_padding[NELEM(text)], scanline[BOOT_FB_MAX_WIDTH];
static int repaint;

void
fbstyle(int fg, int bg)
{
  static const uint colors[] = {
    0x000000, 0xaa0000, 0x00aa00, 0xaa5500,
    0x5555ff, 0xaa00aa, 0x00aaaa, 0xffffff,
    0x555555, 0xff5555, 0x50fa7b, 0xf1fa8c,
    0x58a6ff, 0xbd93f9, 0x8be9fd, 0xffffff
  };

  cur_fg = colors[fg];
  cur_bg = colors[bg];
}

#include "spleen.h"

static uint pci_read(uint bus, uint slot, uint func, uint offset)
{
  uint addr = (1U << 31) | (bus << 16) | (slot << 11) | (func << 8) | (offset & 0xfc);
  outsl(0xcf8, &addr, 1);
  uint val = 0;
  insl(0xcfc, &val, 1);
  return val;
}

static void vbe_write(ushort index, ushort val)
{
  outw(0x01ce, index);
  outw(0x01cf, val);
}

static ushort vbe_read(ushort index)
{
  outw(0x01ce, index);
  return inw(0x01cf);
}

static int
bochs(uint buses)
{
  uint bus, slot, id, bar;

  for(bus = 0; bus < buses && !fb_phys; bus++)
    for(slot = 0; slot < 32; slot++){
      id = pci_read(bus, slot, 0, 0);
      if(id != 0x11111234 && id != 0xbeef80ee)
        continue;
      bar = pci_read(bus, slot, 0, 0x10);
      if(!(bar & 1) && (bar & ~0xfU) >= MMIO_MIN(physlimit)){
        fb_phys = bar & ~0xfU;
        break;
      }
    }
  if(!fb_phys || fb_phys > ~0U - BOCHS_WIDTH * BOCHS_HEIGHT * 8U)
    return 0;
  vbe_write(4, 0);
  vbe_write(1, BOCHS_WIDTH);
  vbe_write(2, BOCHS_HEIGHT);
  vbe_write(3, FB_BPP);
  vbe_write(4, 0x41);
  if(vbe_read(1) != BOCHS_WIDTH || vbe_read(2) != BOCHS_HEIGHT || vbe_read(3) != FB_BPP){
    vbe_write(4, 0);
    fb_phys = 0;
    return 0;
  }
  vbe_write(6, BOCHS_WIDTH);
  width = pitch = BOCHS_WIDTH;
  height = BOCHS_HEIGHT;

  // a second screen height lets the viewport cross the end of the ring
  mirror = vbe_read(7) >= 2 * height;
  return 1;
}

void
fbinit(void)
{
  const struct boothw *hw = P2V(BOOTHW_ADDR);

  if(hw->magic == BOOTHW_MAGIC && hw->text_boot == BOOTHW_TEXT_MAGIC)
    return;

  if(bochs(hw->magic == BOOTHW_MAGIC && hw->fbaddr ? 1 : 256)){
    fb_backend = FB_MODE_BOCHS;
    fb_ready = 1;
    return;
  }
  if(hw->magic != BOOTHW_MAGIC ||
     !bootfbsizevalid(hw->width, hw->height, hw->stride,
                      bootoptsvalid(&hw->options) && (hw->options.flags & BOOT_FB_NATIVE)) ||
     hw->fbaddr < MMIO_MIN(physlimit) || (hw->fbaddr & (PGSIZE-1)) ||
     hw->stride * hw->height > ~0U - hw->fbaddr)
    return;
  fb_backend = FB_MODE_VBE;
  native_requested = bootgm45requested(&hw->options);
  fb_phys = hw->fbaddr;
  width = hw->width;
  height = hw->height;
  pitch = hw->stride / sizeof(uint);
  fb_ready = 1;
}

void
fb_gm45(const struct pci_device *d)
{
  if(fb_backend != FB_MODE_VBE || !fb_ready)
    return;
  if(gm45scanout(d, fb_phys, width, height, pitch * sizeof(uint))){
    fb_backend = FB_MODE_GM45;
    if(native_requested && width == BOOT_FB_LEGACY_WIDTH && height == BOOT_FB_MAX_HEIGHT &&
       pitch == BOOT_FB_LEGACY_WIDTH && !mirror && !graphics)
      consolefbnative();
  } else
    cprintf("gm45: retaining VBE framebuffer\n");
}

void
fbtextsize(int *cols, int *rows)
{
  *cols = fb_ready ? COLS : TTY_COLS;
  *rows = fb_ready ? ROWS : TTY_ROWS;
}

int
fbactive(void)
{
  return fb_ready;
}

void
fblog(void)
{
  if(fb_ready)
    cprintf("console: Spleen framebuffer %dx%d, stride %d, pa 0x%x, %s\n",
            width, height, pitch * sizeof(uint), fb_phys,
            mirror ? "mirrored scroll" : "single framebuffer");
  else
    cprintf("console: VGA text mode, 80x24\n");
}

int
fb_map(pde_t *pgdir)
{
  if(!fb_ready)
    return 0;
  return mappages(pgdir, (void*)FB_VIRT, pitch * height * 4 * (mirror + 1),
                  fb_phys, PTE_W | PTE_PCD | PTE_PWT);
}

static void
fill(uint *dst, uint color, uint count)
{
#if (defined(__i386__) || defined(__x86_64__)) && !defined(P9_FB_PORTABLE_PIXELS)
  asm volatile("cld; rep stosl" : "+D"(dst), "+c"(count) : "a"(color) : "memory", "cc");
#else
  while(count--)
    *dst++ = color;
#endif
}

static void
copy_pixels(uint *dst, const uint *src, uint count)
{
#if (defined(__i386__) || defined(__x86_64__)) && !defined(P9_FB_PORTABLE_PIXELS)
  asm volatile("cld; rep movsl" : "+D"(dst), "+S"(src), "+c"(count) : : "memory", "cc");
#else
  while(count--)
    *dst++ = *src++;
#endif
}

static void
glyphline(uint *pixels, const struct cell *cell, int y)
{
  uint bits = spleen[cell->ch - ' '][y];
  for(int x = 0; x < CELL_W; x++)
    pixels[x] = bits & (0x8000U >> x) ? cell->fg : cell->bg;
}

static void
draw(int col, int row, int ch, uint fg)
{
  struct cell cell = {fg, cur_bg, ch >= 32 && ch <= 126 ? ch : ' '};
  uint pixels[CELL_W];
  if(!mirror){
    text[row][col] = cell;
    if(repaint || !memcmp(&shown[row][col], &cell, sizeof(cell)))
      return;
    shown[row][col] = cell;
  }
  int py = (top + row * CELL_H) % height;
  uint *line = fb_mem + py * pitch + PAD_X + col * CELL_W;
  for(int y = 0; y < CELL_H; y++, line += pitch){
    glyphline(pixels, &cell, y);
    copy_pixels(line, pixels, CELL_W);
    if(mirror)
      copy_pixels(line + height * pitch, pixels, CELL_W);
  }
}

static void
cursor(int show)
{
  int py = (top + cur_row * CELL_H) % height;
  uint *line = fb_mem + py * pitch + PAD_X + cur_col * CELL_W;
  for(int y = 0; y < CELL_H; y++, line += pitch){
    for(int x = 0; x < CELL_W; x++){
      if(show)
        cursor_pixels[y][x] = line[x];
      uint pixel = show ? (line[x] ^ 0x00ffffff) : cursor_pixels[y][x];
      line[x] = pixel;
      if(mirror)
        line[x + height * pitch] = pixel;
    }
  }
  cursor_drawn = show;
}

static void
drawrows(void)
{
  for(int row = 0; row < ROWS; row++){
    int col = 0;
    if(padding[row] != shown_padding[row]){
      for(int y = 0; y < CELL_H; y++){
        uint *dst = fb_mem + (row * CELL_H + y) * pitch;
        fill(dst, padding[row], PAD_X);
        fill(dst + PAD_X + COLS * CELL_W, padding[row],
             width - PAD_X - COLS * CELL_W);
      }
      shown_padding[row] = padding[row];
    }
    while(col < COLS){
      int first, count;
      while(col < COLS && !memcmp(&text[row][col], &shown[row][col], sizeof(struct cell)))
        col++;
      first = col;
      while(col < COLS && memcmp(&text[row][col], &shown[row][col], sizeof(struct cell)))
        col++;
      count = col - first;
      if(!count)
        break;
      for(int y = 0; y < CELL_H; y++){
        uint *dst = fb_mem + (row * CELL_H + y) * pitch + PAD_X + first * CELL_W;
        for(int i = 0; i < count; i++)
          glyphline(scanline+i*CELL_W, &text[row][first+i], y);
        copy_pixels(dst, scanline, count * CELL_W);
      }
      memmove(&shown[row][first], &text[row][first], count * sizeof(struct cell));
    }
  }
  repaint = 0;
}

void
fbflush(void)
{
  if(repaint)
    drawrows();
  if(!graphics && initialized && cursor_visible && !cursor_drawn)
    cursor(1);
}

static void
blankrow(int row)
{
  for(int col = 0; col < COLS; col++)
    text[row][col] = (struct cell){cur_fg, cur_bg, ' '};
  padding[row] = cur_bg;
}

static void
clear(void)
{
  fill(fb_mem, cur_bg, pitch * height * (mirror + 1));
  if(mirror)
    vbe_write(9, 0);
  else {
    for(int row = 0; row < ROWS; row++){
      blankrow(row);
      memmove(shown[row], text[row], COLS * sizeof(text[0][0]));
      shown_padding[row] = padding[row];
    }
  }
  repaint = 0;
  top = cur_col = cur_row = wrap_pending = 0;
}

/* the console holds its lock and no framebuffer file has been opened */
const char *
fb_native(void)
{
  uint pa;
  const char *reason;

  if(!native_requested || fb_backend != FB_MODE_GM45 || !fb_ready ||
     width != 1024 || height != 768 || pitch != 1024 || mirror || graphics)
    return "framebuffer not eligible";
  native_requested = 0;
  reason = gm45native(fb_phys, &pa);
  if(reason)
    return reason;
  fb_phys = pa;
  fb_mem = (uint*)FB_NATIVE_VIRT;
  width = BOOT_FB_NATIVE_WIDTH;
  height = BOOT_FB_MAX_HEIGHT;
  pitch = GM45_NATIVE_STRIDE / sizeof(uint);
  clear();
  cursor_drawn = saved_col = saved_row = 0;
  initialized = 1;
  return 0;
}

static void
scroll(void)
{
  if(mirror){
    // the old top row becomes the blank bottom row after the offset moves
    uint *dst = fb_mem + top * pitch;
    fill(dst, cur_bg, CELL_H * pitch);
    fill(dst + height * pitch, cur_bg, CELL_H * pitch);
    top = (top + CELL_H) % height;
    vbe_write(9, top);
  } else {
    // scroll the text in ram and repaint once per console flush
    memmove(text, text + 1, (ROWS - 1) * sizeof(text[0]));
    memmove(padding, padding + 1, (ROWS - 1) * sizeof(padding[0]));
    blankrow(ROWS - 1);
    fill(fb_mem + ROWS * CELL_H * pitch, cur_bg, (height - ROWS * CELL_H) * pitch);
    repaint = 1;
  }
  cur_row = ROWS - 1;
}

static void
prepare(void)
{
  if(!initialized){
    initialized = 1;
    clear();
  }
  if(cursor_drawn)
    cursor(0);
}

static void
erase(int first, int last)
{
  int row, col, cells, py, y;
  uint *line;

  while(first < last){
    row = first / COLS;
    col = first % COLS;
    cells = COLS - col;
    if(cells > last-first)
      cells = last-first;
    if(!mirror){
      for(int i = 0; i < cells; i++){
        text[row][col + i] = (struct cell){cur_fg, cur_bg, ' '};
        if(!repaint)
          shown[row][col + i] = text[row][col + i];
      }
    }
    py = (top + row * CELL_H) % height;
    line = fb_mem + py * pitch + PAD_X + col * CELL_W;
    for(y = 0; !repaint && y < CELL_H; y++, line += pitch){
      fill(line, cur_bg, cells * CELL_W);
      if(mirror)
        fill(line + height * pitch, cur_bg, cells * CELL_W);
    }
    first += cells;
  }
}

static void
copyrow(int dst, int src)
{
  uint *to = fb_mem + ((top + dst * CELL_H) % height) * pitch;
  uint *from = fb_mem + ((top + src * CELL_H) % height) * pitch;
  uint bytes = CELL_H * pitch * sizeof(uint);

  memmove(to, from, bytes);
  memmove(to + height * pitch, to, bytes);
}

static void
movelines(int n, int insert)
{
  int row, first = cur_row, last = ROWS;

  if(n > last-first)
    n = last-first;
  if(mirror){
    if(insert){
      for(row = last-1; row >= first+n; row--)
        copyrow(row, row-n);
    } else {
      for(row = first; row < last-n; row++)
        copyrow(row, row+n);
    }
    for(row = insert ? first : last-n; row < (insert ? first+n : last); row++){
      uint *dst = fb_mem + ((top + row * CELL_H) % height) * pitch;
      fill(dst, cur_bg, CELL_H * pitch);
      fill(dst + height * pitch, cur_bg, CELL_H * pitch);
    }
  } else {
    int dst = insert ? first+n : first;
    int src = insert ? first : first+n;
    memmove(text + dst, text + src, (last-first-n) * sizeof(text[0]));
    memmove(padding + dst, padding + src, (last-first-n) * sizeof(padding[0]));
    for(row = insert ? first : last-n; row < (insert ? first+n : last); row++)
      blankrow(row);
    repaint = 1;
  }
  cur_col = 0;
}

void
fbctl(int cmd, int a, int b)
{
  int first, last, pos;

  if(graphics)
    return;
  prepare();
  pos = cur_row * COLS + cur_col;
  if(cmd != SCREEN_SAVE && cmd != SCREEN_CURSOR)
    wrap_pending = 0;
  switch(cmd){
  case SCREEN_SET:
    if(a >= 0)
      cur_col = screenbound(a, COLS);
    if(b >= 0)
      cur_row = screenbound(b, ROWS);
    break;
  case SCREEN_MOVE:
    cur_col = screenbound(cur_col+a, COLS);
    cur_row = screenbound(cur_row+b, ROWS);
    break;
  case SCREEN_SAVE:
    saved_col = cur_col;
    saved_row = cur_row;
    break;
  case SCREEN_RESTORE:
    cur_col = saved_col;
    cur_row = saved_row;
    break;
  case SCREEN_CURSOR:
    cursor_visible = a;
    break;
  case SCREEN_WRAP:
    autowrap = !!a;
    break;
  case SCREEN_INSERT_LINES: case SCREEN_DELETE_LINES:
    movelines(a, cmd == SCREEN_INSERT_LINES);
    break;
  case SCREEN_ERASE:
    erase(pos, pos + (a < COLS-cur_col ? a : COLS-cur_col));
    break;
  case SCREEN_LINE: case SCREEN_DISPLAY:
    if(a < 0 || a > 2)
      break;
    first = cmd == SCREEN_LINE ? cur_row * COLS : 0;
    last = cmd == SCREEN_LINE ? first + COLS : ROWS * COLS;
    erase(a == 0 ? pos : first, a == 1 ? pos+1 : last);
    break;
  }
}

void
fbputc(int c)
{
  int pending = wrap_pending;

  if(!fb_ready || graphics)
    return;
  prepare();
  wrap_pending = 0;
  if(c == 0x0c){
    clear();
  } else if(c == '\n' || c == '\r' || c == BACKSPACE){
    if(c == '\n'){
      cur_col = 0;
      cur_row++;
    } else if(c == '\r'){
      cur_col = 0;
    } else if(pending){
      draw(cur_col, cur_row, ' ', cur_fg);
    } else if(cur_col > 0 || cur_row > 0){
      if(cur_col == 0){
        cur_row--;
        cur_col = COLS;
      }
      cur_col--;
      draw(cur_col, cur_row, ' ', cur_fg);
    }
  } else if(c == '\t'){
    int n = 8 - cur_col % 8;
    if(n > COLS-cur_col)
      n = COLS-cur_col;
    wrap_pending = pending;
    while(n--)
      fbputc(' ');
    return;
  } else {
    if(pending){
      cur_col = 0;
      if(++cur_row == ROWS)
        scroll();
    }
    draw(cur_col, cur_row, c, cur_fg);
    if(cur_col == COLS-1)
      wrap_pending = autowrap;
    else
      cur_col++;
  }
  if(cur_row == ROWS)
    scroll();
}

int
fbgetinfo(struct fbinfo *info)
{
  if(!fb_ready)
    return -1;
  *info = (struct fbinfo){ width, height, pitch * sizeof(uint), FB_BPP };
  return 0;
}

int
fbgetmode(struct fbmode *mode)
{
  const struct boothw *hw = P2V(BOOTHW_ADDR);
  if(!fb_ready) return -1;
  memset(mode, 0, sizeof(*mode));
  mode->backend = fb_backend;
  if((fb_backend == FB_MODE_VBE || fb_backend == FB_MODE_GM45) && fb_mem == (uint*)FB_VIRT &&
     hw->magic == BOOTHW_MAGIC){
    mode->version = hw->vbe_version;
    mode->mode = hw->vbe_mode;
    memmove(mode->oem, hw->vbe_oem, sizeof(mode->oem)-1);
  }
  return 0;
}

int
fbpixels(char *dst, uint count, uint off)
{
  uint first, size = pitch * height * sizeof(uint);
  char *buffer = (char*)fb_mem;

  if(off >= size)
    return 0;
  if(count > size - off)
    count = size - off;
  if(count > PGSIZE)
    count = PGSIZE;
  off = (off + top * pitch * sizeof(uint)) % size;
  first = count < size - off ? count : size - off;
  memmove(dst, buffer + off, first);
  if(first != count)
    memmove(dst + first, buffer, count - first);
  return count;
}

int
fbmapuser(pde_t *pgdir, uint len, int writable)
{
  uint size = PGROUNDUP(pitch * height * sizeof(uint));

  if(!fb_ready || !len || len > size || (fb_phys & (PGSIZE-1)) ||
     size - 1 > ~0U - fb_phys)
    return -1;
  return mappages(pgdir, (void*)FB_USER, len, fb_phys,
                  PTE_U | PTE_DEVICE | PTE_PCD | PTE_PWT | (writable ? PTE_W : 0));
}

void
fbdisplay(int count)
{
  if(graphics == count)
    return;
  if(!graphics || !count){
    clear();
    cursor_drawn = 0;
    cursor_visible = autowrap = 1;
  }
  graphics = count;
}
