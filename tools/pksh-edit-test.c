/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "sh.h"
#include "user.h"
#include "termios.h"
#include "ioctl.h"
#include <stdarg.h>

volatile int sh_interrupted;
static const char *keys;
static int restore, calls, inject_interrupt, last_cursor;
static struct termios saved;

int read(int fd, void *dst, int n)
{
  if(fd != 0 || n != 1) return -1;
  if(!*keys){
    if(inject_interrupt){ sh_interrupted = 1; return -1; }
    return 0;
  }
  *(char*)dst = *keys++;
  return 1;
}
int write(int fd, const void *src, int n) { (void)fd; (void)src; return n; }
void printf(int fd, const char *fmt, ...) {
  va_list ap;
  (void)fd;
  if(!strcmp(fmt, "\033[%dC")){
    va_start(ap, fmt);
    last_cursor = va_arg(ap, int);
    va_end(ap);
  }
}
int getuid(void) { return 0; }
int sh_prompt(char *out, int cap, int more) {
  const char *s = more ? "> " : "my# ";
  int n = 0;
  while(*s && n < cap-1) out[n++] = *s++;
  out[n] = 0;
  return n;
}
void pksh_history_save(const char *s) { (void)s; }
int sh_complete(const char *s, int pos, char *out, int cap)
{
  if(pos == 7 && !strcmp(s, "echo fi") && cap > 9){
    strcpy(out, "le\\ name ");
    return 9;
  }
  return 0;
}
int ioctl(int fd, int request, void *out)
{
  if(fd != 0 || request != TIOCGWINSZ) return -1;
  *(struct winsize*)out = (struct winsize){24, 20, 0, 0};
  return 0;
}
int tcgetattr(int fd, struct termios *out)
{
  if(fd != 0) return -1;
  *out = saved;
  return 0;
}
int tcsetattr(int fd, int action, const struct termios *in)
{
  if(fd != 0 || action != TCSANOW) return -1;
  calls++;
  if(calls == 1)
    return in->c_lflag & (ICANON | ECHO) ? -1 : 0;
  if(in->c_lflag == saved.c_lflag && in->c_iflag == saved.c_iflag)
    restore++;
  return 0;
}
static int check(const char *input, const char *want, int cap, int expected)
{
  char out[SH_INPUT];
  keys = input;
  calls = restore = sh_interrupted = last_cursor = 0;
  saved.c_lflag = ICANON | ECHO | ISIG | IEXTEN;
  saved.c_iflag = ICRNL | IXON;
  int result = pksh_readline(out, cap, 0);
  if(result != expected || calls != 2 || restore != 1) return 0;
  return expected <= 0 || !strcmp(out, want);
}
int main(void)
{
  if(!check("echo hllo\033[D\033[D\033[De\n", "echo hello\n", SH_INPUT, 11)) return 1;
  if(!check("echo world\n", "echo world\n", SH_INPUT, 11)) return 2;
  if(!check("\033[A\033[A\033[B\n", "echo world\n", SH_INPUT, 11)) return 3;
  if(!check("draft\033OA\033OB\n", "draft\n", SH_INPUT, 6)) return 4;
  if(!check("abxc\033[D\033[D\033[C\177\n", "abc\n", SH_INPUT, 4)) return 5;
  if(!check("axbc\033[H\033[C\033[3~\033[F\n", "abc\n", SH_INPUT, 4)) return 6;
  if(!check("ab\033[5~c\n", "abc\n", SH_INPUT, 4)) return 7;
  if(!check("012345678901234567890123456789\033[D!\n", "01234567890123456789012345678!9\n", SH_INPUT, 32)) return 8;
  if(!check("abcd\n", "", 4, -2)) return 9;
  if(!check("\004", "", SH_INPUT, 0)) return 10;
  if(!check("partial", "", SH_INPUT, -2)) return 11;
  if(!check("ab\033[D\n", "ab\n", SH_INPUT, 3) || last_cursor != 5) return 13;
  if(!check("echo bad\033[H\013good\n", "good\n", SH_INPUT, 5)) return 14;
  if(!check("say \031\n", "say echo bad\n", SH_INPUT, 13)) return 15;
  if(!check("abc\031\n", "", 8, -2)) return 16;
  if(!check("abc\031\025ok\n", "ok\n", 8, 3)) return 17;
  if(!check("echo two words\033bX\n", "echo two Xwords\n", SH_INPUT, 16)) return 18;
  if(!check("echo one-two\001\033f\033fX\n", "echo oneX-two\n", SH_INPUT, 14)) return 19;
  if(!check("one two\027\031\n", "one two\n", SH_INPUT, 8)) return 20;
  if(!check("one two\001\033dX\031\n", "Xone two\n", SH_INPUT, 9)) return 21;
  if(!check("one two\033\177X\n", "one X\n", SH_INPUT, 6)) return 22;
  if(!check("ab\024\n", "ba\n", SH_INPUT, 3)) return 23;
  if(!check("abcd\001\006\006\024\n", "acbd\n", SH_INPUT, 5)) return 24;
  if(!check("echo previous-word   \n", "echo previous-word   \n", SH_INPUT, 22)) return 25;
  if(!check("say \033.\n", "say previous-word\n", SH_INPUT, 18)) return 26;
  if(!check("a\014b\n", "ab\n", SH_INPUT, 3)) return 27;
  if(!check("echo fi\t\n", "echo file\\ name \n", SH_INPUT, 17)) return 30;
  if(!check("prefix one\n", "prefix one\n", SH_INPUT, 11)) return 31;
  if(!check("prefix two\n", "prefix two\n", SH_INPUT, 11)) return 32;
  if(!check("prefix\022\022\n", "prefix one\n", SH_INPUT, 11)) return 33;
  for(int i = 0; i < 80; i++){
    char entry[4] = {'h', '0'+i/10, '0'+i%10, 0};
    if(!pksh_history_add(entry)) return 28;
  }
  if(!check("\033[A\n", "h79\n", SH_INPUT, 4)) return 29;
  if(!check("discard\007", "", SH_INPUT, -1) || !sh_interrupted) return 34;
  if(!check("ok\n", "ok\n", SH_INPUT, 3)) return 35;
  inject_interrupt = 1;
  if(!check("partial", "", SH_INPUT, -1)) return 12;
  return 0;
}
