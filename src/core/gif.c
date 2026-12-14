#include <psp2/io/fcntl.h>
#include <stdlib.h>
#include <string.h>

#include "core/gif.h"

#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "legacy/stb_image.h"

#define GIF_MAX_FILE (4 * 1024 * 1024)
#define GIF_MAX_DECODED (8 * 1024 * 1024)
#define GIF_MAX_WORKING (10 * 1024 * 1024)

int gifLoad(const char *path, GifAnimation *animation) {
  if (!path || !animation)
    return -1;
  memset(animation, 0, sizeof(*animation));

  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return fd;
  int64_t size = sceIoLseek(fd, 0, SCE_SEEK_END);
  sceIoLseek(fd, 0, SCE_SEEK_SET);
  if (size <= 0 || size > GIF_MAX_FILE) {
    sceIoClose(fd);
    return -1;
  }

  unsigned char *encoded = malloc((size_t)size);
  if (!encoded) {
    sceIoClose(fd);
    return -1;
  }
  int read = sceIoRead(fd, encoded, (SceSize)size);
  sceIoClose(fd);
  if (read != size) {
    free(encoded);
    return read < 0 ? read : -1;
  }


  /* Parse block lengths, never scan compressed data for separator bytes. */
  int valid=read>=13 && (!memcmp(encoded,"GIF87a",6)||!memcmp(encoded,"GIF89a",6));
  unsigned width=valid?(encoded[6]|encoded[7]<<8):0;
  unsigned height=valid?(encoded[8]|encoded[9]<<8):0;
  size_t pos=13;unsigned frames=0;int trailer=0;
  if(valid && (encoded[10]&128))pos+=3u*(2u<<(encoded[10]&7));
  while(valid && pos<(size_t)read) {
    unsigned tag=encoded[pos++];
    if(tag==0x3b){trailer=1;break;}
    if(tag==0x2c){
      if(pos+9>(size_t)read){valid=0;break;}
      unsigned packed=encoded[pos+8];pos+=9;
      if(packed&128)pos+=3u*(2u<<(packed&7));
      ++pos; /* LZW minimum code size */
      ++frames;
      if((uint64_t)width*height*4*frames>GIF_MAX_DECODED){valid=0;break;}
    } else if(tag==0x21){++pos;} else {valid=0;break;}
    while(pos<(size_t)read){unsigned n=encoded[pos++];if(!n)break;pos+=n;}
    if(pos>(size_t)read)valid=0;
  }
  if(!valid || !trailer || !width || !height || !frames || !fm_proto_foreground()) {free(encoded);return -1;}
  const uint64_t stride = (uint64_t)width * height * 4;
  const uint64_t decoded = stride * frames;
  // stb's incremental canvas uses RGBA output + RGBA background + history.
  // Reserve the final animation once: growing it with realloc may temporarily
  // hold the previous and new allocations together in the small newlib heap.
  const uint64_t working = decoded + (uint64_t)width * height * 9 + size + frames * sizeof(int);
  fm_proto_log("gif-decoded-bytes", (int)decoded);
  fm_proto_log("gif-working-bytes", (int)working);
  if (working > GIF_MAX_WORKING) {free(encoded);return -1;}
  unsigned char *rgba = malloc((size_t)decoded);
  int *delays = malloc(frames * sizeof(int));
  stbi__context context;
  stbi__gif state;
  memset(&state, 0, sizeof(state));
  int channels = 0, success = rgba && delays;
  stbi__start_mem(&context, encoded, read);
  for (unsigned i = 0; success && i < frames; ++i) {
    if (!fm_proto_foreground()) {success = 0;break;}
    unsigned char *twoBack = i >= 2 ? rgba + stride * (i - 2) : NULL;
    unsigned char *frame = stbi__gif_load_next(&context, &state, &channels, 4, twoBack);
    if (!frame || frame == (unsigned char *)&context || state.w != (int)width || state.h != (int)height) {
      success = 0;break;
    }
    memcpy(rgba + stride * i, frame, (size_t)stride);
    delays[i] = state.delay < 20 ? 100 : state.delay;
  }
  STBI_FREE(state.out);
  STBI_FREE(state.background);
  STBI_FREE(state.history);
  free(encoded);
  if (!success) {
    free(rgba);free(delays);
    return -1;
  }
  animation->width = width;
  animation->height = height;
  animation->frameCount = frames;
  animation->rgba = rgba;
  animation->delaysMs = delays;
  return 0;
}

void gifFree(GifAnimation *animation) {
  if (!animation)
    return;
  if (animation->rgba)
    stbi_image_free(animation->rgba);
  free(animation->delaysMs);
  memset(animation, 0, sizeof(*animation));
}

typedef struct GifDecoder {
  unsigned char *encoded,*previous[2];
  int size,index;
  size_t stride;
  stbi__context context;
  stbi__gif state;
} GifDecoder;
static void gifReset(GifDecoder *d) {
  STBI_FREE(d->state.out);STBI_FREE(d->state.background);STBI_FREE(d->state.history);
  memset(&d->state,0,sizeof(d->state));d->index=0;
  stbi__start_mem(&d->context,d->encoded,d->size);
}
void gifStreamClose(GifStream *g) {
  if(!g)return;GifDecoder*d=(GifDecoder*)g->decoder;
  if(d){STBI_FREE(d->state.out);STBI_FREE(d->state.background);STBI_FREE(d->state.history);
    free(d->previous[0]);free(d->previous[1]);free(d->encoded);free(d);}
  memset(g,0,sizeof(*g));
}
int gifStreamNext(GifStream *g) {
  if(!g||!g->decoder||!fm_proto_foreground())return -1;
  GifDecoder*d=(GifDecoder*)g->decoder;if(d->index>=g->frameCount)gifReset(d);
  int channels=0;
  unsigned char*frame=stbi__gif_load_next(&d->context,&d->state,&channels,4,d->index>=2?d->previous[d->index%2]:NULL);
  if(!frame||frame==(unsigned char*)&d->context||d->state.w!=g->width||d->state.h!=g->height)return -1;
  memcpy(d->previous[d->index%2],frame,d->stride);++d->index;
  g->rgba=frame;g->delayMs=d->state.delay<20?100:d->state.delay;return 0;
}
int gifStreamOpen(const char *path,GifStream*g) {
  if(!path||!g)return -1;memset(g,0,sizeof(*g));
  SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return fd;
  int64_t size=sceIoLseek(fd,0,SCE_SEEK_END);sceIoLseek(fd,0,SCE_SEEK_SET);
  if(size<13||size>GIF_MAX_FILE){sceIoClose(fd);return -1;}
  GifDecoder*d=calloc(1,sizeof(*d));if(!d){sceIoClose(fd);return -1;}g->decoder=d;
  d->size=(int)size;d->encoded=malloc(d->size);
  int got=0;while(d->encoded&&got<d->size){int n=sceIoRead(fd,d->encoded+got,d->size-got);if(n<=0)break;got+=n;}
  sceIoClose(fd);if(got!=d->size)goto fail;
  unsigned char*e=d->encoded;
  if(memcmp(e,"GIF87a",6)&&memcmp(e,"GIF89a",6))goto fail;
  g->width=e[6]|e[7]<<8;g->height=e[8]|e[9]<<8;
  d->stride=(size_t)g->width*g->height*4;
  if(!g->width||!g->height||(uint64_t)g->width*g->height*17+size>GIF_MAX_WORKING)goto fail;
  size_t pos=13;int trailer=0;if(e[10]&128)pos+=3u*(2u<<(e[10]&7));
  while(pos<(size_t)size){unsigned tag=e[pos++];
    if(tag==0x3b){trailer=1;break;}
    if(tag==0x2c){if(pos+9>(size_t)size)goto fail;unsigned packed=e[pos+8];pos+=9;
      if(packed&128)pos+=3u*(2u<<(packed&7));if(pos>=(size_t)size)goto fail;++pos;
      if(++g->frameCount>10000)goto fail;
    }else if(tag==0x21){if(pos>=(size_t)size)goto fail;++pos;}else goto fail;
    int terminated=0;while(pos<(size_t)size){unsigned n=e[pos++];if(!n){terminated=1;break;}if(n>(size_t)size-pos)goto fail;pos+=n;}
    if(!terminated)goto fail;
  }
  if(!trailer||!g->frameCount)goto fail;
  d->previous[0]=malloc(d->stride);d->previous[1]=malloc(d->stride);
  if(!d->previous[0]||!d->previous[1])goto fail;
  fm_proto_log("gif-stream-working-bytes",(int)((uint64_t)g->width*g->height*17+size));
  stbi__start_mem(&d->context,d->encoded,d->size);
  if(gifStreamNext(g)<0)goto fail;return 0;
fail:gifStreamClose(g);return -1;
}
