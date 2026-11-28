#ifndef P9_CHMOD_MODE_H
#define P9_CHMOD_MODE_H

#include "mode.h"

static int
symbolicmode(const char *s, unsigned int mode, unsigned int mask,
             int directory, unsigned int *out)
{
  if(!*s)
    return -1;
  do {
    unsigned int who = 0, special = 0;
    int omitted;
    while(*s == 'u' || *s == 'g' || *s == 'o' || *s == 'a'){
      switch(*s++){
      case 'u': who |= 0700; break;
      case 'g': who |= 0070; special |= M_SETGID; break;
      case 'o': who |= 0007; special |= M_STICKY; break;
      case 'a': who |= 0777; special |= M_SETGID | M_STICKY; break;
      }
    }
    omitted = !who;
    if(omitted){
      who = 0777;
      special = M_SETGID | M_STICKY;
    }
    do {
      unsigned int bits = 0, affected = who, perm = 0;
      char op = *s++;
      if(op != '+' && op != '-' && op != '=')
        return -1;
      if(*s == 'u' || *s == 'g' || *s == 'o'){
        int shift = *s == 'u' ? 6 : *s == 'g' ? 3 : 0;
        perm = (mode >> shift) & 7;
        s++;
      } else {
        while(*s && *s != ',' && *s != '+' && *s != '-' && *s != '='){
          switch(*s++){
          case 'r': perm |= 4; break;
          case 'w': perm |= 2; break;
          case 'x': perm |= 1; break;
          case 'X': if(directory || (mode & 0111)) perm |= 1; break;
          case 's':
            if(who & 0700)
              return -1;
            if(who & 0070) bits |= M_SETGID;
            break;
          case 't': if(who & 0007) bits |= M_STICKY; break;
          default: return -1;
          }
        }
      }
      if(omitted)
        affected &= ~mask;
      bits |= ((perm << 6) | (perm << 3) | perm) & affected;
      if(op == '+') mode |= bits;
      else if(op == '-') mode &= ~bits;
      else mode = (mode & ~(who | special)) | bits;
    } while(*s == '+' || *s == '-' || *s == '=');
    if(!*s){
      *out = mode;
      return 0;
    }
    if(*s++ != ',' || !*s)
      return -1;
  } while(*s);
  return -1;
}
#endif
