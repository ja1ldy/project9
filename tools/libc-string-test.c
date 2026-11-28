/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
extern size_t p9_strlcat(char *,const char *,size_t);
extern size_t p9_strnlen(const char *,size_t);
extern char *p9_strndup(const char *,size_t),*p9_strsep(char **,const char *);
extern int p9_strcasecmp(const char *,const char *),p9_strncasecmp(const char *,const char *,size_t);
int main(void){
 char a[5]="ab",b[4]={'a','b','c','d'},c[]="a,,b,",*p=c,*s;
 assert(p9_strlcat(a,"cdef",sizeof a)==6&&!strcmp(a,"abcd"));
 assert(p9_strlcat(b,"xy",sizeof b)==6&&!memcmp(b,"abcd",4));
 assert(p9_strnlen(b,4)==4&&p9_strnlen("ab",4)==2&&p9_strnlen("",0)==0);
 s=p9_strndup(b,3);assert(s&&!strcmp(s,"abc"));free(s);
 assert(!strcmp(p9_strsep(&p,","),"a")&&!strcmp(p9_strsep(&p,","),"")&&!strcmp(p9_strsep(&p,","),"b")&&!strcmp(p9_strsep(&p,","),"")&&p9_strsep(&p,",")==NULL);
 assert(p9_strcasecmp("TeST","test")==0&&p9_strcasecmp("ABC","abd")<0);
 assert(p9_strncasecmp("ABcX","abcY",3)==0&&p9_strncasecmp("A","Ab",2)<0);
 return 0;
}
