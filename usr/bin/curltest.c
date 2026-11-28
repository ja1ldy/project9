/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>
static int quiet;
static size_t body(char *p,size_t size,size_t n,void *arg)
{
  size_t len=size*n; size_t *total=arg; *total+=len;
  return quiet ? len : fwrite(p,1,len,stdout);
}
int main(int argc,char **argv)
{
  if(argc>1 && !strcmp(argv[1],"-q")){quiet=1;argc--;argv++;}
  if(argc>3){fprintf(stderr,"usage: curltest [-q] [url [user-agent]]\n");return 2;}
  const char *ua=argc>2?argv[2]:"Project9-curltest/1.0";
  if(!*ua || strpbrk(ua,"\r\n")){fprintf(stderr,"curltest: invalid user-agent\n");return 2;}
  const char *url=argc>1?argv[1]:"https://example.com/";
  CURL *h; CURLcode r; long status=0; size_t bytes=0;
  char error[CURL_ERROR_SIZE]={0};
  curl_off_t dns=0,connect=0,tls=0,first=0,total=0,speed=0;
  if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)return 1;
  h=curl_easy_init();if(!h)return 2;
  r=curl_easy_setopt(h,CURLOPT_USERAGENT,ua);
  if(r!=CURLE_OK){
    fprintf(stderr,"curltest: user-agent: %s\n",curl_easy_strerror(r));
    curl_easy_cleanup(h);curl_global_cleanup();return 1;
  }
  curl_easy_setopt(h,CURLOPT_ERRORBUFFER,error);
  curl_easy_setopt(h,CURLOPT_URL,url);
  curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,body);
  curl_easy_setopt(h,CURLOPT_WRITEDATA,&bytes);
  curl_easy_setopt(h,CURLOPT_CAINFO,"/etc/ssl/cert.pem");
  curl_easy_setopt(h,CURLOPT_SSL_VERIFYPEER,1L);
  curl_easy_setopt(h,CURLOPT_SSL_VERIFYHOST,2L);
  curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,1L);
  curl_easy_setopt(h,CURLOPT_TIMEOUT,30L);
  curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
  r=curl_easy_perform(h);curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
  fprintf(stderr,"\nlibcurl: %s; HTTP %ld; %lu bytes\n",curl_easy_strerror(r),status,(unsigned long)bytes);
  curl_easy_getinfo(h,CURLINFO_NAMELOOKUP_TIME_T,&dns);
  curl_easy_getinfo(h,CURLINFO_CONNECT_TIME_T,&connect);
  curl_easy_getinfo(h,CURLINFO_APPCONNECT_TIME_T,&tls);
  curl_easy_getinfo(h,CURLINFO_STARTTRANSFER_TIME_T,&first);
  curl_easy_getinfo(h,CURLINFO_TOTAL_TIME_T,&total);
  curl_easy_getinfo(h,CURLINFO_SPEED_DOWNLOAD_T,&speed);
  fprintf(stderr,"dns %lu ms; connect %lu ms; tls %lu ms; first byte %lu ms; total %lu ms; %lu bytes/s\n",
          (unsigned long)(dns/1000),(unsigned long)(connect/1000),
          (unsigned long)(tls/1000),(unsigned long)(first/1000),
          (unsigned long)(total/1000),(unsigned long)speed);
  if(r!=CURLE_OK && error[0])fprintf(stderr,"curltest: %s\n",error);
  curl_easy_cleanup(h);curl_global_cleanup();return r!=CURLE_OK;
}
