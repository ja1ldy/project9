/* SPDX-License-Identifier: ISC */
#ifndef P9_UN_H
#define P9_UN_H
#include <sys/socket.h>
struct sockaddr_un {sa_family_t sun_family;char sun_path[108];};
#endif
