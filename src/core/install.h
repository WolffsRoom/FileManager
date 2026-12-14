#ifndef _FM_INSTALL_H_
#define _FM_INSTALL_H_

#include "core/fileops.h"
#include "core/vpk_assets.h"
#include "core/background_install.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FM_PACKAGE_DIR FM_BG_PACKAGE_DIR
#define FM_VPK_TITLE_MAX_BYTES 51
int fm_install_is_finalizing(void);
#define FM_INSTALL_SERVICE_OLD ((int)0xF0030003)

/**
 * Installs a VPK as FMVita/VitaShell do: extract to FM_PACKAGE_DIR, write a fake
 * head.bin, promote with ScePromoterUtil. Progress counts extracted bytes.
 * Returns 1 on success, 0 when cancelled, a negative error otherwise.
 * `titleid` (12 bytes) receives the installed title id.
 */
int installVpk(const char *vpk, FileProcessParam *param, char *titleid);
int installVpkWithTitle(const char *vpk, FileProcessParam *param, char *titleid, const char *title);

/** Extracts and signs a VPK in FM_PACKAGE_DIR without promoting it yet. */
int prepareVpk(const char *vpk, FileProcessParam *param, char *titleid);
/** Stage only validated metadata; the Shell helper extracts the payload later. */
int prepareVpkMetadata(const char *, FileProcessParam *, char *, const char *, uint32_t *);
int prepareVpkWithTitle(const char *vpk, FileProcessParam *param, char *titleid, const char *title);

/** Copies an extracted application folder to the staging area and promotes it. */
int installAppFolder(const char *folder, FileProcessParam *param, char *titleid);

/** Registers an unregistered application folder without touching installed apps. */
int refreshLiveAreaApp(const char *folder, char *titleid);

/** Registers valid folders missing from the LiveArea database below ux0:app. */
int refreshLiveAreaAll(const char *appsRoot, uint32_t *refreshed);

/** True when the folder contains a valid Vita application param.sfo. */
int isAppFolder(const char *folder);

typedef struct {
  char title[128];
  char version[16];
  char titleid[12];
  void *icon;          /* icon0.png, malloc'ed, or NULL */
  uint32_t iconSize;
  VpkAssetReport assets;
} VpkInfo;

typedef struct {
  char title[128];
  char version[16];
  char titleid[12];
  char category[16];
} SfoInfo;

int readSfoInfo(const char *path, SfoInfo *info);

/** Reads sce_sys/param.sfo and sce_sys/icon0.png out of a VPK without extracting it. */
int readVpkInfo(const char *vpk, VpkInfo *info);
int readVpkMetadata(const char *vpk, VpkInfo *info);
int readVpkTitleId(const char *vpk, char *titleid);
int readVpkIcon(const char *vpk, void **icon, uint32_t *size);

/** Reads metadata and icon directly from an extracted application folder. */
int readAppFolderInfo(const char *folder, VpkInfo *info);

/** Total uncompressed size of an archive, for the progress bar. Negative on error. */
int64_t archiveTotalSize(const char *path);

#ifdef __cplusplus
}
#endif

#endif
