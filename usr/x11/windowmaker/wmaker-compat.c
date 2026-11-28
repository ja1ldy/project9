#include "wmaker-compat.h"
#include <errno.h>
#include <string.h>
#include <sys/wait.h>
#include <fcntl.h>

static int wait_child(pid_t pid)
{
    int status;
    pid_t r;
    do { r = waitpid(pid, &status, 0); } while (r < 0 && errno == EINTR);
    return r < 0 ? -1 : status;
}

int p9_wm_system(const char *command)
{
    if (!command) return access("/bin/sh", X_OK) == 0;
    pid_t pid = fork();
    if (!pid) {
        execl("/bin/sh", "sh", "-c", command, (char *)0);
        _exit(127);
    }
    return pid < 0 ? -1 : wait_child(pid);
}

extern int disksync(void);
int p9_wm_fsync(int fd)
{
    struct stat st;
    if (fstat(fd, &st) < 0) return -1;
    int r = disksync();
    if (r < 0) { errno = r == -1 ? EIO : -r; return -1; }
    return 0;
}

double p9_wm_round(double x) { return x < 0 ? ceil(x - 0.5) : floor(x + 0.5); }
double p9_wm_rint(double x)
{
    double n = floor(x), f = x - n;
    if (f > 0.5 || (f == 0.5 && fmod(n, 2.0) != 0)) n += 1;
    return n;
}

char *p9_wm_basename(char *path)
{
    static char dot[] = ".";
    if (!path || !*path) return dot;
    char *end = path + strlen(path);
    while (end > path + 1 && end[-1] == '/') *--end = 0;
    char *p = strrchr(path, '/');
    return p && p[1] ? p + 1 : path;
}

int p9_wm_mkstemp(char *path)
{
    static unsigned serial;
    size_t len = strlen(path);
    if (len < 6 || strcmp(path + len - 6, "XXXXXX")) { errno = EINVAL; return -1; }
    char *suffix = path + len - 6;
    for (unsigned attempt = 0; attempt < 128; attempt++) {
        unsigned value;
        if (getentropy(&value, sizeof(value)) < 0)
            value = (unsigned)getpid() * 2654435761U + ++serial;
        snprintf(suffix, 7, "%06x", value & 0xffffff);
        int fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd >= 0) return fd;
        if (errno != EEXIST) break;
    }
    memcpy(suffix, "XXXXXX", 6);
    return -1;
}
