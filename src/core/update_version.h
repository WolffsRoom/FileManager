#ifndef FM_UPDATE_VERSION_H
#define FM_UPDATE_VERSION_H
#include <stdint.h>
#define FM_BUILD_FILE "resource/build-info.txt"
#define FM_UPDATE_RECEIPT "ux0:data/FileManager/self-update.pending"
#define FM_UPDATE_LAST "ux0:data/FileManager/self-update.last"
typedef struct { char version[16], build[15], fingerprint[41]; } FmBuildInfo;
typedef struct { uint32_t token; FmBuildInfo expected; } FmUpdateReceipt;
enum FmVersionRelation { FM_VERSION_OLDER=-1, FM_VERSION_SAME=0, FM_VERSION_NEWER=1, FM_VERSION_UNKNOWN=2 };
#ifdef __cplusplus
extern "C" {
#endif
int fmParseBuildInfo(const char *text, FmBuildInfo *info);
int fmCompareBuilds(const FmBuildInfo *package, const FmBuildInfo *installed);
int fmReadBuildInfo(const char *path, FmBuildInfo *info);
int fmInspectUpdate(const char *vpk, FmBuildInfo *package, FmBuildInfo *installed);
int fmWriteUpdateReceipt(uint32_t token, const char *package);
int fmReadUpdateReceipt(FmUpdateReceipt *receipt);
void fmArchiveUpdateReceipt(void);
#ifdef __cplusplus
}
#endif
#endif
