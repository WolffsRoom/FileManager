#ifndef FM_STREAM_SCRUB_H
#define FM_STREAM_SCRUB_H
#include <stdint.h>
#include <string.h>
#define FM_SCRUB_CHUNK 1024u
#define FM_SCRUB_WINDOW 8192u
typedef void (*FmScrubRead)(void*,int16_t*,unsigned);
typedef void (*FmScrubSeek)(void*,double);
typedef struct FmStreamScrub {
    int16_t pcm[FM_SCRUB_WINDOW*2],temporary[FM_SCRUB_CHUNK*2];
    unsigned count,fade;
    int direction;
    double cursor,reverseEnd,windowStart;
    int16_t last[2],edge[2];
} FmStreamScrub;
static inline double fm_scrub_position(const FmStreamScrub*s,unsigned hz){
    return s->windowStart+(s->cursor<0?0:s->cursor)/hz;
}
/* Decode fresh source windows; exhausted audio is never wrapped or replayed.
 * Only reverse windows seek. Forward speed consumes the decoder continuously. */
static inline void fm_stream_scrub(FmStreamScrub*s,int16_t*out,unsigned frames,
        int rate,unsigned hz,double start,FmScrubRead read,FmScrubSeek seek,void*user){
    if(!hz||!rate||!read||!seek){memset(out,0,frames*4);return;}
    int direction=rate<0?-1:1;
    if(direction!=s->direction){
        if(s->direction<0)start=fm_scrub_position(s,hz);
        if(direction>0&&s->direction<0)seek(user,start);
        s->direction=direction;s->count=0;s->cursor=0;s->reverseEnd=start;
        s->fade=32;s->edge[0]=s->last[0];s->edge[1]=s->last[1];
    }
    for(unsigned i=0;i<frames;++i){
        if(!s->count||s->cursor<0||s->cursor>=s->count){
            double extra=s->count?(direction>0?s->cursor-s->count:-s->cursor-1):0;
            if(direction>0){read(user,s->pcm,FM_SCRUB_CHUNK);s->count=FM_SCRUB_CHUNK;s->cursor=extra;}
            else{
                if(s->reverseEnd<=0){memset(out+i*2,0,(frames-i)*4);return;}
                unsigned n=s->reverseEnd*hz>=FM_SCRUB_WINDOW?FM_SCRUB_WINDOW:(unsigned)(s->reverseEnd*hz);
                if(n<2){memset(out+i*2,0,(frames-i)*4);return;}
                s->windowStart=s->reverseEnd-(double)n/hz;seek(user,s->windowStart);
                for(unsigned j=0;j<n;){unsigned take=n-j;if(take>FM_SCRUB_CHUNK)take=FM_SCRUB_CHUNK;
                    read(user,s->temporary,FM_SCRUB_CHUNK);memcpy(s->pcm+j*2,s->temporary,take*4);j+=take;}
                s->reverseEnd=s->windowStart;s->count=n;s->cursor=n-1-extra;
                s->fade=32;s->edge[0]=s->last[0];s->edge[1]=s->last[1];
            }
        }
        if(s->cursor<0||s->cursor>=s->count){memset(out+i*2,0,(frames-i)*4);return;}
        unsigned a=(unsigned)s->cursor,b=a+1<s->count?a+1:a;double fraction=s->cursor-a;
        for(unsigned ch=0;ch<2;++ch){int v=s->pcm[a*2+ch],w=s->pcm[b*2+ch];v+=(int)((w-v)*fraction);
            if(s->fade)v=(v*(32-s->fade)+s->edge[ch]*s->fade)/32;
            out[i*2+ch]=s->last[ch]=(int16_t)v;}
        if(s->fade)--s->fade;s->cursor+=rate/256.0;
    }
}
#endif
