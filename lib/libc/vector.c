/* SPDX-License-Identifier: ISC */
#include <sys/uio.h>
static ssize_t io(int fd,const struct iovec *v,int n,int wr){if(n<0||n>IOV_MAX||(n&&!v)){errno=EINVAL;return -1;}size_t total=0;for(int i=0;i<n;++i){if(v[i].iov_len>(size_t)__LONG_MAX__-total){errno=EINVAL;return -1;}total+=v[i].iov_len;}ssize_t done=0;
    for(int i=0;i<n;++i){if(!v[i].iov_len)continue;size_t len=v[i].iov_len;ssize_t k=wr?write(fd,v[i].iov_base,len):read(fd,v[i].iov_base,len);if(k<0)return done?done:-1;done+=k;if((size_t)k<len)break;}return done;}
ssize_t readv(int fd,const struct iovec *v,int n){return io(fd,v,n,0);}ssize_t writev(int fd,const struct iovec *v,int n){return io(fd,v,n,1);}
