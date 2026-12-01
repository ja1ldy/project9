/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_PFPARSE_H
#define P9_PFPARSE_H

#define PF_FILE_MAX 4096

static int
pfspace(char c)
{
  return c==' ' || c=='\t' || c=='\r';
}

static int
pfword(const char *p, unsigned int n, const char *word)
{
  return strlen(word)==n && !memcmp(p,word,n);
}

/* parse an entire file before replacing the kernel policy */
static int
pfparse(const char *text, unsigned int size, struct pf_config *config, unsigned int *line)
{
  struct pf_config result={.version=PF_VERSION,.enabled=1};
  unsigned int pos=0;

  *line=1;
  if(size>PF_FILE_MAX || memchr(text,0,size))
    return -1;
  while(pos<size){
    const char *words[4];
    unsigned int lengths[4], count=0;
    while(pos<size && text[pos]!='\n' && text[pos]!='#'){
      if(pfspace(text[pos])){pos++;continue;}
      if(count==4)return -1;
      unsigned int start=pos;
      while(pos<size && !pfspace(text[pos]) && text[pos]!='\n' && text[pos]!='#')pos++;
      words[count]=text+start;
      lengths[count++]=pos-start;
    }
    while(pos<size && text[pos]!='\n')pos++;
    if(count){
      if(count<3 || result.count==PF_MAX_RULES)return -1;
      struct pf_rule *r=&result.rules[result.count];
      if(pfword(words[0],lengths[0],"pass"))r->action=PF_PASS;
      else if(!pfword(words[0],lengths[0],"block"))return -1;
      if(pfword(words[1],lengths[1],"in"))r->direction=PF_IN;
      else if(pfword(words[1],lengths[1],"out"))r->direction=PF_OUT;
      else return -1;
      if(pfword(words[2],lengths[2],"tcp"))r->protocol=PF_TCP;
      else if(pfword(words[2],lengths[2],"udp"))r->protocol=PF_UDP;
      else if(pfword(words[2],lengths[2],"icmp"))r->protocol=PF_ICMP;
      else if(!pfword(words[2],lengths[2],"any"))return -1;
      if(count==4){
        if(r->protocol!=PF_TCP && r->protocol!=PF_UDP)return -1;
        for(unsigned int i=0;i<lengths[3];i++){
          unsigned int digit=words[3][i]-'0';
          if(digit>9 || r->port>(65535U-digit)/10)return -1;
          r->port=r->port*10+digit;
        }
        if(!r->port)return -1;
      }
      result.count++;
    }
    if(pos<size){pos++;(*line)++;}
  }
  *config=result;
  return 0;
}
#endif
