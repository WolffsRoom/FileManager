#include "core/at9_stream.h"
#include <limits.h>
#include <string.h>
static uint32_t u32(const unsigned char *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
         (uint32_t)p[3] << 24;
}
void fm_at9_close(FmAt9Stream *s) {
  if (s->handle) {
    Atrac9ReleaseHandle(s->handle);
    s->handle = NULL;
  }
}
static int reset(FmAt9Stream *s) {
  fm_at9_close(s);
  s->handle = Atrac9GetHandle();
  if (!s->handle || Atrac9InitDecoder(s->handle, s->config) != 0) {
    fm_at9_close(s);
    return -1;
  }
  return 0;
}
int fm_at9_open(FmAt9Stream *s, void *user,
                int (*read)(void *, uint64_t, void *, size_t), uint64_t size) {
  memset(s, 0, sizeof(*s));
  s->user = user;
  s->read = read;
  s->size = size;
  unsigned char b[64];
  if (size < 12 || read(user, 0, b, 12) < 0 || memcmp(b, "RIFF", 4) ||
      memcmp(b + 8, "WAVE", 4))
    return -1;
  uint64_t limit = (uint64_t)u32(b + 4) + 8;
  if (limit > size || limit < 12)
    return -1;
  int fmt = 0, data = 0, fact = 0;
  uint64_t off = 12;
  for (unsigned chunks = 0; off + 8 <= limit && chunks < 1024; ++chunks) {
    if (read(user, off, b, 8) < 0)
      return -1;
    uint32_t n = u32(b + 4);
    off += 8;
    if (n > limit - off)
      return -1;
    if (!memcmp(b, "fmt ", 4)) {
      static const unsigned char guid[] = {0xd2, 0x42, 0xe1, 0x47, 0xba, 0x36,
                                           0x8d, 0x4d, 0x88, 0xfc, 0x61, 0x65,
                                           0x4f, 0x8c, 0x83, 0x6c};
      if (fmt || n < 52 || read(user, off, b, 52) < 0 || b[0] != 0xfe ||
          b[1] != 0xff || memcmp(b + 24, guid, 16))
        return -1;
      memcpy(s->config, b + 44, 4);
      fmt = 1;
    } else if (!memcmp(b, "fact", 4)) {
      if (fact || n < 12 || read(user, off, b, 12) < 0)
        return -1;
      s->samples = u32(b);
      s->delay = u32(b + 8);
      fact = 1;
    } else if (!memcmp(b, "data", 4)) {
      if (data || !n)
        return -1;
      s->dataOffset = off;
      s->dataSize = n;
      data = 1;
    }
    off += (uint64_t)n + (n & 1);
  }
  if (!fmt || !data || !fact || !s->samples || s->samples > INT_MAX ||
      reset(s) < 0)
    return -1;
  if (Atrac9GetCodecInfo(s->handle, &s->info) != 0)
    goto fail;
  if (s->info.channels < 1 || s->info.channels > 2 ||
      s->info.samplingRate < 8000 || s->info.samplingRate > 48000 ||
      s->info.superframeSize <= 0 || s->info.superframeSize > 16384 ||
      s->info.framesInSuperframe < 1 || s->info.framesInSuperframe > 8 ||
      s->info.frameSamples < 1 || s->info.frameSamples > 1024)
    goto fail;
  uint64_t blockSamples =
      (uint64_t)s->info.framesInSuperframe * s->info.frameSamples;
  if (blockSamples > 8192 || s->delay > blockSamples * 8 ||
      s->dataSize % s->info.superframeSize ||
      (uint64_t)s->samples + s->delay >
          (s->dataSize / s->info.superframeSize) * blockSamples)
    goto fail;
  s->discard = s->delay;
  return 0;
fail:
  fm_at9_close(s);
  return -1;
}
int fm_at9_seek(FmAt9Stream *s, uint32_t sample) {
  if (!s->handle || sample > s->samples)
    return -1;
  uint64_t raw = (uint64_t)sample + s->delay;
  unsigned block = s->info.framesInSuperframe * s->info.frameSamples;
  uint64_t index = raw / block;
  if (index)
    --index; // One superframe of overlap pre-roll.
  if (reset(s) < 0)
    return -1;
  s->cursor = (uint32_t)(index * s->info.superframeSize);
  s->discard = (uint32_t)(raw - index * block);
  s->position = sample;
  s->pcmOffset = s->pcmCount = 0;
  return 0;
}
static int decode(FmAt9Stream *s) {
  unsigned size = s->info.superframeSize;
  if (s->cursor > s->dataSize || size > s->dataSize - s->cursor)
    return -1;
  memset(s->encoded, 0, sizeof(s->encoded));
  if (s->read(s->user, s->dataOffset + s->cursor, s->encoded, size) < 0)
    return -1;
  unsigned used = 0;
  for (int f = 0; f < s->info.framesInSuperframe; ++f) {
    int bytes = 0;
    int r = Atrac9Decode(s->handle, s->encoded + used,
                         s->pcm + f * s->info.frameSamples * s->info.channels,
                         &bytes);
    if (r != 0 || bytes <= 0 || (unsigned)bytes > size - used)
      return -1;
    used += bytes;
  }
  s->cursor += size;
  s->pcmCount = s->info.frameSamples * s->info.framesInSuperframe;
  s->pcmOffset = 0;
  return 0;
}
int fm_at9_read(FmAt9Stream *s, short *stereo, unsigned frames) {
  if (!s->handle || !stereo || frames > 8192)
    return -1;
  unsigned done = 0;
  while (done < frames && s->position < s->samples) {
    if (s->pcmOffset == s->pcmCount) {
      if (decode(s) < 0)
        return -1;
    }
    unsigned n = s->pcmCount - s->pcmOffset;
    if (s->discard) {
      unsigned skip = s->discard < n ? s->discard : n;
      s->discard -= skip;
      s->pcmOffset += skip;
      continue;
    }
    if (n > frames - done)
      n = frames - done;
    if (n > s->samples - s->position)
      n = s->samples - s->position;
    for (unsigned i = 0; i < n; ++i) {
      short left = s->pcm[(s->pcmOffset + i) * s->info.channels];
      stereo[(done + i) * 2] = left;
      stereo[(done + i) * 2 + 1] =
          s->info.channels == 1 ? left : s->pcm[(s->pcmOffset + i) * 2 + 1];
    }
    s->pcmOffset += n;
    s->position += n;
    done += n;
  }
  return (int)done;
}
