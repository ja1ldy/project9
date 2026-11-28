/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_HOSTNAME_H
#define P9_HOSTNAME_H

#define P9_DEFAULT_HOSTNAME "my.domain"
#define P9_HOSTNAME_MAX 63

static inline int
p9_valid_hostname(const char *s)
{
  int label = 0, length = 0, prev = 0;
  for(; *s; s++){
    int c = (unsigned char)*s;
    if(++length > P9_HOSTNAME_MAX) return 0;
    if(c == '.'){
      if(!label || prev == '-') return 0;
      label = 0;
    } else {
      if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || (c == '-' && label))) return 0;
      label++;
    }
    prev = c;
  }
  return label && prev != '-';
}

static inline int
p9_parse_hostname(const char *data, int n, char host[P9_HOSTNAME_MAX+1])
{
  int i = 0, found = 0;
  while(i < n){
    int start = i, end, len;
    while(i < n && data[i] != '\n'){
      if(!data[i]) return 0;
      i++;
    }
    end = i;
    if(i < n) i++;
    while(start < end && (data[start] == ' ' || data[start] == '\t')) start++;
    while(end > start && (data[end-1] == ' ' || data[end-1] == '\t' || data[end-1] == '\r')) end--;
    if(start == end || data[start] == '#') continue;
    len = end-start;
    if(found || len > P9_HOSTNAME_MAX) return 0;
    for(int j = 0; j < len; j++) host[j] = data[start+j];
    host[len] = 0;
    if(!p9_valid_hostname(host)) return 0;
    found = 1;
  }
  return found;
}

#endif
