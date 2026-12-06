// Native IPMI client ABI from Vita Development Suite (GrapheneCt).
// DownloadExt/StartTaskAll follow BetterHomebrewBrowser and PKGj (GPL-3.0).
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>
#include <taihen.h>
#include <string.h>
#include <new>
#include <stdio.h>
#include "core/install_queue.h"

namespace {
static int Trace(const char *stage, int result)
{
    FILE *log = fopen(FM_BG_LOG, "ab");
    if (log) { fprintf(log, "native-client %s: 0x%08X\n", stage, (unsigned)result); fclose(log); }
    return result;
}
// These exports take the IPMI configuration itself. The service name is its
// first field; it must not be passed independently of the remaining fields.
struct Config {
    char service[20];
    uint32_t responses, requestSize, receptionSize, asyncResponses;
    uint32_t extra1, extra2, eventFlags, messageCount, messageSizes[32];
    uint32_t budget;
    int32_t serverPid;
};
struct ConnectionOpt { uint8_t reserved[16]; uint32_t budget; };
struct DataInfo { const void *data; uint32_t size; };
struct BufferInfo { void *data; uint32_t size; int32_t written; };
struct Context {
    int32_t ids[3];
    uintptr_t **object;
    unsigned char *memory, *buffer;
};
struct Task {
    int32_t contentType, flags;
    char reserved[0x68], url[0x800], icon[0x100], title[0x101], filename[0xc1];
    char destination[0x100], reserved2[0x78], license[0x100], reserved3[0x16];
};
static_assert(sizeof(Config) == 0xbc && offsetof(Config, serverPid) == 0xb8,
    "IPMI Client::Config ABI");
static_assert(sizeof(ConnectionOpt) == 0x14 && sizeof(BufferInfo) == 12 && sizeof(DataInfo) == 8,
    "IPMI connection and message ABI");
static_assert(sizeof(Task) == 0xdc0 && offsetof(Task, url) == 0x70 &&
    offsetof(Task, license) == 0xcaa, "SceDownload task ABI");
typedef int (*Connect)(uintptr_t **, const void *, uint32_t, int32_t *);
typedef int (*Invoke)(uintptr_t **, uint32_t, const DataInfo *, uint32_t,
    int32_t *, BufferInfo *, uint32_t);
class Connection {
public:
    Config config = {};
    Context context = {};
    bool connected = false;
    ~Connection() {
        if (context.object && *context.object) {
            if (connected && (*context.object)[2])
                reinterpret_cast<int (*)(uintptr_t **)>( (*context.object)[2] )(context.object);
            if ((*context.object)[0])
                reinterpret_cast<int (*)(uintptr_t **)>( (*context.object)[0] )(context.object);
        }
        delete[] context.memory;
        delete[] context.buffer;
    }
    int open() {
        sceKernelLoadStartModule("vs0:sys/external/libshellsvc.suprx", 0, nullptr, 0, nullptr, nullptr);
        typedef int (*Estimate)(const Config *);
        typedef int (*Create)(uintptr_t ***, const Config *, void *, void *);
        Estimate estimate = nullptr;
        Create create = nullptr;
        int result = taiGetModuleExportFunc("SceShellSvc", 0xf4e34edb, 0x4e255c31, (uintptr_t *)&estimate);
        if (result < 0 || !estimate) return result < 0 ? result : (int)0x80010016;
        result = taiGetModuleExportFunc("SceShellSvc", 0xf4e34edb, 0xb282b430, (uintptr_t *)&create);
        if (result < 0 || !create) return result < 0 ? result : (int)0x80010016;
        strcpy(config.service, "SceDownload");
        config.responses = config.asyncResponses = config.eventFlags = 1;
        config.requestSize = config.receptionSize = 0x1e00;
        config.extra1 = config.extra2 = 0xf00;
        config.serverPid = -1;
        int size = estimate(&config);
        Trace("estimate", size);
        if (size <= 0 || size > 1024 * 1024) return size < 0 ? size : (int)0x80010016;
        context.memory = new (std::nothrow) unsigned char[size]();
        context.buffer = new (std::nothrow) unsigned char[0x1000]();
        if (!context.memory || !context.buffer) return (int)0x8001000c;
        result = create(&context.object, &config, &context, context.memory);
        Trace("create", result);
        if (result < 0) return result;
        if (!context.object || !*context.object || !(*context.object)[1] ||
            !(*context.object)[5]) return Trace("invalid-client", (int)0x80010016);
        ConnectionOpt opt = {};
        opt.budget = config.budget;
        int32_t methodResult = (int)0x80020511;
        result = reinterpret_cast<Connect>((*context.object)[1])(
            context.object, &opt, sizeof(opt), &methodResult);
        Trace("connect-call", result);
        Trace("connect-result", methodResult);
        if (result < 0 || methodResult < 0) return result < 0 ? result : methodResult;
        connected = true;
        return 0;
    }
    int invoke(uint32_t method, const DataInfo *data, uint32_t count,
        int32_t *methodResult, BufferInfo *buffers, uint32_t bufferCount) {
        return reinterpret_cast<Invoke>((*context.object)[5])(
            context.object, method, data, count, methodResult, buffers, bufferCount);
    }
};
static int WaitForTask(int32_t id)
{
    // A successful IPC call alone does not prove a native task was registered.
    // Never close File Manager if SceDownload did not persist its task metadata.
    char path[96];
    for (unsigned attempt = 0; attempt < 20; ++attempt) {
        for (unsigned file = 0; file < 2; ++file) {
            snprintf(path, sizeof(path), "ux0:bgdl/t/%08x/d%u.pdb", (unsigned)id, file);
            SceIoStat stat = {};
            if (sceIoGetstat(path, &stat) >= 0 && stat.st_size > 0) return 0;
        }
        sceKernelDelayThread(100000);
    }
    return (int)0x8001006e;
}
}
extern "C" int fm_bgdl_register(const char *url, const char *title, const char *icon,
    const char *filename, int32_t *task_id)
{
    if (!url || !title || !icon || !filename || !task_id || strlen(url) >= 0x800 ||
        strlen(title) >= 0x101 || strlen(icon) >= 0x100 || strlen(filename) >= 0xc1)
        return (int)0x80010016;
    *task_id = -1;
    Connection connection;
    int result = connection.open();
    if (result < 0) return result;
    Task task = {};
    task.contentType = 1; // Multimedia, as used by BetterHomebrewBrowser.
    strcpy(task.url, url); strcpy(task.title, title); strcpy(task.icon, icon); strcpy(task.filename, filename);
    unsigned char output[0x2e0] = {};
    DataInfo input = { &task, sizeof(task) };
    BufferInfo buffers[2] = { { output, sizeof(output), 0 }, { task_id, sizeof(*task_id), 0 } };
    int32_t methodResult = (int)0x80020511;
    // vtable[5] takes seven ordinary arguments, including a separate method
    // result and TWO 12-byte BufferInfo entries. The old flattened Call struct
    // put the result in the Task pointer instead, hiding server-side failures.
    result = connection.invoke(0x12340012, &input, 1, &methodResult, buffers, 2);
    Trace("register-call", result);
    Trace("register-result", methodResult);
    Trace("task-id", *task_id);
    Trace("task-id-bytes", buffers[1].written);
    if (result < 0 || methodResult < 0) return result < 0 ? result : methodResult;
    if (*task_id < 0 || buffers[1].written != sizeof(*task_id)) return (int)0x80010016;
    result = Trace("task-ready", WaitForTask(*task_id));
    if (result < 0) return result;
    methodResult = (int)0x80020511;
    result = connection.invoke(0x12340007, nullptr, 0, &methodResult, nullptr, 0);
    Trace("start-call", result);
    Trace("start-result", methodResult);
    return result < 0 ? result : methodResult;
}

extern "C" int fm_bgdl_cancel(int32_t task_id)
{
    (void)task_id;
    // Retain the private package if registration/start fails after obtaining
    // an ID. The user can cancel the task from LiveArea; never guess its ABI.
    return (int)0x80010030;
}
