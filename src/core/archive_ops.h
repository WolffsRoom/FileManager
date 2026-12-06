#ifndef _FM_ARCHIVE_OPS_H_
#define _FM_ARCHIVE_OPS_H_

#include "core/fileops.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Extracts ZIP/RAR/7z/tar and every other libarchive readable format. */
int archiveExtract(const char *archivePath, const char *destination, FileProcessParam *param);
int archiveExtractSelected(const char *archivePath, const char *destination,
    const char *const *members, unsigned count, const char *password, FileProcessParam *param);

#define FM_ARCHIVE_PASSWORD_REQUIRED ((int32_t)0xF0060000)

typedef struct ArchiveIndex ArchiveIndex;
typedef int (*ArchiveListCallback)(const char *name, int isDir, uint64_t size, void *userdata);
int archiveIndexOpen(const char *path, ArchiveIndex **index);
void archiveIndexClose(ArchiveIndex *index);
int archiveIndexList(const ArchiveIndex *index, const char *directory,
    ArchiveListCallback callback, void *userdata);
uint64_t archiveIndexSize(const ArchiveIndex *index, const char *const *members, unsigned count);

/** Creates a standard Deflate ZIP. RAR creation is intentionally unsupported. */
int archiveCreateZip(const char *zipPath, const char **sources, int sourceCount, FileProcessParam *param);

#ifdef __cplusplus
}
#endif

#endif
