/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include <stdarg.h>
#define COM 0x3f8
static volatile uint16_t *const vga = (volatile uint16_t *)0xb8000;
static unsigned row, col;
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
    if (c == '\n') serial_char('\r');
    serial_char(c);
    if(fb_active()) {fb_put(c);return;}
    if (c == '\b') { if (col) --col; else if (row) { --row; col=79; } }
    else if (c == '\r') col = 0;
    else if (c == '\n') { col = 0; ++row; }
    else { vga[row*80+col] = 0x0700 | (uint8_t)c; if (++col == 80) { col = 0; ++row; } }
    if (row == 25) {
        for (unsigned i = 0; i < 24*80; ++i) vga[i] = vga[i+80];
        for (unsigned i = 24*80; i < 25*80; ++i) vga[i] = 0x0720;
        row = 24;
    }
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
    va_list ap; va_start(ap, fmt); print(fmt, ap); va_end(ap);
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
}

void console_write(const char *s,size_t n) {
    for(size_t i=0;i<n;++i) {
        unsigned char c=(unsigned char)s[i];
        put(c==8 || c==10 || c==13 || (c>=32 && c<127)?(char)c: (c==9?' ':'?'));
    }
}

/* Poll serial and the legacy PC keyboard. No interrupt-driven TTY yet. */
static int keyboard_poll(void) {
    static const char normal[128] = {
        [1]=27,[2]='1',[3]='2',[4]='3',[5]='4',[6]='5',[7]='6',[8]='7',[9]='8',[10]='9',[11]='0',[12]='-',[13]='=',[14]=8,[15]=9,
        [16]='q',[17]='w',[18]='e',[19]='r',[20]='t',[21]='y',[22]='u',[23]='i',[24]='o',[25]='p',[26]='[',[27]=']',[28]=10,
        [30]='a',[31]='s',[32]='d',[33]='f',[34]='g',[35]='h',[36]='j',[37]='k',[38]='l',[39]=';',[40]=39,[41]='`',[43]=92,
        [44]='z',[45]='x',[46]='c',[47]='v',[48]='b',[49]='n',[50]='m',[51]=',',[52]='.',[53]='/',[57]=' '};
    static const char shifted[128] = {[2]='!',[3]='@',[4]='#',[5]='$',[6]='%',[7]='^',[8]='&',[9]='*',[10]='(',[11]=')',[12]='_',[13]='+',[26]='{',[27]='}',[39]=':',[40]=34,[41]='~',[43]='|',[51]='<',[52]='>',[53]='?'};
    static unsigned shift,ctrl,caps,extended;
    uint8_t st=in8(0x64);if(st==255 || !(st&1)) return -1;
    unsigned k=in8(0x60);if(st&0xe0) return -1; /* aux, parity, timeout */
    if(k==0xe0 || k==0xe1) {extended=k==0xe1?5:1;return -1;}
    if(extended) {--extended;return -1;}
    if(k==42 || k==54) {shift|=k==42?1:2;return -1;}
    if(k==170 || k==182) {shift&=~(k==170?1u:2u);return -1;}
    if(k==29 || k==157) {ctrl=k==29;return -1;}
    if(k==58) {caps^=1;return -1;}
    if(k&128) return -1;
    int c=normal[k];if(!c) return -1;
    if(c>='a' && c<='z') {if(ctrl) return c-'a'+1;if((shift!=0)^caps) c-='a'-'A';}
    else if(shift && shifted[k]) c=shifted[k];
    return c;
}
int console_getchar(void) {
    static int after_cr;
    for(;;) {
        if(serial && (in8(COM+5)&1)) {
            int c=in8(COM);if(c==10 && after_cr) {after_cr=0;continue;}
            after_cr=c==13;return c==13?10:c;
        }
        int c=keyboard_poll();if(c>=0) return c;
        __asm__ volatile("pause");
    }
}
