/*
  VitaShell
  Copyright (C) 2015-2018, TheFloW

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// File operations extracted from FMVita/VitaShell file.c, free of UI code.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/stat.h>

#include "legacy/vitashell_error.h"
#include "core/fileops.h"

static int hasEndSlash(const char *path) {
  return path && *path && path[strlen(path)-1]=='/';
}

static int dotEntry(const char *name) {
  return !strcmp(name,".") || !strcmp(name,"..");
}
static int childPath(char *out, size_t capacity, const char *parent, const char *name) {
  int n=snprintf(out,capacity,"%s%s%s",parent,hasEndSlash(parent)?"":"/",name);
  return n>=0 && (size_t)n<capacity;
}
extern void fm_proto_log(const char *, int);
static int fileError(const char *stage,const char *path,int result) {
  char label[1152];snprintf(label,sizeof(label),"%s %s",stage,path?path:"(null)");
  fm_proto_log(label,result);return result;
}
static int pathStat(const char *path,SceIoStat *st) {
  if(!path || !*path || strlen(path)>=MAX_PATH_LENGTH)return (int)0x80010016;
  memset(st,0,sizeof(*st));return sceIoGetstat(path,st);
}
static int pathInfoKnown(const char *path, uint64_t *size, uint32_t *folders,
                uint32_t *files, int (*handler)(const char *path),const SceIoStat *known) {
  if(handler && handler(path))return 1;
  SceIoStat st;int result=0;if(known)st=*known;else result=pathStat(path,&st);
  if(result<0)return fileError("scan-stat",path,result);
  if(!SCE_S_ISDIR(st.st_mode)){
    if(size)*size+=st.st_size;if(files)++*files;return 1;
  }
  SceUID fd=sceIoDopen(path);if(fd<0)return fileError("scan-open",path,fd);
  SceIoDirent dir;
  for(;;){
    memset(&dir,0,sizeof(dir));result=sceIoDread(fd,&dir);if(result<=0)break;
    if(dotEntry(dir.d_name))continue;
    char child[MAX_PATH_LENGTH];
    if(!childPath(child,sizeof(child),path,dir.d_name)){result=(int)0x80010024;break;}
    result=pathInfoKnown(child,size,folders,files,handler,dir.d_stat.st_mode?&dir.d_stat:NULL);if(result<=0)break;
  }
  int closed=sceIoDclose(fd);if(result<0)return fileError("scan-read",path,result);
  if(closed<0)return fileError("scan-close",path,closed);
  if(folders)++*folders;return 1;
}
int getPathInfo(const char *path,uint64_t *size,uint32_t *folders,uint32_t *files,int (*handler)(const char *path)) {
  return pathInfoKnown(path,size,folders,files,handler,NULL);
}
static int removedProgress(FileProcessParam *param) {
  if(param){if(param->value)++*param->value;
    if(param->SetProgress)param->SetProgress(param->value?*param->value:0,param->max);
    if(param->cancelHandler&&param->cancelHandler())return 0;}
  return 1;
}
static unsigned s_deleteToken;
static char s_deleteRecovery[4096];
void resetDeleteRecoveryPath(void){s_deleteRecovery[0]=0;}
const char *getDeleteRecoveryPath(void){return s_deleteRecovery;}

static int deletePathDepth(const char *path){
  const char *colon=strchr(path,':');if(!colon||colon==path||colon-path>31)return 0;
  for(const char*p=path;p<colon;++p)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='_'))return 0;
  int depth=0,inPart=0;
  for(const char*p=colon+1;*p;++p){if(*p=='/')inPart=0;else if(!inPart){++depth;inPart=1;}}
  return depth;
}
static int removeKnown(const char*,FileProcessParam*,const SceIoStat*);
static int removeShortDirectory(const char *path,FileProcessParam *param,const SceIoStat *known){
  const char*colon=strchr(path,':');char stage[80];int result=-1;
  for(unsigned attempt=0;attempt<128;++attempt){
    unsigned token=__atomic_add_fetch(&s_deleteToken,1,__ATOMIC_RELAXED);
    snprintf(stage,sizeof(stage),"%.*sfm-del-%08x",(int)(colon-path+1),path,token);
    SceIoStat occupied={0};result=sceIoGetstat(stage,&occupied);
    if(result>=0)continue;
    if((uint32_t)result!=0x80010002u)return fileError("delete-stage-stat",stage,result);
    result=sceIoRename(path,stage);
    if((uint32_t)result==SCE_ERROR_ERRNO_EEXIST)continue;
    if(result<0)return fileError("delete-stage-rename",path,result);
    result=removeKnown(stage,param,known);
    if(result<=0){
      SceIoStat remaining={0};
      if((uint32_t)sceIoGetstat(stage,&remaining)==0x80010002u)return result;
      // Always restore surviving contents, even after the user cancels.
      int restore=sceIoRename(stage,path);
      if(restore<0){
        size_t used=strlen(s_deleteRecovery);
        snprintf(s_deleteRecovery+used,sizeof(s_deleteRecovery)-used,"%s%s",used?"\n":"",stage);
        fileError("delete-recovery",stage,restore);
        return restore;
      }
    }
    return result;
  }
  return fileError("delete-stage-collision",path,(int)SCE_ERROR_ERRNO_EEXIST);
}
static int removeKnown(const char *path,FileProcessParam *param,const SceIoStat *known) {
  if(param&&param->cancelHandler&&param->cancelHandler())return 0;
  SceIoStat st;int result=0;if(known)st=*known;else result=pathStat(path,&st);
  if(result<0)return fileError("delete-stat",path,result);
  if(SCE_S_ISDIR(st.st_mode)){
    // Native-profile I/O rejects sufficiently deep file paths. Shorten a
    // subtree before reaching that boundary; recursion repeats this as needed.
    if(deletePathDepth(path)>=4)return removeShortDirectory(path,param,&st);
    SceUID fd=sceIoDopen(path);if(fd<0)return fileError("delete-open",path,fd);
    SceIoDirent dir;
    for(;;){
      memset(&dir,0,sizeof(dir));result=sceIoDread(fd,&dir);if(result<=0)break;
      if(dotEntry(dir.d_name))continue;
      char child[MAX_PATH_LENGTH];
      if(!childPath(child,sizeof(child),path,dir.d_name)){result=(int)0x80010024;break;}
      result=removeKnown(child,param,dir.d_stat.st_mode?&dir.d_stat:NULL);if(result<=0){sceIoDclose(fd);return result;}
    }
    int closed=sceIoDclose(fd);
    if(result<0)return fileError("delete-read",path,result);
    if(closed<0)return fileError("delete-close",path,closed);
    result=sceIoRmdir(path);
  }else result=sceIoRemove(path);
  if(result<0)fileError(SCE_S_ISDIR(st.st_mode)?"delete-directory":"delete-file",path,result);
  return result<0?result:removedProgress(param);
}

int removePath(const char *path,FileProcessParam *param) {
  return removeKnown(path,param,NULL);
}

int copyFile(const char *src_path, const char *dst_path, FileProcessParam *param) {
  // The source and destination paths are identical
  if (strcasecmp(src_path, dst_path) == 0) {
    return VITASHELL_ERROR_SRC_AND_DST_IDENTICAL;
  }

  // The destination is a subfolder of the source folder
  int len = strlen(src_path);
  if (strncasecmp(src_path, dst_path, len) == 0 && (dst_path[len] == '/' || dst_path[len - 1] == '/')) {
    return VITASHELL_ERROR_DST_IS_SUBFOLDER_OF_SRC;
  }

  SceUID fdsrc = sceIoOpen(src_path, SCE_O_RDONLY, 0);
  if (fdsrc < 0)
    return fdsrc;

  SceUID fddst = sceIoOpen(dst_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (fddst < 0) {
    sceIoClose(fdsrc);
    return fddst;
  }

  void *buf = memalign(4096, TRANSFER_SIZE);

  if (!buf) {
    sceIoClose(fddst);
    sceIoClose(fdsrc);
    sceIoRemove(dst_path);
    return (int)0x8001000c;
  }

  while (1) {
    int read = sceIoRead(fdsrc, buf, TRANSFER_SIZE);

    if (read < 0) {
      free(buf);

      sceIoClose(fddst);
      sceIoClose(fdsrc);

      sceIoRemove(dst_path);

      return read;
    }

    if (read == 0)
      break;

    for (int offset = 0; offset < read;) {
      int written = sceIoWrite(fddst, (char *)buf + offset, read - offset);
      if (written <= 0) {
        free(buf);
        sceIoClose(fddst);
        sceIoClose(fdsrc);
        sceIoRemove(dst_path);
        return written < 0 ? written : (int)0x80010005;
      }
      offset += written;
    }

    if (param) {
      if (param->value)
        (*param->value) += read;

      if (param->SetProgress)
        param->SetProgress(param->value ? *param->value : 0, param->max);

      if (param->cancelHandler && param->cancelHandler()) {
        free(buf);

        sceIoClose(fddst);
        sceIoClose(fdsrc);

        sceIoRemove(dst_path);

        return 0;
      }
    }
  }

  free(buf);

  // Inherit file stat
  SceIoStat stat;
  memset(&stat, 0, sizeof(SceIoStat));
  sceIoGetstatByFd(fdsrc, &stat);
  sceIoChstatByFd(fddst, &stat, 0x3B);

  int dstClosed = sceIoClose(fddst);
  int srcClosed = sceIoClose(fdsrc);
  if (dstClosed < 0 || srcClosed < 0) {
    sceIoRemove(dst_path);
    return dstClosed < 0 ? dstClosed : srcClosed;
  }
  return 1;
}

int copyPath(const char *src_path, const char *dst_path, FileProcessParam *param) {
  // The source and destination paths are identical
  if (strcasecmp(src_path, dst_path) == 0) {
    return VITASHELL_ERROR_SRC_AND_DST_IDENTICAL;
  }

  // The destination is a subfolder of the source folder
  int len = strlen(src_path);
  if (strncasecmp(src_path, dst_path, len) == 0 && (dst_path[len] == '/' || dst_path[len - 1] == '/')) {
    return VITASHELL_ERROR_DST_IS_SUBFOLDER_OF_SRC;
  }

  SceUID dfd = sceIoDopen(src_path);
  if (dfd >= 0) {
    SceIoStat stat;
    memset(&stat, 0, sizeof(SceIoStat));
    sceIoGetstatByFd(dfd, &stat);

    stat.st_mode |= SCE_S_IWUSR;

    int ret = sceIoMkdir(dst_path, stat.st_mode & 0xFFF);
    if (ret < 0 && ret != SCE_ERROR_ERRNO_EEXIST) {
      sceIoDclose(dfd);
      return ret;
    }

    if (ret == SCE_ERROR_ERRNO_EEXIST) {
      sceIoChstat(dst_path, &stat, 0x3B);
    }

    if (param) {
      if (param->value)
        (*param->value) += DIRECTORY_SIZE;

      if (param->SetProgress)
        param->SetProgress(param->value ? *param->value : 0, param->max);

      if (param->cancelHandler && param->cancelHandler()) {
        sceIoDclose(dfd);
        return 0;
      }
    }

    int res = 0;

    do {
      SceIoDirent dir;
      memset(&dir, 0, sizeof(SceIoDirent));

      res = sceIoDread(dfd, &dir);
      if (res > 0) {
        char *new_src_path = malloc(strlen(src_path) + strlen(dir.d_name) + 2);
        snprintf(new_src_path, MAX_PATH_LENGTH, "%s%s%s", src_path, hasEndSlash(src_path) ? "" : "/", dir.d_name);

        char *new_dst_path = malloc(strlen(dst_path) + strlen(dir.d_name) + 2);
        snprintf(new_dst_path, MAX_PATH_LENGTH, "%s%s%s", dst_path, hasEndSlash(dst_path) ? "" : "/", dir.d_name);

        int ret = 0;

        if (SCE_S_ISDIR(dir.d_stat.st_mode)) {
          ret = copyPath(new_src_path, new_dst_path, param);
        } else {
          ret = copyFile(new_src_path, new_dst_path, param);
        }

        free(new_dst_path);
        free(new_src_path);

        if (ret <= 0) {
          sceIoDclose(dfd);
          return ret;
        }
      }
    } while (res > 0);

    sceIoDclose(dfd);
  } else {
    return copyFile(src_path, dst_path, param);
  }

  return 1;
}

int movePath(const char *src_path, const char *dst_path, int flags, FileProcessParam *param) {
  // The source and destination paths are identical
  if (strcasecmp(src_path, dst_path) == 0) {
    return VITASHELL_ERROR_SRC_AND_DST_IDENTICAL;
  }

  // The destination is a subfolder of the source folder
  int len = strlen(src_path);
  if (strncasecmp(src_path, dst_path, len) == 0 && (dst_path[len] == '/' || dst_path[len - 1] == '/')) {
    return VITASHELL_ERROR_DST_IS_SUBFOLDER_OF_SRC;
  }

  int res = sceIoRename(src_path, dst_path);

  if (res == SCE_ERROR_ERRNO_EEXIST && flags & (MOVE_INTEGRATE | MOVE_REPLACE)) {
    // Src stat
    SceIoStat src_stat;
    memset(&src_stat, 0, sizeof(SceIoStat));
    res = sceIoGetstat(src_path, &src_stat);
    if (res < 0)
      return res;

    // Dst stat
    SceIoStat dst_stat;
    memset(&dst_stat, 0, sizeof(SceIoStat));
    res = sceIoGetstat(dst_path, &dst_stat);
    if (res < 0)
      return res;

    // Is dir
    int src_is_dir = SCE_S_ISDIR(src_stat.st_mode);
    int dst_is_dir = SCE_S_ISDIR(dst_stat.st_mode);

    // One of them is a file and the other a directory, no replacement or integration possible
    if (src_is_dir != dst_is_dir)
      return VITASHELL_ERROR_INVALID_TYPE;

    // Replace file
    if (!src_is_dir && !dst_is_dir && flags & MOVE_REPLACE) {
      sceIoRemove(dst_path);

      res = sceIoRename(src_path, dst_path);
      if (res < 0)
        return res;

      return 1;
    }

    // Integrate directory
    if (src_is_dir && dst_is_dir && flags & MOVE_INTEGRATE) {
      SceUID dfd = sceIoDopen(src_path);
      if (dfd < 0)
        return dfd;

      int res = 0;

      do {
        SceIoDirent dir;
        memset(&dir, 0, sizeof(SceIoDirent));

        res = sceIoDread(dfd, &dir);
        if (res > 0) {
          char *new_src_path = malloc(strlen(src_path) + strlen(dir.d_name) + 2);
          snprintf(new_src_path, MAX_PATH_LENGTH, "%s%s%s", src_path, hasEndSlash(src_path) ? "" : "/", dir.d_name);

          char *new_dst_path = malloc(strlen(dst_path) + strlen(dir.d_name) + 2);
          snprintf(new_dst_path, MAX_PATH_LENGTH, "%s%s%s", dst_path, hasEndSlash(dst_path) ? "" : "/", dir.d_name);

          // Recursive move
          int ret = movePath(new_src_path, new_dst_path, flags, param);

          free(new_dst_path);
          free(new_src_path);

          if (ret <= 0) {
            sceIoDclose(dfd);
            return ret;
          }
        }
      } while (res > 0);

      sceIoDclose(dfd);

      // Integrated, now remove this directory
      sceIoRmdir(src_path);
    }
  }

  return 1;
}
