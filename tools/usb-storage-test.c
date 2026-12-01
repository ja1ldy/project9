/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

/* host test of the actual bulk only transport implementation */
#include "../drivers/usb/storage.c"

extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)) { puts("usb storage test failed at " #x); abort(); } } while(0)

void acquiresleep(struct sleeplock *l) { (void)l; }
void releasesleep(struct sleeplock *l) { (void)l; }
void cprintf(char *fmt, ...) { (void)fmt; }

static uint phase, tag, length, remain, opcode, expected_direction;
static uint input_toggle, output_toggle, lba, blocks, bad_tag, calls;
static uchar medium[4096];
static uint reject_flush, write_cache, stall_status, cleared, reject_write;
static uint control_pending, sense_key = 5, sense_asc = 0x20;
static uint stall_data, stalled_data;
static int port_state = 1;

static int
status(struct usbhost *h, uint port)
{
  (void)h; (void)port;
  return port_state;
}

static int
packet(struct usbhost *h, uint address, uint ep, uint max, uint direction,
       uint toggle, void *data, uint n)
{
  uchar *p = data;
  uint *expected = direction == USB_IN ? &input_toggle : &output_toggle;
  CHECK(address == 1);
  if(ep == 0){
    CHECK(max == 64);
    if(direction == USB_SETUP){
      CHECK(n == 8 && p[0] == 2 && p[1] == 1 && p[4] == 0x81);
      control_pending = 1;
      return 8;
    }
    CHECK(control_pending && direction == USB_IN && n == 0 && toggle == 1);
    control_pending = 0;
    input_toggle = 0;
    cleared++;
    return 0;
  }
  CHECK(address == 1 && max == 512 && ep == (direction == USB_IN ? 1U : 2U));
  CHECK(toggle == *expected);
  calls++;
  if(phase == 2 && stall_status){
    CHECK(direction == USB_IN && n == 13);
    stall_status = 0;
    return USB_STALL;
  }
  if(phase == 1 && stall_data){
    CHECK(direction == USB_IN && opcode == 0x28);
    stall_data = 0; stalled_data = 1; phase = 2;
    return USB_STALL;
  }
  *expected ^= ((n+max-1)/max) & 1;
  if(!phase){
    CHECK(direction == USB_OUT && n == 31 && little(p,4) == 0x43425355);
    tag = little(p+4,4);
    length = remain = little(p+8,4);
    expected_direction = p[12] & 128 ? USB_IN : USB_OUT;
    opcode = p[15];
    CHECK(p[14] == ((opcode == 3 || opcode == 0x1a) ? 6 : 10));
    CHECK(h->timeout_ticks == ((opcode == 0x2a || opcode == 0x35) ? 3000U : 0U));
    lba = big(p+17);
    blocks = (uint)p[22]*256 + p[23];
    phase = remain ? 1 : 2;
  } else if(phase == 1){
    CHECK(direction == expected_direction && n <= remain);
    if(opcode == 3 || opcode == 0x1a){
      CHECK(direction == USB_IN && n == length);
      memset(p,0,n);
      if(opcode == 3){
        CHECK(n == 18);
        p[0] = 0x70; p[2] = sense_key; p[7] = 10; p[12] = sense_asc;
      } else {
        CHECK(n == 24);
        p[0] = 23; p[4] = 8; p[5] = 18; p[6] = write_cache ? 4 : 0;
      }
      remain = 0; phase = 2;
      return n;
    }
    CHECK(opcode == (direction == USB_IN ? 0x28U : 0x2aU));
    CHECK(lba == 7 && blocks*512 == length && length <= sizeof medium);
    if(direction == USB_IN)
      memmove(p, medium+length-remain, n);
    else
      memmove(medium+length-remain, p, n);
    remain -= n;
    if(!remain) phase = 2;
  } else {
    CHECK(direction == USB_IN && n == 13);
    put(p, 0x53425355);
    put(p+4, tag + bad_tag);
    put(p+8, stalled_data ? length : 0);
    p[12] = stalled_data || (reject_flush && opcode == 0x35) || (reject_write && opcode == 0x2a);
    stalled_data = 0;
    phase = 0;
  }
  return n;
}

int
main(void)
{
  static uchar data[4096];
  struct usbhost h = {.status = status, .packet = packet, .highspeed = 1};
  disks[0] = (struct usb_disk){.host = &h, .active = 1, .address = 1, .sectors = 64, .control_max = 64,
       .input = {1,512,0}, .output = {2,512,0}};
  disks[0].generation = 1;
  uint generation;
  CHECK(usbcapacity(0, &generation) == 64 && usbcapacity(1, &generation) == 0);
  for(uint i=0; i<sizeof data; i++) data[i] = i%251;
  CHECK(usbtransfer(0,1,7,8,data,1) == 0 && calls == 3);
  CHECK(opcode == 0x2a && expected_direction == USB_OUT);
  for(uint i=0; i<sizeof data; i++) CHECK(medium[i] == data[i]);
  memset(data,0,sizeof data);
  CHECK(usbtransfer(0,1,7,8,data,0) == 0 && calls == 6);
  CHECK(opcode == 0x28 && expected_direction == USB_IN);
  for(uint i=0; i<sizeof data; i++) CHECK(data[i] == i%251);
  CHECK(usbflush(0,1) == 0 && calls == 8 && opcode == 0x35 && length == 0);
  CHECK(usbtransfer(0,1,63,2,data,0) < 0 && calls == 8);
  CHECK(usbtransfer(0,1,0,0,data,1) < 0 && calls == 8);
  stall_status = 1;
  CHECK(usbflush(0,1) == 0 && cleared == 1 && h.timeout_ticks == 0);
  stall_data = 1;
  CHECK(usbtransfer(0,1,7,8,data,0) < 0 && cleared == 2 && !disks[0].failed);
  CHECK(usbtransfer(0,1,7,8,data,0) == 0);
  reject_flush = 1; write_cache = 1;
  CHECK(usbflush(0,1) < 0 && !disks[0].write_through && !disks[0].failed);
  write_cache = 0;
  CHECK(usbflush(0,1) == 0 && disks[0].write_through);
  uint before = calls;
  CHECK(usbflush(0,1) == 0 && calls == before);
  disks[0].write_through = 0;
  sense_key = 3; sense_asc = 0x0c;
  CHECK(usbflush(0,1) < 0 && !disks[0].write_through);
  reject_flush = 0; reject_write = 1;
  CHECK(usbtransfer(0,1,7,8,data,1) < 0 && !disks[0].failed);
  bad_tag = 1; before = calls;
  CHECK(usbflush(0,1) < 0 && calls == before+2);
  CHECK(usbflush(0,1) < 0 && calls == before+2 && usbcapacity(0, &generation) == 0);
  struct usb_disk candidate = {.host = &h, .address = 1, .sectors = 64,
    .input = {1,512,0}, .output = {2,512,0}};
  cached_disk = &disks[0];
  detach(&disks[0]);
  CHECK(!cached_disk && free_slot() == 0 && !disks[0].host);
  for(uint i = 2; i < 40; i++){
    attach(free_slot(), &candidate);
    CHECK(usbcapacity(0, &generation) == 64 && generation == i);
    CHECK(usbtransfer(0,i-1,7,8,data,0) < 0 && usbflush(0,i-1) < 0);
    CHECK(usbrawread(0,i-1,(char*)data,1,0,0) < 0);
    CHECK(usbrawread(0,i,(char*)data,1,64*512,0) == 0);
    CHECK(!disks[0].failed && !disks[0].write_through);
    detach(&disks[0]);
  }
  attach(free_slot(), &candidate);
  bad_tag = reject_write = input_toggle = output_toggle = 0;
  medium[0] = 0x5a;
  CHECK(usbcapacity(0, &generation) == 64 && generation == 40);
  before = calls;
  CHECK(usbrawread(0,generation,(char*)data,1,7*512,0) == 1 && data[0] == 0x5a);
  CHECK(calls == before+3);
  CHECK(usbrawread(0,generation,(char*)data,1,7*512,1) == 1 && calls == before+3);
  port_state = 3;
  CHECK(usbrawread(0,generation,(char*)data,1,7*512,0) < 0 && !cached_disk);
  CHECK(free_slot() == 0 && !disks[0].active);
  port_state = 1;
  for(uint i = 0; i < NELEM(disks); i++){
    CHECK(free_slot() == (int)i);
    attach(i, &candidate);
  }
  CHECK(free_slot() < 0);
  for(uint i = 0; i < NELEM(disks); i++) detach(&disks[i]);
  disks[0].generation = ~0U;
  CHECK(free_slot() == 1);
  puts("USB STORAGE HOST TESTS PASSED (generation reuse and stale handles)");
  return 0;
}
