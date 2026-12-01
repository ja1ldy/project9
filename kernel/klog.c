/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "klog.h"

static void
put(struct klog *log, int c)
{
  log->data[log->head] = c;
  log->head = (log->head + 1) % KLOG_SIZE;
  if(log->used < KLOG_SIZE)
    log->used++;
  else if(log->dropped != ~0U)
    log->dropped++;
}

void
klogput(struct klog *log, int c, int level, unsigned int ticks)
{
  char digits[10];
  unsigned int n = 0;

  if(!log->line){
    put(log, '[');
    do {
      digits[n++] = '0' + ticks % 10;
      ticks /= 10;
    } while(ticks);
    while(n) put(log, digits[--n]);
    put(log, ']'); put(log, ' ');
    put(log, '<'); put(log, '0' + level); put(log, '>'); put(log, ' ');
  }
  put(log, c == '\n' || c == '\t' || (c >= ' ' && c <= '~') ? c : '?');
  log->line = c != '\n';
}

unsigned int
klogspan(const struct klog *log, unsigned int off, const char **data)
{
  unsigned int start, n;

  if(off >= log->used) return 0;
  start = (log->head + KLOG_SIZE - log->used + off) % KLOG_SIZE;
  n = KLOG_SIZE - start;
  if(n > log->used - off) n = log->used - off;
  *data = log->data + start;
  return n;
}
