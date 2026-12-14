#ifndef FM_IMAGE_DIMENSIONS_H
#define FM_IMAGE_DIMENSIONS_H
#include <stddef.h>
#include <stdint.h>
static inline uint32_t fm_image_be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static inline uint32_t fm_image_le32(const uint8_t *p){return (uint32_t)p[3]<<24|(uint32_t)p[2]<<16|(uint32_t)p[1]<<8|p[0];}
static inline int fm_image_dimensions(const uint8_t *p,size_t size,uint32_t *w,uint32_t *h){
    if(!p||!w||!h)return 0;
    *w=*h=0;
    if(size>=24 && p[0]==137&&p[1]=='P'&&p[2]=='N'&&p[3]=='G'&&p[12]=='I'&&p[13]=='H'&&p[14]=='D'&&p[15]=='R'){
        *w=fm_image_be32(p+16);*h=fm_image_be32(p+20);
    }else if(size>=10 && p[0]=='G'&&p[1]=='I'&&p[2]=='F'){
        *w=p[6]|p[7]<<8;*h=p[8]|p[9]<<8;
    }else if(size>=26 && p[0]=='B'&&p[1]=='M'){
        if(fm_image_le32(p+14)==12){*w=p[18]|p[19]<<8;*h=p[20]|p[21]<<8;}
        else {*w=fm_image_le32(p+18);*h=fm_image_le32(p+22);if(*h&0x80000000u)*h=0u-*h;}
    }else if(size>=4 && p[0]==255&&p[1]==216){
        size_t at=2;
        while(at<size){
            if(p[at++]!=255)break;
            while(at<size&&p[at]==255)++at;
            if(at>=size)break;
            unsigned marker=p[at++];
            if(marker==217||marker==218)break;
            if(marker==216||(marker>=208&&marker<=215)||marker==1)continue;
            if(size-at<2)break;
            unsigned n=p[at]<<8|p[at+1];
            if(n<2||n>size-at)break;
            if(marker>=192&&marker<=207&&marker!=196&&marker!=200&&marker!=204){
                if(n<7)break;
                *h=p[at+3]<<8|p[at+4];*w=p[at+5]<<8|p[at+6];break;
            }
            at+=n;
        }
    }
    return *w && *h && *w<=16384 && *h<=16384;
}
#endif
