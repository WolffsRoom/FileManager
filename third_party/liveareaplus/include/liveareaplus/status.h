#ifndef LP_STATUS_H
#define LP_STATUS_H
#include "job.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
  LP_CAP_OFF,
  LP_CAP_SETUP,
  LP_CAP_CONFLICT,
  LP_CAP_UNSUPPORTED,
  LP_CAP_ERROR
} LpCapability;
typedef enum {
  LP_HOOK_HEAD,
  LP_HOOK_EXPORT,
  LP_HOOK_TYPE,
  LP_HOOK_SEARCH,
  LP_HOOK_COUNT
} LpHookPoint;
typedef struct {
  uint32_t shell_nid;
  int signatures_ok, download_conflict, search_conflict,
      verified_search_context;
} LpFirmware;
typedef struct {
  void *context;
  int (*install)(void *, LpHookPoint);
  int (*release)(void *, LpHookPoint, int);
} LpHookOps;
typedef struct {
  unsigned protocol;
  LpCapability search, browser, updates, hide_store, extra_button;
  int handles[LP_HOOK_COUNT];
  int initialized, ever_exposed;
} LpStatus;
LpResult lp_hooks_activate(const LpFirmware *, const LpHookOps *, LpStatus *);
LpResult lp_hooks_deactivate(const LpHookOps *, LpStatus *);
int lp_hooks_resident(const LpStatus *);
int lp_hooks_can_unload(const LpStatus *);
typedef enum {
  LP_DOWNLOAD_BROWSER,
  LP_DOWNLOAD_UPDATE,
  LP_DOWNLOAD_FOREIGN
} LpDownloadOwner;
LpResult lp_download_dispatch(const unsigned char *, size_t, uint32_t,
                              const LpJob *, LpDownloadOwner *, char *, size_t);
LpResult lp_identity_parse(const unsigned char *, size_t, const char *folder,
                           LpIdentity *);
int lp_firmware_signatures(uint32_t, const unsigned char *, size_t);
#ifdef __cplusplus
}
#endif
#endif
