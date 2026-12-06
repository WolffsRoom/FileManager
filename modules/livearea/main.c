/* File Manager LiveArea bridge, GPL-3.0-or-later.
 * Firmware ABI research: VitaSDK and VitaHomebrewUpdate (zm2283145).
 * This bridge owns only FILEMGR01's search/reload entries. Update downloads
 * remain handled by the separately installed VitaHomebrewUpdate service.
 */
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <taihen.h>
#include <stdint.h>
#include <stddef.h>

void *memset(void *dst,int value,size_t size) { return sceClibMemset(dst,value,size); }
SceUID __real_sceIoOpen(const char *,int,SceMode);
int __real_sceIoWrite(SceUID,const void *,SceSize);
int __real_sceIoClose(SceUID);
SceUID __wrap_sceIoOpen(const char *path,int flags,SceMode mode) { return __real_sceIoOpen(path,flags,mode); }
int __wrap_sceIoWrite(SceUID fd,const void *data,SceSize size) { return __real_sceIoWrite(fd,data,size); }
int __wrap_sceIoClose(SceUID fd) { return __real_sceIoClose(fd); }

#define FM_SITE "https://wolffsroom.github.io/WolffsStore/WolffsRoom/FileManager/"
#define FM_TITLE "FILEMGR01"
#define FM_LOG "ux0:data/FileManager/livearea.log"
#define SHELL_NID 0x5549bf1fu
#define CONTROLLER_SLOT 0x545b50u
#define CONTROLLER_TITLE 0x92u

typedef struct { char *text; uint32_t length, reserved; } LsdbString;
typedef struct { int32_t type; LsdbString target; } LsdbEntry;
typedef int (*SetEntry)(void *, const LsdbString *, const LsdbEntry *);
static tai_hook_ref_t launch_ref;
static SceUID launch_hook=-1, worker=-1;
static uintptr_t shell_base;
static volatile int running;

static void trace(const char *event,int result) {
    SceUID file=sceIoOpen(FM_LOG,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
    if(file<0)return;
    char line[112];int n=sceClibSnprintf(line,sizeof(line),"%s: 0x%08X\n",event,(unsigned)result);
    if(n>0 && n<(int)sizeof(line))sceIoWrite(file,line,n);
    sceIoClose(file);
}
static int readable_range(uintptr_t address,size_t bytes) {
    SceKernelMemBlockInfo info={0};info.size=sizeof(info);
    if(!bytes || sceKernelGetMemBlockInfoByAddr((void *)address,&info)<0 ||
       !(info.access&SCE_KERNEL_MEMORY_ACCESS_R))return 0;
    uintptr_t base=(uintptr_t)info.mappedBase;
    return address>=base && bytes<=info.mappedSize && address-base<=info.mappedSize-bytes;
}
static int our_livearea(void) {
    if(!shell_base)return 0;
    if(!readable_range(shell_base+CONTROLLER_SLOT,sizeof(uintptr_t)))return 0;
    const uintptr_t object=*(const volatile uintptr_t *)(shell_base+CONTROLLER_SLOT);
    if(object<0x80000000u || object>0xfffff000u ||
       !readable_range(object,CONTROLLER_TITLE+sizeof(FM_TITLE)-1))return 0;
    const volatile unsigned char *title=(const volatile unsigned char *)(object+CONTROLLER_TITLE);
    for(unsigned i=0;i<sizeof(FM_TITLE)-1;++i)if(title[i]!=(unsigned char)FM_TITLE[i])return 0;
    return 1;
}
static int launch_uri(int flags,const char *uri) {
    if(uri && !sceClibStrncmp(uri,"search:",7) && our_livearea()) {
        trace("open-project-site",0);
        return TAI_CONTINUE(int,launch_ref,flags,FM_SITE);
    }
    return TAI_CONTINUE(int,launch_ref,flags,uri);
}
static int configure_buttons(void) {
    SetEntry set=NULL;
    int result=taiGetModuleExportFunc("SceLsdb",0x6bc25e17u,0x2ebb75d1u,(uintptr_t *)&set);
    if(result<0 || !set)return result<0?result:(int)0x80010016;
    const LsdbString title={(char *)FM_TITLE,sizeof(FM_TITLE)-1,0};
    // Native SF types: 2 Internet Search; 6 Refresh LiveArea.
    const LsdbEntry search={2,{(char *)FM_SITE,sizeof(FM_SITE)-1,0}};
    const LsdbEntry refresh={6,{"",0,0}};
    result=set(NULL,&title,&search);trace("configure-search",result);
    if(result<0)return result;
    result=set(NULL,&title,&refresh);trace("configure-refresh",result);
    return result;
}
static int buttons_present(void) {
    typedef int (*HasEntry)(void *,const LsdbString *,int32_t);
    HasEntry exists=NULL;
    if(taiGetModuleExportFunc("SceLsdb",0x6bc25e17u,0x95ef7c51u,(uintptr_t *)&exists)<0 || !exists)return 0;
    const LsdbString title={(char *)FM_TITLE,sizeof(FM_TITLE)-1,0};
    return exists(NULL,&title,2)==1 && exists(NULL,&title,6)==1;
}
static int configure_thread(SceSize size,void *args) {
    (void)size;(void)args;
    // App promotion replaces the LiveArea records. Register again only when
    // param.sfo changes; never write the database continuously or on the UI thread.
    SceIoStat previous;
    int configured=0,last_result=0x7fffffff;
    trace("worker-start",0);
    while(running) {
        SceIoStat info;
        if(sceIoGetstat("ux0:app/" FM_TITLE "/sce_sys/param.sfo",&info)>=0 &&
           (!configured || !buttons_present() || info.st_size!=previous.st_size ||
            sceClibMemcmp(&info.st_mtime,&previous.st_mtime,sizeof(info.st_mtime)))) {
            int result=configure_buttons();
            if(result!=last_result){trace("configure-result",result);last_result=result;}
            if(result>=0) {
                previous.st_size=info.st_size;
                sceClibMemcpy(&previous.st_mtime,&info.st_mtime,sizeof(info.st_mtime));
                configured=1;
            }
        }
        sceKernelDelayThread(1000000);
    }
    return 0;
}
int module_start(SceSize size,void *args) {
    (void)size;(void)args;
    sceIoMkdir("ux0:data/FileManager",0777);
    trace("module-start",0);
    tai_module_info_t shell={0};shell.size=sizeof(shell);
    int result=taiGetModuleInfo("SceShell",&shell);
    if(result<0 || shell.module_nid!=SHELL_NID) {
        trace("unsupported-shell",result<0?result:(int)shell.module_nid);
        return SCE_KERNEL_START_FAILED;
    }
    SceKernelModuleInfo info={0};info.size=sizeof(info);
    result=sceKernelGetModuleInfo(shell.modid,&info);
    if(result<0 || info.segments[0].memsz<0x2ad898u+10)return SCE_KERNEL_START_FAILED;
    shell_base=(uintptr_t)info.segments[0].vaddr;
    // The update service legitimately hooks the LiveArea routine before this
    // module starts. Its patched prologue cannot serve as our firmware guard.
    // The controller can reside outside the loader's recorded ELF segments.
    // Validate actual readable memory at use time, not ELF segment membership.
    trace("controller-slot-readable",readable_range(shell_base+CONTROLLER_SLOT,sizeof(uintptr_t)));
    launch_hook=taiHookFunctionImport(&launch_ref,"SceShell",0xa6605d6fu,0x003c634fu,launch_uri);
    trace("search-uri-hook",launch_hook);
    if(launch_hook<0)return SCE_KERNEL_START_FAILED;
    running=1;
    worker=sceKernelCreateThread("FM::LiveAreaSetup",configure_thread,0x10000100,0x4000,0,0,NULL);
    result=worker<0?worker:sceKernelStartThread(worker,0,NULL);
    if(result<0) {
        running=0;if(worker>=0)sceKernelDeleteThread(worker);worker=-1;
        taiHookRelease(launch_hook,launch_ref);launch_hook=-1;
        return SCE_KERNEL_START_FAILED;
    }
    return SCE_KERNEL_START_SUCCESS;
}
int module_stop(SceSize size,void *args) {
    (void)size;(void)args;running=0;
    if(worker>=0) {
        SceUInt timeout=2000000;
        if(sceKernelWaitThreadEnd(worker,NULL,&timeout)<0)return SCE_KERNEL_STOP_CANCEL;
        sceKernelDeleteThread(worker);worker=-1;
    }
    if(launch_hook>=0){taiHookRelease(launch_hook,launch_ref);launch_hook=-1;}
    return SCE_KERNEL_STOP_SUCCESS;
}
