/* SPDX-License-Identifier: ISC */
#include "math.h"
#include <assert.h>
#include <stdio.h>
int main(void){volatile double a=9,b=-3.75,c=2.5;assert(sqrt(a)==3&&fabs(b)==3.75&&floor(b)==-4&&ceil(b)==-3&&trunc(b)==-3&&fmod(a,c)==1.5&&copysign(1,b)==-1);assert(isnan(sqrt(-a))&&isnan(fmod(a,0))&&isinf(sqrt(INFINITY)));assert(fmod(-9,2.5)==-1.5&&floor(1.0e100)==1.0e100&&fmod(1.0e100,2)==0);puts("libm: sqrt fabs copysign trunc floor ceil fmod and nonfinite cases PASS");return 0;}
