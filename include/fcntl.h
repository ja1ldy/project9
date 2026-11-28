/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#define O_RDONLY  0x000
#define O_WRONLY  0x001
#define O_RDWR    0x002
#define O_CREATE  0x200
#define O_TRUNC   0x400
#define O_EXCL    0x800
#define O_APPEND  0x1000

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

#define O_NONBLOCK 0x2000
#define O_CLOEXEC 0x4000
#define O_NOFOLLOW 0x8000
#define F_GETFD 1
#define F_SETFD 2
#define FD_CLOEXEC 1
#define F_GETFL 3
#define F_SETFL 4
#define F_DUPFD 5
#define F_DUPFD_CLOEXEC 6
