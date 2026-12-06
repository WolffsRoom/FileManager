#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include "core/install_queue.h"

void fm_queue_path(char *out, size_t size, uint32_t token, const char *leaf)
{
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
      job->state > FM_QUEUE_ERROR || job->title[127] || job->titleid[9] || job->source_path[1023] || !job->source_path[0]) return (int)0x80010016;
  for (unsigned i = 0; i < 9; ++i)
    if (!((job->titleid[i] >= 'A' && job->titleid[i] <= 'Z') ||
          (job->titleid[i] >= '0' && job->titleid[i] <= '9'))) return (int)0x80010016;
  return 0;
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
  return 0;
}
