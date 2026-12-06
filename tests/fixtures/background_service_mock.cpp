#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
typedef int SceUID;
#define FM_BG_DIR "service"
#define FM_BG_READY "ready"
#define FM_BG_MODULE "helper_v5"
#define FM_BG_READY_TAG "FMBackgroundInstaller5"
#define SCE_O_RDONLY 0
#define SCE_ERROR_ERRNO_ENOENT 0x80010002u
static int elapsed,replyAfter=200000,loadResult,pidResult,loads;
static bool ready,resident,wrongReply;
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
  puts("PASS: fresh resident reply reuses service, stale replies rejected, one cold load and startup guard released");
}
