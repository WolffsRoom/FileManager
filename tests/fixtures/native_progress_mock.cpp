#include <cassert>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <string>
#include <cstring>
namespace paf {using string=std::string;using wstring=std::wstring;namespace common {static void Utf8ToUtf16(const char*in,wstring*out){out->clear();while(*in)out->push_back((unsigned char)*in++);}}}
#define sceClibSnprintf snprintf
#define sceClibStrcmp strcmp
#define sceClibStrncmp strncmp
#define sceClibMemset memset
#define sceClibMemcpy memcpy
#define SCE_SYSMODULE_NOTIFICATION_UTIL 1
struct Text {uint16_t title[63];int16_t z0;uint16_t sub[63];int16_t z1;};
struct SceNotificationUtilProgressInitParam {unsigned char data[0x4f0];};
struct SceNotificationUtilProgressUpdateParam {uint16_t notificationText[63];int16_t z0;uint16_t notificationSubText[63];int16_t z1;float targetProgress;char reserved[0x38];};
struct SceNotificationUtilProgressFinishParam {uint16_t notificationText[63];int16_t z0;uint16_t notificationSubText[63];int16_t z1;char path[0x3e8];};
static int begins,updates,ends,failBegin,failFinish;static float percent;static uint64_t now=2000000;
typedef int SceUID;typedef uintptr_t tai_hook_ref_t;
struct _tai_hook_user {void *next,*func,*old;};
struct SceIoStat {int unused;};
static bool appExists=true,realGame;static int mappedPid=100,statusResult;
static int sceIoGetstat(const char*,SceIoStat*){return appExists?0:-1;}
static int sceAppMgrGetProcessIdByAppIdForShell(int){return mappedPid;}
static int sceKernelGetProcessId(){return 100;}
static int originalStatus(int,uint8_t *status){memset(status,0,128);strcpy((char*)status+12,realGame?"GAME00001":"NPXS19999");return statusResult;}
static int taiHookFunctionImport(tai_hook_ref_t *ref,const char *module,uint32_t lib,uint32_t nid,const void*){assert(!strcmp(module,"SceShell")&&lib==0xA6605D6F&&nid==0x47958DE5);static _tai_hook_user entry={nullptr,nullptr,(void*)originalStatus};*ref=(uintptr_t)&entry;return 55;}
static int sceKernelDelayThread(int){return 0;}
static void __sync_lock_release(volatile int*p){*p=0;}
static int notices;static std::u16string notice;
static int sceNotificationUtilSendNotification(const uint16_t *p){++notices;notice.clear();for(int i=0;i<512&&p[i];++i)notice.push_back((char16_t)p[i]);assert(notice.size()<512);for(int i=512;i<520;++i)assert(!p[i]);return 0;}
static int sceSysmoduleIsLoaded(int){return 0;}static int sceSysmoduleLoadModule(int){return 0;}
static uint64_t sceKernelGetProcessTimeWide(){return now;}
static int __sync_lock_test_and_set(volatile int*p,int v){int old=*p;*p=v;return old;}
static void fm_install_trace(const char*,int){}
static int sceNotificationUtilProgressBegin(SceNotificationUtilProgressInitParam*p){++begins;const unsigned char*b=(const unsigned char*)p;assert(*(const uint32_t*)(b+0x4e8));assert(*(const uint32_t*)(b+0x4ec)==0);assert(*(const uint16_t*)(b+0x4f0)=='C');return failBegin?-7:0;}
static int sceNotificationUtilProgressUpdate(SceNotificationUtilProgressUpdateParam*p){++updates;percent=p->targetProgress;assert(percent>=0&&percent<=100&&p->z0==0&&p->z1==0);return 0;}
static int sceNotificationUtilProgressFinish(SceNotificationUtilProgressFinishParam*p){++ends;assert(p->path[0]==0);return failFinish?-8:0;}
extern "C" int fm_native_progress_finish(int);
/* PRODUCTION */
int main(){assert(fm_native_progress_can_unload());assert(!fm_native_progress_begin(1,"App","TEST00001"));assert(begins==1&&fm_native_progress_busy());assert(!fm_native_progress_begin(1,"App","TEST00001")&&begins==1);assert(fm_native_progress_begin(2,"Other","OTHER0001")<0);
uint8_t status[128];assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"TEST00001"));
assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"NPXS19999")); // One shot.
prepareOwner("TEST00001");mappedPid=101;assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"NPXS19999"));mappedPid=100;
realGame=true;assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"GAME00001"));realGame=false;
assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"TEST00001")); // Only the calling Shell process.
prepareOwner("TEST00001");now+=1000000;assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"NPXS19999")); // Expired.
prepareOwner("TEST00001");now+=0x100000000ull;assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"NPXS19999")); // Expiry cannot revive at the32-bit clock wrap.
appExists=false;prepareOwner("NEWAPP001");assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"FILEMGR01"));appExists=true;
prepareOwner("TEST00001");statusResult=-9;assert(!notificationOwner(42,status)&&!strcmp((char*)status+12,"TEST00001")&&!status[112]);statusResult=0;
assert(!fm_native_status_notice("TEST00001","App","Installed")&&!notices); // Progress owner emits only ProgressFinish.
assert(!fm_native_status_notice("OTHER0001","Other","Installed")&&notices==1&&notice==u"Other\nInstalled"); // Other apps are not suppressed.
assert(!fm_native_progress_update(25,"Working")&&percent==25);int count=updates;assert(!fm_native_progress_update(25,"Working")&&updates==count);now+=1000001;fm_native_progress_update(25,"Working");assert(updates==count+1);
event(0);assert(fm_native_progress_cancelled());failFinish=1;assert(fm_native_progress_finish(-1)<0&&fm_native_progress_busy());assert(fm_native_progress_begin(2,"Other","OTHER0001")<0);failFinish=0;assert(!fm_native_progress_begin(2,"Other","OTHER0001")&&fm_native_progress_matches(2)&&!fm_native_progress_cancelled());assert(!fm_native_progress_finish(0)&&!fm_native_progress_busy());
failBegin=1;assert(fm_native_progress_begin(3,"Fail","TEST00001")<0&&!fm_native_progress_busy());
assert(!fm_native_status_notice("TEST00001","App","Installed")&&notices==2&&notice==u"App\nInstalled"); // Fallback is explicit text, no LSDB message template.
std::string longTitle(700,'x');assert(!fm_native_status_notice("TEST00001",longTitle.c_str(),"Done")&&notice.size()==511);
assert(!fm_native_progress_can_unload()); // A live hook keeps callback code resident for this boot.
puts("PASS: native notification ABI/lifecycle; literal-text fallback and per-app progress deduplication");}
