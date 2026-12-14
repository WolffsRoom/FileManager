#include "liveareaplus/profile.h"
#include <string.h>
LpResult lp_profile_override_read(const LpIdentity *id, const LpProfile *base,
                                  const LpProfile *previous, LpResult status,
                                  const char *text, size_t bytes,
                                  LpProfile *out) {
  LpProfile next;
  LpResult result = status;
  if (!id || !base || !out || !lp_title_valid(id->title_id) ||
      strcmp(base->title_id, id->title_id) ||
      (previous && strcmp(previous->title_id, id->title_id)))
    return LP_IDENTITY;
  if (status == LP_ABSENT) {
    *out = *base;
    return LP_OK;
  }
  if (status == LP_OK) {
    result = lp_profile_override(text, bytes, id, base, &next);
    if (result == LP_OK) {
      *out = next;
      return LP_OK;
    }
  }
  if (previous)
    *out = *previous;
  else {
    memset(out, 0, sizeof(*out));
    strcpy(out->title_id, id->title_id);
    out->schema_version = 1;
  }
  return result;
}

int lp_title_valid(const char *s) {
  size_t k;
  if (!s || strlen(s) != 9)
    return 0;
  for (k = 0; k < 9; k++)
    if (!((s[k] >= 'A' && s[k] <= 'Z') || (s[k] >= '0' && s[k] <= '9')))
      return 0;
  return 1;
}
int lp_utf8_valid(const char *s, size_t n) {
  size_t k = 0;
  while (k < n) {
    uint32_t c = (unsigned char)s[k++], min;
    unsigned more;
    if (c < 128) {
      if (!c || (c < 32 && c != '\t' && c != '\n' && c != '\r') || c == 127)
        return 0;
      continue;
    }
    if (c >= 0xc2 && c <= 0xdf) {
      more = 1;
      min = 0x80;
      c &= 31;
    } else if (c >= 0xe0 && c <= 0xef) {
      more = 2;
      min = 0x800;
      c &= 15;
    } else if (c >= 0xf0 && c <= 0xf4) {
      more = 3;
      min = 0x10000;
      c &= 7;
    } else
      return 0;
    while (more--) {
      unsigned a;
      if (k == n)
        return 0;
      a = (unsigned char)s[k++];
      if ((a & 0xc0) != 0x80)
        return 0;
      c = (c << 6) | (a & 63);
    }
    if (c < min || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
      return 0;
  }
  return 1;
}
static int hex(unsigned char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}
int lp_https_valid(const char *s) {
  size_t n, k, hostend;
  int label = 0;
  if (!s || (n = strlen(s)) >= LP_URL_CAP || n < 9 ||
      strncmp(s, "https://", 8) || !lp_utf8_valid(s, n))
    return 0;
  for (hostend = 8; hostend < n && s[hostend] != '/' && s[hostend] != '?' &&
                    s[hostend] != '#';
       hostend++)
    ;
  if (hostend == 8)
    return 0;
  /* DNS/IPv4 authorities only in schema 1; no userinfo, ambiguous escapes or
   * IPv6 literals. */
  for (k = 8; k < hostend; k++) {
    char c = s[k];
    if (c == ':') {
      unsigned port = 0;
      if (!label || k + 1 == hostend)
        return 0;
      for (k++; k < hostend; k++) {
        if (s[k] < '0' || s[k] > '9')
          return 0;
        port = port * 10 + (unsigned)(s[k] - '0');
        if (port > 65535)
          return 0;
      }
      if (!port)
        return 0;
      break;
    }
    if (c == '.') {
      if (!label || s[k - 1] == '-')
        return 0;
      label = 0;
    } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || (c == '-' && label)) {
      label++;
      if (label > 63)
        return 0;
    } else
      return 0;
  }
  if (!label || s[hostend - 1] == '-')
    return 0;
  for (k = hostend; k < n; k++) {
    unsigned char c = (unsigned char)s[k];
    if (c <= 32 || c == 127 || c == '\\' || c == '#')
      return 0;
    if (c == '%') {
      int a, b, v;
      if (k + 2 >= n)
        return 0;
      a = hex((unsigned char)s[k + 1]);
      b = hex((unsigned char)s[k + 2]);
      if (a < 0 || b < 0)
        return 0;
      v = a * 16 + b;
      if (v <= 32 || v == 127 || v == '\\')
        return 0;
      k += 2;
    }
  }
  return 1;
}
typedef struct {
  char section[48], key[64];
} Seen;
static char *trim(char *s) {
  char *e;
  while (*s == ' ' || *s == '\t')
    s++;
  e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r'))
    *--e = 0;
  return s;
}
static LpResult read_profile(const char *s, size_t n, const LpIdentity *id,
                             const LpProfile *base, int legacy,
                             LpProfile *out) {
  LpProfile p;
  char line[LP_URL_CAP + 80], section[48] = "";
  Seen seen[128];
  size_t pos = 0, count = 0;
  int schema = 0, title = 0;
  if (!out || !id || !lp_title_valid(id->title_id))
    return LP_IDENTITY;
  if (!s)
    return n ? LP_INVALID : LP_ABSENT;
  if (n > LP_CONFIG_MAX)
    return LP_LIMIT;
  if (!lp_utf8_valid(s, n))
    return LP_INVALID;
  if (base) {
    if (strcmp(base->title_id, id->title_id))
      return LP_IDENTITY;
    p = *base;
  } else {
    memset(&p, 0, sizeof(p));
    strcpy(p.title_id, id->title_id);
    p.schema_version = 1;
    p.legacy = legacy;
  }
  if (n >= 3 && !memcmp(s, "\xef\xbb\xbf", 3))
    pos = 3;
  while (pos < n) {
    size_t start = pos, len, j;
    char *a, *eq, *v;
    while (pos < n && s[pos] != '\n')
      pos++;
    len = pos - start;
    if (pos < n)
      pos++;
    if (len >= sizeof(line))
      return LP_LIMIT;
    memcpy(line, s + start, len);
    line[len] = 0;
    a = trim(line);
    if (!*a || *a == ';' || *a == '#')
      continue;
    if (*a == '[') {
      char *end = strchr(a, ']');
      if (legacy || !end || *trim(end + 1))
        return LP_INVALID;
      *end = 0;
      if (strlen(a + 1) >= sizeof(section) || !a[1])
        return LP_INVALID;
      strcpy(section, a + 1);
      continue;
    }
    eq = strchr(a, '=');
    if (!eq)
      return LP_INVALID;
    *eq = 0;
    a = trim(a);
    v = trim(eq + 1);
    if (!*a || strlen(a) >= sizeof(seen[0].key))
      return LP_INVALID;
    for (j = 0; j < count; j++)
      if (!strcmp(seen[j].section, section) && !strcmp(seen[j].key, a))
        return LP_INVALID;
    if (count == 128)
      return LP_LIMIT;
    strcpy(seen[count].section, section);
    strcpy(seen[count++].key, a);
    if ((!legacy && !strcmp(section, "LiveAreaPlus")) ||
        (legacy && !*section)) {
      if (!strcmp(a, "title_id")) {
        if (!lp_title_valid(v) || strcmp(v, id->title_id))
          return LP_IDENTITY;
        title = 1;
      } else if (!legacy && !strcmp(a, "schema_version")) {
        if (strcmp(v, "1"))
          return LP_UNSUPPORTED;
        schema = 1;
      }
    }
    if (!legacy && !strcmp(section, "Search") && !strcmp(a, "url")) {
      if (*v && !lp_https_valid(v))
        return LP_INVALID;
      if (!*v && !base)
        return LP_INVALID;
      strcpy(p.search_url, v);
      p.has_search = !!*v;
    }
    if ((!legacy && !strcmp(section, "Updates") &&
         !strcmp(a, "manifest_url")) ||
        (legacy && !*section && !strcmp(a, "update_url"))) {
      if (*v && !lp_https_valid(v))
        return LP_INVALID;
      if (!*v && !base)
        return LP_INVALID;
      strcpy(p.manifest_url, v);
      p.has_updates = !!*v;
    }
    if (!legacy && !strcmp(section, "LiveArea") && !strcmp(a, "hide_store")) {
      if (strcmp(v, "0") && strcmp(v, "1"))
        return LP_INVALID;
      p.hide_store = (*v == '1');
      p.has_store_request = 1;
    }
  }
  if (!base && (!title || (!legacy && !schema) || (legacy && !p.has_updates)))
    return LP_INVALID;
  *out = p;
  return LP_OK;
}
LpResult lp_profile_parse(const char *s, size_t n, const LpIdentity *i,
                          LpProfile *o) {
  return read_profile(s, n, i, NULL, 0, o);
}
LpResult lp_profile_parse_legacy(const char *s, size_t n, const LpIdentity *i,
                                 LpProfile *o) {
  return read_profile(s, n, i, NULL, 1, o);
}
LpResult lp_profile_override(const char *s, size_t n, const LpIdentity *i,
                             const LpProfile *b, LpProfile *o) {
  if (!b)
    return LP_INVALID;
  return read_profile(s, n, i, b, 0, o);
}
LpResult lp_profile_select(const char *s, size_t n, const char *l, size_t z,
                           const LpIdentity *i, LpProfile *o) {
  if (s || n)
    return lp_profile_parse(s, n, i, o);
  return lp_profile_parse_legacy(l, z, i, o);
}

LpResult lp_profile_set_search_override(const char *old, size_t size,
                                        const LpIdentity *id,
                                        const LpProfile *base, const char *url,
                                        char *out, size_t cap, size_t *bytes) {
  char result[LP_CONFIG_MAX + 1], line[LP_URL_CAP + 80];
  size_t at = 0, used = 0;
  int search = 0, replaced = 0;
  const char *eol = "\n";
  LpProfile effective;
  if (!out || !bytes || !base || !id || !url || !lp_https_valid(url) ||
      (!old && size) || size > LP_CONFIG_MAX)
    return LP_INVALID;
  if (lp_profile_override(old ? old : "", size, id, base, &effective) != LP_OK)
    return LP_INVALID;
  for (size_t i = 1; i < size; i++)
    if (old[i - 1] == '\r' && old[i] == '\n') {
      eol = "\r\n";
      break;
    }
  while (at < size) {
    size_t start = at, end, n;
    char *key, *equal;
    while (at < size && old[at] != '\n')
      at++;
    end = at;
    if (at < size)
      at++;
    n = end - start;
    if (n >= sizeof(line))
      return LP_LIMIT;
    memcpy(line, old + start, n);
    line[n] = 0;
    key = trim(line);
    if (!start && n >= 3 && !memcmp(line, "\xef\xbb\xbf", 3))
      key = trim(line + 3);
    if (*key == '[')
      search = !strcmp(key, "[Search]");
    equal = strchr(key, '=');
    if (search && equal) {
      *equal = 0;
      if (!strcmp(trim(key), "url")) {
        const char *parts[] = {"url=", url, eol};
        unsigned j;
        for (j = 0; j < 3; j++) {
          n = strlen(parts[j]);
          if (n > LP_CONFIG_MAX - used)
            return LP_LIMIT;
          memcpy(result + used, parts[j], n);
          used += n;
        }
        replaced = 1;
        continue;
      }
    }
    n = at - start;
    if (n > LP_CONFIG_MAX - used)
      return LP_LIMIT;
    memcpy(result + used, old + start, n);
    used += n;
  }
  if (!replaced) {
    const char *parts[] = {used && result[used - 1] != '\n' ? eol : "",
                           "[Search]",
                           eol,
                           "url=",
                           url,
                           eol};
    unsigned j;
    for (j = 0; j < 6; j++) {
      size_t n = strlen(parts[j]);
      if (n > LP_CONFIG_MAX - used)
        return LP_LIMIT;
      memcpy(result + used, parts[j], n);
      used += n;
    }
  }
  result[used] = 0;
  if (used >= cap)
    return LP_LIMIT;
  if (lp_profile_override(result, used, id, base, &effective) != LP_OK)
    return LP_INVALID;
  memcpy(out, result, used + 1);
  *bytes = used;
  return LP_OK;
}

LpResult lp_profile_serialize_override(const LpProfile *p, char *out,
                                       size_t cap, size_t *bytes) {
  const char *parts[13];
  size_t i, need = 0;
  if (!p || !out || !bytes || !memchr(p->title_id, 0, sizeof(p->title_id)) ||
      !memchr(p->search_url, 0, sizeof(p->search_url)) ||
      !memchr(p->manifest_url, 0, sizeof(p->manifest_url)) ||
      !lp_title_valid(p->title_id) || p->schema_version != 1 ||
      (p->has_search && !lp_https_valid(p->search_url)) ||
      (p->has_updates && !lp_https_valid(p->manifest_url)))
    return LP_INVALID;
  parts[0] = "[LiveAreaPlus]\nschema_version=1\ntitle_id=";
  parts[1] = p->title_id;
  parts[2] = "\n[Search]\nurl=";
  parts[3] = p->has_search ? p->search_url : "";
  parts[4] = "\n[Updates]\nmanifest_url=";
  parts[5] = p->has_updates ? p->manifest_url : "";
  parts[6] = "\n";
  parts[7] = p->has_store_request ? "[LiveArea]\nhide_store=" : "";
  parts[8] = p->has_store_request ? (p->hide_store ? "1\n" : "0\n") : "";
  for (i = 0; i < 9; i++)
    need += strlen(parts[i]);
  if (need >= cap || need > LP_CONFIG_MAX)
    return LP_LIMIT;
  need = 0;
  for (i = 0; i < 9; i++) {
    size_t n = strlen(parts[i]);
    memcpy(out + need, parts[i], n);
    need += n;
  }
  out[need] = 0;
  *bytes = need;
  return LP_OK;
}
