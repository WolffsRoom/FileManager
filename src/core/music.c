#include <string.h>
#include <stdio.h>
#include "core/music_at9.h"
#include <strings.h>
#include <psp2/appmgr.h>

#include "legacy/audio/player.h"
#include "legacy/audio/vita_audio.h"
#include "core/music.h"
#include "core/audio_tags.h"
#include <math.h>

static int s_at9=0;
static int s_audioReady = 0;
static int s_open = 0;
static int s_paused = 0;
static double s_duration = 0.0;
static double s_fileSize = 0.0;
static char s_musicPath[1024];
const char *musicCurrentPath(void){ FM_PROTO_GUARD;return s_musicPath;}
static void copyMusicTag(char*out,size_t cap,const char*src){size_t n=strlen(src);if(n>=cap){n=cap-1;while(n&&((unsigned char)src[n]&0xc0)==0x80)--n;}memcpy(out,src,n);out[n]=0;}
static void readMusicTags(const char *path,MusicInfo *info){
 FmAudioTags tags;
 if(fm_audio_tags_read(path,&tags)==FM_TAG_OK){
  copyMusicTag(info->title,sizeof(info->title),tags.title);copyMusicTag(info->artist,sizeof(info->artist),tags.artist);copyMusicTag(info->album,sizeof(info->album),tags.album);
 }
}

static int typeFor(const char *path) {
  const char *dot = strrchr(path, '.');
  if (!dot)
    return UNK_TYPE;
  if (strcasecmp(dot, ".at9") == 0) return 2;
  if (strcasecmp(dot, ".mp3") == 0)
    return MP3_TYPE;
  if (strcasecmp(dot, ".ogg") == 0)
    return OGG_TYPE;
  return UNK_TYPE;
}

int musicSupported(const char *path) { FM_PROTO_GUARD;
  return typeFor(path) != UNK_TYPE;
}

/* Audio-thread-only access: no lifecycle lock, avoiding close/join inversion.
 * Each decoder consumes the seek before producing the next PCM window. */
static void scratchSeekAudio(double seconds){
 if(!s_open||!isfinite(seconds)||s_duration<=0)return;
 if(seconds<0)seconds=0;if(seconds>s_duration)seconds=s_duration;
 if(s_at9)musicAt9Seek(seconds);
 else if(setFilePositionFunct&&s_fileSize>0)setFilePositionFunct(s_fileSize*seconds/s_duration);
}
static double scratchPositionAudio(void){
 if(!s_open)return 0;
 return s_at9?musicAt9Seconds():(getPercentageFunct?getPercentageFunct()*0.01*s_duration:0);
}
int musicOpen(const char *path, MusicInfo *info) { FM_PROTO_GUARD;
  int type = typeFor(path);
  if (type == UNK_TYPE)
    return -1;

  if (!s_audioReady) {
    vitaAudioInit(0x40);
    s_audioReady = 1;
  }
  musicClose();
  vitaAudioSetScrubProvider(scratchSeekAudio,scratchPositionAudio);

  sceAppMgrAcquireBgmPort();
  if(type==2){
    int result=musicAt9Open(path,info);
    if(result<0){sceAppMgrReleaseBgmPort();return result;}
    s_at9=s_open=1;s_paused=0;s_duration=info->seconds;snprintf(s_musicPath,sizeof(s_musicPath),"%s",path);readMusicTags(path,info);return 0;
  }
  if (setAudioFunctions(type) < 0)
    return -1;
  initFunct(0);
  if (loadFunct((char *)path) != OPENING_OK) {
    endFunct();
    return -1;
  }
  playFunct();
  s_open = 1;
  s_paused = 0;

  memset(info, 0, sizeof(*info));
  struct fileInfo *fi = getInfoFunct();
  if (fi) {
    strncpy(info->title, fi->title, sizeof(info->title) - 1);
    strncpy(info->artist, fi->artist, sizeof(info->artist) - 1);
    strncpy(info->album, fi->album, sizeof(info->album) - 1);
    strncpy(info->length, fi->strLength, sizeof(info->length) - 1);
    info->seconds = fi->length;
    s_duration = fi->length;
    s_fileSize = fi->fileSize;
    info->coverType = fi->encapsulatedPictureType;
    info->coverOffset = fi->encapsulatedPictureOffset;
    info->coverLength = fi->encapsulatedPictureLength;
  }
  snprintf(s_musicPath,sizeof(s_musicPath),"%s",path);readMusicTags(path,info);
  return 0;
}

void musicClose(void) { FM_PROTO_GUARD;
  vitaAudioScratch(0);
  s_musicPath[0]=0;
  if (!s_open)
    return;
  if(s_at9){musicAt9Close();s_at9=0;}
  else {endFunct();unsetAudioFunctions();}
  sceAppMgrReleaseBgmPort();
  setVizPcmCapture(0);
  s_open = 0;
  s_duration = 0.0;
  s_fileSize = 0.0;
}

void musicSetWaveformEnabled(int enabled) { FM_PROTO_GUARD;
  setVizPcmCapture(enabled);
}

int musicWaveform(float *bars, int count) { FM_PROTO_GUARD;
  if (!bars || count <= 0) return 0;
  short *pcm = NULL;
  int samples = 0;
  getVizPcmData(&pcm, &samples);
  if (!pcm || samples <= 0) return 0;
  for (int i = 0; i < count; ++i) {
    int begin = i * samples / count;
    int end = (i + 1) * samples / count;
    if (end <= begin) end = begin + 1;
    int peak = 0;double energy=0;int measured=0;
    for (int j = begin; j < end && j < samples; ++j) {
      int left = pcm[j * 2];
      int right = pcm[j * 2 + 1];
      if (left < 0) left = -left;
      if (right < 0) right = -right;
      if (left > peak) peak = left;
      if (right > peak) peak = right;
      energy+=(double)left*left+(double)right*right;++measured;
    }
    float rms=measured?(float)sqrt(energy/(2.0*measured))/32768.0f:0;
    bars[i] = rms*0.72f+((float)peak/32768.0f)*0.28f;
  }
  return 1;
}

void musicTogglePause(void) { FM_PROTO_GUARD;
  if (!s_open)
    return;
  if(s_at9){s_paused=!s_paused;musicAt9Pause(s_paused);return;}
  /* The engine's Pause toggles; Play resumes after a pause. */
  if (isPlayingFunct()) {
    pauseFunct();
    s_paused = 1;
  } else {
    playFunct();
    s_paused = 0;
  }
}

int musicIsOpen(void) { FM_PROTO_GUARD;
  return s_open;
}

int musicIsPaused(void) { FM_PROTO_GUARD;
  return s_open && s_paused;
}

void musicPause(void) { FM_PROTO_GUARD;
  if (!s_open || s_paused)
    return;
  if(s_at9)musicAt9Pause(1);else pauseFunct();
  s_paused = 1;
}

void musicResume(void) { FM_PROTO_GUARD;
  if (!s_open || !s_paused)
    return;
  if(s_at9)musicAt9Pause(0);else playFunct();
  s_paused = 0;
}

int musicIsPlaying(void) { FM_PROTO_GUARD;
  return s_open && (s_at9 ? !s_paused && !musicAt9Ended() : isPlayingFunct());
}

int musicEnded(void) { FM_PROTO_GUARD;
  return s_open && (s_at9 ? musicAt9Ended() : (endOfStreamFunct() || getPercentageFunct() >= 100.0f));
}

float musicPercent(void) { FM_PROTO_GUARD;
  return s_open ? (s_at9 ? (s_duration>0?100.0*musicAt9Seconds()/s_duration:0) : getPercentageFunct()) : 0.0f;
}

void musicTime(char *out) { FM_PROTO_GUARD;
  out[0] = 0;
  if(s_open && s_at9){int n=(int)musicAt9Seconds();snprintf(out,16,"%02d:%02d",n/60,n%60);}
  else if (s_open) getTimeStringFunct(out);
}

void musicScratch(float rate){FM_PROTO_GUARD;if(!isfinite(rate)||!s_open)rate=0;if(rate>4)rate=4;if(rate< -4)rate=-4;vitaAudioScratch((int)(rate*256));}
void musicScratchHold(void){FM_PROTO_GUARD;if(s_open)vitaAudioScratch(32767);}

void musicSeek(double seconds) { FM_PROTO_GUARD;
  if(s_open&&s_at9){musicAt9Seek(seconds);return;}
  if (!s_open || !setFilePositionFunct || s_duration <= 0.0 || s_fileSize <= 0.0)
    return;
  if (seconds < 0)
    seconds = 0;
  if (seconds > s_duration)
    seconds = s_duration;
  setFilePositionFunct(s_fileSize * seconds / s_duration);
}

/* Audio output threads release their ports while hidden; preserve decoder/file
 * position, and resume only a track that was actually playing. */
void fm_proto_music_background(int background) {
  FM_PROTO_GUARD;
  static int hidden=0, wasPlaying=0;
  if (background && !hidden) {
    vitaAudioScratch(0);
    hidden=1; wasPlaying=musicIsPlaying();
    if(s_open){
      musicPause();
      fm_proto_log("music-release-background",sceAppMgrReleaseBgmPort());
    }
  } else if (!background && hidden) {
    hidden=0;
    if (musicIsOpen()) {
      int r=sceAppMgrAcquireBgmPort();
      fm_proto_log("music-acquire",r);
      if(r>=0 && wasPlaying) musicResume();
    }
    wasPlaying=0;
  }
}
