/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
 * Key bindings follow oksh emacs.c (OpenBSD pdksh): ESC [ A/B/C/D and
 * ESC O A/B/C/D, with Emacs control-key equivalents. This editor uses
 * the native Project9 termios interface and command parser.
 */
#include "sh.h"
#include "user.h"
#include "termios.h"
#include "ioctl.h"

#define HIST 64
#define CTRL(c) ((c) - '@')
static char history[HIST][SH_INPUT];
static unsigned first, count;
static char draft[SH_INPUT];

int
pksh_history_add(const char *s)
{
  if(!*s || (count && !strcmp(history[(first+count-1)%HIST], s)))
    return 0;
  if(count == HIST){
    first = (first+1)%HIST;
    count--;
  }
  strcpy(history[(first+count++)%HIST], s);
  return 1;
}

/* keep editing on one row and reserve space for the prompt and scroll indicators */
static void
paint(const char *s, int len, int pos, int *left, int cols, const char *prompt, int plen)
{
  int span = cols - plen - 3, n;
  if(pos < *left)
    *left = pos;
  if(pos >= *left + span)
    *left = pos - span + 1;
  n = len - *left;
  if(n > span)
    n = span;
  write(2, "\r\033[K", 4);
  write(2, prompt, plen);
  if(*left)
    write(2, "<", 1);
  if(n)
    write(2, s+*left, n);
  if(*left+n < len)
    write(2, ">", 1);
  write(2, "\r", 1);
  if(plen + !!*left + pos - *left > 0)
    printf(2, "\033[%dC", plen + !!*left + pos - *left);
}

/* consume unknown terminal escape sequences instead of inserting trailing bytes */
static int
key(int c, int *esc, int *param)
{
  if(!*esc){
    if(c != 27)
      return c;
    *esc = 1;
    return -1;
  }
  if(*esc == 1){
    *esc = c == '[' || c == 'O' ? 2 : 0;
    *param = 0;
    return -1;
  }
  if(c >= '0' && c <= '9'){
    if(*param >= 0 && *param < 1000)
      *param = *param * 10 + c - '0';
    else
      *param = -1;
    return -1;
  }
  if(c < '@' || c > '~'){
    *param = -1;
    return -1;
  }
  *esc = 0;
  if(*param == 0){
    switch(c){
    case 'A': return CTRL('P');
    case 'B': return CTRL('N');
    case 'C': return CTRL('F');
    case 'D': return CTRL('B');
    case 'H': return CTRL('A');
    case 'F': return CTRL('E');
    }
  }
  if(c == '~'){
    switch(*param){
    case 1: case 7: return CTRL('A');
    case 4: case 8: return CTRL('E');
    case 3: return 256; // delete is not the eof key
    }
  }
  return -1;
}

int
pksh_readline(char *s, int cap, int more)
{
  struct termios old, raw;
  struct winsize ws;
  int len = 0, pos = 0, left = 0, cols = 80, nav = count;
  int esc = 0, param = 0, result = 0, n = 0, overflow = 0, c;
  unsigned char byte;
  char prompt[128];
  int plen, limit;

  if(cap < 1)
    return -2;
  if(tcgetattr(0, &old) < 0)
    return -1;
  raw = old;
  raw.c_lflag &= ~(ICANON | ECHO | IEXTEN);
  raw.c_iflag &= ~IXON;
  raw.c_cc[VMIN] = 1;
  raw.c_cc[VTIME] = 0;
  if(tcsetattr(0, TCSANOW, &raw) < 0)
    return -1;
  if(ioctl(0, TIOCGWINSZ, &ws) == 0 && ws.ws_col >= 8)
    cols = ws.ws_col;
  s[0] = 0;
  limit = cols-5;
  if(limit >= (int)sizeof(prompt)) limit = sizeof(prompt)-1;
  plen = sh_prompt(prompt, limit+1, more);
  write(2, prompt, plen);

  while(!sh_interrupted && (n = read(0, &byte, 1)) == 1){
    if((c = key(byte, &esc, &param)) < 0)
      continue;
    if(c == '\r' || c == '\n'){
      if(overflow || len+1 >= cap){
        result = -2;
        break;
      }
      if(pksh_history_add(s))
        pksh_history_save(s);
      s[len++] = '\n';
      s[len] = 0;
      result = len;
      break;
    }
    if(c == CTRL('D') && !len && !overflow)
      break;
    switch(c){
    case CTRL('A'): pos = 0; break;
    case CTRL('E'): pos = len; break;
    case CTRL('B'): if(pos) pos--; break;
    case CTRL('F'): if(pos < len) pos++; break;
    case CTRL('H'): case 127:
      if(pos){
        memmove(s+pos-1, s+pos, len-pos+1);
        pos--;
        len--;
      }
      break;
    case CTRL('D'): case 256:
      if(pos < len){
        memmove(s+pos, s+pos+1, len-pos);
        len--;
      }
      break;
    case CTRL('U'):
      len = pos = overflow = 0;
      s[0] = 0;
      break;
    case CTRL('P'): case CTRL('N'):
      if(c == CTRL('P') && nav > 0){
        if(nav == (int)count)
          strcpy(draft, s);
        nav--;
      } else if(c == CTRL('N') && nav < (int)count){
        nav++;
      } else {
        break;
      }
      {
        const char *h = nav == (int)count ? draft : history[(first+nav)%HIST];
        int size = strlen(h);
        if(size > cap-2){
          overflow = 1;
          break;
        }
        len = pos = size;
        memmove(s, h, len+1);
        overflow = 0;
      }
      break;
    default:
      if(c >= 32 && c < 127){
        if(len >= cap-2){
          overflow = 1;
          break;
        }
        // common append operation does not need to redraw the line
        if(pos == len && pos-left < cols-plen-4 && !left){
          s[pos++] = c;
          s[++len] = 0;
          write(2, &byte, 1);
          continue;
        }
        memmove(s+pos+1, s+pos, len-pos+1);
        s[pos++] = c;
        len++;
      } else if(c == 0 || c >= 128){
        // reject rather than execute a silently altered command the
        // current graphical console displays printable ascii only
        overflow = 1;
      }
      break;
    }
    paint(s, len, pos, &left, cols, prompt, plen);
  }
  if(sh_interrupted || n < 0)
    result = -1;
  else if(n == 0 && len)
    result = -2; // incomplete input must not be executed on hangup
  write(2, "\r\n", 2);
  if(tcsetattr(0, TCSANOW, &old) < 0)
    return -1;
  return result;
}
