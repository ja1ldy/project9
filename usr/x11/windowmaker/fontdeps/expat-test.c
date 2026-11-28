#include <expat.h>
#include <stdio.h>
#include <string.h>

static int seen;
static void XMLCALL start(void *user, const XML_Char *name, const XML_Char **attrs)
{
    (void)user;
    if (!strcmp(name, "dir") && attrs[0] && attrs[1] &&
        !strcmp(attrs[0], "prefix") && !strcmp(attrs[1], "xdg"))
        seen++;
}

int main(void)
{
    const char xml[] = "<fontconfig><dir prefix='xdg'>fonts</dir></fontconfig>";
    XML_Parser p = XML_ParserCreate(NULL);
    if (!p) return 1;
    XML_SetStartElementHandler(p, start);
    int ok = XML_Parse(p, xml, 12, XML_FALSE) == XML_STATUS_OK &&
        XML_Parse(p, xml + 12, sizeof(xml) - 1 - 12, XML_TRUE) == XML_STATUS_OK && seen == 1;
    XML_ParserFree(p);
    p = XML_ParserCreate(NULL);
    if (!p) return 1;
    ok = ok && XML_Parse(p, "<a></b>", 7, XML_TRUE) == XML_STATUS_ERROR &&
        XML_GetErrorCode(p) == XML_ERROR_TAG_MISMATCH;
    XML_ParserFree(p);
    puts(ok ? "expat xml tests passed" : "expat xml tests failed");
    return !ok;
}
