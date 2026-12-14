#include <archive.h>
#include <archive_entry.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <errno.h>

#include "legacy/vitashell_error.h"
#include "core/archive_ops.h"
#include "core/theme_asset_map.h"
#include "core/archive_temp.h"

#define ARCHIVE_BUFFER_SIZE (512 * 1024)

static void archiveFailure(struct archive *a,const char *phase){
  SceUID fd=sceIoOpen("ux0:data/FileManager/archive.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
  if(fd<0)return;
  char message[384];const char *error=archive_error_string(a);
  int n=snprintf(message,sizeof(message),"%s: errno=%d %s\n",phase,archive_errno(a),error?error:"unknown");
  if(n>0)sceIoWrite(fd,message,n<(int)sizeof(message)?n:(int)sizeof(message)-1);sceIoClose(fd);
}
static const char *entryName(struct archive_entry *entry){
  const char *name=archive_entry_pathname_utf8(entry);return name?name:archive_entry_pathname(entry);
}

static int cancelled(FileProcessParam *param) {
  return param && param->cancelHandler && param->cancelHandler();
}

static void progressed(FileProcessParam *param, uint64_t amount) {
  if (!param) return;
  if (param->value) *param->value += amount;
  if (param->SetProgress) param->SetProgress(param->value ? *param->value : 0, param->max);
}

static int safeArchivePath(const char *path, char *normalized) {
  if (!path || !*path || path[0] == '/' || path[0] == '\\' || strchr(path, ':')) return 0;
  size_t size = 0;
  const char *part = path;
  while (*part) {
    while (*part == '/' || *part == '\\') part++;
    const char *end = part;
    while (*end && *end != '/' && *end != '\\') end++;
    size_t length = end - part;
    if (length == 2 && part[0] == '.' && part[1] == '.') return 0;
    if (length && !(length == 1 && part[0] == '.')) {
      if (size + length + (size != 0) >= MAX_PATH_LENGTH) return 0;
      if (size) normalized[size++] = '/';
      memcpy(normalized + size, part, length);
      size += length;
    }
    part = end;
  }
  normalized[size] = '\0';
  return size != 0;
}

static int memberType(struct archive_entry *entry) {
  if (archive_entry_symlink(entry) || archive_entry_hardlink(entry)) return 0;
  mode_t type = archive_entry_filetype(entry);
  return type == AE_IFREG || type == AE_IFDIR ? type : 0;
}

static int selected(const char *name, const char *const *members, unsigned count) {
  if (!count) return 1;
  for (unsigned i = 0; i < count; ++i) {
    size_t length = strlen(members[i]);
    if (!strncmp(name, members[i], length) && (!name[length] || name[length] == '/'))
      return 1;
  }
  return 0;
}

// The caller selects the first .rar. Libarchive consumes subsequent volumes
// as one stream and makes its own copies of the filenames on open.
static int openVolumes(struct archive *reader, const char *path) {
  const char *ext = strrchr(path, '.');
  if (!ext || strcasecmp(ext, ".rar"))
    return archive_read_open_filename(reader, path, ARCHIVE_BUFFER_SIZE);

  const char *digits = ext;
  while (digits > path && digits[-1] >= '0' && digits[-1] <= '9') --digits;
  size_t width = ext - digits;
  int usePart = width && width <= 6 && digits - path >= 5 && !strncasecmp(digits - 5, ".part", 5);
  int first = 0;
  if (usePart) {
    first = atoi(digits);
    if (first < 0 || first > 1) return ARCHIVE_FATAL;
  }

  enum { lastVolume = 999 };
  const char **parts = calloc(lastVolume + 2, sizeof(*parts));
  if (!parts) return ARCHIVE_FATAL;
  parts[0] = path;
  unsigned count = 1;
  int result = ARCHIVE_OK;
  for (int number = usePart ? first + 1 : 0; number <= lastVolume; ++number) {
    char name[MAX_PATH_LENGTH];
    int length;
    if (usePart)
      length = snprintf(name, sizeof(name), "%.*s%0*d%s",
          (int)(digits - path), path, (int)width, number, ext);
    else {
      char letter = ext[1] + number / 100;
      length = snprintf(name, sizeof(name), "%.*s.%c%02d",
          (int)(ext - path), path, letter, number % 100);
    }
    SceIoStat stat;
    if (length < 0 || length >= (int)sizeof(name) || sceIoGetstat(name, &stat) < 0 ||
        SCE_S_ISDIR(stat.st_mode)) break;
    parts[count] = strdup(name);
    if (!parts[count]) { result = ARCHIVE_FATAL; break; }
    ++count;
  }
  if (result == ARCHIVE_OK) {
    result = count > 1 ? archive_read_open_filenames(reader, parts, ARCHIVE_BUFFER_SIZE)
        : archive_read_open_filename(reader, path, ARCHIVE_BUFFER_SIZE);
  }
  for (unsigned i = 1; i < count; ++i) free((void *)parts[i]);
  free(parts);
  return result;
}

static struct archive *openReader(const char *path, const char *password) {
  struct archive *reader = archive_read_new();
  if (!reader) return NULL;
  archive_read_support_filter_all(reader);
  archive_read_support_format_all(reader);
  if ((password && *password && archive_read_add_passphrase(reader, password) != ARCHIVE_OK) ||
      openVolumes(reader, path) != ARCHIVE_OK) {
    archive_read_free(reader);
    return NULL;
  }
  return reader;
}

static void makeParents(char *path) {
  char *first = strchr(path, '/');
  for (char *p = first; p; p = strchr(p + 1, '/')) {
    *p = 0;
    sceIoMkdir(path, 0777);
    *p = '/';
  }
}

int archiveExtractSelected(const char *archivePath, const char *destination,
    const char *const *members, unsigned count, const char *password, FileProcessParam *param) {
  struct archive *reader = openReader(archivePath, password);
  if (!reader) return VITASHELL_ERROR_INVALID_MAGIC;

  void *buffer = malloc(ARCHIVE_BUFFER_SIZE);
  if (!buffer) {
    archive_read_free(reader);
    return VITASHELL_ERROR_NO_MEMORY;
  }

  int result = sceIoMkdir(destination, 0777);
  if (result < 0) {
    free(buffer);
    archive_read_free(reader);
    return result;
  }
  result = 1;
  int found = 0;
  int headerResult = ARCHIVE_OK;
  struct archive_entry *entry;
  while (!cancelled(param) &&
      ((headerResult = archive_read_next_header(reader, &entry)) == ARCHIVE_OK || headerResult == ARCHIVE_WARN)) {
    char name[MAX_PATH_LENGTH];
    int type = memberType(entry);
    if (!type || !safeArchivePath(entryName(entry), name) || !selected(name, members, count)) {
      continue;
    }
    found = 1;
    char output[MAX_PATH_LENGTH];
    if (snprintf(output, sizeof(output), "%s/%s", destination, name) >= (int)sizeof(output)) {
      result = VITASHELL_ERROR_INTERNAL;
      break;
    }
    makeParents(output);

    if (type == AE_IFDIR) {
      int made = sceIoMkdir(output, 0777);
      if (made < 0 && (uint32_t)made != SCE_ERROR_ERRNO_EEXIST) {
        result = made;
        break;
      }
      continue;
    }
    const int zipEncrypted = (archive_format(reader) & ARCHIVE_FORMAT_BASE_MASK) == ARCHIVE_FORMAT_ZIP &&
        archive_entry_is_encrypted(entry) > 0;
    if (zipEncrypted && (!password || !*password)) {
      result = FM_ARCHIVE_PASSWORD_REQUIRED;
      break;
    }

    SceUID fd = sceIoOpen(output, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    if (fd < 0) { result = fd; break; }
    for (;;) {
      la_ssize_t read = archive_read_data(reader, buffer, ARCHIVE_BUFFER_SIZE);
      if (read < 0) {
        const char *error = archive_error_string(reader);
        result = zipEncrypted && error && (strstr(error, "passphrase") || strstr(error, "Passphrase"))
            ? FM_ARCHIVE_PASSWORD_REQUIRED : VITASHELL_ERROR_INTERNAL;
        break;
      }
      if (read == 0) break;
      int written = sceIoWrite(fd, buffer, (SceSize)read);
      if (written != read) { result = written < 0 ? written : VITASHELL_ERROR_INTERNAL; break; }
      progressed(param, (uint64_t)read);
      if (cancelled(param)) { result = 0; break; }
    }
    sceIoClose(fd);
    if (result <= 0) {
      sceIoRemove(output);
      break;
    }
  }
  if (cancelled(param)) result = 0;
  else if (result > 0 && headerResult != ARCHIVE_EOF) result = VITASHELL_ERROR_INTERNAL;
  else if (result > 0 && count && !found) result = VITASHELL_ERROR_NOT_FOUND;
  free(buffer);
  archive_read_free(reader);
  if (result <= 0) removePath(destination, NULL);
  return result;
}

int archiveExtract(const char *archivePath, const char *destination, FileProcessParam *param) {
  return archiveExtractSelected(archivePath, destination, NULL, 0, NULL, param);
}

typedef struct {
  char *path;
  uint64_t size;
  int type;
} ArchiveMember;

struct ArchiveIndex {
  ArchiveMember *members;
  unsigned count;
};

// Group descendants directly after the same folder name.
static int comparePaths(const char *a, const char *b) {
  for (; *a && *a == *b; ++a, ++b) {}
  if (!*a || !*b) return (unsigned char)*a - (unsigned char)*b;
  if (*a == '/') return -1;
  if (*b == '/') return 1;
  return (unsigned char)*a - (unsigned char)*b;
}

static int compareMembers(const void *left, const void *right) {
  return comparePaths(((const ArchiveMember *)left)->path, ((const ArchiveMember *)right)->path);
}

void archiveIndexClose(ArchiveIndex *index) {
  if (!index) return;
  for (unsigned i = 0; i < index->count; ++i) free(index->members[i].path);
  free(index->members);
  free(index);
}

int archiveIndexOpen(const char *path, ArchiveIndex **out) {
  struct archive *reader = openReader(path, NULL);
  if (!reader) return VITASHELL_ERROR_INVALID_MAGIC;
  ArchiveIndex *index = calloc(1, sizeof(*index));
  if (!index) {
    archive_read_free(reader);
    return VITASHELL_ERROR_NO_MEMORY;
  }
  unsigned capacity = 0;
  int result = 0;
  int status;
  struct archive_entry *entry;
  while ((status = archive_read_next_header(reader, &entry)) == ARCHIVE_OK || status == ARCHIVE_WARN) {
    char normalized[MAX_PATH_LENGTH];
    int type = memberType(entry);
    if (!type || !safeArchivePath(entryName(entry), normalized)) continue;
    if (index->count == capacity) {
      if (capacity > UINT32_MAX / 2 / sizeof(*index->members)) {
        result = VITASHELL_ERROR_NO_MEMORY;
        break;
      }
      capacity = capacity ? capacity * 2 : 64;
      ArchiveMember *members = realloc(index->members, capacity * sizeof(*members));
      if (!members) { result = VITASHELL_ERROR_NO_MEMORY; break; }
      index->members = members;
    }
    ArchiveMember *member = &index->members[index->count];
    member->path = strdup(normalized);
    if (!member->path) { result = VITASHELL_ERROR_NO_MEMORY; break; }
    int64_t size = archive_entry_size(entry);
    member->size = size > 0 && type == AE_IFREG ? (uint64_t)size : 0;
    member->type = type;
    ++index->count;
  }
  archive_read_free(reader);
  if (!result && status != ARCHIVE_EOF) result = VITASHELL_ERROR_INVALID_MAGIC;
  if (result < 0) {
    archiveIndexClose(index);
    return result;
  }
  if (index->count) qsort(index->members, index->count, sizeof(*index->members), compareMembers);
  *out = index;
  return 0;
}

int archiveIndexList(const ArchiveIndex *index, const char *directory,
    ArchiveListCallback callback, void *userdata) {
  if (!index) return VITASHELL_ERROR_INVALID_ARGUMENT;
  char prefix[MAX_PATH_LENGTH];
  int length = *directory ? snprintf(prefix, sizeof(prefix), "%s/", directory) : 0;
  if (length < 0 || length >= (int)sizeof(prefix)) return VITASHELL_ERROR_INVALID_ARGUMENT;
  prefix[length] = 0;

  unsigned start = 0, end = index->count;
  while (start < end) {
    unsigned middle = start + (end - start) / 2;
    if (comparePaths(index->members[middle].path, prefix) < 0) start = middle + 1;
    else end = middle;
  }

  char previous[MAX_PATH_LENGTH] = {0};
  for (unsigned i = start; i < index->count; ++i) {
    const ArchiveMember *member = &index->members[i];
    if (strncmp(member->path, prefix, length)) break;
    const char *child = member->path + length;
    const char *slash = strchr(child, '/');
    size_t childLength = slash ? (size_t)(slash - child) : strlen(child);
    if (!childLength) continue;
    if (!strncmp(previous, child, childLength) && !previous[childLength]) continue;
    memcpy(previous, child, childLength);
    previous[childLength] = 0;
    int dir = slash || member->type == AE_IFDIR;
    int result = callback(previous, dir, dir ? 0 : member->size, userdata);
    if (result < 0) return result;
  }
  return 0;
}

uint64_t archiveIndexSize(const ArchiveIndex *index, const char *const *members, unsigned count) {
  if (!index) return 0;
  uint64_t total = 0;
  for (unsigned i = 0; i < index->count; ++i) {
    const ArchiveMember *member = &index->members[i];
    if (selected(member->path, members, count)) {
      if (member->size > UINT64_MAX - total) return UINT64_MAX;
      total += member->size;
    }
  }
  return total;
}

static const char *baseName(const char *path) {
  const char *slash = strrchr(path, '/');
  return slash && slash[1] ? slash + 1 : path;
}

static int addToZip(struct archive *writer, const char *diskPath, const char *zipPath,
                    void *buffer, FileProcessParam *param, const char *themeRoot, unsigned depth) {
  if(depth>64)return VITASHELL_ERROR_INTERNAL;
  // Installation-generated credentials belong to the installed copy, not a
  // repacked homebrew VPK. The installer generates a fresh head/work pair.
  if(themeRoot && (!strcmp(zipPath,"sce_sys/package") ||
                  !strncmp(zipPath,"sce_sys/package/",16))) return 1;
  char replacement[MAX_PATH_LENGTH];
  if(themeRoot){
    const char *asset=fm_theme_asset_key(zipPath);
    if(asset){
      if(snprintf(replacement,sizeof(replacement),"%s/%s",themeRoot,asset)>=(int)sizeof(replacement))return VITASHELL_ERROR_INTERNAL;
      SceIoStat present={0};int exists=sceIoGetstat(replacement,&present)>=0;
      if(!exists&&!strcmp(asset,"bg0.png")){
        if(snprintf(replacement,sizeof(replacement),"%s/labg.png",themeRoot)>=(int)sizeof(replacement))return VITASHELL_ERROR_INTERNAL;
      }
      // Existing colour presets intentionally keep the installed startup art.
      if(exists||strcmp(asset,"startup.png"))diskPath=replacement;
    }
  }
  SceIoStat stat;
  memset(&stat, 0, sizeof(stat));
  int res = sceIoGetstat(diskPath, &stat);
  if (res < 0) return res;

  struct archive_entry *entry = archive_entry_new();
  archive_entry_set_pathname(entry, zipPath);
  archive_entry_set_perm(entry, 0777);
  if (SCE_S_ISDIR(stat.st_mode)) {
    archive_entry_set_filetype(entry, AE_IFDIR);
    archive_entry_set_size(entry, 0);
  } else {
    archive_entry_set_filetype(entry, AE_IFREG);
    archive_entry_set_size(entry, stat.st_size);
  }
  res = archive_write_header(writer, entry);
  archive_entry_free(entry);
  if (res < ARCHIVE_OK) {archiveFailure(writer,"write-header");return VITASHELL_ERROR_INTERNAL;}

  if (SCE_S_ISDIR(stat.st_mode)) {
    SceUID dir = sceIoDopen(diskPath);
    if (dir < 0) return dir;
    SceIoDirent child;
    while (!cancelled(param)) {
      memset(&child, 0, sizeof(child));
      int count = sceIoDread(dir, &child);
      if (count < 0) { res = count; break; }
      if (count == 0) { res = 1; break; }
      if(!strcmp(child.d_name,".")||!strcmp(child.d_name,".."))continue;
      char childDisk[MAX_PATH_LENGTH], childZip[MAX_PATH_LENGTH];
      if (snprintf(childDisk, sizeof(childDisk), "%s/%s", diskPath, child.d_name) >= (int)sizeof(childDisk) ||
          snprintf(childZip, sizeof(childZip), "%s/%s", zipPath, child.d_name) >= (int)sizeof(childZip)) {
        res = VITASHELL_ERROR_INTERNAL; break;
      }
      res = addToZip(writer, childDisk, childZip, buffer, param,themeRoot,depth+1);
      if (res <= 0) break;
    }
    sceIoDclose(dir);
    return cancelled(param) ? 0 : res;
  }

  SceUID fd = sceIoOpen(diskPath, SCE_O_RDONLY, 0);
  if (fd < 0) return fd;
  res = 1;
  while (!cancelled(param)) {
    int read = sceIoRead(fd, buffer, ARCHIVE_BUFFER_SIZE);
    if (read < 0) { res = read; break; }
    if (read == 0) break;
    la_ssize_t written = archive_write_data(writer, buffer, read);
    if (written != read) { archiveFailure(writer,"write-data");res = VITASHELL_ERROR_INTERNAL; break; }
    progressed(param, (uint64_t)read);
  }
  sceIoClose(fd);
  return cancelled(param) ? 0 : res;
}

static int createArchive(const char *zipPath,const char **sources,int sourceCount,int format,const char *themeRoot,FileProcessParam *param) {
  if (!zipPath || !sources || sourceCount <= 0) return VITASHELL_ERROR_INTERNAL;
  struct archive *writer = archive_write_new();
  if(!writer)return VITASHELL_ERROR_NO_MEMORY;
  int configured=format==FM_ARCHIVE_7Z?archive_write_set_format_7zip(writer):archive_write_set_format_zip(writer);
  if(configured!=ARCHIVE_OK){archive_write_free(writer);return VITASHELL_ERROR_INTERNAL;}
  // Level 1 keeps compression useful while avoiding the large CPU cost of
  // VitaShell/minizip's former default on the Vita's ARM cores.
  configured=archive_write_set_options(writer,format==FM_ARCHIVE_7Z?"7zip:compression=deflate,7zip:compression-level=1":"zip:compression=deflate,zip:compression-level=1,zip:hdrcharset=UTF-8");
  if(configured<ARCHIVE_OK){archiveFailure(writer,"configure-writer");archive_write_free(writer);return VITASHELL_ERROR_INTERNAL;}
  const int spool=format==FM_ARCHIVE_7Z;
  if(spool&&fmArchiveTempBegin()<0){archive_set_error(writer,errno,"Cannot create local 7z spool");archiveFailure(writer,"prepare-spool");archive_write_free(writer);return VITASHELL_ERROR_INTERNAL;}
  if (archive_write_open_filename(writer, zipPath) != ARCHIVE_OK) {
    archiveFailure(writer,"open-writer");
    archive_write_free(writer);
    if(spool)fmArchiveTempEnd();
    return VITASHELL_ERROR_INTERNAL;
  }
  void *buffer = malloc(ARCHIVE_BUFFER_SIZE);
  if (!buffer) {
    archive_write_close(writer);
    archive_write_free(writer);
    if(spool)fmArchiveTempEnd();
    return VITASHELL_ERROR_NO_MEMORY;
  }

  int result = 1;
  for (int i = 0; i < sourceCount && result > 0 && !cancelled(param); ++i){
    if(format==FM_ARCHIVE_VPK){
      // A VPK's eboot.bin and sce_sys must be at the archive root.
      SceUID dir=sceIoDopen(sources[i]);if(sourceCount!=1||dir<0){result=VITASHELL_ERROR_INTERNAL;break;}
      SceIoDirent ent;int n=0;
      while(!cancelled(param)&&(n=sceIoDread(dir,&ent))>0){
        if(!strcmp(ent.d_name,".")||!strcmp(ent.d_name,".."))continue;
        char child[MAX_PATH_LENGTH];if(snprintf(child,sizeof(child),"%s/%s",sources[i],ent.d_name)>=(int)sizeof(child)){result=VITASHELL_ERROR_INTERNAL;break;}
        result=addToZip(writer,child,ent.d_name,buffer,param,themeRoot,0);if(result<=0)break;
      }
      sceIoDclose(dir);if(result>0&&n<0)result=n;
    }else result = addToZip(writer, sources[i], baseName(sources[i]), buffer, param,NULL,0);
  }
  if (cancelled(param)) result = 0;
  free(buffer);
  int closed=archive_write_close(writer);if(closed<ARCHIVE_OK){archiveFailure(writer,"close-writer");if(result>0)result=VITASHELL_ERROR_INTERNAL;}
  archive_write_free(writer);
  if(spool)fmArchiveTempEnd();
  if (result <= 0) sceIoRemove(zipPath);
  return result;
}
int archiveCreateZip(const char *path,const char **sources,int count,FileProcessParam *param){return createArchive(path,sources,count,FM_ARCHIVE_ZIP,NULL,param);}
int archiveCreateFormat(const char *path,const char **sources,int count,int format,FileProcessParam *param){
  if(!path||!sources||count<1)return VITASHELL_ERROR_INTERNAL;
  if(format<FM_ARCHIVE_ZIP||format>FM_ARCHIVE_VPK)return VITASHELL_ERROR_INTERNAL;
  if(format==FM_ARCHIVE_VPK){
    char sfo[MAX_PATH_LENGTH],eboot[MAX_PATH_LENGTH];SceIoStat st;
    if(count!=1||snprintf(sfo,sizeof(sfo),"%s/sce_sys/param.sfo",sources[0])>=(int)sizeof(sfo)||snprintf(eboot,sizeof(eboot),"%s/eboot.bin",sources[0])>=(int)sizeof(eboot)||sceIoGetstat(sfo,&st)<0||sceIoGetstat(eboot,&st)<0)return VITASHELL_ERROR_INTERNAL;
  }
  return createArchive(path,sources,count,format,NULL,param);
}
int archiveCreateThemeVpk(const char *path,const char *appRoot,const char *themeRoot,FileProcessParam *param){
  return createArchive(path,&appRoot,1,FM_ARCHIVE_VPK,themeRoot,param);
}
