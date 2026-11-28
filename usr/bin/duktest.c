/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <duktape.h>

int
main(void)
{
  static const char test[] =
    "(function(){"
    "function check(v){if(!v)throw Error('assertion failed');}"
    "check(JSON.parse(JSON.stringify({x:42})).x===42);"
    "check([1,2,3].map(function(x){return x*x;}).join(',')==='1,4,9');"
    "check(/abc/i.test('ABC'));"
    "check(Math.pow(2,10)===1024);"
    "check(Math.abs(Math.log(Math.exp(1))-1)<1e-12);"
    "check(Math.abs(Math.sin(Math.PI/2)-1)<1e-12);"
    "check(Math.abs(Math.asin(0.5)-Math.PI/6)<1e-12);"
    "check(Math.abs(Math.tan(Math.PI/4)-1)<1e-12);"
    "check(isNaN(Math.acos(2)));"
    "check(new Date(0).toISOString()==='1970-01-01T00:00:00.000Z');"
    "return 'Duktape JavaScript tests passed';})()";
  duk_context *ctx = duk_create_heap_default();
  int status;
  if(!ctx){
    puts("duktest: cannot allocate heap");
    return 1;
  }
  status = duk_peval_string(ctx,test);
  puts(duk_safe_to_string(ctx,-1));
  duk_destroy_heap(ctx);
  return status != 0;
}
