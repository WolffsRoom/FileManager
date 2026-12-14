#ifndef LP_RELEASE_H
#define LP_RELEASE_H
#include "profile.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  char title_id[10], version[6], content_id[64], sha1[41];
  char url[LP_URL_CAP], changeinfo[LP_URL_CAP];
  uint64_t size;
} LpRelease;
typedef struct {
  LpRelease release;
  uint64_t generation;
  int valid, last_check;
} LpReleaseCache;
/* Single-owner cache: all publication AND reads require the controller's same
 * external lock or serialized worker queue. These functions are not atomic
 * cross-thread APIs. Never expose a partially written cache to UI callbacks. */
LpResult lp_release_parse(const char *, size_t, const LpIdentity *,
                          LpRelease *);
LpResult lp_release_publish(LpReleaseCache *, const LpRelease *, int);
LpResult lp_release_publish_generation(LpReleaseCache *, const LpRelease *, int,
                                       uint64_t);
int lp_version_valid(const char *);
int lp_version_compare(const char *, const char *);
LpResult lp_search_resolve(const LpProfile *, const LpIdentity *, size_t,
                           const char *, char *, size_t);
#ifdef __cplusplus
}
#endif
#endif
