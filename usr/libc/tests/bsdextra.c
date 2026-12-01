/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <wchar.h>
#include <limits.h>
static int cmp(const void *a,const void *b){int x=*(const int*)a,y=*(const int*)b;return (x>y)-(x<y);}
int main(void){
  char b[16], c[]="abcabc";
  if(memccpy(b,c,'b',6)!=b+2 || memcmp(b,"ab",2))return 1;
  if(memrchr(c,'a',6)!=c+3 || memmem(c,6,"cab",3)!=c+2)return 2;
  if(stpcpy(b,"abc")!=b+3 || stpncpy(b,"ab",6)!=b+2 || b[5])return 3;
  if(strnstr(c,"cab",4) || strnstr(c,"cab",5)!=c+2)return 4;
  if(strcasestr(c,"BC")!=c+1 || strpbrk(c,"cx")!=c+2 || strchrnul(c,'x')!=c+6)return 5;
  if(ffs(0)!=0 || ffs(8)!=4 || ffs(INT_MIN)!=32)return 6;
  int a[]={1,3,5,7,9},k=7;
  if(bsearch(&k,a,5,sizeof(int),cmp)!=a+3)return 7;
  div_t d=div(-9,4);ldiv_t l=ldiv(9,-4);if(d.quot!=-2||d.rem!=-1||l.quot!=-2||l.rem!=1||labs(-3)!=3)return 8;
  wchar_t w[16],x[]=L"alpha,beta",*state;
  if(wcslen(x)!=10||wcsnlen(x,3)!=3||wcscpy(w,x)!=w||wcsncmp(w,x,10))return 9;
  if(wcslcpy(w,L"abcdef",4)!=6||wcscmp(w,L"abc")||wcslcat(w,L"def",5)!=6||wcscmp(w,L"abcd"))return 10;
  if(wcschr(x,L',')!=x+5||wcsrchr(x,L'a')!=x+9||wcscspn(x,L",x")!=5||wcspbrk(x,L",x")!=x+5||wcsspn(x,L"alph")!=5||wcsstr(x,L"beta")!=x+6)return 11;
  if(wcscmp((wchar_t[]){INT_MIN,0},(wchar_t[]){INT_MAX,0})>=0)return 12;
  if(wcstok(x,L",",&state)!=x||wcscmp(x,L"alpha")||wcstok(0,L",",&state)!=x+6||wcstok(0,L",",&state))return 13;
  wmemset(w,L'a',8);wmemcpy(w+8,L"bc",3);wmemmove(w,w+8,3);
  if(wmemcmp(w,L"bc",3)||wmemchr(w,L'c',3)!=w+1)return 14;
  wcsncpy(w,L"a",4);wcsncat(w,L"bcdef",2);if(wcscmp(w,L"abc")||wcscat(w,L"d")!=w||wcscmp(w,L"abcd"))return 15;
  return 0;
}
