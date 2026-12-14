#ifndef LP_PROFILE_H
#define LP_PROFILE_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define LP_URL_CAP 1024
#define LP_CONFIG_MAX 16384
#define LP_TITLE_COUNT 21
typedef enum {
  LP_OK = 0,
  LP_ABSENT = 1,
  LP_INVALID = -1,
  LP_UNSUPPORTED = -2,
  LP_IDENTITY = -3,
  LP_LIMIT = -4,
  LP_IO = -5,
  LP_STATE = -6,
  LP_CONFLICT = -7
} LpResult;
typedef struct {
  char title_id[10], app_ver[6], content_id[64];
  char titles[LP_TITLE_COUNT][128];
  size_t title_count;
} LpIdentity;
typedef struct {
  char title_id[10], search_url[LP_URL_CAP], manifest_url[LP_URL_CAP];
  unsigned schema_version;
  int has_search, has_updates, hide_store, has_store_request, legacy;
} LpProfile;
LpResult lp_profile_parse(const char *, size_t, const LpIdentity *,
                          LpProfile *);
LpResult lp_profile_parse_legacy(const char *, size_t, const LpIdentity *,
                                 LpProfile *);
LpResult lp_profile_override(const char *, size_t, const LpIdentity *,
                             const LpProfile *, LpProfile *);
LpResult lp_profile_select(const char *, size_t, const char *, size_t,
                           const LpIdentity *, LpProfile *);
int lp_title_valid(const char *);
int lp_https_valid(const char *);
int lp_utf8_valid(const char *, size_t);
LpResult lp_profile_serialize_override(const LpProfile *, char *, size_t,
                                       size_t *);
LpResult lp_profile_set_search_override(const char *, size_t,
                                        const LpIdentity *, const LpProfile *,
                                        const char *, char *, size_t, size_t *);
LpResult lp_profile_override_read(const LpIdentity *, const LpProfile *base,
                                  const LpProfile *previous,
                                  LpResult read_result, const char *, size_t,
                                  LpProfile *);
#ifdef __cplusplus
}
#endif
#endif
