#include "core/stream_scrub.h"
#include <assert.h>
#include <stdlib.h>
#include <math.h>
typedef struct Source{int position,reads,seeks;double lastSeek;}Source;
static void read_source(void*user,int16_t*out,unsigned n){Source*s=user;++s->reads;for(unsigned i=0;i<n;++i){int v=s->position++%30000;out[i*2]=v;out[i*2+1]=-v;}}
static void seek_source(void*user,double t){Source*s=user;s->position=(int)llround(t*1000);s->lastSeek=t;++s->seeks;}
int main(void){
 FmStreamScrub*s=calloc(1,sizeof(*s));Source source={0};short out[1024*2];
 for(int block=0;block<12;++block){fm_stream_scrub(s,out,1024,512,1000,0,read_source,seek_source,&source);
  for(int i=32;i<1024;++i){assert(out[i*2]==(block*2048+i*2)%30000);assert(out[i*2+1]==-out[i*2]);}}
 assert(source.reads==24&&source.seeks==0); // New decoder data, never history replay.
 *s=(FmStreamScrub){0};source=(Source){.position=26000};
 for(int block=0;block<12;++block){fm_stream_scrub(s,out,1024,-512,1000,26,read_source,seek_source,&source);
  for(int i=32;i<1024;++i){int expected=25999-(block*1024+i)*2;assert(abs(out[i*2]-expected)<=1);assert(out[i*2+1]==-out[i*2]);}}
 assert(source.seeks>=3&&source.lastSeek<10); // Older source windows after exhaustion.
 for(int block=0;block<5;++block)fm_stream_scrub(s,out,1024,-512,1000,26,read_source,seek_source,&source);
 for(int i=0;i<2048;++i)assert(out[i]==0); // At track start: silence, no wrap/repeat.
 *s=(FmStreamScrub){0};source=(Source){0};fm_stream_scrub(s,out,1024,384,1000,0,read_source,seek_source,&source);
 for(int i=32;i<1024;++i)assert(abs(out[i*2]-(int)(i*1.5))<=1);
 free(s);return 0;
}
