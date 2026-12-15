#include <sys/types.h>
#include <db.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int mkstemp(char *);

static void check(int ok, const char *where)
{
    if (!ok) {
        fprintf(stderr, "db-test: %s: %s\n", where, strerror(errno));
        exit(1);
    }
}

static void record(DB *db, recno_t n, const char *text)
{
    DBT key = { &n, sizeof(n) }, value;
    check(db->get(db, &key, &value, 0) == RET_SUCCESS, "record read");
    check(value.size == strlen(text) && !memcmp(value.data, text, value.size), "record contents");
}

int main(void)
{
    char path[] = "/tmp/p9db.XXXXXX";
    char backing[] = "/tmp/p9rec.XXXXXX";
    int fd = mkstemp(path);
    check(fd >= 0, "create input");
    check(write(fd, "alpha\nbeta\ngamma\n", 17) == 17, "write input");
    check(close(fd) == 0, "close input");
    fd = mkstemp(backing);
    check(fd >= 0 && close(fd) == 0, "create backing");
    RECNOINFO info = {0};
    info.flags = R_SNAPSHOT;
    info.bval = '\n';
    info.bfname = backing;
    DB *db = dbopen(path, O_RDONLY | O_NONBLOCK, 0600, DB_RECNO, &info);
    check(db != NULL, "open records");
    record(db, 1, "alpha");
    record(db, 2, "beta");
    record(db, 3, "gamma");
    int probe = open(path, O_RDONLY);
    check(probe >= 0 && close(probe) == 0, "probe free descriptor");
    DB *undo = dbopen(NULL, O_RDWR, 0600, DB_RECNO, NULL);
    check(undo != NULL, "open anonymous undo database");
    fd = open(path, O_RDONLY);
    check(fd == probe && close(fd) == 0, "undo database uses no file descriptor");
    for (recno_t i = 1; i <= 256; i++) {
        char data[1024];
        memset(data, 'a' + i % 26, sizeof(data));
        DBT uk = { &i, sizeof(i) }, uv = { data, sizeof(data) };
        check(undo->put(undo, &uk, &uv, 0) == RET_SUCCESS, "grow undo database");
    }
    for (recno_t i = 1; i <= 256; i++) {
        DBT uk = { &i, sizeof(i) }, uv;
        check(undo->get(undo, &uk, &uv, 0) == RET_SUCCESS, "read undo record");
        check(uv.size == 1024 && ((char *)uv.data)[0] == 'a' + i % 26 &&
            ((char *)uv.data)[1023] == 'a' + i % 26, "undo contents");
    }
    recno_t n = 2;
    DBT key = { &n, sizeof(n) }, value = { "inserted", 8 };
    check(db->put(db, &key, &value, R_IBEFORE) == RET_SUCCESS, "insert record");
    record(db, 2, "inserted");
    record(db, 3, "beta");
    n = 3; key.data = &n; key.size = sizeof(n);
    check(db->del(db, &key, 0) == RET_SUCCESS, "delete record");
    record(db, 3, "gamma");
    check(db->sync(db, R_RECNOSYNC) == RET_SUCCESS, "sync recovery data");
    check(db->close(db) == RET_SUCCESS, "close records");
    check(undo->close(undo) == RET_SUCCESS, "close anonymous undo database");
    db = dbopen(NULL, O_RDONLY, 0600, DB_RECNO, &info);
    check(db != NULL, "reopen recovery data");
    record(db, 1, "alpha");
    record(db, 2, "inserted");
    record(db, 3, "gamma");
    check(db->close(db) == RET_SUCCESS, "close recovery data");
    fd = open(path, O_RDONLY);
    char text[18] = {0};
    check(fd >= 0 && read(fd, text, 17) == 17 && close(fd) == 0, "read original");
    check(!strcmp(text, "alpha\nbeta\ngamma\n"), "original preserved");
#ifdef __project9__
    errno = 0;
    check(dbopen(path, O_RDWR | O_TRUNC, 0600, DB_RECNO, NULL) == NULL && errno == ENOSYS, "reject unsupported writeback");
#endif
    check(unlink(path) == 0 && unlink(backing) == 0, "remove files");
    db = dbopen(NULL, O_RDWR, 0600, DB_BTREE, NULL);
    check(db != NULL, "open btree");
    DBT k = { "key", 3 }, v = { "value", 5 }, out;
    check(db->put(db, &k, &v, 0) == RET_SUCCESS, "btree put");
    check(db->get(db, &k, &out, 0) == RET_SUCCESS && out.size == 5 && !memcmp(out.data, "value", 5), "btree get");
    check(db->close(db) == RET_SUCCESS, "btree close");
    puts("Berkeley DB record and btree tests passed");
    return 0;
}
