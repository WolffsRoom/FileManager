/* libarchive's 7z writer needs a seekable spool file. Use app-owned storage,
 * POSIX file descriptors and Vita-compatible creation permissions. */
#include <errno.h>
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "archive_temp.h"
#ifndef FM_ARCHIVE_TEMP_DIR
#define FM_ARCHIVE_TEMP_DIR "ux0:data/FileManager/tmp"
#endif
static volatile int active;
static unsigned sequence,count;
static char owned[16][192];
extern int __real___archive_mktemp(const char*);
static void cleanup(void){
  DIR *dir=opendir(FM_ARCHIVE_TEMP_DIR);if(!dir)return;
  struct dirent *e;while((e=readdir(dir))){
    const char *n=e->d_name;if(strlen(n)!=33||strncmp(n,".fm-archive-",12)||n[20]!='-'||strcmp(n+29,".tmp"))continue;
    int valid=1;for(unsigned i=12;i<29;++i)if(i!=20&&!isxdigit((unsigned char)n[i]))valid=0;
    if(valid){char path[256];snprintf(path,sizeof(path),FM_ARCHIVE_TEMP_DIR "/%s",n);unlink(path);}
  }closedir(dir);
}
void fmArchiveTempCleanup(void){if(__sync_lock_test_and_set(&active,1))return;cleanup();__sync_lock_release(&active);}
int fmArchiveTempBegin(void){
  if(__sync_lock_test_and_set(&active,1)){errno=EBUSY;return -1;}
  count=0;
  if(mkdir(FM_ARCHIVE_TEMP_DIR,0777)<0&&errno!=EEXIST){__sync_lock_release(&active);return -1;}
  cleanup();
  return 0;
}
int __wrap___archive_mktemp(const char *directory){
  if(!active)return __real___archive_mktemp(directory);
  if(count>=16){errno=EMFILE;return -1;}
  for(unsigned attempt=0;attempt<32;++attempt){
    snprintf(owned[count],sizeof(owned[count]),FM_ARCHIVE_TEMP_DIR "/.fm-archive-%08x-%08x.tmp",(unsigned)getpid(),++sequence);
    int fd=open(owned[count],O_CREAT|O_EXCL|O_RDWR,0666);
    if(fd>=0){++count;return fd;}if(errno!=EEXIST)return -1;
  }
  errno=EEXIST;return -1;
}
void fmArchiveTempEnd(void){
  for(unsigned i=0;i<count;++i)unlink(owned[i]);
  count=0;__sync_lock_release(&active);
}
