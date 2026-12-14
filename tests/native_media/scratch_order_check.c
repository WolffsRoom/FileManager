
#include "core/gallery_navigation.h"
#include "core/music_order.h"
#include "core/vinyl_gesture.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
int main(void){
 int pass=0;
 assert(fm_gallery_next(0,10,4)==4);assert(fm_gallery_next(4,10,-4)==0);
 assert(fm_gallery_next(3,10,1)==3);assert(fm_gallery_next(4,10,-1)==4);
 assert(fm_gallery_next(7,10,4)==9);assert(fm_gallery_next(9,10,4)==9);
 assert(fm_gallery_next(1,2,4)==1);assert(fm_gallery_next(0,1,-4)==0);
 assert(fm_music_ended_index(FM_MUSIC_ALL,0,2,&pass,0)==0&&pass==1);
 assert(fm_music_ended_index(FM_MUSIC_ALL,0,2,&pass,0)==1&&pass==0);
 assert(fm_music_ended_index(FM_MUSIC_ALL,1,2,&pass,0)==1&&pass==1);
 assert(fm_music_ended_index(FM_MUSIC_ALL,1,2,&pass,0)==-1&&pass==0);
 assert(fm_music_next_index(FM_MUSIC_ALL,1,2,0,0)==0);
 assert(fm_music_ended_index(FM_MUSIC_NONE,0,2,&pass,0)==1);
 assert(fm_music_ended_index(FM_MUSIC_ONE,0,2,&pass,0)==0);
 assert(fm_music_ended_index(FM_MUSIC_SHUFFLE,0,3,&pass,0)!=0);
 assert(fm_vinyl_seek(1,-6.2831853f,100)==0);assert(fm_vinyl_seek(99,6.2831853f,100)==100);
 return 0;
}
