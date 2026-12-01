/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_DOAS_POLICY_H
#define P9_DOAS_POLICY_H

#define DOAS_RULE_MAX 4095
#define DOAS_WORDS 40

static int
doas_compare(const char *a, const char *b)
{
  while(*a && *a == *b){ a++; b++; }
  return (unsigned char)*a - (unsigned char)*b;
}

static int
doas_tokenize(char *line, char **word, int capacity)
{
  int n = 0;
  char *p = line;
  while(*p){
    while(*p == ' ' || *p == '\t' || *p == '\r') p++;
    if(!*p || *p == '#') break;
    if(n == capacity) return -1;
    word[n++] = p;
    while(*p && *p != ' ' && *p != '\t' && *p != '\r'){
      if((unsigned char)*p < 33 || (unsigned char)*p > 126 ||
         *p == '\\' || *p == '\'' || *p == '"' || *p == '#') return -1;
      p++;
    }
    if(*p) *p++ = 0;
  }
  return n;
}

static int
doas_gid(const char *s, unsigned int *gid)
{
  unsigned int n = 0;
  if(!*s) return -1;
  while(*s){
    unsigned int d = (unsigned char)*s++ - '0';
    if(d > 9 || n > (65535U-d)/10) return -1;
    n = n*10+d;
  }
  *gid = n;
  return 0;
}

static int
doas_path(const char *s)
{
  if(*s++ != '/') return 0;
  while(*s){
    const char *start = s;
    while(*s && *s != '/') s++;
    if(s == start || (s-start == 1 && *start == '.') ||
       (s-start == 2 && start[0] == '.' && start[1] == '.')) return 0;
    if(!*s) return 1;
    s++;
  }
  return 0;
}

static int
doas_policy(char *text, const char *user, const char *path, char *const argv[],
            int (*ingroup)(void *, unsigned int), void *context)
{
  int allowed = 0;
  while(*text){
    char *line = text, *words[DOAS_WORDS];
    int n, i, match, permit;
    unsigned int gid;
    while(*text && *text != '\n') text++;
    if(*text) *text++ = 0;
    n = doas_tokenize(line, words, DOAS_WORDS);
    if(n < 0) return -1;
    if(!n) continue;
    if(n < 2) return -1;
    if(!doas_compare(words[0], "permit")) permit = 1;
    else if(!doas_compare(words[0], "deny")) permit = 0;
    else return -1;
    if(words[1][0] == ':'){
      if(doas_gid(words[1]+1, &gid) < 0) return -1;
      match = ingroup(context, gid);
    } else {
      const char *s = words[1];
      if(*s < 'a' || *s > 'z') return -1;
      for(; *s; s++)
        if(!(*s >= 'a' && *s <= 'z') && !(*s >= '0' && *s <= '9') && *s != '_' && *s != '-') return -1;
      match = !doas_compare(words[1], user);
    }
    i = 2;
    if(i < n && !doas_compare(words[i], "as")){
      if(i+1 >= n || doas_compare(words[i+1], "root")) return -1;
      i += 2;
    }
    if(i == n){
      if(match) allowed = permit;
      continue;
    }
    if(i+1 >= n || doas_compare(words[i], "cmd") || !doas_path(words[i+1])) return -1;
    const char *rulepath = words[i+1];
    if(!doas_compare(rulepath, "/bin/poweroff")) rulepath = "/bin/halt";
    match = match && !doas_compare(path, rulepath);
    i += 2;
    if(i < n){
      if(doas_compare(words[i++], "args")) return -1;
      int a = 1;
      for(; i < n; i++){
        if(!argv[a] || doas_compare(words[i], argv[a])) match = 0;
        if(argv[a]) a++;
      }
      if(argv[a]) match = 0;
    }
    if(match) allowed = permit;
  }
  return allowed;
}
#endif
