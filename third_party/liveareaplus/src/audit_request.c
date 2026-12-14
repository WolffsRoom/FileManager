#include "liveareaplus/audit.h"
#include <string.h>
int lp_audit_segment(unsigned permissions, size_t bytes) {
  return (permissions & 7u) == 5u && bytes >= 0x2ad900u &&
         bytes <= 16u * 1024u * 1024u;
}
LpResult lp_audit_token(const char *s, size_t n, char out[17]) {
  static const char prefix[] = "LP-AUDIT-1 ";
  const size_t start = sizeof(prefix) - 1;
  size_t i;
  if (!s || !out || n != start + 17 || memcmp(s, prefix, start) ||
      s[start + 16] != '\n')
    return LP_INVALID;
  for (i = start; i < start + 16; i++)
    if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f')))
      return LP_INVALID;
  memcpy(out, s + start, 16);
  out[16] = 0;
  return LP_OK;
}
