#ifndef P9_WMAKER_COMPAT_H
#define P9_WMAKER_COMPAT_H
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <math.h>
#include <signal.h>
#include <X11/Xlib.h>
#define S_ISUID 04000
#define S_ISGID 02000
#define S_ISVTX 01000
#define X_BYTE_ORDER 1234
FILE *popen(const char *, const char *);
int pclose(FILE *);
int p9_wm_system(const char *);
int p9_wm_fsync(int);
int p9_wm_mkstemp(char *);
#define mkstemp p9_wm_mkstemp
double p9_wm_round(double);
double p9_wm_rint(double);
#define system p9_wm_system
#define fsync p9_wm_fsync
#define round p9_wm_round
#define rint p9_wm_rint
#endif
