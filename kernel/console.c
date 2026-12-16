/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include "term.h"
#include "kmsg.h"
static struct kmsg_ring messages;
static unsigned capture,held;
void console_hold(unsigned hold){held=hold;}
size_t console_messages(char *out,size_t cap) {return kmsg_copy(&messages,out,cap);}
#include <stdarg.h>
#define COM 0x3f8
static volatile uint16_t *const vga = (volatile uint16_t *)0xb8000;
static unsigned row, col, pending_wrap, boot_palette=1;
static struct term term;
static int serial;
static uint64_t origin, hz, last;
static uint64_t ticks(void) {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}
static void serial_char(char c) {
    if (!serial) return;
    for (unsigned i = 0; i < 100000; ++i) {
        if (in8(COM+5) & 0x20) { out8(COM, (uint8_t)c); return; }
    }
}
static uint16_t blank(void){return (uint16_t)((boot_palette?7:term_attr(&term))<<8)|32;}
static void scroll_region(int direction){
    unsigned top=term.top,bottom=term_bottom(&term,25);
    if(direction>0){for(unsigned i=top*80;i<bottom*80;++i)vga[i]=vga[i+80];for(unsigned i=bottom*80;i<(bottom+1)*80;++i)vga[i]=blank();}
    else {for(unsigned i=(bottom+1)*80;i> (top+1)*80;--i)vga[i-1]=vga[i-81];for(unsigned i=top*80;i<(top+1)*80;++i)vga[i]=blank();}
}
static void index_line(int reverse){int direction=term_index(&term,&row,25,reverse);if(direction)scroll_region(direction);}
static void edit_cell(unsigned y,unsigned x,unsigned sy,unsigned sx){vga[y*80+x]=sy==25?blank():vga[sy*80+sx];}
static void screen_put(char c) {
    if(held)return;
    if(fb_active()) {fb_put(c);return;}
    int esc=term_byte(&term,(unsigned char)c);
    if(esc) {
        if(esc==1)return;
        int direction=term_move(&term,c,&row,&col,25,80);if(direction)scroll_region(direction);if(!(term.private_mode==0&&(c=='m'||c=='n'||c=='c'||c=='g'))&&!(term.private_mode==1&&(c=='h'||c=='l')&&!term.origin))pending_wrap=0;
        term_edit(&term,c,row,col,25,80,edit_cell);
        if(c=='J'||c=='K'||c=='X'||(term.private_mode==2&&c=='c'))for(unsigned y=0;y<25;++y)for(unsigned x=0;x<80;++x)if(term_erase(&term,c,y,x,row,col))vga[y*80+x]=blank();
        goto cursor;
    }
    if(c=='\b'){if(pending_wrap)pending_wrap=0;else if(col)--col;}
    else if(c=='\r'){col=0;pending_wrap=0;}
    else if(c=='\n'||c=='\v'||c=='\f'){if(term.newline)col=0;pending_wrap=0;index_line(0);}
    else if(c=='\t'){col=term_tab(&term,col,80,0);pending_wrap=0;}
    else if((unsigned char)c>=32){
        if(pending_wrap){col=0;pending_wrap=0;index_line(0);}
        if(term.insert){struct term t=term;t.a=1;t.private_mode=0;term_edit(&t,'@',row,col,25,80,edit_cell);}
        vga[row*80+col]=(uint16_t)(term_attr(&term)<<8)|term_glyph(&term,(unsigned char)c,1);
        if(col==79)pending_wrap=!term.nowrap;else ++col;
    }
 cursor:;
    unsigned pos = row*80+col;
    out8(0x3d4,10);out8(0x3d5,term.hidden?0x20:0);
    out8(0x3d4, 14); out8(0x3d5, (uint8_t)(pos>>8));
    out8(0x3d4, 15); out8(0x3d5, (uint8_t)pos);
}
static void put(char c) {
    static int previous_cr;
    if(capture)kmsg_append(&messages,c);
    if(c=='\n'&&!previous_cr)serial_char('\r');
    serial_char(c);previous_cr=c=='\r';
    screen_put(c);
}
void console_replay(void) {
    static const char clear[]="\033[2J\033[H";
    term_init(&term,boot_palette?0x1f:7);pending_wrap=0;
    for(unsigned i=0;i<sizeof(clear)-1;++i)screen_put(clear[i]);
    size_t at=(messages.next+P9_KMSG_SIZE-messages.used)%P9_KMSG_SIZE;
    for(size_t i=0;i<messages.used;++i)screen_put(messages.data[(at+i)%P9_KMSG_SIZE]);
}
static void str(const char *s) { while (*s) put(*s++); }
static void num(uint64_t n, unsigned radix, unsigned width) {
    char buf[32]; unsigned len = 0;
    do { buf[len++] = "0123456789abcdef"[n%radix]; n /= radix; } while (n);
    while (len < width) { put('0'); --width; }
    while (len) put(buf[--len]);
}
static void print(const char *fmt, va_list ap) {
    while (*fmt) {
        if (*fmt != '%') { put(*fmt++); continue; }
        ++fmt;
        switch (*fmt) {
        case 's': str(va_arg(ap, const char *)); break;
        case 'u': num(va_arg(ap, unsigned), 10, 0); break;
        case 'x': num(va_arg(ap, unsigned), 16, 0); break;
        case 'q': num(va_arg(ap, uint64_t), 10, 0); break;
        case 'p': str("0x"); num(va_arg(ap, uint64_t), 16, 0); break;
        case '%': put('%'); break;
        default: put('?'); break;
        }
        if (*fmt) ++fmt;
    }
}
void console_init(void) {
    // use the full character height without changing the underlying cell
    out8(0x3d4,9);unsigned bottom=in8(0x3d5)&31u;
    out8(0x3d4,10);out8(0x3d5,0);
    out8(0x3d4,11);out8(0x3d5,(uint8_t)bottom);
    term_init(&term,boot_palette?0x1f:7);pending_wrap=0;

    out8(COM+1, 0); out8(COM+3, 0x80); out8(COM, 1); out8(COM+1, 0);
    out8(COM+3, 3); out8(COM+2, 0xc7); out8(COM+4, 3);
    serial = in8(COM+5) != 0xff;
    out8(0x3d4, 14); row = (unsigned)in8(0x3d5)<<8;
    out8(0x3d4, 15); row |= in8(0x3d5);
    col = row%80; row /= 80;
    if (row >= 25) { row = 0; col = 0; }
}
void kprintf(const char *fmt, ...) {
    ++capture;
    va_list ap; va_start(ap, fmt); print(fmt, ap); va_end(ap);
    --capture;
}
void clock_init(uint32_t flags) {
    if (!(flags & P9_BOOT_TSC)) return;
    uint8_t old = in8(0x61);
    out8(0x61, old & ~3u);
    out8(0x43, 0xb0); out8(0x42, 0xff); out8(0x42, 0xff);
    uint64_t start = ticks();
    out8(0x61, (old & ~2u)|1u);
    unsigned i;
    for (i = 0; i < 10000000u && !(in8(0x61)&0x20); ++i) { __asm__ volatile("pause"); }
    uint64_t end = ticks();
    out8(0x61, old);
    if (i == 10000000u || end <= start || end-start > UINT64_C(10000000000)) return;
    hz = (end-start)*1193182u/65535u;
    if (hz < 1000000u) { hz = 0; return; }
    origin = end;
}
uint64_t clock_ns(void) {
    if (!hz) return 0;
    uint64_t now=ticks(), delta=now>=origin?now-origin:0;
    if(delta<last) delta=last;
    last=delta;
    return (delta/hz)*UINT64_C(1000000000)+((delta%hz)*UINT64_C(10000000)/hz)*100;
}
void klog(const char *fmt, ...) {
    ++capture;
    va_list ap; va_start(ap, fmt); print(fmt, ap); va_end(ap);
    put('\n');
    --capture;
}

void console_boot_end(void) {
    // keep the boot log visible and use the normal palette for subsequent output
    boot_palette=0;term_init(&term,7);
    fb_boot_palette(0);
}
void console_write(const char *s,size_t n) {
    for(size_t i=0;i<n;++i) {
        unsigned char c=(unsigned char)s[i];
        put(term_console_byte(c));
    }
}

int console_cursor_application(void){return fb_active()?fb_cursor_application():(int)term.application;}
int console_keypad_application(void){return fb_active()?fb_keypad_application():(int)term.keypad;}
extern int keyboard_poll(void);
int console_trygetchar(void) {
    static int after_cr;
    int reply=fb_active()?fb_reply_get():term_reply_get(&term);if(reply>=0)return reply;
    if(serial && (in8(COM+5)&1)){
        int c=in8(COM);if(c==10 && after_cr){after_cr=0;return -1;}
        after_cr=c==13;return c==13?10:c;
    }
    return keyboard_poll();
}
int console_getchar(void) {
    for(;;){int c=console_trygetchar();if(c>=0)return c;__asm__ volatile("pause");}
}
