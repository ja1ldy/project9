/* SPDX-License-Identifier: ISC */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "pager.h"

int main(int argc, char **argv)
{
    int failed = 0, first = 1;
    if(argc > 1 && !strcmp(argv[1], "--")) first++;
    if(first == argc){
        if(isatty(0)){
            fprintf(stderr, "usage: less [file ...]\n");
            return 2;
        }
        return pageview(0, "standard input", 0) < 0;
    }
    for(int i = first; i < argc; ++i){
        int fd = !strcmp(argv[i], "-") ? (isatty(0) ? -1 : 0) : open(argv[i], O_RDONLY);
        if(fd < 0 || pageview(fd, argv[i], 0) < 0){
            fprintf(stderr, "less: cannot display %s\n", argv[i]);
            failed = 1;
        }
        if(fd > 0) close(fd);
    }
    return failed;
}
