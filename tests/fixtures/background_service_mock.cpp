#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
typedef int SceUID;
#define FM_BG_DIR "service"
#define FM_BG_READY "ready"
#define FM_BG_MODULE "helper_v9"
#define FM_BG_READY_TAG "FMBackgroundInstaller9-Async2"
#define FM_BG_READY_TAG_LEGACY "FMBackgroundInstaller9"
#define SCE_O_RDONLY 0
#define SCE_ERROR_ERRNO_ENOENT 0x80010002u
static int elapsed,replyAfter=200000,loadResult,pidResult,loads;
static bool ready,resident,wrongReply;
static bool previousReady,previousResident,wrongPrevious;
static bool s_residentSnapshot,legacy9,async1;
#define FM_QUEUE_ROOT "queue"
#define FM_QUEUE_PREPARING 0
#define FM_QUEUE_DONE 3
#define FM_QUEUE_ERROR 4
#define FM_QUEUE_QUEUED 1
#define FM_QUEUE_INSTALLING 2
#define FM_QUEUE_READY 5
#define FM_QUEUE_PROMOTING 6
struct FmInstallJob {unsigned state;};
struct SceIoStat {int st_size;};
static bool cleaned=true;
static void fm_queue_path(char *out,unsigned,uint32_t,const char*){strcpy(out,"cleaned");}
static int sceIoGetstat(const char*,SceIoStat *st){st->st_size=1;return cleaned?0:-1;}
struct SceIoDirent {char d_name[256];};
static std::vector<std::string> names;
static std::vector<int> states;
static unsigned nextEntry;
static int directoryResult=1,closed;
static int sceIoDopen(const char *p){assert(!strcmp(p,FM_QUEUE_ROOT));nextEntry=0;return directoryResult;}
static int sceIoDread(int,SceIoDirent *item){if(nextEntry==names.size())return 0;strcpy(item->d_name,names[nextEntry++].c_str());return 1;}
static int sceIoDclose(int){++closed;return 0;}
static int fm_queue_token(const char *p,uint32_t *token){return strlen(p)==15 && sscanf(p,"fm-%8x.vpk",token)==1;}
static int fm_queue_read(uint32_t token,FmInstallJob *job){if(token>=states.size()||states[token]<0)return -1;job->state=states[token];return 0;}
static void BackgroundInstallLog(const char*,int32_t) {}
static int sceIoMkdir(const char*,int) {return 0;}
static int sceIoRemove(const char *path) {
 if(!strcmp(path,"service/bginstall-v8.ready"))previousReady=false;
 else {assert(!strcmp(path,FM_BG_READY));ready=false;}
 return (int)SCE_ERROR_ERRNO_ENOENT;
}
static int sceAppMgrGetIdByName(SceUID *pid,const char*) {*pid=100;return pidResult;}
static int taiLoadStartModuleForPid(int pid,const char *path,int,void*,int) {
  assert(pid==100&&!strcmp(path,FM_BG_MODULE));++loads;return loadResult;
}
static int sceIoOpen(const char *path,int,int) {
 if(!strcmp(path,"service/bginstall-v8.ready"))return previousReady?8:-2;
 assert(!strcmp(path,FM_BG_READY));return ready?1:-2;
}
static int sceIoRead(int fd,void *out,int) {const char *text=fd==8?(wrongPrevious?"FMBackgroundInstaller7":"FMBackgroundInstaller8"):(wrongReply?"old":legacy9?FM_BG_READY_TAG_LEGACY:async1?"FMBackgroundInstaller9-Async1":FM_BG_READY_TAG);memcpy(out,text,strlen(text));return (int)strlen(text);}
static int sceIoClose(int) {return 0;}
static void sceKernelDelayThread(int delay) {elapsed+=delay;if((resident||loads>0)&&elapsed>=replyAfter)ready=true;if(previousResident)previousReady=true;}
static int __sync_lock_test_and_set(volatile int *p,int value) {int old=*p;*p=value;return old;}
static void __sync_lock_release(volatile int *p) {*p=0;}
/* PRODUCTION */
static void reset() {elapsed=loads=loadResult=pidResult=0;ready=resident=wrongReply=previousReady=previousResident=wrongPrevious=legacy9=async1=false;s_residentSnapshot=true;replyAfter=200000;}
int main() {
  reset();assert(!EnsureBackgroundInstaller());assert(loads==1&&elapsed==1100000&&s_residentSnapshot);
  reset();resident=true;assert(!EnsureBackgroundInstaller());assert(loads==0&&elapsed==200000);
  ready=true;elapsed=0;assert(!EnsureBackgroundInstaller());assert(loads==0&&elapsed==200000);
  reset();resident=true;wrongReply=true;loadResult=-17;
  assert(EnsureBackgroundInstaller()==-17&&loads==1&&elapsed==4000000);
  reset();previousResident=true;assert((uint32_t)EnsureBackgroundInstaller()==0x80010010u&&loads==0&&elapsed==600000&&!s_residentSnapshot);
  reset();resident=legacy9=true;assert((uint32_t)EnsureBackgroundInstaller()==0x80010010u&&loads==0&&!s_residentSnapshot);
  reset();resident=async1=true;assert((uint32_t)EnsureBackgroundInstaller()==0x80010010u&&loads==0&&!s_residentSnapshot);
  reset();previousReady=true;assert(!EnsureBackgroundInstaller()&&loads==1); // Stale v8 marker is not ownership.
  reset();resident=previousResident=true;assert(!EnsureBackgroundInstaller()&&loads==0&&elapsed==200000); // Prefer v9.
  reset();previousResident=wrongPrevious=true;assert(!EnsureBackgroundInstaller()&&loads==1); // v7 cannot consume v8 jobs.
  reset();pidResult=-19;assert(EnsureBackgroundInstaller()==-19&&loads==0);
  reset();assert(!EnsureBackgroundInstaller()); // Early errors release the startup guard.
  names={"00000000","00000001"};states={3,4};closed=0;
  assert(!BackgroundQueuePending()&&closed==1); // Completed/error history cannot trigger Shell injection.
  states[1]=FM_QUEUE_QUEUED;assert(BackgroundQueuePending()&&closed==2);
  states[1]=FM_QUEUE_INSTALLING;assert(BackgroundQueuePending());
  states[1]=FM_QUEUE_READY;assert(BackgroundQueuePending());
  states[1]=FM_QUEUE_PROMOTING;assert(BackgroundQueuePending());
  states[1]=0;assert(BackgroundQueuePending()); // Interrupted preparation must recover.
  states[1]=4;cleaned=false;assert(BackgroundQueuePending());cleaned=true;
  states[1]=-1;assert(!BackgroundQueuePending());directoryResult=-1;assert(!BackgroundQueuePending());
  puts("PASS: fresh resident reply reuses service, stale replies rejected, one cold load and startup guard released");
}
