/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <errno.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
int
execlp(const char *file, const char *arg, ...)
{
  char *args[32];
  size_t i = 0;
  va_list ap;

  va_start(ap, arg);
  while(arg && i < sizeof(args) / sizeof(args[0]) - 1){
    args[i++] = (char *)arg;
    arg = va_arg(ap, const char *);
  }
  va_end(ap);

  if(arg){
    errno = EINVAL;
    return -1;
  }
  args[i] = NULL;
  return execvp(file, args);
}

int
tgetent(char *buffer, const char *name)
{
  if(buffer)
    *buffer = '\0';
  return strcmp(name, "xterm") == 0 || strcmp(name, "vt100") == 0;
}

char *
tgetstr(const char *name, char **area)
{
  static char erase[] = "\b";

  if(strcmp(name, "kb") != 0)
    return NULL;
  if(!area || !*area)
    return erase;
  char *value = *area;
  memcpy(value, erase, sizeof(erase));
  *area += sizeof(erase);
  return value;
}

/* C locale only; decimal conversion for X resource numbers. */
#include <ctype.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <wchar.h>
int strcoll(const char *a,const char *b){return strcmp(a,b);}
long labs(long n){return n<0?-n:n;}
size_t wcslen(const wchar_t *s){const wchar_t *p=s;while(*p)++p;return p-s;}
wchar_t *wcscpy(wchar_t *d,const wchar_t *s){wchar_t *r=d;while((*d++=*s++));return r;}
wchar_t *wcsncpy(wchar_t *d,const wchar_t *s,size_t n){size_t i=0;for(;i<n&&s[i];++i)d[i]=s[i];for(;i<n;++i)d[i]=0;return d;}
char *strtok(char *s,const char *delim){static char *save;return strtok_r(s,delim,&save);}
char *asctime(const struct tm *t){static char b[32];return strftime(b,sizeof b,"%a %b %e %H:%M:%S %Y\n",t)?b:NULL;}
double strtod(const char *s,char **end){const char *start=s;while(isspace((unsigned char)*s))++s;int neg=*s=='-';if(*s=='-'||*s=='+')++s;double n=0;int digits=0,frac=0,exp=0;while(isdigit((unsigned char)*s)){n=n*10+(*s++-'0');digits++;}if(*s=='.'){++s;while(isdigit((unsigned char)*s)){n=n*10+(*s++-'0');if(frac<10000)++frac;digits++;}}if(!digits){if(end)*end=(char *)start;return 0;}if(*s=='e'||*s=='E'){const char *p=s+1;int minus=*p=='-';if(*p=='-'||*p=='+')++p;if(isdigit((unsigned char)*p)){while(isdigit((unsigned char)*p)){if(exp<10000)exp=exp*10+*p-'0';++p;}s=p;if(minus)exp=-exp;}}exp-=frac;if(n!=0){if(exp>400)n=INFINITY;else if(exp< -400)n=0;else {while(exp>0){n*=10;--exp;}while(exp<0){n/=10;++exp;}}if(isinf(n)||n==0)errno=ERANGE;}if(end)*end=(char *)s;return neg?-n:n;}
double atof(const char *s){return strtod(s,NULL);}
