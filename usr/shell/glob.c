/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "sh.h"
#include "user.h"
#include "stat.h"
#include "fcntl.h"

extern int lstatx(const char *, struct statx *);

#define GLOB_DEPTH 32
#define GLOB_SCAN 32768

struct glob {
  const char *text;
  const uchar *magic;
  int len, slots, count, scanned;
  char **words;
  char path[SH_WORD+1];
};

/* return the closing bracket or zero for a literal opening bracket */
static int
bracket(const char *p, const uchar *m, int n)
{
  int i = 1;

  if(i < n && m[i] && (p[i] == '!' || p[i] == '^'))
    i++;
  if(i < n && p[i] == ']')
    i++;
  for(; i < n; i++)
    if(m[i] && p[i] == ']')
      return i;
  return 0;
}

static int
has_pattern(const char *p, const uchar *m, int n)
{
  int i;

  for(i = 0; i < n; i++)
    if(m[i] && (p[i] == '*' || p[i] == '?' ||
       (p[i] == '[' && bracket(p+i, m+i, n-i))))
      return 1;
  return 0;
}

static int
classmatch(const char *p, const uchar *m, int end, uchar c)
{
  int i = 1, invert = 0, match = 0;
  uchar first, last;

  if(m[i] && (p[i] == '!' || p[i] == '^')){
    invert = 1;
    i++;
  }
  while(i < end){
    first = last = p[i++];
    if(i+1 < end && m[i] && p[i] == '-'){
      last = p[i+1];
      i += 2;
    }
    if(c >= first && c <= last)
      match = 1;
  }
  return match != invert;
}

/* keep only the most recent star and retry at successive byte positions */
static int
match(const char *p, const uchar *m, int len, const char *name)
{
  int i = 0, star = -1, end, step;
  const char *s = name, *retry = name;

  while(*s){
    if(i < len && m[i] && p[i] == '*'){
      star = ++i;
      retry = s;
      continue;
    }
    step = 0;
    if(i < len){
      end = m[i] && p[i] == '[' ? bracket(p+i, m+i, len-i) : 0;
      if(end){
        if(classmatch(p+i, m+i, end, (uchar)*s))
          step = end+1;
      } else if((m[i] && p[i] == '?') || p[i] == *s){
        step = 1;
      }
    }
    if(step){
      i += step;
      s++;
    } else if(star >= 0){
      i = star;
      s = ++retry;
    } else {
      return 0;
    }
  }
  while(i < len && m[i] && p[i] == '*')
    i++;
  return i == len;
}

static int
append(struct glob *g, int used)
{
  char *word;

  if(g->count == g->slots || !(word = malloc(used+1)))
    return -1;
  memmove(word, g->path, used);
  word[used] = 0;
  g->words[g->count++] = word;
  return 0;
}

/* component traversal, dot handling, literal fallback and sorting follow
 * glob/globit in oksh 7.9 eval.c using native directory descriptors
 */
static int
walk(struct glob *g, int pos, int used, int depth)
{
  struct statx st;
  struct p9_direntx entry;
  int end, size, fd, n, result = 0;
  const char *dir;

  if(depth > GLOB_DEPTH || sh_interrupted)
    return -1;
  while(pos < g->len && g->text[pos] == '/'){
    if(used == SH_WORD)
      return -1;
    g->path[used++] = g->text[pos++];
  }
  g->path[used] = 0;
  if(pos == g->len){
    if(!used)
      return 0;
    if(g->path[used-1] == '/'){
      if(statx(g->path, &st) < 0 || st.st.type != T_DIR)
        return 0;
    } else if(lstatx(g->path, &st) < 0){
      return 0;
    }
    return append(g, used);
  }
  for(end = pos; end < g->len && g->text[end] != '/'; end++)
    ;
  if(!has_pattern(g->text+pos, g->magic+pos, end-pos)){
    if(end-pos > SH_WORD-used)
      return -1;
    memmove(g->path+used, g->text+pos, end-pos);
    return walk(g, end, used+end-pos, depth+1);
  }
  dir = used ? g->path : ".";
  if(statx(dir, &st) < 0 || st.st.type != T_DIR ||
     (fd = open(dir, O_RDONLY | O_CLOEXEC | O_NONBLOCK)) < 0)
    return 0;
  if(fstatx(fd, &st) < 0 || st.st.type != T_DIR){
    close(fd);
    return -1;
  }
  while((n = getdent(fd, &entry)) > 0){
    if(++g->scanned > GLOB_SCAN || sh_interrupted){
      result = -1;
      break;
    }
    if(!strcmp(entry.name, ".") || !strcmp(entry.name, "..") ||
       (entry.name[0] == '.' && g->text[pos] != '.') ||
       !match(g->text+pos, g->magic+pos, end-pos, entry.name))
      continue;
    size = strlen(entry.name);
    if(size > SH_WORD-used){
      result = -1;
      break;
    }
    memmove(g->path+used, entry.name, size);
    result = end == g->len ? append(g, used+size) : walk(g, end, used+size, depth+1);
    if(result < 0)
      break;
  }
  close(fd);
  return result < 0 || n < 0 ? -1 : 0;
}

int
sh_glob(const char *text, const uchar *magic, int len, char **words, int slots)
{
  struct glob *g;
  int i, j, count;
  char *word;

  if(!len || !has_pattern(text, magic, len))
    return 0;
  if(!(g = malloc(sizeof(*g))))
    return -1;
  g->text = text;
  g->magic = magic;
  g->len = len;
  g->slots = slots;
  g->words = words;
  g->count = g->scanned = 0;
  if(walk(g, 0, 0, 0) < 0){
    freeargs(words, g->count);
    free(g);
    return -1;
  }
  count = g->count;
  free(g);
  for(i = 1; i < count; i++){
    word = words[i];
    for(j = i; j && strcmp(words[j-1], word) > 0; j--)
      words[j] = words[j-1];
    words[j] = word;
  }
  return count;
}
