#ifndef FM_MEDIA_SELECTION_H
#define FM_MEDIA_SELECTION_H
enum { FM_MEDIA_FOLDER,FM_MEDIA_IMAGE,FM_MEDIA_MP3,FM_MEDIA_OTHER };
typedef struct FmMediaSelection {unsigned folders,images,mp3,other;} FmMediaSelection;
static inline void fm_media_selection_add(FmMediaSelection*s,int type){if(type==FM_MEDIA_FOLDER)++s->folders;else if(type==FM_MEDIA_IMAGE)++s->images;else if(type==FM_MEDIA_MP3)++s->mp3;else ++s->other;}
static inline int fm_media_selection_merge(const FmMediaSelection*s,int square){return square&&s->images==1&&s->mp3&&!s->folders&&!s->other;}
static inline int fm_media_selection_gallery(const FmMediaSelection*s,int enabled){return enabled&&s->images&&!s->mp3&&!s->other;}
#endif
