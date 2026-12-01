/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_TEXTOUT_H
#define PROJECT9_TEXTOUT_H

struct text_output {
  int count;
  char buf[512];
};

static inline int
textwrite(const char *buf, int count)
{
  while(count){
    int n = write(1, buf, count > 4096 ? 4096 : count);
    if(n <= 0) return -1;
    count -= n;
    buf += n;
  }
  return 0;
}

static inline int
textflush(struct text_output *out)
{
  if(textwrite(out->buf, out->count) < 0) return -1;
  out->count = 0;
  return 0;
}

static inline int
textput(struct text_output *out, char c)
{
  out->buf[out->count++] = c;
  return out->count == sizeof(out->buf) ? textflush(out) : 0;
}

#endif
