#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <archive.h>
#include <archive_entry.h>
#include "core/install.h"
#include "core/update_version.h"

static int validVersion(const char *text) {
  if (!text[0]) return 0;
  int dots=0, digits=0;
  for (; *text; ++text) {
    if (*text=='.' && digits && dots<3) { ++dots; digits=0; }
    else if (*text>='0' && *text<='9' && digits<4) ++digits;
    else return 0;
  }
  return digits>0;
}

int fmParseBuildInfo(const char *text, FmBuildInfo *info) {
  FmBuildInfo parsed={0};FmBuildInfo *output=info;
  memset(output,0,sizeof(*output));info=&parsed;
  unsigned format=0;
  if (sscanf(text,"format=%u\nversion=%15s\nbuild=%14s\nfingerprint=%40s",
      &format,info->version,info->build,info->fingerprint)!=4 || format!=1 ||
      !validVersion(info->version) || strlen(info->build)!=14 || strlen(info->fingerprint)!=40) return -1;
  for (unsigned i=0;i<14;++i) if (info->build[i]<'0'||info->build[i]>'9') return -1;
  for (unsigned i=0;i<40;++i) if (!((info->fingerprint[i]>='0'&&info->fingerprint[i]<='9')||
      (info->fingerprint[i]>='a'&&info->fingerprint[i]<='f'))) return -1;
  *output=parsed;return 0;
}

int fmCompareBuilds(const FmBuildInfo *package, const FmBuildInfo *installed) {
  if (!validVersion(package->version)||!validVersion(installed->version)) return FM_VERSION_UNKNOWN;
  const char *left=package->version,*right=installed->version;
  for (unsigned i=0;i<4;++i) {
    unsigned a=(unsigned)strtoul(left,NULL,10),b=(unsigned)strtoul(right,NULL,10);
    if (a!=b) return a>b?FM_VERSION_NEWER:FM_VERSION_OLDER;
    const char *dot=strchr(left,'.');left=dot?dot+1:"0";
    dot=strchr(right,'.');right=dot?dot+1:"0";
  }
  if (package->fingerprint[0] && !strcmp(package->fingerprint,installed->fingerprint)) return FM_VERSION_SAME;
  if (!package->build[0]||!installed->build[0]) return FM_VERSION_UNKNOWN;
  int order=strcmp(package->build,installed->build);
  return order?order>0?FM_VERSION_NEWER:FM_VERSION_OLDER:FM_VERSION_UNKNOWN;
}

int fmReadBuildInfo(const char *path, FmBuildInfo *info) {
  memset(info,0,sizeof(*info));
  FILE *file=fopen(path,"rb");
  if (!file) { memset(info,0,sizeof(*info));return -1; }
  char text[256]={0};size_t size=fread(text,1,sizeof(text)-1,file);int failed=ferror(file);fclose(file);
  return failed||size==sizeof(text)-1?-1:fmParseBuildInfo(text,info);
}

int fmInspectUpdate(const char *vpk, FmBuildInfo *package, FmBuildInfo *installed) {
  memset(package,0,sizeof(*package));memset(installed,0,sizeof(*installed));
  SfoInfo sfo={0};
  if (fmReadBuildInfo("app0:" FM_BUILD_FILE,installed)<0 && readSfoInfo("app0:sce_sys/param.sfo",&sfo)>=0)
    snprintf(installed->version,sizeof(installed->version),"%s",sfo.version);
  struct archive *archive=archive_read_new();
  if (!archive) return FM_VERSION_UNKNOWN;
  archive_read_support_format_zip(archive);
  if (archive_read_open_filename(archive,vpk,65536)!=ARCHIVE_OK) {archive_read_free(archive);return FM_VERSION_UNKNOWN;}
  struct archive_entry *entry;
  while (archive_read_next_header(archive,&entry)==ARCHIVE_OK) {
    const char *name=archive_entry_pathname(entry);
    if (!name||strcmp(name,FM_BUILD_FILE)) continue;
    int64_t size=archive_entry_size(entry);
    char text[256]={0};
    if (size>0 && size<(int64_t)sizeof(text) && archive_read_data(archive,text,(size_t)size)==size)
      fmParseBuildInfo(text,package);
    break;
  }
  archive_read_free(archive);
  if (!package->version[0]) {
    // Old VPKs carry APP_VER but no build order. Read only their small SFO.
    VpkInfo info={0};
    if (readVpkMetadata(vpk,&info)>=0) snprintf(package->version,sizeof(package->version),"%s",info.version);
  }
  return fmCompareBuilds(package,installed);
}

int fmWriteUpdateReceipt(uint32_t token, const char *package) {
  FmUpdateReceipt receipt={0};receipt.token=token;
  char path[256];snprintf(path,sizeof(path),"%s/" FM_BUILD_FILE,package);
  fmReadBuildInfo(path,&receipt.expected);
  FILE *file=fopen(FM_UPDATE_RECEIPT ".tmp","wb");if(!file)return -1;
  int ok=fwrite(&receipt,1,sizeof(receipt),file)==sizeof(receipt);
  if (fclose(file))ok=0;
  if (!ok) {remove(FM_UPDATE_RECEIPT ".tmp");return -1;}
  // Keep the last receipt when starting a further update. FAT rename does not
  // replace an existing destination on every Vita filesystem implementation.
  FILE *previous=fopen(FM_UPDATE_RECEIPT,"rb");
  int backedUp=previous!=NULL;
  if (previous) {
    fclose(previous);remove(FM_UPDATE_LAST);
    if (rename(FM_UPDATE_RECEIPT,FM_UPDATE_LAST)) {remove(FM_UPDATE_RECEIPT ".tmp");return -1;}
  }
  if (rename(FM_UPDATE_RECEIPT ".tmp",FM_UPDATE_RECEIPT)) {
    if (backedUp) rename(FM_UPDATE_LAST,FM_UPDATE_RECEIPT);
    remove(FM_UPDATE_RECEIPT ".tmp");return -1;
  }
  return 0;
}

int fmReadUpdateReceipt(FmUpdateReceipt *receipt) {
  FILE *file=fopen(FM_UPDATE_RECEIPT,"rb");if(!file)return -1;
  int ok=fread(receipt,1,sizeof(*receipt),file)==sizeof(*receipt);fclose(file);
  if (!ok||receipt->expected.version[15]||receipt->expected.build[14]||receipt->expected.fingerprint[40])return -1;
  return 0;
}
void fmArchiveUpdateReceipt(void) {remove(FM_UPDATE_LAST);rename(FM_UPDATE_RECEIPT,FM_UPDATE_LAST);}
