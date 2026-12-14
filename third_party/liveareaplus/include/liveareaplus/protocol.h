#ifndef LP_PROTOCOL_H
#define LP_PROTOCOL_H
#include "profile.h"
#ifdef __cplusplus
extern "C" {
#endif
#define LP_SERVICE_PORT 47871
#define LP_RUNTIME_VERSION "0.2.0-test"
typedef enum {
  LP_REQUEST_STATUS,
  LP_REQUEST_APPS,
  LP_REQUEST_RELOAD,
  LP_REQUEST_CHECK,
  LP_REQUEST_DOWNLOAD,
  LP_REQUEST_INSTALL
} LpRequestKind;
typedef struct {
  LpRequestKind kind;
  char title_id[10];
} LpRequest;
LpResult lp_protocol_parse(const char *, size_t, LpRequest *);
typedef struct {
  char version[32];
  uint32_t firmware;
  int browser, search, native_updates, local_installer, hide_store,
      extra_button;
} LpRuntimeStatus;
LpResult lp_protocol_status(const char *, size_t, LpRuntimeStatus *);
#ifdef __cplusplus
}
#endif
#endif
