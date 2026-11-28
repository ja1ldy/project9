#define FC_NO_MT 1
#define FC_ARCHITECTURE "x86"
#define FC_DEFAULT_FONTS "/usr/share/fonts"
#define FC_CACHEDIR "/var/cache/fontconfig"
#define FONTCONFIG_PATH "/etc/fonts"
#define CONFIGDIR "/etc/fonts/conf.d"
#define FC_TEMPLATEDIR "/usr/share/fontconfig/conf.avail"
#define FC_GPERF_SIZE_T size_t
#define ALIGNOF_DOUBLE 4
#define ALIGNOF_VOID_P 4
#define SIZEOF_VOID_P 4
#define SIZEOF_INT 4
#define SIZEOF_LONG 4
#define SIZEOF_SHORT 2
#define SIZEOF_CHAR 1
#define HAVE_DIRENT_H 1
#define HAVE_FCNTL_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_STRINGS_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_LSTAT 1
#define HAVE_LINK 1
#define HAVE_READLINK 1
#define HAVE_RAND 1
#define HAVE_STRERROR 1
#define HAVE_GETPAGESIZE 1
#define HAVE_EXPAT_H 1
#define HAVE_XML_SETDOCTYPEDECLHANDLER 1
#define HAVE_FT_DONE_MM_VAR 1
#define HAVE_FT_GET_X11_FONT_FORMAT 1
#define PACKAGE "fontconfig"
#define PACKAGE_VERSION "2.15.0"
#define FLEXIBLE_ARRAY_MEMBER
#define P9_FC_MEMORY_CACHE 1
#include <sys/time.h>
#ifndef timercmp
#define timercmp(a,b,op) (((a)->tv_sec == (b)->tv_sec) ? ((a)->tv_usec op (b)->tv_usec) : ((a)->tv_sec op (b)->tv_sec))
#endif
#ifndef S_ISFIFO
#define S_ISFIFO(m) (((m) & 0170000) == 0010000)
#endif
#ifndef ENOTSUP
#define ENOTSUP ENOSYS
#endif
