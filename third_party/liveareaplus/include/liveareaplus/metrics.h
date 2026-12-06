#ifndef LP_METRICS_H
#define LP_METRICS_H
#include "profile.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
  LP_PHASE_IDLE,
  LP_PHASE_MANIFEST,
  LP_PHASE_TRANSFER,
  LP_PHASE_VERIFY,
  LP_PHASE_METADATA,
  LP_PHASE_EXTRACT,
  LP_PHASE_WAIT,
  LP_PHASE_PROMOTE,
  LP_PHASE_COUNT
} LpPhase;
typedef struct {
  uint64_t elapsed[LP_PHASE_COUNT], boot_id, last, bytes, entries;
  LpPhase phase;
  int initialized, interrupted;
} LpMetrics;
LpResult lp_metrics_phase(LpMetrics *, LpPhase, uint64_t monotonic_us,
                          uint64_t boot_id);
LpResult lp_metrics_snapshot(const LpMetrics *, uint64_t, LpMetrics *);
typedef struct {
  uint64_t position, reads, seeks, bytes;
  int valid;
} LpReadCursor;
typedef struct {
  void *context;
  int64_t (*seek)(void *, uint64_t);
  int (*read)(void *, void *, size_t);
} LpReadOps;
LpResult lp_read_at(LpReadCursor *, const LpReadOps *, uint64_t, void *,
                    size_t);
typedef struct {
  char paths[8][256];
  unsigned next;
  uint64_t requests, operations, hits;
} LpDirCache;
int lp_ensure_directory(LpDirCache *, const char *,
                        int (*mkdir_fn)(void *, const char *), void *);
#ifdef __cplusplus
}
#endif
#endif
