#ifndef FM_LOCAL_INSTALL_H
#define FM_LOCAL_INSTALL_H
#include "core/install_queue.h"
#define FM_LOCAL_TASK_ID (-2)
#define FM_LOCAL_SOURCE_TASK_ID (-3)
#define FM_LOCAL_FOREGROUND_UNKNOWN 1
typedef struct {
  void *context;
  int (*save)(void *, const FmInstallJob *);
  int (*snapshot)(void *, const FmInstallJob *);
  int (*extract)(void *, const FmInstallJob *);
  int (*foreground)(void *);
  int (*promote)(void *, const FmInstallJob *);
} FmLocalInstallIo;
#ifdef __cplusplus
extern "C" {
#endif
int fm_local_install_step(FmInstallJob *, const FmLocalInstallIo *);
#ifdef __cplusplus
}
#endif
#endif
