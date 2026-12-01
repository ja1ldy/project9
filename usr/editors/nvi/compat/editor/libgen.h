#ifdef __project9__
char *basename(char *);
char *dirname(char *);
#else
#include_next <libgen.h>
#endif
