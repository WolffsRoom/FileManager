// Software ATRAC9: the UI never waits on native codec/reset syscalls.
#include "core/music_at9.h"
#include "core/at9_stream.h"
#include "legacy/audio/vita_audio.h"
#include <psp2/io/fcntl.h>
#include <psp2/kernel/threadmgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static SceUID lock = -1, fd = -1;
static FmAt9Stream *stream;
static volatile int active, paused, ended, pendingSeek = -1;
static volatile uint32_t played, rate, total;
static unsigned char cache[65536];
static uint64_t cacheOffset;
static unsigned cacheSize;
static void take(void) { sceKernelLockMutex(lock, 1, NULL); }
static void give(void) { sceKernelUnlockMutex(lock, 1); }
static void trace(const char *stage, int value) {
  SceUID f = sceIoOpen("ux0:data/FileManager/at9.log",
                       SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  if (f < 0)
    return;
  char line[96];
  int n = snprintf(line, sizeof(line), "software %s: 0x%08X\n", stage,
                   (unsigned)value);
  if (n > 0 && n < (int)sizeof(line))
    sceIoWrite(f, line, n);
  sceIoClose(f);
}
static int read_at(void *user, uint64_t offset, void *out, size_t size) {
  (void)user;
  if (cacheSize && offset >= cacheOffset && offset - cacheOffset <= cacheSize &&
      size <= cacheSize - (offset - cacheOffset)) {
    memcpy(out, cache + (size_t)(offset - cacheOffset), size);
    return 0;
  }
  if (size > sizeof(cache) || sceIoLseek(fd, offset, SCE_SEEK_SET) < 0)
    return -1;
  int got = sceIoRead(fd, cache, sizeof(cache));
  if (got < 0 || (size_t)got < size)
    return -1;
  cacheOffset = offset;
  cacheSize = (unsigned)got;
  memcpy(out, cache, size);
  return 0;
}
static void callback(void *buffer, unsigned samples, void *unused) {
  (void)unused;
  memset(buffer, 0, samples * 4);
  take();
  if (active && !paused) {
    int request = __sync_lock_test_and_set(&pendingSeek, -1);
    if (request >= 0) {
      int r = fm_at9_seek(stream, (uint32_t)request);
      trace("seek", r);
      if (r < 0)
        ended = 1;
      else {
        played = stream->position;
        ended = 0;
      }
    }
    if (!ended) {
      int n = fm_at9_read(stream, buffer, samples);
      if (n < 0) {
        trace("decode", n);
        ended = 1;
      } else {
        played = stream->position;
        if (played >= total)
          ended = 1;
      }
    }
  }
  give();
}
void musicAt9Close(void) {
  vitaAudioSetChannelCallback(0, NULL, NULL);
  if (lock < 0)
    return;
  take();
  active = 0;
  paused = ended = 0;
  pendingSeek = -1;
  if (stream) {
    fm_at9_close(stream);
    free(stream);
    stream = NULL;
  }
  if (fd >= 0) {
    sceIoClose(fd);
    fd = -1;
  }
  cacheSize = 0;
  played = 0;
  give(); // Permanent mutex also protects late cached callbacks.
}
int musicAt9Open(const char *path, MusicInfo *info) {
  if (lock < 0) {
    lock = sceKernelCreateMutex("FM::AT9", 0, 0, NULL);
    if (lock < 0)
      return lock;
  }
  musicAt9Close();
  take();
  int result = -1;
  fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0) {
    result = fd;
    goto finish;
  }
  SceOff size = sceIoLseek(fd, 0, SCE_SEEK_END);
  if (size < 12)
    goto finish;
  stream = calloc(1, sizeof(*stream));
  if (!stream)
    goto finish;
  if (fm_at9_open(stream, NULL, read_at, (uint64_t)size) < 0)
    goto finish;
  if (vitaAudioSetFrequency(0, (unsigned short)stream->info.samplingRate) < 0)
    goto finish;
  memset(info, 0, sizeof(*info));
  const char *name = strrchr(path, '/');
  strncpy(info->title, name ? name + 1 : path, sizeof(info->title) - 1);
  rate = stream->info.samplingRate;
  total = stream->samples;
  info->seconds = ((uint64_t)total + rate - 1) / rate;
  snprintf(info->length, sizeof(info->length), "%02ld:%02ld",
           info->seconds / 60, info->seconds % 60);
  played = 0;
  paused = ended = 0;
  pendingSeek = -1;
  __sync_synchronize();
  active = 1;
  result = 0;
finish:
  give();
  if (result < 0) {
    trace("open", result);
    musicAt9Close();
    return result;
  }
  trace("rate", rate);
  vitaAudioSetChannelCallback(0, callback, NULL);
  return 0;
}
void musicAt9Pause(int value) { __sync_lock_test_and_set(&paused, value); }
int musicAt9Ended(void) { return active && ended; }
double musicAt9Seconds(void) {
  uint32_t hz = rate;
  return active && hz ? (double)played / hz : 0;
}
void musicAt9Seek(double seconds) {
  if (!active || !rate)
    return;
  double sample = seconds * rate;
  if (sample < 0)
    sample = 0;
  if (sample > total)
    sample = total;
  __sync_lock_test_and_set(&pendingSeek, (int)sample);
}
