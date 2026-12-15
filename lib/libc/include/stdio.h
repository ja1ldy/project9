/* SPDX-License-Identifier: ISC */
#ifndef P9_STDIO_H
#define P9_STDIO_H
#define BUFSIZ 512
int sscanf(const char *,const char *,...);
void perror(const char *);
#include <stddef.h>
#include <stdarg.h>
int vsscanf(const char *,const char *,va_list);
#define EOF (-1)
#include <p9libc.h>
typedef struct p9_file FILE;
extern FILE *stdin,*stdout,*stderr;
FILE *fopen(const char *,const char *);FILE *fdopen(int,const char *);
int fclose(FILE *);int fflush(FILE *);int ferror(FILE *);int feof(FILE *);void clearerr(FILE *);int fileno(FILE *);
int fgetc(FILE *);int getc(FILE *);int ungetc(int,FILE *);int fputc(int,FILE *);int putc(int,FILE *);
char *fgets(char *,int,FILE *);int fputs(const char *,FILE *);
size_t fread(void *,size_t,size_t,FILE *);size_t fwrite(const void *,size_t,size_t,FILE *);
int fseeko(FILE *,off_t,int);off_t ftello(FILE *);int fseek(FILE *,long,int);long ftell(FILE *);void rewind(FILE *);
int fprintf(FILE *,const char *,...);int vfprintf(FILE *,const char *,va_list);
int sprintf(char *,const char *,...);int vsprintf(char *,const char *,va_list);
int putchar(int);
int getchar(void);
int puts(const char *);
int snprintf(char *restrict,size_t,const char *restrict,...);
int vsnprintf(char *restrict,size_t,const char *restrict,va_list);
int printf(const char *,...);
int vprintf(const char *,va_list);
#endif
