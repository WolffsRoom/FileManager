#ifndef FM_INSTALL_QUEUE_H
#define FM_INSTALL_QUEUE_H
#include <stdint.h>
#include <stddef.h>
#include "core/background_install.h"
#include "core/source_proof.h"
#define FM_QUEUE_ROOT FM_BG_DIR "/install-queue-v8"
#define FM_QUEUE_PORT 47870
#define FM_QUEUE_MAGIC 0x34494d46u
enum FmQueueState { FM_QUEUE_PREPARING, FM_QUEUE_QUEUED, FM_QUEUE_INSTALLING, FM_QUEUE_DONE, FM_QUEUE_ERROR, FM_QUEUE_READY, FM_QUEUE_PROMOTING };
typedef struct FmInstallJob {
  uint32_t magic, version, token;
  int32_t task_id;
  uint64_t source_size;
  uint32_t state;
  int32_t result;
  char titleid[12];
  char title[128];
  uint32_t sfo_crc32;
  char source_path[1024];
} FmInstallJob;
#ifdef __cplusplus
extern "C" {
#endif
void fm_queue_path(char *out, size_t size, uint32_t token, const char *leaf);
int fm_queue_read(uint32_t token, FmInstallJob *job);
int fm_queue_read_previous(uint32_t token, FmInstallJob *job);
int fm_queue_write(const FmInstallJob *job);
/* Opt-in short staging; legacy jobs without this marker retain their paths. */
int fm_queue_enable_short_stage(uint32_t token);
/* Optional progress denominator; absence must not prevent job publication. */
int fm_queue_write_unpacked(uint32_t token, uint64_t total);
int fm_queue_write_proof(uint32_t token,const FmSourceProof*);
int fm_queue_read_proof(uint32_t token,FmSourceProof*);
int fm_queue_source_busy(const char *path);
int fm_queue_token(const char *name, uint32_t *token);
int fm_bgdl_register(const char *url, const char *title, const char *icon, const char *filename, int32_t *task_id);
int fm_bgdl_cancel(int32_t task_id);
#ifdef __cplusplus
}
#endif
#endif
