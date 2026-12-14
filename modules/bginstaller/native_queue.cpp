// Native BGDL export interception follows BetterHomebrewBrowser / bgvpk.
// Firmware offsets: SKGleba, Muhammad Ibrahim, GPL-3.0-or-later.
#include <sdk_compat.h>
#include <string.h>
#include <psp2/net/net.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/modulemgr.h>
#include <taihen.h>
#include "core/install_queue.h"
#include "native_queue.h"
#include "native_extract.h"

extern "C" int sceAppMgrGetStatusByName(const char *, void *);
extern "C" int sceAppMgrQuitApp(SceUID);
extern "C" void *sce_paf_malloc(size_t);
extern "C" void sce_paf_free(void *);
static tai_hook_ref_t exportRef, typeRef, toastRef;
static SceUID exportHook = -1, typeHook = -1, toastHook = -1;
static SceUID serverThread = -1, gate = -1, dispatchGate = -1;
static int listener = -1, connectionSocket = -1;
static volatile int alive, exportsRunning;
#ifdef LP_UNIFIED
extern "C" int lp_export_result(unsigned int *,int);
extern "C" int lp_type_result(int *,char **,int);
static SceUID methodPatch=-1;
static bool hooksExposed;
static volatile bool unifiedReady;
#endif

void fm_native_release_app(const char *titleid)
{
    uint32_t status[32] = {};
    int result = sceAppMgrGetStatusByName(titleid, status);
    fm_install_trace("target-app-status", result);
    if (result >= 0) {
        // A process can have exited while AppMgr still retains its app record.
        // Match BHBB's promoter: release that record before PromotePkgWithRif.
        result = sceAppMgrQuitApp((SceUID)status[0x30 / 4]);
        fm_install_trace("quit-target-app", result);
    }
}
template <typename Function> static Function next_hook(tai_hook_ref_t ref)
{
    _tai_hook_user *current = (_tai_hook_user *)ref;
    _tai_hook_user *next = (_tai_hook_user *)current->next;
    return reinterpret_cast<Function>(next ? next->func : current->old);
}

void fm_native_budget_sample(const char *stage){
    SceAppMgrBudgetInfo info={};info.size=sizeof(info);
    int result=sceAppMgrGetBudgetInfo(&info);fm_install_trace(stage,result);
    if(result>=0){fm_install_trace("shell-free-main",info.free_user_rw);fm_install_trace("shell-free-phycont",info.free_phycont_mem);}
}

int fm_native_install_lock() { return sceKernelLockMutex(gate, 1, nullptr); }
void fm_native_install_unlock() { sceKernelUnlockMutex(gate, 1); }
// Only the executable being replaced must leave memory during self-update.
// Other games/apps are left to the platform's own installation policy.
int fm_native_self_update_wait(const char *titleid){
    if(!titleid||strcmp(titleid,FM_BG_APP_TITLEID))return 0;
    SceUID pid=-1;int result=sceAppMgrGetIdByName(&pid,FM_BG_APP_TITLEID);
    if(result<0)return (uint32_t)result==0x80802012u?0:result;
    return pid>0?1:(int)0x80010016;
}
int fm_native_process_present(int pid) {
    if (pid <= 0) return (int)0x80010016;
    // The game-app list can omit native/system utilities. Absence from that
    // list is not evidence that the producer exited: cleaning its PREPARING
    // tree then races the producer's metadata validation and publication.
    SceUID current=-1;
    int result=sceAppMgrGetIdByName(&current,FM_BG_APP_TITLEID);
    if(result>=0 && current==pid)return 1;
    if(result<0 && (uint32_t)result!=0x80802012u)return result;
    char name[32]={};
    result=sceAppMgrGetNameById(pid,name);
    if(result<0)return (uint32_t)result==0x80802012u?0:result;
    if(!name[0] || sceClibStrnlen(name,sizeof(name))==sizeof(name))return (int)0x80010016;
    current=-1;result=sceAppMgrGetIdByName(&current,name);
    if(result<0)return (uint32_t)result==0x80802012u?0:result;
    return current==pid?1:0;
}

static int task_job(uint32_t id, FmInstallJob *job)
{
    char path[96];
    sceClibSnprintf(path, sizeof(path), "ux0:bgdl/t/%08x/d0.pdb", (unsigned)id);
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return 0;
    // PDB has binary headers. Scan bounded bytes for our exact, NUL-terminated
    // filename; never trust its variable-length fields as destination paths.
    char window[16] = {};
    unsigned consumed = 0;
    int found = 0;
    while (!found && consumed < 65536) {
        char chunk[256];
        int n = sceIoRead(fd, chunk, sizeof(chunk));
        if (n <= 0) break;
        consumed += n;
        for (int j = 0; j < n; ++j) {
            for (unsigned i = 0; i < 15; ++i) window[i] = window[i + 1];
            window[15] = chunk[j];
            uint32_t token;
            if (!chunk[j] && fm_queue_token(window, &token) && fm_queue_read(token, job) >= 0 &&
                (job->task_id == -1 || job->task_id == (int32_t)id)) {
                job->task_id = id; found = 1; break;
            }
        }
    }
    sceIoClose(fd);
    return found;
}

static int export_file(unsigned int *data)
{
    int result = next_hook<decltype(&export_file)>(exportRef)(data);
#ifdef LP_UNIFIED
    if (!unifiedReady) return result;
#endif
    if ((uint32_t)result != 0x80101a09u || !data || !data[0]) return result;
    uint32_t id = *(uint32_t *)(uintptr_t)data[0];
    FmInstallJob job;
    if (!task_job(id, &job)) {
#ifdef LP_UNIFIED
        return lp_export_result(data,result);
#else
        return result;
#endif
    }
    __sync_add_and_fetch(&exportsRunning, 1);
    int locked = sceKernelLockMutex(dispatchGate, 1, nullptr);
    if (locked < 0) { __sync_sub_and_fetch(&exportsRunning, 1); return locked; }
    result = fm_queue_read(job.token, &job);
    if (result < 0) { }
    else if (job.task_id >= 0 && job.task_id != (int32_t)id) result = (int)0x80010016;
    else if (job.state == FM_QUEUE_DONE) result = 0;
    else if (job.state != FM_QUEUE_QUEUED) result = (int)0x80010010;
    else {
        job.task_id = id;
        job.state = FM_QUEUE_INSTALLING;
        result = fm_queue_write(&job);
        char stage[192];
        fm_queue_path(stage, sizeof(stage), job.token, "package");
        if (result >= 0) result = fm_extract_native_vpk(id, &job, stage);
        fm_install_trace("extract-native-vpk", result);
        // Only the final promotion needs the foreground app closed. The ZIP
        // payload is already being processed by this resident Shell module.
        int present = 0;
        uint64_t waitStarted = sceKernelGetProcessTimeWide();
        while (result >= 0 && alive && (present = fm_native_self_update_wait(job.titleid)) > 0) sceKernelDelayThread(100000);
        fm_install_trace("foreground-wait-ms",(int)((sceKernelGetProcessTimeWide()-waitStarted)/1000));
        if (result >= 0 && !alive) result = (int)0x80010010;
        if (result >= 0 && present < 0) result = present;
        if (result >= 0) {
            uint64_t promoteStarted = sceKernelGetProcessTimeWide();
            result = fm_promote_prepared(stage, job.titleid);
            fm_install_trace("promotion-active-ms",(int)((sceKernelGetProcessTimeWide()-promoteStarted)/1000));
        }
            job.result = result;
            job.state = result < 0 ? FM_QUEUE_ERROR : FM_QUEUE_DONE;
            int saved = fm_queue_write(&job);
            if (saved < 0 && result >= 0) result = saved;
            if (result >= 0) {
                char source[192];
                sceClibSnprintf(source, sizeof(source), "ux0:bgdl/t/%08x/.fm-installed", (unsigned)id);
                SceUID marker = sceIoOpen(source, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
                if (marker >= 0) sceIoClose(marker);
            }
    }
    sceKernelUnlockMutex(dispatchGate, 1);
    __sync_sub_and_fetch(&exportsRunning, 1);
    return result;
}

static int get_type(int unknown, int *type, char **filename, char **mime)
{
    int result = next_hook<decltype(&get_type)>(typeRef)(unknown, type, filename, mime);
#ifdef LP_UNIFIED
    if (!unifiedReady) return result;
#endif
    if ((uint32_t)result != 0x80103a21u || !filename || !*filename) return result;
    const char *base = *filename;
    for (const char *p = base; *p; ++p) if (*p == '/') base = p + 1;
    uint32_t token;
    FmInstallJob job;
    if (fm_queue_token(base, &token) && fm_queue_read(token, &job) >= 0 && job.task_id>=-1) {
        if (type) *type = 1;
        return 0;
    }
#ifdef LP_UNIFIED
    return lp_type_result(type,filename,result);
#else
    return result;
#endif
}

static int toast(void *data, unsigned int argument)
{
    FmInstallJob job;
    if (!argument && data) {
        char marker[96]; SceIoStat stat;
        sceClibSnprintf(marker, sizeof(marker), "ux0:bgdl/t/%08x/.fm-installed", *(unsigned *)data);
        if (sceIoGetstat(marker, &stat) >= 0 || (task_job(*(uint32_t *)data, &job) && job.state == FM_QUEUE_DONE))
            return 0; // The installer already sent the native AppInstalled notification.
    }
    return next_hook<decltype(&toast)>(toastRef)(data, argument);
}

static int send_all(int socket, const void *buffer, unsigned size)
{
    for (unsigned offset = 0; offset < size;) {
        int n = sceNetSend(socket, (const char *)buffer + offset, size - offset, 0);
        if (n <= 0) return -1;
        offset += n;
    }
    return 0;
}

static void serve(int socket)
{
    char request[4096] = {};
    unsigned used = 0;
    while (used < sizeof(request) - 1) {
        int n = sceNetRecv(socket, request + used, sizeof(request) - 1 - used, 0);
        if (n <= 0) return;
        used += n;
        if (sceClibStrstr(request, "\r\n\r\n")) break;
    }
    bool head = !sceClibStrncmp(request, "HEAD /", 6);
    unsigned start = head ? 6 : 5;
    uint32_t token;
    char filename[16] = {};
    if (used > start + 15) sceClibMemcpy(filename, request + start, 15);
    if ((!head && sceClibStrncmp(request, "GET /", 5)) ||
        request[start + 15] != ' ' || !fm_queue_token(filename, &token)) {
        const char bad[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(socket, bad, sizeof(bad) - 1); return;
    }
    FmInstallJob job;
    // Native registration may fetch headers/body before returning its task ID.
    // The immutable snapshot and validated manifest already exist at this point.
    int result = fm_queue_read(token, &job);
    if (result < 0 || job.state != FM_QUEUE_QUEUED) {
        const char gone[] = "HTTP/1.1 410 Gone\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(socket, gone, sizeof(gone) - 1); return;
    }
    uint64_t offset = 0;
    const char *range = nullptr;
    for (const char *p = request; *p; ++p)
        if (!sceClibStrncasecmp(p, "\r\nRange: bytes=", 15)) { range = p + 15; break; }
    if (range) {
        unsigned digits = 0;
        while (*range >= '0' && *range <= '9' && digits++ < 20) {
            unsigned digit = *range++ - '0';
            if (offset > (UINT64_MAX - digit) / 10) return;
            offset = offset * 10 + digit;
        }
        if (!digits || *range != '-' || (range[1] != '\r' && range[1] != 0)) return;
    }
    if (offset >= job.source_size) {
        char header[192];
        int length = sceClibSnprintf(header, sizeof(header), "HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */%llu\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", (unsigned long long)job.source_size);
        send_all(socket, header, length); return;
    }
    const char *path = job.source_path;
    SceIoStat stat;
    if (sceIoGetstat(path, &stat) < 0 || stat.st_size != job.source_size) return;
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return;
    if (sceIoLseek(fd, offset, SCE_SEEK_SET) < 0) { sceIoClose(fd); return; }
    // A HEAD request needs no transfer buffer. Do not reserve 64 KiB in every
    // resident module while idle; allocate only for this actual GET response.
    const unsigned capacity = job.source_size - offset > 65536 ? 65536 : (unsigned)(job.source_size - offset);
    unsigned char *buffer = head ? nullptr : (unsigned char *)sce_paf_malloc(capacity);
    if (!head && !buffer) {
        const char busy[] = "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(socket, busy, sizeof(busy) - 1);
        sceIoClose(fd); return;
    }
    char header[512];
    int length;
    if (range) length = sceClibSnprintf(header, sizeof(header), "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes %llu-%llu/%llu\r\nContent-Length: %llu\r\n", (unsigned long long)offset, (unsigned long long)(job.source_size - 1), (unsigned long long)job.source_size, (unsigned long long)(job.source_size - offset));
    else length = sceClibSnprintf(header, sizeof(header), "HTTP/1.1 200 OK\r\nContent-Length: %llu\r\n", (unsigned long long)job.source_size);
    length += sceClibSnprintf(header + length, sizeof(header) - length, "Accept-Ranges: bytes\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=\"%s\"\r\nConnection: close\r\n\r\n", filename);
    result = send_all(socket, header, length);
    while (alive && !head && result >= 0 && offset < job.source_size) {
        uint64_t remaining = job.source_size - offset;
        int n = sceIoRead(fd, buffer, remaining > capacity ? capacity : (unsigned)remaining);
        if (n <= 0) break;
        result = send_all(socket, buffer, n);
        offset += n;
    }
    if (buffer) sce_paf_free(buffer);
    sceIoClose(fd);
}

static int server(SceSize, void *)
{
    while (alive) {
        int socket = sceNetAccept(listener, nullptr, nullptr);
        if (socket < 0) { if (alive) sceKernelDelayThread(100000); continue; }
        connectionSocket = socket;
        int timeout = 5000000;
        sceNetSetsockopt(socket, SCE_NET_SOL_SOCKET, SCE_NET_SO_RCVTIMEO, &timeout, sizeof(timeout));
        sceNetSetsockopt(socket, SCE_NET_SOL_SOCKET, SCE_NET_SO_SNDTIMEO, &timeout, sizeof(timeout));
        serve(socket);
        sceNetSocketClose(socket);
        connectionSocket = -1;
    }
    return 0;
}

int fm_native_queue_init_local()
{
    // Reciprocal ownership guard: LP may have started before this helper was
    // requested. Until a delegation adapter exists, never add competing hooks.
#ifndef LP_UNIFIED
    tai_module_info_t unified = {};
    unified.size = sizeof(unified);
    if (taiGetModuleInfo("LiveAreaPlus", &unified) >= 0)
        return (int)0x80010010;
    unified.size=sizeof(unified);
    if(taiGetModuleInfo("FMBackgroundInstaller7",&unified)>=0 || taiGetModuleInfo("FMBackgroundInstaller8",&unified)>=0)
        return (int)0x80010010; // Reboot rather than run two promoters.
    // A missing/delayed heartbeat is not proof that a consumer disappeared.
    // The module manager has registered this image before its entry point.
    SceUID modules[512];SceSize count=512;bool sawSelf=false;
    SceUID self=sceKernelGetModuleIdByAddr((void*)(uintptr_t)&fm_native_queue_init_local);
    if(self<0||sceKernelGetModuleList(0xff,modules,&count)<0||count>=512)return (int)0x80010010;
    for(SceSize i=0;i<count;i++){
        if(modules[i]==self){sawSelf=true;continue;}
        SceKernelModuleInfo loaded={};loaded.size=sizeof(loaded);
        if(sceKernelGetModuleInfo(modules[i],&loaded)<0)return (int)0x80010010;
        if(!sceClibStrncmp(loaded.module_name,"FMBackgroundInstaller9",sizeof(loaded.module_name)))return (int)0x80010010;
    }
    if(!sawSelf)return (int)0x80010010;
#endif
    tai_module_info_t info = {};
    info.size = sizeof(info);
    int result = taiGetModuleInfo("SceShell", &info);
    fm_install_trace("init-shell-info", result);
    if (result < 0) return result;
    // Retail 3.65 only. Never patch offsets on the basis of spoofed settings.
    if (info.module_nid != 0x5549bf1f) return (int)0x80010013;
    gate = sceKernelCreateMutex("FM::NativeInstallGate", 0, 0, nullptr);
    fm_install_trace("init-install-mutex", gate);
    if (gate < 0) return gate;
    dispatchGate = sceKernelCreateMutex("FM::NativeQueueDispatch", 0, 0, nullptr);
    fm_install_trace("init-dispatch-mutex", dispatchGate);
    if (dispatchGate < 0) { result = dispatchGate; fm_native_queue_stop(); return result; }
    return 0;
}

int fm_native_queue_init()
{
    int result=fm_native_queue_init_local();if(result<0)return result;
    tai_module_info_t info={};info.size=sizeof(info);
    result=taiGetModuleInfo("SceShell",&info);if(result<0)return result;
#ifdef LP_UNIFIED
    methodPatch=taiInjectData(info.modid,0,0x50a9e8,"GET",4);
    if(methodPatch<0)return methodPatch;
    hooksExposed=true;
#endif
    exportHook = taiHookFunctionOffset(&exportRef, info.modid, 0, 0x11644e, 1, (const void *)export_file);
    typeHook = taiHookFunctionOffset(&typeRef, info.modid, 0, 0x11b63c, 1, (const void *)get_type);
#ifndef LP_UNIFIED
    toastHook = taiHookFunctionOffset(&toastRef, info.modid, 0, 0xfd94c, 1, (const void *)toast);
    result = exportHook < 0 ? exportHook : typeHook < 0 ? typeHook : toastHook;
#else
    // The toast function has no verified fingerprint in the unified adapter.
    result = exportHook < 0 ? exportHook : typeHook;
#endif
    fm_install_trace("init-download-hooks", result);
    if (result < 0) { fm_native_queue_stop(); return result; }
    if (sceSysmoduleIsLoaded(SCE_SYSMODULE_NET) < 0) {
        result = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
        fm_install_trace("init-net-module", result);
        if (result < 0) { fm_native_queue_stop(); return result; }
    }
    listener = sceNetSocket("FM::QueueLoopback", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    fm_install_trace("init-listener", listener);
    if (listener < 0) {
        // Net may subsequently be shared by other Shell components. Its pool
        // must outlive this PRX; use the process heap, not module-owned BSS.
        void *pool = sce_paf_malloc(512 * 1024);
        if (!pool) { fm_native_queue_stop(); return (int)0x8001000c; }
        SceNetInitParam init = { pool, 512 * 1024, 0 };
        result = sceNetInit(&init);
        fm_install_trace("init-net-pool", result);
        if (result < 0) sce_paf_free(pool);
        if (result >= 0) listener = sceNetSocket("FM::QueueLoopback", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    }
    if (listener < 0) { result = listener; fm_native_queue_stop(); return result; }
    SceNetSockaddrIn address = {};
    address.sin_len = sizeof(address); address.sin_family = SCE_NET_AF_INET;
    address.sin_addr.s_addr = sceNetHtonl(0x7f000001); address.sin_port = sceNetHtons(FM_QUEUE_PORT);
    result = sceNetBind(listener, (SceNetSockaddr *)&address, sizeof(address));
    fm_install_trace("init-bind", result);
    if (result >= 0) result = sceNetListen(listener, 4);
    fm_install_trace("init-listen", result);
    if (result < 0) { fm_native_queue_stop(); return result; }
    alive = 1;
    serverThread = sceKernelCreateThread("FM::QueueHTTP", server, 0x10000100, 0x10000, 0, 0, nullptr);
    fm_install_trace("init-http-thread", serverThread);
    result = serverThread < 0 ? serverThread : sceKernelStartThread(serverThread, 0, nullptr);
    fm_install_trace("init-http-start", result);
    if (result < 0) {
        if (serverThread >= 0) sceKernelDeleteThread(serverThread);
        serverThread = -1;
        fm_native_queue_stop(); return result;
    }
#ifdef LP_UNIFIED
    unifiedReady = true;
#endif
    return 0;
}

int fm_native_queue_stop()
{
#ifdef LP_UNIFIED
    unifiedReady = false;
#endif
    if (exportsRunning) return (int)0x80010010;
    alive = 0;
    if (listener >= 0) { sceNetSocketAbort(listener, 0); sceNetSocketClose(listener); listener = -1; }
    if (connectionSocket >= 0) sceNetSocketAbort(connectionSocket, 0);
    if (serverThread >= 0) {
        SceUInt timeout = 5000000;
        if (sceKernelWaitThreadEnd(serverThread, nullptr, &timeout) < 0) return (int)0x80010010;
        sceKernelDeleteThread(serverThread); serverThread = -1;
    }
    if (toastHook >= 0) { taiHookRelease(toastHook, toastRef); toastHook = -1; }
    if (typeHook >= 0) { taiHookRelease(typeHook, typeRef); typeHook = -1; }
    if (exportHook >= 0) { taiHookRelease(exportHook, exportRef); exportHook = -1; }
#ifdef LP_UNIFIED
    if (methodPatch >= 0 && taiInjectRelease(methodPatch) >= 0) methodPatch = -1;
    // Release patches on failure, but retain callback code and synchronization
    // objects: releasing a taiHEN handle is not a callback quiescence barrier.
    if (hooksExposed) return (int)0x80010010;
#endif
    if (gate >= 0) { sceKernelDeleteMutex(gate); gate = -1; }
    if (dispatchGate >= 0) { sceKernelDeleteMutex(dispatchGate); dispatchGate = -1; }
    return 0;
}
