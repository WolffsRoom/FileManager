#ifndef FM_UI_EFFECTS_H
#define FM_UI_EFFECTS_H
#include <stdint.h>
#include <math.h>
static inline unsigned char fm_selection_alpha(unsigned x,unsigned y,unsigned w,unsigned h){
    if(w<2||h<2)return 0;
    float a=fminf(x/(w*.14f),(w-1-x)/(w*.14f));if(a>1)a=1;
    (void)y;
    return (unsigned char)(255*a*a*(3-2*a));
}
static inline int fm_clamp_pixel(int value,int n){return value<0?0:value>=n?n-1:value;}
static inline void fm_blur_frame(uint8_t*out,uint8_t*tmp,const uint8_t*src,unsigned width,unsigned height,unsigned pitch,unsigned w,unsigned h){
    const unsigned weights[5]={1,4,6,4,1};
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
        unsigned sx=(uint64_t)x*width/w,sy=(uint64_t)y*height/h;
        for(unsigned c=0;c<4;++c)tmp[(y*w+x)*4+c]=src[(sy*pitch+sx)*4+c];
    }
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)for(unsigned c=0;c<4;++c){
        unsigned sum=0;for(int k=-2;k<=2;++k)sum+=tmp[(y*w+fm_clamp_pixel((int)x+k,w))*4+c]*weights[k+2];out[(y*w+x)*4+c]=(sum+8)/16;
    }
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)for(unsigned c=0;c<4;++c){
        unsigned sum=0;for(int k=-2;k<=2;++k)sum+=out[(fm_clamp_pixel((int)y+k,h)*w+x)*4+c]*weights[k+2];tmp[(y*w+x)*4+c]=(sum+8)/16;
    }
    for(unsigned i=0;i<w*h*4;++i)out[i]=tmp[i];
}
#endif
