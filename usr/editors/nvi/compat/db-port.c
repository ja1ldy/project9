#include "db-port.h"
#include <sys/stat.h>
#include <errno.h>

extern int disksync(void);

int
p9_db_fsync(int fd)
{
    struct stat st;
    if (fstat(fd, &st) < 0)
        return -1;
    int result = disksync();
    if (result < 0) {
        errno = result == -1 ? EIO : -result;
        return -1;
    }
    return 0;
}
