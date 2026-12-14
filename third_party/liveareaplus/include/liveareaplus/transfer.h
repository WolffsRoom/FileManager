#ifndef LP_TRANSFER_H
#define LP_TRANSFER_H
#include "job.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  uint32_t h[5];
  uint64_t bytes;
  unsigned char block[64];
  size_t used;
} LpSha1;
void lp_sha1_init(LpSha1 *);
void lp_sha1_update(LpSha1 *, const void *, size_t);
void lp_sha1_final(LpSha1 *, char hex[41]);
typedef struct {
  int status, tls_verified, redirects;
  uint64_t start, total;
  char final_url[LP_URL_CAP];
} LpTransferMeta;
typedef struct {
  void *context;
  int (*open)(void *, const char *, uint64_t, LpTransferMeta *);
  int (*read)(void *, void *, size_t); /* <= requested size; 0 means EOF */
  int (*read_staged)(void *, uint64_t, void *, size_t);
  int (*write)(void *, uint64_t, const void *, size_t);
  int (*truncate)(void *);
  void (*close)(void *);
  int (*cancelled)(void *);
  /* Trim stale suffix, flush to durable storage and verify exact final extent.
   */
  int (*finalize_staged)(void *, uint64_t expected_size);
} LpTransferOps;
LpResult lp_transfer_run(LpJob *, const LpTransferOps *, uint64_t resume,
                         void *, size_t);
#ifdef __cplusplus
}
#endif
#endif
