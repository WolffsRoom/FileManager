#include "liveareaplus/protocol.h"
#include <string.h>
static int ci_prefix(const char *s, const char *p) {
  while (*p) {
    unsigned a = (unsigned char)*s++, b = (unsigned char)*p++;
    if (a >= 'A' && a <= 'Z')
      a += 32;
    if (b >= 'A' && b <= 'Z')
      b += 32;
    if (a != b)
      return 0;
  }
  return 1;
}
LpResult lp_protocol_parse(const char *text, size_t n, LpRequest *out) {
  char request[4096], *first, *path, *version, *line, *headers;
  LpRequest next;
  int post, length_seen = 0;
  if (!text || !out || !n || n >= sizeof(request) || memchr(text, 0, n))
    return LP_INVALID;
  memcpy(request, text, n);
  request[n] = 0;
  headers = strstr(request, "\r\n\r\n");
  if (!headers || headers + 4 != request + n)
    return LP_INVALID;
  first = strstr(request, "\r\n");
  if (!first)
    return LP_INVALID;
  *first = 0;
  path = strchr(request, ' ');
  if (!path)
    return LP_INVALID;
  *path++ = 0;
  version = strchr(path, ' ');
  if (!version)
    return LP_INVALID;
  *version++ = 0;
  if (strncmp(path, "/liveareaplus/", 14))
    return LP_ABSENT;
  if (strcmp(version, "HTTP/1.1") && strcmp(version, "HTTP/1.0"))
    return LP_INVALID;
  if (strncmp(path, "/liveareaplus/v1/", 17))
    return LP_UNSUPPORTED;
  if (!strcmp(request, "POST"))
    post = 1;
  else if (!strcmp(request, "GET"))
    post = 0;
  else
    return LP_INVALID;
  for (line = first + 2; line < headers;) {
    char *end = strstr(line, "\r\n");
    if (!end)
      return LP_INVALID;
    *end = 0;
    if (ci_prefix(line, "Content-Length:")) {
      char *v = line + 15;
      if (length_seen++)
        return LP_INVALID;
      while (*v == ' ' || *v == '\t')
        v++;
      if (strcmp(v, "0"))
        return LP_INVALID;
    }
    if (ci_prefix(line, "Transfer-Encoding:") || ci_prefix(line, "Upgrade:"))
      return LP_INVALID;
    if (!strchr(line, ':'))
      return LP_INVALID;
    line = end + 2;
  }
  memset(&next, 0, sizeof(next));
  path += 17;
  if (!strcmp(path, "status")) {
    if (post)
      return LP_INVALID;
    next.kind = LP_REQUEST_STATUS;
  } else if (!strcmp(path, "apps")) {
    if (post)
      return LP_INVALID;
    next.kind = LP_REQUEST_APPS;
  } else if (!strcmp(path, "reload")) {
    if (!post)
      return LP_INVALID;
    next.kind = LP_REQUEST_RELOAD;
  } else {
    const char *id;
    if (!post)
      return LP_INVALID;
    if (!strncmp(path, "check/", 6)) {
      next.kind = LP_REQUEST_CHECK;
      id = path + 6;
    } else if (!strncmp(path, "download/", 9)) {
      next.kind = LP_REQUEST_DOWNLOAD;
      id = path + 9;
    } else if (!strncmp(path, "install/", 8)) {
      next.kind = LP_REQUEST_INSTALL;
      id = path + 8;
    } else
      return LP_INVALID;
    if (!lp_title_valid(id))
      return LP_INVALID;
    memcpy(next.title_id, id, 10);
  }
  *out = next;
  return LP_OK;
}

LpResult lp_protocol_status(const char *text, size_t size,
                            LpRuntimeStatus *out) {
  static const char *names[] = {
      "protocol",        "version",    "firmware",
      "browser",         "search",     "native_updates",
      "local_installer", "hide_store", "extra_button"};
  char body[2048], *at;
  unsigned seen = 0;
  LpRuntimeStatus next;
  if (!text || !out || !size || size >= sizeof(body) || memchr(text, 0, size))
    return LP_INVALID;
  memset(&next, 0, sizeof(next));
  memcpy(body, text, size);
  body[size] = 0;
  at = body;
  while (*at) {
    char *end = strchr(at, '\n'), *value;
    unsigned field;
    if (!end)
      return LP_INVALID;
    *end = 0;
    value = strchr(at, '=');
    if (!value)
      return LP_INVALID;
    *value++ = 0;
    for (field = 0; field < 9; field++)
      if (!strcmp(at, names[field]))
        break;
    if (field == 9 || (seen & (1u << field)))
      return LP_INVALID;
    seen |= 1u << field;
    if (field == 0) {
      if (strcmp(value, "1"))
        return LP_UNSUPPORTED;
    } else if (field == 1) {
      size_t n = strlen(value), i;
      if (!n || n >= sizeof(next.version))
        return LP_INVALID;
      for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)value[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
              (c >= 'A' && c <= 'Z') || c == '.' || c == '-'))
          return LP_INVALID;
      }
      memcpy(next.version, value, n + 1);
    } else if (field == 2) {
      unsigned i;
      uint32_t v = 0;
      if (strlen(value) != 8)
        return LP_INVALID;
      for (i = 0; i < 8; i++) {
        unsigned char c = (unsigned char)value[i];
        unsigned digit;
        if (c >= '0' && c <= '9')
          digit = c - '0';
        else if (c >= 'a' && c <= 'f')
          digit = c - 'a' + 10;
        else
          return LP_INVALID;
        v = (v << 4) | digit;
      }
      next.firmware = v;
    } else {
      int v;
      if (value[0] < '0' || value[0] > '4' || value[1])
        return LP_INVALID;
      v = value[0] - '0';
      switch (field) {
      case 3:
        next.browser = v;
        break;
      case 4:
        next.search = v;
        break;
      case 5:
        next.native_updates = v;
        break;
      case 6:
        if (v > 1)
          return LP_INVALID;
        next.local_installer = v;
        break;
      case 7:
        next.hide_store = v;
        break;
      case 8:
        next.extra_button = v;
        break;
      }
    }
    at = end + 1;
  }
  if (seen != 511 || (next.local_installer && next.browser != 1))
    return LP_INVALID;
  *out = next;
  return LP_OK;
}
