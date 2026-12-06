#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <direct.h>
#include <errno.h>
#include <sys/stat.h>
#include <windows.h>
#define FM_QUEUE_ROOT "queue"
#define FM_QUEUE_MAGIC 0x34494d46u
#define sceClibSnprintf snprintf
#define sceClibStrncmp strncmp
#define sceClibStrncasecmp _strnicmp
#define sceClibStrstr strstr
#define sceClibMemcpy memcpy
#define SCE_O_RDONLY 0
#define SCE_O_WRONLY 1
#define SCE_O_CREAT 2
#define SCE_O_TRUNC 4
#define SCE_SEEK_SET SEEK_SET
typedef int SceUID;
struct SceIoStat { uint64_t st_size; };
static FILE *files[32];
static bool failPublish;
static volatile int alive=1;
static int sceIoOpen(const char *path,int flags,int) {
  if(strstr(path,"/d0.pdb"))path="native-pdb";
  for(int i=1;i<32;++i) if(!files[i]) {
    if(fopen_s(&files[i],path,flags&SCE_O_WRONLY?"wb":"rb")) return (int)0x80010002;
    return i;
  }
  return -1;
}
static int sceIoRead(int fd,void *p,unsigned size) {return (int)fread(p,1,size>2?2:size,files[fd]);}
static int sceIoWrite(int fd,const void *p,unsigned size) {return (int)fwrite(p,1,size>2?2:size,files[fd]);}
static int sceIoClose(int fd) {int r=fclose(files[fd]);files[fd]=nullptr;return r;}
static int sceIoRemove(const char *path) {return remove(path);}
static int sceIoRename(const char *src,const char *dst) {
  if(failPublish && strstr(src,"job.tmp")) {failPublish=false;return -5;}
  int r=rename(src,dst);return r<0 && errno==ENOENT?(int)0x80010002:r;
}
static int64_t sceIoLseek(int fd,int64_t offset,int whence) {return _fseeki64(files[fd],offset,whence)?-1:offset;}
static int sceIoGetstat(const char *path,SceIoStat *stat) {
  struct _stat64 info;if(_stat64(path,&info))return -1;stat->st_size=info.st_size;return 0;
}
/* TYPES */
/* PROTOCOL */
static const char *incoming;
static char outgoing[8192];
static unsigned sent;
static int sceNetRecv(int,char *p,unsigned size,int) {
  unsigned n=(unsigned)strlen(incoming);if(n>size)n=size;if(n>3)n=3;
  memcpy(p,incoming,n);incoming+=n;return (int)n;
}
static int sceNetSend(int,const void *p,unsigned size,int) {
  if(size>2)size=2;assert(sent+size<sizeof(outgoing));memcpy(outgoing+sent,p,size);sent+=size;outgoing[sent]=0;return size;
}
static bool failBufferAlloc;
static unsigned liveBuffers;
static void *sce_paf_malloc(size_t n){if(failBufferAlloc)return nullptr;++liveBuffers;return malloc(n);}
static void sce_paf_free(void *p){assert(p && liveBuffers);--liveBuffers;free(p);}
/* HTTP */
static int exportRef,dispatchGate=1,promotionCalls,appsPresent;
static volatile int exportsRunning;
static int original_export(unsigned *) {return (int)0x80101a09u;}
template<typename Function> static Function next_hook(int) {return reinterpret_cast<Function>(original_export);}
static int sceKernelLockMutex(int,int,void *) {return 0;}
static void sceKernelUnlockMutex(int,int) {}
static void sceKernelDelayThread(unsigned) {}
static int has_app() {if(appsPresent>0){--appsPresent;return 1;}return 0;}
static void __sync_add_and_fetch(volatile int *p,int n) {*p+=n;}
static void __sync_sub_and_fetch(volatile int *p,int n) {*p-=n;}
static int fm_promote_prepared(const char *path,const char *titleid) {
  assert(strstr(path,"00000001/package")&&!strcmp(titleid,"TEST00001"));++promotionCalls;return 0;
}
static int extractCalls;
static int fm_extract_native_vpk(uint32_t id,const FmInstallJob *job,const char *stage) {assert(id==42 && job->state==FM_QUEUE_INSTALLING && appsPresent==2 && strstr(stage,"/package"));++extractCalls;return 0;}
static void fm_install_trace(const char *,int) {}
/* EXPORT */
static void request(const char *text) {incoming=text;sent=0;outgoing[0]=0;serve(1);}
int main() {
  _mkdir("queue");_mkdir("queue/00000001");
  remove("queue/00000001/job");remove("queue/00000001/job.bak");remove("queue/00000001/job.tmp");
  uint32_t token=0;
  assert(fm_queue_token("fm-00000001.vpk",&token)&&token==1);
  assert(!fm_queue_token("fm-../00001.vpk",&token));assert(!fm_queue_token("fm-00000001.vpk/more",&token));
  assert(!fm_queue_token("fm-0001.vpk",&token));assert(!fm_queue_token("other.vpk",&token));
  FmInstallJob job={};job.magic=FM_QUEUE_MAGIC;job.version=2;job.token=1;job.task_id=-1;
  strcpy_s(job.titleid,"TEST00001");strcpy_s(job.title,"Test");job.state=FM_QUEUE_QUEUED;job.source_size=5;strcpy_s(job.source_path,"queue/00000001/source.vpk");
  assert(!fm_queue_write(&job));FmInstallJob read={};assert(!fm_queue_read(1,&read)&&read.task_id==-1);
  int fd=sceIoOpen("queue/00000001/source.vpk",SCE_O_WRONLY,0);assert(fd>0);assert(fwrite("abcde",1,5,files[fd])==5);sceIoClose(fd);
  request("HEAD /fm-00000001.vpk HTTP/1.1\r\n\r\n");assert(strstr(outgoing,"200 OK")&&strstr(outgoing,"Content-Length: 5")&&!strstr(outgoing,"abcde"));
  request("GET /fm-00000001.vpk HTTP/1.1\r\n\r\n");assert(strstr(outgoing,"\r\n\r\nabcde"));
  request("GET /fm-00000001.vpk HTTP/1.1\r\nRange: bytes=2-\r\n\r\n");assert(strstr(outgoing,"206 Partial Content")&&strstr(outgoing,"bytes 2-4/5")&&strstr(outgoing,"\r\n\r\ncde"));
  request("GET /fm-00000001.vpk HTTP/1.1\r\nRange: bytes=99-\r\n\r\n");assert(strstr(outgoing,"416 Range"));
  request("GET /../source.vpk HTTP/1.1\r\n\r\n");assert(strstr(outgoing,"404 Not Found"));
  assert(!liveBuffers);failBufferAlloc=true;
  request("HEAD /fm-00000001.vpk HTTP/1.1\r\n\r\n");assert(strstr(outgoing,"200 OK")&&!liveBuffers);
  request("GET /fm-00000001.vpk HTTP/1.1\r\n\r\n");assert(strstr(outgoing,"503 Service Unavailable")&&!liveBuffers);
  failBufferAlloc=false;for(auto f:files)assert(!f);
  job.task_id=42;assert(!fm_queue_write(&job));assert(!fm_queue_read(1,&read)&&read.task_id==42);
  job.task_id=99;failPublish=true;assert(fm_queue_write(&job)<0);assert(!fm_queue_read(1,&read)&&read.task_id==42);
  job.state=FM_QUEUE_DONE;assert(!fm_queue_write(&job));request("GET /fm-00000001.vpk HTTP/1.1\r\n\r\n");assert(strstr(outgoing,"410 Gone"));
  // Exercise the production BGDL callback with a real 32-bit-addressable ID.
  uint32_t *id=(uint32_t *)VirtualAlloc((void *)0x10000000,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
  assert(id);*id=42;unsigned argument=(unsigned)(uintptr_t)id;
  job.state=FM_QUEUE_QUEUED;job.task_id=42;assert(!fm_queue_write(&job));
  FILE *pdb=nullptr;assert(!fopen_s(&pdb,"native-pdb","wb"));
  unsigned char prefix[253]={};fwrite(prefix,1,sizeof(prefix),pdb);fwrite("fm-00000001.vpk",1,16,pdb);fclose(pdb);
  appsPresent=2;assert(!export_file(&argument));assert(promotionCalls==1&&!exportsRunning&&extractCalls==1);
  assert(!fm_queue_read(1,&read)&&read.state==FM_QUEUE_DONE);
  assert(!export_file(&argument)&&promotionCalls==1); // Duplicate completion.
  job.state=FM_QUEUE_QUEUED;job.task_id=43;assert(!fm_queue_write(&job));
  assert((uint32_t)export_file(&argument)==0x80101a09u&&promotionCalls==1); // Another task.
  VirtualFree(id,0,MEM_RELEASE);
  puts("PASS: real queue protocol, isolated jobs, atomic rollback, HEAD/GET, resume, partial I/O and path rejection");
}
