/* SPDX-License-Identifier: ISC */
#include <assert.h>
#include <stdio.h>
#include <X11/X.h>
#include <X11/fonts/font.h>
#include <X11/fonts/fontstruct.h>
#include "dixfont.h"
int main(void){
    FontPtr a=CreateFontRec(),b=CreateFontRec();FontPatternCachePtr c=MakeFontPatternCache();
    assert(a&&b&&c);a->info.cachable=1;b->info.cachable=1;
    CacheFontPattern(c,"fixed",5,a);assert(FindCachedFontPattern(c,"fixed",5)==a);
    assert(!FindCachedFontPattern(c,"fixedX",6));CacheFontPattern(c,"fixed",5,b);
    assert(FindCachedFontPattern(c,"fixed",5)==b);CacheFontPattern(c,"cursor",6,b);
    RemoveCachedFontPattern(c,b);assert(!FindCachedFontPattern(c,"fixed",5)&&!FindCachedFontPattern(c,"cursor",6));
    CacheFontPattern(c,"fixed",5,a);EmptyFontPatternCache(c);assert(!FindCachedFontPattern(c,"fixed",5));
    for(unsigned i=0;i<100;++i){char name[32];int n=snprintf(name,sizeof(name),"font%u",i);CacheFontPattern(c,name,n,a);assert(FindCachedFontPattern(c,name,n)==a);}
    RemoveCachedFontPattern(c,a);assert(!FindCachedFontPattern(c,"font99",6));
    FreeFontPatternCache(c);DestroyFontRec(a);DestroyFontRec(b);puts("font cache: lookup replacement eviction invalidation and cleanup PASS");return 0;
}
