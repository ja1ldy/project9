#ifndef P9_DB_PORT_H
#define P9_DB_PORT_H
#include <sys/types.h>
#include <unistd.h>
#include <stdlib.h>
#ifdef __project9__
typedef char *caddr_t;
int mkstemp(char *);
int p9_db_fsync(int);
#define fsync p9_db_fsync
#endif
#endif
