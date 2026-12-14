#ifndef FM_MUSIC_ORDER_H
#define FM_MUSIC_ORDER_H
#include <stdint.h>
enum FmMusicOrder { FM_MUSIC_NONE, FM_MUSIC_ONE, FM_MUSIC_ALL, FM_MUSIC_SHUFFLE, FM_MUSIC_ORDER_COUNT };
/* Automatic end-of-track differs from a deliberate Next press: Repeat One
 * does not trap the user on the current track. Shuffle never repeats directly. */
static inline int fm_music_next_index(int mode,int current,int count,int ended,uint32_t random) {
    if(count<=0 || current<0 || current>=count)return -1;
    if(mode==FM_MUSIC_ONE && ended)return current;
    if(mode==FM_MUSIC_SHUFFLE){
        if(count==1)return 0;
        int next=(int)(random%(uint32_t)(count-1));
        return next>=current?next+1:next;
    }
    if(current+1<count)return current+1;
    return !ended?0:-1;
}
static inline int fm_music_ended_index(int mode,int current,int count,int *pass,uint32_t random){
    if(!pass||count<=0||current<0||current>=count)return -1;
    if(mode==FM_MUSIC_ALL&&!*pass){*pass=1;return current;}
    *pass=0;return fm_music_next_index(mode==FM_MUSIC_ALL?FM_MUSIC_NONE:mode,current,count,1,random);
}
#endif
