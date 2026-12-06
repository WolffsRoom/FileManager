#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <direct.h>
typedef int SceUID;
typedef unsigned SceSize;
#define SCE_O_WRONLY 1
#define SCE_O_CREAT 2
#define SCE_O_TRUNC 4
#define SCE_O_RDONLY 8
#define SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL 1
#define FM_BG_PACKAGE_DIR "package"
#define FM_BG_STATUS "status"
#define FM_BG_COMMAND "command"
#define FM_BG_APP_TITLEID "FILEMGR01"
#define FM_APPMGR_NOT_FOUND 0x80802012u
#define sceClibSnprintf snprintf
#define sceClibMemcmp memcmp
#define sceClibMemcpy memcpy
static FILE *files[32];
static int elapsed, appRunningFor, appFailure, failStatus, partialWrites;
static int loadResult, initResult, promoteResult, openResult;
static int loadCalls, initCalls, promoteCalls, exitCalls, unloadCalls, openCalls, closeCalls;
static int releaseCalls;
static void fm_install_trace(const char *stage, int result) { (void)stage; (void)result; }
static void fm_native_release_app(const char *titleid) { assert(!strcmp(titleid,FM_BG_APP_TITLEID));++releaseCalls; }
static SceUID sceIoOpen(const char *path, int flags, int mode) {
  (void)mode;
  if (failStatus && !strcmp(path, FM_BG_STATUS)) return -5;
  for (int i = 1; i < 32; ++i) if (!files[i]) {
    if (fopen_s(&files[i], path, flags & SCE_O_WRONLY ? "wb" : "rb")) return -2;
    return i;
  }
  return -1;
}
static int sceIoWrite(int fd, const void *data, SceSize size) {
  if (partialWrites && size > 1) size = 1;
  return (int)fwrite(data, 1, size, files[fd]);
}
static int sceIoRead(int fd, void *data, SceSize size) {
  if (partialWrites && size > 1) size = 1;
  return (int)fread(data, 1, size, files[fd]);
}
static int sceIoClose(int fd) { int r = fclose(files[fd]); files[fd] = NULL; return r; }
static int sceIoRemove(const char *path) { return remove(path); }
static int sceSysmoduleLoadModuleInternal(int m) { (void)m; ++loadCalls; return loadResult; }
static int scePromoterUtilityInit(void) { ++initCalls; return initResult; }
static int scePromoterUtilityPromotePkgWithRif(const char *path, int flags) {
  assert(!strcmp(path, FM_BG_PACKAGE_DIR) && flags == 1 && openCalls == 1 && elapsed >= appRunningFor);
  ++promoteCalls; return promoteResult;
}
static void scePromoterUtilityExit(void) { ++exitCalls; }
static void sceSysmoduleUnloadModuleInternal(int m) { (void)m; ++unloadCalls; }
static int sceAppMgrGetIdByName(int *pid, const char *titleid) {
  assert(!strcmp(titleid, FM_BG_APP_TITLEID));
  if (appFailure) return appFailure;
  if (elapsed < appRunningFor) { *pid = 77; return 0; }
  return (int)FM_APPMGR_NOT_FOUND;
}
static void sceKernelDelayThread(unsigned delay) { elapsed += (int)delay; }
static int fm_native_installer_open(const char *title, const char *icon_path) {
  assert(releaseCalls == 1);
  assert(!strcmp(icon_path, FM_BG_PACKAGE_DIR "/sce_sys/icon0.png"));
  assert(!strcmp(title, "My app") && elapsed >= appRunningFor);
  ++openCalls; return openResult;
}
static void fm_native_installer_close(int result, const char *titleid) {
  (void)result; assert(!strcmp(titleid, FM_BG_APP_TITLEID)); ++closeCalls;
}
static int fm_native_install_lock(void) { return 0; }
static void fm_native_install_unlock(void) {}
/* PRODUCTION_FUNCTIONS */
static void put32(unsigned char *p, uint32_t value) { memcpy(p, &value, 4); }
static void metadata(void) {
  unsigned char data[86] = {0};
  put32(data, 0x46535000); put32(data + 4, 0x101);
  put32(data + 8, 52); put32(data + 12, 68); put32(data + 16, 2);
  data[23] = data[39] = 2;
  put32(data + 24, 7); put32(data + 28, 8);
  data[36] = 6; put32(data + 40, 10); put32(data + 44, 12); put32(data + 48, 8);
  memcpy(data + 52, "TITLE\0TITLE_ID\0", 15);
  memcpy(data + 68, "My app", 7); memcpy(data + 76, FM_BG_APP_TITLEID, 10);
  assert(!write_file(FM_BG_PACKAGE_DIR "/sce_sys/param.sfo", (char *)data, sizeof(data)));
}
static void reset(void) {
  elapsed = appRunningFor = appFailure = failStatus = partialWrites = 0;
  loadResult = initResult = promoteResult = openResult = 0;
  loadCalls = initCalls = promoteCalls = exitCalls = unloadCalls = openCalls = closeCalls = 0;
  releaseCalls = 0;
  remove(FM_BG_COMMAND); remove(FM_BG_STATUS);
  metadata(); assert(!write_file(FM_BG_COMMAND, "promote\n", 8));
}
static void status_contains(const char *expected) {
  char data[256] = {0}; int fd = sceIoOpen(FM_BG_STATUS, SCE_O_RDONLY, 0);
  assert(fd > 0); assert(sceIoRead(fd, data, sizeof(data) - 1) > 0); sceIoClose(fd);
  assert(strstr(data, expected));
}
int main(void) {
  _mkdir("package"); _mkdir("package/sce_sys");
  reset(); appRunningFor = 500000; process_command();
  assert(elapsed == 750000 && promoteCalls == 1 && closeCalls == 1); status_contains("state=done");
  reset(); appRunningFor = 500000; assert(!write_file(FM_BG_COMMAND, "self-update\n", 12)); process_command();
  assert(elapsed == 750000 && promoteCalls == 1); status_contains("state=done");
  reset(); appRunningFor = 40000000; process_command();
  assert(elapsed == 30000000 && !openCalls && !promoteCalls); status_contains("stage=wait-for-app-exit");
  reset(); appFailure = -99; process_command(); assert(!openCalls && !loadCalls); status_contains("result=-99");
  reset(); loadResult = -20; process_command(); assert(loadCalls == 1 && !initCalls && closeCalls == 1);
  status_contains("stage=native-installer");
  reset(); initResult = -21; process_command(); assert(initCalls == 1 && !promoteCalls && unloadCalls == 1);
  reset(); promoteResult = -22; process_command(); assert(exitCalls == 1 && unloadCalls == 1); status_contains("state=reported-error");
  reset(); openResult = -23; process_command(); assert(loadCalls == 1 && promoteCalls == 1 && closeCalls == 1); status_contains("state=done");
  reset(); openResult = -23; promoteResult = -24; process_command(); assert(promoteCalls == 1 && closeCalls == 1); status_contains("result=-24");
  reset(); partialWrites = 1; process_command(); partialWrites = 0;
  assert(promoteCalls == 1); status_contains("state=done");
  reset(); assert(!write_file(FM_BG_COMMAND, "promote", 7)); process_command(); assert(!openCalls); status_contains("stage=command");
  reset(); failStatus = 1; process_command(); assert(!openCalls); failStatus = 0; process_command(); assert(promoteCalls == 1);
  reset(); assert(!remove(FM_BG_PACKAGE_DIR "/sce_sys/param.sfo")); process_command(); assert(!openCalls); status_contains("stage=native-installer");
  reset(); assert(!write_file(FM_BG_PACKAGE_DIR "/sce_sys/param.sfo", "bad", 3)); process_command(); assert(!openCalls && !promoteCalls);
  reset(); char title[513], id[12]; assert(!read_metadata(FM_BG_PACKAGE_DIR, title, id)); assert(!strcmp(title, "My app") && !strcmp(id, FM_BG_APP_TITLEID));
  puts("PASS: LiveArea handoff, self-update, timeout, metadata, partial I/O and native installer cleanup");
  return 0;
}
