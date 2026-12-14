// GPL-3.0-or-later. Native notification ABI corrections documented by
// Breezyslasher/playstation-shell-companion, vita/plugin/main.cpp:
// Begin reads0x570 bytes, callback0x4e8, cancel question0x4f0.
#include "native_progress.h"
#include "native_queue.h"

#include <psp2/kernel/clib.h>
#include <paf.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/notificationutil.h>
#include <psp2/sysmodule.h>
#include <psp2/appmgr.h>
#include <psp2/io/stat.h>
#include <taihen.h>
#include <stddef.h>
struct NoticeText {
  uint16_t title[63];
  int16_t z0;
  uint16_t sub[63];
  int16_t z1;
};
struct NoticeBegin {
  NoticeText text;
  uint8_t reserved[0x3e8];
  uint32_t callback;
  uint32_t zero;
  uint16_t question[64];
};
static_assert(sizeof(NoticeText) == 0x100, "notification text ABI");
static_assert(offsetof(NoticeBegin, callback) == 0x4e8, "native callback ABI");
static_assert(sizeof(NoticeBegin) == 0x570, "native Begin read size");
static volatile int live;
static bool unavailable, finishing;
static int finishResult;
static uint32_t currentToken;
static volatile int cancelled;
static char title[128];
static char currentTitleId[12];
static uint64_t updated;
static float lastPercent = -1;
// SceNotificationUtil runs for Shell, so its owner lookup normally names Shell
// and has no app icon. Answer only our one-shot lookup for this exact process.
static tai_hook_ref_t ownerRef;
static SceUID ownerHook=-1;
static bool ownerAttempted;
static volatile int ownerGate,ownerPending,ownerObserved,ownerApplied;
static int ownerPid;
static uint64_t ownerStarted;
static char ownerTitle[12];
static int notificationOwner(int appId,uint8_t *status) {
  _tai_hook_user *entry=(_tai_hook_user *)ownerRef;
  _tai_hook_user *next=(_tai_hook_user *)entry->next;
  typedef int (*Original)(int,uint8_t *);
  const int original=((Original)(next?next->func:entry->old))(appId,status);
  if(!status || !ownerPending)return original;
  // Never redirect a real game's lookup, even during our notification window.
  if(original>=0 && status[0x70]==0 && status[0x0c] && sceClibStrncmp((char*)status+0x0c,"NPXS",4))return original;
  if(__sync_lock_test_and_set(&ownerGate,1))return original;
  const bool current=ownerPending && sceKernelGetProcessTimeWide()-ownerStarted<1000000ull;
  if(!current)ownerPending=0;
  __sync_lock_release(&ownerGate);
  if(!current)return original;
  int pid=sceAppMgrGetProcessIdByAppIdForShell(appId);
  ownerPid=pid;ownerObserved=1;
  if(pid<=0 || pid!=sceKernelGetProcessId())return original;
  if(__sync_lock_test_and_set(&ownerGate,1))return original;
  int result=original;
  if(ownerPending && sceKernelGetProcessTimeWide()-ownerStarted<1000000ull) {
    if(original<0)sceClibMemset(status,0,0x80);
    sceClibMemcpy(status+0x0c,ownerTitle,10);
    status[0x70]=0;ownerPending=0;ownerApplied=1;result=0;
  } else ownerPending=0;
  __sync_lock_release(&ownerGate);
  return result;
}
static void prepareOwner(const char *titleid) {
  if(!ownerAttempted) {
    ownerAttempted=true;
    ownerHook=taiHookFunctionImport(&ownerRef,"SceShell",0xA6605D6Fu,0x47958DE5u,(const void*)notificationOwner);
    fm_install_trace("notice-owner-hook",ownerHook);
  }
  if(ownerHook<0)return;
  char path[96],selected[12];SceIoStat st={};
  sceClibSnprintf(path,sizeof(path),"ux0:app/%s/sce_sys/icon0.png",titleid);
  sceClibSnprintf(selected,sizeof(selected),"%s",sceIoGetstat(path,&st)>=0?titleid:"FILEMGR01");
  while(__sync_lock_test_and_set(&ownerGate,1))sceKernelDelayThread(100);
  sceClibMemcpy(ownerTitle,selected,sizeof(ownerTitle));
  ownerStarted=sceKernelGetProcessTimeWide();ownerObserved=ownerApplied=0;ownerPending=1;
  __sync_lock_release(&ownerGate);
}
static void reportOwner() {
  if(ownerObserved) {
    ownerObserved=0;fm_install_trace("notice-owner-pid",ownerPid);
    fm_install_trace("notice-owner-applied",ownerApplied);
  }
}
static void text(uint16_t *out, size_t count, const char *in) {
  paf::wstring wide;
  paf::common::Utf8ToUtf16(in, &wide);
  size_t n = wide.size();
  if (n >= count)
    n = count - 1;
  for (size_t i = 0; i < n; ++i)
    out[i] = (uint16_t)wide.c_str()[i];
  out[n] = 0;
}
static void event(int id) {
  if (id == 0)
    __sync_lock_test_and_set(&cancelled, 1);
}
int fm_native_progress_busy() { return live ? 1 : 0; }
// A taiHEN callback can still be executing after hook release. Keep this small
// resident component for the boot instead of unloading callback code into Shell.
int fm_native_progress_can_unload() { return !live && ownerHook<0; }
int fm_native_progress_matches(uint32_t token) {
  return live && currentToken == token;
}
int fm_native_progress_cancelled() { return cancelled; }
int fm_native_progress_begin(uint32_t token, const char *name, const char *titleid) {
  if (live && finishing)
    fm_native_progress_finish(finishResult);
  if (live)
    return currentToken == token ? 0 : (int)0x80010010;
  if (unavailable)
    return (int)0x80010016;
  if (sceSysmoduleIsLoaded(SCE_SYSMODULE_NOTIFICATION_UTIL) < 0) {
    int r = sceSysmoduleLoadModule(SCE_SYSMODULE_NOTIFICATION_UTIL);
    fm_install_trace("progress-load-module", r);
    if (r < 0) {
      unavailable = true;
      return r;
    }
  }
  NoticeBegin p = {};
  text(p.text.title, 63, name);
  text(p.text.sub, 63, "Preparando instalação...");
  text(p.question, 64, "Cancelar processamento?");
  p.callback = (uint32_t)(uintptr_t)&event;
  prepareOwner(titleid);
  int r = sceNotificationUtilProgressBegin(
      reinterpret_cast<SceNotificationUtilProgressInitParam *>(&p));
  fm_install_trace("progress-native-begin", r);
  if (r < 0) {
    ownerPending=0;
    unavailable = true;
    return r;
  }
  live = true;
  currentToken = token;
  cancelled = 0;
  lastPercent = -1;
  updated = 0;
  sceClibSnprintf(title, sizeof(title), "%s", name);
  sceClibSnprintf(currentTitleId, sizeof(currentTitleId), "%s", titleid);
  return 0;
}
int fm_native_status_notice(const char *titleid,const char *name,const char *message) {
  // ProgressFinish owns the terminal notice for this exact app. Other apps
  // (for example a concurrent native download) retain their own notification.
  if(live && !sceClibStrcmp(currentTitleId,titleid))return 0;
  if(sceSysmoduleIsLoaded(SCE_SYSMODULE_NOTIFICATION_UTIL)<0) {
    int r=sceSysmoduleLoadModule(SCE_SYSMODULE_NOTIFICATION_UTIL);
    if(r<0){fm_install_trace("notice-load-module",r);return r;}
  }
  // The public API requires a zero-filled0x410-byte UTF-16 input packet.
  // It creates the supported user-text event, without guessed LSDB message IDs.
  uint16_t packet[0x410/sizeof(uint16_t)]={};
  paf::string literal=name;literal+="\n";literal+=message;
  text(packet,0x200,literal.c_str());
  prepareOwner(titleid);
  int r=sceNotificationUtilSendNotification(packet);
  fm_install_trace("literal-notification",r);
  return r;
}
int fm_native_progress_update(float percent, const char *stage) {
  reportOwner();
  if (!live)
    return (int)0x80010016;
  uint64_t now = sceKernelGetProcessTimeWide();
  if (percent < 0)
    percent = 0;
  if (percent > 100)
    percent = 100;
  if (percent == lastPercent && now - updated < 1000000)
    return 0;
  SceNotificationUtilProgressUpdateParam p = {};
  text(p.notificationText, 63, title);
  text(p.notificationSubText, 63, stage);
  p.targetProgress = percent;
  int r = sceNotificationUtilProgressUpdate(&p);
  if (r < 0)
    fm_install_trace("progress-native-update", r);
  updated = now;
  lastPercent = percent;
  return r;
}
int fm_native_progress_finish(int result) {
  reportOwner();
  if (!live)
    return 0;
  finishing = true;
  finishResult = result;
  SceNotificationUtilProgressFinishParam p = {};
  text(p.notificationText, 63, title);
  text(p.notificationSubText, 63,
       result >= 0 ? "Instalação concluída" : "Processamento interrompido");
  int r = sceNotificationUtilProgressFinish(&p);
  fm_install_trace("progress-native-finish", r);
  if (r >= 0) {
    live = false;
    cancelled = 0;
    finishing = false;
  }
  return r;
}
