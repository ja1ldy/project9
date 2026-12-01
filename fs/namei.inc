/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

static char*
skipelem(char *path, char *name)
{
  char *s;
  int len;

  while(*path == '/')
    path++;
  if(*path == 0)
    return 0;
  s = path;
  while(*path != '/' && *path != 0)
    path++;
  len = path - s;
  if(len > P9_NAME_MAX)
    len = P9_NAME_MAX + 1;
  memmove(name, s, len);
  name[len] = 0;
  while(*path == '/')
    path++;
  return path;
}

// look up and return the inode for a path name
// If parent != 0, return the inode for the parent and copy the final
// path element into name which must have room for p9 name bufsize bytes
// Must be called inside a transaction since it calls iput().
static struct inode*
namex(char *path, int parent, int follow, char *name, int real)
{
  struct inode *ip, *next;
  char *storage = 0, *expanded;
  uint hops = 0, used, rest, length;
  int require_dir;

  for(length = 0; length < P9_PATH_MAX && path[length]; length++)
    ;
  if(!length || length == P9_PATH_MAX)
    return 0;
  require_dir = path[length-1] == '/';
  ip = *path == '/' ? iget(ROOTDEV, ROOTINO) : idup(myproc()->cwd);
  if(!ip)
    return 0;
  while((path = skipelem(path, name)) != 0){
    ilock(ip);
    if(ip->type != T_DIR || !inodeaccessid(ip, M_EXEC, real) ||
       strlen(name) > P9_NAME_MAX
#ifdef P9_LEGACY_ROOT
       || (ip->dev != EXT2DEV && strlen(name) > P9_DIRSIZ)
#endif
       ){
      iunlockput(ip);
      ip = 0;
      goto done;
    }
    if(parent && !*path){
      iunlock(ip);
      goto done;
    }
    next = dirlookup(ip, name, 0);
    iunlock(ip);
    if(!next)
      goto bad;

    if(next == ip){
      iput(ip);
      ip = next;
      continue;
    }
    ilock(next);
    if(!next->type){
      iunlockput(next);
      goto bad;
    }
    if(!(next->flags & I_SYMLINK) || (!follow && !*path)){
      iunlock(next);
      iput(ip);
      ip = next;
      continue;
    }

    // alternate two buffers so the remaining path stays readable
    if(!storage)
      storage = kalloc();
    if(!storage || hops >= 16 || !next->size || next->size >= P9_PATH_MAX){
      iunlockput(next);
      goto bad;
    }
    expanded = storage + (hops++ % 2) * P9_PATH_MAX;
    used = next->size;
    rest = strlen(path);
    if(used + !!rest + rest >= P9_PATH_MAX ||
       readi(next, expanded, 0, used) != used){
      iunlockput(next);
      goto bad;
    }
    /* reject embedded terminators in on-disk link targets */
    for(uint i = 0; i < used; i++){
      if(!expanded[i]){
        iunlockput(next);
        goto bad;
      }
    }
    iunlockput(next);
    if(!rest && expanded[used-1] == '/')
      require_dir = 1;
    if(rest){
      expanded[used++] = '/';
      memmove(expanded+used, path, rest);
    }
    expanded[used+rest] = 0;
    path = expanded;
    if(*path == '/'){
      iput(ip);
      ip = iget(ROOTDEV, ROOTINO);
      if(!ip)
        goto done;
    }
  }
  if(!parent){
    if(require_dir){
      ilock(ip);
      if(ip->type != T_DIR){
        iunlockput(ip);
        ip = 0;
        goto done;
      }
      iunlock(ip);
    }
    goto done;
  }
bad:
  iput(ip);
  ip = 0;
done:
  if(storage)
    kfree(storage);
  return ip;
}

struct inode*
namei(char *path)
{
  char name[P9_NAME_BUFSIZE];
  return namex(path, 0, 1, name, 0);
}

struct inode*
nameireal(char *path)
{
  char name[P9_NAME_BUFSIZE];
  return namex(path, 0, 1, name, 1);
}

struct inode*
nameinofollow(char *path)
{
  char name[P9_NAME_BUFSIZE];
  return namex(path, 0, 0, name, 0);
}

struct inode*
nameiparent(char *path, char *name)
{
  return namex(path, 1, 1, name, 0);
}

