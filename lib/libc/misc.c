/* SPDX-License-Identifier: ISC */
#include "stdlib.h"
#include "string.h"
#include "p9libc.h"
char *strerror(int n){switch(n){case 0:return "success";case EPERM:return "operation not permitted";case ENOENT:return "no such file or directory";case ESRCH:return "no such process";case EINTR:return "interrupted system call";case EIO:return "input/output error";case ENOEXEC:return "exec format error";case EBADF:return "bad file descriptor";case ECHILD:return "no child processes";case EAGAIN:return "resource temporarily unavailable";case ENOMEM:return "out of memory";case EACCES:return "permission denied";case EFAULT:return "bad address";case ENOTDIR:return "not a directory";case EINVAL:return "invalid argument";case ENOTTY:return "inappropriate ioctl";case ENOSPC:return "no space left on device";case EROFS:return "read-only file system";case EPIPE:return "broken pipe";case ERANGE:return "result out of range";default:return "unknown error";}}
static void swap(unsigned char *a,unsigned char *b,size_t z){while(z--){unsigned char t=*a;*a++=*b;*b++=t;}}
static void sift(unsigned char *p,size_t n,size_t z,size_t i,int (*cmp)(const void *,const void *)){while(i<n/2){size_t j=i*2+1;if(j+1<n&&cmp(p+j*z,p+(j+1)*z)<0)++j;if(cmp(p+i*z,p+j*z)>=0)return;swap(p+i*z,p+j*z,z);i=j;}}
void qsort(void *base,size_t n,size_t z,int (*cmp)(const void *,const void *)){if(n<2||!z||n>SIZE_MAX/z)return;unsigned char *p=base;for(size_t i=n/2;i;)sift(p,n,z,--i,cmp);while(n>1){--n;swap(p,p+n*z,z);sift(p,n,z,0,cmp);}}
/* deterministic rand, not a cryptographic generator */
static uint32_t random_state=1;
void srand(unsigned n){random_state=n;}
int rand(void){random_state=random_state*UINT32_C(1664525)+UINT32_C(1013904223);return (int)(random_state>>1);}
