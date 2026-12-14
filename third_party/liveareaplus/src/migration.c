#include "liveareaplus/migration.h"
#include <string.h>
static void digest(const char *s, size_t n, char out[41]) {
  LpSha1 h;
  lp_sha1_init(&h);
  lp_sha1_update(&h, s, n);
  lp_sha1_final(&h, out);
}
static int append(LpMigration *p, const char *s, size_t n) {
  if (n >= sizeof(p->config) - p->size)
    return 0;
  memcpy(p->config + p->size, s, n);
  p->size += n;
  p->config[p->size] = 0;
  return 1;
}
static unsigned plugin_kind(const char *line) {
  const char *name = line;
  size_t k;
  char base[128];
  for (k = 0; line[k]; k++)
    if (line[k] == '/' || line[k] == '\\' || line[k] == ':')
      name = line + k + 1;
  if (strlen(name) >= sizeof(base))
    return 0;
  for (k = 0; name[k]; k++) {
    char c = name[k];
    base[k] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
  }
  base[k] = 0;
  if (!strcmp(base, "fm-livearea.suprx"))
    return LP_LEGACY_SEARCH;
  if (!strcmp(base, "download_enabler.suprx") ||
      !strcmp(base, "downloadenabler.suprx"))
    return LP_LEGACY_DOWNLOAD;
  if (!strcmp(base, "vita-homebrew-update.suprx") ||
      !strcmp(base, "homebrewupdate.suprx"))
    return LP_LEGACY_UPDATE;
  if (!strcmp(base, "liveareaplus.suprx"))
    return 16;
  return 0;
}
LpResult lp_migration_plan(const char *config, size_t n, unsigned resident,
                           LpMigration *out) {
  LpMigration p;
  size_t at = 0;
  const char *eol = "\n";
  int inserted = 0;
  if (!config || !out || resident > 15 || !lp_utf8_valid(config, n))
    return LP_INVALID;
  if (n >= LP_TAI_CONFIG_MAX)
    return LP_LIMIT;
  memset(&p, 0, sizeof(p));
  p.resident_conflicts = resident;
  p.restart_required = 1;
  digest(config, n, p.before_sha1);
  for (size_t k = 1; k < n; k++)
    if (config[k - 1] == '\r' && config[k] == '\n') {
      eol = "\r\n";
      break;
    }
  if (n >= 3 && !memcmp(config, "\xef\xbb\xbf", 3)) {
    if (!append(&p, config, 3))
      return LP_LIMIT;
    at = 3;
  }
  while (at < n) {
    size_t start = at, end, trim_start, trim_end;
    char line[512];
    unsigned kind = 0;
    while (at < n && config[at] != '\n')
      at++;
    end = at;
    if (at < n)
      at++;
    trim_start = start;
    trim_end = end;
    while (trim_start < trim_end &&
           (config[trim_start] == ' ' || config[trim_start] == '\t'))
      trim_start++;
    while (trim_end > trim_start &&
           (config[trim_end - 1] == '\r' || config[trim_end - 1] == ' ' ||
            config[trim_end - 1] == '\t'))
      trim_end--;
    if (trim_end - trim_start >= sizeof(line))
      return LP_LIMIT;
    memcpy(line, config + trim_start, trim_end - trim_start);
    line[trim_end - trim_start] = 0;
    if (*line && *line != '#' && *line != '*')
      kind = plugin_kind(line);
    if (kind == 16)
      continue; /* Reinsert a single canonical directive, making reapplication
                   idempotent. */
    if (kind) {
      if (!append(&p, "# LiveAreaPlus: ", sizeof("# LiveAreaPlus: ") - 1))
        return LP_LIMIT;
      p.configured_conflicts |= kind;
      p.disabled_count++;
    }
    if (!append(&p, config + start, at - start))
      return LP_LIMIT;
    if (!strcmp(line, "*main") && !inserted) {
      if (at == end && !append(&p, eol, strlen(eol)))
        return LP_LIMIT;
      if (!append(&p, "ur0:tai/liveareaplus.suprx",
                  sizeof("ur0:tai/liveareaplus.suprx") - 1) ||
          !append(&p, eol, strlen(eol)))
        return LP_LIMIT;
      inserted = 1;
    }
  }
  if (!inserted) {
    if (p.size && p.config[p.size - 1] != '\n' && !append(&p, eol, strlen(eol)))
      return LP_LIMIT;
    if (!append(&p, "*main", 5) || !append(&p, eol, strlen(eol)) ||
        !append(&p, "ur0:tai/liveareaplus.suprx",
                sizeof("ur0:tai/liveareaplus.suprx") - 1) ||
        !append(&p, eol, strlen(eol)))
      return LP_LIMIT;
  }
  *out = p;
  return LP_OK;
}
LpResult lp_migration_apply(const LpMigration *plan, const char *original,
                            size_t n, const LpMigrationIo *io) {
  char hash[41];
  if (!plan || !original || !io || !io->stage_verified_binary ||
      !io->backup_config || !io->compare_replace_config ||
      !io->discard_staged_binary || n >= LP_TAI_CONFIG_MAX ||
      plan->size >= LP_TAI_CONFIG_MAX)
    return LP_INVALID;
  digest(original, n, hash);
  if (strcmp(hash, plan->before_sha1))
    return LP_CONFLICT;
  if (io->stage_verified_binary(io->context) != 0) {
    io->discard_staged_binary(io->context);
    return LP_IO;
  }
  if (io->backup_config(io->context, original, n) != 0) {
    io->discard_staged_binary(io->context);
    return LP_IO;
  }
  if (io->compare_replace_config(io->context, plan->before_sha1, plan->config,
                                 plan->size) != 0) {
    io->discard_staged_binary(io->context);
    return LP_CONFLICT;
  }
  return LP_OK;
}
