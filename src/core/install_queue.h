#ifndef FM_INSTALL_QUEUE_H
#define FM_INSTALL_QUEUE_H
#include <stdint.h>
#include <stddef.h>
#include "core/background_install.h"
#define FM_QUEUE_ROOT FM_BG_DIR "/install-queue-v7"
#define FM_QUEUE_PORT 47870
#define FM_QUEUE_MAGIC 0x34494d46u
enum FmQueueState { FM_QUEUE_PREPARING, FM_QUEUE_QUEUED, FM_QUEUE_INSTALLING, FM_QUEUE_DONE, FM_QUEUE_ERROR };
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
int fm_queue_write(const FmInstallJob *job);
int fm_queue_token(const char *name, uint32_t *token);
int fm_bgdl_register(const char *url, const char *title, const char *icon, const char *filename, int32_t *task_id);
int fm_bgdl_cancel(int32_t task_id);
#ifdef __cplusplus
}
#endif
#endif
