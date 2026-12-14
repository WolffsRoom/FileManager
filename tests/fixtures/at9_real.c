#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "core/at9_stream.h"
static int read_at(void*p,uint64_t pos,void*out,size_t n){FILE*f=p;if(_fseeki64(f,pos,SEEK_SET))return -1;return fread(out,1,n,f)==n?0:-1;}
int main(int argc,char**argv){assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);_fseeki64(f,0,SEEK_END);uint64_t size=_ftelli64(f);
FmAt9Stream*s=calloc(1,sizeof(*s));assert(s&&fm_at9_open(s,f,read_at,size)==0);printf("rate=%d channels=%d samples=%u frame=%d frames/super=%d\n",s->info.samplingRate,s->info.channels,s->samples,s->info.frameSamples,s->info.framesInSuperframe);
short*ref=malloc((size_t)s->samples*4);assert(ref);unsigned count=0;int peak=0;
while(count<s->samples){unsigned n=s->samples-count;if(n>1024)n=1024;int got=fm_at9_read(s,ref+count*2,n);assert(got>0);count+=got;}
assert(fm_at9_read(s,ref,1024)==0);for(uint64_t i=0;i<(uint64_t)count*2;++i){int a=ref[i];if(a<0)a=-a;if(a>peak)peak=a;}assert(peak>0);
short out[4096*2];unsigned targets[]={0,count/4,count/2,count*3/4,count-4096,count-1,count,0};
for(unsigned j=0;j<sizeof(targets)/sizeof(*targets);++j){unsigned t=targets[j];assert(fm_at9_seek(s,t)==0);int n=fm_at9_read(s,out,4096);assert(n==(int)(count-t<4096?count-t:4096));
int maximum=0;for(int i=0;i<n*2;++i){int delta=out[i]-ref[t*2+i];if(delta<0)delta=-delta;if(delta>maximum)maximum=delta;}printf("seek %u read %d delta %d\n",t,n,maximum);assert(maximum<=1);}
for(unsigned i=0;i<100;++i){assert(fm_at9_seek(s,(i*7919)%count)==0);assert(fm_at9_read(s,out,1024)>0);}
fm_at9_close(s);assert(!s->handle);free(ref);free(s);fclose(f);printf("PASS: real AT9 decoded %u stereo frames, peak %d; 108 forward/back/end seeks\n",count,peak);return 0;}