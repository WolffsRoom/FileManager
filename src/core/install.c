/*
  VPK installation, from FMVita/VitaShell's package_installer.c (TheFloW, GPLv3),
  with libarchive extraction in place of VitaShell's archive layer.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <archive.h>
#include <zlib.h>
#include <archive_entry.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/sysmodule.h>
#include <psp2/promoterutil.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/appmgr.h>

#include "legacy/vitashell_error.h"
#include "legacy/sha1.h"
#include "core/install.h"
#include "core/promote_stage.h"
#include "core/background_zip.h"

#define HEAD_BIN FM_PACKAGE_DIR "/sce_sys/package/head.bin"
#define FM_TITLEID FM_BG_APP_TITLEID
#define LIVEAREA_STAGE "ux0:temp/app"
#ifndef HEAD_BIN_TEMPLATE
#define HEAD_BIN_TEMPLATE "app0:resource/head.bin"
#endif

typedef struct {
  uint32_t magic, version, keyofs, valofs, count;
} __attribute__((packed)) SfoHeader;

typedef struct {
  uint16_t nameofs;
  uint8_t alignment, type;
  uint32_t valsize, totalsize, dataofs;
} __attribute__((packed)) SfoEntry;

static int readWhole(const char *file, void **buffer) {
  *buffer = NULL;
  SceUID fd = sceIoOpen(file, SCE_O_RDONLY, 0);
  if (fd < 0)
    return fd;
  SceOff size = sceIoLseek(fd, 0, SCE_SEEK_END);
  if (size <= 0 || size > 4 * 1024 * 1024 || sceIoLseek(fd, 0, SCE_SEEK_SET) < 0) {
    sceIoClose(fd);
    return VITASHELL_ERROR_INVALID_MAGIC;
  }
  *buffer = malloc(size);
  if (!*buffer) {
    sceIoClose(fd);
    return VITASHELL_ERROR_NO_MEMORY;
  }
  int total = 0;
  while (total < size) {
    int n = sceIoRead(fd, (uint8_t *)*buffer + total, size - total);
    if (n <= 0) {
      free(*buffer);
      *buffer = NULL;
      sceIoClose(fd);
      return n < 0 ? n : VITASHELL_ERROR_INVALID_MAGIC;
    }
    total += n;
  }
  sceIoClose(fd);
  return total;
}

static int sfoValid(const void *buffer, size_t size) {
  if (!buffer || size < sizeof(SfoHeader)) return 0;
  const SfoHeader *header = buffer;
  return header->magic == 0x46535000 && header->keyofs >= sizeof(*header) &&
         header->keyofs <= header->valofs && header->valofs <= size &&
         header->count <= (header->keyofs - sizeof(*header)) / sizeof(SfoEntry);
}

static int sfoString(const void *buffer, size_t size, const char *name, char *string, size_t length) {
  if (!sfoValid(buffer, size) || !length)
    return VITASHELL_ERROR_INVALID_MAGIC;
  const SfoHeader *header = buffer;
  const SfoEntry *entries = (const SfoEntry *)((const uint8_t *)buffer + sizeof(*header));
  for (uint32_t i = 0; i < header->count; i++) {
    const SfoEntry *entry = &entries[i];
    if (entry->nameofs >= header->valofs - header->keyofs) continue;
    const uint32_t keyOffset = header->keyofs + entry->nameofs;
    const char *key = (const char *)buffer + keyOffset;
    if (!memchr(key, '\0', header->valofs - keyOffset) || strcmp(key, name)) continue;
    if (entry->type != 2 || entry->dataofs > size - header->valofs ||
        entry->valsize > size - header->valofs - entry->dataofs)
      return VITASHELL_ERROR_INVALID_MAGIC;
    size_t count = entry->valsize < length - 1 ? entry->valsize : length - 1;
    memcpy(string, (const char *)buffer + header->valofs + entry->dataofs, count);
    string[count] = '\0';
    return 0;
  }
  return VITASHELL_ERROR_NOT_FOUND;
}

/* Keep the SFO layout and all other fields. The Vita can pick a localized
 * TITLE/STITLE field, so change the fallback and each existing translation. */
static int setSfoTitle(void *buffer, size_t size, const char *title) {
  const size_t length = strlen(title) + 1;
  if (length <= 1 || length > FM_VPK_TITLE_MAX_BYTES + 1 || !sfoValid(buffer, size))
    return VITASHELL_ERROR_INVALID_MAGIC;

  uint8_t *bytes = buffer;
  const SfoHeader *header = buffer;
  SfoEntry *entries = (SfoEntry *)(bytes + sizeof(*header));
  const size_t valueSize = size - header->valofs;
  int haveTitle = 0;
  for (uint32_t i = 0; i < header->count; ++i) {
    SfoEntry *entry = &entries[i];
    if (entry->nameofs >= header->valofs - header->keyofs) continue;
    const char *key = (const char *)bytes + header->keyofs + entry->nameofs;
    const char *end = memchr(key, '\0', header->valofs - header->keyofs - entry->nameofs);
    if (!end) continue;
    const char *name = *key == 'S' ? key + 1 : key;
    if (strncmp(name, "TITLE", 5)) continue;
    const char *suffix = name + 5;
    if (*suffix && !(end - suffix == 3 && suffix[0] == '_' &&
        isdigit((unsigned char)suffix[1]) && isdigit((unsigned char)suffix[2])))
      continue;

    if (entry->type != 2 || entry->dataofs > valueSize ||
        entry->totalsize > valueSize - entry->dataofs ||
        entry->valsize > entry->totalsize || length > entry->totalsize)
      return VITASHELL_ERROR_INVALID_MAGIC;
    const size_t valueEnd = (size_t)entry->dataofs + entry->totalsize;
    for (uint32_t j = 0; j < header->count; ++j) {
      const SfoEntry *other = &entries[j];
      if (other->dataofs > valueSize || other->totalsize > valueSize - other->dataofs)
        return VITASHELL_ERROR_INVALID_MAGIC;
      if (i != j && entry->dataofs < (size_t)other->dataofs + other->totalsize &&
          other->dataofs < valueEnd)
        return VITASHELL_ERROR_INVALID_MAGIC;
    }
    uint8_t *value = bytes + header->valofs + entry->dataofs;
    memset(value, 0, entry->totalsize);
    memcpy(value, title, length);
    entry->valsize = length;
    if (*key != 'S') haveTitle = 1;
  }

  return haveTitle ? 0 : VITASHELL_ERROR_INVALID_MAGIC;
}

static int rewritePackageTitle(const char *title) {
  const char *path = FM_PACKAGE_DIR "/sce_sys/param.sfo";
  void *buffer = NULL;
  const int size = readWhole(path, &buffer);
  if (size < 0) return size;

  int result = setSfoTitle(buffer, size, title);
  if (!result) {
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_TRUNC, 0);
    if (fd < 0) result = fd;
    else {
      int offset = 0;
      result = 0;
      while (offset < size) {
        int written = sceIoWrite(fd, (const uint8_t *)buffer + offset, size - offset);
        if (written <= 0) {
          result = written < 0 ? written : VITASHELL_ERROR_INTERNAL;
          break;
        }
        offset += written;
      }
      const int closeResult = sceIoClose(fd);
      if (!result && closeResult < 0) result = closeResult;
    }
  }
  free(buffer);
  return result;
}

int readSfoInfo(const char *path, SfoInfo *info) {
  if (!path || !info) return VITASHELL_ERROR_NOT_FOUND;
  memset(info, 0, sizeof(*info));
  void *sfo = NULL;
  const int size = readWhole(path, &sfo);
  if (size < 0) return size;
  if (!sfoValid(sfo, size)) {
    free(sfo);
    return VITASHELL_ERROR_INVALID_MAGIC;
  }
  sfoString(sfo, size, "TITLE", info->title, sizeof(info->title));
  if (!info->title[0]) sfoString(sfo, size, "TITLE_00", info->title, sizeof(info->title));
  sfoString(sfo, size, "TITLE_ID", info->titleid, sizeof(info->titleid));
  sfoString(sfo, size, "APP_VER", info->version, sizeof(info->version));
  if (!info->version[0]) sfoString(sfo, size, "VERSION", info->version, sizeof(info->version));
  sfoString(sfo, size, "CATEGORY", info->category, sizeof(info->category));
  free(sfo);
  return 0;
}

static uint32_t be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void fpkg_hmac(const uint8_t *data, unsigned int len, uint8_t hmac[16]) {
  SHA1_CTX ctx;
  uint8_t sha1[20];
  uint8_t buf[64];

  sha1_init(&ctx);
  sha1_update(&ctx, data, len);
  sha1_final(&ctx, sha1);

  memset(buf, 0, 64);
  memcpy(&buf[0], &sha1[4], 8);
  memcpy(&buf[8], &sha1[4], 8);
  memcpy(&buf[16], &sha1[12], 4);
  buf[20] = sha1[16];
  buf[21] = sha1[1];
  buf[22] = sha1[2];
  buf[23] = sha1[3];
  memcpy(&buf[24], &buf[16], 8);

  sha1_init(&ctx);
  sha1_update(&ctx, buf, 64);
  sha1_final(&ctx, sha1);
  memcpy(hmac, sha1, 16);
}

static int makeHeadBin(char *titleid_out) {
  uint8_t hmac[16];
  uint32_t off, len, out;

  void *sfo = NULL;
  int res = readWhole(FM_PACKAGE_DIR "/sce_sys/param.sfo", &sfo);
  if (res < 0)
    return res;

  char titleid[12];
  memset(titleid, 0, sizeof(titleid));
  sfoString(sfo, res, "TITLE_ID", titleid, sizeof(titleid));
  char contentid[48];
  memset(contentid, 0, sizeof(contentid));
  sfoString(sfo, res, "CONTENT_ID", contentid, sizeof(contentid));
  free(sfo);

  if (strlen(titleid) != 9)
    return VITASHELL_ERROR_INVALID_TITLEID;
  for (int i = 0; i < 9; i++)
    if (islower((unsigned char)titleid[i]))
      return VITASHELL_ERROR_INVALID_TITLEID;
  strcpy(titleid_out, titleid);

  SceIoStat stat;
  if (sceIoGetstat(HEAD_BIN, &stat) >= 0)
    return 0;

  uint8_t *head = NULL;
  int size = readWhole(HEAD_BIN_TEMPLATE, (void **)&head);
  if (size < 0)
    return size;

  char full_title_id[48];
  snprintf(full_title_id, sizeof(full_title_id), "EP9000-%s_00-0000000000000000", titleid);
  strncpy((char *)&head[0x30], strlen(contentid) > 0 ? contentid : full_title_id, 48);

  len = be32(&head[0xD0]);
  fpkg_hmac(&head[0], len, hmac);
  memcpy(&head[len], hmac, 16);

  off = be32(&head[0x8]);
  len = be32(&head[0x10]);
  out = be32(&head[0xD4]);
  fpkg_hmac(&head[off], len - 64, hmac);
  memcpy(&head[out], hmac, 16);

  len = be32(&head[0xE8]);
  fpkg_hmac(&head[0], len, hmac);
  memcpy(&head[len], hmac, 16);

  sceIoMkdir(FM_PACKAGE_DIR "/sce_sys/package", 0777);
  SceUID fd = sceIoOpen(HEAD_BIN, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (fd >= 0) {
    sceIoWrite(fd, head, size);
    sceIoClose(fd);
  }
  free(head);
  return fd < 0 ? fd : 0;
}

static volatile int s_finalizing;
int fm_install_is_finalizing(void){return s_finalizing;}
static int promoteStat(const char *path){SceIoStat stat;return sceIoGetstat(path,&stat);}
static int promoteStart(const char *path){return scePromoterUtilityPromotePkgWithRif(path,0);}
static void promotePause(void){sceKernelDelayThread(100000);}
static int promoteApp(const char *path) {
  fm_proto_log("install-promote-start",0);
  // ScePaf is already loaded by this application, which ScePromoterUtil needs.
  int res = sceSysmoduleLoadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
  fm_proto_log("install-load-promoter",res);
  if (res < 0)
    return res;
  res = scePromoterUtilityInit();
  fm_proto_log("install-init-promoter",res);
  if (res < 0) {
    sceSysmoduleUnloadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
    return res;
  }
  FmPromoteIo io={promoteStat,sceIoRename,promoteStart,scePromoterUtilityGetState,scePromoterUtilityGetResult,promotePause,fm_proto_log};
  s_finalizing=1;
  int promote=fm_promote_stage(path,&io);
  fm_proto_log("install-promote-result",promote);
  int exited=scePromoterUtilityExit();fm_proto_log("install-promoter-exit",exited);
  int unloaded=sceSysmoduleUnloadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);fm_proto_log("install-promoter-unload",unloaded);
  s_finalizing=0;
  fm_memory_sample("after-promoter-cleanup");
  return promote;
}

static int appRegistered(const char *titleid) {
  int res = sceSysmoduleLoadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
  fm_proto_log("install-load-promoter",res);
  if (res < 0)
    return res;
  res = scePromoterUtilityInit();
  fm_proto_log("install-init-promoter",res);
  if (res < 0) {
    sceSysmoduleUnloadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
    return res;
  }
  int detail = 0;
  int exists = scePromoterUtilityCheckExist(titleid, &detail);
  scePromoterUtilityExit();
  sceSysmoduleUnloadModuleInternal(SCE_SYSMODULE_INTERNAL_PROMOTER_UTIL);
  if (detail < 0)
    return detail;
  return exists >= 0 ? 1 : 0;
}

static int folderTitleId(const char *folder, char *titleid) {
  char path[MAX_PATH_LENGTH];
  snprintf(path, sizeof(path), "%s/sce_sys/param.sfo", folder);
  void *sfo = NULL;
  int res = readWhole(path, &sfo);
  if (res < 0) return res;
  char parsed[12];
  memset(parsed, 0, sizeof(parsed));
  res = sfoString(sfo, res, "TITLE_ID", parsed, sizeof(parsed));
  free(sfo);
  if (res < 0 || strlen(parsed) != 9) return VITASHELL_ERROR_INVALID_TITLEID;
  for (int i = 0; i < 9; ++i)
    if (islower((unsigned char)parsed[i])) return VITASHELL_ERROR_INVALID_TITLEID;
  if (titleid) strcpy(titleid, parsed);
  return 0;
}

int isAppFolder(const char *folder) {
  return folderTitleId(folder, NULL) >= 0;
}

static int makeParents(char *path) {
  for(char *p=strchr(path,'/');p;p=strchr(p+1,'/')) {
    *p=0;
    int result=sceIoMkdir(path,0777);
    if(result<0 && (uint32_t)result!=0x80010011u) {
      fm_proto_log("install-create-directory-failed",result);fm_proto_log(path,result);
      *p='/';return result;
    }
    *p='/';
  }
  return 0;
}

enum VpkPreviewMode { VpkPreview_Full, VpkPreview_Icon, VpkPreview_Metadata };

static int readVpkPreview(const char *vpk, VpkInfo *info, enum VpkPreviewMode mode) {
  struct archive *a = archive_read_new();
  archive_read_support_format_zip(a);
  if (archive_read_open_filename(a, vpk, 64 * 1024) != ARCHIVE_OK) {
    archive_read_free(a);
    return VITASHELL_ERROR_INVALID_MAGIC;
  }
  int found = 0;
  struct archive_entry *e;
  while (found < 2 && archive_read_next_header(a, &e) == ARCHIVE_OK) {
    const char *name = archive_entry_pathname(e);
    int isSfo = mode != VpkPreview_Icon && name && strcmp(name, "sce_sys/param.sfo") == 0;
    int isIcon = mode != VpkPreview_Metadata && name && strcmp(name, "sce_sys/icon0.png") == 0;
    if (!isSfo && !isIcon)
      continue;
    int64_t size = archive_entry_size(e);
    if (size <= 0 || size > 4 * 1024 * 1024)
      continue;
    uint8_t *buf = malloc(size);
    if (!buf)
      break;
    if (archive_read_data(a, buf, size) != size) {
      free(buf);
      continue;
    }
    found++;
    if (isSfo) {
      sfoString(buf, size, "TITLE", info->title, sizeof(info->title));
      sfoString(buf, size, "APP_VER", info->version, sizeof(info->version));
      sfoString(buf, size, "TITLE_ID", info->titleid, sizeof(info->titleid));
      free(buf);
      if (mode == VpkPreview_Metadata) break;
    } else {
      info->icon = buf;
      info->iconSize = (uint32_t)size;
      if (mode == VpkPreview_Icon) break;
    }
  }
  archive_read_free(a);
  if (mode == VpkPreview_Full) inspectVpkAssets(vpk, &info->assets);
  return found ? 0 : VITASHELL_ERROR_NOT_FOUND;
}

int readVpkInfo(const char *vpk, VpkInfo *info) {
  return readVpkPreview(vpk, info, VpkPreview_Full);
}

int readVpkMetadata(const char *vpk, VpkInfo *info) {
  memset(info,0,sizeof(*info));
  return readVpkPreview(vpk, info, VpkPreview_Metadata);
}

int readVpkTitleId(const char *vpk, char *titleid) {
  VpkInfo info = {0};
  int result = readVpkPreview(vpk, &info, VpkPreview_Metadata);
  if (result < 0) return result;
  if (strlen(info.titleid) != 9) return VITASHELL_ERROR_INVALID_TITLEID;
  for (unsigned i = 0; i < 9; ++i)
    if (islower((unsigned char)info.titleid[i])) return VITASHELL_ERROR_INVALID_TITLEID;
  strcpy(titleid, info.titleid);
  return 0;
}

int readVpkIcon(const char *vpk, void **icon, uint32_t *size) {
  VpkInfo info = {0};
  int result = readVpkPreview(vpk, &info, VpkPreview_Icon);
  *icon = info.icon;
  *size = info.iconSize;
  return result;
}

int readAppFolderInfo(const char *folder, VpkInfo *info) {
  if (!folder || !info) return VITASHELL_ERROR_NOT_FOUND;
  memset(info, 0, sizeof(*info));
  char path[MAX_PATH_LENGTH];
  snprintf(path, sizeof(path), "%s/sce_sys/param.sfo", folder);
  void *sfo = NULL;
  int size = readWhole(path, &sfo);
  if (size < 0) return size;
  sfoString(sfo, size, "TITLE", info->title, sizeof(info->title));
  sfoString(sfo, size, "APP_VER", info->version, sizeof(info->version));
  sfoString(sfo, size, "TITLE_ID", info->titleid, sizeof(info->titleid));
  free(sfo);

  snprintf(path, sizeof(path), "%s/sce_sys/icon0.png", folder);
  size = readWhole(path, &info->icon);
  if (size > 0 && size <= 4 * 1024 * 1024)
    info->iconSize = (uint32_t)size;
  else {
    free(info->icon);
    info->icon = NULL;
    info->iconSize = 0;
  }
  return 0;
}

int64_t archiveTotalSize(const char *path) {
  struct archive *a = archive_read_new();
  // VPKs are ZIP files on seekable local storage. Read their central directory
  // instead of allowing a streaming reader to walk large compressed payloads.
  archive_read_support_format_zip_seekable(a);
  archive_read_support_filter_none(a);
  if (archive_read_open_filename(a, path, 64 * 1024) != ARCHIVE_OK) {
    archive_read_free(a);
    return VITASHELL_ERROR_INVALID_MAGIC;
  }
  int64_t total = 0;
  struct archive_entry *e;
  while (archive_read_next_header(a, &e) == ARCHIVE_OK)
    total += archive_entry_size(e);
  archive_read_free(a);
  return total;
}

static int extract(const char *archive_path, const char *dest, FileProcessParam *param, int metadata, uint32_t *sfo_crc) {
  struct archive *a = archive_read_new();
  archive_read_support_format_zip_seekable(a);
  archive_read_support_filter_none(a);
  if (archive_read_open_filename(a, archive_path, 64 * 1024) != ARCHIVE_OK) {
    archive_read_free(a);
    return VITASHELL_ERROR_INVALID_MAGIC;
  }

  void *buf = malloc(TRANSFER_SIZE);
  if(!buf){archive_read_free(a);return VITASHELL_ERROR_NO_MEMORY;}
  int result = 1;
  uint64_t metadataBytes = 0;
  struct archive_entry *e;
  char out[MAX_PATH_LENGTH];

  while (result > 0 && archive_read_next_header(a, &e) == ARCHIVE_OK) {
    const char *name = archive_entry_pathname(e);
    if (!name || strstr(name, ".."))
      continue;
    if (metadata && (!fm_zip_prepared_metadata(name) || !strcmp(name, "sce_sys/package/head.bin"))) continue;
    if (metadata) {
      unsigned depth=0;
      for(const char *p=name;*p;++p) if(*p=='/' && ++depth>=64) { result=VITASHELL_ERROR_INVALID_MAGIC; break; }
      if(result<0) break;
      int64_t size = archive_entry_size(e);
      if (size < 0 || (uint64_t)size > 64 * 1024 * 1024 - metadataBytes) { result = VITASHELL_ERROR_INVALID_MAGIC; break; }
      metadataBytes += size;
    }
    const int isSfo = sfo_crc && !strcmp(name, "sce_sys/param.sfo");
    if (isSfo) *sfo_crc = 0;
    int pathLength=snprintf(out,sizeof(out),"%s/%s",dest,name);
    if(pathLength<0||pathLength>=(int)sizeof(out)){fm_proto_log("install-path-too-long",pathLength);result=VITASHELL_ERROR_INVALID_MAGIC;break;}

    if (archive_entry_filetype(e) == AE_IFDIR) {
      int made=makeParents(out);
      if(made>=0)made=sceIoMkdir(out,0777);
      if(made<0&&(uint32_t)made!=0x80010011u){result=made;fm_proto_log("install-directory-member-failed",made);fm_proto_log(name,made);break;}
      continue;
    }

    result=makeParents(out);
    if(result<0)break;
    result=1;
    SceUID fd = sceIoOpen(out, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) {
      fm_proto_log("install-open-member-failed",fd);fm_proto_log(name,fd);
      result = fd;
      break;
    }
    for (;;) {
      la_ssize_t n = archive_read_data(a, buf, TRANSFER_SIZE);
      if (n < 0) {
        fm_proto_log("install-read-member-failed",(int)n);fm_proto_log(name,archive_errno(a));
        result = VITASHELL_ERROR_INTERNAL;
        break;
      }
      if (n == 0)
        break;
      if (isSfo) *sfo_crc = crc32(*sfo_crc, buf, n);
      la_ssize_t written = 0;
      while (written < n) {
        int w = sceIoWrite(fd, (const char *)buf + written, n - written);
        if (w <= 0) { fm_proto_log("install-write-member-failed",w);fm_proto_log(name,w);result = w < 0 ? w : VITASHELL_ERROR_INTERNAL; break; }
        written += w;
      }
      if (result <= 0) break;
      if (param) {
        if (param->value)
          *param->value += n;
        if (param->SetProgress)
          param->SetProgress(param->value ? *param->value : 0, param->max);
        if (param->cancelHandler && param->cancelHandler()) {
          result = 0;
          break;
        }
      }
    }
    int closed=sceIoClose(fd);
    if(closed<0&&result>0){fm_proto_log("install-close-member-failed",closed);fm_proto_log(name,closed);result=closed;}
  }

  free(buf);
  archive_read_free(a);
  return result;
}

static int preparePackage(const char *vpk, FileProcessParam *param, char *titleid, const char *title, int metadata, uint32_t *sfo_crc) {
  removePath(FM_PACKAGE_DIR, NULL);
  sceIoMkdir(FM_PACKAGE_DIR, 0777);

  fm_proto_log("install-source",metadata);fm_proto_log(vpk,metadata);
  int res = extract(vpk, FM_PACKAGE_DIR, param, metadata, sfo_crc);
  fm_proto_log("install-extract-result",res);
  if (res <= 0) {
    removePath(FM_PACKAGE_DIR, NULL);
    return res;
  }

  VpkAssetReport assets;
  res = normalizeExtractedVpkAssets(FM_PACKAGE_DIR, &assets);
  fm_proto_log("install-normalize-assets",res);
  if (res < 0 || assets.invalid) {
    removePath(FM_PACKAGE_DIR, NULL);
    return VITASHELL_ERROR_INVALID_MAGIC;
  }

  if (title && *title) {
    res = rewritePackageTitle(title);
    if (res < 0) {
      removePath(FM_PACKAGE_DIR, NULL);
      return res;
    }
  }

  res = makeHeadBin(titleid);
  fm_proto_log("install-head-result",res);
  if (res < 0) {
    removePath(FM_PACKAGE_DIR, NULL);
    return res;
  }

  return 1;
}

int prepareVpkWithTitle(const char *vpk, FileProcessParam *param, char *titleid, const char *title) {
  return preparePackage(vpk, param, titleid, title, 0, NULL);
}
int prepareVpkMetadata(const char *vpk, FileProcessParam *param, char *titleid, const char *title, uint32_t *sfo_crc) {
  return preparePackage(vpk, param, titleid, title, 1, sfo_crc);
}
int prepareVpk(const char *vpk, FileProcessParam *param, char *titleid) {
  return prepareVpkWithTitle(vpk, param, titleid, NULL);
}

int installVpkWithTitle(const char *vpk, FileProcessParam *param, char *titleid, const char *title) {
  char packageId[12] = {0};
  int check = readVpkTitleId(vpk, packageId);
  if (check < 0) return check;
  // Updating the running application is handed to the Shell helper instead.
  if (!strcmp(packageId, FM_TITLEID)) return (int)0x80010010;
  int res = prepareVpkWithTitle(vpk, param, titleid, title);
  if (res <= 0) return res;
  if (!strcmp(titleid, FM_TITLEID)) {
    removePath(FM_PACKAGE_DIR, NULL);
    return (int)0x80010010;
  }

  res = promoteApp(FM_PACKAGE_DIR);
  // The promoter moves the files away; whatever is left is debris.
  removePath(FM_PACKAGE_DIR, NULL);
  return res < 0 ? res : 1;
}

int installVpk(const char *vpk, FileProcessParam *param, char *titleid) {
  return installVpkWithTitle(vpk, param, titleid, NULL);
}

int installAppFolder(const char *folder, FileProcessParam *param, char *titleid) {
  char parsed[12] = { 0 };
  if (!titleid) titleid = parsed;
  int res = folderTitleId(folder, titleid);
  if (res < 0) return res;
  if (!strcmp(titleid, FM_TITLEID)) return (int)0x80010010;

  removePath(FM_PACKAGE_DIR, NULL);
  res = copyPath(folder, FM_PACKAGE_DIR, param);
  if (res <= 0) {
    removePath(FM_PACKAGE_DIR, NULL);
    return res;
  }
  res = makeHeadBin(titleid);
  fm_proto_log("install-head-result",res);
  if (res < 0) {
    removePath(FM_PACKAGE_DIR, NULL);
    return res;
  }
  res = promoteApp(FM_PACKAGE_DIR);
  removePath(FM_PACKAGE_DIR, NULL);
  return res < 0 ? res : 1;
}

int refreshLiveAreaApp(const char *folder, char *titleid) {
  char parsed[12] = { 0 };
  int res = folderTitleId(folder, parsed);
  if (res < 0) return res;
  if (titleid) strcpy(titleid, parsed);

  // Never promote the running application, and never feed an already-installed
  // ux0:app directory directly to PromoterUtil. PromotePkg moves its input and
  // doing that in place corrupted the browser process after a LiveArea sync.
  if (strcmp(parsed, FM_TITLEID) == 0) return 0;
  res = appRegistered(parsed);
  if (res != 0) return res < 0 ? res : 0;

  // VitaShell stages unregistered applications at this exact path before
  // promotion. Restore the original folder if promotion fails.
  SceIoStat stat;
  memset(&stat, 0, sizeof(stat));
  if (sceIoGetstat(LIVEAREA_STAGE, &stat) >= 0)
    return SCE_ERROR_ERRNO_EEXIST;
  res = sceIoRename(folder, LIVEAREA_STAGE);
  if (res < 0) return res;
  res = promoteApp(LIVEAREA_STAGE);
  if (res < 0) {
    sceIoRename(LIVEAREA_STAGE, folder);
    return res;
  }
  return 1;
}

int refreshLiveAreaAll(const char *appsRoot, uint32_t *refreshed) {
  SceUID dfd = sceIoDopen(appsRoot);
  if (dfd < 0) return dfd;
  uint32_t count = 0;
  int result = 1;
  SceIoDirent entry;
  while (1) {
    memset(&entry, 0, sizeof(entry));
    int read = sceIoDread(dfd, &entry);
    if (read <= 0) break;
    if (entry.d_name[0] == '.' && (!entry.d_name[1] || (entry.d_name[1] == '.' && !entry.d_name[2]))) continue;
    if (!SCE_S_ISDIR(entry.d_stat.st_mode)) continue;
    char folder[MAX_PATH_LENGTH];
    snprintf(folder, sizeof(folder), "%s/%s", appsRoot, entry.d_name);
    if (!isAppFolder(folder)) continue;
    int current = refreshLiveAreaApp(folder, NULL);
    if (current < 0) {
      result = current;
      break;
    }
    if (current > 0) ++count;
  }
  sceIoDclose(dfd);
  if (refreshed) *refreshed = count;
  return count && result > 0 ? 1 : result;
}
