"""Run production archive code against POSIX Vita I/O shims and real libarchive."""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path('/src')
out = root / 'build/archive-formats-check'
out.mkdir(parents=True, exist_ok=True)
source = (root / 'src/core/archive_ops.c').read_text()
source = re.sub(r'^#include <psp2/[^\n]+\n', '', source, flags=re.M)
shim = r'''
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
typedef int SceUID;
typedef unsigned SceSize;
typedef struct {mode_t st_mode;off_t st_size;} SceIoStat;
typedef struct {char d_name[256];} SceIoDirent;
#define SCE_S_ISDIR S_ISDIR
#define SCE_O_RDONLY O_RDONLY
#define SCE_O_WRONLY O_WRONLY
#define SCE_O_CREAT O_CREAT
#define SCE_O_TRUNC O_TRUNC
#define SCE_O_APPEND O_APPEND
static DIR *dirs[128];
static int sceIoDopen(const char *p){for(int i=0;i<128;i++)if(!dirs[i]){dirs[i]=opendir(p);return dirs[i]?i+1000:-errno;}return -1;}
static int sceIoDread(int fd,SceIoDirent *e){struct dirent*d=readdir(dirs[fd-1000]);if(!d)return 0;snprintf(e->d_name,sizeof(e->d_name),"%s",d->d_name);return 1;}
static int sceIoDclose(int fd){int r=closedir(dirs[fd-1000]);dirs[fd-1000]=0;return r;}
static int sceIoGetstat(const char *p,SceIoStat *s){struct stat st;if(stat(p,&st))return -errno;s->st_mode=st.st_mode;s->st_size=st.st_size;return 0;}
static int sceIoMkdir(const char *p,int mode){return mkdir(p,mode)?(errno==EEXIST?(int)0x80010011:-errno):0;}
static int sceIoOpen(const char *p,int flags,int mode){if(!strcmp(p,"ux0:data/FileManager/archive.log"))return dup(2);return open(p,flags,mode);}
static int sceIoRead(int fd,void*p,unsigned n){return (int)read(fd,p,n);}
static int sceIoWrite(int fd,const void*p,unsigned n){return (int)write(fd,p,n);}
#define sceIoClose close
#define sceIoRemove unlink
'''
checks = r'''
int removePath(const char *path,FileProcessParam *param){(void)path;(void)param;assert(!"unexpected extraction rollback");return -1;}
static int stop;
static int cancel(void){return stop;}
static void put(const char*p,const char*v){FILE*f=fopen(p,"wb");assert(f);fwrite(v,1,strlen(v),f);fclose(f);}
static void verify(const char*p,const char*v){char b[128]={0};FILE*f=fopen(p,"rb");assert(f);fread(b,1,sizeof(b)-1,f);fclose(f);assert(!strcmp(b,v));}
int main(void){
 umask(0);setenv("TMPDIR","/no-such-filemanager-temp",1);mkdir("spool",0777);
 put("spool/user.txt","KEEP");
 assert(!fmArchiveTempBegin());assert(fmArchiveTempBegin()<0);
 extern int __wrap___archive_mktemp(const char*);
 int tmp=__wrap___archive_mktemp(NULL);assert(tmp>=0);struct stat st;assert(!fstat(tmp,&st)&&(st.st_mode&0777)==0666);
 assert(write(tmp,"DATA",4)==4&&lseek(tmp,0,SEEK_SET)==0);char check[5]={0};assert(read(tmp,check,4)==4&&!strcmp(check,"DATA"));
 fmArchiveTempCleanup();assert(!fstat(tmp,&st));close(tmp);fmArchiveTempEnd();
 put("spool/.fm-archive-00000001-00000001.tmp","STALE");fmArchiveTempCleanup();assert(access("spool/.fm-archive-00000001-00000001.tmp",F_OK));verify("spool/user.txt","KEEP");
 mkdir("app",0777);mkdir("app/sce_sys",0777);mkdir("app/sce_sys/livearea",0777);mkdir("app/sce_sys/livearea/contents",0777);
 put("app/eboot.bin","SELF");put("app/sce_sys/param.sfo","SFO");put("app/sce_sys/icon0.png","OLDICON");put("app/sce_sys/pic0.png","OLDPIC");put("app/sce_sys/livearea/contents/labg.png","OLDBG");
 put("app/música.txt","UNICODE");
 const char *sources[]={"app"};
 for(int format=0;format<3;format++){
  char archive[32],dest[32],payload[96];sprintf(archive,"result%d.bin",format);sprintf(dest,"out%d",format);
  fprintf(stderr,"TEST format=%d\n",format);assert(archiveCreateFormat(archive,sources,1,format,NULL)==1);
  FILE*f=fopen(archive,"rb");assert(f);unsigned char magic[6];assert(fread(magic,1,6,f)==6);fclose(f);assert(format==1?!memcmp(magic,"7z\xbc\xaf\x27\x1c",6):!memcmp(magic,"PK",2));
  assert(archiveExtract(archive,dest,NULL)==1);
  sprintf(payload,"%s/%seboot.bin",dest,format==2?"":"app/");verify(payload,"SELF");
  sprintf(payload,"%s/%smúsica.txt",dest,format==2?"":"app/");verify(payload,"UNICODE");
 }
 mkdir("app/sce_sys/package",0777);put("app/sce_sys/package/work.bin","STALE RIF");put("app/sce_sys/package/head.bin","STALE HEAD");
 mkdir("theme",0777);put("theme/icon0.png","PINKICON");put("theme/pic0.png","PINKPIC");put("theme/labg.png","PINKBG");
 assert(archiveCreateThemeVpk("themed.vpk","app","theme",NULL)==1);assert(archiveExtract("themed.vpk","themed",NULL)==1);
 assert(access("themed/sce_sys/package/work.bin",F_OK)&&access("themed/sce_sys/package/head.bin",F_OK));
 verify("themed/eboot.bin","SELF");verify("themed/sce_sys/param.sfo","SFO");verify("themed/sce_sys/icon0.png","PINKICON");verify("themed/sce_sys/pic0.png","PINKPIC");verify("themed/sce_sys/livearea/contents/labg.png","PINKBG");verify("app/sce_sys/icon0.png","OLDICON");
 FileProcessParam param={0,1,0,cancel};stop=1;assert(!archiveCreateFormat("cancel.zip",sources,1,0,&param));assert(access("cancel.zip",F_OK));
 sources[0]="theme";assert(archiveCreateFormat("invalid.vpk",sources,1,2,NULL)<0&&access("invalid.vpk",F_OK));
 DIR*d=opendir("spool");struct dirent*e;while((e=readdir(d)))assert(strncmp(e->d_name,".fm-archive-",12));closedir(d);
 puts("PASS: static libarchive ZIP/7z/VPK signatures and Unicode roundtrip; real app spool despite missing TMPDIR; permissions, lock and cleanup; theme replacement preserves app; cancel cleanup");
}
'''
(out/'check.c').write_text(shim+source+checks)
subprocess.run(['gcc', '-O1', '-g', '-I/src', '-I/src/src', '-DFM_ARCHIVE_TEMP_DIR="spool"', str(out/'check.c'), '/src/src/core/archive_temp.c', '/src/src/core/archive_charset.c', '/src/build/archive-host-source/reference.a', '-Wl,--wrap=__archive_mktemp', '-Wl,--wrap=nl_langinfo', '-lz','-ldl','-pthread', '-o', str(out/'check')], check=True)
with tempfile.TemporaryDirectory(prefix="roundtrip-", dir=out) as work:
    subprocess.run([str(out/'check')], cwd=work, check=True)
