/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include "term.h"
#include "kmsg.h"
static struct kmsg_ring messages;
static unsigned capture;
size_t console_messages(char *out,size_t cap) {return kmsg_copy(&messages,out,cap);}
#include <stdarg.h>
#define COM 0x3f8
static volatile uint16_t *const vga = (volatile uint16_t *)0xb8000;
static unsigned row, col;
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
static void put(char c) {
    static int previous_cr;
    if(capture)kmsg_append(&messages,c);
    if (c == '\n' && !previous_cr) serial_char('\r');
    serial_char(c);
    previous_cr=c=='\r';
    if(fb_active()) {fb_put(c);return;}
    int esc=term_byte(&term,(unsigned char)c);
    if(esc) {
        if(esc==1)return;
        term_move(&term,c,&row,&col,25,80);
        if(c=='J' || c=='K')for(unsigned y=0;y<25;++y)for(unsigned x=0;x<80;++x)if(term_erase(&term,c,y,x,row,col))vga[y*80+x]=0x0720;
        goto cursor;
    }
    if (c == '\b') { if (col) --col; else if (row) { --row; col=79; } }
    else if (c == '\r') col = 0;
    else if (c == '\n') { col = 0; ++row; }
    else { vga[row*80+col] = 0x0700 | (uint8_t)c; if (++col == 80) { col = 0; ++row; } }
    if (row == 25) {
        for (unsigned i = 0; i < 24*80; ++i) vga[i] = vga[i+80];
        for (unsigned i = 24*80; i < 25*80; ++i) vga[i] = 0x0720;
        row = 24;
    }
 cursor:;
    unsigned pos = row*80+col;
    out8(0x3d4, 14); out8(0x3d5, (uint8_t)(pos>>8));
    out8(0x3d4, 15); out8(0x3d5, (uint8_t)pos);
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
    if (hz) {
        uint64_t now = ticks();
        uint64_t delta = now >= origin ? now-origin : 0;
        if (delta < last) delta = last;
        last = delta;
        str("[ " ); num(delta/hz, 10, 0); put('.');
        num((delta%hz)*10000000u/hz, 10, 7); str("] ");
    } else str("[    early] ");
    va_list ap; va_start(ap, fmt); print(fmt, ap); va_end(ap);
    put('\n');
    --capture;
}

void console_write(const char *s,size_t n) {
    for(size_t i=0;i<n;++i) {
        unsigned char c=(unsigned char)s[i];
        put(term_console_byte(c));
    }
}

extern int keyboard_poll(void);
int console_trygetchar(void) {
    static int after_cr;
    if(serial && (in8(COM+5)&1)){
        int c=in8(COM);if(c==10 && after_cr){after_cr=0;return -1;}
        after_cr=c==13;return c==13?10:c;
    }
    return keyboard_poll();
}
int console_getchar(void) {
    for(;;){int c=console_trygetchar();if(c>=0)return c;__asm__ volatile("pause");}
}
