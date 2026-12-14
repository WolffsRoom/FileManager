#ifndef LP_JOB_H
#define LP_JOB_H
#include "release.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
  LP_JOB_READY,
  LP_JOB_DOWNLOADING,
  LP_JOB_VERIFYING,
  LP_JOB_EXTRACTING,
  LP_JOB_WAITING,
  LP_JOB_INSTALLING,
  LP_JOB_CONFIRMING,
  LP_JOB_INSTALLED,
  LP_JOB_FAILED,
  LP_JOB_CANCELLED
} LpJobState;
typedef enum {
  LP_DOWNLOAD_APPROVED,
  LP_TRANSFER_DONE,
  LP_PAYLOAD_VERIFIED,
  LP_STAGE_READY,
  LP_INSTALL_APPROVED,
  LP_CLOSE_APPROVED,
  LP_CONTEXT_READY,
  LP_PROMOTED,
  LP_INSTALL_VERIFIED,
  LP_FAIL,
  LP_CANCEL,
  LP_RECOVER
} LpJobEvent;
typedef struct {
  LpRelease release;
  uint64_t token, generation, downloaded;
  uint32_t native_task;
  LpJobState state;
  int download_consent, install_consent, close_consent;
} LpJob;
typedef struct {
  LpRelease observed;
  uint64_t bytes;
  uint64_t job_token, job_generation;
  int digest_ok, archive_ok, metadata_ok, space_ok, target_running,
      foreground_clear, executable_ok;
} LpJobEvidence;
typedef struct {
  void *context;
  int (*read)(void *, unsigned char *, size_t, size_t *);
  size_t (*stage)(void *, const unsigned char *, size_t);
  int (*sync)(void *);
  int (*commit)(void *, uint64_t expected_generation);
  void (*abort)(void *);
} LpJobIo;
LpResult lp_job_create(LpJob *, const LpRelease *, uint64_t token,
                       uint32_t native_task);
LpResult lp_job_step(LpJob *, LpJobEvent, const LpJobEvidence *);
int lp_job_owns(const LpJob *, uint32_t task, const char *filename);
int lp_release_equal(const LpRelease *, const LpRelease *);
int lp_job_valid(const LpJob *);
LpResult lp_job_save(const LpJob *, const LpJobIo *,
                     uint64_t expected_generation);
LpResult lp_job_load(LpJob *, const LpJobIo *);
#ifdef __cplusplus
}
#endif
#endif
