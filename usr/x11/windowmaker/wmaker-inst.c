#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <limits.h>
#include <WINGs/WUtil.h>

static int ensure_directory(const char *path)
{
    char name[PATH_MAX];
    struct stat st;
    if (!path || path[0] != '/' || strlcpy(name, path, sizeof(name)) >= sizeof(name)) {
        errno = EINVAL;
        return -1;
    }
    for (char *p = name + 1;; p++) {
        if (*p != '/' && *p != 0) continue;
        char c = *p;
        *p = 0;
        if (lstat(name, &st) < 0) {
            if (errno != ENOENT) return -1;
            if (mkdir(name, 0700) < 0 && lstat(name, &st) < 0) return -1;
            if (lstat(name, &st) < 0) return -1;
        }
        if (!S_ISDIR(st.st_mode)) { errno = ENOTDIR; return -1; }
        *p = c;
        if (!c) break;
    }
    return 0;
}

static int copy_default(const char *src, const char *dest)
{
    char buf[4096];
    struct stat st;
    if (lstat(dest, &st) == 0) return S_ISREG(st.st_mode) ? 0 : -1;
    if (errno != ENOENT) return -1;
    int in = open(src, O_RDONLY), out;
    if (in < 0) return -1;
    out = open(dest, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (out < 0) { close(in); return -1; }
    int ret = 0;
    ssize_t n;
    while ((n = read(in, buf, sizeof(buf))) > 0) {
        ssize_t pos = 0;
        while (pos < n) {
            ssize_t count = write(out, buf + pos, n - pos);
            if (count <= 0) { ret = -1; break; }
            pos += count;
        }
        if (ret < 0) break;
    }
    if (n < 0) ret = -1;
    if (close(out) < 0) ret = -1;
    close(in);
    if (ret < 0) unlink(dest);
    return ret;
}

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "--batch"))) {
        fprintf(stderr, "usage: wmaker.inst [--batch]\n");
        return 1;
    }
    const char *root = wusergnusteppath();
    const char *dirs[] = {"Defaults", "Library", "Library/Icons", "Library/WindowMaker",
        "Library/WindowMaker/Pixmaps", "Library/WindowMaker/Backgrounds", "Library/WindowMaker/CachedPixmaps",
        "Library/WindowMaker/Styles", "Library/WindowMaker/Themes", "Library/WindowMaker/IconSets",
        "Library/WindowMaker/UserMenus"};
    const char *files[] = {"WMState", "WMWindowAttributes", "WMRootMenu", "WMGLOBAL", "WindowMaker"};
    char path[PATH_MAX], src[PATH_MAX];
    if (!root || !*root || root[0] != '/') return 1;
    for (unsigned i = 0; i < sizeof(dirs)/sizeof(dirs[0]); i++) {
        if (snprintf(path, sizeof(path), "%s/%s", root, dirs[i]) >= (int)sizeof(path) || ensure_directory(path) < 0) {
            fprintf(stderr, "wmaker.inst: cannot create %s: %s\n", dirs[i], strerror(errno));
            return 1;
        }
    }
    for (unsigned i = 0; i < sizeof(files)/sizeof(files[0]); i++) {
        if (snprintf(path, sizeof(path), "%s/Defaults/%s", root, files[i]) >= (int)sizeof(path)) return 1;
        snprintf(src, sizeof(src), "/usr/local/etc/WindowMaker/%s", files[i]);
        if (copy_default(src, path) < 0) { fprintf(stderr, "wmaker.inst: cannot install %s: %s\n", files[i], strerror(errno)); return 1; }
    }
    return 0;
}
