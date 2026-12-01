/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_PLEDGE_H
#define P9_PLEDGE_H
#define PROM_STDIO (1U << 0)
#define PROM_RPATH (1U << 1)
#define PROM_WPATH (1U << 2)
#define PROM_CPATH (1U << 3)
#define PROM_PROC  (1U << 4)
#define PROM_EXEC  (1U << 5)
#define PROM_ID    (1U << 6)
#define PROM_TTY   (1U << 7)
#define PROM_INET  (1U << 8)
#define PROM_UNIX  (1U << 9)
#define PROM_ALL   ((1U << 10) - 1)
#define PLEDGE_MAX 128
#endif
