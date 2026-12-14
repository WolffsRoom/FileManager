#include "core/vinyl_gesture.h"
#include <assert.h>
#include <math.h>
int main(void){assert(fabsf(fm_vinyl_delta(-3.1f,3.1f)-0.0831853f)<0.001f);assert(fm_vinyl_delta(0.2f,0.1f)>0);assert(fm_vinyl_delta(0.1f,0.2f)<0);assert(fabs(fm_vinyl_seek(10,6.2831853f,100)-40)<0.001);assert(fm_vinyl_seek(2,-6.2831853f,100)==0);assert(fm_vinyl_seek(95,6.2831853f,100)==100);return 0;}
