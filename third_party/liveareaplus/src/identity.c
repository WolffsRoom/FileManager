#include "liveareaplus/status.h"
#include <string.h>
static uint32_t u32(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}
static int string_at(const unsigned char *p, size_t n, size_t at, size_t bytes,
                     char *out, size_t cap) {
  size_t k;
  if (at > n || bytes > n - at || !bytes || bytes > cap || p[at + bytes - 1])
    return 0;
  for (k = 0; k + 1 < bytes; k++)
    if (!p[at + k])
      return 0;
  if (!lp_utf8_valid((const char *)p + at, bytes - 1))
    return 0;
  memcpy(out, p + at, bytes);
  return 1;
}
LpResult lp_identity_parse(const unsigned char *p, size_t n, const char *folder,
                           LpIdentity *out) {
  size_t keys, data, count, k, j;
  LpIdentity next;
  char seen[128][64];
  int titleid = 0, version = 0, display = 0;
  if (!p || !out || !lp_title_valid(folder) || n < 20 || n > 65536)
    return LP_INVALID;
  if (u32(p) != 0x46535000 || u32(p + 4) != 0x101)
    return LP_INVALID;
  keys = u32(p + 8);
  data = u32(p + 12);
  count = u32(p + 16);
  if (count > 128 || keys < 20 + count * 16 || keys >= data || data >= n)
    return LP_INVALID;
  memset(&next, 0, sizeof(next));
  for (k = 0; k < count; k++) {
    const unsigned char *e = p + 20 + k * 16;
    size_t key = (size_t)e[0] + ((size_t)e[1] << 8), len = u32(e + 4),
           allocated = u32(e + 8), offset = u32(e + 12), z;
    unsigned format = (unsigned)e[2] + ((unsigned)e[3] << 8);
    char value[128];
    if (key >= data - keys || offset > n - data ||
        allocated > n - data - offset || len > allocated)
      return LP_INVALID;
    for (z = 0; keys + key + z < data && p[keys + key + z]; z++)
      ;
    if (!z || z >= sizeof(seen[0]) || keys + key + z == data)
      return LP_INVALID;
    memcpy(seen[k], p + keys + key, z);
    seen[k][z] = 0;
    for (j = 0; j < k; j++)
      if (!strcmp(seen[j], seen[k]))
        return LP_INVALID;
    if (!strcmp(seen[k], "TITLE_ID") || !strcmp(seen[k], "APP_VER") ||
        !strcmp(seen[k], "CONTENT_ID") || !strcmp(seen[k], "TITLE") ||
        (!strncmp(seen[k], "TITLE_", 6) && strlen(seen[k]) == 8 &&
         seen[k][6] >= '0' && seen[k][6] <= '1' && seen[k][7] >= '0' &&
         seen[k][7] <= '9')) {
      if (format != 0x204 ||
          !string_at(p, n, data + offset, len, value, sizeof(value)))
        return LP_INVALID;
      if (!strcmp(seen[k], "TITLE_ID")) {
        if (!lp_title_valid(value) || strcmp(value, folder))
          return LP_IDENTITY;
        strcpy(next.title_id, value);
        titleid = 1;
      } else if (!strcmp(seen[k], "APP_VER")) {
        if (!lp_version_valid(value))
          return LP_INVALID;
        strcpy(next.app_ver, value);
        version = 1;
      } else if (!strcmp(seen[k], "CONTENT_ID")) {
        if (strlen(value) >= sizeof(next.content_id))
          return LP_INVALID;
        strcpy(next.content_id, value);
      } else {
        if (next.title_count == LP_TITLE_COUNT)
          return LP_LIMIT;
        strcpy(next.titles[next.title_count++], value);
        if (!strcmp(seen[k], "TITLE"))
          display = 1;
      }
    }
  }
  if (!titleid || !version || !display)
    return LP_INVALID;
  *out = next;
  return LP_OK;
}
