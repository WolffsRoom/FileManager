#ifndef LP_MIGRATION_H
#define LP_MIGRATION_H
#include "transfer.h"
#ifdef __cplusplus
extern "C" {
#endif
#define LP_TAI_CONFIG_MAX 32768
enum {
  LP_LEGACY_SEARCH = 1,
  LP_LEGACY_DOWNLOAD = 2,
  LP_LEGACY_UPDATE = 4,
  LP_LEGACY_INSTALLER = 8
};
typedef struct {
  char before_sha1[41];
  char config[LP_TAI_CONFIG_MAX];
  size_t size;
  unsigned configured_conflicts, resident_conflicts;
  int restart_required, disabled_count;
} LpMigration;
typedef struct {
  void *context;
  int (*stage_verified_binary)(
      void *); /* Exact pinned artifact and SHA-256, backup old binary. */
  int (*backup_config)(void *, const char *, size_t);
  int (*compare_replace_config)(void *, const char *expected_sha1, const char *,
                                size_t);
  void (*discard_staged_binary)(void *);
} LpMigrationIo;
LpResult lp_migration_plan(const char *, size_t, unsigned resident,
                           LpMigration *);
LpResult lp_migration_apply(const LpMigration *, const char *, size_t,
                            const LpMigrationIo *);
#ifdef __cplusplus
}
#endif
#endif
