/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_HTTPS_CLIENT_H
#define P9_HTTPS_CLIENT_H
#include <stddef.h>
int httpsopen(const char *,const char *,const char *,const char *);
int httpsopenpkg(const char *,const char *,const char *,const char *);
int httpsread(void *,size_t);
void httpsclose(void);
int httpserror(void);
#endif
