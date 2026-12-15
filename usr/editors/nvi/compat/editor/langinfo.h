#define CODESET 0
static inline char *nl_langinfo(int n) { (void)n; return "US-ASCII"; }
