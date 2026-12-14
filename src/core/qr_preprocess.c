#include "qr_preprocess.h"
#include <string.h>
int fm_qr_contrast(const uint8_t *src,uint8_t *dst,size_t n){
    if(!src||!dst||!n||n>640u*360u)return 0;
    unsigned low=255,high=0;
    for(size_t i=0;i<n;i++){if(src[i]<low)low=src[i];if(src[i]>high)high=src[i];}
    if(high==low){if(src!=dst)memcpy(dst,src,n);return 0;}
    for(size_t i=0;i<n;i++)dst[i]=(unsigned)(src[i]-low)*255u/(high-low);
    return 1;
}
int fm_qr_adaptive(const uint8_t *src,uint8_t *dst,unsigned w,unsigned h,
                  uint32_t *integral,size_t capacity,unsigned radius,unsigned bias){
    if(!src||!dst||!integral||!w||!h||w>640||h>360||radius>32||bias>255)return 0;
    size_t pitch=w+1,needed=pitch*(h+1);
    if(needed>capacity)return 0;
    memset(integral,0,pitch*sizeof(*integral));
    for(unsigned y=0;y<h;y++){
        uint32_t row=0;integral[(y+1)*pitch]=0;
        for(unsigned x=0;x<w;x++){row+=src[y*w+x];integral[(y+1)*pitch+x+1]=integral[y*pitch+x+1]+row;}
    }
    /* All sums are complete before writing output, so src==dst is supported. */
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
        unsigned x0=x>radius?x-radius:0,y0=y>radius?y-radius:0;
        unsigned x1=x+radius+1<w?x+radius+1:w,y1=y+radius+1<h?y+radius+1:h;
        uint32_t sum=integral[y1*pitch+x1]+integral[y0*pitch+x0]-integral[y0*pitch+x1]-integral[y1*pitch+x0];
        unsigned mean=sum/((x1-x0)*(y1-y0));
        dst[y*w+x]=(int)src[y*w+x]<(int)mean-(int)bias?0:255;
    }
    return 1;
}
