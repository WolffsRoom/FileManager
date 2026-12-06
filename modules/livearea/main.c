/* File Manager native search bridge, GPL-3.0-or-later.
 * Uses the public AppMgr import only; no controller offsets or DB writes. */
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include <taihen.h>
#include <stdint.h>
#include <stddef.h>
#include "search_route.h"
void *memset(void *dst,int value,size_t size) { return sceClibMemset(dst,value,size); }
int strcmp(const char *a,const char *b) { return sceClibStrcmp(a,b); }
int strncmp(const char *a,const char *b,size_t size) { return sceClibStrncmp(a,b,size); }
size_t strlen(const char *p) { return sceClibStrnlen(p,(size_t)-1); }
SceUID __real_sceIoOpen(const char *,int,SceMode);
int __real_sceIoWrite(SceUID,const void *,SceSize);
int __real_sceIoClose(SceUID);
SceUID __wrap_sceIoOpen(const char *p,int flags,SceMode mode) { return __real_sceIoOpen(p,flags,mode); }
int __wrap_sceIoWrite(SceUID fd,const void *p,SceSize size) { return __real_sceIoWrite(fd,p,size); }
int __wrap_sceIoClose(SceUID fd) { return __real_sceIoClose(fd); }
#define FM_SITE "https://wolffsroom.github.io/WolffsStore/WolffsRoom/FileManager/"
static tai_hook_ref_t launch_ref;
static SceUID launch_hook=-1;
static void trace(const char *event,int result) {
    SceUID fd=sceIoOpen("ux0:data/FileManager/livearea.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
    if(fd<0)return;
    char text[100];int n=sceClibSnprintf(text,sizeof(text),"%s: 0x%08X\n",event,(unsigned)result);
    if(n>0 && n<(int)sizeof(text))sceIoWrite(fd,text,n);
    sceIoClose(fd);
}
static int launch_uri(int flags,const char *uri) {
    if(fm_search_matches_uri(uri)) {
        trace("native-search-project-site",0);
        return TAI_CONTINUE(int,launch_ref,flags,FM_SITE);
    }
    return TAI_CONTINUE(int,launch_ref,flags,uri);
}
int module_start(SceSize size,void *args) {
    (void)size;(void)args;
    trace("search-bridge-104-start",0);
    tai_module_info_t shell={0};shell.size=sizeof(shell);
    int result=taiGetModuleInfo("SceShell",&shell);
    if(result<0 || shell.module_nid!=0x5549bf1fu)return SCE_KERNEL_START_FAILED;
    launch_hook=taiHookFunctionImport(&launch_ref,"SceShell",0xa6605d6fu,0x003c634fu,launch_uri);
    trace("native-search-import-hook",launch_hook);
    return launch_hook<0?SCE_KERNEL_START_FAILED:SCE_KERNEL_START_SUCCESS;
}
int module_stop(SceSize size,void *args) {
    (void)size;(void)args;
    if(launch_hook>=0){taiHookRelease(launch_hook,launch_ref);launch_hook=-1;}
    return SCE_KERNEL_STOP_SUCCESS;
}
