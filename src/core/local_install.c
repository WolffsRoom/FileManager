#include "core/local_install.h"
static int finish(FmInstallJob *job, const FmLocalInstallIo *io, int result) {
  int saved;
  job->state = result < 0 ? FM_QUEUE_ERROR : FM_QUEUE_DONE;
  job->result = result;
  saved = io->save(io->context, job);
  return saved < 0 ? saved : result;
}
int fm_local_install_step(FmInstallJob *job, const FmLocalInstallIo *io) {
  int result;
  if (!job || !io || !io->save || !io->snapshot || !io->extract ||
      !io->foreground || !io->promote || (job->task_id != FM_LOCAL_TASK_ID && job->task_id != FM_LOCAL_SOURCE_TASK_ID))
    return (int)0x80010016;
  if (job->state == FM_QUEUE_DONE || job->state == FM_QUEUE_ERROR)
    return 0;
  /* A persisted in-flight operation after restart has no completion proof.
   * Never retry a promotion that may already have changed the installed app. */
  if (job->state == FM_QUEUE_INSTALLING || job->state == FM_QUEUE_PROMOTING)
    return finish(job, io, (int)0x80010004);
  if (job->state == FM_QUEUE_QUEUED) {
    job->state = FM_QUEUE_INSTALLING;
    result = io->save(io->context, job);
    if (result < 0)
      return result;
    result = io->snapshot(io->context, job);
    if (result >= 0)
      result = io->extract(io->context, job);
    if (result < 0)
      return finish(job, io, result);
    job->state = FM_QUEUE_READY;
    result = io->save(io->context, job);
    if (result < 0)
      return result;
  }
  if (job->state != FM_QUEUE_READY)
    return (int)0x80010016;
  result = io->foreground(io->context);
  if (result < 0) {
    job->result = result;
    return FM_LOCAL_FOREGROUND_UNKNOWN;
  }
  if (result > 0)
    return 0;
  job->state = FM_QUEUE_PROMOTING;
  result = io->save(io->context, job);
  if (result < 0)
    return result;
  return finish(job, io, io->promote(io->context, job));
}
