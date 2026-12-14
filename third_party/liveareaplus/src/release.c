#include "liveareaplus/release.h"
#include <string.h>
int lp_version_valid(const char *s) {
  size_t k;
  if (!s || strlen(s) != 5 || s[2] != '.')
    return 0;
  for (k = 0; k < 5; k++)
    if (k != 2 && (s[k] < '0' || s[k] > '9'))
      return 0;
  return 1;
}
int lp_version_compare(const char *a, const char *b) {
  int v;
  if (!lp_version_valid(a) || !lp_version_valid(b))
    return 0;
  v = strcmp(a, b);
  return (v > 0) - (v < 0);
}
typedef struct {
  char name[64], value[LP_URL_CAP];
} Attribute;
typedef struct {
  const char *s;
  size_t n, p;
} Xml;
static int space(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}
static void skip(Xml *x) {
  while (x->p < x->n && space(x->s[x->p]))
    x->p++;
}
static int namechar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ':';
}
static int name(Xml *x, char out[64]) {
  size_t z = 0;
  while (x->p < x->n && namechar(x->s[x->p])) {
    if (z == 63)
      return 0;
    out[z++] = x->s[x->p++];
  }
  out[z] = 0;
  return z != 0;
}
static int entity(Xml *x, char *v) {
  static const char *keys[] = {"amp;", "lt;", "gt;", "quot;", "apos;"};
  static const char values[] = "&<>\"'";
  size_t k;
  for (k = 0; k < 5; k++) {
    size_t n = strlen(keys[k]);
    if (x->n - x->p >= n && !memcmp(x->s + x->p, keys[k], n)) {
      x->p += n;
      *v = values[k];
      return 1;
    }
  }
  if (x->p < x->n && x->s[x->p] == '#') {
    unsigned c = 0, base = 10, digits = 0;
    x->p++;
    if (x->p < x->n && x->s[x->p] == 'x') {
      base = 16;
      x->p++;
    }
    while (x->p < x->n && x->s[x->p] != ';') {
      unsigned char a = (unsigned char)x->s[x->p++];
      unsigned d;
      if (a >= '0' && a <= '9')
        d = a - '0';
      else if (base == 16 && a >= 'a' && a <= 'f')
        d = a - 'a' + 10;
      else if (base == 16 && a >= 'A' && a <= 'F')
        d = a - 'A' + 10;
      else
        return 0;
      c = c * base + d;
      if (c > 126)
        return 0;
      digits++;
    }
    if (!digits || c < 32 || x->p == x->n)
      return 0;
    x->p++;
    *v = (char)c;
    return 1;
  }
  return 0;
}
static int value(Xml *x, char out[LP_URL_CAP]) {
  char quote;
  size_t z = 0;
  if (x->p == x->n)
    return 0;
  quote = x->s[x->p++];
  if (quote != '\'' && quote != '"')
    return 0;
  while (x->p < x->n && x->s[x->p] != quote) {
    char c = x->s[x->p++];
    if (c == '<' || c == '\n' || c == '\r' || c == '\t')
      return 0;
    if (c == '&' && !entity(x, &c))
      return 0;
    if (z == LP_URL_CAP - 1)
      return 0;
    out[z++] = c;
  }
  if (x->p == x->n)
    return 0;
  x->p++;
  out[z] = 0;
  return 1;
}
static const char *attr(Attribute *a, size_t n, const char *key) {
  size_t k;
  for (k = 0; k < n; k++)
    if (!strcmp(a[k].name, key))
      return a[k].value;
  return NULL;
}
static int copy(char *out, size_t cap, const char *s) {
  if (!s || strlen(s) >= cap)
    return 0;
  strcpy(out, s);
  return 1;
}
static int package(Attribute *a, size_t count, LpRelease *r) {
  const char *s;
  size_t k;
  uint64_t bytes = 0;
  if (!copy(r->version, sizeof(r->version), attr(a, count, "version")) ||
      !lp_version_valid(r->version))
    return LP_INVALID;
  if (!copy(r->content_id, sizeof(r->content_id), attr(a, count, "content_id")))
    return LP_IDENTITY;
  if (!copy(r->sha1, sizeof(r->sha1), attr(a, count, "sha1sum")) ||
      strlen(r->sha1) != 40)
    return LP_INVALID;
  for (k = 0; k < 40; k++) {
    char c = r->sha1[k];
    if (c >= 'A' && c <= 'F')
      r->sha1[k] = (char)(c + 'a' - 'A');
    else if (!((c >= 'a' && c <= 'f') || (c >= '0' && c <= '9')))
      return LP_INVALID;
  }
  s = attr(a, count, "size");
  if (!s || !*s || strlen(s) > 10)
    return LP_INVALID;
  for (k = 0; s[k]; k++) {
    if (s[k] < '0' || s[k] > '9')
      return LP_INVALID;
    bytes = bytes * 10 + (unsigned)(s[k] - '0');
    if (bytes > UINT32_MAX)
      return LP_LIMIT;
  }
  if (!bytes)
    return LP_INVALID;
  r->size = bytes;
  if (!copy(r->url, sizeof(r->url), attr(a, count, "url")) ||
      !lp_https_valid(r->url))
    return LP_INVALID;
  s = strchr(r->url, '?');
  k = s ? (size_t)(s - r->url) : strlen(r->url);
  if (k < 4 || memcmp(r->url + k - 4, ".vpk", 4))
    return LP_UNSUPPORTED;
  return LP_OK;
}
LpResult lp_release_parse(const char *s, size_t n, const LpIdentity *id,
                          LpRelease *out) {
  Xml x = {s, n, 0};
  LpRelease r;
  char stack[16][64];
  size_t depth = 0;
  int root = 0, closed = 0, packages = 0;
  if (!s || !out || !id || !lp_title_valid(id->title_id))
    return LP_INVALID;
  if (n > 65536)
    return LP_LIMIT;
  if (!lp_utf8_valid(s, n))
    return LP_INVALID;
  memset(&r, 0, sizeof(r));
  if (n >= 3 && !memcmp(s, "\xef\xbb\xbf", 3))
    x.p = 3;
  skip(&x);
  if (x.n - x.p >= 5 && !memcmp(s + x.p, "<?xml", 5)) {
    x.p += 5;
    while (x.p + 1 < n && !(s[x.p] == '?' && s[x.p + 1] == '>'))
      x.p++;
    if (x.p + 1 >= n)
      return LP_INVALID;
    x.p += 2;
  }
  while (x.p < n) {
    char tag[64];
    Attribute attrs[16];
    size_t count = 0, j;
    int self = 0;
    if (s[x.p] != '<') {
      char c = s[x.p++];
      if (!depth && !space(c))
        return LP_INVALID;
      if (c == '&' && !entity(&x, &c))
        return LP_INVALID;
      continue;
    }
    x.p++;
    if (x.p == n)
      return LP_INVALID;
    if (s[x.p] == '/') {
      x.p++;
      if (!name(&x, tag))
        return LP_INVALID;
      skip(&x);
      if (x.p == n || s[x.p++] != '>' || !depth ||
          strcmp(stack[depth - 1], tag))
        return LP_INVALID;
      depth--;
      if (!depth)
        closed = 1;
      continue;
    }
    if (closed || s[x.p] == '!' || s[x.p] == '?' || !name(&x, tag))
      return LP_INVALID;
    while (x.p < n) {
      size_t prior = x.p;
      skip(&x);
      if (x.p == n)
        return LP_INVALID;
      if (s[x.p] == '>') {
        x.p++;
        break;
      }
      if (s[x.p] == '/' && x.p + 1 < n && s[x.p + 1] == '>') {
        x.p += 2;
        self = 1;
        break;
      }
      if (prior == x.p || count == 16 || !name(&x, attrs[count].name))
        return LP_INVALID;
      for (j = 0; j < count; j++)
        if (!strcmp(attrs[j].name, attrs[count].name))
          return LP_INVALID;
      skip(&x);
      if (x.p == n || s[x.p++] != '=')
        return LP_INVALID;
      skip(&x);
      if (!value(&x, attrs[count].value))
        return LP_INVALID;
      count++;
    }
    if (!depth) {
      const char *v;
      if (root++ || strcmp(tag, "titlepatch"))
        return LP_INVALID;
      v = attr(attrs, count, "titleid");
      if (!v || strcmp(v, id->title_id))
        return LP_IDENTITY;
      strcpy(r.title_id, id->title_id);
    }
    if (!strcmp(tag, "package")) {
      LpResult result;
      if (depth != 2 || strcmp(stack[1], "tag") || packages++)
        return LP_UNSUPPORTED;
      result = (LpResult)package(attrs, count, &r);
      if (result != LP_OK)
        return result;
      if (!*id->content_id || strcmp(r.content_id, id->content_id))
        return LP_IDENTITY;
    }
    if (!strcmp(tag, "changeinfo")) {
      const char *v = attr(attrs, count, "url");
      if (depth != 3 || strcmp(stack[2], "package") || *r.changeinfo || !v ||
          !lp_https_valid(v))
        return LP_INVALID;
      strcpy(r.changeinfo, v);
    }
    if (!self) {
      if (depth == 16)
        return LP_LIMIT;
      strcpy(stack[depth++], tag);
    } else if (!depth)
      closed = 1;
  }
  if (!root || !closed || depth || packages != 1)
    return LP_INVALID;
  *out = r;
  return LP_OK;
}
LpResult lp_release_publish_generation(LpReleaseCache *c, const LpRelease *r,
                                       int result, uint64_t generation) {
  if (!c)
    return LP_INVALID;
  if (generation <= c->generation)
    return LP_STATE;
  if (result == LP_OK &&
      (!r || !lp_title_valid(r->title_id) || !lp_version_valid(r->version)))
    return LP_INVALID;
  if (c->valid && r && strcmp(c->release.title_id, r->title_id))
    return LP_IDENTITY;
  c->generation = generation;
  c->last_check = result;
  if (result == LP_OK) {
    c->release = *r;
    c->valid = 1;
  }
  return (LpResult)result;
}
LpResult lp_release_publish(LpReleaseCache *c, const LpRelease *r, int result) {
  if (!c || c->generation == UINT64_MAX)
    return LP_LIMIT;
  return lp_release_publish_generation(c, r, result, c->generation + 1);
}
