#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <string>
typedef int SceUID;
#define FM_BG_DIR "service"
#define FM_BG_READY "ready"
#define FM_BG_MODULE "helper_v5"
#define FM_BG_READY_TAG "FMBackgroundInstaller5"
#define SCE_O_RDONLY 0
#define SCE_ERROR_ERRNO_ENOENT 0x80010002u
static int elapsed,replyAfter=200000,loadResult,pidResult,loads;
static bool ready,resident,wrongReply;
#define FM_QUEUE_ROOT "queue"
#define FM_QUEUE_QUEUED 1
#define FM_QUEUE_INSTALLING 2
struct FmInstallJob {unsigned state;};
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
static int sceIoRemove(const char*) {ready=false;return (int)SCE_ERROR_ERRNO_ENOENT;}
static int sceAppMgrGetIdByName(SceUID *pid,const char*) {*pid=100;return pidResult;}
static int taiLoadStartModuleForPid(int pid,const char *path,int,void*,int) {
  assert(pid==100&&!strcmp(path,FM_BG_MODULE));++loads;return loadResult;
}
static int sceIoOpen(const char*,int,int) {return ready?1:-2;}
static int sceIoRead(int,void *out,int) {const char *text=wrongReply?"old":FM_BG_READY_TAG;memcpy(out,text,strlen(text));return (int)strlen(text);}
static int sceIoClose(int) {return 0;}
static void sceKernelDelayThread(int delay) {elapsed+=delay;if((resident||loads>0)&&elapsed>=replyAfter)ready=true;}
static int __sync_lock_test_and_set(volatile int *p,int value) {int old=*p;*p=value;return old;}
static void __sync_lock_release(volatile int *p) {*p=0;}
/* PRODUCTION */
static void reset() {elapsed=loads=loadResult=pidResult=0;ready=resident=wrongReply=false;replyAfter=200000;}
int main() {
  reset();assert(!EnsureBackgroundInstaller());assert(loads==1&&elapsed==600000);
  reset();resident=true;assert(!EnsureBackgroundInstaller());assert(loads==0&&elapsed==200000);
  ready=true;elapsed=0;assert(!EnsureBackgroundInstaller());assert(loads==0&&elapsed==200000);
  reset();resident=true;wrongReply=true;loadResult=-17;
  assert(EnsureBackgroundInstaller()==-17&&loads==1&&elapsed==3500000);
  reset();pidResult=-19;assert(EnsureBackgroundInstaller()==-19&&loads==0);
  reset();assert(!EnsureBackgroundInstaller()); // Early errors release the startup guard.
  names={"00000000","00000001"};states={3,4};closed=0;
  assert(!BackgroundQueuePending()&&closed==1); // Completed/error history cannot trigger Shell injection.
  states[1]=FM_QUEUE_QUEUED;assert(BackgroundQueuePending()&&closed==2);
  states[1]=FM_QUEUE_INSTALLING;assert(BackgroundQueuePending());
  states[1]=0;assert(!BackgroundQueuePending()); // Incomplete preparation has no registered task.
  states[1]=-1;assert(!BackgroundQueuePending());directoryResult=-1;assert(!BackgroundQueuePending());
  puts("PASS: fresh resident reply reuses service, stale replies rejected, one cold load and startup guard released");
}
