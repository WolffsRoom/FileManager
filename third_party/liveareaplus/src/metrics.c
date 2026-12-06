#include "liveareaplus/metrics.h"
#include <string.h>
LpResult lp_metrics_phase(LpMetrics *m, LpPhase p, uint64_t now,
                          uint64_t boot) {
  if (!m || (unsigned)p >= LP_PHASE_COUNT || !boot ||
      (m->initialized && (unsigned)m->phase >= LP_PHASE_COUNT))
    return LP_INVALID;
  if (m->initialized && boot == m->boot_id) {
    uint64_t elapsed;
    if (now < m->last)
      return LP_INVALID;
    elapsed = now - m->last;
    if (UINT64_MAX - m->elapsed[m->phase] < elapsed)
      return LP_LIMIT;
    m->elapsed[m->phase] += elapsed;
  } else if (m->initialized)
    m->interrupted = 1;
  m->last = now;
  m->boot_id = boot;
  m->phase = p;
  m->initialized = 1;
  return LP_OK;
}
LpResult lp_metrics_snapshot(const LpMetrics *m, uint64_t now, LpMetrics *out) {
  LpMetrics next;
  LpResult result;
  if (!m || !out || !m->initialized)
    return LP_INVALID;
  next = *m;
  result = lp_metrics_phase(&next, next.phase, now, next.boot_id);
  if (result == LP_OK)
    *out = next;
  return result;
}
LpResult lp_read_at(LpReadCursor *cursor, const LpReadOps *ops, uint64_t offset,
                    void *buffer, size_t bytes) {
  size_t done = 0;
  if (!cursor || !ops || !ops->seek || !ops->read || (!buffer && bytes) ||
      bytes > UINT64_MAX - offset)
    return LP_INVALID;
  if (!bytes)
    return LP_OK;
  if (!cursor->valid || cursor->position != offset) {
    int64_t result;
    cursor->seeks++;
    result = ops->seek(ops->context, offset);
    if (result < 0 || (uint64_t)result != offset) {
      cursor->valid = 0;
      return LP_IO;
    }
    cursor->position = offset;
    cursor->valid = 1;
  }
  while (done < bytes) {
    int got;
    size_t request = bytes - done;
    if (request > 1024 * 1024)
      request = 1024 * 1024;
    cursor->reads++;
    got = ops->read(ops->context, (char *)buffer + done, request);
    if (got <= 0 || (size_t)got > request) {
      cursor->valid = 0;
      return LP_IO;
    }
    cursor->position += (size_t)got;
    cursor->bytes += (size_t)got;
    done += (size_t)got;
  }
  return LP_OK;
}
int lp_ensure_directory(LpDirCache *cache, const char *path,
                        int (*mkdir_fn)(void *, const char *), void *context) {
  size_t k, n;
  int result;
  if (!cache || !path || !mkdir_fn)
    return -1;
  n = strlen(path);
  if (!n)
    return -1;
  cache->requests++;
  for (k = 0; k < 8; k++)
    if (!strcmp(cache->paths[k], path)) {
      cache->hits++;
      return 0;
    }
  cache->operations++;
  result = mkdir_fn(context, path);
  if (result < 0)
    return result;
  if (n < sizeof(cache->paths[0])) {
    memcpy(cache->paths[cache->next % 8], path, n + 1);
    cache->next = (cache->next + 1) % 8;
  }
  return 0;
}
