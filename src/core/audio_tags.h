#ifndef FM_AUDIO_TAGS_H
#define FM_AUDIO_TAGS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct FmAudioTags {
 char title[512],artist[512],album[512],genre[256],comment[4096];
 uint32_t year,track;
} FmAudioTags;
enum { FM_TAG_OK=0,FM_TAG_CANCELLED=1,FM_TAG_UNSUPPORTED=-1,FM_TAG_INVALID=-2,FM_TAG_IO=-3,FM_TAG_CONFLICT=-4,FM_TAG_NOSPACE=-5 };
int fm_audio_tags_supported(const char *path);
int fm_audio_tags_read(const char *path,FmAudioTags *tags);
/* Writes a separate sibling, verifies tags, then replaces with rollback backup.
 * Existing .fm-tags.tmp/.fm-tags.bak files are never overwritten. */
int fm_audio_tags_write(const char *path,const FmAudioTags *tags,volatile int *cancel);
/* One square PNG/JPEG/GIF/BMP as ID3v2 front cover, using the same safe transaction. */
int fm_audio_cover_write(const char *path,const char *image,volatile int *cancel);
typedef void (*FmAudioProgress)(uint64_t value,uint64_t total,void *userdata);
int fm_audio_cover_write_progress(const char *path,const char *image,volatile int *cancel,FmAudioProgress progress,void *userdata);
/* Caller frees *data with free(). Front artwork in MP3, Vorbis, Opus, FLAC
 * and MP4 containers; formats without embedded artwork retain their icon. */
int fm_audio_cover_read(const char *path,void **data,uint32_t *size);
#ifdef __cplusplus
}
#endif
#endif
