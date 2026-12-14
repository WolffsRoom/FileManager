#include <cassert>
#include <cstdio>
#define sceClibSnprintf snprintf
#include <cstdlib>
#include <cstring>
#include <direct.h>
#include <sys/stat.h>
#include "core/local_install.h"
#define SCE_O_RDONLY 0
#define SCE_O_WRONLY 1
#define SCE_O_CREAT 2
#define SCE_O_TRUNC 4
#define SCE_O_EXCL 8
#define SCE_SEEK_SET SEEK_SET
#define SCE_SEEK_END SEEK_END
#define sceClibStrnlen strnlen
#define sceClibStrncmp strncmp
#define sceClibStrcmp strcmp
typedef int SceUID;
struct SceIoStat {int64_t st_size;};
static FILE* handles[16];
static int live,running=1,mode,output=-1,removed,originalWrites;
static uint64_t readOutput,clockTime;
static const char *map(const char*p){return !strcmp(p,"ux0:Downloads/test.vpk")?"a.zip":p;}
static int sceIoOpen(const char*p,int flags,int){
 if(flags&SCE_O_WRONLY)assert(strcmp(p,"ux0:Downloads/test.vpk"));
 if((flags&SCE_O_EXCL)){FILE*f=nullptr;if(!fopen_s(&f,map(p),"rb")){fclose(f);return -17;}}
 for(int fd=1;fd<16;++fd)if(!handles[fd]){if(fopen_s(&handles[fd],map(p),(flags&SCE_O_WRONLY)?"wb":"rb"))return -2;if(flags&SCE_O_EXCL)output=fd;return fd;}return -1;
}
static int sceIoRead(int fd,void*p,size_t n){
 if(mode==2&&output>0&&fd!=output)return -71;
 // Force short reads; proof adapter and resident copy both must handle them.
 if(n>8191)n=8191;return (int)fread(p,1,n,handles[fd]);
}
static int sceIoWrite(int fd,const void*p,size_t n){
 if(fd==output&&mode==3)return 0;
 if(n>1973)n=1973;return (int)fwrite(p,1,n,handles[fd]);
}
static int64_t sceIoLseek(int fd,int64_t pos,int whence){return _fseeki64(handles[fd],pos,whence)?-1:_ftelli64(handles[fd]);}
static int sceIoClose(int fd){int result=fclose(handles[fd]);handles[fd]=nullptr;if(fd==output){output=-1;if(mode==4)return -72;}return result;}
static int sceIoRemove(const char*p){assert(strcmp(p,"ux0:Downloads/test.vpk")&&strcmp(p,"a.zip"));++removed;return remove(p);}
static int sceIoGetstat(const char*p,SceIoStat*s){struct _stat64 st;if(_stat64(map(p),&st))return -2;s->st_size=st.st_size;return 0;}
static uint64_t sceKernelGetProcessTimeWide(){return clockTime+=1000;}
static void sceKernelDelayThread(int){}
static int fm_native_progress_cancelled(){return mode==5;}
static void fm_native_progress_update(float p,const char*){assert(p>=0&&p<=40);}
static void fm_install_trace(const char*,int){}
extern "C" void* sce_paf_malloc(size_t n){void*p=malloc(n);if(p)++live;return p;}
extern "C" void sce_paf_free(void*p){if(p){--live;free(p);}}
extern "C" void* sce_paf_memalign(size_t,size_t n){return mode==6?nullptr:sce_paf_malloc(n);}
void fm_queue_path(char*p,size_t n,uint32_t,const char*leaf){snprintf(p,n,"queue/%s",leaf);}
/* PROOF */
/* SNAPSHOT */
static void reset(FmInstallJob&j){
 mode=0;running=1;removed=0;output=-1;remove("queue/source.vpk");
 j={};j.token=1;j.task_id=FM_LOCAL_SOURCE_TASK_ID;strcpy(j.source_path,"ux0:Downloads/test.vpk");
 FmSourceProof proof={};assert(!fm_source_proof_file(j.source_path,&proof,sce_paf_malloc,sce_paf_free));j.source_size=proof.size;
 assert(!fm_queue_write_proof(1,&proof));
}
int main(){_mkdir("queue");FmInstallJob job;
 reset(job);assert(!snapshot(nullptr,&job)&&!live&&!removed);
 FmSourceProof a={},b={};assert(!fm_source_proof_file(job.source_path,&a,malloc,free));assert(!fm_source_proof_file("queue/source.vpk",&b,malloc,free)&&fm_source_proof_equal(&a,&b));
 // An existing snapshot must never be overwritten.
 assert(snapshot(nullptr,&job)==-17&&!removed&&!live);
 for(int fault=2;fault<=6;++fault){reset(job);mode=fault;assert(snapshot(nullptr,&job)<0&&removed==1&&!live);FILE*f=nullptr;assert(fopen_s(&f,"queue/source.vpk","rb"));assert(!fopen_s(&f,"a.zip","rb"));fclose(f);for(int i=1;i<16;++i)assert(!handles[i]);}
 reset(job);FmSourceProof different={};assert(!fm_source_proof_file("b.zip",&different,malloc,free));assert(!fm_queue_write_proof(1,&different));assert(snapshot(nullptr,&job)<0&&!removed&&!live);
 reset(job);running=0;assert(snapshot(nullptr,&job)<0&&removed==1&&!live);
 puts("PASS: real resident snapshot with ZIP proof; partial I/O, source replacement, cancellation, allocation/read/write/close failures; original preserved");
}
