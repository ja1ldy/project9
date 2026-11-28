/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <math.h>
#include "math_libm.h"
double exp(double x){return SDL_uclibc_exp(x);}
double log(double x){return SDL_uclibc_log(x);}
double log10(double x){return SDL_uclibc_log10(x);}
double pow(double x,double y){return SDL_uclibc_pow(x,y);}
double fmod(double x,double y){return SDL_uclibc_fmod(x,y);}
double tan(double x){return SDL_uclibc_tan(x);}
double atan(double x){return SDL_uclibc_atan(x);}
double asin(double x){return atan2(x,sqrt((1-x)*(1+x)));}
double acos(double x){return atan2(sqrt((1-x)*(1+x)),x);}
