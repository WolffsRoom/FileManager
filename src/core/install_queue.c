#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/dirent.h>
#include "core/install_queue.h"

static int proof_read_at(void *user,uint64_t pos,void *p,size_t size){
  SceUID fd=*(SceUID*)user;
  int64_t offset=sceIoLseek(fd,(int64_t)pos,SCE_SEEK_SET);
  if(offset<0)return (int)offset;
  for(size_t done=0;done<size;){int n=sceIoRead(fd,(char*)p+done,size-done);if(n<=0)return n<0?n:(int)0x80010005;done+=n;}return 0;
}
int fm_source_proof_file(const char *path,FmSourceProof*out,void*(*alloc)(size_t),void(*release)(void*)){
  SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return fd;
  int64_t size=sceIoLseek(fd,0,SCE_SEEK_END);int r;
  if(size<0)r=(int)size;else{FmProofIo io={&fd,(uint64_t)size,proof_read_at,alloc,release};r=fm_source_proof(&io,out);}
  int closed=sceIoClose(fd);return r<0?r:closed;
}
int fm_source_path_physical(const char *path){
  if(!path)return 0;size_t n=sceClibStrnlen(path,1024);if(!n||n>=1024)return 0;
  static const char *mounts[]={"ux0:","ur0:","uma0:","imc0:","xmc0:","gro0:","grw0:","vs0:"};
  size_t start=0;
  for(unsigned i=0;i<sizeof(mounts)/sizeof(mounts[0]);++i){size_t len=sceClibStrnlen(mounts[i],8);if(!sceClibStrncmp(path,mounts[i],len)){start=len;break;}}
  if(!start||!path[start])return 0;
  const char *segment=path+start;for(const char*p=segment;;++p){
    if(*p=='\\'||*p==':'||(*p&&(unsigned char)*p<32))return 0;
    if(!*p||*p=='/'){size_t len=p-segment;if((len==1&&segment[0]=='.')||(len==2&&segment[0]=='.'&&segment[1]=='.'))return 0;if(!*p)break;segment=p+1;}
  }
  return sceClibStrncmp(path,FM_BG_STAGE_PREFIX,sizeof(FM_BG_STAGE_PREFIX)-1)!=0 && sceClibStrncmp(path,FM_QUEUE_ROOT,sizeof(FM_QUEUE_ROOT)-1)!=0 && sceClibStrncmp(path,FM_BG_PACKAGE_DIR,sizeof(FM_BG_PACKAGE_DIR)-1)!=0;
}
int fm_queue_write_proof(uint32_t token,const FmSourceProof *proof){
  char path[192];fm_queue_path(path,sizeof(path),token,"source-proof");
  SceUID fd=sceIoOpen(path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);if(fd<0)return fd;
  int r=0;for(unsigned done=0;done<sizeof(*proof);){int n=sceIoWrite(fd,(const char*)proof+done,sizeof(*proof)-done);if(n<=0){r=n<0?n:(int)0x80010005;break;}done+=n;}
  int closed=sceIoClose(fd);if(r>=0)r=closed;if(r<0)sceIoRemove(path);return r;
}
int fm_queue_read_proof(uint32_t token,FmSourceProof *proof){
  char path[192];fm_queue_path(path,sizeof(path),token,"source-proof");SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return fd;
  int r=proof_read_at(&fd,0,proof,sizeof(*proof));int closed=sceIoClose(fd);return r<0?r:closed;
}

int fm_queue_enable_short_stage(uint32_t token)
{
  char path[192];sceClibSnprintf(path,sizeof(path),FM_QUEUE_ROOT "/%08x/short-stage",(unsigned)token);
  const uint32_t marker[2]={0x32534d46u,token};
  SceUID fd=sceIoOpen(path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);if(fd<0)return fd;
  int result=0;unsigned done=0;
  while(done<sizeof(marker)){int n=sceIoWrite(fd,(const char*)marker+done,sizeof(marker)-done);if(n<=0){result=n<0?n:(int)0x80010005;break;}done+=n;}
  int closed=sceIoClose(fd);if(result>=0)result=closed;
  if(result<0)sceIoRemove(path);
  return result;
}

void fm_queue_path(char *out, size_t size, uint32_t token, const char *leaf)
{
  if(!sceClibStrncmp(leaf,"package",8)){
    char markerPath[192];sceClibSnprintf(markerPath,sizeof(markerPath),FM_QUEUE_ROOT "/%08x/short-stage",(unsigned)token);
    SceUID fd=sceIoOpen(markerPath,SCE_O_RDONLY,0);
    if(fd>=0){
      uint32_t marker[2]={};unsigned done=0;
      while(done<sizeof(marker)){int n=sceIoRead(fd,(char*)marker+done,sizeof(marker)-done);if(n<=0)break;done+=n;}
      sceIoClose(fd);
      if(done==sizeof(marker)&&marker[0]==0x32534d46u&&marker[1]==token){
        sceClibSnprintf(out,size,FM_BG_STAGE_PREFIX "%08x",(unsigned)token);return;
      }
      if(done==sizeof(marker)&&marker[0]==0x31534d46u&&marker[1]==token){
        sceClibSnprintf(out,size,FM_BG_DIR "/tmp/i-%08x",(unsigned)token);return;
      }
    }
  }
  sceClibSnprintf(out, size, FM_QUEUE_ROOT "/%08x/%s", (unsigned)token, leaf);
}

int fm_queue_token(const char *name, uint32_t *token)
{
  if (!name || sceClibStrncmp(name, "fm-", 3)) return 0;
  uint32_t value = 0;
  for (unsigned i = 3; i < 11; ++i) {
    unsigned c = (unsigned char)name[i];
    if (!c) return 0;
    if (c >= '0' && c <= '9') c -= '0';
    else if (c >= 'a' && c <= 'f') c = c - 'a' + 10;
    else return 0;
    value = value * 16 + c;
  }
  if (sceClibStrncmp(name + 11, ".vpk", 5)) return 0;
  *token = value;
  return 1;
}

static int read_job_file(const char *path, FmInstallJob *job)
{
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0) return fd;
  unsigned offset = 0;
  while (offset < sizeof(*job)) {
    int n = sceIoRead(fd, (char *)job + offset, sizeof(*job) - offset);
    if (n <= 0) { sceIoClose(fd); return n < 0 ? n : (int)0x80010016; }
    offset += n;
  }
  sceIoClose(fd);
  return 0;
}

int fm_queue_read(uint32_t token, FmInstallJob *job)
{
  char path[192];
  fm_queue_path(path, sizeof(path), token, "job");
  int result = read_job_file(path, job);
  if (result < 0) {
    fm_queue_path(path, sizeof(path), token, "job.bak");
    result = read_job_file(path, job);
  }
  if (result < 0) return result;
  if (job->magic != FM_QUEUE_MAGIC || job->version != 2 || job->token != token ||
      job->state > FM_QUEUE_PROMOTING || job->title[127] || job->titleid[9] || job->source_path[1023] || !job->source_path[0]) return (int)0x80010016;
  for (unsigned i = 0; i < 9; ++i)
    if (!((job->titleid[i] >= 'A' && job->titleid[i] <= 'Z') ||
          (job->titleid[i] >= '0' && job->titleid[i] <= '9'))) return (int)0x80010016;
  return 0;
}

int fm_queue_read_previous(uint32_t token,FmInstallJob *job)
{
  char path[192];int result;
  sceClibSnprintf(path,sizeof(path),"ux0:data/FileManager/install-queue-v7/%08x/job",(unsigned)token);
  result=read_job_file(path,job);
  if(result<0){sceClibSnprintf(path,sizeof(path),"ux0:data/FileManager/install-queue-v7/%08x/job.bak",(unsigned)token);result=read_job_file(path,job);}
  if(result<0)return result;
  if(job->magic!=FM_QUEUE_MAGIC||job->version!=2||job->token!=token||job->state>FM_QUEUE_ERROR||job->title[127]||job->titleid[9]||job->source_path[1023])return (int)0x80010016;
  return 0;
}
int fm_queue_write_unpacked(uint32_t token, uint64_t total)
{
  char path[192];
  fm_queue_path(path, sizeof(path), token, "unpacked");
  // Use the same Vita I/O flags and permissions as the mandatory job record.
  SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd < 0) return fd;
  int result = 0;
  for (unsigned offset = 0; offset < sizeof(total);) {
    int n = sceIoWrite(fd, (const char *)&total + offset, sizeof(total) - offset);
    if (n <= 0) { result = n < 0 ? n : (int)0x80010005; break; }
    offset += n;
  }
  int closed = sceIoClose(fd);
  if (result >= 0 && closed < 0) result = closed;
  if (result < 0) sceIoRemove(path);
  // The mandatory QUEUED publication syncs this file with the snapshot.
  return result;
}

int fm_queue_write(const FmInstallJob *job)
{
  char path[192], temporary[192], backup[192];
  fm_queue_path(path, sizeof(path), job->token, "job");
  fm_queue_path(temporary, sizeof(temporary), job->token, "job.tmp");
  fm_queue_path(backup, sizeof(backup), job->token, "job.bak");
  SceUID fd = sceIoOpen(temporary, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd < 0) return fd;
  int result = 0;
  for (unsigned offset = 0; offset < sizeof(*job);) {
    int n = sceIoWrite(fd, (const char *)job + offset, sizeof(*job) - offset);
    if (n <= 0) { result = n < 0 ? n : (int)0x80010005; break; }
    offset += n;
  }
  int closed = sceIoClose(fd);
  if (result >= 0 && closed < 0) result = closed;
  if (result < 0) { sceIoRemove(temporary); return result; }
  sceIoRemove(backup);
  result = sceIoRename(path, backup);
  if (result < 0 && (uint32_t)result != 0x80010002u) { sceIoRemove(temporary); return result; }
  result = sceIoRename(temporary, path);
  if (result < 0) { sceIoRename(backup, path); sceIoRemove(temporary); return result; }
  sceIoRemove(backup);
  return sceIoSync("ux0:",0);
}

int fm_queue_source_busy(const char *path){
  if(!path)return 0;size_t length=sceClibStrnlen(path,1024);if(!length||length>=1024)return 0;
  while(length>0&&path[length-1]=='/')--length;
  if(!length)return 0;
  SceUID dir=sceIoDopen(FM_QUEUE_ROOT);if(dir<0)return 0;
  SceIoDirent ent={0};int busy=0;
  while(sceIoDread(dir,&ent)>0){
    char name[32];uint32_t token;FmInstallJob job;
    int n=sceClibSnprintf(name,sizeof(name),"fm-%s.vpk",ent.d_name);
    if(n<0||n>=(int)sizeof(name)||!fm_queue_token(name,&token)||fm_queue_read(token,&job)<0||job.task_id!=-3)continue;
    if(job.state!=FM_QUEUE_QUEUED&&job.state!=FM_QUEUE_INSTALLING)continue;
    if(!sceClibStrncasecmp(path,job.source_path,length) && (!job.source_path[length]||job.source_path[length]=='/'||path[length-1]==':')){busy=1;break;}
  }
  sceIoDclose(dir);return busy;
}
