/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "sh.h"
#include "user.h"
#include "stat.h"

struct matches {
  char first[SH_WORD+1];
  int common, count, multiple, directory;
};

static int
safechar(int c)
{
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || (c && strchr("_./-", c));
}

/* adapt longest common prefix completion from oksh 7.9 edit.c */
static void
candidate(struct matches *m, const char *s, int dir)
{
  int i;

  if(!m->count){
    strcpy(m->first, s);
    m->common = strlen(s);
    m->directory = dir;
    m->count = 1;
  } else if(strcmp(m->first, s)){
    m->multiple = 1;
    for(i = 0; i < m->common && s[i] == m->first[i]; i++)
      ;
    m->common = i;
  }
}

static int
scan(struct matches *m, const char *dir, int dlen, const char *prefix, int len, int command)
{
  char *path, *words[SH_ARGV];
  uchar *magic;
  struct statx st;
  int used = 0, i, n;
  const char *name;

  if(dlen + len + 2 > SH_WORD || !(path = malloc(SH_WORD+1)))
    return -1;
  if(!(magic = malloc(SH_WORD))){
    free(path);
    return -1;
  }
  if(dlen){
    memmove(path, dir, dlen);
    used = dlen;
    if(path[used-1] != '/')
      path[used++] = '/';
  }
  memmove(path+used, prefix, len);
  path[used+len] = '*';
  memset(magic, 0, used+len+1);
  magic[used+len] = 1;
  n = sh_glob(path, magic, used+len+1, words, SH_ARGV);
  free(path);
  free(magic);
  if(n < 0)
    return -1;
  for(i = 0; i < n; i++){
    name = words[i]+used;
    if(command){
      if(statx(words[i], &st) < 0 || st.st.type != T_FILE || !(st.mode & 0111))
        continue;
      candidate(m, name, 0);
    } else {
      candidate(m, name, statx(words[i], &st) == 0 && st.st.type == T_DIR);
    }
  }
  freeargs(words, n);
  return 0;
}

/* complete a plain token at end of line without interpreting shell syntax */
int
sh_complete(const char *line, int pos, char *out, int cap)
{
  struct matches *m;
  const char *prefix, *path, *end, *name;
  int start = 0, command = 1, quote = 0, complex = 0, i, len, n = 0, dirs = 0;

  if(pos <= 0 || line[pos] || pos > SH_WORD || cap <= 0)
    return 0;
  for(i = 0; i < pos; i++){
    if(line[i] == '\\' && quote != '\''){
      complex = 1;
      if(++i == pos)
        return 0;
      continue;
    }
    if(quote){
      if(line[i] == quote)
        quote = 0;
    } else if(line[i] == '\'' || line[i] == '"'){
      complex = 1;
      quote = line[i];
    } else if(line[i] == ' ' || line[i] == '\t'){
      if(start != i)
        command = 0;
      start = i+1;
      complex = 0;
    } else if(strchr(";&|()<>", line[i])){
      start = i+1;
      complex = 0;
      command = line[i] != '<' && line[i] != '>';
    } else if(!safechar(line[i])){
      complex = 1;
    }
  }
  if(quote || complex || start == pos)
    return 0;
  prefix = line+start;
  len = pos-start;
  if(!(m = malloc(sizeof(*m))))
    return -1;
  memset(m, 0, sizeof(*m));
  if(command && !strchr(prefix, '/')){
    for(i = 1; (name = sh_builtin_name(i)); i++){
      int j;
      for(j = 0; j < len && name[j] == prefix[j]; j++)
        ;
      if(j == len)
        candidate(m, name, 0);
    }
    path = lookvar("PATH");
    if(!path)
      path = "/bin:/usr/bin:/usr/X11/bin:/usr/local/bin";
    do {
      for(end = path; *end && *end != ':'; end++)
        ;
      if(++dirs > 32 || scan(m, path, end-path, prefix, len, 1) < 0)
        goto bad;
      path = *end ? end+1 : end;
    } while(*end);
  } else if(scan(m, 0, 0, prefix, len, 0) < 0){
    goto bad;
  }
  if(!m->count)
    goto done;
  for(i = len; i < m->common; i++){
    int c = (uchar)m->first[i];
    if(c < 32 || c >= 127)
      goto bad;
    if(!safechar(c)){
      if(n == cap-1)
        goto bad;
      out[n++] = '\\';
    }
    if(n == cap-1)
      goto bad;
    out[n++] = c;
  }
  if(!m->multiple){
    if(n == cap-1)
      goto bad;
    out[n++] = m->directory ? '/' : ' ';
  }
done:
  out[n] = 0;
  free(m);
  return n;
bad:
  free(m);
  return -1;
}
