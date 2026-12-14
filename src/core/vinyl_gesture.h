#ifndef FM_VINYL_GESTURE_H
#define FM_VINYL_GESTURE_H
static inline float fm_vinyl_delta(float angle,float previous){float d=angle-previous;while(d>3.14159265f)d-=6.2831853f;while(d< -3.14159265f)d+=6.2831853f;return d;}
static inline double fm_vinyl_seek(double start,float radians,double duration){double t=start+radians*(30.0/6.2831853);if(t<0)t=0;if(t>duration)t=duration;return t;}
#endif
