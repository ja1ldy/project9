/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "sh.h"
#include "user.h"
#include "stat.h"
#include "account.h"
#include "p9records.h"

extern int pwlookup(int, const char *, struct p9_pwrecord *);

struct variable {
  struct variable *next;
  char *name, *value;
  int exported;
};

static struct variable *vars;

static int
namechar(int c, int first)
{
  return c == '_' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (!first && c >= '0' && c <= '9');
}

static int
namelen(const char *s)
{
  int n = 0;

  while(namechar(s[n], n == 0))
    n++;
  return n;
}

int
assignment(const char *s)
{
  int n = namelen(s);
  return n && s[n] == '=' ? n : 0;
}

static struct variable **
varslot(const char *name)
{
  struct variable **slot;

  for(slot = &vars; *slot; slot = &(*slot)->next)
    if(!strcmp((*slot)->name, name))
      break;
  return slot;
}

static char *
copy(const char *s, int n)
{
  char *out = malloc(n + 1);

  if(out){
    memmove(out, s, n);
    out[n] = 0;
  }
  return out;
}

const char *
lookvar(const char *name)
{
  struct variable *v = *varslot(name);
  return v ? v->value : 0;
}

// a plain assignment keeps the export flag a variable already has
int
setvar(const char *name, const char *value, int exported)
{
  int n = namelen(name);
  struct variable **slot, *v;
  char *data;

  if(!n || name[n])
    return -1;
  if(!(data = copy(value, strlen(value))))
    return -1;
  slot = varslot(name);
  if(!(v = *slot)){
    v = malloc(sizeof(*v));
    if(!v || !(v->name = copy(name, n))){
      if(v)
        free(v);
      free(data);
      return -1;
    }
    v->next = 0;
    v->exported = 0;
    *slot = v;
  } else {
    free(v->value);
  }
  v->value = data;
  v->exported |= exported;
  return 0;
}

int
unsetvar(const char *name)
{
  int n = namelen(name);
  struct variable **slot, *v;

  if(!n || name[n])
    return -1;
  slot = varslot(name);
  if((v = *slot)){
    *slot = v->next;
    free(v->name);
    free(v->value);
    free(v);
  }
  return 0;
}

int
assignvar(const char *raw, int exported)
{
  char *name, *value;
  int n = assignment(raw), status;

  if(!n || !(name = copy(raw, n)))
    return -1;
  value = expand_word(raw + n + 1);
  status = value ? setvar(name, value, exported) : -1;
  if(value)
    free(value);
  free(name);
  return status;
}

void
showvars(int exported)
{
  struct variable *v;

  for(v = vars; v; v = v->next)
    if(!exported || v->exported)
      printf(1, "%s=%s\n", v->name, v->value);
}

static int
defaultvar(const char *name, const char *value)
{
  return lookvar(name) ? 0 : setvar(name, value, 1);
}

int
initvars(void)
{
  struct account_info info;
  char **p, *name, pwd[512];
  int n, ok;

  if(environ)
    for(p = environ; *p; p++){
      n = assignment(*p);
      if(!n)
        continue;
      if(!(name = copy(*p, n)))
        return -1;
      ok = setvar(name, *p + n + 1, 1);
      free(name);
      if(ok < 0)
        return -1;
    }
  if(accountinfo(getuid(), &info) < 0){
    strcpy(info.name, "user");
    strcpy(info.home, "/");
  }
  if(getcwd(pwd, sizeof(pwd)) < 0)
    strcpy(pwd, "/");
  if(defaultvar("HOME", info.home) < 0 || defaultvar("USER", info.name) < 0 ||
     defaultvar("LOGNAME", info.name) < 0 ||
     defaultvar("PATH", "/bin:/usr/bin:/usr/X11/bin:/usr/local/bin") < 0 || defaultvar("SHELL", "/bin/pksh") < 0 || defaultvar("TERM", "project9") < 0 ||
     setvar("IFS", " \t\n", 0) < 0 || setvar("PWD", pwd, 1) < 0)
    return -1;
  return 0;
}

void
freeenv(char **env, int n)
{
  int i;

  for(i = 0; i < n; i++)
    free(env[i]);
}

int
makeenv(char **env)
{
  struct variable *v;
  int n = 0, len;

  for(v = vars; v; v = v->next){
    if(!v->exported)
      continue;
    len = strlen(v->name);
    if(n == MAXENV || !(env[n] = malloc(len + strlen(v->value) + 2))){
      freeenv(env, n);
      return -1;
    }
    memmove(env[n], v->name, len);
    env[n][len] = '=';
    strcpy(env[n++] + len + 1, v->value);
  }
  env[n] = 0;
  return n;
}

struct expansion {
  char text[SH_WORD + 1];
  uchar split[SH_WORD], magic[SH_WORD];
  uchar anchor[SH_WORD+1];
  int used;
  const char *ifs;
};

static int
emit(struct expansion *e, char c, int flags)
{
  if(e->used == SH_WORD)
    return -1;
  e->magic[e->used] = flags != 0;
  e->split[e->used] = (flags & 1) && strchr(e->ifs, c) ?
    (c == ' ' || c == '\t' || c == '\n' ? 1 : 2) : 0;
  e->text[e->used++] = c;
  return 0;
}

static int
emitstr(struct expansion *e, const char *p, int split)
{
  for(; *p; p++)
    if(emit(e, *p, split) < 0)
      return -1;
  return 0;
}

static const char *
decimal(uint n, char text[16])
{
  char *p = text + 15;

  *p = 0;
  do {
    *--p = '0' + n % 10;
  } while((n /= 10) != 0);
  return p;
}

static int
dollar(struct expansion *e, const char **cursor, int split)
{
  const char *p = *cursor, *start, *value = 0;
  char number[16], *name;
  int n, i, result = 0;

  int braced = *p == '{' && (p[1] == '@' || p[1] == '*') && p[2] == '}';

  if(braced)
    p++;
  switch(*p){
  case '?': value = decimal(sh_status, number); p++; break;
  case '$': value = decimal(sh_pid ? sh_pid : getpid(), number); p++; break;
  case '!': if(sh_lastjob) value = decimal(sh_lastjob, number); p++; break;
  case '#': value = decimal(sh_poscount ? sh_poscount - 1 : 0, number); p++; break;
  case '*':
  case '@':
    {
      const char *ifs = lookvar("IFS");
      int separate = *p == '@';
      char join = ifs ? *ifs : ' ';
      for(i = 1; i < sh_poscount; i++){
        if(i > 1){
          if(separate){
            if(emit(e, ' ', 0) < 0)
              return -1;
            e->split[e->used-1] = 3;
          } else if(join && emit(e, join, split) < 0){
            return -1;
          }
        }
        if(!split)
          e->anchor[e->used] = 1;
        if(emitstr(e, sh_positionals[i], split) < 0)
          return -1;
      }
      p++;
    }
    break;
  case '(':
    {
      const char *end = sh_subend(p+1, 0);
      char *output;
      int rc;

      if(!end || !(output = malloc(SH_WORD+1)))
        return -1;
      rc = sh_capture(p+1, end-p-1, output, SH_WORD+1);
      if(rc >= 0){
        sh_substatus = rc;
        rc = emitstr(e, output, split);
      }
      free(output);
      if(rc < 0)
        return -1;
      p = end+1;
    }
    break;
  case '{':
    start = ++p;
    if(*p >= '0' && *p <= '9'){
      uint index = 0;
      while(*p >= '0' && *p <= '9'){
        if(index < MAXARG+1) index = index*10 + *p-'0';
        p++;
      }
      if(*p++ != '}') return -1;
      if(index < (uint)sh_poscount) value = sh_positionals[index];
      break;
    }
    if(strchr("?#$!", *p) && *p && p[1] == '}'){
      if(*p != '!' || sh_lastjob)
        value = decimal(*p == '?' ? sh_status : *p == '#' ? (sh_poscount ? sh_poscount-1 : 0) :
                        *p == '!' ? sh_lastjob : sh_pid ? sh_pid : getpid(), number);
      p += 2;
      break;
    }
    n = namelen(p);
    if(!n || p[n] != '}')
      return -1;
    p += n + 1;
    if(!(name = copy(start, n)))
      return -1;
    if((value = lookvar(name)))
      result = emitstr(e, value, split);
    free(name);
    value = 0;
    break;
  default:
    if(*p >= '0' && *p <= '9'){
      i = *p++ - '0';
      if(i < sh_poscount)
        value = sh_positionals[i];
    } else if((n = namelen(p)) != 0){
      if(!(name = copy(p, n)))
        return -1;
      if((value = lookvar(name)))
        result = emitstr(e, value, split);
      free(name);
      value = 0;
      p += n;
    } else {
      result = emit(e, '$', 0);
    }
  }
  *cursor = p + braced;
  return value ? emitstr(e, value, split) : result;
}

static struct expansion *
expand(const char *raw)
{
  struct expansion *e = malloc(sizeof(*e));
  const char *p = raw;
  int q = 0, c;

  if(!e)
    return 0;
  e->used = 0;
  e->ifs = lookvar("IFS");
  if(!e->ifs)
    e->ifs = " \t\n";
  memset(e->anchor, 0, sizeof(e->anchor));
  if(*p == '~'){
    const char *end = p+1, *home = 0;
    struct p9_pwrecord pw;
    char name[P9_PW_NAME];
    while(*end && *end != '/' && !strchr("\\'\"$", *end)) end++;
    if(!*end || *end == '/'){
      if(end == p+1) home = lookvar("HOME");
      else if(end-p-1 < sizeof(name)){
        memmove(name, p+1, end-p-1);
        name[end-p-1] = 0;
        if(pwlookup(-1, name, &pw) == 0) home = pw.home;
      }
      if(home){
        e->anchor[e->used] = 1;
        if(emitstr(e, home, 0) < 0) goto bad;
        p = end;
      }
    }
  }
  while((c = *p++) != 0){
    if(c == q){
      q = 0;
    } else if(!q && (c == '\'' || c == '"')){
      q = c;
      e->anchor[e->used] = 1;
    } else if(c == '\\' && q != '\'' &&
              (!q || (*p && strchr("\"\\$\n", *p)))){
      if(!*p)
        goto bad;
      if(*p != '\n' && emit(e, *p, 0) < 0)
        goto bad;
      p++;
    } else if(c == '$' && q != '\''){
      if(dollar(e, &p, q == 0) < 0)
        goto bad;
    } else if(emit(e, c, q ? 0 : 2) < 0){
      goto bad;
    }
  }
  if(q)
    goto bad;
  e->text[e->used] = 0;
  return e;

bad:
  free(e);
  return 0;
}

char *
expand_word(const char *raw)
{
  struct expansion *e = expand(raw);
  char *text;

  if(!e)
    return 0;
  text = copy(e->text, e->used);
  free(e);
  return text;
}

void
freeargs(char **words, int count)
{
  freeenv(words, count);
}

/* field states follow the IFS_WORD/IFS_WS/IFS_NWS/IFS_IWS transitions in
 * oksh 7.9 eval.c, with quote anchors and explicit positional boundaries
 */
int
expand_args(char *raw, char **words, int slots)
{
  enum { INITIAL, FIELD, WHITE, NONWHITE } state = INITIAL;
  struct expansion *e;
  int i, count = 0, start = 0, emitfield, kind, n, offset, len;

  if(!strcmp(raw, "\"$@\"") || !strcmp(raw, "\"${@}\"")){
    for(i = 1; i < sh_poscount; i++){
      if(count == slots || strlen(sh_positionals[i]) > SH_WORD ||
         !(words[count] = copy(sh_positionals[i], strlen(sh_positionals[i]))))
        goto error;
      count++;
    }
    return count;
  }
  if(!(e = expand(raw)))
    return -1;
  for(i = 0; i <= e->used; i++){
    if(e->anchor[i] && state != FIELD){
      start = i;
      state = FIELD;
    }
    kind = i == e->used ? 4 : e->split[i];
    if(kind == 0){
      if(state != FIELD)
        start = i;
      state = FIELD;
      continue;
    }
    emitfield = state == FIELD || (kind == 2 && state != WHITE);
    if(emitfield){
      offset = state == FIELD ? start : i;
      len = i-offset;
      n = sh_noglob ? 0 : sh_glob(e->text+offset, e->magic+offset, len, words+count, slots-count);
      if(n < 0)
        goto release;
      if(n){
        count += n;
      } else {
        if(count == slots || !(words[count] = copy(e->text+offset, len)))
          goto release;
        count++;
      }
    }
    if(kind == 2)
      state = NONWHITE;
    else if(kind == 3)
      state = INITIAL;
    else if(state == FIELD)
      state = WHITE;
  }
  free(e);
  return count;

release:
  free(e);
error:
  freeargs(words, count);
  return -1;
}
