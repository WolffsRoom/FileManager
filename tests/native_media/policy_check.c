#include "core/media_selection.h"
#include <assert.h>
int main(void){
 FmMediaSelection s={0};fm_media_selection_add(&s,FM_MEDIA_IMAGE);fm_media_selection_add(&s,FM_MEDIA_MP3);assert(fm_media_selection_merge(&s,1));assert(!fm_media_selection_merge(&s,0));
 fm_media_selection_add(&s,FM_MEDIA_MP3);assert(fm_media_selection_merge(&s,1));fm_media_selection_add(&s,FM_MEDIA_IMAGE);assert(!fm_media_selection_merge(&s,1));
 s=(FmMediaSelection){0};fm_media_selection_add(&s,FM_MEDIA_IMAGE);fm_media_selection_add(&s,FM_MEDIA_FOLDER);assert(fm_media_selection_gallery(&s,1));assert(!fm_media_selection_gallery(&s,0));fm_media_selection_add(&s,FM_MEDIA_MP3);assert(!fm_media_selection_gallery(&s,1));
 s=(FmMediaSelection){0};fm_media_selection_add(&s,FM_MEDIA_FOLDER);assert(!fm_media_selection_gallery(&s,1));return 0;
}
