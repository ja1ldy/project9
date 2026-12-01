/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_DOAS_COMMAND_H
#define P9_DOAS_COMMAND_H

static inline const char *
doas_alias(const char *path)
{
  return !strcmp(path, "/bin/poweroff") ? "/bin/halt" : path;
}

static inline int
doas_resolve(const char *name, char *out, unsigned int size,
             int (*probe)(const char *))
{
  static const char *dirs[] = {"/bin/", "/usr/bin/", "/usr/X11/bin/"};
  unsigned int n = strlen(name);
  const char *path;
  if(!n) return -1;
  if(name[0] == '/'){
    path = doas_alias(name);
    if(strlen(path) >= size) return -1;
    strcpy(out, path);
    return 0;
  }
  if(name[0] == '-' || strchr(name, '/')) return -1;
  for(unsigned int i = 0; i < sizeof(dirs)/sizeof(dirs[0]); i++){
    unsigned int d = strlen(dirs[i]);
    if(d >= size || n >= size-d) continue;
    strcpy(out, dirs[i]);
    strcpy(out+d, name);
    path = doas_alias(out);
    if(path != out) strcpy(out, path);
    if(probe(out)) return 0;
  }
  return -1;
}
#endif
