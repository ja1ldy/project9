struct FcObjectTypeInfo { const char *name; int id; };
static const struct FcObjectTypeInfo objects[] = {
#define FC_OBJECT(NAME, Type, Cmp) { FC_##NAME, FC_##NAME##_OBJECT },
#include "fcobjs.h"
#undef FC_OBJECT
};
static const struct FcObjectTypeInfo *FcObjectTypeLookup(const char *str, size_t len)
{
    for (size_t i=0; i<sizeof(objects)/sizeof(objects[0]); i++)
        if (strlen(objects[i].name)==len && !memcmp(objects[i].name,str,len)) return &objects[i];
    return NULL;
}
