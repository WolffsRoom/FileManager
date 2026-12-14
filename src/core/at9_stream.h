#ifndef FM_AT9_STREAM_H
#define FM_AT9_STREAM_H
#include "libatrac9.h"
#include <stddef.h>
#include <stdint.h>
typedef struct {
  void *user;
  int (*read)(void *, uint64_t, void *, size_t);
  uint64_t size, dataOffset;
  uint32_t dataSize, samples, delay, position, cursor, discard;
  unsigned char config[4], encoded[16384 + 16];
  short pcm[8192 * 2];
  unsigned pcmCount, pcmOffset;
  void *handle;
  Atrac9CodecInfo info;
} FmAt9Stream;
int fm_at9_open(FmAt9Stream *s, void *user,
                int (*read)(void *, uint64_t, void *, size_t), uint64_t size);
void fm_at9_close(FmAt9Stream *s);
int fm_at9_seek(FmAt9Stream *s, uint32_t sample);
int fm_at9_read(FmAt9Stream *s, short *stereo, unsigned frames);
#endif
