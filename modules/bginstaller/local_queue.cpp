// File Manager / LiveAreaPlus local installer, GPL-3.0-or-later.
// No SceDownload registration, HTTP transfer or Wi-Fi precondition.
#include "core/local_install.h"
#include "native_extract.h"
#include "native_queue.h"
#include "native_progress.h"
#ifdef FM_SHARED_DATA_SERVICE
#include "data_worker.h"
#endif
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
extern "C" void *sce_paf_malloc(size_t);
extern "C" void sce_paf_free(void *);
extern "C" void *sce_paf_memalign(size_t,size_t);
extern "C" void fm_service_process_command(void);
static volatile int running;
static SceUID worker = -1;
static int save(void *, const FmInstallJob *job) { return fm_queue_write(job); }
static int snapshot(void *, const FmInstallJob *job) {
  char expected[192];
  SceIoStat stat = {};
  fm_queue_path(expected, sizeof(expected), job->token, "source.vpk");
  if(job->task_id==FM_LOCAL_SOURCE_TASK_ID) {
    const uint64_t started=sceKernelGetProcessTimeWide();
    if(!fm_source_path_physical(job->source_path))return (int)0x80010016;
    FmSourceProof requested={},observed={};
    int r=fm_queue_read_proof(job->token,&requested);
    if(r>=0)r=fm_source_proof_file(job->source_path,&observed,sce_paf_malloc,sce_paf_free);
    if(r>=0 && (!fm_source_proof_equal(&requested,&observed)||observed.size!=job->source_size))r=(int)0x80010016;
    if(r<0)return r;
    SceUID in=sceIoOpen(job->source_path,SCE_O_RDONLY,0);if(in<0)return in;
    SceUID out=sceIoOpen(expected,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_EXCL,0666);
    if(out<0){sceIoClose(in);return out;}
    unsigned char *buffer=(unsigned char*)sce_paf_memalign(4096,256*1024);
    if(!buffer)r=(int)0x8001000c;
    uint64_t copied=0;
    while(r>=0 && copied<job->source_size) {
      if(!running||fm_native_progress_cancelled()){r=(int)0x80010004;break;}
      uint64_t left=job->source_size-copied;unsigned chunk=left>256*1024?256*1024:(unsigned)left;
      int got=sceIoRead(in,buffer,chunk);if(got<=0){r=got<0?got:(int)0x80010005;break;}
      for(int done=0;done<got;){int wrote=sceIoWrite(out,buffer+done,got-done);if(wrote<=0){r=wrote<0?wrote:(int)0x80010005;break;}done+=wrote;}
      if(r<0)break;
      uint64_t before=copied;copied+=got;
      if((before>>20)!=(copied>>20)){fm_native_progress_update((float)((double)copied*40.0/job->source_size),"Preparando instalação...");sceKernelDelayThread(1000);}
    }
    if(r>=0){unsigned char extra;int n=sceIoRead(in,&extra,1);if(n!=0)r=n<0?n:(int)0x80010016;}
    if(buffer)sce_paf_free(buffer);
    int closed=sceIoClose(out);if(r>=0&&closed<0)r=closed;closed=sceIoClose(in);if(r>=0&&closed<0)r=closed;
    if(r>=0)r=fm_source_proof_file(expected,&observed,sce_paf_malloc,sce_paf_free);
    if(r>=0&&!fm_source_proof_equal(&requested,&observed))r=(int)0x80010016;
    fm_install_trace("resident-copy-ms",(int)((sceKernelGetProcessTimeWide()-started)/1000));
    fm_install_trace("resident-copy-result",r);
    if(r<0){sceIoRemove(expected);return r;}
  } else if (sceClibStrcmp(expected, job->source_path))
    return (int)0x80010016;
  int result = sceIoGetstat(expected, &stat);
  if (result < 0)
    return result;
  return stat.st_size >= 0 && (uint64_t)stat.st_size == job->source_size
             ? 0
             : (int)0x80010016;
}
static int extract(void *, const FmInstallJob *job) {
  char stage[192];
  fm_queue_path(stage, sizeof(stage), job->token, "package");
  return fm_extract_local_vpk(job, stage);
}
static int foreground(void *context) {
  if(!running||fm_native_progress_cancelled())return (int)0x80010004;
  const FmInstallJob*job=static_cast<const FmInstallJob*>(context);
  return job?fm_native_self_update_wait(job->titleid):(int)0x80010016;
}
static int promote(void *, const FmInstallJob *job) {
  if (!running||fm_native_progress_cancelled())
    return (int)0x80010004;
  char stage[192];
  fm_queue_path(stage, sizeof(stage), job->token, "package");
  fm_native_progress_update(100,"Instalando aplicativo");
  if(fm_native_progress_cancelled())return (int)0x80010004;
  return fm_promote_prepared(stage, job->titleid);
}
static int remove_owned_tree(char *path, size_t length, unsigned depth) {
  if (depth > 64)
    return (int)0x80010016;
  SceIoStat stat = {};
  int result = sceIoGetstat(path, &stat);
  if (result < 0)
    return (uint32_t)result == 0x80010002u ? 0 : result;
  if (!SCE_S_ISDIR(stat.st_mode))
    return sceIoRemove(path);
  SceUID dir = sceIoDopen(path);
  if (dir < 0)
    return dir;
  SceIoDirent *entry = (SceIoDirent *)sce_paf_malloc(sizeof(SceIoDirent));
  if (!entry) {
    sceIoDclose(dir);
    return (int)0x8001000c;
  }
  while ((result = sceIoDread(dir, entry)) > 0) {
    if (!sceClibStrcmp(entry->d_name, ".") ||
        !sceClibStrcmp(entry->d_name, ".."))
      continue;
    size_t n = sceClibStrnlen(entry->d_name, sizeof(entry->d_name));
    if (!n || n >= sizeof(entry->d_name) || length + n + 2 >= 1024) {
      result = (int)0x80010016;
      break;
    }
    bool valid = true;
    for (size_t i = 0; i < n; i++)
      if (entry->d_name[i] == '/' || entry->d_name[i] == '\\' ||
          entry->d_name[i] == ':')
        valid = false;
    if (!valid) {
      result = (int)0x80010016;
      break;
    }
    path[length] = '/';
    sceClibMemcpy(path + length + 1, entry->d_name, n + 1);
    result = remove_owned_tree(path, length + n + 1, depth + 1);
    path[length] = 0;
    if (result < 0)
      break;
  }
  sce_paf_free(entry);
  int closed = sceIoDclose(dir);
  if (result < 0)
    return result;
  if (closed < 0)
    return closed;
  return sceIoRmdir(path);
}
static void cleanup_terminal(const FmInstallJob *job) {
  // Never clean a publication whose terminal state could not be persisted.
  char marker[192];
  SceIoStat markerStat = {};
  fm_queue_path(marker, sizeof(marker), job->token, "cleaned");
  if (sceIoGetstat(marker, &markerStat) >= 0 && markerStat.st_size == 1)
    return;
  if (sceIoSync("ux0:", 0) < 0)
    return;
  FmInstallJob confirmed = {};
  if (fm_queue_read(job->token, &confirmed) < 0 ||
      (confirmed.state != FM_QUEUE_DONE && confirmed.state != FM_QUEUE_ERROR))
    return;
  char path[1024];
  fm_queue_path(path, sizeof(path), job->token, "source.vpk");
  int result = sceIoRemove(path);
  if (result < 0 && (uint32_t)result != 0x80010002u)
    return;
  fm_queue_path(path, sizeof(path), job->token, "package");
  result = remove_owned_tree(path, sceClibStrnlen(path, sizeof(path)), 0);
  if (result < 0) {
    fm_install_trace("local-cleanup-pending", result);
    return;
  }
  if (sceIoSync("ux0:", 0) < 0)
    return;
  SceUID fd = sceIoOpen(marker, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd >= 0) {
    sceIoWrite(fd, "1", 1);
    sceIoClose(fd);
    sceIoSync("ux0:", 0);
  }
}
static void poll_queue() {
  static bool errorNotice = false;
  static uint32_t errorToken;
  static int errorResult;
  static uint32_t unknownToken;
  static unsigned unknownCount;
  SceUID dir = sceIoDopen(FM_QUEUE_ROOT);
  if (dir < 0)
    return;
  SceIoDirent entry = {};
  FmInstallJob job = {};
  bool found = false;
  while (running && sceIoDread(dir, &entry) > 0) {
    char name[32];
    uint32_t token;
    int n = sceClibSnprintf(name, sizeof(name), "fm-%s.vpk", entry.d_name);
    if (n <= 0 || n >= (int)sizeof(name) || !fm_queue_token(name, &token) ||
        fm_queue_read(token, &job) < 0 || (job.task_id != FM_LOCAL_TASK_ID && job.task_id != FM_LOCAL_SOURCE_TASK_ID))
      continue;
    // A suspended producer still owns its partial copy. Never recover by age
    // or foreground status; require confirmed process absence.
    if (job.state == FM_QUEUE_PREPARING && fm_native_process_present(job.result) == 0) {
      fm_install_trace("recover-confirmed-absent-producer",job.result);
      job.state = FM_QUEUE_ERROR;
      job.result = (int)0x80010004;
      if (fm_queue_write(&job) < 0) continue;
    }
    if (job.state == FM_QUEUE_DONE || job.state == FM_QUEUE_ERROR) {
      if(fm_native_progress_matches(job.token))fm_native_progress_finish(job.result);
      cleanup_terminal(&job);
      continue;
    }
    if (job.state == FM_QUEUE_QUEUED || job.state == FM_QUEUE_READY ||
        job.state == FM_QUEUE_INSTALLING || job.state == FM_QUEUE_PROMOTING) {
      found = true;
      break;
    }
  }
  sceIoDclose(dir);
  if (!found || !running)
    return;
  unsigned before = job.state;
  int notification=fm_native_progress_begin(job.token,job.title,job.titleid);
  if(notification<0&&fm_native_progress_busy())return;
  if(fm_native_progress_cancelled()){
    job.state=FM_QUEUE_ERROR;job.result=(int)0x80010004;
    if(fm_queue_write(&job)>=0){fm_native_progress_finish(job.result);cleanup_terminal(&job);}return;
  }
  if(before==FM_QUEUE_READY)fm_native_progress_update(100,!sceClibStrcmp(job.titleid,"FILEMGR01")?"Pronto: feche o File Manager para instalar":"Pronto para instalar");
  const char *icon = "ux0:app/FILEMGR01/sce_sys/icon0.png";
  FmLocalInstallIo io = {&job, save, snapshot, extract, foreground, promote};
  int result = fm_local_install_step(&job, &io);
  if(before!=job.state||result!=0)fm_install_trace("local-job-step", result);
  if (result == FM_LOCAL_FOREGROUND_UNKNOWN) {
    if (unknownToken != job.token) {
      unknownToken = job.token;
      unknownCount = 0;
    }
    if (++unknownCount >= 30) {
      job.state = FM_QUEUE_ERROR;
      int saved = fm_queue_write(&job);
      result = saved < 0 ? saved : job.result;
    }
  } else
    unknownCount = 0;
  if (result < 0) {
    if (!errorNotice || errorToken != job.token || errorResult != result) {
      fm_native_local_notice(job.title, job.titleid, icon,
                             "Instalação interrompida ou não concluída");
      errorNotice = true;
      errorToken = job.token;
      errorResult = result;
    }
  }
  if (job.state == FM_QUEUE_DONE || job.state == FM_QUEUE_ERROR)
  {fm_native_progress_finish(job.result);cleanup_terminal(&job);}
}
static int run(SceSize, void *) {
  while (running) {
    fm_service_process_command();
    if(running)poll_queue();
#ifdef FM_SHARED_DATA_SERVICE
    if(running)lp_data_poll(&running);
#endif
    for (int i = 0; i < 10 && running; i++)
      sceKernelDelayThread(100000);
  }
  return 0;
}
int fm_local_queue_start() {
  running = 1;
  worker = sceKernelCreateThread("FM::LocalVpkQueue9", run, 0x10000100, 0x20000,
                                 0, 0, nullptr);
  fm_install_trace("init-queue-thread",worker);
  if (worker < 0) {
    running = 0;
    return worker;
  }
  int result = sceKernelStartThread(worker, 0, nullptr);
  fm_install_trace("init-queue-start",result);
  if (result < 0) {
    sceKernelDeleteThread(worker);
    worker = -1;
    running = 0;
  }
  return result;
}
int fm_local_queue_stop() {
  if (worker < 0)
    return 0;
  if(!fm_native_progress_can_unload())return (int)0x80010010;
  running = 0;
  SceUInt timeout = 5000000;
  int result = sceKernelWaitThreadEnd(worker, nullptr, &timeout);
  if (result < 0) {
    running = 1;
    return result;
  }
  sceKernelDeleteThread(worker);
  worker = -1;
  if(!fm_native_progress_can_unload()){fm_local_queue_start();return (int)0x80010010;}
  return 0;
}
