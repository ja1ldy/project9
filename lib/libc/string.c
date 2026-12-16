/* SPDX-License-Identifier: ISC */
#include <stddef.h>
#include <stdint.h>
void *memcpy(void *restrict d,const void *restrict s,size_t n){
#if defined(__x86_64__) && !__STDC_HOSTED__
    void *dst=d;size_t q=n/8;__asm__ volatile("cld; rep movsq":"+D"(dst),"+S"(s),"+c"(q)::"memory");q=n%8;__asm__ volatile("rep movsb":"+D"(dst),"+S"(s),"+c"(q)::"memory");
#else
    unsigned char *a=d;const unsigned char *b=s;for(size_t i=0;i<n;++i)a[i]=b[i];
#endif
    return d;
}
void *memmove(void *d,const void *s,size_t n){unsigned char *a=d;const unsigned char *b=s;if((uintptr_t)a>(uintptr_t)b && (uintptr_t)a-(uintptr_t)b<n){while(n){--n;a[n]=b[n];}}else if(a!=b){/* forward overlap is safe, unlike memcpy's restrict contract */
#if defined(__x86_64__) && !__STDC_HOSTED__
    size_t q=n/8;__asm__ volatile("cld; rep movsq":"+D"(a),"+S"(b),"+c"(q)::"memory");q=n%8;__asm__ volatile("rep movsb":"+D"(a),"+S"(b),"+c"(q)::"memory");
#else
    for(size_t i=0;i<n;++i)a[i]=b[i];
#endif
    }return d;}
void *memset(void *d,int c,size_t n){
#if defined(__x86_64__) && !__STDC_HOSTED__
    void *dst=d;uint64_t v=(unsigned char)c*UINT64_C(0x0101010101010101);size_t q=n/8;__asm__ volatile("cld; rep stosq":"+D"(dst),"+c"(q):"a"(v):"memory");q=n%8;__asm__ volatile("rep stosb":"+D"(dst),"+c"(q):"a"(v):"memory");
#else
    unsigned char *a=d;for(size_t i=0;i<n;++i)a[i]=(unsigned char)c;
#endif
    return d;}
int memcmp(const void *a,const void *b,size_t n){const unsigned char *x=a,*y=b;for(size_t i=0;i<n;++i)if(x[i]!=y[i])return (int)x[i]-y[i];return 0;}
size_t strlen(const char *s){size_t n=0;while(s[n])++n;return n;}
int strcmp(const char *a,const char *b){while(*a && *a==*b){++a;++b;}return (unsigned char)*a-(unsigned char)*b;}
int strncmp(const char *a,const char *b,size_t n){while(n){if(*a!=*b)return (unsigned char)*a-(unsigned char)*b;if(!*a)return 0;++a;++b;--n;}return 0;}
char *strcpy(char *restrict d,const char *restrict s){char *p=d;while((*p++=*s++)){}return d;}
char *strchr(const char *s,int c){while(*s!=(char)c){if(!*s)return 0;++s;}return (char *)s;}
size_t strnlen(const char *s,size_t n){size_t i=0;while(i<n&&s[i])++i;return i;}
char *strrchr(const char *s,int c){const char *p=0;do{if(*s==(char)c)p=s;}while(*s++);return (char *)p;}
char *strncpy(char *restrict d,const char *restrict s,size_t n){size_t i=0;while(i<n&&s[i]){d[i]=s[i];++i;}while(i<n)d[i++]=0;return d;}
char *strcat(char *restrict d,const char *restrict s){strcpy(d+strlen(d),s);return d;}
void *memchr(const void *v,int c,size_t n){const unsigned char *p=v;while(n--){if(*p==(unsigned char)c)return (void *)p;++p;}return 0;}
char *strstr(const char *s,const char *t){if(!*t)return (char *)s;size_t n=strlen(t);for(;*s;++s)if(!strncmp(s,t,n))return (char *)s;return 0;}
size_t strspn(const char *s,const char *a){size_t n=0;while(s[n]&&strchr(a,s[n]))++n;return n;}
size_t strcspn(const char *s,const char *a){size_t n=0;while(s[n]&&!strchr(a,s[n]))++n;return n;}
char *strpbrk(const char *s,const char *a){s+=strcspn(s,a);return *s?(char *)s:0;}
size_t strlcpy(char *d,const char *s,size_t n){size_t len=strlen(s);if(n){size_t k=len<n-1?len:n-1;memcpy(d,s,k);d[k]=0;}return len;}
size_t strlcat(char *d,const char *s,size_t n){size_t len=strnlen(d,n);return len==n?n+strlen(s):len+strlcpy(d+len,s,n-len);}
char *strncat(char *restrict d,const char *restrict s,size_t n){size_t z=strlen(d),k=strnlen(s,n);memcpy(d+z,s,k);d[z+k]=0;return d;}
static unsigned fold(unsigned c){return c>='A'&&c<='Z'?c+32:c;}
int strcasecmp(const char *a,const char *b){while(*a&&fold((unsigned char)*a)==fold((unsigned char)*b)){++a;++b;}return (int)fold((unsigned char)*a)-(int)fold((unsigned char)*b);}
int strncasecmp(const char *a,const char *b,size_t n){while(n){unsigned x=fold((unsigned char)*a),y=fold((unsigned char)*b);if(x!=y)return (int)x-(int)y;if(!x)return 0;--n;++a;++b;}return 0;}

char *strtok_r(char *restrict s,const char *restrict sep,char **restrict save){if(!s)s=*save;if(!s)return 0;s+=strspn(s,sep);if(!*s){*save=s;return 0;}char *end=s+strcspn(s,sep);if(*end)*end++=0;*save=end;return s;}

char *strtok(char *restrict s,const char *restrict sep){static char *save;return strtok_r(s,sep,&save);}
char *strsep(char **s,const char *sep){if(!*s)return 0;char *start=*s,*end=start+strcspn(start,sep);if(*end){*end=0;*s=end+1;}else *s=0;return start;}
