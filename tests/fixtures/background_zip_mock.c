#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include "background_zip.h"
typedef struct { FILE *file; uint64_t bytes; int ended, failed, inject; } State;
static int read_at(void *u,uint64_t off,void *data,size_t n) { State *s=u;if(_fseeki64(s->file,off,SEEK_SET))return -1;return fread(data,1,n,s->file)==n?0:-2; }
static int begin(void *u,const char *path,uint64_t size) { (void)u;(void)size;assert(!strstr(path,"..")&&*path!='/');return fm_zip_prepared_metadata(path)?0:1; }
static int write_data(void *u,const void *data,size_t size) { State *s=u;(void)data;if(s->inject)return -55;s->bytes+=size;return 0; }
static int end(void *u,int ok) { State *s=u;++s->ended;if(!ok)++s->failed;return 0; }
static size_t allocated,peak;
static void *bounded_alloc(size_t n){size_t *p=malloc(n+sizeof(size_t));assert(p);*p=n;allocated+=n;if(allocated>peak)peak=allocated;assert(peak<256*1024);return p+1;}
static void bounded_free(void *p){size_t *base=(size_t *)p-1;allocated-=*base;free(base);}
int main(int argc,char **argv) {
 assert(fm_zip_prepared_metadata("sce_sys/param.sfo") && fm_zip_prepared_metadata("sce_sys/livearea/contents/bg.png") && !fm_zip_prepared_metadata("sce_sys/manuals/data.bin") && !fm_zip_prepared_metadata("sce_sys/livearea/contentsX/file")); assert(argc==6); State state={0};state.file=fopen(argv[1],"rb");assert(state.file);state.inject=atoi(argv[5]);
 _fseeki64(state.file,0,SEEK_END);uint64_t size=_ftelli64(state.file);
 FmZipIo io={&state,size,read_at,begin,write_data,end,bounded_alloc,bounded_free};
 int result=fm_zip_extract(&io,(uint32_t)strtoul(argv[2],NULL,16));
 fclose(state.file);assert(!allocated);
 if(atoi(argv[3]))assert(result<0);else { assert(!result); assert(state.bytes==_strtoui64(argv[4],NULL,10)); }
 if(state.inject)assert(state.failed&&result==-55);
 printf("PASS: %s result=%08x bytes=%llu\n",argv[1],(unsigned)result,(unsigned long long)state.bytes);
}