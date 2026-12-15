/* SPDX-License-Identifier: ISC */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "pager.h"

int main(int argc, char **argv)
{
    const unsigned sections[] = {1, 2, 3, 4, 5, 6, 7, 8};
    unsigned wanted = 0;
    if(argc == 3 && strlen(argv[1]) == 1 && argv[1][0] >= '1' && argv[1][0] <= '8')
        wanted = (unsigned)(argv[1][0] - '0');
    else if(argc != 2){
        fprintf(stderr, "usage: man [section] name\n");
        return 2;
    }
    const char *topic = argv[argc - 1];
    size_t n = strlen(topic);
    if(!n || n > 96 || topic[0] == '.' || topic[0] == '-') return 2;
    for(size_t i = 0; i < n; ++i){
        unsigned char c = (unsigned char)topic[i];
        if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) return 2;
    }
    for(size_t i = 0; i < sizeof(sections)/sizeof(sections[0]); ++i){
        unsigned section = sections[i];
        char path[160];
        if(wanted && wanted != section) continue;
        snprintf(path, sizeof(path), "/usr/share/man/man%u/%s.%u", section, topic, section);
        int fd = open(path, O_RDONLY);
        if(fd < 0) continue;
        int result = pageview(fd, topic, section);
        close(fd);
        return result < 0;
    }
    fprintf(stderr, "man: no entry for %s\n", topic);
    return 1;
}
