/* SPDX-License-Identifier: ISC */
#ifndef P9_INSTALL_HOSTNAME_H
#define P9_INSTALL_HOSTNAME_H
#define INSTALL_HOSTNAME "my.domain"
#define INSTALL_HOSTNAME_MAX 253u
static int hostname_alnum(unsigned char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');
}
static int hostname_valid(const char *s){
    unsigned n=0,label=0;unsigned char prev=0;
    for(;*s;++s){unsigned char c=(unsigned char)*s;if(++n>INSTALL_HOSTNAME_MAX)return 0;
        if(c=='.'){if(!label||!hostname_alnum(prev))return 0;label=0;}
        else{if((!hostname_alnum(c)&&c!='-')||(!label&&c=='-')||++label>63)return 0;}
        prev=c;
    }
    return label&&hostname_alnum(prev);
}
#endif
