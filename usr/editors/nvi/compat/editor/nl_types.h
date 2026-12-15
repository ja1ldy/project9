#include <errno.h>
typedef int nl_catd;
#define NL_CAT_LOCALE 1
static inline nl_catd catopen(const char *p,int f) { (void)p; (void)f; errno=ENOENT; return -1; }
static inline char *catgets(nl_catd d,int s,int n,const char *p) { (void)d; (void)s; (void)n; return (char *)p; }
static inline int catclose(nl_catd d) { (void)d; errno=EBADF; return -1; }
