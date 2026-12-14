#include <sdk_compat.h>
#include <paf.h>
#include <psp2/appmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <string.h>
#include "app_lifecycle.h"
#include "ftp.h"
#include "video_player.h"
#include "preview_menu.h"
#include "qr_menu.h"
#include "core/memory_budget.h"

extern "C" int sceAppMgrGetStatusByName(const char *, void *);
static SceUID gate = -1, observer = -1;
static volatile int running = 0, active = 0;
static volatile unsigned epoch = 0;
static bool ftpWanted = false;
static char appName[32] = "FILEMGR01";
static paf::inputdevice::pad::DeviceHandler previousPad = NULL;

static void FilterPad(paf::inputdevice::pad::Data *data) {
    if (fm_proto_foreground()) { if (previousPad) previousPad(data); return; }
    data->paddata = 0;
    data->lx = data->ly = data->rx = data->ry = 128;
}

extern "C" int fm_proto_foreground(void) { return FM_NATIVE_PROFILE ? __atomic_load_n(&active, __ATOMIC_ACQUIRE) : 1; }
extern "C" unsigned fm_proto_epoch(void) { return __atomic_load_n(&epoch, __ATOMIC_ACQUIRE); }
extern "C" int fm_proto_lock(void) {
    if (gate >= 0) sceKernelLockMutex(gate, 1, NULL);
    return 0;
}
extern "C" void fm_proto_unlock(int *) { if (gate >= 0) sceKernelUnlockMutex(gate, 1); }
extern "C" void fm_proto_log(const char *event, int value) {
    static volatile int rotating=0;
    SceIoStat stat={};
    const char *log="ux0:data/FileManager/lifecycle.log";
    if(sceIoGetstat(log,&stat)>=0 && stat.st_size>256*1024 &&
        __sync_bool_compare_and_swap(&rotating,0,1)){
        sceIoRemove("ux0:data/FileManager/lifecycle.previous.log");
        sceIoRename(log,"ux0:data/FileManager/lifecycle.previous.log");
        __sync_lock_release(&rotating);
    }
    char line[200];
    int n = snprintf(line, sizeof(line), "%llu %s 0x%08x\n",
        (unsigned long long)sceKernelGetSystemTimeWide(), event, (unsigned)value);
    SceUID fd = sceIoOpen("ux0:data/FileManager/lifecycle.log",
        SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd >= 0) { if (n > 0) sceIoWrite(fd, line, n < (int)sizeof(line) ? n : sizeof(line)-1); sceIoClose(fd); }
}

/* Observe only. Never consume the event queue used by ScePaf. */
static int Observe(SceSize, void *) {
    int lastError = 0;uint64_t nextStatusSample=0;
    while (__atomic_load_n(&running, __ATOMIC_ACQUIRE)) {
        unsigned status[32] = {};
        int result = sceAppMgrGetStatusByName(appName, status);
        // ABI is 128 bytes; is_active is at 0x38, is_running at 0x3c.
        bool visible = result >= 0 && status[0x38 / 4] != 0;
        if (result < 0 && result != lastError) fm_proto_log("status-error", result);
        lastError = result;
        const uint64_t sampleNow=sceKernelGetSystemTimeWide();
        if(sampleNow>=nextStatusSample){
            nextStatusSample=sampleNow+10000000ULL;
            SceAppMgrAppState state={};int stateResult=_sceAppMgrGetAppState(&state,sizeof(state),1);
            fm_proto_log("app-state-query",stateResult);
            if(stateResult>=0){fm_proto_log("system-ui-overlaid",state.isSystemUiOverlaid);fm_proto_log("pending-system-events",state.systemEventNum);}
            if(result>=0)for(unsigned group=0;group<4;++group){char fields[128];unsigned at=group*8;
                snprintf(fields,sizeof(fields),"app-status[%u] %08x %08x %08x %08x %08x %08x %08x",at,status[at],status[at+1],status[at+2],status[at+3],status[at+4],status[at+5],status[at+6]);
                fm_proto_log(fields,status[at+7]);
            }
        }
        {
            FM_PROTO_GUARD;
            if ((int)visible != fm_proto_foreground()) {
                if (!visible) {
                    __atomic_store_n(&active, 0, __ATOMIC_RELEASE);
                    __atomic_add_fetch(&epoch, 1, __ATOMIC_ACQ_REL);
                    // A very short return may not have rendered a UI tick yet.
                    // Preserve pending restart intent through that second exit.
                    ftpWanted = ftpWanted || ftp::IsRunning();
                    fm_proto_log("background-services-begin",0);
                    QrMenu::PrototypeBackground(true);fm_proto_log("background-camera-done",0);
                    fm_proto_music_background(1);fm_proto_log("background-music-done",0);
                    VideoPlayer::PrototypeBackground(true);fm_proto_log("background-video-done",0);
                    if (ftpWanted) fm_proto_ftp_suspend();fm_proto_log("background-ftp-done",0);
                    fm_proto_log("background", 0);
                } else {
                    // Resume is performed by the real UI thread on its next tick.
                    __atomic_store_n(&active, 1, __ATOMIC_RELEASE);
                    __atomic_add_fetch(&epoch, 1, __ATOMIC_ACQ_REL);
                    fm_proto_log("foreground", 1);
                }
            }
            // Decoder can become ready asynchronously after a deactivation.
            if (!visible) VideoPlayer::PrototypeBackground(true);
        }
        sceKernelDelayThread(50000);
    }
    return 0;
}

extern "C" void fm_proto_tick(void *) {
    FM_PROTO_GUARD;
    static bool inputFiltersInstalled = false;
    if (!inputFiltersInstalled) {
        previousPad = paf::inputdevice::pad::SetDeviceHandler(FilterPad);
        // The reconstructed touchscreen handler header describes Data*, but
        // the real export takes DataList*. Do not call that mismatched ABI.
        // Native PAF touch routing stays intact; our raw touch pollers check
        // foreground before reading samples.
        inputFiltersInstalled = true;
    }
    if (!fm_proto_foreground()) return;
    static unsigned resumed = ~0u;
    unsigned current = fm_proto_epoch();
    if (resumed != current) {
        resumed = current;
        QrMenu::PrototypeBackground(false);
        fm_proto_music_background(0);
        VideoPlayer::PrototypeBackground(false);
        if (ftpWanted) {
            ftpWanted = false;
            fm_proto_log("ftp-restart", ftp::Start());
        }
        SceAppMgrBudgetInfo info = {};
        info.size = sizeof(info);
        int result = sceAppMgrGetBudgetInfo(&info);
        fm_proto_log("budget-result", result);
        if (result >= 0) {
            fm_proto_log("budget-mode", info.app_mode);
            fm_proto_log("total-main-bytes", info.total_user_rw_mem);
            fm_proto_log("total-phycont-bytes", info.total_phycont_mem);
            fm_proto_log("free-main-bytes", info.free_user_rw);
            fm_proto_log("free-cdram-bytes", info.free_cdram_mem);
            fm_proto_log("free-phycont-bytes", info.free_phycont_mem);
        }
    }
    PreviewMenu::PrototypeTick();
    static uint64_t sampleAt=0;uint64_t now=sceKernelGetSystemTimeWide();
    if(now-sampleAt>=10000000ULL){sampleAt=now;fm_memory_sample("runtime-budget");}
}

extern "C" void fm_proto_start(void) {
#if !FM_NATIVE_PROFILE
    return;
#endif
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir("ux0:data/FileManager", 0777);
    gate = sceKernelCreateMutex("FMNative::Services", SCE_KERNEL_MUTEX_ATTR_RECURSIVE, 0, NULL);
    if (gate < 0) { fm_proto_log("mutex-failed", gate); return; }
    char name[32] = {};
    if (sceAppMgrGetNameById(sceKernelGetProcessId(), name) >= 0 && name[0]) {
        memcpy(appName, name, sizeof(appName));
        appName[sizeof(appName)-1] = 0;
    }
    __atomic_store_n(&running, 1, __ATOMIC_RELEASE);
    observer = sceKernelCreateThread("FMNative::Lifecycle", Observe,
        0x10000100, 0x8000, 0, 0x00080000, NULL);
    if (observer < 0) { running = 0; fm_proto_log("observer-failed", observer); return; }
    int result = sceKernelStartThread(observer, 0, NULL);
    if (result < 0) { running = 0; sceKernelDeleteThread(observer); observer = -1; }
    fm_proto_log("observer-start", result);
    paf::common::MainThreadCallList::Register(fm_proto_tick, NULL);
}
extern "C" void fm_proto_stop(void) {
#if !FM_NATIVE_PROFILE
    return;
#endif
    __atomic_store_n(&running, 0, __ATOMIC_RELEASE);
    if (observer >= 0) { sceKernelWaitThreadEnd(observer, NULL, NULL); sceKernelDeleteThread(observer); observer = -1; }
    paf::common::MainThreadCallList::Unregister(fm_proto_tick, NULL);
    // Keep gate valid until process exit: destructors may still enter services.
}

#if FM_NATIVE_PROFILE
extern "C" SceUID __real_sceKernelCreateThread(const char *, SceKernelThreadEntry, int,
    SceSize, SceUInt, int, const SceKernelThreadOptParam *);
extern "C" SceUID __wrap_sceKernelCreateThread(const char *name, SceKernelThreadEntry entry,
    int priority, SceSize stack, SceUInt attr, int, const SceKernelThreadOptParam *opt) {
    const bool audio=name&&!strncmp(name,"PgeAudioThread",14);
    if(priority<0x10000000)priority=audio?0x100000f0:0x10000100;
    SceUID result=__real_sceKernelCreateThread(name,entry,priority,stack,attr,0x00080000,opt);
    if(result<0&&audio&&priority!=0x10000100){fm_proto_log("audio-priority-fallback",result);result=__real_sceKernelCreateThread(name,entry,0x10000100,stack,attr,0x00080000,opt);}
    return result;
}
#endif

extern "C" unsigned fm_memory_surface_free(void) {
    auto *pool=paf::gutil::GetDefaultSurfacePool();
    return pool ? (unsigned)pool->GetFreeSize() : 0;
}
extern "C" int fm_memory_can_load(unsigned long long required) {
    auto *heap=static_cast<paf::memory::HeapAllocator *>(GetGlobalHeapAllocator());
    if(!heap || !fm_memory_fits(heap->GetFreeSize(),FM_MEMORY_PAF_RESERVE,64u*1024u))return 0;
    if(!fm_memory_fits(fm_memory_surface_free(),FM_MEMORY_SURFACE_RESERVE,required))return 0;
    SceAppMgrBudgetInfo info={};info.size=sizeof(info);
    if(sceAppMgrGetBudgetInfo(&info)>=0 && info.free_user_rw<FM_MEMORY_MAIN_RESERVE)return 0;
    return 1;
}
extern "C" void fm_memory_sample(const char *reason) {
    auto *heap=static_cast<paf::memory::HeapAllocator *>(GetGlobalHeapAllocator());
    fm_proto_log(reason,0);
    if(heap)fm_proto_log("free-paf-bytes",heap->GetFreeSize());
    fm_proto_log("free-surface-bytes",fm_memory_surface_free());
    SceAppMgrBudgetInfo info={};info.size=sizeof(info);
    if(sceAppMgrGetBudgetInfo(&info)>=0){
        fm_proto_log("free-main-bytes",info.free_user_rw);
        fm_proto_log("free-phycont-bytes",info.free_phycont_mem);
    }
}
