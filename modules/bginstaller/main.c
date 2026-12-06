#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/sysmodule.h>
#include <psp2/promoterutil.h>
#include <psp2/appmgr.h>
#include <stdint.h>
#include "native_ui.h"
#include "native_queue.h"

#include "core/background_install.h"

/* AppMgr's process-not-found result is missing from older VitaSDK headers. */
#define FM_APPMGR_NOT_FOUND 0x80802012u

SceUID __real_sceIoOpen(const char *file, int flags, SceMode mode);
int __real_sceIoRead(SceUID fd, void *data, SceSize size);
int __real_sceIoWrite(SceUID fd, const void *data, SceSize size);
int __real_sceIoClose(SceUID fd);
SceUID __wrap_sceIoOpen(const char *file, int flags, SceMode mode) { return __real_sceIoOpen(file, flags, mode); }
int __wrap_sceIoRead(SceUID fd, void *data, SceSize size) { return __real_sceIoRead(fd, data, size); }
int __wrap_sceIoWrite(SceUID fd, const void *data, SceSize size) { return __real_sceIoWrite(fd, data, size); }
int __wrap_sceIoClose(SceUID fd) { return __real_sceIoClose(fd); }

static SceUID worker = -1;
static volatile int running = 1;

void fm_install_trace(const char *stage, int result)
{
  SceUID fd = sceIoOpen(FM_BG_LOG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  if (fd < 0) return;
  char text[160];
  int length = sceClibSnprintf(text, sizeof(text), "service7 %s: 0x%08X\n", stage, (unsigned)result);
  if (length > 0 && length < (int)sizeof(text)) sceIoWrite(fd, text, length);
  sceIoClose(fd);
}

static uint32_t read_u32(const unsigned char *p)
{
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int read_metadata(const char *package, char title[513], char titleid[12])
{
  static unsigned char data[16384];
  char path[256];
  sceClibSnprintf(path, sizeof(path), "%s/sce_sys/param.sfo", package);
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0) return fd;
  int size = 0;
  while (size < (int)sizeof(data)) {
    int n = sceIoRead(fd, data + size, sizeof(data) - size);
    if (n < 0) { sceIoClose(fd); return n; }
    if (!n) break;
    size += n;
  }
  sceIoClose(fd);
  if (size < 20 || read_u32(data) != 0x46535000) return (int)0x80010016;
  uint32_t keys = read_u32(data + 8), values = read_u32(data + 12), count = read_u32(data + 16);
  if (keys < 20 || values < keys || values > (uint32_t)size || count > (keys - 20) / 16)
    return (int)0x80010016;
  title[0] = titleid[0] = 0;
  for (uint32_t i = 0; i < count; ++i) {
    const unsigned char *entry = data + 20 + i * 16;
    uint32_t key = entry[0] | (uint32_t)entry[1] << 8;
    uint32_t length = read_u32(entry + 4), offset = read_u32(entry + 12);
    if (key >= values - keys || offset > (uint32_t)size - values ||
        length == 0 || length > (uint32_t)size - values - offset) return (int)0x80010016;
    const unsigned char *value = data + values + offset;
    if (value[length - 1] != 0) continue;
    if (values - keys - key >= 6 && sceClibMemcmp(data + keys + key, "TITLE\0", 6) == 0 && length <= 513)
      sceClibMemcpy(title, value, length);
    if (values - keys - key >= 9 && sceClibMemcmp(data + keys + key, "TITLE_ID\0", 9) == 0 && length == 10)
      sceClibMemcpy(titleid, value, length);
  }
  for (unsigned i = 0; i < 9; ++i)
    if (!((titleid[i] >= 'A' && titleid[i] <= 'Z') || (titleid[i] >= '0' && titleid[i] <= '9')))
      return (int)0x80010016;
  if (!title[0]) sceClibMemcpy(title, titleid, 10);
  return 0;
}

static int write_file(const char *path, const char *text, int length)
{
  SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd < 0) return fd;
  int result = 0;
  for (int offset = 0; offset < length;) {
    int written = sceIoWrite(fd, text + offset, length - offset);
    if (written <= 0) { result = written < 0 ? written : (int)0x80010005; break; }
    offset += written;
  }
  int closed = sceIoClose(fd);
  return result < 0 ? result : closed;
}

static int write_status(const char *state, const char *stage, int result)
{
  char text[160];
  int length = sceClibSnprintf(text, sizeof(text), "state=%s\nstage=%s\nresult=%d\n",
      state, stage, result);
  return write_file(FM_BG_STATUS, text, length);
}

static int promote_package(const char *package, const char **stage)
{
  *stage = "load-promoter";
  int result = sceSysmoduleLoadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
  fm_install_trace(*stage, result);
  if (result < 0) return result;
  *stage = "init-promoter";
  result = scePromoterUtilityInit();
  fm_install_trace(*stage, result);
  if (result >= 0) {
    *stage = "promote-package";
    result = scePromoterUtilityPromotePkgWithRif(package, 1);
    fm_install_trace(*stage, result);
    scePromoterUtilityExit();
  }
  sceSysmoduleUnloadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
  return result;
}

int fm_promote_prepared(const char *package, const char *expected_titleid)
{
  int result = fm_native_install_lock();
  if (result < 0) return result;
  char title[513] = { 0 }, titleid[12] = { 0 };
  result = read_metadata(package, title, titleid);
  fm_install_trace("read-package-metadata", result);
  if (result >= 0 && expected_titleid && sceClibMemcmp(titleid, expected_titleid, 10))
    result = (int)0x80010016;
  if (result >= 0) {
    fm_native_release_app(titleid);
    const char *stage = "native-installer";
    char icon_path[256];
    sceClibSnprintf(icon_path, sizeof(icon_path), "%s/sce_sys/icon0.png", package);
    const int ui_result = fm_native_installer_open(title, icon_path);
    fm_install_trace(stage, ui_result);
    // Download notifications already represent this real native task. A
    // missing optional PAF page must never prevent installation of the package.
    if (ui_result >= 0) sceKernelDelayThread(250000);
    else fm_install_trace("installer-ui-fallback", ui_result);
    result = promote_package(package, &stage);
    fm_native_installer_close(result, titleid);
  }
  fm_native_install_unlock();
  return result;
}

static void process_command(void)
{
  SceUID fd = sceIoOpen(FM_BG_COMMAND, SCE_O_RDONLY, 0);
  if (fd < 0) return;
  char command[16] = { 0 };
  int length = 0;
  while (length < (int)sizeof(command)) {
    int n = sceIoRead(fd, command + length, sizeof(command) - length);
    if (n < 0) { length = -1; break; }
    if (!n) break;
    length += n;
  }
  sceIoClose(fd);
  const int self_update = length == 12 && sceClibMemcmp(command, "self-update\n", 12) == 0;
  const int install = length == 8 && sceClibMemcmp(command, "promote\n", 8) == 0;
  if (!self_update && !install) {
    if (write_status("error", "command", (int)0x80010016) >= 0)
      sceIoRemove(FM_BG_COMMAND);
    return;
  }

  // Publish busy before releasing the command lock.
  if (write_status("promoting", "promote-package", 0) < 0) return;
  if (sceIoRemove(FM_BG_COMMAND) < 0) {
    write_status("error", "consume-command", (int)0x80010005);
    return;
  }
  {
    write_status("promoting", "wait-for-app-exit", 0);
    int exited = 0;
    for (unsigned attempt = 0; attempt < 300; ++attempt) {
      SceUID pid = -1;
      const int result = sceAppMgrGetIdByName(&pid, FM_BG_APP_TITLEID);
      if ((unsigned)result == FM_APPMGR_NOT_FOUND) { exited = 1; break; }
      if (result < 0) { write_status("error", "wait-for-app-exit", result); return; }
      sceKernelDelayThread(100000);
    }
    if (!exited) {
      write_status("error", "wait-for-app-exit", (int)0x8001006E);
      return;
    }
  }
  int result = fm_promote_prepared(FM_BG_PACKAGE_DIR, self_update ? FM_BG_APP_TITLEID : NULL);
  // Errors shown by the Shell dialog must not reappear as a startup failure.
  write_status(result < 0 ? "reported-error" : "done", "native-installer", result);
}

static int promote_thread(SceSize args, void *argp)
{
  (void)args;
  (void)argp;
  while (running) {
    // Recreate the readiness reply when the client checks an already resident helper.
    SceIoStat stat;
    if (sceIoGetstat(FM_BG_READY, &stat) < 0)
      write_file(FM_BG_READY, FM_BG_READY_TAG, sizeof(FM_BG_READY_TAG) - 1);
    process_command();
    sceKernelDelayThread(100000);
  }
  sceIoRemove(FM_BG_READY);
  // Return through libkernel's thread trampoline. Importing sceKernelExitThread
  // directly adds SceThreadmgrCoredumpTime, which a Shell plug-in cannot rely on.
  return 0;
}

int module_start(SceSize args, void *argp)
{
  (void)args;
  (void)argp;
  fm_native_runtime_init();
  int initialized = fm_native_queue_init();
  if (initialized < 0) {
    write_status("error", "native-queue-init", initialized);
    // Also covers failures after hooks were installed but before networking
    // became available. Partial startup must not leave hooks/mutexes behind.
    fm_native_queue_stop();
    fm_native_runtime_fini();
    return SCE_KERNEL_START_FAILED;
  }
  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir(FM_BG_DIR, 0777);
  running = 1;
  worker = sceKernelCreateThread("FM::BackgroundPromoter7", promote_thread,
      0x10000100, 0x10000, 0, 0, 0);
  if (worker < 0) { fm_native_queue_stop(); fm_native_runtime_fini(); return SCE_KERNEL_START_FAILED; }
  int result = sceKernelStartThread(worker, 0, 0);
  if (result < 0) {
    sceKernelDeleteThread(worker);
    worker = -1;
    fm_native_queue_stop();
    fm_native_runtime_fini();
    return SCE_KERNEL_START_FAILED;
  }
  return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize args, void *argp)
{
  (void)args;
  (void)argp;
  if (worker < 0) return SCE_KERNEL_STOP_SUCCESS;
  running = 0;
  SceUInt timeout = 5000000;
  if (sceKernelWaitThreadEnd(worker, NULL, &timeout) < 0) {
    running = 1;
    return SCE_KERNEL_STOP_CANCEL;
  }
  if (fm_native_queue_stop() < 0) {
    // Keep the readiness worker available when a pending export prevents unload.
    sceKernelDeleteThread(worker);
    running = 1;
    worker = sceKernelCreateThread("FM::BackgroundPromoter7", promote_thread,
        0x10000100, 0x10000, 0, 0, 0);
    if (worker >= 0) sceKernelStartThread(worker, 0, 0);
    return SCE_KERNEL_STOP_CANCEL;
  }
  sceKernelDeleteThread(worker);
  worker = -1;
  fm_native_runtime_fini();
  return SCE_KERNEL_STOP_SUCCESS;
}
