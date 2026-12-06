#include <cassert>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <new>
#define static_assert(...)
#define FM_BG_LOG "bgdl-client-test.log"
struct SceIoStat { int64_t st_size; };
static int sceKernelLoadStartModule(const char *,int,void *,int,void *,void *){return 1;}
static int sceKernelDelayThread(unsigned);
static int sceIoGetstat(const char *, SceIoStat *);
static int taiGetModuleExportFunc(const char *,uint32_t,uint32_t,uintptr_t *);
/* PRODUCTION */
static int mode,connectCalls,disconnectCalls,destroyCalls,invokeCalls,statCalls,delayCalls;
static uintptr_t methods[9];
static uintptr_t *object=methods;
static void checkConfig(const Config *config){
  assert(!strcmp(config->service,"SceDownload"));
  assert(config->responses==1&&config->requestSize==0x1e00&&config->receptionSize==0x1e00);
  assert(config->extra1==0xf00&&config->extra2==0xf00&&config->serverPid==-1&&config->budget==0);
  assert(config->asyncResponses==1&&config->eventFlags==1&&!config->messageCount);
}
static int estimate(const Config *config){checkConfig(config);return mode==1?-19:0xc4;}
static int create(uintptr_t ***out,const Config *config,void *user,void *memory){
  checkConfig(config);auto ctx=static_cast<Context *>(user);assert(ctx->memory==memory&&ctx->buffer);
  if(mode==2)return -20;
  if(mode==3)return 0;
  *out=&object;return 0;
}
static int connect(uintptr_t **self,const void *data,uint32_t size,int32_t *result){
  auto opt=static_cast<const ConnectionOpt *>(data);
  assert(self==&object&&size==0x14&&opt->budget==0);
  for(unsigned i=0;i<sizeof(opt->reserved);++i)assert(!opt->reserved[i]);
  ++connectCalls;
  if(mode!=15)*result=mode==10?-26:0;
  return mode==4?-21:0;
}
static int disconnect(uintptr_t **self){assert(self==&object);++disconnectCalls;return 0;}
static int destroy(uintptr_t **self){assert(self==&object);++destroyCalls;return 0;}
static int invoke(uintptr_t **self,uint32_t method,const DataInfo *data,uint32_t count,
    int32_t *methodResult,BufferInfo *buffers,uint32_t bufferCount){
  assert(self==&object&&methodResult);++invokeCalls;
  if(method==0x12340012){
    assert(data&&count==1&&data->size==0xdc0&&bufferCount==2);
    auto task=static_cast<const Task *>(data->data);
    assert(!strcmp(task->url,"http://127.0.0.1:47868/fm-00000001.vpk"));
    assert(task->contentType==1&&task->flags==0);
    assert(!strcmp(task->filename,"fm-00000001.vpk")&&!strcmp(task->title,"Test"));
    assert(buffers[0].data&&buffers[0].size==0x2e0&&buffers[1].data&&buffers[1].size==4);
    if(mode==5)return -22;
    if(mode==6){*methodResult=-23;return 0;}
    if(mode==11){*methodResult=0;return 0;} // No task ID returned: old code claimed success.
    if(mode==16)return 0; // IPC returned without writing the method result.
    *static_cast<int32_t *>(buffers[1].data)=42;
    buffers[1].written=mode==14?0:4;
    *methodResult=0;return 0;
  }
  assert(method==0x12340007&&!data&&!count&&!buffers&&!bufferCount);
  if(mode==13)return -28;
  *methodResult=mode==7?-24:0;return 0;
}
static int sceKernelDelayThread(unsigned delay){assert(delay==100000);++delayCalls;return 0;}
static int sceIoGetstat(const char *path,SceIoStat *stat){
  assert(!strcmp(path,"ux0:bgdl/t/0000002a/d0.pdb")||!strcmp(path,"ux0:bgdl/t/0000002a/d1.pdb"));
  ++statCalls;
  if(mode==12)return -1;
  if(mode==17&&statCalls<4)return -1;
  stat->st_size=1024;return 0;
}
static int taiGetModuleExportFunc(const char *module,uint32_t library,uint32_t nid,uintptr_t *out){
  assert(!strcmp(module,"SceShellSvc")&&library==0xf4e34edb);
  if(mode==8)return -25;
  if(mode==9){*out=0;return 0;}
  *out=nid==0x4e255c31?(uintptr_t)&estimate:(uintptr_t)&create;return 0;
}
static int run(int testMode,int *id){mode=testMode;connectCalls=disconnectCalls=destroyCalls=invokeCalls=statCalls=delayCalls=0;
  return fm_bgdl_register("http://127.0.0.1:47868/fm-00000001.vpk","Test","icon.png","fm-00000001.vpk",id);}
int main(){
  methods[0]=(uintptr_t)&destroy;methods[1]=(uintptr_t)&connect;methods[2]=(uintptr_t)&disconnect;
  methods[5]=(uintptr_t)&invoke;
  int id=-1;assert(!run(0,&id)&&id==42&&invokeCalls==2&&disconnectCalls==1&&destroyCalls==1&&statCalls==1);
  assert(run(1,&id)==-19&&!connectCalls&&!destroyCalls);
  assert(run(2,&id)==-20&&!connectCalls&&!destroyCalls);
  assert(run(3,&id)==(int)0x80010016&&!connectCalls&&!destroyCalls);
  assert(run(4,&id)==-21&&connectCalls==1&&!disconnectCalls&&destroyCalls==1);
  assert(run(5,&id)==-22&&invokeCalls==1&&disconnectCalls==1&&destroyCalls==1);
  assert(run(6,&id)==-23&&invokeCalls==1&&!statCalls);
  assert(run(7,&id)==-24&&id==42&&invokeCalls==2);
  assert(run(8,&id)==-25&&!connectCalls);assert(run(9,&id)==(int)0x80010016&&!connectCalls);
  assert(run(10,&id)==-26&&!invokeCalls&&!disconnectCalls&&destroyCalls==1);
  assert(run(11,&id)==(int)0x80010016&&invokeCalls==1&&!statCalls);
  assert(run(12,&id)==(int)0x8001006e&&invokeCalls==1&&statCalls==40&&delayCalls==20);
  assert(run(13,&id)==-28&&invokeCalls==2);
  assert(run(14,&id)==(int)0x80010016&&!statCalls);
  assert(run(15,&id)==(int)0x80020511&&!invokeCalls);
  assert(run(16,&id)==(int)0x80020511&&invokeCalls==1&&!statCalls);
  assert(!run(17,&id)&&id==42&&statCalls==4&&delayCalls==1);
  puts("PASS: IPMI config/connect/invoke ABI, separate service errors, task ID outputs, persisted task check and cleanup");
}
