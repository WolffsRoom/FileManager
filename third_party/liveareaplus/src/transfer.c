#include "liveareaplus/transfer.h"
#include <string.h>
static uint32_t rol(uint32_t v, unsigned n) {
  return (v << n) | (v >> (32 - n));
}
static void compress(LpSha1 *s) {
  uint32_t w[80], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3],
                  e = s->h[4];
  unsigned k;
  for (k = 0; k < 16; k++) {
    const unsigned char *p = s->block + k * 4;
    w[k] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
  }
  for (k = 16; k < 80; k++)
    w[k] = rol(w[k - 3] ^ w[k - 8] ^ w[k - 14] ^ w[k - 16], 1);
  for (k = 0; k < 80; k++) {
    uint32_t f, constant, temp;
    if (k < 20) {
      f = (b & c) | (~b & d);
      constant = 0x5a827999;
    } else if (k < 40) {
      f = b ^ c ^ d;
      constant = 0x6ed9eba1;
    } else if (k < 60) {
      f = (b & c) | (b & d) | (c & d);
      constant = 0x8f1bbcdc;
    } else {
      f = b ^ c ^ d;
      constant = 0xca62c1d6;
    }
    temp = rol(a, 5) + f + e + constant + w[k];
    e = d;
    d = c;
    c = rol(b, 30);
    b = a;
    a = temp;
  }
  s->h[0] += a;
  s->h[1] += b;
  s->h[2] += c;
  s->h[3] += d;
  s->h[4] += e;
}
void lp_sha1_init(LpSha1 *s) {
  memset(s, 0, sizeof(*s));
  s->h[0] = 0x67452301;
  s->h[1] = 0xefcdab89;
  s->h[2] = 0x98badcfe;
  s->h[3] = 0x10325476;
  s->h[4] = 0xc3d2e1f0;
}
void lp_sha1_update(LpSha1 *s, const void *data, size_t n) {
  const unsigned char *p = data;
  s->bytes += n;
  while (n) {
    size_t take = 64 - s->used;
    if (take > n)
      take = n;
    memcpy(s->block + s->used, p, take);
    p += take;
    n -= take;
    s->used += take;
    if (s->used == 64) {
      compress(s);
      s->used = 0;
    }
  }
}
void lp_sha1_final(LpSha1 *s, char out[41]) {
  static const char hex[] = "0123456789abcdef";
  uint64_t bits = s->bytes * 8;
  unsigned char pad[72] = {0x80};
  size_t n = s->used < 56 ? 56 - s->used : 120 - s->used;
  unsigned k;
  lp_sha1_update(s, pad, n);
  for (k = 0; k < 8; k++)
    pad[k] = (unsigned char)(bits >> ((7 - k) * 8));
  lp_sha1_update(s, pad, 8);
  for (k = 0; k < 20; k++) {
    unsigned v = (s->h[k / 4] >> ((3 - k % 4) * 8)) & 255;
    out[k * 2] = hex[v >> 4];
    out[k * 2 + 1] = hex[v & 15];
  }
  out[40] = 0;
}
LpResult lp_transfer_run(LpJob *job, const LpTransferOps *io, uint64_t resume,
                         void *buffer, size_t cap) {
  LpTransferMeta meta;
  LpSha1 hash;
  LpResult result = LP_INVALID;
  LpJob next;
  LpJobEvidence evidence;
  uint64_t offset = 0;
  char digest[41];
  size_t k;
  int opened = 0;
  if (!lp_job_valid(job) || job->state != LP_JOB_DOWNLOADING ||
      !job->download_consent || !io || !io->open || !io->read || !io->write ||
      !io->truncate || !io->close || !io->finalize_staged || !buffer || !cap ||
      cap > 1024 * 1024 || resume > job->release.size ||
      (resume && !io->read_staged))
    return LP_INVALID;
  memset(&meta, 0, sizeof(meta));
  lp_sha1_init(&hash);
  if (resume == job->release.size)
    goto hash_prefix;
  if (io->open(io->context, job->release.url, resume, &meta) != 0)
    return LP_IO;
  opened = 1;
  for (k = 0; k < sizeof(meta.final_url) && meta.final_url[k]; k++)
    ;
  if (k == sizeof(meta.final_url) || !meta.tls_verified || meta.redirects < 0 ||
      meta.redirects > 5 || !lp_https_valid(meta.final_url) ||
      meta.total != job->release.size)
    goto done;
  if (resume && meta.status == 200) {
    if (io->truncate(io->context) != 0) {
      result = LP_IO;
      goto done;
    }
    resume = 0;
  } else if ((resume && meta.status != 206) || (!resume && meta.status != 200))
    goto done;
  if (meta.start != resume)
    goto done;
  if (!resume && io->truncate(io->context) != 0) {
    result = LP_IO;
    goto done;
  }
hash_prefix:
  while (offset < resume) {
    size_t take = (size_t)(resume - offset);
    if (take > cap)
      take = cap;
    if (io->cancelled && io->cancelled(io->context)) {
      result = LP_STATE;
      goto done;
    }
    if (io->read_staged(io->context, offset, buffer, take) != 0) {
      result = LP_IO;
      goto done;
    }
    lp_sha1_update(&hash, buffer, take);
    offset += take;
  }
  if (!opened)
    goto finalize;
  for (;;) {
    int got;
    size_t written = 0, request = cap;
    uint64_t left = job->release.size - offset;
    if (io->cancelled && io->cancelled(io->context)) {
      result = LP_STATE;
      goto done;
    }
    if (left < request)
      request = (size_t)left +
                1; /* Read one extra byte to reject oversized payloads. */
    got = io->read(io->context, buffer, request);
    if (got < 0 || (size_t)got > request) {
      result = LP_IO;
      goto done;
    }
    if (!got) {
      if (offset != job->release.size) {
        result = LP_IO;
        goto done;
      }
      break;
    }
    if ((uint64_t)got > left)
      goto done;
    while (written < (size_t)got) {
      int n = io->write(io->context, offset + written, (char *)buffer + written,
                        (size_t)got - written);
      if (n <= 0 || (size_t)n > (size_t)got - written) {
        result = LP_IO;
        goto done;
      }
      written += (size_t)n;
    }
    lp_sha1_update(&hash, buffer, (size_t)got);
    offset += (size_t)got;
  }
finalize:
  lp_sha1_final(&hash, digest);
  if (strcmp(digest, job->release.sha1))
    goto done;
  if (io->finalize_staged(io->context, job->release.size) != 0) {
    result = LP_IO;
    goto done;
  }
  memset(&evidence, 0, sizeof(evidence));
  evidence.observed = job->release;
  evidence.bytes = offset;
  evidence.digest_ok = 1;
  next = *job;
  result = lp_job_step(&next, LP_TRANSFER_DONE, &evidence);
  if (result != LP_OK)
    goto done;
  result = lp_job_step(&next, LP_PAYLOAD_VERIFIED, &evidence);
  if (result == LP_OK)
    *job = next;
done:
  if (opened)
    io->close(io->context);
  return result;
}
