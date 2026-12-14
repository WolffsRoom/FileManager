#ifndef FM_PREVIEW_ANIMATION_H
#define FM_PREVIEW_ANIMATION_H
#include <math.h>
typedef struct FmPreviewOrigin { float x,y,width,height; } FmPreviewOrigin;
typedef struct FmPreviewFrame {float x,y,width,height,alpha;} FmPreviewFrame;
static inline float fm_preview_ease(float t){if(t<0)t=0;if(t>1)t=1;return t*t*(3-2*t);}
static inline FmPreviewFrame fm_preview_frame(float t,int mode,FmPreviewOrigin origin,float width,float height){
 float e=fm_preview_ease(t),scale=1;
 if(mode==2){float a=origin.width/width,b=origin.height/height;scale=a<b?a:b;if(scale>16)scale=16;if(scale<.02f)scale=.02f;scale+=e*(1-scale);}
 FmPreviewFrame f={mode==2?origin.x*(1-e):0,mode==2?origin.y*(1-e):0,width*scale,height*scale,mode==1?e:1};return f;
}
static inline FmPreviewFrame fm_preview_band(float t,FmPreviewOrigin origin,float width,float height,unsigned index,unsigned count){
 float e=fm_preview_ease(t),row=((float)index+.5f)/count;
 float w=origin.width+(width-origin.width)*e,h=origin.height+(height-origin.height)*e;
 float wave=sinf(3.1415926536f*(t<0?0:t>1?1:t));
 float taper=1-.16f*wave*(1-row);
 FmPreviewFrame f={origin.x*(1-e)+wave*24*(row-.5f),origin.y*(1-e)+(.5f-row)*h,w*taper,h/count+1.0f,1};return f;
}
#endif
