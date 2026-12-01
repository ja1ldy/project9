/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_CALC_H
#define P9_CALC_H
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct calculator {
  double total;
  char entry[32];
  int op, fresh, error;
};

static void
calc_reset(struct calculator *c)
{
  memset(c, 0, sizeof(*c));
  strcpy(c->entry, "0");
  c->fresh = 1;
}

static void
calc_key(struct calculator *c, int k)
{
  size_t n;
  double value;
  if(k == 'C' || k == 'c'){
    calc_reset(c);
    return;
  }
  if(c->error) return;
  if((k >= '0' && k <= '9') || k == '.'){
    if(c->fresh){ strcpy(c->entry, "0"); c->fresh = 0; }
    n = strlen(c->entry);
    if(k == '.' && strchr(c->entry, '.')) return;
    if(k != '.' && !strcmp(c->entry, "0")){ c->entry[0] = k; return; }
    if(n < sizeof(c->entry)-1){ c->entry[n] = k; c->entry[n+1] = 0; }
    return;
  }
  if(k == '\b'){
    if(!c->fresh){
      n = strlen(c->entry);
      if(n > 1) c->entry[n-1] = 0;
      else strcpy(c->entry, "0");
      if(!strcmp(c->entry, "-")) strcpy(c->entry, "0");
    }
    return;
  }
  if(k == 's'){
    if(c->entry[0] == '-') memmove(c->entry, c->entry+1, strlen(c->entry));
    else if(strcmp(c->entry, "0") && strlen(c->entry) < sizeof(c->entry)-1){
      memmove(c->entry+1, c->entry, strlen(c->entry)+1); c->entry[0] = '-';
    }
    c->fresh = 0;
    return;
  }
  if(!strchr("+-*/=", k) || !k) return;
  value = strtod(c->entry, 0);
  if(!c->fresh || !c->op){
    switch(c->op){
    case '+': c->total += value; break;
    case '-': c->total -= value; break;
    case '*': c->total *= value; break;
    case '/': if(value == 0) goto error; c->total /= value; break;
    default: c->total = value; break;
    }
    if(!isfinite(c->total)) goto error;
    snprintf(c->entry, sizeof(c->entry), "%.12g", c->total);
  }
  c->op = k == '=' ? 0 : k;
  c->fresh = 1;
  return;
error:
  c->error = 1;
  strcpy(c->entry, "Error");
}
#endif
